// SPDX-License-Identifier: MIT
// 控制中心页面实现。所有写入都委托 SettingsService（公共核心库事务），界面只负责展示与触发。
#include "pages.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <DLabel>
#include <DPushButton>
#include <DSuggestButton>

#include "t9linux/framework.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/rime_patch.h"
#include "t9linux/version.h"

namespace t9 {
namespace {

const char *const kLayoutId = "xiaobai-t9";
const char *const kSchemaId = "xiaobai_simp";

QLabel *makeTitle(const QString &text)
{
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 1.5);
    font.setBold(true);
    label->setFont(font);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QLabel *makeBody(const QString &text)
{
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QLabel *makeMuted(const QString &text)
{
    QLabel *label = makeBody(text);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, palette.color(QPalette::Disabled, QPalette::WindowText));
    label->setPalette(palette);
    return label;
}

// T9 设置页复选框：不依赖平台样式绘制指示框与显式状态文本，保证在 DTK/Fusion 等样式下
// 已勾选/未勾选都有清晰可见的差异；保留 QCheckBox 的键盘焦点、无障碍语义与 text() 原值。
const int kCheckIndicatorSize = 18;
const int kCheckLeftPad = 4;
const int kCheckTextGap = 8;
const int kCheckBadgeGap = 8;
const int kCheckBadgeHeight = 20;
const int kCheckRightPad = 4;

QColor mixedColor(const QColor &color, const QColor &background, qreal backgroundRatio)
{
    const qreal ratio = qBound<qreal>(0.0, backgroundRatio, 1.0);
    return QColor::fromRgbF(color.redF() * (1.0 - ratio) + background.redF() * ratio,
                            color.greenF() * (1.0 - ratio) + background.greenF() * ratio,
                            color.blueF() * (1.0 - ratio) + background.blueF() * ratio,
                            color.alphaF() * (1.0 - ratio) + background.alphaF() * ratio);
}

QColor contrastingColor(const QColor &background)
{
    // Rec. 709 亮度阈值：深底用白字，浅底用深字。
    const qreal luminance = 0.2126 * background.redF() + 0.7152 * background.greenF()
                            + 0.0722 * background.blueF();
    return luminance < 0.55 ? QColor(255, 255, 255) : QColor(24, 24, 24);
}

class T9CheckBox : public QCheckBox
{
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
    static QString stateTextFor(bool checked)
    {
        return checked ? QStringLiteral("已开启") : QStringLiteral("已关闭");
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

QString resultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text = (ok ? QStringLiteral("[成功] ") : QStringLiteral("[失败] ")) + title;
    if (!detail.isEmpty())
        text += QStringLiteral("：") + detail;
    for (const QString &warning : warnings) {
        if (!warning.isEmpty())
            text += QStringLiteral("\n提示：") + warning;
    }
    return text;
}

QString orUnknown(const QString &value)
{
    return value.isEmpty() ? QStringLiteral("未知") : value;
}

} // namespace

// ===========================================================================
// StatusPage
// ===========================================================================

StatusPage::StatusPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : QWidget(parent), paths_(paths), offline_(offline)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    root->addWidget(makeTitle(QStringLiteral("状态概览")));
    root->addWidget(makeMuted(QStringLiteral(
        "查看当前输入法环境与 T9 资源状态。下方按钮会写入用户目录或请求输入法 / Onboard 执行动作，请按需点击。")));

    offlineNote_ = makeMuted(QStringLiteral(
        "离线模式：已跳过运行态探测，写入与启动操作已禁用（仅展示只读检查结果）。"));
    offlineNote_->setVisible(offline_);
    root->addWidget(offlineNote_);

    envHint_ = makeMuted(QString());
    envHint_->setVisible(false);
    root->addWidget(envHint_);

    auto *envGroup = new QGroupBox(QStringLiteral("运行环境"));
    auto *form = new QFormLayout(envGroup);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto addRow = [form](const QString &label, QLabel *&target) {
        target = makeBody(QStringLiteral("—"));
        form->addRow(label, target);
    };
    addRow(QStringLiteral("系统"), systemValue_);
    addRow(QStringLiteral("输入法框架"), frameworkValue_);
    addRow(QStringLiteral("输入法运行状态"), runningValue_);
    addRow(QStringLiteral("用户 Rime 目录"), userDirValue_);
    addRow(QStringLiteral("librime 与插件"), rimeValue_);
    addRow(QStringLiteral("Onboard 屏幕键盘"), onboardValue_);
    addRow(QStringLiteral("T9 屏幕键盘布局"), layoutValue_);
    addRow(QStringLiteral("T9 Rime 方案"), schemeValue_);
    addRow(QStringLiteral("版本"), versionValue_);
    root->addWidget(envGroup);

