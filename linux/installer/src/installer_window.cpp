// SPDX-License-Identifier: MIT
// 小白 T9 一键部署安装工具 — 主窗口实现。
//
// 设计约定：
// - 所有写入都经由 InstallService（事务 + 回滚）完成；本文件只调用 installer_core 与
//   libt9linux 公共 API，绝不直接操作文件系统，也绝不触碰 /usr/share/rime-data。
// - 兼容 DTK5/Qt5 与 DTK6/Qt6：仅使用 Qt Widgets 与 Dtk::Widget::DMainWindow 公共 API。

#include "installer_window.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPalette>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <DTitlebar>

#include <algorithm>
#include <exception>

#include "t9linux/install_service.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/process.h"
#include "t9linux/xdg_paths.h"

namespace t9 {
namespace installer {

namespace {

/// 兼容 Qt5/Qt6 的布尔文案。
QString yesNoText(bool value)
{
    return value ? QStringLiteral("是") : QStringLiteral("否");
}

/// 根据当前调色板判断是否深色主题，用于选择可读的状态颜色。
bool isDarkPalette(const QPalette &palette)
{
    return palette.color(QPalette::Base).lightness() < 128;
}

QColor statusColor(DiagStatus status, bool dark)
{
    switch (status) {
    case DiagStatus::Pass:
        return dark ? QColor(0x6f, 0xcf, 0x7f) : QColor(0x1a, 0x7f, 0x37);
    case DiagStatus::Warning:
        return dark ? QColor(0xf0, 0xb8, 0x49) : QColor(0x9a, 0x67, 0x00);
    case DiagStatus::Blocking:
        return dark ? QColor(0xff, 0x7b, 0x72) : QColor(0xc6, 0x28, 0x28);
    case DiagStatus::Info:
        break;
    }
    return dark ? QColor(0x9e, 0xc4, 0xf0) : QColor(0x3a, 0x5f, 0x8a);
}

QColor errorTextColor(const QPalette &palette)
{
    return isDarkPalette(palette) ? QColor(0xff, 0x7b, 0x72) : QColor(0xc6, 0x28, 0x28);
}

QColor okTextColor(const QPalette &palette)
{
    return isDarkPalette(palette) ? QColor(0x6f, 0xcf, 0x7f) : QColor(0x1a, 0x7f, 0x37);
}

QLabel *makeCaption(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(QStringLiteral("font-weight: 600;"));
    label->setAlignment(Qt::AlignRight | Qt::AlignTop);
    return label;
}

QLabel *makeValueLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

/// 安装目标路径摘要（供安装选项页与确认框展示）。
QString installTargetsText(const DiagnosticsReport &report)
{
    if (report.selectedFramework == FcitxFramework::Unknown) {
        return QStringLiteral("尚未选定输入法框架，无法确定目标目录。");
    }
    const XdgPaths paths(QProcessEnvironment::systemEnvironment());
    const OnboardAdapter onboard(paths);
    QStringList lines;
    lines << QStringLiteral("用户 Rime 目录：%1（方案文件、default.custom.yaml 与部署产物）")
                 .arg(paths.rimeUserDir(report.selectedFramework));
    lines << QStringLiteral("fcitx profile：%1（仅当勾选“配置 fcitx 用户 profile”）")
                 .arg(paths.fcitxProfilePath(report.selectedFramework));
    lines << QStringLiteral("Onboard 用户布局：%1/xiaobai-t9.onboard、xiaobai-t9.svg（仅当勾选 Onboard 选项）")
                 .arg(onboard.userLayoutsDir());
    lines << QStringLiteral("系统目录：/usr/share/rime-data 仅被读取，绝不修改");
    return lines.join(QStringLiteral("\n"));
}

} // namespace

InstallerWindow::InstallerWindow(const InstallerWindowOptions &options, QWidget *parent)
    : Dtk::Widget::DMainWindow(parent)
    , options_(options)
{
    if (options_.appDir.isEmpty() && QCoreApplication::instance()) {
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

InstallerWindow::~InstallerWindow() = default;

void InstallerWindow::buildUi()
{
    setWindowTitle(QStringLiteral("小白 T9 一键部署安装工具"));
    setMinimumSize(900, 640);
    resize(940, 760);

    if (titlebar()) {
        titlebar()->setTitle(QStringLiteral("小白 T9 一键部署安装工具"));
        const QIcon icon = QIcon::fromTheme(QStringLiteral("input-keyboard"));
        if (!icon.isNull()) {
            titlebar()->setIcon(icon);
        }
    }

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("installerCentral"));
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- 顶部横幅 ----
    auto *banner = new QFrame(central);
    banner->setObjectName(QStringLiteral("banner"));
    auto *bannerLayout = new QVBoxLayout(banner);
    bannerLayout->setContentsMargins(28, 18, 28, 16);
    bannerLayout->setSpacing(4);

    auto *bannerTitle = new QLabel(QStringLiteral("小白 T9 一键部署安装工具"), banner);
    bannerTitle->setObjectName(QStringLiteral("bannerTitle"));
    auto *bannerSubtitle = new QLabel(
        QStringLiteral("Rime 方案 + Onboard 屏幕键盘布局 · 仅写入当前用户目录 · 事务备份与回滚 · 不修改 /usr/share/rime-data"),
        banner);
    bannerSubtitle->setObjectName(QStringLiteral("bannerSubtitle"));
    bannerSubtitle->setWordWrap(true);
    auto *bannerHint = new QLabel(
        QStringLiteral("已验证环境：Deepin 25（DTK6/Qt6 + fcitx5）。DTK5/Qt5 与 fcitx4 仅保留代码级兼容设计，尚未真机验证。"),
        banner);
    bannerHint->setObjectName(QStringLiteral("bannerHint"));
    bannerHint->setWordWrap(true);

    bannerLayout->addWidget(bannerTitle);
    bannerLayout->addWidget(bannerSubtitle);
    bannerLayout->addWidget(bannerHint);
    root->addWidget(banner);

    // ---- 页签 ----
    tabs_ = new QTabWidget(central);
    tabs_->setObjectName(QStringLiteral("mainTabs"));
    tabs_->addTab(createCheckPage(), QStringLiteral("环境检查"));
    tabs_->addTab(createInstallPage(), QStringLiteral("安装选项"));
    tabs_->addTab(createUninstallPage(), QStringLiteral("卸载 / 回滚"));
    tabs_->addTab(createDiagnosticsPage(), QStringLiteral("诊断与日志"));
    root->addWidget(tabs_, 1);

    // ---- 底部状态栏 ----
    auto *footer = new QFrame(central);
    footer->setObjectName(QStringLiteral("footer"));
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(24, 10, 24, 12);
    footerLayout->setSpacing(12);

    statusLabel_ = new QLabel(footer);
    statusLabel_->setObjectName(QStringLiteral("statusLabel"));
    statusLabel_->setWordWrap(true);
    statusLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    openSettingsButton_ = new QPushButton(QStringLiteral("打开控制中心"), footer);
    openSettingsButton_->setToolTip(
        QStringLiteral("启动 t9-settings 控制中心；安装完成后可在其中启动 Onboard T9 屏幕键盘"));
    connect(openSettingsButton_, &QPushButton::clicked, this, &InstallerWindow::onOpenSettingsClicked);

    footerLayout->addWidget(statusLabel_, 1);
    footerLayout->addWidget(openSettingsButton_, 0, Qt::AlignVCenter);
    root->addWidget(footer);

    setCentralWidget(central);

    setStyleSheet(QStringLiteral(R"(
#banner {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #1b4f8a, stop:1 #2b6cb0);
}
#bannerTitle {
    color: #ffffff;
    font-size: 21px;
    font-weight: 600;
}
#bannerSubtitle {
    color: #e8f1fb;
    font-size: 13px;
}
#bannerHint {
    color: #c9ddf5;
    font-size: 12px;
}
#pageTitle {
    font-size: 16px;
    font-weight: 600;
}
#pageDesc {
    font-size: 12px;
}
#footer {
    border-top: 1px solid rgba(127, 127, 127, 70);
}
#primaryButton {
    background: #2b6cb0;
    color: #ffffff;
    border: none;
    border-radius: 6px;
    padding: 8px 22px;
    font-weight: 600;
}
#primaryButton:hover {
    background: #2c5f9e;
}
#primaryButton:pressed {
    background: #1b4f8a;
}
#primaryButton:disabled {
    background: rgba(127, 127, 127, 90);
    color: rgba(255, 255, 255, 170);
}
)"));
}

