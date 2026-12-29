// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心 DTK 原生外壳：左侧 DListView 导航 + QStackedWidget 页面栈 + 底部状态栏。
//
// 页面通过 registerPage(name, title, page) 注册，不在本类硬编码具体页面：
// status / diagnose 由入口 main.cpp 注册；T9 设置、皮肤等页面由集成器注册
// （例如以 index=1 插入 T9 页），不修改本类；关于信息由标题栏 DTK 菜单提供。
#pragma once

#include <QCoreApplication>
#include <QList>
#include <QMainWindow>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <memory>

#include <DMainWindow>

#include "settings_page.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

class QModelIndex;
class QStackedWidget;

namespace Dtk {
namespace Widget {
class DLabel;
class DListView;
} // namespace Widget
} // namespace Dtk

namespace t9 {

class TrayIcon;

class SettingsWindow : public Dtk::Widget::DMainWindow {
    Q_DECLARE_TR_FUNCTIONS(SettingsWindow)
public:
    SettingsWindow(const XdgPaths &paths, const QProcessEnvironment &processEnvironment,
                   bool offline, QWidget *parent = nullptr);
    ~SettingsWindow() override;

    /// 注册页面：name/title 去空白后必须非空，page 非空且不可重复注册（名称或实例）。
    /// index 为导航与页面栈中的位置：-1 或越界时追加到末尾；否则插入指定位置。
    /// 页面会被 QScrollArea 包裹，并接管其 onMessage / onEnvironmentChanged。
    bool registerPage(const QString &name, const QString &title, SettingsPage *page, int index = -1);

    bool hasPage(const QString &name) const;
    QStringList pageNames() const { return pageNames_; }
    int pageIndex(const QString &name) const;
    QString pageTitle(const QString &name) const;

    /// 切换到指定页面（未知名称返回 false；切换后刷新页面内容）。
    bool selectPage(const QString &name);
    QString currentPageName() const;

    /// 重新探测环境并推送给全部已注册页面；离线模式下不做外部探测。
    void refreshEnvironment();
    const Environment &environment() const { return environment_; }
    bool isOffline() const { return offline_; }

    /// 底部状态栏最近一条消息及其成功标记（供测试与集成检查）。
    QString statusMessage() const { return statusText_; }
    bool lastStatusOk() const { return statusOk_; }

    /// 内置托盘（SNI + DBusMenu，随控制中心进程启动；无会话总线/宿主时静默降级）。
    TrayIcon *trayIcon() const { return tray_.get(); }

protected:
    void changeEvent(QEvent *event) override;

private:
    void showPage(int index);
    void refreshPage(int index);
    void setStatus(const QString &text, bool ok);
    void refreshNavIcons();

    XdgPaths paths_;
    QProcessEnvironment processEnvironment_;
    bool offline_ = false;
    Environment environment_;
    std::unique_ptr<TrayIcon> tray_;

    Dtk::Widget::DListView *nav_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    Dtk::Widget::DLabel *statusLabel_ = nullptr;
    Dtk::Widget::DLabel *offlineBadge_ = nullptr;

    QList<SettingsPage *> pages_;
    QStringList pageNames_;
    QStringList pageTitles_;

    QString statusText_;
    bool statusOk_ = true;
};

} // namespace t9