    auto *actionGroup = new QGroupBox(QStringLiteral("操作"));
    auto *actionLayout = new QVBoxLayout(actionGroup);
    actionLayout->setSpacing(8);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);

    enableBtn_ = new Dtk::Widget::DSuggestButton(QStringLiteral("启用 T9 方案"));
    deployBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("重新部署 Rime"));
    reloadBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("重载 fcitx"));
    startFcitxBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("启动 fcitx"));
    onboardBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("启动屏幕键盘（Onboard）"));
    activateRimeBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("切换到 T9（rime）输入法"));
    onboardDefaultBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("设为默认 Onboard 布局"));
    refreshBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("刷新状态"));

    grid->addWidget(enableBtn_, 0, 0, 1, 2);
    grid->addWidget(deployBtn_, 0, 2);
    grid->addWidget(reloadBtn_, 0, 3);
    grid->addWidget(onboardBtn_, 1, 0, 1, 2);
    grid->addWidget(startFcitxBtn_, 1, 2);
    grid->addWidget(refreshBtn_, 1, 3);
    grid->addWidget(activateRimeBtn_, 2, 0, 1, 2);
    grid->addWidget(onboardDefaultBtn_, 2, 2, 1, 2);
    for (int column = 0; column < 4; ++column)
        grid->setColumnStretch(column, 1);
    actionLayout->addLayout(grid);
    actionLayout->addWidget(makeMuted(QStringLiteral(
        "启用方案会写入用户目录的 default.custom.yaml 并重新部署；重载、启动与切换输入法经 fcitx5-remote 或 fcitx-remote；"
        "Onboard 默认布局经用户级 gsettings 写入。"
        "不会修改共享的 /usr/share/rime-data/default.yaml。")));
    root->addWidget(actionGroup);

    resultLabel_ = makeBody(QString());
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);
    root->addStretch(1);

    connect(enableBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在启用 T9 方案并部署 Rime…"), [this]() {
            return SettingsService(paths_, environment_).enableSchema(true, true);
        });
    });
    connect(deployBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在重新部署 Rime…"), [this]() {
            return SettingsService(paths_, environment_).deployRime();
        });
    });
    connect(reloadBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在重载 fcitx…"), [this]() {
            return SettingsService(paths_, environment_).reloadFcitx();
        });
    });
    connect(startFcitxBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在启动 fcitx…"), [this]() {
            return SettingsService(paths_, environment_).startFcitx();
        });
    });
    connect(onboardBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在启动 Onboard（布局 xiaobai-t9）…"), [this]() {
            return SettingsService(paths_, environment_).startOnboard();
        });
    });
    connect(activateRimeBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在切换到 rime 输入法…"), [this]() {
            return SettingsService(paths_, environment_).activateRime();
        });
    });
    connect(onboardDefaultBtn_, &QPushButton::clicked, this, [this]() {
        runAction(QStringLiteral("正在写入 Onboard 默认布局（用户级 gsettings）…"), [this]() {
            return SettingsService(paths_, environment_).setOnboardDefaultLayout();
        });
    });
    connect(refreshBtn_, &QPushButton::clicked, this, [this]() {
        if (onMessage)
            onMessage(QStringLiteral("正在刷新环境状态…"), true);
        if (onEnvironmentChanged)
            onEnvironmentChanged();
        else
            refresh();
        if (onMessage)
            onMessage(offline_ ? QStringLiteral("[成功] 已按离线模式刷新。")
                               : QStringLiteral("[成功] 环境状态已刷新。"), true);
    });
}

void StatusPage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    refresh();
}

