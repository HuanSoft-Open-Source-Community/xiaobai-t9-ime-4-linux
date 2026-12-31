// SPDX-License-Identifier: GPL-3.0-or-later
// Qt i18n 基础设施测试：语言标签、翻译目录解析（含 T9_SYSROOT）、QTranslator 运行时加载、
// zh_CN/en_US 目录覆盖与应用身份显示名；不搜索 cwd/源码树，所有临时文件仅写 T9_TEST_TMP。
#include "test_support.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QTranslator>

#include "t9linux/app_identity.h"
#include "t9linux/i18n.h"

using namespace t9;
using namespace t9test;

namespace {

QString cleanAbsolute(const QString &path)
{
    return QDir::cleanPath(path);
}

bool copyTranslations(const QString &sourceDir, const QString &targetDir)
{
    const QStringList names = {
        QStringLiteral("t9-installer_zh_CN.qm"),
        QStringLiteral("t9-installer_en_US.qm"),
        QStringLiteral("t9-settings_zh_CN.qm"),
        QStringLiteral("t9-settings_en_US.qm"),
    };
    if (!QDir().mkpath(targetDir)) {
        return false;
    }
    for (const QString &name : names) {
        const QByteArray content = readFile(sourceDir + QLatin1Char('/') + name);
        if (content.isEmpty()) {
            return false;
        }
        if (!writeFile(targetDir + QLatin1Char('/') + name, content)) {
            return false;
        }
    }
    return true;
}

int installedTranslatorCount()
{
    return QCoreApplication::instance()
        ->findChildren<QTranslator *>(QStringLiteral("t9I18nTranslator"))
        .size();
}

void testIdentity(Context &ctx)
{
    T9_CHECK_EQ(ctx, app_identity::appId(), QStringLiteral("cn.org.huansoft.xiaobai-t9-ime"));
    T9_CHECK_EQ(ctx, app_identity::installerDesktopFileId(),
                QStringLiteral("cn.org.huansoft.xiaobai-t9-ime.installer"));
    T9_CHECK_EQ(ctx, app_identity::settingsDesktopFileId(),
                QStringLiteral("cn.org.huansoft.xiaobai-t9-ime.settings"));
    T9_CHECK_EQ(ctx, app_identity::keyboardDesktopFileId(),
                QStringLiteral("cn.org.huansoft.xiaobai-t9-ime.keyboard"));
    T9_CHECK_EQ(ctx, app_identity::installerIconName(), app_identity::installerDesktopFileId());
    T9_CHECK_EQ(ctx, app_identity::settingsIconName(), app_identity::settingsDesktopFileId());
    T9_CHECK_EQ(ctx, app_identity::keyboardIconName(), app_identity::keyboardDesktopFileId());
    T9_CHECK_EQ(ctx, app_identity::installerExecutableName(), QStringLiteral("t9-installer"));
    T9_CHECK_EQ(ctx, app_identity::settingsExecutableName(), QStringLiteral("t9-settings"));
    T9_CHECK_EQ(ctx, app_identity::keyboardExecutableName(), QStringLiteral("t9-onboard"));
    T9_CHECK_EQ(ctx, app_identity::installerDisplayName(), QStringLiteral("小白 T9 一键部署安装工具"));
    T9_CHECK_EQ(ctx, app_identity::settingsDisplayName(), QStringLiteral("小白 T9 控制中心"));
}

void testCanonicalTags(Context &ctx)
{
    bool ok = false;
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("auto"), &ok), QStringLiteral("auto"));
    T9_CHECK(ctx, ok);

    ok = false;
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("zh_CN"), &ok), QStringLiteral("zh_CN"));
    T9_CHECK(ctx, ok);
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("zh-CN.UTF-8"), &ok),
                QStringLiteral("zh_CN"));
    T9_CHECK(ctx, ok);
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("zh_Hans_CN@variant"), &ok),
                QStringLiteral("zh_CN"));
    T9_CHECK(ctx, ok);
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("zh"), &ok), QStringLiteral("zh_CN"));
    T9_CHECK(ctx, ok);

    ok = false;
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("en_US.UTF-8"), &ok),
                QStringLiteral("en_US"));
    T9_CHECK(ctx, ok);
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("EN-us"), &ok),
                QStringLiteral("en_US"));
    T9_CHECK(ctx, ok);
    T9_CHECK_EQ(ctx, i18n::canonicalLanguageTag(QStringLiteral("en"), &ok), QStringLiteral("en_US"));
    T9_CHECK(ctx, ok);

    ok = true;
    T9_CHECK(ctx, i18n::canonicalLanguageTag(QString(), &ok).isEmpty());
    T9_CHECK(ctx, !ok);
    ok = true;
    T9_CHECK(ctx, i18n::canonicalLanguageTag(QStringLiteral("fr_FR"), &ok).isEmpty());
    T9_CHECK(ctx, !ok);
    ok = true;
    T9_CHECK(ctx, i18n::canonicalLanguageTag(QStringLiteral("C"), &ok).isEmpty());
    T9_CHECK(ctx, !ok);
}

