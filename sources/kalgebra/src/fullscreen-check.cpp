#include "kalgebra.h"
#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QMenuBar>
#include <QOpenGLContext>
#include <QPointer>
#include <QStatusBar>
#include <QTabWidget>
#include <QThread>
#include <QToolButton>
#include <analitza/expression.h>
#include <analitzagui/plotsview3d_es.h>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kalgebra-fullscreen-check"));
    KAlgebra window;
    window.setWindowTitle(QStringLiteral("KAlgebra+ — fullscreen regression check"));
    window.resize(900, 600);
    window.show();
    auto wait = [&](auto condition) {
        QElapsedTimer timer;
        timer.start();
        while (!condition() && timer.elapsed() < 10000) {
            app.processEvents();
            QThread::msleep(10);
        }
        return condition();
    };
    auto settle = [&] {
        QElapsedTimer timer;
        timer.start();
        wait([&] {
            return timer.elapsed() > 250;
        });
    };
    settle();
    window.add3D(Analitza::Expression(QStringLiteral("x^2+y^2")));
    Analitza::PlotsView3DES *graph = nullptr;
    for (auto *widget : QApplication::allWidgets()) {
        if (auto *candidate = qobject_cast<Analitza::PlotsView3DES *>(widget)) {
            graph = candidate;
            break;
        }
    }
    if (!graph || !wait([&] {
            return graph->isValid();
        })) {
        std::fputs("FAIL: this test requires a working OpenGL display\n", stderr);
        return 1;
    }
    settle();
    if (graph->grabFramebuffer().isNull()) {
        return 2;
    }
    window.showMaximized();
    settle();
    QPointer<QOpenGLContext> context = graph->context();
    auto *central = window.centralWidget();
    auto *tabs = qobject_cast<QTabWidget *>(central);
    auto *button = tabs->cornerWidget()->findChild<QToolButton *>(QStringLiteral("graph_fullscreen_button"));
    auto *toggle = button ? button->defaultAction() : nullptr;
    if (!toggle) {
        return 6;
    }
    const bool reproduceOnly = qEnvironmentVariableIsSet("KALGEBRA_REPRODUCE_FULLSCREEN");
    for (int round = 0; round < 3; ++round) {
        std::fprintf(stderr, "Entering fullscreen, round %d state=%d\n", round + 1, int(window.windowState()));
        const bool wasMaximized = window.isMaximized();
        const bool menuVisible = window.menuBar()->isVisible();
        const bool statusVisible = window.statusBar()->isVisible();
        toggle->trigger();
        settle();
        if (graph->grabFramebuffer().isNull()) {
            return 3;
        }
        if (!reproduceOnly
            && (!window.isFullScreen() || window.centralWidget() != central || !context
                || graph->context() != context)) {
            std::fputs("FAIL: fullscreen must preserve the window/widget tree and OpenGL context\n", stderr);
            return 4;
        }
        std::fprintf(stderr, "Leaving fullscreen, round %d\n", round + 1);
        if (!reproduceOnly
            && (window.menuBar()->isVisible() || window.statusBar()->isVisible() || !toggle->isChecked())) {
            return 7;
        }
        toggle->trigger();
        settle();
        if (graph->grabFramebuffer().isNull()) {
            return 5;
        }
        if (!reproduceOnly
            && (window.isMaximized() != wasMaximized || window.isFullScreen() || toggle->isChecked()
                || window.menuBar()->isVisible() != menuVisible || window.statusBar()->isVisible() != statusVisible)) {
            std::fprintf(stderr, "state=%d checked=%d menu=%d/%d status=%d/%d\n", int(window.windowState()),
                toggle->isChecked(), window.menuBar()->isVisible(), menuVisible, window.statusBar()->isVisible(),
                statusVisible);
            std::fputs("FAIL: leaving fullscreen must restore window state and chrome visibility\n", stderr);
            return 8;
        }
        window.menuBar()->hide();
    }
    if (!reproduceOnly) {
        toggle->trigger();
        settle();
        tabs->setCurrentIndex(1);
        settle();
        tabs->setCurrentIndex(2);
        settle();
        if (!context || graph->context() != context || graph->grabFramebuffer().isNull()) {
            return 9;
        }
        toggle->trigger();
        settle();
    }
    std::puts("PASS: rendered 3D survives repeated fullscreen transitions and switching 2D/3D; context, "
              "maximized state and chrome visibility are preserved");
    return 0;
}
