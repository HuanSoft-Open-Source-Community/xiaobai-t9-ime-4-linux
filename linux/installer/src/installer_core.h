// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 一键部署安装工具 - 安装器业务核心
//
// 本模块只依赖 libt9linux 公共 API 与 Qt Core，不依赖任何 GUI 控件，便于单元测试与
// 无显示环境（--check / --install / --uninstall / --deps-plan / --install-deps）复用。
// 所有写入通过 InstallService 的事务机制完成；环境检查为纯只读操作。
#pragma once

#include <QJsonObject>
#include <QList>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "installer_options.h"
#include "t9linux/environment.h"
#include "t9linux/framework.h"
#include "t9linux/install_service.h"
#include "t9linux/process.h"
#include "t9linux/transaction.h"

namespace t9 {
namespace installer {

// ---------------------------------------------------------------------------
// 诊断模型
// ---------------------------------------------------------------------------
enum class DiagStatus {
    Pass,
    Warning,
    Blocking,
    Info,
};

QString diagStatusId(DiagStatus status);
QString diagStatusLabel(DiagStatus status);

struct DiagItem {
    QString id;
    QString category;
    QString title;
    DiagStatus status = DiagStatus::Info;
    QString detail;
    QString suggestion;
};

// ---------------------------------------------------------------------------
// 资源定位与校验
// ---------------------------------------------------------------------------
struct ResourcePaths {
    /// 通过校验的方案源目录；未找到或无效时为空。
    QString schemeDir;
    QString schemeError;
    /// 通过校验的 Onboard 布局资源目录；未找到或无效时为空。
    QString resourcesDir;
    QString resourcesError;
    /// 实际搜索过的候选路径（按优先级排序），用于诊断与排错。
    QStringList schemeCandidates;
    QStringList resourceCandidates;
};

struct ResolveOptions {
    /// 非空时只检查该目录（用户显式指定），不做自动搜索。
    QString schemeDir;
    QString resourcesDir;
    /// 安装器可执行文件所在目录；为空时使用 QCoreApplication::applicationDirPath()。
    QString appDir;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
};

/// 本程序可执行文件所在目录（只读，语义同 t9::i18n::runtimeApplicationDirectory()）。
/// 常规启动等同于 QCoreApplication::applicationDirPath()；若通过 ELF 动态加载器显式启动
/// （如沙箱验证用的 ld-linux --library-path ... <程序>），/proc/self/exe 会指向加载器，
/// 此时从命令行参数中的程序路径推断真实目录，用于定位安装前缀 share/t9linux 资源。
QString applicationDirectory();

struct SchemeManifest {
    QString name;
    QString version;
    QString schema;
    QStringList files;
};

/// 解析并校验方案源目录（manifest.json、schema 合法性、清单文件存在且非符号链接）。
bool parseSchemeManifest(const QString &dir, SchemeManifest *manifest, QString *error);
bool validateSchemeDir(const QString &dir, QString *error, SchemeManifest *manifest = nullptr);

/// 校验 Onboard 布局资源目录：必须同时包含非空的 xiaobai-t9.onboard 与 xiaobai-t9.svg。
bool validateOnboardResources(const QString &dir, QString *error = nullptr);

/// 解析方案源目录与 Onboard 资源目录。仅允许三类来源（不自动搜索当前工作目录或源码树）：
///   显式参数 > 环境变量 T9_INSTALLER_SCHEME_DIR / T9_INSTALLER_RESOURCES_DIR >
///   安装后应用相对路径 <appDir>/../share/t9linux/{scheme,onboard}。
/// 所有候选路径经 XdgPaths::resolveSystemPath（T9_SYSROOT）映射后再校验。
ResourcePaths resolveResources(const ResolveOptions &options);

// ---------------------------------------------------------------------------
// 环境诊断（只读）
// ---------------------------------------------------------------------------
struct DiagnosticsOptions {
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    /// auto 对应 Unknown；指定 fcitx5/fcitx4 时若不可用会给出阻塞项。
    FcitxFramework preferredFramework = FcitxFramework::Unknown;
    QString schemeDir;
    QString resourcesDir;
    QString appDir;
    bool detectRunning = true;
};

struct DiagnosticsReport {
    Environment environment;
    ResourcePaths resources;
    QList<DiagItem> items;
    QStringList missingPackages;
    /// 建议的依赖安装命令（非 UOS：pkexec 命令；UOS 本地流程见 dependencyUsesSystemInstaller）。
    Command dependencyCommand;
    QString dependencyCommandError;
    bool dependencyCommandValid = false;
    /// true：UOS 环境走 apt download 到临时目录 + 系统软件包安装器（无需开发者模式）。
    bool dependencyUsesSystemInstaller = false;
    QString dependencySystemInstallerPath;
    QList<TransactionRecord> installTransactions;
    SchemeManifest manifest;
    bool schemeValid = false;
    bool onboardResourcesValid = false;
    /// 请求的框架（"auto" / "fcitx5" / "fcitx4"）。
    QString requestedFramework = QStringLiteral("auto");
    /// 最终选定并用于安装的框架；未检测到任何框架时为 Unknown。
    FcitxFramework selectedFramework = FcitxFramework::Unknown;
    bool selectionValid = true;

