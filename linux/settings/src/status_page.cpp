// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“状态概览”页实现：只读展示环境与状态；所有操作委托 SettingsService。
#include "status_page.h"

#include <QApplication>
#include <QAbstractButton>
#include <QCoreApplication>
#include <QFile>
#include <QFont>
#include <QGridLayout>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#include <DFontSizeManager>
#include <DFrame>
#include <DLabel>
#include <DPalette>
#include <DPushButton>
#include <DSuggestButton>

#include "t9linux/environment.h"
#include "t9linux/framework.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/rime_patch.h"
#include "t9linux/version.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

const char *const kLayoutId = "xiaobai-t9";
const char *const kSchemaId = "xiaobai_simp";

QString statusResultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text;
    if (ok) {
        text = detail.isEmpty()
            ? QCoreApplication::translate("StatusPage", "[成功] %1").arg(title)
            : QCoreApplication::translate("StatusPage", "[成功] %1：%2").arg(title, detail);
    } else {
        text = detail.isEmpty()
            ? QCoreApplication::translate("StatusPage", "[失败] %1").arg(title)
            : QCoreApplication::translate("StatusPage", "[失败] %1：%2").arg(title, detail);
    }
    for (const QString &warning : warnings) {
        if (!warning.isEmpty())
            text += QCoreApplication::translate("StatusPage", "\n提示：%1").arg(warning);
    }
    return text;
}

