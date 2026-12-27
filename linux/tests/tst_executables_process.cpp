// SPDX-License-Identifier: GPL-3.0-or-later
// Executables 查找与 Process 执行封装单元测试（只使用测试目录下的假脚本，不触碰宿主系统）。
#include "test_support.h"

#include "t9linux/process.h"
#include "t9linux/xdg_paths.h"

#include <QElapsedTimer>
#include <QFileInfo>

using namespace t9;
using namespace t9test;

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("executables_process"));

    // ---------- 构造假可执行文件 ----------
    const QString bin1 = root + QStringLiteral("/bin1");
    const QString bin2 = root + QStringLiteral("/bin2");
    T9_CHECK(ctx, writeScript(bin1 + QStringLiteral("/toolA"), "exit 0\n"));
    T9_CHECK(ctx, writeScript(bin2 + QStringLiteral("/toolB"), "exit 0\n"));
    T9_CHECK(ctx, writeScript(bin1 + QStringLiteral("/toolBoth"), "exit 0\n"));
    T9_CHECK(ctx, writeScript(bin2 + QStringLiteral("/toolBoth"), "exit 0\n"));
    T9_CHECK(ctx, writeFile(bin1 + QStringLiteral("/notExec"), "data", 0644));
    T9_CHECK(ctx, QDir().mkpath(bin2 + QStringLiteral("/dirTool")));

    QProcessEnvironment env;
    env.insert(QStringLiteral("PATH"), bin1 + QLatin1Char(':') + bin2);
    env.insert(QStringLiteral("HOME"), root + QStringLiteral("/home"));

    // ---------- Executables::find ----------
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("toolA"), env), bin1 + QStringLiteral("/toolA"));
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("toolB"), env), bin2 + QStringLiteral("/toolB"));
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("toolBoth"), env), bin1 + QStringLiteral("/toolBoth"));
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("notExec"), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("dirTool"), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("missing"), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(QString(), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("  "), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(bin2 + QStringLiteral("/toolB"), env), bin2 + QStringLiteral("/toolB"));
    T9_CHECK_EQ(ctx, Executables::find(bin1 + QStringLiteral("/notExec"), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("relative/tool"), env), QString());
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("tool"), env), QString());

    // searchDirectories：PATH 项 + 追加系统目录、去重、相对项忽略。
    QProcessEnvironment pathEnv;
    pathEnv.insert(QStringLiteral("PATH"), QStringLiteral("/opt/first:relative:/usr/bin:/opt/first::/opt/last"));
    const QStringList dirs = Executables::searchDirectories(pathEnv);
    T9_CHECK(ctx, dirs.size() >= 7);
    T9_CHECK_EQ(ctx, dirs.value(0), QStringLiteral("/opt/first"));
    T9_CHECK_EQ(ctx, dirs.value(1), QStringLiteral("/usr/bin"));
    T9_CHECK_EQ(ctx, dirs.value(2), QStringLiteral("/opt/last"));
    T9_CHECK_CONTAINS(ctx, dirs, QStringLiteral("/usr/local/bin"));
    T9_CHECK_CONTAINS(ctx, dirs, QStringLiteral("/bin"));
    T9_CHECK_CONTAINS(ctx, dirs, QStringLiteral("/usr/local/sbin"));
    T9_CHECK_CONTAINS(ctx, dirs, QStringLiteral("/usr/sbin"));
    T9_CHECK_CONTAINS(ctx, dirs, QStringLiteral("/sbin"));
    T9_CHECK_NOT_CONTAINS(ctx, dirs, QStringLiteral("relative"));
    T9_CHECK_EQ(ctx, dirs.count(QStringLiteral("/opt/first")), 1);
    T9_CHECK_EQ(ctx, dirs.count(QStringLiteral("/usr/bin")), 1);

    // PATH 为空时使用标准默认目录顺序。
    QProcessEnvironment noPathEnv;
    const QStringList defaultDirs = Executables::searchDirectories(noPathEnv);
    T9_CHECK_EQ(ctx, defaultDirs.value(0), QStringLiteral("/usr/local/bin"));
    T9_CHECK_EQ(ctx, defaultDirs.value(1), QStringLiteral("/usr/bin"));
    T9_CHECK_EQ(ctx, defaultDirs.value(2), QStringLiteral("/bin"));
    T9_CHECK_EQ(ctx, defaultDirs.size(), 6);

    // sysroot 映射：PATH=/usr/bin 与显式绝对路径都被映射到 sysroot 下。
    const QString sysroot = root + QStringLiteral("/sysroot");
    const QString sysBin = sysroot + QStringLiteral("/usr/bin");
    T9_CHECK(ctx, writeScript(sysBin + QStringLiteral("/sysTool"), "exit 0\n"));
    QProcessEnvironment sysEnv;
    sysEnv.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin"));
    sysEnv.insert(QStringLiteral("T9_SYSROOT"), sysroot);
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("sysTool"), sysEnv), sysBin + QStringLiteral("/sysTool"));
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("/usr/bin/sysTool"), sysEnv), sysBin + QStringLiteral("/sysTool"));
    T9_CHECK_CONTAINS(ctx, Executables::searchDirectories(sysEnv), sysBin);
    T9_CHECK_NOT_CONTAINS(ctx, Executables::searchDirectories(sysEnv), QStringLiteral("/usr/bin"));
    // 无 sysroot 时同一个 /usr/bin/sysTool 不应命中测试目录里的假文件。
    QProcessEnvironment plainEnv;
    plainEnv.insert(QStringLiteral("PATH"), sysBin);
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("/usr/bin/sysTool"), plainEnv), QString());
    T9_CHECK_EQ(ctx, Executables::find(QStringLiteral("sysTool"), plainEnv), sysBin + QStringLiteral("/sysTool"));

    // ---------- Process::quote ----------
    T9_CHECK_EQ(ctx, Process::quote(QStringLiteral("abc")), QStringLiteral("abc"));
    T9_CHECK_EQ(ctx, Process::quote(QString()), QStringLiteral("''"));
    T9_CHECK_EQ(ctx, Process::quote(QStringLiteral("a b")), QStringLiteral("'a b'"));
    T9_CHECK_EQ(ctx, Process::quote(QStringLiteral("a'b")), QStringLiteral("'a'\\''b'"));
    T9_CHECK_EQ(ctx, Process::quote(QStringLiteral("/usr/bin/x:y=1,z+2@3%4")),
                QStringLiteral("/usr/bin/x:y=1,z+2@3%4"));
    T9_CHECK_EQ(ctx, Process::quote(QStringLiteral("a$b")), QStringLiteral("'a$b'"));

    // ---------- Command 展示 ----------
    Command command;
    command.program = QStringLiteral("/usr/bin/tool");
    command.arguments = QStringList{QStringLiteral("--flag"), QStringLiteral("two words")};
    T9_CHECK(ctx, command.isValid());
    T9_CHECK(ctx, !Command().isValid());
    T9_CHECK_EQ(ctx, command.toCommandLine(),
                (QStringList{QStringLiteral("/usr/bin/tool"), QStringLiteral("--flag"), QStringLiteral("two words")}));
    T9_CHECK_EQ(ctx, command.displayString(), QStringLiteral("/usr/bin/tool --flag 'two words'"));

    // ---------- Process::run ----------
    const QString scripts = root + QStringLiteral("/scripts");
    const QString echoArgs = scripts + QStringLiteral("/echoargs.sh");
    T9_CHECK(ctx, writeScript(echoArgs,
                              "printf '%s\\n' \"$@\"\n"
                              "printf 'errline\\n' >&2\n"));
    const QString failScript = scripts + QStringLiteral("/fail.sh");
    T9_CHECK(ctx, writeScript(failScript, "printf 'oops\\n' >&2\nexit 3\n"));
    const QString noNewline = scripts + QStringLiteral("/nonewline.sh");
    T9_CHECK(ctx, writeScript(noNewline, "printf 'no-newline'\n"));
    const QString sleepScript = scripts + QStringLiteral("/sleep.sh");
    T9_CHECK(ctx, writeScript(sleepScript, "sleep 5\n"));
    const QString pwdScript = scripts + QStringLiteral("/pwd.sh");
    T9_CHECK(ctx, writeScript(pwdScript, "pwd -P\n"));

    ProcessResult ok = Process::run(echoArgs, QStringList{QStringLiteral("a b"), QStringLiteral("c")}, 5000);
    T9_CHECK(ctx, ok.started);
    T9_CHECK(ctx, !ok.timedOut);
    T9_CHECK(ctx, ok.success());
    T9_CHECK_EQ(ctx, ok.exitCode, 0);
    T9_CHECK_EQ(ctx, ok.stdoutText(), QStringLiteral("a b\nc\n"));
    T9_CHECK_EQ(ctx, ok.stderrText(), QStringLiteral("errline\n"));
    T9_CHECK_EQ(ctx, ok.summary(), QStringLiteral("命令执行成功"));

    ProcessResult failed = Process::run(failScript, QStringList(), 5000);
    T9_CHECK(ctx, failed.started);
    T9_CHECK(ctx, !failed.success());
    T9_CHECK_EQ(ctx, failed.exitCode, 3);
    T9_CHECK_EQ(ctx, failed.stderrText(), QStringLiteral("oops\n"));
    T9_CHECK_EQ(ctx, failed.summary(), QStringLiteral("命令退出码 3：oops"));

    ProcessResult raw = Process::run(noNewline, QStringList(), 5000);
    T9_CHECK(ctx, raw.success());
    T9_CHECK_EQ(ctx, raw.stdoutText(), QStringLiteral("no-newline"));

    ProcessResult missing = Process::run(root + QStringLiteral("/does-not-exist"), QStringList(), 5000);
    T9_CHECK(ctx, !missing.started);
    T9_CHECK(ctx, !missing.success());
    T9_CHECK(ctx, !missing.errorString.isEmpty());
    T9_CHECK(ctx, missing.summary().startsWith(QStringLiteral("无法启动命令：")));

    Command invalid;
    ProcessResult empty = Process::run(invalid, 5000);
    T9_CHECK(ctx, !empty.started);
    T9_CHECK_EQ(ctx, empty.errorString, QStringLiteral("命令为空"));
    T9_CHECK_EQ(ctx, empty.summary(), QStringLiteral("无法启动命令：命令为空"));

    // 工作目录与含空格参数通过 Command 传递。
    Command cwdCommand;
    cwdCommand.program = pwdScript;
    cwdCommand.workingDirectory = root + QStringLiteral("/work dir");
    T9_CHECK(ctx, QDir().mkpath(cwdCommand.workingDirectory));
    const ProcessResult cwdResult = Process::run(cwdCommand, 5000);
    T9_CHECK(ctx, cwdResult.success());
    T9_CHECK_EQ(ctx, cwdResult.stdoutText().trimmed(),
                QFileInfo(cwdCommand.workingDirectory).canonicalFilePath());

    // 超时：必须被识别并终止子进程，而不是挂起。
    QElapsedTimer timer;
    timer.start();
    const ProcessResult timed = Process::run(sleepScript, QStringList(), 300);
    const qint64 elapsed = timer.elapsed();
    T9_CHECK(ctx, timed.started);
    T9_CHECK(ctx, timed.timedOut);
    T9_CHECK(ctx, !timed.success());
    T9_CHECK_EQ(ctx, timed.exitCode, -1);
    T9_CHECK_EQ(ctx, timed.errorString, QStringLiteral("命令执行超时（300 ms）"));
    T9_CHECK_EQ(ctx, timed.summary(), QStringLiteral("命令执行超时"));
    T9_CHECK(ctx, elapsed < 4000);

    return finish(ctx, "tst_executables_process");
}
