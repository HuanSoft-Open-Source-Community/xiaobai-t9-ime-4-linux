// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/transaction.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <sys/stat.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace t9 {

namespace {

QString cleanAbsolutePath(const QString &raw, QString *error)
{
    if (raw.isEmpty() || !raw.startsWith(QLatin1Char('/'))) {
        if (error) {
            *error = QStringLiteral("路径必须为绝对路径：%1").arg(raw);
        }
        return QString();
    }
    QStringList parts = raw.split(QLatin1Char('/'));
    QStringList out;
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QLatin1String(".")) {
            continue;
        }
        if (part == QLatin1String("..")) {
            if (error) {
                *error = QStringLiteral("路径不能包含 ..：%1").arg(raw);
            }
            return QString();
        }
        out.append(part);
    }
    return QLatin1Char('/') + out.join(QLatin1Char('/'));
}

bool isUnderTree(const QString &path, const QString &tree)
{
    if (tree.isEmpty() || tree == QLatin1String("/")) {
        return false;
    }
    if (path == tree) {
        return true;
    }
    return path.startsWith(tree + QLatin1Char('/'));
}

QString sha256Hex(const QByteArray &content)
{
    return QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
}

QFileDevice::Permissions permissionsFromMode(int mode)
{
    // Qt5.11/Qt6 的 QFile::setPermissions/QSaveFile::setPermissions 将 0x7000
    // 映射到属主 chmod 位 0400/0200/0100，低 12 位 0x0777 直接落到组/其它位；
    // Owner 与 User 标志成对传入会污染组/其它位，因此属主只传 0x7000，
    // 组/其它按 POSIX 原值传入。
    QFileDevice::Permissions p;
    if (mode & 0400) p |= QFileDevice::ReadOwner;
    if (mode & 0200) p |= QFileDevice::WriteOwner;
    if (mode & 0100) p |= QFileDevice::ExeOwner;
    if (mode & 0040) p |= QFileDevice::ReadGroup;
    if (mode & 0020) p |= QFileDevice::WriteGroup;
    if (mode & 0010) p |= QFileDevice::ExeGroup;
    if (mode & 0004) p |= QFileDevice::ReadOther;
    if (mode & 0002) p |= QFileDevice::WriteOther;
    if (mode & 0001) p |= QFileDevice::ExeOther;
    return p;
}

int posixFileMode(const QString &path)
{
    struct stat st;
    if (::stat(qPrintable(path), &st) != 0) {
        return -1;
    }
    return st.st_mode & 0777;
}

bool writeAtomic(const QString &path, const QByteArray &content, int mode, QString *error,
                 bool keepTempPermissions = false)
{
    const QFileInfo info(path);
    const QString parentDir = info.absolutePath();
    if (!QDir().mkpath(parentDir)) {
        if (error) {
            *error = QStringLiteral("无法创建父目录：%1").arg(parentDir);
        }
        return false;
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("无法打开临时文件写入 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    if (file.write(content) != content.size()) {
        if (error) {
            *error = QStringLiteral("写入失败 %1：%2").arg(path, file.errorString());
        }
        file.cancelWriting();
        return false;
    }
    if (!keepTempPermissions) {
        // 必须在写入内容之后调用 setPermissions：Qt6 的 QSaveFile::setPermissions
        // 会先关闭未提交的临时文件，先调后写会导致写入被丢弃。
        if (!file.setPermissions(permissionsFromMode(mode & 0777))) {
            if (error) {
                *error = QStringLiteral("无法设置文件权限 %1：%2").arg(path, file.errorString());
            }
            file.cancelWriting();
            return false;
        }
    }
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("提交写入失败 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    // Qt6 下 QSaveFile::commit() 会用临时文件权限覆盖目标文件；
    // 提交后再按请求的 mode 校准一次，兼容 Qt5.11/Qt6 的 setPermissions 位映射差异。
    if (!keepTempPermissions) {
        const QFileDevice::Permissions perms = permissionsFromMode(mode & 0777);
        const int actualMode = posixFileMode(path);
        if (actualMode != (mode & 0777)) {
            if (!QFile::setPermissions(path, perms)) {
                if (error) {
                    *error = QStringLiteral("无法设置文件权限 %1：%2").arg(path, file.errorString());
                }
                return false;
            }
        }
    }
    if (keepTempPermissions) {
        // 调用方临时放开了只读目标写权限：QSaveFile::commit() 会把临时权限
        // 交给目标文件，这里用事务记录的原 mode 还原（如 0444），
        // 使正常提交与失败回滚都保持原权限不变。
        const QFileDevice::Permissions perms = permissionsFromMode(mode & 0777);
        const int actualMode = posixFileMode(path);
        if (actualMode != (mode & 0777) && !QFile::setPermissions(path, perms)) {
            if (error) {
                *error = QStringLiteral("无法恢复文件权限 %1：%2").arg(path, file.errorString());
            }
            return false;
        }
    }
    return true;
}

QJsonObject entryToJson(const QString &path,
                        bool existed,
                        const QString &backupRelPath,
                        int mode,
                        const QString &sha)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("path"), path);
    obj.insert(QStringLiteral("existed"), existed);
    obj.insert(QStringLiteral("backupRelPath"), backupRelPath);
    obj.insert(QStringLiteral("mode"), mode);
    obj.insert(QStringLiteral("sha256"), sha);
    return obj;
}

