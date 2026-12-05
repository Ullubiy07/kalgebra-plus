#include "formulalist.h"
#include "formulainput.h"
#include <KLocalizedString>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDockWidget>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <analitza/analyzer.h>
#include <analitza/expression.h>
#include <analitza/value.h>
#include <analitzagui/expressionedit.h>
#include <analitzaplot/planecurve.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/plotsmodel.h>
#include <cmath>
#include <memory>

namespace {
const QString rowMimeType = QStringLiteral("application/x-kalgebra-formula-row");
}

class GraphColorButton final : public QPushButton {
public:
    explicit GraphColorButton(QWidget *parent)
        : QPushButton(parent)
    {
    }

    void setColor(const QColor &color)
    {
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(m_color, 1.5));
        painter.setBrush(isChecked() ? QBrush(m_color) : Qt::NoBrush);
        painter.drawEllipse(QRectF(rect()).adjusted(1, 1, -1, -1));
    }

private:
    QColor m_color;
};

class FormulaRow : public QFrame {
public:
    FormulaRow(FormulaList *owner)
        : QFrame(owner)
        , list(owner)
    {
        setFrameShape(QFrame::NoFrame);
        setAutoFillBackground(true);
        setBackgroundRole(QPalette::Base);
        setAcceptDrops(true);
        setProperty("formula_row_id", QUuid::createUuid().toByteArray());
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 1);
        layout->setSpacing(0);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
        auto *contentLayout = new QVBoxLayout;
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->setSpacing(0);
        layout->addLayout(contentLayout, 1);
        auto *optionsMenu = new QMenu(this);
        optionsMenu->setObjectName(QStringLiteral("row_options_menu"));

        visibilityAction = new QAction(i18n("Show graph"), this);
        visibilityAction->setCheckable(true);
        visibilityAction->setChecked(true);

        colorButton = new GraphColorButton(this);
        colorButton->setFixedSize(20, 20);
        colorButton->setCheckable(true);
        colorButton->setChecked(true);
        colorButton->setFocusPolicy(Qt::NoFocus);
        colorButton->setToolTip(i18n("Show/hide graph; right-click for options"));
        colorButton->setObjectName(QStringLiteral("row_color"));
        colorButton->hide();

        static const QColor colors[] = { QColor("#3daee9"), QColor("#e74c3c"), QColor("#2ecc71"), QColor("#f39c12") };
        color = colors[owner->m_rows.size() % 4];
        updateColorButton();

        auto *textModeAction = optionsMenu->addAction(i18n("Text"));
        textModeAction->setObjectName(QStringLiteral("row_text_mode"));
        textModeAction->setCheckable(true);
        rangeAction = optionsMenu->addAction(i18n("Range"));
        rangeAction->setCheckable(true);
        rangeAction->setObjectName(QStringLiteral("row_range"));
        optionsMenu->addSeparator();
        auto *chooseColorAction = optionsMenu->addAction(i18n("Color…"));
        auto *removeAction = optionsMenu->addAction(i18n("Remove"));
        removeAction->setObjectName(QStringLiteral("row_remove"));

        createEditors(layout, contentLayout, optionsMenu);
        createRangeInputs(contentLayout);

