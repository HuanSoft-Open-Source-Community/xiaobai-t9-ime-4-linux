// SPDX-License-Identifier: GPL-3.0-or-later
// 事务式文件修改：备份、原子写入、失败回滚、提交与卸载恢复。
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include "t9linux/xdg_paths.h"

namespace t9 {

struct TransactionRecord {
    QString id;
    QString label;
    QString status; // pending / committed / rolled_back / restored / restore_failed
    qint64 createdAtMs = 0;
    qint64 updatedAtMs = 0;
    int entryCount = 0;
    QStringList paths;

    bool isCommitted() const { return status == QStringLiteral("committed"); }
};

struct RestoreResult {
    bool ok = false;
    QString error;
    int transactionsRestored = 0;
    QStringList restoredPaths;
    QStringList warnings;
    QStringList transactionIds;
};

/// 单个事务：所有写入先备份原文件，再通过同目录临时文件 + fsync + rename 原子替换。
/// 事务目录位于 $XDG_STATE_HOME/t9linux/transactions/<id>/，含 manifest.json 与 backup/。
/// 失败时可 rollback() 恢复原状；commit() 后备份保留，供卸载时 restore()/restoreAll() 恢复。
class FileTransaction {
public:
    /// 在调用 writeFile 前为不可写既有目标临时恢复写权限时的处理方式：
    /// None 表示未改权限；OnWriteFailure 表示提交后按事务记录的原 mode 还原权限，
    /// 且 writeFile 失败时把目标恢复为调用前权限。
    enum class AdjustPermissions {
        None,
        OnWriteFailure
    };

    explicit FileTransaction(const XdgPaths &paths = XdgPaths(), const QString &label = QString());
    ~FileTransaction();

    FileTransaction(const FileTransaction &) = delete;
    FileTransaction &operator=(const FileTransaction &) = delete;

    /// 创建事务目录与 pending 清单。若已开始则返回错误。
    bool begin(QString *error = nullptr);

    /// 写入（新建或覆盖）目标文件。首次触碰某路径时自动备份原状态；
    /// 目标若为符号链接或目录则拒绝。mode 为 -1 时：保留已存在文件权限，新文件 0644。
    /// 若事务尚未 begin 会自动 begin。父目录不存在时逐级创建并记入清单，回滚时清理。
    bool writeFile(const QString &path, const QByteArray &content, int mode = -1, QString *error = nullptr,
                   AdjustPermissions adjustPermissions = AdjustPermissions::None);

    /// 将 sourcePath 的内容复制到 targetPath（记录在事务中）。
    bool copyFile(const QString &sourcePath, const QString &targetPath, QString *error = nullptr);

    /// 删除文件（原文件先备份）；不存在时视为成功且不记录。
    bool removeFile(const QString &path, QString *error = nullptr);

    /// 提交事务：把清单状态置为 committed。提交后仍可通过静态 restore 恢复。
    bool commit(QString *error = nullptr);

    /// 回滚尚未提交的事务：恢复所有备份并删除新建文件/空目录，状态置为 rolled_back。
    bool rollback(QString *error = nullptr);

    QString id() const { return id_; }
    QString directory() const;
    QString status() const { return status_; }
    bool isActive() const { return active_; }
    QStringList changedPaths() const;

    static QString transactionsRoot(const XdgPaths &paths = XdgPaths());
    static QList<TransactionRecord> list(const XdgPaths &paths = XdgPaths());

    /// 恢复指定已提交事务到其开始前状态（用于卸载/撤销）。
    static RestoreResult restore(const QString &transactionId, const XdgPaths &paths = XdgPaths());

    /// 恢复最新一个匹配 labelFilter 的已提交事务；没有可恢复事务时 ok=true 且 transactionsRestored=0。
    static RestoreResult restoreLatest(const XdgPaths &paths = XdgPaths(),
                                       const QString &labelFilter = QString());

    /// 按从新到旧的顺序恢复所有匹配 labelFilter 的已提交事务；失败即停止并返回错误。
    static RestoreResult restoreAll(const XdgPaths &paths = XdgPaths(),
                                    const QString &labelFilter = QString());

    /// 判断路径是否属于禁止事务写入的系统只读区域（/usr/share/rime-data 及其 sysroot 映射）。
    static bool isProtectedPath(const QString &path,
                                const XdgPaths &paths = XdgPaths(),
                                QString *reason = nullptr);

private:
    struct Entry {
        QString path;
        bool existed = false;
        QString backupRelPath;
        int mode = 0644;
        QString sha256;
    };
    struct Impl;

    bool persist(QString *error);
    bool ensureParentDirectories(const QString &path, QString *error);
    bool recordOriginal(const QString &path, QString *error);
    bool applyEntries(bool restoreMode, QString *error);

    XdgPaths paths_;
    QString label_;
    QString id_;
    QString dir_;
    QString status_;
    bool active_ = false;
    bool begun_ = false;
    qint64 createdAtMs_ = 0;
    qint64 updatedAtMs_ = 0;
    QList<Entry> entries_;
    QStringList createdDirs_;
};

} // namespace t9