bool parseManifest(const QByteArray &json, QJsonObject *out, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = QStringLiteral("事务清单不是有效 JSON：%1").arg(parseError.errorString());
        }
        return false;
    }
    *out = document.object();
    return true;
}

QString manifestPath(const QString &dir)
{
    return dir + QStringLiteral("/manifest.json");
}

bool writeManifestFile(const QString &dir, const QJsonObject &object, QString *error)
{
    const QByteArray bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    return writeAtomic(manifestPath(dir), bytes, 0644, error);
}

bool readManifest(const QString &dir, QJsonObject *out, QString *error)
{
    QFile file(manifestPath(dir));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取事务清单：%1").arg(manifestPath(dir));
        }
        return false;
    }
    return parseManifest(file.readAll(), out, error);
}

bool restoreStateFromManifest(const QJsonObject &manifest,
                              const QString &dir,
                              QStringList *restoredPaths,
                              QString *error)
{
    const QJsonArray entries = manifest.value(QStringLiteral("entries")).toArray();
    // 倒序恢复。
    for (int i = entries.size() - 1; i >= 0; --i) {
        const QJsonObject entry = entries.at(i).toObject();
        const QString path = entry.value(QStringLiteral("path")).toString();
        if (path.isEmpty()) {
            if (error) {
                *error = QStringLiteral("事务清单条目缺少路径");
            }
            return false;
        }
        const bool existed = entry.value(QStringLiteral("existed")).toBool();
        if (existed) {
            const QString backupRel = entry.value(QStringLiteral("backupRelPath")).toString();
            if (backupRel.isEmpty() || backupRel.contains(QLatin1String(".."))
                || backupRel.startsWith(QLatin1Char('/'))) {
                if (error) {
                    *error = QStringLiteral("事务清单备份路径不合法：%1").arg(backupRel);
                }
                return false;
            }
            const QString backupPath = dir + QLatin1Char('/') + backupRel;
            QFile backup(backupPath);
            if (!backup.open(QIODevice::ReadOnly)) {
                if (error) {
                    *error = QStringLiteral("无法读取备份文件：%1").arg(backupPath);
                }
                return false;
            }
            const QByteArray content = backup.readAll();
            backup.close();
            const QString expectedHash = entry.value(QStringLiteral("sha256")).toString();
            if (!expectedHash.isEmpty() && sha256Hex(content) != expectedHash) {
                if (error) {
                    *error = QStringLiteral("备份文件校验失败：%1").arg(backupPath);
                }
                return false;
            }
            const int mode = entry.value(QStringLiteral("mode")).toInt(0644);
            // 恢复只读原文件（如 0444）时先临时放开写权限，否则 QSaveFile::open
            // 会拒绝写入；恢复完成 writeAtomic 会按原 mode 还原权限。
            struct stat targetStat;
            const bool needsTempWrite = (::stat(qPrintable(path), &targetStat) == 0)
                                        && !(targetStat.st_mode & 0200);
            const QFileDevice::Permissions tempFlags =
                    permissionsFromMode(targetStat.st_mode & 0777)
                    | QFileDevice::ReadOwner | QFileDevice::WriteOwner
                    | QFileDevice::ReadGroup | QFileDevice::WriteGroup
                    | QFileDevice::ReadOther | QFileDevice::WriteOther;
            if (needsTempWrite && !QFile::setPermissions(path, tempFlags)) {
                if (error) {
                    *error = QStringLiteral("无法临时恢复文件写权限：%1").arg(path);
                }
                return false;
            }
            if (!writeAtomic(path, content, mode, error)) {
                return false;
            }
            if (restoredPaths) {
                restoredPaths->append(path);
            }
        } else {
            const QFileInfo info(path);
            if (info.exists() || info.isSymLink()) {
                if (info.isDir() && !info.isSymLink()) {
                    if (error) {
                        *error = QStringLiteral("无法删除新建路径（目标已变为目录）：%1").arg(path);
                    }
                    return false;
                }
                if (!QFile::remove(path)) {
                    if (error) {
                        *error = QStringLiteral("无法删除安装时新建的文件：%1").arg(path);
                    }
                    return false;
                }
            }
            if (restoredPaths) {
                restoredPaths->append(path);
            }
        }
    }
    const QJsonArray createdDirs = manifest.value(QStringLiteral("createdDirs")).toArray();
    for (int i = createdDirs.size() - 1; i >= 0; --i) {
        const QString dirPath = createdDirs.at(i).toString();
        if (dirPath.isEmpty()) {
            continue;
        }
        QDir().rmdir(dirPath); // 仅当目录为空时成功，否则保留。
    }
    return true;
}

