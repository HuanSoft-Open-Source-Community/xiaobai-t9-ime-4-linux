// SPDX-License-Identifier: GPL-3.0-or-later
// DependencyInstaller 单元测试：包名校验、缺失依赖建议、pkexec 命令构造（不自动执行）与
// UOS apt download + 系统软件包安装器本地安装流程。
#include "test_support.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>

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

        // UOS 不依赖 pkexec 提权安装入口。
        Environment uosNoPkexec;
        uosNoPkexec.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
        T9_CHECK(ctx, !DependencyInstaller::missingPackageSuggestions(uosNoPkexec)
                               .contains(QStringLiteral("pkexec")));

        // ---------- Rime 方案包映射 ----------
        // 覆盖两条路径：自动分析（rimeSharedDataDirs + default.yaml）与显式
        // missingSchemaIds；按 osPrettyName 区分发行版（UOS → librime-data-*，
        // Deepin → rime-data-*，其它/空不映射）。去重、稳定顺序；未知方案跳过；
        // 分析失败/无 sharedDirs/无 default.yaml 不产生方案包建议。
        {
            // 依赖设满的基础环境：方案块只考察 schema 映射部分。
            auto fullEnv = [&]() {
                Environment env;
                env.fcitx5.installed = true;
                env.fcitx5.rimeAddonAvailable = true;
                env.rime.librimeFound = true;
                env.rime.rimeDeployerFound = true;
                env.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
                env.onboard.installed = true;
                env.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
                env.pkexecFound = true;
                return env;
            };

            // 真实 UOS 20 共享清单夹具：default.yaml 按 8 项原序列出方案，
            // 仅创建 luna_pinyin/luna_pinyin_simp/luna_pinyin_fluency/stroke
            // 四个 schema 文件 → 缺失 4 项：bopomofo、bopomofo_tw、cangjie5、
            // terra_pinyin（映射后去重为 bopomofo/cangjie5/terra-pinyin 三包）。
            const QString sharedDir = testRoot(QStringLiteral("tst_dependency_installer_shared"))
                                      + QStringLiteral("/rime-data");
            T9_CHECK(ctx, QDir().mkpath(sharedDir));
            const QByteArray uosDefault = QByteArray("schema_list:\n"
                                                     "    - schema: luna_pinyin\n"
                                                     "    - schema: luna_pinyin_simp\n"
                                                     "    - schema: luna_pinyin_fluency\n"
                                                     "    - schema: bopomofo\n"
                                                     "    - schema: bopomofo_tw\n"
                                                     "    - schema: cangjie5\n"
                                                     "    - schema: stroke\n"
                                                     "    - schema: terra_pinyin\n");
            T9_CHECK(ctx, writeFile(sharedDir + QStringLiteral("/default.yaml"), uosDefault));
            T9_CHECK(ctx, writeFile(sharedDir + QStringLiteral("/luna_pinyin.schema.yaml"),
                                    QByteArray("schema:\n  schema_id: luna_pinyin\n")));
            T9_CHECK(ctx, writeFile(sharedDir + QStringLiteral("/luna_pinyin_simp.schema.yaml"),
                                    QByteArray("schema:\n  schema_id: luna_pinyin_simp\n")));
            T9_CHECK(ctx, writeFile(sharedDir + QStringLiteral("/luna_pinyin_fluency.schema.yaml"),
                                    QByteArray("schema:\n  schema_id: luna_pinyin_fluency\n")));
            T9_CHECK(ctx, writeFile(sharedDir + QStringLiteral("/stroke.schema.yaml"),
                                    QByteArray("schema:\n  schema_id: stroke\n")));

            // ---- UOS：自动分析路径 ----
            {
                Environment uosEnv = fullEnv();
                uosEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional (1070)");
                uosEnv.rime.rimeSharedDataDirs << sharedDir;
                const QStringList uos = DependencyInstaller::missingPackageSuggestions(uosEnv);
                T9_CHECK_EQ(ctx, uos.join(QStringLiteral(",")),
                            QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,"
                                           "librime-data-terra-pinyin"));
            }

            // ---- UOS：显式 missingSchemaIds 路径（不依赖 default.yaml，
            // sharedDirs 留空也应得到同样结果）。 ----
            {
                Environment uosEnv = fullEnv();
                uosEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                const QStringList missing = {QStringLiteral("bopomofo"), QStringLiteral("bopomofo_tw"),
                                             QStringLiteral("cangjie5"), QStringLiteral("terra_pinyin")};
                const QStringList uos = DependencyInstaller::missingPackageSuggestions(uosEnv, missing);
                T9_CHECK_EQ(ctx, uos.join(QStringLiteral(",")),
                            QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,"
                                           "librime-data-terra-pinyin"));
            }

            // ---- Deepin：自动分析路径（同一缺失夹具）。 ----
            {
                Environment deepinEnv = fullEnv();
                deepinEnv.osPrettyName = QStringLiteral("Deepin 25");
                deepinEnv.rime.rimeSharedDataDirs << sharedDir;
                const QStringList deepin = DependencyInstaller::missingPackageSuggestions(deepinEnv);
                T9_CHECK_EQ(ctx, deepin.join(QStringLiteral(",")),
                            QStringLiteral("rime-data-bopomofo,rime-data-cangjie5,"
                                           "rime-data-terra-pinyin"));
            }

            // ---- Deepin：显式 missingSchemaIds 路径。 ----
            {
                Environment deepinEnv = fullEnv();
                deepinEnv.osPrettyName = QStringLiteral("Deepin 25");
                const QStringList missing = {QStringLiteral("bopomofo"), QStringLiteral("cangjie5"),
                                             QStringLiteral("terra_pinyin")};
                const QStringList deepin = DependencyInstaller::missingPackageSuggestions(deepinEnv, missing);
                T9_CHECK_EQ(ctx, deepin.join(QStringLiteral(",")),
                            QStringLiteral("rime-data-bopomofo,rime-data-cangjie5,"
                                           "rime-data-terra-pinyin"));
            }

            // ---- 去重：bopomofo 与 bopomofo_tw 只产生一个 bopomofo 包；
            // luna_pinyin 系列多 id 只产生一个 luna-pinyin 包。 ----
            {
                Environment uosEnv = fullEnv();
                uosEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                const QStringList dup = DependencyInstaller::missingPackageSuggestions(
                        uosEnv, {QStringLiteral("bopomofo"), QStringLiteral("bopomofo_tw"),
                                 QStringLiteral("cangjie5"), QStringLiteral("cangjie5"),
                                 QStringLiteral("terra_pinyin"), QStringLiteral("luna_pinyin"),
                                 QStringLiteral("luna_pinyin_simp"), QStringLiteral("luna_pinyin_tw"),
                                 QStringLiteral("luna_quanpin"), QStringLiteral("luna_pinyin_fluency"),
                                 QStringLiteral("stroke")});
                T9_CHECK_EQ(ctx, dup.join(QStringLiteral(",")),
                            QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,"
                                           "librime-data-terra-pinyin,librime-data-luna-pinyin,"
                                           "librime-data-stroke"));

                Environment deepinEnv = fullEnv();
                deepinEnv.osPrettyName = QStringLiteral("Deepin 25");
                const QStringList dupDeepin = DependencyInstaller::missingPackageSuggestions(
                        deepinEnv, {QStringLiteral("bopomofo"), QStringLiteral("bopomofo_tw"),
                                    QStringLiteral("terra_pinyin")});
                T9_CHECK_EQ(ctx, dupDeepin.join(QStringLiteral(",")),
                            QStringLiteral("rime-data-bopomofo,rime-data-terra-pinyin"));
            }

            // ---- 未知发行版 / 空 osPrettyName：不产生方案包建议。 ----
            {
                Environment unknownEnv = fullEnv();
                unknownEnv.osPrettyName = QStringLiteral("Ubuntu 24.04 LTS");
                unknownEnv.rime.rimeSharedDataDirs << sharedDir;
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(unknownEnv).isEmpty());
                const QStringList unknownMissing = {QStringLiteral("bopomofo"), QStringLiteral("cangjie5")};
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(unknownEnv,
                                                                              unknownMissing).isEmpty());

                Environment emptyEnv = fullEnv();
                emptyEnv.rime.rimeSharedDataDirs << sharedDir;
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(emptyEnv).isEmpty());
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(
                        emptyEnv, unknownMissing).isEmpty());
            }

            // ---- 未知 schema：全部跳过，不产生任何包名。 ----
            {
                Environment uosEnv = fullEnv();
                uosEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(
                        uosEnv, {QStringLiteral("wubi"), QStringLiteral("pinyin_simp")}).isEmpty());
            }

            // ---- 无 sharedDirs：自动分析不触发，不产生方案包建议。 ----
            {
                Environment noDirsEnv = fullEnv();
                noDirsEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(noDirsEnv).isEmpty());
            }

            // ---- sharedDirs 存在但无 default.yaml：分析失败，不产生方案包建议。 ----
            {
                Environment noDefaultEnv = fullEnv();
                noDefaultEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                const QString emptyDir = testRoot(QStringLiteral("tst_dependency_installer_nodir"))
                                         + QStringLiteral("/empty-rime-data");
                T9_CHECK(ctx, QDir().mkpath(emptyDir));
                noDefaultEnv.rime.rimeSharedDataDirs << emptyDir;
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(noDefaultEnv).isEmpty());
            }

            // ---- default.yaml 畸形（不可解析）：分析失败，不产生方案包建议。 ----
            {
                Environment badEnv = fullEnv();
                badEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                const QString badDir = testRoot(QStringLiteral("tst_dependency_installer_bad"))
                                       + QStringLiteral("/bad-rime-data");
                T9_CHECK(ctx, QDir().mkpath(badDir));
                T9_CHECK(ctx, writeFile(badDir + QStringLiteral("/default.yaml"),
                                        QByteArray("schema_list: [broken\n")));
                badEnv.rime.rimeSharedDataDirs << badDir;
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(badEnv).isEmpty());
            }

            // ---- 全量共享目录（8 项全部存在）：无缺失，不产生方案包建议。 ----
            {
                Environment allEnv = fullEnv();
                allEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
                const QString allDir = testRoot(QStringLiteral("tst_dependency_installer_all"))
                                       + QStringLiteral("/full-rime-data");
                T9_CHECK(ctx, QDir().mkpath(allDir));
                T9_CHECK(ctx, writeFile(allDir + QStringLiteral("/default.yaml"), uosDefault));
                const QStringList ids = {QStringLiteral("luna_pinyin"), QStringLiteral("luna_pinyin_simp"),
                                         QStringLiteral("luna_pinyin_fluency"), QStringLiteral("bopomofo"),
                                         QStringLiteral("bopomofo_tw"), QStringLiteral("cangjie5"),
                                         QStringLiteral("stroke"), QStringLiteral("terra_pinyin")};
                for (const QString &id : ids) {
                    T9_CHECK(ctx, writeFile(allDir + QStringLiteral("/") + id + QStringLiteral(".schema.yaml"),
                                            QByteArray("schema:\n")));
                }
                allEnv.rime.rimeSharedDataDirs << allDir;
                T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(allEnv).isEmpty());
            }
        }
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

    // ---------- UOS：apt download 到临时目录 + 系统软件包安装器 ----------
    {
        const QString flowRoot = testRoot(QStringLiteral("tst_dependency_installer_uos_flow"));
        const QString bin = flowRoot + QStringLiteral("/bin");
        const QString resolveLog = flowRoot + QStringLiteral("/resolve.log");
        const QString downloadLog = flowRoot + QStringLiteral("/download.log");
        const QString installerLog = flowRoot + QStringLiteral("/installer.log");
        const QString pkexecMarker = flowRoot + QStringLiteral("/pkexec-called");
        writeScript(bin + "/apt-get",
                    ("printf '%s\\n' \"$*\" >> " + shellQuote(resolveLog) + "\n"
                     "if [ \"$1\" = install ]; then\n"
                     "  echo \"'https://example.invalid/onboard_1.0_amd64.deb' onboard_1.0_amd64.deb 10 MD5Sum:00\"\n"
                     "  echo \"'https://example.invalid/librime-data-stroke_1.0_all.deb' librime-data-stroke_1.0_all.deb 10 MD5Sum:00\"\n"
                     "fi\n"
                     "exit 0\n").toUtf8());
        writeScript(bin + "/apt",
                    ("printf '%s\\n' \"$*\" >> " + shellQuote(downloadLog) + "\n"
                     ": > onboard_1.0_amd64.deb; : > librime-data-stroke_1.0_all.deb\n"
                     "exit 0\n").toUtf8());
        writeScript(bin + "/deepin-deb-installer",
                    ("printf '%s\\n' \"$*\" >> " + shellQuote(installerLog) + "\n"
                     "exit 0\n").toUtf8());
        writeScript(bin + "/pkexec", (": > " + shellQuote(pkexecMarker) + "\nexit 0\n").toUtf8());

        QProcessEnvironment flowEnv = baseEnv(flowRoot, flowRoot + QStringLiteral("/sysroot"));
        flowEnv.insert(QStringLiteral("PATH"), bin);
        Environment environment;
        environment.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
        environment.packageManagerName = QStringLiteral("apt-get");
        environment.packageManagerPath = bin + QStringLiteral("/apt-get");
        environment.systemPackageInstallerPath = bin + QStringLiteral("/deepin-deb-installer");
        environment.systemPackageInstallerFound = true;

        QString error;
        T9_CHECK(ctx, DependencyInstaller::supportsSystemPackageInstaller(environment, flowEnv, &error));
        T9_CHECK(ctx, error.isEmpty());

        const Command resolve = DependencyInstaller::buildDownloadListCommand(
                QStringList() << QStringLiteral("onboard") << QStringLiteral("librime-data-stroke"),
                QStringLiteral("apt-get"), flowEnv, &error);
        T9_CHECK(ctx, resolve.isValid());
        T9_CHECK_EQ(ctx, resolve.program, bin + QStringLiteral("/apt-get"));
        T9_CHECK_CONTAINS(ctx, resolve.arguments.join(QLatin1Char(' ')), QStringLiteral("--print-uris"));
        T9_CHECK_CONTAINS(ctx, resolve.arguments.join(QLatin1Char(' ')), QStringLiteral("--reinstall"));
        T9_CHECK_CONTAINS(ctx, resolve.arguments.join(QLatin1Char(' ')), QStringLiteral("onboard"));

        const Command download = DependencyInstaller::buildDownloadCommand(
                QStringList() << QStringLiteral("onboard:amd64") << QStringLiteral("librime-data-stroke"),
                flowRoot + QStringLiteral("/dl"), flowEnv, &error);
        T9_CHECK(ctx, download.isValid());
        T9_CHECK_EQ(ctx, download.program, bin + QStringLiteral("/apt"));
        T9_CHECK_EQ(ctx, download.arguments.join(QLatin1Char(' ')),
                    QStringLiteral("download onboard:amd64 librime-data-stroke"));
        T9_CHECK_EQ(ctx, download.workingDirectory, flowRoot + QStringLiteral("/dl"));

        const LocalPackageInstallResult result =
                DependencyInstaller::installWithSystemPackageInstaller(
                        environment,
                        QStringList() << QStringLiteral("onboard") << QStringLiteral("librime-data-stroke"),
                        flowEnv, flowRoot + QStringLiteral("/tmp"));
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, result.launched);
        T9_CHECK(ctx, result.error.isEmpty());
        T9_CHECK(ctx, result.downloadDirectory.startsWith(flowRoot + QStringLiteral("/tmp/t9linux-deps-")));
        T9_CHECK_EQ(ctx, result.packageSpecs.join(QStringLiteral(" ")),
                    QStringLiteral("onboard:amd64 librime-data-stroke"));
        T9_CHECK_EQ(ctx, result.debFiles.size(), 2);
        T9_CHECK_CONTAINS(ctx, result.detail, QStringLiteral("系统软件包安装器"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(resolveLog)), QStringLiteral("--print-uris"));
        const QString downloadArgs = QString::fromUtf8(readFile(downloadLog));
        T9_CHECK_CONTAINS(ctx, downloadArgs, QStringLiteral("download onboard:amd64 librime-data-stroke"));
        for (int i = 0; i < 40 && !QFileInfo::exists(installerLog); ++i) {
            QThread::msleep(25);
        }
        const QString installerArgs = QString::fromUtf8(readFile(installerLog));
        T9_CHECK_CONTAINS(ctx, installerArgs, result.downloadDirectory + QStringLiteral("/onboard_1.0_amd64.deb"));
        T9_CHECK_CONTAINS(ctx, installerArgs,
                          result.downloadDirectory + QStringLiteral("/librime-data-stroke_1.0_all.deb"));
        T9_CHECK(ctx, !QFileInfo::exists(pkexecMarker));

        Environment noInstaller = environment;
        noInstaller.systemPackageInstallerPath.clear();
        noInstaller.systemPackageInstallerFound = false;
        QFile::remove(bin + QStringLiteral("/deepin-deb-installer"));
        T9_CHECK(ctx, !DependencyInstaller::supportsSystemPackageInstaller(noInstaller, flowEnv, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("deepin-deb-installer"));
        const LocalPackageInstallResult failed =
                DependencyInstaller::installWithSystemPackageInstaller(
                        noInstaller, QStringList() << QStringLiteral("onboard"), flowEnv,
                        flowRoot + QStringLiteral("/tmp2"));
        T9_CHECK(ctx, !failed.ok);
        T9_CHECK_CONTAINS(ctx, failed.error, QStringLiteral("deepin-deb-installer"));
    }

    return finish(ctx, "tst_dependency_installer");
}
