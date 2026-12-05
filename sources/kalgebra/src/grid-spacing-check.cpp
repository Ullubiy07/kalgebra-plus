#include <QApplication>
#include <QFontMetricsF>
#include <QImage>
#include <QPaintEngine>
#include <QPainter>
#include <QSet>
#include <QVector>
#include <algorithm>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/plotsmodel.h>
#include <cmath>
#include <cstdio>

struct TextLabel {
    QString text;
    QRectF rect;
};

// Record actual painter output, including text and grid lines. This checks the
// rendered result without exposing implementation-only grid getters in Analitza.
class RecordingEngine final : public QPaintEngine {
public:
    RecordingEngine()
        : QPaintEngine(AllFeatures)
    {
    }
    bool begin(QPaintDevice *) override
    {
        setActive(true);
        return true;
    }
    bool end() override
    {
        setActive(false);
        return true;
    }
    Type type() const override
    {
        return User;
    }
    void updateState(const QPaintEngineState &state) override
    {
        if (state.state() & DirtyPen) {
            pen = state.pen();
        }
        if (state.state() & DirtyTransform) {
            transform = state.transform();
        }
    }
    void drawPixmap(const QRectF &, const QPixmap &, const QRectF &) override { }
    void drawPath(const QPainterPath &) override { }
    void drawRects(const QRectF *, int) override { }
    void drawLines(const QLineF *lines, int count) override
    {
        for (int i = 0; i < count; ++i) {
            const auto line = transform.map(lines[i]);
            if (std::abs(line.x1() - line.x2()) < 1e-7 && line.length() > 100) {
                vertical.append(qMakePair(pen.color(), line.x1()));
            }
        }
    }
    void drawTextItem(const QPointF &position, const QTextItem &item) override
    {
        labels.append({ item.text(),
            transform.mapRect(
                QRectF(position.x(), position.y() - item.ascent(), item.width(), item.ascent() + item.descent())) });
    }
    QPen pen;
    QTransform transform;
    QVector<QPair<QColor, double>> vertical;
    QVector<TextLabel> labels;
};

class RecordingDevice final : public QPaintDevice {
public:
    explicit RecordingDevice(QSize size)
        : size(size)
    {
    }
    QPaintEngine *paintEngine() const override
    {
        return const_cast<RecordingEngine *>(&engine);
    }
    int metric(PaintDeviceMetric metric) const override
    {
        switch (metric) {
        case PdmWidth:
            return size.width();
        case PdmHeight:
            return size.height();
        case PdmWidthMM:
            return qRound(size.width() * 25.4 / 96);
        case PdmHeightMM:
            return qRound(size.height() * 25.4 / 96);
        case PdmDepth:
            return 32;
        case PdmDpiX:
        case PdmDpiY:
        case PdmPhysicalDpiX:
        case PdmPhysicalDpiY:
            return 96;
        case PdmDevicePixelRatio:
            return 1;
        case PdmDevicePixelRatioScaled:
            return QPaintDevice::devicePixelRatioFScale();
        default:
            return 0;
        }
    }
    QSize size;
    RecordingEngine engine;
};

