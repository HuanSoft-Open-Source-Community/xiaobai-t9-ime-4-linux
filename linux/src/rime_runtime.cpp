// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/rime_runtime.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

#include "t9linux/transaction.h"

#ifndef T9_BUNDLED_RIME_RUNTIME_DIR
#define T9_BUNDLED_RIME_RUNTIME_DIR ""
#endif
#ifndef T9_BUNDLED_RIME_RUNTIME_RELATIVE
#define T9_BUNDLED_RIME_RUNTIME_RELATIVE "lib/t9linux/rime-lua"
#endif

namespace t9 {

namespace {

/// Qt 5.11 兼容：使用默认 split（保留空项）再手动跳过空项，避免 Qt 5.14 才有的 SkipEmptyParts 重载参数。
QStringList splitSkipEmptyParts(const QString &text, QChar separator)
{
    const QStringList rawParts = text.split(separator);
    QStringList parts;
    parts.reserve(rawParts.size());
    for (const QString &part : rawParts) {
        if (!part.isEmpty()) {
            parts.append(part);
        }
    }
    return parts;
}

QString multiarchTriple()
{
#if defined(__x86_64__)
    return QStringLiteral("x86_64-linux-gnu");
#elif defined(__aarch64__)
    return QStringLiteral("aarch64-linux-gnu");
#elif defined(__i386__)
    return QStringLiteral("i386-linux-gnu");
#elif defined(__arm__)
    return QStringLiteral("arm-linux-gnueabihf");
#elif defined(__loongarch64)
    return QStringLiteral("loongarch64-linux-gnu");
#elif defined(__riscv) && __riscv_xlen == 64
    return QStringLiteral("riscv64-linux-gnu");
#else
    return QString();
#endif
}

QString readFileText(const QString &path, bool *ok = nullptr)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (ok) {
            *ok = false;
        }
        return QString();
    }
    if (ok) {
        *ok = true;
    }
    return QString::fromUtf8(file.readAll());
}

bool readFileBytes(const QString &path, QByteArray *bytes, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    *bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = QStringLiteral("读取 %1 失败：%2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

bool sha256File(const QString &path, QString *hash, qint64 *size, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    QCryptographicHash digest(QCryptographicHash::Sha256);
    const qint64 chunkSize = 1 << 20;
    qint64 total = 0;
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(chunkSize);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError) {
            if (error) {
                *error = QStringLiteral("读取 %1 失败：%2").arg(path, file.errorString());
            }
            return false;
        }
        digest.addData(chunk);
        total += chunk.size();
    }
    *hash = QString::fromLatin1(digest.result().toHex());
    if (size) {
        *size = total;
    }
    return true;
}

bool isSimpleFileName(const QString &name)
{
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        return false;
    }
    return !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'))
            && !name.contains(QChar(0));
}

bool isAllowedBundleFileName(const QString &name)
{
    if (name == QLatin1String("fcitx-rime.so") || name == QLatin1String("librime.so.1")) {
        return true;
    }
    static const QRegularExpression versioned(QStringLiteral("^librime\\.so\\.1\\.[0-9]+(\\.[0-9]+)*$"));
    return versioned.match(name).hasMatch();
}

QString canonicalInBundle(const QString &bundleDir, const QString &name, bool *ok, QString *error)
{
    const QString path = bundleDir + QLatin1Char('/') + name;
    const QFileInfo info(path);
    if (!info.exists()) {
        if (error) {
            *error = QStringLiteral("随包文件缺失：%1").arg(name);
        }
        *ok = false;
        return QString();
    }
    if (info.isSymLink()) {
        const QString target = info.canonicalFilePath();
        const QString root = QFileInfo(bundleDir).canonicalFilePath();
        if (target.isEmpty() || root.isEmpty() || !target.startsWith(root + QLatin1Char('/'))) {
            if (error) {
                *error = QStringLiteral("随包文件 %1 的符号链接指向目录之外，拒绝使用").arg(name);
            }
            *ok = false;
            return QString();
        }
        if (!QFileInfo(target).isFile()) {
            if (error) {
                *error = QStringLiteral("随包文件 %1 的符号链接目标不是普通文件").arg(name);
            }
            *ok = false;
            return QString();
        }
        *ok = true;
        return target;
    }
    if (!info.isFile()) {
        if (error) {
            *error = QStringLiteral("随包路径不是普通文件：%1").arg(name);
        }
        *ok = false;
        return QString();
    }
    *ok = true;
    return path;
}

