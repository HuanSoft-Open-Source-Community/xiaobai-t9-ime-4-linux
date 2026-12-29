// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心单实例激活共享实现（Qt5.11+/Qt6 通用，主树与 .tmp/uos-v20 同步同一份代码）。
// fcntl 记录锁保证进程唯一性；QLocalServer 命名管道负责把第二实例的激活请求送达既有窗口。
#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QThread>
#include <QtGlobal>
#include <QProcessEnvironment>
#include <QString>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

#include "t9linux/xdg_paths.h"

namespace t9 {
namespace settings_instance {

inline QString activationServerName(const QString &lockPath)
{
    if (lockPath.isEmpty())
        return QString();
    // QLocalServer 名字不得含 '\\'；Unix 域 socket 路径受 sun_path 长度限制（≈108 字节）。
    // 路径较短时直接使用 <lockPath>.ipc，否则用稳定哈希避免超长导致 listen 失败。
    const QString direct = lockPath + QStringLiteral(".ipc");
    if (direct.toUtf8().size() <= 100)
        return direct;
    quint64 hash = 14695981039346656037ULL;
    const QByteArray bytes = lockPath.toUtf8();
    for (char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 1099511628211ULL;
    }
    return QStringLiteral("t9-settings-activate-%1").arg(QString::number(hash, 16));
}

inline bool isIsolatedTestEnvironment(const QProcessEnvironment &env)
{
    // CTest 隔离夹具（fake DBUS + 专用 XDG_RUNTIME_DIR）与显式测试开关不参与单实例竞争。
    if (env.contains(QStringLiteral("T9_TEST_NO_SINGLE_INSTANCE")))
        return true;
    const QString dbus = env.value(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
    if ((dbus.startsWith(QLatin1String("unix:path="))
         || dbus.startsWith(QLatin1String("unix:abstract=")))
        && dbus.contains(QStringLiteral("t9-test")))
        return true;
    return false;
}

inline bool sendActivation(const QString &serverName)
{
    QLocalSocket socket;
    socket.connectToServer(serverName);
    if (!socket.waitForConnected(400))
        return false;
    // 在极端时序下（既有实例刚退出并关闭连接），write 后可能立即转入 UnconnectedState，
    // 此时调用 waitForBytesWritten 会输出警告并返回 false；连接建立成功且已提交写请求即视为激活送达。
    const qint64 written = socket.write("activate\n");
    socket.flush();
    // 既有实例可能在收到请求后立即关闭连接，flush() 会因对端断开返回 false；
    // 只要连接已建立且写请求被套接字接受（write 返回完整字节数）即视为激活已送达。
    const bool submitted = written == qint64(qstrlen("activate\n"));
    socket.disconnectFromServer();
    return submitted;
}

/// 返回 Primary 表示本进程获得唯一实例资格（锁已持有且激活服务已监听）；
/// 返回 ActivatedExisting 表示已向既有实例发送激活请求（调用方应以退出码 0 退出）；
/// 返回 Error 表示无法获取锁或激活通道（此时仍允许启动，避免阻断用户）。
enum class AcquireResult { Primary, ActivatedExisting, Error };

namespace detail {

/// 解析真实桌面运行时目录：XDG_RUNTIME_DIR 优先，随后 /run/user/<uid>，
/// 最后回退到 XDG_STATE_HOME，保证测试隔离夹具与真实桌面使用同一激活通道。
inline QString runtimeDirectory(const QProcessEnvironment &env)
{
    const auto clean = [](const QString &path) -> QString {
        const QString trimmed = path.trimmed();
        if (trimmed.isEmpty() || !QDir::isAbsolutePath(trimmed))
            return QString();
        return QDir::cleanPath(trimmed);
    };
    const QString xdgRuntime = clean(env.value(QStringLiteral("XDG_RUNTIME_DIR")));
    if (!xdgRuntime.isEmpty())
        return xdgRuntime;
    const QString userRuntime = QStringLiteral("/run/user/%1").arg(QString::number(::getuid()));
    if (QFileInfo(userRuntime).isDir())
        return userRuntime;
    const QString stateHome = clean(env.value(QStringLiteral("XDG_STATE_HOME")));
    if (!stateHome.isEmpty())
        return stateHome;
    return clean(env.value(QStringLiteral("HOME")));
}

} // namespace detail

inline QString lockFilePath(const QProcessEnvironment &env)
{
    const QString runtimeDir = detail::runtimeDirectory(env);
    if (runtimeDir.isEmpty())
        return QString();
    return runtimeDir + QStringLiteral("/t9-settings/") + QString::number(::getuid())
           + QStringLiteral(".lock");
}

inline AcquireResult acquire(const QString &lockPath, QLocalServer **serverOut, QString *error)
{
    const QString serverName = activationServerName(lockPath);
    if (lockPath.isEmpty() || serverName.isEmpty()) {
        if (error)
            *error = QStringLiteral("无法确定单实例锁路径");
        return AcquireResult::Error;
    }
    // 先尝试探测既有激活服务：若存在则直接请求激活并退出，避免先抢锁再把既有实例踢出。
    if (sendActivation(serverName))
        return AcquireResult::ActivatedExisting;

    const QFileInfo info(lockPath);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("无法创建单实例锁目录：%1").arg(info.absolutePath());
        return AcquireResult::Error;
    }
    const QByteArray native = QFile::encodeName(lockPath);
    const int fd = ::open(native.constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        if (error)
            *error = QStringLiteral("无法打开单实例锁文件：%1").arg(lockPath);
        return AcquireResult::Error;
    }
    struct flock lock;
    std::memset(&lock, 0, sizeof(lock));
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    if (::fcntl(fd, F_SETLK, &lock) != 0) {
        const bool contention = (errno == EACCES || errno == EAGAIN);
        ::close(fd);
        if (contention) {
            // 锁被占用但激活服务尚未监听（例如既有实例正在初始化）：短等待后重试一次。
            for (int attempt = 0; attempt < 5; ++attempt) {
                if (sendActivation(serverName))
                    return AcquireResult::ActivatedExisting;
                QThread::msleep(40);
            }
        }
        if (error) {
            *error = contention ? QStringLiteral("小白 T9 控制中心已在运行，激活失败")
                                : QStringLiteral("获取单实例锁失败：%1").arg(lockPath);
        }
        return AcquireResult::Error;
    }
    // 持有 fcntl 锁期间去除陈旧的 socket 文件并启动激活服务。
    QLocalServer::removeServer(serverName);
    // 不用 qApp：DTK5 把它重定义为 static_cast<DApplication*>(QCoreApplication::instance())，
    // 在本头未包含 DApplication 时会导致 "'DApplication' does not name a type"。
    // QCoreApplication::instance() 是 QObject*，Qt5.11+/Qt6 通用且不依赖 DTK。
    auto *server = new QLocalServer(QCoreApplication::instance());
    server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!server->listen(serverName)) {
        if (error)
            *error = QStringLiteral("无法启动单实例激活服务：%1").arg(server->errorString());
        server->deleteLater();
        ::close(fd); // 释放锁
        return AcquireResult::Error;
    }
    // 以 QObject 子类托管 fd，server 析构（进程退出）时自动解锁，兼容 Qt5.11 与 Qt6。
    class FdHolder final : public QObject {
    public:
        explicit FdHolder(int descriptor, QObject *parent)
            : QObject(parent), fd_(descriptor)
        {
        }
        ~FdHolder() override
        {
            if (fd_ >= 0) {
                struct flock unlock;
                std::memset(&unlock, 0, sizeof(unlock));
                unlock.l_type = F_UNLCK;
                unlock.l_whence = SEEK_SET;
                ::fcntl(fd_, F_SETLK, &unlock);
                ::close(fd_);
            }
        }
    private:
        int fd_ = -1;
    };
    new FdHolder(fd, server);
    if (serverOut)
        *serverOut = server;
    return AcquireResult::Primary;
}

} // namespace settings_instance
} // namespace t9
