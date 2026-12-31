// SPDX-License-Identifier: GPL-3.0-or-later
// 安装树隔离测试：把构建产物安装到 T9_TEST_TMP 下的独立前缀，切换到源码树之外的工作目录，
// 以隔离 XDG/sysroot 夹具运行“安装后的” t9-installer 与 t9-settings，验证安装树自洽：
//   - scheme/ 与 Onboard 资源随前缀安装到 <prefix>/share/t9linux/{scheme,onboard}；
//   - 安装后的 t9-installer 自动优先发现安装前缀资源（不依赖编译期源码路径或 --scheme-dir）；
//   - 翻译目录、三个应用图标与桌面入口（installer/settings/keyboard）及软键盘包装器
//     t9-onboard 随安装树提供，--lang 对安装后的两个程序生效；
//   - 安装后的 t9-installer --check --json 与 t9-settings --screenshot 可独立运行。
// 所有写入仅发生在 T9_TEST_TMP 下；不触碰宿主系统。
#include "installer_fixture.h"
#include "test_support.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>

using namespace t9test;

namespace {

struct RunResult {
    bool started = false;
    int exitCode = -1;
    QString standardOutput;
    QString standardError;
};

QProcessEnvironment hostEnvForCmake()
{
    // cmake 安装只依赖宿主工具链环境；测试变量本身从当前进程继承即可。
    return QProcessEnvironment::systemEnvironment();
}

RunResult runProcess(const QString &program, const QStringList &arguments,
                     const QProcessEnvironment &env, const QString &workingDirectory,
                     int timeoutMs)
{
    RunResult result;
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setProcessEnvironment(env);
    if (!workingDirectory.isEmpty()) {
        process.setWorkingDirectory(workingDirectory);
    }
    process.start();
    if (!process.waitForStarted(15000)) {
        result.standardError = QStringLiteral("启动失败：") + process.errorString();
        return result;
    }
    result.started = true;
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(5000);
        result.standardError = QStringLiteral("执行超时");
        return result;
    }
    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -999;
    result.standardOutput = QString::fromUtf8(process.readAllStandardOutput());
    result.standardError = QString::fromUtf8(process.readAllStandardError());
    return result;
}

QJsonObject parseJsonObject(const QString &text)
{
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return QJsonObject();
    }
    return document.object();
}

bool isPngFile(const QString &path)
{
    const QByteArray content = readFile(path);
    return content.size() > 8 && content.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8));
}

void reportFailure(const char *label, const RunResult &result)
{
    std::fprintf(stderr, "---- %s: exit=%d ----\nstdout:\n%s\nstderr:\n%s\n----\n", label,
                 result.exitCode, qPrintable(result.standardOutput),
                 qPrintable(result.standardError));
}

