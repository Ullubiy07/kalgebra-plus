#include "formulalist.h"
#include "kalgebra.h"
#include "plotparameters.h"
#include <KLocalizedString>
#include <QAction>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <analitzagui/plotsview2d.h>
#include <analitzagui/plotsview3d_es.h>
#include <analitzagui/variablesmodel.h>
#include <analitzaplot/plotsmodel.h>
#include <cmath>

namespace {
QString graphFilter()
{
    return i18n("KAlgebra+ graphs (*.kalgebra)");
}

bool finiteArray(const QJsonValue &value, int count)
{
    if (!value.isArray() || value.toArray().size() != count) {
        return false;
    }
    for (const auto &item : value.toArray()) {
        if (!item.isDouble() || !std::isfinite(item.toDouble())) {
            return false;
        }
    }
    return true;
}

bool validDocument(const QJsonObject &document)
{
    const int dimension = document.value(QStringLiteral("dimension")).toInt();
    if (document.value(QStringLiteral("format")) != QStringLiteral("kalgebra-plus-graph")
        || document.value(QStringLiteral("version")).toInt() != 1 || (dimension != 2 && dimension != 3)
        || !document.value(QStringLiteral("rows")).isArray() || !document.value(QStringLiteral("parameters")).isObject()
        || !document.value(QStringLiteral("view")).isObject()) {
        return false;
    }
    const auto rows = document.value(QStringLiteral("rows")).toArray();
    for (const auto &item : rows) {
        if (!item.isObject()) {
            return false;
        }
        const auto row = item.toObject();
        if (!row.value(QStringLiteral("source")).isString()
            || !QColor(row.value(QStringLiteral("color")).toString()).isValid()) {
            return false;
        }
        if (row.value(QStringLiteral("range")).toBool()
            && (!row.value(QStringLiteral("from")).isString() || !row.value(QStringLiteral("to")).isString())) {
            return false;
        }
        const auto name = row.value(QStringLiteral("parameterName")).toString();
        if (!name.isEmpty()
            && (!PlotParameters::validName(name)
                || row.value(QStringLiteral("source")).toString().section(QLatin1Char('='), 0, 0).trimmed() != name)) {
            return false;
        }
    }
    const auto parameters = document.value(QStringLiteral("parameters")).toObject();
    for (auto it = parameters.begin(); it != parameters.end(); ++it) {
        const auto value = it->toObject();
        if (!PlotParameters::validName(it.key()) || !it->isObject()) {
            return false;
        }
        for (const auto &key : { "value", "minimum", "maximum", "step" }) {
            if (!value.value(QLatin1String(key)).isDouble()
                || !std::isfinite(value.value(QLatin1String(key)).toDouble())) {
                return false;
            }
        }
        const double minimum = value.value(QStringLiteral("minimum")).toDouble();
        const double maximum = value.value(QStringLiteral("maximum")).toDouble();
        const double current = value.value(QStringLiteral("value")).toDouble();
        const double step = value.value(QStringLiteral("step")).toDouble();
        if (minimum >= maximum || !std::isfinite(maximum - minimum) || current < minimum || current > maximum
            || step < 0 || step > maximum - minimum) {
            return false;
        }
    }
    const auto view = document.value(QStringLiteral("view")).toObject();
    if (dimension == 2) {
        if (!finiteArray(view.value(QStringLiteral("viewport")), 4)) {
            return false;
        }
        const auto rect = view.value(QStringLiteral("viewport")).toArray();
        return rect[2].toDouble() > 0 && rect[3].toDouble() < 0;
    }
    return (!view.contains(QStringLiteral("center")) || finiteArray(view.value(QStringLiteral("center")), 3))
        && finiteArray(view.value(QStringLiteral("rotation")), 3)
        && view.value(QStringLiteral("fieldOfView")).isDouble()
        && view.value(QStringLiteral("fieldOfView")).toDouble() >= 1
        && view.value(QStringLiteral("fieldOfView")).toDouble() <= 140
        && view.value(QStringLiteral("planeDepth")).isDouble()
        && std::isfinite(view.value(QStringLiteral("planeDepth")).toDouble());
}
}

