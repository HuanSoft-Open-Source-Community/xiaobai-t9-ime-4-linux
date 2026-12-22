// SPDX-License-Identifier: MIT
// 小白 T9 一键部署安装工具 - 安装器业务核心实现
#include "installer_core.h"

#include "t9linux/dependency_installer.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/rime_patch.h"
#include "t9linux/version.h"
#include "t9linux/xdg_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSet>

#include <initializer_list>

namespace t9 {
namespace installer {

namespace {

const char *const kDefaultSchema = "xiaobai_simp";
const char *const kDefaultCustomFile = "default.custom.yaml";
const char *const kOnboardLayoutFile = "xiaobai-t9.onboard";
const char *const kOnboardSvgFile = "xiaobai-t9.svg";
constexpr qint64 kMaxTextFileBytes = 16 * 1024 * 1024;

bool setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

QString cleanAbsolute(const QString &path)
{
    if (path.trimmed().isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString appDirOf(const QString &overrideDir)
{
    if (!overrideDir.trimmed().isEmpty()) {
        return cleanAbsolute(overrideDir);
    }
    return applicationDirectory();
}

void appendUnique(QStringList *list, const QString &path)
{
    if (path.trimmed().isEmpty()) {
        return;
    }
    const QString cleaned = QDir::cleanPath(path);
    if (!list->contains(cleaned)) {
        list->append(cleaned);
    }
}

QString yesNo(bool value)
{
    return value ? QStringLiteral("是") : QStringLiteral("否");
}

/// 目录本身可写，或尚不存在但其最近的已存在父目录可写。
bool isWritableDirOrParent(const QString &path, bool *exists)
{
    if (exists) {
        *exists = false;
    }
    if (path.trimmed().isEmpty()) {
        return false;
    }
    const QFileInfo info(path);
    if (info.exists()) {
        if (exists) {
            *exists = true;
        }
        return info.isDir() && info.isWritable();
    }
    QString parent = QDir::cleanPath(path);
    while (true) {
        const int slash = parent.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0) {
            parent = QStringLiteral("/");
        } else {
            parent = parent.left(slash);
        }
        const QFileInfo parentInfo(parent);
        if (parentInfo.exists()) {
            return parentInfo.isDir() && parentInfo.isWritable();
        }
        if (parent == QLatin1String("/")) {
            return false;
        }
    }
}

bool readTextFile(const QString &path, QByteArray *content, QString *error)
{
    content->clear();
    const QFileInfo info(path);
    if (!info.exists()) {
        return true;
    }
    if (info.isSymLink() || !info.isFile()) {
        return setError(error, QStringLiteral("不是普通文件：%1").arg(path));
    }
    if (info.size() > kMaxTextFileBytes) {
        return setError(error, QStringLiteral("文件过大（超过 %1 字节）：%2").arg(kMaxTextFileBytes).arg(path));
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return setError(error, file.errorString());
    }
    *content = file.readAll();
    return true;
}

bool isIgnoredPayloadFile(const QString &rel)
{
    if (rel == QLatin1String("manifest.json") || rel == QLatin1String(kDefaultCustomFile)
        || rel == QLatin1String(".gitignore") || rel.startsWith(QLatin1String(".git/"))
        || rel.startsWith(QLatin1String("build/"))) {
        return true;
    }
    if (!rel.contains(QLatin1Char('/')) && rel.endsWith(QLatin1String(".md"), Qt::CaseInsensitive)) {
        return true;
    }
    return false;
}

bool validateRelativePath(const QString &rel, QString *normalized)
{
    if (rel.isEmpty() || rel.startsWith(QLatin1Char('/')) || rel.contains(QLatin1Char('\\'))
        || rel.contains(QChar(0))) {
        return false;
    }
    QStringList parts;
    const QStringList pieces = rel.split(QLatin1Char('/'));
    for (const QString &piece : pieces) {
        if (piece.isEmpty() || piece == QLatin1String(".") || piece == QLatin1String("..")) {
            return false;
        }
        parts.append(piece);
    }
    if (normalized) {
        *normalized = parts.join(QLatin1Char('/'));
    }
    return true;
}

bool parseManifestObject(const QJsonObject &manifest, SchemeManifest *out, QString *error)
{
    SchemeManifest result;
    result.name = manifest.value(QStringLiteral("name")).toString().trimmed();
    result.version = manifest.value(QStringLiteral("version")).toString().trimmed();
    QString schema = manifest.value(QStringLiteral("schema")).toString().trimmed();
    if (schema.isEmpty()) {
        schema = manifest.value(QStringLiteral("primary_schema")).toString().trimmed();
    }
    if (schema.isEmpty()) {
        schema = QString::fromLatin1(kDefaultSchema);
    }
    if (!RimeCustomPatch::isValidSchemaId(schema) || schema == QLatin1String("default")) {
        return setError(error, QStringLiteral("方案清单 manifest.json 的 schema 不合法：%1").arg(schema));
    }
    result.schema = schema;
    if (manifest.contains(QStringLiteral("files"))) {
        const QJsonValue filesValue = manifest.value(QStringLiteral("files"));
        if (!filesValue.isArray()) {
            return setError(error, QStringLiteral("方案清单 manifest.json 的 files 必须是数组"));
        }
        const QJsonArray files = filesValue.toArray();
        if (files.isEmpty()) {
            return setError(error, QStringLiteral("方案清单 manifest.json 的 files 不能为空"));
        }
        for (const QJsonValue &value : files) {
            if (!value.isString()) {
                return setError(error, QStringLiteral("方案清单 manifest.json 的 files 只能包含字符串"));
            }
            result.files.append(value.toString());
        }
    }
    if (out) {
        *out = result;
    }
    return true;
}

bool collectPayloadFiles(const QString &base, const QString &relDir, QStringList *out, QString *error)
{
    const QString dirPath = relDir.isEmpty() ? base : base + QLatin1Char('/') + relDir;
    QDir dir(dirPath);
    const QFileInfoList entries = dir.entryInfoList(
        QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::System, QDir::Name);
    for (const QFileInfo &entry : entries) {
        const QString rel = relDir.isEmpty() ? entry.fileName() : relDir + QLatin1Char('/') + entry.fileName();
        if (entry.isSymLink()) {
            return setError(error, QStringLiteral("方案文件不能是符号链接：%1").arg(rel));
        }
        if (entry.isDir()) {
            if (!collectPayloadFiles(base, rel, out, error)) {
                return false;
            }
        } else if (entry.isFile()) {
            out->append(rel);
        }
    }
    return true;
}

QList<TransactionRecord> committedInstallTransactions(const XdgPaths &paths)
{
    QList<TransactionRecord> result;
    const QList<TransactionRecord> all = FileTransaction::list(paths);
    for (const TransactionRecord &record : all) {
        if (record.label == InstallService::transactionLabel() && record.isCommitted()) {
            result.append(record);
        }
    }
    return result;
}

QStringList computeMissingPackages(const Environment &environment, bool strokeMissing, bool essayMissing,
                                   bool openccMissing)
{
    QStringList packages;
    auto add = [&packages](const QString &name) {
        if (!packages.contains(name)) {
            packages.append(name);
        }
    };
    switch (environment.activeFramework) {
    case FcitxFramework::Fcitx5:
        if (!environment.fcitx5.installed) {
            add(QStringLiteral("fcitx5"));
        }
        if (!environment.fcitx5.rimeAddonAvailable) {
            add(QStringLiteral("fcitx5-rime"));
        }
        break;
    case FcitxFramework::Fcitx4:
        if (!environment.fcitx4.installed) {
            add(QStringLiteral("fcitx"));
        }
        if (!environment.fcitx4.rimeAddonAvailable) {
            add(QStringLiteral("fcitx-rime"));
        }
        break;
    case FcitxFramework::Unknown:
        add(QStringLiteral("fcitx5"));
        add(QStringLiteral("fcitx5-rime"));
        break;
    }
    if (!environment.rime.librimeFound) {
        add(QStringLiteral("librime1"));
    }
    if (!environment.rime.rimeDeployerFound) {
        add(QStringLiteral("librime-bin"));
    }
    if (!environment.rime.rimePlugins.contains(QStringLiteral("lua"))) {
        add(QStringLiteral("librime-plugin-lua"));
    }
    if (environment.rime.rimeSharedDataDirs.isEmpty() || !environment.rime.rimeSharedDefaultFound) {
        add(QStringLiteral("rime-prelude"));
    }
    if (strokeMissing) {
        add(QStringLiteral("rime-data-stroke"));
    }
    if (essayMissing) {
        add(QStringLiteral("rime-essay"));
    }
    if (openccMissing) {
        add(QStringLiteral("libopencc-data"));
    }
    if (!environment.onboard.installed) {
        add(QStringLiteral("onboard"));
    }
    return packages;
}

QString jsonText(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented));
}

HeadlessResult okResult(const QString &text, int exitCode = 0)
{
    HeadlessResult result;
    result.exitCode = exitCode;
    result.standardOutput = text.endsWith(QLatin1Char('\n')) ? text : text + QLatin1Char('\n');
    return result;
}

HeadlessResult errorResult(const QString &message, int exitCode = 1)
{
    HeadlessResult result;
    result.exitCode = exitCode;
    result.standardError = message.endsWith(QLatin1Char('\n')) ? message : message + QLatin1Char('\n');
    return result;
}

DiagnosticsReport diagnosticsForCli(const CliOptions &options, const HeadlessContext &context)
{
    DiagnosticsOptions diagnostics;
    diagnostics.environment = context.environment;
    diagnostics.preferredFramework = frameworkFromCli(options.framework);
    diagnostics.schemeDir = options.schemeDir;
    diagnostics.resourcesDir = options.resourcesDir;
    diagnostics.appDir = context.appDir;
    diagnostics.detectRunning = context.detectRunning;
    return buildDiagnostics(diagnostics);
}

} // namespace

QString applicationDirectory()
{
    if (QCoreApplication::instance()) {
        // 通过动态加载器显式启动时（ld-linux --library-path ... <程序>），/proc/self/exe
        // 指向加载器本身；此时以 argv[0] 给出的程序路径为准（加载器会把它还原为 argv[0]）。
        const QString selfName = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        const bool viaLoader = selfName.startsWith(QStringLiteral("ld-"))
            || selfName == QLatin1String("ld.so");
        if (viaLoader) {
            const QStringList args = QCoreApplication::arguments();
            if (!args.isEmpty()) {
                const QFileInfo program(args.first());
                if (program.isAbsolute() && program.isFile() && program.isExecutable()) {
                    return cleanAbsolute(program.absolutePath());
                }
            }
        }
        return cleanAbsolute(QCoreApplication::applicationDirPath());
    }
    return QString();
}

// ---------------------------------------------------------------------------
// 诊断状态
// ---------------------------------------------------------------------------
QString diagStatusId(DiagStatus status)
{
    switch (status) {
    case DiagStatus::Pass:
        return QStringLiteral("pass");
    case DiagStatus::Warning:
        return QStringLiteral("warning");
    case DiagStatus::Blocking:
        return QStringLiteral("blocking");
    case DiagStatus::Info:
        break;
    }
    return QStringLiteral("info");
}

QString diagStatusLabel(DiagStatus status)
{
    switch (status) {
    case DiagStatus::Pass:
        return QStringLiteral("通过");
    case DiagStatus::Warning:
        return QStringLiteral("提醒");
    case DiagStatus::Blocking:
        return QStringLiteral("阻塞");
    case DiagStatus::Info:
        break;
    }
    return QStringLiteral("信息");
}

// ---------------------------------------------------------------------------
// 资源校验与定位
// ---------------------------------------------------------------------------
bool validateSchemeDir(const QString &dir, QString *error, SchemeManifest *manifest)
{
    if (dir.trimmed().isEmpty()) {
        return setError(error, QStringLiteral("方案源目录为空"));
    }
    const QFileInfo dirInfo(dir);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        return setError(error, QStringLiteral("方案源目录不存在：%1").arg(dir));
    }
    return parseSchemeManifest(dir, manifest, error);
}

