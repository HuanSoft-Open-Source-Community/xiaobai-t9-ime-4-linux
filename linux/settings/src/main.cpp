// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 控制中心入口。支持 --page 起始页与 --screenshot PNG 离屏截图。
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QDir>
#include <QPixmap>
#include <QProcessEnvironment>
#include <QStringList>

#include <cstdio>

#include <DApplication>

#include "diagnose_page.h"
#include "mainwindow.h"
#include "quick_phrase_page.h"
#include "settings_instance_activation.h"
#include "skin_page.h"
#include "status_page.h"
#include "t9_settings_page.h"
#include "t9linux/app_identity.h"
#include "t9linux/i18n.h"
#include "t9linux/version.h"
#include "t9linux/window_chrome.h"
#include "t9linux/xdg_paths.h"

namespace {

void writeStderrLine(const QString &text)
{
    const QByteArray bytes = (text + QLatin1Char('\n')).toUtf8();
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
    std::fflush(stderr);
}

/// 读取命令行中的 --lang（用于在 QCommandLineParser 处理 --help 前加载翻译）。
QString requestedLanguageFromArguments(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--lang")) {
            return i + 1 < argc ? QString::fromLocal8Bit(argv[i + 1]) : QStringLiteral("auto");
        }
        if (arg.startsWith(QLatin1String("--lang="))) {
            return arg.mid(7);
        }
    }
    return QStringLiteral("auto");
}

} // namespace

