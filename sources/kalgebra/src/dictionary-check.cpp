#include "dictionary.h"
#include <QAction>
#include <QApplication>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QMouseEvent>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/plotsmodel.h>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Dictionary dictionary;
    dictionary.resize(900, 700);
    dictionary.show();
    app.processEvents();
    auto fail = [](const char *message) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    };
    auto *model = dictionary.model();
    const QStringList firstNames { QStringLiteral("root"), QStringLiteral("abs"), QStringLiteral("sin"),
        QStringLiteral("cos"), QStringLiteral("tan"), QStringLiteral("cot") };
    for (int i = 0; i < firstNames.size(); ++i) {
        if (model->index(i, 0).data().toString() != firstNames[i]) {
            return fail("Dictionary must begin with root, abs, sin, cos, tan, cot in Functions order");
        }
    }
    auto *information = dictionary.findChild<QGroupBox *>(QStringLiteral("dictionary_information"));
    auto *graph = dictionary.findChild<Analitza::PlotsView2D *>(QStringLiteral("dictionary_plot"));
    if (!information || !graph || graph->isReadOnly() || graph->ticksShown() != (Qt::Horizontal | Qt::Vertical)) {
        return fail("Dictionary must expose the normal interactive graph with axis numbers");
    }
    const QRectF defaultViewport(-8.75, 8.75, 17.5, -17.5);
    if (graph->definedViewport() != defaultViewport) {
        return fail("Dictionary must use the same initial zoom as the main graph");
    }
    auto choose = [&](const QString &name) {
        for (int row = 0; row < model->rowCount(); ++row) {
            const auto index = model->index(row, 0);
            if (index.data().toString() == name) {
                dictionary.activated(index, QModelIndex());
                app.processEvents();
                return true;
            }
        }
        return false;
    };
    auto textFits = [&] {
        for (auto *label : information->findChildren<QLabel *>()) {
            if (label->wordWrap() && label->height() < label->heightForWidth(label->width())) {
                std::fprintf(stderr, "Clipped label: %s (%dx%d, needs %d high)\n", qPrintable(label->text()),
                    label->width(), label->height(), label->heightForWidth(label->width()));
                return false;
            }
        }
        return true;
    };
    if (!choose(QStringLiteral("sin")) || graph->model()->rowCount() != 1) {
        return fail("selecting sin must populate the information and graph");
    }
    if (information->height() > dictionary.height() / 3 || information->width() > 520 || information->x() > 20
        || graph->geometry() != dictionary.rect() || information->parentWidget() != graph || !textFits()) {
        std::fprintf(stderr, "Information=%dx%d at x=%d, graph height=%d\n", information->width(),
            information->height(), information->x(), graph->QWidget::height());
        return fail("Information must overlay the full-size graph in the upper-left corner");
    }
    const int compactHeight = information->height();
    const int sinWidth = information->width();
    choose(QStringLiteral("diff"));
    if (information->width() >= sinWidth || !textFits()) {
        return fail("short information must shrink to its content instead of leaving an empty wide card");
    }
    choose(QStringLiteral("sin"));
    const QPointF start(25, graph->QWidget::height() - 25);
    auto mouse = [&](QEvent::Type type, QPointF position, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, position, position, button, buttons, Qt::NoModifier);
        QApplication::sendEvent(graph, &event);
        app.processEvents();
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(30, 15), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(30, 15), Qt::LeftButton, Qt::NoButton);
    if (graph->definedViewport() == defaultViewport) {
        return fail("Dictionary graph must pan with the mouse");
    }
    if (graph->actions().size() != 3) {
        return fail("Dictionary graph must offer grid, labels and reset actions");
    }
    graph->actions()[0]->trigger();
    if (graph->showGrid()) {
        return fail("Dictionary grid action must affect its own graph");
    }
    graph->actions()[0]->trigger();
    graph->actions()[1]->trigger();
    if (graph->ticksShown()) {
        return fail("Dictionary labels action must toggle its axis numbers");
    }
    graph->actions()[1]->trigger();
    graph->actions()[2]->trigger();
    if (graph->definedViewport() != defaultViewport) {
        return fail("Dictionary reset must restore its default viewport");
    }
    // Every native operation can be browsed, including non-plottable examples.
    for (int row = 0; row < model->rowCount(); ++row) {
        dictionary.activated(model->index(row, 0), QModelIndex());
        app.processEvents();
        if (graph->model()->rowCount() > 1) {
            return fail("changing operations must replace the previous preview");
        }
        if (!textFits()) {
            return fail("operation information must fit without vertically clipping wrapped text");
        }
    }
    dictionary.setFilter(QStringLiteral("SIN"));
    if (model->rowCount() < 2) {
        return fail("Dictionary search must match function names case-insensitively");
    }
    for (int row = 0; row < model->rowCount(); ++row) {
        if (!model->index(row, 0).data().toString().contains(QStringLiteral("sin"), Qt::CaseInsensitive)) {
            return fail("Dictionary search must filter operation names");
        }
    }
    dictionary.setFilter(QString());
    choose(QStringLiteral("sin"));
    if (information->height() > compactHeight + 2) {
        return fail("information must shrink again after browsing longer descriptions");
    }
    dictionary.resize(450, 600);
    app.processEvents();
    if (information->width() > dictionary.width() || graph->QWidget::height() < dictionary.height() / 2
        || !textFits()) {
        return fail("Dictionary must remain usable in a narrow window");
    }
    dictionary.activated(QModelIndex(), QModelIndex());
    if (graph->model()->rowCount() != 0) {
        return fail("clearing selection must clear the curve");
    }
    puts("PASS: popular operation ordering, compact information overlay, full-size interactive graph, all operation "
         "previews, "
         "case-insensitive search and narrow layout");
    if (qEnvironmentVariableIsSet("KALGEBRA_DICTIONARY_SCREENSHOT")) {
        dictionary.resize(1000, 750);
        choose(QStringLiteral("sin"));
        graph->resetViewport();
        app.processEvents();
        dictionary.grab().save(qEnvironmentVariable("KALGEBRA_DICTIONARY_SCREENSHOT"));
    }
    return 0;
}
