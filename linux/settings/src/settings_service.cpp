// SPDX-License-Identifier: MIT
#include "settings_service.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "t9linux/fcitx_controller.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/rime_deployer.h"
#include "t9linux/rime_patch.h"
#include "t9linux/transaction.h"

namespace t9 {

namespace {

const QString kSchemaId = QStringLiteral("xiaobai_simp");
const QString kKeyPageSize = QStringLiteral("menu/page_size");
const QStringList kSchemaManagedKeys = {
    QStringLiteral("xiaobai/learning"),
    QStringLiteral("xiaobai/combine"),
    QStringLiteral("translator/spelling_hints"),
    QStringLiteral("custom_phrase/enable_completion"),
};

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
            *error = QStringLiteral("路径不是普通文件：%1").arg(path);
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    *content = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = QStringLiteral("读取 %1 失败：%2").arg(path, file.errorString());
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
        return QStringLiteral("命令超时");
    }
    if (!process.started) {
        return QStringLiteral("命令未能启动");
    }
    if (!fallback.isEmpty()) {
        return fallback;
    }
    return QStringLiteral("退出码 %1").arg(process.exitCode);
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
            *error = QStringLiteral("未检测到受支持的输入法框架");
        }
        return false;
    }
    return controller.isRunning(error);
}

OperationResult SettingsService::runDeploy()
{
    OperationResult out;
    out.title = QStringLiteral("重新部署 Rime");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4），无法确定 Rime 用户目录");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const QString userDir = controller.rimeUserDir();
    if (userDir.isEmpty()) {
        out.detail = QStringLiteral("无法确定 Rime 用户目录");
        return out;
    }
    const QString sharedDir = environment_.rime.rimeSharedDataDirs.isEmpty()
            ? RimeDeployer::detectSharedDataDir(paths_)
            : environment_.rime.rimeSharedDataDirs.first();
    if (sharedDir.isEmpty()) {
        out.detail = QStringLiteral("未找到 Rime 共享数据目录（/usr/share/rime-data），无法部署");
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
        out.detail = QStringLiteral("未找到 rime_deployer 可执行文件，无法部署（通常由 librime-bin 提供）");
        return out;
    }
    request.timeoutMs = 180000;

    const RimeDeployResult result = RimeDeployer::deploy(request, paths_.environment());
    out.warnings = result.warnings;
    if (!result.success) {
        QString reason = result.error;
        if (reason.isEmpty()) {
            reason = result.fatalLogMessages.isEmpty()
                    ? processFailureDetail(result.process, QString())
                    : result.fatalLogMessages.join(QStringLiteral("；")).left(500);
        }
        out.detail = QStringLiteral("部署命令：%1\n%2")
                         .arg(result.commandDisplay.isEmpty() ? QStringLiteral("（未执行）") : result.commandDisplay,
                              reason.isEmpty() ? QStringLiteral("rime_deployer 失败") : reason);
        return out;
    }
    out.ok = true;
    QString detail = QStringLiteral("Rime 部署成功");
    if (!result.deploySummary.isEmpty()) {
        detail += QStringLiteral("：%1").arg(result.deploySummary.trimmed());
    }
    if (result.nonFatalCount > 0) {
        detail += QStringLiteral("（非致命告警 %1 条）").arg(result.nonFatalCount);
    }
    if (result.warnings.size() > 1) {
        detail += QLatin1Char('\n') + result.warnings.join(QLatin1Char('\n'));
    }
    out.detail = detail;
    return out;
}

OperationResult SettingsService::runReload()
{
    OperationResult out;
    out.title = QStringLiteral("重载 fcitx");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    QString runningError;
    if (!controller.isRunning(&runningError)) {
        out.detail = runningError.isEmpty()
                ? QStringLiteral("%1 未运行，无法重载配置").arg(controller.displayName())
                : QStringLiteral("%1 未运行，无法重载配置：%2")
                          .arg(controller.displayName(), runningError);
        return out;
    }
    // controller.reload() 内部会再次确认运行状态后执行 -r，形成重载前二次确认。
    const ProcessResult process = controller.reload(5000);
    if (!process.success()) {
        out.detail = QStringLiteral("重载 %1 失败：%2")
                         .arg(controller.displayName(),
                              processFailureDetail(process,
                                                   QStringLiteral("退出码 %1").arg(process.exitCode)));
        return out;
    }
    out.ok = true;
    out.detail = QStringLiteral("已重载 %1 配置").arg(controller.displayName());
    return out;
}

