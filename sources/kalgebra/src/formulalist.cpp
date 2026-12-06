#include "formulalist.h"
#include "functionnames.h"
#include "plotparameters.h"
#include <KLocalizedString>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDockWidget>
#include <QFile>
#include <QFontMetrics>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <analitza/analyzer.h>
#include <analitza/analitzautils.h>
#include <analitza/expression.h>
#include <analitza/value.h>
#include <analitza/variables.h>
#include <analitzaplot/functiongraph.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/plotsmodel.h>
#include <cmath>
#include <memory>

class FormulaRow final : public QObject {
public:
    explicit FormulaRow(QObject *parent)
        : QObject(parent)
    {
    }
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString plotName;
    QString expressionText;
    QString parameterName;
    QString plotError;
    QString savedLatex;
    QString from = QStringLiteral("0");
    QString to = QStringLiteral("2*pi");
    QColor color;
    QTimer *updateTimer = nullptr;
    int sourceVersion = 0;
    bool textMode = false;
    bool valid = false;
    bool hasContent = false;
    bool visible = true;
    bool rangeEnabled = false;
    bool filled = false;
};

FormulaList::FormulaList(Analitza::PlotsModel *model, const QSharedPointer<Analitza::Variables> &variables,
    QWidget *parent, Dimension dimension, const QSharedPointer<PlotParameters> &parameters)
    : QWidget(parent)
    , m_dimension(dimension)
    , m_parameters(parameters ? parameters : QSharedPointer<PlotParameters>::create(variables, nullptr))
    , m_plotModel(model)
    , m_variables(variables)
{
    setObjectName(m_dimension == Dimension::ThreeD ? QStringLiteral("formula_list3d") : QStringLiteral("formula_list"));
    setMinimumWidth(310);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *toolbar = new QHBoxLayout;
    m_functionSelector = new QComboBox(this);
    m_functionSelector->setObjectName(QStringLiteral("shared_functions"));
    m_functionSelector->setPlaceholderText(i18n("Functions"));
    const auto names = scalarFunctionNames();
    m_functionSelector->addItems(names);
    m_functionSelector->setCurrentIndex(-1);
    auto comboPalette = m_functionSelector->palette();
    comboPalette.setColor(QPalette::PlaceholderText, comboPalette.color(QPalette::ButtonText));
    m_functionSelector->setPalette(comboPalette);
    m_functionSelector->view()->setMinimumWidth(180);
    QStyleOptionComboBox comboStyle;
    comboStyle.initFrom(m_functionSelector);
    comboStyle.frame = true;
    const auto metrics = m_functionSelector->fontMetrics();
    m_functionSelector->setFixedWidth(m_functionSelector->style()
            ->sizeFromContents(QStyle::CT_ComboBox, &comboStyle,
                QSize(metrics.horizontalAdvance(i18n("Functions")), metrics.height()), m_functionSelector)
            .width());
    connect(m_functionSelector, &QComboBox::activated, this, [this](int index) {
        if (index >= 0) {
            insertFunction(m_functionSelector->itemText(index));
        }
        m_functionSelector->setCurrentIndex(-1);
    });
    toolbar->addStretch();
    toolbar->addWidget(m_functionSelector);
    layout->addLayout(toolbar);
    m_view = new QWebEngineView(this);
    m_view->setObjectName(QStringLiteral("formula_list_web"));
    m_view->setContextMenuPolicy(Qt::NoContextMenu);
    m_view->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    layout->addWidget(m_view, 1);
    auto *channel = new QWebChannel(m_view->page());
    channel->registerObject(QStringLiteral("listBridge"), new FormulaListBridge(this));
    m_view->page()->setWebChannel(channel);

    for (auto *ancestor = parentWidget(); ancestor; ancestor = ancestor->parentWidget()) {
        if (auto *dock = qobject_cast<QDockWidget *>(ancestor)) {
            auto alignControls = [this, toolbar](Qt::DockWidgetArea area) {
                if (area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea) {
                    return;
                }
                m_controlsOnLeft = area == Qt::LeftDockWidgetArea;
                toolbar->setDirection(m_controlsOnLeft ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight);
                publishRows();
            };
            connect(dock, &QDockWidget::dockLocationChanged, this, alignControls);
            alignControls(dock->dockLocation());
            break;
        }
    }
    connect(model, &QAbstractItemModel::rowsInserted, this, &FormulaList::syncRowsFromModel);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &FormulaList::syncRowsFromModel);
    connect(model, &QAbstractItemModel::modelReset, this, &FormulaList::syncRowsFromModel);
    connect(model, &QAbstractItemModel::dataChanged, this, &FormulaList::syncRowsFromModel);
    connect(qApp, &QApplication::focusChanged, this, [this] {
        updateFocus();
    });
    qApp->installEventFilter(this);
    m_parameterRefresh = new QTimer(this);
    m_parameterRefresh->setSingleShot(true);
    m_parameterRefresh->setTimerType(Qt::PreciseTimer);
    m_parameterRefresh->setInterval(m_dimension == Dimension::TwoD ? 16 : 30);
    connect(m_parameterRefresh, &QTimer::timeout, this, &FormulaList::refreshParameters);
    connect(m_parameters.data(), &PlotParameters::changed, this, &FormulaList::syncParameters);
    connect(m_parameters.data(), &PlotParameters::valuesChanged, this, [this](const QStringList &names) {
        for (const auto &name : names) {
            m_pendingParameters.insert(name);
        }
        if (!m_parameterRefresh->isActive()) {
            m_parameterRefresh->start();
        }
    });
    syncRowsFromModel();
    syncParameters();

    const auto background = palette().color(QPalette::Base);
    m_view->page()->setBackgroundColor(background);
    const auto path
        = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kalgebra/formula/list.html"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        // A visible diagnostic is preferable to an empty panel if installation is incomplete.
        m_view->setHtml(QStringLiteral("<p>Formula editor files are missing.</p>"));
        return;
    }
    QString html = QString::fromUtf8(file.readAll());
    html.replace(
        QStringLiteral("__DIMENSION__"), m_dimension == Dimension::ThreeD ? QStringLiteral("3") : QStringLiteral("2"));
    html.replace(QStringLiteral("__BG__"), background.name());
    html.replace(QStringLiteral("__FG__"), palette().color(QPalette::Text).name());
    html.replace(QStringLiteral("__ACCENT__"), palette().color(QPalette::Highlight).name());
    html.replace(
        QStringLiteral("__SCHEME__"), background.lightness() < 128 ? QStringLiteral("dark") : QStringLiteral("light"));
    m_view->setHtml(html, QUrl::fromLocalFile(path));
}

