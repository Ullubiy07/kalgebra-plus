#include <QApplication>
#include <QElapsedTimer>
#include <QOpenGLFunctions>
#include <QThread>
#include <analitza/expression.h>
#include <analitza/variables.h>
#include <analitzagui/plotsview3d_es.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/plotsmodel.h>
#include <analitzaplot/surface.h>
#include <cstdio>
#include <set>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Analitza::PlotsModel model;
    auto request = Analitza::PlotsFactory::self()->requestPlot(
        Analitza::Expression(QStringLiteral("(x,y)->3*sin((x^2+y^2)^(1/2))")), Analitza::Dim3D,
        QSharedPointer<Analitza::Variables>::create());
    if (!request.canDraw()) {
        std::fprintf(stderr, "FAIL: %s\n", qPrintable(request.errors().join(QStringLiteral("; "))));
        return 1;
    }
    auto *surface = dynamic_cast<Analitza::Surface *>(request.create(QColor(220, 65, 60), QStringLiteral("waves")));
    if (!surface) {
        return 2;
    }
    surface->setInterval(QStringLiteral("x"), -8, 8);
    surface->setInterval(QStringLiteral("y"), -8, 8);
    model.addPlot(surface);
    Analitza::PlotsView3DES graph;
    graph.setWindowTitle(QStringLiteral("KAlgebra+ — 3D lighting check"));
    graph.resize(900, 700);
    graph.setModel(&model);
    graph.show();
    auto settle = [&] {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 500) {
            app.processEvents();
            QThread::msleep(10);
        }
    };
    settle();
    if (!graph.isValid()) {
        std::fputs("FAIL: a working OpenGL display is required\n", stderr);
        return 3;
    }
    const auto image = graph.grabFramebuffer();
    if (image.isNull()) {
        return 4;
    }
    std::set<int> shades;
    int surfacePixels = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const auto color = image.pixelColor(x, y);
            if (color.red() > color.green() * 1.5 && color.red() > color.blue() * 1.5) {
                shades.insert(color.red());
                ++surfacePixels;
            }
        }
    }
    if (surfacePixels < 10000 || shades.size() < 40 || *shades.rbegin() - *shades.begin() < 100) {
        std::fprintf(stderr, "FAIL: missing surface or insufficient lighting contrast (%d pixels, %zu shades)\n",
            surfacePixels, shades.size());
        return 5;
    }
    const auto screenshot = qEnvironmentVariable("KALGEBRA_LIGHTING_SCREENSHOT");
    if (!screenshot.isEmpty() && !image.save(screenshot)) {
        return 6;
    }
    for (auto style : { Analitza::Wired, Analitza::Dots, Analitza::Solid }) {
        graph.setPlotStyle(style);
        settle();
        if (graph.grabFramebuffer().isNull()) {
            return 7;
        }
        graph.makeCurrent();
        if (graph.context()->functions()->glGetError() != GL_NO_ERROR) {
            std::fputs("FAIL: OpenGL error while switching surface styles\n", stderr);
            return 8;
        }
        graph.doneCurrent();
    }
    std::printf(
        "PASS: 3D surface has %zu lighting shades; Solid/Wired/Dots render without OpenGL errors\n", shades.size());
    return 0;
}
