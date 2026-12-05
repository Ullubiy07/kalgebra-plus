#pragma once
#include <QWidget>
class QLabel;
class QWebEngineView;
class FormulaInput;

class FormulaBridge : public QObject {
    Q_OBJECT
public:
    explicit FormulaBridge(FormulaInput *owner);
    Q_INVOKABLE void ready();
    Q_INVOKABLE void inputChanged(const QString &expression, const QString &error);
    Q_INVOKABLE void unsupportedSource(const QString &error);
    Q_INVOKABLE void submit();
    Q_INVOKABLE void focused();
    Q_INVOKABLE void resized(int height);
    Q_INVOKABLE void navigate(int direction);
    Q_INVOKABLE void contentChanged(bool hasContent);
    Q_INVOKABLE void removeEmptyRow();
Q_SIGNALS:
    void sourceChanged(const QString &source);

private:
    FormulaInput *m_owner;
};

class FormulaInput : public QWidget {
    Q_OBJECT
public:
    explicit FormulaInput(QWidget *parent = nullptr, bool compact = false);
    void setExpression(const QString &expression);
    bool isValid() const
    {
        return m_valid;
    }
    bool isReady() const
    {
        return m_ready;
    }
    void focusEditor();
    void blurEditor();
    void markActive()
    {
        m_editorActive = true;
    }
    void insertLatex(const QString &latex);
    void insertFunction(const QString &name);
    void resizeEditor(int height);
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
    void focused();
    void sizeChanged();
    void navigationRequested(int direction);
    void contentChanged(bool hasContent);
    void emptyRowRemovalRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void initializeEditor();
    QWebEngineView *m_view = nullptr;
    QLabel *m_status;
    QString m_source;
    bool m_ready = false;
    bool m_valid = false;
    bool m_compact = false;
    bool m_focusOnReady = false;
    bool m_editorActive = false;
};
