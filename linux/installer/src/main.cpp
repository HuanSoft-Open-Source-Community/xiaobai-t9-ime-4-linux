// SPDX-License-Identifier: MIT
// 小白 T9 一键部署安装工具 — 程序入口。
//
// 主入口是原生 DTK/Qt Widgets GUI；同时提供非交互/离屏入口，便于自动化验证：
//   --check / --install / --uninstall / --deps-plan / --install-deps  无显示模式
//   --self-test [--screenshot <png>]                                  离屏 GUI 自检
//   --screenshot <png> [--page N]                                     离屏截图
//
// 所有模式共享 installer_core 与公共核心库 libt9linux 的同一套逻辑。

#include <cstdio>

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QIcon>
#include <QPixmap>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <DApplication>
#include <DMainWindow>
#include <DTitlebar>

#include "installer_core.h"
#include "installer_options.h"
#include "installer_window.h"
#include "t9linux/app_identity.h"
#include "t9linux/i18n.h"
#include "t9linux/version.h"

using namespace t9::installer;

namespace {

struct MainStrings {
    Q_DECLARE_TR_FUNCTIONS(InstallerMain)
};

void writeStdout(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    const QByteArray bytes = text.toUtf8();
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stdout);
    std::fflush(stdout);
}

void writeStderr(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    const QByteArray bytes = text.toUtf8();
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
    std::fflush(stderr);
}

