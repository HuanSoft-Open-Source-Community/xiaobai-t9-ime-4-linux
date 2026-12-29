// SPDX-License-Identifier: GPL-3.0-or-later
// EnvironmentProbe 单元测试：隔离 sysroot 下的系统/os-release/librime/插件/fcitx/onboard 探测。
#include "test_support.h"

#include <QDir>
#include <QFile>

#include "t9linux/environment.h"

using namespace t9;
using namespace t9test;

namespace {

struct Fixture {
    QString root;
    QString sysroot;
    QString bin;
    QString xdgData;
    QProcessEnvironment env;
};

/// 创建完整环境夹具：sysroot 内放 os-release、librime、插件、Rime 共享数据、fcitx 插件配置；
/// root/bin 内放 fake 可执行文件；XDG_DATA_HOME 内放 onboard 布局。
Fixture makeFixture(const QString &name)
{
    Fixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + "/sysroot";
    f.bin = f.root + "/bin";
    f.xdgData = f.root + "/xdg-data";

    writeFile(f.sysroot + "/etc/os-release",
              "PRETTY_NAME=\"Test Linux 25\"\nVERSION_ID=\"25\"\nID=testlinux\n");
    writeFile(f.sysroot + "/usr/lib/librime.so.1", "fake\n", 0755);
    writeFile(f.sysroot + "/usr/lib/rime-plugins/librime-lua.so", "fake\n", 0755);
    writeFile(f.sysroot + "/usr/lib/rime-plugins/librime-octagram.so", "fake\n", 0755);
    writeFile(f.sysroot + "/usr/share/rime-data/default.yaml", "schema_list: []\n");
    writeFile(f.sysroot + "/usr/share/fcitx5/addon/rime.conf", "[Addon]\n");
    writeFile(f.sysroot + "/usr/share/fcitx5/inputmethod/rime.conf", "[InputMethod]\n");
    writeFile(f.sysroot + "/usr/share/fcitx/addon/fcitx-rime.conf", "[Addon]\n");

    writeScript(f.bin + "/rime_deployer", "exit 0\n");
    writeScript(f.bin + "/fcitx5", "exit 0\n");
    writeScript(f.bin + "/fcitx5-remote", "exit 0\n");
    writeScript(f.bin + "/fcitx", "exit 0\n");
    // fcitx4（UOS V20 已验证）：运行状态以 fcitx-remote 的输出 0/1/2 表达（此处默认运行中）。
    writeScript(f.bin + "/fcitx-remote", "echo 1\nexit 0\n");
    writeScript(f.bin + "/onboard", "exit 0\n");
    writeScript(f.bin + "/gsettings", "exit 0\n");
    writeScript(f.bin + "/pkexec", "exit 0\n");
    writeScript(f.bin + "/apt-get", "exit 0\n");
    writeScript(f.bin + "/apt", "exit 0\n");
    writeScript(f.bin + "/deepin-deb-installer", "exit 0\n");
    writeScript(f.bin + "/dnf", "exit 0\n");

    writeFile(f.xdgData + "/onboard/layouts/xiaobai-t9.onboard", "<layout/>\n");
    writeFile(f.xdgData + "/onboard/layouts/Phone.onboard", "<layout/>\n");

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    // 不设置 XDG_DATA_DIRS：走默认 /usr/local/share:/usr/share，由 T9_SYSROOT 映射。
    f.env.remove(QStringLiteral("XDG_DATA_DIRS"));
    return f;
}

} // namespace