QWidget *InstallerWindow::createCheckPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("环境检查"), page);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *desc = new QLabel(
        QStringLiteral("以下检查全部为只读：识别 fcitx4/fcitx5 框架、Rime 数据与 Lua 插件、Onboard 布局资源、现有安装事务与缺失依赖。"
                       "全部阻塞项解决后才能开始安装；提醒项不影响安装。"),
        page);
    desc->setObjectName(QStringLiteral("pageDesc"));
    desc->setWordWrap(true);

    checkConclusion_ = new QLabel(page);
    checkConclusion_->setWordWrap(true);

    checkTree_ = new QTreeWidget(page);
    checkTree_->setColumnCount(3);
    checkTree_->setHeaderLabels({QStringLiteral("状态"), QStringLiteral("检查项"), QStringLiteral("详情与建议")});
    checkTree_->setRootIsDecorated(false);
    checkTree_->setAlternatingRowColors(true);
    checkTree_->setWordWrap(true);
    checkTree_->setUniformRowHeights(false);
    checkTree_->setSelectionMode(QAbstractItemView::NoSelection);
    checkTree_->setFocusPolicy(Qt::NoFocus);
    checkTree_->setTextElideMode(Qt::ElideNone);
    checkTree_->header()->setStretchLastSection(true);
    checkTree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    checkTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(6);
    checkSummary_ = makeValueLabel(page);
    checkFramework_ = makeValueLabel(page);
    checkScheme_ = makeValueLabel(page);
    checkResources_ = makeValueLabel(page);
    checkDeps_ = makeValueLabel(page);
    grid->addWidget(makeCaption(QStringLiteral("检查结果"), page), 0, 0);
    grid->addWidget(checkSummary_, 0, 1);
    grid->addWidget(makeCaption(QStringLiteral("选定框架"), page), 1, 0);
    grid->addWidget(checkFramework_, 1, 1);
    grid->addWidget(makeCaption(QStringLiteral("方案源"), page), 2, 0);
    grid->addWidget(checkScheme_, 2, 1);
    grid->addWidget(makeCaption(QStringLiteral("Onboard 资源"), page), 3, 0);
    grid->addWidget(checkResources_, 3, 1);
    grid->addWidget(makeCaption(QStringLiteral("缺失依赖"), page), 4, 0);
    grid->addWidget(checkDeps_, 4, 1);
    grid->setColumnStretch(1, 1);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(12);
    auto *hint = new QLabel(QStringLiteral("检查不修改任何文件；切换框架或指定目录后可随时重新检查。"), page);
    hint->setWordWrap(true);
    refreshButton_ = new QPushButton(QStringLiteral("重新检查"), page);
    connect(refreshButton_, &QPushButton::clicked, this, &InstallerWindow::onRefreshClicked);
    buttonRow->addWidget(hint, 1);
    buttonRow->addWidget(refreshButton_, 0, Qt::AlignVCenter);

    layout->addWidget(title);
    layout->addWidget(desc);
    layout->addWidget(checkConclusion_);
    layout->addWidget(checkTree_, 1);
    layout->addLayout(grid);
    layout->addLayout(buttonRow);
    return page;
}