/// 运行安装前缀中的可执行文件；沙箱内通过 T9_INSTALLER_RUNNER 包装器加载。
RunResult runInstalled(const QString &binary, const QStringList &arguments,
                       const QProcessEnvironment &env, const QString &workingDirectory,
                       int timeoutMs)
{
    const QString runner = qEnvironmentVariable("T9_INSTALLER_RUNNER");
    if (!runner.isEmpty()) {
        return runProcess(runner, QStringList{binary} + arguments, env, workingDirectory, timeoutMs);
    }
    return runProcess(binary, arguments, env, workingDirectory, timeoutMs);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Context ctx;

    const QString tempRoot = QDir::cleanPath(qEnvironmentVariable("T9_TEST_TMP"));
    const QString cmake = qEnvironmentVariable("T9_INSTALLER_CMAKE");
    const QString buildDir = qEnvironmentVariable("T9_INSTALLER_BUILD_DIR");
    T9_CHECK(ctx, !tempRoot.isEmpty() && QFileInfo(tempRoot).isDir());
    T9_CHECK(ctx, !cmake.isEmpty());
    T9_CHECK(ctx, !buildDir.isEmpty() && QFileInfo(buildDir).isDir());
    if (tempRoot.isEmpty() || cmake.isEmpty() || buildDir.isEmpty()) {
        return finish(ctx, "tst_install_tree");
    }

    InstallerFixture f = makeReadyFixture("install-tree");
    writeFile(f.root + "/fcitx-running", "1\n");
    QDir().mkpath(f.root + "/runtime");
    QFile::setPermissions(f.root + "/runtime",
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    // 工作目录放在夹具根下（源码树之外），排除 cwd 候选对自动发现的干扰。
    const QString workDir = f.root + "/workdir";
    QDir().mkpath(workDir);
    const QString prefix = f.root + "/installed-prefix";

    // 1) cmake --install 到独立前缀
    {
        const QString runner = qEnvironmentVariable("T9_INSTALLER_RUNNER");
        QProcessEnvironment env = hostEnvForCmake();
        RunResult installed;
        if (!runner.isEmpty()) {
            installed = runProcess(runner,
                                   QStringList{cmake, QStringLiteral("--install"), buildDir,
                                               QStringLiteral("--prefix"), prefix},
                                   env, workDir, 180000);
        } else {
            installed = runProcess(cmake,
                                   QStringList{QStringLiteral("--install"), buildDir,
                                               QStringLiteral("--prefix"), prefix},
                                   env, workDir, 180000);
        }
        T9_CHECK(ctx, installed.started && installed.exitCode == 0);
        if (installed.exitCode != 0) {
            reportFailure("cmake --install", installed);
        }
    }

    const QString installedScheme = prefix + "/share/t9linux/scheme";
    const QString installedOnboard = prefix + "/share/t9linux/onboard";
    const QString installedI18n = prefix + "/share/t9linux/i18n";
    const QString installedIcons = prefix + "/share/icons/hicolor/scalable/apps";
    const QString installedDesktop = prefix + "/share/applications";
    const QString installedInstaller = prefix + "/bin/t9-installer";
    const QString installedSettings = prefix + "/bin/t9-settings";
    const QString installedOnboardWrapper = prefix + "/bin/t9-onboard";

    // 2) 安装前缀落在 T9_TEST_TMP 内，且可执行文件与资源齐备
    {
        const QString canonicalPrefix = QFileInfo(prefix).canonicalFilePath();
        T9_CHECK(ctx, !canonicalPrefix.isEmpty());
        T9_CHECK(ctx, canonicalPrefix.startsWith(QFileInfo(tempRoot).canonicalFilePath() + QLatin1Char('/')));
        T9_CHECK(ctx, QFileInfo(installedInstaller).isExecutable());
        T9_CHECK(ctx, QFileInfo(installedSettings).isExecutable());
        T9_CHECK(ctx, QFileInfo(installedOnboardWrapper).isFile());
        T9_CHECK(ctx, QFileInfo(installedOnboardWrapper).isExecutable());
        // 公共核心库以共享库随安装树/包分发，不再安装静态归档。
        bool installedSharedLib = false;
        for (const QString &candidate : {
                 prefix + QStringLiteral("/lib/libt9linux.so"),
                 prefix + QStringLiteral("/lib/") + hostMultiarchTriple()
                     + QStringLiteral("/libt9linux.so"),
                 prefix + QStringLiteral("/lib64/libt9linux.so")}) {
            if (QFileInfo(candidate).isFile()) {
                installedSharedLib = true;
                break;
            }
        }
        T9_CHECK(ctx, installedSharedLib);
        T9_CHECK(ctx, !QFileInfo(prefix + QStringLiteral("/lib/libt9linux.a")).exists());
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(installedOnboardWrapper)),
                          QStringLiteral("onboard-background.png"));
        T9_CHECK(ctx, QFileInfo(installedScheme + "/manifest.json").isFile());
        T9_CHECK(ctx, QFileInfo(installedScheme + "/xiaobai_simp.schema.yaml").isFile());
        T9_CHECK(ctx, QFileInfo(installedScheme + "/xiaobai_simp.dict.yaml").isFile());
        T9_CHECK(ctx, QFileInfo(installedScheme + "/dicts/word.dict.yaml").isFile());
        T9_CHECK(ctx, QFileInfo(installedOnboard + "/xiaobai-t9.onboard").isFile());
        T9_CHECK(ctx, QFileInfo(installedOnboard + "/xiaobai-t9.svg").isFile());
#ifdef T9_TEST_RIME_RUNTIME_EXPECTED
        // Rime Lua 运行库随安装树安装（libdir 可能带 multiarch 三元组）。
        QString installedRuntime;
        const QStringList runtimeCandidates = {
            prefix + QStringLiteral("/lib/t9linux/rime-lua"),
            prefix + QStringLiteral("/lib/") + hostMultiarchTriple()
                + QStringLiteral("/t9linux/rime-lua"),
            prefix + QStringLiteral("/lib64/t9linux/rime-lua"),
            prefix + QStringLiteral("/share/t9linux/rime-lua"),
        };
        for (const QString &candidate : runtimeCandidates) {
            if (QFileInfo(candidate + "/manifest.json").isFile()) {
                installedRuntime = candidate;
                break;
            }
        }
        T9_CHECK(ctx, !installedRuntime.isEmpty());
        if (!installedRuntime.isEmpty()) {
            T9_CHECK(ctx, QFileInfo(installedRuntime + "/fcitx-rime.so").isFile());
            T9_CHECK(ctx, QFileInfo(installedRuntime + "/librime.so.1.4.0").isFile());
            T9_CHECK(ctx, QFileInfo(installedRuntime + "/librime.so.1").exists());
            T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(installedRuntime + "/manifest.json")),
                              QStringLiteral("\"name\": \"t9-rime-lua\""));
        }