FormulaList *KAlgebra::graphEditor(int dimension)
{
    if (dimension == 2) {
        return b_tools->findChild<FormulaList *>(QStringLiteral("formula_list"));
    }
    if (!m_formulaList3d) {
        m_formulaList3d = new FormulaList(
            t_model3d, c_varsModel->variables(), m_graphTools, FormulaList::Dimension::ThreeD, m_plotParameters);
        m_graphTools->addWidget(m_formulaList3d);
    }
    return m_formulaList3d;
}

void KAlgebra::openGraph()
{
    const auto path = QFileDialog::getOpenFileName(this, i18n("Open Graph"), QString(), graphFilter());
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!openGraphFile(path, &error)) {
        QMessageBox::warning(this, i18n("Cannot Open Graph"), error);
    }
}

void KAlgebra::saveCurrentGraph(bool saveAs)
{
    const int dimension = m_tabs->currentIndex() == 2 ? 3 : 2;
    QString path = m_graphFiles[dimension - 2];
    if (path.isEmpty() || saveAs) {
        path = QFileDialog::getSaveFileName(this, i18n("Save %1D Graph", dimension),
            path.isEmpty() ? QStringLiteral("%1d-graph.kalgebra").arg(dimension) : path, graphFilter());
        if (path.isEmpty()) {
            return;
        }
        if (!path.endsWith(QStringLiteral(".kalgebra"), Qt::CaseInsensitive)) {
            path += QStringLiteral(".kalgebra");
        }
    }
    saveGraphFile(path, dimension, [this](bool success, const QString &error) {
        if (!success) {
            QMessageBox::warning(this, i18n("Cannot Save Graph"), error);
        }
    });
}

void KAlgebra::saveGraphFile(const QString &path, int dimension, std::function<void(bool, QString)> callback)
{
    if (dimension != 2 && dimension != 3) {
        callback(false, i18n("Choose a 2D or 3D graph."));
        return;
    }
    QJsonObject parameters;
    const auto values = m_plotParameters->values();
    for (auto it = values.begin(); it != values.end(); ++it) {
        parameters[it.key()]
            = QJsonObject { { QStringLiteral("value"), it->value }, { QStringLiteral("minimum"), it->minimum },
                  { QStringLiteral("maximum"), it->maximum }, { QStringLiteral("step"), it->step } };
    }
    QJsonObject view;
    if (dimension == 2) {
        const auto viewport = m_graph2d->definedViewport();
        view = { { QStringLiteral("viewport"),
                     QJsonArray { viewport.x(), viewport.y(), viewport.width(), viewport.height() } },
            { QStringLiteral("background"), m_graph2d->backgroundColor().name() },
            { QStringLiteral("gridColor"), m_graph2d->gridColor().name() },
            { QStringLiteral("keepAspect"), m_graph2d->keepAspectRatio() },
            { QStringLiteral("resolution"), m_resolution2d }, { QStringLiteral("grid"), m_graph2d->showGrid() },
            { QStringLiteral("labels"), int(m_graph2d->ticksShown()) } };
    } else {
        const auto rotation = m_graph3d->rotationAngles();
        const auto center = m_graph3d->viewCenter();
        view = { { QStringLiteral("rotation"), QJsonArray { rotation.x(), rotation.y(), rotation.z() } },
            { QStringLiteral("center"), QJsonArray { center.x(), center.y(), center.z() } },
            { QStringLiteral("fieldOfView"), m_graph3d->fieldOfView() },
            { QStringLiteral("planeDepth"), m_graph3d->referencePlaneDepth() } };
    }
    QPointer<KAlgebra> guard(this);
    graphEditor(dimension)->captureState(
        [guard, path, dimension, parameters, view, callback = std::move(callback)](QJsonArray rows) {
            if (!guard) {
                return;
            }
            const QJsonObject document { { QStringLiteral("format"), QStringLiteral("kalgebra-plus-graph") },
                { QStringLiteral("version"), 1 }, { QStringLiteral("dimension"), dimension },
                { QStringLiteral("rows"), rows }, { QStringLiteral("parameters"), parameters },
                { QStringLiteral("view"), view } };
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly)) {
                callback(false, file.errorString());
                return;
            }
            const auto bytes = QJsonDocument(document).toJson();
            if (file.write(bytes) != bytes.size() || !file.commit()) {
                callback(false, file.errorString());
                return;
            }
            guard->m_graphFiles[dimension - 2] = QFileInfo(path).absoluteFilePath();
            guard->changeStatusBar(i18n("Graph saved"));
            callback(true, QString());
        });
}

