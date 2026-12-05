#pragma once

#include <QApplication>
#include <QProxyStyle>
#include <QStyleOptionTab>

class GraphTabStyle final : public QProxyStyle {
public:
    explicit GraphTabStyle(QObject *owner)
        : QProxyStyle(QApplication::style()->objectName())
    {
        setParent(owner);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
        const QWidget *widget = nullptr) const override
    {
        if (element == CE_TabBarTabLabel) {
            if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option)) {
                // Preserve the native tab shape and upper highlight. Breeze
                // draws its extra lower focus line while painting the label.
                QStyleOptionTab label(*tab);
                label.state &= ~State_HasFocus;
                QProxyStyle::drawControl(element, &label, painter, widget);
                return;
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }
};
