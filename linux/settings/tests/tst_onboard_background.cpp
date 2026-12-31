// SPDX-License-Identifier: GPL-3.0-or-later
// tst_onboard_background：软键盘背景图（Onboard）单元测试（不依赖 QtTest；临时文件仅落在 T9_TEST_TMP）。
//
// 覆盖：
//  - 路径解析（XDG_CONFIG_HOME / HOME 回退 / 均缺失）；
//  - 合法 PNG 保存、原子替换、权限、无临时文件残留、缩略预览比例；
//  - 注入替换失败时保留旧文件并清理临时文件；
//  - 拒绝非 PNG / 超限 / 符号链接 / 不存在源；
//  - 目标为符号链接（不跟随，替换/清除只处理链接本身）与目标为目录；
//  - 配置目录为符号链接、上级目录不可用、失效符号链接祖先；
//  - 损坏/超限背景文件的状态报告。

#include "onboard_background.h"
#include "skin_image.h"

#include "t9linux/xdg_paths.h"
#include "../../tests/test_support.h"

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcessEnvironment>
#include <QSize>
#include <QStringList>

#include <cstdio>
#include <cstring>
#include <unistd.h>

using namespace t9;
using namespace t9test;

namespace {

QString q(const char *utf8)
{
    return QString::fromUtf8(utf8);
}

QByteArray pngBytes(int w, int h, const QColor &color)
{
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(color);
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    buffer.close();
    return out;
}

/// 在 root 下写一张 PNG 源图并返回路径。
QString writePng(const QString &root, const QString &name, int w, int h, const QColor &color)
{
    const QString path = root + QLatin1Char('/') + name;
    writeFile(path, pngBytes(w, h, color));
    return path;
}

QStringList dirEntries(const QString &dir)
{
    return QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
}

bool makeSymlink(const QString &target, const QString &linkPath)
{
    return ::symlink(QFile::encodeName(target).constData(), QFile::encodeName(linkPath).constData()) == 0;
}

struct Fixture {
    QString root;
    QProcessEnvironment env;
    XdgPaths paths;

    explicit Fixture(const QString &name)
        : root(testRoot(name)), env(baseEnv(root, root + q("/sysroot"))), paths(env)
    {
    }
};

void testPaths(Context &ctx)
{
    Fixture f(q("tst_onboard_background_paths"));
    OnboardBackground bg(f.paths);
    T9_CHECK_EQ(ctx, bg.directory(), f.root + q("/xdg-config/t9linux"));
    T9_CHECK_EQ(ctx, bg.path(), f.root + q("/xdg-config/t9linux/onboard-background.png"));

    QString reason;
    T9_CHECK(ctx, bg.writable(&reason));
    T9_CHECK(ctx, reason.isEmpty());
    OnboardBackgroundStatus status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::NotSet);
    T9_CHECK_EQ(ctx, status.path, bg.path());
    T9_CHECK(ctx, status.fileName.isEmpty());
    T9_CHECK(ctx, !status.canClear);
    T9_CHECK(ctx, status.preview.isNull());
    T9_CHECK(ctx, !QDir(bg.directory()).exists()); // 只读状态不创建目录

    // 未设置 XDG_CONFIG_HOME：回退到 $HOME/.config。
    QProcessEnvironment fallbackEnv = f.env;
    fallbackEnv.remove(QStringLiteral("XDG_CONFIG_HOME"));
    XdgPaths fallbackPaths(fallbackEnv);
    OnboardBackground fallback(fallbackPaths);
    T9_CHECK_EQ(ctx, fallback.path(), f.root + q("/home/.config/t9linux/onboard-background.png"));
    T9_CHECK(ctx, fallback.writable(&reason));

