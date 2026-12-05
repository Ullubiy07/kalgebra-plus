#include "formulainput.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QThread>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <analitza/analyzer.h>
#include <analitza/expression.h>
#include <analitza/value.h>
#include <cmath>
#include <cstdio>

template <class Condition> bool waitFor(Condition condition)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
        QThread::msleep(10);
    }
    return condition();
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    FormulaInput editor;
    editor.resize(440, 230);
    QString expression;
    int edited = 0, rejectedSource = 0, submitted = 0;
    QObject::connect(&editor, &FormulaInput::expressionEdited, [&](const QString &text) {
        expression = text;
        ++edited;
    });
    QObject::connect(&editor, &FormulaInput::sourceNotSupported, [&](const QString &) {
        ++rejectedSource;
    });
    QObject::connect(&editor, &FormulaInput::submitRequested, [&] {
        ++submitted;
    });
    editor.setExpression(QStringLiteral("1/(x^2+1)"));
    editor.focusEditor();
    editor.blurEditor();
    if (editor.findChild<QWebEngineView *>()) {
        std::fputs("FAIL: a hidden editor must not create a WebEngine view\n", stderr);
        return 12;
    }
    editor.show();
    if (!waitFor([&] {
            return editor.isValid() && edited > 0;
        })) {
        std::fputs("FAIL: offline MathLive/WebChannel did not initialize\n", stderr);
        return 1;
    }
    auto *view = editor.findChild<QWebEngineView *>();
    if (!view) {
        return 2;
    }
    editor.hide();
    editor.show();
    if (editor.findChildren<QWebEngineView *>().size() != 1 || editor.findChild<QWebEngineView *>() != view) {
        std::fputs("FAIL: reopening must reuse the existing editor\n", stderr);
        return 13;
    }
    std::puts("PASS: hidden editor creates no WebEngine view; first show loads stored source and reopening reuses it");
    auto put = [&](const QString &latex) {
        const QString json = QString::fromUtf8(QJsonDocument(QJsonArray { latex }).toJson(QJsonDocument::Compact));
        view->page()->runJavaScript(
            QStringLiteral("field.setValue((%1)[0],{silenceNotifications:true});send();").arg(json));
    };
    auto numeric = [&](double expected) {
        QString input = expression;
        input.replace(QRegularExpression(QStringLiteral("\\bx\\b")), QStringLiteral("(0.5)"));
        Analitza::Analyzer analyzer;
        analyzer.setExpression(Analitza::Expression(input));
        const auto result = analyzer.calculate();
        const bool valid = result.isCorrect() && result.isReal();
        std::fprintf(stderr, "CASE: %s => %s; expected=%.15g actual=%.15g valid=%d\n", qPrintable(expression),
            qPrintable(result.toString()), expected, valid ? result.toReal().value() : 0.0, valid);
        return valid && std::abs(result.toReal().value() - expected) < 1e-10;
    };
    if (!numeric(0.8)) {
        return 3;
    }
    const QList<QPair<QString, double>> cases = { { QStringLiteral("e^{-\\frac{x^2}{2}}"), std::exp(-0.125) },
        { QStringLiteral("\\sin\\left(x\\right)"), std::sin(0.5) }, { QStringLiteral("\\sqrt{x}"), std::sqrt(0.5) },
        { QStringLiteral("2x+3\\left(x+1\\right)"), 5.5 }, { QStringLiteral("-x^2"), -0.25 },
        { QStringLiteral("\\cos\\left(x\\right)"), std::cos(0.5) },
        { QStringLiteral("\\tan\\left(x\\right)"), std::tan(0.5) },
        { QStringLiteral("\\ln\\left(x\\right)"), std::log(0.5) }, { QStringLiteral("\\left|x\\right|"), 0.5 },
        { QStringLiteral("\\exp\\left(x\\right)"), std::exp(0.5) }, { QStringLiteral("\\log_{2}\\left(x\\right)"), -1 },
        { QStringLiteral("\\log 2\\left(x\\right)"), -1 }, { QStringLiteral("2\\log_{2}\\left(x\\right)"), -2 },
        { QStringLiteral("\\log\\left(2x\\right)"), 0 } };
    for (const auto &item : cases) {
        const int before = edited;
        put(item.first);
        if (!waitFor([&] {
                return edited > before;
            })
            || !editor.isValid() || !numeric(item.second)) {
            std::fprintf(stderr, "FAILED LATEX: %s valid=%d edited=%d before=%d\n", qPrintable(item.first),
                editor.isValid(), edited, before);
            return 4;
        }
    }
    const QList<QPair<QString, double>> extraCases = { { QStringLiteral("sec(x)"), 1.139493927324549 },
        { QStringLiteral("csc(x)"), 2.085829642933488 }, { QStringLiteral("cot(x)"), 1.830487721712452 },
        { QStringLiteral("sinh(x)"), 0.5210953054937474 }, { QStringLiteral("cosh(x)"), 1.1276259652063807 },
        { QStringLiteral("tanh(x)"), 0.46211715726000974 }, { QStringLiteral("sech(x)"), 0.886818883970074 },
        { QStringLiteral("csch(x)"), 1.9190347513349437 }, { QStringLiteral("coth(x)"), 2.163953413738653 },
        { QStringLiteral("arcsin(x)"), 0.5235987755982989 }, { QStringLiteral("arccos(x)"), 1.0471975511965979 },
        { QStringLiteral("arctan(x)"), 0.4636476090008061 }, { QStringLiteral("arccot(x)"), 1.1071487177940904 },
        { QStringLiteral("arccosh(2)"), 1.3169578969248168 }, { QStringLiteral("arccsc(2)"), 0.5235987755982989 },
        { QStringLiteral("arccsch(x)"), 1.4436354751788103 }, { QStringLiteral("arcsec(2)"), 1.0471975511965979 },
        { QStringLiteral("arcsech(x)"), 1.3169578969248168 }, { QStringLiteral("arcsinh(x)"), 0.48121182505960347 },
        { QStringLiteral("arctanh(x)"), 0.5493061443340549 }, { QStringLiteral("log(100)"), 2 },
        { QStringLiteral("floor(x)"), 0 }, { QStringLiteral("ceiling(x)"), 1 }, { QStringLiteral("factorial(5)"), 120 },
        { QStringLiteral("5!"), 120 }, { QStringLiteral("min(x,2)"), 0.5 }, { QStringLiteral("max(x,2,3)"), 3 },
        { QStringLiteral("gcd(12,18)"), 6 }, { QStringLiteral("lcm(12,18)"), 36 }, { QStringLiteral("log2(8)"), 3 },
        { QStringLiteral("log2(x)"), -1 } };
    for (const auto &item : extraCases) {
        const int before = edited;
        editor.setExpression(item.first);
        if (!waitFor([&] {
                return edited > before;
            })
            || !editor.isValid() || !numeric(item.second)) {
            std::fprintf(stderr, "FAILED FUNCTION: %s\n", qPrintable(item.first));
            return 10;
        }
    }
    bool dropdownDone = false, dropdownValid = false;
    view->page()->runJavaScript(QStringLiteral(R"JS(
        (()=>{
            for(const name of KAlgebraFormula.functionNames){
                field.setValue('x',{silenceNotifications:true});
                field.executeCommand('selectAll');
                functionSelect.value=name;functionSelect.onchange();
                const latex=field.getValue().replace(/\\placeholder\{[^}]*\}/g,'2');
                const args=['min','max','gcd','lcm'].includes(name)?'x,2':'x';
                const actual=KAlgebraFormula.fromLatex(latex,api.convertLatexToAsciiMath);
                if(actual!==KAlgebraFormula.parseAscii(name+'('+args+')'))throw Error(name+': '+latex);
                field.setValue(latex,{silenceNotifications:true});
            }
            send();
            return true;
        })()
    )JS"),
        [&](const QVariant &result) {
            dropdownValid = result.toBool();
            dropdownDone = true;
        });
    if (!waitFor([&] {
            return dropdownDone && editor.isValid();
        })
        || !dropdownValid) {
        std::fputs("FAIL: Functions dropdown insertion\n", stderr);
        return 11;
    }
    std::puts("PASS: every Functions dropdown entry survives interactive MathLive serialization");
    view->page()->runJavaScript(QStringLiteral("bridge.submit();"));
    if (!waitFor([&] {
            return submitted == 1;
        })) {
        return 5;
    }
    const int before = edited;
    put(QStringLiteral("\\sum_{k=1}^{n}k"));
    if (!waitFor([&] {
            return !editor.isValid();
        })
        || edited != before) {
        return 6;
    }
    view->page()->runJavaScript(QStringLiteral("bridge.submit();"));
    app.processEvents();
    if (submitted != 1) {
        return 7;
    }
    put(QString());
    if (!waitFor([&] {
            return edited > before;
        })
        || !expression.isEmpty() || editor.isValid()) {
        return 8;
    }
    editor.setExpression(QStringLiteral("integral(x)"));
    if (!waitFor([&] {
            return rejectedSource > 0;
        })) {
        return 9;
    }
    std::puts("PASS: offline visual editor, WebChannel, numeric Analitza results, unsupported input rejection, empty "
              "input and submit validation");
    return 0;
}
