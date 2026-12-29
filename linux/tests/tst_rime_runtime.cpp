// SPDX-License-Identifier: GPL-3.0-or-later
// RimeRuntime 单元测试：随包清单校验、解析顺序、用户目录部署/回滚与运行期自检。
#include "test_support.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "t9linux/rime_runtime.h"

using namespace t9;
using namespace t9test;

namespace {

QString sha256(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QJsonObject manifestFor(const QByteArray &fcitx, const QByteArray &librime, const QString &version = QStringLiteral("1.4.0+dfsg1-2+lua"))
{
    QJsonArray files;
    const auto add = [&files](const QString &name, const QByteArray &data) {
        QJsonObject item;
        item.insert(QStringLiteral("name"), name);
        item.insert(QStringLiteral("size"), data.size());
        item.insert(QStringLiteral("sha256"), sha256(data));
        files.append(item);
    };
    add(QStringLiteral("fcitx-rime.so"), fcitx);
    add(QStringLiteral("librime.so.1"), librime);
    add(QStringLiteral("librime.so.1.4.0"), librime);
    QJsonObject root;
    root.insert(QStringLiteral("schema"), 1);
    root.insert(QStringLiteral("name"), QStringLiteral("t9-rime-lua"));
    root.insert(QStringLiteral("framework"), QStringLiteral("fcitx4"));
    root.insert(QStringLiteral("version"), version);
    root.insert(QStringLiteral("librime"), QStringLiteral("1.4.0"));
    root.insert(QStringLiteral("lua"), QStringLiteral("5.3.6"));
    root.insert(QStringLiteral("fcitx-rime"), QStringLiteral("0.3.2"));
    root.insert(QStringLiteral("files"), files);
    return root;
}

QString makeBundle(const QString &dir, const QByteArray &fcitx = QByteArray("fcitx-rime-bytes"),
                   const QByteArray &librime = QByteArray("librime-bytes"),
                   const QJsonObject *manifestOverride = nullptr)
{
    QDir().mkpath(dir);
    writeFile(dir + "/fcitx-rime.so", fcitx, 0755);
    writeFile(dir + "/librime.so.1.4.0", librime, 0755);
    QFile::remove(dir + "/librime.so.1");
    QFile::link(QStringLiteral("librime.so.1.4.0"), dir + "/librime.so.1");
    QJsonObject manifest = manifestOverride ? *manifestOverride : manifestFor(fcitx, librime);
    writeFile(dir + "/manifest.json", QJsonDocument(manifest).toJson(QJsonDocument::Indented));
    return dir;
}

} // namespace

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("tst_rime_runtime"));
    const QString bundleDir = makeBundle(root + "/bundle");
    const QString appPrefix = root + "/app";
    QDir().mkpath(appPrefix + "/bin");
    makeBundle(appPrefix + "/lib/t9linux/rime-lua");

    // ---------- inspectBundle ----------
    {
        const RimeRuntimeBundle bundle = RimeRuntime::inspectBundle(bundleDir);
        T9_CHECK(ctx, bundle.present);
        T9_CHECK(ctx, bundle.valid);
        T9_CHECK_EQ(ctx, bundle.version, QStringLiteral("1.4.0+dfsg1-2+lua"));
        T9_CHECK_EQ(ctx, bundle.librimeVersion, QStringLiteral("1.4.0"));
        T9_CHECK_EQ(ctx, bundle.files.size(), 3);
        T9_CHECK(ctx, bundle.detail.isEmpty());

        RimeRuntimeBundle missing = RimeRuntime::inspectBundle(root + "/no-such-bundle");
        T9_CHECK(ctx, !missing.present);
        T9_CHECK(ctx, !missing.valid);
        T9_CHECK(ctx, !missing.detail.isEmpty());

        const QString invalidDir = root + "/invalid-bundle";
        makeBundle(invalidDir);
        writeFile(invalidDir + "/fcitx-rime.so", QByteArray("tampered-bytes!!"), 0755);
        RimeRuntimeBundle invalid = RimeRuntime::inspectBundle(invalidDir);
        T9_CHECK(ctx, invalid.present);
        T9_CHECK(ctx, !invalid.valid);
        T9_CHECK_CONTAINS(ctx, invalid.detail, QStringLiteral("SHA-256"));

        const QString missingVersioned = root + "/missing-versioned";
        QDir().mkpath(missingVersioned);
        writeFile(missingVersioned + "/fcitx-rime.so", "a", 0755);
        writeFile(missingVersioned + "/librime.so.1.4.0", "b", 0755);
        QJsonObject manifest = manifestFor("a", "b");
        QJsonArray files;
        QJsonObject f1;
        f1.insert("name", "fcitx-rime.so");
        f1.insert("size", 1);
        f1.insert("sha256", sha256("a"));
        QJsonObject f2;
        f2.insert("name", "librime.so.1.4.0");
        f2.insert("size", 1);
        f2.insert("sha256", sha256("b"));
        files.append(f1);
        files.append(f2);
        manifest.insert("files", files);
        writeFile(missingVersioned + "/manifest.json", QJsonDocument(manifest).toJson());
        RimeRuntimeBundle noMajor = RimeRuntime::inspectBundle(missingVersioned);
        T9_CHECK(ctx, !noMajor.valid);
        T9_CHECK_CONTAINS(ctx, noMajor.detail, QStringLiteral("librime.so.1"));

        const QString badName = root + "/bad-name";
        makeBundle(badName);
        QJsonObject badManifest = manifestFor("fcitx-rime-bytes", "librime-bytes");
        QJsonArray badFiles = badManifest.value("files").toArray();
        QJsonObject badItem = badFiles.at(0).toObject();
        badItem.insert("name", "../evil.so");
        badFiles.replace(0, badItem);
        badManifest.insert("files", badFiles);
        writeFile(badName + "/manifest.json", QJsonDocument(badManifest).toJson());
        RimeRuntimeBundle bad = RimeRuntime::inspectBundle(badName);
        T9_CHECK(ctx, !bad.valid);

        const QString wrongFramework = root + "/wrong-framework";
        makeBundle(wrongFramework);
        QJsonObject m = manifestFor("fcitx-rime-bytes", "librime-bytes");
        m.insert("framework", "fcitx5");
        writeFile(wrongFramework + "/manifest.json", QJsonDocument(m).toJson());
        T9_CHECK(ctx, !RimeRuntime::inspectBundle(wrongFramework).valid);
    }

    // ---------- resolveBundle ----------
    {
        T9_CHECK_EQ(ctx, RimeRuntime::resolveBundle(QString(), bundleDir).directory, bundleDir);
        T9_CHECK(ctx, RimeRuntime::resolveBundle(QString(), bundleDir).valid);
        const RimeRuntimeBundle fromApp = RimeRuntime::resolveBundle(appPrefix + "/bin");
        T9_CHECK(ctx, fromApp.present);
        T9_CHECK(ctx, fromApp.valid);
        T9_CHECK_EQ(ctx, fromApp.directory, appPrefix + "/lib/t9linux/rime-lua");
        const RimeRuntimeBundle none = RimeRuntime::resolveBundle(root + "/empty-app/bin");
        T9_CHECK(ctx, !none.present);
        T9_CHECK(ctx, !none.valid);
    }

    // ---------- supportsFramework / paths ----------
    {
        T9_CHECK(ctx, RimeRuntime::supportsFramework(FcitxFramework::Fcitx4));
        T9_CHECK(ctx, !RimeRuntime::supportsFramework(FcitxFramework::Fcitx5));
        T9_CHECK(ctx, !RimeRuntime::supportsFramework(FcitxFramework::Unknown));

        const QString userRoot = root + "/user1";
        QProcessEnvironment env = baseEnv(userRoot);
        const XdgPaths paths(env);
        T9_CHECK_EQ(ctx, RimeRuntime::userLibDir(paths), userRoot + "/xdg-config/fcitx/lib");
        T9_CHECK_EQ(ctx, RimeRuntime::markerPath(paths),
                    userRoot + "/xdg-data/t9linux/rime-lua/installed.json");
        const RimeRuntimeBundle bundle = RimeRuntime::inspectBundle(bundleDir);
        const QStringList targets = RimeRuntime::targetPaths(paths, bundle);
        T9_CHECK_EQ(ctx, targets.size(), 3);
        T9_CHECK(ctx, targets.contains(userRoot + "/xdg-config/fcitx/lib/fcitx-rime.so"));
        T9_CHECK(ctx, targets.contains(userRoot + "/xdg-config/fcitx/lib/librime.so.1"));
        T9_CHECK(ctx, targets.contains(userRoot + "/xdg-config/fcitx/lib/librime.so.1.4.0"));
    }

    // ---------- deployBundled：首次部署、幂等、冲突、强制、符号链接 ----------
    {
        const QString userRoot = root + "/user2";
        const XdgPaths paths(baseEnv(userRoot));
        const RimeRuntimeBundle bundle = RimeRuntime::inspectBundle(bundleDir);
        T9_CHECK(ctx, bundle.valid);

        QString detail;
        T9_CHECK(ctx, !RimeRuntime::isDeployed(paths, bundle, &detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("尚未部署"));

        RimeRuntimeResult first = RimeRuntime::deployBundled(paths, bundle);
        T9_CHECK(ctx, first.ok);
        T9_CHECK(ctx, first.changed);
        T9_CHECK(ctx, !first.skipped);
        T9_CHECK(ctx, first.error.isEmpty());
        const QString libDir = RimeRuntime::userLibDir(paths);
        T9_CHECK(ctx, first.changedPaths.contains(libDir + "/fcitx-rime.so"));
        T9_CHECK(ctx, first.changedPaths.contains(libDir + "/librime.so.1"));
        T9_CHECK(ctx, first.changedPaths.contains(RimeRuntime::markerPath(paths)));
        T9_CHECK(ctx, QFileInfo(libDir + "/fcitx-rime.so").isFile());
        T9_CHECK(ctx, !QFileInfo(libDir + "/fcitx-rime.so").isSymLink());
        T9_CHECK(ctx, readFile(libDir + "/fcitx-rime.so") == QByteArray("fcitx-rime-bytes"));
        T9_CHECK(ctx, readFile(libDir + "/librime.so.1") == QByteArray("librime-bytes"));
        T9_CHECK(ctx, QFileInfo(libDir + "/fcitx-rime.so").permissions().testFlag(QFile::ExeOwner));
        T9_CHECK(ctx, RimeRuntime::isDeployed(paths, bundle));

        RimeRuntimeResult second = RimeRuntime::deployBundled(paths, bundle);
        T9_CHECK(ctx, second.ok);
        T9_CHECK(ctx, !second.changed);
        T9_CHECK(ctx, second.skipped);
        T9_CHECK(ctx, second.changedPaths.isEmpty());

        // 用户自行修改了未被标记跟踪的文件内容：拒绝覆盖。
        const QString target = RimeRuntime::userLibDir(paths) + "/fcitx-rime.so";
        writeFile(target, QByteArray("user-replaced"), 0755);
        RimeRuntimeResult conflict = RimeRuntime::deployBundled(paths, bundle);
        T9_CHECK(ctx, !conflict.ok);
        T9_CHECK_CONTAINS(ctx, conflict.error, QStringLiteral("拒绝覆盖"));
        T9_CHECK(ctx, readFile(target) == QByteArray("user-replaced"));

        // 强制模式可覆盖。
        RimeRuntimeResult forced = RimeRuntime::deployBundled(paths, bundle, true);
        T9_CHECK(ctx, forced.ok);
        T9_CHECK(ctx, forced.changed);
        T9_CHECK(ctx, readFile(target) == QByteArray("fcitx-rime-bytes"));

        // 目标路径是符号链接：即使 force 也拒绝。
        const QString linkUser = root + "/user3";
        const XdgPaths linkPaths(baseEnv(linkUser));
        QDir().mkpath(linkUser + "/xdg-config/fcitx/lib");
        writeFile(linkUser + "/outside.so", "outside");
        QFile::link(linkUser + "/outside.so", linkUser + "/xdg-config/fcitx/lib/fcitx-rime.so");
        RimeRuntimeResult symlinkResult = RimeRuntime::deployBundled(linkPaths, bundle, true);
        T9_CHECK(ctx, !symlinkResult.ok);
        T9_CHECK_CONTAINS(ctx, symlinkResult.error, QStringLiteral("符号链接"));
        T9_CHECK(ctx, readFile(linkUser + "/outside.so") == QByteArray("outside"));
        T9_CHECK(ctx, !QFileInfo(linkUser + "/xdg-config/fcitx/lib/librime.so.1").exists());

        // 配置目录本身是符号链接：拒绝。
        const QString dirLinkUser = root + "/user4";
        QDir().mkpath(dirLinkUser + "/real-fcitx");
        QDir().mkpath(dirLinkUser + "/xdg-config");
        QFile::link(dirLinkUser + "/real-fcitx", dirLinkUser + "/xdg-config/fcitx");
        const XdgPaths dirLinkPaths(baseEnv(dirLinkUser));
        RimeRuntimeResult dirLinkResult = RimeRuntime::deployBundled(dirLinkPaths, bundle);
        T9_CHECK(ctx, !dirLinkResult.ok);
        T9_CHECK_CONTAINS(ctx, dirLinkResult.error, QStringLiteral("符号链接"));
        T9_CHECK(ctx, !QFileInfo(dirLinkUser + "/real-fcitx/lib/fcitx-rime.so").exists());

        // 无效随包拒绝部署。
        RimeRuntimeBundle invalid = bundle;
        invalid.valid = false;
        invalid.detail = QStringLiteral("测试无效");
        RimeRuntimeResult invalidResult = RimeRuntime::deployBundled(paths, invalid);
        T9_CHECK(ctx, !invalidResult.ok);
        T9_CHECK_CONTAINS(ctx, invalidResult.error, QStringLiteral("校验失败"));
    }

    // ---------- 已部署检测：标记与文件哈希 ----------
    {
        const QString userRoot = root + "/user5";
        const XdgPaths paths(baseEnv(userRoot));
        const RimeRuntimeBundle bundle = RimeRuntime::inspectBundle(bundleDir);
        T9_CHECK(ctx, RimeRuntime::deployBundled(paths, bundle).ok);
        T9_CHECK(ctx, RimeRuntime::isDeployed(paths, bundle));

        const QString libDir5 = RimeRuntime::userLibDir(paths);
        QFile::remove(libDir5 + "/librime.so.1.4.0");
        QString detail;
        T9_CHECK(ctx, !RimeRuntime::isDeployed(paths, bundle, &detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("缺少运行库文件"));

        // 标记损坏时 isDeployed 返回 false。
        writeFile(libDir5 + "/librime.so.1.4.0", QByteArray("librime-bytes"), 0755);
        writeFile(RimeRuntime::markerPath(paths), QByteArray("not-json"));
        T9_CHECK(ctx, !RimeRuntime::isDeployed(paths, bundle, &detail));
        T9_CHECK_CONTAINS(ctx, detail, QStringLiteral("标记"));
    }

    // ---------- ensureInstalled ----------
    {
        const QString userRoot = root + "/user6";
        const XdgPaths paths(baseEnv(userRoot));
        RimeRuntimeResult fcitx5 = RimeRuntime::ensureInstalled(paths, FcitxFramework::Fcitx5, appPrefix + "/bin");
        T9_CHECK(ctx, fcitx5.ok);
        T9_CHECK(ctx, fcitx5.skipped);
        T9_CHECK(ctx, !QFileInfo(userRoot + "/xdg-config/fcitx/lib/fcitx-rime.so").exists());

        RimeRuntimeResult none = RimeRuntime::ensureInstalled(paths, FcitxFramework::Fcitx4, root + "/empty-app/bin");
        T9_CHECK(ctx, none.ok);
        T9_CHECK(ctx, none.skipped);
        T9_CHECK(ctx, !none.warnings.isEmpty());

        const QString badDir = root + "/bad-bundle-ensure";
        makeBundle(badDir);
        writeFile(badDir + "/manifest.json", QByteArray("{"));
        RimeRuntimeResult bad = RimeRuntime::ensureInstalled(paths, FcitxFramework::Fcitx4, QString(), badDir);
        T9_CHECK(ctx, !bad.ok);
        T9_CHECK(ctx, !bad.error.isEmpty());

        RimeRuntimeResult deployed = RimeRuntime::ensureInstalled(paths, FcitxFramework::Fcitx4, appPrefix + "/bin");
        T9_CHECK(ctx, deployed.ok);
        T9_CHECK(ctx, deployed.changed);
        T9_CHECK(ctx, QFileInfo(userRoot + "/xdg-config/fcitx/lib/librime.so.1.4.0").isFile());
    }

    return finish(ctx, "tst_rime_runtime");
}