bool updateManifestStatus(const QString &dir,
                          const QString &newStatus,
                          QJsonObject *manifestOut,
                          QString *error)
{
    QJsonObject manifest;
    if (!readManifest(dir, &manifest, error)) {
        return false;
    }
    manifest.insert(QStringLiteral("status"), newStatus);
    manifest.insert(QStringLiteral("updatedAtMs"), QDateTime::currentMSecsSinceEpoch());
    if (!writeManifestFile(dir, manifest, error)) {
        return false;
    }
    if (manifestOut) {
        *manifestOut = manifest;
    }
    return true;
}

} // namespace

bool FileTransaction::isProtectedPath(const QString &path,
                                      const XdgPaths &paths,
                                      QString *reason)
{
    QString clean;
    QString cleanError;
    clean = cleanAbsolutePath(path, &cleanError);
    if (clean.isEmpty()) {
        // 相对路径或包含 .. 的路径一律视为受保护/非法。
        if (reason) {
            *reason = cleanError;
        }
        return true;
    }
    const QString systemRimeData = paths.resolveSystemPath(QStringLiteral("/usr/share/rime-data"));
    if (isUnderTree(clean, QStringLiteral("/usr/share/rime-data"))
        || isUnderTree(clean, systemRimeData)) {
        if (reason) {
            *reason = QStringLiteral("禁止修改系统 Rime 共享数据目录：%1").arg(clean);
        }
        return true;
    }
    const QString txRoot = paths.transactionsDir();
    if (!txRoot.isEmpty() && isUnderTree(clean, txRoot)) {
        if (reason) {
            *reason = QStringLiteral("事务目录不可作为写入目标：%1").arg(clean);
        }
        return true;
    }
    return false;
}

FileTransaction::FileTransaction(const XdgPaths &paths, const QString &label)
    : paths_(paths)
    , label_(label)
{
}

FileTransaction::~FileTransaction()
{
    if (active_ && begun_ && status_ == QLatin1String("pending")) {
        rollback(nullptr);
    }
}

QString FileTransaction::transactionsRoot(const XdgPaths &paths)
{
    return paths.transactionsDir();
}

QString FileTransaction::directory() const
{
    return dir_;
}

QStringList FileTransaction::changedPaths() const
{
    QStringList paths;
    for (const Entry &entry : entries_) {
        paths.append(entry.path);
    }
    return paths;
}