FormulaList::~FormulaList()
{
    disconnect(qApp, nullptr, this, nullptr);
    if (m_plotModel) {
        disconnect(m_plotModel.data(), nullptr, this, nullptr);
    }
    disconnect(m_parameters.data(), nullptr, this, nullptr);
    m_parameterRefresh->stop();
    qApp->removeEventFilter(this);
    // WebChannel must stop dispatching before row state is destroyed.
    m_view->page()->setWebChannel(nullptr);
}

void FormulaList::run(const QString &method, const QJsonArray &arguments)
{
    if (m_ready) {
        const QString json = QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact));
        m_view->page()->runJavaScript(QStringLiteral("formulaList.%1(...%2)").arg(method, json));
    }
}

void FormulaList::ready()
{
    m_ready = true;
    publishRows();
    updateFocus();
}

FormulaRow *FormulaList::appendEmptyRow()
{
    auto *row = new FormulaRow(this);
    static const QColor colors[] = { QColor("#3daee9"), QColor("#e74c3c"), QColor("#2ecc71"), QColor("#f39c12") };
    row->color = colors[m_rows.size() % 4];
    row->updateTimer = new QTimer(row);
    row->updateTimer->setSingleShot(true);
    row->updateTimer->setInterval(160);
    connect(row->updateTimer, &QTimer::timeout, this, [this, row] {
        updatePlotForRow(row);
        publishRows();
    });
    m_rows.append(row);
    if (m_activeId.isEmpty()) {
        m_activeId = row->id;
    }
    return row;
}

FormulaRow *FormulaList::findRow(const QString &id) const
{
    for (auto *row : m_rows) {
        if (row->id == id) {
            return row;
        }
    }
    return nullptr;
}