        updateTimer = new QTimer(this);
        updateTimer->setSingleShot(true);
        updateTimer->setInterval(160);
        connect(updateTimer, &QTimer::timeout, this, [this] {
            list->updatePlotForRow(this);
        });
        connect(formulaEditor, &FormulaInput::expressionEdited, this, [this](const QString &value) {
            if (inputModes->currentIndex() == 0) {
                expressionText = value;
                updateTimer->start();
            }
        });
        connect(textEditor, &QPlainTextEdit::textChanged, this, [this] {
            if (inputModes->currentIndex() == 1) {
                expressionText = textEditor->toPlainText();
                setHasContent(!expressionText.trimmed().isEmpty());
                updateTimer->start();
            }
        });
        connect(textModeAction, &QAction::toggled, this, [this](bool on) {
            list->setActiveRow(this);
            if (on) {
                formulaEditor->blurEditor();
            }
            inputModes->setCurrentIndex(on ? 1 : 0);
            inputModes->setFixedHeight(on ? textEditor->height() : formulaEditor->height());
            if (on) {
                textEditor->setText(expressionText);
                textEditor->setFocus();
            } else {
                formulaEditor->setExpression(expressionText);
                formulaEditor->focusEditor();
            }
        });
        connect(formulaEditor, &FormulaInput::sourceNotSupported, this, [textModeAction] {
            textModeAction->setChecked(true);
        });
        connect(rangeAction, &QAction::toggled, this, [this](bool on) {
            rangeInputs->setVisible(on);
            updateTimer->start();
        });
        for (auto *limit : { fromInput, toInput }) {
            connect(limit, &QLineEdit::textChanged, this, [this] {
                updateTimer->start();
            });
        }
        connect(visibilityAction, &QAction::toggled, this, [this](bool shown) {
            if (list->m_updatingModel) {
                return;
            }
            QScopedValueRollback<bool> guard(list->m_updatingModel, true);
            const auto index = list->m_plotModel->indexForName(plotName);
            if (index.isValid()) {
                list->m_plotModel->setData(index, shown ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
            }
        });
        connect(colorButton, &QPushButton::toggled, visibilityAction, &QAction::setChecked);
        connect(visibilityAction, &QAction::toggled, colorButton, &QPushButton::setChecked);
        connect(chooseColorAction, &QAction::triggered, this, [this] {
            auto chosen = QColorDialog::getColor(color, this);
            if (!chosen.isValid()) {
                return;
            }
            color = chosen;
            updateColorButton();
            QScopedValueRollback<bool> guard(list->m_updatingModel, true);
            const auto index = list->m_plotModel->indexForName(plotName);
            if (index.isValid()) {
                index.data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>()->setColor(color);
            }
        });
        connect(removeAction, &QAction::triggered, this, [this] {
            list->removeRow(this);
        });
    }
    void createEditors(QHBoxLayout *rowLayout, QVBoxLayout *contentLayout, QMenu *optionsMenu)
    {
        inputModes = new QStackedWidget(this);
        formulaEditor = new FormulaInput(inputModes, true);
        inputModes->addWidget(formulaEditor);
        inputModes->setFixedHeight(formulaEditor->height());
        connect(formulaEditor, &FormulaInput::sizeChanged, this, [this] {
            if (inputModes->currentIndex() == 0) {
                inputModes->setFixedHeight(formulaEditor->height());
            }
        });
        textEditor = new Analitza::ExpressionEdit(inputModes);
        textEditor->setFixedHeight(58);
        textEditor->installEventFilter(list);
        inputModes->addWidget(textEditor);
        editorLayout = new QVBoxLayout;
        editorLayout->setContentsMargins(6, 3, 0, 3);
        editorLayout->addWidget(inputModes);
        contentLayout->addLayout(editorLayout);
        auto *controls = new QFrame(this);
        controls->setObjectName(QStringLiteral("row_drag_handle"));
        controls->setCursor(Qt::OpenHandCursor);
        controls->setToolTip(i18n("Drag to reorder; right-click for options"));
        controls->setFixedWidth(36);
        auto *controlsLayout = new QHBoxLayout(controls);
        controlsLayout->setContentsMargins(0, 0, 0, 0);
        controlsLayout->addWidget(colorButton, 0, Qt::AlignCenter);
        rowLayout->addWidget(controls);
        for (auto *handle : { static_cast<QWidget *>(controls), static_cast<QWidget *>(colorButton) }) {
            handle->installEventFilter(this);
            handle->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(handle, &QWidget::customContextMenuRequested, this, [handle, optionsMenu](const QPoint &position) {
                optionsMenu->popup(handle->mapToGlobal(position));
            });
        }
        textEditor->setAcceptDrops(false);
        for (auto *child : formulaEditor->findChildren<QWidget *>()) {
            child->setAcceptDrops(false);
        }
        connect(formulaEditor, &FormulaInput::focused, this, [this] {
            list->setActiveRow(this);
        });
        connect(formulaEditor, &FormulaInput::contentChanged, this, [this](bool hasContent) {
            if (inputModes->currentIndex() == 0) {
                setHasContent(hasContent);
            }
        });
        connect(formulaEditor, &FormulaInput::navigationRequested, this, [this](int direction) {
            list->focusAdjacentRow(this, direction);
        });
        connect(formulaEditor, &FormulaInput::emptyRowRemovalRequested, this, [this] {
            list->removeEmptyRow(this);
        });
    }

