#include "formulalist.h"
#include "kalgebra.h"
#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <analitzagui/plotsview2d.h>
#include <analitzagui/plotsview3d_es.h>
#include <analitzaplot/plotsmodel.h>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    KAlgebra window;
    window.resize(1100, 800);
    window.show();
    auto wait = [&](auto condition) {
        QElapsedTimer timer;
        timer.start();
        while (!condition() && timer.elapsed() < 15000) {
            app.processEvents();
            QThread::msleep(10);
        }
        return condition();
    };
    auto fail = [](const char *message) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    };
    auto *list2d = window.findChild<FormulaList *>(QStringLiteral("formula_list"));
    auto *browser = list2d->findChild<QWebEngineView *>();
    auto js = [&](const QString &source) {
        QVariant result;
        bool done = false;
        browser->page()->runJavaScript(source, [&](const QVariant &value) {
            result = value;
            done = true;
        });
        if (!wait([&] {
                return done;
            })) {
            std::abort();
        }
        return result;
    };
    if (!wait([&] {
            return js(QStringLiteral("typeof window.formulaList !== 'undefined' && rows.size > 0")).toBool();
        })) {
        return fail("editor did not load");
    }
    auto capture = [&](FormulaList *list) {
        QJsonArray rows;
        bool done = false;
        list->captureState([&](QJsonArray state) {
            rows = state;
            done = true;
        });
        if (!wait([&] {
                return done;
            })) {
            std::abort();
        }
        return rows;
    };
    auto row = [](const QString &source, const QString &color, bool text = false) {
        return QJsonObject { { QStringLiteral("source"), source }, { QStringLiteral("color"), color },
            { QStringLiteral("textMode"), text }, { QStringLiteral("valid"), !source.isEmpty() },
            { QStringLiteral("hasContent"), !source.isEmpty() }, { QStringLiteral("visible"), true },
            { QStringLiteral("range"), false }, { QStringLiteral("from"), QStringLiteral("0") },
            { QStringLiteral("to"), QStringLiteral("2*pi") } };
    };
    QTemporaryDir temp;
    auto write = [&](const QString &name, const QJsonObject &document) {
        const auto path = temp.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            std::abort();
        }
        file.write(QJsonDocument(document).toJson());
        return path;
    };
    auto parameter = row(QStringLiteral("a = 2"), QStringLiteral("#e74c3c"));
    parameter[QStringLiteral("parameterName")] = QStringLiteral("a");
    auto function = row(QStringLiteral("a*x"), QStringLiteral("#123456"));
    function[QStringLiteral("visible")] = false;
    function[QStringLiteral("latex")] = QStringLiteral("a x");
    auto circle = row(QStringLiteral("t->vector {cos(t),sin(t)}"), QStringLiteral("#00ff00"), true);
    circle[QStringLiteral("range")] = true;
    circle[QStringLiteral("filled")] = true;
    QJsonObject graph2d { { QStringLiteral("format"), QStringLiteral("kalgebra-plus-graph") },
        { QStringLiteral("version"), 1 }, { QStringLiteral("dimension"), 2 },
        { QStringLiteral("rows"),
            QJsonArray { function, parameter, circle, row(QString(), QStringLiteral("#ffffff")) } },
        { QStringLiteral("parameters"),
            QJsonObject { { QStringLiteral("a"),
                QJsonObject { { QStringLiteral("value"), 2 }, { QStringLiteral("minimum"), -4 },
                    { QStringLiteral("maximum"), 6 }, { QStringLiteral("step"), 0.25 } } } } },
        { QStringLiteral("view"),
            QJsonObject { { QStringLiteral("viewport"), QJsonArray { -4, 4, 8, -8 } },
                { QStringLiteral("grid"), false }, { QStringLiteral("labels"), 0 },
                { QStringLiteral("resolution"), 1664 }, { QStringLiteral("keepAspect"), true } } } };
    QString error;
    if (!window.openGraphFile(write(QStringLiteral("input2d.kalgebra"), graph2d), &error)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return fail("valid 2D file rejected");
    }
    if (window.findChild<QAction *>(QStringLiteral("show_grid"))->isChecked()) {
        return fail("loaded grid action must match hidden grid");
    }
    auto *corner = window.findChild<QTabWidget *>(QStringLiteral("graph_tabs"))->cornerWidget();
    auto *openButton = corner->findChild<QToolButton *>(QStringLiteral("open_graph_action"));
    auto *saveButton = corner->findChild<QToolButton *>(QStringLiteral("save_graph_action"));
    auto *fullButton = corner->findChild<QToolButton *>(QStringLiteral("graph_fullscreen_button"));
    if (!openButton || !saveButton || !fullButton || openButton->x() >= fullButton->x()
        || saveButton->x() >= fullButton->x()) {
        return fail("Open and Save must sit to the left of fullscreen");
    }
    auto state = capture(list2d);
    if (state.size() != 4 || state[0].toObject()[QStringLiteral("color")] != QStringLiteral("#123456")
        || state[0].toObject()[QStringLiteral("visible")].toBool()
        || !state[2].toObject()[QStringLiteral("filled")].toBool()) {
        return fail("2D row metadata lost");
    }
    // Capture must read the live visual field, even before its next WebChannel edit arrives.
    js(QStringLiteral("[...rows.values()][0].field.setValue('x^{3}+7',{silenceNotifications:true})"));
    const auto expectedLatex = js(QStringLiteral("[...rows.values()][0].field.value")).toString();
    auto save = [&](const QString &path, int dimension) {
        bool done = false;
        bool success = false;
        window.saveGraphFile(path, dimension, [&](bool ok, const QString &message) {
            success = ok;
            error = message;
            done = true;
        });
        return wait([&] {
            return done;
        }) && success;
    };
    const auto saved2d = temp.filePath(QStringLiteral("saved2d.kalgebra"));
    if (!save(saved2d, 2)) {
        return fail("2D save failed");
    }
    QFile savedFile(saved2d);
    savedFile.open(QIODevice::ReadOnly);
    const auto saved = QJsonDocument::fromJson(savedFile.readAll()).object();
    const auto savedRows = saved[QStringLiteral("rows")].toArray();
    if (saved[QStringLiteral("view")].toObject()[QStringLiteral("resolution")].toInt() != 1664
        || window.findChild<QAction *>(QStringLiteral("show_axis_labels"))->isChecked()
        || !window.findChild<QAction *>(QStringLiteral("resolution_1664"))->isChecked()) {
        return fail("view settings and menu checkmarks must round-trip");
    }
    if (!savedRows[0].toObject()[QStringLiteral("source")].toString().contains(QLatin1Char('7'))
        || savedRows[0].toObject()[QStringLiteral("latex")] != expectedLatex) {
        return fail("last visual edit not saved");
    }
    auto surface = row(
        QStringLiteral("(u,v)->vector {cos(2*u)*sin(v),sin(2*u)*sin(v),1+cos(v)}"), QStringLiteral("#ffb300"), true);
    surface[QStringLiteral("range")] = true;
    surface[QStringLiteral("to")] = QStringLiteral("pi");
    QJsonObject graph3d { { QStringLiteral("format"), QStringLiteral("kalgebra-plus-graph") },
        { QStringLiteral("version"), 1 }, { QStringLiteral("dimension"), 3 },
        { QStringLiteral("rows"), QJsonArray { surface } },
        { QStringLiteral("parameters"),
            QJsonObject { { QStringLiteral("a"),
                QJsonObject { { QStringLiteral("value"), 1.23 }, { QStringLiteral("minimum"), -4 },
                    { QStringLiteral("maximum"), 6 }, { QStringLiteral("step"), 0.01 } } } } },
        { QStringLiteral("view"),
            QJsonObject { { QStringLiteral("rotation"), QJsonArray { -60, 0, -135 } },
                { QStringLiteral("center"), QJsonArray { 0, 0, 2 } }, { QStringLiteral("fieldOfView"), 25 },
                { QStringLiteral("planeDepth"), 0 } } } };
    auto *model2d = window.findChild<Analitza::PlotsModel *>(QStringLiteral("main_functions"));
    auto *model3d = window.findChild<Analitza::PlotsModel *>(QStringLiteral("main_functions3d"));
    const auto before2d = model2d->rowCount();
    window.hide(); // Offscreen Qt has no OpenGL widget support; these checks inspect state and events.
    if (!window.openGraphFile(write(QStringLiteral("input3d.kalgebra"), graph3d), &error)) {
        return fail("valid 3D file rejected");
    }
    if (model2d->rowCount() != before2d || model3d->rowCount() != 1) {
        return fail("opening 3D replaced the 2D graph");
    }
    auto *graph = window.findChild<Analitza::PlotsView3DES *>();
    if (graph->rotationAngles() != QVector3D(-60, 0, -135) || graph->fieldOfView() != 25
        || graph->referencePlaneDepth() != 0 || graph->viewCenter() != QVector3D(0, 0, 2)) {
        return fail("3D view not restored");
    }
    if (!save(temp.filePath(QStringLiteral("saved3d.kalgebra")), 3)) {
        return fail("3D save failed");
    }
    auto parameterState = [&](const QString &filePath) {
        QFile file(filePath);
        file.open(QIODevice::ReadOnly);
        return QJsonDocument::fromJson(file.readAll())
            .object()
            .value(QStringLiteral("parameters"))
            .toObject()
            .value(QStringLiteral("a"))
            .toObject();
    };
    const auto saved3dParameter = parameterState(temp.filePath(QStringLiteral("saved3d.kalgebra")));
    const auto paired2d = temp.filePath(QStringLiteral("paired2d.kalgebra"));
    if (!save(paired2d, 2)) {
        return fail("paired 2D save failed");
    }
    const auto saved2dParameter = parameterState(paired2d);
    if (saved3dParameter.value(QStringLiteral("step")).toDouble() != 0.01
        || saved2dParameter.value(QStringLiteral("step")).toDouble() != 0.25
        || saved2dParameter.value(QStringLiteral("value")).toDouble() != 1.23 || !window.openGraphFile(paired2d, &error)
        || !save(temp.filePath(QStringLiteral("paired2d-reopened.kalgebra")), 2)
        || parameterState(temp.filePath(QStringLiteral("paired2d-reopened.kalgebra")))
                .value(QStringLiteral("value"))
                .toDouble()
            != 1.23) {
        return fail("documents must preserve each editor's step without snapping the shared fractional value");
    }
    auto legacy3d = graph3d;
    auto legacyView = legacy3d.value(QStringLiteral("view")).toObject();
    legacyView.remove(QStringLiteral("center"));
    legacy3d[QStringLiteral("view")] = legacyView;
    if (!window.openGraphFile(write(QStringLiteral("legacy3d.kalgebra"), legacy3d), &error)
        || !graph->viewCenter().isNull()
        || !window.openGraphFile(temp.filePath(QStringLiteral("saved3d.kalgebra")), &error)
        || graph->viewCenter() != QVector3D(0, 0, 2)) {
        return fail("3D center must round-trip and default to zero in older files");
    }
    graph->rotate(10, 5);
    if (graph->viewCenter() != QVector3D(0, 0, 2)) {
        return fail("rotation must preserve the saved 3D center");
    }
    graph->setViewport(QRectF(0, 0, 600, 500));
    const auto beforePinch = graph->fieldOfView();
    QNativeGestureEvent pinch(Qt::ZoomNativeGesture, QPointingDevice::primaryPointingDevice(), 2, QPointF(100, 100),
        QPointF(100, 100), QPointF(100, 100), 0.2, QPointF());
    QApplication::sendEvent(graph, &pinch);
    if (!pinch.isAccepted() || graph->fieldOfView() >= beforePinch) {
        return fail("3D pinch must zoom in");
    }
    const auto beforeWheel = graph->fieldOfView();
    QWheelEvent wheel(QPointF(100, 100), QPointF(100, 100), QPoint(0, 20), QPoint(), Qt::NoButton, Qt::NoModifier,
        Qt::ScrollUpdate, false);
    QApplication::sendEvent(graph, &wheel);
    if (!wheel.isAccepted() || graph->fieldOfView() >= beforeWheel) {
        return fail("3D pixel scrolling must zoom in");
    }
    if (!window.openGraphFile(saved2d, &error) || model3d->rowCount() != 1) {
        return fail("opening 2D replaced the 3D graph");
    }
    state = capture(list2d);
    if (state.size() != 4 || state[0].toObject()[QStringLiteral("latex")] != expectedLatex) {
        return fail("2D reopen lost visual state");
    }
    auto corrupt = graph2d;
    corrupt[QStringLiteral("version")] = 999;
    const int rowCount = model2d->rowCount();
    if (window.openGraphFile(write(QStringLiteral("corrupt.kalgebra"), corrupt), &error)
        || model2d->rowCount() != rowCount) {
        return fail("bad files must leave current data intact");
    }
    window.show();
    auto *canvas = window.findChild<Analitza::PlotsView2D *>();
    if (!wait([&] {
            const auto image = canvas->grab().toImage();
            const auto pixel = image.pixelColor(image.width() / 2, image.height() / 2);
            return pixel.green() > 200 && pixel.red() < 50 && pixel.blue() < 50;
        })) {
        return fail("a closed 2D curve must fill its interior");
    }
    std::puts("PASS: separate 2D/3D round trips, live LaTeX, colors, empty rows, fill, sliders, view state, "
              "corrupt-file rejection, pinch and pixel zoom");
    return 0;
}
