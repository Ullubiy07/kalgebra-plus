#include <QApplication>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QTabWidget>
#include <QWheelEvent>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/plotsmodel.h>
#include <cstdio>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Analitza::PlotsModel model;
    QTabWidget tabs;
    tabs.addTab(new QWidget(&tabs), "Calculator");
    Analitza::PlotsView2D view(&tabs);
    tabs.addTab(&view, "2D");
    tabs.resize(800, 600);
    tabs.show();
    view.setModel(&model);
    view.resize(600, 400);
    view.show();
    app.processEvents();
    if (qEnvironmentVariableIsSet("KALGEBRA_START_2D") && tabs.currentWidget() != &view) {
        return 4;
    }
    auto send = [&](QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons,
                    Qt::KeyboardModifiers mods) {
        QMouseEvent e(type, pos, pos, button, buttons, mods);
        QApplication::sendEvent(&view, &e);
    };
    auto check = [&](Qt::MouseButton button, Qt::KeyboardModifiers mods, bool pan) {
        view.resetViewport();
        const auto before = view.currentViewport();
        send(QEvent::MouseButtonPress, { 200, 150 }, button, button, mods);
        send(QEvent::MouseMove, { 260, 200 }, Qt::NoButton, button, mods);
        const auto during = view.currentViewport();
        const bool dragCursorOk = view.cursor().shape() == (pan ? Qt::ClosedHandCursor : Qt::CrossCursor);
        send(QEvent::MouseButtonRelease, { 260, 200 }, button, Qt::NoButton, mods);
        const auto after = view.currentViewport();
        if (!dragCursorOk || view.cursor().shape() != Qt::OpenHandCursor) {
            return false;
        }
        return pan ? (during != before && during.size() == before.size())
                   : (during == before && after.width() < before.width());
    };
    if (!check(Qt::LeftButton, Qt::NoModifier, true)) {
        return 1;
    }
    if (!check(Qt::LeftButton, Qt::ControlModifier, false)) {
        return 2;
    }
    if (!check(Qt::MiddleButton, Qt::NoModifier, true)) {
        return 3;
    }
    puts("PASS: mouse actions and open/closed hand and selection cross cursors");
    auto wheel = [&](QPoint pixels, QPoint angle) {
        QWheelEvent event(
            { 200, 150 }, { 200, 150 }, pixels, angle, Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
        QApplication::sendEvent(&view, &event);
    };
    view.resetViewport();
    auto width = view.currentViewport().width();
    wheel({ 0, 2 }, { });
    if (view.currentViewport().width() >= width) {
        return 5;
    }
    width = view.currentViewport().width();
    wheel({ }, { 0, 10 });
    if (view.currentViewport().width() >= width) {
        return 6;
    }
    width = view.currentViewport().width();
    wheel({ }, { 0, 120 });
    if (view.currentViewport().width() >= width) {
        return 7;
    }
    auto pinch = [&](qreal value) {
        QNativeGestureEvent event(Qt::ZoomNativeGesture, QPointingDevice::primaryPointingDevice(), 2, { 200, 150 },
            { 200, 150 }, { 200, 150 }, value, { });
        QApplication::sendEvent(&view, &event);
    };
    width = view.currentViewport().width();
    pinch(0.1);
    if (view.currentViewport().width() >= width) {
        return 8;
    }
    width = view.currentViewport().width();
    pinch(-0.1);
    if (view.currentViewport().width() <= width) {
        return 9;
    }
    puts("PASS: pixel and fractional wheel scrolling and native touchpad pinch zoom in both directions");
}