bool FileTransaction::begin(QString *error)
{
    if (begun_) {
        if (error) {
            *error = QStringLiteral("事务已开始：%1").arg(id_);
        }
        return false;
    }
    const QString root = transactionsRoot(paths_);
    if (root.isEmpty()) {
        if (error) {
            *error = QStringLiteral("无法确定事务目录（HOME 或 XDG_STATE_HOME 未设置）");
        }
        return false;
    }
    if (!QDir().mkpath(root)) {
        if (error) {
            *error = QStringLiteral("无法创建事务目录：%1").arg(root);
        }
        return false;
    }
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString candidate;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const QString suffix = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        candidate = stamp + QLatin1Char('-') + suffix;
        if (!QFileInfo::exists(root + QLatin1Char('/') + candidate)) {
            break;
        }
        candidate.clear();
    }
    if (candidate.isEmpty()) {
        if (error) {
            *error = QStringLiteral("无法生成唯一事务标识");
        }
        return false;
    }
    id_ = candidate;
    dir_ = root + QLatin1Char('/') + id_;
    if (!QDir().mkpath(dir_ + QStringLiteral("/backup"))) {
        if (error) {
            *error = QStringLiteral("无法创建事务子目录：%1").arg(dir_);
        }
        id_.clear();
        dir_.clear();
        return false;
    }
    status_ = QStringLiteral("pending");
    begun_ = true;
    active_ = true;
    createdAtMs_ = QDateTime::currentMSecsSinceEpoch();
    updatedAtMs_ = createdAtMs_;
    entries_.clear();
    createdDirs_.clear();
    if (!persist(error)) {
        // 清单写入失败则清理事务目录，保持未开始状态。
        QDir(dir_).removeRecursively();
        status_.clear();
        begun_ = false;
        active_ = false;
        id_.clear();
        dir_.clear();
        return false;
    }
    return true;
}

bool FileTransaction::persist(QString *error)
{
    QJsonArray entries;
    for (const Entry &entry : entries_) {
        entries.append(entryToJson(entry.path, entry.existed, entry.backupRelPath, entry.mode, entry.sha256));
    }
    QJsonArray dirs;
    for (const QString &dir : createdDirs_) {
        dirs.append(dir);
    }
    QJsonObject manifest;
    manifest.insert(QStringLiteral("version"), 1);
    manifest.insert(QStringLiteral("id"), id_);
    manifest.insert(QStringLiteral("label"), label_);
    manifest.insert(QStringLiteral("status"), status_);
    manifest.insert(QStringLiteral("createdAtMs"), createdAtMs_);
    manifest.insert(QStringLiteral("updatedAtMs"), updatedAtMs_);
    manifest.insert(QStringLiteral("createdDirs"), dirs);
    manifest.insert(QStringLiteral("entries"), entries);
    return writeManifestFile(dir_, manifest, error);
}

bool FileTransaction::ensureParentDirectories(const QString &path, QString *error)
{
    const QString parent = QFileInfo(path).absolutePath();
    if (parent.isEmpty() || QFileInfo(parent).isDir()) {
        return true;
    }
    QStringList missing;
    QString probe = parent;
    while (!probe.isEmpty() && !QFileInfo(probe).exists()) {
        missing.prepend(probe);
        const QString up = QFileInfo(probe).absolutePath();
        if (up == probe) {
            break;
        }
        probe = up;
    }
    if (QFileInfo(probe).exists() && !QFileInfo(probe).isDir()) {
        if (error) {
            *error = QStringLiteral("父路径不是目录：%1").arg(probe);
        }
        return false;
    }
    for (const QString &dir : missing) {
        if (!QDir().mkpath(dir)) {
            if (error) {
                *error = QStringLiteral("无法创建目录：%1").arg(dir);
            }
            return false;
        }
        if (!createdDirs_.contains(dir)) {
            createdDirs_.append(dir);
        }
    }
    return true;
}

