// SPDX-License-Identifier: GPL-3.0-or-later
// FcitxController 单元测试：框架目录、插件探测、命令构建、运行状态探测与真实执行。
#include "test_support.h"

#include <QDir>
#include <QFile>

#include "t9linux/fcitx_controller.h"

using namespace t9;
using namespace t9test;

namespace {

QByteArray fakeFcitx5Remote(const QString &root)
{
    // 模拟真实 fcitx5-remote --check 的两种输出：运行中可静默退出 0（部分版本/包装器），
    // 也可能输出状态 1；未运行时退出 1。所有调用记录到 remote.log。
    QString script = QStringLiteral(
        "log=%1\n"
        "echo \"$*\" >> \"$log\"\n"
        "case \"$1\" in\n"
        "  --check)\n"
        "    if [ -f %2 ]; then echo 1; exit 0; fi\n"
        "    if [ -f %3 ]; then echo weird-output; exit 0; fi\n"
        "    if [ -f %4 ]; then exit 0; fi\n"
        "    exit 1\n"
        "    ;;\n"
        "  -r)\n"
        "    if [ -f %4 ]; then echo \"fcitx5-remote:-r\"; exit 0; fi\n"
        "    exit 2\n"
        "    ;;\n"
        "  -s)\n"
        "    echo \"fcitx5-remote:-s $2\"\n"
        "    exit 0\n"
        "    ;;\n"
        "esac\n"
        "echo \"fcitx5-remote:$*\"\n"
        "exit 0\n")
        .arg(shellQuote(root + "/remote.log"),
             shellQuote(root + "/stdout-one"),
             shellQuote(root + "/weird-status"),
             shellQuote(root + "/running"));
    return script.toUtf8();
}

QByteArray fakeFcitx4Remote(const QString &root)
{
    QString script = QStringLiteral(
        "log=%1\n"
        "echo \"$*\" >> \"$log\"\n"
        "case \"$*\" in\n"
        "  \"\")\n"
        "    if [ -f %2 ]; then cat %2; exit 0; fi\n"
        "    exit 1\n"
        "    ;;\n"
        "  -r) echo \"fcitx-remote:-r\"; exit 0 ;;\n"
        "  -s*)\n"
        "    echo \"fcitx-remote:$*\"\n"
        "    exit 0\n"
        "    ;;\n"
        "esac\n"
        "echo \"fcitx-remote:$*\"\n"
        "exit 0\n")
        .arg(shellQuote(root + "/remote4.log"), shellQuote(root + "/fcitx4-state"));
    return script.toUtf8();
}

} // namespace

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("tst_fcitx"));
    const QString bin = root + "/bin";
    const QString shared1 = root + "/share1";
    const QString shared2 = root + "/share2";

    QProcessEnvironment env = baseEnv(root);
    env.insert(QStringLiteral("XDG_DATA_DIRS"), shared1 + ":" + shared2);
    env.insert(QStringLiteral("PATH"), bin + ":/usr/bin:/bin");
    const XdgPaths paths(env);

    writeScript(bin + "/fcitx5-remote", fakeFcitx5Remote(root));
    writeScript(bin + "/fcitx5", "echo \"fcitx5:$*\"\nexit 0\n");
    writeScript(bin + "/fcitx-remote", fakeFcitx4Remote(root));
    writeScript(bin + "/fcitx", "echo \"fcitx:$*\"\nexit 0\n");

    // ---------- Unknown 框架 ----------
    {
        const FcitxController c(FcitxFramework::Unknown, paths);
        T9_CHECK(ctx, !c.isSupported());
        T9_CHECK_EQ(ctx, c.frameworkId(), QStringLiteral("unknown"));
        T9_CHECK_EQ(ctx, c.configDir(), QString());
        T9_CHECK_EQ(ctx, c.profilePath(), QString());
        T9_CHECK_EQ(ctx, c.rimeUserDir(), QString());
        T9_CHECK_EQ(ctx, c.remoteExecutable(), QString());
        T9_CHECK_EQ(ctx, c.daemonExecutable(), QString());
        QString detail;
        T9_CHECK(ctx, !c.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("未指定输入法框架"));
        T9_CHECK(ctx, !c.checkRunningCommand().isValid());
        T9_CHECK(ctx, !c.reloadCommand().isValid());
        T9_CHECK(ctx, !c.startCommand().isValid());
        T9_CHECK(ctx, !c.activateInputMethodCommand(QStringLiteral("rime")).isValid());
        QString error;
        T9_CHECK(ctx, !c.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未指定输入法框架"));
        const ProcessResult rr = c.reload();
        T9_CHECK(ctx, !rr.started);
        T9_CHECK_CONTAINS(ctx, rr.errorString, QStringLiteral("未指定输入法框架"));
    }

    // ---------- fcitx5 与 fcitx4 路径 ----------
    {
        const FcitxController c5(FcitxFramework::Fcitx5, paths);
        T9_CHECK(ctx, c5.isSupported());
        T9_CHECK_EQ(ctx, c5.frameworkId(), QStringLiteral("fcitx5"));
        T9_CHECK_EQ(ctx, c5.displayName(), QStringLiteral("Fcitx 5"));
        T9_CHECK_EQ(ctx, c5.configDir(), root + "/xdg-config/fcitx5");
        T9_CHECK_EQ(ctx, c5.profilePath(), root + "/xdg-config/fcitx5/profile");
        T9_CHECK_EQ(ctx, c5.rimeUserDir(), root + "/xdg-data/fcitx5/rime");
        T9_CHECK_EQ(ctx, c5.remoteExecutable(), QStringLiteral("fcitx5-remote"));
        T9_CHECK_EQ(ctx, c5.daemonExecutable(), QStringLiteral("fcitx5"));

        const FcitxController c4(FcitxFramework::Fcitx4, paths);
        T9_CHECK_EQ(ctx, c4.frameworkId(), QStringLiteral("fcitx4"));
        T9_CHECK_EQ(ctx, c4.configDir(), root + "/xdg-config/fcitx");
        T9_CHECK_EQ(ctx, c4.profilePath(), root + "/xdg-config/fcitx/profile");
        T9_CHECK_EQ(ctx, c4.rimeUserDir(), root + "/xdg-config/fcitx/rime");
        T9_CHECK_EQ(ctx, c4.remoteExecutable(), QStringLiteral("fcitx-remote"));
        T9_CHECK_EQ(ctx, c4.daemonExecutable(), QStringLiteral("fcitx"));
    }

    // ---------- Rime 插件探测 ----------
    {
        const FcitxController c5(FcitxFramework::Fcitx5, paths);
        const FcitxController c4(FcitxFramework::Fcitx4, paths);
        QString detail;
        T9_CHECK(ctx, !c5.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("未发现 fcitx5 Rime 插件配置"));
        T9_CHECK(ctx, !c4.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("未发现 fcitx4 Rime 插件配置"));

        T9_CHECK(ctx, writeFile(shared2 + "/fcitx5/addon/rime.conf", "[Addon]\n"));
        T9_CHECK(ctx, !c5.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("缺少 fcitx5/inputmethod/rime.conf"));
        T9_CHECK(ctx, writeFile(shared2 + "/fcitx5/inputmethod/rime.conf", "[InputMethod]\n"));
        T9_CHECK(ctx, c5.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, shared2 + "/fcitx5/addon/rime.conf");
        T9_CHECK_CONTAINS(ctx, detail, shared2 + "/fcitx5/inputmethod/rime.conf");

        T9_CHECK(ctx, writeFile(shared1 + "/fcitx/addon/fcitx-rime.conf", "[Addon]\n"));
        T9_CHECK(ctx, c4.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, shared1 + "/fcitx/addon/fcitx-rime.conf");
        // fcitx5 仍未受影响。
        T9_CHECK(ctx, c5.isRimeAddonAvailable(&detail));
        T9_CHECK_CONTAINS(ctx, detail, "fcitx5");
    }

    // ---------- 命令构建 ----------
    {
        const FcitxController c5(FcitxFramework::Fcitx5, paths);
        const Command check = c5.checkRunningCommand();
        T9_CHECK_EQ(ctx, check.program, bin + "/fcitx5-remote");
        T9_CHECK_EQ(ctx, check.arguments.join(QLatin1Char('|')), QStringLiteral("--check"));
        T9_CHECK_EQ(ctx, check.environment.value(QStringLiteral("HOME")), root + "/home");
        const Command reload = c5.reloadCommand();
        T9_CHECK_EQ(ctx, reload.program, bin + "/fcitx5-remote");
        T9_CHECK_EQ(ctx, reload.arguments.join(QLatin1Char('|')), QStringLiteral("-r"));
        T9_CHECK_EQ(ctx, reload.environment.value(QStringLiteral("HOME")), root + "/home");
        const Command start = c5.startCommand();
        T9_CHECK_EQ(ctx, start.program, bin + "/fcitx5");
        T9_CHECK_EQ(ctx, start.arguments.join(QLatin1Char('|')), QStringLiteral("-d"));
        const Command act = c5.activateInputMethodCommand(QStringLiteral("rime"));
        T9_CHECK_EQ(ctx, act.arguments.join(QLatin1Char('|')), QStringLiteral("-s|rime"));
        T9_CHECK(ctx, !c5.activateInputMethodCommand(QStringLiteral("bad name")).isValid());
        T9_CHECK(ctx, !c5.activateInputMethodCommand(QStringLiteral("-x")).isValid());
        T9_CHECK(ctx, !c5.activateInputMethodCommand(QString()).isValid());

        const FcitxController c4(FcitxFramework::Fcitx4, paths);
        const Command check4 = c4.checkRunningCommand();
        T9_CHECK_EQ(ctx, check4.program, bin + "/fcitx-remote");
        T9_CHECK_EQ(ctx, check4.arguments.size(), 0);
        const Command reload4 = c4.reloadCommand();
        T9_CHECK_EQ(ctx, reload4.arguments.join(QLatin1Char('|')), QStringLiteral("-r"));
        const Command start4 = c4.startCommand();
        T9_CHECK_EQ(ctx, start4.program, bin + "/fcitx");
        T9_CHECK_EQ(ctx, start4.arguments.join(QLatin1Char('|')), QStringLiteral("-d"));
    }

    // ---------- 运行状态、重载、启动、切换 ----------
    {
        const FcitxController c5(FcitxFramework::Fcitx5, paths);
        QString error;
        T9_CHECK(ctx, !c5.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());
        // 未运行时 reload() 必须在执行 -r 前拒绝（重载前确认）。
        const ProcessResult reloadStopped = c5.reload();
        T9_CHECK(ctx, !reloadStopped.started);
        T9_CHECK_CONTAINS(ctx, reloadStopped.errorString,
                          QStringLiteral("未在运行，已取消重载"));
        T9_CHECK(ctx, !QString::fromUtf8(readFile(root + "/remote.log")).contains(QStringLiteral("-r")));

        T9_CHECK(ctx, writeFile(root + "/running", "1\n"));
        T9_CHECK(ctx, c5.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());
        const ProcessResult reloaded = c5.reload();
        T9_CHECK(ctx, reloaded.success());
        T9_CHECK_CONTAINS(ctx, reloaded.stdoutText(), QStringLiteral("fcitx5-remote:-r"));
        const ProcessResult started = c5.start();
        T9_CHECK(ctx, started.success());
        T9_CHECK_CONTAINS(ctx, started.stdoutText(), QStringLiteral("fcitx5:-d"));
        const ProcessResult activated = c5.activateInputMethod(QStringLiteral("rime"));
        T9_CHECK(ctx, activated.success());
        T9_CHECK_CONTAINS(ctx, activated.stdoutText(), QStringLiteral("fcitx5-remote:-s rime"));
        const ProcessResult badActivate = c5.activateInputMethod(QStringLiteral("bad name"));
        T9_CHECK(ctx, !badActivate.started);
        T9_CHECK_CONTAINS(ctx, badActivate.errorString, QStringLiteral("输入法标识不合法"));
        T9_CHECK(ctx, badActivate.exitCode == -1);

        const FcitxController c4(FcitxFramework::Fcitx4, paths);
        // 状态 0（未激活/关闭）+ exit 0：UOS V20 真机缺陷回归，守护进程仍在运行。
        T9_CHECK(ctx, writeFile(root + "/fcitx4-state", "0\n"));
        T9_CHECK(ctx, c4.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());
        const ProcessResult reload4 = c4.reload();
        T9_CHECK(ctx, reload4.success());
        T9_CHECK_CONTAINS(ctx, reload4.stdoutText(), QStringLiteral("fcitx-remote:-r"));
        T9_CHECK(ctx, writeFile(root + "/remote4.log", ""));
        T9_CHECK(ctx, QFile::remove(root + "/fcitx4-state"));
        T9_CHECK(ctx, !c4.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());
        const ProcessResult reload4Stopped = c4.reload();
        T9_CHECK(ctx, !reload4Stopped.started);
        T9_CHECK_CONTAINS(ctx, reload4Stopped.errorString,
                          QStringLiteral("未在运行，已取消重载"));
        T9_CHECK(ctx, !QString::fromUtf8(readFile(root + "/remote4.log")).contains(QStringLiteral("-r")));
        const ProcessResult start4 = c4.start();
        T9_CHECK(ctx, start4.success());
        T9_CHECK_CONTAINS(ctx, start4.stdoutText(), QStringLiteral("fcitx:-d"));
        T9_CHECK(ctx, writeFile(root + "/fcitx4-state", "1\n"));
        const ProcessResult act4 = c4.activateInputMethod(QStringLiteral("rime"));
        T9_CHECK(ctx, act4.success());
        T9_CHECK_CONTAINS(ctx, act4.stdoutText(), QStringLiteral("fcitx-remote:-s rime"));
        T9_CHECK(ctx, QFile::remove(root + "/fcitx4-state"));
    }

    // ---------- 运行探测回归：退出码 0 / stdout=1 不足以判定运行中 ----------
    {
        const FcitxController c5(FcitxFramework::Fcitx5, paths);
        const QString logPath = root + "/remote.log";

        // 1) stdout=1 + exit 0：即使 baseEnv 提供可连接假总线，但无 fcitx5 进程证据 → 未运行。
        T9_CHECK(ctx, QFile::remove(root + "/running"));
        T9_CHECK(ctx, writeFile(root + "/stdout-one", "1\n"));
        QString error;
        T9_CHECK(ctx, !c5.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());
        T9_CHECK(ctx, writeFile(logPath, ""));
        const ProcessResult refused = c5.reload();
        T9_CHECK(ctx, !refused.started);
        T9_CHECK_CONTAINS(ctx, refused.errorString, QStringLiteral("未在运行，已取消重载"));
        const QString logAfterRefusal = QString::fromUtf8(readFile(logPath));
        T9_CHECK(ctx, !logAfterRefusal.contains(QStringLiteral("-r")));
        T9_CHECK_CONTAINS(ctx, logAfterRefusal, QStringLiteral("--check"));

        // 2) 空输出 + exit 0 但无总线、无进程证据 → 无法确认（false 且给出 error）。
        T9_CHECK(ctx, QFile::remove(root + "/stdout-one"));
        T9_CHECK(ctx, writeFile(root + "/running", "1\n"));
        QProcessEnvironment isolated = env;
        isolated.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
        isolated.remove(QStringLiteral("XDG_RUNTIME_DIR"));
        const XdgPaths isolatedPaths(isolated);
        const FcitxController c5NoBus(FcitxFramework::Fcitx5, isolatedPaths);
        error.clear();
        T9_CHECK(ctx, !c5NoBus.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法确认 fcitx5 正在运行"));

        // 3) 同一空输出在拥有可连接假总线时视为运行中（测试夹具契约）。
        T9_CHECK(ctx, c5.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());

        // 4) stdout=1 且无总线 → 未运行，不附加 error（状态输出与运行证据不一致）。
        T9_CHECK(ctx, writeFile(root + "/stdout-one", "1\n"));
        error.clear();
        T9_CHECK(ctx, !c5NoBus.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());

        // 5) 无法识别的 stdout → 未运行并给出 error。
        T9_CHECK(ctx, QFile::remove(root + "/stdout-one"));
        T9_CHECK(ctx, writeFile(root + "/weird-status", "1\n"));
        error.clear();
        T9_CHECK(ctx, !c5.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法识别的输出"));
        T9_CHECK(ctx, QFile::remove(root + "/weird-status"));

        // 6) fcitx4（UOS V20 已验证）：状态 0/1/2 + exit 0 均运行中；未运行状态（非 0 退出码）
        //    不附加错误；空输出与无法识别输出均为 false + error。
        const FcitxController c4(FcitxFramework::Fcitx4, paths);
        for (const char *state : {"0", "1", "2"}) {
            T9_CHECK(ctx, writeFile(root + "/fcitx4-state",
                                    QByteArray(state) + "\n"));
            error.clear();
            T9_CHECK(ctx, c4.isRunning(&error));
            T9_CHECK_EQ(ctx, error, QString());
        }
        T9_CHECK(ctx, QFile::remove(root + "/fcitx4-state"));
        error.clear();
        T9_CHECK(ctx, !c4.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());
        T9_CHECK(ctx, writeFile(root + "/fcitx4-state", "\n"));
        error.clear();
        T9_CHECK(ctx, !c4.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法确认 fcitx4 运行状态（fcitx-remote 无输出）"));
        T9_CHECK(ctx, writeFile(root + "/fcitx4-state", "weird\n"));
        error.clear();
        T9_CHECK(ctx, !c4.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法识别的状态输出"));
        T9_CHECK(ctx, QFile::remove(root + "/fcitx4-state"));
    }

    // ---------- 会话总线地址空段/空键值跳过（Qt 5.12 兼容的手动 split 过滤路径） ----------
    {
        const QString busAddress = env.value(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
        const QString abstractPrefix = QStringLiteral("unix:abstract=");
        T9_CHECK(ctx, busAddress.startsWith(abstractPrefix));
        const QString abstractName = busAddress.mid(abstractPrefix.size());
        T9_CHECK(ctx, !abstractName.isEmpty());
        T9_CHECK(ctx, writeFile(root + "/running", "1\n"));

        // 1) 前后/中间多余 ';'、空 pair 与无效 path 混排时，仍跳过空项并连上后面的 abstract 地址。
        QProcessEnvironment messy = env;
        messy.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                     QStringLiteral(";;  ;unix:path=/nonexistent-t9,,,abstract=%1,,guid=deadbeef, ;;")
                         .arg(abstractName));
        const XdgPaths messyPaths(messy);
        const FcitxController cMessy(FcitxFramework::Fcitx5, messyPaths);
        QString error = QStringLiteral("stale");
        T9_CHECK(ctx, cMessy.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());

        // 2) 多个 unix 地址间夹空段，后面的 abstract 地址仍可连通。
        QProcessEnvironment multi = env;
        multi.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                     QStringLiteral("unix:path=/nonexistent-t9,,,;; ;unix:abstract=%1,,,")
                         .arg(abstractName));
        const XdgPaths multiPaths(multi);
        const FcitxController cMulti(FcitxFramework::Fcitx5, multiPaths);
        error = QStringLiteral("stale");
        T9_CHECK(ctx, cMulti.isRunning(&error));
        T9_CHECK_EQ(ctx, error, QString());

        // 3) 只有空段/空 pair 的地址：不得回退到 XDG_RUNTIME_DIR/bus，也不得误判运行中。
        QProcessEnvironment emptyOnly = env;
        emptyOnly.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                         QStringLiteral(" ; ; ;unix:,,,; ;"));
        const XdgPaths emptyPaths(emptyOnly);
        const FcitxController cEmpty(FcitxFramework::Fcitx5, emptyPaths);
        error.clear();
        T9_CHECK(ctx, !cEmpty.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error,
                          QStringLiteral("会话总线不可用且未发现匹配的 fcitx5 进程"));
    }

    // ---------- 可执行文件缺失 ----------
    {
        QProcessEnvironment noBin = baseEnv(root);
        noBin.insert(QStringLiteral("PATH"), root + "/empty-bin");
        noBin.insert(QStringLiteral("T9_SYSROOT"), root + "/sysroot-empty");
        const XdgPaths noPaths(noBin);
        const FcitxController c5(FcitxFramework::Fcitx5, noPaths);
        T9_CHECK(ctx, !c5.checkRunningCommand().isValid());
        T9_CHECK(ctx, !c5.reloadCommand().isValid());
        T9_CHECK(ctx, !c5.startCommand().isValid());
        T9_CHECK(ctx, !c5.activateInputMethodCommand(QStringLiteral("rime")).isValid());
        QString error;
        T9_CHECK(ctx, !c5.isRunning(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未找到 fcitx5-remote"));
        const ProcessResult r = c5.reload();
        T9_CHECK(ctx, !r.started);
        T9_CHECK_CONTAINS(ctx, r.errorString, QStringLiteral("未找到 fcitx5-remote"));
        const ProcessResult s = c5.start();
        T9_CHECK(ctx, !s.started);
        T9_CHECK_CONTAINS(ctx, s.errorString, QStringLiteral("未找到 fcitx5"));
        const ProcessResult a = c5.activateInputMethod(QStringLiteral("rime"));
        T9_CHECK(ctx, !a.started);
        T9_CHECK_CONTAINS(ctx, a.errorString, QStringLiteral("未找到 fcitx5-remote"));
    }

    return finish(ctx, "tst_fcitx_controller");
}