int main(int argc, char *argv[])
{
    const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // DTK5（UOS 20）：在 DApplication 构造前按需启用 DXCB，使 DTK 标题栏替换系统标题栏；
    // 显式 offscreen/minimal/wayland 平台保持原样。DTK6/Deepin 25 无需处理。
    t9::window_chrome::loadDxcbIfEligible(environment);

    Dtk::Widget::DApplication app(argc, argv);
    const t9::i18n::TranslationResult translation = t9::i18n::installTranslator(
        &app, t9::app_identity::settingsExecutableName(), requestedLanguageFromArguments(argc, argv),
        environment);
    Q_UNUSED(translation);

    const QIcon appIcon = t9::app_identity::applicationIcon(
        t9::app_identity::settingsIconName(), t9::i18n::runtimeApplicationDirectory());
    app.setApplicationName(t9::app_identity::settingsExecutableName());
    app.setApplicationDisplayName(t9::app_identity::settingsDisplayName());
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));
    app.setApplicationVersion(QString::fromLatin1(T9_LINUX_VERSION));
    app.setDesktopFileName(t9::app_identity::settingsDesktopFileId());
    app.setWindowIcon(appIcon);
    t9::window_chrome::configureApplicationAbout(
        &app, t9::app_identity::settingsDisplayName(), appIcon,
        QString::fromLatin1(T9_LINUX_VERSION),
        QCoreApplication::translate(
            "SettingsCli", "Linux 上的小白 T9 输入法设置与诊断工具，所有写入仅限当前用户目录。"),
        QStringLiteral("https://t9.xiaobai.pro/"),
        QCoreApplication::translate("SettingsCli", "GNU GPL v3（GPL-3.0-or-later）"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QCoreApplication::translate(
        "SettingsCli", "小白 T9 控制中心：状态概览、T9 设置、快捷短语、皮肤、诊断与修复。所有写入仅发生在用户 XDG 目录。"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption screenshotOption(
        QStringList{QStringLiteral("screenshot")},
        QCoreApplication::translate(
            "SettingsCli", "渲染窗口到 PNG 文件后退出（隐式启用离线模式；可配合 QT_QPA_PLATFORM=offscreen）。"),
        QStringLiteral("path"));
    QCommandLineOption pageOption(
        QStringList{QStringLiteral("page")},
        QCoreApplication::translate("SettingsCli", "起始页面：status、t9、phrase、skin、diagnose（默认 status）。"),
        QStringLiteral("page"), QStringLiteral("status"));
    QCommandLineOption offlineOption(
        QStringList{QStringLiteral("offline")},
        QCoreApplication::translate(
            "SettingsCli", "离线模式：跳过运行态探测，并禁用写入与外部命令（诊断仅做只读文件检查）。"));
    QCommandLineOption langOption(
        QStringList{QStringLiteral("lang")},
        QCoreApplication::translate(
            "SettingsCli", "界面语言：auto、zh_CN 或 en_US（默认 auto：T9_LANG、系统 locale，回退 zh_CN）。"),
        QStringLiteral("auto|zh_CN|en_US"), QStringLiteral("auto"));

    parser.addOption(screenshotOption);
    parser.addOption(pageOption);
    parser.addOption(offlineOption);
    parser.addOption(langOption);
    parser.process(app);

    bool languageOk = false;
    t9::i18n::canonicalLanguageTag(parser.value(langOption), &languageOk);
    if (!languageOk) {
        writeStderrLine(QCoreApplication::translate(
            "SettingsCli", "无效的 --lang 值：%1（仅支持 auto、zh_CN、en_US）")
                            .arg(parser.value(langOption)));
        return 2;
    }

    const QString page = parser.value(pageOption);
    static const QStringList pageNames{QStringLiteral("status"), QStringLiteral("t9"),
                                       QStringLiteral("phrase"), QStringLiteral("skin"),
                                       QStringLiteral("diagnose")};
    if (!pageNames.contains(page)) {
        writeStderrLine(QCoreApplication::translate(
            "SettingsCli", "未知页面：%1（可选：status、t9、phrase、skin、diagnose）")
                            .arg(page));
        return 2;
    }

    const bool screenshot = parser.isSet(screenshotOption);
    const bool offline = parser.isSet(offlineOption) || screenshot;
    const t9::XdgPaths paths(environment);
    const bool singleInstanceEnabled = !screenshot
                                       && !t9::settings_instance::isIsolatedTestEnvironment(environment);
    // 仅交互模式参与单实例；--screenshot 及 CTest 隔离夹具不参与竞争。
    QLocalServer *activationServer = nullptr;
    if (singleInstanceEnabled) {
        QString instanceError;
        const auto status = t9::settings_instance::acquire(
            t9::settings_instance::lockFilePath(environment), &activationServer, &instanceError);
        if (status == t9::settings_instance::AcquireResult::ActivatedExisting) {
            // 第二实例已成功请求既有窗口激活，正常退出（退出码 0）。
            return 0;
        }
        if (!instanceError.isEmpty())
            writeStderrLine(instanceError);
    }
    if (qEnvironmentVariableIsSet("T9_TEST_ACTIVATE_PID")
        && !qEnvironmentVariable("T9_TEST_ACTIVATE_PID").isEmpty()) {
        const QString srvName = t9::settings_instance::activationServerName(t9::settings_instance::lockFilePath(environment));
        const bool activated = t9::settings_instance::sendActivation(srvName);
        if (activated) {
            std::printf("%s\n", "ACTIVATED_EXISTING");
            std::fflush(stdout);
            return 0;
        }
    }

    t9::SettingsWindow window(paths, environment, offline);
    // 组合根：外壳保持通用，具体页面由入口按导航顺序注册。
    window.registerPage(QStringLiteral("status"),
                        QCoreApplication::translate("SettingsCli", "状态概览"),
                        new t9::StatusPage(paths, offline));
    window.registerPage(QStringLiteral("t9"), QCoreApplication::translate("SettingsCli", "T9 设置"),
                        new t9::T9SettingsPage(paths, offline));
    window.registerPage(QStringLiteral("phrase"), QCoreApplication::translate("SettingsCli", "快捷短语"),
                        new t9::QuickPhrasePage(paths, offline));
    window.registerPage(QStringLiteral("skin"), QCoreApplication::translate("SettingsCli", "皮肤"),
                        new t9::SkinPage(paths, offline));
    window.registerPage(QStringLiteral("diagnose"),
                        QCoreApplication::translate("SettingsCli", "诊断与修复"),
                        new t9::DiagnosePage(paths, offline));
    if (!window.selectPage(page)) {
        writeStderrLine(QCoreApplication::translate("SettingsCli", "无法切换到页面：%1").arg(page));
        return 2;
    }

    if (screenshot) {
        const QString path = parser.value(screenshotOption);
        if (path.isEmpty()) {
            writeStderrLine(QCoreApplication::translate("SettingsCli", "--screenshot 需要输出 PNG 路径"));
            return 2;
        }
        window.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 200);
        window.selectPage(page);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 200);
        const QPixmap pixmap = window.grab();
        if (pixmap.isNull() || !pixmap.save(path, "PNG")) {
            writeStderrLine(QCoreApplication::translate("SettingsCli", "无法保存截图：%1").arg(path));
            return 1;
        }
        return 0;
    }

    window.show();
    if (activationServer) {
        QObject::connect(activationServer, &QLocalServer::newConnection, &app, [&window, activationServer]() {
            while (QLocalSocket *socket = activationServer->nextPendingConnection()) {
                socket->readAll();
                socket->disconnectFromServer();
                socket->deleteLater();
            }
            window.show();
            window.raise();
            window.activateWindow();
        });
    }
    return app.exec();
}