void StatusPage::refresh()
{
    const bool supported = environment_.activeFramework != FcitxFramework::Unknown;
    const bool allowed = !offline_;

    const QStringList issues = environment_.issues();
    if (issues.isEmpty()) {
        envHint_->setVisible(false);
    } else {
        envHint_->setVisible(true);
        envHint_->setText(QStringLiteral("环境提醒：\n- ") + issues.join(QStringLiteral("\n- ")));
    }
    offlineNote_->setVisible(offline_);

    // 系统
    QString system = environment_.osPrettyName;
    if (system.isEmpty())
        system = environment_.osVersionId;
    if (system.isEmpty())
        system = QStringLiteral("未知系统");
    else if (!environment_.osVersionId.isEmpty() && !system.contains(environment_.osVersionId))
        system += QStringLiteral("（%1）").arg(environment_.osVersionId);
    QStringList systemParts;
    if (!environment_.kernelVersion.isEmpty())
        systemParts << QStringLiteral("内核 %1").arg(environment_.kernelVersion);
    if (!environment_.architecture.isEmpty())
        systemParts << environment_.architecture;
    if (!systemParts.isEmpty())
        system += QStringLiteral("\n") + systemParts.join(QStringLiteral(" · "));
    systemValue_->setText(system);

    // 输入法框架
    QString framework;
    if (!supported) {
        framework = QStringLiteral("未检测到 fcitx4 / fcitx5");
    } else {
        framework = fcitxFrameworkDisplayName(environment_.activeFramework);
        const FcitxInfo &info = environment_.activeFramework == FcitxFramework::Fcitx5
            ? environment_.fcitx5 : environment_.fcitx4;
        if (!info.binaryPath.isEmpty())
            framework += QStringLiteral("（%1）").arg(info.binaryPath);
        if (!info.rimeAddonAvailable) {
            framework += environment_.activeFramework == FcitxFramework::Fcitx5
                ? QStringLiteral("\n未检测到 fcitx5-rime 插件")
                : QStringLiteral("\n未检测到 fcitx-rime 插件");
        } else if (!info.addonDetail.isEmpty()) {
            framework += QStringLiteral("\n") + info.addonDetail;
        }
        if (environment_.activeFramework == FcitxFramework::Fcitx4)
            framework += QStringLiteral("\nfcitx4 仅提供代码级兼容，未实机验证");
    }
    frameworkValue_->setText(framework);

    // 运行状态
    if (offline_) {
        runningValue_->setText(QStringLiteral("未探测（离线模式）"));
    } else if (!supported) {
        runningValue_->setText(QStringLiteral("—"));
    } else {
        const FcitxInfo &info = environment_.activeFramework == FcitxFramework::Fcitx5
            ? environment_.fcitx5 : environment_.fcitx4;
        runningValue_->setText(info.running ? QStringLiteral("运行中") : QStringLiteral("未运行（可点击“启动 fcitx”）"));
    }

    // 用户目录
    userDirValue_->setText(supported ? paths_.rimeUserDir(environment_.activeFramework)
                                     : QStringLiteral("—（未识别输入法框架）"));

    // librime
    QStringList rimeParts;
    if (environment_.rime.librimeFound) {
        rimeParts << QStringLiteral("librime %1").arg(orUnknown(environment_.rime.librimeVersion));
        const bool luaAvailable = environment_.rime.rimePlugins.contains(QStringLiteral("lua"));
        rimeParts << (luaAvailable ? QStringLiteral("Lua 插件可用") : QStringLiteral("Lua 插件不可用"));
        if (!environment_.rime.rimePlugins.isEmpty())
            rimeParts << QStringLiteral("插件：%1").arg(environment_.rime.rimePlugins.join(QStringLiteral(", ")));
    } else {
        rimeParts << QStringLiteral("未找到 librime");
    }
    if (!environment_.rime.rimeSharedDataDirs.isEmpty())
        rimeParts << QStringLiteral("共享数据：%1").arg(environment_.rime.rimeSharedDataDirs.join(QStringLiteral(", ")));
    else
        rimeParts << QStringLiteral("未找到 Rime 共享数据目录");
    if (!environment_.rime.rimeDeployerFound)
        rimeParts << QStringLiteral("未找到 rime_deployer");
    rimeValue_->setText(rimeParts.join(QStringLiteral("\n")));

    // Onboard
    OnboardAdapter adapter(paths_);
    const bool layoutAvailable = adapter.isLayoutAvailable(QString::fromLatin1(kLayoutId));
    if (environment_.onboard.installed) {
        onboardValue_->setText(environment_.onboard.binaryPath.isEmpty()
                                   ? QStringLiteral("已安装")
                                   : environment_.onboard.binaryPath);
    } else {
        onboardValue_->setText(QStringLiteral("未安装（需要 onboard 软件包）"));
    }
    if (layoutAvailable) {
        layoutValue_->setText(QStringLiteral("已安装：%1（Onboard 用户目录）").arg(QString::fromLatin1(kLayoutId)));
    } else {
        layoutValue_->setText(QStringLiteral("未安装：%1（请通过一键部署工具安装）").arg(QString::fromLatin1(kLayoutId)));
    }

    // Rime 方案状态
    if (!supported) {
        schemeValue_->setText(QStringLiteral("—（未识别输入法框架）"));
    } else {
        SettingsStore store(paths_, environment_.activeFramework);
        const QString path = store.defaultCustomPath();
        QFile file(path);
        if (!file.exists()) {
            schemeValue_->setText(QStringLiteral("未启用（用户目录尚无 default.custom.yaml）"));
        } else if (!file.open(QIODevice::ReadOnly)) {
            schemeValue_->setText(QStringLiteral("无法读取 %1：%2").arg(path, file.errorString()));
        } else {
            const QByteArray content = file.readAll();
            const bool enabled = RimeCustomPatch::containsSchema(content, QString::fromLatin1(kSchemaId));
            schemeValue_->setText(enabled
                                      ? QStringLiteral("已启用（%1）").arg(path)
                                      : QStringLiteral("未启用（点击“启用 T9 方案”）"));
        }
    }

    // 版本
    const QString qtVersion = environment_.qtRuntimeVersion.isEmpty()
        ? QString::number(environment_.qtMajor) : environment_.qtRuntimeVersion;
    const QString dtkVersion = environment_.dtkVersion.isEmpty()
        ? QString::number(environment_.dtkMajor) : environment_.dtkVersion;
    versionValue_->setText(QStringLiteral("小白 T9 %1 · Qt %2 · DTK %3")
                               .arg(QString::fromLatin1(T9_LINUX_VERSION), qtVersion, dtkVersion));

    // 按钮可用性
    const bool fcitxActions = allowed && supported;
    enableBtn_->setEnabled(fcitxActions);
    deployBtn_->setEnabled(fcitxActions);
    reloadBtn_->setEnabled(fcitxActions);
    startFcitxBtn_->setEnabled(fcitxActions);
    onboardBtn_->setEnabled(allowed && environment_.onboard.installed && layoutAvailable);
    activateRimeBtn_->setEnabled(fcitxActions);
    onboardDefaultBtn_->setEnabled(allowed && environment_.onboard.installed && layoutAvailable);
    refreshBtn_->setEnabled(true);

    if (!allowed) {
        enableBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
        deployBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
        reloadBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
        startFcitxBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
        onboardBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
        activateRimeBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
        onboardDefaultBtn_->setToolTip(QStringLiteral("离线模式下禁用写入与外部命令"));
    } else {
        enableBtn_->setToolTip(QString());
        deployBtn_->setToolTip(QString());
        reloadBtn_->setToolTip(QString());
        startFcitxBtn_->setToolTip(QString());
        activateRimeBtn_->setToolTip(QString());
        if (!environment_.onboard.installed)
            onboardDefaultBtn_->setToolTip(QStringLiteral("未检测到 onboard 可执行文件"));
        else if (!layoutAvailable)
            onboardDefaultBtn_->setToolTip(QStringLiteral("尚未安装 %1 用户布局，请先通过一键部署工具安装").arg(QString::fromLatin1(kLayoutId)));
        else
            onboardDefaultBtn_->setToolTip(QString());
        if (!environment_.onboard.installed)
            onboardBtn_->setToolTip(QStringLiteral("未检测到 onboard 可执行文件"));
        else if (!layoutAvailable)
            onboardBtn_->setToolTip(QStringLiteral("尚未安装 %1 用户布局，请先通过一键部署工具安装").arg(QString::fromLatin1(kLayoutId)));
        else
            onboardBtn_->setToolTip(QString());
    }
}