OperationResult SettingsService::deployRime()
{
    return runDeploy();
}

OperationResult SettingsService::reloadFcitx()
{
    OperationResult out;
    out.title = QStringLiteral("重载 fcitx");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    QString runningError;
    if (!fcitxRunningNow(&runningError)) {
        out.detail = runningError.isEmpty()
                ? QStringLiteral("%1 未运行，无法重载配置").arg(fcitxFrameworkDisplayName(environment_.activeFramework))
                : QStringLiteral("%1 未运行，无法重载配置：%2")
                          .arg(fcitxFrameworkDisplayName(environment_.activeFramework), runningError);
        return out;
    }
    return runReload();
}

OperationResult SettingsService::startFcitx()
{
    OperationResult out;
    out.title = QStringLiteral("启动 fcitx");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const ProcessResult process = controller.start(5000);
    if (!process.success()) {
        out.detail = QStringLiteral("启动 %1 失败：%2")
                         .arg(controller.displayName(), processFailureDetail(process, QString()));
        return out;
    }
    out.ok = true;
    out.detail = QStringLiteral("已启动 %1").arg(controller.displayName());
    return out;
}

OperationResult SettingsService::activateRime()
{
    OperationResult out;
    out.title = QStringLiteral("切换到 rime 输入法");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4）");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const ProcessResult process = controller.activateInputMethod(QStringLiteral("rime"), 5000);
    if (!process.success()) {
        out.detail = QStringLiteral("切换输入法失败：%1")
                         .arg(processFailureDetail(process, QStringLiteral("退出码 %1").arg(process.exitCode)));
        return out;
    }
    out.ok = true;
    out.detail = QStringLiteral("已请求 %1 切换到 rime 输入法").arg(controller.displayName());
    return out;
}

OperationResult SettingsService::startOnboard()
{
    OperationResult out;
    out.title = QStringLiteral("启动屏幕键盘");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4），无法确定 Onboard 用户目录");
        return out;
    }
    OnboardAdapter adapter(paths_);
    if (!adapter.isInstalled()) {
        out.detail = QStringLiteral("未安装 onboard，请先通过一键部署工具安装依赖");
        return out;
    }
    if (!adapter.isLayoutAvailable(QStringLiteral("xiaobai-t9"))) {
        out.detail = QStringLiteral("未安装 xiaobai-t9 用户布局（需要 xiaobai-t9.onboard 与 xiaobai-t9.svg），"
                                    "请先通过一键部署工具安装屏幕键盘布局");
        return out;
    }
    OnboardLaunchOptions options;
    options.layout = QStringLiteral("xiaobai-t9");
    options.size = QStringLiteral("380x360");
    QString error;
    if (!adapter.start(options, &error)) {
        out.detail = error.isEmpty() ? QStringLiteral("无法启动 onboard") : error;
        return out;
    }
    out.ok = true;
    out.detail = QStringLiteral("已启动 Onboard（布局 xiaobai-t9，尺寸 380x360）");
    return out;
}

