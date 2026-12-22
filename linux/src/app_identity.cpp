// SPDX-License-Identifier: MIT
#include "t9linux/app_identity.h"

#include <QCoreApplication>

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

} // namespace app_identity
} // namespace t9
