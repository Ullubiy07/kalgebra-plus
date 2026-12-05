#include "formulainput.h"
#include "formulalist.h"
#include "functionedit.h"
#include "kalgebra.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QImage>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QThread>
#include <QToolButton>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <analitza/variables.h>
#include <analitzagui/expressionedit.h>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsmodel.h>
#include <cstdio>
#include <memory>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kalgebra-grid-check"));
    KAlgebra window;
    window.resize(900, 600);
    window.show();
    app.processEvents();
    auto *grid = window.findChild<QAction *>(QStringLiteral("show_grid"));
    auto *labels = window.findChild<QAction *>(QStringLiteral("show_axis_labels"));
    auto *view = window.findChild<Analitza::PlotsView2D *>(QStringLiteral("main_plot2d"));
    if (!grid || !labels || !view) {
        return 1;
    }
    if (!grid->isChecked() || !view->showGrid() || labels->isChecked() || view->ticksShown()) {
        return 2;
    }
    if (!view->actions().contains(grid) || !view->actions().contains(labels)) {
        return 3;
    }
    auto image = [&] {
        app.processEvents();
        return view->grab().toImage();
    };
    for (int round = 0; round < 3; ++round) {
        auto old = image();
        auto oldLabels = view->ticksShown();
        grid->trigger();
        if (grid->isChecked() != view->showGrid() || oldLabels != view->ticksShown() || old == image()) {
            return 4;
        }
        old = image();
        const bool oldGrid = view->showGrid();
        labels->trigger();
        if (labels->isChecked() != bool(view->ticksShown()) || view->showGrid() != oldGrid || old == image()) {
            return 5;
        }
        old = image();
        oldLabels = view->ticksShown();
        grid->trigger();
        if (grid->isChecked() != view->showGrid() || oldLabels != view->ticksShown() || old == image()) {
            return 6;
        }
        old = image();
        labels->trigger();
        if (labels->isChecked() != bool(view->ticksShown()) || old == image()) {
            return 7;
        }
    }
    puts("PASS: actual Grid and Axis Labels actions toggle rendered lines and numbers independently across repeated "
         "clicks; both are in the context menu");
    FunctionEdit editor;
    editor.setVariables(QSharedPointer<Analitza::Variables>::create());
    auto *tabs = editor.findChild<QTabWidget *>(QStringLiteral("function_input_modes"));
    auto *from = editor.findChild<Analitza::ExpressionEdit *>(QStringLiteral("function_from"));
    auto *to = editor.findChild<Analitza::ExpressionEdit *>(QStringLiteral("function_to"));
    auto *apply = editor.findChild<QPushButton *>(QStringLiteral("function_apply"));
    if (!tabs || !from || !to || !apply) {
        return 8;
    }
    tabs->setCurrentIndex(1);
    editor.setFunction(QStringLiteral("1-x"));
    const QList<QPair<double, double>> ranges = { { 0, 2 }, { -3, -1 } };
    for (const auto &range : ranges) {
        from->setText(QString::number(range.first));
        to->setText(QString::number(range.second));
        if (!apply->isEnabled()) {
            return 9;
        }
        std::unique_ptr<Analitza::PlaneCurve> curve(editor.createFunction());
        if (!curve->hasIntervals() || curve->interval(QStringLiteral("x")) != range) {
            return 10;
        }
        curve->update(QRectF(-10, 10, 20, -20));
        const auto points = curve->points();
        if (points.isEmpty()) {
            return 11;
        }
        for (const auto &point : points) {
            if (point.x() < range.first - 1e-8 || point.x() > range.second + 1e-8) {
                return 12;
            }
        }
    }
    from->setText(QStringLiteral("3"));
    to->setText(QStringLiteral("1"));
    if (apply->isEnabled()) {
        return 13;
    }
    to->setText(QStringLiteral("4"));
    if (!apply->isEnabled()) {
        return 14;
    }
    to->setText(QStringLiteral("invalid("));
    if (apply->isEnabled()) {
        return 15;
    }
    puts("PASS: From/To restrict actual curve samples; reversed and invalid bounds disable OK");
    auto *list = window.findChild<FormulaList *>(QStringLiteral("formula_list"));
    auto *model = window.findChild<Analitza::PlotsModel *>(QStringLiteral("main_functions"));
    if (!list || !model) {
        return 16;
    }
    for (auto *tab : window.findChildren<QTabWidget *>()) {
        if (tab->indexOf(list) >= 0 && tab->currentWidget() != list) {
            return 35;
        }
    }
    app.processEvents();
    auto wait = [&](auto condition) {
        QElapsedTimer time;
        time.start();
        while (!condition() && time.elapsed() < 10000) {
            app.processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QThread::msleep(10);
        }
        return condition();
    };
    auto inputs = list->findChildren<FormulaInput *>();
    if (inputs.size() != 1) {
        return 17;
    }
    inputs.first()->setExpression(QStringLiteral("x"));
    if (!wait([&] {
            return model->rowCount() == 1 && list->findChildren<FormulaInput *>().size() == 2;
        })) {
        return 18;
    }
    inputs.first()->setExpression(QStringLiteral("x^2"));
    if (!wait([&] {
            return model->index(0, 1).data().toString().contains(QLatin1Char('^'));
        })) {
        return 19;
    }
    const auto previous = model->index(0, 1).data().toString();
    inputs.first()->inputChanged(QString(), QStringLiteral("Incomplete formula"));
    app.processEvents();
    if (model->index(0, 1).data().toString() != previous) {
        return 20;
    }
    inputs.first()->setExpression(QString());
    if (!wait([&] {
            return model->rowCount() == 0 && list->findChildren<FormulaInput *>().size() == 1;
        })) {
        return 21;
    }
    puts("PASS: inline formulas update the model, append one empty row, retain the last valid graph on errors and "
         "remove cleared graphs");
    editor.setName(QStringLiteral("external"));
    from->setText(QStringLiteral("0"));
    to->setText(QStringLiteral("2"));
    model->addPlot(editor.createFunction());
    auto *imported = list->findChild<QWidget *>(QStringLiteral("formula_row_external"));
    if (!imported) {
        return 22;
    }
    auto *range = imported->findChild<QAction *>(QStringLiteral("row_range"));
    auto *upper = imported->findChild<QLineEdit *>(QStringLiteral("row_to"));
    if (!range || !range->isChecked() || !upper || upper->text() != QStringLiteral("2")) {
        return 23;
    }
    puts("PASS: externally added functions retain their range in inline rows");
    inputs = list->findChildren<FormulaInput *>();
    if (inputs.size() != 2 || !wait([&] {
            return inputs[0]->isReady() && inputs[1]->isReady();
        })) {
        return 24;
    }
    auto *functions = list->findChild<QComboBox *>(QStringLiteral("shared_functions"));
    if (!functions) {
        return 25;
    }
    QString first, second;
    QObject::connect(inputs[0], &FormulaInput::expressionEdited, [&](const QString &s) {
        first = s;
    });
    QObject::connect(inputs[1], &FormulaInput::expressionEdited, [&](const QString &s) {
        second = s;
    });
    inputs[0]->setExpression(QStringLiteral("x"));
    inputs[1]->setExpression(QStringLiteral("x^2"));
    if (!wait([&] {
            return first == QStringLiteral("x") && second == QStringLiteral("(x^2)");
        })) {
        return 26;
    }
    const auto other = second;
    auto *page = inputs[0]->findChild<QWebEngineView *>()->page();
    bool focused = false;
    QObject::connect(inputs[0], &FormulaInput::focused, [&] {
        focused = true;
    });
    inputs[0]->focusEditor();
    bool selected = false;
    page->runJavaScript(QStringLiteral("field.focus();field.executeCommand('selectAll');"), [&](const QVariant &) {
        selected = true;
    });
    if (!wait([&] {
            return focused && selected;
        })) {
        return 27;
    }
    functions->setCurrentIndex(functions->findText(QStringLiteral("sin")));
    QMetaObject::invokeMethod(functions, "activated", Qt::DirectConnection, Q_ARG(int, functions->currentIndex()));
    if (!wait([&] {
            return first == QStringLiteral("sin(x)");
        })
        || second != other) {
        std::fprintf(stderr, "TOOLBAR: first=%s second=%s before=%s\n", qPrintable(first), qPrintable(second),
            qPrintable(other));
        return 28;
    }
    window.grab().save(QStringLiteral("/run/build/kalgebra/compact-list.png"));
    if (inputs[0]->height() > 125) {
        return 29;
    }
    bool compactChecked = false, compactValid = false;
    page->runJavaScript(QStringLiteral("document.body.classList.contains('compact') && "
                                       "getComputedStyle(document.querySelector('.tools')).display==='none' && "
                                       "!document.querySelector('.examples')"),
        [&](const QVariant &result) {
            compactValid = result.toBool();
            compactChecked = true;
        });
    if (!wait([&] {
            return compactChecked;
        })
        || !compactValid) {
        return 30;
    }
    window.grab().save(QStringLiteral("/run/build/kalgebra/compact-list.png"));
    puts("PASS: compact rows hide local tools/examples, fit their content and shared tools target the focused formula "
         "only");
    if (!wait([&] {
            return model->rowCount() == 2 && list->findChildren<FormulaInput *>().size() == 3;
        })) {
        return 36;
    }
    inputs = list->findChildren<FormulaInput *>();
    auto *last = inputs.last();
    if (!wait([&] {
            return last->isReady();
        })) {
        return 37;
    }
    const int count = inputs.size();
    auto key = [&](FormulaInput *input, const QString &name) {
        input->findChild<QWebEngineView *>()->page()->runJavaScript(
            QStringLiteral("field.dispatchEvent(new KeyboardEvent('keydown',{key:'%1',bubbles:true,cancelable:true}));")
                .arg(name));
    };
    key(last, QStringLiteral("ArrowDown"));
    if (!wait([&] {
            return list->findChildren<FormulaInput *>().size() == count + 1;
        })) {
        return 31;
    }
    auto *created = list->findChildren<FormulaInput *>().last();
    if (!wait([&] {
            return created->isReady();
        })) {
        return 32;
    }
    bool wentUp = false;
    QObject::connect(last, &FormulaInput::focused, [&] {
        wentUp = true;
    });
    key(created, QStringLiteral("ArrowUp"));
    if (!wait([&] {
            return wentUp;
        })) {
        return 33;
    }
    bool wentDown = false;
    QObject::connect(created, &FormulaInput::focused, [&] {
        wentDown = true;
    });
    key(last, QStringLiteral("ArrowDown"));
    if (!wait([&] {
            return wentDown;
        })
        || list->findChildren<FormulaInput *>().size() != count + 1) {
        return 34;
    }
    puts("PASS: arrows navigate between formula rows and Down appends a row only at the end");
    QElapsedTimer settle;
    settle.start();
    wait([&] {
        return settle.elapsed() > 150;
    });
    bool oldChecked = false, newChecked = false, oldBlurred = false, newFocused = false;
    last->findChild<QWebEngineView *>()->page()->runJavaScript(
        QStringLiteral("!field.hasFocus()"), [&](const QVariant &v) {
            oldBlurred = v.toBool();
            oldChecked = true;
        });
    created->findChild<QWebEngineView *>()->page()->runJavaScript(
        QStringLiteral("field.hasFocus()"), [&](const QVariant &v) {
            newFocused = v.toBool();
            newChecked = true;
        });
    if (!wait([&] {
            return oldChecked && newChecked;
        })
        || !oldBlurred || !newFocused) {
        std::fprintf(stderr, "FOCUS: oldBlurred=%d newFocused=%d\n", oldBlurred, newFocused);
        return 38;
    }
    auto *createdRow = created->parentWidget()->parentWidget();
    auto *circle = createdRow->findChild<QPushButton *>(QStringLiteral("row_color"));
    auto *erase = createdRow->findChild<QAction *>(QStringLiteral("row_remove"));
    if (!circle || !circle->isHidden() || !erase) {
        return 39;
    }
    erase->trigger();
    if (!wait([&] {
            return list->findChildren<FormulaInput *>().size() == count;
        })) {
        return 40;
    }
    auto *add = list->findChild<QToolButton *>(QStringLiteral("add_formula_row"));
    if (!add) {
        return 41;
    }
    add->click();
    if (!wait([&] {
            return list->findChildren<FormulaInput *>().size() == count + 1;
        })) {
        return 42;
    }
    puts("PASS: only the current field keeps focus, empty rows hide their color circle, deletion creates no "
         "replacement and + restores an input");
    return 0;
}