void FormulaList::publishRows()
{
    QJsonArray rows;
    for (auto *row : m_rows) {
        QJsonValue parameter;
        if (m_parameters->values().contains(row->parameterName)) {
            const auto value = m_parameters->values().value(row->parameterName);
            parameter = QJsonObject { { QStringLiteral("name"), row->parameterName },
                { QStringLiteral("value"), value.value }, { QStringLiteral("minimum"), value.minimum },
                { QStringLiteral("maximum"), value.maximum },
                { QStringLiteral("step"), value.stepForDimension(m_dimension == Dimension::ThreeD ? 3 : 2) } };
        }
        rows.append(QJsonObject { { QStringLiteral("id"), row->id }, { QStringLiteral("source"), row->expressionText },
            { QStringLiteral("version"), row->sourceVersion }, { QStringLiteral("textMode"), row->textMode },
            { QStringLiteral("latex"), row->savedLatex }, { QStringLiteral("color"), row->color.name() },
            { QStringLiteral("visible"), row->visible }, { QStringLiteral("range"), row->rangeEnabled },
            { QStringLiteral("from"), row->from }, { QStringLiteral("to"), row->to },
            { QStringLiteral("error"), row->plotError }, { QStringLiteral("parameter"), parameter },
            { QStringLiteral("missing"), QJsonArray::fromStringList(missingParameters(row)) } });
    }
    run(QStringLiteral("sync"), { rows, m_controlsOnLeft });
}

QStringList FormulaList::missingParameters(const FormulaRow *row) const
{
    QStringList names;
    if (!row->valid || !row->parameterName.isEmpty() || row->expressionText.trimmed().isEmpty()) {
        return names;
    }
    const Analitza::Expression expression(row->expressionText);
    if (!expression.isCorrect() || !expression.tree()) {
        return names;
    }
    static const QRegularExpression identifiers(QStringLiteral("\\b[A-Za-z]+\\b"));
    auto matches = identifiers.globalMatch(row->expressionText);
    const auto bound = expression.bvarList();
    while (matches.hasNext()) {
        const auto name = matches.next().captured();
        if (PlotParameters::validName(name) && !m_variables->contains(name) && !bound.contains(name)
            && !names.contains(name)) {
            names.append(name);
        }
    }
    names.sort();
    return names;
}

void FormulaList::syncParameters()
{
    for (auto *row : m_rows) {
        if (!row->parameterName.isEmpty() && !m_parameters->values().contains(row->parameterName)) {
            row->parameterName.clear();
            row->expressionText.clear();
            row->hasContent = false;
            row->valid = false;
            row->plotError.clear();
            ++row->sourceVersion;
        }
    }
    const auto &parameters = m_parameters->values();
    for (auto it = parameters.cbegin(); it != parameters.cend(); ++it) {
        FormulaRow *definition = nullptr;
        for (auto *row : m_rows) {
            if (row->parameterName == it.key()) {
                definition = row;
                break;
            }
        }
        if (!definition) {
            definition = appendEmptyRow();
            definition->parameterName = it.key();
        }
        const QString source = it.key() + QLatin1Char('=') + QString::number(it->value, 'g', 12);
        if (definition->expressionText != source) {
            definition->expressionText = source;
            ++definition->sourceVersion;
        }
        definition->valid = true;
        definition->hasContent = true;
        definition->plotError.clear();
    }
    publishRows();
}

void FormulaList::addParameters(const QString &id, const QString &name)
{
    auto *row = findRow(id);
    if (!row) {
        return;
    }
    const auto missing = missingParameters(row);
    for (const auto &candidate : missing) {
        if (name.isEmpty() || candidate == name) {
            m_parameters->define(candidate, 1);
        }
    }
}

void FormulaList::parameterValue(const QString &name, double value)
{
    m_parameters->setValue(name, value, m_dimension == Dimension::ThreeD ? 3 : 2);
}

void FormulaList::parameterRange(const QString &id, double minimum, double maximum, double step)
{
    if (auto *row = findRow(id); row && !row->parameterName.isEmpty()) {
        if (!m_parameters->setRange(row->parameterName, minimum, maximum, step,
                m_dimension == Dimension::ThreeD ? 3 : 2)) {
            row->plotError
                = i18n("Enter finite bounds with minimum less than maximum and a positive step, or leave step empty.");
            publishRows();
        }
    }
}

