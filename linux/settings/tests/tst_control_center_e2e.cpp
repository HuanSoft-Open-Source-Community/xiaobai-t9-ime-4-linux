// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心 CLI 行为契约端到端测试。
//
// 直接启动构建出的 t9-settings 可执行文件，在隔离 XDG 目录、离屏平台与可回放夹具
// （tests/fixtures/control-center-xdg）下验证对外行为契约：
//   - --page 支持 status/t9/phrase/skin/diagnose，未知页面退出码 2 且不渲染；
//   - --screenshot 隐式离线只读、输出 1000×780 PNG，五个页面均成功且互不相同；
//   - 离线截图不写入任何用户 XDG 目录，也不执行外部命令；
//   - zh_CN/en_US 帮助、错误文案与界面渲染随翻译目录切换（构建启用翻译时）；
//   - 夹具中的 fcitx5 profile、classicui.conf、Rime 用户补丁与 Onboard 布局只读回放。
//
// 夹具仅使用合成内容，不依赖宿主用户目录；所有临时文件只写入 T9_TEST_TMP。
#include "../../tests/test_support.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>
#include <QThread>

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>

using namespace t9test;

namespace {

struct RunResult {
    bool started = false;
    bool finished = false;
    int exitCode = -1;
    QString standardOutput;
    QString standardError;
};

RunResult runSettings(const QProcessEnvironment &env, const QString &workDir, const QStringList &arguments,
                      int timeoutMs = 120000)
{
    RunResult result;
    QProcess process;
    process.setProgram(QStringLiteral(T9_SETTINGS_BINARY));
    process.setArguments(arguments);
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(workDir);
    process.start();
    if (!process.waitForStarted(10000)) {
        result.standardError = process.errorString();
        return result;
    }
    result.started = true;
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(5000);
        result.standardError = QStringLiteral("timeout");
        return result;
    }
    result.finished = true;
    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -2;
    result.standardOutput = QString::fromUtf8(process.readAllStandardOutput());
    result.standardError = QString::fromUtf8(process.readAllStandardError());
    return result;
}

void reportStartupFailure(const RunResult &result, const char *label, const Context &ctx)
{
    Q_UNUSED(ctx);
    if (!result.started || !result.finished) {
        std::fprintf(stderr, "FAIL %s: process did not complete (started=%d finished=%d stderr=%s)\n", label,
                     int(result.started), int(result.finished), qPrintable(result.standardError));
    }
}

/// 递归复制夹具目录（仅普通文件与目录；夹具不含符号链接）。
bool copyTree(const QString &source, const QString &target)
{
    const QFileInfo sourceInfo(source);
    if (!sourceInfo.isDir()) {
        return false;
    }
    if (!QDir().mkpath(target)) {
        return false;
    }
    QDirIterator it(source, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString relative = QDir(source).relativeFilePath(file);
        const QString destination = target + QLatin1Char('/') + relative;
        if (!QDir().mkpath(QFileInfo(destination).absolutePath())) {
            return false;
        }
        if (!QFile::copy(file, destination)) {
            return false;
        }
    }
    return true;
}

/// 目录树快照：相对路径、大小、权限与内容 SHA-256，排序后拼接，用于证明离线模式零写入。
/// excludedRelativePrefix 用于排除系统库自身的缓存子树（如 fontconfig 2.17 在
/// $XDG_CACHE_HOME/fontconfig 下生成的字体缓存），不视为应用写入。
QString treeSnapshot(const QString &root, const QString &excludedRelativePrefix = QString())
{
    QStringList lines;
    QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString relative = QDir(root).relativeFilePath(file);
        if (!excludedRelativePrefix.isEmpty()
            && (relative == excludedRelativePrefix
                || relative.startsWith(excludedRelativePrefix + QLatin1Char('/')))) {
            continue;
        }
        QFile handle(file);
        QByteArray content;
        if (handle.open(QIODevice::ReadOnly)) {
            content = handle.readAll();
            handle.close();
        }
        const QFileInfo info(file);
        const QByteArray digest =
            QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex();
        lines << QStringLiteral("%1|%2|%3|%4")
                     .arg(relative)
                     .arg(info.size())
                     .arg(QString::fromLatin1(digest), QString::number(static_cast<int>(info.permissions())));
    }
    lines.sort();
    return lines.join(QLatin1Char('\n'));
}

