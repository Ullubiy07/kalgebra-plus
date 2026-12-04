#include "kalgebra.h"
#include <QApplication>
#include <QAction>
#include <QImage>
#include <cstdio>
#include <analitzagui/plotsview2d.h>
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kalgebra-grid-check"));
    KAlgebra window;
    window.resize(900,600);
    window.show();
    app.processEvents();
    auto *grid=window.findChild<QAction *>(QStringLiteral("show_grid"));
    auto *labels=window.findChild<QAction *>(QStringLiteral("show_axis_labels"));
    auto *view=window.findChild<Analitza::PlotsView2D *>(QStringLiteral("main_plot2d"));
    if(!grid || !labels || !view) return 1;
    if(!grid->isChecked() || !view->showGrid() || labels->isChecked() || view->ticksShown()) return 2;
    if(!view->actions().contains(grid) || !view->actions().contains(labels)) return 3;
    auto image=[&] { app.processEvents(); return view->grab().toImage(); };
    for(int round=0; round<3; ++round) {
        auto old=image(); auto oldLabels=view->ticksShown();
        grid->trigger();
        if(grid->isChecked()!=view->showGrid() || oldLabels!=view->ticksShown() || old==image()) return 4;
        old=image(); const bool oldGrid=view->showGrid();
        labels->trigger();
        if(labels->isChecked()!=bool(view->ticksShown()) || view->showGrid()!=oldGrid || old==image()) return 5;
        old=image(); oldLabels=view->ticksShown();
        grid->trigger();
        if(grid->isChecked()!=view->showGrid() || oldLabels!=view->ticksShown() || old==image()) return 6;
        old=image(); labels->trigger();
        if(labels->isChecked()!=bool(view->ticksShown()) || old==image()) return 7;
    }
    puts("PASS: actual Grid and Axis Labels actions toggle rendered lines and numbers independently across repeated clicks; both are in the context menu");
    return 0;
}