void testLanguageSelection(Context &ctx)
{
    const QProcessEnvironment empty;
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), empty),
                QStringLiteral("zh_CN"));

    QProcessEnvironment env;
    env.insert(QStringLiteral("T9_LANG"), QStringLiteral("en_US"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), env),
                QStringLiteral("en_US"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("zh_CN"), env),
                QStringLiteral("zh_CN"));

    env = QProcessEnvironment();
    env.insert(QStringLiteral("LANG"), QStringLiteral("en_US.UTF-8"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), env),
                QStringLiteral("en_US"));

    env = QProcessEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("en_US.UTF-8"));
    env.insert(QStringLiteral("LANG"), QStringLiteral("zh_CN.UTF-8"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), env),
                QStringLiteral("en_US"));

    env = QProcessEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    env.insert(QStringLiteral("LANG"), QStringLiteral("en_US.UTF-8"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), env),
                QStringLiteral("zh_CN"));

    env = QProcessEnvironment();
    env.insert(QStringLiteral("LANG"), QStringLiteral("fr_FR.UTF-8"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), env),
                QStringLiteral("zh_CN"));

    env = QProcessEnvironment();
    env.insert(QStringLiteral("T9_LANG"), QStringLiteral("fr_FR"));
    env.insert(QStringLiteral("LANG"), QStringLiteral("en_US.UTF-8"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("auto"), env),
                QStringLiteral("en_US"));

    env = QProcessEnvironment();
    env.insert(QStringLiteral("T9_LANG"), QStringLiteral("en_US"));
    T9_CHECK_EQ(ctx, i18n::selectLanguageTag(QStringLiteral("fr_FR"), env),
                QStringLiteral("en_US"));
}

