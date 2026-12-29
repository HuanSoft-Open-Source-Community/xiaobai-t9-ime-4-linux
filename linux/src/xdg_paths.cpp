// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/xdg_paths.h"

#include <QDir>
#include <QFileInfo>

#include <unistd.h>

namespace t9 {

namespace {

QString trimTrailingSlash(QString path)
{
    while (path.size() > 1 && path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    return path;
}

bool isAbsoluteClean(const QString &value)
{
    return !value.isEmpty() && value.startsWith(QLatin1Char('/'));
}

} // namespace

XdgPaths::XdgPaths(const QProcessEnvironment &environment)
    : env_(environment)
{
    home_ = trimTrailingSlash(env_.value(QStringLiteral("HOME")));

    const auto resolveUserDir = [this](const char *key, const QString &fallbackSuffix) -> QString {
        const QString value = trimTrailingSlash(env_.value(QString::fromLatin1(key)));
        if (isAbsoluteClean(value)) {
            return value;
        }
        if (!home_.isEmpty()) {
            return home_ + fallbackSuffix;
        }
        return QString();
    };

    configHome_ = resolveUserDir("XDG_CONFIG_HOME", QStringLiteral("/.config"));
    dataHome_ = resolveUserDir("XDG_DATA_HOME", QStringLiteral("/.local/share"));
    cacheHome_ = resolveUserDir("XDG_CACHE_HOME", QStringLiteral("/.cache"));
    stateHome_ = resolveUserDir("XDG_STATE_HOME", QStringLiteral("/.local/state"));

    const QString rawSysroot = trimTrailingSlash(env_.value(QStringLiteral("T9_SYSROOT")).trimmed());
    if (rawSysroot.startsWith(QLatin1Char('/'))) {
        sysroot_ = rawSysroot;
    }
}

QString XdgPaths::configDir(const QString &appDir) const
{
    if (configHome_.isEmpty() || appDir.isEmpty()) {
        return QString();
    }
    return configHome_ + QLatin1Char('/') + appDir;
}

QString XdgPaths::dataDir(const QString &appDir) const
{
    if (dataHome_.isEmpty() || appDir.isEmpty()) {
        return QString();
    }
    return dataHome_ + QLatin1Char('/') + appDir;
}

QString XdgPaths::rimeUserDir(FcitxFramework framework) const
{
    switch (framework) {
    case FcitxFramework::Fcitx5: {
        const QString data = dataDir(QStringLiteral("fcitx5"));
        return data.isEmpty() ? QString() : data + QStringLiteral("/rime");
    }
    case FcitxFramework::Fcitx4: {
        const QString config = configDir(QStringLiteral("fcitx"));
        return config.isEmpty() ? QString() : config + QStringLiteral("/rime");
    }
    case FcitxFramework::Unknown:
        break;
    }
    return QString();
}

QString XdgPaths::fcitxConfigDir(FcitxFramework framework) const
{
    switch (framework) {
    case FcitxFramework::Fcitx5:
        return configDir(QStringLiteral("fcitx5"));
    case FcitxFramework::Fcitx4:
        return configDir(QStringLiteral("fcitx"));
    case FcitxFramework::Unknown:
        break;
    }
    return QString();
}

QString XdgPaths::fcitxProfilePath(FcitxFramework framework) const
{
    const QString dir = fcitxConfigDir(framework);
    return dir.isEmpty() ? QString() : dir + QStringLiteral("/profile");
}

QString XdgPaths::onboardConfigDir() const
{
    return configDir(QStringLiteral("onboard"));
}

QString XdgPaths::transactionsDir() const
{
    if (stateHome_.isEmpty()) {
        return QString();
    }
    return stateHome_ + QStringLiteral("/t9linux/transactions");
}

QString XdgPaths::deployLockFilePath() const
{
    if (stateHome_.isEmpty()) {
        return QString();
    }
    return stateHome_ + QStringLiteral("/t9linux/deploy.lock");
}

QString XdgPaths::settingsInstanceLockFilePath() const
{
    const QString runtimeDir = trimTrailingSlash(env_.value(QStringLiteral("XDG_RUNTIME_DIR")));
    if (isAbsoluteClean(runtimeDir)) {
        const QByteArray uid = QFile::encodeName(QString::number(::getuid()));
        if (!uid.isEmpty()) {
            return runtimeDir + QStringLiteral("/t9-settings/") + QString::fromLocal8Bit(uid.constData())
                    + QStringLiteral(".lock");
        }
    }
    return deployLockFilePath().isEmpty() ? QString()
                                          : stateHome_ + QStringLiteral("/t9linux/settings-instance.lock");
}

QString XdgPaths::resolveSystemPath(const QString &absolutePath) const
{
    if (sysroot_.isEmpty() || !absolutePath.startsWith(QLatin1Char('/'))) {
        return absolutePath;
    }
    if (absolutePath == sysroot_ || absolutePath.startsWith(sysroot_ + QLatin1Char('/'))) {
        return absolutePath;
    }
    static const char *const prefixes[] = {
        "/usr", "/etc", "/var", "/lib", "/lib64", "/bin", "/sbin", "/opt",
    };
    for (const char *prefix : prefixes) {
        const QLatin1String p(prefix);
        if (absolutePath == p || absolutePath.startsWith(p + QLatin1Char('/'))) {
            return sysroot_ + absolutePath;
        }
    }
    return absolutePath;
}

QStringList XdgPaths::dataDirs() const
{
    QStringList raw;
    const QString explicitValue = env_.value(QStringLiteral("XDG_DATA_DIRS"));
    if (explicitValue.isEmpty()) {
        raw << QStringLiteral("/usr/local/share") << QStringLiteral("/usr/share");
    } else {
        const QStringList parts = explicitValue.split(QLatin1Char(':'));
        for (const QString &part : parts) {
            if (!part.isEmpty()) {
                raw.append(part);
            }
        }
    }
    QStringList result;
    for (const QString &entry : raw) {
        const QString trimmed = trimTrailingSlash(entry.trimmed());
        if (!trimmed.startsWith(QLatin1Char('/'))) {
            continue;
        }
        const QString resolved = resolveSystemPath(trimmed);
        if (!result.contains(resolved)) {
            result.append(resolved);
        }
    }
    return result;
}

QStringList XdgPaths::rimeSharedDataDirs() const
{
    QStringList result;
    const QStringList dirs = dataDirs();
    for (const QString &dir : dirs) {
        result.append(dir + QStringLiteral("/rime-data"));
    }
    return result;
}

QStringList XdgPaths::onboardLayoutDirs() const
{
    QStringList result;
    const QStringList dirs = dataDirs();
    for (const QString &dir : dirs) {
        result.append(dir + QStringLiteral("/onboard/layouts"));
    }
    return result;
}

} // namespace t9