bool checkNoSymlinkComponents(const QString &baseDir, const QString &relative, QString *error)
{
    QString current = baseDir;
    const QStringList parts = splitSkipEmptyParts(relative, QLatin1Char('/'));
    for (const QString &part : parts) {
        current += QLatin1Char('/') + part;
        const QFileInfo info(current);
        if (info.isSymLink()) {
            if (error) {
                *error = QStringLiteral("目录路径是符号链接，拒绝写入：%1").arg(current);
            }
            return false;
        }
        if (info.exists() && !info.isDir()) {
            if (error) {
                *error = QStringLiteral("路径不是目录：%1").arg(current);
            }
            return false;
        }
    }
    return true;
}

QString markerJson(const RimeRuntimeBundle &bundle)
{
    QJsonObject files;
    for (const RimeRuntimeFile &file : bundle.files) {
        files.insert(file.name, file.sha256);
    }
    QJsonObject root;
    root.insert(QStringLiteral("schema"), 1);
    root.insert(QStringLiteral("name"), QStringLiteral("t9-rime-lua"));
    root.insert(QStringLiteral("version"), bundle.version);
    root.insert(QStringLiteral("librime"), bundle.librimeVersion);
    root.insert(QStringLiteral("lua"), bundle.luaVersion);
    root.insert(QStringLiteral("fcitx-rime"), bundle.fcitxRimeVersion);
    root.insert(QStringLiteral("files"), files);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QHash<QString, QString> readMarker(const XdgPaths &paths, bool *exists, bool *symlink, bool *parseOk)
{
    QHash<QString, QString> result;
    *exists = false;
    *symlink = false;
    *parseOk = true;
    const QString path = RimeRuntime::markerPath(paths);
    const QFileInfo info(path);
    if (!info.exists() && !info.isSymLink()) {
        return result;
    }
    *exists = true;
    if (info.isSymLink()) {
        *symlink = true;
        return result;
    }
    if (!info.isFile()) {
        *parseOk = false;
        return result;
    }
    bool readOk = false;
    const QString text = readFileText(path, &readOk);
    if (!readOk) {
        *parseOk = false;
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        *parseOk = false;
        return result;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schema")).toInt() != 1
        || root.value(QStringLiteral("name")).toString() != QLatin1String("t9-rime-lua")) {
        *parseOk = false;
        return result;
    }
    const QJsonObject files = root.value(QStringLiteral("files")).toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (it.value().isString()) {
            result.insert(it.key(), it.value().toString());
        }
    }
    return result;
}

} // namespace

