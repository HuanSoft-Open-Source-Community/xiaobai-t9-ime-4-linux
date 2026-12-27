// SPDX-License-Identifier: GPL-3.0-or-later
// fcitx4 / fcitx5 运行控制适配：目录与 profile 路径、重载、启动、切换输入法。
#pragma once

#include <QString>

#include "t9linux/framework.h"
#include "t9linux/process.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

class FcitxController {
public:
    explicit FcitxController(FcitxFramework framework, const XdgPaths &paths = XdgPaths());

    FcitxFramework framework() const { return framework_; }
    QString frameworkId() const { return fcitxFrameworkId(framework_); }
    QString displayName() const { return fcitxFrameworkDisplayName(framework_); }

    /// fcitx 配置目录、profile 路径、Rime 用户目录（由 XdgPaths 按框架给出）。
    QString configDir() const;
    QString profilePath() const;
    QString rimeUserDir() const;

    QString remoteExecutable() const; // fcitx5-remote / fcitx-remote
    QString daemonExecutable() const; // fcitx5 / fcitx

    /// 框架是否可用（必须明确指定 fcitx4 或 fcitx5；Unknown 不可用）。
    bool isSupported() const { return framework_ != FcitxFramework::Unknown; }

    /// 是否检测到 Rime 输入法插件（fcitx5: addon/rime.conf + inputmethod/rime.conf；
    /// fcitx4: addon/fcitx-rime.conf，已在 UOS V20 验证）。detail 返回发现的配置路径或缺失说明。
    bool isRimeAddonAvailable(QString *detail = nullptr) const;

    /// 运行状态探测（绝不只凭退出码 0 判定）：
    /// - fcitx5：执行 `fcitx5-remote --check`，并结合标准输出与本地证据：
    ///   可连接的会话总线（DBUS_SESSION_BUS_ADDRESS / XDG_RUNTIME_DIR/bus）或同一
    ///   XDG_RUNTIME_DIR 下可见的 fcitx5 进程（/proc/<pid>/comm 与 environ）。
    ///   退出码非 0 视为未运行；stdout 为 "1" 时须同时具备总线与进程证据（避免把
    ///   沙箱外/不可用环境中的状态输出误报为运行中）；stdout 为空时须有总线或进程证据；
    ///   stdout 为 "0"/"2" 时须有至少一项证据；其它输出视为无法识别并给出 error。
    /// - fcitx4（UOS V20 已验证）：`fcitx-remote` 无参数退出码为 0 且输出 "0"/"1"/"2" 均视为
    ///   守护进程正在运行（"0" 表示未激活/关闭，而非未运行）；仅非 0 退出码视为未运行；
    ///   退出码 0 但输出为空或其他内容视为无法确认并给出 error。
    bool isRunning(QString *error = nullptr, int timeoutMs = 2000) const;

    /// 重载配置：执行前先确认正在运行（未运行或无法确认时返回 started=false 且不执行命令），
    /// 再执行 fcitx5 `fcitx5-remote -r` / fcitx4 `fcitx-remote -r`（fcitx4 已在 UOS V20 验证）。
    /// 服务层在调用本方法前还会再检查一次运行状态，形成重载前二次确认。
    ProcessResult reload(int timeoutMs = 5000) const;
    /// 启动守护进程：`fcitx5 -d` / `fcitx -d`。
    ProcessResult start(int timeoutMs = 5000) const;
    /// 切换当前输入法：`fcitx5-remote -s <im>` / `fcitx-remote -s <im>`。
    ProcessResult activateInputMethod(const QString &imName, int timeoutMs = 5000) const;
    /// 退出运行中的 fcitx（fcitx4 兼容设计：`fcitx-remote -e`；fcitx5：`fcitx5-remote -e`）。
    /// 未运行时返回 started=true 的 no-op 结果（exitCode=0），不误报失败。
    ProcessResult exitDaemon(int timeoutMs = 5000) const;
    /// 重启守护进程（先退出再 `-d` 启动），用于部署/替换 fcitx 用户库后让新库生效。
    /// 未运行时仅执行启动；退出失败时返回该失败结果而不启动。
    ProcessResult restart(int exitTimeoutMs = 5000, int startTimeoutMs = 5000) const;

    Command checkRunningCommand() const;
    Command reloadCommand() const;
    Command startCommand() const;
    Command activateInputMethodCommand(const QString &imName) const;
    Command exitCommand() const;

private:
    FcitxFramework framework_;
    XdgPaths paths_;
};

} // namespace t9