#endif
        const QString appId = QStringLiteral("cn.org.huansoft.xiaobai-t9-ime");
        for (const QString &suffix : {QStringLiteral(".installer"), QStringLiteral(".settings"),
                                      QStringLiteral(".keyboard")}) {
            const QString svg = installedIcons + QLatin1Char('/') + appId + suffix
                + QStringLiteral(".svg");
            const QString desktop = installedDesktop + QLatin1Char('/') + appId + suffix
                + QStringLiteral(".desktop");
            T9_CHECK(ctx, QFileInfo(svg).isFile());
            T9_CHECK(ctx, QFileInfo(desktop).isFile());
            if (QFileInfo(svg).isFile()) {
                const QString content = QString::fromUtf8(readFile(svg));
                T9_CHECK_CONTAINS(ctx, content, QStringLiteral("<svg"));
                T9_CHECK_CONTAINS(ctx, content, QStringLiteral("viewBox="));
            }
            if (QFileInfo(desktop).isFile()) {
                const QString content = QString::fromUtf8(readFile(desktop));
                T9_CHECK_CONTAINS(ctx, content, QStringLiteral("Icon=") + appId + suffix);
                T9_CHECK_CONTAINS(ctx, content, QStringLiteral("X-Deepin-AppID=") + appId);
                T9_CHECK_CONTAINS(ctx, content, QStringLiteral("Name[zh_CN]="));
                T9_CHECK_CONTAINS(ctx, content, QStringLiteral("Name[en_US]="));
            }
        }
        const QString installerDesktop =
            QString::fromUtf8(readFile(installedDesktop + "/" + appId + ".installer.desktop"));
        const QString settingsDesktop =
            QString::fromUtf8(readFile(installedDesktop + "/" + appId + ".settings.desktop"));
        const QString keyboardDesktop =
            QString::fromUtf8(readFile(installedDesktop + "/" + appId + ".keyboard.desktop"));
        T9_CHECK_CONTAINS(ctx, installerDesktop, QStringLiteral("Exec=t9-installer"));
        T9_CHECK_CONTAINS(ctx, settingsDesktop, QStringLiteral("Exec=t9-settings"));
        // 软键盘入口调用安装到同前缀 bin 的包装器 t9-onboard（安装树副本保持相对 Exec）。
        T9_CHECK_CONTAINS(ctx, keyboardDesktop,
                          QStringLiteral("Exec=t9-onboard --layout xiaobai-t9 --size 380x413"));
        T9_CHECK_NOT_CONTAINS(ctx, keyboardDesktop, QStringLiteral("Exec=/opt/apps/"));