bool FileTransaction::recordOriginal(const QString &path, QString *error)
{
    for (const Entry &entry : entries_) {
        if (entry.path == path) {
            return true;
        }
    }
    const QFileInfo info(path);
    if (info.isDir() && !info.isSymLink()) {
        if (error) {
            *error = QStringLiteral("目标是目录，拒绝写入：%1").arg(path);
        }
        return false;
    }
    if (info.isSymLink()) {
        if (error) {
            *error = QStringLiteral("目标是符号链接，拒绝写入：%1").arg(path);
        }
        return false;
    }
    Entry entry;
    entry.path = path;
    if (info.isFile()) {
        entry.existed = true;
        // 以 ::stat 读取调用方临时放开写权限前的真实 chmod 位；
        // QFileInfo::permissions() 在不同 Qt 版本会返回 st_mode & 07777
        // 或映射后的 QFileDevice 位，直接换算容易把 0444 记成 0766。
        struct stat originalStat;
        entry.mode = (::stat(qPrintable(path), &originalStat) == 0)
                     ? (originalStat.st_mode & 0777) : 0644;
        const int index = entries_.size();
        entry.backupRelPath = QStringLiteral("backup/%1-%2").arg(index).arg(info.fileName());
        QFile source(path);
        if (!source.open(QIODevice::ReadOnly)) {
            if (error) {
                *error = QStringLiteral("无法读取原文件用于备份：%1").arg(path);
            }
            return false;
        }
        const QByteArray original = source.readAll();
        source.close();
        const QString backupAbs = dir_ + QLatin1Char('/') + entry.backupRelPath;
        if (!writeAtomic(backupAbs, original, 0600, error)) {
            return false;
        }
        entry.sha256 = sha256Hex(original);
    } else {
        entry.existed = false;
        entry.backupRelPath = QString();
        entry.sha256 = QString();
        entry.mode = 0644;
    }
    entries_.append(entry);
    return true;
}

bool FileTransaction::writeFile(const QString &path, const QByteArray &content, int mode, QString *error,
                                AdjustPermissions adjustPermissions)
{
    if (!begun_) {
        if (!begin(error)) {
            return false;
        }
    }
    if (status_ != QLatin1String("pending")) {
        if (error) {
            *error = QStringLiteral("事务已结束（状态：%1），不能继续写入").arg(status_);
        }
        return false;
    }
    QString cleanReason;
    const QString clean = cleanAbsolutePath(path, &cleanReason);
    if (clean.isEmpty()) {
        if (error) {
            *error = cleanReason;
        }
        return false;
    }
    if (isProtectedPath(clean, paths_, &cleanReason)) {
        if (error) {
            *error = cleanReason;
        }
        return false;
    }
    const QFileInfo info(clean);
    if (info.isSymLink()) {
        if (error) {
            *error = QStringLiteral("目标是符号链接，拒绝写入：%1").arg(clean);
        }
        return false;
    }
    if (info.exists() && info.isDir()) {
        if (error) {
            *error = QStringLiteral("目标是目录，拒绝写入：%1").arg(clean);
        }
        return false;
    }
    if (!ensureParentDirectories(clean, error)) {
        return false;
    }
    const int beforeMode = info.isFile() ? posixFileMode(clean) : -1;
    const auto restoreAdjustedPermissions = [&]() {
        if (adjustPermissions != AdjustPermissions::OnWriteFailure || beforeMode < 0) {
            return;
        }
        QFile::setPermissions(clean, permissionsFromMode(beforeMode));
    };
    // 必须在调用方临时放开只读目标写权限之前读取并备份原 mode；
    // 否则 recordOriginal() 会把临时权限（如 0666）记成原 mode，导致
    // 提交或回滚后无法恢复 0444。
    const int originalMode = beforeMode;
    if (!recordOriginal(clean, error)) {
        restoreAdjustedPermissions();
        return false;
    }
    int effectiveMode = mode;
    if (effectiveMode < 0) {
        for (const Entry &entry : entries_) {
            if (entry.path == clean) {
                effectiveMode = entry.existed ? originalMode : 0644;
                break;
            }
        }
        if (effectiveMode < 0) {
            effectiveMode = 0644;
        }
    }
    // 调用方请求覆盖只读目标时，必须在 recordOriginal 之后临时放开写权限：
    // 这样事务清单记录的仍是原始 mode（如 0444），成功提交后由 writeAtomic
    // 按该 mode 还原，失败时由 restoreAdjustedPermissions 还原。
    bool keepTempPermissions = false;
    if (adjustPermissions == AdjustPermissions::OnWriteFailure && beforeMode >= 0
        && !(beforeMode & 0200)) {
        const QFileDevice::Permissions tempFlags =
                permissionsFromMode(beforeMode)
                | QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ReadGroup | QFileDevice::WriteGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther;
        if (!QFile::setPermissions(clean, tempFlags)) {
            if (error) {
                *error = QStringLiteral("无法临时恢复文件写权限 %1").arg(clean);
            }
            return false;
        }
        const int tempActual = posixFileMode(clean);
        if (!(tempActual & 0200) || !(tempActual & 0400) || !(tempActual & 0040)
            || !(tempActual & 0004)) {
            if (error) {
                *error = QStringLiteral("临时恢复文件写权限失败（实际权限 %1）：%2")
                                 .arg(QString::number(tempActual, 8), clean);
            }
            restoreAdjustedPermissions();
            return false;
        }
        keepTempPermissions = true;
    }
    if (!writeAtomic(clean, content, effectiveMode, error, keepTempPermissions)) {
        restoreAdjustedPermissions();
        return false;
    }
    updatedAtMs_ = QDateTime::currentMSecsSinceEpoch();
    if (!persist(error)) {
        restoreAdjustedPermissions();
        return false;
    }
    return true;
}

