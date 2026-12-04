#pragma once
#include <QWidget>
class QLabel;
class QWebEngineView;
class FormulaInput;

class FormulaBridge : public QObject
{
    Q_OBJECT
public:
    explicit FormulaBridge(FormulaInput *owner);
    Q_INVOKABLE void ready();
    Q_INVOKABLE void inputChanged(const QString &expression, const QString &error);
    Q_INVOKABLE void unsupportedSource(const QString &error);
    Q_INVOKABLE void submit();
Q_SIGNALS:
    void sourceChanged(const QString &source);
private:
    FormulaInput *m_owner;
};

class FormulaInput : public QWidget
{
    Q_OBJECT
public:
    explicit FormulaInput(QWidget *parent = nullptr);
    void setExpression(const QString &expression);
    bool isValid() const { return m_valid; }
    void focusEditor();
    Q_INVOKABLE void ready();
    Q_INVOKABLE void inputChanged(const QString &expression, const QString &error);
    Q_INVOKABLE void unsupportedSource(const QString &error);
    Q_INVOKABLE void submit();
Q_SIGNALS:
    void sourceChanged(const QString &source);
    void expressionEdited(const QString &expression);
    void validityChanged(bool valid);
    void sourceNotSupported(const QString &error);
    void submitRequested();
private:
    QWebEngineView *m_view;
    QLabel *m_status;
    QString m_source;
    bool m_ready = false;
    bool m_valid = false;
};
