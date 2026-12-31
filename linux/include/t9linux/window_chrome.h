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

#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QMenu>
#include <QProcessEnvironment>
#include <QString>

#include <DApplication>
#include <DGuiApplicationHelper>
#include <DIconButton>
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

/// 为标题栏菜单安装“主题”子菜单（浅色/深色/跟随系统），供控制中心与安装器共用。
/// 使用 DTK 公共接口 DGuiApplicationHelper::setPaletteType()，与 DTK 原生主题菜单语义一致
/// （默认跟随系统，可为当前应用单独固定亮/暗色并沿 DConfig 持久化）；原生菜单仅在
/// Deepin 平台主题下创建，这里显式提供以保证 KOS 等环境也能使用同一菜单。
inline void installThemeMenu(Dtk::Widget::DTitlebar *bar)
{
    if (!bar) {
        return;
    }
    QMenu *menu = bar->menu();
    if (!menu) {
        return;
    }
    if (menu->findChild<QMenu *>(QStringLiteral("t9ThemeMenu"))) {
        return;
    }

    auto *themeMenu = new QMenu(QCoreApplication::translate("TitleBarMenu", "Theme"), menu);
    themeMenu->setObjectName(QStringLiteral("t9ThemeMenu"));
    themeMenu->setAccessibleName(QStringLiteral("DTitlebarThemeMenu"));

    struct ThemeActionSpec {
        const char *objectName;
        const char *label;
        Dtk::Gui::DGuiApplicationHelper::ColorType type;
    };
    const ThemeActionSpec specs[] = {
        {"t9ThemeLightAction", "Light Theme", Dtk::Gui::DGuiApplicationHelper::LightType},
        {"t9ThemeDarkAction", "Dark Theme", Dtk::Gui::DGuiApplicationHelper::DarkType},
        {"t9ThemeSystemAction", "System Theme", Dtk::Gui::DGuiApplicationHelper::UnknownType},
    };

    auto *group = new QActionGroup(themeMenu);
    group->setExclusive(true);
    QAction *actions[3] = {nullptr, nullptr, nullptr};
    for (int i = 0; i < 3; ++i) {
        QAction *action = themeMenu->addAction(
            QCoreApplication::translate("TitleBarMenu", specs[i].label));
        action->setObjectName(QString::fromLatin1(specs[i].objectName));
        action->setCheckable(true);
        group->addAction(action);
        actions[i] = action;
        const auto type = specs[i].type;
        QObject::connect(action, &QAction::triggered, themeMenu, [type]() {
            Dtk::Gui::DGuiApplicationHelper::instance()->setPaletteType(type);
        });
    }

    auto syncChecked = [actions]() {
        const auto type = Dtk::Gui::DGuiApplicationHelper::instance()->paletteType();
        QAction *target = actions[2];
        if (type == Dtk::Gui::DGuiApplicationHelper::LightType) {
            target = actions[0];
        } else if (type == Dtk::Gui::DGuiApplicationHelper::DarkType) {
            target = actions[1];
        }
        if (target && !target->isChecked()) {
            target->setChecked(true);
        }
    };
    QObject::connect(themeMenu, &QMenu::aboutToShow, themeMenu, syncChecked);
    syncChecked();

    menu->addMenu(themeMenu);
    auto *separator = menu->addSeparator();
    separator->setObjectName(QStringLiteral("t9ThemeSeparator"));
}

/// 刷新侧栏展开按钮的调色板：将 ButtonText / HighlightedText / WindowText 统一为应用亮暗
/// 调色板的 ButtonText，使 checked/unchecked 状态下的图标前景色一致，只随应用/系统亮暗变化。
inline void applySidebarTogglePalette(Dtk::Widget::DIconButton *button)
{
    if (!button) {
        return;
    }
    QPalette palette = Dtk::Gui::DGuiApplicationHelper::instance()->applicationPalette();
    const QColor text = palette.color(QPalette::ButtonText);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::HighlightedText, text);
    palette.setColor(QPalette::WindowText, text);
    button->setPalette(palette);
}

/// 修正 DMainWindow 标题栏左侧侧栏展开按钮的配色语义：DTK5 会将该按钮设为 checkable 并在
/// 侧栏展开时置为 checked，DStyle 在 State_On 下改用 HighlightedText（高亮前景）绘制图标，
/// 在浅色侧栏标题栏底色上对比度不足。保留 DTK 的勾选交互（确保收起后仍可再次点击展开），
/// 改为把按钮调色板的 HighlightedText 与 ButtonText 统一为应用亮暗前景色，图标颜色只随
/// 应用/系统亮暗变化而不再随侧栏展开/收起变化。
inline void configureSidebarToggleButton(Dtk::Widget::DMainWindow *window)
{
    if (!window || !window->titlebar()) {
        return;
    }
    auto *helper = Dtk::Gui::DGuiApplicationHelper::instance();
    const QList<Dtk::Widget::DIconButton *> buttons =
        window->titlebar()->findChildren<Dtk::Widget::DIconButton *>();
    for (Dtk::Widget::DIconButton *button : buttons) {
        if (!button || button->dciIcon().isNull()) {
            continue;
        }
        if (button->property("t9SidebarPaletteBound").toBool()) {
            continue;
        }
        button->setProperty("t9SidebarPaletteBound", true);
        applySidebarTogglePalette(button);
        QObject::connect(helper, &Dtk::Gui::DGuiApplicationHelper::applicationPaletteChanged,
                         button, [button]() { applySidebarTogglePalette(button); });
        QObject::connect(helper, &Dtk::Gui::DGuiApplicationHelper::paletteTypeChanged,
                         button, [button](Dtk::Gui::DGuiApplicationHelper::ColorType) {
                             applySidebarTogglePalette(button);
                         });
    }
}

/// 统一配置 DTK 标准标题栏：居中标题、左侧应用图标、可见窗体菜单键与主题切换子菜单，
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
    // 隐藏 DTK 仅在 Deepin 平台主题下创建的原生主题子菜单，避免与统一菜单重复；
    // 主题菜单由 installThemeMenu() 使用 DTK 公共调色板接口提供，双线及 KOS 行为一致。
    bar->setSwitchThemeMenuVisible(false);
    installThemeMenu(bar);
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