bool parseSchemeManifest(const QString &dir, SchemeManifest *manifestOut, QString *error)
{
    const QString base = cleanAbsolute(dir);
    const QString manifestPath = base + QStringLiteral("/manifest.json");
    const QFileInfo manifestInfo(manifestPath);
    if (!manifestInfo.exists() || !manifestInfo.isFile() || manifestInfo.isSymLink()) {
        return setError(error, QStringLiteral("方案源目录缺少有效的 manifest.json：%1").arg(manifestPath));
    }
    if (manifestInfo.size() > kMaxTextFileBytes) {
        return setError(error, QStringLiteral("方案清单 manifest.json 过大：%1").arg(manifestPath));
    }
    QFile file(manifestPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return setError(error, QStringLiteral("无法读取方案清单：%1（%2）").arg(manifestPath, file.errorString()));
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return setError(error, QStringLiteral("方案清单 manifest.json 不是有效 JSON 对象：%1").arg(parseError.errorString()));
    }
    SchemeManifest manifest;
    if (!parseManifestObject(document.object(), &manifest, error)) {
        return false;
    }

    QStringList relativeFiles;
    if (!manifest.files.isEmpty()) {
        for (const QString &raw : manifest.files) {
            QString normalized;
            if (!validateRelativePath(raw, &normalized)) {
                return setError(error, QStringLiteral("方案清单 manifest.json 中的文件路径不合法：%1").arg(raw));
            }
            if (!relativeFiles.contains(normalized)) {
                relativeFiles.append(normalized);
            }
        }
    } else if (!collectPayloadFiles(base, QString(), &relativeFiles, error)) {
        return false;
    }

    QStringList validated;
    for (const QString &rel : relativeFiles) {
        if (isIgnoredPayloadFile(rel)) {
            // manifest.json、default.custom.yaml（由安装器通过 custom patch 合并）与文档/构建产物跳过。
            continue;
        }
        const QFileInfo info(base + QLatin1Char('/') + rel);
        if (info.isSymLink()) {
            return setError(error, QStringLiteral("方案文件不能是符号链接：%1").arg(rel));
        }
        if (!info.exists() || !info.isFile()) {
            return setError(error, QStringLiteral("方案清单列出的文件缺失：%1").arg(rel));
        }
        validated.append(rel);
    }

    const QString schemaFile = manifest.schema + QStringLiteral(".schema.yaml");
    if (!validated.contains(schemaFile)) {
        return setError(error, QStringLiteral("方案清单未列出主方案文件 %1（schema：%2）").arg(schemaFile, manifest.schema));
    }
    manifest.files = validated;
    if (manifestOut) {
        *manifestOut = manifest;
    }
    return true;
}

bool validateOnboardResources(const QString &dir, QString *error)
{
    if (dir.trimmed().isEmpty()) {
        return setError(error, QStringLiteral("Onboard 布局资源目录为空"));
    }
    const QFileInfo dirInfo(dir);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        return setError(error, QStringLiteral("Onboard 布局资源目录不存在：%1").arg(dir));
    }
    for (const char *rawName : {kOnboardLayoutFile, kOnboardSvgFile}) {
        const QString name = QString::fromLatin1(rawName);
        const QFileInfo info(dir + QLatin1Char('/') + name);
        if (info.isSymLink()) {
            return setError(error, QStringLiteral("Onboard 布局资源不能是符号链接：%1").arg(name));
        }
        if (!info.exists() || !info.isFile() || info.size() <= 0) {
            return setError(error, QStringLiteral("Onboard 布局资源缺少文件：%1（需要 %2 与配套 %3）")
                                       .arg(name, QString::fromLatin1(kOnboardLayoutFile),
                                            QString::fromLatin1(kOnboardSvgFile)));
        }
    }
    return true;
}

