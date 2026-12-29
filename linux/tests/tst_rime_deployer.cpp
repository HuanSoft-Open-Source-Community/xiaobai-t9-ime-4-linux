// SPDX-License-Identifier: GPL-3.0-or-later
// RimeDeployer 单元测试：可执行文件解析、构建命令、参数校验与注入执行器。
#include "test_support.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QThread>
#include <atomic>
#include <thread>

#include "t9linux/rime_deployer.h"

using namespace t9;
using namespace t9test;

namespace {

QString makeShared(const QString &root, const QString &name, const QString &sysroot)
{
    const QString dir = (sysroot.isEmpty() ? root : sysroot) + "/usr/share/rime-data";
    QDir().mkpath(dir);
    writeFile(dir + "/default.yaml", "schema_list:\n  - schema: pinyin\n");
    Q_UNUSED(name);
    return dir;
}

} // namespace

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("tst_rime_deployer"));
    const QProcessEnvironment base = baseEnv(root, root);
    const QString fakeDeployer = root + "/bin/rime_deployer";
    writeScript(fakeDeployer, "#!/bin/sh\necho \"args:$*\"\nexit 0\n");

    QProcessEnvironment env = base;
    env.insert(QStringLiteral("PATH"), root + "/bin:/usr/bin:/bin");
    const XdgPaths paths(env);

    // ---------- resolveDeployer ----------
    {
        T9_CHECK_EQ(ctx, RimeDeployer::resolveDeployer(env), fakeDeployer);

        // 空 PATH 且 sysroot 内无额外候选时返回空。
        QProcessEnvironment emptyEnv = base;
        emptyEnv.insert(QStringLiteral("PATH"), root + "/empty-bin");
        emptyEnv.insert(QStringLiteral("T9_SYSROOT"), root + "/sysroot-empty");
        T9_CHECK_EQ(ctx, RimeDeployer::resolveDeployer(emptyEnv), QString());

        // sysroot 中的候选位置也可发现。
        const QString alt = root + "/sysroot-alt/usr/lib/rime/rime_deployer";
        writeScript(alt, "#!/bin/sh\nexit 0\n");
        QProcessEnvironment altEnv = base;
        altEnv.insert(QStringLiteral("PATH"), root + "/empty-bin");
        altEnv.insert(QStringLiteral("T9_SYSROOT"), root + "/sysroot-alt");
        T9_CHECK_EQ(ctx, RimeDeployer::resolveDeployer(altEnv), alt);
    }

    // ---------- 共享目录探测 ----------
    {
        const QString shared = makeShared(root, QString(), QString());
        T9_CHECK_EQ(ctx, RimeDeployer::detectSharedDataDir(paths), shared);
        const QStringList dirs = RimeDeployer::sharedDataDirs(paths);
        T9_CHECK(ctx, dirs.contains(shared));

        QProcessEnvironment noData = base;
        noData.insert(QStringLiteral("XDG_DATA_DIRS"), root + "/no-such-share");
        T9_CHECK_EQ(ctx, RimeDeployer::detectSharedDataDir(XdgPaths(noData)), QString());
        T9_CHECK_EQ(ctx, RimeDeployer::sharedDataDirs(XdgPaths(noData)).size(), 0);
    }

    // ---------- buildBuildCommand 参数校验 ----------
    {
        const QString userDir = root + "/rime-user";
        T9_CHECK(ctx, QDir().mkpath(userDir));
        const QString shared = makeShared(root, QString(), QString());
        const QString staging = root + "/staging";
        T9_CHECK(ctx, QDir().mkpath(staging));

        QString error;
        RimeDeployRequest req;
        req.userDataDir = userDir;
        req.sharedDataDir = shared;
        req.deployerPath = fakeDeployer;
        Command cmd = RimeDeployer::buildBuildCommand(req, env, &error);
        T9_CHECK(ctx, cmd.isValid());
        T9_CHECK_EQ(ctx, error, QString());
        T9_CHECK_EQ(ctx, cmd.program, fakeDeployer);
        T9_CHECK_EQ(ctx, cmd.arguments.join(QLatin1Char('|')),
                    QStringLiteral("--build|%1|%2").arg(userDir, shared));
        T9_CHECK_EQ(ctx, cmd.workingDirectory, QString());

        req.stagingDir = staging;
        cmd = RimeDeployer::buildBuildCommand(req, env, &error);
        T9_CHECK(ctx, cmd.isValid());
        T9_CHECK_EQ(ctx, cmd.arguments.size(), 4);
        T9_CHECK_EQ(ctx, cmd.arguments.at(3), staging);

        // 未显式指定 deployer 与 shared 时自动探测。
        RimeDeployRequest autoReq;
        autoReq.userDataDir = userDir;
        cmd = RimeDeployer::buildBuildCommand(autoReq, env, &error);
        T9_CHECK(ctx, cmd.isValid());
        T9_CHECK_EQ(ctx, cmd.program, fakeDeployer);
        T9_CHECK_EQ(ctx, cmd.arguments.at(2), shared);

        error.clear();
        RimeDeployRequest bad;
        bad.userDataDir = QStringLiteral("relative/user");
        bad.sharedDataDir = shared;
        bad.deployerPath = fakeDeployer;
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(bad, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("绝对路径"));

        error.clear();
        bad.userDataDir = userDir + "/../rime-user";
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(bad, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral(".."));

        error.clear();
        bad.userDataDir = QString();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(bad, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("路径不能为空"));

        error.clear();
        bad.userDataDir = root + "/file-as-user";
        T9_CHECK(ctx, writeFile(bad.userDataDir, "not a dir\n"));
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(bad, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不是目录"));

        error.clear();
        RimeDeployRequest badShared;
        badShared.userDataDir = userDir;
        badShared.sharedDataDir = root + "/no-shared";
        badShared.deployerPath = fakeDeployer;
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(badShared, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("共享数据目录不存在"));

        const QString emptyShared = root + "/empty-shared";
        T9_CHECK(ctx, QDir().mkpath(emptyShared));
        badShared.sharedDataDir = emptyShared;
        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(badShared, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("缺少 default.yaml"));

        RimeDeployRequest badStaging;
        badStaging.userDataDir = userDir;
        badStaging.sharedDataDir = shared;
        badStaging.stagingDir = shared + "/inside";
        badStaging.deployerPath = fakeDeployer;
        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(badStaging, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("重叠"));

        RimeDeployRequest badDeployer;
        badDeployer.userDataDir = userDir;
        badDeployer.sharedDataDir = shared;
        badDeployer.deployerPath = root + "/bin/nope";
        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(badDeployer, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不可执行"));

        QProcessEnvironment emptyEnv = base;
        emptyEnv.insert(QStringLiteral("PATH"), root + "/empty-bin");
        emptyEnv.insert(QStringLiteral("T9_SYSROOT"), root + "/sysroot-empty");
        RimeDeployRequest noDeployer;
        noDeployer.userDataDir = userDir;
        noDeployer.sharedDataDir = shared;
        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(noDeployer, emptyEnv, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 rime_deployer"));

        // 用户目录落在共享目录内被拒绝。
        RimeDeployRequest inside;
        inside.userDataDir = shared + "/user";
        inside.sharedDataDir = shared;
        inside.deployerPath = fakeDeployer;
        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(inside, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不能位于共享数据目录内"));

        // 空 shared 且探测不到共享目录时的明确错误。
        error.clear();
        RimeDeployRequest noShared;
        noShared.userDataDir = userDir;
        noShared.deployerPath = fakeDeployer;
        QProcessEnvironment noData = env;
        noData.insert(QStringLiteral("T9_SYSROOT"), root + "/sysroot-empty");
        noData.insert(QStringLiteral("XDG_DATA_DIRS"), QStringLiteral("/usr/share"));
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(noShared, noData, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 Rime 共享数据目录"));

        // 用户目录在受保护的系统共享目录之内。
        const QString sysroot = root + "/sysroot";
        T9_CHECK(ctx, QDir().mkpath(sysroot));
        const QString sysShared = sysroot + "/usr/share/rime-data";
        T9_CHECK(ctx, QDir().mkpath(sysShared));
        T9_CHECK(ctx, writeFile(sysShared + "/default.yaml", "schema_list: []\n"));
        QProcessEnvironment sysEnv = base;
        sysEnv.insert(QStringLiteral("T9_SYSROOT"), sysroot);
        RimeDeployRequest protectedReq;
        protectedReq.userDataDir = sysShared + "/user";
        protectedReq.deployerPath = fakeDeployer;
        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildBuildCommand(protectedReq, sysEnv, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不能位于共享数据目录内"));
    }

    // ---------- buildAddSchemaCommand ----------
    {
        const QString userDir = root + "/rime-user";
        QString error;
        Command cmd = RimeDeployer::buildAddSchemaCommand(
                userDir, QStringList() << QStringLiteral("xiaobai_simp") << QStringLiteral("latin")
                                       << QStringLiteral("xiaobai_simp"),
                fakeDeployer, env, &error);
        T9_CHECK(ctx, cmd.isValid());
        T9_CHECK_EQ(ctx, cmd.program, fakeDeployer);
        T9_CHECK_EQ(ctx, cmd.arguments.join(QLatin1Char('|')),
                    QStringLiteral("--add-schema|xiaobai_simp|latin"));
        T9_CHECK_EQ(ctx, cmd.workingDirectory, userDir);

        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildAddSchemaCommand(
                         root + "/missing-user", QStringList() << QStringLiteral("latin"),
                         fakeDeployer, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("用户目录不存在"));

        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildAddSchemaCommand(
                         userDir, QStringList(), fakeDeployer, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("至少需要一个 schema"));

        error.clear();
        T9_CHECK(ctx, !RimeDeployer::buildAddSchemaCommand(
                         userDir, QStringList() << QStringLiteral("bad id"), fakeDeployer, env, &error).isValid());
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("schema 标识不合法"));
    }

    // ---------- deployWithRunner ----------
    {
        const QString userDir = root + "/rime-user";
        const QString shared = makeShared(root, QString(), QString());
        RimeDeployRequest req;
        req.userDataDir = userDir;
        req.sharedDataDir = shared;
        req.deployerPath = fakeDeployer;

        Command captured;
        int capturedTimeout = 0;
        const RimeDeployResult ok = RimeDeployer::deployWithRunner(
                req,
                [&](const Command &command, int timeoutMs) {
                    captured = command;
                    capturedTimeout = timeoutMs;
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardOutput = "deployed\n";
                    pr.standardError = "warning text\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, ok.attempted);
        T9_CHECK(ctx, ok.success);
        T9_CHECK_EQ(ctx, ok.error, QString());
        T9_CHECK_EQ(ctx, ok.userDataDir, userDir);
        T9_CHECK_EQ(ctx, ok.sharedDataDir, shared);
        T9_CHECK_EQ(ctx, captured.program, fakeDeployer);
        T9_CHECK_EQ(ctx, captured.arguments.at(0), QStringLiteral("--build"));
        T9_CHECK_EQ(ctx, capturedTimeout, 180000);
        T9_CHECK_CONTAINS(ctx, ok.commandDisplay, QStringLiteral("rime_deployer"));
        T9_CHECK_EQ(ctx, ok.warnings.size(), 1);
        T9_CHECK_CONTAINS(ctx, ok.warnings.first(), QStringLiteral("warning text"));

        req.timeoutMs = 1234;
        const RimeDeployResult failed = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 3;
                    pr.standardError = "parse error\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, failed.attempted);
        T9_CHECK(ctx, !failed.success);
        T9_CHECK_CONTAINS(ctx, failed.error, QStringLiteral("退出码 3"));
        T9_CHECK_CONTAINS(ctx, failed.error, QStringLiteral("parse error"));

        const RimeDeployResult timeout = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int t) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.timedOut = true;
                    pr.errorString = QStringLiteral("命令执行超时（%1 ms）").arg(t);
                    return pr;
                },
                env);
        T9_CHECK(ctx, timeout.attempted);
        T9_CHECK(ctx, !timeout.success);
        T9_CHECK_CONTAINS(ctx, timeout.error, QStringLiteral("部署超时（1234 ms）"));

        const RimeDeployResult notStarted = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = false;
                    pr.errorString = QStringLiteral("无法启动命令：boom");
                    return pr;
                },
                env);
        T9_CHECK(ctx, notStarted.attempted);
        T9_CHECK(ctx, !notStarted.success);
        T9_CHECK_CONTAINS(ctx, notStarted.error, QStringLiteral("无法启动 rime_deployer"));

        RimeDeployRequest badReq = req;
        badReq.userDataDir = QStringLiteral("relative");
        const RimeDeployResult invalid = RimeDeployer::deployWithRunner(
                badReq, [](const Command &, int) { return ProcessResult(); }, env);
        T9_CHECK(ctx, !invalid.attempted);
        T9_CHECK(ctx, !invalid.success);
        T9_CHECK_CONTAINS(ctx, invalid.error, QStringLiteral("绝对路径"));
        T9_CHECK_EQ(ctx, invalid.commandDisplay, QString());

        const RimeDeployResult noRunner = RimeDeployer::deployWithRunner(req, ProcessRunner(), env);
        T9_CHECK(ctx, !noRunner.attempted);
        T9_CHECK_CONTAINS(ctx, noRunner.error, QStringLiteral("未提供命令执行器"));
    }

    // ---------- 真实执行假 deployer ----------
    {
        const QString userDir = root + "/rime-user";
        const QString shared = makeShared(root, QString(), QString());
        RimeDeployRequest req;
        req.userDataDir = userDir;
        req.sharedDataDir = shared;
        req.deployerPath = fakeDeployer;
        const RimeDeployResult real = RimeDeployer::deploy(req, env);
        T9_CHECK(ctx, real.attempted);
        T9_CHECK(ctx, real.success);
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(real.process.standardOutput),
                          QStringLiteral("--build %1 %2").arg(userDir, shared));

        const QString failing = root + "/bin/rime_deployer_fail";
        writeScript(failing, "#!/bin/sh\necho failing-stderr >&2\nexit 4\n");
        req.deployerPath = failing;
        const RimeDeployResult r2 = RimeDeployer::deploy(req, env);
        T9_CHECK(ctx, r2.attempted);
        T9_CHECK(ctx, !r2.success);
        T9_CHECK_CONTAINS(ctx, r2.error, QStringLiteral("退出码 4"));
        T9_CHECK_CONTAINS(ctx, r2.error, QStringLiteral("failing-stderr"));
    }

    // ---------- 日志分类：非致命告警 vs 真实失败 ----------
    {
        const QString userDir = root + "/rime-user";
        const QString shared = makeShared(root, QString(), QString());
        RimeDeployRequest req;
        req.userDataDir = userDir;
        req.sharedDataDir = shared;
        req.deployerPath = fakeDeployer;

        // 真实日志形态：E 级 Encode failure、W 级 Encode failure、duplicate word definition 都是非致命。
        const QString nonFatalLog =
                "E20261221 15:21:16.461196 98931 entry_collector.cc:139] Encode failure: '3D龙'.\n"
                "W20261221 15:21:18.323817 97966 entry_collector.cc:151] Encode failure: 'Ｘ戰警'.\n"
                "W20261221 15:21:14.236342 98931 entry_collector.cc:212] duplicate word definition 'to': [to].\n"
                "W20261221 15:21:14.236429 98931 entry_collector.cc:212] duplicate word definition 'that': [that].\n"
                "W20261221 15:21:14.237000 98931 config_data.cc:70] nonexistent config file 'grammar.yaml'.\n"
                "I20261221 15:21:25.423944 98931 deployment_tasks.cc:247] finished updating schemas: 9 success, 0 failure.\n";
        const RimeDeployResult nonFatal = RimeDeployer::deployWithRunner(
                req,
                [&nonFatalLog](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardError = nonFatalLog.toUtf8();
                    return pr;
                },
                env);
        T9_CHECK(ctx, nonFatal.success);
        T9_CHECK_EQ(ctx, nonFatal.encodeFailureCount, 2);
        T9_CHECK_EQ(ctx, nonFatal.duplicateWordCount, 2);
        T9_CHECK_EQ(ctx, nonFatal.nonFatalCount, 4);
        T9_CHECK_EQ(ctx, nonFatal.schemaSuccess, 9);
        T9_CHECK_EQ(ctx, nonFatal.schemaFailure, 0);
        T9_CHECK_EQ(ctx, nonFatal.deploySummary, QStringLiteral("9 success, 0 failure"));
        T9_CHECK(ctx, nonFatal.fatalLogMessages.isEmpty());
        T9_CHECK_EQ(ctx, nonFatal.nonFatalMessages.size(), 2);
        T9_CHECK_CONTAINS(ctx, nonFatal.nonFatalMessages.join(QLatin1Char('\n')),
                          QStringLiteral("duplicate word definition × 2"));
        T9_CHECK_CONTAINS(ctx, nonFatal.nonFatalMessages.join(QLatin1Char('\n')),
                          QStringLiteral("Encode failure × 2"));
        T9_CHECK_EQ(ctx, nonFatal.warnings.size(), 2);

        // 退出码 0 但汇总 failure > 0：判为真实失败。
        const RimeDeployResult summaryFailed = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardError =
                            "I20261221 15:21:25.423944 98931 deployment_tasks.cc:247] "
                            "finished updating schemas: 8 success, 1 failure.\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, !summaryFailed.success);
        T9_CHECK_EQ(ctx, summaryFailed.schemaFailure, 1);
        T9_CHECK_CONTAINS(ctx, summaryFailed.error, QStringLiteral("日志报告部署失败"));
        T9_CHECK_CONTAINS(ctx, summaryFailed.error, QStringLiteral("8 success, 1 failure"));

        // 退出码 0 但有非 Encode failure 的 E 级日志：判为真实失败。
        const RimeDeployResult errorLine = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardError =
                            "E20261221 15:21:16.461196 98931 schema.cc:99] failed to load schema xiaobai_simp.\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, !errorLine.success);
        T9_CHECK_EQ(ctx, errorLine.fatalLogMessages.size(), 1);
        T9_CHECK_CONTAINS(ctx, errorLine.error, QStringLiteral("failed to load schema xiaobai_simp"));

        // 退出码非 0 仍保持失败语义，并保留日志分类信息。
        const RimeDeployResult exitFailed = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 7;
                    pr.standardError = "boom\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, !exitFailed.success);
        T9_CHECK_CONTAINS(ctx, exitFailed.error, QStringLiteral("退出码 7"));

        // 无汇总行（旧版本 deployer）且无错误行：退出码 0 即成功。
        const RimeDeployResult noSummary = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardOutput = "done\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, noSummary.success);
        T9_CHECK_EQ(ctx, noSummary.schemaFailure, -1);
        T9_CHECK(ctx, noSummary.nonFatalMessages.isEmpty());
    }

    // ---------- F-C02：引擎侧 UserDB/恢复任务 E 行不得被判成成功 ----------
    {
        const QString userDir = root + "/user-engine-e";
        QDir().mkpath(userDir);
        const QString shared = root + "/usr/share/rime-data";
        RimeDeployRequest req;
        req.userDataDir = userDir;
        req.sharedDataDir = shared;
        req.deployerPath = fakeDeployer;

        // 纯工具成功（exit 0 + "10 success, 0 failure"，无引擎 E 行）必须 success=true。
        const RimeDeployResult pureTool = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardError =
                            "I20261222 22:44:09.123456 1000 deployment_tasks.cc:247] "
                            "finished updating schemas: 10 success, 0 failure.\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, pureTool.success);
        T9_CHECK_EQ(ctx, pureTool.engineUserDbFailureCount, 0);

        // 同一输出叠加引擎 E 行：必须 success=false，并给出用户词库被占用提示。
        const RimeDeployResult engineFailed = RimeDeployer::deployWithRunner(
                req,
                [](const Command &, int) {
                    ProcessResult pr;
                    pr.started = true;
                    pr.exitCode = 0;
                    pr.standardError =
                            "I20261222 22:44:09.123456 1000 deployment_tasks.cc:247] "
                            "finished updating schemas: 10 success, 0 failure.\n"
                            "E20261222 22:44:09.234567 1000 user_db_recovery_task.cc:141] "
                            "db recovery failed for xiaobai_simp.userdb\n"
                            "E20261222 22:44:09.345678 1000 level_db.cc:318] "
                            "LOCK: Resource temporarily unavailable\n";
                    return pr;
                },
                env);
        T9_CHECK(ctx, !engineFailed.success);
        T9_CHECK(ctx, engineFailed.engineUserDbFailureCount >= 1);
        T9_CHECK_CONTAINS(ctx, engineFailed.error, QStringLiteral("用户词库被占用/重启 fcitx 后重试"));
    }

    // ---------- F-C01：DeployMutex 跨进程 / 跨线程 / 同进程多实例互斥 ----------
    {
        const QString lockPath = env.value(QStringLiteral("XDG_STATE_HOME"))
                                 + QStringLiteral("/t9linux/deploy.lock");
        T9_CHECK_EQ(ctx, DeployMutex::defaultLockFilePath(env), lockPath);
        T9_CHECK(ctx, DeployMutex::isLockContentionError(QStringLiteral("部署互斥锁 x 正在被其他部署占用，请稍后重试")));

        // 单实例重入 + 同进程不同实例嵌套：任一实例提前 unlock 不得释放其它实例的锁。
        DeployMutex outer(lockPath);
        QString err;
        T9_CHECK(ctx, outer.tryLock(0, &err));
        T9_CHECK(ctx, outer.isHeld());
        T9_CHECK(ctx, outer.tryLock(0, &err));
        DeployMutex inner(lockPath);
        T9_CHECK(ctx, !inner.tryLock(0, &err));
        T9_CHECK(ctx, DeployMutex::isLockContentionError(err));
        DeployMutex another(lockPath);
        T9_CHECK(ctx, !another.tryLock(0, &err));
        T9_CHECK(ctx, DeployMutex::isLockContentionError(err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("正在被其他部署占用，请稍后重试"));
        outer.unlock();
        T9_CHECK(ctx, outer.isHeld()); // 重入尚未全部释放
        outer.unlock();
        T9_CHECK(ctx, !outer.isHeld());
        T9_CHECK(ctx, another.tryLock(0, &err));
        another.unlock();

        // 同进程多实例不得提前解锁：guardA 持锁期间 guardB 竞争失败；
        // guardA 多次递归后 unlock 一次仍保持锁，直到全部递归释放后 probe 才可获得。
        DeployMutex guardA(lockPath), guardB(lockPath);
        T9_CHECK(ctx, guardA.tryLock(0, &err));
        T9_CHECK(ctx, guardA.tryLock(0, &err));
        T9_CHECK(ctx, !guardB.tryLock(0, &err));
        guardA.unlock();
        DeployMutex probe(lockPath);
        T9_CHECK(ctx, !probe.tryLock(0, &err));
        guardA.unlock();
        T9_CHECK(ctx, probe.tryLock(0, &err));
        probe.unlock();

        // 跨线程：两个线程分别使用独立 DeployMutex 实例竞争同一路径，持有期间严格互斥。
        const QString threadLock = root + QStringLiteral("/thread-deploy.lock");
        std::atomic<int> active{0};
        std::atomic<int> maxActive{0};
        std::atomic<int> contention{0};
        auto worker = [&]() {
            DeployMutex mutex(threadLock);
            QString localError;
            if (!mutex.tryLock(5000, &localError)) {
                ++contention;
                return;
            }
            const int now = ++active;
            int seen = maxActive.load();
            while (now > seen && !maxActive.compare_exchange_weak(seen, now)) {
            }
            QThread::msleep(60);
            --active;
            mutex.unlock();
        };
        std::thread t1(worker), t2(worker), t3(worker);
        t1.join();
        t2.join();
        t3.join();
        T9_CHECK_EQ(ctx, maxActive.load(), 1);

        // 跨进程：持有 DeployMutex 期间，完整 deploy+reload 窗口内另一进程必须被阻塞；
        // 释放后另一进程能立即获得锁（用真实 POSIX fcntl 锁子进程验证）。
        const QString procLock = root + QStringLiteral("/proc-deploy.lock");
        DeployMutex holder(procLock);
        T9_CHECK(ctx, holder.tryLock(0, &err));
        const QString childScript = root + QStringLiteral("/bin/lock-probe.sh");
        writeScript(childScript,
                    "#!/bin/sh\n"
                    "python3 -c '\n"
                    "import fcntl, os, struct, sys\n"
                    "fd=os.open(sys.argv[1], os.O_RDWR|os.O_CREAT, 0o644)\n"
                    "try:\n"
                    "    fcntl.fcntl(fd, fcntl.F_SETLK, struct.pack(\"hhqq\", fcntl.F_WRLCK, 0, 0, 0))\n"
                    "    print(\"ACQUIRED\")\n"
                    "except OSError:\n"
                    "    print(\"BLOCKED\")\n"
                    "os.close(fd)\n"
                    "' \"$1\"\n");
        const auto runProbe = [&]() -> QString {
            QProcess p;
            p.start(childScript, QStringList() << procLock);
            p.waitForFinished(10000);
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        };
        T9_CHECK_EQ(ctx, runProbe(), QStringLiteral("BLOCKED"));
        // 模拟 deploy + reload 完整窗口结束
        holder.unlock();
        T9_CHECK_EQ(ctx, runProbe(), QStringLiteral("ACQUIRED"));
    }

    return finish(ctx, "tst_rime_deployer");
}
