// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心页面公共接口：主窗口通过页面注册表挂载各页面，页面之间互不依赖。
#pragma once

#include <functional>

#include <QAbstractButton>
#include <QApplication>
#include <QList>
#include <QString>
#include <QWidget>

#include <utility>

#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

/// 页脚消息回调：text 为面向用户的消息，ok 为成功/提示（true）或失败（false）。
using MessageHandler = std::function<void(const QString &text, bool ok)>;

/// 控制中心页面基类：统一环境刷新、重新读取与消息上报协议。
class SettingsPage : public QWidget {
public:
    explicit SettingsPage(QWidget *parent = nullptr)
        : QWidget(parent)
    {
    }
    ~SettingsPage() override = default;

    /// 主窗口探测到新环境后调用（离线模式下仍会传入离线环境）。
    virtual void setEnvironment(const Environment &environment) = 0;
    /// 切换到本页或环境/外部状态变化后调用：重新读取磁盘或重新采集运行态。
    virtual void refresh() = 0;

    /// 页面把操作结果交给主窗口底部状态栏显示。
    MessageHandler onMessage;
    /// 页面执行了会改变环境的操作（部署/重载/启动等）后，请求主窗口重新探测。
    std::function<void()> onEnvironmentChanged;

    /// 忙状态查询（供测试与页面自身检查重入）。
    bool isBusy() const { return busy_; }
    /// 操作级 single-flight 忙状态进入/退出（供 PageBusyGuard 调用）。
    bool enterBusy(const QString &pending);
    void leaveBusy();

protected:
    /// 登记在耗时操作期间需要禁用交互的按钮（含刷新/重新读取按钮）。
    void registerBusyButton(QAbstractButton *button)
    {
        if (button && !busyButtons_.contains(button))
            busyButtons_.append(button);
    }

private:
    bool busy_ = false;
    QList<QAbstractButton *> busyButtons_;
    QList<QPair<QAbstractButton *, bool>> buttonStates_;
};

/// 页面级 RAII 忙守卫：构造时进入 single-flight 忙状态，析构时无条件恢复
/// 等待游标、按钮可用性与忙标志（含异常路径），防止同步写操作重入。
class PageBusyGuard {
public:
    PageBusyGuard(SettingsPage *page, const QString &pending)
        : page_(page)
        , active_(page && page->enterBusy(pending))
    {
    }
    ~PageBusyGuard()
    {
        if (active_ && page_)
            page_->leaveBusy();
    }

    PageBusyGuard(const PageBusyGuard &) = delete;
    PageBusyGuard &operator=(const PageBusyGuard &) = delete;

    bool active() const { return active_; }

private:
    SettingsPage *page_ = nullptr;
    bool active_ = false;
};

} // namespace t9