RimeRuntimeBundle RimeRuntime::inspectBundle(const QString &directory)
{
    RimeRuntimeBundle bundle;
    bundle.directory = QDir::cleanPath(directory);
    if (directory.isEmpty()) {
        bundle.detail = QStringLiteral("未指定随包 Rime Lua 运行库目录");
        return bundle;
    }
    const QFileInfo dirInfo(bundle.directory);
    if (dirInfo.isSymLink()) {
        bundle.detail = QStringLiteral("随包运行库目录是符号链接，拒绝使用：%1").arg(bundle.directory);
        return bundle;
    }
    if (!dirInfo.isDir()) {
        bundle.detail = QStringLiteral("随包 Rime Lua 运行库目录不存在：%1").arg(bundle.directory);
        return bundle;
    }
    const QString manifestPath = bundle.directory + QLatin1Char('/') + QLatin1String(kManifestName);
    const QFileInfo manifestInfo(manifestPath);
    if (manifestInfo.isSymLink()) {
        bundle.present = true;
        bundle.detail = QStringLiteral("manifest.json 是符号链接，拒绝使用");
        return bundle;
    }
    if (!manifestInfo.isFile()) {
        bundle.detail = QStringLiteral("未找到随包 Rime Lua 运行库（缺少 manifest.json）：%1")
                                .arg(bundle.directory);
        return bundle;
    }
    bundle.present = true;
    bool readOk = false;
    const QString manifestText = readFileText(manifestPath, &readOk);
    if (!readOk) {
        bundle.detail = QStringLiteral("无法读取 %1").arg(manifestPath);
        return bundle;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(manifestText.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        bundle.detail = QStringLiteral("manifest.json 解析失败：%1").arg(parseError.errorString());
        return bundle;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schema")).toInt() != 1
        || root.value(QStringLiteral("name")).toString() != QLatin1String("t9-rime-lua")
        || root.value(QStringLiteral("framework")).toString() != QLatin1String("fcitx4")) {
        bundle.detail = QStringLiteral("manifest.json 标识不受支持（需要 schema=1、name=t9-rime-lua、framework=fcitx4）");
        return bundle;
    }
    bundle.version = root.value(QStringLiteral("version")).toString();
    bundle.librimeVersion = root.value(QStringLiteral("librime")).toString();
    bundle.luaVersion = root.value(QStringLiteral("lua")).toString();
    bundle.fcitxRimeVersion = root.value(QStringLiteral("fcitx-rime")).toString();
    if (bundle.version.isEmpty()) {
        bundle.detail = QStringLiteral("manifest.json 缺少 version");
        return bundle;
    }
    if (!root.value(QStringLiteral("files")).isArray()) {
        bundle.detail = QStringLiteral("manifest.json 缺少 files 数组");
        return bundle;
    }
    const QJsonArray files = root.value(QStringLiteral("files")).toArray();
    if (files.isEmpty()) {
        bundle.detail = QStringLiteral("manifest.json 的 files 为空");
        return bundle;
    }
    static const QRegularExpression sha256Pattern(QStringLiteral("^[0-9a-f]{64}$"));
    bool hasFcitxRime = false;
    bool hasLibrimeMajor = false;
    bool hasLibrimeVersioned = false;
    for (const QJsonValue &value : files) {
        if (!value.isObject()) {
            bundle.detail = QStringLiteral("manifest.json 的 files 项格式错误");
            return bundle;
        }
        const QJsonObject object = value.toObject();
        RimeRuntimeFile file;
        file.name = object.value(QStringLiteral("name")).toString();
        file.size = static_cast<qint64>(object.value(QStringLiteral("size")).toDouble(-1));
        file.sha256 = object.value(QStringLiteral("sha256")).toString();
        if (!isSimpleFileName(file.name) || !isAllowedBundleFileName(file.name)) {
            bundle.detail = QStringLiteral("manifest.json 包含不允许的文件名：%1").arg(file.name);
            return bundle;
        }
        if (file.size < 0 || !sha256Pattern.match(file.sha256).hasMatch()) {
            bundle.detail = QStringLiteral("manifest.json 中 %1 的 size/sha256 格式错误").arg(file.name);
            return bundle;
        }
        for (const RimeRuntimeFile &existing : bundle.files) {
            if (existing.name == file.name) {
                bundle.detail = QStringLiteral("manifest.json 重复列出文件：%1").arg(file.name);
                return bundle;
            }
        }
        bool resolveOk = false;
        QString resolveError;
        const QString resolved = canonicalInBundle(bundle.directory, file.name, &resolveOk, &resolveError);
        if (!resolveOk) {
            bundle.detail = resolveError;
            return bundle;
        }
        QString actualHash;
        qint64 actualSize = -1;
        QString hashError;
        if (!sha256File(resolved, &actualHash, &actualSize, &hashError)) {
            bundle.detail = hashError;
            return bundle;
        }
        if (actualSize != file.size) {
            bundle.detail = QStringLiteral("随包文件 %1 大小不符（清单 %2，实际 %3）")
                                    .arg(file.name)
                                    .arg(file.size)
                                    .arg(actualSize);
            return bundle;
        }
        if (actualHash != file.sha256) {
            bundle.detail = QStringLiteral("随包文件 %1 的 SHA-256 校验失败").arg(file.name);
            return bundle;
        }
        if (file.name == QLatin1String("fcitx-rime.so")) {
            hasFcitxRime = true;
        } else if (file.name == QLatin1String("librime.so.1")) {
            hasLibrimeMajor = true;
        } else {
            hasLibrimeVersioned = true;
        }
        bundle.files.append(file);
    }
    if (!hasFcitxRime || !hasLibrimeMajor || !hasLibrimeVersioned) {
        bundle.detail = QStringLiteral("manifest.json 必须同时包含 fcitx-rime.so、librime.so.1 与带版本号的 librime.so.1.x");
        return bundle;
    }
    bundle.valid = true;
    return bundle;
}

RimeRuntimeBundle RimeRuntime::resolveBundle(const QString &appDir,
                                             const QString &overrideDirectory,
                                             const QString &systemRoot)
{
    QStringList candidates;
    auto mapSystem = [&systemRoot](const QString &path) {
        if (systemRoot.isEmpty() || path.isEmpty()) {
            return path;
        }
        const QString root = systemRoot.endsWith(QLatin1Char('/')) ? systemRoot.chopped(1) : systemRoot;
        if (path.startsWith(root + QLatin1Char('/'))) {
            return path;
        }
        return root + path;
    };
    if (!overrideDirectory.isEmpty()) {
        candidates << QDir::cleanPath(overrideDirectory);
    }
    const QString compiled = QString::fromLatin1(T9_BUNDLED_RIME_RUNTIME_DIR);
    if (!compiled.isEmpty()) {
        candidates << QDir::cleanPath(mapSystem(compiled));
    }
    const QString relative = QString::fromLatin1(T9_BUNDLED_RIME_RUNTIME_RELATIVE);
    if (!appDir.isEmpty()) {
        const QString appAbs = QDir(appDir).absolutePath();
        const QString parent = QFileInfo(appAbs).absolutePath();
        const QString triple = multiarchTriple();
        QStringList suffixes;
        if (!triple.isEmpty()) {
            suffixes << QStringLiteral("lib/") + triple;
        }
        suffixes << QStringLiteral("lib") << QStringLiteral("lib64") << QStringLiteral("share");
        if (!relative.isEmpty()) {
            const QStringList parts = splitSkipEmptyParts(relative, QLatin1Char('/'));
            if (parts.size() >= 2) {
                // 安装布局 <prefix>/<libdir>/t9linux/rime-lua：由 appDir 所在 prefix 推导。
                const QString tail = parts.mid(parts.size() - 2).join(QLatin1Char('/'));
                for (const QString &suffix : suffixes) {
                    candidates << parent + QLatin1Char('/') + suffix + QLatin1Char('/') + tail;
                }
            }
        }
        const QString shareCandidate = parent + QStringLiteral("/share/t9linux/rime-lua");
        candidates << shareCandidate;
    }
    const QString manifestName = QLatin1String(kManifestName);
    for (const QString &candidate : candidates) {
        const QFileInfo manifest(candidate + QLatin1Char('/') + manifestName);
        if (manifest.exists() || manifest.isSymLink()) {
            return inspectBundle(candidate);
        }
    }
    RimeRuntimeBundle bundle;
    bundle.directory = candidates.isEmpty() ? QString() : candidates.first();
    bundle.detail = QStringLiteral("未找到随包的 Rime Lua 运行库（查找位置：%1）")
                            .arg(candidates.isEmpty() ? QStringLiteral("无") : candidates.join(QStringLiteral("、")));
    return bundle;
}

bool RimeRuntime::supportsFramework(FcitxFramework framework)
{
    return framework == FcitxFramework::Fcitx4;
}

QString RimeRuntime::userLibDir(const XdgPaths &paths)
{
    return paths.configHome() + QStringLiteral("/fcitx/lib");
}

QString RimeRuntime::bundleInstallDir(const XdgPaths &paths)
{
    return paths.dataHome() + QStringLiteral("/t9linux/") + QLatin1String(kBundleDirName);
}

QString RimeRuntime::markerPath(const XdgPaths &paths)
{
    return bundleInstallDir(paths) + QStringLiteral("/installed.json");
}

QStringList RimeRuntime::targetPaths(const XdgPaths &paths, const RimeRuntimeBundle &bundle)
{
    QStringList list;
    const QString libDir = userLibDir(paths);
    for (const RimeRuntimeFile &file : bundle.files) {
        list << libDir + QLatin1Char('/') + file.name;
    }
    return list;
}

bool RimeRuntime::isDeployed(const XdgPaths &paths, const RimeRuntimeBundle &bundle, QString *detail)
{
    if (!bundle.valid) {
        if (detail) {
            *detail = bundle.detail;
        }
        return false;
    }
    bool markerExists = false;
    bool markerSymlink = false;
    bool markerParseOk = true;
    const QHash<QString, QString> tracked = readMarker(paths, &markerExists, &markerSymlink, &markerParseOk);
    if (!markerExists) {
        if (detail) {
            *detail = QStringLiteral("尚未部署随包 Rime Lua 运行库");
        }
        return false;
    }
    if (markerSymlink || !markerParseOk) {
        if (detail) {
            *detail = QStringLiteral("运行库安装标记不可信");
        }
        return false;
    }
    const QString libDir = userLibDir(paths);
    for (const RimeRuntimeFile &file : bundle.files) {
        const QString target = libDir + QLatin1Char('/') + file.name;
        const QFileInfo info(target);
        if (info.isSymLink() || !info.isFile()) {
            if (detail) {
                *detail = QStringLiteral("缺少运行库文件：%1").arg(target);
            }
            return false;
        }
        QString actualHash;
        QString error;
        if (!sha256File(target, &actualHash, nullptr, &error)) {
            if (detail) {
                *detail = error;
            }
            return false;
        }
        if (actualHash != file.sha256) {
            if (detail) {
                *detail = QStringLiteral("运行库文件内容不匹配：%1").arg(target);
            }
            return false;
        }
        if (tracked.value(file.name) != file.sha256) {
            if (detail) {
                *detail = QStringLiteral("安装标记未记录当前版本文件：%1").arg(file.name);
            }
            return false;
        }
    }
    return true;
}

RimeRuntimeResult RimeRuntime::deployBundled(const XdgPaths &paths,
                                             const RimeRuntimeBundle &bundle,
                                             bool force)
{
    RimeRuntimeResult result;
    result.markerPath = markerPath(paths);
    if (!bundle.valid) {
        result.error = QStringLiteral("随包 Rime Lua 运行库校验失败：%1").arg(bundle.detail);
        return result;
    }
    const QString libDir = userLibDir(paths);
    const QString markerDir = paths.dataHome() + QStringLiteral("/t9linux/") + QLatin1String(kBundleDirName);
    QString dirError;
    if (!checkNoSymlinkComponents(paths.configHome(), QStringLiteral("fcitx/lib"), &dirError)
        || !checkNoSymlinkComponents(paths.dataHome(), QStringLiteral("t9linux/") + QLatin1String(kBundleDirName),
                                     &dirError)) {
        result.error = dirError;
        return result;
    }
    bool markerExists = false;
    bool markerSymlink = false;
    bool markerParseOk = true;
    QHash<QString, QString> tracked = readMarker(paths, &markerExists, &markerSymlink, &markerParseOk);
    if (markerSymlink) {
        result.error = QStringLiteral("运行库安装标记是符号链接，拒绝写入：%1").arg(result.markerPath);
        return result;
    }
    if (!markerParseOk) {
        tracked.clear();
        result.warnings << QStringLiteral("已有运行库安装标记无法解析，按未跟踪处理：%1").arg(result.markerPath);
    }

    struct Pending {
        QString source;
        QString target;
        QString sha256;
        QByteArray bytes;
    };
    QList<Pending> pending;
    bool needMarkerWrite = !markerExists;
    QStringList skipped;
    const QString existingMarker = markerExists && markerParseOk ? readFileText(result.markerPath) : QString();
    const QString desiredMarker = markerJson(bundle);
    if (markerExists && markerParseOk && existingMarker != desiredMarker) {
        needMarkerWrite = true;
    }
    for (const RimeRuntimeFile &file : bundle.files) {
        bool resolveOk = false;
        QString resolveError;
        const QString source = canonicalInBundle(bundle.directory, file.name, &resolveOk, &resolveError);
        if (!resolveOk) {
            result.error = resolveError;
            return result;
        }
        const QString target = libDir + QLatin1Char('/') + file.name;
        const QFileInfo info(target);
        if (info.isSymLink()) {
            result.error = QStringLiteral("目标路径是符号链接，拒绝写入：%1").arg(target);
            return result;
        }
        if (info.exists() && !info.isFile()) {
            result.error = QStringLiteral("目标路径不是普通文件，拒绝写入：%1").arg(target);
            return result;
        }
        bool needWrite = true;
        if (info.isFile()) {
            QString currentHash;
            QString error;
            if (!sha256File(target, &currentHash, nullptr, &error)) {
                result.error = error;
                return result;
            }
            if (currentHash == file.sha256) {
                needWrite = false;
                skipped << target;
            } else if (!force && tracked.value(file.name) != currentHash) {
                result.error = QStringLiteral("目标文件已存在且不是由本程序部署，拒绝覆盖：%1"
                                              "（如确认替换，请使用强制模式）")
                                       .arg(target);
                return result;
            }
        }
        if (needWrite) {
            Pending item;
            item.source = source;
            item.target = target;
            item.sha256 = file.sha256;
            QString readError;
            if (!readFileBytes(source, &item.bytes, &readError)) {
                result.error = readError;
                return result;
            }
            pending.append(item);
            needMarkerWrite = true;
        }
    }
    if (pending.isEmpty() && !needMarkerWrite) {
        result.ok = true;
        result.skipped = true;
        return result;
    }

    FileTransaction tx(paths, QLatin1String(kTransactionLabel));
    QString txError;
    if (!tx.begin(&txError)) {
        result.error = QStringLiteral("无法开始运行库部署事务：%1").arg(txError);
        return result;
    }
    const auto fail = [&](const QString &message) {
        QString rollbackError;
        const bool rolledBack = tx.rollback(&rollbackError);
        result.ok = false;
        result.error = message;
        if (!rolledBack && !rollbackError.isEmpty()) {
            result.error += QStringLiteral("；回滚失败：%1").arg(rollbackError);
        }
        return result;
    };
    for (const Pending &item : pending) {
        QString writeError;
        if (!tx.writeFile(item.target, item.bytes, 0755, &writeError)) {
            return fail(QStringLiteral("写入 %1 失败：%2").arg(item.target, writeError));
        }
    }
    if (needMarkerWrite) {
        QString writeError;
        if (!tx.writeFile(result.markerPath, desiredMarker.toUtf8(), 0644, &writeError)) {
            return fail(QStringLiteral("写入运行库安装标记失败：%1").arg(writeError));
        }
    }
    if (!tx.commit(&txError)) {
        return fail(QStringLiteral("提交运行库部署事务失败：%1").arg(txError));
    }
    result.ok = true;
    result.changed = true;
    result.changedPaths = tx.changedPaths();
    Q_UNUSED(skipped);
    Q_UNUSED(markerDir);
    return result;
}

RimeRuntimeResult RimeRuntime::ensureInstalled(const XdgPaths &paths,
                                               FcitxFramework framework,
                                               const QString &appDir,
                                               const QString &overrideDirectory,
                                               bool force,
                                               const QString &systemRoot)
{
    RimeRuntimeResult result;
    if (!supportsFramework(framework)) {
        result.ok = true;
        result.skipped = true;
        if (framework == FcitxFramework::Fcitx5) {
            result.warnings << QStringLiteral("当前输入法框架为 fcitx5，随包 Rime Lua 运行库仅用于 fcitx4，已跳过");
        }
        return result;
    }
    const RimeRuntimeBundle bundle = resolveBundle(appDir, overrideDirectory, systemRoot);
    result.markerPath = markerPath(paths);
    if (!bundle.present) {
        result.ok = true;
        result.skipped = true;
        result.warnings << bundle.detail;
        return result;
    }
    if (!bundle.valid) {
        result.error = QStringLiteral("随包 Rime Lua 运行库校验失败：%1").arg(bundle.detail);
        return result;
    }
    return deployBundled(paths, bundle, force);
}

} // namespace t9
