// SPDX-License-Identifier: GPL-3.0-or-later
// 安装器端到端离屏测试：以隔离环境启动真正的 t9-installer 可执行文件，
// 验证 --help/--version/--check/--install/--uninstall/--deps-plan/--screenshot/--self-test。
// 依赖环境变量 T9_INSTALLER_BIN（由 CMake/CTest 注入）指向被测可执行文件。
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

RunResult runInstaller(const InstallerFixture &fixture, const QStringList &arguments)
{
    RunResult result;
    QProcess process;
    QProcessEnvironment env = fixture.env;
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    env.insert(QStringLiteral("XDG_RUNTIME_DIR"), fixture.root + QStringLiteral("/runtime"));
    if (qEnvironmentVariableIsSet("T9_TEST_TRANSLATIONS_DIR")) {
        // 构建目录中的 .qm：与安装后的 share/t9linux/i18n 等价的显式翻译目录。
        env.insert(QStringLiteral("T9_I18N_DIR"), qEnvironmentVariable("T9_TEST_TRANSLATIONS_DIR"));
    }
    process.setProcessEnvironment(env);
    const QString installer = qEnvironmentVariable("T9_INSTALLER_BIN");
    const QString runner = qEnvironmentVariable("T9_INSTALLER_RUNNER");
    if (!runner.isEmpty()) {
        // 沙箱/交叉环境：通过 T9_TEST_RUNNER 包装器加载目标程序及其动态库。
        process.setProgram(runner);
        process.setArguments(QStringList{installer} + arguments);
        const QString rootfs = qEnvironmentVariable("T9_HOST_ROOTFS", QStringLiteral("/run/host/rootfs"));
        const QString platforms = rootfs + QStringLiteral("/usr/lib/") + hostMultiarchTriple()
            + QStringLiteral("/qt6/plugins/platforms");
        if (QFileInfo(platforms).isDir() && !env.contains(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"))) {
            env.insert(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"), platforms);
            process.setProcessEnvironment(env);
        }
    } else {
        process.setProgram(installer);
        process.setArguments(arguments);
    }
    process.start();
    if (!process.waitForStarted(15000)) {
        result.standardError = QStringLiteral("启动失败：") + process.errorString();
        return result;
    }
    result.started = true;
    if (!process.waitForFinished(120000)) {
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

/// 读取 PNG IHDR 中的宽高；窗口默认尺寸与文档一致（940×760）由截图测试锁定。
bool pngSize(const QString &path, int *width, int *height)
{
    const QByteArray content = readFile(path);
    if (content.size() < 24 || !content.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8))
        || content.mid(12, 4) != QByteArray("IHDR")) {
        return false;
    }
    const auto readBigEndian = [&content](int offset) {
        return (static_cast<int>(static_cast<quint8>(content.at(offset))) << 24)
            | (static_cast<int>(static_cast<quint8>(content.at(offset + 1))) << 16)
            | (static_cast<int>(static_cast<quint8>(content.at(offset + 2))) << 8)
            | static_cast<int>(static_cast<quint8>(content.at(offset + 3)));
    };
    *width = readBigEndian(16);
    *height = readBigEndian(20);
    return *width > 0 && *height > 0;
}

void reportFailure(const char *label, const RunResult &result)
{
    std::fprintf(stderr, "---- %s: exit=%d ----\nstdout:\n%s\nstderr:\n%s\n----\n", label, result.exitCode,
                 qPrintable(result.standardOutput), qPrintable(result.standardError));
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Context ctx;

    InstallerFixture f = makeReadyFixture("installer-offscreen");
    writeFile(f.root + "/fcitx-running", "1\n");
    QDir().mkpath(f.root + "/runtime");
    QFile::setPermissions(f.root + "/runtime",
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QDir().mkpath(f.root + "/screenshots");

    const QString installer = qEnvironmentVariable("T9_INSTALLER_BIN");
    T9_CHECK(ctx, !installer.isEmpty() && QFileInfo(installer).isExecutable());
    if (installer.isEmpty()) {
        return finish(ctx, "tst_installer_offscreen");
    }

    const QStringList common = {QStringLiteral("--scheme-dir"), f.payload,
                                QStringLiteral("--resources-dir"), f.onboardResources};

    // --help / --version
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--help")});
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("用法："));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("--install --yes"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("绝不修改 /usr/share/rime-data"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("UOS V20 选 fcitx4"));
        T9_CHECK(ctx, !result.standardOutput.contains(QStringLiteral("未验证")));
        T9_CHECK(ctx, !result.standardOutput.contains(QStringLiteral("代码级")));
        T9_CHECK(ctx, !result.standardOutput.contains(QStringLiteral("Deepin 25")));
    }
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--version")});
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("t9-installer"));
    }

    // --check --json
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--check"), QStringLiteral("--json")} + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("check", result);
        }
        const QJsonObject root = parseJsonObject(result.standardOutput);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("ready")).toBool(), true);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("framework")).toObject().value(QStringLiteral("selected")).toString(),
                    QStringLiteral("fcitx5"));
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("resources")).toObject().value(QStringLiteral("schemeDir")).toString(),
                    f.payload);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("scheme")).toObject().value(QStringLiteral("schema")).toString(),
                    QStringLiteral("xiaobai_simp"));
        T9_CHECK(ctx, root.value(QStringLiteral("missingPackages")).toArray().isEmpty());
    }

    // --check 文本输出
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--check")} + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("小白 T9 安装器 · 环境检查"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("结论：环境满足安装条件"));
    }