    void setControlsOnLeft(bool onLeft)
    {
        auto *rowLayout = qobject_cast<QHBoxLayout *>(layout());
        rowLayout->setDirection(onLeft ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight);
        editorLayout->setContentsMargins(onLeft ? 0 : 6, 3, onLeft ? 6 : 0, 3);
    }

    void createRangeInputs(QVBoxLayout *layout)
    {
        rangeInputs = new QWidget(this);
        auto *rangeLayout = new QHBoxLayout(rangeInputs);
        rangeLayout->setContentsMargins(5, 0, 5, 7);
        fromInput = new QLineEdit(QStringLiteral("0"), rangeInputs);
        toInput = new QLineEdit(QStringLiteral("2*pi"), rangeInputs);
        fromInput->setObjectName(QStringLiteral("row_from"));
        toInput->setObjectName(QStringLiteral("row_to"));
        rangeLayout->addWidget(new QLabel(i18n("From:")));
        rangeLayout->addWidget(fromInput);
        rangeLayout->addWidget(new QLabel(i18n("To:")));
        rangeLayout->addWidget(toInput);
        layout->addWidget(rangeInputs);
        rangeInputs->hide();
        errorLabel = new QLabel(this);
        errorLabel->setContentsMargins(5, 0, 5, 7);
        errorLabel->setWordWrap(true);
        errorLabel->setTextFormat(Qt::PlainText);
        errorLabel->setStyleSheet(QStringLiteral("color:#e58b73"));
        layout->addWidget(errorLabel);
        errorLabel->hide();
    }

    void paintEvent(QPaintEvent *event) override
    {
        QFrame::paintEvent(event);
        QPainter painter(this);
        QColor separator = palette().color(QPalette::Text);
        separator.setAlpha(85);
        painter.fillRect(0, height() - 1, width(), 1, separator);
        const QWidget *focused = QApplication::focusWidget();
        if (list->m_activeRow == this && focused && focused->window() == window() && isAncestorOf(focused)
            && window()->isActiveWindow()) {
            const QColor outline = palette().color(QPalette::Highlight);
            // Fill inside the widget instead of clipping a stroke at its edges.
            // Two logical pixels also align evenly at a 150% display scale.
            painter.fillRect(0, 0, width(), 2, outline);
            painter.fillRect(0, height() - 2, width(), 2, outline);
            painter.fillRect(0, 0, 2, height(), outline);
            painter.fillRect(width() - 2, 0, 2, height(), outline);
        }
        if (dropPosition != 0) {
            painter.fillRect(0, dropPosition < 0 ? 0 : height() - 3, width(), 3, palette().color(QPalette::Highlight));
        }
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                dragStart = mouse->globalPosition().toPoint();
                dragArmed = true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            dragArmed = false;
        } else if (event->type() == QEvent::MouseMove && dragArmed) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (!(mouse->buttons() & Qt::LeftButton)) {
                dragArmed = false;
                return false;
            }
            if ((mouse->globalPosition().toPoint() - dragStart).manhattanLength()
                >= QApplication::startDragDistance()) {
                dragArmed = false;
                if (auto *button = qobject_cast<QAbstractButton *>(watched)) {
                    button->setDown(false);
                }
                auto *data = new QMimeData;
                data->setData(rowMimeType, property("formula_row_id").toByteArray());
                QDrag drag(this);
                drag.setMimeData(data);
                drag.setPixmap(grab());
                drag.setHotSpot(mapFromGlobal(dragStart));
                drag.exec(Qt::MoveAction);
                return true;
            }
        }
        return QFrame::eventFilter(watched, event);
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (list->draggedRow(event->mimeData())) {
            event->setDropAction(Qt::MoveAction);
            event->accept();
        }
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        auto *source = list->draggedRow(event->mimeData());
        if (!source) {
            return;
        }
        dropPosition = source == this ? 0 : (event->position().y() < height() / 2 ? -1 : 1);
        update();
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }

    void dragLeaveEvent(QDragLeaveEvent *event) override
    {
        dropPosition = 0;
        update();
        event->accept();
    }

    void dropEvent(QDropEvent *event) override
    {
        auto *source = list->draggedRow(event->mimeData());
        if (source) {
            list->moveRow(source, this, event->position().y() < height() / 2);
            event->setDropAction(Qt::MoveAction);
            event->accept();
        }
        dropPosition = 0;
        update();
    }
    bool event(QEvent *event) override
    {
        const bool result = QFrame::event(event);
        if (event->type() == QEvent::LayoutRequest && layout()) {
            const int desired = layout()->sizeHint().height();
            if (height() != desired) {
                setFixedHeight(desired);
            }
        }
        return result;
    }
    void setHasContent(bool filled)
    {
        hasContent = filled;
        colorButton->setVisible(filled);
    }

    void updateColorButton()
    {
        colorButton->setColor(color);
    }
    FormulaList *list;
    QString plotName, expressionText;
    bool hasContent = false;
    QColor color;
    QAction *visibilityAction, *rangeAction;
    GraphColorButton *colorButton;
    FormulaInput *formulaEditor;
    Analitza::ExpressionEdit *textEditor;
    QStackedWidget *inputModes;
    QVBoxLayout *editorLayout;
    QWidget *rangeInputs;
    QLineEdit *fromInput, *toInput;
    QLabel *errorLabel;
    QTimer *updateTimer;
    QPoint dragStart;
    bool dragArmed = false;
    int dropPosition = 0;
};

