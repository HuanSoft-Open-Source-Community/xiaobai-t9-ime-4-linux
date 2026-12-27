// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心 DTK 原生外壳实现。
#include "mainwindow.h"

#include <functional>

#include <QFrame>
#include <QIcon>
#include <QItemSelectionModel>
#include <QMargins>
#include <QModelIndex>
#include <QPalette>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSize>
#include <QSizePolicy>
#include <QStandardItemModel>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

#include <DFontSizeManager>
#include <DLabel>
#include <DListView>
#include <DPalette>
#include <DStandardItem>
#include <DTitlebar>

#include "t9linux/app_identity.h"
#include "t9linux/i18n.h"
#include "t9linux/window_chrome.h"
#include "tray_icon.h"

using namespace Dtk::Widget;

namespace t9 {

SettingsWindow::SettingsWindow(const XdgPaths &paths, const QProcessEnvironment &processEnvironment,
                               bool offline, QWidget *parent)
    : Dtk::Widget::DMainWindow(parent)
    , paths_(paths)
    , processEnvironment_(processEnvironment)
    , offline_(offline)
{
    setObjectName(QStringLiteral("settingsWindow"));
    setWindowTitle(app_identity::settingsDisplayName());
    setWindowIcon(app_identity::applicationIcon(app_identity::settingsIconName(),
                                                i18n::runtimeApplicationDirectory()));
    resize(1000, 780);
    setMinimumSize(860, 600);

    // 统一 DTK 标准标题栏：图标、居中标题与可展开菜单键；仅在 DXCB 或离屏/最小平台
    // 退出嵌入模式，普通 xcb 平台保持系统标题栏，避免双标题栏。
    t9::window_chrome::configureTitlebar(
        this, app_identity::settingsDisplayName(),
        app_identity::applicationIcon(app_identity::settingsIconName(),
                                     i18n::runtimeApplicationDirectory()));

    environment_ = EnvironmentProbe::detect({processEnvironment_, !offline_});

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("settingsChrome"));
    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    stack_ = new QStackedWidget(central);
    stack_->setObjectName(QStringLiteral("settingsStack"));
    outer->addWidget(stack_, 1);
    setCentralWidget(central);

    // 使用 DMainWindow 原生侧栏承载导航列表：与标题栏、窗口圆角和阴影保持同一套 DTK 原生布局。
    nav_ = new Dtk::Widget::DListView(this);
    nav_->setObjectName(QStringLiteral("settingsNav"));
    nav_->setFrameShape(QFrame::NoFrame);
    nav_->setSelectionMode(QAbstractItemView::SingleSelection);
    nav_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    nav_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    nav_->setUniformItemSizes(true);
    nav_->setItemSize(QSize(200, 44));
    nav_->setItemMargins(QMargins(8, 0, 8, 0));
    nav_->setItemSpacing(2);
    nav_->setItemRadius(8);
    nav_->setAccessibleName(tr("控制中心导航"));
    setSidebarWidget(nav_);
    setSidebarWidth(200);
    setSidebarVisible(true);
    setSidebarExpanded(true);

    auto *bar = new QStatusBar(this);
    bar->setObjectName(QStringLiteral("settingsStatusBar"));
    bar->setSizeGripEnabled(false);
    statusLabel_ = new Dtk::Widget::DLabel(QString(), bar);
    statusLabel_->setObjectName(QStringLiteral("statusLabel"));
    statusLabel_->setForegroundRole(DPalette::TextTips);
    statusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusLabel_->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(statusLabel_, DFontSizeManager::T8);
    bar->addWidget(statusLabel_, 1);
    offlineBadge_ = new Dtk::Widget::DLabel(tr("离线模式"), bar);
    offlineBadge_->setObjectName(QStringLiteral("offlineBadge"));
    offlineBadge_->setForegroundRole(DPalette::TextWarning);
    offlineBadge_->setToolTip(tr("离线模式下只执行只读检查，写入与外部命令已禁用"));
    DFontSizeManager::instance()->bind(offlineBadge_, DFontSizeManager::T8);
    offlineBadge_->setVisible(offline_);
    bar->addPermanentWidget(offlineBadge_);
    setStatusBar(bar);

    setStatus(offline_ ? tr("离线模式：仅只读检查，写入与外部命令已禁用") : tr("就绪"), true);

    // DListView 自身不创建模型。使用 QStandardItemModel + DStandardItem：
    // DStyledItemDelegate 会读取 Qt::FontRole / Dtk::ViewItemFontLevelRole 等角色，
    // 而 DVariantListModel 对所有角色都返回同一段文本，导致字体级别被误判为 T1（巨字）。
    nav_->setModel(new QStandardItemModel(nav_));
    connect(nav_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current, const QModelIndex &) {
                if (!current.isValid())
                    return;
                showPage(current.row());
            });

    // 外壳不硬编码具体页面：状态、T9 设置、皮肤、诊断、关于统一由入口（main.cpp）
    // 通过 registerPage 挂载。

    // 内置托盘：与控制中心同一进程（不新增第三程序）。无会话 D-Bus 或宿主时静默降级。
    tray_ = std::make_unique<TrayIcon>(paths_, environment_);
    TrayIcon::Callbacks trayCallbacks;
    trayCallbacks.openControlCenter = [this]() {
        show();
        raise();
        activateWindow();
    };
    trayCallbacks.actionFinished = [this](const QString &message, bool ok) { setStatus(message, ok); };
    tray_->setCallbacks(trayCallbacks);
    tray_->start();
}

