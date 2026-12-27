// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_support.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <thread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace t9test {

namespace {

/// 每个测试进程创建一个仅监听 AF_UNIX 抽象命名空间的假会话总线：
/// 仅用于让运行状态探测观察到“有可连接的会话总线”，accept 后立即关闭连接，
/// 不解析、不回复任何 D-Bus 消息，也绝不连接宿主真实会话总线。
struct FakeSessionBus {
    int listenFd = -1;
    QByteArray address;

    FakeSessionBus()
    {
        for (int attempt = 0; attempt < 16; ++attempt) {
            char name[80];
            std::snprintf(name, sizeof(name), "t9-test-bus-%ld-%d",
                          static_cast<long>(::getpid()), attempt);
            const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            if (fd < 0) {
                return;
            }
            sockaddr_un addr;
            std::memset(&addr, 0, sizeof(addr));
            addr.sun_family = AF_UNIX;
            addr.sun_path[0] = '\0';
            const size_t nameLength = std::strlen(name);
            std::memcpy(addr.sun_path + 1, name, nameLength);
            const socklen_t length = static_cast<socklen_t>(
                    offsetof(sockaddr_un, sun_path) + 1 + nameLength);
            if (::bind(fd, reinterpret_cast<const sockaddr *>(&addr), length) == 0
                && ::listen(fd, 16) == 0) {
                listenFd = fd;
                // Qt 5.11 下 QByteArrayLiteral(...) + name 会因内建 operator+(long, char*)
                // 产生歧义告警（且可能选错重载），显式先构造再 append 兼容 Qt5/Qt6。
                address = QByteArrayLiteral("unix:abstract=");
                address.append(name);
                std::thread([fd]() {
                    for (;;) {
                        const int client = ::accept(fd, nullptr, nullptr);
                        if (client < 0) {
                            if (errno == EINTR) {
                                continue;
                            }
                            break;
                        }
                        ::close(client);
                    }
                }).detach();
                return;
            }
            ::close(fd);
        }
    }
};

/// 故意与进程同生命周期（不析构关闭），避免退出时与阻塞的 accept 线程竞争。
FakeSessionBus &fakeSessionBus()
{
    static FakeSessionBus *bus = new FakeSessionBus();
    return *bus;
}

} // namespace

QString testRoot(const QString &name)
{
    const QString base = QString::fromLocal8Bit(qgetenv("T9_TEST_TMP"));
    if (base.isEmpty() || !QDir::isAbsolutePath(base) || QDir::cleanPath(base) == QLatin1String("/")) {
        std::fprintf(stderr, "T9_TEST_TMP 未设置或不是合法绝对路径，拒绝运行测试\n");
        std::exit(2);
    }
    if (name.isEmpty() || name.contains(QLatin1String("..")) || QDir::isAbsolutePath(name)) {
        std::fprintf(stderr, "非法测试目录名：%s\n", qPrintable(name));
        std::exit(2);
    }
    const QString root = QDir::cleanPath(base) + QLatin1Char('/') + name;
    QDir existing(root);
    if (existing.exists()) {
        existing.removeRecursively();
    }
    if (!QDir().mkpath(root)) {
        std::fprintf(stderr, "无法创建测试目录：%s\n", qPrintable(root));
        std::exit(2);
    }
    return root;
}

bool writeFile(const QString &path, const QByteArray &content, int mode)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    if (file.write(content) != content.size()) {
        file.close();
        return false;
    }
    file.close();
    QFile::Permissions permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    if (mode & 0444) {
        permissions |= QFileDevice::ReadGroup | QFileDevice::ReadOther;
    }
    if (mode & 0111) {
        permissions |= QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther;
    }
    if (mode & 0044) {
        permissions |= QFileDevice::ReadGroup | QFileDevice::ReadOther;
    }
    return QFile::setPermissions(path, permissions);
}

bool writeScript(const QString &path, const QByteArray &body)
{
    return writeFile(path, QByteArray("#!/bin/sh\n") + body, 0755);
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.readAll();
}

QString shellQuote(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

bool setExecutable(const QString &path)
{
    QFile file(path);
    if (!file.exists()) {
        return false;
    }
    const QFile::Permissions current = file.permissions();
    return file.setPermissions(current | QFileDevice::ExeOwner | QFileDevice::ExeGroup
                               | QFileDevice::ExeOther);
}

QProcessEnvironment baseEnv(const QString &root, const QString &sysroot)
{
    QProcessEnvironment env;
    const FakeSessionBus &bus = fakeSessionBus();
    const QString runtimeDir = root + QStringLiteral("/xdg-runtime");
    QDir().mkpath(runtimeDir);
    env.insert(QStringLiteral("HOME"), root + QStringLiteral("/home"));
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), root + QStringLiteral("/xdg-config"));
    env.insert(QStringLiteral("XDG_DATA_HOME"), root + QStringLiteral("/xdg-data"));
    env.insert(QStringLiteral("XDG_CACHE_HOME"), root + QStringLiteral("/xdg-cache"));
    env.insert(QStringLiteral("XDG_STATE_HOME"), root + QStringLiteral("/xdg-state"));
    env.insert(QStringLiteral("XDG_RUNTIME_DIR"), runtimeDir);
    if (!bus.address.isEmpty()) {
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), QString::fromLatin1(bus.address));
    }
    env.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
    env.insert(QStringLiteral("LANG"), QStringLiteral("C.UTF-8"));
    if (!sysroot.isEmpty()) {
        env.insert(QStringLiteral("T9_SYSROOT"), sysroot);
    }
    return env;
}

int finish(const Context &ctx, const char *name)
{
    if (ctx.failures == 0) {
        std::printf("PASS %s (%d checks)\n", name, ctx.checks);
        return 0;
    }
    std::printf("FAIL %s (%d/%d checks failed)\n", name, ctx.failures, ctx.checks);
    return 1;
}

} // namespace t9test
