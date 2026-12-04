#include "formulainput.h"
#include <QFile>
#include <QLabel>
#include <QPalette>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <KLocalizedString>

FormulaBridge::FormulaBridge(FormulaInput *owner) : QObject(owner), m_owner(owner)
{
    connect(owner, &FormulaInput::sourceChanged, this, &FormulaBridge::sourceChanged);
}
void FormulaBridge::ready() { m_owner->ready(); }
void FormulaBridge::inputChanged(const QString &expression, const QString &error) { m_owner->inputChanged(expression,error); }
void FormulaBridge::unsupportedSource(const QString &error) { m_owner->unsupportedSource(error); }
void FormulaBridge::submit() { m_owner->submit(); }

FormulaInput::FormulaInput(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    m_view = new QWebEngineView(this);
    m_view->setMinimumHeight(155);
    m_view->setContextMenuPolicy(Qt::NoContextMenu);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setStyleSheet(QStringLiteral("color: #e58b73;"));
    m_status->hide();
    layout->addWidget(m_view);
    layout->addWidget(m_status);
    auto *channel = new QWebChannel(m_view->page());
    channel->registerObject(QStringLiteral("editorBridge"), new FormulaBridge(this));
    m_view->page()->setWebChannel(channel);
    m_view->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    const auto background = palette().color(QPalette::Base);
    m_view->page()->setBackgroundColor(background);
    const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kalgebra/formula/index.html"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_status->setText(i18n("Formula editor files are missing. Use Text mode."));
        m_status->show();
        return;
    }
    QString html = QString::fromUtf8(file.readAll());
    html.replace(QStringLiteral("__BG__"), background.name());
    html.replace(QStringLiteral("__FG__"), palette().color(QPalette::Text).name());
    html.replace(QStringLiteral("__ACCENT__"), palette().color(QPalette::Highlight).name());
    html.replace(QStringLiteral("__SCHEME__"), background.lightness() < 128 ? QStringLiteral("dark") : QStringLiteral("light"));
    m_view->setHtml(html, QUrl::fromLocalFile(path));
}

void FormulaInput::setExpression(const QString &expression)
{
    m_source = expression;
    if (m_ready) Q_EMIT sourceChanged(expression);
}

void FormulaInput::focusEditor() { m_view->setFocus(); }
void FormulaInput::ready() { m_ready = true; Q_EMIT sourceChanged(m_source); }

void FormulaInput::inputChanged(const QString &expression, const QString &error)
{
    m_valid = error.isEmpty() && !expression.isEmpty();
    m_status->setText(error);
    m_status->setVisible(!error.isEmpty());
    if (error.isEmpty()) { m_source = expression; Q_EMIT expressionEdited(expression); }
    Q_EMIT validityChanged(m_valid);
}

void FormulaInput::unsupportedSource(const QString &error)
{
    m_valid = false;
    m_status->setText(error);
    m_status->show();
    Q_EMIT sourceNotSupported(error);
}

void FormulaInput::submit() { if (m_valid) Q_EMIT submitRequested(); }
