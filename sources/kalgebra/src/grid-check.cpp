#include "kalgebra.h"
#include "functionedit.h"
#include "formulalist.h"
#include "formulainput.h"
#include <QApplication>
#include <QAction>
#include <QImage>
#include <QTabWidget>
#include <QPushButton>
#include <QElapsedTimer>
#include <QThread>
#include <QCheckBox>
#include <QLineEdit>
#include <memory>
#include <analitzagui/expressionedit.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsmodel.h>
#include <analitza/variables.h>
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
    FunctionEdit editor;
    editor.setVariables(QSharedPointer<Analitza::Variables>::create());
    auto *tabs=editor.findChild<QTabWidget *>(QStringLiteral("function_input_modes"));
    auto *from=editor.findChild<Analitza::ExpressionEdit *>(QStringLiteral("function_from"));
    auto *to=editor.findChild<Analitza::ExpressionEdit *>(QStringLiteral("function_to"));
    auto *apply=editor.findChild<QPushButton *>(QStringLiteral("function_apply"));
    if(!tabs || !from || !to || !apply)return 8;
    tabs->setCurrentIndex(1);
    editor.setFunction(QStringLiteral("1-x"));
    const QList<QPair<double,double>> ranges={{0,2},{-3,-1}};
    for(const auto &range:ranges){
        from->setText(QString::number(range.first));
        to->setText(QString::number(range.second));
        if(!apply->isEnabled())return 9;
        std::unique_ptr<Analitza::PlaneCurve> curve(editor.createFunction());
        if(!curve->hasIntervals() || curve->interval(QStringLiteral("x"))!=range)return 10;
        curve->update(QRectF(-10,10,20,-20));
        const auto points=curve->points();
        if(points.isEmpty())return 11;
        for(const auto &point:points)
            if(point.x()<range.first-1e-8 || point.x()>range.second+1e-8)return 12;
    }
    from->setText(QStringLiteral("3"));
    to->setText(QStringLiteral("1"));
    if(apply->isEnabled())return 13;
    to->setText(QStringLiteral("4"));
    if(!apply->isEnabled())return 14;
    to->setText(QStringLiteral("invalid("));
    if(apply->isEnabled())return 15;
    puts("PASS: From/To restrict actual curve samples; reversed and invalid bounds disable OK");
    auto *list=window.findChild<FormulaList *>(QStringLiteral("formula_list"));
    auto *model=window.findChild<Analitza::PlotsModel *>(QStringLiteral("main_functions"));
    if(!list||!model)return 16;
    auto wait=[&](auto condition){QElapsedTimer time;time.start();while(!condition()&&time.elapsed()<10000){app.processEvents();QThread::msleep(10);}return condition();};
    auto inputs=list->findChildren<FormulaInput *>();
    if(inputs.size()!=1)return 17;
    inputs.first()->inputChanged(QStringLiteral("x"),QString());
    if(!wait([&]{return model->rowCount()==1&&list->findChildren<FormulaInput *>().size()==2;}))return 18;
    inputs.first()->inputChanged(QStringLiteral("x^2"),QString());
    if(!wait([&]{return model->index(0,1).data().toString().contains(QLatin1Char('^'));}))return 19;
    const auto previous=model->index(0,1).data().toString();
    inputs.first()->inputChanged(QString(),QStringLiteral("Incomplete formula"));
    app.processEvents();
    if(model->index(0,1).data().toString()!=previous)return 20;
    inputs.first()->inputChanged(QString(),QString());
    if(!wait([&]{return model->rowCount()==0&&list->findChildren<FormulaInput *>().size()==1;}))return 21;
    puts("PASS: inline formulas update the model, append one empty row, retain the last valid graph on errors and remove cleared graphs");
    editor.setName(QStringLiteral("external"));
    from->setText(QStringLiteral("0"));to->setText(QStringLiteral("2"));
    model->addPlot(editor.createFunction());
    auto *imported=list->findChild<QWidget *>(QStringLiteral("formula_row_external"));
    if(!imported)return 22;
    auto *range=imported->findChild<QCheckBox *>(QStringLiteral("row_range"));
    auto *upper=imported->findChild<QLineEdit *>(QStringLiteral("row_to"));
    if(!range||!range->isChecked()||!upper||upper->text()!=QStringLiteral("2"))return 23;
    puts("PASS: externally added functions retain their range in inline rows");
    return 0;
}
