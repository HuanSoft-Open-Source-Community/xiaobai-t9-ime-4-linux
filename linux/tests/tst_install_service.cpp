#include <sys/stat.h>
// SPDX-License-Identifier: GPL-3.0-or-later
// InstallService 集成测试：预检、事务式安装、合并用户配置、回滚、重载与卸载恢复。
#include "test_support.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "t9linux/install_service.h"

using namespace t9;
using namespace t9test;

namespace {

int fileMode(const QString &path)
{
    struct stat st;
    if (::stat(qPrintable(path), &st) != 0) return -1;
    return st.st_mode & 0777;
}

struct Fixture {
    QString root;
    QString sysroot;
    QString bin;
    QString src;
    QString dataHome;
    QString configHome;
    QString stateHome;
    QProcessEnvironment env;
};

QString userDirFor(const Fixture &f, FcitxFramework framework)
{
    return framework == FcitxFramework::Fcitx5
            ? f.dataHome + "/fcitx5/rime"
            : f.configHome + "/fcitx/rime";
}

QString profileFor(const Fixture &f, FcitxFramework framework)
{
    return framework == FcitxFramework::Fcitx5
            ? f.configHome + "/fcitx5/profile"
            : f.configHome + "/fcitx/profile";
}

/// 创建完整夹具：sysroot 共享数据、fcitx 插件配置、fake rime_deployer 与 fcitx5-remote。
Fixture makeFixture(const QString &name, bool withFcitx5 = true, bool withFcitx4 = false)
{
    Fixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + "/sysroot";
    f.bin = f.root + "/bin";
    f.src = f.root + "/payload";
    f.dataHome = f.root + "/xdg-data";
    f.configHome = f.root + "/xdg-config";
    f.stateHome = f.root + "/xdg-state";

    writeFile(f.sysroot + "/usr/share/rime-data/default.yaml", "schema_list: []\n");
    if (withFcitx5) {
        writeFile(f.sysroot + "/usr/share/fcitx5/addon/rime.conf", "[Addon]\n");
        writeFile(f.sysroot + "/usr/share/fcitx5/inputmethod/rime.conf", "[InputMethod]\n");
    }
    if (withFcitx4) {
        writeFile(f.sysroot + "/usr/share/fcitx/addon/fcitx-rime.conf", "[Addon]\n");
    }

    writeScript(f.bin + "/rime_deployer", (
                "printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/deploy.log") + "\n"
                "if [ -f " + shellQuote(f.root + "/deploy-fail") + " ]; then\n"
                "  echo 'deploy boom' >&2\n"
                "  exit 3\n"
                "fi\n"
                "echo 'deploy ok'\n"
                "exit 0\n").toUtf8());
    writeScript(f.bin + "/fcitx5-remote", (
                "if [ \"$1\" = \"-r\" ]; then\n"
                "  printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/reload.log") + "\n"
                "  exit 0\n"
                "fi\n"
                "if [ \"$1\" = \"-e\" ]; then\n"
                "  printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/reload.log") + "\n"
                "  /bin/rm -f " + shellQuote(f.root + "/fcitx-running") + "\n"
                "  exit 0\n"
                "fi\n"
                "if [ -f " + shellQuote(f.root + "/fcitx-running") + " ]; then exit 0; fi\n"
                "exit 1\n").toUtf8());
    writeScript(f.bin + "/fcitx5", (
                "printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/reload.log") + "\n"
                "/bin/touch " + shellQuote(f.root + "/fcitx-running") + "\n"
                "exit 0\n").toUtf8());
    writeScript(f.bin + "/fcitx-remote", (
                "if [ \"$1\" = \"-r\" ]; then\n"
                "  printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/reload.log") + "\n"
                "  exit 0\n"
                "fi\n"
                "if [ -f " + shellQuote(f.root + "/fcitx-running") + " ]; then echo 1; exit 0; fi\n"
                "exit 1\n").toUtf8());
    writeScript(f.bin + "/fcitx", "exit 0\n");

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    f.env.insert(QStringLiteral("XDG_DATA_DIRS"), QStringLiteral("/usr/share"));
    return f;
}

void writePayload(const QString &src,
                  const QByteArray &schemaContent = QByteArray("schema:\n  schema_id: xiaobai_simp\n"))
{
    writeFile(src + "/manifest.json",
              "{\n"
              "  \"name\": \"Test T9 Scheme\",\n"
              "  \"version\": \"0.1.0\",\n"
              "  \"schema\": \"xiaobai_simp\",\n"
              "  \"files\": [\n"
              "    \"xiaobai_simp.schema.yaml\",\n"
              "    \"xiaobai_simp.dict.yaml\",\n"
              "    \"default.custom.yaml\"\n"
              "  ]\n"
              "}\n");
    writeFile(src + "/xiaobai_simp.schema.yaml", schemaContent);
    writeFile(src + "/xiaobai_simp.dict.yaml", QByteArray("config_version: '1'\n"));
    writeFile(src + "/default.custom.yaml", QByteArray("patch: {}\n"));
}

/// UOS 20 真实共享 default.yaml 的 schema_list（8 项）；共享目录仅 luna_pinyin、
/// stroke 的 .schema.yaml 存在，bopomofo/bopomofo_tw/cangjie5/terra_pinyin 缺失
/// （对应 UOS 20 librime-data 方案包缺装的真机回归场景）。
const char *const kUosSharedSchemaList =
        "schema_list:\n"
        "    - schema: luna_pinyin\n"
        "    - schema: luna_pinyin_simp\n"
        "    - schema: luna_pinyin_fluency\n"
        "    - schema: bopomofo\n"
        "    - schema: bopomofo_tw\n"
        "    - schema: cangjie5\n"
        "    - schema: stroke\n"
        "    - schema: terra_pinyin\n";

void writeUosSharedDirs(const QString &sysroot)
{
    const QString dir = sysroot + "/usr/share/rime-data";
    writeFile(dir + "/default.yaml", kUosSharedSchemaList);
    // 共享目录仅保留真实 UOS 20 存在的方案文件；缺失方案不写文件。
    writeFile(dir + "/luna_pinyin.schema.yaml", QByteArray("schema:\n  schema_id: luna_pinyin\n"));
    writeFile(dir + "/stroke.schema.yaml", QByteArray("schema:\n  schema_id: stroke\n"));
}

} // namespace