QWidget *InstallerWindow::createInstallPage()
{
    // 安装页内容较高：放入无边框滚动区，窗口较矮时滚动而不是压缩控件。
    auto *page = new QWidget(this);
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    auto *scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("installScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("installContent"));
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(24, 6, 24, 4);
    layout->setSpacing(3);
    scroll->setWidget(content);
    pageLayout->addWidget(scroll);

    auto *title = new QLabel(QStringLiteral("安装选项"), content);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *desc = new QLabel(
        QStringLiteral("安装仅写入当前用户目录（Rime、fcitx profile、onboard/layouts），先备份、失败自动回滚；绝不修改 /usr/share/rime-data。"),
        content);
    desc->setObjectName(QStringLiteral("pageDesc"));
    desc->setWordWrap(true);

    auto *form = new QGridLayout();
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(4);

    frameworkCombo_ = new QComboBox(content);
    frameworkCombo_->addItem(QStringLiteral("自动选择（推荐）"), QStringLiteral("auto"));
    frameworkCombo_->addItem(QStringLiteral("Fcitx 5（fcitx5）"), QStringLiteral("fcitx5"));
    frameworkCombo_->addItem(QStringLiteral("Fcitx 4（fcitx4，未验证）"), QStringLiteral("fcitx4"));
    connect(frameworkCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { onFrameworkChanged(); });
    form->addWidget(makeCaption(QStringLiteral("输入法框架"), page), 0, 0);
    form->addWidget(frameworkCombo_, 0, 1, 1, 2);

    schemeEdit_ = new QLineEdit(content);
    schemeEdit_->setClearButtonEnabled(true);
    connect(schemeEdit_, &QLineEdit::editingFinished, this, &InstallerWindow::onSchemeEdited);
    auto *schemeBrowse = new QPushButton(QStringLiteral("浏览…"), page);
    connect(schemeBrowse, &QPushButton::clicked, this, &InstallerWindow::onBrowseSchemeClicked);
    form->addWidget(makeCaption(QStringLiteral("方案源目录"), page), 1, 0);
    form->addWidget(schemeEdit_, 1, 1);
    form->addWidget(schemeBrowse, 1, 2);

    resourcesEdit_ = new QLineEdit(content);
    resourcesEdit_->setClearButtonEnabled(true);
    connect(resourcesEdit_, &QLineEdit::editingFinished, this, &InstallerWindow::onResourcesEdited);
    auto *resourcesBrowse = new QPushButton(QStringLiteral("浏览…"), page);
    connect(resourcesBrowse, &QPushButton::clicked, this, &InstallerWindow::onBrowseResourcesClicked);
    form->addWidget(makeCaption(QStringLiteral("Onboard 资源"), page), 2, 0);
    form->addWidget(resourcesEdit_, 2, 1);
    form->addWidget(resourcesBrowse, 2, 2);
    form->setColumnStretch(1, 1);

    auto *group = new QGroupBox(QStringLiteral("安装动作"), page);
    auto *groupLayout = new QVBoxLayout(group);
    groupLayout->setContentsMargins(12, 8, 12, 6);
    groupLayout->setSpacing(2);
    enableSchemaCheck_ = new QCheckBox(
        QStringLiteral("启用 Rime 方案（合并用户目录 default.custom.yaml 的 patch/schema_list/+，不改系统默认配置）"), group);
    configureFcitxCheck_ = new QCheckBox(
        QStringLiteral("配置 fcitx 用户 profile（将 Rime 设为当前输入法，自动适配 fcitx5 与 fcitx4 的目录与格式）"), group);
    deployCheck_ = new QCheckBox(
        QStringLiteral("执行 rime_deployer 部署（rime_deployer --build <用户目录> <共享目录>）"), group);
    reloadCheck_ = new QCheckBox(
        QStringLiteral("部署后重载输入法（fcitx5-remote -r / fcitx-remote -r）"), group);
    onboardCheck_ = new QCheckBox(
        QStringLiteral("安装 Onboard T9 屏幕键盘布局（写入 $XDG_DATA_HOME/onboard/layouts/xiaobai-t9.onboard 与 .svg）"), group);
    forceCheck_ = new QCheckBox(QStringLiteral("覆盖安装（已安装时允许更新；冲突文件先备份到事务中）"), group);
    enableSchemaCheck_->setChecked(true);
    configureFcitxCheck_->setChecked(true);
    deployCheck_->setChecked(true);
    reloadCheck_->setChecked(true);
    onboardCheck_->setChecked(true);
    forceCheck_->setChecked(false);
    connect(onboardCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (onboardCheck_->isEnabled()) {
            onboardDesired_ = checked;
        }
    });
    groupLayout->addWidget(enableSchemaCheck_);
    groupLayout->addWidget(configureFcitxCheck_);
    groupLayout->addWidget(deployCheck_);
    groupLayout->addWidget(reloadCheck_);
    groupLayout->addWidget(onboardCheck_);
    groupLayout->addWidget(forceCheck_);

    installTargets_ = new QLabel(content);
    installTargets_->setObjectName(QStringLiteral("targetsLabel"));
    installTargets_->setWordWrap(true);
    installTargets_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    installTargets_->setStyleSheet(QStringLiteral("padding: 6px 8px; border-radius: 6px; background: rgba(127, 127, 127, 24);"));

    installHint_ = new QLabel(content);
    installHint_->setWordWrap(true);

    installButton_ = new QPushButton(QStringLiteral("开始一键部署"), page);
    installButton_->setObjectName(QStringLiteral("primaryButton"));
    installButton_->setDefault(true);
    installButton_->setMinimumHeight(38);
    connect(installButton_, &QPushButton::clicked, this, &InstallerWindow::onInstallClicked);

    installDepsButton_ = new QPushButton(QStringLiteral("安装缺失依赖…"), page);
    connect(installDepsButton_, &QPushButton::clicked, this, &InstallerWindow::onInstallDepsClicked);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(12);
    buttonRow->addWidget(installDepsButton_, 0, Qt::AlignVCenter);
    buttonRow->addStretch(1);
    buttonRow->addWidget(installButton_, 0, Qt::AlignVCenter);

    layout->addWidget(title);
    layout->addWidget(desc);
    layout->addLayout(form);
    layout->addWidget(group);
    layout->addWidget(installTargets_);
    layout->addWidget(installHint_);
    layout->addStretch(1);
    layout->addLayout(buttonRow);
    return page;
}