void FormulaList::syncRowsFromModel()
{
    if (m_updatingModel) {
        return;
    }
    QScopedValueRollback<bool> guard(m_updatingModel, true);
    for (auto *row : QList<FormulaRow *>(m_rows)) {
        if (!row->plotName.isEmpty() && !m_plotModel->indexForName(row->plotName).isValid()) {
            m_rows.removeOne(row);
            row->deleteLater();
        }
    }
    for (int i = 0; i < m_plotModel->rowCount(); ++i) {
        auto *plot = m_plotModel->index(i).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>();
        FormulaRow *row = nullptr;
        for (auto *candidate : m_rows) {
            if (candidate->plotName == plot->name()) {
                row = candidate;
                break;
            }
        }
        if (!row) {
            row = appendEmptyRow();
            row->plotName = plot->name();
        }
        if (auto *curve = dynamic_cast<Analitza::FunctionGraph *>(plot)) {
            row->filled = curve->tags().contains(QStringLiteral("kalgebra-plus:fill"));
            row->rangeEnabled = curve->hasIntervals();
            if (curve->hasIntervals() && !curve->parameters().isEmpty()) {
                const auto interval = curve->interval(curve->parameters().first());
                row->from = QString::number(interval.first, 'g', 16);
                row->to = QString::number(interval.second, 'g', 16);
            }
        }
        const auto source = plot->expression().toString();
        if (row->expressionText != source) {
            row->expressionText = source;
            row->hasContent = !source.trimmed().isEmpty();
            ++row->sourceVersion;
        }
        row->color = plot->color();
        row->visible = plot->isVisible();
    }
    if (m_rows.isEmpty()) {
        appendEmptyRow();
    }
    if (!findRow(m_activeId)) {
        m_activeId = m_rows.first()->id;
    }
    publishRows();
}

void FormulaList::captureState(std::function<void(QJsonArray)> callback) const
{
    QJsonArray state;
    for (auto *row : m_rows) {
        QString fallback;
        const auto index = m_plotModel->indexForName(row->plotName);
        if (index.isValid()) {
            fallback
                = index.data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>()->expression().toString();
        }
        state.append(QJsonObject { { QStringLiteral("id"), row->id }, { QStringLiteral("source"), row->expressionText },
            { QStringLiteral("textMode"), row->textMode }, { QStringLiteral("valid"), row->valid },
            { QStringLiteral("hasContent"), row->hasContent }, { QStringLiteral("color"), row->color.name() },
            { QStringLiteral("visible"), row->visible }, { QStringLiteral("range"), row->rangeEnabled },
            { QStringLiteral("from"), row->from }, { QStringLiteral("to"), row->to },
            { QStringLiteral("parameterName"), row->parameterName }, { QStringLiteral("fallback"), fallback },
            { QStringLiteral("latex"), row->savedLatex }, { QStringLiteral("filled"), row->filled },
            { QStringLiteral("plotError"), row->plotError } });
    }
    if (!m_ready) {
        callback(state);
        return;
    }
    QPointer<const FormulaList> guard(this);
    m_view->page()->runJavaScript(QStringLiteral("window.formulaList.snapshot()"),
        [guard, state, callback = std::move(callback)](const QVariant &value) mutable {
            if (!guard) {
                return;
            }
            const auto browserRows = QJsonArray::fromVariantList(value.toList());
            for (int i = 0; i < state.size(); ++i) {
                auto saved = state[i].toObject();
                for (const auto &item : browserRows) {
                    const auto browser = item.toObject();
                    if (browser.value(QStringLiteral("id")) != saved.value(QStringLiteral("id"))) {
                        continue;
                    }
                    for (const auto &key : { "source", "textMode", "valid", "hasContent", "latex" }) {
                        saved[QLatin1String(key)] = browser.value(QLatin1String(key));
                    }
                }
                state[i] = saved;
            }
            callback(state);
        });
}