QByteArray fileDigest(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    const QByteArray content = file.readAll();
    file.close();
    return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex();
}

bool isPng1000x780(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.size() < 20000) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    // PNG 头：8 字节签名 + IHDR 块（长度 4、类型 4、宽 4、高 4，大端）。
    const QByteArray header = file.read(24);
    file.close();
    if (header.size() != 24 || !header.startsWith(QByteArrayLiteral("\x89PNG\r\n\x1a\n"))
        || header.mid(12, 4) != QByteArrayLiteral("IHDR")) {
        return false;
    }
    const auto readBigEndian = [&header](int offset) {
        const auto *bytes = reinterpret_cast<const unsigned char *>(header.constData() + offset);
        return (quint32(bytes[0]) << 24) | (quint32(bytes[1]) << 16) | (quint32(bytes[2]) << 8)
               | quint32(bytes[3]);
    };
    return readBigEndian(16) == 1000 && readBigEndian(20) == 780;
}

const char *const kPages[] = {"status", "t9", "phrase", "skin", "diagnose"};

/// 去除空白：QCommandLineParser 会按 80 列折行帮助文本，折叠后再做内容断言。
QString flat(const QString &text)
{
    QString result = text;
    result.remove(QLatin1Char('\n'));
    result.remove(QLatin1Char('\r'));
    result.remove(QLatin1Char('\t'));
    result.remove(QLatin1Char(' '));
    return result;
}

} // namespace

