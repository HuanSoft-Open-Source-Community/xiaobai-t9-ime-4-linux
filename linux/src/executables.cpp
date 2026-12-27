// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/process.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>

#include "t9linux/xdg_paths.h"

namespace t9 {

namespace {

bool isShellSafe(QChar ch)
{
    const ushort u = ch.unicode();
    if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')) {
        return true;
    }
    switch (u) {
    case '_':
    case '@':
    case '%':
    case '+':
    case '=':
    case ':':
    case ',':
    case '.':
    case '/':
    case '-':
        return true;
    default:
        return false;
    }
}

} // namespace

QStringList Command::toCommandLine() const
{
    QStringList line;
    line.append(program);
    line.append(arguments);
    return line;
}

QString Command::displayString() const
{
    QStringList parts;
    parts.append(Process::quote(program));
    for (const QString &arg : arguments) {
        parts.append(Process::quote(arg));
    }
    return parts.join(QLatin1Char(' '));
}

QString ProcessResult::stdoutText() const
{
    return QString::fromLocal8Bit(standardOutput);
}

QString ProcessResult::stderrText() const
{
    return QString::fromLocal8Bit(standardError);
}

QString ProcessResult::summary() const
{
    if (!started) {
        return QStringLiteral("无法启动命令：%1").arg(errorString);
    }
    if (timedOut) {
        return QStringLiteral("命令执行超时");
    }
    if (exitCode == 0) {
        return QStringLiteral("命令执行成功");
    }
    QString detail = stderrText().trimmed();
    if (detail.isEmpty()) {
        detail = stdoutText().trimmed();
    }
    if (detail.isEmpty()) {
        detail = errorString;
    }
    if (detail.size() > 300) {
        detail = detail.left(300) + QStringLiteral("…");
    }
    return QStringLiteral("命令退出码 %1：%2").arg(exitCode).arg(detail);
}

QString Process::quote(const QString &argument)
{
    if (argument.isEmpty()) {
        return QStringLiteral("''");
    }
    bool safe = true;
    for (const QChar ch : argument) {
        if (!isShellSafe(ch)) {
            safe = false;
            break;
        }
    }
    if (safe) {
        return argument;
    }
    QString escaped = argument;
    escaped.replace(QLatin1String("'"), QLatin1String("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

ProcessResult Process::run(const QString &program, const QStringList &arguments, int timeoutMs)
{
    Command command;
    command.program = program;
    command.arguments = arguments;
    return run(command, timeoutMs);
}

ProcessResult Process::run(const Command &command, int timeoutMs)
{
    ProcessResult result;
    if (!command.isValid()) {
        result.errorString = QStringLiteral("命令为空");
        return result;
    }

    QProcess process;
    process.setProgram(command.program);
    process.setArguments(command.arguments);
    if (!command.workingDirectory.isEmpty()) {
        process.setWorkingDirectory(command.workingDirectory);
    }
    if (!command.environment.isEmpty()) {
        process.setProcessEnvironment(command.environment);
    }
    process.setProcessChannelMode(QProcess::SeparateChannels);

    QElapsedTimer timer;
    timer.start();
    process.start();
    const int startBudget = timeoutMs > 0 ? timeoutMs : 10000;
    if (!process.waitForStarted(startBudget)) {
        result.errorString = process.errorString();
        return result;
    }
    result.started = true;

    int finishBudget = -1;
    if (timeoutMs > 0) {
        finishBudget = timeoutMs - static_cast<int>(timer.elapsed());
        if (finishBudget < 1) {
            finishBudget = 1;
        }
    }
    if (!process.waitForFinished(finishBudget)) {
        if (process.state() != QProcess::NotRunning) {
            result.timedOut = true;
            result.errorString = QStringLiteral("命令执行超时（%1 ms）").arg(timeoutMs);
            process.kill();
            process.waitForFinished(1000);
        } else {
            result.errorString = process.errorString();
        }
    }

    result.standardOutput = process.readAllStandardOutput();
    result.standardError = process.readAllStandardError();

    if (result.timedOut) {
        result.exitCode = -1;
        return result;
    }
    if (process.exitStatus() == QProcess::CrashExit) {
        result.exitCode = -1;
        result.errorString = process.errorString().isEmpty()
                ? QStringLiteral("进程异常终止")
                : process.errorString();
        return result;
    }
    result.exitCode = process.exitCode();
    if (result.exitCode != 0 && result.errorString.isEmpty()) {
        result.errorString = process.errorString();
    }
    return result;
}

QStringList Executables::searchDirectories(const QProcessEnvironment &environment)
{
    const XdgPaths paths(environment);
    QStringList result;
    const QString pathValue = environment.value(QStringLiteral("PATH"));
    QStringList raw;
    if (pathValue.isEmpty()) {
        raw << QStringLiteral("/usr/local/bin") << QStringLiteral("/usr/bin") << QStringLiteral("/bin")
            << QStringLiteral("/usr/local/sbin") << QStringLiteral("/usr/sbin") << QStringLiteral("/sbin");
    } else {
        raw = pathValue.split(QLatin1Char(':'));
    }
    for (const QString &entry : raw) {
        if (!entry.startsWith(QLatin1Char('/'))) {
            continue;
        }
        const QString mapped = paths.resolveSystemPath(entry);
        if (!mapped.isEmpty() && !result.contains(mapped)) {
            result.append(mapped);
        }
    }
    static const char *const systemDirs[] = {
        "/usr/local/bin", "/usr/bin", "/bin", "/usr/local/sbin", "/usr/sbin", "/sbin",
    };
    for (const char *dir : systemDirs) {
        const QString mapped = paths.resolveSystemPath(QString::fromLatin1(dir));
        if (!mapped.isEmpty() && !result.contains(mapped)) {
            result.append(mapped);
        }
    }
    return result;
}

QString Executables::find(const QString &name, const QProcessEnvironment &environment)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }
    if (trimmed.contains(QLatin1Char('/'))) {
        const XdgPaths paths(environment);
        const QString candidate = paths.resolveSystemPath(trimmed);
        QFileInfo info(candidate);
        if (info.isFile() && info.isExecutable()) {
            return candidate;
        }
        return QString();
    }
    const QStringList dirs = searchDirectories(environment);
    for (const QString &dir : dirs) {
        const QString candidate = dir + QLatin1Char('/') + trimmed;
        QFileInfo info(candidate);
        if (info.isFile() && info.isExecutable()) {
            return candidate;
        }
    }
    return QString();
}

QString Executables::find(const QString &name)
{
    return find(name, QProcessEnvironment::systemEnvironment());
}

} // namespace t9
