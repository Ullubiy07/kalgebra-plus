#include <QApplication>
#include <analitza/expression.h>
#include <analitza/variables.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/surface.h>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    struct Case {
        QString source;
        std::function<bool(const QVector3D &)> valid;
    };
    auto onHemisphere = [](double a, double b, double value) {
        return a * a + b * b <= 1.00001 && value >= -1e-5 && std::abs(value * value + a * a + b * b - 1) < 1e-4;
    };
    const QList<Case> cases {
        { QStringLiteral("(x,y)->(1-x^2-y^2)^(1/2)"),
            [&](const QVector3D &p) {
                return onHemisphere(p.x(), p.y(), p.z());
            } },
        { QStringLiteral("(x,z)->(1-x^2-z^2)^(1/2)"),
            [&](const QVector3D &p) {
                return onHemisphere(p.x(), p.z(), p.y());
            } },
        { QStringLiteral("(y,z)->(1-y^2-z^2)^(1/2)"),
            [&](const QVector3D &p) {
                return onHemisphere(p.y(), p.z(), p.x());
            } },
        { QStringLiteral("(x,z)->0.77+0.02*(1-(x-0.3)^2/0.0064-(z-1.1)^2/0.0064)^(1/2)"),
            [&](const QVector3D &p) {
                return onHemisphere((p.x() - 0.3) / 0.08, (p.z() - 1.1) / 0.08, (p.y() - 0.77) / 0.02);
            } },
        { QStringLiteral("(x,y)->ln(x)"),
            [](const QVector3D &p) {
                return p.x() > 0 && std::abs(p.z() - std::log(p.x())) < 1e-4;
            } },
    };
    auto makeSurface = [](const QString &source) {
        auto request = Analitza::PlotsFactory::self()->requestPlot(
            Analitza::Expression(source), Analitza::Dim3D, QSharedPointer<Analitza::Variables>::create());
        return std::unique_ptr<Analitza::Surface>(
            request.canDraw() ? dynamic_cast<Analitza::Surface *>(request.create(Qt::red, source)) : nullptr);
    };
    int caseIndex = 0;
    for (const auto &item : cases) {
        auto surface = makeSurface(item.source);
        if (!surface) {
            return 1;
        }
        for (const auto &parameter : surface->parameters()) {
            surface->setInterval(parameter, -2, 2);
        }
        surface->update(QVector3D(), QVector3D());
        if (surface->vertices().isEmpty()) {
            std::fprintf(stderr, "FAIL: missing real surface: %s\n", qPrintable(item.source));
            return 2;
        }
        int boundaryPoints = 0;
        for (const auto &point : surface->vertices()) {
            const double value = caseIndex == 0 ? point.z() : caseIndex == 1 ? point.y() : point.x();
            if (caseIndex < 3 && value < 1e-4) {
                ++boundaryPoints;
            }
            if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || !std::isfinite(point.z())
                || !item.valid(point)) {
                std::fprintf(stderr, "FAIL: fabricated or invalid surface sample for %s: %g %g %g\n",
                    qPrintable(item.source), point.x(), point.y(), point.z());
                return 3;
            }
        }
        if (caseIndex < 3 && boundaryPoints < 100) {
            std::fprintf(stderr,
                "FAIL: the curved domain edge must reach zero instead of leaving a jagged gap (%d boundary points)\n",
                boundaryPoints);
            return 7;
        }
        ++caseIndex;
    }
    auto empty = makeSurface(QStringLiteral("(x,y)->(-1-x^2-y^2)^(1/2)"));
    if (!empty) {
        return 4;
    }
    empty->update(QVector3D(), QVector3D());
    if (!empty->vertices().isEmpty() || !empty->indexes().isEmpty()) {
        std::fputs("FAIL: an everywhere-complex surface must produce no geometry\n", stderr);
        return 5;
    }
    auto plane = makeSurface(QStringLiteral("(x,y)->x+y"));
    plane->update(QVector3D(), QVector3D());
    const auto normals = plane->normals();
    for (const auto &normal : normals) {
        if (QVector3D::dotProduct(normal, normals.first()) < 0.99f) {
            std::fputs("FAIL: neighboring strip triangles must have consistent winding\n", stderr);
            return 6;
        }
    }
    std::puts("PASS: real domains in all three orientations, offset roots, logarithms, empty domains and consistent "
              "triangle normals");
    return 0;
}