ResourcePaths resolveResources(const ResolveOptions &options)
{
    ResourcePaths result;
    const QString appDir = appDirOf(options.appDir);
    const QString cwd = QDir::currentPath();

    // ---- 方案源目录 ----
    QStringList schemeCandidates;
    const QString explicitScheme = options.schemeDir.trimmed();
    const QString envScheme = options.environment.value(QStringLiteral("T9_INSTALLER_SCHEME_DIR")).trimmed();
    if (!explicitScheme.isEmpty()) {
        appendUnique(&schemeCandidates, cleanAbsolute(explicitScheme));
    } else if (!envScheme.isEmpty()) {
        appendUnique(&schemeCandidates, cleanAbsolute(envScheme));
    } else {
        if (!appDir.isEmpty()) {
            appendUnique(&schemeCandidates, appDir + QStringLiteral("/../share/t9linux/scheme"));
            appendUnique(&schemeCandidates, appDir + QStringLiteral("/../scheme"));
            appendUnique(&schemeCandidates, appDir + QStringLiteral("/scheme"));
            appendUnique(&schemeCandidates, appDir + QStringLiteral("/../../scheme"));
            appendUnique(&schemeCandidates, appDir + QStringLiteral("/../../../scheme"));
            appendUnique(&schemeCandidates, appDir + QStringLiteral("/../../../../scheme"));
        }
        appendUnique(&schemeCandidates, cwd + QStringLiteral("/scheme"));
        appendUnique(&schemeCandidates, cwd + QStringLiteral("/../scheme"));
        appendUnique(&schemeCandidates, cwd + QStringLiteral("/../share/t9linux/scheme"));
#ifdef T9_INSTALLER_SOURCE_SCHEME_DIR
        appendUnique(&schemeCandidates, QString::fromUtf8(T9_INSTALLER_SOURCE_SCHEME_DIR));
#endif
    }
    result.schemeCandidates = schemeCandidates;
    QString firstError;
    QString firstErrorPath;
    for (const QString &candidate : schemeCandidates) {
        QString err;
        if (validateSchemeDir(candidate, &err)) {
            result.schemeDir = candidate;
            result.schemeError.clear();
            break;
        }
        if (firstError.isEmpty()) {
            firstError = err;
            firstErrorPath = candidate;
        }
    }
    if (result.schemeDir.isEmpty()) {
        if (schemeCandidates.isEmpty()) {
            result.schemeError = QStringLiteral("未配置方案目录");
        } else if (!explicitScheme.isEmpty() || !envScheme.isEmpty()) {
            result.schemeError = firstError;
        } else {
            result.schemeError = QStringLiteral("未找到有效的方案目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3")
                                     .arg(schemeCandidates.size())
                                     .arg(firstErrorPath, firstError);
        }
    }

    // ---- Onboard 布局资源目录 ----
    QStringList resourceCandidates;
    const QString explicitResources = options.resourcesDir.trimmed();
    const QString envResources = options.environment.value(QStringLiteral("T9_INSTALLER_RESOURCES_DIR")).trimmed();
    if (!explicitResources.isEmpty()) {
        appendUnique(&resourceCandidates, cleanAbsolute(explicitResources));
    } else if (!envResources.isEmpty()) {
        appendUnique(&resourceCandidates, cleanAbsolute(envResources));
    } else {
        if (!appDir.isEmpty()) {
            appendUnique(&resourceCandidates, appDir + QStringLiteral("/../share/t9linux/onboard"));
            appendUnique(&resourceCandidates, appDir + QStringLiteral("/../resources/onboard"));
            appendUnique(&resourceCandidates, appDir + QStringLiteral("/resources/onboard"));
            appendUnique(&resourceCandidates, appDir + QStringLiteral("/../../resources/onboard"));
            appendUnique(&resourceCandidates, appDir + QStringLiteral("/../../../resources/onboard"));
            appendUnique(&resourceCandidates, appDir + QStringLiteral("/../../../../resources/onboard"));
        }
        appendUnique(&resourceCandidates, cwd + QStringLiteral("/resources/onboard"));
        appendUnique(&resourceCandidates, cwd + QStringLiteral("/../resources/onboard"));
        appendUnique(&resourceCandidates, cwd + QStringLiteral("/../share/t9linux/onboard"));
#ifdef T9_INSTALLER_SOURCE_RESOURCES_DIR
        appendUnique(&resourceCandidates, QString::fromUtf8(T9_INSTALLER_SOURCE_RESOURCES_DIR));
#endif
    }
    result.resourceCandidates = resourceCandidates;
    firstError.clear();
    firstErrorPath.clear();
    for (const QString &candidate : resourceCandidates) {
        QString err;
        if (validateOnboardResources(candidate, &err)) {
            result.resourcesDir = candidate;
            result.resourcesError.clear();
            break;
        }
        if (firstError.isEmpty()) {
            firstError = err;
            firstErrorPath = candidate;
        }
    }
    if (result.resourcesDir.isEmpty()) {
        if (resourceCandidates.isEmpty()) {
            result.resourcesError = QStringLiteral("未配置 Onboard 布局资源目录");
        } else if (!explicitResources.isEmpty() || !envResources.isEmpty()) {
            result.resourcesError = firstError;
        } else {
            result.resourcesError = QStringLiteral("未找到有效的 Onboard 布局资源目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3")
                                        .arg(resourceCandidates.size())
                                        .arg(firstErrorPath, firstError);
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// 环境诊断
// ---------------------------------------------------------------------------
int DiagnosticsReport::countByStatus(DiagStatus status) const
{
    int count = 0;
    for (const DiagItem &item : items) {
        if (item.status == status) {
            ++count;
        }
    }
    return count;
}

QStringList DiagnosticsReport::blockingMessages() const
{
    QStringList result;
    for (const DiagItem &item : items) {
        if (item.status == DiagStatus::Blocking) {
            result.append(item.title + QStringLiteral("：") + item.detail);
        }
    }
    return result;
}

QStringList DiagnosticsReport::warningMessages() const
{
    QStringList result;
    for (const DiagItem &item : items) {
        if (item.status == DiagStatus::Warning) {
            result.append(item.title + QStringLiteral("：") + item.detail);
        }
    }
    return result;
}

DiagnosticsReport buildDiagnostics(const DiagnosticsOptions &options)
{
    DiagnosticsReport report;
    ProbeOptions probe;
    probe.environment = options.environment;
    probe.detectRunning = options.detectRunning;
    probe.preferredFramework = options.preferredFramework;
    report.environment = EnvironmentProbe::detect(probe);
    const Environment &environment = report.environment;
    const XdgPaths paths(options.environment);
    report.requestedFramework = frameworkCliValue(options.preferredFramework);
    report.resources = resolveResources(
        ResolveOptions{options.schemeDir, options.resourcesDir, options.appDir, options.environment});

    auto add = [&report](const QString &id, const QString &category, const QString &title, DiagStatus status,
                         const QString &detail, const QString &suggestion = QString()) {
        DiagItem item;
        item.id = id;
        item.category = category;
        item.title = title;
        item.status = status;
        item.detail = detail;
        item.suggestion = suggestion;
        report.items.append(item);
    };

    // 1. 运行环境
    QString system = environment.osPrettyName.trimmed();
    if (!environment.osVersionId.isEmpty()) {
        system += QStringLiteral("（%1）").arg(environment.osVersionId);
    }
    if (system.isEmpty()) {
        system = QStringLiteral("未知发行版");
    }
    add(QStringLiteral("system"), QStringLiteral("运行环境"), QStringLiteral("系统信息"), DiagStatus::Info,
        QStringLiteral("系统：%1；内核：%2；架构：%3；glibc：%4；Qt %5（运行时 %6）/ DTK %7（%8）")
            .arg(system,
                 environment.kernelVersion.isEmpty() ? QStringLiteral("未知") : environment.kernelVersion,
                 environment.architecture.isEmpty() ? QStringLiteral("未知") : environment.architecture,
                 environment.glibcVersion.isEmpty() ? QStringLiteral("未知") : environment.glibcVersion,
                 environment.qtMajor > 0 ? QString::number(environment.qtMajor) : QStringLiteral("未知"),
                 environment.qtRuntimeVersion.isEmpty() ? QStringLiteral("未知") : environment.qtRuntimeVersion,
                 environment.dtkMajor > 0 ? QString::number(environment.dtkMajor) : QStringLiteral("未知"),
                 environment.dtkVersion.isEmpty() ? QStringLiteral("未知") : environment.dtkVersion));
    {
        bool glibcBelow228 = false;
        const QStringList parts = environment.glibcVersion.split(QLatin1Char('.'));
        if (parts.size() >= 2) {
            bool okMajor = false;
            bool okMinor = false;
            const int major = parts.at(0).toInt(&okMajor);
            const int minor = parts.at(1).toInt(&okMinor);
            if (okMajor && okMinor && (major < 2 || (major == 2 && minor < 28))) {
                glibcBelow228 = true;
            }
        }
        if (glibcBelow228) {
            add(QStringLiteral("glibc"), QStringLiteral("运行环境"), QStringLiteral("glibc 版本"), DiagStatus::Warning,
                QStringLiteral("glibc 版本 %1 低于 2.28；当前构建仅在 Deepin 25（glibc 2.36+）实际验证")
                    .arg(environment.glibcVersion),
                QStringLiteral("旧环境需自行验证兼容性后再安装"));
        }
    }

    // 2. 输入法框架
    const FcitxFramework requested = options.preferredFramework;
    const FcitxFramework active = environment.activeFramework;
    FcitxFramework selected = FcitxFramework::Unknown;
    bool selectionValid = true;
    if (requested == FcitxFramework::Unknown || requested == active) {
        selected = active;
    } else {
        selected = requested;
        selectionValid = false;
    }
    report.selectedFramework = selected;
    report.selectionValid = selectionValid;

    auto frameworkInfo = [&environment](FcitxFramework framework) -> const FcitxInfo & {
        return framework == FcitxFramework::Fcitx4 ? environment.fcitx4 : environment.fcitx5;
    };
    auto frameworkBinary = [](FcitxFramework framework) {
        return framework == FcitxFramework::Fcitx4 ? QStringLiteral("fcitx") : QStringLiteral("fcitx5");
    };
    auto frameworkPackage = [](FcitxFramework framework) {
        return framework == FcitxFramework::Fcitx4 ? QStringLiteral("fcitx-rime") : QStringLiteral("fcitx5-rime");
    };
    const QString fcitx4Note = QStringLiteral("（fcitx4 适配仅完成代码级设计与检测，尚未在真机验证）");

    if (active == FcitxFramework::Unknown) {
        add(QStringLiteral("framework"), QStringLiteral("输入法框架"), QStringLiteral("输入法框架"),
            DiagStatus::Blocking,
            QStringLiteral("未检测到 fcitx4 或 fcitx5 输入法框架（或缺少 Rime 插件）"),
            QStringLiteral("安装 fcitx5 与 fcitx5-rime 后重新检查（当前仅验证 fcitx5）"));
    } else {
        const FcitxInfo &info = frameworkInfo(active);
        const QString display = fcitxFrameworkDisplayName(active);
        const QString note = active == FcitxFramework::Fcitx4 ? fcitx4Note : QString();
        if (!info.installed) {
            add(QStringLiteral("framework"), QStringLiteral("输入法框架"),
                QStringLiteral("输入法框架（%1）").arg(display), DiagStatus::Blocking,
                QStringLiteral("未找到 %1 可执行文件%2").arg(frameworkBinary(active), note),
                QStringLiteral("安装 %1 与 %2").arg(frameworkBinary(active), frameworkPackage(active)));
        } else if (!info.rimeAddonAvailable) {
            add(QStringLiteral("framework"), QStringLiteral("输入法框架"),
                QStringLiteral("输入法框架（%1）").arg(display), DiagStatus::Blocking,
                QStringLiteral("已找到 %1，但缺少 Rime 插件配置：%2%3")
                    .arg(frameworkBinary(active),
                         info.addonDetail.isEmpty() ? QStringLiteral("未找到 addon/inputmethod 配置") : info.addonDetail,
                         note),
                QStringLiteral("安装 %1").arg(frameworkPackage(active)));
        } else if (!info.running) {
            add(QStringLiteral("framework"), QStringLiteral("输入法框架"),
                QStringLiteral("输入法框架（%1）").arg(display), DiagStatus::Warning,
                QStringLiteral("已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法%2")
                    .arg(info.addonDetail, note),
                QStringLiteral("启动 %1（例如 `%1 -d`）或注销重新登录后再部署/重载").arg(frameworkBinary(active)));
        } else {
            add(QStringLiteral("framework"), QStringLiteral("输入法框架"),
                QStringLiteral("输入法框架（%1）").arg(display), DiagStatus::Pass,
                QStringLiteral("已安装并运行；Rime 插件：%1；控制工具：%2%3")
                    .arg(info.addonDetail,
                         info.remotePath.isEmpty() ? QStringLiteral("未找到") : info.remotePath, note));
        }

        if (active == FcitxFramework::Fcitx5 && environment.fcitx4.installed) {
            add(QStringLiteral("framework-other"), QStringLiteral("输入法框架"), QStringLiteral("Fcitx 4"),
                DiagStatus::Warning,
                QStringLiteral("检测到 Fcitx 4（%1）；fcitx4 适配尚未真机验证，本次使用 Fcitx 5")
                    .arg(environment.fcitx4.binaryPath),
                QStringLiteral("如确需使用 fcitx4，可通过 --framework fcitx4 显式选择并自行承担未验证风险"));
        } else if (active == FcitxFramework::Fcitx4 && environment.fcitx5.installed) {
            add(QStringLiteral("framework-other"), QStringLiteral("输入法框架"), QStringLiteral("Fcitx 5"),
                DiagStatus::Info,
                QStringLiteral("检测到 Fcitx 5（%1），但当前自动选择 Fcitx 4；未使用").arg(environment.fcitx5.binaryPath));
        }
    }
    if (requested != FcitxFramework::Unknown && !selectionValid && active != FcitxFramework::Unknown) {
        add(QStringLiteral("framework-selection"), QStringLiteral("输入法框架"), QStringLiteral("所选输入法框架"),
            DiagStatus::Blocking,
            QStringLiteral("已指定 %1，但检测到的可用框架是 %2")
                .arg(fcitxFrameworkDisplayName(requested), fcitxFrameworkDisplayName(active)),
            QStringLiteral("改选“自动选择”，或先安装 %1 与 %2").arg(frameworkBinary(requested), frameworkPackage(requested)));
    }

    // 3. Rime 用户目录
    const QString userDir = active == FcitxFramework::Unknown ? QString() : paths.rimeUserDir(active);
    if (!userDir.isEmpty()) {
        bool exists = false;
        const bool writable = isWritableDirOrParent(userDir, &exists);
        const QString note = active == FcitxFramework::Fcitx4 ? QStringLiteral("（fcitx4 用户目录为设计适配，未验证）") : QString();
        if (!writable) {
            add(QStringLiteral("rime-user-dir"), QStringLiteral("Rime 方案"), QStringLiteral("Rime 用户目录"),
                DiagStatus::Blocking, QStringLiteral("用户 Rime 目录不可写：%1").arg(userDir),
                QStringLiteral("检查目录权限后重试"));
        } else if (!exists) {
            add(QStringLiteral("rime-user-dir"), QStringLiteral("Rime 方案"), QStringLiteral("Rime 用户目录"),
                DiagStatus::Warning, QStringLiteral("用户 Rime 目录尚不存在（安装时创建）：%1%2").arg(userDir, note),
                QStringLiteral("无需处理，安装器会自动创建"));
        } else {
            add(QStringLiteral("rime-user-dir"), QStringLiteral("Rime 方案"), QStringLiteral("Rime 用户目录"),
                DiagStatus::Pass, QStringLiteral("用户 Rime 目录可用：%1%2").arg(userDir, note));
        }
    }

    // 4. Rime 共享数据、rime_deployer、librime 与 Lua 插件
    const QStringList sharedDirs = environment.rime.rimeSharedDataDirs;
    if (sharedDirs.isEmpty()) {
        add(QStringLiteral("rime-shared"), QStringLiteral("Rime 方案"), QStringLiteral("Rime 共享数据"),
            DiagStatus::Blocking, QStringLiteral("未找到 Rime 共享数据目录（/usr/share/rime-data 等）"),
            QStringLiteral("安装 rime-prelude 等 Rime 数据包"));
    } else if (!environment.rime.rimeSharedDefaultFound) {
        add(QStringLiteral("rime-shared"), QStringLiteral("Rime 方案"), QStringLiteral("Rime 共享数据"),
            DiagStatus::Blocking,
            QStringLiteral("共享数据目录缺少 default.yaml：%1").arg(sharedDirs.join(QStringLiteral("、"))),
            QStringLiteral("安装 rime-prelude（提供 default.yaml）"));
    } else {
        add(QStringLiteral("rime-shared"), QStringLiteral("Rime 方案"), QStringLiteral("Rime 共享数据"),
            DiagStatus::Pass,
            QStringLiteral("共享数据目录：%1（default.yaml 存在，安装器不会修改它）").arg(sharedDirs.join(QStringLiteral("、"))));
    }
    if (environment.rime.rimeDeployerFound) {
        add(QStringLiteral("rime-deployer"), QStringLiteral("Rime 方案"), QStringLiteral("rime_deployer"),
            DiagStatus::Pass, QStringLiteral("已找到：%1").arg(environment.rime.rimeDeployerPath));
    } else {
        add(QStringLiteral("rime-deployer"), QStringLiteral("Rime 方案"), QStringLiteral("rime_deployer"),
            DiagStatus::Blocking, QStringLiteral("未找到 rime_deployer"),
            QStringLiteral("安装 librime-bin（提供 rime_deployer）"));
    }
    if (environment.rime.librimeFound) {
        add(QStringLiteral("rime-runtime"), QStringLiteral("Rime 方案"), QStringLiteral("librime 运行库"),
            DiagStatus::Pass,
            QStringLiteral("librime 运行库：%1%2").arg(environment.rime.librimeLibraryPath,
                                                    environment.rime.librimeVersion.isEmpty()
                                                        ? QString()
                                                        : QStringLiteral("（%1）").arg(environment.rime.librimeVersion)));
    } else {
        add(QStringLiteral("rime-runtime"), QStringLiteral("Rime 方案"), QStringLiteral("librime 运行库"),
            DiagStatus::Warning, QStringLiteral("未找到 librime 运行库（librime.so.1）"),
            QStringLiteral("安装 librime1；否则 rime_deployer 可能无法运行"));
    }
    if (environment.rime.rimePlugins.contains(QStringLiteral("lua"))) {
        add(QStringLiteral("rime-lua"), QStringLiteral("Rime 方案"), QStringLiteral("Lua 插件"), DiagStatus::Pass,
            QStringLiteral("已发现 Lua 插件（插件目录：%1）")
                .arg(environment.rime.rimePluginSearchDirs.join(QStringLiteral("、"))));
    } else {
        add(QStringLiteral("rime-lua"), QStringLiteral("Rime 方案"), QStringLiteral("Lua 插件"), DiagStatus::Blocking,
            QStringLiteral("未发现 librime Lua 插件（emoji、学习记录与编码提示依赖 Lua）"),
            QStringLiteral("安装 librime-plugin-lua"));
    }
    const QString openccPath = paths.resolveSystemPath(QStringLiteral("/usr/share/opencc/t2s.json"));
    const bool openccAvailable = QFileInfo(openccPath).isFile();
    if (openccAvailable) {
        add(QStringLiteral("opencc"), QStringLiteral("Rime 方案"), QStringLiteral("OpenCC 简繁转换"), DiagStatus::Pass,
            QStringLiteral("OpenCC 配置：%1").arg(openccPath));
    } else {
        add(QStringLiteral("opencc"), QStringLiteral("Rime 方案"), QStringLiteral("OpenCC 简繁转换"),
            DiagStatus::Warning,
            QStringLiteral("未找到 /usr/share/opencc/t2s.json（方案 simplifier 需要 OpenCC 配置）"),
            QStringLiteral("安装 libopencc-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config"));
    }

    // 5. 方案源与启用状态
    QString schemeId;
    if (report.resources.schemeDir.isEmpty()) {
        add(QStringLiteral("scheme-source"), QStringLiteral("Rime 方案"), QStringLiteral("方案源文件"),
            DiagStatus::Blocking,
            report.resources.schemeError.isEmpty() ? QStringLiteral("未找到方案源目录") : report.resources.schemeError,
            QStringLiteral("使用 --scheme-dir 指定含 manifest.json 的方案目录，或安装 t9linux 方案资源到 share/t9linux/scheme"));
    } else {
        QString err;
        SchemeManifest manifest;
        if (!validateSchemeDir(report.resources.schemeDir, &err, &manifest)) {
            add(QStringLiteral("scheme-source"), QStringLiteral("Rime 方案"), QStringLiteral("方案源文件"),
                DiagStatus::Blocking, err, QStringLiteral("修复方案目录后重新检查"));
        } else {
            report.schemeValid = true;
            report.manifest = manifest;
            schemeId = manifest.schema;
            add(QStringLiteral("scheme-source"), QStringLiteral("Rime 方案"), QStringLiteral("方案源文件"),
                DiagStatus::Pass,
                QStringLiteral("方案目录：%1（schema：%2，版本：%3，文件数：%4）")
                    .arg(report.resources.schemeDir, manifest.schema,
                         manifest.version.isEmpty() ? QStringLiteral("未标注") : manifest.version)
                    .arg(manifest.files.size()));
        }
    }
    if (!userDir.isEmpty() && !schemeId.isEmpty()) {
        const QString customPath = userDir + QLatin1Char('/') + QString::fromLatin1(kDefaultCustomFile);
        QByteArray existing;
        QString readError;
        if (!readTextFile(customPath, &existing, &readError)) {
            add(QStringLiteral("scheme-enabled"), QStringLiteral("Rime 方案"), QStringLiteral("方案启用状态"),
                DiagStatus::Blocking,
                QStringLiteral("无法读取用户 custom patch：%1（%2）").arg(customPath, readError),
                QStringLiteral("检查文件权限后重试"));
        } else if (RimeCustomPatch::containsSchema(existing, schemeId)) {
            add(QStringLiteral("scheme-enabled"), QStringLiteral("Rime 方案"), QStringLiteral("方案启用状态"),
                DiagStatus::Pass,
                QStringLiteral("方案 %1 已启用（%2）").arg(schemeId, customPath));
        } else {
            QByteArray merged;
            bool changed = false;
            QString mergeError;
            if (!RimeCustomPatch::enableSchema(existing, schemeId, &merged, &changed, &mergeError)) {
                add(QStringLiteral("scheme-enabled"), QStringLiteral("Rime 方案"), QStringLiteral("方案启用状态"),
                    DiagStatus::Blocking,
                    QStringLiteral("现有 %1 无法安全合并：%2").arg(customPath, mergeError),
                    QStringLiteral("手动修复该文件（需为 flow mapping 的 patch 块）后重试"));
            } else {
                add(QStringLiteral("scheme-enabled"), QStringLiteral("Rime 方案"), QStringLiteral("方案启用状态"),
                    DiagStatus::Warning,
                    QStringLiteral("方案 %1 尚未启用；安装时将通过 %2 的 patch/schema_list/+ 启用（不修改 /usr/share/rime-data）")
                        .arg(schemeId, customPath),
                    QStringLiteral("安装时自动处理，也可手动在 default.custom.yaml 中追加 schema_list/+"));
            }
        }
    }

    // 6. Onboard 虚拟键盘
    if (environment.onboard.installed) {
        add(QStringLiteral("onboard-installed"), QStringLiteral("Onboard 键盘"), QStringLiteral("Onboard 虚拟键盘"),
            DiagStatus::Pass, QStringLiteral("已安装：%1").arg(environment.onboard.binaryPath));
    } else {
        add(QStringLiteral("onboard-installed"), QStringLiteral("Onboard 键盘"), QStringLiteral("Onboard 虚拟键盘"),
            DiagStatus::Warning, QStringLiteral("未安装 Onboard（可选；不安装则跳过屏幕键盘布局）"),
            QStringLiteral("安装 onboard 后可在控制中心启动 T9 屏幕键盘"));
    }
    if (report.resources.resourcesDir.isEmpty()) {
        add(QStringLiteral("onboard-resources"), QStringLiteral("Onboard 键盘"), QStringLiteral("T9 布局资源"),
            DiagStatus::Warning,
            report.resources.resourcesError.isEmpty() ? QStringLiteral("未找到 Onboard T9 布局资源")
                                                      : report.resources.resourcesError,
            QStringLiteral("使用 --resources-dir 指定含 xiaobai-t9.onboard 与 xiaobai-t9.svg 的目录，或安装 t9linux Onboard 资源到 share/t9linux/onboard"));
    } else {
        report.onboardResourcesValid = true;
        add(QStringLiteral("onboard-resources"), QStringLiteral("Onboard 键盘"), QStringLiteral("T9 布局资源"),
            DiagStatus::Pass,
            QStringLiteral("布局资源目录：%1（xiaobai-t9.onboard + xiaobai-t9.svg）").arg(report.resources.resourcesDir));
    }
    const OnboardAdapter onboard(paths);
    const QString layoutsDir = onboard.userLayoutsDir();
    {
        bool exists = false;
        if (!isWritableDirOrParent(layoutsDir, &exists)) {
            add(QStringLiteral("onboard-user-dir"), QStringLiteral("Onboard 键盘"), QStringLiteral("Onboard 用户布局目录"),
                DiagStatus::Warning, QStringLiteral("用户布局目录不可写：%1").arg(layoutsDir),
                QStringLiteral("检查目录权限；Onboard 布局安装将失败"));
        } else {
            add(QStringLiteral("onboard-user-dir"), QStringLiteral("Onboard 键盘"), QStringLiteral("Onboard 用户布局目录"),
                DiagStatus::Pass,
                QStringLiteral("用户布局目录可用：%1%2")
                    .arg(layoutsDir, exists ? QString() : QStringLiteral("（安装时创建）")));
        }
    }
    {
        const bool layoutPresent = QFileInfo(layoutsDir + QLatin1Char('/') + QString::fromLatin1(kOnboardLayoutFile)).isFile();
        add(QStringLiteral("onboard-layout-state"), QStringLiteral("Onboard 键盘"), QStringLiteral("T9 布局安装状态"),
            DiagStatus::Info,
            layoutPresent ? QStringLiteral("已存在 xiaobai-t9 用户布局文件（安装时会先备份再更新）")
                          : QStringLiteral("尚未安装 xiaobai-t9 用户布局（安装时写入用户布局目录）"));
    }

    // 7. 当前输入法（只读查询）
    if (active != FcitxFramework::Unknown) {
        const FcitxInfo &info = frameworkInfo(active);
        if (info.running && !info.remotePath.isEmpty()) {
            Command command;
            command.program = info.remotePath;
            command.arguments = QStringList{QStringLiteral("-n")};
            const ProcessResult process = Process::run(command, 2000);
            if (process.success()) {
                const QString name = process.stdoutText().trimmed();
                add(QStringLiteral("current-input-method"), QStringLiteral("输入法框架"), QStringLiteral("当前输入法"),
                    DiagStatus::Info,
                    name.isEmpty() ? QStringLiteral("无法读取当前输入法名称（输出为空）")
                                   : QStringLiteral("当前输入法：%1").arg(name));
            } else {
                add(QStringLiteral("current-input-method"), QStringLiteral("输入法框架"), QStringLiteral("当前输入法"),
                    DiagStatus::Info, QStringLiteral("无法读取当前输入法：%1").arg(process.summary()));
            }
        } else {
            add(QStringLiteral("current-input-method"), QStringLiteral("输入法框架"), QStringLiteral("当前输入法"),
                DiagStatus::Info, QStringLiteral("输入法守护进程未运行，无法读取当前输入法"));
        }
    }

    // 8. 安装事务
    report.installTransactions = committedInstallTransactions(paths);
    if (report.installTransactions.isEmpty()) {
        add(QStringLiteral("transactions"), QStringLiteral("依赖与事务"), QStringLiteral("安装事务"), DiagStatus::Info,
            QStringLiteral("尚无已提交的安装事务"));
    } else {
        add(QStringLiteral("transactions"), QStringLiteral("依赖与事务"), QStringLiteral("安装事务"), DiagStatus::Info,
            QStringLiteral("检测到 %1 次已提交的安装事务，可在“卸载/回滚”页恢复").arg(report.installTransactions.size()),
            QStringLiteral("回滚前会先备份当前状态；回滚后可重新安装"));
    }

    // 9. 缺失依赖与 pkexec 安装命令
    bool strokeMissing = true;
    bool essayMissing = true;
    for (const QString &dir : sharedDirs) {
        if (QFileInfo(dir + QStringLiteral("/stroke.dict.yaml")).isFile()) {
            strokeMissing = false;
        }
        if (QFileInfo(dir + QStringLiteral("/essay.txt")).isFile()) {
            essayMissing = false;
        }
    }
    report.missingPackages = computeMissingPackages(environment, strokeMissing, essayMissing, !openccAvailable);
    if (!report.missingPackages.isEmpty()) {
        QString commandError;
        Command command;
        if (buildDependencyInstallCommand(report, options.environment, &command, &commandError)) {
            report.dependencyCommand = command;
            report.dependencyCommandValid = true;
        } else {
            report.dependencyCommandError = commandError;
            report.dependencyCommandValid = false;
        }
    } else {
        // 没有缺失依赖时无需安装命令，视为“命令有效（无需执行）”。
        report.dependencyCommandValid = true;
        report.dependencyCommand = Command();
    }
    if (report.missingPackages.isEmpty()) {
        add(QStringLiteral("dependencies"), QStringLiteral("依赖与事务"), QStringLiteral("依赖检查"), DiagStatus::Pass,
            QStringLiteral("未发现缺失依赖"));
    } else if (report.dependencyCommandValid) {
        add(QStringLiteral("dependencies"), QStringLiteral("依赖与事务"), QStringLiteral("依赖检查"),
            DiagStatus::Warning,
            QStringLiteral("缺少依赖：%1；建议命令：%2")
                .arg(report.missingPackages.join(QStringLiteral("、")), report.dependencyCommand.displayString()),
            QStringLiteral("可在“安装选项”页点击“安装缺失依赖…”（pkexec 会请求管理员授权），或手动执行上述命令"));
    } else {
        add(QStringLiteral("dependencies"), QStringLiteral("依赖与事务"), QStringLiteral("依赖检查"),
            DiagStatus::Warning,
            QStringLiteral("缺少依赖：%1（%2）").arg(report.missingPackages.join(QStringLiteral("、")),
                                                report.dependencyCommandError),
            QStringLiteral("请手动安装：%1").arg(report.missingPackages.join(QLatin1Char(' '))));
    }

    return report;
}

// ---------------------------------------------------------------------------
// 安装请求与依赖命令
// ---------------------------------------------------------------------------
bool buildInstallRequest(const DiagnosticsReport &report, const InstallOptions &options, InstallRequest *request,
                         QString *error)
{
    if (!request) {
        return setError(error, QStringLiteral("内部错误：request 为空"));
    }
    if (!report.installReady()) {
        const QStringList blockers = report.blockingMessages();
        return setError(error, QStringLiteral("环境检查存在阻塞项：%1")
                                   .arg(blockers.isEmpty() ? QStringLiteral("未知原因") : blockers.join(QStringLiteral("；"))));
    }
    if (!report.schemeValid || report.resources.schemeDir.isEmpty()) {
        return setError(error, report.resources.schemeError.isEmpty() ? QStringLiteral("方案源文件无效")
                                                                      : report.resources.schemeError);
    }
    if (report.selectedFramework == FcitxFramework::Unknown || !report.selectionValid) {
        return setError(error, QStringLiteral("未选择可用的输入法框架"));
    }
    if (options.installOnboard && !report.onboardResourcesValid) {
        return setError(error, report.resources.resourcesError.isEmpty()
                                   ? QStringLiteral("未找到有效的 Onboard 布局资源")
                                   : report.resources.resourcesError);
    }
    InstallRequest result;
    result.sourceRimeDir = report.resources.schemeDir;
    result.framework = report.selectedFramework;
    result.enableSchema = options.enableSchema;
    result.configureFcitx = options.configureFcitx;
    result.deployRime = options.deployRime;
    result.reloadFcitx = options.reloadFcitx;
    result.force = options.force;
    result.installOnboard = options.installOnboard;
    result.onboardResourceDir = options.installOnboard ? report.resources.resourcesDir : QString();
    result.deployTimeoutMs = options.deployTimeoutMs;
    result.reloadTimeoutMs = options.reloadTimeoutMs;
    *request = InstallService::populateRequest(result, report.environment);
    return true;
}

bool buildDependencyInstallCommand(const DiagnosticsReport &report, const QProcessEnvironment &environment,
                                   Command *command, QString *error)
{
    if (!command) {
        return setError(error, QStringLiteral("内部错误：command 为空"));
    }
    if (report.missingPackages.isEmpty()) {
        return setError(error, QStringLiteral("没有缺失的依赖"));
    }
    const QString manager = report.environment.packageManagerName.isEmpty()
                                ? QStringLiteral("apt-get")
                                : report.environment.packageManagerName;
    QString commandError;
    const Command result =
        DependencyInstaller::buildInstallCommand(report.missingPackages, manager, environment, &commandError);
    if (!result.isValid()) {
        return setError(error, commandError.isEmpty() ? QStringLiteral("无法构造依赖安装命令") : commandError);
    }
    *command = result;
    return true;
}

// ---------------------------------------------------------------------------
// 序列化与文本格式化
// ---------------------------------------------------------------------------
QJsonObject diagnosticsToJson(const DiagnosticsReport &report)
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), QStringLiteral(T9_LINUX_VERSION));
    root.insert(QStringLiteral("ready"), report.installReady());
    root.insert(QStringLiteral("counts"),
                QJsonObject{{QStringLiteral("pass"), report.passCount()},
                            {QStringLiteral("warning"), report.warningCount()},
                            {QStringLiteral("blocking"), report.blockingCount()},
                            {QStringLiteral("info"), report.infoCount()}});

    QJsonArray items;
    for (const DiagItem &item : report.items) {
        items.append(QJsonObject{{QStringLiteral("id"), item.id},
                                 {QStringLiteral("category"), item.category},
                                 {QStringLiteral("title"), item.title},
                                 {QStringLiteral("status"), diagStatusId(item.status)},
                                 {QStringLiteral("statusLabel"), diagStatusLabel(item.status)},
                                 {QStringLiteral("detail"), item.detail},
                                 {QStringLiteral("suggestion"), item.suggestion}});
    }
    root.insert(QStringLiteral("items"), items);

    root.insert(QStringLiteral("resources"),
                QJsonObject{{QStringLiteral("schemeDir"), report.resources.schemeDir},
                            {QStringLiteral("schemeError"), report.resources.schemeError},
                            {QStringLiteral("resourcesDir"), report.resources.resourcesDir},
                            {QStringLiteral("resourcesError"), report.resources.resourcesError},
                            {QStringLiteral("schemeValid"), report.schemeValid},
                            {QStringLiteral("onboardResourcesValid"), report.onboardResourcesValid},
                            {QStringLiteral("schemeCandidates"),
                             QJsonArray::fromStringList(report.resources.schemeCandidates)},
                            {QStringLiteral("resourceCandidates"),
                             QJsonArray::fromStringList(report.resources.resourceCandidates)}});
    root.insert(QStringLiteral("framework"),
                QJsonObject{{QStringLiteral("requested"), report.requestedFramework},
                            {QStringLiteral("active"), fcitxFrameworkId(report.environment.activeFramework)},
                            {QStringLiteral("selected"), fcitxFrameworkId(report.selectedFramework)},
                            {QStringLiteral("selectionValid"), report.selectionValid}});
    root.insert(QStringLiteral("scheme"),
                QJsonObject{{QStringLiteral("name"), report.manifest.name},
                            {QStringLiteral("version"), report.manifest.version},
                            {QStringLiteral("schema"), report.manifest.schema},
                            {QStringLiteral("fileCount"), report.manifest.files.size()}});
    root.insert(QStringLiteral("missingPackages"), QJsonArray::fromStringList(report.missingPackages));
    QJsonObject dependency;
    dependency.insert(QStringLiteral("valid"), report.dependencyCommandValid);
    dependency.insert(QStringLiteral("error"), report.dependencyCommandError);
    if (report.dependencyCommandValid && !report.dependencyCommand.program.isEmpty()) {
        dependency.insert(QStringLiteral("display"), report.dependencyCommand.displayString());
        dependency.insert(QStringLiteral("program"), report.dependencyCommand.program);
        dependency.insert(QStringLiteral("arguments"),
                          QJsonArray::fromStringList(report.dependencyCommand.arguments));
    }
    root.insert(QStringLiteral("dependencyCommand"), dependency);

    QJsonArray transactions;
    for (const TransactionRecord &record : report.installTransactions) {
        transactions.append(QJsonObject{{QStringLiteral("id"), record.id},
                                        {QStringLiteral("createdAtMs"), record.createdAtMs},
                                        {QStringLiteral("paths"), QJsonArray::fromStringList(record.paths)}});
    }
    root.insert(QStringLiteral("installTransactions"), transactions);

    const Environment &env = report.environment;
    root.insert(QStringLiteral("environment"),
                QJsonObject{{QStringLiteral("osPrettyName"), env.osPrettyName},
                            {QStringLiteral("osVersionId"), env.osVersionId},
                            {QStringLiteral("kernelVersion"), env.kernelVersion},
                            {QStringLiteral("architecture"), env.architecture},
                            {QStringLiteral("glibcVersion"), env.glibcVersion},
                            {QStringLiteral("qtMajor"), env.qtMajor},
                            {QStringLiteral("qtRuntimeVersion"), env.qtRuntimeVersion},
                            {QStringLiteral("dtkMajor"), env.dtkMajor},
                            {QStringLiteral("dtkVersion"), env.dtkVersion},
                            {QStringLiteral("sysroot"), env.sysroot},
                            {QStringLiteral("pkexecFound"), env.pkexecFound},
                            {QStringLiteral("packageManagerName"), env.packageManagerName}});
    return root;
}