#ifdef T9_TEST_TRANSLATIONS_EXPECTED
    // --lang en_US：帮助、环境检查、自检与参数错误均使用英文翻译
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--help"), QStringLiteral("--lang"),
                                                  QStringLiteral("en_US")});
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("Usage:"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput,
                          QStringLiteral("/usr/share/rime-data is never modified"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("UOS V20 selects fcitx4"));
        T9_CHECK(ctx, !result.standardOutput.contains(QStringLiteral("code-level")));
        T9_CHECK(ctx, !result.standardOutput.contains(QStringLiteral("not verified")));
        T9_CHECK(ctx, !result.standardOutput.contains(QStringLiteral("用法：")));
    }
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--check"), QStringLiteral("--lang"),
                                                             QStringLiteral("en_US")} + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("Xiaobai T9 Installer · Environment Check"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("Selected framework: Fcitx 5"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput,
                          QStringLiteral("Conclusion: environment meets installation requirements"));
    }
    {
        const QString shot = f.root + QStringLiteral("/screenshots/selftest-en.png");
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--self-test"), QStringLiteral("--screenshot"),
                                                             shot, QStringLiteral("--lang"), QStringLiteral("en_US")}
                                                     + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("self-test-en", result);
        }
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("Self-test passed"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("Status bar: Environment check complete:"));
        T9_CHECK(ctx, isPngFile(shot));
    }
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--bogus"), QStringLiteral("--lang"),
                                                  QStringLiteral("en_US")});
        T9_CHECK(ctx, result.started && result.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, result.standardError, QStringLiteral("Unknown option"));
    }