void testTranslationDirectories(Context &ctx, const QString &root, const QString &buildTranslations)
{
    const QString binDir = root + QStringLiteral("/app/bin");
    const QString installedI18n = root + QStringLiteral("/app/share/t9linux/i18n");
    QDir().mkpath(binDir);
    QDir().mkpath(installedI18n);

    // 环境变量与安装后应用相对路径同时存在：按顺序返回两项（环境变量优先）。
    {
        QProcessEnvironment env;
        env.insert(QStringLiteral("T9_I18N_DIR"), buildTranslations);
        const QStringList dirs = i18n::translationDirectories(binDir, env);
        T9_CHECK_EQ(ctx, dirs.size(), 2);
        if (dirs.size() == 2) {
            T9_CHECK_EQ(ctx, dirs.at(0), cleanAbsolute(buildTranslations));
            T9_CHECK_EQ(ctx, dirs.at(1), cleanAbsolute(installedI18n));
        }
    }

    // 相对的 T9_I18N_DIR 不按 cwd 解析，忽略后仍回退应用相对路径。
    {
        QProcessEnvironment env;
        env.insert(QStringLiteral("T9_I18N_DIR"), QStringLiteral("translations"));
        const QStringList dirs = i18n::translationDirectories(binDir, env);
        T9_CHECK_EQ(ctx, dirs, QStringList{cleanAbsolute(installedI18n)});
    }

    // 相对的 applicationDir 同样忽略；没有任何合法候选时返回空列表。
    {
        const QProcessEnvironment env;
        const QStringList dirs =
            i18n::translationDirectories(QStringLiteral("relative/bin"), env);
        T9_CHECK(ctx, dirs.isEmpty());
    }

    // T9_SYSROOT：系统绝对路径统一映射到 sysroot 下。
    {
        const QString sysroot = root + QStringLiteral("/sysroot");
        QProcessEnvironment env;
        env.insert(QStringLiteral("T9_SYSROOT"), sysroot);
        env.insert(QStringLiteral("T9_I18N_DIR"), QStringLiteral("/usr/share/t9linux/i18n"));
        const QStringList dirs =
            i18n::translationDirectories(QStringLiteral("/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin"),
                                         env);
        T9_CHECK_EQ(ctx, dirs.size(), 2);
        if (dirs.size() == 2) {
            T9_CHECK_EQ(ctx, dirs.at(0), sysroot + QStringLiteral("/usr/share/t9linux/i18n"));
            T9_CHECK_EQ(ctx, dirs.at(1),
                        sysroot
                            + QStringLiteral(
                                "/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/share/t9linux/i18n"));
        }
    }

    // 未设置 T9_I18N_DIR 且未显式传 applicationDir 时，使用当前可执行文件目录。
    {
        const QProcessEnvironment env;
        const QStringList dirs = i18n::translationDirectories(QString(), env);
        const QString runtimeDir = i18n::runtimeApplicationDirectory();
        const QString expected =
            cleanAbsolute(runtimeDir + QStringLiteral("/../share/t9linux/i18n"));
        T9_CHECK_EQ(ctx, dirs, QStringList{expected});
        T9_CHECK(ctx, !runtimeDir.isEmpty() && QDir(runtimeDir).isAbsolute());
        // 通过动态加载器启动时 /proc/self/exe 指向加载器，此时必须回到 argv[0] 的程序目录。
        const QString executableName =
            QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        const bool viaLoader =
            executableName.startsWith(QStringLiteral("ld-")) || executableName == QLatin1String("ld.so");
        if (!viaLoader) {
            T9_CHECK_EQ(ctx, runtimeDir, cleanAbsolute(QCoreApplication::applicationDirPath()));
        } else {
            const QStringList arguments = QCoreApplication::arguments();
            T9_CHECK(ctx, !arguments.isEmpty());
            if (!arguments.isEmpty()) {
                T9_CHECK_EQ(ctx, runtimeDir,
                            cleanAbsolute(QFileInfo(arguments.first()).absolutePath()));
            }
        }
    }
}