FormulaList::FormulaList(
    Analitza::PlotsModel *model, const QSharedPointer<Analitza::Variables> &variables, QWidget *parent)
    : QWidget(parent)
    , m_plotModel(model)
    , m_variables(variables)
{
    setObjectName(QStringLiteral("formula_list"));
    setMinimumWidth(310);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *toolbarLayout = new QHBoxLayout;
    auto *functionSelector = new QComboBox(this);
    functionSelector->setObjectName(QStringLiteral("shared_functions"));
    functionSelector->setPlaceholderText(i18n("Functions"));
    const QStringList names = QStringLiteral(
        "sqrt abs sin cos tan cot ln log log2 exp arcsin arccos arctan min max floor ceiling factorial sinh cosh tanh "
        "sec csc arccot gcd lcm sech csch coth arcsinh arccosh arctanh arcsec arccsc arcsech arccsch")
                                  .split(QLatin1Char(' '));
    functionSelector->addItems(names);
    functionSelector->setCurrentIndex(-1);
    auto comboPalette = functionSelector->palette();
    comboPalette.setColor(QPalette::PlaceholderText, comboPalette.color(QPalette::ButtonText));
    functionSelector->setPalette(comboPalette);
    functionSelector->view()->setMinimumWidth(
        qMax(180, functionSelector->fontMetrics().horizontalAdvance(QStringLiteral("Functions")) + 55));
    QStyleOptionComboBox comboStyle;
    comboStyle.initFrom(functionSelector);
    comboStyle.frame = true;
    const QFontMetrics metrics = functionSelector->fontMetrics();
    const QSize labelSize(metrics.horizontalAdvance(i18n("Functions")), metrics.height());
    functionSelector->setFixedWidth(functionSelector->style()
            ->sizeFromContents(QStyle::CT_ComboBox, &comboStyle, labelSize, functionSelector)
            .width());
    connect(functionSelector, &QComboBox::activated, this, [this, functionSelector](int index) {
        if (index >= 0) {
            insertIntoActiveRow(functionSelector->itemText(index), true);
        }
        functionSelector->setCurrentIndex(-1);
    });
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(functionSelector);
    layout->addLayout(toolbarLayout);
    for (auto *ancestor = parentWidget(); ancestor; ancestor = ancestor->parentWidget()) {
        if (auto *dock = qobject_cast<QDockWidget *>(ancestor)) {
            auto alignControls = [this, toolbarLayout](Qt::DockWidgetArea area) {
                if (area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea) {
                    return;
                }
                m_controlsOnLeft = area == Qt::LeftDockWidgetArea;
                toolbarLayout->setDirection(m_controlsOnLeft ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight);
                for (auto *row : m_rows) {
                    row->setControlsOnLeft(m_controlsOnLeft);
                }
            };
            connect(dock, &QDockWidget::dockLocationChanged, this, alignControls);
            alignControls(dock->dockLocation());
            break;
        }
    }
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll);
    auto *body = new QWidget(this);
    body->setAutoFillBackground(true);
    body->setBackgroundRole(QPalette::Base);
    body->setObjectName(QStringLiteral("formula_rows_body"));
    body->setAcceptDrops(true);
    body->installEventFilter(this);
    m_rowsLayout = new QVBoxLayout(body);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(0);
    m_rowsLayout->addStretch();
    scroll->setWidget(body);
    connect(model, &QAbstractItemModel::rowsInserted, this, [this] {
        syncRowsFromModel();
    });
    connect(model, &QAbstractItemModel::rowsRemoved, this, [this] {
        syncRowsFromModel();
    });
    connect(model, &QAbstractItemModel::modelReset, this, [this] {
        syncRowsFromModel();
    });
    connect(model, &QAbstractItemModel::dataChanged, this, [this] {
        syncRowsFromModel();
    });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *focused) {
        if (m_activeRow) {
            m_activeRow->update();
        }
        if (!focused) {
            return;
        }
        for (auto *row : m_rows) {
            if (row->isAncestorOf(focused) && focused->window() == window()) {
                setActiveRow(row);
                break;
            }
        }
    });
    window()->installEventFilter(this);
    syncRowsFromModel();
    if (m_rows.isEmpty()) {
        appendEmptyRow();
    }
}