void StatusPage::runAction(const QString &pending, const std::function<OperationResult()> &operation)
{
    if (offline_)
        return;
    if (onMessage)
        onMessage(pending, true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const OperationResult result = operation();
    QApplication::restoreOverrideCursor();
    showResult(result);
    if (onEnvironmentChanged)
        onEnvironmentChanged();
    else
        refresh();
}

void StatusPage::showResult(const OperationResult &result)
{
    const QString text = resultText(result.title, result.ok, result.detail, result.warnings);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, result.ok);
}

// ===========================================================================
// T9SettingsPage
// ===========================================================================

T9SettingsPage::T9SettingsPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : QWidget(parent), paths_(paths), offline_(offline)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    root->addWidget(makeTitle(QStringLiteral("T9 设置")));
    root->addWidget(makeMuted(QStringLiteral(
        "首版只管理下列 6 项 T9 设置。所有改动仅写入用户 Rime 目录的 custom patch 与 bmzs.txt，可回滚，"
        "不修改 /usr/share/rime-data/default.yaml。")));

    pathLabel_ = makeMuted(QString());
    root->addWidget(pathLabel_);

    offlineNote_ = makeMuted(QStringLiteral("离线模式：应用设置与恢复默认已禁用。"));
    offlineNote_->setVisible(offline_);
    root->addWidget(offlineNote_);

    // 输入与候选
    inputGroup_ = new QGroupBox(QStringLiteral("输入与候选"));
    auto *form = new QFormLayout(inputGroup_);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);

    learningBox_ = new T9CheckBox(QStringLiteral("选词与改词记忆"));
    combineBox_ = new T9CheckBox(QStringLiteral("短语组合"));
    spellingHintsBox_ = new T9CheckBox(QStringLiteral("编码提示"));
    completionBox_ = new T9CheckBox(QStringLiteral("超四字联想"));
    pageSizeSpin_ = new QSpinBox;
    pageSizeSpin_->setRange(1, 9);
    pageSizeSpin_->setSuffix(QStringLiteral(" 个 / 页"));
    digitCodeBox_ = new T9CheckBox(QStringLiteral("数字编码提示"));

    form->addRow(learningBox_, makeMuted(QStringLiteral(
        "xiaobai/learning：记住用户的选词与改词（由 xiaobai_learning.lua 读取）。")));
    form->addRow(combineBox_, makeMuted(QStringLiteral(
        "xiaobai/combine：允许短语组合输入（由 xiaobai_learning.lua 读取）。")));
    form->addRow(spellingHintsBox_, makeMuted(QStringLiteral(
        "translator/spelling_hints：候选显示编码提示（写入 99 开启，0 关闭）。")));
    form->addRow(completionBox_, makeMuted(QStringLiteral(
        "custom_phrase/enable_completion：启用超四字联想 / 短语表补全。")));
    form->addRow(pageSizeSpin_, makeMuted(QStringLiteral(
        "menu/page_size：每页候选个数（1–9），T9 默认 9。")));
    form->addRow(digitCodeBox_, makeMuted(QStringLiteral(
        "bmzs.txt：1 显示数字编码，0 显示拼音；t9_code_comment.lua 每次调用直接读取该文件，无需重新部署。")));
    root->addWidget(inputGroup_);

    // 应用行为
    behaviorGroup_ = new QGroupBox(QStringLiteral("应用行为"));
    auto *behaviorLayout = new QVBoxLayout(behaviorGroup_);
    behaviorLayout->setSpacing(6);
    deployBox_ = new T9CheckBox(QStringLiteral("应用后重新部署 Rime（rime_deployer --build）"));
    reloadBox_ = new T9CheckBox(QStringLiteral("应用后重载 fcitx（仅在 fcitx 正在运行时）"));
    deployBox_->setChecked(true);
    reloadBox_->setChecked(true);
    behaviorLayout->addWidget(deployBox_);
    behaviorLayout->addWidget(reloadBox_);
    behaviorLayout->addWidget(makeMuted(QStringLiteral(
        "部署 / 重载失败会如实报告，但不会自动回滚已写入的设置文件；可修正问题后重试，或点击“恢复默认”。")));
    root->addWidget(behaviorGroup_);

    // 操作按钮
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    applyBtn_ = new Dtk::Widget::DSuggestButton(QStringLiteral("应用设置"));
    resetBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("恢复默认"));
    reloadBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("重新读取"));
    buttons->addWidget(applyBtn_);
    buttons->addWidget(resetBtn_);
    buttons->addWidget(reloadBtn_);
    buttons->addStretch(1);
    root->addLayout(buttons);

    resultLabel_ = makeBody(QString());
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    hintLabel_ = makeMuted(QString());
    root->addWidget(hintLabel_);

    root->addWidget(makeMuted(QStringLiteral(
        "不在本页：模糊音、7 键布局、多一码、Weasel 皮肤（t9skin）、候选界面（ceui）、语音识别（t9s2t）等首版不提供。"
        "如用户手动编辑了方案文件，本页只替换上述受管键，其余内容保持原样。")));
    root->addStretch(1);

    connect(applyBtn_, &QPushButton::clicked, this, [this]() { applySettings(); });
    connect(resetBtn_, &QPushButton::clicked, this, [this]() { resetDefaults(); });
    connect(reloadBtn_, &QPushButton::clicked, this, [this]() { reload(); });
}

