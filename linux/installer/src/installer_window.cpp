// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 一键部署安装工具 — 主窗口实现。
//
// 设计约定：
// - 使用 DTK/Qt 原生控件与调色板语义色，不写 QSS、不硬编码颜色，自动跟随亮/暗主题；
// - 界面只负责展示与收集选项，环境检查、安装请求构建、事务安装/回滚与格式化全部
//   复用 installer_core 与 libt9linux，窗口本身不直接写任何文件；
// - 页面精简为：环境检查 / 安装 / 卸载与回滚 / 诊断日志；
// - 安装器只负责安装生命周期，T9 行为与皮肤等设置通过“打开控制中心”移交。

#include "installer_window.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QItemSelectionModel>
#include <QMargins>
#include <QModelIndex>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSize>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>

#include <DCommandLinkButton>
#include <DComboBox>
#include <DDialog>
#include <DDrawer>
#include <DFileDialog>
#include <DFontSizeManager>
#include <DFrame>
#include <DHorizontalLine>
#include <DLabel>
#include <DLineEdit>
#include <DListView>
#include <DPalette>
#include <DPushButton>
#include <DStandardItem>
#include <DStyledItemDelegate>
#include <DStackedWidget>
#include <DSuggestButton>
#include <DSwitchButton>
#include <DTabBar>
#include <DTextEdit>
#include <DTitlebar>
#include <DWarningButton>
#include <DWidget>

#include <algorithm>
#include <exception>

#include "t9linux/app_identity.h"
#include "t9linux/dependency_installer.h"
#include "t9linux/i18n.h"
#include "t9linux/install_service.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/process.h"
#include "t9linux/window_chrome.h"
#include "t9linux/xdg_paths.h"

using namespace Dtk::Widget;