QWidget *InstallerWindow::createUninstallPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("卸载 / 回滚"), page);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *desc = new QLabel(
        QStringLiteral("选择一个已提交的安装事务（标签 t9linux-install）进行恢复。回滚前会为当前状态创建备份事务，恢复后可重新安装。"),
        page);
    desc->setObjectName(QStringLiteral("pageDesc"));
    desc->setWordWrap(true);

    transactionTree_ = new QTreeWidget(page);
    transactionTree_->setColumnCount(4);
    transactionTree_->setHeaderLabels({QStringLiteral("事务 ID"), QStringLiteral("提交时间"),
                                       QStringLiteral("路径数"), QStringLiteral("涉及路径")});
    transactionTree_->setRootIsDecorated(false);
    transactionTree_->setAlternatingRowColors(true);
    transactionTree_->setSelectionMode(QAbstractItemView::SingleSelection);
    transactionTree_->setTextElideMode(Qt::ElideMiddle);
    transactionTree_->header()->setStretchLastSection(true);
    transactionTree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    transactionTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    transactionTree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    connect(transactionTree_, &QTreeWidget::itemSelectionChanged, this,
            [this]() { updateUninstallAvailability(); });

    uninstallHint_ = new QLabel(page);
    uninstallHint_->setWordWrap(true);

    uninstallButton_ = new QPushButton(QStringLiteral("卸载并回滚所选事务"), page);
    connect(uninstallButton_, &QPushButton::clicked, this, &InstallerWindow::onUninstallClicked);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->addStretch(1);
    buttonRow->addWidget(uninstallButton_, 0, Qt::AlignVCenter);

    layout->addWidget(title);
    layout->addWidget(desc);
    layout->addWidget(transactionTree_, 1);
    layout->addWidget(uninstallHint_);
    layout->addLayout(buttonRow);
    return page;
}

QWidget *InstallerWindow::createDiagnosticsPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("诊断与日志"), page);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *desc = new QLabel(
        QStringLiteral("环境检查明细与本次会话操作日志，可一键复制用于问题反馈。日志中的路径与命令均已做展示用引用。"),
        page);
    desc->setObjectName(QStringLiteral("pageDesc"));
    desc->setWordWrap(true);

    diagnosticsText_ = new QPlainTextEdit(page);
    diagnosticsText_->setReadOnly(true);
    diagnosticsText_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(10);
    diagnosticsText_->setFont(mono);

    copyDiagnosticsButton_ = new QPushButton(QStringLiteral("复制诊断信息"), page);
    connect(copyDiagnosticsButton_, &QPushButton::clicked, this, &InstallerWindow::onCopyDiagnosticsClicked);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->addStretch(1);
    buttonRow->addWidget(copyDiagnosticsButton_, 0, Qt::AlignVCenter);

    layout->addWidget(title);
    layout->addWidget(desc);
    layout->addWidget(diagnosticsText_, 1);
    layout->addLayout(buttonRow);
    return page;
}

// ---------------------------------------------------------------------------
// 状态刷新
// ---------------------------------------------------------------------------