void T9SettingsPage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    loadFromDisk();
}

T9Settings T9SettingsPage::settingsFromWidgets() const
{
    T9Settings settings;
    settings.learning = learningBox_->isChecked();
    settings.combine = combineBox_->isChecked();
    settings.spellingHints = spellingHintsBox_->isChecked();
    settings.completion = completionBox_->isChecked();
    settings.digitCode = digitCodeBox_->isChecked();
    settings.pageSize = pageSizeSpin_->value();
    return settings;
}

void T9SettingsPage::setWidgets(const T9Settings &settings)
{
    learningBox_->setChecked(settings.learning);
    combineBox_->setChecked(settings.combine);
    spellingHintsBox_->setChecked(settings.spellingHints);
    completionBox_->setChecked(settings.completion);
    digitCodeBox_->setChecked(settings.digitCode);
    pageSizeSpin_->setValue(settings.pageSize);
}

void T9SettingsPage::setFormEnabled(bool enabled)
{
    const bool allowEdit = enabled && !offline_;
    inputGroup_->setEnabled(allowEdit);
    behaviorGroup_->setEnabled(allowEdit);
    applyBtn_->setEnabled(allowEdit);
    resetBtn_->setEnabled(allowEdit);
    reloadBtn_->setEnabled(true);
}

