// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心 DTK 原生外壳实现。
#include "mainwindow.h"

#include <functional>

#include <QEvent>
#include <QFrame>
#include <QIcon>
#include <QItemSelectionModel>
#include <QMargins>
#include <QModelIndex>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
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
#include <DStyledItemDelegate>
#include <DTitlebar>

#include "t9linux/app_identity.h"
#include "t9linux/i18n.h"
#include "t9linux/window_chrome.h"
#include "tray_icon.h"

using namespace Dtk::Widget;


namespace {

/// 侧栏导航图标：按当前调色板颜色实时绘制，保证亮/暗主题与运行平台一致。
QPixmap paintNavIcon(const QString &name, const QColor &color)
{
    constexpr int kLogical = 20;
    constexpr int kScale = 2;
    QPixmap pixmap(kLogical * kScale, kLogical * kScale);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(kScale);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.5);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    if (name == QLatin1String("status")) {
        // 仪表盘
        QPainterPath arc;
        arc.moveTo(4.2, 13.4);
        arc.arcTo(QRectF(3.2, 3.2, 13.6, 13.6), 200, -220);
        painter.drawPath(arc);
        painter.drawLine(QPointF(10, 10), QPointF(13.4, 6.8));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(10, 10), 1.5, 1.5);
    } else if (name == QLatin1String("t9")) {
        // 键盘
        painter.drawRoundedRect(QRectF(2.6, 4.8, 14.8, 10.4), 2.4, 2.4);
        const QList<QPointF> dots = {QPointF(6, 8), QPointF(10, 8), QPointF(14, 8),
                                     QPointF(6, 11.2), QPointF(10, 11.2), QPointF(14, 11.2)};
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (const QPointF &dot : dots)
            painter.drawEllipse(dot, 0.9, 0.9);
        painter.setPen(pen);
        painter.drawLine(QPointF(6, 13.4), QPointF(14, 13.4));
    } else if (name == QLatin1String("phrase")) {
        // 快捷短语：书签形卡片 + 文本行
        QPainterPath card;
        card.moveTo(4.2, 4.2);
        card.lineTo(15.8, 4.2);
        card.lineTo(15.8, 13.6);
        card.lineTo(11.2, 13.6);
        card.lineTo(8.0, 16.4);
        card.lineTo(8.0, 13.6);
        card.lineTo(4.2, 13.6);
        card.closeSubpath();
        painter.drawPath(card);
        painter.drawLine(QPointF(6.6, 7.4), QPointF(13.4, 7.4));
        painter.drawLine(QPointF(6.6, 10.4), QPointF(11.6, 10.4));
    } else if (name == QLatin1String("skin")) {
        // 调色板/水滴
        QPainterPath drop;
        drop.moveTo(10, 2.8);
        drop.cubicTo(10, 2.8, 4.4, 9.2, 4.4, 12.6);
        drop.cubicTo(4.4, 15.8, 6.9, 17.6, 10, 17.6);
        drop.cubicTo(13.1, 17.6, 15.6, 15.8, 15.6, 12.6);
        drop.cubicTo(15.6, 9.2, 10, 2.8, 10, 2.8);
        painter.drawPath(drop);
        painter.drawArc(QRectF(7.2, 10.4, 4.6, 4.8), 160, 100);
    } else if (name == QLatin1String("diagnose")) {
        // 盾牌 + 勾选
        QPainterPath shield;
        shield.moveTo(10, 2.8);
        shield.lineTo(15.8, 5.2);
        shield.lineTo(15.8, 9.8);
        shield.cubicTo(15.8, 14.0, 13.2, 16.6, 10, 17.8);
        shield.cubicTo(6.8, 16.6, 4.2, 14.0, 4.2, 9.8);
        shield.lineTo(4.2, 5.2);
        shield.closeSubpath();
        painter.drawPath(shield);
        QPainterPath check;
        check.moveTo(7.0, 9.8);
        check.lineTo(9.1, 11.9);
        check.lineTo(13.2, 7.6);
        painter.drawPath(check);
    } else if (name == QLatin1String("about")) {
        // 信息
        painter.drawEllipse(QRectF(3.2, 3.2, 13.6, 13.6));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(10, 6.6), 1.0, 1.0);
        painter.setPen(pen);
        painter.drawLine(QPointF(10, 9.2), QPointF(10, 14.0));
    } else {
        painter.drawEllipse(QRectF(4.2, 4.2, 11.6, 11.6));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(10, 10), 2.2, 2.2);
    }
    painter.end();
    return pixmap;
}

QIcon makeNavIcon(const QString &name, const QPalette &palette)
{
    const QColor normalColor = palette.color(QPalette::Active, QPalette::WindowText);
    const QColor selectedColor = palette.color(QPalette::Active, QPalette::HighlightedText);
    QIcon icon;
    icon.addPixmap(paintNavIcon(name, normalColor), QIcon::Normal, QIcon::Off);
    icon.addPixmap(paintNavIcon(name, selectedColor), QIcon::Selected, QIcon::Off);
    icon.addPixmap(paintNavIcon(name, selectedColor), QIcon::Active, QIcon::Off);
    return icon;
}

} // namespace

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
    nav_->setItemSize(QSize(184, 42));
    nav_->setItemMargins(QMargins(0, 0, 0, 0));
    nav_->setItemSpacing(2);
    nav_->setItemRadius(8);
    nav_->setIconSize(QSize(18, 18));
    nav_->setBackgroundType(static_cast<DStyledItemDelegate::BackgroundType>(
        DStyledItemDelegate::RoundedBackground | DStyledItemDelegate::NoNormalState));
    nav_->setAccessibleName(tr("控制中心导航"));
    auto *sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("settingsSidebar"));
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(8, 8, 8, 8);
    sidebarLayout->setSpacing(0);
    sidebarLayout->addWidget(nav_);
    setSidebarWidget(sidebar);
    setSidebarWidth(200);
    setSidebarVisible(true);
    setSidebarExpanded(true);
    t9::window_chrome::configureSidebarToggleButton(this);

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
    offlineBadge_->setToolTip(tr("只读检查，写入与外部命令已禁用"));
    DFontSizeManager::instance()->bind(offlineBadge_, DFontSizeManager::T8);
    offlineBadge_->setVisible(offline_);
    bar->addPermanentWidget(offlineBadge_);
    setStatusBar(bar);

    setStatus(tr("就绪"), true);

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

    // 外壳不硬编码具体页面：状态、T9 设置、皮肤、诊断统一由入口（main.cpp）
    // 通过 registerPage 挂载；关于由标题栏标准 DTK 菜单提供。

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
    item->setIcon(makeNavIcon(cleanName, palette()));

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

void SettingsWindow::changeEvent(QEvent *event)
{
    Dtk::Widget::DMainWindow::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange
                  || event->type() == QEvent::ApplicationPaletteChange)) {
        refreshNavIcons();
    }
}

void SettingsWindow::refreshNavIcons()
{
    if (!nav_ || !nav_->model())
        return;
    auto *navModel = qobject_cast<QStandardItemModel *>(nav_->model());
    if (!navModel)
        return;
    for (int row = 0; row < navModel->rowCount() && row < pageNames_.size(); ++row) {
        if (auto *item = dynamic_cast<Dtk::Widget::DStandardItem *>(navModel->item(row)))
            item->setIcon(makeNavIcon(pageNames_.at(row), palette()));
    }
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