    // HOME 与 XDG_CONFIG_HOME 均缺失：路径不可用，所有写入拒绝。
    QProcessEnvironment emptyEnv = f.env;
    emptyEnv.remove(QStringLiteral("XDG_CONFIG_HOME"));
    emptyEnv.remove(QStringLiteral("HOME"));
    XdgPaths emptyPaths(emptyEnv);
    OnboardBackground empty(emptyPaths);
    T9_CHECK(ctx, empty.directory().isEmpty());
    T9_CHECK(ctx, empty.path().isEmpty());
    status = empty.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Unusable);
    T9_CHECK_CONTAINS(ctx, status.error, q("XDG 配置目录不可用"));
    T9_CHECK(ctx, !empty.writable(&reason));
    T9_CHECK_CONTAINS(ctx, reason, q("XDG 配置目录不可用"));
    QString error;
    const QString source = writePng(f.root, q("source.png"), 8, 8, QColor(10, 20, 30, 255));
    T9_CHECK(ctx, !empty.save(source, &error));
    T9_CHECK_CONTAINS(ctx, error, q("XDG 配置目录不可用"));
    T9_CHECK(ctx, !empty.clear(&error));
    T9_CHECK_CONTAINS(ctx, error, q("XDG 配置目录不可用"));
}

void testSaveReplaceAndPreview(Context &ctx)
{
    Fixture f(q("tst_onboard_background_save"));
    OnboardBackground bg(f.paths);
    QString error;
    const QString p1 = writePng(f.root, q("one.png"), 40, 20, QColor(200, 30, 40, 255));
    const QString p2 = writePng(f.root, q("two.png"), 64, 32, QColor(20, 120, 200, 255));
    const QString target = bg.path();

    T9_CHECK(ctx, bg.save(p1, &error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK(ctx, QFileInfo::exists(target));
    T9_CHECK_EQ(ctx, readFile(target), readFile(p1));
    // 文件 0600、创建的配置目录 0700（Qt 同时以 Owner/User 标志报告属主位，只核对属主位齐全且组/其他无权限）。
    {
        const QFileDevice::Permissions filePerms = QFileInfo(target).permissions();
        T9_CHECK(ctx, filePerms.testFlag(QFileDevice::ReadOwner) && filePerms.testFlag(QFileDevice::WriteOwner));
        T9_CHECK(ctx, !filePerms.testFlag(QFileDevice::ExeOwner));
        T9_CHECK(ctx, !filePerms.testFlag(QFileDevice::ReadGroup) && !filePerms.testFlag(QFileDevice::WriteGroup)
                           && !filePerms.testFlag(QFileDevice::ExeGroup));
        T9_CHECK(ctx, !filePerms.testFlag(QFileDevice::ReadOther) && !filePerms.testFlag(QFileDevice::WriteOther)
                           && !filePerms.testFlag(QFileDevice::ExeOther));
        const QFileDevice::Permissions dirPerms = QFileInfo(bg.directory()).permissions();
        T9_CHECK(ctx, dirPerms.testFlag(QFileDevice::ReadOwner) && dirPerms.testFlag(QFileDevice::WriteOwner)
                           && dirPerms.testFlag(QFileDevice::ExeOwner));
        T9_CHECK(ctx, !dirPerms.testFlag(QFileDevice::ReadGroup) && !dirPerms.testFlag(QFileDevice::WriteGroup)
                           && !dirPerms.testFlag(QFileDevice::ExeGroup));
        T9_CHECK(ctx, !dirPerms.testFlag(QFileDevice::ReadOther) && !dirPerms.testFlag(QFileDevice::WriteOther)
                           && !dirPerms.testFlag(QFileDevice::ExeOther));
    }
    T9_CHECK_EQ(ctx, dirEntries(bg.directory()), QStringList() << q("onboard-background.png"));

    OnboardBackgroundStatus status = bg.status(50);
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Present);
    T9_CHECK_EQ(ctx, status.fileName, q("onboard-background.png"));
    T9_CHECK_EQ(ctx, status.size, qint64(readFile(p1).size()));
    T9_CHECK(ctx, status.canClear);
    T9_CHECK(ctx, status.error.isEmpty());
    T9_CHECK(ctx, !status.preview.isNull());
    T9_CHECK_EQ(ctx, status.preview.size(), QSize(40, 20)); // 小于缩略上限：不放大

    status = bg.status(0);
    T9_CHECK_EQ(ctx, status.preview.size(), QSize(40, 20)); // 0 表示不缩放
    status = bg.status(100);
    T9_CHECK_EQ(ctx, status.preview.size(), QSize(40, 20)); // 小图不放大
    status = bg.status(30);
    T9_CHECK_EQ(ctx, status.preview.size(), QSize(30, 15)); // 等比缩放到最长边 30

    // 再次保存：原子替换为新内容，不留旧临时文件。
    T9_CHECK(ctx, bg.save(p2, &error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK_EQ(ctx, readFile(target), readFile(p2));
    T9_CHECK_EQ(ctx, dirEntries(bg.directory()), QStringList() << q("onboard-background.png"));
    status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Present);
    T9_CHECK_EQ(ctx, status.size, qint64(readFile(p2).size()));
    T9_CHECK_EQ(ctx, status.preview.size(), QSize(64, 32));

    // 直接写入已校验 PNG 字节（供 ffmpeg 转换结果复用），并拒绝非法字节。
    const QByteArray p3 = pngBytes(12, 10, QColor(3, 4, 5, 255));
    T9_CHECK(ctx, bg.savePngBytes(p3, &error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK_EQ(ctx, readFile(target), p3);
    T9_CHECK(ctx, !bg.savePngBytes(QByteArray("not a png"), &error));
    T9_CHECK_CONTAINS(ctx, error, q("PNG"));
    T9_CHECK_EQ(ctx, readFile(target), p3);
}

void testReplaceFailureKeepsOldFile(Context &ctx)
{
    Fixture f(q("tst_onboard_background_replace"));
    OnboardBackground bg(f.paths);
    QString error;
    const QString p1 = writePng(f.root, q("one.png"), 20, 20, QColor(1, 2, 3, 255));
    const QString p2 = writePng(f.root, q("two.png"), 30, 30, QColor(4, 5, 6, 255));
    T9_CHECK(ctx, bg.save(p1, &error));
    const QString target = bg.path();

    QString tempSeen;
    QString targetSeen;
    int calls = 0;
    bool tempExistsAtCall = false;
    bool tempInSameDir = false;
    bg.setReplaceHandler([&](const QString &tempPath, const QString &targetPath, QString *replaceError) {
        ++calls;
        tempSeen = tempPath;
        targetSeen = targetPath;
        tempExistsAtCall = QFileInfo::exists(tempPath);
        tempInSameDir = QFileInfo(tempPath).absolutePath() == bg.directory();
        if (replaceError) {
            *replaceError = q("fixture replace failure");
        }
        return false;
    });
    T9_CHECK(ctx, !bg.save(p2, &error));
    T9_CHECK_EQ(ctx, calls, 1);
    T9_CHECK_CONTAINS(ctx, error, q("fixture replace failure"));
    T9_CHECK_EQ(ctx, targetSeen, target);
    T9_CHECK(ctx, tempExistsAtCall);
    T9_CHECK(ctx, tempInSameDir);
    T9_CHECK(ctx, !tempSeen.isEmpty());
    T9_CHECK(ctx, !QFileInfo::exists(tempSeen)); // 失败后清理临时文件
    T9_CHECK_EQ(ctx, readFile(target), readFile(p1)); // 旧文件保留
    T9_CHECK_EQ(ctx, dirEntries(bg.directory()), QStringList() << q("onboard-background.png"));

    // 注入成功替换（实际 rename）。
    bg.setReplaceHandler([&](const QString &tempPath, const QString &targetPath, QString *) {
        ++calls;
        return std::rename(QFile::encodeName(tempPath).constData(),
                           QFile::encodeName(targetPath).constData()) == 0;
    });
    T9_CHECK(ctx, bg.save(p2, &error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK_EQ(ctx, calls, 2);
    T9_CHECK_EQ(ctx, readFile(target), readFile(p2));
    T9_CHECK_EQ(ctx, dirEntries(bg.directory()), QStringList() << q("onboard-background.png"));
}

void testRejectInvalidSources(Context &ctx)
{
    Fixture f(q("tst_onboard_background_reject"));
    OnboardBackground bg(f.paths);
    QString error;
    const QString good = writePng(f.root, q("good.png"), 16, 16, QColor(9, 9, 9, 255));
    T9_CHECK(ctx, bg.save(good, &error));
    const QString target = bg.path();
    const QByteArray original = readFile(target);

    // 非 PNG。
    const QString notPng = f.root + q("/not-png.png");
    writeFile(notPng, QByteArray("this is not a png"));
    T9_CHECK(ctx, !bg.save(notPng, &error));
    T9_CHECK_CONTAINS(ctx, error, q("PNG"));
    // 损坏的 PNG（签名被破坏）。
    QByteArray corrupt = readFile(good);
    corrupt[1] = 'X';
    const QString corruptPath = f.root + q("/corrupt.png");
    writeFile(corruptPath, corrupt);
    T9_CHECK(ctx, !bg.save(corruptPath, &error));
    T9_CHECK_CONTAINS(ctx, error, q("PNG"));
    // 不存在的源。
    T9_CHECK(ctx, !bg.save(f.root + q("/missing.png"), &error));
    T9_CHECK_CONTAINS(ctx, error, q("不存在"));
    // 源目录（不是常规文件）。
    QDir().mkpath(f.root + q("/srcdir"));
    T9_CHECK(ctx, !bg.save(f.root + q("/srcdir"), &error));
    T9_CHECK_CONTAINS(ctx, error, q("不是常规文件"));
    // 符号链接源：拒绝。
    const QString link = f.root + q("/link.png");
    T9_CHECK(ctx, makeSymlink(good, link));
    T9_CHECK(ctx, !bg.save(link, &error));
    T9_CHECK_CONTAINS(ctx, error, q("符号链接"));
    // 超过 2 MiB 的源：拒绝。
    const QString huge = f.root + q("/huge.png");
    writeFile(huge, QByteArray(int(kSkinMaxPngBytes + 1), 'A'));
    T9_CHECK(ctx, !bg.save(huge, &error));
    T9_CHECK_CONTAINS(ctx, error, q("超过 2 MiB 上限"));

    // 全部失败后旧背景保持不变，且未残留临时文件。
    T9_CHECK_EQ(ctx, readFile(target), original);
    T9_CHECK_EQ(ctx, dirEntries(bg.directory()), QStringList() << q("onboard-background.png"));
}

void testTargetSymlinkAndClear(Context &ctx)
{
    Fixture f(q("tst_onboard_background_target_link"));
    OnboardBackground bg(f.paths);
    QString error;
    const QString p1 = writePng(f.root, q("one.png"), 24, 24, QColor(70, 80, 90, 255));
    const QString elsewhere = f.root + q("/elsewhere.png");
    writeFile(elsewhere, QByteArray("do not touch"));
    QDir().mkpath(bg.directory());
    const QString target = bg.path();
    T9_CHECK(ctx, makeSymlink(elsewhere, target));

    OnboardBackgroundStatus status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Unusable);
    T9_CHECK_CONTAINS(ctx, status.error, q("符号链接"));
    T9_CHECK_EQ(ctx, status.fileName, q("onboard-background.png"));
    T9_CHECK(ctx, status.canClear);
    T9_CHECK(ctx, status.preview.isNull());
    QString reason;
    T9_CHECK(ctx, bg.writable(&reason)); // 目标链接由 rename 替换，不阻止写入

    // 保存：只替换链接本身，不跟随链接写入其目标。
    T9_CHECK(ctx, bg.save(p1, &error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK(ctx, !QFileInfo(target).isSymLink());
    T9_CHECK_EQ(ctx, readFile(elsewhere), QByteArray("do not touch"));
    T9_CHECK_EQ(ctx, readFile(target), readFile(p1));
    status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Present);

    // 清除：只删背景文件本身，保留目录。
    T9_CHECK(ctx, bg.clear(&error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK(ctx, !QFileInfo::exists(target));
    T9_CHECK(ctx, QDir(bg.directory()).exists());
    T9_CHECK_EQ(ctx, dirEntries(bg.directory()), QStringList());
    T9_CHECK(ctx, bg.status().state == OnboardBackgroundStatus::State::NotSet);
    T9_CHECK(ctx, bg.clear(&error)); // 不存在时视为成功
    T9_CHECK(ctx, error.isEmpty());

    // 清除符号链接：只删链接，不触碰链接目标。
    T9_CHECK(ctx, makeSymlink(elsewhere, target));
    T9_CHECK(ctx, bg.clear(&error));
    T9_CHECK(ctx, error.isEmpty());
    T9_CHECK(ctx, !QFileInfo::exists(target) && !QFileInfo(target).isSymLink());
    T9_CHECK_EQ(ctx, readFile(elsewhere), QByteArray("do not touch"));
}

void testInvalidTargetAndDirectories(Context &ctx)
{
    // 目标路径是目录：不可读、不可写、不可清除，目录本身不被删除。
    {
        Fixture f(q("tst_onboard_background_dir_target"));
        OnboardBackground bg(f.paths);
        QString error;
        const QString p1 = writePng(f.root, q("one.png"), 8, 8, QColor(1, 1, 1, 255));
        QDir().mkpath(bg.path());
        OnboardBackgroundStatus status = bg.status();
        T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Unusable);
        T9_CHECK_CONTAINS(ctx, status.error, q("不是常规文件"));
        T9_CHECK(ctx, !status.canClear);
        T9_CHECK(ctx, status.preview.isNull());
        QString reason;
        T9_CHECK(ctx, !bg.writable(&reason));
        T9_CHECK_CONTAINS(ctx, reason, q("不是常规文件"));
        T9_CHECK(ctx, !bg.save(p1, &error));
        T9_CHECK_CONTAINS(ctx, error, q("不是常规文件"));
        T9_CHECK(ctx, !bg.clear(&error));
        T9_CHECK_CONTAINS(ctx, error, q("拒绝删除"));
        T9_CHECK(ctx, QDir(bg.path()).exists());
    }

    // 配置目录本身是符号链接：拒绝读取/写入/清除，且不向链接目标写入任何内容。
    {
        Fixture f(q("tst_onboard_background_dir_link"));
        OnboardBackground bg(f.paths);
        QString error;
        const QString p1 = writePng(f.root, q("one.png"), 8, 8, QColor(2, 2, 2, 255));
        const QString redirect = f.root + q("/redirect");
        QDir().mkpath(redirect);
        QDir().mkpath(f.root + q("/xdg-config"));
        T9_CHECK(ctx, makeSymlink(redirect, bg.directory()));
        OnboardBackgroundStatus status = bg.status();
        T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Unusable);
        T9_CHECK_CONTAINS(ctx, status.error, q("符号链接"));
        QString reason;
        T9_CHECK(ctx, !bg.writable(&reason));
        T9_CHECK_CONTAINS(ctx, reason, q("符号链接"));
        T9_CHECK(ctx, !bg.save(p1, &error));
        T9_CHECK_CONTAINS(ctx, error, q("符号链接"));
        T9_CHECK(ctx, !bg.clear(&error));
        T9_CHECK_CONTAINS(ctx, error, q("符号链接"));
        T9_CHECK_EQ(ctx, dirEntries(redirect), QStringList());
    }

    // 配置目录的上级是常规文件：无法创建目录。
    {
        Fixture f(q("tst_onboard_background_blocked"));
        QProcessEnvironment blockedEnv = f.env;
        const QString blocked = f.root + q("/blocked");
        writeFile(blocked, QByteArray("x"));
        blockedEnv.insert(QStringLiteral("XDG_CONFIG_HOME"), blocked);
        XdgPaths blockedPaths(blockedEnv);
        OnboardBackground bg(blockedPaths);
        QString reason;
        T9_CHECK(ctx, !bg.writable(&reason));
        T9_CHECK_CONTAINS(ctx, reason, q("不是目录"));
        QString error;
        const QString p1 = writePng(f.root, q("one.png"), 8, 8, QColor(3, 3, 3, 255));
        T9_CHECK(ctx, !bg.save(p1, &error));
        T9_CHECK_CONTAINS(ctx, error, q("不是目录"));
    }

    // 配置目录的上级是失效符号链接：拒绝写入。
    {
        Fixture f(q("tst_onboard_background_dangling"));
        const QString dangling = f.root + q("/dangling");
        T9_CHECK(ctx, makeSymlink(f.root + q("/nowhere"), dangling));
        QProcessEnvironment danglingEnv = f.env;
        danglingEnv.insert(QStringLiteral("XDG_CONFIG_HOME"), dangling);
        XdgPaths danglingPaths(danglingEnv);
        OnboardBackground bg(danglingPaths);
        QString reason;
        T9_CHECK(ctx, !bg.writable(&reason));
        T9_CHECK_CONTAINS(ctx, reason, q("失效符号链接"));
        QString error;
        const QString p1 = writePng(f.root, q("one.png"), 8, 8, QColor(4, 4, 4, 255));
        T9_CHECK(ctx, !bg.save(p1, &error));
        T9_CHECK_CONTAINS(ctx, error, q("失效符号链接"));
    }
}

void testUnusableStatus(Context &ctx)
{
    Fixture f(q("tst_onboard_background_status"));
    OnboardBackground bg(f.paths);
    QDir().mkpath(bg.directory());
    const QString target = bg.path();

    // 损坏文件。
    writeFile(target, QByteArray("garbage"));
    OnboardBackgroundStatus status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Unusable);
    T9_CHECK_CONTAINS(ctx, status.error, q("PNG"));
    T9_CHECK_EQ(ctx, status.fileName, q("onboard-background.png"));
    T9_CHECK_EQ(ctx, status.size, qint64(7));
    T9_CHECK(ctx, status.canClear);
    T9_CHECK(ctx, status.preview.isNull());

    // 超限文件。
    writeFile(target, QByteArray(int(kSkinMaxPngBytes + 1), 'B'));
    status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Unusable);
    T9_CHECK_CONTAINS(ctx, status.error, q("超过 2 MiB 上限"));
    T9_CHECK_EQ(ctx, status.size, qint64(kSkinMaxPngBytes + 1));
    T9_CHECK(ctx, status.canClear);
    T9_CHECK(ctx, status.preview.isNull());

    // 合法背景可以覆盖不可用背景。
    QString error;
    const QString p1 = writePng(f.root, q("one.png"), 32, 16, QColor(8, 8, 8, 255));
    T9_CHECK(ctx, bg.save(p1, &error));
    status = bg.status();
    T9_CHECK(ctx, status.state == OnboardBackgroundStatus::State::Present);
    T9_CHECK(ctx, !status.preview.isNull());
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Context ctx;
    testPaths(ctx);
    testSaveReplaceAndPreview(ctx);
    testReplaceFailureKeepsOldFile(ctx);
    testRejectInvalidSources(ctx);
    testTargetSymlinkAndClear(ctx);
    testInvalidTargetAndDirectories(ctx);
    testUnusableStatus(ctx);
    return t9test::finish(ctx, "tst_onboard_background");
}