Dtk::Widget::DLabel *statusMakeHeading(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T4, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *statusMakePanelTitle(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T6, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *statusMakeDescription(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTips);
    label->setWordWrap(true);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *statusMakeFieldLabel(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTips);
    label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    label->setWordWrap(true);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *statusMakeValue(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DFrame *statusMakePanel(QWidget *parent)
{
    auto *panel = new Dtk::Widget::DFrame(parent);
    panel->setFrameRounded(true);
    panel->setBackgroundRole(DPalette::ItemBackground);
    return panel;
}

} // namespace

// 页面级 single-flight 忙状态：禁用已登记按钮、设置等待游标，
// 只派发 ExcludeUserInputEvents 以完成重绘，不派发用户输入/定时器/D-Bus 事件。
bool SettingsPage::enterBusy(const QString &pending)
{
    if (busy_)
        return false;
    busy_ = true;
    buttonStates_.clear();
    for (QAbstractButton *button : busyButtons_) {
        if (!button)
            continue;
        buttonStates_.append(qMakePair(button, button->isEnabled()));
        button->setEnabled(false);
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (onMessage && !pending.isEmpty())
        onMessage(pending, true);
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 0);
    return true;
}

// 恢复忙状态前的按钮可用性、游标与忙标志；由 RAII 守卫在任意退出路径调用。
void SettingsPage::leaveBusy()
{
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 0);
    QApplication::restoreOverrideCursor();
    for (const auto &entry : buttonStates_) {
        if (entry.first)
            entry.first->setEnabled(entry.second);
    }
    buttonStates_.clear();
    busy_ = false;
}

StatusPage::StatusPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    setObjectName(QStringLiteral("statusPage"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    root->addWidget(statusMakeHeading(tr("状态概览"), this));
    root->addWidget(statusMakeDescription(
        tr("查看输入法环境与 T9 资源状态；下方操作会写入用户目录或请求输入法 / Onboard 执行动作。"), this));

    offlineNote_ = new Dtk::Widget::DLabel(
        tr("离线模式：仅展示只读检查结果，写入与外部命令已禁用。"), this);
    offlineNote_->setObjectName(QStringLiteral("statusOfflineNote"));
    offlineNote_->setWordWrap(true);
    offlineNote_->setForegroundRole(DPalette::TextWarning);
    DFontSizeManager::instance()->bind(offlineNote_, DFontSizeManager::T8);
    offlineNote_->setVisible(offline_);
    root->addWidget(offlineNote_);

    envHint_ = statusMakeDescription(QString(), this);
    envHint_->setObjectName(QStringLiteral("statusEnvHint"));
    envHint_->setForegroundRole(DPalette::TextWarning);
    envHint_->setVisible(false);
    root->addWidget(envHint_);

    // ----- 运行环境 -----
    auto *envPanel = statusMakePanel(this);
    envPanel->setObjectName(QStringLiteral("statusEnvPanel"));
    auto *envLayout = new QVBoxLayout(envPanel);
    envLayout->setContentsMargins(16, 14, 16, 14);
    envLayout->setSpacing(10);
    envLayout->addWidget(statusMakePanelTitle(tr("运行环境"), envPanel));

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(8);
    grid->setColumnMinimumWidth(0, 128);
    grid->setColumnStretch(0, 0);
    grid->setColumnStretch(1, 1);

    auto addRow = [envPanel, grid](const QString &label, const QString &objectName) {
        const int row = grid->rowCount();
        auto *field = statusMakeFieldLabel(label, envPanel);
        auto *value = statusMakeValue(QStringLiteral("—"), envPanel);
        value->setObjectName(objectName);
        grid->addWidget(field, row, 0);
        grid->addWidget(value, row, 1);
        return value;
    };

    systemValue_ = addRow(tr("系统"), QStringLiteral("statusSystem"));
    frameworkValue_ = addRow(tr("输入法框架"), QStringLiteral("statusFramework"));
    runningValue_ = addRow(tr("输入法运行状态"), QStringLiteral("statusRunning"));
    userDirValue_ = addRow(tr("用户 Rime 目录"), QStringLiteral("statusUserDir"));
    rimeValue_ = addRow(tr("librime 与插件"), QStringLiteral("statusRime"));
    onboardValue_ = addRow(tr("Onboard 屏幕键盘"), QStringLiteral("statusOnboard"));
    layoutValue_ = addRow(tr("T9 屏幕键盘布局"), QStringLiteral("statusLayout"));
    schemeValue_ = addRow(tr("T9 Rime 方案"), QStringLiteral("statusScheme"));
    versionValue_ = addRow(tr("版本"), QStringLiteral("statusVersion"));
    envLayout->addLayout(grid);
    root->addWidget(envPanel);

    // ----- 操作 -----
    auto *actionPanel = statusMakePanel(this);
    actionPanel->setObjectName(QStringLiteral("statusActionPanel"));
    auto *actionLayout = new QVBoxLayout(actionPanel);
    actionLayout->setContentsMargins(16, 14, 16, 14);
    actionLayout->setSpacing(10);
    actionLayout->addWidget(statusMakePanelTitle(tr("操作"), actionPanel));

    installBtn_ = new Dtk::Widget::DPushButton(tr("打开部署安装器"), actionPanel);
    installBtn_->setObjectName(QStringLiteral("openInstallerButton"));
    deployBtn_ = new Dtk::Widget::DSuggestButton(tr("重新部署 Rime"), actionPanel);
    deployBtn_->setObjectName(QStringLiteral("deployRimeButton"));
    reloadBtn_ = new Dtk::Widget::DPushButton(tr("重载 fcitx"), actionPanel);
    reloadBtn_->setObjectName(QStringLiteral("reloadFcitxButton"));
    startFcitxBtn_ = new Dtk::Widget::DPushButton(tr("启动 fcitx"), actionPanel);
    startFcitxBtn_->setObjectName(QStringLiteral("startFcitxButton"));
    activateRimeBtn_ = new Dtk::Widget::DPushButton(tr("切换到 T9（rime）输入法"), actionPanel);
    activateRimeBtn_->setObjectName(QStringLiteral("activateRimeButton"));
    onboardBtn_ = new Dtk::Widget::DPushButton(tr("启动屏幕键盘（Onboard）"), actionPanel);
    onboardBtn_->setObjectName(QStringLiteral("startOnboardButton"));
    onboardDefaultBtn_ = new Dtk::Widget::DPushButton(tr("设为默认 Onboard 布局"), actionPanel);
    onboardDefaultBtn_->setObjectName(QStringLiteral("onboardDefaultButton"));
    refreshBtn_ = new Dtk::Widget::DPushButton(tr("刷新状态"), actionPanel);
    refreshBtn_->setObjectName(QStringLiteral("refreshStatusButton"));
    registerBusyButton(installBtn_);
    registerBusyButton(deployBtn_);
    registerBusyButton(reloadBtn_);
    registerBusyButton(startFcitxBtn_);
    registerBusyButton(activateRimeBtn_);
    registerBusyButton(onboardBtn_);
    registerBusyButton(onboardDefaultBtn_);
    registerBusyButton(refreshBtn_);

    auto *buttonGrid = new QGridLayout;
    buttonGrid->setHorizontalSpacing(10);
    buttonGrid->setVerticalSpacing(8);
    buttonGrid->addWidget(installBtn_, 0, 0);
    buttonGrid->addWidget(deployBtn_, 0, 1);
    buttonGrid->addWidget(reloadBtn_, 0, 2);
    buttonGrid->addWidget(startFcitxBtn_, 1, 0);
    buttonGrid->addWidget(activateRimeBtn_, 1, 1);
    buttonGrid->addWidget(refreshBtn_, 1, 2);
    buttonGrid->addWidget(onboardBtn_, 2, 0);
    buttonGrid->addWidget(onboardDefaultBtn_, 2, 1);
    for (int column = 0; column < 3; ++column)
        buttonGrid->setColumnStretch(column, 1);
    actionLayout->addLayout(buttonGrid);
    actionLayout->addWidget(statusMakeDescription(
        tr("启用方案、依赖安装与 Onboard 布局由部署安装器负责；所有写入仅发生在用户 XDG 目录。"), actionPanel));
    root->addWidget(actionPanel);

    resultLabel_ = statusMakeValue(QString(), this);
    resultLabel_->setObjectName(QStringLiteral("statusResult"));
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);
    root->addStretch(1);

    connect(installBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在打开部署安装器…"), [this]() {
            return SettingsService(paths_, environment_).openInstaller();
        });
    });
    connect(deployBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在重新部署 Rime…"), [this]() {
            return SettingsService(paths_, environment_).deployRime();
        });
    });
    connect(reloadBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在重载 fcitx…"), [this]() {
            return SettingsService(paths_, environment_).reloadFcitx();
        });
    });
    connect(startFcitxBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在启动 fcitx…"), [this]() {
            return SettingsService(paths_, environment_).startFcitx();
        });
    });
    connect(activateRimeBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在切换到 rime 输入法…"), [this]() {
            return SettingsService(paths_, environment_).activateRime();
        });
    });
    connect(onboardBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在启动屏幕键盘（Onboard）…"), [this]() {
            return SettingsService(paths_, environment_).startOnboard();
        });
    });
    connect(onboardDefaultBtn_, &QPushButton::clicked, this, [this]() {
        runAction(tr("正在写入 Onboard 默认布局（用户级 gsettings）…"), [this]() {
            return SettingsService(paths_, environment_).setOnboardDefaultLayout();
        });
    });
    connect(refreshBtn_, &QPushButton::clicked, this, [this]() {
        if (isBusy())
            return;
        PageBusyGuard guard(this, tr("正在刷新环境状态…"));
        if (!guard.active())
            return;
        if (onEnvironmentChanged)
            onEnvironmentChanged();
        else
            refresh();
        if (onMessage)
            onMessage(offline_ ? tr("已按离线模式刷新环境状态") : tr("环境状态已刷新"), true);
    });

    refresh();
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
    envHint_->setVisible(!issues.isEmpty());
    if (!issues.isEmpty())
        envHint_->setText(tr("环境提醒：\n- %1").arg(issues.join(QStringLiteral("\n- "))));
    offlineNote_->setVisible(offline_);

    // 系统
    QString system = environment_.osPrettyName;
    if (system.isEmpty())
        system = environment_.osVersionId;
    if (system.isEmpty()) {
        system = tr("未知系统");
    } else if (!environment_.osVersionId.isEmpty() && !system.contains(environment_.osVersionId)) {
        system += tr("（%1）").arg(environment_.osVersionId);
    }
    QStringList systemParts;
    if (!environment_.kernelVersion.isEmpty())
        systemParts << tr("内核 %1").arg(environment_.kernelVersion);
    if (!environment_.architecture.isEmpty())
        systemParts << environment_.architecture;
    if (!systemParts.isEmpty())
        system += QLatin1Char('\n') + systemParts.join(QStringLiteral(" · "));
    systemValue_->setText(system);

    // 输入法框架
    QString framework;
    if (!supported) {
        framework = isUosEnvironment(environment_) ? tr("未检测到 fcitx4")
                                                   : tr("未检测到 fcitx4 / fcitx5");
    } else {
        framework = fcitxFrameworkDisplayName(environment_.activeFramework);
        const FcitxInfo &info = environment_.activeFramework == FcitxFramework::Fcitx5
            ? environment_.fcitx5 : environment_.fcitx4;
        if (!info.binaryPath.isEmpty())
            framework += tr("（%1）").arg(info.binaryPath);
        if (!info.rimeAddonAvailable) {
            framework += environment_.activeFramework == FcitxFramework::Fcitx5
                ? tr("\n未检测到 fcitx5-rime 插件")
                : tr("\n未检测到 fcitx-rime 插件");
        } else if (!info.addonDetail.isEmpty()) {
            framework += QLatin1Char('\n') + info.addonDetail;
        }
    }
    frameworkValue_->setText(framework);

    // 运行状态
    if (offline_) {
        runningValue_->setText(tr("未探测（离线模式）"));
    } else if (!supported) {
        runningValue_->setText(QStringLiteral("—"));
    } else {
        const FcitxInfo &info = environment_.activeFramework == FcitxFramework::Fcitx5
            ? environment_.fcitx5 : environment_.fcitx4;
        runningValue_->setText(info.running ? tr("运行中") : tr("未运行"));
    }

    // 用户目录
    userDirValue_->setText(supported ? paths_.rimeUserDir(environment_.activeFramework)
                                     : tr("—（未识别输入法框架）"));

    // librime 与插件
    QStringList rimeParts;
    if (environment_.rime.librimeFound) {
        rimeParts << tr("librime %1").arg(environment_.rime.librimeVersion.isEmpty()
                                              ? tr("未知") : environment_.rime.librimeVersion);
        const bool luaAvailable = environment_.rime.rimeLuaReady;
        rimeParts << (luaAvailable ? tr("Lua 插件可用") : tr("Lua 插件不可用"));
        if (environment_.rime.runtimeDeployed)
            rimeParts << tr("Rime Lua 运行库：%1（用户目录）").arg(environment_.rime.runtimeVersion);
        if (!environment_.rime.rimePlugins.isEmpty())
            rimeParts << tr("插件：%1").arg(environment_.rime.rimePlugins.join(QStringLiteral(", ")));
    } else {
        rimeParts << tr("未找到 librime");
    }
    if (!environment_.rime.rimeSharedDataDirs.isEmpty())
        rimeParts << tr("共享数据：%1").arg(environment_.rime.rimeSharedDataDirs.join(QStringLiteral(", ")));
    else
        rimeParts << tr("未找到 Rime 共享数据目录");
    if (!environment_.rime.rimeDeployerFound)
        rimeParts << tr("未找到 rime_deployer");
    rimeValue_->setText(rimeParts.join(QLatin1Char('\n')));

    // Onboard 与 T9 布局
    OnboardAdapter adapter(paths_);
    const QString layoutId = QString::fromLatin1(kLayoutId);
    const bool layoutAvailable = adapter.isLayoutAvailable(layoutId);
    if (environment_.onboard.installed) {
        onboardValue_->setText(environment_.onboard.binaryPath.isEmpty()
                                   ? tr("已安装")
                                   : tr("已安装（%1）").arg(environment_.onboard.binaryPath));
    } else {
        onboardValue_->setText(tr("未安装"));
    }
    layoutValue_->setText(layoutAvailable ? tr("已安装（%1）").arg(layoutId)
                                          : tr("未安装（请通过部署安装器安装）"));

    // T9 Rime 方案状态
    if (!supported) {
        schemeValue_->setText(tr("—（未识别输入法框架）"));
    } else {
        SettingsStore store(paths_, environment_.activeFramework);
        const QString path = store.defaultCustomPath();
        QFile file(path);
        if (!file.exists()) {
            schemeValue_->setText(tr("未启用（用户目录尚无 default.custom.yaml）"));
        } else if (!file.open(QIODevice::ReadOnly)) {
            schemeValue_->setText(tr("无法读取 %1：%2").arg(path, file.errorString()));
        } else {
            const bool enabled = RimeCustomPatch::containsSchema(
                file.readAll(), QString::fromLatin1(kSchemaId));
            schemeValue_->setText(enabled ? tr("已启用（%1）").arg(QString::fromLatin1(kSchemaId))
                                          : tr("未启用（请在部署安装器中启用）"));
        }
    }

    // 版本
    const QString qtVersion = environment_.qtRuntimeVersion.isEmpty()
        ? QString::number(environment_.qtMajor) : environment_.qtRuntimeVersion;
    const QString dtkVersion = environment_.dtkVersion.isEmpty()
        ? QString::number(environment_.dtkMajor) : environment_.dtkVersion;
    versionValue_->setText(tr("小白 T9 %1 · Qt %2 · DTK %3")
                               .arg(QString::fromLatin1(T9_LINUX_VERSION), qtVersion, dtkVersion));

    // 按钮可用性与禁用说明
    const QString offlineTip = tr("离线模式下禁用写入与外部命令");
    const QString unsupportedTip = isUosEnvironment(environment_)
        ? tr("未检测到受支持的输入法框架（UOS V20 需要 fcitx4）")
        : tr("未检测到受支持的输入法框架（fcitx5/fcitx4）");
    auto applyButton = [](Dtk::Widget::DPushButton *button, bool enabled, const QString &disabledTip) {
        button->setEnabled(enabled);
        button->setToolTip(enabled ? QString() : disabledTip);
    };

    installBtn_->setEnabled(allowed);
    installBtn_->setToolTip(allowed ? tr("启用方案、依赖安装与 Onboard 布局由部署安装器负责") : offlineTip);

    const bool fcitxActions = allowed && supported;
    const QString fcitxBlockedTip = allowed ? unsupportedTip : offlineTip;
    applyButton(deployBtn_, fcitxActions, fcitxBlockedTip);
    applyButton(reloadBtn_, fcitxActions, fcitxBlockedTip);
    applyButton(startFcitxBtn_, fcitxActions, fcitxBlockedTip);
    applyButton(activateRimeBtn_, fcitxActions, fcitxBlockedTip);

    const bool onboardReady = environment_.onboard.installed && layoutAvailable;
    const bool onboardStartEnabled = allowed && supported && onboardReady;
    QString onboardStartBlockedTip = offlineTip;
    if (allowed && !supported)
        onboardStartBlockedTip = unsupportedTip;
    else if (allowed && !environment_.onboard.installed)
        onboardStartBlockedTip = tr("未检测到 onboard 可执行文件");
    else if (allowed && !layoutAvailable)
        onboardStartBlockedTip = tr("尚未安装 %1 用户布局，请先通过部署安装器安装").arg(layoutId);
    applyButton(onboardBtn_, onboardStartEnabled, onboardStartBlockedTip);

    const bool onboardDefaultEnabled = allowed && onboardReady;
    QString onboardDefaultBlockedTip = offlineTip;
    if (allowed && !environment_.onboard.installed)
        onboardDefaultBlockedTip = tr("未检测到 onboard 可执行文件");
    else if (allowed && !layoutAvailable)
        onboardDefaultBlockedTip = tr("尚未安装 %1 用户布局，请先通过部署安装器安装").arg(layoutId);
    applyButton(onboardDefaultBtn_, onboardDefaultEnabled, onboardDefaultBlockedTip);

    refreshBtn_->setEnabled(true);
    refreshBtn_->setToolTip(tr("重新探测环境与运行状态"));
}

void StatusPage::runAction(const QString &pending, const std::function<OperationResult()> &operation)
{
    if (offline_ || isBusy())
        return;
    PageBusyGuard guard(this, pending);
    if (!guard.active())
        return;
    OperationResult result;
    try {
        result = operation();
    } catch (...) {
        throw;
    }
    showResult(result);
    if (onEnvironmentChanged)
        onEnvironmentChanged();
    else
        refresh();
}

void StatusPage::showResult(const OperationResult &result)
{
    const QString text = statusResultText(result.title, result.ok, result.detail, result.warnings);
    resultLabel_->setForegroundRole(result.ok ? DPalette::TextTitle : DPalette::TextWarning);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, result.ok);
}

} // namespace t9
