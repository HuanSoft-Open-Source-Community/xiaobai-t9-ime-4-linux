// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/install_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <sys/stat.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QThread>

#include "t9linux/profile_merge.h"
#include "t9linux/rime_deployer.h"
#include "t9linux/rime_patch.h"

namespace t9 {


namespace {

const char *const kDefaultSchema = "xiaobai_simp";
const char *const kImName = "rime";
const char *const kDefaultCustomFile = "default.custom.yaml";
const char *const kQuickPhraseFile = "dicts/xiaobai_quick_phrase.dict.yaml";
const char *const kOnboardLayoutFile = "xiaobai-t9.onboard";
const char *const kOnboardSvgFile = "xiaobai-t9.svg";

void setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

bool isUnder(const QString &path, const QString &root)
{
    if (root.isEmpty()) {
        return false;
    }
    return path == root || path.startsWith(root + QLatin1Char('/'));
}

bool normalizeAbsPath(const QString &raw, QString *clean, QString *error)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty() || !trimmed.startsWith(QLatin1Char('/'))) {
        setError(error, QStringLiteral("路径必须为绝对路径：%1").arg(raw));
        return false;
    }
    QStringList parts;
    const QStringList pieces = trimmed.split(QLatin1Char('/'));
    for (const QString &piece : pieces) {
        if (piece.isEmpty() || piece == QLatin1String(".")) {
            continue;
        }
        if (piece == QLatin1String("..")) {
            setError(error, QStringLiteral("路径不能包含 ..：%1").arg(raw));
            return false;
        }
        parts.append(piece);
    }
    *clean = QLatin1Char('/') + parts.join(QLatin1Char('/'));
    return true;
}

bool readExistingFile(const QString &path, bool *exists, QByteArray *content, QString *error)
{
    const QFileInfo info(path);
    if (info.isSymLink()) {
        setError(error, QStringLiteral("目标是符号链接，拒绝操作：%1").arg(path));
        return false;
    }
    if (!info.exists()) {
        *exists = false;
        content->clear();
        return true;
    }
    if (!info.isFile()) {
        setError(error, QStringLiteral("目标不是常规文件：%1").arg(path));
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取文件 %1：%2").arg(path, file.errorString()));
        return false;
    }
    *exists = true;
    *content = file.readAll();
    return true;
}

struct RimePayload {
    QString sourceDir;
    QString name;
    QString version;
    QString schema;
    QStringList files; // 相对路径（POSIX 分隔）
    QStringList warnings;
};

struct OnboardAssets {
    QString sourceDir;
    QString targetDir;
    QStringList files; // 相对文件名
};

/// 校验 onboard T9 用户布局资源：只接受 xiaobai-t9.onboard 与配套 xiaobai-t9.svg，
/// 目标固定为 $XDG_DATA_HOME/onboard/layouts，绝不写入系统 /usr/share/onboard。
bool loadOnboardAssets(const InstallRequest &request,
                       const XdgPaths &paths,
                       OnboardAssets *assets,
                       QString *error)
{
    QString sourceDir;
    if (!normalizeAbsPath(request.onboardResourceDir, &sourceDir, error)) {
        return false;
    }
    const QString dataHome = paths.dataHome();
    if (dataHome.isEmpty() || !dataHome.startsWith(QLatin1Char('/'))) {
        setError(error, QStringLiteral("无法确定 onboard 用户数据目录（HOME/XDG_DATA_HOME 未设置？）"));
        return false;
    }
    const QString targetDir = dataHome + QStringLiteral("/onboard/layouts");
    for (const QString &systemDir : paths.onboardLayoutDirs()) {
        if (isUnder(targetDir, systemDir) || isUnder(systemDir, targetDir)) {
            setError(error, QStringLiteral("onboard 目标目录与系统布局目录重叠，拒绝写入：%1 / %2")
                                .arg(targetDir, systemDir));
            return false;
        }
    }
    // 先做位置安全检查（与资源是否已存在无关），再检查资源内容。
    if (isUnder(sourceDir, targetDir)) {
        setError(error, QStringLiteral("onboard 布局资源目录不能位于目标用户目录内：%1").arg(sourceDir));
        return false;
    }
    const QFileInfo sourceInfo(sourceDir);
    if (!sourceInfo.exists() || !sourceInfo.isDir()) {
        setError(error, QStringLiteral("onboard 布局资源目录不存在或不是目录：%1").arg(sourceDir));
        return false;
    }
    const QStringList files = {QString::fromLatin1(kOnboardLayoutFile),
                               QString::fromLatin1(kOnboardSvgFile)};
    for (const QString &name : files) {
        const QFileInfo info(sourceDir + QLatin1Char('/') + name);
        if (info.isSymLink()) {
            setError(error, QStringLiteral("onboard 布局资源不能是符号链接：%1").arg(name));
            return false;
        }
        if (!info.exists() || !info.isFile()) {
            setError(error, QStringLiteral("onboard 布局资源缺少文件：%1（需要 %2 与配套 %3）")
                                .arg(name, QString::fromLatin1(kOnboardLayoutFile),
                                     QString::fromLatin1(kOnboardSvgFile)));
            return false;
        }
    }
    QString protectedReason;
    if (FileTransaction::isProtectedPath(targetDir, paths, &protectedReason)) {
        setError(error, QStringLiteral("onboard 用户布局目录不可写入：%1").arg(protectedReason));
        return false;
    }
    assets->sourceDir = sourceDir;
    assets->targetDir = targetDir;
    assets->files = files;
    return true;
}