void InstallerWindow::applyDiagnostics(const DiagnosticsReport &report)
{
    const bool valid = reportValid_;
    const bool dark = isDarkPalette(checkTree_->palette());

    // 框架下拉框与请求保持一致（不触发额外检查）。
    if (frameworkCombo_) {
        const QSignalBlocker blocker(frameworkCombo_);
        const int index = frameworkCombo_->findData(report.requestedFramework);
        if (index >= 0) {
            frameworkCombo_->setCurrentIndex(index);
        }
    }

    // 占位提示显示自动解析到的路径。
    if (schemeEdit_) {
        const QString resolved = report.resources.schemeDir.isEmpty()
            ? QStringLiteral("未找到有效的方案源目录（请点击“浏览…”指定）")
            : report.resources.schemeDir;
        schemeEdit_->setPlaceholderText(QStringLiteral("自动查找：") + resolved);
    }
    if (resourcesEdit_) {
        const QString resolved = report.resources.resourcesDir.isEmpty()
            ? QStringLiteral("未找到有效的 Onboard 布局资源（请点击“浏览…”指定）")
            : report.resources.resourcesDir;
        resourcesEdit_->setPlaceholderText(QStringLiteral("自动查找：") + resolved);
    }

    // ---- 环境检查页 ----
    checkTree_->clear();
    if (valid) {
        for (const DiagItem &item : report.items) {
            auto *row = new QTreeWidgetItem(checkTree_);
            row->setText(0, QStringLiteral("● ") + diagStatusLabel(item.status));
            row->setForeground(0, QBrush(statusColor(item.status, dark)));
            row->setText(1, item.category + QStringLiteral(" · ") + item.title);
            QString detail = item.detail;
            if (!item.suggestion.isEmpty()) {
                detail += QStringLiteral("\n建议：") + item.suggestion;
            }
            row->setText(2, detail);
            row->setToolTip(0, diagStatusLabel(item.status));
            row->setToolTip(1, item.title);
            row->setToolTip(2, detail);
            row->setData(0, Qt::UserRole, static_cast<int>(item.status));
        }
    }

    if (!valid) {
        checkConclusion_->setText(QStringLiteral("环境检查尚未完成或执行失败，请点击“重新检查”。"));
        checkConclusion_->setStyleSheet(QString());
        checkSummary_->setText(QStringLiteral("—"));
        checkFramework_->setText(QStringLiteral("—"));
        checkScheme_->setText(QStringLiteral("—"));
        checkResources_->setText(QStringLiteral("—"));
        checkDeps_->setText(QStringLiteral("—"));
    } else {
        checkSummary_->setText(QStringLiteral("共 %1 项：通过 %2 项 · 提醒 %3 项 · 阻塞 %4 项 · 信息 %5 项")
                                   .arg(report.items.size())
                                   .arg(report.passCount())
                                   .arg(report.warningCount())
                                   .arg(report.blockingCount())
                                   .arg(report.infoCount()));
        if (report.installReady()) {
            checkConclusion_->setText(QStringLiteral("● 环境满足安装条件：可以进入“安装选项”页开始一键部署。"));
            checkConclusion_->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(okTextColor(checkConclusion_->palette()).name()));
        } else {
            checkConclusion_->setText(
                QStringLiteral("● 存在 %1 项阻塞，请先按“详情与建议”处理后再重新检查：%2")
                    .arg(report.blockingCount())
                    .arg(report.blockingMessages().join(QStringLiteral("；"))));
            checkConclusion_->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(errorTextColor(checkConclusion_->palette()).name()));
        }

        if (report.selectedFramework == FcitxFramework::Unknown) {
            checkFramework_->setText(QStringLiteral("未检测到可用的 fcitx 框架（请求：%1）").arg(report.requestedFramework));
        } else {
            checkFramework_->setText(QStringLiteral("%1（请求：%2；仅 %3 为已验证环境）")
                                         .arg(fcitxFrameworkDisplayName(report.selectedFramework), report.requestedFramework,
                                              QStringLiteral("fcitx5 + Deepin 25")));
        }

        if (report.schemeValid) {
            QString text = QStringLiteral("%1（manifest：%2 %3，schema：%4")
                               .arg(report.resources.schemeDir, report.manifest.name, report.manifest.version,
                                    report.manifest.schema);
            if (!report.manifest.files.isEmpty()) {
                text += QStringLiteral("，清单 %1 个文件").arg(report.manifest.files.size());
            }
            text += QStringLiteral("）");
            checkScheme_->setText(text);
        } else {
            checkScheme_->setText(report.resources.schemeError.isEmpty()
                                      ? QStringLiteral("未找到有效的方案源目录")
                                      : report.resources.schemeError);
        }

        if (report.onboardResourcesValid) {
            checkResources_->setText(QStringLiteral("%1（xiaobai-t9.onboard + xiaobai-t9.svg）").arg(report.resources.resourcesDir));
        } else {
            checkResources_->setText(report.resources.resourcesError.isEmpty()
                                         ? QStringLiteral("未找到有效的 Onboard 布局资源（可选组件：不勾选 Onboard 选项仍可安装）")
                                         : report.resources.resourcesError);
        }

        if (report.missingPackages.isEmpty()) {
            checkDeps_->setText(QStringLiteral("无（依赖检查通过）"));
        } else {
            QString text = report.missingPackages.join(QStringLiteral("、"));
            if (report.dependencyCommandValid) {
                text += QStringLiteral("（可点击“安装缺失依赖…”通过 pkexec 安装）");
            } else {
                text += QStringLiteral("（无法自动安装：%1）").arg(report.dependencyCommandError);
            }
            checkDeps_->setText(text);
        }
    }

    // ---- 安装选项页 ----
    {
        const bool onboardValid = valid && report.onboardResourcesValid;
        const QSignalBlocker blocker(onboardCheck_);
        onboardCheck_->setEnabled(onboardValid);
        onboardCheck_->setChecked(onboardValid && onboardDesired_);
        onboardCheck_->setToolTip(onboardValid
                                      ? QStringLiteral("资源目录：%1").arg(report.resources.resourcesDir)
                                      : QStringLiteral("未找到有效的 Onboard 布局资源，无法安装屏幕键盘布局"));
    }
    installTargets_->setText(installTargetsText(report));
    if (!valid) {
        installHint_->setText(QStringLiteral("环境检查尚未完成，请先重新检查。"));
        installHint_->setStyleSheet(QString());
    } else if (!report.installReady()) {
        installHint_->setText(QStringLiteral("存在 %1 项阻塞，请先到“环境检查”页处理并重新检查后再安装。")
                                  .arg(report.blockingCount()));
        installHint_->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(errorTextColor(installHint_->palette()).name()));
    } else {
        installHint_->setText(
            QStringLiteral("准备就绪：点击“开始一键部署”写入当前用户目录；完成后可在控制中心启动 Onboard T9 屏幕键盘。"));
        installHint_->setStyleSheet(QString());
    }

    // ---- 卸载/回滚页与诊断页 ----
    refreshTransactions(report);
    updateInstallAvailability();
    updateUninstallAvailability();
    updateDiagnosticsText();
}

void InstallerWindow::refreshTransactions(const DiagnosticsReport &report)
{
    const QSignalBlocker blocker(transactionTree_);
    transactionTree_->clear();
    if (!reportValid_) {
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
        auto *row = new QTreeWidgetItem(transactionTree_);
        row->setText(0, record.id);
        row->setText(1, record.createdAtMs > 0
                            ? QDateTime::fromMSecsSinceEpoch(record.createdAtMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                            : QStringLiteral("未知"));
        row->setText(2, QString::number(record.entryCount));
        const QStringList paths = record.paths;
        QString summary;
        if (paths.size() <= 3) {
            summary = paths.join(QStringLiteral("；"));
        } else {
            summary = paths.mid(0, 3).join(QStringLiteral("；")) + QStringLiteral("；…（共 %1 个）").arg(paths.size());
        }
        row->setText(3, summary);
        row->setToolTip(0, record.id);
        row->setToolTip(3, paths.join(QStringLiteral("\n")));
        row->setData(0, Qt::UserRole, record.id);
    }
    if (transactionTree_->topLevelItemCount() > 0) {
        transactionTree_->setCurrentItem(transactionTree_->topLevelItem(0));
    }
}

void InstallerWindow::updateInstallAvailability()
{
    if (!installButton_ || !installDepsButton_ || !installHint_) {
        return;
    }
    const bool ready = reportValid_ && report_.installReady();
    installButton_->setEnabled(ready && !busy_);
    installButton_->setToolTip(ready ? QStringLiteral("按当前选项执行事务式安装（会先弹出确认框）")
                                     : QStringLiteral("环境存在阻塞项或检查未完成，无法安装"));

    const bool canDeps = reportValid_ && !report_.missingPackages.isEmpty() && report_.dependencyCommandValid && !busy_;
    installDepsButton_->setEnabled(canDeps);
    if (!reportValid_) {
        installDepsButton_->setToolTip(QStringLiteral("依赖安装需要先完成环境检查"));
    } else if (report_.missingPackages.isEmpty()) {
        installDepsButton_->setToolTip(QStringLiteral("没有缺失的依赖包"));
    } else if (!report_.dependencyCommandValid) {
        installDepsButton_->setToolTip(QStringLiteral("无法构造依赖安装命令：%1").arg(report_.dependencyCommandError));
    } else {
        installDepsButton_->setToolTip(QStringLiteral("将执行：%1").arg(report_.dependencyCommand.displayString()));
    }

    if (busy_) {
        installHint_->setText(QStringLiteral("正在执行操作，请稍候…"));
    }
}

void InstallerWindow::updateUninstallAvailability()
{
    if (!uninstallButton_ || !uninstallHint_ || !transactionTree_) {
        return;
    }
    const QTreeWidgetItem *current = transactionTree_->currentItem();
    const bool hasSelection = current != nullptr;
    uninstallButton_->setEnabled(hasSelection && !busy_);

    if (!reportValid_) {
        uninstallHint_->setText(QStringLiteral("环境检查尚未完成。"));
        return;
    }
    if (report_.installTransactions.isEmpty()) {
        uninstallHint_->setText(
            QStringLiteral("未检测到已提交的安装事务（标签 t9linux-install）。完成一次安装后，可在此选择事务并恢复安装前状态。"));
    } else if (!hasSelection) {
        uninstallHint_->setText(QStringLiteral("请选择一个已提交的安装事务进行恢复。"));
    } else {
        const QString id = current->data(0, Qt::UserRole).toString();
        uninstallHint_->setText(
            QStringLiteral("已选择事务 %1。回滚前会为当前状态创建备份事务；恢复后会重新部署 Rime 并重载输入法（若正在运行）。")
                .arg(id));
    }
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
        text = QStringLiteral("环境检查尚未完成。\n");
    }
    text += QStringLiteral("\n== 操作日志 ==\n");
    text += logText_.isEmpty() ? QStringLiteral("（本次会话尚无操作）\n") : logText_;
    diagnosticsText_->setPlainText(text);
}

