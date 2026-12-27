// SPDX-License-Identifier: GPL-3.0-or-later
// DependencyInstaller 单元测试：包名校验、缺失依赖建议、pkexec 命令构造且绝不自动执行。
#include "test_support.h"

#include <QDir>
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

        // UOS：使用默认源真实存在的包名，不提供 lua/octagram/fcitx5-rime 包。
        Environment uosEmpty;
        uosEmpty.osId = QStringLiteral("uos");
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(uosEmpty).join(QStringLiteral(",")),
                    QStringLiteral("fcitx,fcitx-rime,librime1,librime-bin,onboard,policykit-1"));

        Environment uosFcitx4;
        uosFcitx4.osId = QStringLiteral("uos");
        uosFcitx4.fcitx4.installed = true;
        uosFcitx4.fcitx4.rimeAddonAvailable = true;
        uosFcitx4.rime.librimeFound = true;
        uosFcitx4.rime.rimeDeployerFound = true;
        uosFcitx4.rime.rimePlugins << QStringLiteral("octagram");
        uosFcitx4.onboard.installed = true;
        uosFcitx4.onboard.settingsToolPath = QStringLiteral("/usr/bin/gsettings");
        T9_CHECK_EQ(ctx, DependencyInstaller::missingPackageSuggestions(uosFcitx4).join(QStringLiteral(",")),
                    QStringLiteral("policykit-1"));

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

    return finish(ctx, "tst_dependency_installer");
}
