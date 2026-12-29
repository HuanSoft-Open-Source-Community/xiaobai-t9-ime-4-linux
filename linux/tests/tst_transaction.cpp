// SPDX-License-Identifier: GPL-3.0-or-later
// FileTransaction 单元测试：备份、原子写入、回滚、提交、恢复与受保护路径。
#include "test_support.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#include "t9linux/transaction.h"

using namespace t9;
using namespace t9test;

namespace {

bool hasMode(const QString &path, QFileDevice::Permissions expected)
{
    // Qt6 在 Unix 上会同时返回 ReadUser/WriteUser 等平台别名位，这里按角色位屏蔽后比较。
    const QFileDevice::Permissions mask =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
        | QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
        | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    return (QFile::permissions(path) & mask) == expected;
}

} // namespace

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("tst_transaction"));
    const QProcessEnvironment env = baseEnv(root);
    const XdgPaths paths(env);
    const QString txRoot = FileTransaction::transactionsRoot(paths);

    // ---------- 写入新文件、提交、恢复 ----------
    {
        const QString target = root + "/home/.local/share/fcitx5/rime/default.custom.yaml";
        const QString payload = "patch:\n  menu/page_size: 9\n";
        QString error;
        FileTransaction txn(paths, QStringLiteral("install-test"));
        T9_CHECK(ctx, txn.begin(&error));
        T9_CHECK_EQ(ctx, txn.status(), QStringLiteral("pending"));
        T9_CHECK(ctx, txn.isActive());
        T9_CHECK(ctx, txn.writeFile(target, payload.toUtf8(), 0644, &error));
        T9_CHECK_EQ(ctx, readFile(target), payload.toUtf8());
        T9_CHECK_EQ(ctx, txn.changedPaths().size(), 1);
        T9_CHECK(ctx, hasMode(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                 | QFileDevice::ReadGroup | QFileDevice::ReadOther));
        T9_CHECK(ctx, txn.directory().startsWith(txRoot + QLatin1Char('/')));
        T9_CHECK(ctx, QFileInfo::exists(txn.directory() + "/manifest.json"));
        T9_CHECK(ctx, txn.commit(&error));
        T9_CHECK_EQ(ctx, txn.status(), QStringLiteral("committed"));
        T9_CHECK(ctx, !txn.isActive());

        error.clear();
        T9_CHECK(ctx, !txn.writeFile(target, "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("事务已结束"));
        error.clear();
        T9_CHECK(ctx, !txn.commit(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("事务不处于活动状态"));
        error.clear();
        T9_CHECK(ctx, !txn.rollback(&error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("只能回滚尚未提交的事务"));

        const QList<TransactionRecord> records = FileTransaction::list(paths);
        T9_CHECK_EQ(ctx, records.size(), 1);
        T9_CHECK_EQ(ctx, records.first().id, txn.id());
        T9_CHECK_EQ(ctx, records.first().status, QStringLiteral("committed"));
        T9_CHECK_EQ(ctx, records.first().label, QStringLiteral("install-test"));
        T9_CHECK_EQ(ctx, records.first().entryCount, 1);
        T9_CHECK_EQ(ctx, records.first().paths.size(), 1);
        T9_CHECK_EQ(ctx, records.first().paths.first(), target);

        const RestoreResult restore = FileTransaction::restore(txn.id(), paths);
        T9_CHECK(ctx, restore.ok);
        T9_CHECK_EQ(ctx, restore.error, QString());
        T9_CHECK_EQ(ctx, restore.transactionsRestored, 1);
        T9_CHECK_EQ(ctx, restore.restoredPaths.join(QLatin1Char(',')), target);
        T9_CHECK(ctx, !QFileInfo::exists(target));
        // 新建的空父目录应被清理。
        T9_CHECK(ctx, !QDir(root + "/home/.local/share/fcitx5/rime").exists());

        const QList<TransactionRecord> after = FileTransaction::list(paths);
        T9_CHECK_EQ(ctx, after.first().status, QStringLiteral("restored"));

        const RestoreResult again = FileTransaction::restore(txn.id(), paths);
        T9_CHECK(ctx, !again.ok);
        T9_CHECK_CONTAINS(ctx, again.error, QStringLiteral("仅支持恢复已提交事务"));
    }

    // ---------- 覆盖已有文件：保留权限，回滚恢复原内容与权限 ----------
    {
        const QString target = root + "/work/existing.conf";
        T9_CHECK(ctx, writeFile(target, "original\n"));
        QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ReadGroup);
        const QFileDevice::Permissions originalPerm = QFile::permissions(target);

        QString error;
        FileTransaction txn(paths, QStringLiteral("overwrite"));
        T9_CHECK(ctx, txn.writeFile(target, "new-content\n", -1, &error));
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("new-content\n"));
        T9_CHECK_EQ(ctx, QFile::permissions(target), originalPerm);
        T9_CHECK(ctx, txn.begin(&error) == false);
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("事务已开始"));

        T9_CHECK(ctx, txn.rollback(&error));
        T9_CHECK_EQ(ctx, txn.status(), QStringLiteral("rolled_back"));
        T9_CHECK(ctx, !txn.isActive());
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("original\n"));
        T9_CHECK_EQ(ctx, QFile::permissions(target), originalPerm);

        error.clear();
        T9_CHECK(ctx, !txn.writeFile(target, "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("事务已结束"));

        T9_CHECK(ctx, writeFile(target, "v1\n"));
        FileTransaction t2(paths, QStringLiteral("overwrite-2"));
        T9_CHECK(ctx, t2.writeFile(target, "v2\n"));
        T9_CHECK(ctx, t2.commit(&error));
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("v2\n"));
        const RestoreResult rr = FileTransaction::restore(t2.id(), paths);
        T9_CHECK(ctx, rr.ok);
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("v1\n"));
    }

    // ---------- 同一路径多次写入：首次触碰才备份 ----------
    {
        const QString target = root + "/work/multi.txt";
        T9_CHECK(ctx, writeFile(target, "zero\n"));
        QString error;
        FileTransaction txn(paths, QStringLiteral("multi"));
        T9_CHECK(ctx, txn.begin(&error));
        T9_CHECK(ctx, txn.writeFile(target, "one\n", -1, &error));
        T9_CHECK(ctx, txn.writeFile(target, "two\n", -1, &error));
        T9_CHECK_EQ(ctx, txn.changedPaths().size(), 1);
        T9_CHECK(ctx, txn.commit(&error));
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("two\n"));
        T9_CHECK(ctx, FileTransaction::restore(txn.id(), paths).ok);
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("zero\n"));
    }

    // ---------- 析构自动回滚未提交事务 ----------
    {
        const QString target = root + "/work/auto.txt";
        T9_CHECK(ctx, writeFile(target, "before\n"));
        QString txid;
        {
            FileTransaction txn(paths, QStringLiteral("auto"));
            T9_CHECK(ctx, txn.begin());
            txid = txn.id();
            T9_CHECK(ctx, txn.writeFile(target, "after\n"));
            T9_CHECK_EQ(ctx, readFile(target), QByteArray("after\n"));
        }
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("before\n"));
        const RestoreResult rr = FileTransaction::restore(txid, paths);
        T9_CHECK(ctx, !rr.ok);
    }

    // ---------- 删除文件与恢复 ----------
    {
        const QString target = root + "/work/delete.txt";
        T9_CHECK(ctx, writeFile(target, "to-delete\n"));
        QString error;
        FileTransaction txn(paths, QStringLiteral("delete"));
        T9_CHECK(ctx, txn.begin(&error));
        T9_CHECK(ctx, txn.removeFile(target, &error));
        T9_CHECK(ctx, !QFileInfo::exists(target));
        T9_CHECK(ctx, txn.rollback(&error));
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("to-delete\n"));

        FileTransaction txn2(paths, QStringLiteral("delete-2"));
        T9_CHECK(ctx, txn2.begin(&error));
        T9_CHECK(ctx, txn2.removeFile(target, &error));
        T9_CHECK(ctx, txn2.removeFile(target, &error));
        T9_CHECK(ctx, txn2.commit(&error));
        T9_CHECK(ctx, !QFileInfo::exists(target));
        T9_CHECK(ctx, FileTransaction::restore(txn2.id(), paths).ok);
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("to-delete\n"));

        FileTransaction txn3(paths, QStringLiteral("delete-missing"));
        T9_CHECK(ctx, txn3.begin(&error));
        T9_CHECK(ctx, txn3.removeFile(root + "/work/not-there.txt", &error));
        T9_CHECK_EQ(ctx, txn3.changedPaths().size(), 0);
    }

    // ---------- 复制文件源缺失 ----------
    {
        const QString source = root + "/work/source.bin";
        T9_CHECK(ctx, writeFile(source, QByteArray("abc\x00def", 7)));
        QFile::setPermissions(source, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ReadGroup);
        const QString dest = root + "/work/copy/copied.bin";
        QString error;
        FileTransaction txn(paths, QStringLiteral("copy"));
        T9_CHECK(ctx, txn.begin(&error));
        T9_CHECK(ctx, txn.copyFile(source, dest, &error));
        T9_CHECK_EQ(ctx, readFile(dest), QByteArray("abc\x00def", 7));
        T9_CHECK_EQ(ctx, QFile::permissions(dest), QFile::permissions(source));
        T9_CHECK(ctx, txn.commit(&error));

        FileTransaction txn2(paths, QStringLiteral("copy-missing"));
        T9_CHECK(ctx, txn2.writeFile(root + "/work/other.txt", "x", 0644, &error));
        error.clear();
        T9_CHECK(ctx, !txn2.copyFile(root + "/work/no-such-source", root + "/work/nope.txt", &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法读取源文件"));
    }

    // ---------- 拒绝目录/符号链接/相对路径与受保护路径 ----------
    {
        const QString dirTarget = root + "/work/adir";
        T9_CHECK(ctx, QDir().mkpath(dirTarget));
        QString error;
        FileTransaction txn(paths, QStringLiteral("reject"));
        T9_CHECK(ctx, txn.begin(&error));
        T9_CHECK(ctx, !txn.writeFile(dirTarget, "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("目录"));

        const QString realFile = root + "/work/real.txt";
        T9_CHECK(ctx, writeFile(realFile, "real\n"));
        const QString link = root + "/work/link.txt";
        T9_CHECK(ctx, QFile::link(realFile, link));
        error.clear();
        T9_CHECK(ctx, !txn.writeFile(link, "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("符号链接"));
        error.clear();
        T9_CHECK(ctx, !txn.removeFile(link, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("符号链接"));
        T9_CHECK(ctx, txn.rollback(&error));
        T9_CHECK_EQ(ctx, readFile(realFile), QByteArray("real\n"));

        FileTransaction rel(paths, QStringLiteral("rel"));
        T9_CHECK(ctx, rel.begin(&error));
        error.clear();
        T9_CHECK(ctx, !rel.writeFile(QStringLiteral("relative/path.txt"), "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("绝对路径"));
        error.clear();
        T9_CHECK(ctx, !rel.writeFile(root + "/work/../work/rel.txt", "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral(".."));
        rel.rollback(&error);

        QString reason;
        T9_CHECK(ctx, FileTransaction::isProtectedPath(QStringLiteral("/usr/share/rime-data/default.yaml"),
                                                       paths, &reason));
        T9_CHECK_CONTAINS(ctx, reason, QStringLiteral("禁止修改系统 Rime 共享数据目录"));
        T9_CHECK(ctx, FileTransaction::isProtectedPath(txRoot + "/x/y", paths, &reason));
        T9_CHECK_CONTAINS(ctx, reason, QStringLiteral("事务目录"));
        T9_CHECK(ctx, !FileTransaction::isProtectedPath(root + "/work/user.yaml", paths, &reason));

        FileTransaction prot(paths, QStringLiteral("protected"));
        T9_CHECK(ctx, prot.begin(&error));
        error.clear();
        T9_CHECK(ctx, !prot.writeFile(QStringLiteral("/usr/share/rime-data/default.yaml"),
                                      "patch: {}\n", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("禁止修改系统 Rime 共享数据目录"));
        prot.rollback(&error);

        // T9_SYSROOT 映射后的系统目录同样受保护。
        QProcessEnvironment sysEnv = env;
        sysEnv.insert(QStringLiteral("T9_SYSROOT"), root + "/sysroot");
        const XdgPaths sysPaths(sysEnv);
        const QString mapped = sysPaths.resolveSystemPath(QStringLiteral("/usr/share/rime-data/default.yaml"));
        T9_CHECK_EQ(ctx, mapped, root + "/sysroot/usr/share/rime-data/default.yaml");
        T9_CHECK(ctx, FileTransaction::isProtectedPath(mapped, sysPaths, &reason));
        FileTransaction prot2(sysPaths, QStringLiteral("protected-sysroot"));
        T9_CHECK(ctx, prot2.begin(&error));
        error.clear();
        T9_CHECK(ctx, !prot2.writeFile(mapped, "x", 0644, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("禁止修改系统 Rime 共享数据目录"));
        prot2.rollback(&error);
    }

    // ---------- restoreLatest 过滤与无事务情况 ----------
    {
        QThread::msleep(5);
        const QString f1 = root + "/work/latest-a.txt";
        const QString f2 = root + "/work/latest-b.txt";
        FileTransaction a(paths, QStringLiteral("label-a"));
        T9_CHECK(ctx, a.begin());
        T9_CHECK(ctx, a.writeFile(f1, "A\n"));
        T9_CHECK(ctx, a.commit());

        QThread::msleep(5);
        FileTransaction b(paths, QStringLiteral("label-b"));
        T9_CHECK(ctx, b.begin());
        T9_CHECK(ctx, b.writeFile(f2, "B\n"));
        T9_CHECK(ctx, b.commit());

        RestoreResult ra = FileTransaction::restoreLatest(paths, QStringLiteral("label-a"));
        T9_CHECK(ctx, ra.ok);
        T9_CHECK_EQ(ctx, ra.transactionsRestored, 1);
        T9_CHECK_EQ(ctx, ra.transactionIds.join(QLatin1Char(',')), a.id());
        T9_CHECK(ctx, !QFileInfo::exists(f1));
        T9_CHECK(ctx, QFileInfo::exists(f2));

        RestoreResult rb = FileTransaction::restoreLatest(paths, QStringLiteral("label-b"));
        T9_CHECK(ctx, rb.ok);
        T9_CHECK_EQ(ctx, rb.transactionsRestored, 1);
        T9_CHECK(ctx, !QFileInfo::exists(f2));

        RestoreResult none = FileTransaction::restoreLatest(paths, QStringLiteral("label-a"));
        T9_CHECK(ctx, none.ok);
        T9_CHECK_EQ(ctx, none.transactionsRestored, 0);
    }

    // ---------- restoreAll 按从新到旧恢复 ----------
    {
        QThread::msleep(5);
        const QString target = root + "/work/chain.txt";
        T9_CHECK(ctx, writeFile(target, "base\n"));
        FileTransaction first(paths, QStringLiteral("chain"));
        T9_CHECK(ctx, first.begin());
        T9_CHECK(ctx, first.writeFile(target, "stage1\n"));
        T9_CHECK(ctx, first.commit());
        QThread::msleep(5);
        FileTransaction second(paths, QStringLiteral("chain"));
        T9_CHECK(ctx, second.begin());
        T9_CHECK(ctx, second.writeFile(target, "stage2\n"));
        T9_CHECK(ctx, second.commit());
        QThread::msleep(5);
        FileTransaction other(paths, QStringLiteral("other-chain"));
        T9_CHECK(ctx, other.begin());
        const QString otherFile = root + "/work/chain-other.txt";
        T9_CHECK(ctx, other.writeFile(otherFile, "other\n"));
        T9_CHECK(ctx, other.commit());

        const RestoreResult all = FileTransaction::restoreAll(paths, QStringLiteral("chain"));
        T9_CHECK(ctx, all.ok);
        T9_CHECK_EQ(ctx, all.transactionsRestored, 2);
        T9_CHECK_EQ(ctx, all.transactionIds.join(',') == second.id() + "," + first.id(), true);
        T9_CHECK_EQ(ctx, readFile(target), QByteArray("base\n"));
        T9_CHECK(ctx, QFileInfo::exists(otherFile));

        const RestoreResult none = FileTransaction::restoreAll(paths, QStringLiteral("chain"));
        T9_CHECK(ctx, none.ok);
        T9_CHECK_EQ(ctx, none.transactionsRestored, 0);
    }

    // ---------- 非法/不存在的事务标识 ----------
    {
        const RestoreResult missing = FileTransaction::restore(QStringLiteral("no-such-id"), paths);
        T9_CHECK(ctx, !missing.ok);
        T9_CHECK(ctx, !missing.error.isEmpty());
        const RestoreResult bad = FileTransaction::restore(QStringLiteral("../escape"), paths);
        T9_CHECK(ctx, !bad.ok);
        T9_CHECK_CONTAINS(ctx, bad.error, QStringLiteral("事务标识不合法"));
        const RestoreResult empty = FileTransaction::restore(QString(), paths);
        T9_CHECK(ctx, !empty.ok);
        T9_CHECK_CONTAINS(ctx, empty.error, QStringLiteral("事务标识不合法"));
    }

    // ---------- 无 HOME/XDG 状态目录时 ----------
    {
        QProcessEnvironment emptyEnv;
        emptyEnv.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
        const XdgPaths noHome(emptyEnv);
        T9_CHECK_EQ(ctx, FileTransaction::transactionsRoot(noHome), QString());
        T9_CHECK_EQ(ctx, FileTransaction::list(noHome).size(), 0);
        const RestoreResult rr = FileTransaction::restoreAll(noHome);
        T9_CHECK(ctx, !rr.ok);
        T9_CHECK_CONTAINS(ctx, rr.error, QStringLiteral("无法确定事务目录"));
    }

    return finish(ctx, "tst_transaction");
}