#endif

    // --install 未带 --yes：参数错误退出 2
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--install")} + common);
        T9_CHECK(ctx, result.started && result.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, result.standardError, QStringLiteral("--yes"));
        T9_CHECK(ctx, !QFileInfo::exists(f.dataHome + "/fcitx5/rime"));
    }

    // --deps-plan --json（就绪环境：无缺失依赖）
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--deps-plan"), QStringLiteral("--json")} + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        const QJsonObject root = parseJsonObject(result.standardOutput);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("ready")).toBool(), true);
        T9_CHECK(ctx, root.value(QStringLiteral("missingPackages")).toArray().isEmpty());
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("commandValid")).toBool(), true);
    }

    // --screenshot 四个页面（离屏渲染 DTK 窗口）
    for (int page = 0; page < 4; ++page) {
        const QString shot = f.root + QStringLiteral("/screenshots/page%1.png").arg(page);
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--screenshot"), shot,
                                                             QStringLiteral("--page"), QString::number(page)}
                                                     + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("screenshot", result);
        }
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("截图已保存："));
        T9_CHECK(ctx, QFileInfo(shot).isFile() && QFileInfo(shot).size() > 1000);
        T9_CHECK(ctx, isPngFile(shot));
        int width = 0;
        int height = 0;
        T9_CHECK(ctx, pngSize(shot, &width, &height));
        T9_CHECK_EQ(ctx, width, 940);
        T9_CHECK_EQ(ctx, height, 760);
    }

    // --self-test（离屏启动窗口、切换页面、验证诊断数据并截图）
    {
        const QString shot = f.root + QStringLiteral("/screenshots/selftest.png");
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--self-test"),
                                                             QStringLiteral("--screenshot"), shot}
                                                     + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("self-test", result);
        }
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("自检通过"));
        // 标题栏与高级选项开关的可见性回归断言（DTitlebar 嵌入模式标题栏空白、
        // DCheckBox 在 Chameleon 主题下勾选态不可见）。
        T9_CHECK_CONTAINS(ctx, result.standardOutput, QStringLiteral("标题栏显示标题内容：通过"));
        T9_CHECK_CONTAINS(ctx, result.standardOutput,
                          QStringLiteral("高级选项开关渲染正常（6 项）：通过"));
        T9_CHECK(ctx, isPngFile(shot));
        int width = 0;
        int height = 0;
        T9_CHECK(ctx, pngSize(shot, &width, &height));
        T9_CHECK_EQ(ctx, width, 940);
        T9_CHECK_EQ(ctx, height, 760);
    }

    // --install --yes --json：事务安装到隔离用户目录
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--install"), QStringLiteral("--yes"),
                                                             QStringLiteral("--json")}
                                                     + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("install", result);
        }
        const QJsonObject root = parseJsonObject(result.standardOutput);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("ok")).toBool(), true);
        const QJsonObject installed = root.value(QStringLiteral("result")).toObject();
        T9_CHECK_EQ(ctx, installed.value(QStringLiteral("framework")).toString(), QStringLiteral("fcitx5"));
        T9_CHECK_EQ(ctx, installed.value(QStringLiteral("rimeUserDir")).toString(), f.dataHome + "/fcitx5/rime");
        T9_CHECK_EQ(ctx, installed.value(QStringLiteral("deployed")).toBool(), true);
        T9_CHECK_EQ(ctx, installed.value(QStringLiteral("reloaded")).toBool(), true);
        T9_CHECK(ctx, !installed.value(QStringLiteral("transactionId")).toString().isEmpty());
        T9_CHECK(ctx, QFileInfo::exists(f.dataHome + "/fcitx5/rime/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, QFileInfo::exists(f.dataHome + "/fcitx5/rime/default.custom.yaml"));
        T9_CHECK(ctx, QFileInfo::exists(f.dataHome + "/onboard/layouts/xiaobai-t9.onboard"));
        T9_CHECK(ctx, QFileInfo::exists(f.dataHome + "/onboard/layouts/xiaobai-t9.svg"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.configHome + "/fcitx5/profile")),
                          QStringLiteral("rime"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + "/deploy.log")),
                          QStringLiteral("--build "));
        const QString installReloadLog = QString::fromUtf8(readFile(f.root + "/reload.log"));
        T9_CHECK_CONTAINS(ctx, installReloadLog, QStringLiteral("-e"));
        T9_CHECK_CONTAINS(ctx, installReloadLog, QStringLiteral("-d"));
        T9_CHECK_EQ(ctx, readFile(sysrootPath(f, "/usr/share/rime-data/default.yaml")),
                    QByteArray("schema_list: []\n"));
    }

    // 安装后 --check：scheme-enabled 变为通过
    {
        const RunResult result = runInstaller(f, QStringList{QStringLiteral("--check"), QStringLiteral("--json")} + common);
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        const QJsonObject root = parseJsonObject(result.standardOutput);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("ready")).toBool(), true);
        bool schemeEnabledPass = false;
        const QJsonArray items = root.value(QStringLiteral("items")).toArray();
        for (const QJsonValue &value : items) {
            const QJsonObject item = value.toObject();
            if (item.value(QStringLiteral("id")).toString() == QLatin1String("scheme-enabled")) {
                schemeEnabledPass = item.value(QStringLiteral("status")).toString() == QLatin1String("pass");
            }
        }
        T9_CHECK(ctx, schemeEnabledPass);
    }

    // --uninstall --yes --json：恢复安装前状态
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--uninstall"), QStringLiteral("--yes"),
                                                  QStringLiteral("--json")});
        T9_CHECK(ctx, result.started && result.exitCode == 0);
        if (result.exitCode != 0) {
            reportFailure("uninstall", result);
        }
        const QJsonObject root = parseJsonObject(result.standardOutput);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("ok")).toBool(), true);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("result")).toObject()
                            .value(QStringLiteral("transactionsRestored")).toInt(), 1);
        T9_CHECK(ctx, !QFileInfo::exists(f.dataHome + "/fcitx5/rime/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(f.dataHome + "/onboard/layouts/xiaobai-t9.onboard"));
        T9_CHECK_EQ(ctx, readFile(sysrootPath(f, "/usr/share/rime-data/default.yaml")),
                    QByteArray("schema_list: []\n"));
    }

    // --uninstall 未带 --yes：参数错误退出 2
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--uninstall")});
        T9_CHECK(ctx, result.started && result.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, result.standardError, QStringLiteral("--yes"));
    }

    // 未知选项退出 2
    {
        const RunResult result = runInstaller(f, {QStringLiteral("--bogus")});
        T9_CHECK(ctx, result.started && result.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, result.standardError, QStringLiteral("未知选项"));
    }

    return finish(ctx, "tst_installer_offscreen");
}
