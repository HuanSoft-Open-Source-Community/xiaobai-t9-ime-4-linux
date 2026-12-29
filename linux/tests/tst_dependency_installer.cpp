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

    // ---------- 发行版包名映射 ----------
    {
        Environment nonUos;
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(nonUos, QStringLiteral("rime-data-stroke")),
                    QStringLiteral("rime-data-stroke"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(nonUos, QStringLiteral("pkexec")),
                    QStringLiteral("pkexec"));

        Environment uos;
        uos.osId = QStringLiteral("uos");
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-prelude")),
                    QStringLiteral("librime-data"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-essay")),
                    QStringLiteral("librime-data"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-data-stroke")),
                    QStringLiteral("librime-data-stroke"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("libopencc-data")),
                    QStringLiteral("libopencc2-data"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("pkexec")),
                    QStringLiteral("policykit-1"));
        T9_CHECK(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("librime-plugin-lua")).isEmpty());
        T9_CHECK(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("librime-plugin-octagram")).isEmpty());
        T9_CHECK(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("fcitx5")).isEmpty());
        T9_CHECK(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("fcitx5-rime")).isEmpty());
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("librime-data-stroke")),
                    QStringLiteral("librime-data-stroke"));
        // UOS 20 方案数据包命名。
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-data-bopomofo")),
                    QStringLiteral("librime-data-bopomofo"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-data-cangjie5")),
                    QStringLiteral("librime-data-cangjie5"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-data-terra-pinyin")),
                    QStringLiteral("librime-data-terra-pinyin"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(uos, QStringLiteral("rime-data-luna-pinyin")),
                    QStringLiteral("librime-data-luna-pinyin"));
        // 非 UOS 环境原样返回。
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(nonUos, QStringLiteral("rime-data-bopomofo")),
                    QStringLiteral("rime-data-bopomofo"));

        // 银河麒麟 KOS V10（Ubuntu 20.04 基线）：使用与 UOS 20 相同的官方源包名。
        Environment kylin;
        kylin.osId = QStringLiteral("kylin");
        kylin.osPrettyName = QStringLiteral("Kylin V10 SP1");
        kylin.osVersionId = QStringLiteral("v10");
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("rime-prelude")),
                    QStringLiteral("librime-data"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("rime-essay")),
                    QStringLiteral("librime-data"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("rime-data-stroke")),
                    QStringLiteral("librime-data-stroke"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("libopencc-data")),
                    QStringLiteral("libopencc2-data"));
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("pkexec")),
                    QStringLiteral("policykit-1"));
        T9_CHECK(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("librime-plugin-lua")).isEmpty());
        T9_CHECK(ctx, DependencyInstaller::packageForEnvironment(kylin, QStringLiteral("fcitx5-rime")).isEmpty());
        Environment kylin11 = kylin;
        kylin11.osVersionId = QStringLiteral("v11");
        T9_CHECK_EQ(ctx, DependencyInstaller::packageForEnvironment(kylin11, QStringLiteral("rime-prelude")),
                    QStringLiteral("rime-prelude"));
    }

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

        // KOS V10：按 fcitx4 栈给出 Ubuntu 20.04 可安装包名。
        Environment kylinEmpty;
        kylinEmpty.osId = QStringLiteral("kylin");
        kylinEmpty.osPrettyName = QStringLiteral("Kylin V10 SP1");
        kylinEmpty.osVersionId = QStringLiteral("v10");
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(kylinEmpty).join(QStringLiteral(",")),
                    QStringLiteral("fcitx,fcitx-rime,librime1,librime-bin,onboard,policykit-1"));

        // UOS：使用默认源真实存在的包名，不提供 lua/octagram/fcitx5-rime 包。
        Environment uosEmpty;
        uosEmpty.osId = QStringLiteral("uos");
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(uosEmpty).join(QStringLiteral(",")),
                    QStringLiteral("fcitx,fcitx-rime,librime1,librime-bin,onboard"));

        Environment uosFcitx4;
        uosFcitx4.osId = QStringLiteral("uos");
        uosFcitx4.fcitx4.installed = true;
        uosFcitx4.fcitx4.rimeAddonAvailable = true;
        uosFcitx4.rime.librimeFound = true;
        uosFcitx4.rime.rimeDeployerFound = true;
        uosFcitx4.rime.rimePlugins << QStringLiteral("octagram");
        uosFcitx4.onboard.installed = true;
        uosFcitx4.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
        T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(uosFcitx4).isEmpty());

        // UOS 只按 fcitx4 验收：仅装有 fcitx5 时仍要求安装 fcitx + fcitx-rime，不产生 fcitx5 建议。
        Environment uosFcitx5;
        uosFcitx5.osId = QStringLiteral("uos");
        uosFcitx5.fcitx5.installed = true;
        uosFcitx5.fcitx5.rimeAddonAvailable = true;
        uosFcitx5.rime.librimeFound = true;
        uosFcitx5.rime.rimeDeployerFound = true;
        uosFcitx5.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
        uosFcitx5.onboard.installed = true;
        uosFcitx5.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
        uosFcitx5.pkexecFound = true;
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(uosFcitx5).join(QStringLiteral(",")),
                    QStringLiteral("fcitx,fcitx-rime"));

        // UOS 的 fcitx4 缺少 Rime 插件时给出 fcitx-rime。
        Environment uosFcitx4NoAddon;
        uosFcitx4NoAddon.osId = QStringLiteral("uos");
        uosFcitx4NoAddon.fcitx4.installed = true;
        uosFcitx4NoAddon.rime.librimeFound = true;
        uosFcitx4NoAddon.rime.rimeDeployerFound = true;
        uosFcitx4NoAddon.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
        uosFcitx4NoAddon.onboard.installed = true;
        uosFcitx4NoAddon.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
        uosFcitx4NoAddon.pkexecFound = true;
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(uosFcitx4NoAddon).join(QStringLiteral(",")),
                    QStringLiteral("fcitx-rime"));

        // UOS 上 fcitx4 与 fcitx5 并存且都缺 Rime 插件：只建议 fcitx-rime，不出现 fcitx5/fcitx5-rime。
        Environment uosBoth;
        uosBoth.osId = QStringLiteral("uos");
        uosBoth.fcitx4.installed = true;
        uosBoth.fcitx5.installed = true;
        uosBoth.rime.librimeFound = true;
        uosBoth.rime.rimeDeployerFound = true;
        uosBoth.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
        uosBoth.onboard.installed = true;
        uosBoth.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
        uosBoth.pkexecFound = true;
        const QStringList uosBothPackages = DependencyInstaller::missingPackageSuggestions(uosBoth);
        T9_CHECK_EQ(ctx, uosBothPackages.join(QStringLiteral(",")), QStringLiteral("fcitx-rime"));
        T9_CHECK(ctx, !uosBothPackages.contains(QStringLiteral("fcitx5")));
        T9_CHECK(ctx, !uosBothPackages.contains(QStringLiteral("fcitx5-rime")));

        // Rime 方案数据映射：真实 UOS 20 缺失清单（bopomofo/bopomofo_tw/cangjie5/
        // terra_pinyin）映射到 UOS 官方源 librime-data-*；去重、稳定顺序；未知跳过；
        // 不自动安装、不提权。
        {
            Environment uosSchema;
            uosSchema.osId = QStringLiteral("uos");
            uosSchema.fcitx4.installed = true;
            uosSchema.fcitx4.rimeAddonAvailable = true;
            uosSchema.rime.librimeFound = true;
            uosSchema.rime.rimeDeployerFound = true;
            uosSchema.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
            uosSchema.onboard.installed = true;
            uosSchema.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
            uosSchema.pkexecFound = true;

            const QStringList uosMissing = {QStringLiteral("bopomofo"), QStringLiteral("bopomofo_tw"),
                                            QStringLiteral("cangjie5"), QStringLiteral("terra_pinyin")};
            const QStringList uosMapped =
                    DependencyInstaller::missingPackageSuggestions(uosSchema, uosMissing);
            T9_CHECK_EQ(ctx, uosMapped.join(QStringLiteral(",")),
                        QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,librime-data-terra-pinyin"));

            // 去重：重复方案与 luna_pinyin 系列（含 luna_pinyin_tw/luna_quanpin，
            // 同属 librime-data-luna-pinyin）只出现一次。
            const QStringList uosDup = DependencyInstaller::missingPackageSuggestions(
                    uosSchema, {QStringLiteral("bopomofo"), QStringLiteral("bopomofo_tw"),
                                QStringLiteral("cangjie5"), QStringLiteral("cangjie5"),
                                QStringLiteral("terra_pinyin"), QStringLiteral("luna_pinyin"),
                                QStringLiteral("luna_pinyin_simp"), QStringLiteral("luna_pinyin_tw"),
                                QStringLiteral("luna_quanpin"), QStringLiteral("luna_pinyin_fluency"),
                                QStringLiteral("stroke")});
            T9_CHECK_EQ(ctx, uosDup.join(QStringLiteral(",")),
                        QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,librime-data-terra-pinyin,"
                                       "librime-data-luna-pinyin,librime-data-stroke"));

            // 未知方案不产生任何包名；空输入不改变结果。
            T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(
                    uosSchema, {QStringLiteral("wubi"), QStringLiteral("pinyin_simp")}).isEmpty());
            T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(uosSchema).isEmpty());
            T9_CHECK(ctx, DependencyInstaller::missingPackageSuggestions(
                    uosSchema, QStringList()).isEmpty());
        }

        // 自动分析路径：missingSchemaIds 为空且 rimeSharedDataDirs 非空时，从
        // 共享 default.yaml 分析缺失方案（真实 UOS 20 夹具：8 项清单，仅
        // luna_pinyin/luna_pinyin_simp/luna_pinyin_fluency/stroke 文件存在）。
        {
            const QString sharedDir =
                    testRoot(QStringLiteral("tst_dependency_installer_shared")) + QStringLiteral("/rime-data");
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

            Environment uosAuto;
            uosAuto.osId = QStringLiteral("uos");
            uosAuto.fcitx4.installed = true;
            uosAuto.fcitx4.rimeAddonAvailable = true;
            uosAuto.rime.librimeFound = true;
            uosAuto.rime.rimeDeployerFound = true;
            uosAuto.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
            uosAuto.onboard.installed = true;
            uosAuto.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
            uosAuto.pkexecFound = true;
            uosAuto.rime.rimeSharedDataDirs << sharedDir;
            const QStringList uosAutoMapped = DependencyInstaller::missingPackageSuggestions(uosAuto);
            T9_CHECK_EQ(ctx, uosAutoMapped.join(QStringLiteral(",")),
                        QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,"
                                       "librime-data-terra-pinyin"));
        }

        // Deepin/Debian：缺失方案映射到 rime-data-*。
        {
            Environment deepin;
            deepin.fcitx5.installed = true;
            deepin.fcitx5.rimeAddonAvailable = true;
            deepin.rime.librimeFound = true;
            deepin.rime.rimeDeployerFound = true;
            deepin.rime.rimePlugins << QStringLiteral("lua") << QStringLiteral("octagram");
            deepin.onboard.installed = true;
            deepin.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
            deepin.pkexecFound = true;
            const QStringList mapped = DependencyInstaller::missingPackageSuggestions(
                    deepin, {QStringLiteral("bopomofo"), QStringLiteral("cangjie5"),
                             QStringLiteral("terra_pinyin"), QStringLiteral("stroke")});
            T9_CHECK_EQ(ctx, mapped.join(QStringLiteral(",")),
                        QStringLiteral("rime-data-bopomofo,rime-data-cangjie5,rime-data-terra-pinyin,"
                                       "rime-data-stroke"));

            // luna_pinyin_tw/luna_quanpin 是 luna-pinyin 同包别名，与 luna_pinyin
            // 系列合并去重后只产生一个 rime-data-luna-pinyin。
            const QStringList deepinAlias = DependencyInstaller::missingPackageSuggestions(
                    deepin, {QStringLiteral("luna_pinyin"), QStringLiteral("luna_pinyin_simp"),
                             QStringLiteral("luna_pinyin_tw"), QStringLiteral("luna_quanpin")});
            T9_CHECK_EQ(ctx, deepinAlias.join(QStringLiteral(",")), QStringLiteral("rime-data-luna-pinyin"));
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
        environment.osId = QStringLiteral("uos");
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

        // 缺少系统软件包安装器时明确失败，不退回 pkexec。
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
