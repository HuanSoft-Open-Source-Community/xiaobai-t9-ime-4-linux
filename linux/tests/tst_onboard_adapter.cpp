// SPDX-License-Identifier: GPL-3.0-or-later
// OnboardAdapter 单元测试：布局发现/优先级/校验、t9-onboard 包装器优先与回退、
// 启动与 gsettings 命令构造、D-Bus 不可用降级。
#include "test_support.h"

#include <QDir>

#include "t9linux/onboard_adapter.h"

using namespace t9;
using namespace t9test;

namespace {

QProcessEnvironment onboardEnv(const QString &root, const QString &sysroot)
{
    QProcessEnvironment env = baseEnv(root, sysroot);
    env.insert(QStringLiteral("PATH"), root + "/bin");
    env.insert(QStringLiteral("XDG_DATA_DIRS"), QStringLiteral("/usr/share"));
    env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
               QStringLiteral("unix:path=") + root + QStringLiteral("/no-such-bus"));
    env.remove(QStringLiteral("DBUS_STARTER_ADDRESS"));
    env.remove(QStringLiteral("DBUS_STARTER_BUS_TYPE"));
    return env;
}

} // namespace

int main()
{
    Context ctx;
    // Qt DBus 读取进程自身环境；先指向不存在的总线，避免触碰宿主会话总线。
    const QString busRoot = testRoot(QStringLiteral("tst_onboard_bus"));
    qputenv("DBUS_SESSION_BUS_ADDRESS",
            (QStringLiteral("unix:path=") + busRoot + QStringLiteral("/no-such-bus")).toUtf8());
    qunsetenv("DBUS_STARTER_ADDRESS");
    qunsetenv("DBUS_STARTER_BUS_TYPE");

    // ---------- 布局发现与优先级 ----------
    {
        const QString root = testRoot(QStringLiteral("tst_onboard_full"));
        const QString sysroot = root + "/sysroot";
        const QString xdgData = root + "/xdg-data";
        writeScript(root + "/bin/onboard", "exit 0\n");
        writeScript(root + "/bin/gsettings", "exit 0\n");
        writeFile(xdgData + "/onboard/layouts/xiaobai-t9.onboard", "<layout/>\n");
        writeFile(xdgData + "/onboard/layouts/Phone.onboard", "<layout/>\n");
        // 系统布局由 XDG_DATA_DIRS=/usr/share 经 T9_SYSROOT 映射。
        writeFile(sysroot + "/usr/share/onboard/layouts/Compact.onboard", "<layout/>\n");
        writeFile(sysroot + "/usr/share/onboard/layouts/Phone.onboard", "<layout/>\n");

        const QProcessEnvironment env = onboardEnv(root, sysroot);
        const XdgPaths paths(env);
        const OnboardAdapter adapter(paths);

        T9_CHECK(ctx, adapter.isInstalled());
        T9_CHECK_EQ(ctx, adapter.executable(), root + "/bin/onboard");
        T9_CHECK_EQ(ctx, adapter.userLayoutsDir(), xdgData + "/onboard/layouts");
        T9_CHECK_EQ(ctx, adapter.systemLayoutsDirs().size(), 1);
        T9_CHECK_EQ(ctx, adapter.systemLayoutsDirs().at(0),
                    sysroot + "/usr/share/onboard/layouts");
        T9_CHECK_EQ(ctx, adapter.layoutsDir(), adapter.userLayoutsDir());

        const QStringList layouts = adapter.availableLayouts();
        T9_CHECK_EQ(ctx, layouts.join(QStringLiteral(",")),
                    QStringLiteral("Compact,Phone,xiaobai-t9"));
        T9_CHECK_EQ(ctx, adapter.defaultLayout(), QStringLiteral("xiaobai-t9"));
        T9_CHECK(ctx, adapter.isLayoutAvailable(QStringLiteral("Phone")));
        T9_CHECK(ctx, adapter.isLayoutAvailable(QStringLiteral("Compact")));
        T9_CHECK(ctx, adapter.isLayoutAvailable(QStringLiteral("xiaobai-t9")));
        T9_CHECK(ctx, !adapter.isLayoutAvailable(QStringLiteral("nope")));
        T9_CHECK(ctx, !adapter.isLayoutAvailable(QStringLiteral("-evil")));
        T9_CHECK(ctx, !adapter.isLayoutAvailable(QStringLiteral("../evil")));
        T9_CHECK(ctx, !adapter.isLayoutAvailable(QStringLiteral("a b")));
        T9_CHECK(ctx, !adapter.isLayoutAvailable(QString()));

        // gsettings 命令
        QString error;
        const Command setLayout = adapter.setLayoutCommand(QStringLiteral("Phone"), &error);
        T9_CHECK(ctx, setLayout.isValid());
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, setLayout.program, root + "/bin/gsettings");
        T9_CHECK_EQ(ctx, setLayout.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("set org.onboard layout Phone"));

        const Command badLayout = adapter.setLayoutCommand(QStringLiteral("nope"), &error);
        T9_CHECK(ctx, !badLayout.isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("onboard 布局不可用：nope"));

        // 启动命令：默认使用首选布局
        OnboardLaunchOptions options;
        Command start = adapter.startCommand(options, &error);
        T9_CHECK(ctx, start.isValid());
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, start.program, root + "/bin/onboard");
        T9_CHECK_EQ(ctx, start.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("--layout xiaobai-t9"));

        options.layout = QStringLiteral("Phone");
        options.size = QStringLiteral("1024x320");
        options.xidMode = true;
        options.extraArguments = QStringList() << QStringLiteral("--foo") << QStringLiteral("bar");
        start = adapter.startCommand(options, &error);
        T9_CHECK(ctx, start.isValid());
        T9_CHECK_EQ(ctx, start.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("--layout Phone --size 1024x320 --xid --foo bar"));

        options.size = QStringLiteral("1024X320");
        T9_CHECK(ctx, !adapter.startCommand(options, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("onboard 尺寸格式应为 宽x高（正整数）：1024X320"));
        options.size = QStringLiteral("0x320");
        T9_CHECK(ctx, !adapter.startCommand(options, &error).isValid());
        options.size = QStringLiteral("1024x320");
        options.extraArguments = QStringList() << QStringLiteral("--bad\narg");
        T9_CHECK(ctx, !adapter.startCommand(options, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("附加参数包含非法换行"));
        options.extraArguments.clear();
        options.layout = QStringLiteral("nope");
        T9_CHECK(ctx, !adapter.startCommand(options, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("onboard 布局不存在：nope"));

        // D-Bus 不可用：显隐/运行查询返回 false 且给出原因，绝不崩溃。
        T9_CHECK(ctx, !adapter.isRunning(&error));
        T9_CHECK(ctx, !error.isEmpty());
        T9_CHECK(ctx, !adapter.setVisible(true, &error));
        T9_CHECK(ctx, !error.isEmpty());
        T9_CHECK(ctx, !adapter.toggleVisible(&error));
        T9_CHECK(ctx, !error.isEmpty());
    }

    // ---------- 默认布局回退顺序与空布局 ----------
    {
        const QString root = testRoot(QStringLiteral("tst_onboard_fallback"));
        const QString sysroot = root + "/sysroot";
        const QString xdgData = root + "/xdg-data";
        writeScript(root + "/bin/onboard", "exit 0\n");
        // 仅系统目录存在 Compact 布局：用户目录不存在时回退到系统目录。
        writeFile(sysroot + "/usr/share/onboard/layouts/Compact.onboard", "<layout/>\n");
        QProcessEnvironment env = onboardEnv(root, sysroot);
        env.insert(QStringLiteral("XDG_DATA_HOME"), xdgData);
        const XdgPaths paths(env);
        OnboardAdapter adapter(paths);
        T9_CHECK_EQ(ctx, adapter.layoutsDir(), sysroot + "/usr/share/onboard/layouts");
        T9_CHECK_EQ(ctx, adapter.defaultLayout(), QStringLiteral("Compact"));
        QString error;
        const Command start = adapter.startCommand(OnboardLaunchOptions(), &error);
        T9_CHECK(ctx, start.isValid());
        T9_CHECK_EQ(ctx, start.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("--layout Compact"));

        // 无任何布局：默认布局为空，启动命令报错。
        const QString root2 = testRoot(QStringLiteral("tst_onboard_empty"));
        const QString sysroot2 = root2 + "/sysroot";
        QDir().mkpath(sysroot2 + "/usr/share");
        writeScript(root2 + "/bin/onboard", "exit 0\n");
        const QProcessEnvironment env2 = onboardEnv(root2, sysroot2);
        const XdgPaths paths2(env2);
        const OnboardAdapter emptyAdapter(paths2);
        T9_CHECK(ctx, emptyAdapter.availableLayouts().isEmpty());
        T9_CHECK(ctx, emptyAdapter.defaultLayout().isEmpty());
        T9_CHECK(ctx, !emptyAdapter.startCommand(OnboardLaunchOptions(), &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("没有可用的 onboard 布局"));
    }

    // ---------- 软键盘包装器优先：t9-onboard 存在时启动命令指向包装器，否则回退系统 onboard ----------
    {
        const QString root = testRoot(QStringLiteral("tst_onboard_wrapper"));
        const QString sysroot = root + "/sysroot";
        const QString xdgData = root + "/xdg-data";
        writeScript(root + "/bin/onboard", "exit 0\n");
        writeScript(root + "/bin/t9-onboard", "exit 0\n");
        writeFile(xdgData + "/onboard/layouts/xiaobai-t9.onboard", "<layout/>\n");
        writeFile(xdgData + "/onboard/layouts/Phone.onboard", "<layout/>\n");
        QProcessEnvironment env = onboardEnv(root, sysroot);
        env.insert(QStringLiteral("XDG_DATA_HOME"), xdgData);
        const XdgPaths paths(env);
        OnboardAdapter adapter(paths);

        T9_CHECK(ctx, adapter.isInstalled());
        T9_CHECK_EQ(ctx, adapter.executable(), root + "/bin/onboard");
        T9_CHECK_EQ(ctx, adapter.wrapperExecutable(), root + "/bin/t9-onboard");
        QString error;
        OnboardLaunchOptions options;
        options.layout = QStringLiteral("xiaobai-t9");
        options.size = QStringLiteral("380x413");
        Command start = adapter.startCommand(options, &error);
        T9_CHECK(ctx, start.isValid());
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, start.program, root + "/bin/t9-onboard");
        T9_CHECK_EQ(ctx, start.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("--layout xiaobai-t9 --size 380x413"));

        // 包装器不存在（如旧安装树）时保持直接调用系统 onboard 的兼容行为。
        T9_CHECK(ctx, QFile::remove(root + "/bin/t9-onboard"));
        T9_CHECK(ctx, adapter.wrapperExecutable().isEmpty());
        start = adapter.startCommand(options, &error);
        T9_CHECK(ctx, start.isValid());
        T9_CHECK_EQ(ctx, start.program, root + "/bin/onboard");
        T9_CHECK_EQ(ctx, start.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("--layout xiaobai-t9 --size 380x413"));
    }

    // ---------- 包装器查找：appDir 同目录 > appDir/../bin > PATH；忽略不可执行文件 ----------
    {
        const QString root = testRoot(QStringLiteral("tst_onboard_wrapper_lookup"));
        const QString sysroot = root + "/sysroot";
        const QString appDir = root + "/app/bin";
        const QString siblingDir = root + "/app/sbin";
        const QString pathDir = root + "/path-bin";
        QDir().mkpath(appDir);
        QDir().mkpath(siblingDir);
        writeScript(pathDir + "/t9-onboard", "exit 0\n");
        writeScript(appDir + "/t9-onboard", "exit 0\n");
        QProcessEnvironment env = onboardEnv(root, sysroot);
        env.insert(QStringLiteral("PATH"), pathDir);
        const XdgPaths paths(env);

        // appDir 下的包装器优先于 PATH。
        T9_CHECK_EQ(ctx, OnboardAdapter::findWrapperExecutable(appDir, paths),
                    appDir + "/t9-onboard");
        // appDir 不可执行：忽略并回退到 PATH。
        T9_CHECK(ctx, writeFile(appDir + "/t9-onboard", "not executable\n", 0644));
        T9_CHECK_EQ(ctx, OnboardAdapter::findWrapperExecutable(appDir, paths),
                    pathDir + "/t9-onboard");
        // appDir 无包装器：查找 appDir/../bin/t9-onboard。
        T9_CHECK(ctx, QFile::remove(appDir + "/t9-onboard"));
        T9_CHECK(ctx, writeScript(root + "/app/bin/t9-onboard", "exit 0\n"));
        T9_CHECK_EQ(ctx, OnboardAdapter::findWrapperExecutable(siblingDir, paths),
                    root + "/app/bin/t9-onboard");
        // appDir 为空：只按 PATH / T9_SYSROOT 查找。
        T9_CHECK_EQ(ctx, OnboardAdapter::findWrapperExecutable(QString(), paths),
                    pathDir + "/t9-onboard");
        T9_CHECK(ctx, QFile::remove(pathDir + "/t9-onboard"));
        T9_CHECK(ctx, QFile::remove(root + "/app/bin/t9-onboard"));
        T9_CHECK(ctx, OnboardAdapter::findWrapperExecutable(appDir, paths).isEmpty());
    }

    // ---------- 未安装 onboard / gsettings ----------
    {
        const QString root = testRoot(QStringLiteral("tst_onboard_missing"));
        const QString xdgData = root + "/xdg-data";
        writeFile(xdgData + "/onboard/layouts/Phone.onboard", "<layout/>\n");
        QProcessEnvironment env = baseEnv(root, root + "/sysroot");
        env.insert(QStringLiteral("PATH"), root + "/empty-bin");
        env.insert(QStringLiteral("XDG_DATA_HOME"), xdgData);
        const XdgPaths paths(env);
        const OnboardAdapter adapter(paths);
        T9_CHECK(ctx, !adapter.isInstalled());
        T9_CHECK(ctx, adapter.executable().isEmpty());
        T9_CHECK(ctx, adapter.gsettingsExecutable().isEmpty());
        QString error;
        T9_CHECK(ctx, !adapter.startCommand(OnboardLaunchOptions(), &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 onboard 可执行文件"));
        T9_CHECK(ctx, !adapter.setLayoutCommand(QStringLiteral("Phone"), &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 gsettings 可执行文件"));
        T9_CHECK(ctx, !adapter.start(OnboardLaunchOptions(), &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 onboard 可执行文件"));
    }

    return finish(ctx, "tst_onboard_adapter");
}
