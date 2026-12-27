// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/onboard_adapter.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

#include "t9linux/app_identity.h"

namespace t9 {

namespace {

QStringList layoutsInDir(const QString &dirPath)
{
    QStringList result;
    if (dirPath.isEmpty()) {
        return result;
    }
    QDir dir(dirPath);
    if (!dir.exists()) {
        return result;
    }
    const QFileInfoList files = dir.entryInfoList(QStringList() << QStringLiteral("*.onboard"),
                                                  QDir::Files | QDir::Readable,
                                                  QDir::Name);
    for (const QFileInfo &file : files) {
        const QString base = file.completeBaseName();
        if (!base.isEmpty() && !result.contains(base)) {
            result.append(base);
        }
    }
    return result;
}

bool isValidLayoutName(const QString &layout)
{
    if (layout.isEmpty() || layout.startsWith(QLatin1Char('-')) || layout.contains(QLatin1Char('/'))
        || layout.contains(QLatin1Char('\\')) || layout.contains(QLatin1String(".."))) {
        return false;
    }
    return !layout.contains(QRegularExpression(QStringLiteral("\\s")));
}

void setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

} // namespace

OnboardAdapter::OnboardAdapter(const XdgPaths &paths)
    : paths_(paths)
{
}

QString OnboardAdapter::executable() const
{
    return Executables::find(QStringLiteral("onboard"), paths_.environment());
}

QString OnboardAdapter::findWrapperExecutable(const QString &appDir, const XdgPaths &paths)
{
    const QString name = app_identity::keyboardExecutableName();
    QStringList candidates;
    if (!appDir.isEmpty()) {
        const QString cleanAppDir = QDir::cleanPath(appDir);
        candidates.append(cleanAppDir + QLatin1Char('/') + name);
        const QString siblingBin =
            QDir::cleanPath(cleanAppDir + QStringLiteral("/../bin/") + name);
        if (!candidates.contains(siblingBin)) {
            candidates.append(siblingBin);
        }
    }
    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.isFile() && info.isExecutable()) {
            return info.absoluteFilePath();
        }
    }
    return Executables::find(name, paths.environment());
}

QString OnboardAdapter::wrapperExecutable() const
{
    QString appDir;
    if (QCoreApplication::instance()) {
        appDir = QCoreApplication::applicationDirPath();
    }
    return findWrapperExecutable(appDir, paths_);
}

bool OnboardAdapter::isInstalled() const
{
    return !executable().isEmpty();
}

QString OnboardAdapter::userLayoutsDir() const
{
    return paths_.dataDir(QStringLiteral("onboard")) + QStringLiteral("/layouts");
}

QStringList OnboardAdapter::systemLayoutsDirs() const
{
    return paths_.onboardLayoutDirs();
}

QString OnboardAdapter::layoutsDir() const
{
    const QString userDir = userLayoutsDir();
    if (QFileInfo(userDir).isDir()) {
        return userDir;
    }
    const QStringList systemDirs = systemLayoutsDirs();
    for (const QString &dir : systemDirs) {
        if (QFileInfo(dir).isDir()) {
            return dir;
        }
    }
    return userDir;
}

QStringList OnboardAdapter::availableLayouts() const
{
    QSet<QString> seen;
    QStringList result;
    QList<QString> dirs;
    dirs.append(userLayoutsDir());
    dirs.append(systemLayoutsDirs());
    for (const QString &dir : dirs) {
        const QStringList layouts = layoutsInDir(dir);
        for (const QString &layout : layouts) {
            if (!seen.contains(layout)) {
                seen.insert(layout);
                result.append(layout);
            }
        }
    }
    result.sort(Qt::CaseSensitive);
    return result;
}

bool OnboardAdapter::isLayoutAvailable(const QString &layout) const
{
    if (!isValidLayoutName(layout)) {
        return false;
    }
    return availableLayouts().contains(layout);
}

QString OnboardAdapter::defaultLayout() const
{
    const QStringList layouts = availableLayouts();
    if (layouts.isEmpty()) {
        return QString();
    }
    const QStringList preferred = {
        QStringLiteral("xiaobai-t9"),
        QStringLiteral("Phone"),
        QStringLiteral("Compact"),
    };
    for (const QString &candidate : preferred) {
        if (layouts.contains(candidate)) {
            return candidate;
        }
    }
    return layouts.first();
}

QString OnboardAdapter::gsettingsExecutable() const
{
    return Executables::find(QStringLiteral("gsettings"), paths_.environment());
}