SettingsWindow::~SettingsWindow()
{
    if (tray_)
        tray_->stop();
}

bool SettingsWindow::registerPage(const QString &name, const QString &title, SettingsPage *page,
                                  int index)
{
    const QString cleanName = name.trimmed();
    const QString cleanTitle = title.trimmed();
    if (!page || cleanName.isEmpty() || cleanTitle.isEmpty())
        return false;
    if (pageNames_.contains(cleanName))
        return false;
    for (SettingsPage *existing : pages_) {
        if (existing == page)
            return false;
    }
    if (index < 0 || index > pages_.size())
        index = pages_.size();

    auto *scroll = new QScrollArea();
    scroll->setObjectName(QStringLiteral("settingsPageScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->setWidget(page);

    // 接管页面的状态栏消息回调与环境刷新请求；注册失败时恢复原回调。
    const MessageHandler previousMessage = page->onMessage;
    const std::function<void()> previousEnv = page->onEnvironmentChanged;
    page->onMessage = [this](const QString &message, bool ok) { setStatus(message, ok); };
    page->onEnvironmentChanged = [this]() { refreshEnvironment(); };
    page->setEnvironment(environment_);

    auto *navModel = qobject_cast<QStandardItemModel *>(nav_->model());
    if (!navModel) {
        page->onMessage = previousMessage;
        page->onEnvironmentChanged = previousEnv;
        QWidget *detached = scroll->takeWidget();
        if (detached)
            detached->setParent(nullptr);
        delete scroll;
        return false;
    }

    auto *item = new Dtk::Widget::DStandardItem(cleanTitle);
    item->setFontSize(DFontSizeManager::T8);
    item->setEditable(false);

    bool inserted = false;
    {
        const QSignalBlocker blocker(nav_->selectionModel());
        const int before = navModel->rowCount();
        navModel->insertRow(index, item);
        inserted = navModel->rowCount() == before + 1;
    }
    if (!inserted) {
        page->onMessage = previousMessage;
        page->onEnvironmentChanged = previousEnv;
        QWidget *detached = scroll->takeWidget();
        if (detached)
            detached->setParent(nullptr);
        delete scroll;
        return false;
    }

    pages_.insert(index, page);
    pageNames_.insert(index, cleanName);
    pageTitles_.insert(index, cleanTitle);
    stack_->insertWidget(index, scroll);

    // 插入位置在当前页之前时，导航选中项或页面栈当前索引可能发生偏移；
    // 这里以页面栈当前页为准，让导航选中项与之一致（必要时触发一次刷新）。
    const int current = stack_->currentIndex();
    if (current >= 0 && current < pages_.size()) {
        const QModelIndex target = nav_->model()->index(current, 0);
        if (target.isValid() && nav_->currentIndex() != target)
            nav_->selectionModel()->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect);
    } else if (!pages_.isEmpty()) {
        showPage(0);
    }
    return true;
}

bool SettingsWindow::hasPage(const QString &name) const
{
    return pageIndex(name) >= 0;
}

int SettingsWindow::pageIndex(const QString &name) const
{
    return pageNames_.indexOf(name.trimmed());
}

QString SettingsWindow::pageTitle(const QString &name) const
{
    const int index = pageIndex(name);
    return index >= 0 ? pageTitles_.at(index) : QString();
}

bool SettingsWindow::selectPage(const QString &name)
{
    const int index = pageIndex(name);
    if (index < 0 || index >= pages_.size())
        return false;
    const QModelIndex target = nav_->model()->index(index, 0);
    if (!target.isValid())
        return false;

    if (stack_->currentIndex() == index && nav_->currentIndex() == target) {
        refreshPage(index);
        nav_->scrollTo(target);
        return true;
    }

    nav_->selectionModel()->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect);
    if (stack_->currentIndex() != index)
        showPage(index);
    nav_->scrollTo(target);
    return true;
}

QString SettingsWindow::currentPageName() const
{
    const int index = stack_->currentIndex();
    if (index < 0 || index >= pageNames_.size())
        return QString();
    return pageNames_.at(index);
}

void SettingsWindow::refreshEnvironment()
{
    environment_ = EnvironmentProbe::detect({processEnvironment_, !offline_});
    for (SettingsPage *page : pages_) {
        if (page)
            page->setEnvironment(environment_);
    }
    if (tray_)
        tray_->refresh();
}

void SettingsWindow::showPage(int index)
{
    if (index < 0 || index >= pages_.size())
        return;
    if (stack_->currentIndex() != index)
        stack_->setCurrentIndex(index);
    refreshPage(index);
}

void SettingsWindow::refreshPage(int index)
{
    if (index < 0 || index >= pages_.size())
        return;
    if (SettingsPage *page = pages_.at(index))
        page->refresh();
}

void SettingsWindow::setStatus(const QString &text, bool ok)
{
    statusText_ = text;
    statusOk_ = ok;
    if (statusLabel_) {
        statusLabel_->setText(text);
        statusLabel_->setToolTip(text);
        statusLabel_->setAccessibleDescription(ok ? tr("成功或提示") : tr("失败"));
    }
    // 页面动作可能改变 Onboard 的安装/运行/布局状态；状态变化后同步托盘。
    if (tray_)
        tray_->refresh();
}

} // namespace t9