void T9SettingsPage::loadFromDisk()
{
    offlineNote_->setVisible(offline_);

    if (environment_.activeFramework == FcitxFramework::Unknown) {
        setWidgets(T9Settings::defaults());
        setFormEnabled(false);
        pathLabel_->setText(QStringLiteral("未识别到受支持的输入法框架（fcitx4 / fcitx5），无法定位用户 Rime 目录。"));
        hintLabel_->setText(QStringLiteral(
            "请安装并启用 fcitx5-rime（或 fcitx-rime），或使用一键部署工具完成部署，然后点击“重新读取”。"));
        return;
    }

    SettingsStore store(paths_, environment_.activeFramework);
    const SettingsLoadResult loaded = store.load();

    pathLabel_->setText(QStringLiteral("用户方案目录：%1\n受管文件：xiaobai_simp.custom.yaml、default.custom.yaml、bmzs.txt")
                            .arg(store.rimeUserDir()));

    QStringList hints;
    for (const QString &warning : loaded.warnings)
        hints << QStringLiteral("读取提示：") + warning;
    if (!loaded.ok)
        hints << QStringLiteral("读取失败：") + loaded.error;
    if (offline_)
        hints << QStringLiteral("离线模式：应用设置与恢复默认已禁用。");
    hintLabel_->setText(hints.join(QStringLiteral("\n")));

    setWidgets(loaded.ok ? loaded.settings : T9Settings::defaults());
    setFormEnabled(loaded.ok);
    if (!loaded.ok)
        showResult(QStringLiteral("[失败] 读取设置失败：") + loaded.error, false);
}

void T9SettingsPage::applySettings()
{
    if (offline_)
        return;

    const T9Settings input = settingsFromWidgets();
    T9Settings normalized;
    QString normalizeError;
    if (!SettingsStore::normalize(input, &normalized, &normalizeError)) {
        showResult(QStringLiteral("[失败] 设置无效：") + normalizeError, false);
        return;
    }

    if (onMessage)
        onMessage(QStringLiteral("正在写入 T9 设置…"), true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    SettingsService service(paths_, environment_);
    const t9::ApplySettingsResult result = service.applySettings(
        normalized, deployBox_->isChecked(), reloadBox_->isChecked());
    QApplication::restoreOverrideCursor();

    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void T9SettingsPage::resetDefaults()
{
    if (offline_)
        return;

    if (onMessage)
        onMessage(QStringLiteral("正在恢复 T9 默认设置…"), true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    SettingsService service(paths_, environment_);
    const t9::ApplySettingsResult result = service.resetDefaults(
        deployBox_->isChecked(), reloadBox_->isChecked());
    QApplication::restoreOverrideCursor();

    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void T9SettingsPage::reload()
{
    if (onMessage)
        onMessage(QStringLiteral("正在重新读取设置…"), true);
    if (onEnvironmentChanged && !offline_)
        onEnvironmentChanged();
    else
        loadFromDisk();
    showResult(QStringLiteral("[成功] 已从磁盘重新读取设置。"), true);
}

void T9SettingsPage::showResult(const QString &text, bool ok)
{
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, ok);
}

// ===========================================================================
// DiagnosePage
// ===========================================================================

DiagnosePage::DiagnosePage(const XdgPaths &paths, bool offline, QWidget *parent)
    : QWidget(parent), paths_(paths), offline_(offline)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    root->addWidget(makeTitle(QStringLiteral("诊断与修复")));
    root->addWidget(makeMuted(QStringLiteral(
        "诊断只做只读检查。修复动作只会在点击“执行所选修复”后执行，结果显示在下方；所有写入仅发生在用户目录。")));

    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(10);
    summaryLabel_ = makeBody(QStringLiteral("尚未检查"));
    recheckBtn_ = new Dtk::Widget::DPushButton(QStringLiteral("重新检查"));
    repairBtn_ = new Dtk::Widget::DSuggestButton(QStringLiteral("执行所选修复"));
    repairBtn_->setEnabled(false);
    topRow->addWidget(summaryLabel_, 1);
    topRow->addWidget(recheckBtn_);
    topRow->addWidget(repairBtn_);
    root->addLayout(topRow);

    tree_ = new QTreeWidget;
    tree_->setColumnCount(4);
    tree_->setHeaderLabels(QStringList{
        QStringLiteral("级别"), QStringLiteral("检查项"), QStringLiteral("详情"), QStringLiteral("修复")});
    tree_->setRootIsDecorated(true);
    tree_->setAlternatingRowColors(true);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setUniformRowHeights(true);
    tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    tree_->header()->setStretchLastSection(false);
    root->addWidget(tree_, 1);

    detailLabel_ = makeBody(QStringLiteral("选择一项查看完整说明。"));
    detailLabel_->setMinimumHeight(64);
    root->addWidget(detailLabel_);

    resultLabel_ = makeBody(QString());
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    connect(recheckBtn_, &QPushButton::clicked, this, [this]() {
        if (onMessage)
            onMessage(QStringLiteral("正在重新检查…"), true);
        if (onEnvironmentChanged)
            onEnvironmentChanged();
        else
            refresh();
    });
    connect(repairBtn_, &QPushButton::clicked, this, [this]() { runSelectedRepair(); });
    connect(tree_, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                updateDetail(current);
                updateRepairButton();
            });
}

void DiagnosePage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    refresh();
}

