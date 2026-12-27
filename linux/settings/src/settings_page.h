// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心页面公共接口：主窗口通过页面注册表挂载各页面，页面之间互不依赖。
#pragma once

#include <functional>

#include <QString>
#include <QWidget>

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
};

} // namespace t9
