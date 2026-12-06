#include "formulalist.h"
#include "plotparameters.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QThread>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <analitza/expression.h>
#include <analitza/variables.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsmodel.h>
#include <analitzaplot/surface.h>
#include <cmath>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kalgebra-parameter-refresh-check"));
    const bool baseline = qEnvironmentVariableIsSet("KALGEBRA_PARAMETER_BASELINE");
    auto variables = QSharedPointer<Analitza::Variables>::create();
    auto parameters = QSharedPointer<PlotParameters>::create(variables, nullptr);
    parameters->define(QStringLiteral("a"), 1);
    parameters->define(QStringLiteral("b"), 1);
    variables->modify(QStringLiteral("f"), Analitza::Expression(QStringLiteral("t->a*t")));
    Analitza::PlotsModel model;
    Analitza::PlotsModel surfaces;
    model.setResolution(832);
    surfaces.setResolution(832);
    FormulaList list(&model, variables, nullptr, FormulaList::Dimension::TwoD, parameters);
    FormulaList surfaceList(&surfaces, variables, nullptr, FormulaList::Dimension::ThreeD, parameters);
    auto row = [](const QString &source) {
        return QJsonObject { { QStringLiteral("source"), source }, { QStringLiteral("textMode"), true },
            { QStringLiteral("valid"), true }, { QStringLiteral("color"), QStringLiteral("#36a9e1") } };
    };
    auto definition = [&](const QString &name) {
        auto value = row(name + QStringLiteral("=1"));
        value[QStringLiteral("parameterName")] = name;
        return value;
    };
    auto ranged = row(QStringLiteral("x->x"));
    ranged[QStringLiteral("range")] = true;
    ranged[QStringLiteral("from")] = QStringLiteral("0");
    ranged[QStringLiteral("to")] = QStringLiteral("a");
    list.restoreState({ definition(QStringLiteral("a")), definition(QStringLiteral("b")),
        row(QStringLiteral("(x,y)->x^2+y^2-4*x-a+4")), row(QStringLiteral("x->b+x")), row(QStringLiteral("x->x^2")),
        row(QStringLiteral("x->f(x)")), ranged });
    surfaceList.restoreState({ definition(QStringLiteral("a")), definition(QStringLiteral("b")),
        row(QStringLiteral("(x,y)->cos(x)*sin(x)+a")), row(QStringLiteral("(x,y)->sin(x)*cos(y)")) });
    auto pump = [&](int milliseconds) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < milliseconds) {
            app.processEvents();
            QThread::msleep(1);
        }
    };
    pump(1500);
    if (model.rowCount() != 5 || surfaces.rowCount() != 2) {
        std::fprintf(
            stderr, "FAIL: parameter test graphs were not created: %d / %d\n", model.rowCount(), surfaces.rowCount());
        return 1;
    }
    auto curve = [&](int index) {
        return dynamic_cast<Analitza::PlaneCurve *>(
            model.index(index, 0).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>());
    };
    for (int i = 0; i < model.rowCount(); ++i) {
        curve(i)->update(QRectF(-5, -5, 10, 10));
    }
    QVector<int> updates(5);
    QVector<int> surfaceUpdates(2);
    QElapsedTimer transition;
    double circleLatency = -1;
    double surfaceLatency = -1;
    double surfaceBuild = 0;
    bool validSurface = true;
    QObject::connect(&model, &QAbstractItemModel::dataChanged, [&](const QModelIndex &first, const QModelIndex &last) {
        for (int i = first.row(); i <= last.row(); ++i) {
            ++updates[i];
            curve(i)->update(QRectF(-5, -5, 10, 10));
            if (i == 0) {
                circleLatency = transition.nsecsElapsed() / 1e6;
            }
        }
    });
    QObject::connect(
        &surfaces, &QAbstractItemModel::dataChanged, [&](const QModelIndex &first, const QModelIndex &last) {
            for (int i = first.row(); i <= last.row(); ++i) {
                ++surfaceUpdates[i];
                auto *surface = dynamic_cast<Analitza::Surface *>(
                    surfaces.index(i, 0).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>());
                QElapsedTimer meshTimer;
                meshTimer.start();
                surface->update(QVector3D(), QVector3D());
                if (i == 0) {
                    surfaceBuild = meshTimer.nsecsElapsed() / 1e6;
                    surfaceLatency = transition.nsecsElapsed() / 1e6;
                    validSurface &= !surface->vertices().isEmpty();
                    for (const auto &point : surface->vertices()) {
                        validSurface &= std::abs(point.z() - std::cos(point.x()) * std::sin(point.x())
                                            - parameters->values().value(QStringLiteral("a")).value)
                            < 1e-4;
                    }
                }
            }
        });
    transition.start();
    // Several input events within a frame must use the latest integer once.
    parameters->setValue(QStringLiteral("a"), 2);
    parameters->setValue(QStringLiteral("a"), 4);
    parameters->setValue(QStringLiteral("a"), 3);
    pump(150);
    std::printf("TIMING: circle value-to-geometry %.3f ms; 2D rebuilds %d,%d,%d,%d,%d; 3D rebuilds %d,%d\n",
        circleLatency, updates[0], updates[1], updates[2], updates[3], updates[4], surfaceUpdates[0],
        surfaceUpdates[1]);
    std::printf("TIMING: 3D value-to-geometry %.3f ms; surface generation %.3f ms\n", surfaceLatency, surfaceBuild);
    if (baseline) {
        return 0;
    }
    if (updates != QVector<int> { 1, 0, 0, 1, 1 } || surfaceUpdates != QVector<int> { 1, 0 } || !validSurface) {
        std::fprintf(stderr, "FAIL: only dependent expressions, transitive functions and ranges must rebuild\n");
        return 2;
    }
    double value = 0;
    if (!curve(3)->evaluateScalar(1, value) || std::abs(value - 3) > 1e-12
        || curve(4)->interval(QStringLiteral("x")).second != 3) {
        return 3;
    }
    updates.fill(0);
    surfaceUpdates.fill(0);
    // Bounds and steps alone do not change any function values.
    parameters->setRange(QStringLiteral("a"), -5, 5, 0.5);
    parameters->setValue(QStringLiteral("a"), 3.1);
    pump(100);
    if (updates != QVector<int>(5) || surfaceUpdates != QVector<int>(2)) {
        return 4;
    }
    parameters->setValue(QStringLiteral("b"), 2);
    pump(100);
    if (updates != QVector<int> { 0, 1, 0, 0, 0 } || surfaceUpdates != QVector<int>(2)) {
        return 5;
    }
    updates.fill(0);
    surfaceUpdates.fill(0);
    parameters->setRange(QStringLiteral("a"), -1, 1, 0.5);
    pump(100);
    if (updates != QVector<int> { 1, 0, 0, 1, 1 } || surfaceUpdates != QVector<int> { 1, 0 }) {
        return 7;
    }
    parameters->setRange(QStringLiteral("a"), -5, 5, 1);
    parameters->setValue(QStringLiteral("a"), 1.25, 3);
    pump(100);
    auto parameter = parameters->values().value(QStringLiteral("a"));
    if (std::abs(parameter.value - 1.25) > 1e-12 || parameter.stepForDimension(2) != 1
        || parameter.stepForDimension(3) != 0.01) {
        return 8;
    }
    parameters->setRange(QStringLiteral("a"), -5, 5, 1, 2);
    if (std::abs(parameters->values().value(QStringLiteral("a")).value - 1.25) > 1e-12) {
        return 9;
    }
    parameters->setValue(QStringLiteral("a"), 2.347, 3);
    pump(100);
    if (std::abs(parameters->values().value(QStringLiteral("a")).value - 2.35) > 1e-12 || !validSurface) {
        return 10;
    }
    // A shadowed lambda parameter is not a dependency on the global slider.
    variables->modify(QStringLiteral("g"), Analitza::Expression(QStringLiteral("a->a^2")));
    auto local = row(QStringLiteral("x->g(x)"));
    list.restoreState({ definition(QStringLiteral("a")), definition(QStringLiteral("b")), local });
    pump(300);
    bool localRebuilt = false;
    auto localConnection = QObject::connect(&model, &QAbstractItemModel::dataChanged, [&] {
        localRebuilt = true;
    });
    parameters->setValue(QStringLiteral("a"), 2);
    pump(100);
    QObject::disconnect(localConnection);
    if (localRebuilt) {
        return 6;
    }
    parameters->define(QStringLiteral("a"), 28);
    pump(100);
    if (!validSurface) {
        return 11;
    }
    puts("PASS: separate 2D/3D steps preserve shared fractional values and build the 3D surface at a=28");
    puts("PASS: parameter updates coalesce, preserve unrelated plots and respect transitive dependencies, ranges and "
         "local arguments");
    return 0;
}
