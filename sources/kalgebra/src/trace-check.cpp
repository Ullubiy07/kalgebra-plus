#include <QApplication>
#include <QImage>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QRegularExpression>
#include <analitza/expression.h>
#include <analitza/variables.h>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/plotsmodel.h>
#include <cmath>
#include <cstdio>

class TraceView final : public Analitza::PlotsView2D {
public:
    using Analitza::Plotter2D::toWidget;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Analitza::PlotsModel model;
    QItemSelectionModel selection(&model);
    TraceView view;
    view.resize(800, 600);
    view.setModel(&model);
    view.setSelectionModel(&selection);
    view.setViewport(QRectF(-5, 5, 10, -10));
    view.setBackgroundColor(QColor(QStringLiteral("#141718")));
    view.setGridColor(QColor(QStringLiteral("#3b4146")));
    view.setTicksShown(Qt::Horizontal | Qt::Vertical);
    QPalette palette = app.palette();
    palette.setColor(QPalette::Text, Qt::white);
    app.setPalette(palette);
    view.setPalette(palette);
    view.show();
    app.processEvents();
    auto fail = [](const char *message) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    };
    const QColor blue(QStringLiteral("#36a9e1"));
    auto add = [&](const QString &source, const QColor &color, bool bounded = false) {
        auto request = Analitza::PlotsFactory::self()->requestPlot(
            Analitza::Expression(source), Analitza::Dim2D, QSharedPointer<Analitza::Variables>::create());
        if (!request.canDraw()) {
            qFatal("Cannot build trace test curve");
        }
        auto *curve = dynamic_cast<Analitza::PlaneCurve *>(request.create(color, source));
        if (bounded && !curve->setInterval(QStringLiteral("x"), 1, 2)) {
            qFatal("Cannot set trace test interval");
        }
        model.addPlot(curve);
        app.processEvents();
        return curve;
    };
    add(QStringLiteral("x->x^2"), blue);
    add(QStringLiteral("y->2"), Qt::red);
    QPointF traced;
    int traceReports = 0;
    QObject::connect(&view, &Analitza::PlotsView2D::status, [&](const QString &text) {
        const auto match = QRegularExpression(QStringLiteral("^x=([^ ]+) y=(.+)$")).match(text);
        if (match.hasMatch()) {
            traced = QPointF(match.captured(1).toDouble(), match.captured(2).toDouble());
            ++traceReports;
        }
    });
    auto mouse = [&](QEvent::Type type, QPointF position, Qt::MouseButton button, Qt::MouseButtons buttons,
                     Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QMouseEvent event(type, position, position, button, buttons, modifiers);
        QApplication::sendEvent(&view, &event);
        app.processEvents();
    };
    auto click = [&](QPointF point) {
        const QPointF position = view.toWidget(point);
        mouse(QEvent::MouseButtonPress, position, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, position, Qt::LeftButton, Qt::NoButton);
    };
    auto escape = [&] {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&view, &event);
        app.processEvents();
    };
    auto closeTo = [&](QPointF point) {
        return QLineF(traced, point).length() < 1e-4;
    };
    auto curveInk = [&](QPointF worldPoint) {
        const QImage image = view.grab().toImage();
        const QPoint center = (view.toWidget(worldPoint) * image.devicePixelRatio()).toPoint();
        int ink = 0;
        for (int x = center.x() - 6; x <= center.x() + 6; ++x) {
            for (int y = center.y() - 6; y <= center.y() + 6; ++y) {
                const auto color = image.pixelColor(x, y);
                ink += color.blue() - color.red() > 70;
            }
        }
        return ink;
    };
    const int normalInk = curveInk(QPointF(-1.5, 2.25));
    const QRectF viewport = view.definedViewport();
    click(QPointF(1.5, 2.25));
    if (selection.currentIndex().row() != 0 || !closeTo(QPointF(1.5, 2.25)) || view.definedViewport() != viewport
        || curveInk(QPointF(-1.5, 2.25)) <= normalInk) {
        return fail("clicking a curve must select and thicken it, show its point, and preserve the viewport");
    }
    const QPointF start = view.toWidget(QPointF(1.5, 2.25));
    const QPointF destination = view.toWidget(QPointF(1, 1));
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, destination, Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, destination, Qt::LeftButton, Qt::NoButton);
    if (!closeTo(QPointF(1, 1)) || view.definedViewport() != viewport) {
        return fail("dragging a point must follow its curve without panning");
    }
    puts("PASS: a click selects/thickens the curve and dragging its coordinate point preserves the viewport");
    click(QPointF(2, -2));
    const QPointF verticalStart = view.toWidget(QPointF(2, -2));
    const QPointF verticalEnd = view.toWidget(QPointF(2.5, -1));
    mouse(QEvent::MouseButtonPress, verticalStart, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, verticalEnd, Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, verticalEnd, Qt::LeftButton, Qt::NoButton);
    if (selection.currentIndex().row() != 1 || !closeTo(QPointF(2, -1))) {
        return fail("vertical curves must also support tracing");
    }
    mouse(QEvent::MouseButtonPress, view.toWidget(QPointF(2, -1)), Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, view.toWidget(QPointF(2, 4)), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, view.toWidget(QPointF(2, 4)), Qt::LeftButton, Qt::NoButton);
    // Both curves cross here; grabbing the dot must retain the vertical curve.
    mouse(QEvent::MouseButtonPress, view.toWidget(QPointF(2, 4)), Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, view.toWidget(QPointF(2, 3)), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, view.toWidget(QPointF(2, 3)), Qt::LeftButton, Qt::NoButton);
    if (selection.currentIndex().row() != 1 || !closeTo(QPointF(2, 3))) {
        return fail("grabbing a point at an intersection must retain its selected curve");
    }
    escape();
    if (selection.currentIndex().isValid()) {
        return fail("Escape must clear tracing and its curve selection");
    }
    const QPointF panStart = view.toWidget(QPointF(-3, -3));
    mouse(QEvent::MouseButtonPress, panStart, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, panStart + QPointF(30.25, 10.5), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, panStart + QPointF(30.25, 10.5), Qt::LeftButton, Qt::NoButton);
    if (view.definedViewport() == viewport) {
        return fail("dragging empty space must still pan the graph");
    }
    view.setViewport(viewport);
    click(QPointF(1.5, 2.25));
    click(QPointF(-3, -3));
    if (selection.currentIndex().isValid()) {
        return fail("clicking empty space must dismiss the point");
    }
    const QPointF selectionStart = view.toWidget(QPointF(-2, 4));
    const QPointF selectionEnd = view.toWidget(QPointF(1, -2));
    mouse(QEvent::MouseButtonPress, selectionStart, Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
    mouse(QEvent::MouseMove, selectionEnd, Qt::NoButton, Qt::LeftButton, Qt::ControlModifier);
    mouse(QEvent::MouseButtonRelease, selectionEnd, Qt::LeftButton, Qt::NoButton, Qt::ControlModifier);
    if (view.currentViewport().width() >= viewport.width()) {
        return fail("Ctrl+drag must retain rectangle zoom");
    }
    view.setViewport(viewport);
    model.clear();
    add(QStringLiteral("x->x^(1/2)"), blue);
    click(QPointF(0, 0));
    if (!selection.currentIndex().isValid() || !closeTo(QPointF(0, 0))) {
        return fail("a valid point at the origin must be traceable");
    }
    // Match FormulaList: ranges are applied before the new curve is sampled.
    model.clear();
    auto *root = add(QStringLiteral("x->x^(1/2)"), blue, true);
    click(QPointF(1, 1));
    mouse(QEvent::MouseButtonPress, view.toWidget(QPointF(1, 1)), Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, view.toWidget(QPointF(-3, -1)), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, view.toWidget(QPointF(-3, -1)), Qt::LeftButton, Qt::NoButton);
    if (traced.x() < 1 || traced.x() > 2 || std::abs(traced.y() * traced.y() - traced.x()) > 1e-4) {
        std::fprintf(stderr, "range trace=(%.15g, %.15g), selected=%d, first=(%.15g, %.15g)\n", traced.x(), traced.y(),
            selection.currentIndex().row(), root->points().first().x(), root->points().first().y());
        return fail("tracing must stay inside the curve domain and configured interval");
    }
    root->setVisible(false);
    app.processEvents();
    const int beforeHiddenClick = traceReports;
    click(QPointF(1, 1));
    if (traceReports != beforeHiddenClick) {
        return fail("hidden curves must not be traceable");
    }
    model.clear();
    app.processEvents();
    add(QStringLiteral("x->1/x"), blue);
    click(QPointF(0, 0));
    if (selection.currentIndex().isValid()) {
        return fail("tracing must never bridge a discontinuity");
    }
    click(QPointF(1, 1));
    model.clear();
    view.grab();
    if (selection.currentIndex().isValid()) {
        return fail("removing the selected curve must safely discard the point");
    }
    puts("PASS: vertical curves, origin, intervals, domain gaps, hiding/removal, empty-space pan and Ctrl zoom remain "
         "safe");
    if (qEnvironmentVariableIsSet("KALGEBRA_TRACE_SCREENSHOT")) {
        add(QStringLiteral("x->x^2"), blue);
        click(QPointF(1.5, 2.25));
        view.grab().save(qEnvironmentVariable("KALGEBRA_TRACE_SCREENSHOT"));
    }
    return 0;
}