namespace t9 {
namespace installer {

namespace {

/// 主题图标，缺失时退回 Qt 标准图标，保证无图标主题环境下也能显示状态。
QIcon themedIcon(const QString &name, QStyle::StandardPixmap fallback)
{
    return QIcon::fromTheme(name, QApplication::style()->standardIcon(fallback));
}

QIcon statusIcon(DiagStatus status)
{
    switch (status) {
    case DiagStatus::Pass:
        return themedIcon(QStringLiteral("dialog-ok"), QStyle::SP_DialogApplyButton);
    case DiagStatus::Warning:
        return themedIcon(QStringLiteral("dialog-warning"), QStyle::SP_MessageBoxWarning);
    case DiagStatus::Blocking:
        return themedIcon(QStringLiteral("dialog-error"), QStyle::SP_MessageBoxCritical);
    case DiagStatus::Info:
        break;
    }
    return themedIcon(QStringLiteral("dialog-information"), QStyle::SP_MessageBoxInformation);
}

QIcon conclusionIcon(bool valid, bool ready)
{
    if (!valid) {
        return themedIcon(QStringLiteral("dialog-information"), QStyle::SP_MessageBoxInformation);
    }
    if (ready) {
        return themedIcon(QStringLiteral("dialog-ok"), QStyle::SP_DialogApplyButton);
    }
    return themedIcon(QStringLiteral("dialog-error"), QStyle::SP_MessageBoxCritical);
}

/// 列表项只显示一行：折叠换行与多余空白，完整内容放入 tooltip。
QString singleLine(const QString &text)
{
    return text.simplified();
}

/// 检查结果的状态文字色：通过用高对比度标题文字色，提醒/阻塞用警告色，信息保持次要文字色。
/// 避免浅色主题下强调色文字渲染为近白色。
DPalette::ColorType statusColorRole(DiagStatus status)
{
    switch (status) {
    case DiagStatus::Pass:
        return DPalette::TextTitle;
    case DiagStatus::Warning:
    case DiagStatus::Blocking:
        return DPalette::TextWarning;
    case DiagStatus::Info:
        break;
    }
    return DPalette::TextTips;
}

/// 统一的 DTK 列表外观：圆角悬停/选中背景、无边框、单列文本由 DStyledItemDelegate 绘制。
void configureList(DListView *list)
{
    // 显式使用 DStyledItemDelegate，保证 DTK5/DTK6 下都按 DTK 列表样式绘制并支持
    // DStandardItem 的字体级别与 DViewItemAction 的右侧/副标题动作。
    list->setItemDelegate(new DStyledItemDelegate(list));
    list->setBackgroundType(static_cast<DStyledItemDelegate::BackgroundType>(
        DStyledItemDelegate::RoundedBackground | DStyledItemDelegate::NoNormalState));
    list->setItemMargins(QMargins(6, 0, 6, 0));
    list->setItemSpacing(2);
    list->setItemRadius(8);
    list->setFrameShape(QFrame::NoFrame);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    list->setUniformItemSizes(false);
}

QString trWindow(const char *text)
{
    return QCoreApplication::translate("InstallerWindow", text);
}

/// 简短的模态提示（DTK 原生 DDialog），详细内容留在“诊断日志”页。
void showNotice(QWidget *parent, const QString &title, const QString &message, bool warning)
{
    DDialog dialog(title, message, parent);
    dialog.setWordWrapMessage(true);
    dialog.setIcon(warning ? themedIcon(QStringLiteral("dialog-warning"), QStyle::SP_MessageBoxWarning)
                           : themedIcon(QStringLiteral("dialog-information"), QStyle::SP_MessageBoxInformation));
    dialog.addButton(trWindow("知道了"), true, DDialog::ButtonRecommend);
    dialog.exec();
}

/// 确认对话框：默认按钮为确认，警告性操作使用红色按钮。
bool confirmAction(QWidget *parent, const QString &title, const QString &message,
                   const QString &confirmText, bool warning)
{
    DDialog dialog(title, message, parent);
    dialog.setWordWrapMessage(true);
    dialog.setIcon(warning ? themedIcon(QStringLiteral("dialog-warning"), QStyle::SP_MessageBoxWarning)
                           : themedIcon(QStringLiteral("dialog-question"), QStyle::SP_MessageBoxQuestion));
    dialog.addButton(trWindow("取消"), false, DDialog::ButtonNormal);
    dialog.addButton(confirmText, true, warning ? DDialog::ButtonWarning : DDialog::ButtonRecommend);
    return dialog.exec() == 1;
}

} // namespace

InstallerWindow::InstallerWindow(const InstallerWindowOptions &options)
    : options_(options)
{
    if (options_.appDir.trimmed().isEmpty()) {
        options_.appDir = applicationDirectory();
    }
    options_.framework = frameworkCliValue(frameworkFromCli(options_.framework));
    if (options_.initialPage < 0 || options_.initialPage > 3) {
        options_.initialPage = 0;
    }

    buildUi();
    refreshDiagnostics();
    setPage(options_.initialPage);
}

void InstallerWindow::buildUi()
{
    const QString appTitle = t9::app_identity::installerDisplayName();
    setWindowTitle(appTitle);
    resize(940, 760);
    setMinimumSize(900, 640);

    // 统一 DTK 标准标题栏：图标、居中标题与可展开菜单键；仅在 DXCB 或离屏/最小平台
    // 退出嵌入模式，普通 xcb 平台保持系统标题栏，避免双标题栏。
    t9::window_chrome::configureTitlebar(
        this, appTitle,
        t9::app_identity::applicationIcon(t9::app_identity::installerIconName(),
                                         t9::i18n::runtimeApplicationDirectory()));

    auto *central = new DWidget(this);
    central->setObjectName(QStringLiteral("installerCentral"));
    setCentralWidget(central);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    tabBar_ = new DTabBar(central);
    tabBar_->setObjectName(QStringLiteral("installerTabBar"));
    tabBar_->setAccessibleName(tr("安装器页面"));
    tabBar_->setVisibleAddButton(false);
    tabBar_->addTab(tr("环境检查"));
    tabBar_->addTab(tr("安装"));
    tabBar_->addTab(tr("卸载与回滚"));
    tabBar_->addTab(tr("诊断日志"));
    root->addWidget(tabBar_);

    stack_ = new DStackedWidget(central);
    stack_->setObjectName(QStringLiteral("installerStack"));
    stack_->addWidget(createCheckPage());
    stack_->addWidget(createInstallPage());
    stack_->addWidget(createUninstallPage());
    stack_->addWidget(createDiagnosticsPage());
    root->addWidget(stack_, 1);

    // 底部状态栏使用 QMainWindow 原生 QStatusBar：状态消息在左，“打开控制中心”固定在右。
    auto *statusBar = new QStatusBar(this);
    statusBar->setObjectName(QStringLiteral("installerStatusBar"));
    statusBar->setSizeGripEnabled(false);
    auto *statusContainer = new DWidget(statusBar);
    statusContainer->setObjectName(QStringLiteral("installerStatusContainer"));
    auto *statusLayout = new QHBoxLayout(statusContainer);
    statusLayout->setContentsMargins(24, 4, 24, 4);
    statusLayout->setSpacing(12);
    statusLabel_ = new DLabel(QString(), statusContainer);
    statusLabel_->setObjectName(QStringLiteral("statusLabel"));
    statusLabel_->setElideMode(Qt::ElideRight);
    statusLabel_->setForegroundRole(DPalette::TextTips);
    statusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusLabel_->setTextFormat(Qt::PlainText);
    statusLabel_->setAccessibleName(tr("状态栏"));
    DFontSizeManager::instance()->bind(statusLabel_, DFontSizeManager::T8);
    statusLayout->addWidget(statusLabel_, 1);
    openSettingsButton_ = new DPushButton(tr("打开控制中心"), statusContainer);
    openSettingsButton_->setObjectName(QStringLiteral("openSettingsButton"));
    openSettingsButton_->setToolTip(tr("打开小白 T9 控制中心，继续设置方案、皮肤与屏幕键盘"));
    openSettingsButton_->setAccessibleName(tr("打开控制中心"));
    statusLayout->addWidget(openSettingsButton_);
    statusBar->addWidget(statusContainer, 1);
    setStatusBar(statusBar);

    connect(tabBar_, &DTabBar::currentChanged, this, [this](int index) {
        if (stack_ && index >= 0 && index < stack_->count()) {
            stack_->setCurrentIndex(index);
        }
    });
    connect(refreshButton_, &QPushButton::clicked, this, &InstallerWindow::onRefreshClicked);
    connect(installDepsButton_, &QPushButton::clicked, this, &InstallerWindow::onInstallDepsClicked);
    connect(proceedButton_, &QPushButton::clicked, this, [this]() { setPage(1); });
    connect(frameworkCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { onFrameworkChanged(); });
    connect(schemeEdit_, &DLineEdit::textChanged, this,
            [this](const QString &text) { onSchemeEdited(text); });
    connect(resourcesEdit_, &DLineEdit::textChanged, this,
            [this](const QString &text) { onResourcesEdited(text); });
    connect(browseSchemeButton_, &QPushButton::clicked, this, &InstallerWindow::onBrowseSchemeClicked);
    connect(browseResourcesButton_, &QPushButton::clicked, this, &InstallerWindow::onBrowseResourcesClicked);
    connect(installButton_, &DSuggestButton::clicked, this, &InstallerWindow::onInstallClicked);
    connect(uninstallButton_, &QPushButton::clicked, this, &InstallerWindow::onUninstallClicked);
    connect(copyDiagnosticsButton_, &QPushButton::clicked, this, &InstallerWindow::onCopyDiagnosticsClicked);
    connect(openSettingsButton_, &QPushButton::clicked, this, &InstallerWindow::onOpenSettingsClicked);
    for (DSwitchButton *toggle : {enableSchemaCheck_, configureFcitxCheck_, deployCheck_, reloadCheck_,
                                  onboardCheck_, forceCheck_}) {
        connect(toggle, &QAbstractButton::toggled, this, [this](bool) { updateInstallSummary(); });
    }
    connect(transactionList_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &, const QModelIndex &) { updateUninstallAvailability(); });
}

void InstallerWindow::addPageHeading(QVBoxLayout *layout, const QString &title, const QString &description)
{
    auto *heading = new DWidget;
    auto *headingLayout = new QVBoxLayout(heading);
    headingLayout->setContentsMargins(0, 0, 0, 0);
    headingLayout->setSpacing(4);

    auto *titleLabel = new DLabel(title, heading);
    titleLabel->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(titleLabel, DFontSizeManager::T4, QFont::DemiBold);
    headingLayout->addWidget(titleLabel);

    if (!description.isEmpty()) {
        auto *descLabel = new DLabel(description, heading);
        descLabel->setForegroundRole(DPalette::TextTips);
        descLabel->setWordWrap(true);
        DFontSizeManager::instance()->bind(descLabel, DFontSizeManager::T8);
        headingLayout->addWidget(descLabel);
    }

    layout->addWidget(heading);
}

QWidget *InstallerWindow::createCheckPage()
{
    auto *page = new DWidget(this);
    page->setObjectName(QStringLiteral("checkPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    addPageHeading(layout, tr("环境检查"), QString());

    auto *conclusionRow = new QHBoxLayout;
    conclusionRow->setSpacing(8);
    checkIcon_ = new DLabel(page);
    checkIcon_->setObjectName(QStringLiteral("checkConclusionIcon"));
    checkIcon_->setFixedSize(24, 24);
    checkIcon_->setAlignment(Qt::AlignCenter);
    conclusionRow->addWidget(checkIcon_);
    checkConclusion_ = new DLabel(page);
    checkConclusion_->setObjectName(QStringLiteral("checkConclusion"));
    checkConclusion_->setForegroundRole(DPalette::TextTitle);
    checkConclusion_->setWordWrap(true);
    DFontSizeManager::instance()->bind(checkConclusion_, DFontSizeManager::T5, QFont::DemiBold);
    conclusionRow->addWidget(checkConclusion_, 1);
    layout->addLayout(conclusionRow);

    // 环境检查结果使用 DTK 列表：主文本为检查项，副标题为说明，右侧为结果文字，
    // 完整说明与建议放在条目 tooltip 中；不设置选中态，仅保留键盘滚动能力。
    checkList_ = new DListView(page);
    checkList_->setObjectName(QStringLiteral("checkList"));
    checkList_->setAccessibleName(tr("环境检查结果"));
    checkList_->setAccessibleDescription(tr("检查输入法框架、系统依赖与安装资源"));
    checkList_->setSelectionMode(QAbstractItemView::NoSelection);
    configureList(checkList_);
    checkModel_ = new QStandardItemModel(checkList_);
    checkList_->setModel(checkModel_);
    layout->addWidget(checkList_, 1);

    checkSummary_ = new DLabel(page);
    checkSummary_->setObjectName(QStringLiteral("checkSummary"));
    checkSummary_->setForegroundRole(DPalette::TextTips);
    DFontSizeManager::instance()->bind(checkSummary_, DFontSizeManager::T9);
    layout->addWidget(checkSummary_);

    checkSuggestion_ = new DLabel(page);
    checkSuggestion_->setObjectName(QStringLiteral("checkSuggestion"));
    checkSuggestion_->setForegroundRole(DPalette::TextTips);
    checkSuggestion_->setWordWrap(true);
    checkSuggestion_->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(checkSuggestion_, DFontSizeManager::T8);
    checkSuggestion_->setVisible(false);
    layout->addWidget(checkSuggestion_);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    installDepsButton_ = new DPushButton(tr("安装缺失依赖…"), page);
    installDepsButton_->setObjectName(QStringLiteral("installDepsButton"));
    installDepsButton_->setVisible(false);
    actions->addWidget(installDepsButton_);
    actions->addStretch(1);
    refreshButton_ = new DPushButton(tr("重新检查"), page);
    refreshButton_->setObjectName(QStringLiteral("refreshButton"));
    actions->addWidget(refreshButton_);
    proceedButton_ = new DSuggestButton(tr("下一步"), page);
    proceedButton_->setObjectName(QStringLiteral("proceedButton"));
    actions->addWidget(proceedButton_);
    layout->addLayout(actions);
    return page;
}

QWidget *InstallerWindow::createInstallPage()
{
    auto *page = new DWidget(this);
    page->setObjectName(QStringLiteral("installPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    addPageHeading(layout, tr("安装"), QString());

    // 高级选项展开后内容可能超过默认窗口高度：只让中间内容区滚动，标题与底部操作区保持固定。
    auto *scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("installScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    auto *body = new DWidget(scroll);
    body->setObjectName(QStringLiteral("installScrollBody"));
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(12);
    scroll->setWidget(body);
    layout->addWidget(scroll, 1);

    auto *panel = new DFrame(body);
    panel->setObjectName(QStringLiteral("installPanel"));
    panel->setFrameRounded(true);
    panel->setBackgroundRole(DPalette::ItemBackground);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(16, 14, 16, 14);
    panelLayout->setSpacing(10);

    auto *frameworkRow = new QHBoxLayout;
    frameworkRow->setSpacing(8);
    auto *frameworkLabel = new DLabel(tr("输入法框架"), panel);
    frameworkLabel->setObjectName(QStringLiteral("frameworkLabel"));
    frameworkLabel->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(frameworkLabel, DFontSizeManager::T6, QFont::DemiBold);
    frameworkRow->addWidget(frameworkLabel);
    frameworkRow->addStretch(1);
    frameworkCombo_ = new DComboBox(panel);
    frameworkCombo_->setObjectName(QStringLiteral("frameworkCombo"));
    frameworkCombo_->setAccessibleName(tr("输入法框架"));
    frameworkCombo_->setAccessibleDescription(tr("选择安装时使用的 fcitx 输入法框架"));
    frameworkCombo_->addItem(tr("自动选择（推荐）"), QStringLiteral("auto"));
    frameworkCombo_->addItem(QStringLiteral("Fcitx 5"), QStringLiteral("fcitx5"));
    frameworkCombo_->addItem(QStringLiteral("Fcitx 4"), QStringLiteral("fcitx4"));
    frameworkCombo_->setMinimumWidth(180);
    frameworkRow->addWidget(frameworkCombo_);
    panelLayout->addLayout(frameworkRow);

    panelLayout->addWidget(new DHorizontalLine(panel));

    auto *summaryTitle = new DLabel(tr("将执行"), panel);
    summaryTitle->setObjectName(QStringLiteral("installSummaryTitle"));
    summaryTitle->setForegroundRole(DPalette::TextTips);
    DFontSizeManager::instance()->bind(summaryTitle, DFontSizeManager::T8);
    panelLayout->addWidget(summaryTitle);

    installSummary_ = new DLabel(panel);
    installSummary_->setObjectName(QStringLiteral("installSummary"));
    installSummary_->setForegroundRole(DPalette::TextTitle);
    installSummary_->setWordWrap(true);
    installSummary_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    installSummary_->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(installSummary_, DFontSizeManager::T7);
    panelLayout->addWidget(installSummary_);

    installTargets_ = new DLabel(panel);
    installTargets_->setObjectName(QStringLiteral("installTargets"));
    installTargets_->setForegroundRole(DPalette::TextTips);
    installTargets_->setWordWrap(true);
    installTargets_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    installTargets_->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(installTargets_, DFontSizeManager::T9);
    panelLayout->addWidget(installTargets_);
    bodyLayout->addWidget(panel);

    installHint_ = new DLabel(body);
    installHint_->setObjectName(QStringLiteral("installHint"));
    installHint_->setForegroundRole(DPalette::TextTips);
    installHint_->setWordWrap(true);
    installHint_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    DFontSizeManager::instance()->bind(installHint_, DFontSizeManager::T8);
    installHint_->setVisible(false);
    bodyLayout->addWidget(installHint_);

    advancedDrawer_ = new DDrawer(body);
    advancedDrawer_->setObjectName(QStringLiteral("advancedDrawer"));
    // DDrawer 在 resizeEvent 中把内容宽度固定为自身宽度，其 sizeHint 又会计入该固定宽度；
    // 放在滚动区里时必须忽略宽度提示，否则会不断撑宽滚动内容区并裁掉右侧按钮。
    advancedDrawer_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
    advancedHeaderButton_ = new DCommandLinkButton(tr("高级选项"), page);
    advancedHeaderButton_->setObjectName(QStringLiteral("advancedOptionsButton"));
    advancedHeaderButton_->setAccessibleName(tr("高级选项"));
    advancedHeaderButton_->setAccessibleDescription(tr("展开或收起高级安装选项"));
    advancedHeaderButton_->setToolTip(tr("展开或收起高级安装选项"));
    advancedDrawer_->setHeader(advancedHeaderButton_);
    // DDrawer 不会自动响应标题点击，这里显式切换展开状态。
    connect(advancedHeaderButton_, &QAbstractButton::clicked, this, [this]() {
        if (advancedDrawer_) {
            advancedDrawer_->setExpand(!advancedDrawer_->expand());
        }
    });
    auto *advanced = new DWidget(body);
    auto *advLayout = new QVBoxLayout(advanced);
    advLayout->setContentsMargins(0, 8, 0, 0);
    advLayout->setSpacing(10);

    auto *sourceGrid = new QGridLayout;
    sourceGrid->setHorizontalSpacing(8);
    sourceGrid->setVerticalSpacing(8);
    auto *schemeLabel = new DLabel(tr("方案源目录"), advanced);
    schemeLabel->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(schemeLabel, DFontSizeManager::T8);
    schemeEdit_ = new DLineEdit(advanced);
    schemeEdit_->setObjectName(QStringLiteral("schemeEdit"));
    schemeEdit_->setAccessibleName(tr("方案源目录"));
    schemeEdit_->setClearButtonEnabled(true);
    // 占位提示可能很长（自动查找的完整路径），忽略其宽度提示以免撑宽滚动内容区。
    schemeEdit_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    schemeLabel->setBuddy(schemeEdit_);
    browseSchemeButton_ = new DPushButton(tr("浏览…"), advanced);
    browseSchemeButton_->setObjectName(QStringLiteral("browseSchemeButton"));
    browseSchemeButton_->setAccessibleName(tr("选择方案源目录"));
    browseSchemeButton_->setToolTip(tr("选择方案源目录"));
    auto *resourcesLabel = new DLabel(tr("Onboard 布局"), advanced);
    resourcesLabel->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(resourcesLabel, DFontSizeManager::T8);
    resourcesEdit_ = new DLineEdit(advanced);
    resourcesEdit_->setObjectName(QStringLiteral("resourcesEdit"));
    resourcesEdit_->setAccessibleName(tr("Onboard 布局"));
    resourcesEdit_->setClearButtonEnabled(true);
    resourcesEdit_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    resourcesLabel->setBuddy(resourcesEdit_);
    browseResourcesButton_ = new DPushButton(tr("浏览…"), advanced);
    browseResourcesButton_->setObjectName(QStringLiteral("browseResourcesButton"));
    browseResourcesButton_->setAccessibleName(tr("选择 Onboard 布局资源目录"));
    browseResourcesButton_->setToolTip(tr("选择 Onboard 布局资源目录"));
    sourceGrid->addWidget(schemeLabel, 0, 0);
    sourceGrid->addWidget(schemeEdit_, 0, 1);
    sourceGrid->addWidget(browseSchemeButton_, 0, 2);
    sourceGrid->addWidget(resourcesLabel, 1, 0);
    sourceGrid->addWidget(resourcesEdit_, 1, 1);
    sourceGrid->addWidget(browseResourcesButton_, 1, 2);
    sourceGrid->setColumnStretch(1, 1);
    advLayout->addLayout(sourceGrid);

    auto *checksTitle = new DLabel(tr("步骤"), advanced);
    checksTitle->setObjectName(QStringLiteral("checksTitle"));
    checksTitle->setForegroundRole(DPalette::TextTips);
    DFontSizeManager::instance()->bind(checksTitle, DFontSizeManager::T8);
    advLayout->addWidget(checksTitle);

    // 高级选项开关：DCheckBox 在部分 DTK 主题（Chameleon）下不绘制勾选指示器，
    // 改用 DSwitchButton + DLabel 行；左侧为说明文字、右侧为开关，默认状态与信号语义保持不变。
    // objectName 沿用原复选项名称，保持自检与测试契约不变。
    auto *checksGrid = new QGridLayout;
    checksGrid->setHorizontalSpacing(12);
    checksGrid->setVerticalSpacing(8);
    checksGrid->setColumnStretch(0, 1);
    int row = 0;
    auto addSwitchRow = [&](const QString &text, const char *name, bool checked, DSwitchButton **switchTarget,
                            DLabel **labelTarget) {
        auto *label = new DLabel(text, advanced);
        label->setObjectName(QString::fromLatin1(name) + QStringLiteral("Label"));
        label->setForegroundRole(DPalette::TextTitle);
        DFontSizeManager::instance()->bind(label, DFontSizeManager::T7);
        auto *toggle = new DSwitchButton(advanced);
        toggle->setObjectName(QString::fromLatin1(name));
        toggle->setAccessibleName(text);
        toggle->setChecked(checked);
        label->setBuddy(toggle);
        checksGrid->addWidget(label, row, 0);
        checksGrid->addWidget(toggle, row, 1, Qt::AlignRight | Qt::AlignVCenter);
        ++row;
        *switchTarget = toggle;
        if (labelTarget) {
            *labelTarget = label;
        }
    };
    addSwitchRow(tr("启用 Rime 方案"), "enableSchemaCheck", true, &enableSchemaCheck_, nullptr);
    addSwitchRow(tr("配置输入法并启用方案"), "configureFcitxCheck", true, &configureFcitxCheck_, nullptr);
    addSwitchRow(tr("首次部署 Rime"), "deployCheck", true, &deployCheck_, nullptr);
    addSwitchRow(tr("重载输入法"), "reloadCheck", true, &reloadCheck_, nullptr);
    addSwitchRow(tr("安装屏幕键盘布局"), "onboardCheck", true, &onboardCheck_, &onboardCheckLabel_);
    addSwitchRow(tr("覆盖安装前备份"), "forceCheck", false, &forceCheck_, nullptr);
    advLayout->addLayout(checksGrid);
    advancedDrawer_->setContent(advanced);
    advancedDrawer_->setExpand(false);
    bodyLayout->addWidget(advancedDrawer_);
    bodyLayout->addStretch(1);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    actions->addStretch(1);
    installButton_ = new DSuggestButton(tr("开始安装"), page);
    installButton_->setObjectName(QStringLiteral("installButton"));
    installButton_->setMinimumWidth(120);
    actions->addWidget(installButton_);
    layout->addLayout(actions);
    return page;
}

QWidget *InstallerWindow::createUninstallPage()
{
    auto *page = new DWidget(this);
    page->setObjectName(QStringLiteral("uninstallPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    addPageHeading(layout, tr("卸载与回滚"), QString());

    // 事务列表：主文本为事务 ID，副标题为时间，右侧为文件数，完整文件清单放在 tooltip。
    transactionList_ = new DListView(page);
    transactionList_->setObjectName(QStringLiteral("transactionList"));
    transactionList_->setAccessibleName(tr("安装事务列表"));
    transactionList_->setAccessibleDescription(tr("选择一次安装事务进行卸载与回滚"));
    transactionList_->setSelectionMode(QAbstractItemView::SingleSelection);
    configureList(transactionList_);
    transactionModel_ = new QStandardItemModel(transactionList_);
    transactionList_->setModel(transactionModel_);
    layout->addWidget(transactionList_, 1);

    // 空状态：没有可恢复事务时用居中的提示替代空白列表，避免出现无反馈的大片留白。
    transactionEmpty_ = new DLabel(page);
    transactionEmpty_->setObjectName(QStringLiteral("transactionEmpty"));
    transactionEmpty_->setAccessibleName(tr("安装事务列表为空"));
    transactionEmpty_->setAlignment(Qt::AlignCenter);
    transactionEmpty_->setWordWrap(true);
    transactionEmpty_->setForegroundRole(DPalette::TextTips);
    DFontSizeManager::instance()->bind(transactionEmpty_, DFontSizeManager::T8);
    transactionEmpty_->setVisible(false);
    layout->addWidget(transactionEmpty_, 1);

    uninstallHint_ = new DLabel(page);
    uninstallHint_->setObjectName(QStringLiteral("uninstallHint"));
    uninstallHint_->setForegroundRole(DPalette::TextTips);
    uninstallHint_->setWordWrap(true);
    DFontSizeManager::instance()->bind(uninstallHint_, DFontSizeManager::T8);
    layout->addWidget(uninstallHint_);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    actions->addStretch(1);
    uninstallButton_ = new DWarningButton(page);
    uninstallButton_->setText(tr("卸载并回滚"));
    uninstallButton_->setObjectName(QStringLiteral("uninstallButton"));
    actions->addWidget(uninstallButton_);
    layout->addLayout(actions);
    return page;
}

QWidget *InstallerWindow::createDiagnosticsPage()
{
    auto *page = new DWidget(this);
    page->setObjectName(QStringLiteral("diagnosticsPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    addPageHeading(layout, tr("诊断日志"), tr("排查问题时可复制给协助人员"));

    diagnosticsText_ = new DTextEdit(page);
    diagnosticsText_->setObjectName(QStringLiteral("diagnosticsText"));
    diagnosticsText_->setAccessibleName(tr("诊断日志内容"));
    diagnosticsText_->setReadOnly(true);
    diagnosticsText_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // 诊断日志是只读排查信息，关闭 DTextEdit 的语音/翻译等增强入口。
    diagnosticsText_->setSpeechToTextEnabled(false);
    diagnosticsText_->setTextToSpeechEnabled(false);
    diagnosticsText_->setTextToTranslateEnabled(false);
    // 日志需要等宽字体保持对齐；这是唯一一处显式字体设置，其余文字全部由
    // DFontSizeManager 绑定主题字号。
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setStyleHint(QFont::Monospace);
    diagnosticsText_->setFont(mono);
    layout->addWidget(diagnosticsText_, 1);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    actions->addStretch(1);
    copyDiagnosticsButton_ = new DPushButton(tr("复制诊断信息"), page);
    copyDiagnosticsButton_->setObjectName(QStringLiteral("copyDiagnosticsButton"));
    actions->addWidget(copyDiagnosticsButton_);
    layout->addLayout(actions);
    return page;
}

// ---------------------------------------------------------------------------
// 状态查询（供自检与测试使用）
// ---------------------------------------------------------------------------

int InstallerWindow::currentPage() const
{
    return stack_ ? stack_->currentIndex() : 0;
}

bool InstallerWindow::hasBlocking() const
{
    return reportValid_ && report_.blockingCount() > 0;
}

int InstallerWindow::diagnosticItemCount() const
{
    return checkModel_ ? checkModel_->rowCount() : 0;
}

QString InstallerWindow::selectedFrameworkId() const
{
    return fcitxFrameworkId(report_.selectedFramework);
}

bool InstallerWindow::installEnabled() const
{
    return installButton_ && installButton_->isEnabled();
}

QString InstallerWindow::lastMessage() const
{
    return lastMessage_;
}

int InstallerWindow::transactionCount() const
{
    return transactionModel_ ? transactionModel_->rowCount() : 0;
}

QString InstallerWindow::currentDiagnosticsText() const
{
    return diagnosticsText_ ? diagnosticsText_->toPlainText() : QString();
}

// ---------------------------------------------------------------------------
// 环境检查
// ---------------------------------------------------------------------------

FcitxFramework InstallerWindow::requestedFramework() const
{
    return frameworkFromCli(options_.framework);
}

DiagnosticsOptions InstallerWindow::currentDiagnosticsOptions() const
{
    DiagnosticsOptions opts;
    opts.environment = QProcessEnvironment::systemEnvironment();
    opts.preferredFramework = requestedFramework();
    opts.schemeDir = options_.schemeDir;
    opts.resourcesDir = options_.resourcesDir;
    opts.appDir = options_.appDir;
    opts.detectRunning = options_.detectRunning;
    return opts;
}

InstallOptions InstallerWindow::currentInstallOptions() const
{
    InstallOptions options;
    options.enableSchema = enableSchemaCheck_ && enableSchemaCheck_->isChecked();
    options.configureFcitx = configureFcitxCheck_ && configureFcitxCheck_->isChecked();
    options.deployRime = deployCheck_ && deployCheck_->isChecked();
    options.reloadFcitx = reloadCheck_ && reloadCheck_->isChecked();
    options.installOnboard = onboardCheck_ && onboardCheck_->isEnabled() && onboardCheck_->isChecked();
    options.force = forceCheck_ && forceCheck_->isChecked();
    return options;
}

bool InstallerWindow::runDiagnostics(DiagnosticsReport *report, QString *error) const
{
    try {
        *report = buildDiagnostics(currentDiagnosticsOptions());
        return true;
    } catch (const std::exception &exception) {
        *error = QString::fromLocal8Bit(exception.what());
    } catch (...) {
        *error = tr("未知错误");
    }
    return false;
}

void InstallerWindow::refreshDiagnostics()
{
    if (busy_) {
        return;
    }
    DiagnosticsReport report;
    QString error;
    if (!runDiagnostics(&report, &error)) {
        reportValid_ = false;
        report_ = DiagnosticsReport();
        applyDiagnostics(report_);
        const QString message = tr("环境检查失败：%1").arg(error);
        setStatusMessage(message, true);
        return;
    }
    reportValid_ = true;
    report_ = report;
    applyDiagnostics(report_);

    QString message = tr("环境检查完成：");
    if (!report_.installReady())
        message += tr("存在 %1 项阻塞").arg(report_.blockingCount());
    else if (report_.warningCount() > 0)
        message += tr("可以安装（%1 项提醒）").arg(report_.warningCount());
    else
        message += tr("可以安装");
    setStatusMessage(message);
}

void InstallerWindow::applyDiagnostics(const DiagnosticsReport &report)
{
    const bool valid = reportValid_;

    if (frameworkCombo_) {
        const QSignalBlocker blocker(frameworkCombo_);
        const int index = frameworkCombo_->findData(report.requestedFramework);
        if (index >= 0) {
            frameworkCombo_->setCurrentIndex(index);
        }
    }

    if (schemeEdit_) {
        const QString resolved = report.resources.schemeDir.isEmpty()
                                     ? tr("未找到有效的方案源目录，请点击“浏览…”指定")
                                     : report.resources.schemeDir;
        schemeEdit_->setPlaceholderText(tr("自动查找：%1").arg(resolved));
    }
    if (resourcesEdit_) {
        const QString resolved = report.resources.resourcesDir.isEmpty()
                                     ? tr("未找到有效的 Onboard 布局资源，请点击“浏览…”指定")
                                     : report.resources.resourcesDir;
        resourcesEdit_->setPlaceholderText(tr("自动查找：%1").arg(resolved));
    }

    if (checkModel_) {
        checkModel_->clear();
        if (valid) {
            for (const DiagItem &item : report.items) {
                auto *row = new DStandardItem(item.title);
                row->setEditable(false);
                row->setFontSize(DFontSizeManager::T7);
                row->setTextColorRole(DPalette::TextTitle);
                row->setIcon(statusIcon(item.status));
                QString tip = item.detail;
                if (!item.suggestion.isEmpty()) {
                    tip += QStringLiteral("\n") + tr("建议：%1").arg(item.suggestion);
                }
                row->setToolTip(tip);
                row->setData(static_cast<int>(item.status), Qt::UserRole);
                row->setAccessibleText(tr("%1，%2：%3").arg(item.title, diagStatusLabel(item.status),
                                                              singleLine(item.detail)));

                // 右侧结果文字：通过用强调色，提醒/阻塞用警告色，信息用次要文字色。
                auto *statusAction = new DViewItemAction(Qt::AlignRight | Qt::AlignVCenter, QSize(0, 0), QSize(),
                                                         false);
                statusAction->setText(diagStatusLabel(item.status));
                statusAction->setFontSize(DFontSizeManager::T8);
                statusAction->setTextColorRole(statusColorRole(item.status));
                row->setActionList(Qt::RightEdge, DViewItemActionList{statusAction});

                checkModel_->appendRow(row);
            }
        }
    }

    if (valid) {
        checkIcon_->setPixmap(conclusionIcon(true, report.installReady()).pixmap(20, 20));
        if (report.installReady()) {
            checkConclusion_->setForegroundRole(DPalette::TextTitle);
            checkConclusion_->setText(tr("环境满足安装条件"));
        } else {
            checkConclusion_->setForegroundRole(DPalette::TextWarning);
            checkConclusion_->setText(tr("存在 %1 项阻塞，请先处理后再安装").arg(report.blockingCount()));
        }
        if (report.blockingCount() > 0 || report.warningCount() > 0) {
            checkSummary_->setText(tr("通过 %1 · 提醒 %2 · 阻塞 %3")
                                       .arg(report.passCount())
                                       .arg(report.warningCount())
                                       .arg(report.blockingCount()));
        } else {
            checkSummary_->setText(tr("通过 %1 项").arg(report.passCount()));
        }
        QStringList suggestions;
        for (const DiagItem &item : report.items) {
            if (item.suggestion.isEmpty()
                || (item.status != DiagStatus::Blocking && item.status != DiagStatus::Warning)) {
                continue;
            }
            suggestions << tr("• %1：%2").arg(item.title, item.suggestion);
        }
        checkSuggestion_->setText(suggestions.join(QStringLiteral("\n")));
        checkSuggestion_->setVisible(!suggestions.isEmpty());
    } else {
        checkIcon_->setPixmap(conclusionIcon(false, false).pixmap(20, 20));
        checkConclusion_->setForegroundRole(DPalette::TextTips);
        checkConclusion_->setText(tr("检查尚未完成，请点击“重新检查”。"));
        checkSummary_->clear();
        checkSuggestion_->clear();
        checkSuggestion_->setVisible(false);
    }

    {
        const bool onboardValid = valid && report.onboardResourcesValid;
        const QSignalBlocker blocker(onboardCheck_);
        onboardCheck_->setEnabled(onboardValid);
        if (onboardCheckLabel_) {
            onboardCheckLabel_->setEnabled(onboardValid);
        }
        onboardCheck_->setChecked(onboardValid && onboardDesired_);
        const QString onboardTip = onboardValid ? tr("资源目录：%1").arg(report.resources.resourcesDir)
                                                : tr("未找到有效的 Onboard 布局资源");
        onboardCheck_->setToolTip(onboardTip);
        onboardCheck_->setAccessibleDescription(onboardTip);
    }
    installTargets_->setText(tr("安装到当前用户目录"));
    installTargets_->setToolTip(installTargetsText(report));
    updateInstallSummary();
    if (!valid) {
        installHint_->setForegroundRole(DPalette::TextTips);
        installHint_->setText(tr("请先完成环境检查。"));
        installHint_->setVisible(true);
    } else if (!report.installReady()) {
        installHint_->setForegroundRole(DPalette::TextWarning);
        installHint_->setText(tr("存在 %1 项阻塞，请先在“环境检查”页处理。").arg(report.blockingCount()));
        installHint_->setVisible(true);
    } else {
        installHint_->clear();
        installHint_->setVisible(false);
    }

    refreshTransactions(report);
    updateInstallAvailability();
    updateUninstallAvailability();
    updateDiagnosticsText();
}

QString InstallerWindow::installTargetsText(const DiagnosticsReport &report) const
{
    if (report.selectedFramework == FcitxFramework::Unknown) {
        return tr("尚未选定输入法框架，无法确定安装位置。");
    }
    const XdgPaths paths(QProcessEnvironment::systemEnvironment());
    const OnboardAdapter onboard(paths);
    QStringList lines;
    lines << tr("用户 Rime 目录：%1").arg(paths.rimeUserDir(report.selectedFramework));
    lines << tr("fcitx profile：%1").arg(paths.fcitxProfilePath(report.selectedFramework));
    lines << tr("Onboard 布局：%1").arg(onboard.userLayoutsDir());
    lines << tr("系统目录 /usr/share/rime-data 仅被读取，不会修改。");
    return lines.join(QStringLiteral("\n"));
}

QString InstallerWindow::installSummaryText(const InstallOptions &options, const DiagnosticsReport &report) const
{
    QStringList lines;
    const QString frameworkName = report.selectedFramework == FcitxFramework::Unknown
                                      ? tr("自动检测")
                                      : fcitxFrameworkDisplayName(report.selectedFramework);
    if (options.enableSchema) {
        const QString schema = report.manifest.schema.isEmpty() ? QStringLiteral("xiaobai_t9") : report.manifest.schema;
        lines << tr("• 启用方案 %1").arg(schema);
    }
    if (options.configureFcitx && report.selectedFramework != FcitxFramework::Unknown) {
        lines << tr("• 配置 %1 并启用小白 T9").arg(frameworkName);
    }
    if (options.deployRime) {
        lines << tr("• 首次部署 Rime");
    }
    if (options.reloadFcitx) {
        lines << tr("• 重载输入法");
    }
    if (options.installOnboard) {
        lines << tr("• 安装屏幕键盘布局");
    }
    if (options.force) {
        lines << tr("• 覆盖前备份");
    }
    if (lines.isEmpty()) {
        return tr("未选择安装步骤。");
    }
    return lines.join(QStringLiteral("\n"));
}

void InstallerWindow::updateInstallSummary()
{
    if (!installSummary_) {
        return;
    }
    installSummary_->setText(installSummaryText(currentInstallOptions(), report_));
}

void InstallerWindow::refreshTransactions(const DiagnosticsReport &report)
{
    if (!transactionList_ || !transactionModel_) {
        return;
    }
    const QSignalBlocker blocker(transactionList_);
    const QSignalBlocker selectionBlocker(transactionList_->selectionModel());
    transactionModel_->clear();
    if (!reportValid_) {
        transactionList_->setVisible(false);
        if (transactionEmpty_) {
            transactionEmpty_->setVisible(true);
        }
        return;
    }
    QList<TransactionRecord> records = report.installTransactions;
    std::sort(records.begin(), records.end(), [](const TransactionRecord &a, const TransactionRecord &b) {
        if (a.createdAtMs != b.createdAtMs) {
            return a.createdAtMs > b.createdAtMs;
        }
        return a.id > b.id;
    });
    for (const TransactionRecord &record : records) {
        auto *row = new DStandardItem(record.id);
        row->setEditable(false);
        row->setFontSize(DFontSizeManager::T7);
        row->setTextColorRole(DPalette::TextTitle);
        row->setData(record.id, Qt::UserRole);

        const QString timeText = record.createdAtMs > 0
                                     ? QDateTime::fromMSecsSinceEpoch(record.createdAtMs)
                                           .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                     : tr("未知");
        const QString countText = tr("%1 个文件").arg(record.entryCount);
        QString tip = record.id;
        if (!record.paths.isEmpty()) {
            tip += QStringLiteral("\n") + record.paths.join(QStringLiteral("\n"));
        }
        row->setToolTip(tip);
        row->setAccessibleText(tr("%1，%2：%3").arg(record.id, timeText, countText));

        auto *countAction = new DViewItemAction(Qt::AlignRight | Qt::AlignVCenter, QSize(0, 0), QSize(), false);
        countAction->setText(countText);
        countAction->setFontSize(DFontSizeManager::T8);
        countAction->setTextColorRole(DPalette::TextTips);
        row->setActionList(Qt::RightEdge, DViewItemActionList{countAction});

        auto *timeAction = new DViewItemAction(Qt::AlignLeft | Qt::AlignVCenter, QSize(0, 0), QSize(), false);
        timeAction->setText(timeText);
        timeAction->setFontSize(DFontSizeManager::T8);
        timeAction->setTextColorRole(DPalette::TextTips);
        row->setTextActionList(DViewItemActionList{timeAction});
        transactionModel_->appendRow(row);
    }
    if (transactionModel_->rowCount() > 0) {
        const QModelIndex first = transactionModel_->index(0, 0);
        transactionList_->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect);
        transactionList_->scrollTo(first);
    }
    const bool hasTransactions = transactionModel_->rowCount() > 0;
    transactionList_->setVisible(hasTransactions);
    if (transactionEmpty_) {
        transactionEmpty_->setVisible(!hasTransactions);
    }
}

void InstallerWindow::updateInstallAvailability()
{
    if (!installButton_ || !proceedButton_ || !installDepsButton_ || !refreshButton_) {
        return;
    }
    const bool ready = reportValid_ && report_.installReady();
    installButton_->setEnabled(ready && !busy_);
    installButton_->setToolTip(ready ? tr("按当前选项执行安装（会先弹出确认框）")
                                     : tr("环境存在阻塞项或检查未完成，无法安装"));
    proceedButton_->setEnabled(ready && !busy_);
    proceedButton_->setToolTip(ready ? tr("进入安装页") : tr("请先完成环境检查并处理阻塞项"));
    refreshButton_->setEnabled(!busy_);

    const bool hasMissing = reportValid_ && !report_.missingPackages.isEmpty();
    installDepsButton_->setVisible(hasMissing);
    const bool canDeps = hasMissing && report_.dependencyCommandValid && !busy_;
    installDepsButton_->setEnabled(canDeps);
    if (!reportValid_) {
        installDepsButton_->setToolTip(tr("依赖安装需要先完成环境检查"));
    } else if (!hasMissing) {
        installDepsButton_->setToolTip(tr("没有缺失的依赖包"));
    } else if (!report_.dependencyCommandValid) {
        installDepsButton_->setToolTip(tr("无法构造依赖安装命令：%1").arg(report_.dependencyCommandError));
    } else if (report_.dependencyUsesSystemInstaller) {
        installDepsButton_->setToolTip(
            tr("将使用 apt download 下载到临时目录并调用系统软件包安装器安装（无需开发者模式）"));
    } else {
        installDepsButton_->setToolTip(tr("将执行：%1").arg(report_.dependencyCommand.displayString()));
    }
}

void InstallerWindow::updateUninstallAvailability()
{
    if (!uninstallButton_ || !uninstallHint_ || !transactionList_) {
        return;
    }
    const QModelIndex current = transactionList_->currentIndex();
    const bool hasSelection = current.isValid();
    const bool hasTransactions = transactionModel_ && transactionModel_->rowCount() > 0;
    uninstallButton_->setEnabled(hasSelection && !busy_);
    QString hint;
    if (!reportValid_) {
        hint = tr("环境检查尚未完成");
    } else if (!hasTransactions) {
        hint = tr("没有可回滚的安装事务");
    } else if (!hasSelection) {
        hint = tr("选择要回滚的安装事务");
    } else {
        hint = tr("回滚前会先备份当前状态");
    }
    // 空状态由 transactionEmpty_ 在列表区域居中提示；有事务时才在列表下方显示操作说明。
    const bool showList = reportValid_ && hasTransactions;
    transactionList_->setVisible(showList);
    uninstallHint_->setText(hint);
    uninstallHint_->setVisible(showList);
    if (transactionEmpty_) {
        transactionEmpty_->setText(hint);
        transactionEmpty_->setVisible(!showList);
    }
}

// ---------------------------------------------------------------------------
// 日志与状态
// ---------------------------------------------------------------------------

void InstallerWindow::appendLog(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    logText_ += trimmed + QStringLiteral("\n");
    updateDiagnosticsText();
}

void InstallerWindow::updateDiagnosticsText()
{
    if (!diagnosticsText_) {
        return;
    }
    QString text;
    if (reportValid_) {
        text = formatDiagnosticsText(report_);
    } else {
        text = tr("环境检查尚未完成。\n");
    }
    text += QStringLiteral("\n== ") + tr("操作日志") + QStringLiteral(" ==\n");
    text += logText_.isEmpty() ? tr("（本次会话尚无操作）\n") : logText_;
    diagnosticsText_->setPlainText(text);
}

void InstallerWindow::setStatusMessage(const QString &text, bool error)
{
    lastMessage_ = text;
    if (!statusLabel_) {
        return;
    }
    statusLabel_->setText(text);
    statusLabel_->setToolTip(text);
    statusLabel_->setForegroundRole(error ? DPalette::TextWarning : DPalette::TextTips);
    statusLabel_->setAccessibleDescription(error ? tr("失败") : tr("成功或提示"));
}

void InstallerWindow::setBusy(bool busy)
{
    busy_ = busy;
    if (tabBar_) {
        tabBar_->setEnabled(!busy);
    }
    if (stack_) {
        stack_->setEnabled(!busy);
    }
    if (openSettingsButton_) {
        openSettingsButton_->setEnabled(!busy);
    }
    if (busy) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
    } else {
        QApplication::restoreOverrideCursor();
    }
    updateInstallAvailability();
    updateUninstallAvailability();
}

bool InstallerWindow::setPage(int index)
{
    if (!stack_ || !tabBar_ || index < 0 || index >= stack_->count() || index >= tabBar_->count()) {
        return false;
    }
    tabBar_->setCurrentIndex(index);
    stack_->setCurrentIndex(index);
    return true;
}

// ---------------------------------------------------------------------------
// 交互
// ---------------------------------------------------------------------------

void InstallerWindow::onRefreshClicked()
{
    if (busy_) {
        return;
    }
    setStatusMessage(tr("正在检查环境…"));
    refreshDiagnostics();
}

void InstallerWindow::onFrameworkChanged()
{
    if (busy_ || !frameworkCombo_) {
        return;
    }
    options_.framework = frameworkCliValue(frameworkFromCli(frameworkCombo_->currentData().toString()));
    refreshDiagnostics();
}

void InstallerWindow::onSchemeEdited(const QString &text)
{
    if (busy_) {
        return;
    }
    const QString value = text.trimmed();
    if (value == options_.schemeDir) {
        return;
    }
    options_.schemeDir = value;
    refreshDiagnostics();
}

void InstallerWindow::onResourcesEdited(const QString &text)
{
    if (busy_) {
        return;
    }
    const QString value = text.trimmed();
    if (value == options_.resourcesDir) {
        return;
    }
    options_.resourcesDir = value;
    refreshDiagnostics();
}

void InstallerWindow::onBrowseSchemeClicked()
{
    if (busy_) {
        return;
    }
    const QString start = schemeEdit_->text().trimmed().isEmpty()
                              ? (report_.resources.schemeDir.isEmpty() ? QDir::homePath()
                                                                       : report_.resources.schemeDir)
                              : schemeEdit_->text().trimmed();
    DFileDialog dialog(this, tr("选择方案源目录"), start);
    dialog.setFileMode(QFileDialog::Directory);
    dialog.setOption(QFileDialog::ShowDirsOnly, true);
    if (dialog.exec() != QFileDialog::Accepted) {
        return;
    }
    const QStringList selected = dialog.selectedFiles();
    const QString dir = selected.isEmpty() ? QString() : selected.first();
    if (dir.isEmpty()) {
        return;
    }
    {
        const QSignalBlocker blocker(schemeEdit_);
        schemeEdit_->setText(dir);
    }
    options_.schemeDir = dir;
    refreshDiagnostics();
}

void InstallerWindow::onBrowseResourcesClicked()
{
    if (busy_) {
        return;
    }
    const QString start = resourcesEdit_->text().trimmed().isEmpty()
                              ? (report_.resources.resourcesDir.isEmpty() ? QDir::homePath()
                                                                          : report_.resources.resourcesDir)
                              : resourcesEdit_->text().trimmed();
    DFileDialog dialog(this, tr("选择 Onboard 布局资源目录"), start);
    dialog.setFileMode(QFileDialog::Directory);
    dialog.setOption(QFileDialog::ShowDirsOnly, true);
    if (dialog.exec() != QFileDialog::Accepted) {
        return;
    }
    const QStringList selected = dialog.selectedFiles();
    const QString dir = selected.isEmpty() ? QString() : selected.first();
    if (dir.isEmpty()) {
        return;
    }
    {
        const QSignalBlocker blocker(resourcesEdit_);
        resourcesEdit_->setText(dir);
    }
    options_.resourcesDir = dir;
    refreshDiagnostics();
}

void InstallerWindow::onCopyDiagnosticsClicked()
{
    QApplication::clipboard()->setText(currentDiagnosticsText());
    setStatusMessage(tr("已复制诊断信息到剪贴板。"));
}

void InstallerWindow::onOpenSettingsClicked()
{
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString program = Executables::find(t9::app_identity::settingsExecutableName(), env);
    if (program.isEmpty()) {
        const QString candidate = QDir(options_.appDir).filePath(t9::app_identity::settingsExecutableName());
        if (QFileInfo(candidate).isExecutable()) {
            program = candidate;
        }
    }
    if (program.isEmpty()) {
        setStatusMessage(tr("未找到 t9-settings 控制中心，请先构建或安装控制中心。"), true);
        return;
    }
    if (!QProcess::startDetached(program, QStringList())) {
        setStatusMessage(tr("启动控制中心失败：%1").arg(program), true);
        return;
    }
    setStatusMessage(tr("已打开控制中心。"));
}

void InstallerWindow::onInstallDepsClicked()
{
    if (busy_) {
        return;
    }
    refreshDiagnostics();
    if (!reportValid_) {
        return;
    }
    if (report_.missingPackages.isEmpty()) {
        setStatusMessage(tr("没有缺失的依赖包。"));
        return;
    }
    if (!report_.dependencyCommandValid) {
        setStatusMessage(tr("无法构造依赖安装命令：%1").arg(report_.dependencyCommandError), true);
        return;
    }

    if (report_.dependencyUsesSystemInstaller) {
        const QString question = tr("将把以下依赖包下载到临时目录并调用系统软件包安装器批量安装：\n%1\n\n"
                                    "该方式无需开发者模式或管理员授权，是否继续？")
                                     .arg(report_.missingPackages.join(QStringLiteral("、")));
        if (!confirmAction(this, tr("安装缺失依赖"), question, tr("继续安装"), false)) {
            return;
        }
        setBusy(true);
        setStatusMessage(tr("正在下载缺失依赖包…"));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        const LocalPackageInstallResult local =
                DependencyInstaller::installWithSystemPackageInstaller(
                        report_.environment, report_.missingPackages,
                        QProcessEnvironment::systemEnvironment());
        setBusy(false);

        QString log = tr("== 安装缺失依赖（apt download + 系统软件包安装器）==\n");
        log += tr("缺失依赖：%1\n").arg(report_.missingPackages.join(QStringLiteral("、")));
        if (!local.downloadDirectory.isEmpty()) {
            log += tr("下载目录：%1\n").arg(local.downloadDirectory);
        }
        if (local.resolveCommand.isValid()) {
            log += tr("解析命令：%1\n").arg(local.resolveCommand.displayString());
        }
        if (local.downloadCommand.isValid()) {
            log += tr("下载命令：%1\n").arg(local.downloadCommand.displayString());
        }
        if (local.installerCommand.isValid()) {
            log += tr("安装器命令：%1\n").arg(local.installerCommand.displayString());
        }
        const QString resolveOut = local.resolveProcess.stdoutText().trimmed();
        const QString resolveErr = local.resolveProcess.stderrText().trimmed();
        if (!resolveOut.isEmpty()) {
            log += tr("解析输出：\n%1\n").arg(resolveOut);
        }
        if (!resolveErr.isEmpty()) {
            log += tr("解析错误：\n%1\n").arg(resolveErr);
        }
        const QString downloadOut = local.downloadProcess.stdoutText().trimmed();
        const QString downloadErr = local.downloadProcess.stderrText().trimmed();
        if (!downloadOut.isEmpty()) {
            log += tr("下载输出：\n%1\n").arg(downloadOut);
        }
        if (!downloadErr.isEmpty()) {
            log += tr("下载错误：\n%1\n").arg(downloadErr);
        }
        log += local.ok ? tr("结果：%1\n").arg(local.detail)
                        : tr("结果：失败：%1\n").arg(local.error);
        appendLog(log);

        refreshDiagnostics();
        setPage(3);
        if (local.ok) {
            setStatusMessage(tr("已启动系统软件包安装器，请在安装器中确认安装。"));
            showNotice(this, tr("已启动软件包安装器"),
                       tr("依赖包已下载到临时目录，请在系统软件包安装器中完成安装后重新检查环境。"),
                       false);
        } else {
            setStatusMessage(tr("依赖安装失败：%1").arg(local.error), true);
            showNotice(this, tr("依赖安装失败"), tr("请查看“诊断日志”页了解详情。"), true);
        }
        return;
    }

    const QString question = tr("将安装缺失的依赖包：\n%1\n\n需要管理员授权，是否继续？")
                                 .arg(report_.missingPackages.join(QStringLiteral("、")));
    if (!confirmAction(this, tr("安装缺失依赖"), question, tr("继续安装"), false)) {
        return;
    }

    setBusy(true);
    setStatusMessage(tr("正在安装缺失依赖…"));
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const ProcessResult result = Process::run(report_.dependencyCommand, 600000);
    setBusy(false);

    QString log = tr("== 安装缺失依赖 ==\n命令：%1\n退出码：%2\n")
                      .arg(report_.dependencyCommand.displayString())
                      .arg(result.exitCode);
    if (!result.started) {
        log += result.errorString.isEmpty() ? tr("启动失败。\n") : tr("启动失败：%1\n").arg(result.errorString);
    } else if (result.timedOut) {
        log += tr("执行超时（600 秒）。\n");
    }
    if (!result.stdoutText().trimmed().isEmpty()) {
        log += tr("标准输出：\n%1\n").arg(result.stdoutText().trimmed());
    }
    if (!result.stderrText().trimmed().isEmpty()) {
        log += tr("标准错误：\n%1\n").arg(result.stderrText().trimmed());
    }
    appendLog(log);

    refreshDiagnostics();
    setPage(3);
    if (result.success()) {
        setStatusMessage(tr("缺失依赖安装完成，请重新检查环境后继续安装。"));
        showNotice(this, tr("依赖安装完成"), tr("请重新检查环境后继续安装。"), false);
    } else {
        setStatusMessage(tr("依赖安装失败：%1").arg(result.summary()), true);
        showNotice(this, tr("依赖安装失败"), tr("请查看“诊断日志”页了解详情。"), true);
    }
}

void InstallerWindow::onInstallClicked()
{
    if (busy_) {
        return;
    }

    DiagnosticsReport fresh;
    QString error;
    if (!runDiagnostics(&fresh, &error)) {
        setStatusMessage(tr("环境检查失败：%1").arg(error), true);
        return;
    }
    reportValid_ = true;
    report_ = fresh;
    applyDiagnostics(report_);
    if (!report_.installReady()) {
        setStatusMessage(tr("环境检查存在 %1 项阻塞，无法安装；请先在“环境检查”页处理。").arg(report_.blockingCount()),
                         true);
        setPage(0);
        return;
    }

    const InstallOptions installOptions = currentInstallOptions();
    InstallRequest request;
    if (!buildInstallRequest(report_, installOptions, &request, &error)) {
        setStatusMessage(tr("无法开始安装：%1").arg(error), true);
        return;
    }

    const XdgPaths paths(QProcessEnvironment::systemEnvironment());
    const QString question = tr("将按当前选项完成安装：\n%1\n\n目标目录：%2\n\n不会修改 /usr/share/rime-data。")
                                 .arg(installSummaryText(installOptions, report_),
                                      paths.rimeUserDir(report_.selectedFramework));
    if (!confirmAction(this, tr("确认安装"), question, tr("开始安装"), false)) {
        return;
    }

    setBusy(true);
    setStatusMessage(tr("正在安装…"));
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    InstallService service(paths);
    const InstallResult result = service.install(request);
    setBusy(false);

    const QString log = formatInstallLog(request, result);
    appendLog(log);
    refreshDiagnostics();
    setPage(3);

    if (result.ok) {
        setStatusMessage(tr("安装完成：事务 %1。").arg(result.transactionId));
        showNotice(this, tr("安装完成"),
                   tr("事务 %1 已提交。\n可在控制中心继续设置小白 T9。").arg(result.transactionId), false);
    } else {
        setStatusMessage(tr("安装失败：%1").arg(result.error.isEmpty() ? tr("未知错误") : result.error), true);
        showNotice(this, tr("安装失败"), tr("请查看“诊断日志”页了解详情。"), true);
    }
}

void InstallerWindow::onUninstallClicked()
{
    if (busy_) {
        return;
    }
    const QModelIndex current = transactionList_ ? transactionList_->currentIndex() : QModelIndex();
    if (!current.isValid()) {
        setStatusMessage(tr("请先选择要恢复的安装事务。"), true);
        return;
    }
    const QString transactionId = current.data(Qt::UserRole).toString();
    if (transactionId.isEmpty()) {
        setStatusMessage(tr("所选事务缺少有效 ID。"), true);
        return;
    }
    const QString question = tr("确认回滚事务 %1？\n将删除新增文件并恢复被覆盖文件。").arg(transactionId);
    if (!confirmAction(this, tr("确认卸载与回滚"), question, tr("卸载并回滚"), true)) {
        return;
    }

    setBusy(true);
    setStatusMessage(tr("正在回滚…"));
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    InstallService service(XdgPaths(QProcessEnvironment::systemEnvironment()));
    const UninstallResult result = service.uninstall(transactionId, true, true);
    setBusy(false);

    QString log = formatUninstallResultText(result);
    if (!result.error.isEmpty()) {
        log += tr("\n错误信息：%1").arg(result.error);
    }
    appendLog(log);
    refreshDiagnostics();
    setPage(3);

    if (result.ok) {
        setStatusMessage(tr("卸载/回滚完成：已恢复 %1 个事务。").arg(result.transactionsRestored));
        showNotice(this, tr("卸载/回滚完成"), tr("已恢复 %1 个事务。").arg(result.transactionsRestored), false);
    } else {
        setStatusMessage(tr("卸载/回滚失败：%1").arg(result.error.isEmpty() ? tr("未知错误") : result.error), true);
        showNotice(this, tr("卸载/回滚失败"), tr("请查看“诊断日志”页了解详情。"), true);
    }
}

} // namespace installer
} // namespace t9