OperationResult SettingsService::setOnboardDefaultLayout()
{
    OperationResult out;
    out.title = QStringLiteral("设为默认 Onboard 布局");
    const QString layout = QStringLiteral("xiaobai-t9");
    OnboardAdapter adapter(paths_);
    if (!adapter.isInstalled()) {
        out.detail = QStringLiteral("未安装 onboard，请先通过一键部署工具安装依赖");
        return out;
    }
    if (!adapter.isLayoutAvailable(layout)) {
        out.detail = QStringLiteral("未安装 %1 用户布局（需要 xiaobai-t9.onboard 与 xiaobai-t9.svg），"
                                    "请先通过一键部署工具安装屏幕键盘布局").arg(layout);
        return out;
    }
    QString error;
    const Command command = adapter.setLayoutCommand(layout, &error);
    if (!command.isValid()) {
        out.detail = error.isEmpty() ? QStringLiteral("无法构建 gsettings 命令") : error;
        return out;
    }
    const ProcessResult process = Process::run(command, 5000);
    if (!process.success()) {
        out.detail = QStringLiteral("写入 Onboard 默认布局失败：%1")
                         .arg(processFailureDetail(process, QStringLiteral("退出码 %1").arg(process.exitCode)));
        return out;
    }
    out.ok = true;
    out.detail = QStringLiteral("已请求将用户级 Onboard 默认布局设为 %1（gsettings org.onboard layout；"
                                "重新启动 Onboard 后生效）").arg(layout);
    return out;
}

OperationResult SettingsService::enableSchema(bool deploy, bool reload)
{
    OperationResult out;
    out.title = QStringLiteral("启用 T9 方案");
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4），无法写入用户补丁");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const QString dir = controller.rimeUserDir();
    if (dir.isEmpty()) {
        out.detail = QStringLiteral("无法确定 Rime 用户目录");
        return out;
    }
    if (!QDir().mkpath(dir)) {
        out.detail = QStringLiteral("无法创建 Rime 用户目录：%1").arg(dir);
        return out;
    }
    const QString customPath = QDir(dir).filePath(QStringLiteral("default.custom.yaml"));
    bool exists = false;
    QByteArray existing;
    if (!readTextFile(customPath, &exists, &existing, &out.detail)) {
        return out;
    }
    QByteArray merged;
    bool changed = false;
    QString error;
    if (!RimeCustomPatch::enableSchema(existing, kSchemaId, &merged, &changed, &error)) {
        out.detail = QStringLiteral("生成 default.custom.yaml 失败：%1").arg(error);
        return out;
    }
    QString base;
    if (changed) {
        FileTransaction tx(paths_, QStringLiteral("t9-enable-schema"));
        if (!tx.begin(&error) || !tx.writeFile(customPath, merged, 0644, &error) || !tx.commit(&error)) {
            tx.rollback();
            out.detail = QStringLiteral("写入 default.custom.yaml 失败：%1").arg(error);
            return out;
        }
        base = QStringLiteral("已在 %1 中启用 %2").arg(customPath, kSchemaId);
    } else {
        base = QStringLiteral("%1 已在 default.custom.yaml 中启用").arg(kSchemaId);
    }

    if (!deploy) {
        out.ok = true;
        out.detail = base;
        return out;
    }
    const OperationResult dep = runDeploy();
    out.warnings += dep.warnings;
    if (!dep.ok) {
        out.detail = base + QStringLiteral("，但 Rime 部署失败：") + dep.detail;
        return out;
    }
    base += QStringLiteral("，Rime 部署成功");
    if (!reload) {
        out.ok = true;
        out.detail = base;
        return out;
    }
    QString runningError;
    if (!fcitxRunningNow(&runningError)) {
        out.warnings << QStringLiteral("fcitx 未运行，跳过重载（启动后读取新配置）");
        out.ok = true;
        out.detail = base + QStringLiteral("；fcitx 未运行，跳过重载（启动后生效）");
        return out;
    }
    const OperationResult rel = runReload();
    out.warnings += rel.warnings;
    if (!rel.ok) {
        out.detail = base + QStringLiteral("，但 fcitx 重载失败：") + rel.detail;
        return out;
    }
    out.ok = true;
    out.detail = base + QStringLiteral("，fcitx 已重载");
    return out;
}