bool validateRelativeFile(const QString &rel, QString *normalized, QString *error)
{
    if (rel.isEmpty() || rel.startsWith(QLatin1Char('/')) || rel.contains(QLatin1Char('\\'))
        || rel.contains(QChar(0))) {
        setError(error, QStringLiteral("方案文件路径不合法：%1").arg(rel));
        return false;
    }
    QStringList parts;
    const QStringList pieces = rel.split(QLatin1Char('/'));
    for (const QString &piece : pieces) {
        if (piece.isEmpty() || piece == QLatin1String(".") || piece == QLatin1String("..")) {
            setError(error, QStringLiteral("方案文件路径不合法：%1").arg(rel));
            return false;
        }
        parts.append(piece);
    }
    *normalized = parts.join(QLatin1Char('/'));
    return true;
}

/// 用户可维护的方案文件：安装/升级时仅在缺失时从模板创建，已存在则保留用户内容。
bool isUserPreservedPayloadFile(const QString &rel)
{
    return rel == QLatin1String(kQuickPhraseFile);
}

bool isIgnoredPayloadFile(const QString &rel)
{
    if (rel == QLatin1String("manifest.json") || rel == kDefaultCustomFile
        || rel == QLatin1String(".gitignore") || rel.startsWith(QLatin1String(".git/"))
        || rel.startsWith(QLatin1String("build/"))) {
        return true;
    }
    if (!rel.contains(QLatin1Char('/')) && rel.endsWith(QLatin1String(".md"), Qt::CaseInsensitive)) {
        return true;
    }
    return false;
}

bool loadPayload(const QString &sourceRimeDir, RimePayload *payload, QString *error)
{
    QString sourceDir;
    if (!normalizeAbsPath(sourceRimeDir, &sourceDir, error)) {
        return false;
    }
    const QFileInfo sourceInfo(sourceDir);
    if (!sourceInfo.exists() || !sourceInfo.isDir()) {
        setError(error, QStringLiteral("方案文件源目录不存在或不是目录：%1").arg(sourceDir));
        return false;
    }
    const QString manifestPath = sourceDir + QStringLiteral("/manifest.json");
    const QFileInfo manifestInfo(manifestPath);
    if (!manifestInfo.exists() || !manifestInfo.isFile() || manifestInfo.isSymLink()) {
        setError(error, QStringLiteral("方案文件缺少 manifest.json：%1").arg(manifestPath));
        return false;
    }
    QFile manifestFile(manifestPath);
    if (!manifestFile.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取方案清单：%1").arg(manifestPath));
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(manifestFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, QStringLiteral("方案清单 manifest.json 不是有效 JSON 对象：%1").arg(parseError.errorString()));
        return false;
    }
    const QJsonObject manifest = document.object();

    RimePayload result;
    result.sourceDir = sourceDir;
    result.name = manifest.value(QStringLiteral("name")).toString();
    result.version = manifest.value(QStringLiteral("version")).toString();
    QString schema = manifest.value(QStringLiteral("schema")).toString().trimmed();
    if (schema.isEmpty()) {
        schema = manifest.value(QStringLiteral("primary_schema")).toString().trimmed();
    }
    if (schema.isEmpty()) {
        schema = QString::fromLatin1(kDefaultSchema);
    }
    if (!RimeCustomPatch::isValidSchemaId(schema) || schema == QLatin1String("default")) {
        setError(error, QStringLiteral("方案清单 manifest.json 的 schema 不合法：%1").arg(schema));
        return false;
    }
    result.schema = schema;

    QSet<QString> seen;
    const QJsonValue filesValue = manifest.value(QStringLiteral("files"));
    if (!filesValue.isUndefined() && !filesValue.isNull()) {
        if (!filesValue.isArray()) {
            setError(error, QStringLiteral("方案清单 manifest.json 的 files 必须是数组"));
            return false;
        }
        const QJsonArray filesArray = filesValue.toArray();
        if (filesArray.isEmpty()) {
            setError(error, QStringLiteral("方案清单 manifest.json 的 files 不能为空"));
            return false;
        }
        for (const QJsonValue &value : filesArray) {
            if (!value.isString()) {
                setError(error, QStringLiteral("方案清单 manifest.json 的 files 只能包含字符串"));
                return false;
            }
            QString rel;
            if (!validateRelativeFile(value.toString(), &rel, error)) {
                return false;
            }
            if (rel == kDefaultCustomFile) {
                result.warnings.append(QStringLiteral("清单列出的 %1 已跳过：由安装器通过 custom patch 合并处理").arg(rel));
                continue;
            }
            if (rel == QLatin1String("manifest.json") || isIgnoredPayloadFile(rel)) {
                result.warnings.append(QStringLiteral("清单列出的元数据文件已跳过：%1").arg(rel));
                continue;
            }
            const QFileInfo info(sourceDir + QLatin1Char('/') + rel);
            if (info.isSymLink()) {
                setError(error, QStringLiteral("方案文件不能是符号链接：%1").arg(rel));
                return false;
            }
            if (!info.exists() || !info.isFile()) {
                setError(error, QStringLiteral("方案清单列出的文件缺失：%1").arg(rel));
                return false;
            }
            if (!seen.contains(rel)) {
                seen.insert(rel);
                result.files.append(rel);
            }
        }
    } else {
        QStringList discovered;
        QDirIterator iterator(sourceDir, QDir::Files | QDir::Hidden | QDir::System,
                              QDirIterator::Subdirectories);
        const QDir base(sourceDir);
        while (iterator.hasNext()) {
            iterator.next();
            const QFileInfo info = iterator.fileInfo();
            const QString rel = base.relativeFilePath(info.absoluteFilePath());
            QString normalized;
            if (!validateRelativeFile(rel, &normalized, error)) {
                return false;
            }
            if (isIgnoredPayloadFile(normalized)) {
                continue;
            }
            if (info.isSymLink()) {
                setError(error, QStringLiteral("方案源目录中存在符号链接，拒绝安装：%1").arg(normalized));
                return false;
            }
            if (!info.isFile()) {
                continue;
            }
            discovered.append(normalized);
        }
        discovered.sort(Qt::CaseSensitive);
        for (const QString &rel : discovered) {
            if (!seen.contains(rel)) {
                seen.insert(rel);
                result.files.append(rel);
            }
        }
    }
    if (result.files.isEmpty()) {
        setError(error, QStringLiteral("方案源目录没有可安装文件：%1").arg(sourceDir));
        return false;
    }
    *payload = result;
    return true;
}