#ifdef T9_TEST_TRANSLATIONS_EXPECTED
        for (const QString &name : {QStringLiteral("t9-installer_zh_CN.qm"),
                                    QStringLiteral("t9-installer_en_US.qm"),
                                    QStringLiteral("t9-settings_zh_CN.qm"),
                                    QStringLiteral("t9-settings_en_US.qm")}) {
            const QFileInfo qm(installedI18n + QLatin1Char('/') + name);
            T9_CHECK(ctx, qm.isFile() && qm.size() > 0);
        }
#endif
    }

    // 3) 按安装清单核对方案负载：除 default.custom.yaml 模板外，每个清单项都必须落盘；
    //    条目总数随方案清单动态变化，不在此写死。
    int payloadCount = 0;
    {
        const QJsonObject manifest =
            parseJsonObject(QString::fromUtf8(readFile(installedScheme + "/manifest.json")));
        const QJsonArray files = manifest.value(QStringLiteral("files")).toArray();
        T9_CHECK(ctx, files.size() > 0);
        bool hasTemplate = false;
        for (const QJsonValue &value : files) {
            const QString relative = value.toString();
            T9_CHECK(ctx, !relative.isEmpty());
            if (relative == QLatin1String("default.custom.yaml")) {
                hasTemplate = true;
                continue;
            }
            const QFileInfo file(installedScheme + QLatin1Char('/') + relative);
            T9_CHECK(ctx, file.isFile() && !file.isSymLink());
            if (file.isFile()) {
                ++payloadCount;
            }
        }
        T9_CHECK_EQ(ctx, payloadCount,
                    files.size() - (hasTemplate ? 1 : 0));
        T9_CHECK_EQ(ctx, manifest.value(QStringLiteral("schema")).toString(),
                    QStringLiteral("xiaobai_simp"));
    }

    // 4) 在源码树之外启动“安装后的” t9-installer --check --json：
    //    不传 --scheme-dir/--resources-dir，不设置 T9_INSTALLER_* 覆盖变量。
    {
        QProcessEnvironment env = f.env;
        env.remove(QStringLiteral("T9_INSTALLER_SCHEME_DIR"));
        env.remove(QStringLiteral("T9_INSTALLER_RESOURCES_DIR"));
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), f.root + QStringLiteral("/runtime"));
        const RunResult result =
            runInstalled(installedInstaller,
                         {QStringLiteral("--check"), QStringLiteral("--json")}, env, workDir, 120000);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("installed t9-installer --check", result);
        }
        const QJsonObject root = parseJsonObject(result.standardOutput);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("ready")).toBool(), true);
        const QJsonObject resources = root.value(QStringLiteral("resources")).toObject();
        T9_CHECK_EQ(ctx, resources.value(QStringLiteral("schemeDir")).toString(), installedScheme);
        T9_CHECK_EQ(ctx, resources.value(QStringLiteral("resourcesDir")).toString(), installedOnboard);
        const QJsonArray schemeCandidates = resources.value(QStringLiteral("schemeCandidates")).toArray();
        const QJsonArray resourceCandidates = resources.value(QStringLiteral("resourceCandidates")).toArray();
        T9_CHECK(ctx, schemeCandidates.size() > 0);
        T9_CHECK(ctx, resourceCandidates.size() > 0);
        if (schemeCandidates.size() > 0) {
            T9_CHECK_EQ(ctx, schemeCandidates.at(0).toString(), installedScheme);
        }
        if (resourceCandidates.size() > 0) {
            T9_CHECK_EQ(ctx, resourceCandidates.at(0).toString(), installedOnboard);
        }
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("scheme")).toObject()
                            .value(QStringLiteral("fileCount")).toInt(),
                    payloadCount);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("framework")).toObject()
                            .value(QStringLiteral("selected")).toString(), QStringLiteral("fcitx5"));
        // --check 只读：不得创建事务目录。
        T9_CHECK(ctx, !QFileInfo::exists(f.stateHome + QStringLiteral("/t9linux/transactions")));
    }

    // 5) 安装后的命令行界面语言：--lang 覆盖系统语言，翻译缺失时回退中文。
    {
        QProcessEnvironment env = f.env;
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), f.root + QStringLiteral("/runtime"));
        if (!qEnvironmentVariable("T9_INSTALLER_RUNNER").isEmpty()) {
            const QString rootfs =
                qEnvironmentVariable("T9_HOST_ROOTFS", QStringLiteral("/run/host/rootfs"));
            const QString platforms = rootfs + QStringLiteral("/usr/lib/") + hostMultiarchTriple()
                + QStringLiteral("/qt6/plugins/platforms");
            if (QFileInfo(platforms).isDir()) {
                env.insert(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"), platforms);
            }
        }

        const RunResult installerEn = runInstalled(
            installedInstaller, {QStringLiteral("--help"), QStringLiteral("--lang"), QStringLiteral("en_US")},
            env, workDir, 60000);
        T9_CHECK(ctx, installerEn.started && installerEn.exitCode == 0);
        if (installerEn.exitCode == 0) {
            T9_CHECK_CONTAINS(ctx, installerEn.standardOutput, QStringLiteral("Usage:"));
            T9_CHECK_CONTAINS(ctx, installerEn.standardOutput, QStringLiteral("Common options:"));
            T9_CHECK_NOT_CONTAINS(ctx, installerEn.standardOutput, QStringLiteral("用法："));
        }
        const RunResult installerZh = runInstalled(
            installedInstaller, {QStringLiteral("--help"), QStringLiteral("--lang"), QStringLiteral("zh_CN")},
            env, workDir, 60000);
        T9_CHECK(ctx, installerZh.started && installerZh.exitCode == 0);
        if (installerZh.exitCode == 0) {
            T9_CHECK_CONTAINS(ctx, installerZh.standardOutput, QStringLiteral("用法："));
            T9_CHECK_NOT_CONTAINS(ctx, installerZh.standardOutput, QStringLiteral("Usage:"));
        }

        const RunResult settingsEn = runInstalled(
            installedSettings, {QStringLiteral("--help"), QStringLiteral("--lang"), QStringLiteral("en_US")},
            env, workDir, 60000);
        T9_CHECK(ctx, settingsEn.started && settingsEn.exitCode == 0);
        if (settingsEn.exitCode == 0) {
            T9_CHECK_CONTAINS(ctx, settingsEn.standardOutput,
                              QStringLiteral("Xiaobai T9 Control Center:"));
            T9_CHECK_NOT_CONTAINS(ctx, settingsEn.standardOutput,
                                  QStringLiteral("小白 T9 控制中心："));
        }
        const RunResult settingsZh = runInstalled(
            installedSettings, {QStringLiteral("--help"), QStringLiteral("--lang"), QStringLiteral("zh_CN")},
            env, workDir, 60000);
        T9_CHECK(ctx, settingsZh.started && settingsZh.exitCode == 0);
        if (settingsZh.exitCode == 0) {
            T9_CHECK_CONTAINS(ctx, settingsZh.standardOutput, QStringLiteral("小白 T9 控制中心："));
            T9_CHECK_NOT_CONTAINS(ctx, settingsZh.standardOutput,
                                  QStringLiteral("Xiaobai T9 Control Center:"));
        }

        const RunResult installerAuto = runInstalled(
            installedInstaller, {QStringLiteral("--help")}, env, workDir, 60000);
        T9_CHECK(ctx, installerAuto.started && installerAuto.exitCode == 0);
        if (installerAuto.exitCode == 0) {
            T9_CHECK_CONTAINS(ctx, installerAuto.standardOutput, QStringLiteral("用法："));
        }
    }

    // 6) 安装后的 t9-settings 以离线模式渲染截图，验证安装树中的程序可独立运行。
    {
        QProcessEnvironment env = f.env;
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), f.root + QStringLiteral("/runtime"));
        const QString runner = qEnvironmentVariable("T9_INSTALLER_RUNNER");
        if (!runner.isEmpty()) {
            const QString rootfs = qEnvironmentVariable("T9_HOST_ROOTFS", QStringLiteral("/run/host/rootfs"));
            const QString platforms = rootfs + QStringLiteral("/usr/lib/") + hostMultiarchTriple()
                + QStringLiteral("/qt6/plugins/platforms");
            if (QFileInfo(platforms).isDir()) {
                env.insert(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"), platforms);
            }
        }
        const QString png = f.root + QStringLiteral("/installed-settings.png");
        const RunResult result =
            runInstalled(installedSettings,
                         {QStringLiteral("--screenshot"), png, QStringLiteral("--page"),
                          QStringLiteral("status")},
                         env, workDir, 120000);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("installed t9-settings --screenshot", result);
        }
        T9_CHECK(ctx, isPngFile(png));
    }

    // 7) 安装后的 t9-onboard 无需运行安装器：按安装树相对路径部署布局（以及可选的 Rime Lua 运行库）后启动 onboard。
    {
        const QString binDir = f.root + QStringLiteral("/onboard-bin");
        const QString marker = f.root + QStringLiteral("/onboard-marker.txt");
        QDir().mkpath(binDir);
        writeFile(marker, "");
        writeScript(binDir + "/onboard",
                    "#!/bin/sh\nprintf 'onboard:%s\\n' \"$*\" >> \"$T9_TEST_MARKER\"\nexit 0\n");
        const QString fcitxState = binDir + "/fcitx-state";
        writeFile(fcitxState, "1\n");
        writeScript(binDir + "/fcitx-remote",
                    (QStringLiteral("#!/bin/sh\nif [ \"$1\" = \"-e\" ]; then echo 0 > ")
                     + shellQuote(fcitxState)
                     + QStringLiteral("; echo remote-e >> \"$T9_TEST_MARKER\"; exit 0; fi\ncat ")
                     + shellQuote(fcitxState) + QStringLiteral("\n")).toUtf8());
        writeScript(binDir + "/fcitx",
                    "#!/bin/sh\necho \"fcitx:$*\" >> \"$T9_TEST_MARKER\"\nexit 0\n");
        QProcessEnvironment env = f.env;
        env.remove(QStringLiteral("T9_RIME_RUNTIME_DIR"));
        env.remove(QStringLiteral("T9_ONBOARD_RESOURCES_DIR"));
        env.insert(QStringLiteral("PATH"), binDir + QStringLiteral(":/usr/bin:/bin"));
        env.insert(QStringLiteral("T9_TEST_MARKER"), marker);
        const RunResult result =
            runInstalled(installedOnboardWrapper,
                         {QStringLiteral("--layout"), QStringLiteral("xiaobai-t9"),
                          QStringLiteral("--size"), QStringLiteral("380x413")},
                         env, workDir, 60000);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("installed t9-onboard", result);
        }
        const QString text = QString::fromUtf8(readFile(marker));
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("onboard:--layout xiaobai-t9 --size 380x413"));
        T9_CHECK(ctx, QFileInfo(f.dataHome + QStringLiteral("/onboard/layouts/xiaobai-t9.onboard")).isFile());
#ifdef T9_TEST_RIME_RUNTIME_EXPECTED
        T9_CHECK(ctx, result.standardError.isEmpty());
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("remote-e"));
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("fcitx:-d"));
        T9_CHECK(ctx, QFileInfo(f.configHome + QStringLiteral("/fcitx/lib/fcitx-rime.so")).isFile());
        T9_CHECK(ctx, QFileInfo(f.configHome + QStringLiteral("/fcitx/lib/librime.so.1.4.0")).isFile());
        T9_CHECK(ctx, QFileInfo(f.dataHome + QStringLiteral("/t9linux/rime-lua/installed.json")).isFile());
#else
        T9_CHECK_CONTAINS(ctx, result.standardError, QStringLiteral("未找到随包 Rime Lua 运行库"));
#endif
    }

    return finish(ctx, "tst_install_tree");
}