FormulaList::~FormulaList()
{
    // QWidget destruction can change focus after this class's members are gone.
    disconnect(qApp, nullptr, this, nullptr);
    window()->removeEventFilter(this);
}

void FormulaList::appendEmptyRow()
{
    auto *row = new FormulaRow(this);
    row->setControlsOnLeft(m_controlsOnLeft);
    m_rows.append(row);
    if (!m_activeRow) {
        m_activeRow = row;
    }
    m_rowsLayout->insertWidget(m_rowsLayout->count() - 1, row);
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
            m_rowsLayout->removeWidget(row);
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
            appendEmptyRow();
            row = m_rows.last();
            row->plotName = plot->name();
            row->setObjectName(QStringLiteral("formula_row_") + row->plotName);
        }
        if (auto *curve = dynamic_cast<Analitza::PlaneCurve *>(plot)) {
            const QSignalBlocker blockRange(row->rangeAction), blockFrom(row->fromInput), blockTo(row->toInput);
            row->rangeAction->setChecked(curve->hasIntervals());
            row->rangeInputs->setVisible(curve->hasIntervals());
            if (curve->hasIntervals() && !curve->parameters().isEmpty()) {
                const auto interval = curve->interval(curve->parameters().first());
                row->fromInput->setText(QString::number(interval.first, 'g', 16));
                row->toInput->setText(QString::number(interval.second, 'g', 16));
            }
        }
        const QString expressionText = plot->expression().toString();
        if (row->expressionText != expressionText) {
            row->expressionText = expressionText;
            row->setHasContent(!expressionText.trimmed().isEmpty());
            row->formulaEditor->setExpression(expressionText);
            if (row->inputModes->currentIndex() == 1) {
                row->textEditor->setText(expressionText);
            }
        }
        row->color = plot->color();
        row->updateColorButton();
        row->visibilityAction->setChecked(plot->isVisible());
    }
}

