// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“关于”页实现。
#include "about_page.h"

#include <QDesktopServices>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPixmap>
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
#include "t9linux/i18n.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/version.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

const char *const kHomepageUrl = "https://t9.xiaobai.pro/";
const char *const kUpstreamUrl = "https://github.com/xiaobai9978/xiaobai-t9";

Dtk::Widget::DLabel *aboutMakeTitle(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T5, QFont::DemiBold);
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

    // ----- 应用标识 -----
    auto *identity = new QHBoxLayout;
    identity->setSpacing(14);
    auto *iconLabel = new Dtk::Widget::DLabel(this);
    iconLabel->setObjectName(QStringLiteral("aboutIcon"));
    iconLabel->setFixedSize(56, 56);
    iconLabel->setAlignment(Qt::AlignCenter);
    const QIcon icon = app_identity::applicationIcon(app_identity::settingsIconName(),
                                                     i18n::runtimeApplicationDirectory());
    iconLabel->setPixmap(icon.pixmap(48, 48));
    identity->addWidget(iconLabel, 0, Qt::AlignTop);

    auto *identityText = new QVBoxLayout;
    identityText->setSpacing(3);
    identityText->addWidget(aboutMakeTitle(tr("小白 T9 控制中心"), this));
    versionLabel_ = aboutMakeValue(QString(), this);
    versionLabel_->setObjectName(QStringLiteral("aboutVersion"));
    versionLabel_->setForegroundRole(DPalette::TextTips);
    identityText->addWidget(versionLabel_);
    identityText->addWidget(aboutMakeDescription(
        tr("Linux 上的小白 T9 输入法设置与诊断工具，写入仅限当前用户目录。"), this));
    identity->addLayout(identityText, 1);
    root->addLayout(identity);

    // ----- 项目与许可 -----
    auto *infoPanel = aboutMakePanel(this);
    infoPanel->setObjectName(QStringLiteral("aboutLicensePanel"));
    auto *infoLayout = new QVBoxLayout(infoPanel);
    infoLayout->setContentsMargins(16, 12, 16, 12);
    infoLayout->setSpacing(6);
    infoLayout->addWidget(aboutMakePanelTitle(tr("项目与许可"), infoPanel));

    auto *linkRow = new QHBoxLayout;
    linkRow->setSpacing(18);
    homepageButton_ = new Dtk::Widget::DCommandLinkButton(tr("项目官网"), infoPanel);
    homepageButton_->setObjectName(QStringLiteral("aboutHomepageButton"));
    homepageButton_->setAccessibleName(tr("打开项目官网"));
    homepageButton_->setAccessibleDescription(homepageUrl());
    upstreamButton_ = new Dtk::Widget::DCommandLinkButton(tr("上游仓库"), infoPanel);
    upstreamButton_->setObjectName(QStringLiteral("aboutUpstreamButton"));
    upstreamButton_->setAccessibleName(tr("打开上游仓库"));
    upstreamButton_->setAccessibleDescription(upstreamUrl());
    linkRow->addWidget(homepageButton_);
    linkRow->addWidget(upstreamButton_);
    linkRow->addStretch(1);
    infoLayout->addLayout(linkRow);

    auto *licenseLabel = aboutMakeDescription(
        tr("许可证：GNU GPL v3（GPL-3.0-or-later）"), infoPanel);
    licenseLabel->setObjectName(QStringLiteral("aboutLicense"));
    infoLayout->addWidget(licenseLabel);
    root->addWidget(infoPanel);

    // ----- 用户数据路径 -----
    auto *pathPanel = aboutMakePanel(this);
    pathPanel->setObjectName(QStringLiteral("aboutPathsPanel"));
    auto *pathLayout = new QVBoxLayout(pathPanel);
    pathLayout->setContentsMargins(16, 12, 16, 12);
    pathLayout->setSpacing(6);
    pathLayout->addWidget(aboutMakePanelTitle(tr("用户数据"), pathPanel));

    auto *pathGrid = new QGridLayout;
    pathGrid->setHorizontalSpacing(16);
    pathGrid->setVerticalSpacing(6);
    pathGrid->setColumnMinimumWidth(0, 96);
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
    rimeDirValue_ = addPathRow(tr("Rime 目录"), QStringLiteral("aboutRimeDir"));
    onboardDirValue_ = addPathRow(tr("Onboard 布局"), QStringLiteral("aboutOnboardDir"));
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
    versionLabel_->setText(tr("版本 %1 · %2")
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
        onMessage(ok ? tr("已打开%1").arg(title)
                     : tr("无法打开%1：%2").arg(title, url),
                  ok);
    }
}

} // namespace t9