void FormulaList::restoreState(const QJsonArray &state)
{
    m_parameterRefresh->stop();
    m_pendingParameters.clear();
    {
        QScopedValueRollback<bool> guard(m_updatingModel, true);
        qDeleteAll(m_rows);
        m_rows.clear();
        m_plotModel->clear();
        for (const auto &item : state) {
            const auto saved = item.toObject();
            auto *row = appendEmptyRow();
            row->expressionText = saved.value(QStringLiteral("source")).toString();
            row->textMode = saved.value(QStringLiteral("textMode")).toBool(true);
            row->hasContent
                = saved.value(QStringLiteral("hasContent")).toBool(!row->expressionText.trimmed().isEmpty());
            row->valid = saved.value(QStringLiteral("valid")).toBool(row->hasContent);
            row->color = QColor(saved.value(QStringLiteral("color")).toString());
            row->visible = saved.value(QStringLiteral("visible")).toBool(true);
            row->rangeEnabled = saved.value(QStringLiteral("range")).toBool();
            row->from = saved.value(QStringLiteral("from")).toString(QStringLiteral("0"));
            row->to = saved.value(QStringLiteral("to")).toString(QStringLiteral("2*pi"));
            row->parameterName = saved.value(QStringLiteral("parameterName")).toString();
            row->savedLatex = saved.value(QStringLiteral("latex")).toString();
            row->filled = saved.value(QStringLiteral("filled")).toBool();
            ++row->sourceVersion;
        }
        if (m_rows.isEmpty()) {
            appendEmptyRow();
        }
        m_activeId = m_rows.first()->id;
    }
    // All parameter rows must exist before updates can synchronize shared sliders.
    const auto definitions = m_rows;
    for (auto *row : definitions) {
        if (!row->parameterName.isEmpty()) {
            updatePlotForRow(row);
        }
    }
    const auto restored = m_rows;
    for (int i = 0; i < state.size(); ++i) {
        auto *row = restored[i];
        if (!row->parameterName.isEmpty()) {
            continue;
        }
        const auto saved = state[i].toObject();
        const auto source = row->expressionText;
        const bool valid = row->valid;
        const bool textMode = row->textMode;
        const auto fallback = saved.value(QStringLiteral("fallback")).toString();
        const auto savedError = saved.value(QStringLiteral("plotError")).toString();
        if ((!valid || !savedError.isEmpty()) && !fallback.isEmpty()) {
            row->expressionText = fallback;
            row->valid = true;
            row->textMode = true;
        }
        updatePlotForRow(row);
        row->expressionText = source;
        row->valid = valid;
        row->textMode = textMode;
        if (!savedError.isEmpty()) {
            row->plotError = savedError;
        }
    }
    m_parameterRefresh->stop();
    m_pendingParameters.clear();
    publishRows();
}

void FormulaList::edit(const QString &id, const QString &expression, const QString &error, bool hasContent)
{
    auto *row = findRow(id);
    if (!row) {
        return;
    }
    row->savedLatex.clear();
    row->hasContent = hasContent;
    row->valid = error.isEmpty() && hasContent;
    if (error.isEmpty()) {
        row->expressionText = expression;
        row->updateTimer->start();
    } else {
        // An invalid edit must not let an earlier timer replace the last valid graph.
        row->updateTimer->stop();
    }
}

void FormulaList::activate(const QString &id)
{
    if (findRow(id)) {
        m_activeId = id;
    }
}

void FormulaList::focusRow(FormulaRow *row)
{
    m_activeId = row->id;
    m_view->setFocus();
    run(QStringLiteral("focus"), { row->id });
}

void FormulaList::navigate(const QString &id, int direction)
{
    auto *row = findRow(id);
    if (!row || (direction != 1 && direction != -1)) {
        return;
    }
    const int next = m_rows.indexOf(row) + direction;
    if (next < 0) {
        return;
    }
    if (next == m_rows.size()) {
        if (!row->hasContent) {
            return;
        }
        appendEmptyRow();
        publishRows();
    }
    focusRow(m_rows[next]);
}

void FormulaList::removeRow(FormulaRow *row)
{
    if (m_rows.size() <= 1) {
        return;
    }
    const int position = m_rows.indexOf(row);
    const bool active = m_activeId == row->id;
    {
        QScopedValueRollback<bool> guard(m_updatingModel, true);
        const auto index = m_plotModel->indexForName(row->plotName);
        if (index.isValid()) {
            m_plotModel->removeRow(index.row());
        }
    }
    m_rows.removeOne(row);
    if (!row->parameterName.isEmpty()) {
        m_parameters->remove(row->parameterName);
    }
    row->updateTimer->stop();
    row->deleteLater();
    publishRows();
    if (active) {
        focusRow(m_rows[qMax(0, position - 1)]);
    }
}

void FormulaList::removeEmpty(const QString &id)
{
    if (auto *row = findRow(id); row && !row->hasContent) {
        removeRow(row);
    }
}