InstallRequest resolveFrameworkRequest(const InstallRequest &request,
                                       const XdgPaths &paths,
                                       Environment *environmentOut)
{
    ProbeOptions options;
    options.environment = paths.environment();
    options.detectRunning = false;
    if (QCoreApplication::instance()) {
        options.appDir = QCoreApplication::applicationDirPath();
    }
    const Environment environment = EnvironmentProbe::detect(options);
    if (environmentOut) {
        *environmentOut = environment;
    }
    return InstallService::populateRequest(request, environment);
}

bool applyCustomPatches(const QByteArray &existing,
                        const QList<RimePatchEntry> &extraPatches,
                        bool enableSchema,
                        const QString &schema,
                        const QStringList &sharedDirs,
                        QByteArray *out,
                        bool *changed,
                        QString *error)
{
    if (changed) {
        *changed = false;
    }
    QByteArray working = existing;
    bool anyChanged = false;
    if (!extraPatches.isEmpty()) {
        for (const RimePatchEntry &entry : extraPatches) {
            if (entry.key.trimmed().isEmpty()) {
                setError(error, QStringLiteral("extraPatches 中存在空键"));
                return false;
            }
        }
        QByteArray merged;
        if (!RimeCustomPatch::merge(working, extraPatches, &merged, error)) {
            return false;
        }
        if (merged != working) {
            anyChanged = true;
        }
        working = merged;
    }
    if (enableSchema) {
        // 基于共享 default.yaml 与实际存在的方案文件合并有效 schema_list：
        // 保留共享可用项与用户 schema_list/schema_list/+ 中的可用项，确保启用方案，
        // 移除 schema_list/+；共享 default.yaml 无法分析时回退旧追加行为。
        // 共享数据目录全程只读，绝不修改。
        const RimeSchemaListAnalysis analysis = RimeCustomPatch::analyzeSharedSchemaList(sharedDirs);
        QByteArray merged;
        bool schemaChanged = false;
        if (analysis.parsed) {
            const QStringList userSchemas = RimeCustomPatch::listedSchemaIds(working);
            const QStringList effective = RimeCustomPatch::effectiveSchemaList(
                    analysis.availableSchemas, userSchemas, sharedDirs, schema);
            QString listError;
            if (!RimeCustomPatch::mergeEffectiveSchemaList(working, effective, &merged,
                                                           &schemaChanged, &listError)) {
                setError(error, listError);
                return false;
            }
            if (schemaChanged) {
                anyChanged = true;
            }
            working = merged;
        } else {
            if (!RimeCustomPatch::enableSchema(working, schema, &merged, &schemaChanged, error)) {
                return false;
            }
            if (schemaChanged) {
                anyChanged = true;
            }
            working = merged;
        }
    }
    *out = working;
    if (changed) {
        *changed = anyChanged;
    }
    return true;
}

} // namespace

InstallService::InstallService(const XdgPaths &paths)
    : paths_(paths)
{
}

InstallRequest InstallService::populateRequest(InstallRequest request, const Environment &environment)
{
    if (request.framework == FcitxFramework::Unknown) {
        request.framework = environment.activeFramework;
        if (request.framework == FcitxFramework::Unknown) {
            if (environment.fcitx5.installed) {
                request.framework = FcitxFramework::Fcitx5;
            } else if (environment.fcitx4.installed) {
                request.framework = FcitxFramework::Fcitx4;
            }
        }
    }
    if (request.deployerPath.trimmed().isEmpty() && !environment.rime.rimeDeployerPath.isEmpty()) {
        request.deployerPath = environment.rime.rimeDeployerPath;
    }
    if (request.rimeRuntimeDir.trimmed().isEmpty() && environment.rime.runtimeBundled) {
        request.rimeRuntimeDir = environment.rime.runtimeDirectory;
    }
    return request;
}