QJsonObject installRequestToJson(const InstallRequest &request)
{
    QJsonObject root;
    root.insert(QStringLiteral("sourceRimeDir"), request.sourceRimeDir);
    root.insert(QStringLiteral("framework"), fcitxFrameworkId(request.framework));
    root.insert(QStringLiteral("enableSchema"), request.enableSchema);
    root.insert(QStringLiteral("configureFcitx"), request.configureFcitx);
    root.insert(QStringLiteral("deployRime"), request.deployRime);
    root.insert(QStringLiteral("reloadFcitx"), request.reloadFcitx);
    root.insert(QStringLiteral("force"), request.force);
    root.insert(QStringLiteral("installOnboard"), request.installOnboard);
    root.insert(QStringLiteral("onboardResourceDir"), request.onboardResourceDir);
    root.insert(QStringLiteral("deployerPath"), request.deployerPath);
    root.insert(QStringLiteral("deployTimeoutMs"), request.deployTimeoutMs);
    root.insert(QStringLiteral("reloadTimeoutMs"), request.reloadTimeoutMs);
    return root;
}

QJsonObject installResultToJson(const InstallResult &result)
{
    QJsonObject root;
    root.insert(QStringLiteral("ok"), result.ok);
    root.insert(QStringLiteral("rolledBack"), result.rolledBack);
    root.insert(QStringLiteral("reloaded"), result.reloaded);
    root.insert(QStringLiteral("deployed"), result.deployed);
    root.insert(QStringLiteral("error"), result.error);
    root.insert(QStringLiteral("warnings"), QJsonArray::fromStringList(result.warnings));
    root.insert(QStringLiteral("transactionId"), result.transactionId);
    root.insert(QStringLiteral("framework"), result.frameworkId);
    root.insert(QStringLiteral("rimeUserDir"), result.rimeUserDir);
    root.insert(QStringLiteral("profilePath"), result.profilePath);
    root.insert(QStringLiteral("sharedDataDir"), result.sharedDataDir);
    root.insert(QStringLiteral("writtenPaths"), QJsonArray::fromStringList(result.writtenPaths));
    root.insert(QStringLiteral("onboardTargets"), QJsonArray::fromStringList(result.onboardTargets));
    root.insert(QStringLiteral("plan"), QJsonArray::fromStringList(result.plan));
    return root;
}