void FormulaList::remove(const QString &id)
{
    if (auto *row = findRow(id)) {
        if (m_rows.size() == 1) {
            row->updateTimer->stop();
            row->expressionText.clear();
            row->hasContent = false;
            row->valid = false;
            row->plotError.clear();
            ++row->sourceVersion;
            updatePlotForRow(row);
            publishRows();
            focusRow(row);
            return;
        }
        removeRow(row);
    }
}

void FormulaList::toggle(const QString &id)
{
    auto *row = findRow(id);
    if (!row) {
        return;
    }
    row->visible = !row->visible;
    QScopedValueRollback<bool> guard(m_updatingModel, true);
    const auto index = m_plotModel->indexForName(row->plotName);
    if (index.isValid()) {
        m_plotModel->setData(index, row->visible ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
    }
    publishRows();
}

void FormulaList::limits(const QString &id, const QString &from, const QString &to)
{
    if (auto *row = findRow(id)) {
        row->from = from;
        row->to = to;
        row->updateTimer->start();
    }
}

void FormulaList::useText(const QString &id)
{
    if (auto *row = findRow(id)) {
        row->textMode = true;
        publishRows();
    }
}

void FormulaList::options(const QString &id, int x, int y)
{
    auto *row = findRow(id);
    if (!row) {
        return;
    }
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *text = menu->addAction(i18n("Text"));
    text->setCheckable(true);
    text->setChecked(row->textMode);
    connect(text, &QAction::toggled, row, [this, row](bool checked) {
        row->textMode = checked;
        ++row->sourceVersion;
        publishRows();
        focusRow(row);
    });
    auto *range = menu->addAction(i18n("Range"));
    range->setCheckable(true);
    range->setChecked(row->rangeEnabled);
    range->setEnabled(row->parameterName.isEmpty());
    if (m_dimension == Dimension::ThreeD) {
        range->setToolTip(i18n("From/To apply to both surface parameters."));
    }
    connect(range, &QAction::toggled, row, [this, row](bool checked) {
        row->rangeEnabled = checked;
        row->updateTimer->start();
        publishRows();
    });
    menu->addSeparator();
    auto *color = menu->addAction(i18n("Color…"));
    color->setEnabled(row->parameterName.isEmpty());
    connect(color, &QAction::triggered, row, [this, row] {
        const auto chosen = QColorDialog::getColor(row->color, this);
        if (!chosen.isValid()) {
            return;
        }
        row->color = chosen;
        QScopedValueRollback<bool> guard(m_updatingModel, true);
        const auto index = m_plotModel->indexForName(row->plotName);
        if (index.isValid()) {
            index.data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>()->setColor(chosen);
        }
        publishRows();
    });
    const bool clearLast = m_rows.size() == 1;
    auto *remove = menu->addAction(clearLast ? i18n("Clear") : i18n("Remove"));
    remove->setEnabled(m_rows.size() > 1 || clearLast);
    connect(remove, &QAction::triggered, row, [this, row] {
        this->remove(row->id);
    });
    if (m_dimension == Dimension::TwoD) {
        auto *fill = menu->addAction(i18n("Fill"));
        fill->setToolTip(i18n("Close the curve with a straight line and fill its interior."));
        fill->setCheckable(true);
        fill->setChecked(row->filled);
        fill->setEnabled(row->parameterName.isEmpty());
        connect(fill, &QAction::toggled, row, [this, row](bool checked) {
            row->filled = checked;
            updatePlotForRow(row);
            publishRows();
        });
    }
    menu->popup(m_view->mapToGlobal(QPoint(x, y)));
}

void FormulaList::reorder(const QString &id, const QString &targetId, bool before)
{
    auto *row = findRow(id);
    auto *target = findRow(targetId);
    if (!row || !target || row == target) {
        return;
    }
    m_rows.removeOne(row);
    m_rows.insert(m_rows.indexOf(target) + (before ? 0 : 1), row);
    publishRows();
}

void FormulaList::insertFunction(const QString &name)
{
    auto *row = findRow(m_activeId);
    if (!row) {
        row = m_rows.first();
    }
    focusRow(row);
    run(QStringLiteral("insertFunction"), { row->id, name });
}

void FormulaList::updateFocus()
{
    const auto *focused = QApplication::focusWidget();
    const bool inside = focused && (focused == m_view || m_view->isAncestorOf(focused));
    run(QStringLiteral("setFocused"), { inside && window()->isActiveWindow() });
}

bool FormulaList::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate) {
        QTimer::singleShot(0, this, &FormulaList::updateFocus);
    }
    return QWidget::eventFilter(watched, event);
}