void DiagnosePage::refresh()
{
    report_ = Diagnostics(paths_, environment_).collect(!offline_);

    tree_->blockSignals(true);
    tree_->clear();
    QHash<QString, QTreeWidgetItem *> groups;
    for (const DiagnosticItem &item : report_.items) {
        QTreeWidgetItem *group = groups.value(item.group);
        if (!group) {
            group = new QTreeWidgetItem(tree_, QStringList{item.group});
            group->setFirstColumnSpanned(true);
            QFont font = group->font(0);
            font.setBold(true);
            group->setFont(0, font);
            groups.insert(item.group, group);
        }
        auto *child = new QTreeWidgetItem(group);
        child->setText(0, Diagnostics::levelName(item.level));
        child->setText(1, item.title);
        child->setText(2, item.detail.section(QLatin1Char('\n'), 0, 0));
        child->setText(3, item.repairAction.isEmpty()
                              ? QStringLiteral("—")
                              : Diagnostics::repairActionLabel(item.repairAction));
        child->setToolTip(2, item.detail);
        child->setData(0, Qt::UserRole, item.repairAction);
        child->setData(0, Qt::UserRole + 1, item.detail);
        group->addChild(child);
    }
    tree_->expandAll();

    QTreeWidgetItem *first = nullptr;
    if (tree_->topLevelItemCount() > 0) {
        QTreeWidgetItem *group = tree_->topLevelItem(0);
        first = group->childCount() > 0 ? group->child(0) : group;
        tree_->setCurrentItem(first);
    }
    tree_->blockSignals(false);

    summaryLabel_->setText(QStringLiteral("共 %1 项检查：错误 %2 · 警告 %3 · 提示 %4 · 正常 %5")
                               .arg(report_.items.size())
                               .arg(report_.count(DiagnosticLevel::Error))
                               .arg(report_.count(DiagnosticLevel::Warning))
                               .arg(report_.count(DiagnosticLevel::Info))
                               .arg(report_.count(DiagnosticLevel::Ok)));
    updateDetail(first);
    updateRepairButton();
}

void DiagnosePage::updateDetail(QTreeWidgetItem *item)
{
    if (!item) {
        detailLabel_->setText(QStringLiteral("选择一项查看完整说明。"));
        return;
    }
    if (item->text(1).isEmpty()) {
        detailLabel_->setText(QStringLiteral("分组：%1").arg(item->text(0)));
        return;
    }
    QString text = QStringLiteral("[%1] %2\n%3")
                       .arg(item->text(0), item->text(1), item->data(0, Qt::UserRole + 1).toString());
    const QString action = item->data(0, Qt::UserRole).toString();
    if (!action.isEmpty())
        text += QStringLiteral("\n可用修复：%1").arg(Diagnostics::repairActionLabel(action));
    detailLabel_->setText(text);
}

void DiagnosePage::updateRepairButton()
{
    QTreeWidgetItem *item = tree_->currentItem();
    const QString action = item ? item->data(0, Qt::UserRole).toString() : QString();
    const bool hasAction = !action.isEmpty();
    repairBtn_->setEnabled(!offline_ && hasAction);
    if (offline_)
        repairBtn_->setToolTip(QStringLiteral("离线模式（--offline / --screenshot）下禁用写入与外部命令"));
    else if (!hasAction)
        repairBtn_->setToolTip(QStringLiteral("当前项没有可直接执行的修复动作"));
    else
        repairBtn_->setToolTip(QString());
}

void DiagnosePage::runSelectedRepair()
{
    if (offline_)
        return;
    QTreeWidgetItem *item = tree_->currentItem();
    const QString action = item ? item->data(0, Qt::UserRole).toString() : QString();
    if (action.isEmpty())
        return;

    const QString label = Diagnostics::repairActionLabel(action);
    if (onMessage)
        onMessage(QStringLiteral("正在执行修复：%1…").arg(label), true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    SettingsService service(paths_, environment_);
    const OperationResult result = service.repair(action);
    QApplication::restoreOverrideCursor();

    const QString text = resultText(result.title, result.ok, result.detail, result.warnings);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, result.ok);
    if (onEnvironmentChanged)
        onEnvironmentChanged();
    else
        refresh();
}