QJsonObject uninstallResultToJson(const UninstallResult &result)
{
    QJsonObject root;
    root.insert(QStringLiteral("ok"), result.ok);
    root.insert(QStringLiteral("reloaded"), result.reloaded);
    root.insert(QStringLiteral("redeployed"), result.redeployed);
    root.insert(QStringLiteral("error"), result.error);
    root.insert(QStringLiteral("transactionId"), result.transactionId);
    root.insert(QStringLiteral("transactionsRestored"), result.transactionsRestored);
    root.insert(QStringLiteral("restoredPaths"), QJsonArray::fromStringList(result.restoredPaths));
    root.insert(QStringLiteral("warnings"), QJsonArray::fromStringList(result.warnings));
    return root;
}

QString formatDiagnosticsText(const DiagnosticsReport &report)
{
    QString out;
    out += QStringLiteral("小白 T9 安装器 · 环境检查\n");
    for (const DiagItem &item : report.items) {
        out += QStringLiteral("[%1] %2 · %3：%4\n")
                   .arg(diagStatusLabel(item.status), item.category, item.title, item.detail);
        if (!item.suggestion.isEmpty()) {
            out += QStringLiteral("       建议：%1\n").arg(item.suggestion);
        }
    }
    out += QStringLiteral("—— 汇总 ——\n");
    out += QStringLiteral("共 %1 项：通过 %2，提醒 %3，阻塞 %4，信息 %5\n")
               .arg(report.items.size())
               .arg(report.passCount())
               .arg(report.warningCount())
               .arg(report.blockingCount())
               .arg(report.infoCount());
    out += QStringLiteral("选定框架：%1\n")
               .arg(report.selectedFramework == FcitxFramework::Unknown
                        ? QStringLiteral("无（未检测到可用框架）")
                        : fcitxFrameworkDisplayName(report.selectedFramework));
    out += QStringLiteral("方案目录：%1\n")
               .arg(report.resources.schemeDir.isEmpty() ? QStringLiteral("未找到") : report.resources.schemeDir);
    out += QStringLiteral("Onboard 资源目录：%1\n")
               .arg(report.resources.resourcesDir.isEmpty() ? QStringLiteral("未找到") : report.resources.resourcesDir);
    out += QStringLiteral("缺失依赖：%1\n")
               .arg(report.missingPackages.isEmpty() ? QStringLiteral("无")
                                                     : report.missingPackages.join(QStringLiteral("、")));
    if (!report.missingPackages.isEmpty()) {
        if (report.dependencyCommandValid) {
            out += QStringLiteral("依赖安装命令：%1\n").arg(report.dependencyCommand.displayString());
        } else {
            out += QStringLiteral("依赖安装命令：无法生成（%1）\n").arg(report.dependencyCommandError);
        }
    }
    out += report.installReady() ? QStringLiteral("结论：环境满足安装条件，可执行一键部署\n")
                                 : QStringLiteral("结论：存在 %1 项阻塞，暂不能安装\n").arg(report.blockingCount());
    return out;
}

