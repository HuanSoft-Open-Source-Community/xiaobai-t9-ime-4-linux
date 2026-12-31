// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QProcess>
#include <QThread>
#include <QDebug>

#include "t9linux/app_identity.h"
#include "t9linux/fcitx_controller.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/process.h"
#include "t9linux/rime_deployer.h"
#include "t9linux/rime_patch.h"
#include "t9linux/rime_runtime.h"
#include "t9linux/transaction.h"

namespace t9 {

namespace {

const QString kKeyPageSize = QStringLiteral("menu/page_size");
constexpr int kDeployMutexWaitMs = 1500;
constexpr int kCommandTimeoutMs = 30000;
constexpr int kStartWaitAttempts = 30;

/// 可审计的操作记录：动作名 + 时间戳，不写真实用户配置，供 t7 隔离复现时
/// 判定 22:44:09 引擎启动的精确触发源（契约 §2.10 未决问题 1）。
void logOperation(const char *action)
{
    const QDateTime now = QDateTime::currentDateTime();
    qInfo().noquote() << QStringLiteral("[t9-settings-operation] %1 %2")
                             .arg(now.toString(Qt::ISODateWithMs),
                                  QString::fromLatin1(action));
}

bool readTextFile(const QString &path, bool *exists, QByteArray *content, QString *error)
{
    *exists = false;
    content->clear();
    const QFileInfo info(path);
    if (!info.exists()) {
        return true;
    }
    *exists = true;
    if (!info.isFile()) {
        if (error) {
            *error = SettingsService::tr("路径不是普通文件：%1").arg(path);
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = SettingsService::tr("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    *content = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = SettingsService::tr("读取 %1 失败：%2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

QString processFailureDetail(const ProcessResult &process, const QString &fallback)
{
    if (!process.errorString.isEmpty()) {
        return process.errorString;
    }
    const QString err = process.stderrText().trimmed();
    if (!err.isEmpty()) {
        return err.left(400);
    }
    const QString out = process.stdoutText().trimmed();
    if (!out.isEmpty()) {
        return out.left(400);
    }
    if (process.timedOut) {
        return SettingsService::tr("命令超时");
    }
    if (!process.started) {
        return SettingsService::tr("命令未能启动");
    }
    if (!fallback.isEmpty()) {
        return fallback;
    }
    return SettingsService::tr("退出码 %1").arg(process.exitCode);
}

} // namespace

SettingsService::SettingsService(const XdgPaths &paths, const Environment &environment)
    : paths_(paths), environment_(environment)
{
}

SettingsLoadResult SettingsService::loadSettings() const
{
    SettingsStore store(paths_, environment_.activeFramework);
    return store.load();
}

bool SettingsService::fcitxRunningNow(QString *error)
{
    FcitxController controller(environment_.activeFramework, paths_);
    if (!controller.isSupported()) {
        if (error) {
            *error = tr("未检测到受支持的输入法框架");
        }
        return false;
    }
    return controller.isRunning(error);
}

OperationResult SettingsService::runDeploy()
{
    OperationResult out;
    out.title = tr("重新部署 Rime");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4），无法确定 Rime 用户目录");
        return out;
    }
    if (environment_.activeFramework == FcitxFramework::Fcitx4) {
        return runDeployFcitx4Safely();
    }
    logOperation("runDeploy:begin");
    DeployMutex mutex(paths_.deployLockFilePath());
    QString mutexError;
    if (!mutex.tryLock(kDeployMutexWaitMs, &mutexError)) {
        out.detail = mutexError;
        logOperation("runDeploy:lock-contention");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const QString userDir = controller.rimeUserDir();
    if (userDir.isEmpty()) {
        out.detail = tr("无法确定 Rime 用户目录");
        return out;
    }
    const QString sharedDir = environment_.rime.rimeSharedDataDirs.isEmpty()
            ? RimeDeployer::detectSharedDataDir(paths_)
            : environment_.rime.rimeSharedDataDirs.first();
    if (sharedDir.isEmpty()) {
        out.detail = tr("未找到 Rime 共享数据目录（/usr/share/rime-data），无法部署");
        return out;
    }
    RimeDeployRequest request;
    request.userDataDir = userDir;
    request.sharedDataDir = sharedDir;
    request.deployerPath = environment_.rime.rimeDeployerPath;
    if (request.deployerPath.isEmpty()) {
        request.deployerPath = RimeDeployer::resolveDeployer(paths_.environment());
    }
    if (request.deployerPath.isEmpty()) {
        out.detail = tr("未找到 rime_deployer 可执行文件，无法部署（通常由 librime-bin 提供）");
        return out;
    }
    request.timeoutMs = 180000;
    // 外层 runDeploy() 已持有同一把 DeployMutex（覆盖整个部署窗口），内层复用该锁。
    request.lockFilePath = QStringLiteral("__held_by_settings_outer_mutex__");

    const RimeDeployResult result = RimeDeployer::deploy(request, paths_.environment());
    out.warnings = result.warnings;
    if (!result.success) {
        QString reason = result.error;
        if (reason.isEmpty()) {
            reason = result.fatalLogMessages.isEmpty()
                    ? processFailureDetail(result.process, QString())
                    : result.fatalLogMessages.join(QStringLiteral("；")).left(500);
        }
        out.detail = tr("部署命令：%1\n%2")
                         .arg(result.commandDisplay.isEmpty() ? tr("（未执行）") : result.commandDisplay,
                              reason.isEmpty() ? tr("rime_deployer 失败") : reason);
        return out;
    }
    out.ok = true;
    QString detail = tr("Rime 部署成功");
    if (!result.deploySummary.isEmpty()) {
        detail += tr("：%1").arg(result.deploySummary.trimmed());
    }
    if (result.nonFatalCount > 0) {
        detail += tr("（非致命告警 %1 条）").arg(result.nonFatalCount);
    }
    if (result.warnings.size() > 1) {
        detail += QLatin1Char('\n') + result.warnings.join(QLatin1Char('\n'));
    }
    out.detail = detail;
    return out;
}

OperationResult SettingsService::runDeployFcitx4Safely()
{
    OperationResult out;
    out.title = tr("重新部署 Rime");
    logOperation("runDeployFcitx4Safely:begin");
    DeployMutex mutex(paths_.deployLockFilePath());
    QString mutexError;
    if (!mutex.tryLock(kDeployMutexWaitMs, &mutexError)) {
        out.detail = mutexError;
        logOperation("runDeployFcitx4Safely:lock-contention");
        return out;
    }
    FcitxController controller(FcitxFramework::Fcitx4, paths_);
    const QString userDir = controller.rimeUserDir();
    if (userDir.isEmpty()) {
        out.detail = tr("无法确定 Rime 用户目录");
        return out;
    }
    const QString sharedDir = environment_.rime.rimeSharedDataDirs.isEmpty()
            ? RimeDeployer::detectSharedDataDir(paths_)
            : environment_.rime.rimeSharedDataDirs.first();
    if (sharedDir.isEmpty()) {
        out.detail = tr("未找到 Rime 共享数据目录（/usr/share/rime-data），无法部署");
        return out;
    }
    QString deployerPath = environment_.rime.rimeDeployerPath;
    if (deployerPath.isEmpty()) {
        deployerPath = RimeDeployer::resolveDeployer(paths_.environment());
    }
    if (deployerPath.isEmpty()) {
        out.detail = tr("未找到 rime_deployer 可执行文件，无法部署（通常由 librime-bin 提供）");
        return out;
    }

    // UOS 20 真实故障模式：fcitx-rime 持有 xiaobai_simp.userdb/LOCK 时收到
    // fcitx-remote -r，其 user_db_recovery_task 与守护进程自身争抢 LOCK 并新建空 userdb。
    // 因此 fcitx4 部署必须先停 fcitx，再部署，最后启动；全程不触碰 userdb/LOCK/.old。
    bool stopped = false;
    QString runningError;
    const bool wasRunning = controller.isRunning(&runningError);
    if (runningError.isEmpty() && wasRunning) {
        const ProcessResult stop = controller.exitDaemon(kCommandTimeoutMs);
        if (!stop.success()) {
            out.detail = tr("停止 %1 失败，已取消部署以避免 userdb 锁冲突：%2")
                             .arg(controller.displayName(),
                                  processFailureDetail(stop, tr("退出码 %1").arg(stop.exitCode)));
            return out;
        }
        stopped = true;
        bool exited = false;
        for (int i = 0; i < kStartWaitAttempts; ++i) {
            if (!controller.isRunning(nullptr, 1000)) {
                exited = true;
                break;
            }
            QThread::msleep(100);
        }
        if (!exited) {
            out.detail = tr("停止 %1 后等待守护进程退出超时，已取消部署以避免 userdb 锁冲突")
                             .arg(controller.displayName());
            return out;
        }
    }

    RimeDeployRequest request;
    request.userDataDir = userDir;
    request.sharedDataDir = sharedDir;
    request.deployerPath = deployerPath;
    request.timeoutMs = 180000;
    // 外层 runDeployFcitx4Safely() 已从「停 fcitx」前开始持有 DeployMutex，
    // 内层部署复用同一把锁，避免不同实例竞争已持有的锁导致长时间等待。
    request.lockFilePath = QStringLiteral("__held_by_settings_outer_mutex__");
    const RimeDeployResult result = RimeDeployer::deploy(request, paths_.environment());
    out.warnings = result.warnings;
    if (!result.success) {
        QString reason = result.error;
        if (reason.isEmpty()) {
            reason = result.fatalLogMessages.isEmpty()
                    ? processFailureDetail(result.process, QString())
                    : result.fatalLogMessages.join(QStringLiteral("；")).left(500);
        }
        out.detail = tr("部署命令：%1\n%2")
                         .arg(result.commandDisplay.isEmpty() ? tr("（未执行）") : result.commandDisplay,
                              reason.isEmpty() ? tr("rime_deployer 失败") : reason);
        if (stopped) {
            const ProcessResult restart = controller.start(kCommandTimeoutMs);
            if (restart.success()) {
                out.warnings.append(tr("部署失败，已重新启动 %1").arg(controller.displayName()));
            } else {
                out.warnings.append(tr("部署失败，且重新启动 %1 失败：%2")
                                            .arg(controller.displayName(),
                                                 processFailureDetail(restart, QString())));
            }
        }
        return out;
    }

    out.ok = true;
    QString detail = tr("Rime 部署成功");
    if (!result.deploySummary.isEmpty()) {
        detail += tr("：%1").arg(result.deploySummary.trimmed());
    }
    if (result.nonFatalCount > 0) {
        detail += tr("（非致命告警 %1 条）").arg(result.nonFatalCount);
    }
    if (result.warnings.size() > 1) {
        detail += QLatin1Char('\n') + result.warnings.join(QLatin1Char('\n'));
    }
    if (stopped) {
        const ProcessResult restart = controller.start(kCommandTimeoutMs);
        if (!restart.success()) {
            out.ok = false;
            out.detail = tr("Rime 部署成功，但启动 %1 失败：%2\n%3")
                             .arg(controller.displayName(),
                                  processFailureDetail(restart, tr("退出码 %1").arg(restart.exitCode)),
                                  detail);
            return out;
        }
        detail += tr("；已重新启动 %1").arg(controller.displayName());
    }
    out.detail = detail;
    return out;
}

OperationResult SettingsService::runReload()
{
    OperationResult out;
    out.title = tr("重载 fcitx");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    logOperation("runReload:begin");
    DeployMutex mutex(paths_.deployLockFilePath());
    QString mutexError;
    if (!mutex.tryLock(kDeployMutexWaitMs, &mutexError)) {
        out.detail = mutexError;
        logOperation("runReload:lock-contention");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    QString runningError;
    if (!controller.isRunning(&runningError)) {
        out.detail = runningError.isEmpty()
                ? tr("%1 未运行，无法重载配置").arg(controller.displayName())
                : tr("%1 未运行，无法重载配置：%2")
                          .arg(controller.displayName(), runningError);
        return out;
    }
    // controller.reload() 内部会再次确认运行状态后执行 -r，形成重载前二次确认。
    const ProcessResult process = controller.reload(kCommandTimeoutMs);
    if (!process.success()) {
        out.detail = tr("重载 %1 失败：%2")
                         .arg(controller.displayName(),
                              processFailureDetail(process,
                                                   tr("退出码 %1").arg(process.exitCode)));
        return out;
    }
    out.ok = true;
    out.detail = tr("已重载 %1 配置").arg(controller.displayName());
    return out;
}

OperationResult SettingsService::deployRime()
{
    return runDeploy();
}

OperationResult SettingsService::reloadFcitx()
{
    OperationResult out;
    out.title = tr("重载 fcitx");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    QString runningError;
    if (!fcitxRunningNow(&runningError)) {
        out.detail = runningError.isEmpty()
                ? tr("%1 未运行，无法重载配置").arg(fcitxFrameworkDisplayName(environment_.activeFramework))
                : tr("%1 未运行，无法重载配置：%2")
                          .arg(fcitxFrameworkDisplayName(environment_.activeFramework), runningError);
        return out;
    }
    return runReload();
}

OperationResult SettingsService::startFcitx()
{
    OperationResult out;
    out.title = tr("启动 fcitx");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const ProcessResult process = controller.start(5000);
    if (!process.success()) {
        out.detail = tr("启动 %1 失败：%2")
                         .arg(controller.displayName(), processFailureDetail(process, QString()));
        return out;
    }
    out.ok = true;
    out.detail = tr("已启动 %1").arg(controller.displayName());
    return out;
}

OperationResult SettingsService::activateRime()
{
    OperationResult out;
    out.title = tr("切换到 rime 输入法");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const ProcessResult process = controller.activateInputMethod(QStringLiteral("rime"), 5000);
    if (!process.success()) {
        out.detail = tr("切换输入法失败：%1")
                         .arg(processFailureDetail(process, tr("退出码 %1").arg(process.exitCode)));
        return out;
    }
    out.ok = true;
    out.detail = tr("已请求 %1 切换到 rime 输入法").arg(controller.displayName());
    return out;
}

OperationResult SettingsService::startOnboard()
{
    OperationResult out;
    out.title = tr("启动屏幕键盘");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4），无法确定 Onboard 用户目录");
        return out;
    }
    OnboardAdapter adapter(paths_);
    if (!adapter.isInstalled()) {
        out.detail = tr("未安装 onboard，请先通过部署安装器安装依赖");
        return out;
    }
    if (!adapter.isLayoutAvailable(QStringLiteral("xiaobai-t9"))) {
        out.detail = tr("未安装 xiaobai-t9 用户布局（需要 xiaobai-t9.onboard 与 xiaobai-t9.svg），"
                        "请先通过部署安装器安装屏幕键盘布局");
        return out;
    }
    OnboardLaunchOptions options;
    options.layout = QStringLiteral("xiaobai-t9");
    options.size = QStringLiteral("380x413");
    QString error;
    if (!adapter.start(options, &error)) {
        out.detail = error.isEmpty() ? tr("无法启动 onboard") : error;
        return out;
    }
    out.ok = true;
    out.detail = tr("已启动 Onboard（布局 xiaobai-t9，尺寸 380x413）");
    return out;
}

OperationResult SettingsService::setOnboardDefaultLayout()
{
    OperationResult out;
    out.title = tr("设为默认 Onboard 布局");
    const QString layout = QStringLiteral("xiaobai-t9");
    OnboardAdapter adapter(paths_);
    if (!adapter.isInstalled()) {
        out.detail = tr("未安装 onboard，请先通过部署安装器安装依赖");
        return out;
    }
    if (!adapter.isLayoutAvailable(layout)) {
        out.detail = tr("未安装 %1 用户布局（需要 xiaobai-t9.onboard 与 xiaobai-t9.svg），"
                        "请先通过部署安装器安装屏幕键盘布局").arg(layout);
        return out;
    }
    QString error;
    const Command command = adapter.setLayoutCommand(layout, &error);
    if (!command.isValid()) {
        out.detail = error.isEmpty() ? tr("无法构建 gsettings 命令") : error;
        return out;
    }
    const ProcessResult process = Process::run(command, 5000);
    if (!process.success()) {
        out.detail = tr("写入 Onboard 默认布局失败：%1")
                         .arg(processFailureDetail(process, tr("退出码 %1").arg(process.exitCode)));
        return out;
    }
    out.ok = true;
    out.detail = tr("已请求将用户级 Onboard 默认布局设为 %1（gsettings org.onboard layout；"
                    "重新启动 Onboard 后生效）").arg(layout);
    return out;
}

OperationResult SettingsService::openInstaller()
{
    OperationResult out;
    out.title = tr("打开部署安装器");
    const QString name = app_identity::installerExecutableName();
    QString program = Executables::find(name, paths_.environment());
    if (program.isEmpty()) {
        const QString candidate = QDir(QCoreApplication::applicationDirPath()).filePath(name);
        if (QFileInfo(candidate).isExecutable()) {
            program = candidate;
        }
    }
    if (program.isEmpty()) {
        out.detail = tr("未找到 t9-installer 部署安装器，请先构建或安装部署安装器");
        return out;
    }
    if (!QProcess::startDetached(program, QStringList())) {
        out.detail = tr("启动部署安装器失败：%1").arg(program);
        return out;
    }
    out.ok = true;
    out.detail = tr("已启动部署安装器（%1）").arg(program);
    return out;
}

void SettingsService::finishAfterWrite(ApplySettingsResult *result, bool rimeChanged, bool deployRequested,
                                       bool reloadRequested, QStringList *parts)
{
    result->ok = true;
    result->rimeChanged = rimeChanged;
    if (!rimeChanged) {
        parts->append(tr("仅修改了编码展示开关（bmzs.txt），无需重新部署 Rime"));
        return;
    }
    if (!deployRequested) {
        parts->append(tr("已跳过 Rime 部署"));
        return;
    }
    // 由 runDeploy() 统一持有部署互斥锁，直至本批次部署与后续重载全部完成。
    const OperationResult dep = runDeploy();
    result->deployed = dep.ok;
    result->warnings += dep.warnings;
    if (!dep.ok) {
        result->ok = false;
        parts->append(tr("Rime 部署失败：%1").arg(dep.detail));
        return;
    }
    parts->append(tr("Rime 已重新部署"));
    if (!reloadRequested) {
        parts->append(tr("已跳过重载 fcitx"));
        return;
    }
    // fcitx4 的 runDeployFcitx4Safely() 已按「停止→部署→启动」顺序完成，
    // 不能再发 -r：这会让 fcitx-rime 在守护进程内再次恢复用户词库并争抢 userdb/LOCK。
    // fcitx5 的 runDeploy() 未触碰守护进程，仍按原流程重载。
    if (environment_.activeFramework == FcitxFramework::Fcitx4) {
        parts->append(tr("已通过停止→部署→启动使 fcitx4 读取新配置，无需额外重载"));
        return;
    }
    QString runningError;
    if (!fcitxRunningNow(&runningError)) {
        result->warnings << tr("fcitx 未运行，跳过重载（启动后读取新配置）");
        parts->append(tr("fcitx 未运行，跳过重载（启动后生效）"));
        return;
    }
    const OperationResult rel = runReload();
    result->reloaded = rel.ok;
    result->warnings += rel.warnings;
    if (!rel.ok) {
        result->ok = false;
        parts->append(tr("fcitx 重载失败：%1").arg(rel.detail));
        return;
    }
    parts->append(tr("fcitx 已重载"));
}

ApplySettingsResult SettingsService::applySettings(const T9Settings &settings, bool deploy, bool reload)
{
    ApplySettingsResult out;
    out.title = tr("应用设置");
    out.settings = settings;
    SettingsStore store(paths_, environment_.activeFramework);
    const SettingsApplyResult saved = store.apply(settings, QStringLiteral("t9-settings-apply"));
    if (!saved.ok) {
        out.detail = saved.error;
        return out;
    }
    out.changed = saved.changed;
    out.changedPaths = saved.changedPaths;
    out.settings = saved.settings;
    if (!saved.changed) {
        out.ok = true;
        out.detail = tr("设置未变化，无需写入或重新部署");
        return out;
    }
    QStringList parts;
    parts << tr("设置已保存到用户 Rime 目录（%1）").arg(saved.changedPaths.join(QStringLiteral("、")));
    finishAfterWrite(&out, saved.rimeChanged, deploy, reload, &parts);
    if (!out.ok) {
        // 契约 §2.4：已提交的写入绝不自动回滚；提示配置已保留但未生效，可由用户重试或手动重启。
        out.warnings.append(tr("部署/重载失败，配置已保留但未生效，可重试或手动重启 fcitx"));
    }
    out.detail = parts.join(QStringLiteral("；"));
    return out;
}

ApplySettingsResult SettingsService::applyQuickPhrases(const QuickPhrases &phrases, bool deploy, bool reload)
{
    ApplySettingsResult out;
    out.title = tr("保存快捷短语");
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4），无法写入快捷短语词库");
        return out;
    }
    QuickPhraseStore store(paths_, environment_.activeFramework);
    const QuickPhraseSaveResult saved = store.save(phrases, QStringLiteral("t9-quick-phrase"));
    if (!saved.ok) {
        out.detail = saved.error;
        return out;
    }
    out.changed = saved.changed;
    out.changedPaths = saved.changedPaths;
    out.warnings = saved.warnings;
    if (!saved.changed) {
        out.ok = true;
        out.detail = tr("快捷短语未变化，无需写入或重新部署");
        return out;
    }
    QStringList parts;
    parts << tr("快捷短语已保存到用户 Rime 词库（%1）").arg(saved.path);
    finishAfterWrite(&out, true, deploy, reload, &parts);
    if (!out.ok) {
        out.warnings.append(tr("部署/重载失败，快捷短语已保留但未生效，可重试或手动重启 fcitx"));
    }
    out.detail = parts.join(QStringLiteral("；"));
    return out;
}

ApplySettingsResult SettingsService::resetDefaults(bool deploy, bool reload)
{
    ApplySettingsResult out;
    out.title = tr("恢复 T9 默认设置");
    out.settings = T9Settings::defaults();
    if (!isSupported()) {
        out.detail = tr("未检测到受支持的输入法框架（fcitx5/fcitx4），无法写入用户补丁");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const QString dir = controller.rimeUserDir();
    if (dir.isEmpty()) {
        out.detail = tr("无法确定 Rime 用户目录");
        return out;
    }
    const QString defaultPath = QDir(dir).filePath(QStringLiteral("default.custom.yaml"));
    const QString schemaPath = QDir(dir).filePath(QStringLiteral("xiaobai_simp.custom.yaml"));
    const QString bmzsPath = QDir(dir).filePath(QStringLiteral("bmzs.txt"));

    bool defaultExists = false;
    QByteArray defaultContent;
    QString error;
    if (!readTextFile(defaultPath, &defaultExists, &defaultContent, &error)) {
        out.detail = error;
        return out;
    }
    bool schemaExists = false;
    QByteArray schemaContent;
    if (!readTextFile(schemaPath, &schemaExists, &schemaContent, &error)) {
        out.detail = error;
        return out;
    }
    bool bmzsExists = false;
    QByteArray bmzsContent;
    if (!readTextFile(bmzsPath, &bmzsExists, &bmzsContent, &error)) {
        out.detail = error;
        return out;
    }

    QByteArray defaultRemoved;
    bool defaultChanged = false;
    if (defaultExists) {
        if (!RimeCustomPatch::removeKeys(defaultContent, QStringList() << kKeyPageSize,
                                         &defaultRemoved, &error)) {
            out.detail = tr("移除 default.custom.yaml 受管键失败：%1").arg(error);
            return out;
        }
        defaultChanged = defaultRemoved != defaultContent;
    }
    QByteArray schemaRemoved;
    bool schemaChanged = false;
    if (schemaExists) {
        if (!RimeCustomPatch::removeKeys(schemaContent, SettingsStore::managedSchemaKeys(),
                                         &schemaRemoved, &error)) {
            out.detail = tr("移除 xiaobai_simp.custom.yaml 受管键失败：%1").arg(error);
            return out;
        }
        schemaChanged = schemaRemoved != schemaContent;
    }
    const bool bmzsChanged = bmzsExists;

    if (!defaultChanged && !schemaChanged && !bmzsChanged) {
        out.ok = true;
        out.detail = tr("T9 设置已是默认值，无需写入或重新部署");
        return out;
    }

    FileTransaction tx(paths_, QStringLiteral("t9-settings-reset"));
    if (!tx.begin(&error)) {
        out.detail = error;
        return out;
    }
    if (defaultChanged && !tx.writeFile(defaultPath, defaultRemoved, 0644, &error)) {
        tx.rollback();
        out.detail = error;
        return out;
    }
    if (schemaChanged && !tx.writeFile(schemaPath, schemaRemoved, 0644, &error)) {
        tx.rollback();
        out.detail = error;
        return out;
    }
    if (bmzsChanged && !tx.removeFile(bmzsPath, &error)) {
        tx.rollback();
        out.detail = error;
        return out;
    }
    if (!tx.commit(&error)) {
        tx.rollback();
        out.detail = error;
        return out;
    }

    out.changed = true;
    out.changedPaths = tx.changedPaths();
    QStringList parts;
    parts << tr("已移除 T9 受管设置（%1）").arg(out.changedPaths.join(QStringLiteral("、")));
    finishAfterWrite(&out, defaultChanged || schemaChanged, deploy, reload, &parts);
    if (!out.ok) {
        // 契约 §2.4：已提交的写入绝不自动回滚；提示配置已保留但未生效，可由用户重试或手动重启。
        out.warnings.append(tr("部署/重载失败，配置已保留但未生效，可重试或手动重启 fcitx"));
    }
    out.detail = parts.join(QStringLiteral("；"));
    out.warnings += tr("未删除用户其他补丁内容");
    if (!(out.deployed && out.reloaded)) {
        out.warnings += tr("恢复后的值在下次部署/重载 fcitx 后生效");
    }
    return out;
}

OperationResult SettingsService::repair(const QString &action)
{
    if (action == QLatin1String("open-installer")) {
        return openInstaller();
    }
    if (action == QLatin1String("deploy-rime")) {
        return deployRime();
    }
    if (action == QLatin1String("reload-fcitx")) {
        return reloadFcitx();
    }
    if (action == QLatin1String("start-fcitx")) {
        return startFcitx();
    }
    if (action == QLatin1String("activate-rime")) {
        return activateRime();
    }
    if (action == QLatin1String("start-onboard")) {
        return startOnboard();
    }
    if (action == QLatin1String("install-rime-runtime")) {
        return installRimeRuntime();
    }
    OperationResult out;
    out.title = tr("修复");
    out.detail = tr("未知的修复动作：%1").arg(action);
    return out;
}

OperationResult SettingsService::installRimeRuntime()
{
    OperationResult out;
    out.title = tr("部署 Rime Lua 运行库");
    if (environment_.activeFramework != FcitxFramework::Fcitx4) {
        out.detail = tr("当前输入法框架不需要随包 Rime Lua 运行库（仅 fcitx4 使用）");
        return out;
    }
    const RimeRuntimeBundle bundle = RimeRuntime::resolveBundle(
            QCoreApplication::applicationDirPath(), QString(), paths_.systemRoot());
    if (!bundle.valid) {
        out.detail = bundle.present
                ? tr("随包 Rime Lua 运行库无效：%1").arg(bundle.detail)
                : tr("未找到随包 Rime Lua 运行库：%1").arg(bundle.detail);
        return out;
    }
    const RimeRuntimeResult result = RimeRuntime::deployBundled(paths_, bundle, false);
    out.warnings = result.warnings;
    if (!result.ok) {
        out.detail = tr("部署 Rime Lua 运行库失败：%1").arg(result.error);
        return out;
    }
    if (!result.changed) {
        out.ok = true;
        out.detail = tr("Rime Lua 运行库已是最新（%1）").arg(bundle.version);
        return out;
    }
    // 契约 §3.7：bundled 部署与重启 fcitx 全程受同一把 DeployMutex 保护；
    // 互斥获取失败或重启失败必须 ok=false，且如实提示「需手动重启 fcitx」。
    logOperation("installRimeRuntime:begin");
    DeployMutex mutex(paths_.deployLockFilePath());
    QString lockError;
    if (!mutex.tryLock(kDeployMutexWaitMs, &lockError)) {
        out.ok = false;
        out.detail = tr("已部署 Rime Lua 运行库 %1，但部署互斥锁被占用，未能重启 %2，需手动重启 fcitx：%3")
                         .arg(bundle.version,
                              QStringLiteral("fcitx"),
                              lockError);
        logOperation("installRimeRuntime:lock-contention");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    QString runningError;
    if (fcitxRunningNow(&runningError)) {
        const ProcessResult process = controller.restart(kCommandTimeoutMs, kCommandTimeoutMs);
        if (process.success()) {
            out.ok = true;
            out.detail = tr("已部署 Rime Lua 运行库 %1 并重启 %2")
                             .arg(bundle.version, controller.displayName());
        } else {
            out.ok = false;
            out.detail = tr("已部署 Rime Lua 运行库 %1，但重启 %2 失败，需手动重启 fcitx：%3")
                             .arg(bundle.version, controller.displayName(),
                                  processFailureDetail(process,
                                                       tr("退出码 %1").arg(process.exitCode)));
        }
    } else {
        out.ok = true;
        out.detail = tr("已部署 Rime Lua 运行库 %1，%2 未运行，下次启动时生效")
                         .arg(bundle.version, controller.displayName());
    }
    return out;
}

} // namespace t9