bool FileTransaction::copyFile(const QString &sourcePath, const QString &targetPath, QString *error)
{
    QFile source(sourcePath);
    if (!source.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取源文件：%1").arg(sourcePath);
        }
        return false;
    }
    const QByteArray content = source.readAll();
    const QFileInfo sourceInfo(sourcePath);
    const int mode = sourceInfo.isFile() ? posixFileMode(sourcePath) : 0644;
    return writeFile(targetPath, content, mode, error);
}

bool FileTransaction::removeFile(const QString &path, QString *error)
{
    if (!begun_) {
        if (!begin(error)) {
            return false;
        }
    }
    if (status_ != QLatin1String("pending")) {
        if (error) {
            *error = QStringLiteral("事务已结束（状态：%1），不能继续操作").arg(status_);
        }
        return false;
    }
    QString cleanReason;
    const QString clean = cleanAbsolutePath(path, &cleanReason);
    if (clean.isEmpty()) {
        if (error) {
            *error = cleanReason;
        }
        return false;
    }
    if (isProtectedPath(clean, paths_, &cleanReason)) {
        if (error) {
            *error = cleanReason;
        }
        return false;
    }
    const QFileInfo info(clean);
    if (!info.exists() && !info.isSymLink()) {
        return true;
    }
    if (info.isDir() || info.isSymLink()) {
        if (error) {
            *error = QStringLiteral("拒绝删除目录或符号链接：%1").arg(clean);
        }
        return false;
    }
    if (!recordOriginal(clean, error)) {
        return false;
    }
    if (!QFile::remove(clean)) {
        if (error) {
            *error = QStringLiteral("无法删除文件：%1").arg(clean);
        }
        return false;
    }
    updatedAtMs_ = QDateTime::currentMSecsSinceEpoch();
    return persist(error);
}

bool FileTransaction::applyEntries(bool restoreMode, QString *error)
{
    Q_UNUSED(restoreMode);
    const auto ensureWritable = [](const QString &path, QString *err) -> bool {
        struct stat st;
        if (::stat(qPrintable(path), &st) != 0 || (st.st_mode & 0200)) {
            return true;
        }
        const QFileDevice::Permissions tempFlags =
                permissionsFromMode(st.st_mode & 0777)
                | QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ReadGroup | QFileDevice::WriteGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther;
        if (!QFile::setPermissions(path, tempFlags)) {
            if (err) {
                *err = QStringLiteral("无法临时恢复文件写权限：%1").arg(path);
            }
            return false;
        }
        return true;
    };
    for (int i = entries_.size() - 1; i >= 0; --i) {
        const Entry &entry = entries_.at(i);
        if (entry.existed) {
            const QString backupPath = dir_ + QLatin1Char('/') + entry.backupRelPath;
            QFile backup(backupPath);
            if (!backup.open(QIODevice::ReadOnly)) {
                if (error) {
                    *error = QStringLiteral("无法读取备份文件：%1").arg(backupPath);
                }
                return false;
            }
            const QByteArray content = backup.readAll();
            backup.close();
            if (!entry.sha256.isEmpty() && sha256Hex(content) != entry.sha256) {
                if (error) {
                    *error = QStringLiteral("备份文件校验失败：%1").arg(backupPath);
                }
                return false;
            }
            // 目标可能已是只读（如 0444），临时放开写权限后由 writeAtomic 按原 mode 还原。
            if (!ensureWritable(entry.path, error)) {
                return false;
            }
            if (!writeAtomic(entry.path, content, entry.mode, error)) {
                return false;
            }
        } else {
            const QFileInfo info(entry.path);
            if (info.isDir() && !info.isSymLink()) {
                if (error) {
                    *error = QStringLiteral("无法移除新建目录：%1").arg(entry.path);
                }
                return false;
            }
            if ((info.exists() || info.isSymLink()) && !ensureWritable(entry.path, error)) {
                return false;
            }
            if ((info.exists() || info.isSymLink()) && !QFile::remove(entry.path)) {
                if (error) {
                    *error = QStringLiteral("无法移除新建文件：%1").arg(entry.path);
                }
                return false;
            }
        }
    }
    for (int i = createdDirs_.size() - 1; i >= 0; --i) {
        QDir().rmdir(createdDirs_.at(i));
    }
    return true;
}