QString formatInstallResultText(const InstallResult &result)
{
    QString out;
    out += QStringLiteral("结果：%1\n").arg(result.ok ? QStringLiteral("成功") : QStringLiteral("失败"));
    if (!result.ok) {
        out += QStringLiteral("回滚：%1\n")
                   .arg(result.rolledBack ? QStringLiteral("已完成（用户目录已恢复安装前状态）")
                                          : QStringLiteral("未回滚（请查看错误信息并人工检查）"));
    }
    out += QStringLiteral("事务 ID：%1\n")
               .arg(result.transactionId.isEmpty() ? QStringLiteral("（无）") : result.transactionId);
    out += QStringLiteral("框架：%1\n")
               .arg(result.frameworkId.isEmpty() ? QStringLiteral("未知") : result.frameworkId);
    out += QStringLiteral("Rime 用户目录：%1\n")
               .arg(result.rimeUserDir.isEmpty() ? QStringLiteral("（无）") : result.rimeUserDir);
    out += QStringLiteral("fcitx 配置：%1\n")
               .arg(result.profilePath.isEmpty() ? QStringLiteral("（无）") : result.profilePath);
    out += QStringLiteral("Rime 共享数据：%1\n")
               .arg(result.sharedDataDir.isEmpty() ? QStringLiteral("（无）") : result.sharedDataDir);
    out += QStringLiteral("已部署 Rime：%1\n").arg(yesNo(result.deployed));
    out += QStringLiteral("已重载输入法：%1\n").arg(yesNo(result.reloaded));
    if (!result.writtenPaths.isEmpty()) {
        out += QStringLiteral("写入/变更路径：\n");
        for (const QString &path : result.writtenPaths) {
            out += QStringLiteral("  - %1\n").arg(path);
        }
    }
    if (!result.onboardTargets.isEmpty()) {
        out += QStringLiteral("Onboard 布局目标：\n");
        for (const QString &path : result.onboardTargets) {
            out += QStringLiteral("  - %1\n").arg(path);
        }
    }
    if (!result.warnings.isEmpty()) {
        out += QStringLiteral("警告：\n");
        for (const QString &warning : result.warnings) {
            out += QStringLiteral("  - %1\n").arg(warning);
        }
    }
    if (!result.error.isEmpty()) {
        out += QStringLiteral("错误：%1\n").arg(result.error);
    }
    return out;
}