void testRuntimeLoading(Context &ctx, const QString &root, const QString &buildTranslations)
{
#ifdef T9_TEST_TRANSLATIONS_DIR
    QCoreApplication *app = QCoreApplication::instance();
    const QString installedI18n = root + QStringLiteral("/app/share/t9linux/i18n");
    T9_CHECK(ctx, copyTranslations(buildTranslations, installedI18n));

    QProcessEnvironment env;
    env.insert(QStringLiteral("T9_I18N_DIR"), buildTranslations);

    // 1) en_US：安装器目录加载并覆盖应用身份、CLI 版本与中文源串。
    {
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::installerExecutableName(), QStringLiteral("en_US"), env);
        T9_CHECK(ctx, result.loaded);
        T9_CHECK_EQ(ctx, result.languageTag, QStringLiteral("en_US"));
        T9_CHECK_EQ(ctx, result.filePath,
                    cleanAbsolute(buildTranslations) + QStringLiteral("/t9-installer_en_US.qm"));
        T9_CHECK(ctx, result.error.isEmpty());
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 1);
        T9_CHECK_EQ(ctx, app_identity::installerDisplayName(), QStringLiteral("Xiaobai T9 Installer"));
        T9_CHECK_EQ(ctx, app_identity::settingsDisplayName(), QStringLiteral("Xiaobai T9 Control Center"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("InstallerCli", "t9-installer %1（%2）"),
                    QStringLiteral("t9-installer %1 (%2)"));
    }

    // 2) 切换控制中心 en_US：旧翻译器被移除，安装器目录不再生效。
    {
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::settingsExecutableName(), QStringLiteral("en_US"), env);
        T9_CHECK(ctx, result.loaded);
        T9_CHECK_EQ(ctx, result.filePath,
                    cleanAbsolute(buildTranslations) + QStringLiteral("/t9-settings_en_US.qm"));
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 1);
        T9_CHECK_EQ(ctx, app_identity::settingsDisplayName(), QStringLiteral("Xiaobai T9 Control Center"));
        // 两个翻译目录都包含共享的 AppIdentity 上下文；控制中心切换后安装器专属上下文失效。
        T9_CHECK_EQ(ctx, app_identity::installerDisplayName(), QStringLiteral("Xiaobai T9 Installer"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("InstallerCli", "t9-installer %1（%2）"),
                    QStringLiteral("t9-installer %1（%2）"));
        T9_CHECK_EQ(ctx,
                    QCoreApplication::translate(
                        "SettingsCli", "未知页面：%1（可选：status、t9、phrase、skin、diagnose）"),
                    QStringLiteral("Unknown page: %1 (choices: status, t9, phrase, skin, diagnose)"));
        // DTK 标题栏菜单与标准关于对话框文案随 --lang 切换。
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "About"),
                    QStringLiteral("About"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Exit"),
                    QStringLiteral("Exit"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Help"),
                    QStringLiteral("Help"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Theme"),
                    QStringLiteral("Theme"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Light Theme"),
                    QStringLiteral("Light Theme"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Dark Theme"),
                    QStringLiteral("Dark Theme"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "System Theme"),
                    QStringLiteral("System Theme"));
    }

    // 3) zh_CN 覆盖：加载中文目录后仍返回中文源串且 QTranslator 正常安装。
    {
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::installerExecutableName(), QStringLiteral("auto"), env);
        T9_CHECK(ctx, result.loaded);
        T9_CHECK_EQ(ctx, result.languageTag, QStringLiteral("zh_CN"));
        T9_CHECK_EQ(ctx, result.filePath,
                    cleanAbsolute(buildTranslations) + QStringLiteral("/t9-installer_zh_CN.qm"));
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 1);
        T9_CHECK_EQ(ctx, app_identity::installerDisplayName(), QStringLiteral("小白 T9 一键部署安装工具"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("InstallerCli", "t9-installer %1（%2）"),
                    QStringLiteral("t9-installer %1（%2）"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "About"),
                    QStringLiteral("关于"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Exit"),
                    QStringLiteral("退出"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Help"),
                    QStringLiteral("帮助"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Theme"),
                    QStringLiteral("主题"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Light Theme"),
                    QStringLiteral("浅色"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "Dark Theme"),
                    QStringLiteral("深色"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("TitleBarMenu", "System Theme"),
                    QStringLiteral("跟随系统"));
        T9_CHECK_EQ(ctx, QCoreApplication::translate("DAboutDialog", "%1 is released under %2"),
                    QStringLiteral("%1遵循%2协议发布"));
    }

    // 4) 应用相对路径加载：不设置 T9_I18N_DIR，通过显式 appDir 找到 share/t9linux/i18n。
    {
        const QProcessEnvironment cleanEnv;
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::installerExecutableName(), QStringLiteral("en_US"), cleanEnv,
            root + QStringLiteral("/app/bin"));
        T9_CHECK(ctx, result.loaded);
        T9_CHECK_EQ(ctx, result.filePath, installedI18n + QStringLiteral("/t9-installer_en_US.qm"));
        T9_CHECK_EQ(ctx, app_identity::installerDisplayName(), QStringLiteral("Xiaobai T9 Installer"));
    }

    // 5) T9_SYSROOT 映射后的目录同样可加载。
    {
        const QString sysroot = root + QStringLiteral("/sysroot");
        T9_CHECK(ctx, copyTranslations(buildTranslations,
                                       sysroot + QStringLiteral("/usr/share/t9linux/i18n")));
        QProcessEnvironment sysEnv;
        sysEnv.insert(QStringLiteral("T9_SYSROOT"), sysroot);
        sysEnv.insert(QStringLiteral("T9_I18N_DIR"), QStringLiteral("/usr/share/t9linux/i18n"));
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::settingsExecutableName(), QStringLiteral("en_US"), sysEnv);
        T9_CHECK(ctx, result.loaded);
        T9_CHECK_EQ(ctx, result.filePath,
                    sysroot + QStringLiteral("/usr/share/t9linux/i18n/t9-settings_en_US.qm"));
        T9_CHECK_EQ(ctx, app_identity::settingsDisplayName(), QStringLiteral("Xiaobai T9 Control Center"));
    }

    // 6) 缺失目录/文件：回退源语言并清理已安装翻译器。
    {
        const QString emptyDir = root + QStringLiteral("/empty-i18n");
        QDir().mkpath(emptyDir);
        QProcessEnvironment missingEnv;
        missingEnv.insert(QStringLiteral("T9_I18N_DIR"), emptyDir);
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::installerExecutableName(), QStringLiteral("en_US"), missingEnv);
        T9_CHECK(ctx, !result.loaded);
        T9_CHECK_EQ(ctx, result.languageTag, QStringLiteral("en_US"));
        T9_CHECK(ctx, result.error.contains(QStringLiteral("未找到翻译文件")));
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 0);
        T9_CHECK_EQ(ctx, app_identity::settingsDisplayName(), QStringLiteral("小白 T9 控制中心"));
    }

    // 7) 没有合法目录：明确报错并回退源语言。
    {
        const QProcessEnvironment cleanEnv;
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::installerExecutableName(), QStringLiteral("en_US"), cleanEnv,
            QStringLiteral("relative/app/bin"));
        T9_CHECK(ctx, !result.loaded);
        T9_CHECK(ctx, result.error.contains(QStringLiteral("未找到可用的翻译目录")));
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 0);
    }

    // 8) 翻译文件损坏：加载失败，不保留旧翻译器。
    {
        const QString corruptDir = root + QStringLiteral("/corrupt-i18n");
        QDir().mkpath(corruptDir);
        writeFile(corruptDir + QStringLiteral("/t9-installer_en_US.qm"), "not a Qt qm file\n");
        QProcessEnvironment corruptEnv;
        corruptEnv.insert(QStringLiteral("T9_I18N_DIR"), corruptDir);
        T9_CHECK(ctx,
                 i18n::installTranslator(app, app_identity::installerExecutableName(),
                                         QStringLiteral("zh_CN"), env)
                     .loaded);
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 1);
        const i18n::TranslationResult result = i18n::installTranslator(
            app, app_identity::installerExecutableName(), QStringLiteral("en_US"), corruptEnv);
        T9_CHECK(ctx, !result.loaded);
        T9_CHECK_EQ(ctx, result.filePath, corruptDir + QStringLiteral("/t9-installer_en_US.qm"));
        T9_CHECK(ctx, result.error.contains(QStringLiteral("无法加载翻译文件")));
        T9_CHECK_EQ(ctx, installedTranslatorCount(), 0);
    }

    // 9) 非法入参：空应用/非法翻译域名均失败。
    {
        T9_CHECK(ctx, !i18n::installTranslator(nullptr, QStringLiteral("t9-installer"),
                                               QStringLiteral("en_US"), env)
                           .loaded);
        const i18n::TranslationResult invalidName = i18n::installTranslator(
            app, QStringLiteral("../t9-installer"), QStringLiteral("en_US"), env);
        T9_CHECK(ctx, !invalidName.loaded);
        T9_CHECK(ctx, invalidName.error.contains(QStringLiteral("不合法")));
    }
#else
    Q_UNUSED(root);
    Q_UNUSED(buildTranslations);
#endif
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Context ctx;

    const QString root = testRoot(QStringLiteral("tst_i18n"));
    QString buildTranslations;
#ifdef T9_TEST_TRANSLATIONS_DIR
    buildTranslations = QString::fromUtf8(T9_TEST_TRANSLATIONS_DIR);
    T9_CHECK(ctx, QFileInfo(buildTranslations).isDir());
    for (const QString &name : {QStringLiteral("t9-installer_zh_CN.qm"),
                                QStringLiteral("t9-installer_en_US.qm"),
                                QStringLiteral("t9-settings_zh_CN.qm"),
                                QStringLiteral("t9-settings_en_US.qm")}) {
        T9_CHECK(ctx, QFileInfo(buildTranslations + QLatin1Char('/') + name).isFile());
    }
#endif

    testIdentity(ctx);
    testCanonicalTags(ctx);
    testLanguageSelection(ctx);
    testTranslationDirectories(ctx, root, buildTranslations);
    testRuntimeLoading(ctx, root, buildTranslations);
    return finish(ctx, "tst_i18n");
}
