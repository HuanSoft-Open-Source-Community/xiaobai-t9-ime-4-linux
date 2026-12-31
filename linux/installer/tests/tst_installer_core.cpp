// SPDX-License-Identifier: GPL-3.0-or-later
// 安装器核心单元测试：参数解析、资源校验、环境诊断、安装请求、非交互入口。
// 全部在 T9_TEST_TMP 隔离夹具中运行，不访问宿主 fcitx/rime/onboard 配置。
#include "installer_core.h"
#include "installer_fixture.h"
#include "test_support.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QThread>

using namespace t9;
using namespace t9::installer;
using namespace t9test;

namespace {

const DiagItem *findDiag(const DiagnosticsReport &report, const QString &id)
{
    for (const DiagItem &item : report.items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

bool hasDiag(const DiagnosticsReport &report, const QString &id, DiagStatus status)
{
    const DiagItem *item = findDiag(report, id);
    return item && item->status == status;
}

bool waitForFileContains(const QString &path, const QString &needle, int timeoutMs = 4000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (QString::fromUtf8(readFile(path)).contains(needle)) {
            return true;
        }
        QThread::msleep(20);
    }
    return QString::fromUtf8(readFile(path)).contains(needle);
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

QStringList jsonStringList(const QJsonValue &value)
{
    QStringList result;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &entry : array) {
        result.append(entry.toString());
    }
    return result;
}

void testCliParsing(Context &ctx)
{
    CliOptions options;
    QString error;

    T9_CHECK(ctx, parseCliOptions({}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::Gui);
    T9_CHECK_EQ(ctx, options.framework, QStringLiteral("auto"));
    T9_CHECK(ctx, !options.json && !options.yes);

    T9_CHECK(ctx, parseCliOptions({"--check", "--json", "--framework", "FCITX5", "--scheme-dir", "/x",
                                   "--resources-dir=/y"},
                                  &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::Check);
    T9_CHECK(ctx, options.json);
    T9_CHECK_EQ(ctx, options.framework, QStringLiteral("fcitx5"));
    T9_CHECK_EQ(ctx, options.schemeDir, QStringLiteral("/x"));
    T9_CHECK_EQ(ctx, options.resourcesDir, QStringLiteral("/y"));

    T9_CHECK(ctx, !parseCliOptions({"--install"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("--yes"));

    // 覆盖安装前备份（force）默认开启，CLI 不传 --force 也应允许覆盖更新。
    T9_CHECK(ctx, parseCliOptions({"--install", "--yes"}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::Install);
    T9_CHECK(ctx, options.force);

    T9_CHECK(ctx, parseCliOptions({"--install", "--yes", "--no-onboard", "--no-deploy", "--no-reload",
                                   "--no-configure-fcitx", "--no-enable-schema", "--force", "--framework=5"},
                                  &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::Install);
    T9_CHECK(ctx, options.yes && options.noOnboard && options.noDeploy && options.noReload);
    T9_CHECK(ctx, options.noConfigureFcitx && options.noEnableSchema && options.force);
    T9_CHECK_EQ(ctx, options.framework, QStringLiteral("5"));

    T9_CHECK(ctx, parseCliOptions({"--uninstall", "--yes", "--transaction", "tx-1", "--json"}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::Uninstall);
    T9_CHECK_EQ(ctx, options.transactionId, QStringLiteral("tx-1"));
    T9_CHECK(ctx, options.json);

    T9_CHECK(ctx, parseCliOptions({"--deps-plan", "--json"}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::DepsPlan);

    T9_CHECK(ctx, parseCliOptions({"--install-deps", "--yes", "--json"}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::InstallDeps);

    T9_CHECK(ctx, parseCliOptions({"--screenshot", "/tmp/out.png", "--page", "2"}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::Screenshot);
    T9_CHECK_EQ(ctx, options.outputPath, QStringLiteral("/tmp/out.png"));
    T9_CHECK_EQ(ctx, options.page, 2);

    T9_CHECK(ctx, parseCliOptions({"--self-test", "--screenshot=/tmp/self.png"}, &options, &error));
    T9_CHECK(ctx, options.mode == RunMode::SelfTest);
    T9_CHECK_EQ(ctx, options.outputPath, QStringLiteral("/tmp/self.png"));

    T9_CHECK(ctx, parseCliOptions({"--help", "--json"}, &options, &error));
    T9_CHECK(ctx, options.help);

    T9_CHECK(ctx, !parseCliOptions({"--check", "--install", "--yes"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("只能指定一个操作模式"));

    T9_CHECK(ctx, !parseCliOptions({"--check", "--page", "1"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("--page"));

    T9_CHECK(ctx, !parseCliOptions({"--screenshot", "/tmp/x.png", "--page", "4"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("--page"));

    T9_CHECK(ctx, !parseCliOptions({"--check", "--json", "--framework", "ibus"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("--framework"));

    T9_CHECK(ctx, !parseCliOptions({"--check", "--bogus"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未知选项"));

    T9_CHECK(ctx, !parseCliOptions({"--check", "--yes"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("--yes"));

    T9_CHECK(ctx, !parseCliOptions({"--install", "--yes", "--transaction", "tx"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("--transaction"));

    T9_CHECK(ctx, !parseCliOptions({"--check", "--json", "--screenshot", "/tmp/x.png"}, &options, &error));

    T9_CHECK(ctx, !parseCliOptions({"--check", "--json", "--framework"}, &options, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("缺少参数"));

    const QString usage = cliUsage(QStringLiteral("t9-installer"));
    T9_CHECK_CONTAINS(ctx, usage, QStringLiteral("用法："));
    T9_CHECK_CONTAINS(ctx, usage, QStringLiteral("--install --yes"));
    T9_CHECK_CONTAINS(ctx, usage, QStringLiteral("UOS V20 选 fcitx4"));
    T9_CHECK_NOT_CONTAINS(ctx, usage, QStringLiteral("未验证"));
    T9_CHECK_NOT_CONTAINS(ctx, usage, QStringLiteral("代码级"));
    T9_CHECK_NOT_CONTAINS(ctx, usage, QStringLiteral("Deepin 25"));
    T9_CHECK_CONTAINS(ctx, cliVersion(), QStringLiteral("t9-installer"));

    T9_CHECK(ctx, frameworkFromCli(QStringLiteral("fcitx5")) == FcitxFramework::Fcitx5);
    T9_CHECK(ctx, frameworkFromCli(QStringLiteral("5")) == FcitxFramework::Fcitx5);
    T9_CHECK(ctx, frameworkFromCli(QStringLiteral("fcitx4")) == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, frameworkFromCli(QStringLiteral("4")) == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, frameworkFromCli(QStringLiteral("auto")) == FcitxFramework::Unknown);
    T9_CHECK_EQ(ctx, frameworkCliValue(FcitxFramework::Fcitx5), QStringLiteral("fcitx5"));
    T9_CHECK_EQ(ctx, frameworkCliValue(FcitxFramework::Fcitx4), QStringLiteral("fcitx4"));
    T9_CHECK_EQ(ctx, frameworkCliValue(FcitxFramework::Unknown), QStringLiteral("auto"));
}

void testSchemeValidation(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-scheme");
    QString error;
    SchemeManifest manifest;

    T9_CHECK(ctx, validateSchemeDir(f.payload, &error, &manifest));
    T9_CHECK_EQ(ctx, manifest.schema, QStringLiteral("xiaobai_simp"));
    T9_CHECK_EQ(ctx, manifest.name, QStringLiteral("Test T9 Scheme"));
    T9_CHECK_EQ(ctx, manifest.version, QStringLiteral("0.1.0"));
    // default.custom.yaml 由安装器合并，不作为方案负载文件。
    T9_CHECK_EQ(ctx, manifest.files.size(), 2);
    T9_CHECK(ctx, manifest.files.contains(QStringLiteral("xiaobai_simp.schema.yaml")));
    T9_CHECK(ctx, manifest.files.contains(QStringLiteral("xiaobai_simp.dict.yaml")));
    T9_CHECK(ctx, !manifest.files.contains(QStringLiteral("default.custom.yaml")));

    // 缺少 manifest.json
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/no-such-dir", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不存在"));
    writeFile(f.root + "/empty-scheme/xiaobai_simp.schema.yaml", "schema: {}\n");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/empty-scheme", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("manifest.json"));

    // 非法 JSON
    writeFile(f.root + "/bad-json/manifest.json", "{ not json");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/bad-json", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("JSON"));

    // 非法 schema 名
    writeFile(f.root + "/bad-schema/manifest.json",
              "{\"schema\": \"../evil\", \"files\": [\"../evil.schema.yaml\"]}");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/bad-schema", &error));

    // schema 为 default 被拒绝
    writeFile(f.root + "/default-schema/manifest.json", "{\"schema\": \"default\"}");
    writeFile(f.root + "/default-schema/default.schema.yaml", "schema: {}\n");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/default-schema", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("schema"));

    // 清单路径穿越
    writeFile(f.root + "/traversal/manifest.json",
              "{\"schema\": \"xiaobai_simp\", \"files\": [\"xiaobai_simp.schema.yaml\", \"../escape.yaml\"]}");
    writeFile(f.root + "/traversal/xiaobai_simp.schema.yaml", "schema: {}\n");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/traversal", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不合法"));

    // 清单列出的文件缺失
    writeFile(f.root + "/missing-file/manifest.json",
              "{\"schema\": \"xiaobai_simp\", \"files\": [\"xiaobai_simp.schema.yaml\", \"missing.dict.yaml\"]}");
    writeFile(f.root + "/missing-file/xiaobai_simp.schema.yaml", "schema: {}\n");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/missing-file", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("缺失"));

    // 主方案文件未列出
    writeFile(f.root + "/no-main/manifest.json",
              "{\"schema\": \"xiaobai_simp\", \"files\": [\"xiaobai_simp.dict.yaml\"]}");
    writeFile(f.root + "/no-main/xiaobai_simp.dict.yaml", "config_version: '1'\n");
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/no-main", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("主方案文件"));

    // 符号链接文件被拒绝
    writeFile(f.root + "/symlink-scheme/manifest.json",
              "{\"schema\": \"xiaobai_simp\", \"files\": [\"xiaobai_simp.schema.yaml\"]}");
    writeFile(f.root + "/symlink-scheme/real.yaml", "schema: {}\n");
    T9_CHECK(ctx, QFile::link(f.root + "/symlink-scheme/real.yaml",
                              f.root + "/symlink-scheme/xiaobai_simp.schema.yaml"));
    T9_CHECK(ctx, !validateSchemeDir(f.root + "/symlink-scheme", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("符号链接"));

    // 未列出 files 时自动收集：忽略 default.custom.yaml、顶层 README.md 与 build/ 目录。
    writeFile(f.root + "/auto/manifest.json", "{\"schema\": \"xiaobai_simp\", \"name\": \"Auto\"}");
    writeFile(f.root + "/auto/xiaobai_simp.schema.yaml", "schema: {}\n");
    writeFile(f.root + "/auto/default.custom.yaml", "patch: {}\n");
    writeFile(f.root + "/auto/README.md", "# doc\n");
    writeFile(f.root + "/auto/build/generated.yaml", "x: 1\n");
    writeFile(f.root + "/auto/dicts/base.dict.yaml", "name: base\n");
    T9_CHECK(ctx, validateSchemeDir(f.root + "/auto", &error, &manifest));
    T9_CHECK(ctx, manifest.files.contains(QStringLiteral("xiaobai_simp.schema.yaml")));
    T9_CHECK(ctx, manifest.files.contains(QStringLiteral("dicts/base.dict.yaml")));
    T9_CHECK(ctx, !manifest.files.contains(QStringLiteral("default.custom.yaml")));
    T9_CHECK(ctx, !manifest.files.contains(QStringLiteral("README.md")));
    T9_CHECK(ctx, !manifest.files.contains(QStringLiteral("build/generated.yaml")));

    // Onboard 资源校验
    T9_CHECK(ctx, validateOnboardResources(f.onboardResources, &error));
    writeFile(f.root + "/onboard-no-svg/xiaobai-t9.onboard", "<onboard>\n");
    T9_CHECK(ctx, !validateOnboardResources(f.root + "/onboard-no-svg", &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("xiaobai-t9.svg"));
    writeFile(f.root + "/onboard-empty/xiaobai-t9.onboard", "");
    writeFile(f.root + "/onboard-empty/xiaobai-t9.svg", "<svg/>\n");
    T9_CHECK(ctx, !validateOnboardResources(f.root + "/onboard-empty", &error));
    T9_CHECK(ctx, !validateOnboardResources(f.root + "/missing-onboard", &error));
}

void testResourceResolution(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-resolve");

    ResolveOptions options;
    options.environment = f.env;
    options.schemeDir = f.payload;
    options.resourcesDir = f.onboardResources;
    ResourcePaths resolved = resolveResources(options);
    T9_CHECK_EQ(ctx, resolved.schemeDir, f.payload);
    T9_CHECK_EQ(ctx, resolved.resourcesDir, f.onboardResources);
    T9_CHECK_EQ(ctx, resolved.schemeCandidates.size(), 1);
    T9_CHECK_EQ(ctx, resolved.resourceCandidates.size(), 1);
    T9_CHECK(ctx, resolved.schemeError.isEmpty());
    T9_CHECK(ctx, resolved.resourcesError.isEmpty());

    // 显式指定无效目录时不回退自动搜索。
    options.schemeDir = f.root + "/nope";
    resolved = resolveResources(options);
    T9_CHECK(ctx, resolved.schemeDir.isEmpty());
    T9_CHECK(ctx, !resolved.schemeError.isEmpty());
    T9_CHECK_EQ(ctx, resolved.schemeCandidates.size(), 1);

    // 环境变量指定。
    QProcessEnvironment env = f.env;
    env.insert(QStringLiteral("T9_INSTALLER_SCHEME_DIR"), f.payload);
    env.insert(QStringLiteral("T9_INSTALLER_RESOURCES_DIR"), f.onboardResources);
    options.environment = env;
    options.schemeDir.clear();
    options.resourcesDir.clear();
    resolved = resolveResources(options);
    T9_CHECK_EQ(ctx, resolved.schemeDir, f.payload);
    T9_CHECK_EQ(ctx, resolved.resourcesDir, f.onboardResources);

    // 应用相对路径自动发现：把 appDir 设为 <root>/bin，安装前缀布局为 <root>/share/t9linux。
    writeFile(f.root + "/app/t9-installer", "x");
    QDir().mkpath(f.root + "/share/t9linux");
    // 通过复制构造可自动发现的布局。
    writeFile(f.root + "/share/t9linux/scheme/manifest.json",
              "{\"schema\": \"xiaobai_simp\", \"files\": [\"xiaobai_simp.schema.yaml\"]}");
    writeFile(f.root + "/share/t9linux/scheme/xiaobai_simp.schema.yaml", "schema: {}\n");
    writeFile(f.root + "/share/t9linux/onboard/xiaobai-t9.onboard", "<onboard>\n");
    writeFile(f.root + "/share/t9linux/onboard/xiaobai-t9.svg", "<svg/>\n");
    ResolveOptions autoOptions;
    autoOptions.environment = baseEnv(f.root, f.sysroot);
    autoOptions.appDir = f.root + "/app";
    resolved = resolveResources(autoOptions);
    T9_CHECK(ctx, resolved.schemeDir.endsWith(QStringLiteral("/share/t9linux/scheme")));
    T9_CHECK(ctx, resolved.resourcesDir.endsWith(QStringLiteral("/share/t9linux/onboard")));
    T9_CHECK(ctx, resolved.schemeCandidates.size() >= 1);
    T9_CHECK(ctx, resolved.schemeDir.startsWith(QFileInfo(f.root).canonicalFilePath() + QLatin1Char('/')));
    T9_CHECK(ctx, resolved.resourcesDir.startsWith(QFileInfo(f.root).canonicalFilePath() + QLatin1Char('/')));
}

void testDiagnosticsReady(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-diag-ready");
    applyProcessEnvironment(f.env);
    writeFile(f.root + "/fcitx-running", "1\n");

    DiagnosticsOptions options;
    options.environment = f.env;
    options.schemeDir = f.payload;
    options.resourcesDir = f.onboardResources;

    const DiagnosticsReport report = buildDiagnostics(options);
    T9_CHECK(ctx, report.selectionValid);
    T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx5);
    T9_CHECK_EQ(ctx, report.requestedFramework, QStringLiteral("auto"));
    T9_CHECK(ctx, report.schemeValid);
    T9_CHECK(ctx, report.onboardResourcesValid);
    T9_CHECK(ctx, report.missingPackages.isEmpty());
    T9_CHECK(ctx, report.dependencyCommandValid);
    T9_CHECK(ctx, report.installReady());
    T9_CHECK_EQ(ctx, report.blockingCount(), 0);
    T9_CHECK(ctx, report.passCount() >= 8);

    T9_CHECK(ctx, hasDiag(report, QStringLiteral("framework"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-user-dir"), DiagStatus::Warning));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-shared"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-deployer"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-runtime"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-lua"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("opencc"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("scheme-source"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("scheme-enabled"), DiagStatus::Warning));
    // 新语义诊断文案：按共享目录实际可用方案合并写入有效 schema_list，不修改共享目录。
    {
        const DiagItem *item = findDiag(report, QStringLiteral("scheme-enabled"));
        T9_CHECK(ctx, item != nullptr);
        if (item) {
            T9_CHECK_CONTAINS(ctx, item->detail,
                              QStringLiteral("安装时将按共享目录实际可用方案合并写入"));
            T9_CHECK_CONTAINS(ctx, item->detail, QStringLiteral("的有效 schema_list"));
            T9_CHECK_CONTAINS(ctx, item->detail, QStringLiteral("不修改 /usr/share/rime-data"));
            T9_CHECK_CONTAINS(ctx, item->detail, QStringLiteral("有效方案清单：xiaobai_simp"));
            T9_CHECK_NOT_CONTAINS(ctx, item->detail, QStringLiteral("schema_list/+"));
        }
    }
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("onboard-installed"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("onboard-resources"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("onboard-user-dir"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("transactions"), DiagStatus::Info));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("dependencies"), DiagStatus::Pass));

    // 用户 Rime 目录中的 custom patch 已有本方案时，scheme-enabled 为通过。
    // 夹具共享 default.yaml 为 "schema_list: []\n"（可解析），此时有效清单即
    // 安装时要启用的方案 xiaobai_simp；诊断按真实行为描述。
    {
        const DiagItem *item = findDiag(report, QStringLiteral("scheme-enabled"));
        T9_CHECK(ctx, item != nullptr);
    }
    writeFile(f.dataHome + "/fcitx5/rime/default.custom.yaml",
              "patch:\n  schema_list/+:\n    - schema: xiaobai_simp\n");
    const DiagnosticsReport enabled = buildDiagnostics(options);
    T9_CHECK(ctx, hasDiag(enabled, QStringLiteral("scheme-enabled"), DiagStatus::Pass));
    T9_CHECK(ctx, hasDiag(enabled, QStringLiteral("rime-user-dir"), DiagStatus::Pass));

    // JSON 与文本序列化
    const QJsonObject json = diagnosticsToJson(report);
    T9_CHECK_EQ(ctx, json.value(QStringLiteral("ready")).toBool(), true);
    T9_CHECK_EQ(ctx, json.value(QStringLiteral("framework")).toObject().value(QStringLiteral("selected")).toString(),
                fcitxFrameworkId(FcitxFramework::Fcitx5));
    T9_CHECK_EQ(ctx, json.value(QStringLiteral("scheme")).toObject().value(QStringLiteral("schema")).toString(),
                QStringLiteral("xiaobai_simp"));
    T9_CHECK_EQ(ctx, json.value(QStringLiteral("scheme")).toObject().value(QStringLiteral("fileCount")).toInt(), 2);
    T9_CHECK_EQ(ctx, json.value(QStringLiteral("counts")).toObject().value(QStringLiteral("blocking")).toInt(), 0);
    T9_CHECK(ctx, json.value(QStringLiteral("resources")).toObject().value(QStringLiteral("schemeValid")).toBool());
    T9_CHECK_EQ(ctx, json.value(QStringLiteral("missingPackages")).toArray().size(), 0);
    T9_CHECK(ctx, json.value(QStringLiteral("items")).toArray().size() >= 10);
    T9_CHECK(ctx, json.value(QStringLiteral("environment")).toObject().contains(QStringLiteral("osPrettyName")));
    T9_CHECK(ctx, json.value(QStringLiteral("installTransactions")).isArray());

    const QString text = formatDiagnosticsText(report);
    T9_CHECK_CONTAINS(ctx, text, QStringLiteral("小白 T9 安装器 · 环境检查"));
    T9_CHECK_CONTAINS(ctx, text, QStringLiteral("—— 汇总 ——"));
    T9_CHECK_CONTAINS(ctx, text, QStringLiteral("结论：环境满足安装条件"));
    T9_CHECK_CONTAINS(ctx, text, QStringLiteral("方案目录：") + f.payload);
    T9_CHECK_NOT_CONTAINS(ctx, text, QStringLiteral("阻塞 1"));
}

void testDiagnosticsBlocking(Context &ctx)
{
    // 1) 没有任何 fcitx 框架：阻塞且不可安装。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-noframework");
        QFile::remove(f.bin + "/fcitx5");
        QFile::remove(f.bin + "/fcitx5-remote");
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
        DiagnosticsOptions options;
        options.environment = f.env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);
        T9_CHECK(ctx, !report.installReady());
        T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Unknown);
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("framework"), DiagStatus::Blocking));
        T9_CHECK(ctx, report.missingPackages.contains(QStringLiteral("fcitx5")));
        T9_CHECK(ctx, report.missingPackages.contains(QStringLiteral("fcitx5-rime")));
        InstallRequest request;
        QString error;
        T9_CHECK(ctx, !buildInstallRequest(report, InstallOptions{}, &request, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("阻塞"));
        T9_CHECK_CONTAINS(ctx, formatDiagnosticsText(report), QStringLiteral("结论：存在"));
    }

    // 2) 指定 fcitx4 但只有 fcitx5：选择无效，阻塞。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-fcitx4-mismatch");
        DiagnosticsOptions options;
        options.environment = f.env;
        options.preferredFramework = FcitxFramework::Fcitx4;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);
        T9_CHECK(ctx, !report.selectionValid);
        T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx4);
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("framework-selection"), DiagStatus::Blocking));
        T9_CHECK(ctx, !report.installReady());
        InstallRequest request;
        QString error;
        T9_CHECK(ctx, !buildInstallRequest(report, InstallOptions{}, &request, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("阻塞"));
    }

    // 3) 用户 Rime 目录不可写：阻塞。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-unwritable");
        QDir().mkpath(f.root + "/readonly");
        writeFile(f.root + "/readonly/marker", "x");
        QFile::setPermissions(f.root + "/readonly",
                              QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        QProcessEnvironment env = f.env;
        env.insert(QStringLiteral("XDG_DATA_HOME"), f.root + "/readonly/data");
        DiagnosticsOptions options;
        options.environment = env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-user-dir"), DiagStatus::Blocking));
        T9_CHECK(ctx, !report.installReady());
        // 还原权限，保证 testRoot 清理成功。
        QFile::setPermissions(f.root + "/readonly",
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    // 4) 方案源无效：阻塞，且 buildInstallRequest 拒绝。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-badscheme");
        QFile::remove(f.payload + "/manifest.json");
        DiagnosticsOptions options;
        options.environment = f.env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);
        T9_CHECK(ctx, !report.schemeValid);
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("scheme-source"), DiagStatus::Blocking));
        T9_CHECK(ctx, !report.installReady());
        InstallRequest request;
        QString error;
        T9_CHECK(ctx, !buildInstallRequest(report, InstallOptions{}, &request, &error));
    }
}

void testDiagnosticsMissingDeps(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-diag-deps");
    const QString triple = hostMultiarchTriple();
    QFile::remove(f.bin + "/onboard");
    QFile::remove(sysrootPath(f, "/usr/lib/" + triple + "/rime-plugins/librime-lua.so"));
    QFile::remove(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"));
    QFile::remove(sysrootPath(f, "/usr/share/rime-data/essay.txt"));
    QFile::remove(sysrootPath(f, "/usr/share/opencc/t2s.json"));

    DiagnosticsOptions options;
    options.environment = f.env;
    options.schemeDir = f.payload;
    options.resourcesDir = f.onboardResources;
    const DiagnosticsReport report = buildDiagnostics(options);

    // 缺少 librime Lua 插件属于阻塞项（方案 emoji/学习记录/编码提示依赖 Lua）。
    T9_CHECK(ctx, !report.installReady());
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-lua"), DiagStatus::Blocking));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("opencc"), DiagStatus::Warning));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("onboard-installed"), DiagStatus::Warning));
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("dependencies"), DiagStatus::Warning));
    const QStringList expected = {QStringLiteral("librime-plugin-lua"), QStringLiteral("rime-data-stroke"),
                                  QStringLiteral("rime-essay"), QStringLiteral("libopencc-data"),
                                  QStringLiteral("onboard")};
    T9_CHECK_EQ(ctx, report.missingPackages, expected);
    T9_CHECK(ctx, report.dependencyCommandValid);
    T9_CHECK_EQ(ctx, report.dependencyCommand.program, f.bin + "/pkexec");
    T9_CHECK(ctx, report.dependencyCommand.arguments.size() >= 5);
    T9_CHECK_EQ(ctx, report.dependencyCommand.arguments.value(0), f.bin + "/apt-get");
    T9_CHECK_EQ(ctx, report.dependencyCommand.arguments.value(1), QStringLiteral("install"));
    T9_CHECK_EQ(ctx, report.dependencyCommand.arguments.value(2), QStringLiteral("-y"));
    T9_CHECK_EQ(ctx, report.dependencyCommand.arguments.value(3), QStringLiteral("--no-install-recommends"));
    T9_CHECK(ctx, report.dependencyCommand.arguments.contains(QStringLiteral("onboard")));
    T9_CHECK_CONTAINS(ctx, report.dependencyCommand.displayString(), QStringLiteral("pkexec"));
    T9_CHECK_CONTAINS(ctx, formatDiagnosticsText(report), QStringLiteral("依赖安装命令："));

    // 无 pkexec 时无法生成命令，但诊断仍可用。
    QFile::remove(f.bin + "/pkexec");
    const DiagnosticsReport noPkexec = buildDiagnostics(options);
    T9_CHECK(ctx, !noPkexec.dependencyCommandValid);
    T9_CHECK(ctx, !noPkexec.dependencyCommandError.isEmpty());
    T9_CHECK_CONTAINS(ctx, formatDiagnosticsText(noPkexec), QStringLiteral("无法生成"));
}

void testFrameworkSelection(Context &ctx)
{
    // 只有 fcitx4 的环境：自动选择 fcitx4，并按已验证框架直接通过。
    InstallerFixture f = makeReadyFixture("installer-core-diag-fcitx4");
    QFile::remove(f.bin + "/fcitx5");
    QFile::remove(f.bin + "/fcitx5-remote");
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
    writeScript(f.bin + "/fcitx", "exit 0\n");
    // fcitx4 兼容设计：无参数查询状态时以 0/1/2 表达（此处默认运行中）。
    const QString fcitx4Log = f.root + "/fcitx4-remote.log";
    writeScript(f.bin + "/fcitx-remote",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(fcitx4Log) + "\necho 1\nexit 0\n").toUtf8());
    writeFile(sysrootPath(f, "/usr/share/fcitx/addon/fcitx-rime.conf"), "[Addon]\nName=Rime\n");

    DiagnosticsOptions options;
    options.environment = f.env;
    options.schemeDir = f.payload;
    options.resourcesDir = f.onboardResources;
    const DiagnosticsReport report = buildDiagnostics(options);
    T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, report.selectionValid);
    T9_CHECK(ctx, hasDiag(report, QStringLiteral("framework"), DiagStatus::Pass));
    const DiagItem *item = findDiag(report, QStringLiteral("framework"));
    T9_CHECK(ctx, item != nullptr && !item->detail.contains(QStringLiteral("未验证")));
    // fcitx4 的 fcitx-remote 不支持 -n：只允许无参状态探测，不得传入 -n。
    const DiagItem *inputMethod = findDiag(report, QStringLiteral("current-input-method"));
    T9_CHECK(ctx, inputMethod != nullptr && inputMethod->status == DiagStatus::Info);
    T9_CHECK_CONTAINS(ctx, inputMethod->detail, QStringLiteral("fcitx4"));
    T9_CHECK_CONTAINS(ctx, inputMethod->detail, QStringLiteral("不支持 -n"));
    T9_CHECK(ctx, QFileInfo::exists(fcitx4Log));
    T9_CHECK(ctx, !QString::fromUtf8(readFile(fcitx4Log)).contains(QStringLiteral("-n")));
    T9_CHECK(ctx, report.installReady());

    InstallRequest request;
    QString error;
    T9_CHECK(ctx, buildInstallRequest(report, InstallOptions{}, &request, &error));
    T9_CHECK(ctx, request.framework == FcitxFramework::Fcitx4);
    T9_CHECK_EQ(ctx, request.deployerPath, f.bin + "/rime_deployer");

    // 显式指定 fcitx5 而环境只有 fcitx4：选择无效。
    DiagnosticsOptions requested = options;
    requested.preferredFramework = FcitxFramework::Fcitx5;
    const DiagnosticsReport mismatch = buildDiagnostics(requested);
    T9_CHECK(ctx, !mismatch.selectionValid);
    T9_CHECK(ctx, hasDiag(mismatch, QStringLiteral("framework-selection"), DiagStatus::Blocking));
    T9_CHECK(ctx, !mismatch.installReady());
}

void testUosDiagnostics(Context &ctx)
{
    // UOS + fcitx4：验证包名映射、Lua/stroke/opencc 提示以及 fcitx4 不查询 -n。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-uos");
        writeFile(sysrootPath(f, "/etc/os-release"),
                  "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
        QFile::remove(f.bin + "/fcitx5");
        QFile::remove(f.bin + "/fcitx5-remote");
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
        writeScript(f.bin + "/fcitx", "exit 0\n");
        const QString fcitx4Log = f.root + "/fcitx4-remote.log";
        writeScript(f.bin + "/fcitx-remote",
                    ("printf '%s\\n' \"$*\" >> " + shellQuote(fcitx4Log) + "\necho 1\nexit 0\n").toUtf8());
        writeFile(sysrootPath(f, "/usr/share/fcitx/addon/fcitx-rime.conf"), "[Addon]\nName=Rime\n");

        QFile::remove(sysrootPath(f, "/usr/share/rime-data/default.yaml"));
        QFile::remove(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"));
        QFile::remove(sysrootPath(f, "/usr/share/rime-data/essay.txt"));
        QFile::remove(sysrootPath(f, "/usr/lib/" + hostMultiarchTriple()
                                   + "/rime-plugins/librime-lua.so"));
        QFile::remove(sysrootPath(f, "/usr/share/opencc/t2s.json"));
        QFile::remove(f.bin + "/onboard");

        DiagnosticsOptions options;
        options.environment = f.env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);

        T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx4);
        T9_CHECK(ctx, !report.installReady());
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-lua"), DiagStatus::Blocking));
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-shared"), DiagStatus::Blocking));
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("opencc"), DiagStatus::Warning));
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("dependencies"), DiagStatus::Warning));

        const DiagItem *lua = findDiag(report, QStringLiteral("rime-lua"));
        T9_CHECK(ctx, lua != nullptr);
        T9_CHECK_CONTAINS(ctx, lua->suggestion, QStringLiteral("UOS"));
        T9_CHECK_CONTAINS(ctx, lua->suggestion, QStringLiteral("手动安装"));
        T9_CHECK_CONTAINS(ctx, lua->suggestion, QStringLiteral("随包 Rime Lua 运行库"));
        T9_CHECK_NOT_CONTAINS(ctx, lua->suggestion, QStringLiteral("librime-plugin-lua"));
        const DiagItem *shared = findDiag(report, QStringLiteral("rime-shared"));
        T9_CHECK(ctx, shared != nullptr);
        T9_CHECK_CONTAINS(ctx, shared->suggestion, QStringLiteral("librime-data"));
        T9_CHECK_NOT_CONTAINS(ctx, shared->suggestion, QStringLiteral("rime-prelude"));
        const DiagItem *opencc = findDiag(report, QStringLiteral("opencc"));
        T9_CHECK(ctx, opencc != nullptr);
        T9_CHECK_CONTAINS(ctx, opencc->suggestion, QStringLiteral("libopencc2-data"));
        T9_CHECK_NOT_CONTAINS(ctx, opencc->suggestion, QStringLiteral("libopencc-data"));

        const QStringList expected = {QStringLiteral("librime-data"), QStringLiteral("librime-data-stroke"),
                                      QStringLiteral("libopencc2-data"), QStringLiteral("onboard")};
        T9_CHECK_EQ(ctx, report.missingPackages, expected);
        for (const QString &invalid : {QStringLiteral("fcitx5"), QStringLiteral("fcitx5-rime"),
                                       QStringLiteral("librime-plugin-lua"),
                                       QStringLiteral("rime-data-stroke"), QStringLiteral("rime-prelude"),
                                       QStringLiteral("rime-essay"), QStringLiteral("libopencc-data"),
                                       QStringLiteral("pkexec")}) {
            T9_CHECK(ctx, !report.missingPackages.contains(invalid));
        }
        // UOS 不走 pkexec：apt download 到临时目录后交给系统软件包安装器。
        T9_CHECK(ctx, report.dependencyUsesSystemInstaller);
        T9_CHECK(ctx, report.dependencyCommandValid);
        T9_CHECK(ctx, !report.dependencyCommand.isValid());
        T9_CHECK_EQ(ctx, report.dependencySystemInstallerPath, f.bin + "/deepin-deb-installer");
        const DiagItem *depsItem = findDiag(report, QStringLiteral("dependencies"));
        T9_CHECK(ctx, depsItem != nullptr);
        T9_CHECK_CONTAINS(ctx, depsItem->detail, QStringLiteral("apt download"));
        T9_CHECK_CONTAINS(ctx, depsItem->suggestion, QStringLiteral("无需开发者模式"));

        const DiagItem *inputMethod = findDiag(report, QStringLiteral("current-input-method"));
        T9_CHECK(ctx, inputMethod != nullptr && inputMethod->status == DiagStatus::Info);
        T9_CHECK_CONTAINS(ctx, inputMethod->detail, QStringLiteral("fcitx4"));
        T9_CHECK_CONTAINS(ctx, inputMethod->detail, QStringLiteral("不支持 -n"));
        T9_CHECK(ctx, QFileInfo::exists(fcitx4Log));
        T9_CHECK(ctx, !QString::fromUtf8(readFile(fcitx4Log)).contains(QStringLiteral("-n")));

        // 显式要求 UOS 不提供的 fcitx5-rime 时，不给出虚构包名。
        DiagnosticsOptions requested = options;
        requested.preferredFramework = FcitxFramework::Fcitx5;
        const DiagnosticsReport mismatch = buildDiagnostics(requested);
        T9_CHECK(ctx, !mismatch.selectionValid);
        const DiagItem *selection = findDiag(mismatch, QStringLiteral("framework-selection"));
        T9_CHECK(ctx, selection != nullptr && selection->status == DiagStatus::Blocking);
        T9_CHECK_CONTAINS(ctx, selection->suggestion, QStringLiteral("UOS"));
        T9_CHECK_CONTAINS(ctx, selection->suggestion, QStringLiteral("fcitx4"));
        T9_CHECK_NOT_CONTAINS(ctx, selection->suggestion, QStringLiteral("fcitx5"));
    }

    // UOS 上仅缺 Lua 插件：无可安装包，但依赖项不得误报为通过。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-uos-lua");
        writeFile(sysrootPath(f, "/etc/os-release"),
                  "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
        // 保留 fcitx5 并移除其 Rime 插件，同时安装 fcitx4：UOS 必须选择 fcitx4，
        // 且不得因 fcitx5 缺插件而建议 fcitx5-rime。
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
        writeScript(f.bin + "/fcitx", "exit 0\n");
        writeScript(f.bin + "/fcitx-remote", "echo 1\nexit 0\n");
        writeFile(sysrootPath(f, "/usr/share/fcitx/addon/fcitx-rime.conf"), "[Addon]\nName=Rime\n");
        QFile::remove(sysrootPath(f, "/usr/lib/" + hostMultiarchTriple()
                                   + "/rime-plugins/librime-lua.so"));

        DiagnosticsOptions options;
        options.environment = f.env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);
        T9_CHECK(ctx, report.environment.fcitx5.installed);
        T9_CHECK(ctx, report.environment.fcitx5.rimeAddonAvailable == false);
        T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx4);
        T9_CHECK(ctx, report.missingPackages.isEmpty());
        T9_CHECK(ctx, report.dependencyCommandValid);
        T9_CHECK(ctx, !report.dependencyCommand.isValid());
        T9_CHECK(ctx, !report.installReady());
        T9_CHECK(ctx, hasDiag(report, QStringLiteral("rime-lua"), DiagStatus::Blocking));
        const DiagItem *deps = findDiag(report, QStringLiteral("dependencies"));
        T9_CHECK(ctx, deps != nullptr && deps->status == DiagStatus::Warning);
        T9_CHECK_CONTAINS(ctx, deps->detail, QStringLiteral("随包 Rime Lua 运行库"));
        T9_CHECK_CONTAINS(ctx, deps->suggestion, QStringLiteral("Lua"));
        T9_CHECK_NOT_CONTAINS(ctx, deps->suggestion, QStringLiteral("librime-plugin-lua"));
    }

    // UOS 上仅有 fcitx5：不得选择 fcitx5，也不得产生 fcitx5/fcitx5-rime 安装建议。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-uos-only-fcitx5");
        writeFile(sysrootPath(f, "/etc/os-release"),
                  "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");

        DiagnosticsOptions options;
        options.environment = f.env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);

        T9_CHECK(ctx, report.environment.fcitx5.installed);
        T9_CHECK(ctx, report.environment.activeFramework == FcitxFramework::Unknown);
        T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Unknown);
        T9_CHECK(ctx, !report.installReady());
        const DiagItem *framework = findDiag(report, QStringLiteral("framework"));
        T9_CHECK(ctx, framework != nullptr && framework->status == DiagStatus::Blocking);
        T9_CHECK_CONTAINS(ctx, framework->detail, QStringLiteral("未检测到 fcitx4 输入法框架"));
        T9_CHECK_NOT_CONTAINS(ctx, framework->detail, QStringLiteral("fcitx5"));
        T9_CHECK_CONTAINS(ctx, framework->suggestion, QStringLiteral("安装 fcitx 与 fcitx-rime"));
        T9_CHECK_NOT_CONTAINS(ctx, framework->suggestion, QStringLiteral("fcitx5"));
        T9_CHECK_EQ(ctx, report.missingPackages.join(QStringLiteral(",")),
                    QStringLiteral("fcitx,fcitx-rime"));
        T9_CHECK(ctx, !report.missingPackages.contains(QStringLiteral("fcitx5")));
        T9_CHECK(ctx, !report.missingPackages.contains(QStringLiteral("fcitx5-rime")));
    }

    // UOS 20 真实缺失清单：共享 default.yaml 列出 8 个方案但 bopomofo/bopomofo_tw/
    // cangjie5/terra_pinyin 文件缺失（luna_pinyin/stroke 存在）。依赖建议必须映射到
    // UOS 官方源 librime-data-* 方案包，且不得误报已存在的 luna_pinyin/stroke。
    {
        InstallerFixture f = makeReadyFixture("installer-core-diag-uos-schema");
        writeFile(sysrootPath(f, "/etc/os-release"),
                  "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
        QFile::remove(f.bin + "/fcitx5");
        QFile::remove(f.bin + "/fcitx5-remote");
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
        QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
        writeScript(f.bin + "/fcitx", "exit 0\n");
        writeScript(f.bin + "/fcitx-remote", "echo 1\nexit 0\n");
        writeFile(sysrootPath(f, "/usr/share/fcitx/addon/fcitx-rime.conf"), "[Addon]\nName=Rime\n");

        // 还原真实 UOS 20 共享目录：default.yaml 列 8 个方案，仅 luna_pinyin/stroke
        // 文件存在。
        writeFile(sysrootPath(f, "/usr/share/rime-data/default.yaml"),
                  "schema_list:\n"
                  "  - schema: bopomofo\n"
                  "  - schema: bopomofo_tw\n"
                  "  - schema: cangjie5\n"
                  "  - schema: luna_pinyin\n"
                  "  - schema: luna_pinyin_simp\n"
                  "  - schema: luna_pinyin_fluency\n"
                  "  - schema: stroke\n"
                  "  - schema: terra_pinyin\n");
        // luna_pinyin 与 stroke 存在（luna_pinyin_simp/fluency 是 luna_pinyin 同包
        // 别名，真实 UOS 20 共享目录同样缺这两个文件；此处补齐以聚焦 4 个真正缺失）。
        writeFile(sysrootPath(f, "/usr/share/rime-data/luna_pinyin.schema.yaml"),
                  "schema:\n  schema_id: luna_pinyin\n");
        writeFile(sysrootPath(f, "/usr/share/rime-data/luna_pinyin_simp.schema.yaml"),
                  "schema:\n  schema_id: luna_pinyin_simp\n");
        writeFile(sysrootPath(f, "/usr/share/rime-data/luna_pinyin_fluency.schema.yaml"),
                  "schema:\n  schema_id: luna_pinyin_fluency\n");
        writeFile(sysrootPath(f, "/usr/share/rime-data/stroke.schema.yaml"),
                  "schema:\n  schema_id: stroke\n");

        DiagnosticsOptions options;
        options.environment = f.env;
        options.schemeDir = f.payload;
        options.resourcesDir = f.onboardResources;
        const DiagnosticsReport report = buildDiagnostics(options);

        T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx4);
        T9_CHECK(ctx, report.installReady());
        const DiagItem *deps = findDiag(report, QStringLiteral("dependencies"));
        T9_CHECK(ctx, deps != nullptr && deps->status == DiagStatus::Warning);
        T9_CHECK_EQ(ctx, report.missingPackages.join(QStringLiteral(",")),
                    QStringLiteral("librime-data-bopomofo,librime-data-cangjie5,librime-data-terra-pinyin"));
        T9_CHECK(ctx, !report.missingPackages.contains(QStringLiteral("librime-data-luna-pinyin")));
        T9_CHECK(ctx, !report.missingPackages.contains(QStringLiteral("librime-data-stroke")));
        T9_CHECK(ctx, report.dependencyUsesSystemInstaller);
        T9_CHECK(ctx, report.dependencyCommandValid);
        T9_CHECK(ctx, !report.dependencyCommand.isValid());
        T9_CHECK_EQ(ctx, report.dependencySystemInstallerPath, f.bin + "/deepin-deb-installer");
        T9_CHECK(ctx, !report.missingPackages.join(QLatin1Char(' ')).contains(QStringLiteral("fcitx5")));
    }
}

void testInstallRequest(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-request");
    writeFile(f.root + "/fcitx-running", "1\n");
    DiagnosticsOptions options;
    options.environment = f.env;
    options.schemeDir = f.payload;
    options.resourcesDir = f.onboardResources;
    const DiagnosticsReport report = buildDiagnostics(options);
    T9_CHECK(ctx, report.installReady());

    InstallRequest request;
    QString error;
    T9_CHECK(ctx, buildInstallRequest(report, InstallOptions{}, &request, &error));
    T9_CHECK_EQ(ctx, request.sourceRimeDir, f.payload);
    T9_CHECK(ctx, request.framework == FcitxFramework::Fcitx5);
    T9_CHECK_EQ(ctx, request.onboardResourceDir, f.onboardResources);
    T9_CHECK_EQ(ctx, request.deployerPath, f.bin + "/rime_deployer");
    T9_CHECK(ctx, request.enableSchema && request.configureFcitx && request.deployRime);
    T9_CHECK(ctx, request.reloadFcitx && request.installOnboard && request.force);
    {
        const InstallService service(XdgPaths(f.env));
        QStringList plan;
        QString preflightError;
        T9_CHECK(ctx, service.preflight(request, &plan, &preflightError));
        T9_CHECK(ctx, !plan.isEmpty());
        T9_CHECK_CONTAINS(ctx, plan.join(QLatin1Char('\n')), QStringLiteral("fcitx5"));
    }
    const QJsonObject requestJson = installRequestToJson(request);
    T9_CHECK_EQ(ctx, requestJson.value(QStringLiteral("sourceRimeDir")).toString(), f.payload);
    T9_CHECK_EQ(ctx, requestJson.value(QStringLiteral("framework")).toString(),
                fcitxFrameworkId(FcitxFramework::Fcitx5));
    T9_CHECK(ctx, !requestJson.contains(QStringLiteral("plan")));

    // 关闭部分步骤与 Onboard
    InstallOptions custom;
    custom.enableSchema = false;
    custom.configureFcitx = false;
    custom.deployRime = false;
    custom.reloadFcitx = false;
    custom.installOnboard = false;
    custom.force = false;
    T9_CHECK(ctx, buildInstallRequest(report, custom, &request, &error));
    T9_CHECK(ctx, !request.enableSchema && !request.configureFcitx && !request.deployRime);
    T9_CHECK(ctx, !request.reloadFcitx && !request.installOnboard && !request.force);
    T9_CHECK(ctx, request.onboardResourceDir.isEmpty());

    // Onboard 资源无效时：要求安装 Onboard 应拒绝，不要求则允许。
    DiagnosticsReport noOnboard = report;
    noOnboard.onboardResourcesValid = false;
    noOnboard.resources.resourcesDir.clear();
    InstallOptions withOnboard;
    withOnboard.installOnboard = true;
    T9_CHECK(ctx, !buildInstallRequest(noOnboard, withOnboard, &request, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("Onboard"));
    InstallOptions withoutOnboard;
    withoutOnboard.installOnboard = false;
    T9_CHECK(ctx, buildInstallRequest(noOnboard, withoutOnboard, &request, &error));

    // 环境存在阻塞项时拒绝。
    DiagnosticsReport blocked = report;
    blocked.items.append(DiagItem{QStringLiteral("x"), QStringLiteral("c"), QStringLiteral("t"),
                                  DiagStatus::Blocking, QStringLiteral("d"), QString()});
    T9_CHECK(ctx, !buildInstallRequest(blocked, InstallOptions{}, &request, &error));
    T9_CHECK_CONTAINS(ctx, error, QStringLiteral("阻塞"));
}

void testHeadlessCheck(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-headless-check");
    writeFile(f.root + "/fcitx-running", "1\n");
    CliOptions cli;
    cli.mode = RunMode::Check;
    cli.json = true;
    cli.schemeDir = f.payload;
    cli.resourcesDir = f.onboardResources;
    HeadlessContext context;
    context.environment = f.env;

    const HeadlessResult jsonResult = runHeadlessCheck(cli, context);
    T9_CHECK_EQ(ctx, jsonResult.exitCode, 0);
    T9_CHECK(ctx, jsonResult.standardError.isEmpty());
    const QJsonObject root = parseJsonObject(jsonResult.standardOutput);
    T9_CHECK_EQ(ctx, root.value(QStringLiteral("ready")).toBool(), true);
    T9_CHECK_EQ(ctx, root.value(QStringLiteral("framework")).toObject().value(QStringLiteral("selected")).toString(),
                fcitxFrameworkId(FcitxFramework::Fcitx5));
    T9_CHECK_EQ(ctx, root.value(QStringLiteral("resources")).toObject().value(QStringLiteral("schemeDir")).toString(),
                f.payload);
    T9_CHECK_EQ(ctx, root.value(QStringLiteral("scheme")).toObject().value(QStringLiteral("schema")).toString(),
                QStringLiteral("xiaobai_simp"));
    T9_CHECK_EQ(ctx, jsonStringList(root.value(QStringLiteral("missingPackages"))).size(), 0);
    T9_CHECK(ctx, root.value(QStringLiteral("dependencyCommand")).toObject().value(QStringLiteral("valid")).toBool());

    cli.json = false;
    const HeadlessResult textResult = runHeadlessCheck(cli, context);
    T9_CHECK_EQ(ctx, textResult.exitCode, 0);
    T9_CHECK_CONTAINS(ctx, textResult.standardOutput, QStringLiteral("小白 T9 安装器 · 环境检查"));
    T9_CHECK_CONTAINS(ctx, textResult.standardOutput, QStringLiteral("结论：环境满足安装条件"));

    // 指定不匹配的框架时文本/JSON 反映阻塞。
    cli.json = true;
    cli.framework = QStringLiteral("fcitx4");
    const HeadlessResult mismatch = runHeadlessCheck(cli, context);
    T9_CHECK_EQ(ctx, mismatch.exitCode, 0);
    const QJsonObject mismatchRoot = parseJsonObject(mismatch.standardOutput);
    T9_CHECK_EQ(ctx, mismatchRoot.value(QStringLiteral("ready")).toBool(), false);
    T9_CHECK_EQ(ctx, mismatchRoot.value(QStringLiteral("framework")).toObject().value(QStringLiteral("selectionValid")).toBool(),
                false);
}

void testHeadlessInstallFlow(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-install");
    applyProcessEnvironment(f.env);
    writeFile(f.root + "/fcitx-running", "1\n");

    CliOptions cli;
    cli.mode = RunMode::Install;
    cli.json = true;
    cli.schemeDir = f.payload;
    cli.resourcesDir = f.onboardResources;
    HeadlessContext context;
    context.environment = f.env;

    // 未显式 --yes：拒绝并返回 1，不写任何文件。
    const HeadlessResult refused = runHeadlessInstall(cli, context);
    T9_CHECK_EQ(ctx, refused.exitCode, 1);
    T9_CHECK_CONTAINS(ctx, refused.standardError, QStringLiteral("--yes"));
    T9_CHECK(ctx, !QFileInfo::exists(f.dataHome + "/fcitx5/rime"));

    // --yes：执行安装。
    cli.yes = true;
    const HeadlessResult installed = runHeadlessInstall(cli, context);
    T9_CHECK_EQ(ctx, installed.exitCode, 0);
    T9_CHECK_CONTAINS(ctx, installed.standardOutput, QStringLiteral("\"ok\": true"));
    const QJsonObject installedRoot = parseJsonObject(installed.standardOutput);
    T9_CHECK_EQ(ctx, installedRoot.value(QStringLiteral("ok")).toBool(), true);
    const QJsonObject result = installedRoot.value(QStringLiteral("result")).toObject();
    T9_CHECK_EQ(ctx, result.value(QStringLiteral("framework")).toString(),
                fcitxFrameworkId(FcitxFramework::Fcitx5));
    T9_CHECK_EQ(ctx, result.value(QStringLiteral("rimeUserDir")).toString(), f.dataHome + "/fcitx5/rime");
    T9_CHECK_EQ(ctx, result.value(QStringLiteral("profilePath")).toString(), f.configHome + "/fcitx5/profile");
    T9_CHECK_EQ(ctx, result.value(QStringLiteral("deployed")).toBool(), true);
    T9_CHECK_EQ(ctx, result.value(QStringLiteral("reloaded")).toBool(), true);
    T9_CHECK_EQ(ctx, result.value(QStringLiteral("sharedDataDir")).toString(), sysrootPath(f, "/usr/share/rime-data"));
    T9_CHECK(ctx, !result.value(QStringLiteral("transactionId")).toString().isEmpty());

    // 用户目录写入结果
    const QString userDir = f.dataHome + "/fcitx5/rime";
    T9_CHECK(ctx, QFileInfo::exists(userDir + "/xiaobai_simp.schema.yaml"));
    T9_CHECK(ctx, QFileInfo::exists(userDir + "/xiaobai_simp.dict.yaml"));
    T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(userDir + "/default.custom.yaml")), QStringLiteral("xiaobai_simp"));
    T9_CHECK(ctx, QFileInfo::exists(f.dataHome + "/onboard/layouts/xiaobai-t9.onboard"));
    T9_CHECK(ctx, QFileInfo::exists(f.dataHome + "/onboard/layouts/xiaobai-t9.svg"));
    const QString profile = QString::fromUtf8(readFile(f.configHome + "/fcitx5/profile"));
    T9_CHECK_CONTAINS(ctx, profile, QStringLiteral("rime"));
    const QString deployLog = QString::fromUtf8(readFile(f.root + "/deploy.log"));
    T9_CHECK_CONTAINS(ctx, deployLog, QStringLiteral("--build"));
    T9_CHECK_CONTAINS(ctx, deployLog, userDir);
    T9_CHECK_CONTAINS(ctx, deployLog, sysrootPath(f, "/usr/share/rime-data"));
    const QString installReloadLog = QString::fromUtf8(readFile(f.root + "/reload.log"));
    T9_CHECK_CONTAINS(ctx, installReloadLog, QStringLiteral("-e"));
    T9_CHECK_CONTAINS(ctx, installReloadLog, QStringLiteral("-d"));

    // 共享数据 default.yaml 未被修改
    T9_CHECK_EQ(ctx, readFile(sysrootPath(f, "/usr/share/rime-data/default.yaml")),
                QByteArray("schema_list: []\n"));

    // 卸载/回滚
    CliOptions uninstall;
    uninstall.mode = RunMode::Uninstall;
    uninstall.yes = true;
    uninstall.json = true;
    const HeadlessResult removed = runHeadlessUninstall(uninstall, context);
    T9_CHECK_EQ(ctx, removed.exitCode, 0);
    const QJsonObject removedRoot = parseJsonObject(removed.standardOutput);
    T9_CHECK_EQ(ctx, removedRoot.value(QStringLiteral("ok")).toBool(), true);
    T9_CHECK_EQ(ctx, removedRoot.value(QStringLiteral("result")).toObject()
                        .value(QStringLiteral("transactionsRestored")).toInt(), 1);
    T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.schema.yaml"));
    T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.dict.yaml"));
    T9_CHECK(ctx, !QFileInfo::exists(f.dataHome + "/onboard/layouts/xiaobai-t9.onboard"));
    T9_CHECK_EQ(ctx, readFile(sysrootPath(f, "/usr/share/rime-data/default.yaml")),
                QByteArray("schema_list: []\n"));

    // 卸载未显式 --yes 被拒绝
    uninstall.yes = false;
    const HeadlessResult uninstallRefused = runHeadlessUninstall(uninstall, context);
    T9_CHECK_EQ(ctx, uninstallRefused.exitCode, 1);
    T9_CHECK_CONTAINS(ctx, uninstallRefused.standardError, QStringLiteral("--yes"));

    // 安装环境不满足时拒绝安装（退出码 2）
    QFile::remove(f.bin + "/fcitx5");
    QFile::remove(f.bin + "/fcitx5-remote");
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
    cli.yes = true;
    const HeadlessResult blocked = runHeadlessInstall(cli, context);
    T9_CHECK_EQ(ctx, blocked.exitCode, 2);
    T9_CHECK_CONTAINS(ctx, blocked.standardError, QStringLiteral("拒绝安装"));
}

void testHeadlessDeps(Context &ctx)
{
    InstallerFixture f = makeReadyFixture("installer-core-deps");
    applyProcessEnvironment(f.env);
    QFile::remove(f.bin + "/onboard");
    QFile::remove(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"));
    writeScript(f.bin + "/pkexec",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/pkexec.log") + "\n"
                 "echo 'deps installed'\n"
                 "exit 0\n").toUtf8());

    CliOptions cli;
    cli.mode = RunMode::DepsPlan;
    cli.json = true;
    cli.schemeDir = f.payload;
    cli.resourcesDir = f.onboardResources;
    HeadlessContext context;
    context.environment = f.env;

    const HeadlessResult plan = runHeadlessDepsPlan(cli, context);
    T9_CHECK_EQ(ctx, plan.exitCode, 0);
    const QJsonObject planRoot = parseJsonObject(plan.standardOutput);
    T9_CHECK_EQ(ctx, planRoot.value(QStringLiteral("ready")).toBool(), true);
    T9_CHECK_EQ(ctx, planRoot.value(QStringLiteral("commandValid")).toBool(), true);
    const QStringList missing = jsonStringList(planRoot.value(QStringLiteral("missingPackages")));
    T9_CHECK(ctx, missing.contains(QStringLiteral("onboard")));
    T9_CHECK(ctx, missing.contains(QStringLiteral("rime-data-stroke")));
    const QJsonObject command = planRoot.value(QStringLiteral("command")).toObject();
    T9_CHECK_EQ(ctx, command.value(QStringLiteral("program")).toString(), f.bin + "/pkexec");
    T9_CHECK_CONTAINS(ctx, command.value(QStringLiteral("display")).toString(), QStringLiteral("pkexec"));

    // 文本计划
    cli.json = false;
    const HeadlessResult textPlan = runHeadlessDepsPlan(cli, context);
    T9_CHECK_EQ(ctx, textPlan.exitCode, 0);
    T9_CHECK_CONTAINS(ctx, textPlan.standardOutput, QStringLiteral("== 小白 T9 依赖计划 =="));
    T9_CHECK_CONTAINS(ctx, textPlan.standardOutput, QStringLiteral("onboard"));
    T9_CHECK_CONTAINS(ctx, textPlan.standardOutput, QStringLiteral("建议命令："));

    // 未 --yes 的 --install-deps 被拒绝
    CliOptions installDeps;
    installDeps.mode = RunMode::InstallDeps;
    installDeps.json = true;
    installDeps.schemeDir = f.payload;
    installDeps.resourcesDir = f.onboardResources;
    const HeadlessResult refused = runHeadlessInstallDeps(installDeps, context);
    T9_CHECK_EQ(ctx, refused.exitCode, 1);
    T9_CHECK_CONTAINS(ctx, refused.standardError, QStringLiteral("--yes"));

    // --install-deps --yes 通过 pkexec 调用假包管理器
    installDeps.yes = true;
    const HeadlessResult installed = runHeadlessInstallDeps(installDeps, context);
    T9_CHECK_EQ(ctx, installed.exitCode, 0);
    const QJsonObject installedRoot = parseJsonObject(installed.standardOutput);
    T9_CHECK_EQ(ctx, installedRoot.value(QStringLiteral("ok")).toBool(), true);
    T9_CHECK_CONTAINS(ctx, installedRoot.value(QStringLiteral("stdout")).toString(), QStringLiteral("deps installed"));
    const QString log = QString::fromUtf8(readFile(f.root + "/pkexec.log"));
    T9_CHECK_CONTAINS(ctx, log, f.bin + "/apt-get install -y --no-install-recommends");
    T9_CHECK_CONTAINS(ctx, log, QStringLiteral("onboard"));
    T9_CHECK_CONTAINS(ctx, log, QStringLiteral("rime-data-stroke"));

    // 缺失依赖为空时直接成功
    QFile::remove(f.root + "/pkexec.log");
    writeScript(f.bin + "/onboard", "exit 0\n");
    writeFile(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"), "name: stroke\n");
    const HeadlessResult nothing = runHeadlessInstallDeps(installDeps, context);
    T9_CHECK_EQ(ctx, nothing.exitCode, 0);
    T9_CHECK_EQ(ctx, parseJsonObject(nothing.standardOutput).value(QStringLiteral("ok")).toBool(), true);
    T9_CHECK(ctx, !QFileInfo::exists(f.root + "/pkexec.log"));

    // 无 pkexec 时 --deps-plan 返回 2（计划不可执行）
    QFile::remove(f.bin + "/pkexec");
    QFile::remove(f.bin + "/onboard");
    const HeadlessResult blockedPlan = runHeadlessDepsPlan(cli, context);
    T9_CHECK_EQ(ctx, blockedPlan.exitCode, 2);
    T9_CHECK_CONTAINS(ctx, blockedPlan.standardOutput, QStringLiteral("无法生成安装命令"));
}

void testHeadlessDepsLocalUos(Context &ctx)
{
    // UOS 不使用 pkexec/sudo：apt download 下载全部依赖到临时目录，再调用系统软件包安装器。
    InstallerFixture f = makeReadyFixture("installer-core-deps-uos");
    writeFile(sysrootPath(f, "/etc/os-release"),
              "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
    QFile::remove(f.bin + "/fcitx5");
    QFile::remove(f.bin + "/fcitx5-remote");
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
    writeScript(f.bin + "/fcitx", "exit 0\n");
    writeScript(f.bin + "/fcitx-remote", "echo 1\nexit 0\n");
    writeFile(sysrootPath(f, "/usr/share/fcitx/addon/fcitx-rime.conf"), "[Addon]\nName=Rime\n");
    QFile::remove(f.bin + "/onboard");
    QFile::remove(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"));

    f.env.insert(QStringLiteral("TMPDIR"), f.root + QStringLiteral("/tmp"));
    const QString resolveLog = f.root + QStringLiteral("/apt-get.log");
    const QString aptLog = f.root + QStringLiteral("/apt.log");
    const QString installerLog = f.root + QStringLiteral("/deepin-deb-installer.log");
    const QString installerVerifyLog = f.root + QStringLiteral("/deepin-deb-installer-check.log");
    const QString pkexecMarker = f.root + QStringLiteral("/pkexec-called");
    writeScript(f.bin + "/apt-get",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(resolveLog) + "\n"
                 "if [ \"$1\" = install ]; then\n"
                 "  echo \"'https://example.invalid/onboard_1.0_amd64.deb' onboard_1.0_amd64.deb 10 MD5Sum:00\"\n"
                 "  echo \"'https://example.invalid/librime-data-stroke_1.0_all.deb' librime-data-stroke_1.0_all.deb 10 MD5Sum:00\"\n"
                 "fi\n"
                 "exit 0\n").toUtf8());
    writeScript(f.bin + "/apt",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(aptLog) + "\n"
                 ": > onboard_1.0_amd64.deb; : > librime-data-stroke_1.0_all.deb\n"
                 "exit 0\n").toUtf8());
    writeScript(f.bin + "/deepin-deb-installer",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(installerLog) + "\n"
                 "for f in \"$@\"; do\n"
                 "  if [ -f \"$f\" ]; then echo ok >> " + shellQuote(installerVerifyLog) + "; "
                 "else echo missing >> " + shellQuote(installerVerifyLog) + "; fi\n"
                 "done\n"
                 "exit 0\n").toUtf8());
    writeScript(f.bin + "/pkexec", (": > " + shellQuote(pkexecMarker) + "\nexit 0\n").toUtf8());

    CliOptions planCli;
    planCli.mode = RunMode::DepsPlan;
    planCli.json = true;
    planCli.schemeDir = f.payload;
    planCli.resourcesDir = f.onboardResources;
    HeadlessContext context;
    context.environment = f.env;

    const HeadlessResult plan = runHeadlessDepsPlan(planCli, context);
    T9_CHECK_EQ(ctx, plan.exitCode, 0);
    const QJsonObject planRoot = parseJsonObject(plan.standardOutput);
    T9_CHECK_EQ(ctx, planRoot.value(QStringLiteral("mode")).toString(),
                QStringLiteral("apt-download-system-installer"));
    T9_CHECK_EQ(ctx, planRoot.value(QStringLiteral("commandValid")).toBool(), true);
    T9_CHECK_EQ(ctx, planRoot.value(QStringLiteral("systemInstaller")).toString(),
                f.bin + QStringLiteral("/deepin-deb-installer"));
    const QStringList missing = jsonStringList(planRoot.value(QStringLiteral("missingPackages")));
    T9_CHECK(ctx, missing.contains(QStringLiteral("onboard")));
    T9_CHECK(ctx, missing.contains(QStringLiteral("librime-data-stroke")));
    T9_CHECK(ctx, !planRoot.contains(QStringLiteral("command")));

    planCli.json = false;
    const HeadlessResult textPlan = runHeadlessDepsPlan(planCli, context);
    T9_CHECK_EQ(ctx, textPlan.exitCode, 0);
    T9_CHECK_CONTAINS(ctx, textPlan.standardOutput, QStringLiteral("apt download"));
    T9_CHECK_CONTAINS(ctx, textPlan.standardOutput, QStringLiteral("无需开发者模式"));
    T9_CHECK_NOT_CONTAINS(ctx, textPlan.standardOutput, QStringLiteral("pkexec"));

    CliOptions installDeps;
    installDeps.mode = RunMode::InstallDeps;
    installDeps.json = true;
    installDeps.schemeDir = f.payload;
    installDeps.resourcesDir = f.onboardResources;
    const HeadlessResult refused = runHeadlessInstallDeps(installDeps, context);
    T9_CHECK_EQ(ctx, refused.exitCode, 1);
    T9_CHECK_CONTAINS(ctx, refused.standardError, QStringLiteral("--yes"));

    installDeps.yes = true;
    const HeadlessResult installed = runHeadlessInstallDeps(installDeps, context);
    T9_CHECK_EQ(ctx, installed.exitCode, 0);
    const QJsonObject installedRoot = parseJsonObject(installed.standardOutput);
    T9_CHECK_EQ(ctx, installedRoot.value(QStringLiteral("ok")).toBool(), true);
    T9_CHECK_EQ(ctx, installedRoot.value(QStringLiteral("mode")).toString(),
                QStringLiteral("apt-download-system-installer"));
    const QString downloadDir = installedRoot.value(QStringLiteral("downloadDirectory")).toString();
    T9_CHECK(ctx, downloadDir.startsWith(f.root + QStringLiteral("/tmp/t9linux-deps-")));
    T9_CHECK_CONTAINS(ctx, installedRoot.value(QStringLiteral("resolveCommand")).toString(),
                      QStringLiteral("--print-uris"));
    T9_CHECK_CONTAINS(ctx, installedRoot.value(QStringLiteral("downloadCommand")).toString(),
                      QStringLiteral("apt download"));
    T9_CHECK_CONTAINS(ctx, installedRoot.value(QStringLiteral("installerCommand")).toString(),
                      QStringLiteral("deepin-deb-installer"));
    T9_CHECK_EQ(ctx, jsonStringList(installedRoot.value(QStringLiteral("debFiles"))).size(), 2);

    const QString resolveArgs = QString::fromUtf8(readFile(resolveLog));
    T9_CHECK_CONTAINS(ctx, resolveArgs, QStringLiteral("--print-uris"));
    T9_CHECK_CONTAINS(ctx, resolveArgs, QStringLiteral("--reinstall"));
    const QString aptArgs = QString::fromUtf8(readFile(aptLog));
    T9_CHECK_CONTAINS(ctx, aptArgs, QStringLiteral("download onboard:amd64 librime-data-stroke"));
    T9_CHECK(ctx, waitForFileContains(installerLog, QStringLiteral("onboard_1.0_amd64.deb")));
    T9_CHECK(ctx, waitForFileContains(installerVerifyLog, QStringLiteral("ok")));
    T9_CHECK_NOT_CONTAINS(ctx, QString::fromUtf8(readFile(installerVerifyLog)), QStringLiteral("missing"));
    T9_CHECK(ctx, !QFileInfo::exists(pkexecMarker));
}

void testKylinV10Diagnostics(Context &ctx)
{
    // KOS V10 SP1（Ubuntu 20.04 基线）：使用 librime-data-* / libopencc2-data 包名，
    // 依赖安装仍走 pkexec apt-get（KOS 没有 deepin-deb-installer）。
    InstallerFixture f = makeReadyFixture("installer-core-diag-kylin-v10");
    writeFile(sysrootPath(f, "/etc/os-release"),
              "PRETTY_NAME=\"Kylin V10 SP1\"\nVERSION_ID=\"v10\"\nID=kylin\n");
    QFile::remove(f.bin + "/fcitx5");
    QFile::remove(f.bin + "/fcitx5-remote");
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"));
    QFile::remove(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"));
    writeScript(f.bin + "/fcitx", "exit 0\n");
    writeScript(f.bin + "/fcitx-remote", "echo 1\nexit 0\n");
    writeFile(sysrootPath(f, "/usr/share/fcitx/addon/fcitx-rime.conf"), "[Addon]\nName=Rime\n");
    QFile::remove(f.bin + "/onboard");
    QFile::remove(sysrootPath(f, "/usr/share/rime-data/default.yaml"));
    QFile::remove(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"));
    QFile::remove(sysrootPath(f, "/usr/share/opencc/t2s.json"));

    DiagnosticsOptions options;
    options.environment = f.env;
    options.schemeDir = f.payload;
    options.resourcesDir = f.onboardResources;
    const DiagnosticsReport report = buildDiagnostics(options);

    T9_CHECK(ctx, report.environment.osId == QStringLiteral("kylin"));
    T9_CHECK(ctx, report.environment.activeFramework == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, report.selectedFramework == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, !report.dependencyUsesSystemInstaller);
    T9_CHECK(ctx, report.dependencyCommandValid);
    T9_CHECK_EQ(ctx, report.dependencyCommand.program, f.bin + "/pkexec");
    T9_CHECK_EQ(ctx, report.dependencyCommand.arguments.value(0), f.bin + "/apt-get");
    T9_CHECK(ctx, report.missingPackages.contains(QStringLiteral("librime-data")));
    T9_CHECK(ctx, report.missingPackages.contains(QStringLiteral("librime-data-stroke")));
    T9_CHECK(ctx, report.missingPackages.contains(QStringLiteral("libopencc2-data")));
    T9_CHECK(ctx, report.missingPackages.contains(QStringLiteral("onboard")));
    for (const QString &wrong : {QStringLiteral("rime-prelude"), QStringLiteral("rime-essay"),
                                 QStringLiteral("rime-data-stroke"), QStringLiteral("libopencc-data")}) {
        T9_CHECK(ctx, !report.missingPackages.contains(wrong));
        T9_CHECK(ctx, !report.dependencyCommand.arguments.contains(wrong));
    }
    const DiagItem *shared = findDiag(report, QStringLiteral("rime-shared"));
    T9_CHECK(ctx, shared != nullptr);
    T9_CHECK_CONTAINS(ctx, shared->suggestion, QStringLiteral("librime-data"));
    const DiagItem *opencc = findDiag(report, QStringLiteral("opencc"));
    T9_CHECK(ctx, opencc != nullptr);
    T9_CHECK_CONTAINS(ctx, opencc->suggestion, QStringLiteral("libopencc2-data"));
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Context ctx;

    testCliParsing(ctx);
    testSchemeValidation(ctx);
    testResourceResolution(ctx);
    testDiagnosticsReady(ctx);
    testDiagnosticsBlocking(ctx);
    testDiagnosticsMissingDeps(ctx);
    testFrameworkSelection(ctx);
    testUosDiagnostics(ctx);
    testKylinV10Diagnostics(ctx);
    testInstallRequest(ctx);
    testHeadlessCheck(ctx);
    testHeadlessInstallFlow(ctx);
    testHeadlessDeps(ctx);
    testHeadlessDepsLocalUos(ctx);

    return finish(ctx, "tst_installer_core");
}