QString formatInstallLog(const InstallRequest &request, const InstallResult &result)
{
    QString out;
    out += QStringLiteral("== 小白 T9 一键部署安装 ==\n");
    out += QStringLiteral("方案来源：%1\n").arg(request.sourceRimeDir);
    out += QStringLiteral("目标框架：%1\n").arg(fcitxFrameworkDisplayName(request.framework));
    out += QStringLiteral("选项：启用方案=%1，配置 fcitx=%2，部署 Rime=%3，重载输入法=%4，安装 Onboard 布局=%5，覆盖=%6\n")
               .arg(yesNo(request.enableSchema), yesNo(request.configureFcitx), yesNo(request.deployRime),
                    yesNo(request.reloadFcitx), yesNo(request.installOnboard), yesNo(request.force));
    if (!result.plan.isEmpty()) {
        out += QStringLiteral("步骤计划：\n");
        for (const QString &step : result.plan) {
            out += QStringLiteral("  - %1\n").arg(step);
        }
    }
    out += formatInstallResultText(result);
    return out;
}

QString formatUninstallResultText(const UninstallResult &result)
{
    QString out;
    out += QStringLiteral("== 小白 T9 卸载/回滚 ==\n");
    out += QStringLiteral("结果：%1\n").arg(result.ok ? QStringLiteral("成功") : QStringLiteral("失败"));
    out += QStringLiteral("事务 ID：%1\n")
               .arg(result.transactionId.isEmpty() ? QStringLiteral("（未指定，恢复最近一次安装事务）")
                                                   : result.transactionId);
    out += QStringLiteral("恢复事务数：%1\n").arg(result.transactionsRestored);
    out += QStringLiteral("重新部署 Rime：%1\n").arg(yesNo(result.redeployed));
    out += QStringLiteral("重载输入法：%1\n").arg(yesNo(result.reloaded));
    if (!result.restoredPaths.isEmpty()) {
        out += QStringLiteral("恢复路径：\n");
        for (const QString &path : result.restoredPaths) {
            out += QStringLiteral("  - %1\n").arg(path);
        }
    }
    if (!result.warnings.isEmpty()) {
        out += QStringLiteral("警告：\n");
        for (const QString &warning : result.warnings) {
            out += QStringLiteral("  - %1\n").arg(warning);
        }
    }
    if (!result.error.isEmpty()) {
        out += QStringLiteral("错误：%1\n").arg(result.error);
    }
    return out;
}

