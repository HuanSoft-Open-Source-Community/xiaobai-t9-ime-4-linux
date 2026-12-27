// SPDX-License-Identifier: GPL-3.0-or-later
// 外部命令封装与可执行文件解析。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <functional>

namespace t9 {

/// 一条待执行的外部命令。仅描述命令，不隐含执行。
struct Command {
    QString program;
    QStringList arguments;
    QString workingDirectory;
    /// 可选：子进程环境快照（例如 XdgPaths::environment()）。为空时继承当前进程环境。
    QProcessEnvironment environment;

    bool isValid() const { return !program.trimmed().isEmpty(); }
    /// program 与 arguments 组成的参数向量（不含工作目录）。
    QStringList toCommandLine() const;
    /// 供日志/界面展示的可读字符串（含必要的 shell 风格引号）。
    QString displayString() const;
};

/// 命令执行结果。
struct ProcessResult {
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    QByteArray standardOutput;
    QByteArray standardError;
    QString errorString;

    bool success() const { return started && !timedOut && exitCode == 0; }
    QString stdoutText() const;
    QString stderrText() const;
    /// 简短诊断文本，适合展示在界面或写入错误信息。
    QString summary() const;
};

/// 可注入的命令执行器，便于单元测试替换真实进程。
using ProcessRunner = std::function<ProcessResult(const Command &, int timeoutMs)>;

class Process {
public:
    static ProcessResult run(const Command &command, int timeoutMs = 10000);
    static ProcessResult run(const QString &program, const QStringList &arguments, int timeoutMs = 10000);
    /// 只做语法层面的 shell 风格引用，供 displayString 使用。
    static QString quote(const QString &argument);
};

/// 可执行文件查找。只读探测，不执行任何程序。
class Executables {
public:
    /// 解析顺序：若 name 含 '/' 则直接检查该路径；否则依次搜索 PATH 与系统标准目录
    /// （/usr/local/bin、/usr/bin、/bin、/usr/local/sbin、/usr/sbin、/sbin）。
    /// PATH 中的 /usr 等系统目录会按 T9_SYSROOT 映射。找不到返回空字符串。
    static QString find(const QString &name, const QProcessEnvironment &environment);
    static QString find(const QString &name);
    static QStringList searchDirectories(const QProcessEnvironment &environment);
};

} // namespace t9
