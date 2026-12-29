// SPDX-License-Identifier: GPL-3.0-or-later
// GUI 进程共用的窗口平台初始化与 DTK 标题栏配置（仅被链接 DTK Widget 的可执行文件包含）。
//
// 使用顺序：
//   1. 构造 Dtk::Widget::DApplication 之前调用 loadDxcbIfEligible()，使 DTK5（UOS 20）
//      有 DXCB 时由 DTK 标题栏替换系统标题栏；显式离屏/最小/wayland 平台不启用 DXCB。
//   2. 构造主窗口后调用 configureTitlebar()：设置标题、图标与菜单键，并仅在 DXCB
//      或离屏/最小平台调用 setEmbedMode(false)，其余平台保持 DTK 默认嵌入模式，
//      避免在普通 xcb/wayland 的系统标题栏之外重复绘制 DTK 标题栏。
#pragma once

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QProcessEnvironment>
#include <QString>

#include <DApplication>
#include <DMainWindow>
#include <DTitlebar>
#include <dtkcore_global.h>

#include "t9linux/window_platform.h"

namespace t9 {
namespace window_chrome {

/// 随包 Qt 插件目录（/opt/apps/<appid>/files/plugins）。通过 /proc/self/exe 定位，
/// 可在 DApplication 构造前设置 Qt 插件环境变量（尤其避免 DTK5 的 loadDXcbPlugin()
/// 将平台插件路径改回构建机的系统 Qt 目录，导致 KOS V10 等目标系统加载不兼容插件）。
inline QString bundledQtPluginsDirectory()
{
#if defined(Q_OS_LINUX)
    const QFileInfo executable(QStringLiteral("/proc/self/exe"));
    const QString executablePath = executable.canonicalFilePath();
    if (!executablePath.isEmpty()) {
        const QString candidate = QDir::cleanPath(
            QFileInfo(executablePath).absolutePath() + QStringLiteral("/../plugins"));
        if (QFileInfo::exists(candidate + QStringLiteral("/platforms/libqxcb.so"))) {
            return candidate;
        }
    }
#endif
    return QString();
}

inline void configureBundledQtPlugins(const QProcessEnvironment &environment)
{
    const QString bundledPlugins = bundledQtPluginsDirectory();
    if (bundledPlugins.isEmpty()) {
        return;
    }
    if (environment.value(QStringLiteral("QT_PLUGIN_PATH")).trimmed().isEmpty()) {
        qputenv("QT_PLUGIN_PATH", bundledPlugins.toLocal8Bit());
    }
    if (environment.value(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH")).trimmed().isEmpty()) {
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH",
                (bundledPlugins + QStringLiteral("/platforms")).toLocal8Bit());
    }
}

/// DTK5：若当前平台允许且 DXCB 插件可用，则在 DApplication 构造前启用 DXCB。
/// DTK6（Deepin 25）：DXCB 由平台插件默认提供，无需也不调用 loadDXcbPlugin()。
/// 返回是否调用了 DTK5 的 loadDXcbPlugin() 且结果成功；其它情况 false。
/// 随包 Qt 插件目录存在时，在构造前固定 Qt 插件路径，避免 loadDXcbPlugin() 回退系统目录。
inline bool loadDxcbIfEligible(const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment())
{
    configureBundledQtPlugins(environment);
#if defined(DTK_VERSION) && DTK_VERSION < DTK_VERSION_CHECK(6, 0, 0, 0)
    if (!window_platform::dxcbPluginAllowed(environment)) {
        return false;
    }
    const bool loaded = Dtk::Widget::DApplication::loadDXcbPlugin();
    // loadDXcbPlugin() 可能写入系统 QT_QPA_PLATFORM_PLUGIN_PATH；若使用随包插件则恢复。
    configureBundledQtPlugins(environment);
    return loaded;
#else
    Q_UNUSED(environment);
    return false;
#endif
}

/// 当前窗口是否应由 DTK 绘制标题栏（仅 DXCB 或离屏/最小平台）。
inline bool platformUsesNativeTitlebar()
{
    return window_platform::platformUsesNativeTitlebar(
        Dtk::Widget::DApplication::isDXcbPlatform(), QGuiApplication::platformName());
}

/// 统一配置 DTK 标准标题栏：居中标题、左侧应用图标、可见窗体菜单键（实现显式调用
/// setSwitchThemeMenuVisible(false) 隐藏主题切换子菜单，默认仅保留关于/退出等条目），
/// 最小化/最大化/关闭由 DTitlebar 默认布局提供。embed 模式只在 DXCB 或
/// 无系统标题栏的离屏/最小平台关闭；其它平台保留默认，绝不产生双标题栏。
inline void configureTitlebar(Dtk::Widget::DMainWindow *window, const QString &title, const QIcon &icon)
{
    if (!window) {
        return;
    }
    Dtk::Widget::DTitlebar *bar = window->titlebar();
    if (!bar) {
        return;
    }
    bar->setTitle(title);
    if (!icon.isNull()) {
        bar->setIcon(icon);
    }
    bar->setMenuVisible(true);
    bar->setSwitchThemeMenuVisible(false);
    if (platformUsesNativeTitlebar()) {
        bar->setEmbedMode(false);
    }
}

/// 统一配置 DTK 标准“关于”对话框元信息：标题栏菜单 About 触发 DApplication
/// 内置 DAboutDialog，使用与当前界面语言一致的名称、图标、版本、说明、官网与许可证。
inline void configureApplicationAbout(Dtk::Widget::DApplication *application,
                                      const QString &productName, const QIcon &productIcon,
                                      const QString &version, const QString &description,
                                      const QString &homePage, const QString &license)
{
    if (!application) {
        return;
    }
    application->setProductName(productName);
    if (!productIcon.isNull()) {
        application->setProductIcon(productIcon);
    }
    if (!version.isEmpty()) {
        application->setApplicationVersion(version);
    }
    application->setApplicationDescription(description);
    application->setApplicationHomePage(homePage);
    application->setApplicationLicense(license);
    application->setApplicationAcknowledgementVisible(false);
}

} // namespace window_chrome
} // namespace t9
