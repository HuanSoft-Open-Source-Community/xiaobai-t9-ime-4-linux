// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/app_identity.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QStringList>

namespace t9 {
namespace app_identity {

namespace {

const char *const kAppId = "cn.org.huansoft.xiaobai-t9-ime";
const char *const kInstallerSuffix = ".installer";
const char *const kSettingsSuffix = ".settings";
const char *const kKeyboardSuffix = ".keyboard";

} // namespace

QString appId()
{
    return QString::fromLatin1(kAppId);
}

QString installerDesktopFileId()
{
    return appId() + QString::fromLatin1(kInstallerSuffix);
}

QString settingsDesktopFileId()
{
    return appId() + QString::fromLatin1(kSettingsSuffix);
}

QString keyboardDesktopFileId()
{
    return appId() + QString::fromLatin1(kKeyboardSuffix);
}

QString installerIconName()
{
    return installerDesktopFileId();
}

QString settingsIconName()
{
    return settingsDesktopFileId();
}

QString keyboardIconName()
{
    return keyboardDesktopFileId();
}

QString installerExecutableName()
{
    return QStringLiteral("t9-installer");
}

QString settingsExecutableName()
{
    return QStringLiteral("t9-settings");
}

QString keyboardExecutableName()
{
    return QStringLiteral("t9-onboard");
}

QString installerDisplayName()
{
    // 直接使用字面量调用 translate，确保 lupdate 能静态提取到翻译目录。
    if (!QCoreApplication::instance()) {
        return QStringLiteral("小白 T9 一键部署安装工具");
    }
    return QCoreApplication::translate("AppIdentity", "小白 T9 一键部署安装工具");
}

QString settingsDisplayName()
{
    if (!QCoreApplication::instance()) {
        return QStringLiteral("小白 T9 控制中心");
    }
    return QCoreApplication::translate("AppIdentity", "小白 T9 控制中心");
}


QStringList iconThemeSearchPathsForPrefix(const QStringList &searchPaths, const QString &iconRoot)
{
    const QString root = iconRoot.trimmed();
    if (root.isEmpty()) {
        return searchPaths;
    }
    const QString canonical = QDir(root).canonicalPath();
    if (canonical.isEmpty()) {
        return searchPaths;
    }
    QStringList result = searchPaths;
    if (!result.contains(canonical)) {
        result.prepend(canonical);
    }
    return result;
}

bool ensurePrefixIconThemePath(const QString &applicationDirectory)
{
    const QString directory = applicationDirectory.trimmed();
    if (directory.isEmpty()) {
        return false;
    }
    const QString iconRoot = QDir(directory + QStringLiteral("/../share/icons")).canonicalPath();
    if (iconRoot.isEmpty()) {
        return false;
    }
    const QStringList before = QIcon::themeSearchPaths();
    const QStringList after = iconThemeSearchPathsForPrefix(before, iconRoot);
    if (after != before) {
        QIcon::setThemeSearchPaths(after);
    }
    return true;
}

QString applicationIconFilePath(const QString &iconName, const QString &applicationDirectory)
{
    const QString name = iconName.trimmed();
    const QString directory = applicationDirectory.trimmed();
    if (name.isEmpty() || directory.isEmpty() || name.contains(QLatin1Char('/'))
        || name == QLatin1String(".") || name == QLatin1String("..")) {
        return QString();
    }
    const QString appsDir = QDir(directory + QStringLiteral("/../share/icons/hicolor/scalable/apps"))
                                .canonicalPath();
    if (appsDir.isEmpty()) {
        return QString();
    }
    const QFileInfo candidate(QDir(appsDir).filePath(name + QStringLiteral(".svg")));
    if (!candidate.exists() || !candidate.isFile()) {
        return QString();
    }
    return candidate.canonicalFilePath();
}

QIcon applicationIcon(const QString &iconName, const QString &applicationDirectory)
{
    const QString name = iconName.trimmed();
    const QString directory = applicationDirectory.trimmed();
    if (!name.isEmpty() && !name.contains(QLatin1Char('/')) && name != QLatin1String(".")
        && name != QLatin1String("..") && !directory.isEmpty()) {
        const QString hicolorRoot = QDir(directory + QStringLiteral("/../share/icons/hicolor")).canonicalPath();
        if (!hicolorRoot.isEmpty()) {
            const QList<int> sizes{16, 24, 32, 48, 64, 128, 256};
            QIcon bundled;
            for (int size : sizes) {
                const QFileInfo candidate(QDir(hicolorRoot).filePath(
                    QStringLiteral("%1x%1/apps/%2.png").arg(size).arg(name)));
                if (candidate.exists() && candidate.isFile()) {
                    bundled.addFile(candidate.canonicalFilePath(), QSize(size, size));
                }
            }
            // 优先使用随包 PNG：DTK5 的 SVG 图标引擎会在 XDG_CACHE_HOME/deepin/icons
            // 写入缓存，PNG 直接加载可保持离线/只读路径零写入，并在 DTK5/DTK6 上一致渲染。
            if (!bundled.isNull()) {
                return bundled;
            }
        }
    }
    ensurePrefixIconThemePath(applicationDirectory);
    const QIcon themed = QIcon::fromTheme(iconName);
    if (!themed.isNull()) {
        return themed;
    }
    const QString filePath = applicationIconFilePath(iconName, applicationDirectory);
    if (!filePath.isEmpty()) {
        return QIcon(filePath);
    }
    return QIcon();
}
} // namespace app_identity
} // namespace t9