bool FileTransaction::commit(QString *error)
{
    if (!begun_) {
        if (error) {
            *error = QStringLiteral("事务尚未开始");
        }
        return false;
    }
    if (status_ != QLatin1String("pending")) {
        if (error) {
            *error = QStringLiteral("事务不处于活动状态（状态：%1）").arg(status_);
        }
        return false;
    }
    const QString previousStatus = status_;
    const qint64 previousUpdated = updatedAtMs_;
    status_ = QStringLiteral("committed");
    updatedAtMs_ = QDateTime::currentMSecsSinceEpoch();
    if (!persist(error)) {
        // 清单落盘失败时保持活动事务状态，调用方仍可回滚。
        status_ = previousStatus;
        updatedAtMs_ = previousUpdated;
        return false;
    }
    active_ = false;
    return true;
}

bool FileTransaction::rollback(QString *error)
{
    if (!begun_) {
        if (error) {
            *error = QStringLiteral("事务尚未开始");
        }
        return false;
    }
    if (status_ != QLatin1String("pending")) {
        if (error) {
            *error = QStringLiteral("只能回滚尚未提交的事务（状态：%1）").arg(status_);
        }
        return false;
    }
    QString rollbackError;
    const bool ok = applyEntries(false, &rollbackError);
    status_ = ok ? QStringLiteral("rolled_back") : QStringLiteral("rollback_failed");
    updatedAtMs_ = QDateTime::currentMSecsSinceEpoch();
    QString persistError;
    persist(&persistError);
    active_ = false;
    if (!ok) {
        if (error) {
            *error = rollbackError;
        }
        return false;
    }
    return true;
}

QList<TransactionRecord> FileTransaction::list(const XdgPaths &paths)
{
    QList<TransactionRecord> records;
    const QString root = transactionsRoot(paths);
    if (root.isEmpty()) {
        return records;
    }
    QDir rootDir(root);
    if (!rootDir.exists()) {
        return records;
    }
    const QStringList entries = rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : entries) {
        const QString dir = root + QLatin1Char('/') + name;
        QJsonObject manifest;
        if (!readManifest(dir, &manifest, nullptr)) {
            continue;
        }
        TransactionRecord record;
        record.id = manifest.value(QStringLiteral("id")).toString(name);
        record.label = manifest.value(QStringLiteral("label")).toString();
        record.status = manifest.value(QStringLiteral("status")).toString();
        record.createdAtMs = static_cast<qint64>(manifest.value(QStringLiteral("createdAtMs")).toDouble());
        record.updatedAtMs = static_cast<qint64>(manifest.value(QStringLiteral("updatedAtMs")).toDouble());
        const QJsonArray entryArray = manifest.value(QStringLiteral("entries")).toArray();
        record.entryCount = entryArray.size();
        for (const QJsonValue &value : entryArray) {
            record.paths.append(value.toObject().value(QStringLiteral("path")).toString());
        }
        records.append(record);
    }
    std::sort(records.begin(), records.end(), [](const TransactionRecord &a, const TransactionRecord &b) {
        if (a.createdAtMs != b.createdAtMs) {
            return a.createdAtMs > b.createdAtMs;
        }
        return a.id > b.id;
    });
    return records;
}

