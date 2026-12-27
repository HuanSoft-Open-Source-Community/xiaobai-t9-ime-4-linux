// SPDX-License-Identifier: GPL-3.0-or-later
// 标题栏平台策略与图标解析测试：覆盖 DXCB 启用条件、DTK 标题栏自绘判定，以及
// 构建目录/安装前缀图标查找（不依赖桌面会话，固定使用 offscreen 平台）。
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QProcessEnvironment>
#include <QStringList>

#include "t9linux/app_identity.h"
#include "t9linux/window_platform.h"
#include "test_support.h"

using namespace t9::app_identity;
using namespace t9::window_platform;

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    t9test::Context ctx;

    // --- DXCB 启用条件：只覆盖未指定/显式 xcb，绝不覆盖 offscreen/minimal/wayland/dxcb ---
    T9_CHECK(ctx, dxcbPluginAllowedForPlatform(QString()));
    T9_CHECK(ctx, dxcbPluginAllowedForPlatform(QStringLiteral("xcb")));
    T9_CHECK(ctx, dxcbPluginAllowedForPlatform(QStringLiteral("xcb;wayland")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("offscreen")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("minimal")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("wayland")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("wayland;xcb")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("dxcb")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("dxcb;xcb")));
    T9_CHECK(ctx, !dxcbPluginAllowedForPlatform(QStringLiteral("vnc")));

    QProcessEnvironment env;
    T9_CHECK(ctx, dxcbPluginAllowed(env));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
    T9_CHECK(ctx, dxcbPluginAllowed(env));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    T9_CHECK(ctx, !dxcbPluginAllowed(env));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("wayland"));
    T9_CHECK(ctx, !dxcbPluginAllowed(env));

    // --- 是否由 DTK 自绘标题栏：DXCB 或离屏/最小平台 true，普通 xcb/wayland 保持嵌入 ---
    T9_CHECK(ctx, platformUsesNativeTitlebar(true, QStringLiteral("xcb")));
    T9_CHECK(ctx, platformUsesNativeTitlebar(true, QStringLiteral("dxcb")));
    T9_CHECK(ctx, platformUsesNativeTitlebar(false, QStringLiteral("offscreen")));
    T9_CHECK(ctx, platformUsesNativeTitlebar(false, QStringLiteral("minimal")));
    T9_CHECK(ctx, !platformUsesNativeTitlebar(false, QStringLiteral("xcb")));
    T9_CHECK(ctx, !platformUsesNativeTitlebar(false, QStringLiteral("wayland")));
    T9_CHECK(ctx, !platformUsesNativeTitlebar(false, QString()));

    // --- 图标主题路径与 SVG 回退 ---
    const QString root = t9test::testRoot(QStringLiteral("window_platform"));
    const QString binDir = root + QStringLiteral("/prefix/bin");
    const QString iconRoot = root + QStringLiteral("/prefix/share/icons");
    const QString appsDir = iconRoot + QStringLiteral("/hicolor/scalable/apps");
    const QString iconName = QStringLiteral("t9-test-icon");
    const QString iconFile = appsDir + QStringLiteral("/") + iconName + QStringLiteral(".svg");
    T9_CHECK(ctx, t9test::writeFile(iconFile,
        QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">"
                          "<rect width=\"16\" height=\"16\" fill=\"#2b6cb0\"/></svg>\n")));
    T9_CHECK(ctx, QDir().mkpath(binDir));

    T9_CHECK_EQ(ctx, applicationIconFilePath(iconName, binDir), QFileInfo(iconFile).canonicalFilePath());
    T9_CHECK(ctx, applicationIconFilePath(QStringLiteral("missing-icon"), binDir).isEmpty());
    T9_CHECK(ctx, applicationIconFilePath(QString(), binDir).isEmpty());
    T9_CHECK(ctx, applicationIconFilePath(QStringLiteral("../apps/") + iconName, binDir).isEmpty());
    T9_CHECK(ctx, applicationIconFilePath(QStringLiteral("sub/") + iconName, binDir).isEmpty());
    T9_CHECK(ctx, applicationIconFilePath(QStringLiteral(".."), binDir).isEmpty());
    T9_CHECK(ctx, applicationIconFilePath(iconName, root + QStringLiteral("/missing/bin")).isEmpty());

    const QString canonicalIconRoot = QDir(iconRoot).canonicalPath();
    const QStringList original{QStringLiteral("/base/icons")};
    T9_CHECK_EQ(ctx, iconThemeSearchPathsForPrefix(original, iconRoot),
                (QStringList{canonicalIconRoot, QStringLiteral("/base/icons")}));
    T9_CHECK_EQ(ctx, iconThemeSearchPathsForPrefix(original, root + QStringLiteral("/missing/icons")),
                original);
    T9_CHECK_EQ(ctx, iconThemeSearchPathsForPrefix(original, QString()), original);
    T9_CHECK(ctx, ensurePrefixIconThemePath(binDir));
    const QStringList afterFirst = QIcon::themeSearchPaths();
    T9_CHECK(ctx, afterFirst.contains(canonicalIconRoot));
    T9_CHECK(ctx, ensurePrefixIconThemePath(binDir));
    T9_CHECK_EQ(ctx, QIcon::themeSearchPaths().count(canonicalIconRoot), 1);
    T9_CHECK(ctx, !ensurePrefixIconThemePath(root + QStringLiteral("/no-prefix/bin")));

    const QIcon fallback = applicationIcon(iconName, binDir);
    T9_CHECK(ctx, !fallback.isNull());
    T9_CHECK(ctx, applicationIcon(QStringLiteral("t9-no-such-icon-at-all"), binDir).isNull());

#ifdef T9_TEST_BUILD_BIN_DIR
    // 构建目录（未安装运行）同样能通过 <build>/settings/../share/icons 找到真实应用图标。
    T9_CHECK_EQ(ctx, applicationIconFilePath(settingsIconName(),
                                             QStringLiteral(T9_TEST_BUILD_BIN_DIR)),
                QFileInfo(QStringLiteral(T9_TEST_BUILD_ICON_ROOT)
                          + QStringLiteral("/hicolor/scalable/apps/") + settingsIconName()
                          + QStringLiteral(".svg")).canonicalFilePath());
    T9_CHECK(ctx, !applicationIcon(settingsIconName(), QStringLiteral(T9_TEST_BUILD_BIN_DIR)).isNull());
#endif

    return t9test::finish(ctx, "tst_window_platform");
}