void FormulaList::refresh()
{
    m_parameterRefresh->stop();
    m_pendingParameters.clear();
    for (auto *row : m_rows) {
        if (!row->expressionText.isEmpty() && row->parameterName.isEmpty()) {
            updatePlotForRow(row);
        }
    }
    publishRows();
}

bool FormulaList::dependsOnParameters(const FormulaRow *row, const QSet<QString> &names) const
{
    QStringList pending;
    auto addDependencies = [&](const QString &source) {
        const Analitza::Expression expression(source);
        if (expression.isCorrect() && expression.tree()) {
            pending.append(AnalitzaUtils::dependencies(expression.tree(), {}));
        }
    };
    addDependencies(row->expressionText);
    if (row->rangeEnabled) {
        addDependencies(row->from);
        addDependencies(row->to);
    }
    QSet<QString> visited;
    while (!pending.isEmpty()) {
        const QString name = pending.takeLast();
        if (names.contains(name)) {
            return true;
        }
        if (visited.contains(name)) {
            continue;
        }
        visited.insert(name);
        // Text mode can call a shared function that depends on a slider.
        // Traverse its free variables, respecting local lambda arguments.
        if (const auto *value = m_variables->value(name, nullptr)) {
            pending.append(AnalitzaUtils::dependencies(value, {}));
        }
    }
    return false;
}

void FormulaList::refreshParameters()
{
    QSet<QString> changed;
    changed.swap(m_pendingParameters);
    if (changed.isEmpty()) {
        return;
    }
    for (auto *row : m_rows) {
        if (row->parameterName.isEmpty() && !row->expressionText.isEmpty() && dependsOnParameters(row, changed)) {
            updatePlotForRow(row);
        }
    }
    publishRows();
}

