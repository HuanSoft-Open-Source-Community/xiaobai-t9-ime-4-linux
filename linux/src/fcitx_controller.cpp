// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/fcitx_controller.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <QRegularExpression>

#include <cerrno>
#include <cstddef>
#include <cstring>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace t9 {

namespace {

constexpr int kBusProbeTimeoutMs = 150;

bool isRegularFile(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() && info.isFile();
}

bool isValidImName(const QString &imName)
{
    if (imName.isEmpty() || imName.startsWith(QLatin1Char('-'))) {
        return false;
    }
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.@-]*$"));
    return re.match(imName).hasMatch();
}

ProcessResult invalidCommandResult(const QString &error)
{
    ProcessResult result;
    result.started = false;
    result.exitCode = -1;
    result.errorString = error;
    return result;
}

bool connectUnixAddress(const QByteArray &name, bool abstract, int timeoutMs)
{
    if (name.isEmpty()) {
        return false;
    }
    sockaddr_un address;
    std::memset(&address, 0, sizeof(address));
    const int capacity = static_cast<int>(sizeof(address.sun_path));
    if (name.size() > capacity - (abstract ? 2 : 1)) {
        return false;
    }
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return false;
    }
    address.sun_family = AF_UNIX;
    socklen_t length = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path));
    if (abstract) {
        address.sun_path[0] = '\0';
        std::memcpy(address.sun_path + 1, name.constData(), static_cast<size_t>(name.size()));
        length = static_cast<socklen_t>(length + 1 + name.size());
    } else {
        std::memcpy(address.sun_path, name.constData(), static_cast<size_t>(name.size()));
        length = static_cast<socklen_t>(length + name.size() + 1);
    }
    bool reachable = false;
    const int connected = ::connect(fd, reinterpret_cast<const sockaddr *>(&address), length);
    if (connected == 0) {
        reachable = true;
    } else if (errno == EINPROGRESS || errno == EAGAIN || errno == EWOULDBLOCK) {
        pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLOUT;
        pfd.revents = 0;
        int polled = 0;
        do {
            polled = ::poll(&pfd, 1, timeoutMs);
        } while (polled < 0 && errno == EINTR);
        if (polled > 0) {
            int errorCode = 0;
            socklen_t errorSize = sizeof(errorCode);
            if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &errorCode, &errorSize) == 0
                && errorCode == 0) {
                reachable = true;
            }
        }
    }
    ::close(fd);
    return reachable;
}

QByteArray decodeBusValue(const QString &value)
{
    const QByteArray raw = value.toUtf8();
    QByteArray decoded;
    decoded.reserve(raw.size());
    for (int i = 0; i < raw.size(); ++i) {
        if (raw.at(i) == '%' && i + 2 < raw.size()) {
            bool highOk = false;
            bool lowOk = false;
            const int high = QString::fromLatin1(raw.mid(i + 1, 1)).toInt(&highOk, 16);
            const int low = QString::fromLatin1(raw.mid(i + 2, 1)).toInt(&lowOk, 16);
            if (highOk && lowOk) {
                decoded.append(static_cast<char>((high << 4) | low));
                i += 2;
                continue;
            }
        }
        decoded.append(raw.at(i));
    }
    return decoded;
}

/// Qt 5.12 兼容：使用默认 split（保留空项）再手动跳过空项，避免 Qt 5.14 才有的
/// SkipEmptyParts / KeepEmptyParts 重载参数。
QStringList splitSkipEmptyParts(const QString &text, QChar separator)
{
    const QStringList rawParts = text.split(separator);
    QStringList parts;
    parts.reserve(rawParts.size());
    for (const QString &part : rawParts) {
        if (!part.isEmpty()) {
            parts.append(part);
        }
    }
    return parts;
}

