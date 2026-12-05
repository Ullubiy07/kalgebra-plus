#include "formulainput.h"
#include <KLocalizedString>
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPalette>
#include <QShowEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>

FormulaBridge::FormulaBridge(FormulaInput *owner)
    : QObject(owner)
    , m_owner(owner)
{
    connect(owner, &FormulaInput::sourceChanged, this, &FormulaBridge::sourceChanged);
}
void FormulaBridge::ready()
{
    m_owner->ready();
}
void FormulaBridge::inputChanged(const QString &expression, const QString &error)
{
    m_owner->inputChanged(expression, error);
}
void FormulaBridge::unsupportedSource(const QString &error)
{
    m_owner->unsupportedSource(error);
}
void FormulaBridge::submit()
{
    m_owner->submit();
}
void FormulaBridge::focused()
{
    Q_EMIT m_owner->focused();
}
void FormulaBridge::resized(int height)
{
    m_owner->resizeEditor(height);
}
void FormulaBridge::navigate(int direction)
{
    Q_EMIT m_owner->navigationRequested(direction);
}
void FormulaBridge::contentChanged(bool hasContent)
{
    Q_EMIT m_owner->contentChanged(hasContent);
}

void FormulaBridge::removeEmptyRow()
{
    Q_EMIT m_owner->emptyRowRemovalRequested();
}

FormulaInput::FormulaInput(QWidget *parent, bool compact)
    : QWidget(parent)
    , m_compact(compact)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setStyleSheet(QStringLiteral("color: #e58b73;"));
    m_status->hide();
    layout->addWidget(m_status);
    if (compact) {
        setFixedHeight(64);
    } else {
        setMinimumHeight(180);
    }
}

void FormulaInput::showEvent(QShowEvent *event)
{
    // The legacy Add tab stays hidden during normal List use. Merely storing
    // its source or requesting focus must not start another WebEngine page.
    QWidget::showEvent(event);
    // QTabWidget can briefly show/reparent its first child while constructing
    // a page that is then hidden. Wait until that visibility has settled.
    QTimer::singleShot(0, this, [this] {
        if (isVisible()) {
            initializeEditor();
        }
    });
}

void FormulaInput::initializeEditor()
{
    if (m_view) {
        return;
    }
    m_view = new QWebEngineView(this);
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (now && (now == m_view || m_view->isAncestorOf(now))) {
            Q_EMIT focused();
        }
    });
    if (m_compact) {
        m_view->setFixedHeight(64);
    } else {
        m_view->setMinimumHeight(180);
    }
    m_view->setContextMenuPolicy(Qt::NoContextMenu);
    static_cast<QVBoxLayout *>(layout())->insertWidget(0, m_view);
    auto *channel = new QWebChannel(m_view->page());
    channel->registerObject(QStringLiteral("editorBridge"), new FormulaBridge(this));
    m_view->page()->setWebChannel(channel);
    m_view->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    const auto background = palette().color(QPalette::Base);
    m_view->page()->setBackgroundColor(background);
    const QString path
        = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kalgebra/formula/index.html"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_status->setText(i18n("Formula editor files are missing. Use Text mode."));
        m_status->show();
        return;
    }
    QString html = QString::fromUtf8(file.readAll());
    html.replace(QStringLiteral("__COMPACT__"), m_compact ? QStringLiteral("compact") : QString());
    html.replace(QStringLiteral("__BG__"), background.name());
    html.replace(QStringLiteral("__FG__"), palette().color(QPalette::Text).name());
    html.replace(QStringLiteral("__ACCENT__"), palette().color(QPalette::Highlight).name());
    html.replace(
        QStringLiteral("__SCHEME__"), background.lightness() < 128 ? QStringLiteral("dark") : QStringLiteral("light"));
    m_view->setHtml(html, QUrl::fromLocalFile(path));
}

void FormulaInput::setExpression(const QString &expression)
{
    m_source = expression;
    if (m_ready) {
        Q_EMIT sourceChanged(expression);
    }
}

void FormulaInput::focusEditor()
{
    m_editorActive = true;
    Q_EMIT focused();
    if (!m_view) {
        m_focusOnReady = true;
        return;
    }
    m_view->setFocus();
    if (m_ready) {
        m_view->page()->runJavaScript(QStringLiteral("field.focus();"));
    } else {
        m_focusOnReady = true;
    }
}
static QString javascriptString(const QString &value)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray { value }).toJson(QJsonDocument::Compact))
        + QStringLiteral("[0]");
}
void FormulaInput::blurEditor()
{
    m_editorActive = false;
    m_focusOnReady = false;
    // MathLive 0.111.4's public blur() can leave its internal caret active
    // when moving between separate WebEngine pages. Finish that transition too.
    auto clearCaret = [this] {
        if (!m_editorActive && m_ready) {
            m_view->page()->runJavaScript(
                QStringLiteral("field.blur();field._mathfield?.onBlur({dispatchEvents:false});"));
        }
    };
    clearCaret();
    QTimer::singleShot(100, this, clearCaret);
    if (m_view) {
        m_view->clearFocus();
    }
}
void FormulaInput::insertLatex(const QString &latex)
{
    if (m_ready) {
        focusEditor();
        m_view->page()->runJavaScript(
            QStringLiteral("field.focus();field.executeCommand(['insert',%1]);send();").arg(javascriptString(latex)));
    }
}
void FormulaInput::insertFunction(const QString &name)
{
    if (m_ready) {
        focusEditor();
        m_view->page()->runJavaScript(
            QStringLiteral("functionSelect.value=%1;functionSelect.onchange();").arg(javascriptString(name)));
    }
}
void FormulaInput::resizeEditor(int height)
{
    if (!m_compact) {
        return;
    }
    m_view->setFixedHeight(qBound(48, height, 500));
    setFixedHeight(m_view->height()
        + (m_status->isHidden() ? 0 : m_status->heightForWidth(qMax(80, width())) + layout()->spacing()));
    Q_EMIT sizeChanged();
}
void FormulaInput::ready()
{
    m_ready = true;
    Q_EMIT sourceChanged(m_source);
    if (m_focusOnReady) {
        m_focusOnReady = false;
        focusEditor();
    }
}

void FormulaInput::inputChanged(const QString &expression, const QString &error)
{
    m_valid = error.isEmpty() && !expression.isEmpty();
    m_status->setText(error);
    m_status->setVisible(!error.isEmpty());
    if (m_compact) {
        resizeEditor(m_view->height());
    }
    if (error.isEmpty()) {
        m_source = expression;
        Q_EMIT expressionEdited(expression);
    }
    Q_EMIT validityChanged(m_valid);
}

void FormulaInput::unsupportedSource(const QString &error)
{
    m_valid = false;
    m_status->setText(error);
    m_status->show();
    if (m_compact) {
        resizeEditor(m_view->height());
    }
    Q_EMIT sourceNotSupported(error);
}

void FormulaInput::submit()
{
    if (m_valid) {
        Q_EMIT submitRequested();
    }
}