void InstallerWindow::appendLog(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (!trimmed.isEmpty()) {
        if (!logText_.isEmpty()) {
            logText_ += QStringLiteral("\n");
        }
        logText_ += trimmed + QStringLiteral("\n");
    }
    updateDiagnosticsText();
}

void InstallerWindow::setStatusMessage(const QString &text, bool error)
{
    lastMessage_ = text;
    if (!statusLabel_) {
        return;
    }
    statusLabel_->setText(text);
    if (error) {
        statusLabel_->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(errorTextColor(statusLabel_->palette()).name()));
    } else {
        statusLabel_->setStyleSheet(QString());
    }
}

void InstallerWindow::setBusy(bool busy)
{
    busy_ = busy;
    if (tabs_) {
        tabs_->setEnabled(!busy);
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

// ---------------------------------------------------------------------------
// 选项收集
// ---------------------------------------------------------------------------

FcitxFramework InstallerWindow::requestedFramework() const
{
    return frameworkFromCli(options_.framework);
}

DiagnosticsOptions InstallerWindow::currentDiagnosticsOptions() const
{
    DiagnosticsOptions options;
    options.environment = QProcessEnvironment::systemEnvironment();
    options.preferredFramework = requestedFramework();
    options.schemeDir = options_.schemeDir;
    options.resourcesDir = options_.resourcesDir;
    options.appDir = options_.appDir;
    options.detectRunning = options_.detectRunning;
    return options;
}

DiagnosticsReport InstallerWindow::runDiagnostics(bool *ok, QString *error) const
{
    try {
        if (ok) {
            *ok = true;
        }
        return buildDiagnostics(currentDiagnosticsOptions());
    } catch (const std::exception &e) {
        if (ok) {
            *ok = false;
        }
        if (error) {
            *error = QString::fromLocal8Bit(e.what());
        }
    } catch (...) {
        if (ok) {
            *ok = false;
        }
        if (error) {
            *error = QStringLiteral("未知错误");
        }
    }
    return DiagnosticsReport();
}

InstallOptions InstallerWindow::currentInstallOptions() const
{
    InstallOptions options;
    options.enableSchema = enableSchemaCheck_->isChecked();
    options.configureFcitx = configureFcitxCheck_->isChecked();
    options.deployRime = deployCheck_->isChecked();
    options.reloadFcitx = reloadCheck_->isChecked();
    options.installOnboard = onboardCheck_->isChecked() && onboardCheck_->isEnabled();
    options.force = forceCheck_->isChecked();
    return options;
}

// ---------------------------------------------------------------------------
// 公共方法
// ---------------------------------------------------------------------------

void InstallerWindow::refreshDiagnostics()
{
    if (busy_) {
        return;
    }
    bool ok = false;
    QString error;
    const DiagnosticsReport report = runDiagnostics(&ok, &error);
    if (!ok) {
        report_ = DiagnosticsReport();
        reportValid_ = false;
        applyDiagnostics(report_);
        setStatusMessage(QStringLiteral("环境检查失败：%1").arg(error), true);
        return;
    }
    report_ = report;
    reportValid_ = true;
    applyDiagnostics(report_);

    QString summary = QStringLiteral("环境检查完成：通过 %1 项，提醒 %2 项，阻塞 %3 项，信息 %4 项。")
                          .arg(report_.passCount())
                          .arg(report_.warningCount())
                          .arg(report_.blockingCount())
                          .arg(report_.infoCount());
    if (report_.installReady()) {
        summary += QStringLiteral(" 环境满足安装条件，可在“安装选项”页开始一键部署。");
    } else {
        summary += QStringLiteral(" 请先处理阻塞项后再安装。");
    }
    setStatusMessage(summary, false);
}

bool InstallerWindow::setPage(int page)
{
    if (!tabs_ || page < 0 || page >= tabs_->count()) {
        return false;
    }
    tabs_->setCurrentIndex(page);
    return true;
}

int InstallerWindow::currentPage() const
{
    return tabs_ ? tabs_->currentIndex() : -1;
}

bool InstallerWindow::hasBlocking() const
{
    return reportValid_ && report_.blockingCount() > 0;
}

int InstallerWindow::diagnosticItemCount() const
{
    return checkTree_ ? checkTree_->topLevelItemCount() : 0;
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
    return transactionTree_ ? transactionTree_->topLevelItemCount() : 0;
}

QString InstallerWindow::currentDiagnosticsText() const
{
    return diagnosticsText_ ? diagnosticsText_->toPlainText() : QString();
}

// ---------------------------------------------------------------------------
// 交互动作
// ---------------------------------------------------------------------------

void InstallerWindow::onRefreshClicked()
{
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

void InstallerWindow::onSchemeEdited()
{
    if (busy_) {
        return;
    }
    const QString value = schemeEdit_->text().trimmed();
    if (value == options_.schemeDir) {
        return;
    }
    options_.schemeDir = value;
    refreshDiagnostics();
}

void InstallerWindow::onResourcesEdited()
{
    if (busy_) {
        return;
    }
    const QString value = resourcesEdit_->text().trimmed();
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
    QString start = schemeEdit_->text().trimmed();
    if (start.isEmpty() && reportValid_) {
        start = report_.resources.schemeDir;
    }
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择方案源目录（包含 manifest.json）"), start.isEmpty() ? QDir::homePath() : start);
    if (dir.isEmpty()) {
        return;
    }
    schemeEdit_->setText(dir);
    options_.schemeDir = dir;
    refreshDiagnostics();
}

void InstallerWindow::onBrowseResourcesClicked()
{
    if (busy_) {
        return;
    }
    QString start = resourcesEdit_->text().trimmed();
    if (start.isEmpty() && reportValid_) {
        start = report_.resources.resourcesDir;
    }
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择 Onboard 布局资源目录（包含 xiaobai-t9.onboard 与 xiaobai-t9.svg）"),
        start.isEmpty() ? QDir::homePath() : start);
    if (dir.isEmpty()) {
        return;
    }
    resourcesEdit_->setText(dir);
    options_.resourcesDir = dir;
    refreshDiagnostics();
}

void InstallerWindow::onCopyDiagnosticsClicked()
{
    if (QClipboard *clipboard = QApplication::clipboard()) {
        clipboard->setText(currentDiagnosticsText());
        setStatusMessage(QStringLiteral("已复制诊断信息到剪贴板。"), false);
    }
}

void InstallerWindow::onOpenSettingsClicked()
{
    if (busy_) {
        return;
    }
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString program = Executables::find(QStringLiteral("t9-settings"), env);
    if (program.isEmpty() && !options_.appDir.isEmpty()) {
        const QString local = QDir(options_.appDir).filePath(QStringLiteral("t9-settings"));
        if (QFileInfo(local).isExecutable()) {
            program = local;
        }
    }
    if (program.isEmpty()) {
        setStatusMessage(QStringLiteral("未找到 t9-settings 控制中心，请先构建或安装控制中心。"), true);
        return;
    }
    if (!QProcess::startDetached(program, QStringList())) {
        setStatusMessage(QStringLiteral("启动控制中心失败：%1").arg(program), true);
        return;
    }
    setStatusMessage(QStringLiteral("已启动控制中心（%1）；可在其中启动 Onboard T9 屏幕键盘。").arg(program), false);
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
        setStatusMessage(QStringLiteral("没有缺失的依赖包。"), false);
        return;
    }
    if (!report_.dependencyCommandValid) {
        setStatusMessage(QStringLiteral("无法构造依赖安装命令：%1").arg(report_.dependencyCommandError), true);
        return;
    }
    const QString commandLine = report_.dependencyCommand.displayString();
    const QString question = QStringLiteral("将通过 pkexec 调用系统包管理器安装以下缺失依赖：\n\n%1\n\n命令：%2\n\n"
                                            "需要管理员授权；只安装依赖包，不修改系统 Rime 默认配置。是否继续？")
                                 .arg(report_.missingPackages.join(QStringLiteral("、")), commandLine);
    if (QMessageBox::question(this, QStringLiteral("安装缺失依赖"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        setStatusMessage(QStringLiteral("已取消依赖安装。"), false);
        return;
    }

    setBusy(true);
    setStatusMessage(QStringLiteral("正在请求管理员授权并安装缺失依赖，请稍候…"), false);
    QCoreApplication::processEvents();
    const ProcessResult result = Process::run(report_.dependencyCommand, 600000);
    setBusy(false);

    QString log = QStringLiteral("== 安装缺失依赖 ==\n命令：%1\n退出码：%2\n").arg(commandLine).arg(result.exitCode);
    if (!result.started) {
        log += QStringLiteral("启动失败：%1\n").arg(result.errorString);
    }
    if (result.timedOut) {
        log += QStringLiteral("执行超时（600 秒）。\n");
    }
    if (!result.standardOutput.isEmpty()) {
        log += QStringLiteral("标准输出：\n%1\n").arg(result.stdoutText().trimmed());
    }
    if (!result.standardError.isEmpty()) {
        log += QStringLiteral("标准错误：\n%1\n").arg(result.stderrText().trimmed());
    }
    appendLog(log);
    refreshDiagnostics();
    setPage(3);

    if (result.success()) {
        setStatusMessage(QStringLiteral("缺失依赖安装完成，请重新检查环境后继续安装。"), false);
        QMessageBox::information(this, QStringLiteral("依赖安装完成"),
                                 QStringLiteral("依赖包安装命令已成功执行。\n\n%1").arg(log));
    } else {
        setStatusMessage(QStringLiteral("依赖安装失败：%1").arg(result.summary()), true);
        QMessageBox::warning(this, QStringLiteral("依赖安装失败"), log);
    }
}

void InstallerWindow::onInstallClicked()
{
    if (busy_) {
        return;
    }

    // 安装前强制刷新一次检查，避免使用过期状态。
    bool ok = false;
    QString error;
    DiagnosticsReport report = runDiagnostics(&ok, &error);
    if (!ok) {
        setStatusMessage(QStringLiteral("环境检查失败：%1").arg(error), true);
        return;
    }
    report_ = report;
    reportValid_ = true;
    applyDiagnostics(report_);
    if (!report_.installReady()) {
        setStatusMessage(QStringLiteral("环境检查存在 %1 项阻塞，无法安装；请先在“环境检查”页处理。")
                             .arg(report_.blockingCount()), true);
        setPage(0);
        return;
    }

    const InstallOptions installOptions = currentInstallOptions();
    InstallRequest request;
    if (!buildInstallRequest(report_, installOptions, &request, &error)) {
        setStatusMessage(QStringLiteral("无法开始安装：%1").arg(error), true);
        return;
    }

    const XdgPaths paths(QProcessEnvironment::systemEnvironment());
    const QString question = QStringLiteral(
        "即将执行一键部署：\n\n"
        "• 输入法框架：%1\n"
        "• 方案来源：%2\n"
        "• 用户 Rime 目录：%3\n"
        "• 启用 Rime 方案：%4\n"
        "• 配置 fcitx profile：%5\n"
        "• 执行 rime_deployer 部署：%6\n"
        "• 部署后重载输入法：%7\n"
        "• 安装 Onboard T9 布局：%8\n"
        "• 覆盖安装：%9\n\n"
        "安装前会自动创建事务备份，失败自动回滚；不会修改 /usr/share/rime-data。\n"
        "完成后可在控制中心启动 Onboard T9 屏幕键盘。是否继续？")
        .arg(fcitxFrameworkDisplayName(report_.selectedFramework),
             request.sourceRimeDir,
             paths.rimeUserDir(report_.selectedFramework),
             yesNoText(request.enableSchema),
             yesNoText(request.configureFcitx),
             yesNoText(request.deployRime),
             yesNoText(request.reloadFcitx),
             yesNoText(request.installOnboard),
             yesNoText(request.force));
    if (QMessageBox::question(this, QStringLiteral("确认一键部署"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        setStatusMessage(QStringLiteral("已取消安装。"), false);
        return;
    }

    setBusy(true);
    setStatusMessage(QStringLiteral("正在执行一键部署（写入用户目录、部署 Rime、重载输入法），请稍候…"), false);
    QCoreApplication::processEvents();
    InstallService service(paths);
    const InstallResult result = service.install(request);
    setBusy(false);

    const QString log = formatInstallLog(request, result);
    appendLog(log);
    refreshDiagnostics();
    setPage(3);

    if (result.ok) {
        setStatusMessage(QStringLiteral("安装完成：事务 %1。可在控制中心启动 Onboard T9 屏幕键盘（onboard --layout xiaobai-t9 --size 380x360）。")
                             .arg(result.transactionId.isEmpty() ? QStringLiteral("（无）") : result.transactionId), false);
        QString details = QStringLiteral("一键部署完成。\n\n事务 ID：%1\n用户 Rime 目录：%2\nfcitx 配置：%3\n"
                                         "已部署 Rime：%4 · 已重载输入法：%5 · 已安装 Onboard 布局：%6\n\n"
                                         "可在控制中心启动 Onboard T9 屏幕键盘（onboard --layout xiaobai-t9 --size 380x360）。")
                              .arg(result.transactionId.isEmpty() ? QStringLiteral("（无）") : result.transactionId,
                                   result.rimeUserDir.isEmpty() ? QStringLiteral("（无）") : result.rimeUserDir,
                                   result.profilePath.isEmpty() ? QStringLiteral("（无）") : result.profilePath,
                                   yesNoText(result.deployed),
                                   yesNoText(result.reloaded),
                                   yesNoText(!result.onboardTargets.isEmpty()));
        if (!result.warnings.isEmpty()) {
            details += QStringLiteral("\n\n警告：\n• ") + result.warnings.join(QStringLiteral("\n• "));
        }
        QMessageBox::information(this, QStringLiteral("一键部署完成"), details);
    } else {
        setStatusMessage(QStringLiteral("安装失败：%1").arg(result.error.isEmpty() ? QStringLiteral("未知错误") : result.error), true);
        QMessageBox::warning(this, QStringLiteral("一键部署失败"), log);
    }
}

void InstallerWindow::onUninstallClicked()
{
    if (busy_) {
        return;
    }
    const QTreeWidgetItem *item = transactionTree_->currentItem();
    if (!item) {
        setStatusMessage(QStringLiteral("请先选择要恢复的安装事务。"), true);
        return;
    }
    const QString transactionId = item->data(0, Qt::UserRole).toString();
    if (transactionId.isEmpty()) {
        setStatusMessage(QStringLiteral("所选事务缺少有效 ID。"), true);
        return;
    }

    const QString question = QStringLiteral(
        "即将恢复安装事务 %1：\n\n"
        "• 将该事务记录的所有用户目录文件恢复到安装前状态（新增文件删除，覆盖文件还原，权限/符号链接按备份恢复）\n"
        "• 回滚前会为当前状态创建备份事务，便于再次恢复\n"
        "• 恢复后重新部署 Rime 并重载输入法（若正在运行）\n\n"
        "不会修改 /usr/share/rime-data。是否继续？").arg(transactionId);
    if (QMessageBox::question(this, QStringLiteral("卸载并回滚"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        setStatusMessage(QStringLiteral("已取消卸载/回滚。"), false);
        return;
    }

    setBusy(true);
    setStatusMessage(QStringLiteral("正在恢复安装事务（用户目录回滚、重新部署、重载输入法），请稍候…"), false);
    QCoreApplication::processEvents();
    InstallService service(XdgPaths(QProcessEnvironment::systemEnvironment()));
    const UninstallResult result = service.uninstall(transactionId, true, true);
    setBusy(false);

    QString log = formatUninstallResultText(result);
    if (!result.ok && !result.error.isEmpty()) {
        log += QStringLiteral("错误：%1\n").arg(result.error);
    }
    appendLog(log);
    refreshDiagnostics();
    setPage(3);

    if (result.ok) {
        setStatusMessage(QStringLiteral("卸载/回滚完成：已恢复 %1 个事务。").arg(result.transactionsRestored), false);
        QMessageBox::information(this, QStringLiteral("卸载/回滚完成"),
                                 QStringLiteral("已恢复安装事务 %1（恢复 %2 个事务）。\n\n%3")
                                     .arg(transactionId)
                                     .arg(result.transactionsRestored)
                                     .arg(log));
    } else {
        setStatusMessage(QStringLiteral("卸载/回滚失败：%1").arg(result.error.isEmpty() ? QStringLiteral("未知错误") : result.error), true);
        QMessageBox::warning(this, QStringLiteral("卸载/回滚失败"), log);
    }
}

} // namespace installer
} // namespace t9
