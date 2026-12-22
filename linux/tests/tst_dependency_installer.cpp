// SPDX-License-Identifier: MIT
// DependencyInstaller 单元测试：包名校验、缺失依赖建议、pkexec 命令构造且绝不自动执行。
#include "test_support.h"

#include <QFile>

#include "t9linux/dependency_installer.h"

using namespace t9;
using namespace t9test;

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("tst_dependency_installer"));

    // ---------- 包名校验 ----------
    T9_CHECK(ctx, DependencyInstaller::isValidPackageName(QStringLiteral("fcitx5-rime")));
    T9_CHECK(ctx, DependencyInstaller::isValidPackageName(QStringLiteral("librime-plugin-lua")));
    T9_CHECK(ctx, DependencyInstaller::isValidPackageName(QStringLiteral("g++")));
    T9_CHECK(ctx, DependencyInstaller::isValidPackageName(QStringLiteral("a.b+c")));
    T9_CHECK(ctx, DependencyInstaller::isValidPackageName(QStringLiteral("1abc")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QString()));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("-y")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("foo bar")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("foo/bar")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("Foo")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("pkg_1")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("pkg\n")));
    T9_CHECK(ctx, !DependencyInstaller::isValidPackageName(QStringLiteral("pkg;rm")));

    // ---------- 缺失依赖建议 ----------
    {
        Environment empty;
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(empty).join(QStringLiteral(",")),
                    QStringLiteral("fcitx5,fcitx5-rime,librime1,librime-bin,"
                                   "librime-plugin-lua,librime-plugin-octagram,onboard,pkexec"));

        Environment full;
        full.fcitx5.installed = true;
        full.fcitx5.rimeAddonAvailable = true;
        full.rime.librimeFound = true;
        full.rime.rimeDeployerFound = true;
        full.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
        full.onboard.installed = true;
        full.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
        full.pkexecFound = true;
        T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(full).isEmpty());

        Environment partial;
        partial.fcitx5.installed = true;
        partial.fcitx4.installed = true;
        partial.rime.librimeFound = true;
        partial.rime.rimeDeployerFound = true;
        partial.rime.rimePlugins << QStringLiteral("octagram");
        partial.onboard.installed = true;
        partial.pkexecFound = true;
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(partial).join(QStringLiteral(",")),
                    QStringLiteral("fcitx5-rime,fcitx-rime,librime-plugin-lua,libglib2.0-bin"));

        Environment onlyFcitx4;
        onlyFcitx4.fcitx4.installed = true;
        onlyFcitx4.fcitx4.rimeAddonAvailable = true;
        onlyFcitx4.rime.librimeFound = true;
        onlyFcitx4.rime.rimeDeployerFound = true;
        onlyFcitx4.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(onlyFcitx4).join(QStringLiteral(",")),
                    QStringLiteral("onboard,pkexec"));
    }

    // ---------- 命令构造 ----------
    {
        const QString bin = root + "/bin";
        const QString marker = root + "/pkexec-called";
        writeScript(bin + "/pkexec", ("touch " + shellQuote(marker) + "\nexit 0\n").toUtf8());
        writeScript(bin + "/apt-get", "exit 0\n");
        writeScript(bin + "/dnf", "exit 0\n");
        writeScript(bin + "/yum", "exit 0\n");

        QProcessEnvironment env = baseEnv(root, root + "/sysroot");
        env.insert(QStringLiteral("PATH"), bin);

        QString error;
        const Command apt = DependencyInstaller::buildInstallCommand(
                QStringList() << QStringLiteral("fcitx5-rime") << QStringLiteral("onboard")
                              << QStringLiteral("fcitx5-rime"),
                QStringLiteral("apt-get"), env, &error);
        T9_CHECK(ctx, apt.isValid());
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, apt.program, bin + "/pkexec");
        T9_CHECK_EQ(ctx, apt.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("%1/apt-get install -y --no-install-recommends fcitx5-rime onboard").arg(bin));

        // 默认包管理器为 apt-get（空字符串）。
        const Command defaultManager = DependencyInstaller::buildInstallCommand(
                QStringList() << QStringLiteral("onboard"), QString(), env, &error);
        T9_CHECK(ctx, defaultManager.isValid());
        T9_CHECK_EQ(ctx, defaultManager.arguments.at(0), bin + "/apt-get");
        T9_CHECK_EQ(ctx, defaultManager.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("%1/apt-get install -y --no-install-recommends onboard").arg(bin));

        writeScript(bin + "/apt", "exit 0\n");
        // 带空白的包管理器名会被 trim。
        const Command trimmedManager = DependencyInstaller::buildInstallCommand(
                QStringList() << QStringLiteral("onboard"), QStringLiteral(" apt "), env, &error);
        T9_CHECK(ctx, trimmedManager.isValid());
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, trimmedManager.arguments.at(0), bin + "/apt");

        // dnf / yum：不加 --no-install-recommends。
        const Command dnf = DependencyInstaller::buildInstallCommand(
                QStringList() << QStringLiteral("fcitx5-rime"), QStringLiteral("dnf"), env, &error);
        T9_CHECK(ctx, dnf.isValid());
        T9_CHECK_EQ(ctx, dnf.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("%1/dnf install -y fcitx5-rime").arg(bin));

        const Command yum = DependencyInstaller::buildInstallCommand(
                QStringList() << QStringLiteral("fcitx5-rime"), QStringLiteral("yum"), env, &error);
        T9_CHECK(ctx, yum.isValid());
        T9_CHECK_EQ(ctx, yum.arguments.join(QStringLiteral(" ")),
                    QStringLiteral("%1/yum install -y fcitx5-rime").arg(bin));

        // 构建命令绝不执行 pkexec。
        T9_CHECK(ctx, !QFile::exists(marker));

        // 参数错误。
        T9_CHECK(ctx, !DependencyInstaller::buildInstallCommand(QStringList(), QStringLiteral("apt-get"),
                                                               env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("没有需要安装的软件包"));
        T9_CHECK(ctx, !DependencyInstaller::buildInstallCommand(
                         QStringList() << QStringLiteral("-y"), QStringLiteral("apt-get"), env, &error)
                         .isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("软件包名不合法：-y"));
        T9_CHECK(ctx, !DependencyInstaller::buildInstallCommand(
                         QStringList() << QStringLiteral("good") << QStringLiteral("bad;name"),
                         QStringLiteral("apt-get"), env, &error)
                         .isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("软件包名不合法：bad;name"));
        T9_CHECK(ctx, !DependencyInstaller::buildInstallCommand(
                         QStringList() << QStringLiteral("onboard"), QStringLiteral("zypper"), env, &error)
                         .isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不支持的包管理器：zypper（支持 apt-get、apt、dnf、yum）"));

        // 缺少 pkexec。
        QProcessEnvironment noPkexec = baseEnv(root, root + "/sysroot");
        const QString binNoPkexec = root + "/bin-no-pkexec";
        writeFile(binNoPkexec + "/apt-get", "#!/bin/sh\nexit 0\n", 0755);
        noPkexec.insert(QStringLiteral("PATH"), binNoPkexec);
        T9_CHECK(ctx, !DependencyInstaller::buildInstallCommand(
                         QStringList() << QStringLiteral("onboard"), QStringLiteral("apt-get"),
                         noPkexec, &error)
                         .isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 pkexec（polkit），无法构建提权安装命令"));

        // 缺少包管理器。
        QProcessEnvironment noManager = baseEnv(root, root + "/sysroot");
        const QString binNoManager = root + "/bin-no-manager";
        writeFile(binNoManager + "/pkexec", "#!/bin/sh\nexit 0\n", 0755);
        noManager.insert(QStringLiteral("PATH"), binNoManager);
        T9_CHECK(ctx, !DependencyInstaller::buildInstallCommand(
                         QStringList() << QStringLiteral("onboard"), QStringLiteral("apt-get"),
                         noManager, &error)
                         .isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到包管理器：apt-get"));
    }

    return finish(ctx, "tst_dependency_installer");
}
