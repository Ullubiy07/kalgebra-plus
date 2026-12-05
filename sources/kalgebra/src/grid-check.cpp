#include "formulainput.h"
#include "formulalist.h"
#include "functionedit.h"
#include "kalgebra.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <analitza/variables.h>
#include <analitzagui/expressionedit.h>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsmodel.h>
#include <cmath>
#include <cstdio>
#include <memory>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kalgebra-grid-check"));
    KAlgebra window;
    window.resize(900, 600);
    window.show();
    window.activateWindow();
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
    editor.setFunction(QStringLiteral("x^(1/2)"));
    std::unique_ptr<Analitza::PlaneCurve> root(editor.createFunction());
    // Disable the legacy editor's interval before testing the full domain.
    root->clearIntervals();
    root->update(QRectF(-4, 10, 8, -20));
    if (root->points().isEmpty()) {
        std::fprintf(stderr, "FAIL: square root lost its real branch\n");
        return 16;
    }
    for (const auto &point : root->points()) {
        if (point.x() < -1e-10 || !std::isfinite(point.y()) || std::abs(point.y() * point.y() - point.x()) > 1e-8) {
            std::fprintf(stderr, "FAIL: square root drew a non-real sample\n");
            return 17;
        }
    }
    root->update(QRectF(-4, 10, 3, -20));
    if (!root->points().isEmpty()) {
        std::fprintf(stderr, "FAIL: square root must be empty in a negative-only viewport\n");
        return 18;
    }
    root->update(QRectF(0, 10, 4, -20));
    if (root->points().isEmpty() || root->points().first() != QPointF(0, 0)) {
        std::fprintf(stderr, "FAIL: square root must retain its valid origin\n");
        return 19;
    }
    editor.setFunction(QStringLiteral("(x^2-1)^(1/2)"));
    std::unique_ptr<Analitza::PlaneCurve> splitRoot(editor.createFunction());
    splitRoot->clearIntervals();
    splitRoot->update(QRectF(-4, 10, 8, -20));
    bool crossedGap = false;
    for (int i = 1; i < splitRoot->points().size(); ++i) {
        const auto &previous = splitRoot->points()[i - 1];
        const auto &current = splitRoot->points()[i];
        if (previous.x() < 0 && current.x() > 0) {
            crossedGap = true;
            if (!splitRoot->jumps().contains(i)) {
                std::fprintf(stderr, "FAIL: root branches must not connect across an undefined interval\n");
                return 20;
            }
        }
        if (std::abs(current.x()) < 1 - 1e-10 || !std::isfinite(current.y())) {
            return 21;
        }
    }
    if (!crossedGap) {
        std::fprintf(stderr, "FAIL: both real branches must remain visible\n");
        return 22;
    }
    puts("PASS: square roots exclude negative arguments, retain zero and break lines across domain gaps");
    auto *list = window.findChild<FormulaList *>(QStringLiteral("formula_list"));
    auto *model = window.findChild<Analitza::PlotsModel *>(QStringLiteral("main_functions"));
    auto fail = [](const char *message) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    };
    if (!list || !model) {
        return fail("inline list or plot model is missing");
    }
    for (auto *tab : window.findChildren<QTabWidget *>()) {
        if (tab->indexOf(list) >= 0 && tab->currentWidget() != list) {
            return fail("List must open by default");
        }
        const int legacyIndex = tab->indexOf(window.findChild<FunctionEdit *>());
        if (legacyIndex >= 0 && tab->isTabVisible(legacyIndex)) {
            return fail("legacy Add tab must be hidden");
        }
    }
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
    auto settle = [&] {
        QElapsedTimer time;
        time.start();
        wait([&] {
            return time.elapsed() > 200;
        });
    };
    auto inputs = [&] {
        return list->findChildren<FormulaInput *>();
    };
    auto rowWidget = [](FormulaInput *input) {
        return input->parentWidget()->parentWidget();
    };
    auto pageFor = [](FormulaInput *input) {
        return input->findChild<QWebEngineView *>()->page();
    };
    auto key = [&](FormulaInput *input, const QString &name) {
        pageFor(input)->runJavaScript(QStringLiteral(
            "field.dispatchEvent(new KeyboardEvent('keydown',{key:'%1',code:'%1',bubbles:true,cancelable:true}));")
                .arg(name));
    };
    auto *add = list->findChild<QToolButton *>(QStringLiteral("add_formula_row"));
    if (add || inputs().size() != 1) {
        return fail("startup must provide one initial input without an Add button");
    }
    auto *first = inputs().first();
    first->setExpression(QStringLiteral("x"));
    if (!wait([&] {
            return model->rowCount() == 1;
        })
        || inputs().size() != 1) {
        return fail("editing must update the graph without appending an empty row");
    }
    first->setExpression(QStringLiteral("x^2"));
    if (!wait([&] {
            return model->index(0, 1).data().toString().contains(QLatin1Char('^'));
        })) {
        return fail("editing must update the existing graph");
    }
    const auto previous = model->index(0, 1).data().toString();
    first->inputChanged(QString(), QStringLiteral("Incomplete formula"));
    app.processEvents();
    if (model->index(0, 1).data().toString() != previous) {
        return fail("invalid input must preserve the last valid graph");
    }
    first->setExpression(QString());
    if (!wait([&] {
            return model->rowCount() == 0;
        })
        || inputs().size() != 1) {
        return fail("clearing a formula must preserve its empty row");
    }
    for (int count = 2; count <= 3; ++count) {
        auto *tail = inputs().last();
        tail->setExpression(QStringLiteral("x"));
        if (!wait([&] {
                return model->rowCount() == 1;
            })) {
            return fail("a temporary formula did not become ready for navigation");
        }
        key(tail, QStringLiteral("ArrowDown"));
        if (!wait([&] {
                return inputs().size() == count && inputs().last()->isReady();
            })) {
            return fail("Down must create a row without an Add button");
        }
        tail->setExpression(QString());
        if (!wait([&] {
                return model->rowCount() == 0;
            })) {
            return fail("clearing previous input must preserve its new neighbour");
        }
    }
    if (!wait([&] {
            return inputs().size() == 3 && inputs()[1]->isReady() && inputs()[2]->isReady();
        })) {
        return fail("manually added empty rows must load and remain in the list");
    }
    auto *middle = inputs()[1];
    auto *last = inputs()[2];
    first->setExpression(QStringLiteral("x"));
    if (!wait([&] {
            return model->rowCount() == 1;
        })) {
        return fail("formula did not reach the model");
    }
    first->setExpression(QString());
    if (!wait([&] {
            return model->rowCount() == 0;
        })) {
        return fail("clearing did not remove the graph");
    }
    settle();
    if (inputs().size() != 3 || inputs()[0] != first || inputs()[1] != middle || inputs()[2] != last) {
        return fail("clearing must not remove or reorder other empty rows");
    }
    key(last, QStringLiteral("ArrowDown"));
    key(last, QStringLiteral("Enter"));
    settle();
    if (inputs().size() != 3) {
        return fail("Down on the last empty row must not append another row");
    }
    last->setExpression(QStringLiteral("x"));
    if (!wait([&] {
            return model->rowCount() == 1;
        })) {
        return fail("last row did not become a graph");
    }
    auto *functions = list->findChild<QComboBox *>(QStringLiteral("shared_functions"));
    if (!functions) {
        return fail("shared toolbar is missing");
    }
    last->focusEditor();
    bool selected = false;
    pageFor(last)->runJavaScript(QStringLiteral("field.executeCommand('selectAll');"), [&](const QVariant &) {
        selected = true;
    });
    if (!wait([&] {
            return selected;
        })) {
        return fail("could not select the active formula");
    }
    functions->setCurrentIndex(functions->findText(QStringLiteral("cos")));
    QMetaObject::invokeMethod(functions, "activated", Qt::DirectConnection, Q_ARG(int, functions->currentIndex()));
    if (!wait([&] {
            return model->index(0, 1).data().toString().contains(QStringLiteral("cos"));
        })
        || inputs().size() != 3 || model->rowCount() != 1) {
        return fail("shared controls must edit only the active row and preserve empty inputs");
    }
    selected = false;
    pageFor(last)->runJavaScript(QStringLiteral("field.executeCommand('selectAll');"), [&](const QVariant &) {
        selected = true;
    });
    if (!wait([&] {
            return selected;
        })) {
        return fail("could not select the current formula for the first menu item");
    }
    functions->setCurrentIndex(0);
    QMetaObject::invokeMethod(functions, "activated", Qt::DirectConnection, Q_ARG(int, 0));
    if (!wait([&] {
            return model->index(0, 1).data().toString().contains(QLatin1Char('^'));
        })) {
        return fail("the first function must insert correctly after removing the Functions placeholder item");
    }
    bool compactChecked = false, compactValid = false;
    pageFor(last)->runJavaScript(
        QStringLiteral(
            "document.body.classList.contains('compact') && getComputedStyle(document.querySelector('.tools')).display "
            "=== 'none' && !document.querySelector('.examples') && getComputedStyle(field).outlineStyle === 'none'"),
        [&](const QVariant &value) {
            compactChecked = true;
            compactValid = value.toBool();
        });
    if (!wait([&] {
            return compactChecked;
        })
        || !compactValid || last->height() > 125) {
        return fail("inline input must keep its compact layout");
    }
    key(last, QStringLiteral("Enter"));
    if (!wait([&] {
            return inputs().size() == 4 && inputs().last()->isReady();
        })) {
        return fail("Enter on the last filled row must create one new input");
    }
    auto *created = inputs().last();
    bool enteredNext = false;
    QObject::connect(created, &FormulaInput::focused, [&] {
        enteredNext = true;
    });
    last->focusEditor();
    key(last, QStringLiteral("Enter"));
    if (!wait([&] {
            return enteredNext;
        })
        || inputs().size() != 4) {
        return fail("Enter must move into the existing next row without adding a duplicate");
    }
    key(created, QStringLiteral("Enter"));
    settle();
    if (inputs().size() != 4) {
        return fail("Enter on the last empty row must not create another input");
    }
    settle();
    bool focusChecked = false, focusValid = false;
    pageFor(last)->runJavaScript(QStringLiteral("!field.hasFocus()"), [&](const QVariant &value) {
        focusChecked = true;
        focusValid = value.toBool();
    });
    if (!wait([&] {
            return focusChecked;
        })
        || !focusValid) {
        return fail("previous row must lose its caret after navigation");
    }
    auto *circle = rowWidget(created)->findChild<QPushButton *>(QStringLiteral("row_color"));
    if (!circle || !circle->isHidden()) {
        return fail("empty input must have no color circle");
    }
    key(created, QStringLiteral("Backspace"));
    if (!wait([&] {
            return inputs().size() == 3;
        })
        || inputs().last() != last || model->rowCount() != 1) {
        return fail("Backspace must delete only its empty row and preserve graphs");
    }
    settle();
    focusChecked = false;
    pageFor(last)->runJavaScript(QStringLiteral("field.hasFocus()"), [&](const QVariant &value) {
        focusChecked = true;
        focusValid = value.toBool();
    });
    if (!wait([&] {
            return focusChecked;
        })
        || !focusValid) {
        return fail("Backspace must return focus to the previous input");
    }
    key(first, QStringLiteral("Backspace"));
    if (!wait([&] {
            return inputs().size() == 2;
        })
        || inputs().first() != middle) {
        return fail("Backspace on the first empty row must preserve the following row");
    }
    auto *textMode = rowWidget(middle)->findChild<QAction *>(QStringLiteral("row_text_mode"));
    if (!textMode) {
        return fail("Text mode action is missing");
    }
    textMode->setChecked(true);
    auto *plainEditor = rowWidget(middle)->findChild<Analitza::ExpressionEdit *>();
    bool textEnteredNext = false;
    QObject::connect(last, &FormulaInput::focused, [&] {
        textEnteredNext = true;
    });
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(plainEditor, &enter);
    if (!wait([&] {
            return textEnteredNext;
        })
        || inputs().size() != 2) {
        return fail("Enter in Text mode must navigate into the next row");
    }
    QKeyEvent backspace(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
    QApplication::sendEvent(plainEditor, &backspace);
    if (!wait([&] {
            return inputs().size() == 1;
        })
        || inputs().first() != last) {
        return fail("Backspace must remove empty native Text inputs too");
    }
    last->setExpression(QString());
    if (!wait([&] {
            return model->rowCount() == 0;
        })) {
        return fail("last graph did not clear");
    }
    key(last, QStringLiteral("Backspace"));
    settle();
    if (inputs().size() != 1 || inputs().first() != last) {
        return fail("Backspace must preserve the only remaining row");
    }
    auto *removeLast = rowWidget(last)->findChild<QAction *>(QStringLiteral("row_remove"));
    removeLast->trigger();
    settle();
    if (inputs().size() != 1 || inputs().first() != last) {
        return fail("the menu must also preserve the only remaining row");
    }
    editor.setName(QStringLiteral("external"));
    from->setText(QStringLiteral("0"));
    to->setText(QStringLiteral("2"));
    model->addPlot(editor.createFunction());
    auto *imported = list->findChild<QWidget *>(QStringLiteral("formula_row_external"));
    if (!imported || inputs().size() != 2) {
        return fail("external plot sync must preserve manually created empty rows");
    }
    auto *range = imported->findChild<QAction *>(QStringLiteral("row_range"));
    auto *upper = imported->findChild<QLineEdit *>(QStringLiteral("row_to"));
    if (!range || !range->isChecked() || !upper || upper->text() != QStringLiteral("2")) {
        return fail("external graph must keep its interval");
    }
    auto *body = list->findChild<QWidget *>(QStringLiteral("formula_rows_body"));
    auto *rowsLayout = qobject_cast<QVBoxLayout *>(body->layout());
    auto *emptyRow = rowWidget(last);
    auto dropRow = [&](QWidget *source, QWidget *target, bool before) {
        QMimeData data;
        data.setData(
            QStringLiteral("application/x-kalgebra-formula-row"), source->property("formula_row_id").toByteArray());
        const QPoint position(10, before ? 1 : target->height() - 1);
        QDragEnterEvent enter(position, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &enter);
        QDropEvent drop(position, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &drop);
        settle();
        return enter.isAccepted() && drop.isAccepted();
    };
    const auto *curveBeforeDrag = model->index(0).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>();
    if (!dropRow(imported, emptyRow, true) || rowsLayout->itemAt(0)->widget() != imported || inputs().size() != 2
        || !range->isChecked() || upper->text() != QStringLiteral("2")) {
        return fail("dragging must reorder existing blocks without resetting formulas or ranges");
    }
    if (model->index(0).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>() != curveBeforeDrag) {
        return fail("dragging must preserve the existing plot object");
    }
    if (!dropRow(imported, body, false) || rowsLayout->itemAt(1)->widget() != imported) {
        return fail("dropping into unused space must move a block to the end");
    }
    if (!dropRow(imported, emptyRow, true)) {
        return fail("moving a block back must work");
    }
    auto *importedInput = imported->findChild<FormulaInput *>();
    if (!wait([&] {
            return importedInput->isReady();
        })) {
        return fail("the imported formula editor did not become ready");
    }
    importedInput->focusEditor();
    key(importedInput, QStringLiteral("ArrowDown"));
    settle();
    bool reorderedFocusChecked = false;
    bool reorderedFocusValid = false;
    pageFor(last)->runJavaScript(QStringLiteral("field.hasFocus()"), [&](const QVariant &value) {
        reorderedFocusChecked = true;
        reorderedFocusValid = value.toBool();
    });
    if (!wait([&] {
            return reorderedFocusChecked;
        })
        || !reorderedFocusValid) {
        return fail("keyboard navigation must follow the reordered blocks");
    }
    auto *corner = imported->findChild<QWidget *>(QStringLiteral("row_drag_handle"));
    auto *cornerCircle = imported->findChild<QPushButton *>(QStringLiteral("row_color"));
    const QPoint circleCenter = cornerCircle->mapTo(imported, cornerCircle->rect().center());
    if (std::abs(circleCenter.y() - imported->rect().center().y()) > 1 || corner->autoFillBackground()) {
        return fail("the circle must be vertically centered in the entire row without a filled control block");
    }
    if (emptyRow->height() > last->height() + 10) {
        return fail("empty rows must fit their editors without extra vertical space");
    }
    auto *scroll = list->findChild<QScrollArea *>();
    if (scroll->frameShape() != QFrame::NoFrame || scroll->focusPolicy() != Qt::NoFocus) {
        return fail("the whole scrolling editor must not draw a hover or focus frame");
    }
    auto leftBorder = [](QWidget *row) {
        const auto image = row->grab().toImage();
        return image.pixelColor(0, image.height() / 2);
    };
    last->focusEditor();
    settle();
    const QColor ordinaryBorder = leftBorder(imported);
    const QColor activeBorder = leftBorder(emptyRow);
    QEnterEvent enterOtherRow(QPointF(1, 1), QPointF(1, 1), imported->mapToGlobal(QPoint(1, 1)));
    QApplication::sendEvent(imported, &enterOtherRow);
    if (leftBorder(imported) != ordinaryBorder || leftBorder(emptyRow) != activeBorder) {
        return fail("moving the pointer must not move the active row's highlight");
    }
    importedInput->focusEditor();
    settle();
    if (leftBorder(imported) == ordinaryBorder || leftBorder(emptyRow) == activeBorder) {
        return fail("the outline must move with the text cursor to the active row only");
    }
    const auto activeImage = imported->grab().toImage();
    const QColor outline = imported->palette().color(QPalette::Highlight);
    const QList<QPoint> borderSamples
        = { QPoint(activeImage.width() / 2, 0), QPoint(activeImage.width() / 2, activeImage.height() - 1),
              QPoint(0, activeImage.height() / 2), QPoint(activeImage.width() - 1, activeImage.height() / 2) };
    for (const QPoint &sample : borderSamples) {
        if (activeImage.pixelColor(sample) != outline) {
            return fail("the active row must have a complete, equally visible outline on every side");
        }
    }
    if (imported->backgroundRole() != QPalette::Base || !imported->autoFillBackground()
        || cornerCircle->mapTo(corner, cornerCircle->rect().center()) != corner->rect().center()) {
        return fail("row backgrounds must match the editor and circles must be horizontally centered");
    }
    if (functions->width() > functions->fontMetrics().horizontalAdvance(QStringLiteral("Functions")) + 40) {
        return fail("Functions must fit its label and arrow without unused space");
    }
    view->setFocus(Qt::MouseFocusReason);
    settle();
    if (leftBorder(imported) != ordinaryBorder) {
        return fail("the outline must disappear when focus moves to the graph");
    }
    importedInput->focusEditor();
    settle();
    if (leftBorder(imported) == ordinaryBorder) {
        return fail("the outline must return when the text cursor returns to the row");
    }
    if (functions->placeholderText() != QStringLiteral("Functions") || functions->currentIndex() != -1
        || functions->findText(QStringLiteral("Functions")) != -1) {
        return fail("Functions must be a button label, not a selectable menu entry");
    }
    const QStringList commonFunctions = { QStringLiteral("sqrt"), QStringLiteral("abs"), QStringLiteral("sin"),
        QStringLiteral("cos"), QStringLiteral("tan"), QStringLiteral("cot"), QStringLiteral("ln"),
        QStringLiteral("log"), QStringLiteral("log2"), QStringLiteral("exp") };
    for (int i = 0; i < commonFunctions.size(); ++i) {
        if (functions->itemText(i) != commonFunctions[i]) {
            return fail("common functions must appear first in the menu");
        }
    }
    bool menuOrderChecked = false;
    bool menuOrderValid = false;
    pageFor(importedInput)->runJavaScript(QStringLiteral("KAlgebraFormula.functionNames"), [&](const QVariant &value) {
        const auto names = value.toList();
        menuOrderValid = names.size() == functions->count();
        for (int i = 0; menuOrderValid && i < names.size(); ++i) {
            menuOrderValid = names[i].toString() == functions->itemText(i);
        }
        menuOrderChecked = true;
    });
    if (!wait([&] {
            return menuOrderChecked;
        })
        || !menuOrderValid) {
        return fail("native and MathLive function lists must contain the same functions in the same order");
    }
    bool contextMenuChecked = false;
    bool contextMenuBlocked = false;
    pageFor(importedInput)
        ->runJavaScript(QStringLiteral("(() => { const event = new MouseEvent('contextmenu', "
                                       "{bubbles:true,cancelable:true,composed:true,button:2});"
                                       "return !field.dispatchEvent(event) && field.menuItems.length === 0; })()"),
            [&](const QVariant &value) {
                contextMenuChecked = true;
                contextMenuBlocked = value.toBool();
            });
    if (!wait([&] {
            return contextMenuChecked;
        })
        || !contextMenuBlocked) {
        return fail("right-click in a formula must not open MathLive's unsupported matrix menu");
    }
    auto *options = imported->findChild<QMenu *>(QStringLiteral("row_options_menu"));
    const bool shownBeforeMenu = cornerCircle->isChecked();
    QContextMenuEvent circleMenu(QContextMenuEvent::Mouse, cornerCircle->rect().center(),
        cornerCircle->mapToGlobal(cornerCircle->rect().center()));
    QApplication::sendEvent(cornerCircle, &circleMenu);
    if (!options->isVisible() || cornerCircle->isChecked() != shownBeforeMenu) {
        return fail("right-click on a circle must open options without changing graph visibility");
    }
    options->hide();
    auto *emptyCorner = emptyRow->findChild<QWidget *>(QStringLiteral("row_drag_handle"));
    auto *emptyOptions = emptyRow->findChild<QMenu *>(QStringLiteral("row_options_menu"));
    QContextMenuEvent emptyMenu(
        QContextMenuEvent::Mouse, emptyCorner->rect().center(), emptyCorner->mapToGlobal(emptyCorner->rect().center()));
    QApplication::sendEvent(emptyCorner, &emptyMenu);
    if (!emptyOptions->isVisible()) {
        return fail("an empty row must retain access to its options through the corner block");
    }
    emptyOptions->hide();
    auto clickCircle = [&] {
        const QPointF position = cornerCircle->rect().center();
        const QPointF global = cornerCircle->mapToGlobal(position.toPoint());
        QMouseEvent press(QEvent::MouseButtonPress, position, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(cornerCircle, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, position, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(cornerCircle, &release);
    };
    clickCircle();
    // Loading an imported expression can asynchronously normalize and replace
    // its plot; check visibility on the current model entry, not a stale pointer.
    const auto *currentPlot = model->indexForName(QStringLiteral("external"))
                                  .data(Analitza::PlotsModel::PlotRole)
                                  .value<Analitza::PlotItem *>();
    if (!currentPlot || cornerCircle->isChecked() == shownBeforeMenu || currentPlot->isVisible() == shownBeforeMenu) {
        return fail("left-click must still toggle graph visibility");
    }
    clickCircle();
    QDockWidget *dock = nullptr;
    for (auto *ancestor = list->parentWidget(); ancestor && !dock; ancestor = ancestor->parentWidget()) {
        dock = qobject_cast<QDockWidget *>(ancestor);
    }
    if (!dock) {
        return fail("the formula panel must be in a dock");
    }
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    settle();
    if (std::abs(functions->geometry().right() - list->contentsRect().right()) > 1
        || corner->mapTo(imported, QPoint()).x() != imported->width() - corner->width()) {
        return fail("a right dock must place Functions against its outer edge");
    }
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    settle();
    if (std::abs(functions->geometry().left() - list->contentsRect().left()) > 1
        || corner->mapTo(imported, QPoint()).x() != 0 || emptyCorner->mapTo(emptyRow, QPoint()).x() != 0) {
        return fail("a left dock must mirror Functions to its outer edge");
    }
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    settle();
    for (auto *button : list->findChildren<QToolButton *>()) {
        if (QStringList { QStringLiteral("a/b"), QStringLiteral("x²"), QStringLiteral("√"), QStringLiteral("sin"),
                QStringLiteral("cos"), QStringLiteral("π"), QStringLiteral("⋮") }
                .contains(button->text())) {
            return fail("the shared toolbar must not contain removed template buttons");
        }
    }
    int plotRevision = 0;
    QObject::connect(model, &QAbstractItemModel::rowsInserted, [&] {
        ++plotRevision;
    });
    QObject::connect(model, &QAbstractItemModel::dataChanged, [&] {
        ++plotRevision;
    });
    struct ConstantCase {
        QString source;
        bool vertical;
        double value;
    };
    const QList<ConstantCase> constantCases = { { QStringLiteral("1"), false, 1 }, { QStringLiteral("y=1"), false, 1 },
        { QStringLiteral("x=1"), true, 1 }, { QStringLiteral("0"), false, 0 }, { QStringLiteral("x=0"), true, 0 },
        { QStringLiteral("2+3"), false, 5 }, { QStringLiteral("x=2+3"), true, 5 },
        { QStringLiteral("log2(8)"), false, 3 } };
    auto checkConstant = [&](const ConstantCase &item) {
        const int before = plotRevision;
        if (rowWidget(last)->findChild<QAction *>(QStringLiteral("row_text_mode"))->isChecked()) {
            rowWidget(last)->findChild<Analitza::ExpressionEdit *>()->setText(item.source);
        } else {
            last->setExpression(item.source);
        }
        if (!wait([&] {
                return plotRevision > before && model->rowCount() == 2;
            })) {
            return false;
        }
        auto *curve = dynamic_cast<Analitza::PlaneCurve *>(
            model->index(1).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>());
        const QString parameter = item.vertical ? QStringLiteral("y") : QStringLiteral("x");
        if (!curve || curve->parameters() != QStringList { parameter }) {
            return false;
        }
        curve->setResolution(2000);
        curve->update(QRectF(-4, 6, 8, -12));
        if (curve->points().isEmpty()) {
            return false;
        }
        for (const QPointF &point : curve->points()) {
            if (std::abs((item.vertical ? point.x() : point.y()) - item.value) > 1e-10) {
                return false;
            }
        }
        const QPointF first = curve->points().first();
        const QPointF lastPoint = curve->points().last();
        return item.vertical ? first.y() <= -5.95 && lastPoint.y() >= 5.95
                             : first.x() <= -3.95 && lastPoint.x() >= 3.95;
    };
    for (const auto &item : constantCases) {
        if (!checkConstant(item)) {
            std::fprintf(stderr, "FAIL: constant graph %s\n", qPrintable(item.source));
            return 23;
        }
    }
    auto *constantTextMode = rowWidget(last)->findChild<QAction *>(QStringLiteral("row_text_mode"));
    constantTextMode->setChecked(true);
    settle();
    for (const auto &item : constantCases) {
        if (item.source.contains(QStringLiteral("log2"))) {
            continue; // log2 belongs to the visual adapter, not native Analitza syntax.
        }
        if (!checkConstant(item)) {
            std::fprintf(stderr, "FAIL: Text-mode constant graph %s\n", qPrintable(item.source));
            return 24;
        }
    }
    puts("PASS: constants, y=1 and x=1 draw horizontal/vertical lines across the viewport in Formula and Text modes");
    if (qEnvironmentVariableIsSet("KALGEBRA_CHECK_SCREENSHOT")) {
        window.grab().save(qEnvironmentVariable("KALGEBRA_CHECK_SCREENSHOT"));
    }
    puts("PASS: circles are centered in their rows without a background block, only the active row is highlighted and "
         "the scrolling area has no frame");
    puts("PASS: right-click opens options, left-click toggles visibility and Functions mirrors the dock without an Add "
         "button");
    puts("PASS: blocks reorder without recreating editors; ranges and plots survive, navigation follows their order");
    puts("PASS: empty rows persist, Backspace removes only its row, and the final row cannot be removed");
    puts("PASS: List opens by default and the legacy Add editor is preserved but hidden");
    puts("PASS: Enter follows Down navigation in Formula and Text modes without appending after empty rows");
    return 0;
}