RestoreResult FileTransaction::restore(const QString &transactionId, const XdgPaths &paths)
{
    RestoreResult result;
    const QString root = transactionsRoot(paths);
    if (root.isEmpty()) {
        result.error = QStringLiteral("无法确定事务目录（HOME 或 XDG_STATE_HOME 未设置）");
        return result;
    }
    if (transactionId.isEmpty() || transactionId.contains(QLatin1Char('/'))
        || transactionId == QLatin1String(".") || transactionId == QLatin1String("..")) {
        result.error = QStringLiteral("事务标识不合法：%1").arg(transactionId);
        return result;
    }
    const QString dir = root + QLatin1Char('/') + transactionId;
    QJsonObject manifest;
    if (!readManifest(dir, &manifest, &result.error)) {
        return result;
    }
    const QString status = manifest.value(QStringLiteral("status")).toString();
    if (status != QLatin1String("committed")) {
        result.error = QStringLiteral("事务 %1 状态为 %2，仅支持恢复已提交事务").arg(transactionId, status);
        return result;
    }
    QJsonObject updated;
    // 先恢复文件，成功后再标记状态。
    QStringList restoredPaths;
    if (!updateManifestStatus(dir, QStringLiteral("restoring"), &updated, &result.error)) {
        return result;
    }
    if (!restoreStateFromManifest(manifest, dir, &restoredPaths, &result.error)) {
        // 标记失败状态，保留可诊断信息。
        QString ignored;
        updateManifestStatus(dir, QStringLiteral("restore_failed"), nullptr, &ignored);
        result.error = QStringLiteral("恢复事务 %1 失败（可能已部分恢复）：%2").arg(transactionId, result.error);
        return result;
    }
    // 恢复的文件可能带有原只读权限（如 0444），后续再次恢复/重写前需要可写；
    // 这里提前恢复写权限，同时保持其它权限位不变。
    for (const QString &path : restoredPaths) {
        struct stat st;
        if (::stat(qPrintable(path), &st) != 0 || (st.st_mode & 0200)) {
            continue;
        }
        const QFileDevice::Permissions tempFlags =
                permissionsFromMode(st.st_mode & 0777)
                | QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ReadGroup | QFileDevice::WriteGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther;
        QFile::setPermissions(path, tempFlags);
    }
    if (!updateManifestStatus(dir, QStringLiteral("restored"), nullptr, &result.error)) {
        return result;
    }
    result.ok = true;
    result.transactionsRestored = 1;
    result.restoredPaths = restoredPaths;
    result.transactionIds.append(transactionId);
    return result;
}

RestoreResult FileTransaction::restoreLatest(const XdgPaths &paths, const QString &labelFilter)
{
    RestoreResult result;
    const QList<TransactionRecord> records = list(paths);
    for (const TransactionRecord &record : records) {
        if (!record.isCommitted()) {
            continue;
        }
        if (!labelFilter.isEmpty() && record.label != labelFilter) {
            continue;
        }
        return restore(record.id, paths);
    }
    result.ok = true;
    return result;
}

RestoreResult FileTransaction::restoreAll(const XdgPaths &paths, const QString &labelFilter)
{
    RestoreResult aggregate;
    if (transactionsRoot(paths).isEmpty()) {
        aggregate.ok = false;
        aggregate.error = QStringLiteral("无法确定事务目录（缺少 HOME、XDG_STATE_HOME）");
        return aggregate;
    }
    aggregate.ok = true;
    const QList<TransactionRecord> records = list(paths);
    QList<TransactionRecord> ordered;
    for (const TransactionRecord &record : records) {
        if (record.isCommitted() && (labelFilter.isEmpty() || record.label == labelFilter)) {
            ordered.append(record);
        }
    }
    for (const TransactionRecord &record : ordered) {
        const RestoreResult one = restore(record.id, paths);
        if (!one.ok) {
            aggregate.ok = false;
            aggregate.error = one.error;
            return aggregate;
        }
        aggregate.transactionsRestored += one.transactionsRestored;
        aggregate.restoredPaths.append(one.restoredPaths);
        aggregate.transactionIds.append(one.transactionIds);
    }
    return aggregate;
}

} // namespace t9