// ===========================================================================
// 关于页
// ===========================================================================

QWidget *createAboutPage(const XdgPaths &paths, const Environment &environment, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *root = new QVBoxLayout(page);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    root->addWidget(makeTitle(QStringLiteral("关于小白 T9")));
    auto *version = new Dtk::Widget::DLabel(QStringLiteral("小白 T9 控制中心 %1 · %2")
                                                .arg(QString::fromLatin1(T9_LINUX_VERSION), buildSummary()));
    version->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(version);
    root->addWidget(makeBody(QStringLiteral(
        "小白 T9 是一套面向 T9 九宫格数字键盘的 Rime 方案。本控制中心是 Linux 首版的配套工具，"
        "用于查看输入法环境、配置方案开关、诊断部署问题，并启动 Onboard 屏幕键盘。")));

    auto *scopeGroup = new QGroupBox(QStringLiteral("首版范围（诚实边界）"));
    auto *scopeLayout = new QVBoxLayout(scopeGroup);
    scopeLayout->addWidget(makeBody(QStringLiteral(
        "已实现：方案 / 环境状态、6 项 T9 设置（写入用户 Rime 目录的 custom patch 与 bmzs.txt）、"
        "诊断与所选修复、Rime 部署、fcitx 重载、切换 rime 输入法、启动 Onboard 与设为默认 Onboard 布局。\n"
        "仅代码级兼容、未实机验证：fcitx4、Qt5 / DTK5、glibc 2.28。\n"
        "不在首版范围：Weasel 本体、t9skin 皮肤、ceui 候选界面、t9s2t 语音识别、硬件级按键重映射、"
        "t9configui 的模糊音 / 7 键 / 多一码等未审计开关。\n"
        "约束：不修改 /usr/share/rime-data/default.yaml；不拦截 / 合成系统按键；所有设置只写用户 XDG 目录；"
        "Onboard 仅由用户主动启动与点击。")));
    root->addWidget(scopeGroup);

    auto *mappingGroup = new QGroupBox(QStringLiteral("工具重构对照（详见 docs/tool-mapping.md）"));
    auto *mappingForm = new QFormLayout(mappingGroup);
    mappingForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    mappingForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    mappingForm->addRow(QStringLiteral("t9keyboard"), makeBody(QStringLiteral(
        "Onboard 用户布局 xiaobai-t9（在“状态概览”启动；仅由用户主动点击）")));
    mappingForm->addRow(QStringLiteral("numkeyboard"), makeBody(QStringLiteral(
        "Rime key_binder（KP_* 键）+ Onboard 布局；不做硬件改键或按键注入")));
    mappingForm->addRow(QStringLiteral("t9configui"), makeBody(QStringLiteral(
        "本控制中心（首版 6 项设置；其余开关保持方案默认）")));
    mappingForm->addRow(QStringLiteral("helpme"), makeBody(QStringLiteral(
        "“诊断与修复”页 + 输入 64486 验证提示（T9 打字验证）")));
    mappingForm->addRow(QStringLiteral("t9s2t / ceui / t9skin"), makeBody(QStringLiteral(
        "首版不包含：语音识别、候选界面、Weasel 皮肤不伪造替代")));
    root->addWidget(mappingGroup);

    auto *pathGroup = new QGroupBox(QStringLiteral("路径与验证"));
    auto *pathLayout = new QVBoxLayout(pathGroup);
    const FcitxFramework framework = environment.activeFramework != FcitxFramework::Unknown
        ? environment.activeFramework : FcitxFramework::Fcitx5;
    const bool frameworkKnown = environment.activeFramework != FcitxFramework::Unknown;
    const QString rimeDir = paths.rimeUserDir(framework)
        + (frameworkKnown ? QString() : QStringLiteral("（按 fcitx5 默认；当前未识别框架）"));
    OnboardAdapter adapter(paths);
    pathLayout->addWidget(makeBody(QStringLiteral("用户 Rime 目录：%1\nOnboard 用户布局目录：%2")
                                       .arg(rimeDir, adapter.userLayoutsDir())));
    pathLayout->addWidget(makeMuted(QStringLiteral(
        "验证提示：启用方案并部署后，在任意输入框切到 rime 输入法，输入 64486（nibaba）应出现“小白”等 T9 候选。")));
    root->addWidget(pathGroup);

    root->addStretch(1);
    return page;
}

} // namespace t9