Command OnboardAdapter::setLayoutCommand(const QString &layout, QString *error) const
{
    if (error) {
        error->clear();
    }
    if (!isLayoutAvailable(layout)) {
        setError(error, QStringLiteral("onboard 布局不可用：%1").arg(layout));
        return Command();
    }
    const QString gsettings = gsettingsExecutable();
    if (gsettings.isEmpty()) {
        setError(error, QStringLiteral("未找到 gsettings 可执行文件"));
        return Command();
    }
    Command command;
    command.program = gsettings;
    command.arguments = QStringList() << QStringLiteral("set") << QStringLiteral("org.onboard")
                                      << QStringLiteral("layout") << layout;
    return command;
}

Command OnboardAdapter::startCommand(const OnboardLaunchOptions &options, QString *error) const
{
    if (error) {
        error->clear();
    }
    const QString exe = executable();
    if (exe.isEmpty()) {
        setError(error, QStringLiteral("未找到 onboard 可执行文件"));
        return Command();
    }
    QString layout = options.layout.trimmed();
    if (layout.isEmpty()) {
        layout = defaultLayout();
    }
    if (layout.isEmpty()) {
        setError(error, QStringLiteral("没有可用的 onboard 布局"));
        return Command();
    }
    if (!isLayoutAvailable(layout)) {
        setError(error, QStringLiteral("onboard 布局不存在：%1").arg(layout));
        return Command();
    }
    QStringList arguments;
    arguments << QStringLiteral("--layout") << layout;
    if (!options.size.trimmed().isEmpty()) {
        static const QRegularExpression sizeRe(QStringLiteral("^([1-9][0-9]*)x([1-9][0-9]*)$"));
        const QRegularExpressionMatch match = sizeRe.match(options.size.trimmed());
        if (!match.hasMatch()) {
            setError(error, QStringLiteral("onboard 尺寸格式应为 宽x高（正整数）：%1").arg(options.size));
            return Command();
        }
        arguments << QStringLiteral("--size") << options.size.trimmed();
    }
    if (options.xidMode) {
        arguments << QStringLiteral("--xid");
    }
    for (const QString &extra : options.extraArguments) {
        if (extra.contains(QLatin1Char('\n')) || extra.contains(QLatin1Char('\r'))) {
            setError(error, QStringLiteral("附加参数包含非法换行"));
            return Command();
        }
        arguments.append(extra);
    }
    Command command;
    const QString wrapper = wrapperExecutable();
    command.program = wrapper.isEmpty() ? exe : wrapper;
    command.arguments = arguments;
    return command;
}

bool OnboardAdapter::start(const OnboardLaunchOptions &options, QString *error) const
{
    if (error) {
        error->clear();
    }
    QString buildError;
    const Command command = startCommand(options, &buildError);
    if (!command.isValid()) {
        setError(error, buildError.isEmpty() ? QStringLiteral("无法构建 onboard 启动命令") : buildError);
        return false;
    }
    if (!QProcess::startDetached(command.program, command.arguments)) {
        setError(error, QStringLiteral("无法启动 onboard（程序：%1）").arg(command.program));
        return false;
    }
    return true;
}

bool OnboardAdapter::isRunning(QString *error) const
{
    if (error) {
        error->clear();
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setError(error, QStringLiteral("无法连接会话 D-Bus：%1").arg(bus.lastError().message()));
        return false;
    }
    QDBusConnectionInterface *iface = bus.interface();
    if (!iface) {
        setError(error, QStringLiteral("无法获取会话 D-Bus 接口"));
        return false;
    }
    const QDBusReply<bool> reply = iface->isServiceRegistered(dbusService());
    if (!reply.isValid()) {
        setError(error, QStringLiteral("查询 %1 服务失败：%2").arg(dbusService(), reply.error().message()));
        return false;
    }
    return reply.value();
}

bool OnboardAdapter::callDbusMethod(const QString &method, QString *error) const
{
    if (error) {
        error->clear();
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setError(error, QStringLiteral("无法连接会话 D-Bus：%1").arg(bus.lastError().message()));
        return false;
    }
    QDBusInterface iface(dbusService(), dbusPath(), dbusInterface(), bus);
    if (!iface.isValid()) {
        setError(error, QStringLiteral("无法创建 %1 D-Bus 代理：%2").arg(dbusService(), iface.lastError().message()));
        return false;
    }
    const QDBusMessage reply = iface.call(method);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        setError(error, QStringLiteral("调用 %1.%2 失败：%3")
                            .arg(dbusInterface(), method, reply.errorMessage()));
        return false;
    }
    return true;
}

bool OnboardAdapter::setVisible(bool visible, QString *error) const
{
    return callDbusMethod(visible ? QStringLiteral("Show") : QStringLiteral("Hide"), error);
}

bool OnboardAdapter::toggleVisible(QString *error) const
{
    return callDbusMethod(QStringLiteral("ToggleVisible"), error);
}

} // namespace t9