int main()
{
    Context ctx;

    // ---------- populateRequest ----------
    {
        Environment environment;
        environment.activeFramework = FcitxFramework::Fcitx5;
        environment.rime.rimeDeployerPath = QStringLiteral("/fake/rime_deployer");
        InstallRequest request;
        request.deployerPath = QString();
        const InstallRequest resolved = InstallService::populateRequest(request, environment);
        T9_CHECK(ctx, resolved.framework == FcitxFramework::Fcitx5);
        T9_CHECK_EQ(ctx, resolved.deployerPath, QStringLiteral("/fake/rime_deployer"));

        // activeFramework 未知但 fcitx4 已安装时回退到 fcitx4。
        Environment env4;
        env4.fcitx4.installed = true;
        env4.rime.rimeDeployerPath = QStringLiteral("/other/rime_deployer");
        request.framework = FcitxFramework::Unknown;
        request.deployerPath = QStringLiteral("/explicit/rime_deployer");
        const InstallRequest resolved4 = InstallService::populateRequest(request, env4);
        T9_CHECK(ctx, resolved4.framework == FcitxFramework::Fcitx4);
        T9_CHECK_EQ(ctx, resolved4.deployerPath, QStringLiteral("/explicit/rime_deployer"));

        // 显式框架不被覆盖。
        request.framework = FcitxFramework::Fcitx4;
        const InstallRequest explicitReq = InstallService::populateRequest(request, environment);
        T9_CHECK(ctx, explicitReq.framework == FcitxFramework::Fcitx4);
    }

    // ---------- preflight：成功计划，不写入任何文件 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_preflight"));
        writePayload(f.src);
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
        const QString profile = profileFor(f, FcitxFramework::Fcitx5);

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = true;
        request.reloadFcitx = true;
        request.deployerPath = f.bin + "/rime_deployer";

        QStringList plan;
        QString error;
        T9_CHECK(ctx, service.preflight(request, &plan, &error));
        T9_CHECK(ctx, error.isEmpty());
        const QString joined = plan.join(QStringLiteral("\n"));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("识别框架：Fcitx 5（fcitx5）"));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("Rime 用户目录：%1").arg(userDir));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("复制方案文件 2 个：%1 → %2").arg(f.src, userDir));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("合并用户补丁：%1/default.custom.yaml（启用方案 xiaobai_simp，仅保留实际可用的方案清单）").arg(userDir));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("更新 fcitx profile：%1（启用 rime 并设为默认）").arg(profile));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("部署 Rime：%1/rime_deployer --build %2 %3/usr/share/rime-data")
                                             .arg(f.bin, userDir, f.sysroot));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("若 fcitx 正在运行则重载配置（更新 profile 时重启以加载输入法列表）"));
        T9_CHECK_CONTAINS(ctx, joined, QStringLiteral("事务标签：t9linux-install"));

        // preflight 不写入用户目录与 profile。
        T9_CHECK(ctx, !QFileInfo::exists(userDir));
        T9_CHECK(ctx, !QFileInfo::exists(profile));
        T9_CHECK(ctx, FileTransaction::list(paths).isEmpty());
        T9_CHECK_EQ(ctx, readFile(f.sysroot + "/usr/share/rime-data/default.yaml"), QByteArray("schema_list: []\n"));

        // 关闭各步骤后的计划。
        InstallRequest minimal;
        minimal.sourceRimeDir = f.src;
        minimal.framework = FcitxFramework::Fcitx5;
        minimal.enableSchema = false;
        minimal.configureFcitx = false;
        minimal.deployRime = false;
        minimal.reloadFcitx = false;
        minimal.extraPatches.append(RimePatchEntry(QStringLiteral("menu/page_size"), QStringLiteral("9")));
        plan.clear();
        T9_CHECK(ctx, service.preflight(minimal, &plan, &error));
        const QString minimalJoined = plan.join(QStringLiteral("\n"));
        T9_CHECK_CONTAINS(ctx, minimalJoined, QStringLiteral("合并用户补丁："));
        T9_CHECK_NOT_CONTAINS(ctx, minimalJoined, QStringLiteral("启用方案 xiaobai_simp"));
        T9_CHECK_NOT_CONTAINS(ctx, minimalJoined, QStringLiteral("更新 fcitx profile"));
        T9_CHECK_NOT_CONTAINS(ctx, minimalJoined, QStringLiteral("部署 Rime"));
        T9_CHECK_NOT_CONTAINS(ctx, minimalJoined, QStringLiteral("若 fcitx 正在运行"));
    }

    // ---------- 完整安装（注入 runner；fcitx 未运行） ----------
    QString installedTxId;
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_full"));
        writePayload(f.src);
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
        const QString profile = profileFor(f, FcitxFramework::Fcitx5);

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = true;
        request.reloadFcitx = true;
        request.deployerPath = f.bin + "/rime_deployer";

        QList<Command> commands;
        int reloadTimeout = -1;
        const ProcessRunner runner = [&](const Command &command, int timeoutMs) {
            commands.append(command);
            if (command.program == f.bin + "/fcitx5-remote") {
                reloadTimeout = timeoutMs;
            }
            ProcessResult result;
            result.started = true;
            result.exitCode = 0;
            return result;
        };

        const InstallResult result = service.installWithRunner(request, runner);
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, result.error.isEmpty());
        T9_CHECK(ctx, !result.rolledBack);
        T9_CHECK(ctx, result.deployed);
        T9_CHECK(ctx, !result.reloaded);
        T9_CHECK_EQ(ctx, result.frameworkId, QStringLiteral("fcitx5"));
        T9_CHECK_EQ(ctx, result.rimeUserDir, userDir);
        T9_CHECK_EQ(ctx, result.profilePath, profile);
        T9_CHECK_EQ(ctx, result.sharedDataDir, f.sysroot + "/usr/share/rime-data");
        T9_CHECK_EQ(ctx, result.transactionId.isEmpty(), false);
        installedTxId = result.transactionId;

        const QString warnings = result.warnings.join(QStringLiteral("\n"));
        T9_CHECK_CONTAINS(ctx, warnings, QStringLiteral("清单列出的 default.custom.yaml 已跳过：由安装器通过 custom patch 合并处理"));
        T9_CHECK_CONTAINS(ctx, warnings, QStringLiteral("fcitx 未在运行，已跳过重载"));
        T9_CHECK_NOT_CONTAINS(ctx, warnings, QStringLiteral("Rime 插件配置"));
        T9_CHECK_NOT_CONTAINS(ctx, warnings, QStringLiteral("回滚失败"));

        // 注入 runner 只收到 rime_deployer 部署命令；重载因 fcitx 未运行而跳过。
        T9_CHECK_EQ(ctx, commands.size(), 1);
        if (!commands.isEmpty()) {
            T9_CHECK_EQ(ctx, commands.at(0).program, f.bin + "/rime_deployer");
            T9_CHECK_EQ(ctx, commands.at(0).arguments.join(QStringLiteral(" ")),
                        QStringLiteral("--build %1 %2/usr/share/rime-data").arg(userDir, f.sysroot));
        }
        T9_CHECK_EQ(ctx, reloadTimeout, -1);
        // runner 注入时不真正执行脚本。
        T9_CHECK(ctx, !QFile::exists(f.root + "/deploy.log"));

        // 文件落盘与内容。
        T9_CHECK_EQ(ctx, readFile(userDir + "/xiaobai_simp.schema.yaml"),
                    QByteArray("schema:\n  schema_id: xiaobai_simp\n"));
        T9_CHECK_EQ(ctx, readFile(userDir + "/xiaobai_simp.dict.yaml"), QByteArray("config_version: '1'\n"));
        const QByteArray patch = readFile(userDir + "/default.custom.yaml");
        T9_CHECK(ctx, patch.contains("patch:"));
        // 新语义：写入显式 schema_list（共享清单 + 启用方案），不再追加 schema_list/+。
        T9_CHECK(ctx, patch.contains("schema_list:"));
        T9_CHECK(ctx, patch.contains("- schema: xiaobai_simp"));
        T9_CHECK_NOT_CONTAINS(ctx, patch, QByteArray("schema_list/+"));
        const QByteArray profileContent = readFile(profile);
        T9_CHECK_CONTAINS(ctx, profileContent, QByteArray("[Groups/0]"));
        T9_CHECK_CONTAINS(ctx, profileContent, QByteArray("DefaultIM=rime"));
        T9_CHECK_CONTAINS(ctx, profileContent, QByteArray("Name=rime"));

        // 系统共享 default.yaml 未被修改。
        T9_CHECK_EQ(ctx, readFile(f.sysroot + "/usr/share/rime-data/default.yaml"),
                    QByteArray("schema_list: []\n"));

        QStringList written = result.writtenPaths;
        written.sort();
        QStringList expectedWritten({userDir + "/default.custom.yaml",
                                     userDir + "/xiaobai_simp.dict.yaml",
                                     userDir + "/xiaobai_simp.schema.yaml",
                                     profile});
        expectedWritten.sort();
        T9_CHECK_EQ(ctx, written.join(QStringLiteral("|")),
                    expectedWritten.join(QStringLiteral("|")));

        // 事务记录存在且为 committed 的安装标签。
        const QList<TransactionRecord> records = FileTransaction::list(paths);
        T9_CHECK_EQ(ctx, records.size(), 1);
        if (!records.isEmpty()) {
            T9_CHECK_EQ(ctx, records.at(0).id, result.transactionId);
            T9_CHECK_EQ(ctx, records.at(0).label, InstallService::transactionLabel());
            T9_CHECK_EQ(ctx, records.at(0).status, QStringLiteral("committed"));
        }

        // ---------- 显式关闭 force 的再次安装被拒绝 ----------
        InstallRequest noForceRequest = request;
        noForceRequest.force = false;
        const InstallResult again = service.installWithRunner(noForceRequest, runner);
        T9_CHECK(ctx, !again.ok);
        T9_CHECK_CONTAINS(ctx, again.error, QStringLiteral("目标文件已存在（如需覆盖更新请启用 force）：%1/xiaobai_simp.schema.yaml").arg(userDir));
        T9_CHECK(ctx, !again.rolledBack);
        T9_CHECK_EQ(ctx, FileTransaction::list(paths).size(), 1);

        // ---------- force 更新：覆盖 payload、不重复改写补丁与 profile ----------
        writePayload(f.src, QByteArray("schema:\n  schema_id: xiaobai_simp\n  version: 2\n"));
        InstallRequest update = request;
        update.force = true;
        update.deployRime = false;
        update.reloadFcitx = false;
        const InstallResult updated = service.installWithRunner(update, runner);
        T9_CHECK(ctx, updated.ok);
        T9_CHECK(ctx, updated.error.isEmpty());
        T9_CHECK(ctx, updated.deploy.attempted == false);
        T9_CHECK_EQ(ctx, readFile(userDir + "/xiaobai_simp.schema.yaml"),
                    QByteArray("schema:\n  schema_id: xiaobai_simp\n  version: 2\n"));
        T9_CHECK_EQ(ctx, readFile(userDir + "/default.custom.yaml"), patch);
        T9_CHECK_EQ(ctx, readFile(profile), profileContent);
        T9_CHECK_EQ(ctx, updated.writtenPaths.contains(userDir + "/default.custom.yaml"), false);
        T9_CHECK_EQ(ctx, updated.writtenPaths.contains(profile), false);
        T9_CHECK_EQ(ctx, updated.writtenPaths.contains(userDir + "/xiaobai_simp.schema.yaml"), true);
        T9_CHECK_EQ(ctx, FileTransaction::list(paths).size(), 2);

        // ---------- 卸载：先恢复上一次 force 更新，再恢复首次安装 ----------
        const UninstallResult undoUpdate = service.uninstall(QString(), false, false);
        T9_CHECK(ctx, undoUpdate.ok);
        T9_CHECK(ctx, undoUpdate.error.isEmpty());
        T9_CHECK_EQ(ctx, undoUpdate.transactionsRestored, 1);
        T9_CHECK_EQ(ctx, undoUpdate.transactionId, updated.transactionId);
        T9_CHECK_EQ(ctx, readFile(userDir + "/xiaobai_simp.schema.yaml"),
                    QByteArray("schema:\n  schema_id: xiaobai_simp\n"));
        T9_CHECK(ctx, QFileInfo::exists(userDir + "/xiaobai_simp.dict.yaml"));

        const UninstallResult undoInstall = service.uninstall(QString(), false, false);
        T9_CHECK(ctx, undoInstall.ok);
        T9_CHECK(ctx, undoInstall.error.isEmpty());
        T9_CHECK_EQ(ctx, undoInstall.transactionsRestored, 1);
        T9_CHECK_EQ(ctx, undoInstall.transactionId, result.transactionId);
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.dict.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/default.custom.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(profile));

        // 再次卸载：没有可恢复的安装事务。
        const UninstallResult noneLeft = service.uninstall(QString(), false, false);
        T9_CHECK(ctx, noneLeft.ok);
        T9_CHECK_EQ(ctx, noneLeft.transactionsRestored, 0);
        T9_CHECK_CONTAINS(ctx, noneLeft.warnings.join(QStringLiteral("\n")),
                          QStringLiteral("没有可恢复的安装事务"));
    }

    // ---------- 部署失败时事务回滚 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_rollback"));
        writePayload(f.src);
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
        const QString profile = profileFor(f, FcitxFramework::Fcitx5);

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = true;
        request.reloadFcitx = false;
        request.deployerPath = f.bin + "/rime_deployer";

        const ProcessRunner failingRunner = [](const Command &, int) {
            ProcessResult result;
            result.started = true;
            result.exitCode = 3;
            result.standardError = QByteArray("deploy boom\n");
            return result;
        };
        const InstallResult result = service.installWithRunner(request, failingRunner);
        T9_CHECK(ctx, !result.ok);
        T9_CHECK(ctx, result.rolledBack);
        T9_CHECK(ctx, !result.deployed);
        T9_CHECK_CONTAINS(ctx, result.error,
                          QStringLiteral("Rime 部署失败：rime_deployer 部署失败（退出码 3）：deploy boom"));
        T9_CHECK_CONTAINS(ctx, result.warnings.join(QStringLiteral("\n")),
                          QStringLiteral("注意：rime_deployer 可能已在 %1/build 生成构建产物，回滚不会删除该目录").arg(userDir));
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.dict.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/default.custom.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(profile));
        T9_CHECK_EQ(ctx, result.transactionId, QString());
    }

    // ---------- fcitx 运行中：重载命令通过 runner 执行 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_reload"));
        writePayload(f.src);
        writeFile(f.root + "/fcitx-running", "1\n");
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = true;
        request.reloadTimeoutMs = 4321;
        request.configureFcitx = false;

        QList<Command> commands;
        int reloadTimeout = -1;
        const ProcessRunner runner = [&](const Command &command, int timeoutMs) {
            commands.append(command);
            reloadTimeout = timeoutMs;
            ProcessResult r;
            r.started = true;
            r.exitCode = 0;
            return r;
        };
        const InstallResult result = service.installWithRunner(request, runner);
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, result.reloaded);
        T9_CHECK(ctx, result.reloadProcess.success());
        T9_CHECK_EQ(ctx, commands.size(), 1);
        if (!commands.isEmpty()) {
            T9_CHECK_EQ(ctx, commands.at(0).program, f.bin + "/fcitx5-remote");
            T9_CHECK_EQ(ctx, commands.at(0).arguments.join(QStringLiteral(" ")), QStringLiteral("-r"));
        }
        T9_CHECK_EQ(ctx, reloadTimeout, 4321);
        T9_CHECK(ctx, !QFile::exists(f.root + "/reload.log"));

        // 卸载（redeployRime=false, reloadFcitx=true）：真实执行 fcitx5-remote -r。
        const UninstallResult undo = service.uninstall(QString(), true, false);
        T9_CHECK(ctx, undo.ok);
        T9_CHECK(ctx, undo.reloaded);
        T9_CHECK_EQ(ctx, readFile(f.root + "/reload.log"), QByteArray("-r\n"));
    }

    // ---------- 回归：fcitx5 profile 更新后必须重启，才能加载新的输入法列表 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_profile_restart"));
        writePayload(f.src);
        writeFile(f.root + "/fcitx-running", "1\n");
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = true;
        request.reloadTimeoutMs = 1234;
        const InstallResult result = service.install(request);
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, result.reloaded);
        const QByteArray profile = readFile(profileFor(f, FcitxFramework::Fcitx5));
        T9_CHECK_CONTAINS(ctx, profile, QByteArray("DefaultIM=rime"));
        T9_CHECK_CONTAINS(ctx, profile, QByteArray("Name=rime"));
        T9_CHECK_EQ(ctx, readFile(f.root + "/reload.log"), QByteArray("-e\n-d\n"));
    }

    // ---------- 回归：--check 退出 0 且 stdout=1，不得误判运行中或执行重载 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_stdout1"));
        writePayload(f.src);
        writeFile(f.root + "/fcitx-running", "1\n");
        writeScript(f.bin + "/fcitx5-remote", (
                    "if [ \"$1\" = \"-r\" ]; then\n"
                    "  echo -r >> " + shellQuote(f.root + "/reload.log") + "\n"
                    "  exit 0\n"
                    "fi\n"
                    "echo 1\n"
                    "exit 0\n").toUtf8());
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = true;
        QList<Command> commands;
        const ProcessRunner runner = [&](const Command &command, int) {
            commands.append(command);
            ProcessResult r;
            r.started = true;
            r.exitCode = 0;
            return r;
        };
        const InstallResult result = service.installWithRunner(request, runner);
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, !result.reloaded);
        T9_CHECK_EQ(ctx, commands.size(), 0);
        T9_CHECK_CONTAINS(ctx, result.warnings.join(QStringLiteral("\n")),
                          QStringLiteral("fcitx 未在运行，已跳过重载"));

        const UninstallResult undo = service.uninstall(QString(), true, false);
        T9_CHECK(ctx, undo.ok);
        T9_CHECK(ctx, !undo.reloaded);
        T9_CHECK_CONTAINS(ctx, undo.warnings.join(QStringLiteral("\n")),
                          QStringLiteral("fcitx 未在运行，已跳过重载"));
        T9_CHECK(ctx, !QFile::exists(f.root + "/reload.log"));
    }

    // ---------- 回归：重载前二次确认（两次探测之间 fcitx 退出则不执行 -r） ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_double_check"));
        writePayload(f.src);
        writeFile(f.root + "/fcitx-running", "1\n");
        writeScript(f.bin + "/fcitx5-remote", (
                    "if [ -f " + shellQuote(f.root + "/check-count") + " ]; then\n"
                    "  read n < " + shellQuote(f.root + "/check-count") + "\n"
                    "else\n"
                    "  n=0\n"
                    "fi\n"
                    "n=$((n+1))\n"
                    "echo \"$n\" > " + shellQuote(f.root + "/check-count") + "\n"
                    "if [ \"$1\" = \"-r\" ]; then\n"
                    "  echo -r >> " + shellQuote(f.root + "/reload.log") + "\n"
                    "  exit 0\n"
                    "fi\n"
                    "if [ \"$n\" -ge 2 ]; then exit 1; fi\n"
                    "if [ -f " + shellQuote(f.root + "/fcitx-running") + " ]; then exit 0; fi\n"
                    "exit 1\n").toUtf8());
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = true;
        QList<Command> commands;
        const ProcessRunner runner = [&](const Command &command, int) {
            commands.append(command);
            ProcessResult r;
            r.started = true;
            r.exitCode = 0;
            return r;
        };
        const InstallResult result = service.installWithRunner(request, runner);
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, !result.reloaded);
        T9_CHECK_EQ(ctx, commands.size(), 0);
        T9_CHECK_CONTAINS(ctx, result.warnings.join(QStringLiteral("\n")),
                          QStringLiteral("fcitx 未在运行，已跳过重载"));
        T9_CHECK(ctx, !QFile::exists(f.root + "/reload.log"));
        T9_CHECK(ctx, readFile(f.root + "/check-count").trimmed() == QByteArray("2"));
    }

    // ---------- 保留用户已有补丁与 profile ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_preserve"));
        writePayload(f.src);
        // 真实 UOS 共享清单：可用 luna_pinyin/stroke + 缺失 4 项 + xiaobai_simp 由安装器写入。
        writeUosSharedDirs(f.sysroot);
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
        const QString profile = profileFor(f, FcitxFramework::Fcitx5);

        const QByteArray userPatch =
                "# user settings\n"
                "patch:\n"
                "  \"menu/page_size\": 7\n"
                "  schema_list:\n"
                "    - schema: pinyin\n";
        writeFile(userDir + "/default.custom.yaml", userPatch);
        writeFile(userDir + "/xiaobai_simp.schema.yaml", QByteArray("old schema\n"));
        const QByteArray userProfile =
                "[Groups/0]\n"
                "Name=Default\n"
                "Default Layout=us\n"
                "DefaultIM=pinyin\n"
                "\n"
                "[Groups/0/Items/0]\n"
                "Name=keyboard-us\n"
                "Layout=\n"
                "\n"
                "[Groups/0/Items/1]\n"
                "Name=pinyin\n"
                "Layout=\n"
                "\n"
                "[GroupOrder]\n"
                "0=Default\n";
        writeFile(profile, userProfile);

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = false;
        request.force = true;
        const InstallResult result = service.installWithRunner(request, [](const Command &, int) {
            ProcessResult r;
            r.started = true;
            r.exitCode = 0;
            return r;
        });
        T9_CHECK(ctx, result.ok);

        const QByteArray mergedPatch = readFile(userDir + "/default.custom.yaml");
        T9_CHECK_CONTAINS(ctx, mergedPatch, QByteArray("# user settings"));
        T9_CHECK_CONTAINS(ctx, mergedPatch, QByteArray("\"menu/page_size\": 7"));
        // 有效 schema_list：共享可用项（luna_pinyin、stroke）按共享顺序保留，
        // 用户列出的 pinyin 因共享目录无文件被过滤，末尾确保 xiaobai_simp。
        T9_CHECK_CONTAINS(ctx, mergedPatch, QByteArray("schema_list:\n    - schema: luna_pinyin\n"
                                                       "    - schema: stroke\n"
                                                       "    - schema: xiaobai_simp\n"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("- schema: pinyin"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("luna_pinyin_simp"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("luna_pinyin_fluency"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("bopomofo"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("cangjie5"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("terra_pinyin"));
        T9_CHECK_NOT_CONTAINS(ctx, mergedPatch, QByteArray("schema_list/+"));

        // 幂等：以当前内容重复合并，无变化；有效清单不变。
        {
            QByteArray again;
            bool changed = true;
            QString listError;
            T9_CHECK(ctx, RimeCustomPatch::mergeEffectiveSchemaList(
                    mergedPatch, {QStringLiteral("luna_pinyin"), QStringLiteral("stroke"),
                                  QStringLiteral("xiaobai_simp")},
                    &again, &changed, &listError));
            T9_CHECK(ctx, listError.isEmpty());
            T9_CHECK_EQ(ctx, again, mergedPatch);
            T9_CHECK_EQ(ctx, changed, false);
        }

        const QByteArray mergedProfile = readFile(profile);
        T9_CHECK_CONTAINS(ctx, mergedProfile, QByteArray("Name=pinyin"));
        T9_CHECK_CONTAINS(ctx, mergedProfile, QByteArray("Name=rime"));
        T9_CHECK_CONTAINS(ctx, mergedProfile, QByteArray("DefaultIM=rime"));

        // 卸载后用户原有补丁与 profile 恢复原状。
        const UninstallResult undo = service.uninstall(QString(), false, false);
        T9_CHECK(ctx, undo.ok);
        T9_CHECK_EQ(ctx, readFile(userDir + "/default.custom.yaml"), userPatch);
        T9_CHECK_EQ(ctx, readFile(profile), userProfile);
        T9_CHECK_EQ(ctx, readFile(userDir + "/xiaobai_simp.schema.yaml"), QByteArray("old schema\n"));
    }

    // ---------- fcitx4 适配与 extraPatches ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_fcitx4"), false, true);
        writePayload(f.src);
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx4);
        const QString profile = profileFor(f, FcitxFramework::Fcitx4);

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx4;
        request.enableSchema = false;
        request.configureFcitx = true;
        request.deployRime = false;
        request.reloadFcitx = false;
        request.extraPatches.append(RimePatchEntry(QStringLiteral("menu/page_size"), QStringLiteral("9")));

        const InstallResult result = service.installWithRunner(request, [](const Command &, int) {
            ProcessResult r;
            r.started = true;
            r.exitCode = 0;
            return r;
        });
        T9_CHECK(ctx, result.ok);
        T9_CHECK_EQ(ctx, result.frameworkId, QStringLiteral("fcitx4"));
        T9_CHECK_EQ(ctx, result.rimeUserDir, userDir);
        T9_CHECK_EQ(ctx, result.profilePath, profile);
        T9_CHECK_CONTAINS(ctx, readFile(userDir + "/default.custom.yaml"),
                          QByteArray("menu/page_size: 9"));
        T9_CHECK_NOT_CONTAINS(ctx, readFile(userDir + "/default.custom.yaml"),
                              QByteArray("schema_list/+"));
        const QByteArray profileContent = readFile(profile);
        T9_CHECK_CONTAINS(ctx, profileContent, QByteArray("[Profile]"));
        T9_CHECK_CONTAINS(ctx, profileContent, QByteArray("EnabledIMList=rime:True"));
        T9_CHECK_CONTAINS(ctx, profileContent, QByteArray("IMName=rime"));
        // fcitx4 不使用 fcitx5 的 DefaultIM 键。
        T9_CHECK_NOT_CONTAINS(ctx, profileContent, QByteArray("DefaultIM"));

        // 卸载：redeployRime=true 时真实执行 fake rime_deployer；reload 未运行跳过。
        const UninstallResult undo = service.uninstall(QString(), true, true);
        T9_CHECK(ctx, undo.ok);
        T9_CHECK(ctx, undo.warnings.join(QStringLiteral("\n")).contains(QStringLiteral("重新部署 Rime")) == false);
        T9_CHECK_CONTAINS(ctx, readFile(f.root + "/deploy.log"),
                          QStringLiteral("--build %1 %2/usr/share/rime-data")
                              .arg(userDir, f.sysroot).toUtf8());
    }

    // ---------- onboard T9 用户布局：安装、回滚、卸载与校验 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_onboard"));
        writePayload(f.src);
        const QString assets = f.root + "/onboard-assets";
        const QByteArray layoutContent("<onboard><layout name=\"xiaobai-t9\"/></onboard>\n");
        const QByteArray svgContent("<svg xmlns=\"http://www.w3.org/2000/svg\"/>\n");
        writeFile(assets + "/xiaobai-t9.onboard", layoutContent);
        writeFile(assets + "/xiaobai-t9.svg", svgContent);

        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
        const QString layoutDir = f.dataHome + "/onboard/layouts";
        const QString systemLayoutDir = f.sysroot + "/usr/share/onboard/layouts";

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = false;
        request.installOnboard = true;
        request.onboardResourceDir = assets;

        // 预检计划包含 onboard 步骤，且不写入任何文件。
        QStringList plan;
        QString error;
        T9_CHECK(ctx, service.preflight(request, &plan, &error));
        T9_CHECK_CONTAINS(ctx, plan.join(QStringLiteral("\n")),
                          QStringLiteral("安装 onboard T9 用户布局 2 个：%1 → %2").arg(assets, layoutDir));
        T9_CHECK(ctx, !QFileInfo::exists(layoutDir));
        T9_CHECK(ctx, !QFileInfo::exists(systemLayoutDir));

        const InstallResult result = service.install(request);
        T9_CHECK(ctx, result.ok);
        T9_CHECK(ctx, result.error.isEmpty());
        T9_CHECK(ctx, result.rolledBack == false);
        T9_CHECK_EQ(ctx, result.onboardTargets.size(), 2);
        T9_CHECK_EQ(ctx, readFile(layoutDir + "/xiaobai-t9.onboard"), layoutContent);
        T9_CHECK_EQ(ctx, readFile(layoutDir + "/xiaobai-t9.svg"), svgContent);
        T9_CHECK(ctx, result.writtenPaths.contains(layoutDir + "/xiaobai-t9.onboard"));
        T9_CHECK(ctx, result.writtenPaths.contains(layoutDir + "/xiaobai-t9.svg"));
        // 绝不写入系统 onboard 目录。
        T9_CHECK(ctx, !QFileInfo::exists(systemLayoutDir));
        // 用户 Rime 目录与 profile 正常写入。
        T9_CHECK(ctx, QFileInfo::exists(userDir + "/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, QFileInfo::exists(profileFor(f, FcitxFramework::Fcitx5)));

        // 显式关闭 force 的再次安装被拒绝（onboard 目标已存在）。
        InstallRequest noForceRequest = request;
        noForceRequest.force = false;
        const InstallResult again = service.install(noForceRequest);
        T9_CHECK(ctx, !again.ok);
        T9_CHECK_CONTAINS(ctx, again.error, QStringLiteral("目标文件已存在（如需覆盖更新请启用 force）：%1/xiaobai_simp.schema.yaml").arg(userDir));

        // 卸载恢复：onboard 布局文件一并移除。
        const UninstallResult undo = service.uninstall(QString(), false, false);
        T9_CHECK(ctx, undo.ok);
        T9_CHECK_EQ(ctx, undo.transactionsRestored, 1);
        T9_CHECK(ctx, !QFileInfo::exists(layoutDir + "/xiaobai-t9.onboard"));
        T9_CHECK(ctx, !QFileInfo::exists(layoutDir + "/xiaobai-t9.svg"));
        T9_CHECK(ctx, !QFileInfo::exists(userDir + "/xiaobai_simp.schema.yaml"));

        // 单独预置 onboard 目标文件：显式关闭 force 的安装报告 onboard 专属冲突。
        writeFile(layoutDir + "/xiaobai-t9.onboard", layoutContent);
        writeFile(layoutDir + "/xiaobai-t9.svg", svgContent);
        const InstallResult onboardConflict = service.install(noForceRequest);
        T9_CHECK(ctx, !onboardConflict.ok);
        T9_CHECK_CONTAINS(ctx, onboardConflict.error,
                          QStringLiteral("onboard 目标文件已存在（如需覆盖更新请启用 force）：%1/xiaobai-t9.onboard").arg(layoutDir));
        QDir(layoutDir).removeRecursively();

        // 缺失配套 SVG：预检失败。
        const Fixture fNoSvg = makeFixture(QStringLiteral("t9_install_onboard_nosvg"));
        writePayload(fNoSvg.src);
        const QString noSvgAssets = fNoSvg.root + "/onboard-assets";
        writeFile(noSvgAssets + "/xiaobai-t9.onboard", layoutContent);
        InstallRequest noSvgRequest = request;
        noSvgRequest.sourceRimeDir = fNoSvg.src;
        noSvgRequest.onboardResourceDir = noSvgAssets;
        const InstallService noSvgService(XdgPaths(fNoSvg.env));
        QString noSvgError;
        T9_CHECK(ctx, !noSvgService.preflight(noSvgRequest, nullptr, &noSvgError));
        T9_CHECK_CONTAINS(ctx, noSvgError, QStringLiteral("onboard 布局资源缺少文件：xiaobai-t9.svg"));
        T9_CHECK(ctx, !QFileInfo::exists(fNoSvg.dataHome + "/onboard/layouts"));

        // 目标目录与系统布局目录重叠：拒绝。
        QProcessEnvironment overlapEnv = f.env;
        overlapEnv.insert(QStringLiteral("XDG_DATA_HOME"), f.sysroot + "/usr/share");
        const InstallService overlapService{XdgPaths(overlapEnv)};
        QString overlapError;
        T9_CHECK(ctx, !overlapService.preflight(request, nullptr, &overlapError));
        T9_CHECK_CONTAINS(ctx, overlapError, QStringLiteral("onboard 目标目录与系统布局目录重叠"));

        // 源目录位于目标用户目录内：拒绝。
        InstallRequest insideRequest = request;
        insideRequest.onboardResourceDir = layoutDir;
        QString insideError;
        T9_CHECK(ctx, !service.preflight(insideRequest, nullptr, &insideError));
        T9_CHECK_CONTAINS(ctx, insideError, QStringLiteral("onboard 布局资源目录不能位于目标用户目录内"));
    }

    // ---------- onboard 安装后部署失败：事务回滚一并撤销布局文件 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_onboard_rollback"));
        writePayload(f.src);
        const QString assets = f.root + "/onboard-assets";
        writeFile(assets + "/xiaobai-t9.onboard", QByteArray("<onboard/>\n"));
        writeFile(assets + "/xiaobai-t9.svg", QByteArray("<svg/>\n"));
        const InstallService service(XdgPaths(f.env));
        const QString layoutDir = f.dataHome + "/onboard/layouts";

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = true;
        request.reloadFcitx = false;
        request.deployerPath = f.bin + "/rime_deployer";
        request.installOnboard = true;
        request.onboardResourceDir = assets;

        const InstallResult result = service.installWithRunner(
                request,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 3;
                    pr.standardError = "deploy boom\n";
                    return pr;
                });
        T9_CHECK(ctx, !result.ok);
        T9_CHECK(ctx, result.rolledBack);
        T9_CHECK(ctx, !QFileInfo::exists(layoutDir + "/xiaobai-t9.onboard"));
        T9_CHECK(ctx, !QFileInfo::exists(layoutDir + "/xiaobai-t9.svg"));
        T9_CHECK(ctx, !QFileInfo::exists(userDirFor(f, FcitxFramework::Fcitx5) + "/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, !QFileInfo::exists(profileFor(f, FcitxFramework::Fcitx5)));
        const QList<TransactionRecord> rollbackRecords = FileTransaction::list(XdgPaths(f.env));
        T9_CHECK_EQ(ctx, rollbackRecords.size(), 1);
        if (!rollbackRecords.isEmpty()) {
            T9_CHECK_EQ(ctx, rollbackRecords.first().status, QStringLiteral("rolled_back"));
        }
    }

    // ---------- 输入校验与错误路径 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_errors"));
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);

        InstallRequest request;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = false;
        QString error;

        // 源目录不存在 / 相对路径 / 缺 manifest。
        request.sourceRimeDir = f.root + "/no-such-dir";
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案文件源目录不存在或不是目录：%1/no-such-dir").arg(f.root));
        request.sourceRimeDir = QStringLiteral("relative/payload");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("路径必须为绝对路径：relative/payload"));
        const QString noManifest = f.root + "/no-manifest";
        writeFile(noManifest + "/xiaobai_simp.schema.yaml", "schema:\n");
        request.sourceRimeDir = noManifest;
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案文件缺少 manifest.json：%1/manifest.json").arg(noManifest));

        // manifest 非法 JSON / schema 非法 / files 非数组 / files 路径非法 / 缺文件。
        const QString bad = f.root + "/bad-payload";
        writeFile(bad + "/manifest.json", "{not json");
        request.sourceRimeDir = bad;
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案清单 manifest.json 不是有效 JSON 对象"));

        writeFile(bad + "/manifest.json", "{\"schema\": \"default\"}");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案清单 manifest.json 的 schema 不合法：default"));

        writeFile(bad + "/manifest.json", "{\"schema\": \"xiaobai_simp\", \"files\": \"x.yaml\"}");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案清单 manifest.json 的 files 必须是数组"));

        writeFile(bad + "/manifest.json", "{\"schema\": \"xiaobai_simp\", \"files\": [\"../evil.yaml\"]}");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案文件路径不合法：../evil.yaml"));

        writeFile(bad + "/manifest.json", "{\"schema\": \"xiaobai_simp\", \"files\": [\"missing.yaml\"]}");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案清单列出的文件缺失：missing.yaml"));

        writeFile(bad + "/manifest.json", "{\"schema\": \"xiaobai_simp\", \"files\": []}");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案清单 manifest.json 的 files 不能为空"));

        // 正常负载的各类目标异常。
        writePayload(f.src);
        request.sourceRimeDir = f.src;

        // 源目录位于目标用户目录内。
        const QString inside = userDir + "/payload-inner";
        writePayload(inside);
        request.sourceRimeDir = inside;
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案源目录不能位于目标用户目录内：%1").arg(inside));
        request.sourceRimeDir = f.src;

        // 目标为符号链接。
        const QString linkTarget = f.root + "/link-target.yaml";
        writeFile(linkTarget, "target\n");
        QDir().mkpath(userDir);
        T9_CHECK(ctx, QFile::link(linkTarget, userDir + "/xiaobai_simp.schema.yaml"));
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("目标路径是符号链接，拒绝写入：%1/xiaobai_simp.schema.yaml").arg(userDir));
        QFile::remove(userDir + "/xiaobai_simp.schema.yaml");

        // 目标为目录。
        QDir().mkpath(userDir + "/xiaobai_simp.schema.yaml");
        T9_CHECK(ctx, !service.preflight(request, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("目标路径是目录，拒绝覆盖：%1/xiaobai_simp.schema.yaml").arg(userDir));
        QDir(userDir + "/xiaobai_simp.schema.yaml").removeRecursively();

        // extraPatches 空键。
        InstallRequest badPatch = request;
        badPatch.enableSchema = false;
        badPatch.extraPatches.append(RimePatchEntry(QString(), QStringLiteral("1")));
        T9_CHECK(ctx, !service.preflight(badPatch, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("合并 %1/default.custom.yaml 失败：extraPatches 中存在空键").arg(userDir));

        // 未检测到框架。
        const QString rootNoFcitx = testRoot(QStringLiteral("t9_install_nofcitx"));
        QProcessEnvironment noFcitxEnv = baseEnv(rootNoFcitx, rootNoFcitx + "/sysroot");
        noFcitxEnv.insert(QStringLiteral("PATH"), rootNoFcitx + "/empty-bin");
        noFcitxEnv.insert(QStringLiteral("XDG_DATA_DIRS"), QStringLiteral("/usr/share"));
        const InstallService noFcitxService{XdgPaths(noFcitxEnv)};
        InstallRequest unknown;
        unknown.sourceRimeDir = f.src;
        T9_CHECK(ctx, !noFcitxService.preflight(unknown, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未指定或无法自动检测 fcitx 框架（请显式选择 fcitx5 或 fcitx4）"));

        // 缺共享 Rime 数据目录（部署时）。
        Fixture noShared = makeFixture(QStringLiteral("t9_install_noshared"));
        QDir(noShared.sysroot + "/usr/share/rime-data").removeRecursively();
        writePayload(noShared.src);
        const InstallService noSharedService(XdgPaths(noShared.env));
        InstallRequest deploy = request;
        deploy.sourceRimeDir = noShared.src;
        deploy.deployRime = true;
        deploy.deployerPath = noShared.bin + "/rime_deployer";
        T9_CHECK(ctx, !noSharedService.preflight(deploy, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法部署 Rime：未找到 Rime 共享数据目录（/usr/share/rime-data）"));

        // 无 runner 的直接调用。
        const InstallResult noRunner = noSharedService.installWithRunner(InstallRequest(), ProcessRunner());
        T9_CHECK(ctx, !noRunner.ok);
        T9_CHECK_EQ(ctx, noRunner.error, QStringLiteral("未提供命令执行器"));
    }

    // ---------- uninstall 错误路径 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_uninstall_err"));
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);

        // 空状态卸载。
        const UninstallResult empty = service.uninstall(QString(), false, false);
        T9_CHECK(ctx, empty.ok);
        T9_CHECK_EQ(ctx, empty.transactionsRestored, 0);
        T9_CHECK_CONTAINS(ctx, empty.warnings.join(QStringLiteral("\n")), QStringLiteral("没有可恢复的安装事务"));

        // 不存在的事务 id。
        const UninstallResult missing = service.uninstall(QStringLiteral("no-such-tx"), false, false);
        T9_CHECK(ctx, !missing.ok);
        T9_CHECK_EQ(ctx, missing.error, QStringLiteral("未找到事务：no-such-tx"));

        // 非安装标签的事务不能被卸载。
        FileTransaction other(paths, QStringLiteral("other-tool"));
        QString txError;
        T9_CHECK(ctx, other.begin(&txError));
        T9_CHECK(ctx, other.writeFile(userDir + "/other.yaml", QByteArray("x\n"), -1, &txError));
        T9_CHECK(ctx, other.commit(&txError));
        const UninstallResult wrongLabel = service.uninstall(other.id(), false, false);
        T9_CHECK(ctx, !wrongLabel.ok);
        T9_CHECK_EQ(ctx, wrongLabel.error,
                    QStringLiteral("事务 %1 不属于安装事务（label=other-tool）").arg(other.id()));
        T9_CHECK(ctx, QFileInfo::exists(userDir + "/other.yaml"));
    }

    // ---------- 真实调用链（不注入 runner）：fake rime_deployer 成功/失败 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_real"));
        writePayload(f.src);
        const InstallService service(XdgPaths(f.env));
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = true;
        request.reloadFcitx = false;
        request.deployerPath = f.bin + "/rime_deployer";

        const InstallResult ok = service.install(request);
        T9_CHECK(ctx, ok.ok);
        T9_CHECK(ctx, ok.deployed);
        T9_CHECK(ctx, ok.error.isEmpty());
        T9_CHECK_CONTAINS(ctx, readFile(f.root + "/deploy.log"),
                          QStringLiteral("--build %1 %2/usr/share/rime-data")
                              .arg(userDir, f.sysroot).toUtf8());

        // 部署失败：真实脚本退出 3，安装回滚。
        const Fixture f2 = makeFixture(QStringLiteral("t9_install_real_fail"));
        writePayload(f2.src);
        writeFile(f2.root + "/deploy-fail", "1\n");
        const InstallService service2(XdgPaths(f2.env));
        InstallRequest req2 = request;
        req2.sourceRimeDir = f2.src;
        req2.deployerPath = f2.bin + "/rime_deployer";
        const InstallResult failed = service2.install(req2);
        T9_CHECK(ctx, !failed.ok);
        T9_CHECK(ctx, failed.rolledBack);
        T9_CHECK_CONTAINS(ctx, failed.error, QStringLiteral("Rime 部署失败：rime_deployer 部署失败（退出码 3）：deploy boom"));
        T9_CHECK(ctx, !QFileInfo::exists(userDirFor(f2, FcitxFramework::Fcitx5) + "/xiaobai_simp.schema.yaml"));
    }

    // ---------- F-C03 残余：安装器按 librime 版本适配用户 schema 模板 ----------
    {
        const QByteArray tenSequence =
                "schema:\n"
                "  schema_id: xiaobai_simp\n"
                "key_binder:\n"
                "  bindings:\n"
                "    - {accept: 1, send: KP_1, when: has_menu}\n"
                "    - {accept: 1, send_sequence: \"{1}{Return}\", when: always}\n"
                "    - {accept: 2, send_sequence: \"{2}{Return}\", when: always}\n"
                "    - {accept: 3, send_sequence: \"{3}{Return}\", when: always}\n"
                "    - {accept: 4, send_sequence: \"{4}{Return}\", when: always}\n"
                "    - {accept: 5, send_sequence: \"{5}{Return}\", when: always}\n"
                "    - {accept: 6, send_sequence: \"{6}{Return}\", when: always}\n"
                "    - {accept: 7, send_sequence: \"{7}{Return}\", when: always}\n"
                "    - {accept: 8, send_sequence: \"{8}{Return}\", when: always}\n"
                "    - {accept: 9, send_sequence: \"{9}{Return}\", when: always}\n"
                "    - {accept: 0, send_sequence: \"{0}{Return}\", when: always}\n";

        auto installWithLibrime = [&](const QString &name, const QString &librimeVersion) {
            Fixture f = makeFixture(name);
            writePayload(f.src, tenSequence);
            // EnvironmentProbe 从 T9_SYSROOT 映射目录下 librime.so.1 的文件名读取版本
            // （优先多架构目录 /usr/lib/x86_64-linux-gnu）。
            const QString libDir = f.sysroot + "/usr/lib/x86_64-linux-gnu";
            QDir().mkpath(libDir);
            writeFile(libDir + "/librime.so." + librimeVersion, "stub\n");
            QFile::remove(libDir + "/librime.so.1");
            if (!QFile::link("librime.so." + librimeVersion, libDir + "/librime.so.1")) {
                return QPair<Fixture, InstallResult>(f, InstallResult());
            }
            const InstallService service(XdgPaths(f.env));
            InstallRequest request;
            request.sourceRimeDir = f.src;
            request.framework = FcitxFramework::Fcitx5;
            request.deployRime = false;
            request.reloadFcitx = false;
            return QPair<Fixture, InstallResult>(f, service.install(request));
        };

        const auto old = installWithLibrime(QStringLiteral("t9_install_fc03_old"), QStringLiteral("1.4.0"));
        const QString oldUserDir = userDirFor(old.first, FcitxFramework::Fcitx5);
        const QByteArray installedOld = readFile(oldUserDir + "/xiaobai_simp.schema.yaml");
        // 源模板 writePayload 使用 0644；安装后目标必须与之逐位一致，且 owner 可读写。
        // 旧实现误将 QFileInfo::permissions() 的 QFlags 数值 & 0777 当作 POSIX mode，
        // 会写成 0104（owner 无读无写），root 下可绕过权限但此断言会直接暴露。
        const int sourceMode = fileMode(old.first.src + "/xiaobai_simp.schema.yaml");
        T9_CHECK_EQ(ctx, sourceMode, 0644);
        T9_CHECK(ctx, (sourceMode & 0600) == 0600);
        T9_CHECK_EQ(ctx, fileMode(oldUserDir + "/xiaobai_simp.schema.yaml"), sourceMode);
        T9_CHECK(ctx, !installedOld.isEmpty());
        T9_CHECK(ctx, old.second.ok);
        T9_CHECK_NOT_CONTAINS(ctx, installedOld, QByteArray("send_sequence"));
        for (int n = 1; n <= 9; ++n) {
            T9_CHECK_CONTAINS(ctx, installedOld,
                              QStringLiteral("- {accept: %1, send: KP_%1, when: always}").arg(n).toUtf8());
        }
        T9_CHECK_CONTAINS(ctx, installedOld, QByteArray("- {accept: 0, send: 0, when: always}"));
        QByteArray expectedAdapted = tenSequence;
        for (int n = 1; n <= 9; ++n) {
            expectedAdapted.replace(
                    QStringLiteral("- {accept: %1, send_sequence: \"{%1}{Return}\", when: always}").arg(n).toUtf8(),
                    QStringLiteral("- {accept: %1, send: KP_%1, when: always}").arg(n).toUtf8());
        }
        expectedAdapted.replace(
                QByteArray("- {accept: 0, send_sequence: \"{0}{Return}\", when: always}"),
                QByteArray("- {accept: 0, send: 0, when: always}"));
        T9_CHECK_EQ(ctx, installedOld, expectedAdapted);
        T9_CHECK(ctx, old.second.writtenPaths.contains(oldUserDir + "/xiaobai_simp.schema.yaml"));
        T9_CHECK_EQ(ctx, readFile(oldUserDir + "/xiaobai_simp.dict.yaml"),
                    QByteArray("config_version: '1'\n"));
        T9_CHECK_EQ(ctx, readFile(old.first.src + "/xiaobai_simp.schema.yaml"), tenSequence);
        T9_CHECK_EQ(ctx, readFile(old.first.sysroot + "/usr/share/rime-data/default.yaml"),
                    QByteArray("schema_list: []\n"));

        const auto modern = installWithLibrime(QStringLiteral("t9_install_fc03_new"), QStringLiteral("1.17.0"));
        const QString modernUserDir = userDirFor(modern.first, FcitxFramework::Fcitx5);
        T9_CHECK(ctx, modern.second.ok);
        T9_CHECK_EQ(ctx, readFile(modernUserDir + "/xiaobai_simp.schema.yaml"), tenSequence);
        T9_CHECK_EQ(ctx, fileMode(modernUserDir + "/xiaobai_simp.schema.yaml"), sourceMode);

        const auto unknown = installWithLibrime(QStringLiteral("t9_install_fc03_empty"), QStringLiteral("9"));
        const QString unknownUserDir = userDirFor(unknown.first, FcitxFramework::Fcitx5);
        T9_CHECK(ctx, unknown.second.ok);
        T9_CHECK_EQ(ctx, readFile(unknownUserDir + "/xiaobai_simp.schema.yaml"), expectedAdapted);
        T9_CHECK_EQ(ctx, fileMode(unknownUserDir + "/xiaobai_simp.schema.yaml"), sourceMode);

        // 后续部署失败时事务回滚须恢复用户目录原 schema（适配写入计入 writtenPaths）。
        {
            Fixture f = makeFixture(QStringLiteral("t9_install_fc03_rollback"));
            writePayload(f.src, tenSequence);
            const QString libDir = f.sysroot + "/usr/lib/x86_64-linux-gnu";
            QDir().mkpath(libDir);
            writeFile(libDir + "/librime.so.1.4.0", "stub\n");
            QFile::remove(libDir + "/librime.so.1");
            QFile::link("librime.so.1.4.0", libDir + "/librime.so.1");
            const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
            const QByteArray existingSchema("schema:\n  schema_id: xiaobai_simp\n  version: old\n");
            writeFile(userDir + "/xiaobai_simp.schema.yaml", existingSchema);
            QFile::setPermissions(userDir + "/xiaobai_simp.schema.yaml",
                                  QFileDevice::Permissions(QFileDevice::ReadOwner | QFileDevice::ReadGroup
                                                           | QFileDevice::ReadOther));
            T9_CHECK_EQ(ctx, fileMode(userDir + "/xiaobai_simp.schema.yaml"), 0444);
            InstallRequest request;
            request.sourceRimeDir = f.src;
            request.framework = FcitxFramework::Fcitx5;
            request.force = true;
            request.deployRime = true;
            request.reloadFcitx = false;
            request.deployerPath = f.bin + "/rime_deployer";
            writeFile(f.root + "/deploy-fail", "1\n");
            const InstallService service(XdgPaths(f.env));
            const InstallResult result = service.install(request);
            T9_CHECK(ctx, !result.ok);
            T9_CHECK(ctx, result.rolledBack);
            T9_CHECK_CONTAINS(ctx, result.error, QStringLiteral("Rime 部署失败"));
            T9_CHECK_EQ(ctx, readFile(userDir + "/xiaobai_simp.schema.yaml"), existingSchema);
            T9_CHECK_EQ(ctx, fileMode(userDir + "/xiaobai_simp.schema.yaml"), 0444);
        }

        // 既有只读目标（0444）成功覆盖适配后须保持原 mode 0444，且回滚也恢复 0444。
        {
            Fixture f = makeFixture(QStringLiteral("t9_install_fc03_readonly"));
            writePayload(f.src, tenSequence);
            const QString libDir = f.sysroot + "/usr/lib/x86_64-linux-gnu";
            QDir().mkpath(libDir);
            writeFile(libDir + "/librime.so.1.4.0", "stub\n");
            QFile::remove(libDir + "/librime.so.1");
            QFile::link("librime.so.1.4.0", libDir + "/librime.so.1");
            const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
            const QByteArray existingSchema("schema:\n  schema_id: xiaobai_simp\n  version: ro\n");
            const QString schemaPath = userDir + "/xiaobai_simp.schema.yaml";
            writeFile(schemaPath, existingSchema, 0444);
            writeFile(schemaPath, existingSchema);
            QFile::setPermissions(schemaPath,
                                  QFileDevice::Permissions(QFileDevice::ReadOwner | QFileDevice::ReadGroup
                                                           | QFileDevice::ReadOther));
            T9_CHECK_EQ(ctx, fileMode(schemaPath), 0444);
            InstallRequest request;
            request.sourceRimeDir = f.src;
            request.framework = FcitxFramework::Fcitx5;
            request.force = true;
            request.deployRime = false;
            request.reloadFcitx = false;
            const InstallService service(XdgPaths(f.env));
            const InstallResult result = service.install(request);
            T9_CHECK(ctx, result.ok);
            T9_CHECK(ctx, result.error.isEmpty());
            T9_CHECK_EQ(ctx, readFile(schemaPath), expectedAdapted);
            T9_CHECK_EQ(ctx, fileMode(schemaPath), 0444);

            // 事务回滚也应把 0444 内容和权限逐位恢复。
            const QString txId = result.transactionId;
            const RestoreResult restored = FileTransaction::restore(txId, XdgPaths(f.env));
            T9_CHECK(ctx, restored.ok);
            T9_CHECK_EQ(ctx, readFile(schemaPath), existingSchema);
            // 恢复后若文件为只读，下一次恢复/重写前须能临时放开写权限；
            // 这里验证文件确实具备写权限（幂等恢复的前置条件）。
            T9_CHECK(ctx, (fileMode(schemaPath) & 0200) != 0);
        }
    }

    // ---------- 用户快捷短语词库：仅缺失时从模板创建，升级/force 不覆盖用户内容 ----------
    {
        Fixture f = makeFixture(QStringLiteral("t9_install_quick_phrase_preserve"));
        writePayload(f.src);
        writeFile(f.src + "/manifest.json",
                  "{\n"
                  "  \"name\": \"Test T9 Scheme\",\n"
                  "  \"version\": \"0.1.0\",\n"
                  "  \"schema\": \"xiaobai_simp\",\n"
                  "  \"files\": [\n"
                  "    \"xiaobai_simp.schema.yaml\",\n"
                  "    \"xiaobai_simp.dict.yaml\",\n"
                  "    \"dicts/xiaobai_quick_phrase.dict.yaml\"\n"
                  "  ]\n"
                  "}\n");
        const QByteArray templateDict("---\nname: xiaobai_quick_phrase\nsort: original\n...\n#quick phrase\n");
        writeFile(f.src + "/dicts/xiaobai_quick_phrase.dict.yaml", templateDict);
        const XdgPaths paths(f.env);
        const InstallService service(paths);
        const QString userDir = userDirFor(f, FcitxFramework::Fcitx5);
        const QString quickPath = userDir + "/dicts/xiaobai_quick_phrase.dict.yaml";

        InstallRequest request;
        request.sourceRimeDir = f.src;
        request.framework = FcitxFramework::Fcitx5;
        request.deployRime = false;
        request.reloadFcitx = false;

        const InstallResult first = service.install(request);
        T9_CHECK(ctx, first.ok);
        T9_CHECK_EQ(ctx, readFile(quickPath), templateDict);

        const QByteArray userDict("---\nname: xiaobai_quick_phrase\nsort: original\n...\n#quick phrase\n我的短语\t7661\n");
        writeFile(quickPath, userDict);
        request.force = true;
        QStringList plan;
        QString error;
        T9_CHECK(ctx, service.preflight(request, &plan, &error));
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_CONTAINS(ctx, plan.join(QStringLiteral("\n")),
                          QStringLiteral("保留已有用户快捷短语词库：%1").arg(quickPath));

        request.force = true;
        const InstallResult upgraded = service.install(request);
        T9_CHECK(ctx, upgraded.ok);
        T9_CHECK_CONTAINS(ctx, upgraded.warnings.join(QStringLiteral("\n")),
                          QStringLiteral("已保留用户快捷短语词库：%1").arg(quickPath));
        T9_CHECK_EQ(ctx, readFile(quickPath), userDict);
    }

    return finish(ctx, "tst_install_service");
}