    int countByStatus(DiagStatus status) const;
    int passCount() const { return countByStatus(DiagStatus::Pass); }
    int warningCount() const { return countByStatus(DiagStatus::Warning); }
    int blockingCount() const { return countByStatus(DiagStatus::Blocking); }
    int infoCount() const { return countByStatus(DiagStatus::Info); }
    QStringList blockingMessages() const;
    QStringList warningMessages() const;
    /// 不存在阻塞项时环境满足安装条件（提醒项不阻止安装）。
    bool installReady() const { return blockingCount() == 0; }
    bool hasInstallTransactions() const { return !installTransactions.isEmpty(); }
};

/// 执行完整环境检查。只读：不会创建目录、不写文件、不执行安装/部署命令；
/// 仅在检测到 fcitx5 守护进程运行时调用 `fcitx5-remote -n` 读取当前输入法名称；
/// fcitx4 的 fcitx-remote 不支持 -n，不执行查询。
DiagnosticsReport buildDiagnostics(const DiagnosticsOptions &options);

// ---------------------------------------------------------------------------
// 安装请求构造
// ---------------------------------------------------------------------------
struct InstallOptions {
    bool enableSchema = true;
    bool configureFcitx = true;
    bool deployRime = true;
    bool reloadFcitx = true;
    bool installOnboard = true;
    bool force = false;
    int deployTimeoutMs = 180000;
    int reloadTimeoutMs = 5000;
};

/// 将诊断结果与用户选项转换为 InstallRequest（调用 InstallService::populateRequest）。
/// 环境存在阻塞项、方案源无效、未选定框架或要求安装 Onboard 但资源无效时返回 false。
bool buildInstallRequest(const DiagnosticsReport &report, const InstallOptions &options,
                         InstallRequest *request, QString *error);

/// 构造 pkexec 依赖安装命令；无缺失依赖或缺少 pkexec/包管理器时返回 false。
bool buildDependencyInstallCommand(const DiagnosticsReport &report, const QProcessEnvironment &environment,
                                   Command *command, QString *error);

// ---------------------------------------------------------------------------
// 序列化与文本格式化
// ---------------------------------------------------------------------------
QJsonObject diagnosticsToJson(const DiagnosticsReport &report);
QJsonObject installResultToJson(const InstallResult &result);
QJsonObject uninstallResultToJson(const UninstallResult &result);
QJsonObject installRequestToJson(const InstallRequest &request);

QString formatDiagnosticsText(const DiagnosticsReport &report);
QString formatInstallLog(const InstallRequest &request, const InstallResult &result);
QString formatInstallResultText(const InstallResult &result);
QString formatUninstallResultText(const UninstallResult &result);

// ---------------------------------------------------------------------------
// 非交互入口（供 main 与集成测试调用）
// ---------------------------------------------------------------------------
struct HeadlessContext {
    /// 诊断使用的进程环境；子进程（fcitx-remote、rime_deployer 等）继承当前进程环境，
    /// 因此隔离验证时应以隔离环境启动整个安装器进程（或在测试中同步设置进程环境）。
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QString appDir;
    bool detectRunning = true;
};

struct HeadlessResult {
    int exitCode = 0;
    QString standardOutput;
    QString standardError;
};

HeadlessResult runHeadlessCheck(const CliOptions &options, const HeadlessContext &context);
HeadlessResult runHeadlessInstall(const CliOptions &options, const HeadlessContext &context);
HeadlessResult runHeadlessUninstall(const CliOptions &options, const HeadlessContext &context);
HeadlessResult runHeadlessDepsPlan(const CliOptions &options, const HeadlessContext &context);
HeadlessResult runHeadlessInstallDeps(const CliOptions &options, const HeadlessContext &context);

/// 命令行框架参数与枚举互转。
FcitxFramework frameworkFromCli(const QString &value);
QString frameworkCliValue(FcitxFramework framework);

} // namespace installer
} // namespace t9