bool InstallService::preflight(const InstallRequest &request, QStringList *plan, QString *error) const
{
    if (error) {
        error->clear();
    }
    QStringList steps;
    Environment environment;
    const InstallRequest resolved = resolveFrameworkRequest(request, paths_, &environment);
    if (resolved.framework == FcitxFramework::Unknown) {
        setError(error, QStringLiteral("未指定或无法自动检测 fcitx 框架（请显式选择 fcitx5 或 fcitx4）"));
        return false;
    }
    steps.append(QStringLiteral("识别框架：%1（%2）")
                     .arg(fcitxFrameworkDisplayName(resolved.framework),
                          fcitxFrameworkId(resolved.framework)));

    const QString rimeUserDir = paths_.rimeUserDir(resolved.framework);
    if (rimeUserDir.isEmpty() || !rimeUserDir.startsWith(QLatin1Char('/'))) {
        setError(error, QStringLiteral("无法确定 Rime 用户目录（HOME/XDG_DATA_HOME 未设置？）"));
        return false;
    }
    QString protectedReason;
    if (FileTransaction::isProtectedPath(rimeUserDir, paths_, &protectedReason)) {
        setError(error, QStringLiteral("Rime 用户目录不可写入：%1").arg(protectedReason));
        return false;
    }
    const QStringList sharedDirs = RimeDeployer::sharedDataDirs(paths_);
    for (const QString &sharedDir : sharedDirs) {
        if (isUnder(rimeUserDir, sharedDir) || isUnder(sharedDir, rimeUserDir)) {
            setError(error, QStringLiteral("Rime 用户目录与系统共享数据目录重叠：%1 / %2")
                                .arg(rimeUserDir, sharedDir));
            return false;
        }
    }
    steps.append(QStringLiteral("Rime 用户目录：%1").arg(rimeUserDir));

    if (resolved.installRimeRuntime && RimeRuntime::supportsFramework(resolved.framework)) {
        const RimeRuntimeBundle runtimeBundle =
                RimeRuntime::resolveBundle(QString(), resolved.rimeRuntimeDir, paths_.systemRoot());
        if (runtimeBundle.present && !runtimeBundle.valid) {
            setError(error, QStringLiteral("随包 Rime Lua 运行库校验失败：%1").arg(runtimeBundle.detail));
            return false;
        }
        if (runtimeBundle.valid) {
            steps.append(QStringLiteral("部署 Rime Lua 运行库 %1：%2 → %3")
                                 .arg(runtimeBundle.version, runtimeBundle.directory,
                                      RimeRuntime::userLibDir(paths_)));
        }
    }

    RimePayload payload;
    QString payloadError;
    if (!loadPayload(resolved.sourceRimeDir, &payload, &payloadError)) {
        setError(error, payloadError);
        return false;
    }
    const QString sourceDir = payload.sourceDir;
    if (isUnder(sourceDir, rimeUserDir)) {
        setError(error, QStringLiteral("方案源目录不能位于目标用户目录内：%1").arg(sourceDir));
        return false;
    }
    steps.append(QStringLiteral("复制方案文件 %1 个：%2 → %3")
                     .arg(payload.files.size())
                     .arg(sourceDir, rimeUserDir));

    for (const QString &rel : payload.files) {
        const QString target = rimeUserDir + QLatin1Char('/') + rel;
        const QFileInfo info(target);
        if (info.isSymLink()) {
            setError(error, QStringLiteral("目标路径是符号链接，拒绝写入：%1").arg(target));
            return false;
        }
        if (info.isDir()) {
            setError(error, QStringLiteral("目标路径是目录，拒绝覆盖：%1").arg(target));
            return false;
        }
        if (info.exists() && isUserPreservedPayloadFile(rel)) {
            steps.append(QStringLiteral("保留已有用户快捷短语词库：%1").arg(target));
            continue;
        }
        if (info.exists() && !resolved.force) {
            setError(error, QStringLiteral("目标文件已存在（如需覆盖更新请启用 force）：%1").arg(target));
            return false;
        }
    }

    if (resolved.installOnboard) {
        OnboardAssets onboard;
        QString onboardError;
        if (!loadOnboardAssets(resolved, paths_, &onboard, &onboardError)) {
            setError(error, onboardError);
            return false;
        }
        for (const QString &rel : onboard.files) {
            const QString target = onboard.targetDir + QLatin1Char('/') + rel;
            const QFileInfo info(target);
            if (info.isSymLink()) {
                setError(error, QStringLiteral("onboard 目标路径是符号链接，拒绝写入：%1").arg(target));
                return false;
            }
            if (info.isDir()) {
                setError(error, QStringLiteral("onboard 目标路径是目录，拒绝覆盖：%1").arg(target));
                return false;
            }
            if (info.exists() && !resolved.force) {
                setError(error, QStringLiteral("onboard 目标文件已存在（如需覆盖更新请启用 force）：%1").arg(target));
                return false;
            }
        }
        steps.append(QStringLiteral("安装 onboard T9 用户布局 %1 个：%2 → %3")
                         .arg(onboard.files.size())
                         .arg(onboard.sourceDir, onboard.targetDir));
    }

    const bool patchEnabled = resolved.enableSchema || !resolved.extraPatches.isEmpty();
    if (patchEnabled) {
        const QString patchPath = rimeUserDir + QLatin1Char('/') + QLatin1String(kDefaultCustomFile);
        bool exists = false;
        QByteArray existing;
        QString readError;
        if (!readExistingFile(patchPath, &exists, &existing, &readError)) {
            setError(error, readError);
            return false;
        }
        QByteArray merged;
        bool changed = false;
        QString patchError;
        if (!applyCustomPatches(existing, resolved.extraPatches, resolved.enableSchema, payload.schema,
                                sharedDirs, &merged, &changed, &patchError)) {
            setError(error, QStringLiteral("合并 %1 失败：%2").arg(patchPath, patchError));
            return false;
        }
        if (changed || !exists) {
            if (resolved.enableSchema) {
                steps.append(QStringLiteral("合并用户补丁：%1（启用方案 %2，仅保留实际可用的方案清单）")
                                 .arg(patchPath, payload.schema));
            } else {
                steps.append(QStringLiteral("合并用户补丁：%1（应用 %2 项配置补丁）")
                                 .arg(patchPath).arg(resolved.extraPatches.size()));
            }
        } else {
            steps.append(QStringLiteral("用户补丁已包含方案 %1，无需改动：%2").arg(payload.schema, patchPath));
        }
    }

    const QString profilePath = paths_.fcitxProfilePath(resolved.framework);
    if (profilePath.isEmpty() || !profilePath.startsWith(QLatin1Char('/'))) {
        setError(error, QStringLiteral("无法确定 fcitx profile 路径"));
        return false;
    }
    if (resolved.configureFcitx) {
        bool exists = false;
        QByteArray existing;
        QString readError;
        if (!readExistingFile(profilePath, &exists, &existing, &readError)) {
            setError(error, readError);
            return false;
        }
        QByteArray merged;
        bool changed = false;
        QString profileError;
        if (!FcitxProfile::enableInputMethod(existing, resolved.framework, QString::fromLatin1(kImName),
                                             true, &merged, &changed, &profileError)) {
            setError(error, QStringLiteral("解析 fcitx profile 失败（%1）：%2").arg(profilePath, profileError));
            return false;
        }
        if (changed || !exists) {
            steps.append(QStringLiteral("更新 fcitx profile：%1（启用 %2 并设为默认）")
                             .arg(profilePath, QString::fromLatin1(kImName)));
        } else {
            steps.append(QStringLiteral("fcitx profile 已启用 %1 并设为默认，无需改动：%2")
                             .arg(QString::fromLatin1(kImName), profilePath));
        }
    }

    if (resolved.deployRime) {
        RimeDeployRequest deployRequest;
        deployRequest.userDataDir = rimeUserDir;
        deployRequest.deployerPath = resolved.deployerPath;
        deployRequest.timeoutMs = resolved.deployTimeoutMs;
        QString deployError;
        const Command deployCommand = RimeDeployer::buildBuildCommand(deployRequest, paths_.environment(), &deployError);
        if (!deployCommand.isValid()) {
            setError(error, QStringLiteral("无法部署 Rime：%1").arg(deployError));
            return false;
        }
        steps.append(QStringLiteral("部署 Rime：%1").arg(deployCommand.displayString()));
    }

    if (resolved.reloadFcitx) {
        steps.append(QStringLiteral("若 fcitx 正在运行则重载配置（更新 profile 时重启以加载输入法列表）"));
    }
    steps.append(QStringLiteral("事务标签：%1").arg(transactionLabel()));
    if (plan) {
        *plan = steps;
    }
    return true;
}

