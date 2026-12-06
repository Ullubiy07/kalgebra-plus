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
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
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
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/plotsmodel.h>
#include <analitzaplot/surface.h>
#include <cmath>
#include <cstdio>
#include <functional>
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
    if (!grid->isChecked() || !view->showGrid() || !labels->isChecked() || !view->ticksShown()) {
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
    editor.setFunction(QStringLiteral("(1-x^2)^(1/2)"));
    std::unique_ptr<Analitza::PlaneCurve> semicircle(editor.createFunction());
    if (!semicircle) {
        std::fprintf(stderr, "FAIL: bounded sqrt arc could not be created\n");
        return 23;
    }
    semicircle->setInterval(QStringLiteral("x"), Analitza::Expression(QStringLiteral("-1")),
        Analitza::Expression(QStringLiteral("1")));
    for (const auto &viewport : { QRectF(-2, 2, 4, -4), QRectF(-.5, 2, 4, -4), QRectF(-3.5, 2, 4, -4) }) {
        semicircle->update(viewport);
        if (semicircle->points().isEmpty() || semicircle->points().first() != QPointF(-1, 0)
            || semicircle->points().last() != QPointF(1, 0)) {
            std::fprintf(stderr, "FAIL: bounded sqrt arcs must retain both closing endpoints while panning\n");
            return 23;
        }
    }
    puts("PASS: bounded sqrt arcs retain exact endpoints when either side leaves the viewport");
    for (const auto &source : { QStringLiteral("x->ln(x)"), QStringLiteral("x->log(x)"), QStringLiteral("x->ln(x-1)"),
             QStringLiteral("x->ln(1-x)") }) {
        auto request = Analitza::PlotsFactory::self()->requestPlot(
            Analitza::Expression(source), Analitza::Dim2D, QSharedPointer<Analitza::Variables>::create());
        if (!request.canDraw()) {
            return 32;
        }
        std::unique_ptr<Analitza::PlaneCurve> logarithm(
            dynamic_cast<Analitza::PlaneCurve *>(request.create(Qt::red, source)));
        logarithm->update(QRectF(-4, -20, 8, 40));
        double lowest = 0;
        for (const auto &point : logarithm->points()) {
            lowest = qMin(lowest, point.y());
            const double argument = source.contains(QStringLiteral("x-1")) ? point.x() - 1
                : source.contains(QStringLiteral("1-x"))                   ? 1 - point.x()
                                                                           : point.x();
            const double expected = source == QStringLiteral("x->log(x)") ? std::log10(argument) : std::log(argument);
            if (argument <= 0 || !std::isfinite(point.y()) || std::abs(point.y() - expected) > 1e-8) {
                std::fprintf(stderr, "FAIL: logarithm crossed its domain or emitted an inaccurate point: %s\n",
                    qPrintable(source));
                return 33;
            }
        }
        if (lowest > -20) {
            std::fprintf(
                stderr, "FAIL: %s stops at %g instead of reaching the viewport bottom\n", qPrintable(source), lowest);
            return 34;
        }
    }
    puts("PASS: ln, log and shifted/reflected logarithms reach the viewport bottom without crossing domain boundaries");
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
    auto *browser = list->findChild<QWebEngineView *>(QStringLiteral("formula_list_web"));
    if (!browser || list->findChildren<QWebEngineView *>().size() != 1) {
        return fail("the entire formula list must use exactly one WebEngine view");
    }
    bool foundHiddenEditor = false;
    for (auto *widget : QApplication::allWidgets()) {
        if (auto *input = qobject_cast<FormulaInput *>(widget); input && !input->isVisible()) {
            foundHiddenEditor = true;
            if (input->findChild<QWebEngineView *>()) {
                return fail("a hidden legacy editor must not create another WebEngine view at startup");
            }
        }
    }
    if (!foundHiddenEditor) {
        return fail("the legacy editor code must remain present while unloaded");
    }
    auto *page = browser->page();
    auto js = [&](const QString &source) {
        bool done = false;
        QVariant value;
        page->runJavaScript(source, [&](const QVariant &result) {
            value = result;
            done = true;
        });
        if (!wait([&] {
                return done;
            })) {
            qFatal("JavaScript callback timed out");
        }
        return value;
    };
    auto quote = [](const QString &value) {
        return QString::fromUtf8(QJsonDocument(QJsonArray { value }).toJson(QJsonDocument::Compact))
            + QStringLiteral("[0]");
    };
    auto count = [&] {
        return js(QStringLiteral("document.querySelectorAll('.row').length")).toInt();
    };
    auto idAt = [&](int index) {
        return js(QStringLiteral("document.querySelectorAll('.row')[%1]?.dataset.id").arg(index)).toString();
    };
    auto ref = [&](const QString &id) {
        return QStringLiteral("rows.get(%1)").arg(quote(id));
    };
    auto put = [&](const QString &id, const QString &source) {
        js(QStringLiteral("(() => {const row=%1; if(row.state.textMode) row.text.value=%2; "
                          "else row.field.setValue(KAlgebraFormula.toLatex(%2,formulaDimension),"
                          "{silenceNotifications:true});send(row);})()")
                .arg(ref(id), quote(source)));
    };
    auto key = [&](const QString &id, const QString &name, bool shift = false, bool control = false) {
        js(QStringLiteral(
            "(() => {const row=%1; (row.state.textMode?row.text:row.field).dispatchEvent("
            "new KeyboardEvent('keydown',{key:%2,shiftKey:%3,ctrlKey:%4,bubbles:true,cancelable:true}));})()")
                .arg(ref(id), quote(name), shift ? QStringLiteral("true") : QStringLiteral("false"),
                    control ? QStringLiteral("true") : QStringLiteral("false")));
    };
    auto curveAt = [&](int index) {
        return dynamic_cast<Analitza::PlaneCurve *>(
            model->index(index).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>());
    };
    auto rowOption = [&](const QString &id, int actionIndex) {
        list->options(id, 1, 1);
        auto menus = list->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly);
        if (menus.isEmpty()) {
            qFatal("Row options menu is missing");
        }
        auto *menu = menus.last();
        menu->actions()[actionIndex]->trigger();
        menu->close();
        settle();
    };
    if (!wait([&] {
            return count() == 1;
        })) {
        return fail("the shared document did not initialize with one row");
    }
    const QString first = idAt(0);
    const qint64 renderer = page->renderProcessPid();
    put(first, QStringLiteral("x^2"));
    if (!wait([&] {
            return model->rowCount() == 1;
        })) {
        return fail("editing a shared field did not create its plot");
    }
    browser->setFocus();
    list->activate(first);
    js(QStringLiteral("formulaList.focus(%1)").arg(quote(first)));
    js(QStringLiteral("(() => {const f=%1.field;f.setValue('\\\\frac{x+1}{x^{2}+2}',"
                      "{silenceNotifications:true});f.position=3;})()")
            .arg(ref(first)));
    const auto navigationValue = js(ref(first) + QStringLiteral(".field.value"));
    const int lastOffset = js(ref(first) + QStringLiteral(".field.lastOffset")).toInt();
    key(first, QStringLiteral("Home"));
    if (js(ref(first) + QStringLiteral(".field.position")).toInt() != 0) {
        return fail("Home must leave a nested fraction and reach the start of the entire formula");
    }
    key(first, QStringLiteral("End"));
    if (js(ref(first) + QStringLiteral(".field.position")).toInt() != lastOffset) {
        return fail("End must reach the end of the entire formula");
    }
    key(first, QStringLiteral("Home"), true);
    auto wholeFormulaSelected = [&] {
        return js(QStringLiteral("(() => {const f=%1.field,r=f.selection.ranges[0];"
                                 "return r[0]===0&&r[1]===f.lastOffset;})()")
                      .arg(ref(first)))
            .toBool();
    };
    if (!wholeFormulaSelected()) {
        return fail("Shift+Home must extend the selection to the start");
    }
    key(first, QStringLiteral("Home"));
    key(first, QStringLiteral("End"), true, true);
    if (!wholeFormulaSelected() || js(ref(first) + QStringLiteral(".field.value")) != navigationValue || count() != 1) {
        return fail("Ctrl+Shift+End must extend to the end without editing or adding rows");
    }
    put(first, QStringLiteral("x^2"));
    puts("PASS: Home/End and shifted selections navigate complete nested formulas without physical key codes");
    key(first, QStringLiteral("Enter"));
    if (!wait([&] {
            return count() == 2;
        })) {
        return fail("Enter after a nonempty last row must append a row");
    }
    const QString second = idAt(1);
    const double initialHeight = js(ref(second) + QStringLiteral(".element.getBoundingClientRect().height")).toDouble();
    settle();
    const double settledHeight = js(ref(second) + QStringLiteral(".element.getBoundingClientRect().height")).toDouble();
    if (initialHeight != settledHeight || !js(ref(second) + QStringLiteral(".circle.hidden")).toBool()) {
        return fail("an empty row must have a stable height and no color circle");
    }
    key(second, QStringLiteral("ArrowDown"));
    settle();
    if (count() != 2) {
        return fail("Down on the last empty row must not create another row");
    }
    put(second, QStringLiteral("sin(x)"));
    key(second, QStringLiteral("Enter"));
    if (!wait([&] {
            return count() == 3 && model->rowCount() == 2;
        })) {
        return fail("independent fields must update distinct graphs");
    }
    const QString third = idAt(2);
    key(third, QStringLiteral("Backspace"));
    if (!wait([&] {
            return count() == 2;
        })) {
        return fail("Backspace must remove only its empty row");
    }
    // Capture field identity and its undo history across model updates/reorders.
    js(QStringLiteral("window.savedField=%1.field;window.savedMathfield=%1.field._mathfield").arg(ref(first)));
    put(second, QStringLiteral("cos(x)"));
    settle();
    js(QStringLiteral("(() => {const source=%1,target=%2,data=new DataTransfer();"
                      "source.controls.dispatchEvent(new DragEvent('dragstart',{dataTransfer:data,bubbles:true}));"
                      "target.element.dispatchEvent(new DragEvent('drop',{dataTransfer:data,bubbles:true,"
                      "cancelable:true,clientY:target.element.getBoundingClientRect().top}));})()")
            .arg(ref(second), ref(first)));
    if (!wait([&] {
            return idAt(0) == second;
        })
        || !js(ref(first) + QStringLiteral(".field===window.savedField")).toBool()) {
        return fail("reordering must move existing fields, not recreate them");
    }
    key(second, QStringLiteral("ArrowDown"));
    if (!wait([&] {
            return js(QStringLiteral("activeId")).toString() == first;
        })) {
        return fail("keyboard navigation must follow the reordered rows");
    }
    if (!js(ref(first) + QStringLiteral(".field._mathfield===window.savedMathfield")).toBool()) {
        return fail("dragging a row must preserve MathLive's mounted state and undo history");
    }
    puts("PASS: one document preserves fields across reorders; Enter/Down/Backspace and stable empty-row height");

    js(QStringLiteral("(() => {const r=%1;r.field.setValue('1.x',"
                      "{silenceNotifications:true});send(r);})()")
            .arg(ref(first)));
    settle();
    if (!curveAt(0)) {
        return fail("typing 1.x must not remove the last valid graph or crash");
    }
    curveAt(0)->update(QRectF(-2, -2, 4, 4));
    if (curveAt(0)->points().isEmpty()) {
        return fail("1.x must be normalized to a valid y=x curve");
    }
    for (const auto &point : curveAt(0)->points()) {
        if (std::abs(point.y() - point.x()) > 1e-8) {
            return fail("1.x must mean 1.0 times x");
        }
    }
    put(first, QStringLiteral("x^2"));
    settle();
    const QStringList malformed {
        QStringLiteral("1.x"),
        QStringLiteral("(1.*x)"),
        QStringLiteral("."),
        QStringLiteral("1..2"),
        QStringLiteral("("),
        QStringLiteral(")"),
        QStringLiteral("()"),
        QStringLiteral("x+"),
        QStringLiteral("x^"),
        QStringLiteral("x/"),
        QStringLiteral("sin("),
        QStringLiteral("sin()"),
        QStringLiteral("sqrt()"),
        QStringLiteral("min()"),
        QStringLiteral("sin(,)"),
        QStringLiteral("x,"),
        QStringLiteral("x="),
        QStringLiteral("y="),
        QStringLiteral("x->"),
        QStringLiteral("a="),
        QStringLiteral("a=1."),
        QStringLiteral("a=()"),
        QStringLiteral("a=missing"),
    };
    const QString stableCurve = curveAt(0)->expression().toString();
    for (const auto &source : malformed) {
        // Exercise the native Text/bridge boundary too: it cannot trust the JS parser.
        list->edit(first, source, QString(), true);
        settle();
        if (!curveAt(0) || curveAt(0)->expression().toString() != stableCurve
            || js(ref(first) + QStringLiteral(".error.hidden")).toBool()) {
            std::fprintf(stderr, "FAIL: malformed native input: %s\n", qPrintable(source));
            return 30;
        }
    }
    put(first, QStringLiteral("x^2"));
    settle();
    puts("PASS: trailing decimal input draws correctly; malformed native expressions show errors without crashing");
    for (const auto &source : { QStringLiteral("1/(x-x)"), QStringLiteral("sqrt(-1)"), QStringLiteral("ln(-1)"),
             QStringLiteral("log(0)"), QStringLiteral("arcsin(2)"), QStringLiteral("arccos(2)"),
             QStringLiteral("arccosh(0)"), QStringLiteral("arctanh(1)"), QStringLiteral("factorial(-1)"),
             QStringLiteral("gcd(0,0)"), QStringLiteral("lcm(0,0)") }) {
        put(first, source);
        settle();
        if (auto *curve = curveAt(0)) {
            curve->update(QRectF(-2, -2, 4, 4));
            for (const auto &point : curve->points()) {
                if (!std::isfinite(point.x()) || !std::isfinite(point.y())) {
                    return fail("undefined real values must not enter curve geometry");
                }
            }
        }
    }
    put(first, QStringLiteral("x^2"));
    settle();
    puts("PASS: division by zero, complex results, inverse-function domains and zero gcd/lcm do not crash");

    // Range, visibility and invalid input continue to affect the native model.
    rowOption(first, 1); // Range
    js(QStringLiteral("(() => {const r=%1;r.from.value='0';r.to.value='2';"
                      "r.to.dispatchEvent(new Event('input',{bubbles:true}));})()")
            .arg(ref(first)));
    if (!wait([&] {
            return curveAt(0) && curveAt(0)->hasIntervals()
                && curveAt(0)->interval(QStringLiteral("x")) == qMakePair(0., 2.);
        })) {
        return fail("range inputs in the shared page must restrict native samples");
    }
    curveAt(0)->update(QRectF(-5, 5, 10, -10));
    for (const auto &point : curveAt(0)->points()) {
        if (point.x() < -1e-8 || point.x() > 2 + 1e-8) {
            return fail("a curve escaped its range");
        }
    }
    const auto previous = curveAt(0)->expression().toString();
    for (const auto &source : { QString(), QStringLiteral("."), QStringLiteral("x+"), QStringLiteral("()"),
             QStringLiteral("a=2"), QStringLiteral("1/0"), QStringLiteral("sqrt(-1)") }) {
        list->limits(first, source, QStringLiteral("2"));
        settle();
        if (curveAt(0)->expression().toString() != previous
            || curveAt(0)->interval(QStringLiteral("x")) != qMakePair(0., 2.)
            || js(ref(first) + QStringLiteral(".error.hidden")).toBool()) {
            return fail("malformed range bounds must retain the previous graph and report an error");
        }
    }
    list->limits(first, QStringLiteral("0"), QStringLiteral("2"));
    settle();
    js(QStringLiteral("(() => {const r=%1;r.field.setValue('\\\\unknown{x}',"
                      "{silenceNotifications:true});send(r);})()")
            .arg(ref(first)));
    settle();
    if (curveAt(0)->expression().toString() != previous || js(ref(first) + QStringLiteral(".error.hidden")).toBool()) {
        return fail("an invalid visual edit must show an error and retain the last valid graph");
    }
    put(first, QStringLiteral("x^2"));
    settle();
    js(ref(first) + QStringLiteral(".circle.click()"));
    if (!wait([&] {
            return !curveAt(0)->isVisible();
        })) {
        return fail("the color circle must toggle its native plot");
    }
    js(ref(first) + QStringLiteral(".circle.click()"));
    if (!wait([&] {
            return curveAt(0)->isVisible();
        })) {
        return fail("the color circle must restore visibility");
    }
    rowOption(first, 1); // Clear range for constant checks.
    rowOption(first, 0); // Text
    browser->setFocus();
    js(QStringLiteral("(() => {const t=%1.text;t.focus();t.setSelectionRange(1,1);})()").arg(ref(first)));
    auto nativeKey = [&](int keyCode, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QWidget *target = browser->focusProxy();
        if (!target) {
            target = browser;
        }
        QKeyEvent press(QEvent::KeyPress, keyCode, modifiers);
        QKeyEvent release(QEvent::KeyRelease, keyCode, modifiers);
        QApplication::sendEvent(target, &press);
        QApplication::sendEvent(target, &release);
    };
    nativeKey(Qt::Key_Home);
    if (!wait([&] {
            return js(ref(first) + QStringLiteral(".text.selectionStart")).toInt() == 0;
        })) {
        return fail("Home must retain native Text-mode cursor navigation");
    }
    nativeKey(Qt::Key_End);
    if (!wait([&] {
            return js(QStringLiteral("%1.text.selectionStart===%1.text.value.length").arg(ref(first))).toBool();
        })) {
        return fail("End must retain native Text-mode cursor navigation");
    }
    nativeKey(Qt::Key_Home, Qt::ShiftModifier);
    if (!wait([&] {
            return js(QStringLiteral("%1.text.selectionStart===0&&%1.text.selectionEnd===%1.text.value.length")
                          .arg(ref(first)))
                .toBool();
        })) {
        return fail("Shift+Home must retain native Text-mode selection");
    }
    put(first, QStringLiteral("y=1"));
    if (!wait([&] {
            return curveAt(0)->expression().toString().contains(QStringLiteral("1"));
        })) {
        return fail("Text editing stopped updating native plots");
    }
    key(first, QStringLiteral("Enter"));
    if (!wait([&] {
            return count() == 3;
        })) {
        return fail("Enter must also navigate in Text mode");
    }
    rowOption(first, 0); // Formula
    struct ConstantCase {
        QString source;
        double value;
        bool vertical;
    };
    const QList<ConstantCase> constants = { { QStringLiteral("1"), 1, false }, { QStringLiteral("y=1"), 1, false },
        { QStringLiteral("x=1"), 1, true }, { QStringLiteral("0"), 0, false }, { QStringLiteral("x=0"), 0, true },
        { QStringLiteral("2+3"), 5, false }, { QStringLiteral("x=2+3"), 5, true },
        { QStringLiteral("log2(8)"), 3, false } };
    for (const auto &item : constants) {
        put(first, item.source);
        settle();
        auto *curve = curveAt(0);
        curve->setResolution(2000);
        curve->update(QRectF(-4, 6, 8, -12));
        if (curve->points().isEmpty()) {
            return fail("a constant graph disappeared");
        }
        for (const auto &point : curve->points()) {
            if (std::abs((item.vertical ? point.x() : point.y()) - item.value) > 1e-8) {
                return fail("constant graph samples are incorrect");
            }
        }
        if (item.vertical && (curve->points().first().y() > -5.95 || curve->points().last().y() < 5.95)) {
            return fail("a vertical line must cover the entire nonsquare viewport");
        }
    }
    puts("PASS: ranges, visibility, invalid edits, Text mode, constants and vertical graphs remain functional");

    auto *functions = list->findChild<QComboBox *>(QStringLiteral("shared_functions"));
    if (!functions || functions->count() != 36 || functions->currentIndex() != -1) {
        return fail("the native Functions menu must contain only the 36 supported functions");
    }
    const QString nativeNames = js(QStringLiteral("KAlgebraFormula.functionNames.join(' ')")).toString();
    QStringList names;
    for (int i = 0; i < functions->count(); ++i) {
        names.append(functions->itemText(i));
    }
    if (nativeNames != names.join(QLatin1Char(' '))) {
        return fail("native and shared editor function menus differ");
    }
    if (!js(QStringLiteral(R"JS(
        (() => {
            const row = rows.get(document.querySelectorAll('.row')[2].dataset.id);
            for (const name of KAlgebraFormula.functionNames) {
                row.field.setValue('x', {silenceNotifications:true});
                row.field.executeCommand('selectAll');
                formulaList.insertFunction(row.id, name);
                const latex = row.field.getValue().replace(/\\placeholder\{[^}]*\}/g, '2');
                const args = ['min','max','gcd','lcm'].includes(name) ? 'x,2' : 'x';
                const actual = KAlgebraFormula.fromLatex(latex, api.convertLatexToAsciiMath);
                if (actual !== KAlgebraFormula.parseAscii(name + '(' + args + ')'))
                    throw Error(name + ': ' + latex);
            }
            row.field.setValue('', {silenceNotifications:true});
            send(row);
            return true;
        })()
    )JS"))
            .toBool()) {
        return fail("all 36 menu functions must survive shared MathLive insertion");
    }
    const QString empty = idAt(2);
    js(QStringLiteral("formulaList.focus(%1)").arg(quote(empty)));
    if (!wait([&] {
            return js(QStringLiteral("activeId")).toString() == empty;
        })) {
        return fail("could not select the empty row");
    }
    functions->setCurrentIndex(0);
    Q_EMIT functions->activated(0);
    if (!wait([&] {
            return js(ref(empty) + QStringLiteral(".field.value.includes('sqrt')")).toBool();
        })) {
        return fail("Functions must insert into the currently active shared field");
    }
    auto *dock = qobject_cast<QDockWidget *>(list->parentWidget()->parentWidget());
    // Locate by ancestry; the list is nested in a tab widget.
    for (auto *parent = list->parentWidget(); parent; parent = parent->parentWidget()) {
        if (auto *candidate = qobject_cast<QDockWidget *>(parent)) {
            dock = candidate;
            break;
        }
    }
    if (!dock) {
        return fail("Functions dock is missing");
    }
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    if (!wait([&] {
            return js(QStringLiteral("document.body.classList.contains('controls-left')")).toBool();
        })) {
        return fail("moving the dock must mirror shared row controls");
    }
    const bool leftAligned = js(ref(first) + QStringLiteral(".controls.getBoundingClientRect().left < ") + ref(first)
        + QStringLiteral(".field.getBoundingClientRect().left"))
                                 .toBool();
    if (!js(ref(first) + QStringLiteral(".remove.getBoundingClientRect().left > ") + ref(first)
            + QStringLiteral(".field.getBoundingClientRect().right - 1"))
            .toBool()) {
        return fail("a left-side dock must place the delete button opposite the color circle");
    }
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    if (!leftAligned || !wait([&] {
            return !js(QStringLiteral("document.body.classList.contains('controls-left')")).toBool();
        })) {
        return fail("row circles must follow either side of the dock");
    }
    if (!js(ref(first) + QStringLiteral(".remove.getBoundingClientRect().right < ") + ref(first)
            + QStringLiteral(".field.getBoundingClientRect().left + 1"))
            .toBool()) {
        return fail("a right-side dock must mirror the delete button to the left");
    }
    window.activateWindow();
    settle();
    browser->setFocus();
    js(QStringLiteral("formulaList.focus(%1)").arg(quote(first)));
    if (!wait([&] {
            return js(QStringLiteral("document.body.classList.contains('focused')")).toBool();
        })) {
        return fail("the active row must be highlighted while its editor has focus");
    }
    view->setFocus();
    if (!wait([&] {
            return !js(QStringLiteral("document.body.classList.contains('focused')")).toBool();
        })) {
        return fail("the row outline must disappear when native graph focus leaves the editor");
    }
    // No browser-native/MathLive matrix menus should be reachable in the field.
    if (js(ref(first)
            + QStringLiteral(".field.dispatchEvent(new MouseEvent('contextmenu',"
                             "{bubbles:true,cancelable:true}))"))
            .toBool()) {
        return fail("MathLive's unsupported context menu must remain blocked");
    }
    puts("PASS: Functions targets the active row, dock controls mirror, and outline follows actual native focus");

    // Add enough real rows to catch the previous one-renderer-per-row design.
    // Each field must retain DOM identity and share the same renderer PID.
    put(empty, QStringLiteral("x"));
    settle();
    QString lastId = empty;
    for (int i = 0; i < 30; ++i) {
        const int before = count();
        key(lastId, QStringLiteral("Enter"));
        if (!wait([&] {
                return count() == before + 1;
            })) {
            return fail("stress navigation did not create a row");
        }
        lastId = idAt(count() - 1);
        put(lastId, QStringLiteral("x+%1").arg(i));
    }
    if (list->findChildren<QWebEngineView *>().size() != 1 || page->renderProcessPid() != renderer
        || !js(ref(first) + QStringLiteral(".field===window.savedField")).toBool()) {
        return fail("adding many formulas must neither add WebEngine views nor replace the renderer/fields");
    }
    puts("PASS: 33 formula rows share one WebEngine view and one unchanged renderer process");
    // Clear and delete each empty row; the final row is never removable.
    while (count() > 1) {
        lastId = idAt(count() - 1);
        put(lastId, QString());
        const int before = count();
        key(lastId, QStringLiteral("Backspace"));
        if (!wait([&] {
                return count() == before - 1;
            })) {
            return fail("empty rows must remain explicitly removable after stress navigation");
        }
    }
    const QString onlyId = idAt(0);
    put(onlyId, QString());
    key(onlyId, QStringLiteral("Backspace"));
    settle();
    if (count() != 1) {
        return fail("the final row must not be removable");
    }
    put(onlyId, QStringLiteral("x^2"));
    if (!wait([&] {
            return model->rowCount() == 1;
        })) {
        return fail("the last row must still accept a formula before clearing it");
    }
    js(ref(onlyId) + QStringLiteral(".remove.click()"));
    if (!wait([&] {
            return count() == 1 && model->rowCount() == 0
                && js(ref(onlyId) + QStringLiteral(".field.value")).toString().isEmpty();
        })) {
        return fail("the last 2D cross must clear its formula and graph while retaining the row");
    }
    put(onlyId, QStringLiteral("a=1"));
    if (!wait([&] {
            return js(ref(onlyId) + QStringLiteral(".state.parameter?.name")).toString() == QStringLiteral("a");
        })) {
        return fail("a sole parameter row must be available for clearing");
    }
    js(ref(onlyId) + QStringLiteral(".remove.click()"));
    if (!wait([&] {
            return count() == 1 && !js(ref(onlyId) + QStringLiteral(".state.parameter != null")).toBool()
                && js(ref(onlyId) + QStringLiteral(".field.value")).toString().isEmpty();
        })) {
        return fail("clearing a sole parameter row must remove its definition and retain an empty field");
    }
    list->remove(onlyId);
    settle();
    if (count() != 1 || js(ref(onlyId) + QStringLiteral(".remove.disabled")).toBool()) {
        return fail("the final 2D row must retain an enabled clear cross and never be deleted");
    }
    // Import and externally remove a graph: no stale IDs or lost final row.
    auto request = Analitza::PlotsFactory::self()->requestPlot(
        Analitza::Expression(QStringLiteral("x->x^2")), Analitza::Dim2D, QSharedPointer<Analitza::Variables>::create());
    model->addPlot(request.create(QColor(Qt::red), QStringLiteral("external")));
    if (!wait([&] {
            return count() == 2;
        })) {
        return fail("external plots must appear in the shared document");
    }
    model->removeRow(model->indexForName(QStringLiteral("external")).row());
    if (!wait([&] {
            return count() == 1;
        })) {
        return fail("external deletion must remove its field without losing the remaining row");
    }
    if (qEnvironmentVariableIsSet("KALGEBRA_CHECK_SCREENSHOT")) {
        put(onlyId, QStringLiteral("x^2"));
        key(onlyId, QStringLiteral("Enter"));
        wait([&] {
            return count() == 2;
        });
        put(idAt(1), QStringLiteral("sin(x)"));
        key(idAt(1), QStringLiteral("Enter"));
        wait([&] {
            return count() == 3;
        });
        settle();
        window.grab().save(qEnvironmentVariable("KALGEBRA_CHECK_SCREENSHOT"));
        // Screenshot setup must not leave extra rows for subsequent slider checks.
        while (count() > 1) {
            const int before = count();
            js(ref(idAt(before - 1)) + QStringLiteral(".remove.click()"));
            if (!wait([&] {
                    return count() == before - 1;
                })) {
                return fail("the delete cross must remove filled and empty rows");
            }
        }
        put(onlyId, QString());
        settle();
    }
    puts("PASS: the final row is retained; external import/removal and legacy hidden Add are preserved");
    // Exercise the real 3D dock/model while leaving its OpenGL canvas hidden:
    // the offscreen Qt platform cannot create a usable OpenGL widget context.
    for (auto *widget : QApplication::allWidgets()) {
        if (widget->objectName() == QStringLiteral("formula_list3d")) {
            return fail("the 3D editor must stay unloaded until entering 3D");
        }
    }
    auto *list2d = list;
    auto *model2d = model;
    QMetaObject::invokeMethod(&window, "tabChanged", Q_ARG(int, 2));
    list = nullptr;
    for (auto *widget : QApplication::allWidgets()) {
        if (widget->objectName() == QStringLiteral("formula_list3d")) {
            list = qobject_cast<FormulaList *>(widget);
            break;
        }
    }
    model = window.findChild<Analitza::PlotsModel *>(QStringLiteral("main_functions3d"));
    if (!list || !model || !list->isVisible() || list2d->isVisible()) {
        return fail("3D must show its formula list in place of the 2D tools");
    }
    browser = list->findChild<QWebEngineView *>(QStringLiteral("formula_list_web"));
    page = browser->page();
    if (!wait([&] {
            return count() == 1;
        })
        || js(QStringLiteral("formulaDimension")).toInt() != 3) {
        return fail("the shared editor did not initialize in 3D mode");
    }
    const QString surfaceRow = idAt(0);
    auto surfaceAt = [&](int index) {
        return dynamic_cast<Analitza::Surface *>(
            model->index(index).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>());
    };
    struct SurfaceCase {
        QString source;
        std::function<double(const QVector3D &)> residual;
    };
    const QList<SurfaceCase> surfaces = { { QStringLiteral("x^2+y^2"),
                                              [](const QVector3D &p) {
                                                  return p.z() - p.x() * p.x() - p.y() * p.y();
                                              } },
        { QStringLiteral("z=sin(x)*cos(y)"),
            [](const QVector3D &p) {
                return p.z() - std::sin(p.x()) * std::cos(p.y());
            } },
        { QStringLiteral("z=1"),
            [](const QVector3D &p) {
                return p.z() - 1;
            } },
        { QStringLiteral("x=1"),
            [](const QVector3D &p) {
                return p.x() - 1;
            } },
        { QStringLiteral("y=x+z"),
            [](const QVector3D &p) {
                return p.y() - p.x() - p.z();
            } },
        { QStringLiteral("x"),
            [](const QVector3D &p) {
                return p.z() - p.x();
            } },
        { QStringLiteral("log2(x^2+y^2+1)"), [](const QVector3D &p) {
             return p.z() - std::log2(p.x() * p.x() + p.y() * p.y() + 1);
         } } };
    for (const auto &item : surfaces) {
        put(surfaceRow, item.source);
        settle();
        auto *surface = surfaceAt(0);
        if (model->rowCount() != 1 || !surface) {
            std::fprintf(stderr, "FAIL: missing surface for %s\n", qPrintable(item.source));
            return 25;
        }
        surface->update(QVector3D(), QVector3D());
        if (surface->vertices().isEmpty() || surface->indexes().isEmpty()) {
            return fail("a 3D formula must produce actual surface geometry");
        }
        for (const auto &point : surface->vertices()) {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || !std::isfinite(point.z())
                || std::abs(item.residual(point)) > 1e-4) {
                std::fprintf(stderr, "FAIL: incorrect surface samples for %s\n", qPrintable(item.source));
                return 26;
            }
        }
    }
    js(ref(surfaceRow) + QStringLiteral(".remove.click()"));
    if (!wait([&] {
            return count() == 1 && model->rowCount() == 0
                && js(ref(surfaceRow) + QStringLiteral(".text.value")).toString().isEmpty();
        })) {
        return fail("the last 3D cross must clear its surface while retaining an empty editor");
    }
    put(surfaceRow, QStringLiteral("x^2+y^2"));
    if (!wait([&] {
            return model->rowCount() == 1 && surfaceAt(0);
        })) {
        return fail("the cleared final 3D field must accept a new surface");
    }
    const QString goodSurface = surfaceAt(0)->expression().toString();
    for (const auto &source : malformed) {
        list->edit(surfaceRow, source, QString(), true);
        settle();
        if (!surfaceAt(0) || surfaceAt(0)->expression().toString() != goodSurface
            || js(ref(surfaceRow) + QStringLiteral(".error.hidden")).toBool()) {
            std::fprintf(stderr, "FAIL: malformed 3D native input: %s\n", qPrintable(source));
            return 31;
        }
    }
    js(QStringLiteral("(() => {const r=%1;r.field.setValue('z=x+z',{silenceNotifications:true});send(r);})()")
            .arg(ref(surfaceRow)));
    settle();
    if (surfaceAt(0)->expression().toString() != goodSurface
        || js(ref(surfaceRow) + QStringLiteral(".error.hidden")).toBool()) {
        return fail("a bad 3D formula must retain the previous surface and show its error");
    }
    put(surfaceRow, QStringLiteral("x^2+y^2"));
    settle();
    rowOption(surfaceRow, 1);
    js(QStringLiteral("(() => {const r=%1;r.from.value='0';r.to.value='2';"
                      "r.to.dispatchEvent(new Event('input',{bubbles:true}));})()")
            .arg(ref(surfaceRow)));
    if (!wait([&] {
            return surfaceAt(0)->hasIntervals() && surfaceAt(0)->interval(QStringLiteral("x")) == qMakePair(0., 2.)
                && surfaceAt(0)->interval(QStringLiteral("y")) == qMakePair(0., 2.);
        })) {
        return fail("3D Range must apply to both surface parameters");
    }
    surfaceAt(0)->update(QVector3D(), QVector3D());
    for (const auto &point : surfaceAt(0)->vertices()) {
        if (point.x() < -1e-6 || point.x() > 2 + 1e-6 || point.y() < -1e-6 || point.y() > 2 + 1e-6) {
            return fail("a 3D surface escaped its requested parameter range");
        }
    }
    js(ref(surfaceRow) + QStringLiteral(".circle.click()"));
    if (!wait([&] {
            return !surfaceAt(0)->isVisible();
        })) {
        return fail("3D circles must hide their surfaces");
    }
    js(ref(surfaceRow) + QStringLiteral(".circle.click()"));
    if (!wait([&] {
            return surfaceAt(0)->isVisible();
        })) {
        return fail("3D circles must restore their surfaces");
    }
    surfaceAt(0)->setColor(QColor(QStringLiteral("#abcdef")));
    if (!wait([&] {
            return js(ref(surfaceRow) + QStringLiteral(".circle.style.getPropertyValue('--color')")).toString()
                == QStringLiteral("#abcdef");
        })) {
        return fail("3D plot colors must stay synchronized with the shared editor");
    }
    rowOption(surfaceRow, 0);
    put(surfaceRow, QStringLiteral("z=x+y"));
    settle();
    surfaceAt(0)->update(QVector3D(), QVector3D());
    for (const auto &point : surfaceAt(0)->vertices()) {
        if (std::abs(point.z() - point.x() - point.y()) > 1e-5) {
            return fail("Text mode must also update 3D surfaces");
        }
    }
    key(surfaceRow, QStringLiteral("Enter"));
    if (!wait([&] {
            return count() == 2;
        })) {
        return fail("3D navigation must append another formula row");
    }
    const QString secondSurface = idAt(1);
    put(secondSurface, QStringLiteral("z=x-y"));
    if (!wait([&] {
            return model->rowCount() == 2 && surfaceAt(1);
        })) {
        return fail("3D rows must add multiple surfaces instead of replacing the whole model");
    }
    rowOption(secondSurface, 4);
    if (!wait([&] {
            return count() == 1 && model->rowCount() == 1;
        })) {
        return fail("removing a 3D row must remove only its surface");
    }
    QMetaObject::invokeMethod(&window, "tabChanged", Q_ARG(int, 1));
    if (!list2d->isVisible() || list->isVisible()) {
        return fail("returning to 2D must restore its original tools");
    }
    QMetaObject::invokeMethod(&window, "tabChanged", Q_ARG(int, 2));
    if (list->findChildren<QWebEngineView *>().size() != 1 || count() != 1) {
        return fail("returning to 3D must reuse its existing editor and formulas");
    }
    puts("PASS: 3D uses the same lazy dock editor; surfaces, axis planes, Text, ranges, colors and multiple rows work");
    auto *surfaceList = list;
    auto *surfaceModel = model;
    auto *surfacePage = page;
    QMetaObject::invokeMethod(&window, "tabChanged", Q_ARG(int, 1));
    list = list2d;
    model = model2d;
    browser = list->findChild<QWebEngineView *>(QStringLiteral("formula_list_web"));
    page = browser->page();
    const QString parameterGraph = idAt(0);
    put(parameterGraph, QStringLiteral("ax+b"));
    if (!wait([&] {
            return js(ref(parameterGraph) + QStringLiteral(".state.missing.length")).toInt() == 2;
        })) {
        return fail("ax+b must offer sliders for its two undefined parameters");
    }
    js(ref(parameterGraph) + QStringLiteral(".suggestions.querySelector('button[data-name=\"\"]').click()"));
    if (!wait([&] {
            return count() == 3 && model->rowCount() == 1;
        })) {
        return fail("Add all must create a=1/b=1 sliders and build the graph");
    }
    auto parameterId = [&](const QString &name) {
        return js(QStringLiteral("[...rows.values()].find(r=>r.state.parameter?.name===%1)?.id").arg(quote(name)))
            .toString();
    };
    const QString aRow = parameterId(QStringLiteral("a"));
    const QString bRow = parameterId(QStringLiteral("b"));
    if (aRow.isEmpty() || bRow.isEmpty() || !js(ref(aRow) + QStringLiteral(".circle.hidden")).toBool()
        || js(ref(aRow) + QStringLiteral(".state.parameter.minimum")).toDouble() != -10
        || js(ref(aRow) + QStringLiteral(".state.parameter.maximum")).toDouble() != 10
        || js(ref(aRow) + QStringLiteral(".state.parameter.step")).toDouble() != 1
        || js(ref(aRow) + QStringLiteral(".slider.step")).toString() != QStringLiteral("1")) {
        return fail("sliders must start at 1 in [-10,10] with unit steps and without a graph-color circle");
    }
    auto lineMatches = [&](double a, double b) {
        auto *curve = curveAt(0);
        if (!curve) {
            return false;
        }
        curve->update(QRectF(-4, 6, 8, -12));
        if (curve->points().isEmpty()) {
            return false;
        }
        for (const auto &point : curve->points()) {
            if (std::abs(point.y() - (a * point.x() + b)) > 1e-8) {
                return false;
            }
        }
        return true;
    };
    if (!lineMatches(1, 1)) {
        return fail("new sliders must initialize the native curve with a=b=1");
    }
    auto slide = [&](const QString &id, double value) {
        js(QStringLiteral("(() => {const r=%1;r.slider.value=%2;"
                          "r.slider.dispatchEvent(new Event('input',{bubbles:true}));})()")
                .arg(ref(id), QString::number(value, 'g', 15)));
    };
    slide(aRow, 1.7);
    if (!wait([&] {
            return lineMatches(2, 1);
        })) {
        std::fprintf(stderr, "slider=%s source=%s parameter=%s\n",
            qPrintable(js(ref(aRow) + QStringLiteral(".slider.value")).toString()),
            qPrintable(curveAt(0)->expression().toString()),
            qPrintable(js(QStringLiteral("JSON.stringify(%1.state.parameter)").arg(ref(aRow))).toString()));
        return fail("the default slider must snap fractional input to an integer and recalculate the native curve");
    }
    js(ref(aRow) + QStringLiteral(".minButton.click()"));
    if (js(ref(aRow) + QStringLiteral(".parameterSettings.hidden")).toBool()) {
        return fail("clicking -10 must reveal minimum/maximum/step settings");
    }
    js(QStringLiteral("(() => {const r=%1;r.minimum.value='-2';r.maximum.value='4';r.step.value='0.5';"
                      "r.step.dispatchEvent(new Event('change',{bubbles:true}));})()")
            .arg(ref(aRow)));
    if (!wait([&] {
            return js(ref(aRow) + QStringLiteral(".state.parameter.minimum")).toDouble() == -2
                && js(ref(aRow) + QStringLiteral(".state.parameter.maximum")).toDouble() == 4
                && js(ref(aRow) + QStringLiteral(".state.parameter.step")).toDouble() == 0.5;
        })) {
        return fail("editing bounds and step must update the slider configuration");
    }
    slide(aRow, 1.7);
    if (!wait([&] {
            return lineMatches(1.5, 1);
        })) {
        return fail("slider changes must respect an explicit step");
    }
    js(QStringLiteral("(() => {const r=%1;r.minimum.value='5';r.minimum.dispatchEvent("
                      "new Event('change',{bubbles:true}));})()")
            .arg(ref(aRow)));
    if (js(ref(aRow) + QStringLiteral(".error.hidden")).toBool() || !lineMatches(1.5, 1)) {
        return fail("invalid bounds must show an error without changing the last valid graph");
    }
    // Native list bridges must reject invalid bounds as well as browser inputs.
    list->parameterRange(aRow, 5, 4, -1);
    settle();
    if (js(ref(aRow) + QStringLiteral(".state.parameter.minimum")).toDouble() != -2) {
        return fail("native slider validation must preserve valid bounds");
    }
    js(QStringLiteral("(() => {const r=%1;r.minimum.value='-2';r.maximum.value='4';r.step.value='';"
                      "r.step.dispatchEvent(new Event('change',{bubbles:true}));})()")
            .arg(ref(aRow)));
    if (!wait([&] {
            return js(ref(aRow) + QStringLiteral(".state.parameter.step")).toDouble() == 0;
        })) {
        return fail("an empty step must restore continuous slider movement");
    }
    slide(aRow, 2.25);
    if (!wait([&] {
            return lineMatches(2.25, 1);
        })) {
        return fail("continuous sliders must support fractional values");
    }
    // The existing 3D editor must use the same value and update when 2D changes it.
    list = surfaceList;
    model = surfaceModel;
    page = surfacePage;
    QMetaObject::invokeMethod(&window, "tabChanged", Q_ARG(int, 2));
    put(surfaceRow, QStringLiteral("z=a*x+y")); // This row is in Text mode.
    auto surfaceMatches = [&](double a) {
        auto *surface = surfaceAt(0);
        if (!surface) {
            return false;
        }
        surface->update(QVector3D(), QVector3D());
        for (const auto &point : surface->vertices()) {
            if (std::abs(point.z() - a * point.x() - point.y()) > 1e-4) {
                return false;
            }
        }
        return !surface->vertices().isEmpty();
    };
    if (!wait([&] {
            return surfaceMatches(2.25);
        })) {
        return fail("3D must use the parameter value defined in 2D");
    }
    const QString aSurfaceRow = parameterId(QStringLiteral("a"));
    if (js(ref(aSurfaceRow) + QStringLiteral(".state.parameter.step")).toDouble() != 0.01) {
        return fail("3D must use its own default step of 0.01 rather than inheriting the 2D step");
    }
    slide(aSurfaceRow, 2.347);
    if (!wait([&] {
            return surfaceMatches(2.35);
        })) {
        return fail("3D sliders must use hundredth steps and update the actual surface");
    }
    slide(aSurfaceRow, 3);
    if (!wait([&] {
            return surfaceMatches(3);
        })) {
        return fail("moving the 3D slider must rebuild surface vertices");
    }
    list = list2d;
    model = model2d;
    page = browser->page();
    QMetaObject::invokeMethod(&window, "tabChanged", Q_ARG(int, 1));
    if (!wait([&] {
            return lineMatches(3, 1);
        })) {
        return fail("a slider change in 3D must also update the 2D curve");
    }
    // Editing a definition changes the same shared parameter, including renaming.
    put(aRow, QStringLiteral("c=2"));
    if (!wait([&] {
            return parameterId(QStringLiteral("a")).isEmpty() && parameterId(QStringLiteral("c")) == aRow;
        })) {
        return fail("renaming a parameter must move its definition instead of duplicating it");
    }
    if (!wait([&] {
            return js(ref(parameterGraph) + QStringLiteral(".state.missing.includes('a')")).toBool();
        })) {
        return fail("renaming a referenced parameter must offer its undefined old name again");
    }
    js(ref(bRow) + QStringLiteral(".remove.click()"));
    if (!wait([&] {
            return parameterId(QStringLiteral("b")).isEmpty()
                && js(ref(parameterGraph) + QStringLiteral(".state.missing.includes('b')")).toBool();
        })) {
        return fail("deleting a slider must remove its definition and offer it again where referenced");
    }
    puts("PASS: ax+b offers sliders; values, editable bounds, continuous/explicit steps, shared 2D/3D updates, rename "
         "and deletion work");
    if (qEnvironmentVariableIsSet("KALGEBRA_CHECK_SLIDERS_SCREENSHOT")) {
        js(ref(parameterGraph) + QStringLiteral(".suggestions.querySelector('button[data-name=\"\"]').click()"));
        settle();
        window.grab().save(qEnvironmentVariable("KALGEBRA_CHECK_SLIDERS_SCREENSHOT"));
    }
    auto *graphTabs = window.findChild<QTabWidget *>(QStringLiteral("graph_tabs"));
    graphTabs->setCurrentIndex(3);
    settle();
    auto *dictionaryDock = window.findChild<QDockWidget *>(QStringLiteral("dictionary_operations"));
    auto *operations = window.findChild<QListView *>(QStringLiteral("dictionary_operations_list"));
    auto *dictionaryFilter = window.findChild<QLineEdit *>(QStringLiteral("dictionary_filter"));
    if (!dictionaryDock || !operations || !dictionaryFilter || dictionaryDock->width() > 340
        || qAbs(operations->width() - dictionaryFilter->width()) > 1) {
        return fail("Dictionary must open compactly with the list filling its dock width");
    }
    window.resizeDocks({ dictionaryDock }, { 450 }, Qt::Horizontal);
    settle();
    const int manualWidth = dictionaryDock->width();
    if (qAbs(operations->width() - dictionaryFilter->width()) > 1) {
        return fail("resizing Dictionary must not leave a blank strip beside its list");
    }
    graphTabs->setCurrentIndex(1);
    settle();
    graphTabs->setCurrentIndex(3);
    settle();
    if (qAbs(dictionaryDock->width() - manualWidth) > 2) {
        return fail("returning to Dictionary must preserve its manually resized width");
    }
    puts("PASS: Dictionary opens compactly, fills its panel and preserves manual resizing");
    return 0;
}