int main()
{
    Context ctx;

#ifdef T9_TEST_TRANSLATIONS_DIR
    const QString translationsDir = QStringLiteral(T9_TEST_TRANSLATIONS_DIR);
    const bool haveTranslations = QDir(translationsDir).exists();
#else
    const QString translationsDir;
    const bool haveTranslations = false;
#endif
    const QString fixtureDir = QStringLiteral(T9_CONTROL_CENTER_FIXTURE_DIR);

    // -----------------------------------------------------------------------
    // 1) CLI 契约：帮助文案、页面清单、退出码与错误消息（含中英文切换）。
    // -----------------------------------------------------------------------
    {
        const QString root = testRoot(QStringLiteral("control_center_e2e_cli"));
        QProcessEnvironment env = baseEnv(root);
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));

        const RunResult helpZh =
            runSettings(env, root, {QStringLiteral("--help"), QStringLiteral("--lang"), QStringLiteral("zh_CN")});
        reportStartupFailure(helpZh, "help zh_CN", ctx);
        T9_CHECK(ctx, helpZh.finished && helpZh.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, flat(helpZh.standardOutput),
                          flat(QStringLiteral("小白 T9 控制中心：状态概览、T9 设置、快捷短语、皮肤、诊断与修复。"
                                              "所有写入仅发生在用户 XDG 目录。")));
        T9_CHECK_CONTAINS(ctx, flat(helpZh.standardOutput),
                          flat(QStringLiteral("起始页面：status、t9、phrase、skin、diagnose（默认 status）。")));
        // QCommandLineParser 内置的 "Usage:" 不经过本应用翻译目录，保持英文。
        T9_CHECK_CONTAINS(ctx, helpZh.standardOutput, QStringLiteral("Usage:"));

        const RunResult version = runSettings(env, root, {QStringLiteral("--version")});
        reportStartupFailure(version, "--version", ctx);
        T9_CHECK(ctx, version.finished && version.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, version.standardOutput, QStringLiteral("0.1.0.0~alpha1"));

        // 未知页面：退出码 2，中文错误提示列出完整页面清单。
        const RunResult unknownZh =
            runSettings(env, root, {QStringLiteral("--page"), QStringLiteral("nope"), QStringLiteral("--lang"),
                                    QStringLiteral("zh_CN")});
        T9_CHECK(ctx, unknownZh.finished && unknownZh.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, unknownZh.standardError,
                          QStringLiteral("未知页面：nope（可选：status、t9、phrase、skin、diagnose）"));

        // 无效语言：退出码 2。
        const RunResult invalidLang =
            runSettings(env, root, {QStringLiteral("--lang"), QStringLiteral("fr_FR")});
        T9_CHECK(ctx, invalidLang.finished && invalidLang.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, invalidLang.standardError, QStringLiteral("无效的 --lang 值：fr_FR"));

        // --screenshot 缺少路径：退出码 2。
        const RunResult emptyPath =
            runSettings(env, root, {QStringLiteral("--screenshot"), QString(), QStringLiteral("--page"),
                                    QStringLiteral("status")});
        T9_CHECK(ctx, emptyPath.finished && emptyPath.exitCode == 2);
        T9_CHECK_CONTAINS(ctx, emptyPath.standardError, QStringLiteral("--screenshot 需要输出 PNG 路径"));

        // 目标目录不存在：退出码 1，明确报错且不创建目录。
        const QString badPath = root + QStringLiteral("/missing-dir/shot.png");
        const RunResult saveFailure =
            runSettings(env, root, {QStringLiteral("--screenshot"), badPath, QStringLiteral("--page"),
                                    QStringLiteral("status")});
        T9_CHECK(ctx, saveFailure.finished && saveFailure.exitCode == 1);
        T9_CHECK_CONTAINS(ctx, saveFailure.standardError, QStringLiteral("无法保存截图："));
        T9_CHECK(ctx, !QFileInfo::exists(badPath));
        T9_CHECK(ctx, !QFileInfo::exists(root + QStringLiteral("/missing-dir")));

        if (haveTranslations) {
            env.insert(QStringLiteral("T9_I18N_DIR"), translationsDir);
            const RunResult helpEn =
                runSettings(env, root, {QStringLiteral("--help"), QStringLiteral("--lang"), QStringLiteral("en_US")});
            reportStartupFailure(helpEn, "help en_US", ctx);
            T9_CHECK(ctx, helpEn.finished && helpEn.exitCode == 0);
            T9_CHECK_CONTAINS(ctx, flat(helpEn.standardOutput),
                              flat(QStringLiteral("Xiaobai T9 Control Center: status overview, T9 settings, quick phrases, skin, "
                                                  "diagnose and repair. All writes are limited to the "
                                                  "user's XDG directories.")));
            T9_CHECK_CONTAINS(ctx, flat(helpEn.standardOutput),
                              flat(QStringLiteral("Starting page: status, t9, phrase, skin, diagnose (default status).")));
            T9_CHECK_NOT_CONTAINS(ctx, flat(helpEn.standardOutput), flat(QStringLiteral("小白 T9 控制中心：")));

            // 不传 --lang 时按 T9_LANG 自动选择 en_US。
            QProcessEnvironment langEnv = env;
            langEnv.insert(QStringLiteral("T9_LANG"), QStringLiteral("en_US"));
            const RunResult helpAuto = runSettings(langEnv, root, {QStringLiteral("--help")});
            T9_CHECK(ctx, helpAuto.finished && helpAuto.exitCode == 0);
            T9_CHECK_CONTAINS(ctx, helpAuto.standardOutput, QStringLiteral("Xiaobai T9 Control Center:"));

            const RunResult unknownEn =
                runSettings(env, root, {QStringLiteral("--page"), QStringLiteral("nope"), QStringLiteral("--lang"),
                                        QStringLiteral("en_US")});
            T9_CHECK(ctx, unknownEn.finished && unknownEn.exitCode == 2);
            T9_CHECK_CONTAINS(ctx, unknownEn.standardError,
                              QStringLiteral("Unknown page: nope (choices: status, t9, phrase, skin, diagnose)"));
        }
    }

    // -----------------------------------------------------------------------
    // 2) 夹具回放：隔离 XDG + 合成 sysroot + 假外部命令；五个页面离屏截图。
    // -----------------------------------------------------------------------
    {
        const QString root = testRoot(QStringLiteral("control_center_e2e_fixture"));
        const QString sysroot = root + QStringLiteral("/sysroot");
        const QString home = root + QStringLiteral("/home");
        const QString configHome = root + QStringLiteral("/xdg-config");
        const QString dataHome = root + QStringLiteral("/xdg-data");
        const QString stateHome = root + QStringLiteral("/xdg-state");
        const QString cacheHome = root + QStringLiteral("/xdg-cache");
        const QString shots = root + QStringLiteral("/shots");
        const QString bin = root + QStringLiteral("/bin");
        const QString externalLog = root + QStringLiteral("/external.log");
        QDir().mkpath(home);
        QDir().mkpath(shots);
        QDir().mkpath(bin);
        QDir().mkpath(stateHome);
        QDir().mkpath(cacheHome);

        T9_CHECK(ctx, copyTree(fixtureDir + QStringLiteral("/config"), configHome));
        T9_CHECK(ctx, copyTree(fixtureDir + QStringLiteral("/data"), dataHome));
        T9_CHECK(ctx, copyTree(fixtureDir + QStringLiteral("/sysroot"), sysroot));

        // 假外部命令：离线截图模式下任何调用都会写入 external.log。
        const char *const externalCommands[] = {"fcitx5-remote", "fcitx5", "rime_deployer", "onboard",
                                                "gsettings",     "xdg-open", "pkexec"};
        for (const char *command : externalCommands) {
            T9_CHECK(ctx, writeScript(bin + QLatin1Char('/') + QLatin1String(command),
                                      QStringLiteral("echo \"$0 $*\" >> %1\nexit 0\n")
                                          .arg(shellQuote(externalLog))
                                          .toUtf8()));
        }

        QProcessEnvironment env = baseEnv(root, sysroot);
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("PATH"), bin + QStringLiteral(":/usr/bin:/bin"));
        if (haveTranslations) {
            env.insert(QStringLiteral("T9_I18N_DIR"), translationsDir);
        }
        const QStringList guardedTrees{configHome, dataHome, home, stateHome, cacheHome, sysroot};
        const QString cacheExclude = QStringLiteral("fontconfig");
        QStringList before;
        for (const QString &tree : guardedTrees) {
            before << treeSnapshot(tree, tree == cacheHome ? cacheExclude : QString());
        }

        QList<QByteArray> pageDigests;
        for (const char *page : kPages) {
            const QString png = shots + QLatin1Char('/') + QLatin1String(page) + QStringLiteral(".png");
            const RunResult result =
                runSettings(env, root, {QStringLiteral("--screenshot"), png, QStringLiteral("--page"),
                                        QLatin1String(page), QStringLiteral("--lang"), QStringLiteral("zh_CN")});
            reportStartupFailure(result, page, ctx);
            T9_CHECK(ctx, result.finished && result.exitCode == 0);
            if (result.exitCode != 0) {
                std::fprintf(stderr, "  page=%s stderr=%s\n", page, qPrintable(result.standardError));
            }
            T9_CHECK(ctx, isPng1000x780(png));
            pageDigests << fileDigest(png);
        }
        // 五个页面必须渲染出不同内容（--page 真正生效）。
        for (int i = 0; i < pageDigests.size(); ++i) {
            T9_CHECK(ctx, !pageDigests.at(i).isEmpty());
            for (int j = i + 1; j < pageDigests.size(); ++j) {
                T9_CHECK(ctx, pageDigests.at(i) != pageDigests.at(j));
            }
        }

        // 默认页面（不传 --page）同样可截图。
        const QString defaultPng = shots + QStringLiteral("/default.png");
        const RunResult defaultRun =
            runSettings(env, root, {QStringLiteral("--screenshot"), defaultPng});
        T9_CHECK(ctx, defaultRun.finished && defaultRun.exitCode == 0);
        T9_CHECK(ctx, isPng1000x780(defaultPng));

        if (haveTranslations) {
            // 英文界面：text 不同则截图内容应不同，且仍为合法 PNG。
            for (const char *page : {"status", "skin"}) {
                const QString png = shots + QLatin1Char('/') + QLatin1String(page) + QStringLiteral("-en_US.png");
                const RunResult result =
                    runSettings(env, root, {QStringLiteral("--screenshot"), png, QStringLiteral("--page"),
                                            QLatin1String(page), QStringLiteral("--lang"), QStringLiteral("en_US")});
                T9_CHECK(ctx, result.finished && result.exitCode == 0);
                T9_CHECK(ctx, isPng1000x780(png));
                T9_CHECK(ctx, fileDigest(png) != fileDigest(shots + QLatin1Char('/') + QLatin1String(page)
                                                               + QStringLiteral(".png")));
            }
            // 未知页面不产生截图。
            const QString badPng = shots + QStringLiteral("/bad.png");
            const RunResult badPage =
                runSettings(env, root, {QStringLiteral("--screenshot"), badPng, QStringLiteral("--page"),
                                        QStringLiteral("nope")});
            T9_CHECK(ctx, badPage.finished && badPage.exitCode == 2);
            T9_CHECK(ctx, !QFileInfo::exists(badPng));
        }

        // 离线截图模式：用户 XDG、HOME 与夹具 sysroot 零写入。
        bool unchanged = true;
        for (int i = 0; i < guardedTrees.size(); ++i) {
            const QString after = treeSnapshot(guardedTrees.at(i),
                                               guardedTrees.at(i) == cacheHome ? cacheExclude : QString());
            if (after != before.at(i)) {
                unchanged = false;
                std::fprintf(stderr, "  tree changed: %s\n", qPrintable(guardedTrees.at(i)));
            }
        }
        T9_CHECK(ctx, unchanged);

        // 离线截图模式不执行任何外部命令。
        T9_CHECK(ctx, !QFileInfo::exists(externalLog));
    }

    // -----------------------------------------------------------------------
    // 3) F-C13 / F-04：单实例必须激活已有窗口并正常退出（退出码 0）。
    //    测试隔离模式下显式移除 T9_TEST_NO_SINGLE_INSTANCE 与假会话总线，
    //    令第一实例持有 fcntl 锁并监听 QLocalServer；随后第二实例走真实激活路径。
    //    XDG_RUNTIME_DIR 仍指向测试临时目录，不触碰宿主真实会话总线与用户目录。
    // -----------------------------------------------------------------------
    {
        const QString root = testRoot(QStringLiteral("control_center_e2e_single_instance"));
        QProcessEnvironment env = baseEnv(root);
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        // 本段模拟真实单实例交互：仅移除宿主假会话总线与隔离开关，
        // 保留 baseEnv 提供的隔离 XDG_RUNTIME_DIR（root/xdg-runtime），
        // 使第一实例与第二实例共享同一 fcntl 锁与 QLocalServer 激活通道。
        env.remove(QStringLiteral("T9_TEST_NO_SINGLE_INSTANCE"));
        env.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));

        const QString realRuntime = env.value(QStringLiteral("XDG_RUNTIME_DIR")).trimmed();
        const QString lockPath = realRuntime + QStringLiteral("/t9-settings/")
                                 + QString::number(::getuid()) + QStringLiteral(".lock");
        QProcessEnvironment primaryEnv = env;
        primaryEnv.remove(QStringLiteral("T9_TEST_ACTIVATE_PID"));
        QProcess primary;
        primary.setProgram(QStringLiteral(T9_SETTINGS_BINARY));
        primary.setArguments({QStringLiteral("--page"), QStringLiteral("status"), QStringLiteral("--offline")});
        primary.setProcessEnvironment(primaryEnv);
        primary.setWorkingDirectory(root);
        primary.start();
        T9_CHECK(ctx, primary.waitForStarted(10000));
        if (primary.state() == QProcess::Running) {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 10000 && !QFileInfo::exists(lockPath)) {
                QThread::msleep(20);
            }
            T9_CHECK(ctx, QFileInfo::exists(lockPath));
            // 等待 QLocalServer::listen 完成（激活通道名由 activationServerName 决定，
            // 长路径时采用哈希名而非 <lockPath>.ipc）。
            QThread::msleep(300);

            // 探针验证激活通道本身：跳过抢锁，直接发送激活并收到已激活应答。
            QProcessEnvironment probeEnv = env;
            probeEnv.insert(QStringLiteral("T9_TEST_NO_SINGLE_INSTANCE"), QStringLiteral("1"));
            probeEnv.insert(QStringLiteral("T9_TEST_ACTIVATE_PID"), QStringLiteral("probe"));
            const RunResult probe = runSettings(probeEnv, root, {QStringLiteral("--page"), QStringLiteral("status"), QStringLiteral("--offline")}, 15000);
            reportStartupFailure(probe, "single-instance probe", ctx);
            T9_CHECK(ctx, probe.finished && probe.exitCode == 0);
            T9_CHECK_CONTAINS(ctx, probe.standardOutput, QStringLiteral("ACTIVATED_EXISTING"));

            // 第二实例走真实 acquire 路径：必须激活第一实例并正常退出，不得报“已在运行”。
            QProcessEnvironment secondEnv = env;
            secondEnv.remove(QStringLiteral("T9_TEST_ACTIVATE_PID"));
            const RunResult second = runSettings(secondEnv, root, {QStringLiteral("--page"), QStringLiteral("skin"), QStringLiteral("--offline")}, 15000);
            reportStartupFailure(second, "single-instance second launch", ctx);
            T9_CHECK(ctx, second.finished && second.exitCode == 0);
            T9_CHECK_NOT_CONTAINS(ctx, second.standardError, QStringLiteral("已在运行"));

            // 第一实例仍在运行并持续监听激活服务，说明第二实例没有顶替或杀死它。
            T9_CHECK_EQ(ctx, primary.state(), QProcess::Running);
            primary.terminate();
            // offscreen 下 SIGTERM 可能由 DTK/Qt 事件循环直接终止，不解释为主实例异常退出；
            // 关键是第二实例已请求它激活且主实例未被顶替（上面 Running 断言）。
            T9_CHECK(ctx, primary.waitForFinished(10000));
            if (!primary.waitForFinished(0)) {
                primary.kill();
                primary.waitForFinished(5000);
            }
            // 第一实例退出后 fcntl 记录锁释放。锁文件本身按设计保留（便于跨进程
            // 持有稳定的 inode），因此以能否重新加排他锁验证解锁，而非检查文件不存在。
            QThread::msleep(100);
            bool lockReleased = false;
            const QByteArray lockNative = QFile::encodeName(lockPath);
            const int lockFd = ::open(lockNative.constData(), O_RDWR | O_CLOEXEC);
            if (lockFd >= 0) {
                struct flock check;
                std::memset(&check, 0, sizeof(check));
                check.l_type = F_WRLCK;
                check.l_whence = SEEK_SET;
                lockReleased = (::fcntl(lockFd, F_SETLK, &check) == 0);
                if (lockReleased) {
                    check.l_type = F_UNLCK;
                    ::fcntl(lockFd, F_SETLK, &check);
                }
                ::close(lockFd);
            }
            T9_CHECK(ctx, lockReleased);
        } else {
            primary.kill();
            primary.waitForFinished(5000);
        }
    }

    return finish(ctx, "tst_control_center_e2e");
}