InstallResult InstallService::install(const InstallRequest &request) const
{
    const ProcessRunner runner = [](const Command &command, int timeoutMs) {
        return Process::run(command, timeoutMs);
    };
    return installWithRunner(request, runner);
}

InstallResult InstallService::installWithRunner(const InstallRequest &request, const ProcessRunner &runner) const
{
    InstallResult result;
    if (!runner) {
        result.error = QStringLiteral("未提供命令执行器");
        return result;
    }

    Environment environment;
    const InstallRequest resolved = resolveFrameworkRequest(request, paths_, &environment);
    if (resolved.framework == FcitxFramework::Unknown) {
        result.error = QStringLiteral("未指定或无法自动检测 fcitx 框架（请显式选择 fcitx5 或 fcitx4）");
        return result;
    }
    result.frameworkId = fcitxFrameworkId(resolved.framework);
    result.rimeUserDir = paths_.rimeUserDir(resolved.framework);
    result.profilePath = paths_.fcitxProfilePath(resolved.framework);
    if (resolved.deployRime) {
        result.sharedDataDir = RimeDeployer::detectSharedDataDir(paths_);
    }

    QString preflightError;
    if (!preflight(resolved, &result.plan, &preflightError)) {
        result.error = preflightError;
        return result;
    }

    RimePayload payload;
    QString payloadError;
    if (!loadPayload(resolved.sourceRimeDir, &payload, &payloadError)) {
        result.error = payloadError;
        return result;
    }
    result.warnings.append(payload.warnings);

    FcitxController controller(resolved.framework, paths_);
    QString addonDetail;
    if (!controller.isRimeAddonAvailable(&addonDetail)) {
        result.warnings.append(QStringLiteral("%1（Rime 可能不会被 fcitx 加载）").arg(addonDetail));
    }
    bool profileWritten = false;

    if (resolved.installRimeRuntime && RimeRuntime::supportsFramework(resolved.framework)) {
        const RimeRuntimeBundle runtimeBundle =
                RimeRuntime::resolveBundle(QString(), resolved.rimeRuntimeDir, paths_.systemRoot());
        if (runtimeBundle.present && !runtimeBundle.valid) {
            result.error = QStringLiteral("随包 Rime Lua 运行库校验失败：%1").arg(runtimeBundle.detail);
            return result;
        }
        if (runtimeBundle.valid) {
            RimeRuntimeResult runtimeResult = RimeRuntime::deployBundled(paths_, runtimeBundle, resolved.force);
            result.warnings.append(runtimeResult.warnings);
            if (!runtimeResult.ok) {
                result.error = runtimeResult.error;
                return result;
            }
            result.rimeRuntimeDeployed = true;
            result.rimeRuntimeChanged = runtimeResult.changed;
            result.rimeRuntimeTargets = RimeRuntime::targetPaths(paths_, runtimeBundle);
        } else {
            result.warnings.append(runtimeBundle.detail);
        }
    }

    // 契约 §2.2/§3.1：安装器整条链路（写入+部署+重载/重启）与设置服务/启动脚本
    // 共用同一把 DeployMutex，避免并发触发 fcitx-rime 争抢 userdb/LOCK。
    DeployMutex deployMutex(paths_.deployLockFilePath());
    QString deployMutexError;
    if (!deployMutex.tryLock(resolved.deployTimeoutMs > 0 ? qMin(resolved.deployTimeoutMs, 30000) : 30000,
                             &deployMutexError)) {
        result.error = QStringLiteral("部署互斥锁获取失败，已取消安装：%1").arg(deployMutexError);
        return result;
    }

    FileTransaction tx(paths_, transactionLabel());
    QString txError;
    if (!tx.begin(&txError)) {
        result.error = QStringLiteral("无法创建事务：%1").arg(txError);
        return result;
    }

    auto abortWithRollback = [&](const QString &message) -> InstallResult {
        QString rollbackError;
        const bool rolled = tx.rollback(&rollbackError);
        result.rolledBack = rolled;
        result.error = message;
        if (!rolled) {
            result.warnings.append(QStringLiteral("回滚失败：%1").arg(rollbackError));
        }
        return result;
    };

    const QString userDir = result.rimeUserDir;
    const QString schemaFileName = QStringLiteral("%1.schema.yaml").arg(payload.schema);
    for (const QString &rel : payload.files) {
        const QString sourcePath = payload.sourceDir + QLatin1Char('/') + rel;
        const QString targetPath = userDir + QLatin1Char('/') + rel;
        if (isUserPreservedPayloadFile(rel) && QFileInfo(targetPath).exists()) {
            result.warnings.append(QStringLiteral("已保留用户快捷短语词库：%1").arg(targetPath));
            continue;
        }
        QString copyError;
        if (QFileInfo(rel).fileName() == schemaFileName) {
            // 按 EnvironmentProbe 探测到的 librime 版本适配用户 schema 模板：
            // <1.5/未知时把 10 条 send_sequence 适配为 send: KP_N（1–9）/send: 0；>=1.5 逐字节复制上游模板。
            // 源 scheme/ 与系统 /usr/share/rime-data 均不被修改。
            QFile sourceFile(sourcePath);
            if (!sourceFile.open(QIODevice::ReadOnly)) {
                return abortWithRollback(QStringLiteral("读取方案文件失败（%1）：%2")
                                                 .arg(rel, sourceFile.errorString()));
            }
            QByteArray adapted = sourceFile.readAll();
            sourceFile.close();
            QString adaptError;
            if (!adaptSchemaBindingsForLibrime(adapted, environment.rime.librimeVersion,
                                               &adapted, &adaptError)) {
                return abortWithRollback(QStringLiteral("适配方案文件失败（%1）：%2").arg(rel, adaptError));
            }
            // 用 ::stat().st_mode & 0777 读取 POSIX 权限位：
            // QFileInfo::permissions() 返回 QFlags 标志位，直接 & 0777 在
            // Qt5.11（0644→0o3104→0o104）与 Qt6（0644→0o3146→0o146）均会得到错误 mode。
            struct stat sourceStat;
            const int sourceMode = (::stat(qPrintable(sourcePath), &sourceStat) == 0)
                                   ? (sourceStat.st_mode & 0777) : 0644;
            // 覆盖时沿用目标原有权限（mode<0 由 FileTransaction 记录并恢复原 mode）；
            // 新目标沿用源模板权限。必须先由 recordOriginal 备份原文件与原始 mode，
            // 再临时恢复写权限，避免事务记录到被篡改后的 mode。
            const QFileInfo preInfo(targetPath);
            struct stat preStat;
            const int originalMode = (preInfo.isFile() && ::stat(qPrintable(targetPath), &preStat) == 0)
                                     ? (preStat.st_mode & 0777) : -1;
            const int effectiveMode = preInfo.isFile() ? originalMode : sourceMode;
            FileTransaction::AdjustPermissions adjust;
            if (preInfo.isFile() && !(originalMode & 0200)) {
                // 临时写权限的恢复由 FileTransaction::writeFile 在 recordOriginal 之后完成，
                // 保证事务记录的是原始 mode（如 0444），成功/回滚均按原 mode 还原。
                adjust = FileTransaction::AdjustPermissions::OnWriteFailure;
            }
            if (!tx.writeFile(targetPath, adapted, effectiveMode, &copyError, adjust)) {
                return abortWithRollback(QStringLiteral("写入方案文件失败（%1）：%2").arg(rel, copyError));
            }
        } else if (!tx.copyFile(sourcePath, targetPath, &copyError)) {
            return abortWithRollback(QStringLiteral("复制方案文件失败（%1）：%2").arg(rel, copyError));
        }
    }

    if (resolved.installOnboard) {
        OnboardAssets onboard;
        QString onboardError;
        if (!loadOnboardAssets(resolved, paths_, &onboard, &onboardError)) {
            return abortWithRollback(onboardError);
        }
        for (const QString &rel : onboard.files) {
            const QString sourcePath = onboard.sourceDir + QLatin1Char('/') + rel;
            const QString targetPath = onboard.targetDir + QLatin1Char('/') + rel;
            QString copyError;
            if (!tx.copyFile(sourcePath, targetPath, &copyError)) {
                return abortWithRollback(
                        QStringLiteral("复制 onboard 布局文件失败（%1）：%2").arg(rel, copyError));
            }
            result.onboardTargets.append(targetPath);
        }
    }

    const bool patchEnabled = resolved.enableSchema || !resolved.extraPatches.isEmpty();
    if (patchEnabled) {
        const QString patchPath = userDir + QLatin1Char('/') + QLatin1String(kDefaultCustomFile);
        bool exists = false;
        QByteArray existing;
        QString readError;
        if (!readExistingFile(patchPath, &exists, &existing, &readError)) {
            return abortWithRollback(readError);
        }
        QByteArray merged;
        bool changed = false;
        QString patchError;
        const QStringList sharedDirs = RimeDeployer::sharedDataDirs(paths_);
        if (!applyCustomPatches(existing, resolved.extraPatches, resolved.enableSchema, payload.schema,
                                sharedDirs, &merged, &changed, &patchError)) {
            return abortWithRollback(QStringLiteral("合并 %1 失败：%2").arg(patchPath, patchError));
        }
        if (changed || !exists) {
            QString writeError;
            if (!tx.writeFile(patchPath, merged, -1, &writeError)) {
                return abortWithRollback(QStringLiteral("写入 %1 失败：%2").arg(patchPath, writeError));
            }
        }
    }

    if (resolved.configureFcitx) {
        const QString profilePath = result.profilePath;
        bool exists = false;
        QByteArray existing;
        QString readError;
        if (!readExistingFile(profilePath, &exists, &existing, &readError)) {
            return abortWithRollback(readError);
        }
        QByteArray merged;
        bool changed = false;
        QString profileError;
        if (!FcitxProfile::enableInputMethod(existing, resolved.framework, QString::fromLatin1(kImName),
                                             true, &merged, &changed, &profileError)) {
            return abortWithRollback(
                QStringLiteral("解析 fcitx profile 失败（%1）：%2").arg(profilePath, profileError));
        }
        if (changed || !exists) {
            QString writeError;
            if (!tx.writeFile(profilePath, merged, -1, &writeError)) {
                return abortWithRollback(QStringLiteral("写入 %1 失败：%2").arg(profilePath, writeError));
            }
            profileWritten = true;
        }
    }

    if (resolved.deployRime) {
        RimeDeployRequest deployRequest;
        deployRequest.userDataDir = userDir;
        deployRequest.deployerPath = resolved.deployerPath;
        deployRequest.timeoutMs = resolved.deployTimeoutMs;
        // 外层 installWithRunner 已持有同一把 DeployMutex（覆盖整个「写入+部署+重载」窗口）；
        // 这里传入专用哨兵路径，使内层 deployWithRunner 的锁为同实例重入（仅增递归计数），
        // 不再另开一把独立实例竞争外层已持有的锁。
        deployRequest.lockFilePath = QStringLiteral("__held_by_install_outer_mutex__");
        result.deploy = RimeDeployer::deployWithRunner(deployRequest, runner, paths_.environment());
        result.deployed = result.deploy.success;
        result.warnings.append(result.deploy.warnings);
        if (!result.deploy.sharedDataDir.isEmpty()) {
            result.sharedDataDir = result.deploy.sharedDataDir;
        }
        if (!result.deploy.success) {
            result.warnings.append(QStringLiteral("注意：rime_deployer 可能已在 %1/build 生成构建产物，回滚不会删除该目录").arg(userDir));
            return abortWithRollback(QStringLiteral("Rime 部署失败：%1").arg(result.deploy.error));
        }
    }

    QString commitError;
    if (!tx.commit(&commitError)) {
        return abortWithRollback(QStringLiteral("提交事务失败：%1").arg(commitError));
    }
    result.transactionId = tx.id();
    result.writtenPaths = tx.changedPaths();

    if (resolved.reloadFcitx) {
        QString runningError;
        bool running = controller.isRunning(&runningError);
        if (running) {
            // 重载前二次确认：首次探测与真正执行命令之间 fcitx 可能已退出。
            runningError.clear();
            running = controller.isRunning(&runningError);
        }
        if (running && (profileWritten || result.rimeRuntimeChanged)) {
            // fcitx5 的 profile 只在启动时读取，`-r` 不会重新加载输入法列表；
            // fcitx4 的输入法列表/运行库同样需要重启进程才能完整生效。
            // 因此统一按「停止→等待退出→启动」顺序重启，避免 profile 仍停留在旧列表。
            const Command exitCommand = controller.exitCommand();
            if (!exitCommand.isValid()) {
                result.warnings.append(QStringLiteral("未找到 %1 的退出命令，无法重启以加载新配置")
                                               .arg(result.frameworkId));
            } else {
                const ProcessResult exitResult = runner(exitCommand, resolved.reloadTimeoutMs);
                if (!exitResult.success()) {
                    result.warnings.append(QStringLiteral("停止 fcitx 以加载新配置失败：%1")
                                                   .arg(exitResult.summary()));
                } else {
                    bool exited = false;
                    for (int i = 0; i < 30; ++i) {
                        if (!controller.isRunning(nullptr, 1000)) {
                            exited = true;
                            break;
                        }
                        QThread::msleep(100);
                    }
                    if (!exited) {
                        result.warnings.append(QStringLiteral("等待旧 %1 进程退出超时，已取消启动以避免 userdb 锁冲突")
                                                       .arg(result.frameworkId));
                        result.ok = true;
                        return result;
                    }
                    const Command startCommand = controller.startCommand();
                    if (!startCommand.isValid()) {
                        result.warnings.append(QStringLiteral("未找到 %1 的启动命令，新配置将在下次启动时生效")
                                                       .arg(result.frameworkId));
                    } else {
                        result.reloadProcess = runner(startCommand, resolved.reloadTimeoutMs);
                        if (result.reloadProcess.success()) {
                            result.reloaded = true;
                        } else {
                            result.warnings.append(QStringLiteral("重启 fcitx 以加载新配置失败：%1")
                                                           .arg(result.reloadProcess.summary()));
                        }
                    }
                }
            }
        } else if (running) {
            const Command reloadCommand = controller.reloadCommand();
            if (!reloadCommand.isValid()) {
                result.warnings.append(QStringLiteral("未找到 %1 的重载命令，跳过重载").arg(result.frameworkId));
            } else {
                result.reloadProcess = runner(reloadCommand, resolved.reloadTimeoutMs);
                if (result.reloadProcess.success()) {
                    result.reloaded = true;
                } else {
                    result.warnings.append(
                        QStringLiteral("重载 fcitx 失败：%1").arg(result.reloadProcess.summary()));
                }
            }
        } else if (!runningError.isEmpty()) {
            result.warnings.append(QStringLiteral("无法检查 fcitx 运行状态，跳过重载：%1").arg(runningError));
        } else {
            result.warnings.append(QStringLiteral("fcitx 未在运行，已跳过重载"));
        }
    }

    result.ok = true;
    return result;
}

