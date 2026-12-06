#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLineF>
#include <algorithm>
#include <analitza/expression.h>
#include <analitza/variables.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsfactory.h>
#include <cmath>
#include <cstdio>
#include <memory>

static double circleError(const Analitza::PlaneCurve &curve)
{
    const auto &points = curve.points();
    double worst = 0;
    for (int angle = 0; angle < 720; ++angle) {
        const double radians = angle * std::acos(-1.0) / 360;
        const QPointF expected(2 + 2 * std::cos(radians), 2 * std::sin(radians));
        double nearest = 100;
        for (int i = 1; i < points.size(); i += 2) {
            const QPointF delta = points[i] - points[i - 1];
            const double lengthSquared = QPointF::dotProduct(delta, delta);
            const double fraction = lengthSquared == 0
                ? 0
                : std::clamp(QPointF::dotProduct(expected - points[i - 1], delta) / lengthSquared, 0.0, 1.0);
            nearest = std::min(nearest, QLineF(expected, points[i - 1] + fraction * delta).length());
        }
        worst = std::max(worst, nearest);
    }
    return worst;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    auto request
        = Analitza::PlotsFactory::self()->requestPlot(Analitza::Expression(QStringLiteral("(x,y)->x^2+y^2-4*x")),
            Analitza::Dim2D, QSharedPointer<Analitza::Variables>::create());
    if (!request.canDraw()) {
        return 1;
    }
    std::unique_ptr<Analitza::PlaneCurve> circle(
        dynamic_cast<Analitza::PlaneCurve *>(request.create(Qt::red, QStringLiteral("circle"))));
    if (!circle) {
        return 1;
    }
    circle->setResolution(832);
    QElapsedTimer timer;
    timer.start();
    circle->update(QRectF(-3.55, -3.49, 9.79, 7.72));
    const double firstTime = timer.nsecsElapsed() / 1e6;
    const double initialError = circleError(*circle);
    const auto cachedPoints = circle->points();
    timer.restart();
    for (int frame = 0; frame < 60; ++frame) {
        circle->update(QRectF(-3.55 + 0.4 * std::sin(frame), -3.49 + 0.3 * std::cos(frame), 9.79, 7.72));
    }
    const double panTime = timer.nsecsElapsed() / 1e6;
    const bool reused = circle->points() == cachedPoints;
    std::printf("TIMING: circle initial build %.3f ms; 60 nearby pan updates %.3f ms; worst contour error %.9g; cache "
                "reused %s\n",
        firstTime, panTime, initialError, reused ? "yes" : "no");
    if (qEnvironmentVariableIsSet("KALGEBRA_IMPLICIT_BASELINE")) {
        circle->update(QRectF(-3.55, -3.9999, 9.79, 8.4));
        std::printf("BASELINE: near-grid-tangent circle contour error %.9g\n", circleError(*circle));
        return 0;
    }
    if (initialError > 0.006 || !reused) {
        std::fprintf(stderr, "FAIL: circle must be closed and nearby panning must reuse its geometry\n");
        return 2;
    }
    circle->update(QRectF(-3.55, -3.9999, 9.79, 8.4));
    if (circleError(*circle) > 0.006) {
        std::fprintf(stderr, "FAIL: a narrow circle cap was pruned near a grid boundary\n");
        return 5;
    }
    for (int frame = 0; frame < 24; ++frame) {
        const double scale = 0.75 + frame * 0.04;
        circle->update(QRectF(-3.55 * scale + 0.1 * std::sin(frame), -3.49 * scale, 9.79 * scale, 7.72 * scale));
        const double error = circleError(*circle);
        if (error > 0.006) {
            std::fprintf(stderr, "FAIL: panning/zooming leaves a circle gap: frame %d, error %.12g\n", frame, error);
            return 3;
        }
    }
    circle->setResolution(1664);
    circle->update(QRectF(-3.55, -3.49, 9.79, 7.72));
    if (circleError(*circle) > 0.003) {
        return 4;
    }
    // Zooming far out must have a bounded sampling cost rather than looping
    // over every half-unit of an enormous mathematical coordinate range.
    timer.restart();
    circle->update(QRectF(-500, -500, 1000, 1000));
    std::printf("TIMING: wide viewport rebuild %.3f ms\n", timer.nsecsElapsed() / 1e6);
    for (const auto &source : { QStringLiteral("(x,y)->x*y-1"), QStringLiteral("(x,y)->ln(x)+y") }) {
        auto otherRequest = Analitza::PlotsFactory::self()->requestPlot(
            Analitza::Expression(source), Analitza::Dim2D, QSharedPointer<Analitza::Variables>::create());
        if (!otherRequest.canDraw()) {
            return 6;
        }
        std::unique_ptr<Analitza::PlaneCurve> other(
            dynamic_cast<Analitza::PlaneCurve *>(otherRequest.create(Qt::blue, source)));
        if (!other) {
            return 6;
        }
        other->setResolution(832);
        other->update(QRectF(-5, -5, 10, 10));
        bool positiveBranch = false;
        bool negativeBranch = false;
        for (const auto &point : other->points()) {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y())) {
                return 7;
            }
            if (source.contains(QStringLiteral("ln"))) {
                if (point.x() <= 0) {
                    return 8;
                }
            } else {
                if (std::abs(point.x() * point.y() - 1) > 1e-10) {
                    return 9;
                }
                positiveBranch |= point.x() > 0 && point.y() > 0;
                negativeBranch |= point.x() < 0 && point.y() < 0;
            }
        }
        if (other->points().isEmpty()
            || (!source.contains(QStringLiteral("ln")) && (!positiveBranch || !negativeBranch))) {
            return 10;
        }
    }
    puts("PASS: implicit circles stay closed across pan/zoom, cache nearby navigation and bound wide-viewport work");
    return 0;
}