void FormulaList::updatePlotForRow(FormulaRow *row)
{
    if (m_updatingModel) {
        return;
    }
    QScopedValueRollback<bool> guard(m_updatingModel, true);
    row->plotError.clear();
    const auto index = m_plotModel->indexForName(row->plotName);
    static const QRegularExpression assignment(QStringLiteral("^([a-df-hj-wA-Z])\\s*=\\s*(.+)$"));
    const auto definition = assignment.match(row->expressionText.trimmed());
    if (definition.hasMatch() && (row->textMode || row->valid)) {
        const QString name = definition.captured(1);
        for (auto *other : m_rows) {
            if (other != row && other->parameterName == name) {
                row->plotError = i18n("This parameter already has a slider.");
                return;
            }
        }
        Analitza::Analyzer analyzer(m_variables);
        const Analitza::Expression expression(definition.captured(2));
        if (!expression.isCorrect() || !expression.tree() || expression.isDeclaration() || expression.isEquation()) {
            row->plotError = i18n("Enter a numeric parameter value.");
            return;
        }
        analyzer.setExpression(expression);
        if (!analyzer.isCorrect()) {
            row->plotError = analyzer.errors().join(QStringLiteral("\n"));
            return;
        }
        const auto result = analyzer.calculate();
        if (!result.isCorrect() || !result.isReal() || result.toReal().isComplex()
            || !std::isfinite(result.toReal().value())) {
            row->plotError = i18n("Enter a finite, real parameter value.");
            return;
        }
        if (row->parameterName != name && m_parameters->values().contains(name) && !row->parameterName.isEmpty()) {
            row->plotError = i18n("This parameter already has a slider.");
            return;
        }
        const QString previous = row->parameterName;
        row->parameterName = name;
        if (index.isValid()) {
            m_plotModel->removeRow(index.row());
        }
        row->plotName.clear();
        m_parameters->define(name, result.toReal().value(), previous);
        syncParameters();
        return;
    }
    if (!row->parameterName.isEmpty() && (row->textMode || row->valid || !row->hasContent)) {
        const QString previous = row->parameterName;
        row->parameterName.clear();
        m_parameters->remove(previous);
    }
    if (!missingParameters(row).isEmpty()) {
        return;
    }
    if (row->expressionText.trimmed().isEmpty()) {
        if (row->plotName.isEmpty()) {
            return;
        }
        if (index.isValid()) {
            m_plotModel->removeRow(index.row());
        }
        row->plotName.clear();
        return;
    }
    if (!row->textMode && !row->valid) {
        return;
    }
    auto fail = [row](const QString &message) {
        row->plotError = message;
    };
    QString plotSource = row->expressionText;
    const auto dimension = m_dimension == Dimension::ThreeD ? Analitza::Dim3D : Analitza::Dim2D;
    if (m_dimension == Dimension::ThreeD) {
        static const QRegularExpression equation3d(QStringLiteral("^\\s*([xyz])\\s*=\\s*(.+)$"));
        const auto equation = equation3d.match(plotSource);
        if (equation.hasMatch()) {
            QStringList parameters { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z") };
            parameters.removeOne(equation.captured(1));
            plotSource = QLatin1Char('(') + parameters.join(QLatin1Char(',')) + QStringLiteral(")->(")
                + equation.captured(2) + QLatin1Char(')');
        } else if (!plotSource.contains(QStringLiteral("->"))) {
            // Even constants and expressions in x alone describe surfaces.
            plotSource = QStringLiteral("(x,y)->(") + plotSource + QLatin1Char(')');
        }
    } else {
        static const QRegularExpression axisEquation(QStringLiteral("^\\s*([xy])\\s*=\\s*(.+)$"));
        const auto equation = axisEquation.match(plotSource);
        if (equation.hasMatch()) {
            const QString parameter
                = equation.captured(1) == QStringLiteral("x") ? QStringLiteral("y") : QStringLiteral("x");
            plotSource = parameter + QStringLiteral("->(") + equation.captured(2) + QLatin1Char(')');
        }
    }
    auto *factory = Analitza::PlotsFactory::self();
    const Analitza::Expression expression(plotSource);
    if (!expression.isCorrect() || !expression.tree()) {
        fail(i18n("Complete or correct the expression."));
        return;
    }
    auto request = factory->requestPlot(expression, dimension, m_variables);
    if (m_dimension == Dimension::TwoD && !request.canDraw() && request.expression().isCorrect()
        && request.expression().tree() && request.expression().bvarList().isEmpty()) {
        // A constant still describes y=f(x); keep an explicit parameter so the
        // plot factory does not treat it as a standalone calculator result.
        request = factory->requestPlot(
            Analitza::Expression(QStringLiteral("x->(") + plotSource + QLatin1Char(')')), dimension, m_variables);
    }
    if (!request.canDraw()) {
        fail(request.errors().join(QStringLiteral("\n")));
        return;
    }
    const QString plotName = index.isValid() ? row->plotName : m_plotModel->freeId();
    std::unique_ptr<Analitza::FunctionGraph> curve(request.create(row->color, plotName));
    if (row->rangeEnabled) {
        auto evaluateBound = [this](const QString &expressionText, bool &ok) {
            ok = false;
            const Analitza::Expression expression(expressionText);
            if (!expression.isCorrect() || !expression.tree() || expression.isDeclaration()
                || expression.isEquation()) {
                return 0.;
            }
            Analitza::Analyzer analyzer(m_variables);
            analyzer.setExpression(expression);
            if (!analyzer.isCorrect()) {
                return 0.;
            }
            const auto result = analyzer.calculate();
            ok = result.isCorrect() && result.isReal() && !result.toReal().isComplex();
            return ok ? result.toReal().value() : 0.;
        };
        bool lowerBoundValid = false;
        bool upperBoundValid = false;
        const double lowerBound = evaluateBound(row->from, lowerBoundValid);
        const double upperBound = evaluateBound(row->to, upperBoundValid);
        if (!lowerBoundValid || !upperBoundValid || !std::isfinite(lowerBound) || !std::isfinite(upperBound)
            || lowerBound >= upperBound) {
            fail(i18n("Enter valid bounds: From must be less than To."));
            return;
        }
        for (const auto &parameter : curve->parameters()) {
            if (!curve->setInterval(parameter, lowerBound, upperBound)) {
                fail(i18n("Cannot apply this range."));
                return;
            }
        }
    }
    curve->setVisible(row->visible);
    if (row->filled && m_dimension == Dimension::TwoD) {
        curve->addTags({ QStringLiteral("kalgebra-plus:fill") });
    }
    row->plotName = plotName;
    if (index.isValid()) {
        m_plotModel->updatePlot(index.row(), curve.release());
    } else {
        m_plotModel->addPlot(curve.release());
    }
}