UninstallResult InstallService::uninstall(const QString &transactionId,
                                          bool reloadFcitx,
                                          bool redeployRime) const
{
    UninstallResult result;
    const QString requestedId = transactionId.trimmed();
    RestoreResult restored;
    if (!requestedId.isEmpty()) {
        bool found = false;
        const QList<TransactionRecord> records = FileTransaction::list(paths_);
        for (const TransactionRecord &record : records) {
            if (record.id == requestedId) {
                found = true;
                if (record.label != transactionLabel()) {
                    result.error = QStringLiteral("事务 %1 不属于安装事务（label=%2）")
                                       .arg(requestedId, record.label);
                    return result;
                }
                break;
            }
        }
        if (!found) {
            result.error = QStringLiteral("未找到事务：%1").arg(requestedId);
            return result;
        }
        restored = FileTransaction::restore(requestedId, paths_);
    } else {
        restored = FileTransaction::restoreLatest(paths_, transactionLabel());
    }
    result.warnings.append(restored.warnings);
    if (!restored.ok) {
        result.error = restored.error;
        return result;
    }
    result.transactionsRestored = restored.transactionsRestored;
    result.restoredPaths = restored.restoredPaths;
    result.transactionId = restored.transactionIds.isEmpty() ? requestedId : restored.transactionIds.last();
    if (restored.transactionsRestored == 0) {
        result.warnings.append(QStringLiteral("没有可恢复的安装事务"));
        result.ok = true;
        return result;
    }

    // 卸载恢复以事务记录的实际安装路径为准，其次才使用当前环境探测结果；
    // 环境探测始终执行，用于取得 rime_deployer 路径供重新部署使用。
    Environment environment;
    const InstallRequest resolvedForProbe = resolveFrameworkRequest(InstallRequest(), paths_, &environment);
    FcitxFramework framework = FcitxFramework::Unknown;
    for (const QString &path : restored.restoredPaths) {
        if (path.contains(QLatin1String("/fcitx5/"))) {
            framework = FcitxFramework::Fcitx5;
            break;
        }
        if (path.contains(QLatin1String("/fcitx/"))) {
            framework = FcitxFramework::Fcitx4;
            break;
        }
    }
    if (framework == FcitxFramework::Unknown) {
        framework = resolvedForProbe.framework;
    }
    if (framework == FcitxFramework::Unknown) {
        result.warnings.append(QStringLiteral("无法确定 fcitx 框架，跳过重载与重新部署"));
        result.ok = true;
        return result;
    }

    DeployMutex deployMutex(paths_.deployLockFilePath());
    QString deployMutexError;
    if (!deployMutex.tryLock(30000, &deployMutexError)) {
        result.error = QStringLiteral("部署互斥锁获取失败，已取消卸载后重载/重新部署：%1").arg(deployMutexError);
        return result;
    }
    FcitxController controller(framework, paths_);
    const QString userDir = paths_.rimeUserDir(framework);

    if (redeployRime) {
        RimeDeployRequest deployRequest;
        deployRequest.userDataDir = userDir;
        deployRequest.deployerPath = environment.rime.rimeDeployerPath;
        // 卸载流程外层已持有 DeployMutex（覆盖重载/重新部署全窗口），内层复用同一把锁。
        deployRequest.lockFilePath = QStringLiteral("__held_by_install_outer_mutex__");
        const RimeDeployResult deployResult = RimeDeployer::deploy(deployRequest, paths_.environment());
        result.warnings.append(deployResult.warnings);
        if (deployResult.success) {
            result.redeployed = true;
        } else {
            result.warnings.append(QStringLiteral("重新部署 Rime 失败（不影响卸载恢复）：%1")
                                       .arg(deployResult.error));
        }
    }

    if (reloadFcitx) {
        QString runningError;
        const bool running = controller.isRunning(&runningError);
        if (running) {
            const ProcessResult reloadResult = controller.reload();
            if (reloadResult.success()) {
                result.reloaded = true;
            } else {
                result.warnings.append(QStringLiteral("重载 fcitx 失败：%1").arg(reloadResult.summary()));
            }
        } else if (!runningError.isEmpty()) {
            result.warnings.append(QStringLiteral("无法检查 fcitx 运行状态，跳过重载：%1").arg(runningError));
        } else {
            result.warnings.append(QStringLiteral("fcitx 未在运行，已跳过重载"));
        }
    }

    result.ok = true;
    return result;
}

} // namespace t9