/// 只探测 AF_UNIX 会话总线是否可连接；不启动 dbus-launch，不发送任何消息。
bool sessionBusReachable(const QProcessEnvironment &env, int timeoutMs)
{
    const QString rawAddress = env.value(QStringLiteral("DBUS_SESSION_BUS_ADDRESS")).trimmed();
    const QString runtimeDir = env.value(QStringLiteral("XDG_RUNTIME_DIR")).trimmed();
    if (rawAddress.isEmpty()) {
        if (runtimeDir.isEmpty()) {
            return false;
        }
        return connectUnixAddress(QFile::encodeName(runtimeDir + QStringLiteral("/bus")), false,
                                  timeoutMs);
    }
    const QStringList entries = splitSkipEmptyParts(rawAddress, QLatin1Char(';'));
    for (const QString &entry : entries) {
        const QString trimmed = entry.trimmed();
        const int colon = trimmed.indexOf(QLatin1Char(':'));
        if (colon <= 0 || trimmed.left(colon) != QLatin1String("unix")) {
            continue;
        }
        const QStringList pairs = splitSkipEmptyParts(trimmed.mid(colon + 1), QLatin1Char(','));
        for (const QString &pair : pairs) {
            const int equals = pair.indexOf(QLatin1Char('='));
            if (equals <= 0) {
                continue;
            }
            const QString key = pair.left(equals);
            const QString value = pair.mid(equals + 1);
            if (key == QLatin1String("path")) {
                if (connectUnixAddress(decodeBusValue(value), false, timeoutMs)) {
                    return true;
                }
            } else if (key == QLatin1String("abstract")) {
                if (connectUnixAddress(decodeBusValue(value), true, timeoutMs)) {
                    return true;
                }
            } else if (key == QLatin1String("runtime") && value == QLatin1String("yes")) {
                if (!runtimeDir.isEmpty()
                    && connectUnixAddress(QFile::encodeName(runtimeDir + QStringLiteral("/bus")),
                                          false, timeoutMs)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool isNumericName(const QString &name)
{
    if (name.isEmpty()) {
        return false;
    }
    for (const QChar ch : name) {
        if (!ch.isDigit()) {
            return false;
        }
    }
    return true;
}

/// 只读检查 /proc：是否存在 comm 为 fcitx5 且 XDG_RUNTIME_DIR 与当前环境一致的进程。
bool hasFcitx5Process(const QProcessEnvironment &env)
{
    const QString runtimeDir = env.value(QStringLiteral("XDG_RUNTIME_DIR")).trimmed();
    if (runtimeDir.isEmpty()) {
        return false;
    }
    const QByteArray expected = QByteArrayLiteral("XDG_RUNTIME_DIR=") + runtimeDir.toUtf8();
    const QFileInfoList entries = QDir(QStringLiteral("/proc")).entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        if (!isNumericName(name)) {
            continue;
        }
        QFile comm(QStringLiteral("/proc/") + name + QStringLiteral("/comm"));
        if (!comm.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray commName = comm.readAll().trimmed();
        comm.close();
        if (commName != QByteArrayLiteral("fcitx5")) {
            continue;
        }
        QFile environ(QStringLiteral("/proc/") + name + QStringLiteral("/environ"));
        if (!environ.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QList<QByteArray> variables = environ.readAll().split('\0');
        environ.close();
        for (const QByteArray &variable : variables) {
            if (variable == expected) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

FcitxController::FcitxController(FcitxFramework framework, const XdgPaths &paths)
    : framework_(framework)
    , paths_(paths)
{
}

QString FcitxController::configDir() const
{
    return paths_.fcitxConfigDir(framework_);
}

QString FcitxController::profilePath() const
{
    return paths_.fcitxProfilePath(framework_);
}

QString FcitxController::rimeUserDir() const
{
    return paths_.rimeUserDir(framework_);
}

QString FcitxController::remoteExecutable() const
{
    switch (framework_) {
    case FcitxFramework::Fcitx5:
        return QStringLiteral("fcitx5-remote");
    case FcitxFramework::Fcitx4:
        return QStringLiteral("fcitx-remote");
    case FcitxFramework::Unknown:
        break;
    }
    return QString();
}

QString FcitxController::daemonExecutable() const
{
    switch (framework_) {
    case FcitxFramework::Fcitx5:
        return QStringLiteral("fcitx5");
    case FcitxFramework::Fcitx4:
        return QStringLiteral("fcitx");
    case FcitxFramework::Unknown:
        break;
    }
    return QString();
}

bool FcitxController::isRimeAddonAvailable(QString *detail) const
{
    if (framework_ == FcitxFramework::Unknown) {
        if (detail) {
            *detail = QStringLiteral("未指定输入法框架（fcitx4/fcitx5）");
        }
        return false;
    }
    const QStringList dataDirs = paths_.dataDirs();
    if (framework_ == FcitxFramework::Fcitx5) {
        QStringList addonHits;
        QStringList inputMethodHits;
        for (const QString &dataDir : dataDirs) {
            const QString addon = dataDir + QStringLiteral("/fcitx5/addon/rime.conf");
            const QString inputMethod = dataDir + QStringLiteral("/fcitx5/inputmethod/rime.conf");
            if (isRegularFile(addon)) {
                addonHits.append(addon);
            }
            if (isRegularFile(inputMethod)) {
                inputMethodHits.append(inputMethod);
            }
            if (isRegularFile(addon) && isRegularFile(inputMethod)) {
                if (detail) {
                    *detail = QStringLiteral("发现 fcitx5 Rime 插件：%1，%2").arg(addon, inputMethod);
                }
                return true;
            }
        }
        if (detail) {
            if (addonHits.isEmpty() && inputMethodHits.isEmpty()) {
                *detail = QStringLiteral("未发现 fcitx5 Rime 插件配置（fcitx5/addon/rime.conf 与 fcitx5/inputmethod/rime.conf）");
            } else if (addonHits.isEmpty()) {
                *detail = QStringLiteral("缺少 fcitx5/addon/rime.conf（已发现 %1）").arg(inputMethodHits.join(QStringLiteral(", ")));
            } else {
                *detail = QStringLiteral("缺少 fcitx5/inputmethod/rime.conf（已发现 %1）").arg(addonHits.join(QStringLiteral(", ")));
            }
        }
        return false;
    }
    // fcitx4：设计适配（未在 fcitx4 环境验证）。
    for (const QString &dataDir : dataDirs) {
        const QString addon = dataDir + QStringLiteral("/fcitx/addon/fcitx-rime.conf");
        if (isRegularFile(addon)) {
            if (detail) {
                *detail = QStringLiteral("发现 fcitx4 Rime 插件配置：%1").arg(addon);
            }
            return true;
        }
    }
    if (detail) {
        *detail = QStringLiteral("未发现 fcitx4 Rime 插件配置（fcitx/addon/fcitx-rime.conf；fcitx4 路径为设计适配，未验证）");
    }
    return false;
}

Command FcitxController::checkRunningCommand() const
{
    Command command;
    if (framework_ == FcitxFramework::Unknown) {
        return command;
    }
    const QString remote = Executables::find(remoteExecutable(), paths_.environment());
    if (remote.isEmpty()) {
        return command;
    }
    command.program = remote;
    command.environment = paths_.environment();
    if (framework_ == FcitxFramework::Fcitx5) {
        command.arguments << QStringLiteral("--check");
    }
    return command;
}

Command FcitxController::reloadCommand() const
{
    Command command;
    if (framework_ == FcitxFramework::Unknown) {
        return command;
    }
    const QString remote = Executables::find(remoteExecutable(), paths_.environment());
    if (remote.isEmpty()) {
        return command;
    }
    command.program = remote;
    command.environment = paths_.environment();
    command.arguments << QStringLiteral("-r");
    return command;
}

Command FcitxController::startCommand() const
{
    Command command;
    if (framework_ == FcitxFramework::Unknown) {
        return command;
    }
    const QString daemon = Executables::find(daemonExecutable(), paths_.environment());
    if (daemon.isEmpty()) {
        return command;
    }
    command.program = daemon;
    command.environment = paths_.environment();
    command.arguments << QStringLiteral("-d");
    return command;
}

Command FcitxController::activateInputMethodCommand(const QString &imName) const
{
    Command command;
    if (framework_ == FcitxFramework::Unknown || !isValidImName(imName)) {
        return command;
    }
    const QString remote = Executables::find(remoteExecutable(), paths_.environment());
    if (remote.isEmpty()) {
        return command;
    }
    command.program = remote;
    command.environment = paths_.environment();
    command.arguments << QStringLiteral("-s") << imName;
    return command;
}

bool FcitxController::isRunning(QString *error, int timeoutMs) const
{
    if (error) {
        error->clear();
    }
    if (framework_ == FcitxFramework::Unknown) {
        if (error) {
            *error = QStringLiteral("未指定输入法框架（fcitx4/fcitx5）");
        }
        return false;
    }
    const Command command = checkRunningCommand();
    if (!command.isValid()) {
        if (error) {
            *error = QStringLiteral("未找到 %1").arg(remoteExecutable());
        }
        return false;
    }
    const ProcessResult result = Process::run(command, timeoutMs);
    if (!result.started) {
        if (error) {
            *error = QStringLiteral("无法执行 %1：%2").arg(remoteExecutable(), result.errorString);
        }
        return false;
    }
    if (result.timedOut) {
        if (error) {
            *error = QStringLiteral("检查 fcitx 运行状态超时（%1 ms）").arg(timeoutMs);
        }
        return false;
    }
    const QString output = result.stdoutText().trimmed();
    if (framework_ == FcitxFramework::Fcitx4) {
        // fcitx4（UOS V20 已验证）：fcitx-remote 无参数退出 0 且输出 0/1/2 时，
        // 均表示守护进程正在运行（0=未激活/关闭，1=未激活，2=激活）；
        // 仅非 0 退出码表示未运行，此处不附加错误。
        if (result.exitCode != 0) {
            return false;
        }
        if (output == QLatin1String("0") || output == QLatin1String("1")
            || output == QLatin1String("2")) {
            return true;
        }
        if (error) {
            *error = output.isEmpty()
                    ? QStringLiteral("无法确认 fcitx4 运行状态（fcitx-remote 无输出）")
                    : QStringLiteral("fcitx-remote 返回无法识别的状态输出：%1").arg(output.left(80));
        }
        return false;
    }

    if (result.exitCode != 0) {
        return false;
    }
    const QProcessEnvironment &env = paths_.environment();
    const bool busReachable = sessionBusReachable(env, kBusProbeTimeoutMs);
    const bool processVisible = hasFcitx5Process(env);
    if (output.isEmpty()) {
        // 部分版本/包装器 --check 成功时不输出；必须至少有总线或进程证据。
        if (busReachable || processVisible) {
            return true;
        }
        if (error) {
            *error = QStringLiteral("无法确认 fcitx5 正在运行：会话总线不可用且未发现匹配的 fcitx5 进程");
        }
        return false;
    }
    if (output == QLatin1String("1")) {
        // 真实 fcitx5-remote --check 单独使用时会附带输出当前状态（0/1/2）。
        // 状态 1 在无进程/无可用总线的环境中不得误报运行中；只有总线与进程证据同时成立才视为运行中。
        return busReachable && processVisible;
    }
    if (output == QLatin1String("0") || output == QLatin1String("2")) {
        if (busReachable || processVisible) {
            return true;
        }
        if (error) {
            *error = QStringLiteral("无法确认 fcitx5 正在运行：会话总线不可用且未发现匹配的 fcitx5 进程");
        }
        return false;
    }
    if (error) {
        *error = QStringLiteral("fcitx5-remote --check 返回无法识别的输出：%1").arg(output.left(80));
    }
    return false;
}

ProcessResult FcitxController::reload(int timeoutMs) const
{
    if (framework_ == FcitxFramework::Unknown) {
        return invalidCommandResult(QStringLiteral("未指定输入法框架（fcitx4/fcitx5）"));
    }
    QString runningError;
    if (!isRunning(&runningError)) {
        if (!runningError.isEmpty()) {
            return invalidCommandResult(QStringLiteral("无法确认 %1 正在运行，已取消重载：%2")
                                                .arg(displayName(), runningError));
        }
        return invalidCommandResult(QStringLiteral("%1 未在运行，已取消重载").arg(displayName()));
    }
    const Command command = reloadCommand();
    if (!command.isValid()) {
        return invalidCommandResult(QStringLiteral("未找到 %1").arg(remoteExecutable()));
    }
    return Process::run(command, timeoutMs);
}

ProcessResult FcitxController::start(int timeoutMs) const
{
    if (framework_ == FcitxFramework::Unknown) {
        return invalidCommandResult(QStringLiteral("未指定输入法框架（fcitx4/fcitx5）"));
    }
    const Command command = startCommand();
    if (!command.isValid()) {
        return invalidCommandResult(QStringLiteral("未找到 %1").arg(daemonExecutable()));
    }
    return Process::run(command, timeoutMs);
}

ProcessResult FcitxController::activateInputMethod(const QString &imName, int timeoutMs) const
{
    if (framework_ == FcitxFramework::Unknown) {
        return invalidCommandResult(QStringLiteral("未指定输入法框架（fcitx4/fcitx5）"));
    }
    if (!isValidImName(imName)) {
        return invalidCommandResult(QStringLiteral("输入法标识不合法：%1").arg(imName));
    }
    const Command command = activateInputMethodCommand(imName);
    if (!command.isValid()) {
        return invalidCommandResult(QStringLiteral("未找到 %1").arg(remoteExecutable()));
    }
    return Process::run(command, timeoutMs);
}

Command FcitxController::exitCommand() const
{
    Command command;
    if (framework_ == FcitxFramework::Unknown) {
        return command;
    }
    const QString remote = Executables::find(remoteExecutable(), paths_.environment());
    if (remote.isEmpty()) {
        return command;
    }
    command.program = remote;
    command.environment = paths_.environment();
    command.arguments << QStringLiteral("-e");
    return command;
}

ProcessResult FcitxController::exitDaemon(int timeoutMs) const
{
    if (framework_ == FcitxFramework::Unknown) {
        return invalidCommandResult(QStringLiteral("未指定输入法框架（fcitx4/fcitx5）"));
    }
    QString runningError;
    if (!isRunning(&runningError)) {
        if (!runningError.isEmpty()) {
            return invalidCommandResult(QStringLiteral("无法确认 %1 正在运行，已取消退出：%2")
                                                .arg(displayName(), runningError));
        }
        ProcessResult notRunning;
        notRunning.started = true;
        notRunning.exitCode = 0;
        return notRunning;
    }
    const Command command = exitCommand();
    if (!command.isValid()) {
        return invalidCommandResult(QStringLiteral("未找到 %1").arg(remoteExecutable()));
    }
    return Process::run(command, timeoutMs);
}

ProcessResult FcitxController::restart(int exitTimeoutMs, int startTimeoutMs) const
{
    if (framework_ == FcitxFramework::Unknown) {
        return invalidCommandResult(QStringLiteral("未指定输入法框架（fcitx4/fcitx5）"));
    }
    const ProcessResult exitResult = exitDaemon(exitTimeoutMs);
    if (!exitResult.success()) {
        return exitResult;
    }
    // 等待旧进程真正退出（最多 3 秒），避免新守护进程与旧实例争抢 userdb/LOCK。
    // 契约 §3.10：超时不得继续启动新进程，必须如实报错。
    bool exited = false;
    for (int i = 0; i < 30; ++i) {
        if (!isRunning(nullptr, 1000)) {
            exited = true;
            break;
        }
        QThread::msleep(100);
    }
    if (!exited) {
        ProcessResult timedOut;
        timedOut.started = true;
        timedOut.timedOut = true;
        timedOut.exitCode = -1;
        timedOut.errorString = QStringLiteral("等待旧 %1 进程退出超时，已取消重新启动以避免 userdb 锁冲突")
                                   .arg(displayName());
        return timedOut;
    }
    return start(startTimeoutMs);
}

} // namespace t9
