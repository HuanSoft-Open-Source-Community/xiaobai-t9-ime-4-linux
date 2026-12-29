// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 一键部署安装工具 - 命令行选项解析
#pragma once

#include <QString>
#include <QStringList>

namespace t9 {
namespace installer {

/// 安装器运行模式。Gui 为默认入口（原生 DTK 窗口）；其余为可脚本化的非交互入口，
/// 供集成测试、offscreen 截图与人工排查使用。
enum class RunMode {
    Gui,
    Check,
    Install,
    Uninstall,
    DepsPlan,
    InstallDeps,
    Screenshot,
    SelfTest,
};

struct CliOptions {
    RunMode mode = RunMode::Gui;
    bool json = false;
    bool yes = false;
    bool force = false;
    bool noOnboard = false;
    bool noDeploy = false;
    bool noReload = false;
    bool noConfigureFcitx = false;
    bool noEnableSchema = false;
    bool help = false;
    bool version = false;
    /// auto、fcitx5 或 fcitx4（同时接受 5/4 简写）。
    QString framework = QStringLiteral("auto");
    /// 界面语言：auto（默认：T9_LANG > 系统 locale > zh_CN）、zh_CN 或 en_US。
    QString language = QStringLiteral("auto");
    QString schemeDir;
    QString resourcesDir;
    /// --screenshot 的输出文件路径。
    QString outputPath;
    /// --screenshot 的页面索引（0 环境检查，1 安装，2 卸载与回滚，3 诊断日志）。
    int page = 0;
    /// --uninstall 指定事务 ID；为空时恢复最近一次安装事务。
    QString transactionId;
};

/// 解析命令行参数（不含 argv[0]）。成功返回 true；失败返回 false 并在 error 写入中文原因。
/// 约束：
///   - 多个操作模式互斥；
///   - 非交互写入模式（--install、--uninstall、--install-deps）必须显式追加 --yes；
///   - --json 只能用于非交互查询/执行模式；
///   - --transaction 只能与 --uninstall 一起使用；
///   - --page 只能与 --screenshot 一起使用，取值 0..3。
bool parseCliOptions(const QStringList &arguments, CliOptions *options, QString *error);

QString cliUsage(const QString &programName);
QString cliVersion();

} // namespace installer
} // namespace t9
