// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“关于”页实现。
#include "about_page.h"

#include <QDesktopServices>
#include <QFont>
#include <QGridLayout>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <DCommandLinkButton>
#include <DFontSizeManager>
#include <DFrame>
#include <DLabel>
#include <DPalette>

#include "t9linux/app_identity.h"
#include "t9linux/environment.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/version.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

const char *const kHomepageUrl = "https://t9.xiaobai.pro/";
const char *const kUpstreamUrl = "https://github.com/xiaobai9978/xiaobai-t9";

Dtk::Widget::DLabel *aboutMakeHeading(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T4, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *aboutMakeDescription(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTips);
    label->setWordWrap(true);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *aboutMakePanelTitle(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T6, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *aboutMakeValue(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *aboutMakeFieldLabel(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTips);
    label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    label->setWordWrap(true);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DFrame *aboutMakePanel(QWidget *parent)
{
    auto *panel = new Dtk::Widget::DFrame(parent);
    panel->setFrameRounded(true);
    panel->setBackgroundRole(DPalette::ItemBackground);
    return panel;
}

} // namespace

AboutPage::AboutPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    setObjectName(QStringLiteral("aboutPage"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    root->addWidget(aboutMakeHeading(tr("关于小白 T9"), this));

    versionLabel_ = aboutMakeValue(QString(), this);
    versionLabel_->setObjectName(QStringLiteral("aboutVersion"));
    versionLabel_->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(versionLabel_, DFontSizeManager::T7);
    root->addWidget(versionLabel_);

    root->addWidget(aboutMakeDescription(
        tr("小白 T9 输入法（for Linux）的控制中心：查看环境与诊断、调整 T9 日常设置、管理 fcitx5 皮肤与屏幕键盘。"),
        this));

    // ----- 范围 -----
    auto *scopePanel = aboutMakePanel(this);
    scopePanel->setObjectName(QStringLiteral("aboutScopePanel"));
    auto *scopeLayout = new QVBoxLayout(scopePanel);
    scopeLayout->setContentsMargins(16, 14, 16, 14);
    scopeLayout->setSpacing(6);
    scopeLayout->addWidget(aboutMakePanelTitle(tr("范围"), scopePanel));
    const QStringList scopeLines{
        tr("控制中心：状态概览、T9 设置、皮肤、诊断与修复、关于；内置托盘（StatusNotifierItem/DBusMenu）；"
           "页面通过注册表挂载。"),
        tr("部署安装器（t9-installer）：环境检查、安装升级、启用方案、安装 Onboard 布局与卸载回滚。"),
        tr("不迁移：Weasel 本体、t9s2t 语音识别、ceui 候选界面；t9skin 皮肤编辑器由面向 fcitx5 classicui "
           "的皮肤页替代。"),
        tr("约束：所有写入仅发生在用户 XDG 目录；不修改共享系统文件；不拦截或合成系统键盘事件；"
           "不打包、编译或分发 Rime 引擎。"),
    };
    for (const QString &line : scopeLines) {
        auto *label = aboutMakeValue(QStringLiteral("· ") + line, scopePanel);
        scopeLayout->addWidget(label);
    }
    root->addWidget(scopePanel);

    // ----- 许可证与项目链接 -----
    auto *infoPanel = aboutMakePanel(this);
    infoPanel->setObjectName(QStringLiteral("aboutLicensePanel"));
    auto *infoLayout = new QVBoxLayout(infoPanel);
    infoLayout->setContentsMargins(16, 14, 16, 14);
    infoLayout->setSpacing(8);
    infoLayout->addWidget(aboutMakePanelTitle(tr("许可证与项目链接"), infoPanel));

    auto *licenseLabel = aboutMakeValue(
        tr("许可证：Linux 新增代码与方案负载均采用 GNU GPL v3（GPL-3.0-or-later）；随包第三方组件许可见项目文档。"), infoPanel);
    licenseLabel->setObjectName(QStringLiteral("aboutLicense"));
    infoLayout->addWidget(licenseLabel);

    auto *linkGrid = new QGridLayout;
    linkGrid->setHorizontalSpacing(16);
    linkGrid->setVerticalSpacing(6);
    linkGrid->setColumnMinimumWidth(0, 96);
    linkGrid->setColumnStretch(1, 1);

    // 链接按钮显示简短名称，完整 URL 放在可访问描述与提示中，避免把长 URL 直接铺在界面上。
    homepageButton_ = new Dtk::Widget::DCommandLinkButton(tr("项目官网"), infoPanel);
    homepageButton_->setObjectName(QStringLiteral("aboutHomepageButton"));
    homepageButton_->setAccessibleName(tr("打开项目官网"));
    homepageButton_->setAccessibleDescription(homepageUrl());
    upstreamButton_ = new Dtk::Widget::DCommandLinkButton(tr("上游仓库"), infoPanel);
    upstreamButton_->setObjectName(QStringLiteral("aboutUpstreamButton"));
    upstreamButton_->setAccessibleName(tr("打开上游仓库"));
    upstreamButton_->setAccessibleDescription(upstreamUrl());

    linkGrid->addWidget(aboutMakeFieldLabel(tr("项目官网"), infoPanel), 0, 0);
    linkGrid->addWidget(homepageButton_, 0, 1);
    linkGrid->addWidget(aboutMakeFieldLabel(tr("上游仓库"), infoPanel), 1, 0);
    linkGrid->addWidget(upstreamButton_, 1, 1);
    infoLayout->addLayout(linkGrid);
    root->addWidget(infoPanel);

    // ----- 用户数据路径 -----
    auto *pathPanel = aboutMakePanel(this);
    pathPanel->setObjectName(QStringLiteral("aboutPathsPanel"));
    auto *pathLayout = new QVBoxLayout(pathPanel);
    pathLayout->setContentsMargins(16, 14, 16, 14);
    pathLayout->setSpacing(8);
    pathLayout->addWidget(aboutMakePanelTitle(tr("用户数据路径"), pathPanel));

    auto *pathGrid = new QGridLayout;
    pathGrid->setHorizontalSpacing(16);
    pathGrid->setVerticalSpacing(8);
    pathGrid->setColumnMinimumWidth(0, 128);
    pathGrid->setColumnStretch(0, 0);
    pathGrid->setColumnStretch(1, 1);

    auto addPathRow = [pathPanel, pathGrid](const QString &label, const QString &objectName) {
        const int row = pathGrid->rowCount();
        auto *value = aboutMakeValue(QStringLiteral("—"), pathPanel);
        value->setObjectName(objectName);
        pathGrid->addWidget(aboutMakeFieldLabel(label, pathPanel), row, 0);
        pathGrid->addWidget(value, row, 1);
        return value;
    };
    rimeDirValue_ = addPathRow(tr("用户 Rime 目录"), QStringLiteral("aboutRimeDir"));
    onboardDirValue_ = addPathRow(tr("Onboard 用户布局目录"), QStringLiteral("aboutOnboardDir"));
    appIdValue_ = addPathRow(tr("应用标识"), QStringLiteral("aboutAppId"));
    pathLayout->addLayout(pathGrid);
    root->addWidget(pathPanel);

    root->addStretch(1);

    connect(homepageButton_, &QPushButton::clicked, this, [this]() {
        openLink(homepageUrl(), tr("项目官网"));
    });
    connect(upstreamButton_, &QPushButton::clicked, this, [this]() {
        openLink(upstreamUrl(), tr("上游仓库"));
    });

    refresh();
}

QString AboutPage::homepageUrl()
{
    return QString::fromLatin1(kHomepageUrl);
}

QString AboutPage::upstreamUrl()
{
    return QString::fromLatin1(kUpstreamUrl);
}

void AboutPage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    refresh();
}

void AboutPage::refresh()
{
    versionLabel_->setText(tr("小白 T9 控制中心 %1 · %2")
                               .arg(QString::fromLatin1(T9_LINUX_VERSION), buildSummary()));

    const bool frameworkKnown = environment_.activeFramework != FcitxFramework::Unknown;
    const FcitxFramework framework = frameworkKnown
        ? environment_.activeFramework
        : (isUosEnvironment(environment_) ? FcitxFramework::Fcitx4 : FcitxFramework::Fcitx5);
    QString rimeDir = paths_.rimeUserDir(framework);
    if (!frameworkKnown) {
        rimeDir += isUosEnvironment(environment_)
            ? tr("（UOS V20 使用 fcitx4；当前未识别框架）")
            : tr("（当前未识别框架，按 fcitx5 默认）");
    }
    rimeDirValue_->setText(rimeDir);
    onboardDirValue_->setText(OnboardAdapter(paths_).userLayoutsDir());
    appIdValue_->setText(app_identity::appId());

    const bool linksEnabled = !offline_;
    const QString enabledTip = tr("在默认浏览器中打开");
    const QString disabledTip = tr("离线模式下禁用外部链接");
    homepageButton_->setEnabled(linksEnabled);
    homepageButton_->setToolTip(linksEnabled ? enabledTip + QLatin1Char('\n') + homepageUrl()
                                             : disabledTip);
    upstreamButton_->setEnabled(linksEnabled);
    upstreamButton_->setToolTip(linksEnabled ? enabledTip + QLatin1Char('\n') + upstreamUrl()
                                             : disabledTip);
}

void AboutPage::openLink(const QString &url, const QString &title)
{
    if (offline_)
        return;
    const bool ok = QDesktopServices::openUrl(QUrl(url));
    if (onMessage) {
        onMessage(ok ? tr("已在浏览器打开%1").arg(title)
                     : tr("无法打开%1，请手动访问 %2").arg(title, url),
                  ok);
    }
}

} // namespace t9