bool KAlgebra::openGraphFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    QJsonParseError parseError;
    const auto json = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !json.isObject() || !validDocument(json.object())) {
        if (error) {
            *error = i18n("This is not a supported KAlgebra+ graph file.");
        }
        return false;
    }
    const auto document = json.object();
    const int dimension = document.value(QStringLiteral("dimension")).toInt();
    const auto parameters = document.value(QStringLiteral("parameters")).toObject();
    // Parameters remain shared by the two graph editors, as during normal editing.
    for (auto it = parameters.begin(); it != parameters.end(); ++it) {
        const auto value = it->toObject();
        m_plotParameters->define(it.key(), value.value(QStringLiteral("value")).toDouble());
        m_plotParameters->setRange(it.key(), value.value(QStringLiteral("minimum")).toDouble(),
            value.value(QStringLiteral("maximum")).toDouble(), value.value(QStringLiteral("step")).toDouble());
        m_plotParameters->setValue(it.key(), value.value(QStringLiteral("value")).toDouble());
    }
    graphEditor(dimension)->restoreState(document.value(QStringLiteral("rows")).toArray());
    const auto view = document.value(QStringLiteral("view")).toObject();
    if (dimension == 2) {
        const auto rect = view.value(QStringLiteral("viewport")).toArray();
        m_graph2d->setKeepAspectRatio(view.value(QStringLiteral("keepAspect")).toBool(true));
        m_graph2d->setViewport(QRectF(rect[0].toDouble(), rect[1].toDouble(), rect[2].toDouble(), rect[3].toDouble()));
        m_graph2d->setBackgroundColor(QColor(
            view.value(QStringLiteral("background")).toString(m_graph2d->palette().color(QPalette::Base).name())));
        m_graph2d->setGridColor(QColor(
            view.value(QStringLiteral("gridColor")).toString(m_graph2d->palette().color(QPalette::Midlight).name())));
        m_graph2d->setShowGrid(view.value(QStringLiteral("grid")).toBool(true));
        m_graph2d->setTicksShown(Qt::Orientations(view.value(QStringLiteral("labels")).toInt(3)));
        const int resolution = view.value(QStringLiteral("resolution")).toInt(832);
        m_resolution2d = QList<int> { 416, 832, 1664, 3328 }.contains(resolution) ? resolution : 832;
        b_funcsModel->setResolution(m_resolution2d);
        for (auto *action : b_menu->actions()) {
            QSignalBlocker blocker(action);
            if (action->objectName() == QStringLiteral("show_grid")) {
                action->setChecked(m_graph2d->showGrid());
            } else if (action->objectName() == QStringLiteral("show_axis_labels")) {
                action->setChecked(bool(m_graph2d->ticksShown()));
            } else if (action->objectName() == QStringLiteral("keep_aspect")) {
                action->setChecked(m_graph2d->keepAspectRatio());
            } else if (action->objectName().startsWith(QStringLiteral("resolution_"))) {
                action->setChecked(action->data().toInt() == m_resolution2d);
            }
        }
    } else {
        const auto rotation = view.value(QStringLiteral("rotation")).toArray();
        const auto center = view.value(QStringLiteral("center")).toArray();
        m_graph3d->restoreView(QVector3D(rotation[0].toDouble(), rotation[1].toDouble(), rotation[2].toDouble()),
            view.value(QStringLiteral("fieldOfView")).toDouble(), view.value(QStringLiteral("planeDepth")).toDouble(),
            center.isEmpty() ? QVector3D() : QVector3D(center[0].toDouble(), center[1].toDouble(), center[2].toDouble()));
    }
    m_tabs->setCurrentIndex(dimension == 2 ? 1 : 2);
    m_graphFiles[dimension - 2] = QFileInfo(path).absoluteFilePath();
    changeStatusBar(i18n("Graph opened"));
    return true;
}
