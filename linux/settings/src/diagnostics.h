// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心诊断：只读检查运行环境、Rime 数据、方案状态与 Onboard，不写任何文件。
#pragma once

#include <QCoreApplication>
#include <QList>
#include <QString>
#include <QStringList>

#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

enum class DiagnosticLevel {
    Ok,
    Info,
    Warning,
    Error,
};

struct DiagnosticItem {
    QString id;
    QString group;
    QString title;
    QString detail;
    DiagnosticLevel level = DiagnosticLevel::Info;
    /// 非空时表示可直接执行的修复动作（取值见 Diagnostics::repairActions）。
    QString repairAction;
};

struct DiagnosticReport {
    QList<DiagnosticItem> items;

    int count(DiagnosticLevel level) const;
    bool hasErrors() const { return count(DiagnosticLevel::Error) > 0; }
    bool hasAction(const QString &action) const;
    QStringList repairActions() const;
    /// 按安全执行顺序返回全部可修复异常项的去重动作：
    /// 先部署/启动/重载/切换等自动动作，最后打开部署安装器。
    QStringList orderedRepairActions() const;
};

/// 诊断逻辑与约定动作：
/// - 探针（detectRunning=false）或缺少桌面会话时，运行态检查降级为 Info，不执行外部命令。
/// - 只读检查不会调用 fcitx5-remote -r、rime_deployer 或写文件；修复由 SettingsService 执行。
/// - 动作：open-installer（打开部署安装器，用于安装级缺失/损坏）、deploy-rime（重新部署）、
///   reload-fcitx（重载 fcitx）、start-fcitx（启动 fcitx）、activate-rime（切到 rime 输入法）、
///   start-onboard（启动屏幕键盘）、install-rime-runtime（fcitx4 部署随包 Rime Lua 运行库）。
/// - 安装器职责（依赖安装、方案/Onboard 安装升级、方案启用、回滚卸载）不在此实现，只提供跳转入口。
class Diagnostics {
    Q_DECLARE_TR_FUNCTIONS(Diagnostics)
public:
    Diagnostics(const XdgPaths &paths, const Environment &environment);

    DiagnosticReport collect(bool detectRunning) const;

    static QString levelName(DiagnosticLevel level);
    static QString repairActionLabel(const QString &action);
    static QStringList repairActions();

private:
    XdgPaths paths_;
    Environment environment_;
};

} // namespace t9