void SettingsService::finishAfterWrite(ApplySettingsResult *result, bool rimeChanged, bool deployRequested,
                                       bool reloadRequested, QStringList *parts)
{
    result->ok = true;
    result->rimeChanged = rimeChanged;
    if (!rimeChanged) {
        parts->append(QStringLiteral("仅修改了编码展示开关（bmzs.txt），无需重新部署 Rime"));
        return;
    }
    if (!deployRequested) {
        parts->append(QStringLiteral("已跳过 Rime 部署"));
        return;
    }
    const OperationResult dep = runDeploy();
    result->deployed = dep.ok;
    result->warnings += dep.warnings;
    if (!dep.ok) {
        result->ok = false;
        parts->append(QStringLiteral("Rime 部署失败：%1").arg(dep.detail));
        return;
    }
    parts->append(QStringLiteral("Rime 已重新部署"));
    if (!reloadRequested) {
        parts->append(QStringLiteral("已跳过重载 fcitx"));
        return;
    }
    QString runningError;
    if (!fcitxRunningNow(&runningError)) {
        result->warnings << QStringLiteral("fcitx 未运行，跳过重载（启动后读取新配置）");
        parts->append(QStringLiteral("fcitx 未运行，跳过重载（启动后生效）"));
        return;
    }
    const OperationResult rel = runReload();
    result->reloaded = rel.ok;
    result->warnings += rel.warnings;
    if (!rel.ok) {
        result->ok = false;
        parts->append(QStringLiteral("fcitx 重载失败：%1").arg(rel.detail));
        return;
    }
    parts->append(QStringLiteral("fcitx 已重载"));
}

ApplySettingsResult SettingsService::applySettings(const T9Settings &settings, bool deploy, bool reload)
{
    ApplySettingsResult out;
    out.title = QStringLiteral("应用设置");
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
        out.detail = QStringLiteral("设置未变化，无需写入或重新部署");
        return out;
    }
    QStringList parts;
    parts << QStringLiteral("设置已保存到用户 Rime 目录（%1）").arg(saved.changedPaths.join(QStringLiteral("、")));
    finishAfterWrite(&out, saved.rimeChanged, deploy, reload, &parts);
    out.detail = parts.join(QStringLiteral("；"));
    return out;
}

ApplySettingsResult SettingsService::resetDefaults(bool deploy, bool reload)
{
    ApplySettingsResult out;
    out.title = QStringLiteral("恢复 T9 默认设置");
    out.settings = T9Settings::defaults();
    if (!isSupported()) {
        out.detail = QStringLiteral("未检测到受支持的输入法框架（fcitx5/fcitx4），无法写入用户补丁");
        return out;
    }
    FcitxController controller(environment_.activeFramework, paths_);
    const QString dir = controller.rimeUserDir();
    if (dir.isEmpty()) {
        out.detail = QStringLiteral("无法确定 Rime 用户目录");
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
            out.detail = QStringLiteral("移除 default.custom.yaml 受管键失败：%1").arg(error);
            return out;
        }
        defaultChanged = defaultRemoved != defaultContent;
    }
    QByteArray schemaRemoved;
    bool schemaChanged = false;
    if (schemaExists) {
        if (!RimeCustomPatch::removeKeys(schemaContent, kSchemaManagedKeys, &schemaRemoved, &error)) {
            out.detail = QStringLiteral("移除 xiaobai_simp.custom.yaml 受管键失败：%1").arg(error);
            return out;
        }
        schemaChanged = schemaRemoved != schemaContent;
    }
    const bool bmzsChanged = bmzsExists;

    if (!defaultChanged && !schemaChanged && !bmzsChanged) {
        out.ok = true;
        out.detail = QStringLiteral("T9 设置已是默认值，无需写入或重新部署");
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
    parts << QStringLiteral("已移除 T9 受管设置（%1）").arg(out.changedPaths.join(QStringLiteral("、")));
    finishAfterWrite(&out, defaultChanged || schemaChanged, deploy, reload, &parts);
    out.detail = parts.join(QStringLiteral("；"));
    out.warnings += QStringLiteral("未删除用户其他补丁内容；恢复后的值在下次部署/重载 fcitx 后生效");
    return out;
}

OperationResult SettingsService::repair(const QString &action)
{
    if (action == QLatin1String("enable-schema")) {
        return enableSchema(true, true);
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
    OperationResult out;
    out.title = QStringLiteral("修复");
    out.detail = QStringLiteral("未知的修复动作：%1").arg(action);
    return out;
}

} // namespace t9
