// SPDX-License-Identifier: MIT
// T9 设置页复选框：自绘勾选指示框与“已开启/已关闭”状态徽标，不依赖平台样式的默认指示器，
// 保证在 DTK/Fusion 等样式下开关状态清晰可辨；保留 QCheckBox 的文本、键盘焦点与无障碍语义。
#pragma once

#include <QCheckBox>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QString>
#include <QWidget>

namespace t9 {

class T9CheckBox : public QCheckBox
{
    Q_DECLARE_TR_FUNCTIONS(T9CheckBox)

public:
    explicit T9CheckBox(const QString &text, QWidget *parent = nullptr)
        : QCheckBox(text, parent)
    {
        setAccessibleName(text);
        updateStateIndicator();
        connect(this, &QCheckBox::toggled, this, [this]() { updateStateIndicator(); });
    }

    QSize sizeHint() const override { return QSize(contentWidth(false), contentHeight()); }
    QSize minimumSizeHint() const override { return QSize(contentWidth(true), contentHeight()); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const bool enabled = isEnabled();
        const bool checked = isChecked();
        const QPalette pal = palette();
        const QColor window = pal.color(QPalette::Window);
        const QColor textColor = enabled ? pal.color(QPalette::WindowText)
                                         : pal.color(QPalette::Disabled, QPalette::WindowText);
        const QColor highlight = pal.color(QPalette::Highlight);
        const QColor disabledText = pal.color(QPalette::Disabled, QPalette::WindowText);
        const int widgetHeight = height();

        const QRectF indicator(kCheckLeftPad, (widgetHeight - kCheckIndicatorSize) / 2.0,
                               kCheckIndicatorSize, kCheckIndicatorSize);

        // 焦点框：键盘 Tab 聚焦时始终可见，不依赖样式默认指示器。
        if (hasFocus()) {
            QColor focusColor = highlight;
            focusColor.setAlpha(120);
            painter.setPen(QPen(focusColor, 2.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(indicator.adjusted(-2.5, -2.5, 2.5, 2.5), 6.0, 6.0);
        }

        // 指示框：未勾选为空心方框；已勾选为填充实心框并绘制对勾。禁用态保留可辨别对比度。
        QColor fillColor;
        QColor borderColor;
        if (checked) {
            fillColor = enabled ? highlight : mixedColor(highlight, window, 0.45);
            borderColor = fillColor.darker(110);
        } else {
            const QColor uncheckedFill = pal.color(QPalette::Base);
            fillColor = enabled ? uncheckedFill : mixedColor(uncheckedFill, window, 0.5);
            borderColor = enabled ? pal.color(QPalette::WindowText) : disabledText;
        }
        painter.setPen(QPen(borderColor, 1.5));
        painter.setBrush(fillColor);
        painter.drawRoundedRect(indicator.adjusted(0.75, 0.75, -0.75, -0.75), 4.0, 4.0);

        if (checked) {
            QPainterPath mark;
            mark.moveTo(indicator.left() + 4.0, indicator.top() + 9.2);
            mark.lineTo(indicator.left() + 7.6, indicator.top() + 12.8);
            mark.lineTo(indicator.left() + 13.8, indicator.top() + 5.8);
            painter.setPen(QPen(contrastingColor(fillColor), 2.2, Qt::SolidLine, Qt::RoundCap,
                                Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(mark);
        }

        // 文案保持 text() 原值；空间不足时只在绘制层省略，不改变控件文本与无障碍名称。
        const QFontMetrics textMetrics(font());
        const int textX = kCheckLeftPad + kCheckIndicatorSize + kCheckTextGap;
        const int badgeWidth = badgeWidthFor();
        const int maxTextWidth = qMax(0, width() - textX - kCheckBadgeGap - badgeWidth - kCheckRightPad);
        const QString shownText = textMetrics.elidedText(text(), Qt::ElideRight, maxTextWidth);
        const int textWidth = qMin(textMetrics.horizontalAdvance(shownText), maxTextWidth);
        painter.setFont(font());
        painter.setPen(textColor);
        painter.drawText(QRectF(textX, 0, maxTextWidth, widgetHeight),
                         Qt::AlignVCenter | Qt::AlignLeft, shownText);

        // 可见状态文本：已开启（强调色实心）/ 已关闭（中性描边），与勾选指示框双重表达。
        const int maxBadgeX = qMax(0, width() - kCheckRightPad - badgeWidth);
        const int badgeX = qBound(0, textX + textWidth + kCheckBadgeGap, maxBadgeX);
        const QRectF badgeRect(badgeX, (widgetHeight - kCheckBadgeHeight) / 2.0, badgeWidth,
                               kCheckBadgeHeight);
        drawStateBadge(&painter, badgeRect, checked, enabled, pal);
    }

private:
    static constexpr int kCheckIndicatorSize = 18;
    static constexpr int kCheckLeftPad = 4;
    static constexpr int kCheckTextGap = 8;
    static constexpr int kCheckBadgeGap = 8;
    static constexpr int kCheckBadgeHeight = 20;
    static constexpr int kCheckRightPad = 4;

    static QColor mixedColor(const QColor &color, const QColor &background, qreal backgroundRatio)
    {
        const qreal ratio = qBound<qreal>(0.0, backgroundRatio, 1.0);
        return QColor::fromRgbF(color.redF() * (1.0 - ratio) + background.redF() * ratio,
                                color.greenF() * (1.0 - ratio) + background.greenF() * ratio,
                                color.blueF() * (1.0 - ratio) + background.blueF() * ratio,
                                color.alphaF() * (1.0 - ratio) + background.alphaF() * ratio);
    }

    static QColor contrastingColor(const QColor &background)
    {
        // Rec. 709 亮度阈值：深底用白字，浅底用深字。
        const qreal luminance = 0.2126 * background.redF() + 0.7152 * background.greenF()
                                + 0.0722 * background.blueF();
        return luminance < 0.55 ? QColor(255, 255, 255) : QColor(24, 24, 24);
    }

    static QString stateTextFor(bool checked)
    {
        return checked ? tr("已开启") : tr("已关闭");
    }

    void updateStateIndicator()
    {
        const QString stateText = stateTextFor(isChecked());
        setAccessibleDescription(stateText);
        setProperty("t9StateText", stateText);
        setProperty("t9Checked", isChecked());
        update();
    }

    QFont badgeFont() const
    {
        QFont result = font();
        if (result.pointSize() > 0)
            result.setPointSize(qMax(8, result.pointSize() - 1));
        else if (result.pixelSize() > 0)
            result.setPixelSize(qMax(11, result.pixelSize() - 1));
        return result;
    }

    int badgeWidthFor() const
    {
        return QFontMetrics(badgeFont()).horizontalAdvance(stateTextFor(isChecked())) + 14;
    }

    int contentWidth(bool minimum) const
    {
        const int textWidth = minimum ? 60 : QFontMetrics(font()).horizontalAdvance(text());
        return kCheckLeftPad + kCheckIndicatorSize + kCheckTextGap + textWidth
               + kCheckBadgeGap + badgeWidthFor() + kCheckRightPad;
    }

    int contentHeight() const
    {
        return qMax(qMax(QFontMetrics(font()).height(), kCheckIndicatorSize), kCheckBadgeHeight) + 4;
    }

    void drawStateBadge(QPainter *painter, const QRectF &rect, bool checked, bool enabled,
                        const QPalette &pal) const
    {
        const QColor window = pal.color(QPalette::Window);
        const QColor highlight = pal.color(QPalette::Highlight);
        QColor badgeFill;
        QColor badgeBorder;
        QColor badgeText;
        if (checked) {
            badgeFill = enabled ? highlight : mixedColor(highlight, window, 0.45);
            badgeBorder = badgeFill.darker(110);
            badgeText = contrastingColor(badgeFill);
            if (!enabled)
                badgeText.setAlpha(225);
        } else {
            const QColor neutral = enabled ? pal.color(QPalette::Mid)
                                           : pal.color(QPalette::Disabled, QPalette::WindowText);
            badgeFill = mixedColor(neutral, window, 0.86);
            badgeBorder = mixedColor(neutral, window, 0.45);
            badgeText = enabled ? pal.color(QPalette::WindowText)
                                : pal.color(QPalette::Disabled, QPalette::WindowText);
        }
        painter->setPen(QPen(badgeBorder, 1.0));
        painter->setBrush(badgeFill);
        painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), rect.height() / 2.0,
                                 rect.height() / 2.0);
        painter->setFont(badgeFont());
        painter->setPen(badgeText);
        painter->drawText(rect, Qt::AlignCenter, stateTextFor(checked));
    }
};

} // namespace t9