void FormulaList::updatePlotForRow(FormulaRow *row)
{
    if (m_updatingModel) {
        return;
    }
    QScopedValueRollback<bool> guard(m_updatingModel, true);
    row->errorLabel->hide();
    const auto index = m_plotModel->indexForName(row->plotName);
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
    if (row->inputModes->currentIndex() == 0 && !row->formulaEditor->isValid()) {
        return;
    }
    auto fail = [row](const QString &message) {
        row->errorLabel->setText(message);
        row->errorLabel->show();
    };
    QString plotSource = row->expressionText;
    static const QRegularExpression axisEquation(QStringLiteral("^\\s*([xy])\\s*=\\s*(.+)$"));
    const auto equation = axisEquation.match(plotSource);
    if (equation.hasMatch()) {
        const QString parameter
            = equation.captured(1) == QStringLiteral("x") ? QStringLiteral("y") : QStringLiteral("x");
        plotSource = parameter + QStringLiteral("->(") + equation.captured(2) + QLatin1Char(')');
    }
    auto *factory = Analitza::PlotsFactory::self();
    auto request = factory->requestPlot(Analitza::Expression(plotSource), Analitza::Dim2D, m_variables);
    if (!request.canDraw() && request.expression().isCorrect() && request.expression().bvarList().isEmpty()) {
        // A constant still describes y=f(x); keep an explicit parameter so the
        // plot factory does not treat it as a standalone calculator result.
        request = factory->requestPlot(
            Analitza::Expression(QStringLiteral("x->(") + plotSource + QLatin1Char(')')), Analitza::Dim2D, m_variables);
    }
    if (!request.canDraw()) {
        fail(request.errors().join(QStringLiteral("\n")));
        return;
    }
    const QString plotName = index.isValid() ? row->plotName : m_plotModel->freeId();
    std::unique_ptr<Analitza::PlaneCurve> curve(
        static_cast<Analitza::PlaneCurve *>(request.create(row->color, plotName)));
    if (row->rangeAction->isChecked()) {
        auto evaluateBound = [this](const QString &expressionText, bool &ok) {
            Analitza::Analyzer analyzer(m_variables);
            analyzer.setExpression(Analitza::Expression(expressionText));
            const auto result = analyzer.calculate();
            ok = result.isCorrect() && result.isReal();
            return ok ? result.toReal().value() : 0.;
        };
        bool lowerBoundValid = false;
        bool upperBoundValid = false;
        const double lowerBound = evaluateBound(row->fromInput->text(), lowerBoundValid);
        const double upperBound = evaluateBound(row->toInput->text(), upperBoundValid);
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
    curve->setVisible(row->visibilityAction->isChecked());
    row->plotName = plotName;
    if (index.isValid()) {
        m_plotModel->updatePlot(index.row(), curve.release());
    } else {
        m_plotModel->addPlot(curve.release());
    }
}

void FormulaList::removeRow(FormulaRow *row)
{
    if (m_rows.size() <= 1) {
        return;
    }
    QScopedValueRollback<bool> guard(m_updatingModel, true);
    const auto index = m_plotModel->indexForName(row->plotName);
    if (index.isValid()) {
        m_plotModel->removeRow(index.row());
    }
    m_rows.removeOne(row);
    m_rowsLayout->removeWidget(row);
    row->deleteLater();
    if (m_activeRow == row) {
        row->formulaEditor->blurEditor();
        m_activeRow = nullptr;
    }
}

void FormulaList::refresh()
{
    for (auto *row : QList<FormulaRow *>(m_rows)) {
        if (!row->expressionText.isEmpty()) {
            updatePlotForRow(row);
        }
    }
}

void FormulaList::removeEmptyRow(FormulaRow *row)
{
    if (row->hasContent) {
        return;
    }

    const int index = m_rows.indexOf(row);
    if (index < 0) {
        return;
    }

    QPointer<FormulaRow> neighbour;
    if (index > 0) {
        neighbour = m_rows[index - 1];
    } else if (m_rows.size() > 1) {
        neighbour = m_rows[1];
    }

    removeRow(row);
    if (neighbour) {
        focusAdjacentRow(neighbour, 0);
    }
}

bool FormulaList::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == window() && (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate)) {
        if (m_activeRow) {
            m_activeRow->update();
        }
    }

    // The unused space below the last block is also a target: drop there to
    // move a row to the end, including when there are manually added empty rows.
    if (watched->objectName() == QStringLiteral("formula_rows_body")) {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop) {
            auto *drop = static_cast<QDropEvent *>(event);
            if (auto *row = draggedRow(drop->mimeData())) {
                if (event->type() == QEvent::Drop && !m_rows.isEmpty()) {
                    moveRow(row, m_rows.last(), false);
                }
                drop->setDropAction(Qt::MoveAction);
                drop->accept();
                return true;
            }
        }
    }
    if (event->type() == QEvent::FocusIn) {
        for (auto *row : m_rows) {
            if (row->textEditor == watched) {
                setActiveRow(row);
            }
        }
    }
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->modifiers() == Qt::NoModifier && key->key() == Qt::Key_Backspace) {
            for (auto *row : m_rows) {
                if (row->textEditor == watched && row->textEditor->toPlainText().trimmed().isEmpty()) {
                    removeEmptyRow(row);
                    return true;
                }
            }
        }
        const bool navigationKey = key->key() == Qt::Key_Up || key->key() == Qt::Key_Down
            || key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
        const auto modifiers = key->modifiers() & ~Qt::KeypadModifier;
        if (modifiers == Qt::NoModifier && navigationKey) {
            for (auto *row : m_rows) {
                if (row->textEditor == watched) {
                    focusAdjacentRow(row, key->key() == Qt::Key_Up ? -1 : 1);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

FormulaRow *FormulaList::draggedRow(const QMimeData *data) const
{
    const QByteArray id = data->data(rowMimeType);
    if (id.isEmpty()) {
        return nullptr;
    }
    for (auto *row : m_rows) {
        if (row->property("formula_row_id").toByteArray() == id) {
            return row;
        }
    }
    return nullptr;
}

void FormulaList::moveRow(FormulaRow *row, FormulaRow *target, bool before)
{
    if (row == target || !m_rows.contains(row) || !m_rows.contains(target)) {
        return;
    }
    m_rows.removeOne(row);
    const int destination = m_rows.indexOf(target) + (before ? 0 : 1);
    m_rows.insert(destination, row);
    m_rowsLayout->removeWidget(row);
    m_rowsLayout->insertWidget(destination, row);
    // Keep the existing widgets and graph objects: dragging must not reload the
    // editor, reset its formula/range, or create another WebEngine process.
}

void FormulaList::focusAdjacentRow(FormulaRow *row, int direction)
{
    const int current = m_rows.indexOf(row);
    if (current < 0 || (direction != 1 && direction != -1 && direction != 0)) {
        return;
    }
    const int next = current + direction;
    if (next < 0) {
        return;
    }
    if (next == m_rows.size()) {
        if (!row->hasContent) {
            return;
        }
        appendEmptyRow();
    }
    auto *target = m_rows[next];
    setActiveRow(target);
    if (target->inputModes->currentIndex() == 0) {
        target->formulaEditor->focusEditor();
    } else {
        target->textEditor->setFocus();
    }
    auto *scroll = findChild<QScrollArea *>();
    if (scroll) {
        QTimer::singleShot(0, target, [scroll, target] {
            scroll->ensureWidgetVisible(target, 0, 8);
        });
    }
}

void FormulaList::setActiveRow(FormulaRow *row)
{
    if (m_activeRow && m_activeRow != row) {
        m_activeRow->formulaEditor->blurEditor();
        m_activeRow->update();
    }
    m_activeRow = row;
    row->formulaEditor->markActive();
    row->update();
}

void FormulaList::insertIntoActiveRow(const QString &value, bool function)
{
    if (m_rows.isEmpty()) {
        appendEmptyRow();
    }
    if (!m_activeRow && !m_rows.isEmpty()) {
        setActiveRow(m_rows.first());
    }
    if (!m_activeRow) {
        return;
    }
    if (m_activeRow->inputModes->currentIndex() == 0) {
        if (function) {
            m_activeRow->formulaEditor->insertFunction(value);
        } else {
            m_activeRow->formulaEditor->insertLatex(value);
        }
    } else {
        QString expressionText = value;
        if (function) {
            expressionText += QStringLiteral("()");
        } else if (value.contains(QStringLiteral("frac"))) {
            expressionText = QStringLiteral("()/()");
        } else if (value.contains(QStringLiteral("sqrt"))) {
            expressionText = QStringLiteral("sqrt()");
        } else if (value.contains(QStringLiteral("sin"))) {
            expressionText = QStringLiteral("sin()");
        } else if (value.contains(QStringLiteral("cos"))) {
            expressionText = QStringLiteral("cos()");
        } else if (value.contains(QStringLiteral("pi"))) {
            expressionText = QStringLiteral("pi");
        } else {
            expressionText = QStringLiteral("^()");
        }
        m_activeRow->textEditor->setFocus();
        m_activeRow->textEditor->insertPlainText(expressionText);
    }
}
