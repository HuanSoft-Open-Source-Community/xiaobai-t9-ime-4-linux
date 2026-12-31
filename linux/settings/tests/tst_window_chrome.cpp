// SPDX-License-Identifier: GPL-3.0-or-later
// 标题栏统一配置测试：主题切换子菜单（浅色/深色/跟随系统）与侧栏展开按钮配色语义。
// 需要 QT_QPA_PLATFORM=offscreen（由 CMake/CTest 设置，也可手动指定）。
#include "../../tests/test_support.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QPixmap>
#include <QThread>
#include <QWidget>

#include <DApplication>
#include <DGuiApplicationHelper>
#include <DIconButton>
#include <DMainWindow>
#include <DTitlebar>

#include "t9linux/window_chrome.h"

using namespace t9test;

namespace {

void pump()
{
    for (int i = 0; i < 3; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
}

void ensureQtPlatformPluginPath()
{
    if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM_PLUGIN_PATH")
        || !qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        return;
    }
    QFile maps(QStringLiteral("/proc/self/maps"));
    if (!maps.open(QIODevice::ReadOnly)) {
        return;
    }
    const QStringList lines = QString::fromLatin1(maps.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        QString qtMajor;
        if (line.contains(QStringLiteral("libQt6Gui.so"))) {
            qtMajor = QStringLiteral("qt6");
        } else if (line.contains(QStringLiteral("libQt5Gui.so"))) {
            qtMajor = QStringLiteral("qt5");
        } else {
            continue;
        }
        const QStringList fields = line.simplified().split(QLatin1Char(' '));
        if (fields.isEmpty()) {
            continue;
        }
        const QString library = fields.last();
        if (!library.startsWith(QLatin1Char('/'))) {
            continue;
        }
        const QString plugins = QFileInfo(library).absolutePath() + QLatin1Char('/')
                                + qtMajor + QStringLiteral("/plugins");
        if (QDir(plugins + QStringLiteral("/platforms")).exists()) {
            qputenv("QT_PLUGIN_PATH", plugins.toUtf8());
            qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", (plugins + QStringLiteral("/platforms")).toUtf8());
            return;
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    ensureQtPlatformPluginPath();
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("t9-window-chrome-test"));
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));

    using Helper = Dtk::Gui::DGuiApplicationHelper;
    Helper::setAttribute(Helper::DontSaveApplicationTheme, true);
    Helper::instance()->setPaletteType(Helper::UnknownType);

    Context ctx;

    // ---- 主题子菜单：默认跟随系统，可切换浅色/深色并保持勾选状态 ----
    {
        Dtk::Widget::DMainWindow window;
        window.resize(640, 420);
        t9::window_chrome::configureTitlebar(&window, QStringLiteral("标题"), QIcon());
        QMenu *menu = window.titlebar() ? window.titlebar()->menu() : nullptr;
        T9_CHECK(ctx, menu != nullptr);
        QMenu *themeMenu = menu ? menu->findChild<QMenu *>(QStringLiteral("t9ThemeMenu")) : nullptr;
        T9_CHECK(ctx, themeMenu != nullptr);
        T9_CHECK(ctx, menu && menu->actions().contains(themeMenu ? themeMenu->menuAction() : nullptr));
        if (themeMenu) {
            QAction *light = themeMenu->findChild<QAction *>(QStringLiteral("t9ThemeLightAction"));
            QAction *dark = themeMenu->findChild<QAction *>(QStringLiteral("t9ThemeDarkAction"));
            QAction *system = themeMenu->findChild<QAction *>(QStringLiteral("t9ThemeSystemAction"));
            T9_CHECK(ctx, light && dark && system);
            if (light && dark && system) {
                T9_CHECK(ctx, light->isCheckable() && dark->isCheckable() && system->isCheckable());
                T9_CHECK(ctx, system->isChecked());
                T9_CHECK(ctx, !light->isChecked() && !dark->isChecked());

                light->trigger();
                pump();
                T9_CHECK(ctx, Helper::instance()->paletteType() == Helper::LightType);
                T9_CHECK(ctx, light->isChecked());
                T9_CHECK(ctx, !dark->isChecked() && !system->isChecked());

                dark->trigger();
                pump();
                T9_CHECK(ctx, Helper::instance()->paletteType() == Helper::DarkType);
                T9_CHECK(ctx, dark->isChecked());
                T9_CHECK(ctx, !light->isChecked() && !system->isChecked());

                system->trigger();
                pump();
                T9_CHECK(ctx, Helper::instance()->paletteType() == Helper::UnknownType);
                T9_CHECK(ctx, system->isChecked());
                T9_CHECK(ctx, !light->isChecked() && !dark->isChecked());
            }
        }
        // 重复调用不创建重复子菜单。
        t9::window_chrome::configureTitlebar(&window, QStringLiteral("标题"), QIcon());
        int themeMenuCount = 0;
        if (menu) {
            const QList<QMenu *> subMenus = menu->findChildren<QMenu *>(QStringLiteral("t9ThemeMenu"));
            themeMenuCount = subMenus.size();
        }
        T9_CHECK_EQ(ctx, themeMenuCount, 1);
    }

    // ---- 侧栏展开按钮：不进入 checked/State_On，图标颜色只随亮暗调色板变化 ----
    {
        Dtk::Widget::DMainWindow window;
        window.resize(800, 600);
        auto *sidebar = new QWidget(&window);
        window.setSidebarWidget(sidebar);
        window.setSidebarWidth(200);
        window.setSidebarVisible(true);
        window.setSidebarExpanded(true);
        t9::window_chrome::configureSidebarToggleButton(&window);
        window.show();
        pump();

        Dtk::Widget::DIconButton *toggle = nullptr;
        const QList<Dtk::Widget::DIconButton *> buttons =
            window.titlebar() ? window.titlebar()->findChildren<Dtk::Widget::DIconButton *>()
                              : QList<Dtk::Widget::DIconButton *>();
        for (Dtk::Widget::DIconButton *button : buttons) {
            if (button && !button->dciIcon().isNull()) {
                toggle = button;
                break;
            }
        }
        T9_CHECK(ctx, toggle != nullptr);
        if (toggle) {
            const QColor buttonText = toggle->palette().color(QPalette::ButtonText);
            T9_CHECK(ctx, toggle->palette().color(QPalette::HighlightedText) == buttonText);
            T9_CHECK(ctx, toggle->palette().color(QPalette::WindowText) == buttonText);

            // 收起后必须可以再次点击展开，且展开/收起不改变图标前景色。
            T9_CHECK(ctx, window.sidebarExpanded());
            toggle->click();
            pump();
            T9_CHECK(ctx, !window.sidebarExpanded());
            T9_CHECK(ctx, toggle->palette().color(QPalette::HighlightedText) == buttonText);
            T9_CHECK(ctx, toggle->palette().color(QPalette::WindowText) == buttonText);

            toggle->click();
            pump();
            T9_CHECK(ctx, window.sidebarExpanded());
            T9_CHECK(ctx, toggle->palette().color(QPalette::HighlightedText) == buttonText);
            T9_CHECK(ctx, toggle->palette().color(QPalette::WindowText) == buttonText);
        }
        window.close();
    }

    Helper::instance()->setPaletteType(Helper::UnknownType);
    return finish(ctx, "tst_window_chrome");
}