int main()
{
    Context ctx;

    // ---------- 完整环境 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_full"));
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = true;
        const Environment env = EnvironmentProbe::detect(options);

        T9_CHECK_EQ(ctx, env.osPrettyName, QStringLiteral("Test Linux 25"));
        T9_CHECK_EQ(ctx, env.osId, QStringLiteral("testlinux"));
        T9_CHECK_EQ(ctx, env.osVersionId, QStringLiteral("25"));
        T9_CHECK(ctx, !isUosEnvironment(env));
        T9_CHECK_EQ(ctx, env.sysroot, f.sysroot);
        T9_CHECK(ctx, !env.kernelVersion.isEmpty());
        T9_CHECK(ctx, !env.architecture.isEmpty());
        T9_CHECK(ctx, !env.glibcVersion.isEmpty());
        T9_CHECK_EQ(ctx, env.qtMajor, T9_QT_MAJOR);
        T9_CHECK_EQ(ctx, env.dtkMajor, T9_DTK_MAJOR);
        T9_CHECK(ctx, !env.qtRuntimeVersion.isEmpty());
        T9_CHECK(ctx, !env.dtkVersion.isEmpty());

        T9_CHECK(ctx, env.rime.librimeFound);
        T9_CHECK_EQ(ctx, env.rime.librimeLibraryPath, f.sysroot + "/usr/lib/librime.so.1");
        T9_CHECK_EQ(ctx, env.rime.librimeVersion, QStringLiteral("1"));
        T9_CHECK(ctx, env.rime.rimePlugins.contains(QStringLiteral("lua")));
        T9_CHECK(ctx, env.rime.rimePlugins.contains(QStringLiteral("octagram")));
        T9_CHECK(ctx, env.rime.rimeDeployerFound);
        T9_CHECK_EQ(ctx, env.rime.rimeDeployerPath, f.bin + "/rime_deployer");
        T9_CHECK(ctx, env.rime.rimeSharedDataDirs.contains(f.sysroot + "/usr/share/rime-data"));
        T9_CHECK(ctx, env.rime.rimeSharedDefaultFound);

        T9_CHECK(ctx, env.fcitx5.installed);
        T9_CHECK(ctx, env.fcitx5.running);
        T9_CHECK(ctx, env.fcitx5.rimeAddonAvailable);
        T9_CHECK_EQ(ctx, env.fcitx5.binaryPath, f.bin + "/fcitx5");
        T9_CHECK_EQ(ctx, env.fcitx5.remotePath, f.bin + "/fcitx5-remote");
        T9_CHECK_CONTAINS(ctx, env.fcitx5.addonDetail, QStringLiteral("rime.conf"));
        T9_CHECK_EQ(ctx, env.fcitx5.addonConfigPath, f.root + "/xdg-config/fcitx5/conf/rime.conf");

        T9_CHECK(ctx, env.fcitx4.installed);
        T9_CHECK(ctx, env.fcitx4.running);
        T9_CHECK(ctx, env.fcitx4.rimeAddonAvailable);
        T9_CHECK_EQ(ctx, env.fcitx4.binaryPath, f.bin + "/fcitx");

        T9_CHECK(ctx, env.activeFramework == FcitxFramework::Fcitx5);

        T9_CHECK(ctx, env.onboard.installed);
        T9_CHECK_EQ(ctx, env.onboard.binaryPath, f.bin + "/onboard");
        T9_CHECK_EQ(ctx, env.onboard.layoutsDir, f.xdgData + "/onboard/layouts");
        T9_CHECK(ctx, env.onboard.layouts.contains(QStringLiteral("xiaobai-t9")));
        T9_CHECK(ctx, env.onboard.layouts.contains(QStringLiteral("Phone")));
        T9_CHECK_EQ(ctx, env.onboard.settingsToolPath, f.bin + "/gsettings");

        T9_CHECK(ctx, env.pkexecFound);
        T9_CHECK_EQ(ctx, env.pkexecPath, f.bin + "/pkexec");
        T9_CHECK(ctx, env.systemPackageInstallerFound);
        T9_CHECK_EQ(ctx, env.systemPackageInstallerPath, f.bin + "/deepin-deb-installer");
        T9_CHECK_EQ(ctx, env.packageManagerName, QStringLiteral("apt-get"));
        T9_CHECK_EQ(ctx, env.packageManagerPath, f.bin + "/apt-get");

        const QStringList issues = env.issues();
        T9_CHECK_EQ(ctx, issues.join(QStringLiteral(" | ")), QString());
        const QString summary = env.summary();
        T9_CHECK_CONTAINS(ctx, summary, QStringLiteral("Test Linux 25"));
        T9_CHECK_CONTAINS(ctx, summary, QStringLiteral("fcitx5"));
        T9_CHECK_CONTAINS(ctx, summary, QStringLiteral("lua"));
        T9_CHECK_CONTAINS(ctx, summary, QStringLiteral("xiaobai-t9"));
        T9_CHECK_NOT_CONTAINS(ctx, summary, QStringLiteral("提醒："));
    }

    // ---------- UOS 识别：os-release ID=uos，以及 osId 优先于 PRETTY_NAME 回退 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_uos"));
        writeFile(f.sysroot + "/etc/os-release",
                  "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK_EQ(ctx, env.osPrettyName, QStringLiteral("UOS Desktop 20 Professional"));
        T9_CHECK_EQ(ctx, env.osId, QStringLiteral("uos"));
        T9_CHECK_EQ(ctx, env.osVersionId, QStringLiteral("20"));
        T9_CHECK(ctx, isUosEnvironment(env));
        T9_CHECK(ctx, env.systemPackageInstallerFound);
        T9_CHECK_EQ(ctx, env.systemPackageInstallerPath, f.bin + "/deepin-deb-installer");
        T9_CHECK_CONTAINS(ctx, env.summary(), QStringLiteral("apt download"));
        T9_CHECK_CONTAINS(ctx, env.summary(), QStringLiteral("deepin-deb-installer"));
        T9_CHECK_NOT_CONTAINS(ctx, env.issues().join(QStringLiteral(" | ")), QStringLiteral("pkexec"));
        // UOS V20 默认 fcitx4：即使夹具同时装有 fcitx5，也必须选择 fcitx4。
        T9_CHECK(ctx, env.fcitx5.installed);
        T9_CHECK(ctx, env.activeFramework == FcitxFramework::Fcitx4);
        ProbeOptions preferred;
        preferred.environment = f.env;
        preferred.detectRunning = false;
        preferred.preferredFramework = FcitxFramework::Fcitx5;
        const Environment preferredEnv = EnvironmentProbe::detect(preferred);
        T9_CHECK(ctx, preferredEnv.activeFramework == FcitxFramework::Fcitx4);

        Environment byName;
        byName.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
        T9_CHECK(ctx, isUosEnvironment(byName));

        Environment byId;
        byId.osId = QStringLiteral("UOS");
        T9_CHECK(ctx, isUosEnvironment(byId));

        // osId 存在时优先按 osId 判断，不再回退到 PRETTY_NAME。
        Environment mismatched;
        mismatched.osId = QStringLiteral("deepin");
        mismatched.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
        T9_CHECK(ctx, !isUosEnvironment(mismatched));
    }

    // ---------- KOS V10 识别：ID=kylin + VERSION_ID=v10，默认优先 fcitx4 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_kylin_v10"));
        writeFile(f.sysroot + "/etc/os-release",
                  "PRETTY_NAME=\"Kylin V10 SP1\"\nVERSION_ID=\"v10\"\nID=kylin\n");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env.osId == QStringLiteral("kylin"));
        T9_CHECK(ctx, env.osVersionId == QStringLiteral("v10"));
        T9_CHECK(ctx, isKylinV10Environment(env));
        T9_CHECK(ctx, !isUosEnvironment(env));
        T9_CHECK(ctx, env.activeFramework == FcitxFramework::Fcitx4);
        Environment v11 = env;
        v11.osVersionId = QStringLiteral("v11");
        T9_CHECK(ctx, !isKylinV10Environment(v11));
        Environment openkylin;
        openkylin.osId = QStringLiteral("openkylin");
        openkylin.osPrettyName = QStringLiteral("OpenKylin 2.0");
        openkylin.osVersionId = QStringLiteral("2.0");
        T9_CHECK(ctx, !isKylinV10Environment(openkylin));
    }

    // ---------- UOS 仅有 fcitx5 时：不选择 fcitx5，提示缺少 fcitx4 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_uos_only_fcitx5"));
        writeFile(f.sysroot + "/etc/os-release",
                  "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
        QFile::remove(f.bin + "/fcitx");
        QFile::remove(f.bin + "/fcitx-remote");
        QFile::remove(f.sysroot + "/usr/share/fcitx/addon/fcitx-rime.conf");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        options.preferredFramework = FcitxFramework::Fcitx5;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env.fcitx5.installed);
        T9_CHECK(ctx, env.activeFramework == FcitxFramework::Unknown);
        const QString issues = env.issues().join(QStringLiteral(" | "));
        T9_CHECK_CONTAINS(ctx, issues, QStringLiteral("未检测到 fcitx4 输入法框架"));
        T9_CHECK_NOT_CONTAINS(ctx, issues, QStringLiteral("fcitx5"));
    }

    // ---------- detectRunning=false 不执行探测命令 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_norunning"));
        const QString marker = f.root + "/remote-called";
        writeScript(f.bin + "/fcitx5-remote",
                    ("echo called > " + shellQuote(marker) + "\nexit 0\n").toUtf8());
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env.fcitx5.installed);
        T9_CHECK(ctx, !env.fcitx5.running);
        T9_CHECK(ctx, !QFile::exists(marker));

        options.detectRunning = true;
        const Environment env2 = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env2.fcitx5.running);
        T9_CHECK(ctx, QFile::exists(marker));
        T9_CHECK_EQ(ctx, QString::fromUtf8(readFile(marker)).trimmed(), QStringLiteral("called"));
    }

    // ---------- 运行探测回归：exit 0 + stdout=1 且无 fcitx5 进程证据时不得判定运行中 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_running_guard"));
        writeScript(f.bin + "/fcitx5-remote", "echo 1\nexit 0\n");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = true;
        const Environment withBus = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, withBus.fcitx5.installed);
        T9_CHECK(ctx, !withBus.fcitx5.running);

        QProcessEnvironment noBus = f.env;
        noBus.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
        noBus.remove(QStringLiteral("XDG_RUNTIME_DIR"));
        options.environment = noBus;
        const Environment withoutBus = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, !withoutBus.fcitx5.running);

        // 空输出 + exit 0：无总线且无进程证据 → 未运行；有可连接假总线 → 运行中。
        writeScript(f.bin + "/fcitx5-remote", "exit 0\n");
        const Environment emptyNoBus = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, !emptyNoBus.fcitx5.running);
        options.environment = f.env;
        const Environment emptyWithBus = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, emptyWithBus.fcitx5.running);
    }

    // ---------- fcitx4 运行探测回归：fcitx-remote 输出 0 / exit 0 → 运行中 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_fcitx4_state0"));
        writeScript(f.bin + "/fcitx-remote", "echo 0\nexit 0\n");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = true;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env.fcitx4.installed);
        T9_CHECK(ctx, env.fcitx4.running);
        T9_CHECK_NOT_CONTAINS(ctx, env.summary(), QStringLiteral("fcitx4 未在运行"));

        // 非 0 退出码视为未运行。
        writeScript(f.bin + "/fcitx-remote", "exit 1\n");
        const Environment stopped = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, !stopped.fcitx4.running);
    }

    // ---------- 仅 fcitx4 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_fcitx4"));
        QFile::remove(f.bin + "/fcitx5");
        QFile::remove(f.bin + "/fcitx5-remote");
        QFile::remove(f.sysroot + "/usr/share/fcitx5/addon/rime.conf");
        QFile::remove(f.sysroot + "/usr/share/fcitx5/inputmethod/rime.conf");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, !env.fcitx5.installed);
        T9_CHECK(ctx, !env.fcitx5.rimeAddonAvailable);
        T9_CHECK(ctx, env.fcitx4.installed);
        T9_CHECK(ctx, env.fcitx4.rimeAddonAvailable);
        T9_CHECK(ctx, env.activeFramework == FcitxFramework::Fcitx4);

        // 优先框架：显式指定 fcitx5 但不可用时不选中，回退到 fcitx4。
        options.preferredFramework = FcitxFramework::Fcitx5;
        const Environment env2 = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env2.activeFramework == FcitxFramework::Fcitx4);

        // 显式指定 fcitx4 且可用时选中。
        options.preferredFramework = FcitxFramework::Fcitx4;
        const Environment env3 = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env3.activeFramework == FcitxFramework::Fcitx4);
    }

    // ---------- 双框架并存时 preferredFramework 优先 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_preferred"));
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        options.preferredFramework = FcitxFramework::Fcitx4;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, env.activeFramework == FcitxFramework::Fcitx4);
        T9_CHECK_EQ(ctx, env.issues().join(QStringLiteral(" | ")), QString());
    }

    // ---------- 空环境：全部缺失与问题提示 ----------
    {
        const QString root = testRoot(QStringLiteral("tst_env_empty"));
        const QString sysroot = root + "/sysroot";
        QDir().mkpath(sysroot + "/usr/share");
        QProcessEnvironment env = baseEnv(root, sysroot);
        env.insert(QStringLiteral("PATH"), root + "/empty-bin");
        env.insert(QStringLiteral("XDG_DATA_DIRS"), root + "/empty-share");
        ProbeOptions options;
        options.environment = env;
        options.detectRunning = true;
        const Environment detected = EnvironmentProbe::detect(options);
        T9_CHECK(ctx, detected.activeFramework == FcitxFramework::Unknown);
        T9_CHECK(ctx, !detected.rime.librimeFound);
        T9_CHECK(ctx, !detected.rime.rimeDeployerFound);
        T9_CHECK(ctx, detected.rime.rimeSharedDataDirs.isEmpty());
        T9_CHECK(ctx, !detected.rime.rimeSharedDefaultFound);
        T9_CHECK(ctx, !detected.onboard.installed);
        T9_CHECK(ctx, !detected.pkexecFound);
        T9_CHECK(ctx, detected.packageManagerName.isEmpty());
        T9_CHECK(ctx, detected.osPrettyName.isEmpty());
        const QStringList issues = detected.issues();
        T9_CHECK_CONTAINS(ctx, issues.join(QStringLiteral("\n")),
                          QStringLiteral("未检测到 fcitx4 或 fcitx5 输入法框架"));
        T9_CHECK_CONTAINS(ctx, issues.join(QStringLiteral("\n")),
                          QStringLiteral("未找到 Rime 共享数据目录"));
        T9_CHECK_CONTAINS(ctx, issues.join(QStringLiteral("\n")),
                          QStringLiteral("未找到 librime 运行库"));
        T9_CHECK_CONTAINS(ctx, issues.join(QStringLiteral("\n")),
                          QStringLiteral("未找到 rime_deployer"));
        T9_CHECK_CONTAINS(ctx, issues.join(QStringLiteral("\n")),
                          QStringLiteral("未检测到 onboard 虚拟键盘"));
        T9_CHECK_CONTAINS(ctx, issues.join(QStringLiteral("\n")),
                          QStringLiteral("未找到 pkexec"));
        const QString summary = detected.summary();
        T9_CHECK_CONTAINS(ctx, summary, QStringLiteral("系统：未知"));
        T9_CHECK_CONTAINS(ctx, summary, QStringLiteral("提醒："));
    }

    // ---------- 活跃框架插件缺失与共享 default.yaml 缺失提示 ----------
    {
        Fixture f = makeFixture(QStringLiteral("tst_env_issues"));
        QFile::remove(f.sysroot + "/usr/share/fcitx5/inputmethod/rime.conf");
        QFile::remove(f.sysroot + "/usr/share/rime-data/default.yaml");
        QFile::remove(f.bin + "/pkexec");
        ProbeOptions options;
        options.environment = f.env;
        options.detectRunning = false;
        const Environment env = EnvironmentProbe::detect(options);
        T9_CHECK_EQ(ctx, env.activeFramework == FcitxFramework::Fcitx5, true);
        T9_CHECK(ctx, !env.fcitx5.rimeAddonAvailable);
        T9_CHECK_CONTAINS(ctx, env.fcitx5.addonDetail,
                          QStringLiteral("缺少 fcitx5/inputmethod/rime.conf"));
        T9_CHECK(ctx, env.rime.rimeSharedDataDirs.contains(f.sysroot + "/usr/share/rime-data"));
        T9_CHECK(ctx, !env.rime.rimeSharedDefaultFound);
        T9_CHECK(ctx, !env.pkexecFound);
        const QString joined = env.issues().join(QStringLiteral("\n"));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("Fcitx 5 的 Rime 输入法插件不可用"));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("Rime 共享数据目录缺少 default.yaml"));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("未找到 pkexec"));
    }

    return finish(ctx, "tst_environment");
}