// ---------------------------------------------------------------------------
// 非交互入口
// ---------------------------------------------------------------------------
HeadlessResult runHeadlessCheck(const CliOptions &options, const HeadlessContext &context)
{
    const DiagnosticsReport report = diagnosticsForCli(options, context);
    if (options.json) {
        return okResult(jsonText(diagnosticsToJson(report)), 0);
    }
    return okResult(formatDiagnosticsText(report), 0);
}

HeadlessResult runHeadlessInstall(const CliOptions &options, const HeadlessContext &context)
{
    if (!options.yes) {
        return errorResult(QStringLiteral("非交互安装必须显式传入 --yes"), 1);
    }
    const DiagnosticsReport report = diagnosticsForCli(options, context);
    if (!report.installReady()) {
        QString message = QStringLiteral("环境检查未通过，拒绝安装：\n");
        for (const QString &blocker : report.blockingMessages()) {
            message += QStringLiteral("  - %1\n").arg(blocker);
        }
        return errorResult(message, 2);
    }
    InstallOptions installOptions;
    installOptions.enableSchema = !options.noEnableSchema;
    installOptions.configureFcitx = !options.noConfigureFcitx;
    installOptions.deployRime = !options.noDeploy;
    installOptions.reloadFcitx = !options.noReload;
    installOptions.installOnboard = !options.noOnboard;
    installOptions.force = options.force;
    InstallRequest request;
    QString error;
    if (!buildInstallRequest(report, installOptions, &request, &error)) {
        return errorResult(QStringLiteral("无法构造安装请求：%1").arg(error), 1);
    }
    const InstallService service(XdgPaths(context.environment));
    const InstallResult result = service.install(request);
    if (options.json) {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), result.ok);
        root.insert(QStringLiteral("result"), installResultToJson(result));
        return okResult(jsonText(root), result.ok ? 0 : 1);
    }
    return okResult(formatInstallLog(request, result), result.ok ? 0 : 1);
}

HeadlessResult runHeadlessUninstall(const CliOptions &options, const HeadlessContext &context)
{
    if (!options.yes) {
        return errorResult(QStringLiteral("非交互卸载/回滚必须显式传入 --yes"), 1);
    }
    const InstallService service(XdgPaths(context.environment));
    const UninstallResult result = service.uninstall(options.transactionId, true, true);
    if (options.json) {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), result.ok);
        root.insert(QStringLiteral("result"), uninstallResultToJson(result));
        return okResult(jsonText(root), result.ok ? 0 : 1);
    }
    return okResult(formatUninstallResultText(result), result.ok ? 0 : 1);
}

HeadlessResult runHeadlessDepsPlan(const CliOptions &options, const HeadlessContext &context)
{
    const DiagnosticsReport report = diagnosticsForCli(options, context);
    const bool planReady = report.missingPackages.isEmpty() || report.dependencyCommandValid;
    if (options.json) {
        QJsonObject root;
        root.insert(QStringLiteral("ready"), report.installReady());
        root.insert(QStringLiteral("missingPackages"), QJsonArray::fromStringList(report.missingPackages));
        root.insert(QStringLiteral("commandValid"), report.dependencyCommandValid);
        root.insert(QStringLiteral("error"), report.dependencyCommandError);
        if (report.dependencyCommandValid && !report.dependencyCommand.program.isEmpty()) {
            root.insert(QStringLiteral("command"),
                        QJsonObject{{QStringLiteral("program"), report.dependencyCommand.program},
                                    {QStringLiteral("arguments"),
                                     QJsonArray::fromStringList(report.dependencyCommand.arguments)},
                                    {QStringLiteral("display"), report.dependencyCommand.displayString()}});
        }
        return okResult(jsonText(root), planReady ? 0 : 2);
    }
    QString out = QStringLiteral("== 小白 T9 依赖计划 ==\n");
    if (report.missingPackages.isEmpty()) {
        out += QStringLiteral("缺失依赖：无\n");
    } else {
        out += QStringLiteral("缺失依赖：%1\n").arg(report.missingPackages.join(QStringLiteral("、")));
        if (report.dependencyCommandValid) {
            out += QStringLiteral("建议命令：%1\n").arg(report.dependencyCommand.displayString());
            out += QStringLiteral("说明：该命令通过 pkexec 请求管理员授权；执行需显式运行 --install-deps --yes\n");
        } else {
            out += QStringLiteral("无法生成安装命令：%1\n").arg(report.dependencyCommandError);
        }
    }
    return okResult(out, planReady ? 0 : 2);
}

HeadlessResult runHeadlessInstallDeps(const CliOptions &options, const HeadlessContext &context)
{
    if (!options.yes) {
        return errorResult(QStringLiteral("非交互安装依赖必须显式传入 --yes"), 1);
    }
    const DiagnosticsReport report = diagnosticsForCli(options, context);
    if (report.missingPackages.isEmpty()) {
        if (options.json) {
            QJsonObject root;
            root.insert(QStringLiteral("ok"), true);
            root.insert(QStringLiteral("missingPackages"), QJsonArray());
            return okResult(jsonText(root), 0);
        }
        return okResult(QStringLiteral("没有缺失的依赖，无需安装。\n"), 0);
    }
    QString error;
    Command command;
    if (!buildDependencyInstallCommand(report, context.environment, &command, &error)) {
        return errorResult(QStringLiteral("无法构造依赖安装命令：%1").arg(error), 2);
    }
    const ProcessResult process = Process::run(command, 600000);
    if (options.json) {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), process.success());
        root.insert(QStringLiteral("missingPackages"), QJsonArray::fromStringList(report.missingPackages));
        root.insert(QStringLiteral("command"), command.displayString());
        root.insert(QStringLiteral("process"),
                    QJsonObject{{QStringLiteral("started"), process.started},
                                {QStringLiteral("timedOut"), process.timedOut},
                                {QStringLiteral("exitCode"), process.exitCode},
                                {QStringLiteral("error"), process.errorString}});
        root.insert(QStringLiteral("stdout"), process.stdoutText());
        root.insert(QStringLiteral("stderr"), process.stderrText());
        return okResult(jsonText(root), process.success() ? 0 : 1);
    }
    QString out = QStringLiteral("== 小白 T9 依赖安装（pkexec）==\n");
    out += QStringLiteral("缺失依赖：%1\n").arg(report.missingPackages.join(QStringLiteral("、")));
    out += QStringLiteral("命令：%1\n").arg(command.displayString());
    out += QStringLiteral("结果：%1\n").arg(process.summary());
    if (!process.stdoutText().trimmed().isEmpty()) {
        out += QStringLiteral("标准输出：\n%1\n").arg(process.stdoutText().trimmed());
    }
    if (!process.stderrText().trimmed().isEmpty()) {
        out += QStringLiteral("标准错误：\n%1\n").arg(process.stderrText().trimmed());
    }
    return okResult(out, process.success() ? 0 : 1);
}

FcitxFramework frameworkFromCli(const QString &value)
{
    const QString normalized = value.trimmed().toLower();
    if (normalized == QLatin1String("fcitx5") || normalized == QLatin1String("5")) {
        return FcitxFramework::Fcitx5;
    }
    if (normalized == QLatin1String("fcitx4") || normalized == QLatin1String("4")) {
        return FcitxFramework::Fcitx4;
    }
    return FcitxFramework::Unknown;
}

QString frameworkCliValue(FcitxFramework framework)
{
    switch (framework) {
    case FcitxFramework::Fcitx5:
        return QStringLiteral("fcitx5");
    case FcitxFramework::Fcitx4:
        return QStringLiteral("fcitx4");
    case FcitxFramework::Unknown:
        break;
    }
    return QStringLiteral("auto");
}

} // namespace installer
} // namespace t9
