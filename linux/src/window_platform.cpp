// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/window_platform.h"

#include <QStringList>

namespace t9 {
namespace window_platform {

namespace {

QString primaryPlatformName(const QString &platformName)
{
    const QStringList parts = platformName.split(QLatin1Char(';'));
    for (const QString &part : parts) {
        const QString candidate = part.trimmed().toLower();
        if (!candidate.isEmpty()) {
            return candidate;
        }
    }
    return QString();
}

} // namespace

bool dxcbPluginAllowedForPlatform(const QString &platformName)
{
    const QString primary = primaryPlatformName(platformName);
    // 未指定平台时 Qt 默认使用 xcb；显式 xcb（含 "xcb;..." 回退列表）也允许升级到 DXCB。
    if (primary.isEmpty() || primary == QLatin1String("xcb")) {
        return true;
    }
    // 显式离屏/最小/wayland/dxcb 等一律不覆盖，避免破坏离屏自检或用户显式选择。
    return false;
}

bool dxcbPluginAllowed(const QProcessEnvironment &environment)
{
    if (!environment.contains(QStringLiteral("QT_QPA_PLATFORM"))) {
        return true;
    }
    return dxcbPluginAllowedForPlatform(environment.value(QStringLiteral("QT_QPA_PLATFORM")));
}

bool platformUsesNativeTitlebar(bool isDxcbPlatform, const QString &platformName)
{
    if (isDxcbPlatform) {
        return true;
    }
    // 离屏与最小平台没有系统窗口管理器标题栏，DTK 需要绘制自己的标题栏以保持
    // 离屏截图与标题栏可见性自检有效（不会产生双标题栏）。
    const QString primary = primaryPlatformName(platformName);
    return primary == QLatin1String("offscreen") || primary == QLatin1String("minimal");
}

} // namespace window_platform
} // namespace t9