/// 让 Qt 事件循环处理若干轮，保证离屏截图/自检前布局与样式已完成。
void processUiEvents(int rounds = 8)
{
    for (int i = 0; i < rounds; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
}

/// 加载界面翻译。找不到/加载失败时保持源语言中文（详见 t9::i18n::TranslationResult）。
void applyLanguage(QCoreApplication &app, const CliOptions &options)
{
    const t9::i18n::TranslationResult translation = t9::i18n::installTranslator(
        &app, t9::app_identity::installerExecutableName(), options.language);
    Q_UNUSED(translation);
}

/// 参数解析失败时还没有 CliOptions，这里先从原始参数里取出 --lang 的取值（没有则交给
/// installTranslator 按 T9_LANG/系统语言自动选择），以便参数错误与用法文本也能本地化。
QString preScanLanguage(const QStringList &arguments)
{
    for (int i = 0; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        if (argument == QLatin1String("--lang")) {
            return i + 1 < arguments.size() ? arguments.at(i + 1) : QString();
        }
        if (argument.startsWith(QLatin1String("--lang="))) {
            return argument.mid(static_cast<int>(qstrlen("--lang=")));
        }
    }
    return QString();
}

/// 让安装前缀里的图标主题目录（<appDir>/../share/icons）参与图标主题查找，使未纳入系统
/// XDG_DATA_DIRS 的独立安装前缀也能按主题名找到应用图标。目录不存在时不做任何改动。
void ensurePrefixIconThemePath()
{
    const QString iconRoot = QDir(applicationDirectory() + QStringLiteral("/../share/icons")).canonicalPath();
    if (iconRoot.isEmpty()) {
        return;
    }
    QStringList paths = QIcon::themeSearchPaths();
    if (!paths.contains(iconRoot)) {
        paths.prepend(iconRoot);
        QIcon::setThemeSearchPaths(paths);
    }
}

InstallerWindowOptions makeWindowOptions(const CliOptions &options)
{
    InstallerWindowOptions windowOptions;
    windowOptions.schemeDir = options.schemeDir;
    windowOptions.resourcesDir = options.resourcesDir;
    windowOptions.appDir = applicationDirectory();
    windowOptions.framework = options.framework;
    windowOptions.detectRunning = true;
    windowOptions.initialPage = options.mode == RunMode::Screenshot ? options.page : 0;
    return windowOptions;
}

/// 离屏 GUI 自检：在真实窗口上验证布局、页签切换、诊断渲染与按钮联动，不写入任何文件。
int runSelfTest(const CliOptions &options)
{
    InstallerWindowOptions windowOptions = makeWindowOptions(options);
    windowOptions.initialPage = 0;
    InstallerWindow window(windowOptions);
    window.resize(940, 760);
    window.show();
    processUiEvents(12);

    QStringList lines;
    QStringList failures;
    auto check = [&](bool condition, const QString &label) {
        lines << MainStrings::tr("%1：%2").arg(label, condition ? MainStrings::tr("通过") : MainStrings::tr("失败"));
        if (!condition) {
            failures << label;
        }
    };

    check(window.isVisible(), MainStrings::tr("窗口可见"));
    lines << MainStrings::tr("窗口尺寸：%1×%2").arg(window.width()).arg(window.height());
    check(window.currentPage() == 0, MainStrings::tr("初始页签为环境检查"));
    check(window.diagnosticItemCount() > 0, MainStrings::tr("诊断项非空（%1 项）").arg(window.diagnosticItemCount()));
    check(window.installEnabled() == !window.hasBlocking(), MainStrings::tr("安装按钮状态与阻塞状态一致"));
    check(window.currentDiagnosticsText().contains(MainStrings::tr("环境检查")), MainStrings::tr("诊断文本包含环境检查内容"));
    check(window.lastMessage().contains(MainStrings::tr("环境检查完成")), MainStrings::tr("状态栏显示检查结果"));
    lines << MainStrings::tr("选定框架：%1").arg(window.selectedFrameworkId());
    lines << MainStrings::tr("阻塞项：%1").arg(window.hasBlocking() ? MainStrings::tr("存在") : MainStrings::tr("无"));
    lines << MainStrings::tr("事务数量：%1").arg(window.transactionCount());
    lines << MainStrings::tr("状态栏：%1").arg(window.lastMessage());

    for (int page = 0; page < 4; ++page) {
        check(window.setPage(page) && window.currentPage() == page, MainStrings::tr("切换到页签 %1").arg(page));
    }
    check(!window.setPage(4), MainStrings::tr("越界页签被拒绝"));
    window.setPage(0);
    processUiEvents(4);

    if (!options.outputPath.isEmpty()) {
        const QString output = QFileInfo(options.outputPath).absoluteFilePath();
        const QDir parentDir = QFileInfo(output).absoluteDir();
        const bool dirOk = parentDir.exists() || QDir().mkpath(parentDir.absolutePath());
        const QPixmap pixmap = window.grab();
        check(dirOk && !pixmap.isNull() && pixmap.save(output, "PNG"),
              MainStrings::tr("截图保存：%1").arg(output));
    }

    for (const QString &line : lines) {
        writeStdout(MainStrings::tr("自检：%1\n").arg(line));
    }
    if (!failures.isEmpty()) {
        writeStderr(MainStrings::tr("自检失败：%1\n").arg(failures.join(MainStrings::tr("；"))));
        return 1;
    }
    writeStdout(MainStrings::tr("自检通过\n"));
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    QStringList arguments;
    arguments.reserve(argc > 0 ? argc - 1 : 0);
    for (int i = 1; i < argc; ++i) {
        arguments.append(QString::fromLocal8Bit(argv[i]));
    }
    const QString programName = QFileInfo(QString::fromLocal8Bit(argc > 0 ? argv[0] : "t9-installer")).fileName();

    CliOptions options;
    QString parseError;
    if (!parseCliOptions(arguments, &options, &parseError)) {
        // 解析失败时临时构造 QCoreApplication 安装翻译并重新解析一次，使错误信息与用法
        // 文本使用目标语言（解析本身无副作用，失败后立即退出）。
        QCoreApplication app(argc, argv);
        const QString language = preScanLanguage(arguments);
        t9::i18n::installTranslator(&app, t9::app_identity::installerExecutableName(),
                                    language.isEmpty() ? QStringLiteral("auto") : language);
        parseCliOptions(arguments, &options, &parseError);
        writeStderr(MainStrings::tr("参数错误：%1\n\n").arg(parseError));
        writeStderr(cliUsage(programName));
        return 2;
    }
    if (options.help || options.version) {
        QCoreApplication app(argc, argv);
        applyLanguage(app, options);
        if (options.help) {
            writeStdout(cliUsage(programName));
        } else {
            writeStdout(cliVersion());
        }
        return 0;
    }

    const bool headless = options.mode == RunMode::Check || options.mode == RunMode::Install
        || options.mode == RunMode::Uninstall || options.mode == RunMode::DepsPlan
        || options.mode == RunMode::InstallDeps;

    if (headless) {
        QCoreApplication app(argc, argv);
        app.setOrganizationName(QStringLiteral("t9"));
        app.setApplicationName(QStringLiteral("t9-installer"));
        app.setApplicationVersion(QStringLiteral(T9_LINUX_VERSION));
        applyLanguage(app, options);

        HeadlessContext context;
        context.environment = QProcessEnvironment::systemEnvironment();
        context.appDir = applicationDirectory();
        context.detectRunning = true;

        HeadlessResult result;
        switch (options.mode) {
        case RunMode::Check:
            result = runHeadlessCheck(options, context);
            break;
        case RunMode::Install:
            result = runHeadlessInstall(options, context);
            break;
        case RunMode::Uninstall:
            result = runHeadlessUninstall(options, context);
            break;
        case RunMode::DepsPlan:
            result = runHeadlessDepsPlan(options, context);
            break;
        case RunMode::InstallDeps:
            result = runHeadlessInstallDeps(options, context);
            break;
        default:
            break;
        }
        writeStdout(result.standardOutput);
        writeStderr(result.standardError);
        return result.exitCode;
    }

    // GUI 模式（普通窗口 / 离屏截图 / 离屏自检）使用 DTK DApplication。
    Dtk::Widget::DApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("t9"));
    applyLanguage(app, options);
    app.setApplicationName(t9::app_identity::installerExecutableName());
    app.setApplicationVersion(QStringLiteral(T9_LINUX_VERSION));
    app.setApplicationDisplayName(t9::app_identity::installerDisplayName());
    app.setDesktopFileName(t9::app_identity::installerDesktopFileId());
    ensurePrefixIconThemePath();
    app.setWindowIcon(QIcon::fromTheme(t9::app_identity::installerIconName()));

    if (options.mode == RunMode::Screenshot) {
        InstallerWindow window(makeWindowOptions(options));
        window.resize(940, 760);
        window.show();
        processUiEvents(12);

        const QString output = QFileInfo(options.outputPath).absoluteFilePath();
        const QDir parentDir = QFileInfo(output).absoluteDir();
        if (!parentDir.exists() && !QDir().mkpath(parentDir.absolutePath())) {
            writeStderr(MainStrings::tr("无法创建截图输出目录：%1\n").arg(parentDir.absolutePath()));
            return 1;
        }
        const QPixmap pixmap = window.grab();
        if (pixmap.isNull() || !pixmap.save(output, "PNG")) {
            writeStderr(MainStrings::tr("截图保存失败：%1\n").arg(output));
            return 1;
        }
        writeStdout(MainStrings::tr("截图已保存：%1（%2×%3）\n").arg(output).arg(pixmap.width()).arg(pixmap.height()));
        return 0;
    }

    if (options.mode == RunMode::SelfTest) {
        return runSelfTest(options);
    }

    InstallerWindow window(makeWindowOptions(options));
    window.show();
    return app.exec();
}