class GridProbe final : public Analitza::PlotsView2D {
public:
    int paintCount = 0;
    using Analitza::Plotter2D::toWidget;
    void record(QPaintDevice *device)
    {
        drawGrid(device);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == this && event->type() == QEvent::Paint) {
            ++paintCount;
        }
        return QWidget::eventFilter(watched, event);
    }
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    GridProbe view;
    view.installEventFilter(&view);
    Analitza::PlotsModel model;
    view.setModel(&model);
    view.resize(800, 600);
    view.setBackgroundColor(Qt::white);
    const QColor majorColor(QStringLiteral("#405060"));
    view.setGridColor(majorColor);
    view.setTicksShown(Qt::Horizontal | Qt::Vertical);
    view.setAutoGridStyle(false);
    view.setGridStyleHint(Analitza::Squares);
    view.show();
    app.processEvents();
    auto fail = [](const char *message) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    };
    const QRectF initialViewport = view.definedViewport();
    if (initialViewport != QRectF(-8.75, 8.75, 17.5, -17.5)) {
        return fail("the initial view must use the 17.5-unit span");
    }
    view.setViewport(QRectF(-10, 10, 20, -20));
    view.resetViewport();
    if (view.definedViewport() != initialViewport) {
        return fail("Reset View must restore the initial zoom");
    }
    app.processEvents();
    const int paintsBefore = view.paintCount;
    const QPointF pressPosition(250.25, 200.25);
    auto sendMouse = [&](QEvent::Type type, QPointF position, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, position, position, button, buttons, Qt::NoModifier);
        QApplication::sendEvent(&view, &event);
    };
    const QRectF panViewport = view.currentViewport();
    sendMouse(QEvent::MouseButtonPress, pressPosition, Qt::LeftButton, Qt::LeftButton);
    for (double offset : { 0.125, 0.25, 100.375, -80.25, 0.125, 0.0 }) {
        const QPointF delta(offset, offset * 0.5);
        sendMouse(QEvent::MouseMove, pressPosition + delta, Qt::NoButton, Qt::LeftButton);
        const QPointF expected(-delta.x() * panViewport.width() / view.QWidget::width(),
            -delta.y() * panViewport.height() / view.QWidget::height());
        const QPointF actual = view.definedViewport().topLeft() - initialViewport.topLeft();
        if (QLineF(expected, actual).length() > 1e-10) {
            return fail("panning must retain fractional coordinates and return exactly to its anchor");
        }
    }
    sendMouse(QEvent::MouseButtonRelease, pressPosition, Qt::LeftButton, Qt::NoButton);
    if (view.paintCount != paintsBefore) {
        return fail("mouse events must schedule painting instead of rendering synchronously for every event");
    }
    app.processEvents();
    if (view.paintCount != paintsBefore + 1) {
        return fail("a burst of pan events must coalesce into one paint");
    }
    puts("PASS: fractional back-and-forth panning follows the pointer without drift or duplicate paints");
    auto setSpan = [&](double span, double x = 0, double y = 0) {
        const double vertical = span * view.QWidget::height() / view.QWidget::width();
        view.setViewport(QRectF(x - span / 2, y + vertical / 2, span, -vertical));
        app.processEvents();
    };
    auto spacing = [&](const RecordingEngine &engine, const QColor &color) {
        QVector<double> positions;
        for (const auto &line : engine.vertical) {
            if (line.first == color && line.second >= -1e-7 && line.second <= view.QWidget::width() + 1e-7) {
                positions.append(line.second);
            }
        }
        std::sort(positions.begin(), positions.end());
        double gap = 1e100;
        for (int i = 1; i < positions.size(); ++i) {
            if (positions[i] - positions[i - 1] > 1e-7) {
                gap = qMin(gap, positions[i] - positions[i - 1]);
            }
        }
        return gap;
    };
    auto worldStep = [&](const RecordingEngine &engine) {
        const double scale = view.toWidget(QPointF(1, 0)).x() - view.toWidget(QPointF(0, 0)).x();
        return spacing(engine, majorColor) / scale;
    };
    struct StrokeSample {
        QPointF point;
        QColor color;
        bool vertical;
    };
    const QColor minorColor(qRound(0.4 * majorColor.red() + 0.6 * 255), qRound(0.4 * majorColor.green() + 0.6 * 255),
        qRound(0.4 * majorColor.blue() + 0.6 * 255));
    const QColor axisColor(100, 100, 255);
    const QVector<StrokeSample> samples {
        { QPointF(1, 0.37), majorColor, true },
        { QPointF(0.2, 0.37), minorColor, true },
        { QPointF(0.37, 1), majorColor, false },
        { QPointF(0.37, 0.2), minorColor, false },
        { QPointF(0, 0.37), axisColor, true },
        { QPointF(0.37, 0), axisColor, false },
    };
    for (double dpr : { 1.0, 1.25, 1.5, 2.0 }) {
        for (int frame = 0; frame < 24; ++frame) {
            const double shift = frame * 0.125 * 10 / view.QWidget::width();
            setSpan(10, shift, shift);
            QImage image((QSizeF(view.size()) * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(dpr);
            image.fill(Qt::white);
            view.record(&image);
            for (const auto &sample : samples) {
                const QPointF position = view.toWidget(sample.point) * dpr;
                int thickness = 0;
                for (int offset = -4; offset <= 4; ++offset) {
                    const QPoint pixel = position.toPoint() + (sample.vertical ? QPoint(offset, 0) : QPoint(0, offset));
                    if (image.pixelColor(pixel) == sample.color) {
                        ++thickness;
                    }
                }
                if (thickness != qRound(dpr)) {
                    std::fprintf(stderr, "DPR %.2f, frame %d: stroke has %d physical pixels instead of %d\n", dpr,
                        frame, thickness, qRound(dpr));
                    return fail("grid and axis brightness must stay constant during fractional-pixel panning");
                }
            }
            for (bool vertical : { true, false }) {
                const QPointF baseline = view.toWidget(vertical ? QPointF(1, 0.37) : QPointF(0.37, 1)) * dpr;
                const QPointF crossing = view.toWidget(vertical ? QPointF(1, 0.2) : QPointF(0.2, 1)) * dpr;
                int strokeOffset = -5;
                for (int offset = -4; offset <= 4; ++offset) {
                    const QPoint pixel = baseline.toPoint() + (vertical ? QPoint(offset, 0) : QPoint(0, offset));
                    if (image.pixelColor(pixel) == majorColor) {
                        strokeOffset = offset;
                        break;
                    }
                }
                if (strokeOffset == -5) {
                    return fail("major stroke is missing before the crossing");
                }
                for (int along = -4; along <= 4; ++along) {
                    const QPoint pixel
                        = crossing.toPoint() + (vertical ? QPoint(strokeOffset, along) : QPoint(along, strokeOffset));
                    if (image.pixelColor(pixel) != majorColor) {
                        return fail("minor lines must not cut dark notches into major lines at intersections");
                    }
                }
            }
        }
    }
    puts("PASS: grid lines retain their physical pixel width while panning at 100%, 125%, 150% and 200%");
    for (double step : { 2., 1., 0.5, 0.2, 0.1, 0.05, 0.02, 0.01, 2e-6, 1e-6, 1e-12 }) {
        setSpan(step * 10);
        RecordingDevice device(view.size());
        view.record(&device);
        if (std::abs(worldStep(device.engine) - step) > step * 1e-8) {
            return fail("major steps must follow 2,1,0.5,0.2,0.1");
        }
        const int subdivisions = std::abs(step / std::pow(10, std::floor(std::log10(step))) - 2) < 1e-8 ? 4 : 5;
        QColor minor;
        minor.setRed(qRound(0.4 * majorColor.red() + 0.6 * 255));
        minor.setGreen(qRound(0.4 * majorColor.green() + 0.6 * 255));
        minor.setBlue(qRound(0.4 * majorColor.blue() + 0.6 * 255));
        if (std::abs(spacing(device.engine, minor) * subdivisions - spacing(device.engine, majorColor)) > 1e-6) {
            return fail("minor grid subdivisions must match the selected major step");
        }
        int zeroCount = 0;
        QVector<QRectF> numericRects;
        for (const auto &label : device.engine.labels) {
            bool numeric = false;
            const double value = label.text.toDouble(&numeric);
            if (!numeric) {
                continue;
            }
            if (label.text == QStringLiteral("0")) {
                ++zeroCount;
            }
            if (std::abs(value / step - std::round(value / step)) > 1e-7) {
                return fail("numbers must align with major grid lines");
            }
            if (!QRectF(0, 0, view.QWidget::width(), view.QWidget::height()).contains(label.rect)) {
                return fail("numeric labels must remain inside the graph");
            }
            for (const auto &other : numericRects) {
                if (other.intersects(label.rect)) {
                    return fail("numeric labels must not overlap");
                }
            }
            numericRects.append(label.rect);
        }
        if (zeroCount != 1 || numericRects.size() < 5) {
            return fail("axes must show regular numbers and a single origin label");
        }
    }
    puts("PASS: painter output has 1-2-5 major steps, matching minor lines, aligned numbers and a single "
         "nonoverlapping zero");
    double previous = 0;
    for (double span = 25; span > 0.08; span *= 0.97) {
        setSpan(span);
        RecordingDevice device(view.size());
        view.record(&device);
        const double step = worldStep(device.engine);
        if (previous && (previous / step > 2.500001 || step > previous * 1.000001)) {
            return fail("zoom must never produce the former tenfold jump");
        }
        previous = step;
    }
    for (int width : { 400, 800, 1200 }) {
        view.resize(width, 600);
        app.processEvents();
        setSpan(20);
        RecordingDevice device(view.size());
        view.record(&device);
        const double pixels = spacing(device.engine, majorColor);
        if (pixels < 49 || pixels > 128) {
            return fail("major grid density must adapt to the graph's pixel size");
        }
    }
    view.resize(800, 600);
    app.processEvents();
    setSpan(20, 1000, 1000);
    RecordingDevice panned(view.size());
    view.record(&panned);
    int pannedLabels = 0;
    for (const auto &label : panned.engine.labels) {
        bool numeric = false;
        label.text.toDouble(&numeric);
        if (numeric) {
            ++pannedLabels;
            if (!QRectF(0, 0, 800, 600).contains(label.rect)) {
                return fail("panned labels must remain at visible graph edges");
            }
        }
    }
    if (pannedLabels < 4) {
        return fail("numbers must remain useful when the origin is outside the viewport");
    }
    puts("PASS: continuous zoom, resizing and panning preserve usable grid density and visible labels");
    if (qEnvironmentVariableIsSet("KALGEBRA_GRID_SCREENSHOT")) {
        setSpan(2);
        view.grab().save(qEnvironmentVariable("KALGEBRA_GRID_SCREENSHOT"));
        QPalette dark = app.palette();
        dark.setColor(QPalette::Text, QColor(QStringLiteral("#eff0f1")));
        app.setPalette(dark);
        view.setBackgroundColor(QColor(QStringLiteral("#141718")));
        view.setGridColor(QColor(QStringLiteral("#3b4146")));
        view.grab().save(qEnvironmentVariable("KALGEBRA_GRID_SCREENSHOT") + QStringLiteral("-dark.png"));
    }
    return 0;
}
