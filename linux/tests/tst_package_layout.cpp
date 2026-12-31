// SPDX-License-Identifier: GPL-3.0-or-later
// Debian 打包与 /opt/apps 标准布局测试：
//   - 核对 debian/ 元数据（包名/appid、构建依赖、安装清单、系统桌面入口/图标链接、版本、许可证与格式）；
//   - 在 T9_TEST_TMP 内模拟 /opt/apps/<appid>/files 安装前缀并运行
//     linux/scripts/stage-apps-layout.sh，验证 entries/ 三个桌面入口与图标的路径、
//     installer/settings/keyboard 的绝对 Exec（keyboard 指向包装器 t9-onboard）、
//     Icon 名称匹配、权限、无缺失，以及重复执行与错误输入的失败行为；
//   - 确认 files/share 下的通用 XDG 副本保持相对 Exec（keyboard 亦为相对包装器 Exec），
//     不改动安装树语义。
// 所有写入仅发生在 T9_TEST_TMP 下；不触碰宿主系统，不执行 dpkg-buildpackage。
#include "test_support.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>

#include <cstdio>

using namespace t9test;

namespace {

const QString kAppId = QStringLiteral("cn.org.huansoft.xiaobai-t9-ime");
const QString kKeyboardExec = QStringLiteral("t9-onboard --layout xiaobai-t9 --size 380x413");
const QStringList kEntryComponents = {
    QStringLiteral("installer"),
    QStringLiteral("settings"),
    QStringLiteral("keyboard"),
};

QString binaryNameFor(const QString &component)
{
    return component == QStringLiteral("keyboard") ? QStringLiteral("t9-onboard")
                                                   : QStringLiteral("t9-") + component;
}

QString relativeExecFor(const QString &component)
{
    return component == QStringLiteral("keyboard") ? kKeyboardExec : binaryNameFor(component);
}

QString absoluteExecFor(const QString &component)
{
    return QStringLiteral("/opt/apps/") + kAppId + QStringLiteral("/files/bin/")
        + relativeExecFor(component);
}

// Qt 在 Unix 上读取所有者权限时会同时置位 Owner 与 User 两组标记，
// 因此按实际返回集合构造 0644/0755 的期望值。
const QFile::Permissions kReadWriteOwner = QFileDevice::ReadOwner | QFileDevice::WriteOwner
    | QFileDevice::ReadUser | QFileDevice::WriteUser;
const QFile::Permissions kMode0644 = kReadWriteOwner | QFileDevice::ReadGroup
    | QFileDevice::ReadOther;
const QFile::Permissions kMode0755 = kReadWriteOwner | QFileDevice::ExeOwner
    | QFileDevice::ExeUser | QFileDevice::ReadGroup | QFileDevice::ExeGroup
    | QFileDevice::ReadOther | QFileDevice::ExeOther;

struct RunResult {
    bool started = false;
    int exitCode = -1;
    QString standardOutput;
    QString standardError;
};

RunResult runTool(const QString &program, const QStringList &arguments,
                  const QProcessEnvironment &env, const QString &workDir, int timeoutMs = 30000)
{
    RunResult result;
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(workDir);
    process.start();
    if (!process.waitForStarted(10000)) {
        result.standardError = QStringLiteral("启动失败：") + process.errorString();
        return result;
    }
    result.started = true;
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(5000);
        result.standardError = QStringLiteral("执行超时");
        return result;
    }
    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -999;
    result.standardOutput = QString::fromUtf8(process.readAllStandardOutput());
    result.standardError = QString::fromUtf8(process.readAllStandardError());
    return result;
}

QStringList splitLines(const QByteArray &data)
{
    QStringList result;
    const QString text = QString::fromUtf8(data);
    const QStringList raw = text.split(QLatin1Char('\n'));
    for (const QString &line : raw) {
        result.append(line.endsWith(QLatin1Char('\r')) ? line.left(line.size() - 1) : line);
    }
    return result;
}

int countExactLine(const QByteArray &data, const QString &expected)
{
    int count = 0;
    for (const QString &line : splitLines(data)) {
        if (line == expected) {
            ++count;
        }
    }
    return count;
}

int countPrefixLines(const QByteArray &data, const QString &prefix)
{
    int count = 0;
    for (const QString &line : splitLines(data)) {
        if (line.startsWith(prefix)) {
            ++count;
        }
    }
    return count;
}

/// 返回键为 key（含尾部 '='）的首行值；不存在时返回空字符串。
QString lineValue(const QByteArray &data, const QString &key)
{
    for (const QString &line : splitLines(data)) {
        if (line.startsWith(key)) {
            return line.mid(key.size());
        }
    }
    return QString();
}

/// 提取 debian/control 字段的首行与续行，并按逗号拆分为去空白后的条目列表。
QStringList controlFieldItems(const QString &control, const QString &field)
{
    const QString prefix = field + QLatin1Char(':');
    QStringList parts;
    bool collecting = false;
    const QStringList lines = control.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (!collecting) {
            if (line.startsWith(prefix)) {
                collecting = true;
                const QString first = line.mid(prefix.size()).trimmed();
                if (!first.isEmpty()) {
                    parts.append(first);
                }
            }
            continue;
        }
        if (!line.startsWith(QLatin1Char(' ')) && !line.startsWith(QLatin1Char('\t'))) {
            break;
        }
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            parts.append(trimmed);
        }
    }
    QStringList items;
    for (const QString &part : parts) {
        const QStringList separated = part.split(QLatin1Char(','));
        for (const QString &item : separated) {
            const QString trimmed = item.trimmed();
            if (!trimmed.isEmpty()) {
                items.append(trimmed);
            }
        }
    }
    return items;
}

void reportFailure(const char *label, const RunResult &result)
{
    std::fprintf(stderr, "---- %s: started=%d exit=%d ----\nstdout:\n%s\nstderr:\n%s\n----\n",
                 label, result.started ? 1 : 0, result.exitCode,
                 qPrintable(result.standardOutput), qPrintable(result.standardError));
}

/// 在临时根下创建一个模拟的 /opt/apps/<appid> 应用根：
/// installer/settings/keyboard 的 files/bin 可执行文件（keyboard 为 t9-onboard 包装器）、
/// 三个入口的 files/share 桌面入口与图标；其余目录仅创建占位。
QString makeFakeAppRoot(const QString &appsBase, const QString &repoRoot)
{
    const QString appRoot = appsBase + QLatin1Char('/') + kAppId;
    const QString files = appRoot + QStringLiteral("/files");
    const QString resources = repoRoot + QStringLiteral("/linux/resources");
    const QStringList dirs = {
        files + QStringLiteral("/bin"),
        files + QStringLiteral("/lib/cmake/t9linux"),
        files + QStringLiteral("/include/t9linux"),
        files + QStringLiteral("/share/applications"),
        files + QStringLiteral("/share/icons/hicolor/scalable/apps"),
        files + QStringLiteral("/share/t9linux/scheme"),
        files + QStringLiteral("/share/t9linux/onboard"),
        files + QStringLiteral("/share/t9linux/i18n"),
    };
    for (const QString &dir : dirs) {
        QDir().mkpath(dir);
    }
    for (const QString &component : kEntryComponents) {
        writeScript(files + QStringLiteral("/bin/") + binaryNameFor(component),
                    QByteArrayLiteral("exit 0\n"));
        const QString desktop = kAppId + QLatin1Char('.') + component
            + QStringLiteral(".desktop");
        const QString icon = kAppId + QLatin1Char('.') + component + QStringLiteral(".svg");
        writeFile(files + QStringLiteral("/share/applications/") + desktop,
                  readFile(resources + QStringLiteral("/desktop/") + desktop), 0644);
        writeFile(files + QStringLiteral("/share/icons/hicolor/scalable/apps/") + icon,
                  readFile(resources + QStringLiteral("/icons/hicolor/scalable/apps/") + icon),
                  0644);
    }
    return appRoot;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Context ctx;

    const QString repoRoot = QDir::cleanPath(QStringLiteral(T9_PACKAGE_REPO_ROOT));
    const QString stageScript = QStringLiteral(T9_PACKAGE_STAGE_SCRIPT);
    const QString bundleScript = repoRoot + QStringLiteral("/linux/scripts/bundle-app-deps.sh");
    const QString filterScript = repoRoot + QStringLiteral("/linux/scripts/filter-bundled-shlibdeps.sh");
    const QString debBuildScript = repoRoot + QStringLiteral("/linux/scripts/build-deb.sh");
    const QString vendoredDtkTheme =
        repoRoot + QStringLiteral("/linux/vendor/dtk-theme/qt6/styles/libchameleon.so");
    const QString resources = repoRoot + QStringLiteral("/linux/resources");
    T9_CHECK(ctx, QFileInfo(repoRoot).isDir());
    T9_CHECK(ctx, QFileInfo(stageScript).isFile() && QFileInfo(stageScript).isExecutable());
    T9_CHECK(ctx, QFileInfo(bundleScript).isFile() && QFileInfo(bundleScript).isExecutable());
    T9_CHECK(ctx, QFileInfo(filterScript).isFile() && QFileInfo(filterScript).isExecutable());
    T9_CHECK(ctx, QFileInfo(debBuildScript).isFile() && QFileInfo(debBuildScript).isExecutable());

    // 1) debian/ 元数据与仓库版本、布局约定一致
    {
        const QString control =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/debian/control")));
        const QString rules =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/debian/rules")));
        const QByteArray install = readFile(repoRoot + QStringLiteral("/debian/install"));
        const QByteArray links = readFile(repoRoot + QStringLiteral("/debian/links"));
        const QString changelog =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/debian/changelog")));
        const QString copyright =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/debian/copyright")));
        const QString format =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/debian/source/format")))
                .trimmed();
        const QString versionHeader =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/linux/include/t9linux/version.h")));
        const QString cmake =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/linux/CMakeLists.txt")));

        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("Source: ") + kAppId);
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("Package: ") + kAppId);
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("debhelper-compat (= 13)"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("cmake (>= 3.16)"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("qt6-base-dev | qtbase5-dev"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("qt6-l10n-tools | qttools5-dev-tools"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("libdtk6core-dev | libdtkcore-dev"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("libdtk6widget-dev | libdtkwidget-dev"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("Architecture: any"));
        T9_CHECK_CONTAINS(ctx, control,
                          QStringLiteral("Depends: ${shlibs:Depends}, ${misc:Depends}"));
        T9_CHECK_CONTAINS(ctx, control, QStringLiteral("Recommends: "));
        // Debian 优先选择备选中的第一个可用包，因此原 Debian 包名必须在前，
        // UOS 20 已确认的包名作为第二备选；librime-plugin-lua 在 UOS 无候选，不虚构备选。
        const QStringList expectedRecommends = {
            QStringLiteral("fcitx5-rime | fcitx-rime"),
            QStringLiteral("librime1"),
            QStringLiteral("librime-bin"),
            QStringLiteral("librime-plugin-lua"),
            QStringLiteral("rime-prelude | librime-data"),
            QStringLiteral("rime-data-stroke | librime-data-stroke"),
            QStringLiteral("rime-essay | librime-data"),
            QStringLiteral("libopencc-data | libopencc2-data"),
            QStringLiteral("onboard"),
        };
        T9_CHECK_EQ(ctx, controlFieldItems(control, QStringLiteral("Recommends")),
                    expectedRecommends);

        T9_CHECK(ctx, QFileInfo(repoRoot + QStringLiteral("/debian/rules")).isExecutable());
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("APP_ID := ") + kAppId);
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("APP_ROOT := /opt/apps/$(APP_ID)"));
        T9_CHECK_CONTAINS(ctx, rules,
                          QStringLiteral("-DCMAKE_INSTALL_PREFIX=$(APP_ROOT)/files"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("-DT9_BUILD_TESTS=OFF"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("-DT9_BUILD_TRANSLATIONS=ON"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("-DT9_LRELEASE_EXECUTABLE="));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("stage-apps-layout.sh"));
        T9_CHECK_CONTAINS(ctx, rules,
                          QStringLiteral("\"$(CURDIR)/debian/tmp$(APP_ROOT)\" \"$(APP_ID)\""));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("T9_BUNDLE_DEPS ?= 0"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("-DT9_QT_MAJOR=\"$(T9_QT_MAJOR)\""));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("-DT9_DTK_MAJOR=\"$(T9_DTK_MAJOR)\""));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("bundle-app-deps.sh"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("filter-bundled-shlibdeps.sh"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("override_dh_makeshlibs:"));
        T9_CHECK_CONTAINS(ctx,
                          QString::fromUtf8(readFile(repoRoot + QStringLiteral("/linux/settings/CMakeLists.txt"))),
                          QStringLiteral("INSTALL_RPATH \"$ORIGIN/../lib\""));
        T9_CHECK_CONTAINS(ctx,
                          QString::fromUtf8(readFile(repoRoot + QStringLiteral("/linux/installer/CMakeLists.txt"))),
                          QStringLiteral("INSTALL_RPATH \"$ORIGIN/../lib\""));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("override_dh_auto_install:"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("override_dh_auto_configure:"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("override_dh_dwz:"));
        T9_CHECK_CONTAINS(ctx, rules, QStringLiteral("dh_strip --no-automatic-dbgsym"));
        // 顶层源码树没有 CMakeLists.txt，必须显式指定 linux/ 源码目录与构建目录，
        // 同时走 dh_auto_* 以继承 dpkg-buildflags 的 hardening 参数。
        T9_CHECK_CONTAINS(ctx, rules,
                          QStringLiteral("dh_auto_configure --buildsystem=cmake --sourcedirectory=linux "
                                         "--builddirectory=$(BUILD_DIR)"));
        T9_CHECK_CONTAINS(ctx, rules,
                          QStringLiteral("dh_auto_build --buildsystem=cmake --sourcedirectory=linux "
                                         "--builddirectory=$(BUILD_DIR)"));
        T9_CHECK_CONTAINS(ctx, rules,
                          QStringLiteral("dh_auto_install --buildsystem=cmake --sourcedirectory=linux "
                                         "--builddirectory=$(BUILD_DIR) "
                                         "--destdir=$(CURDIR)/debian/tmp"));

        const QStringList installLines = splitLines(install);
        QStringList installEntries;
        for (const QString &line : installLines) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#'))) {
                installEntries.append(trimmed);
            }
        }
        T9_CHECK_EQ(ctx, installEntries.size(), 2);
        const QString entriesLine =
            QStringLiteral("opt/apps/") + kAppId + QStringLiteral("/entries/* opt/apps/")
            + kAppId + QStringLiteral("/entries/");
        const QString filesLine =
            QStringLiteral("opt/apps/") + kAppId + QStringLiteral("/files/* opt/apps/")
            + kAppId + QStringLiteral("/files/");
        T9_CHECK(ctx, installEntries.contains(entriesLine));
        T9_CHECK(ctx, installEntries.contains(filesLine));

        // Deepin 25 / UOS 20 启动台扫描 /usr/share/applications 与系统图标主题目录，
        // 包内必须通过 debian/links 暴露 entries/ 下的三个桌面入口与三个图标。
        QStringList linkEntries;
        for (const QString &line : splitLines(links)) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#'))) {
                linkEntries.append(trimmed);
            }
        }
        T9_CHECK_EQ(ctx, linkEntries.size(), 6);
        for (const QString &component : kEntryComponents) {
            const QString desktopName = kAppId + QLatin1Char('.') + component
                + QStringLiteral(".desktop");
            const QString iconName = kAppId + QLatin1Char('.') + component
                + QStringLiteral(".svg");
            const QString desktopSource = QStringLiteral("opt/apps/") + kAppId
                + QStringLiteral("/entries/applications/") + desktopName;
            const QString iconSource = QStringLiteral("opt/apps/") + kAppId
                + QStringLiteral("/entries/icons/hicolor/scalable/apps/") + iconName;
            T9_CHECK(ctx, linkEntries.contains(desktopSource + QStringLiteral(" usr/share/applications/")
                                              + desktopName));
            T9_CHECK(ctx, linkEntries.contains(iconSource
                                              + QStringLiteral(" usr/share/icons/hicolor/scalable/apps/")
                                              + iconName));
        }

        T9_CHECK_CONTAINS(ctx, versionHeader,
                          QStringLiteral("#define T9_LINUX_VERSION \"0.1.0.0~alpha1\""));
        T9_CHECK_CONTAINS(ctx, cmake, QStringLiteral("project(t9linux VERSION 0.1.0.0"));
        T9_CHECK_CONTAINS(ctx, cmake, QStringLiteral("add_library(t9linux SHARED "));
        T9_CHECK_CONTAINS(ctx, cmake, QStringLiteral("LIBRARY DESTINATION \"${CMAKE_INSTALL_LIBDIR}\""));
        const QString bundleScriptText =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/linux/scripts/bundle-app-deps.sh")));
        T9_CHECK_CONTAINS(ctx, bundleScriptText, QStringLiteral("linux/vendor/dtk-theme/qt"));
        T9_CHECK(ctx, QFileInfo(vendoredDtkTheme).isFile());
        T9_CHECK(ctx, changelog.startsWith(kAppId + QStringLiteral(" (0.1.0.0~alpha1-6) ")));
        T9_CHECK_CONTAINS(ctx, changelog, QStringLiteral("-- 燕戏竹林 <cym666xx@163.com>"));

        T9_CHECK_CONTAINS(ctx, copyright,
                          QStringLiteral("Format: https://www.debian.org/doc/packaging-manuals/"
                                         "copyright-format/1.0/"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("Files: scheme/*"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("License: GPL-3+"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("Files: debian/*"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("linux/vendor/rime-lua/librime-lua-1.4.0.patch"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("linux/vendor/dtk-theme/qt6/styles/libchameleon.so"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("License: LGPL-3+"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("License: GPL-2+"));
        T9_CHECK_CONTAINS(ctx, copyright, QStringLiteral("GPL-3.0-or-later"));
        T9_CHECK_CONTAINS(ctx, copyright,
                          QStringLiteral("/usr/share/common-licenses/GPL-3"));
        const QString rootLicense =
            QString::fromUtf8(readFile(repoRoot + QStringLiteral("/LICENSE")));
        T9_CHECK_CONTAINS(ctx, rootLicense, QStringLiteral("GNU GENERAL PUBLIC LICENSE"));
        T9_CHECK_CONTAINS(ctx, rootLicense, QStringLiteral("Version 3, 29 June 2007"));
        T9_CHECK_EQ(ctx, format, QStringLiteral("3.0 (quilt)"));
    }

    // 2) 模拟安装前缀并执行 entries 布局整理
    const QString root = testRoot(QStringLiteral("package-layout"));
    const QString appsBase = root + QStringLiteral("/opt/apps");
    const QString appRoot = makeFakeAppRoot(appsBase, repoRoot);
    const QString files = appRoot + QStringLiteral("/files");
    const QString entries = appRoot + QStringLiteral("/entries");
    const QString entriesApps = entries + QStringLiteral("/applications");
    const QString entriesIcons =
        entries + QStringLiteral("/icons/hicolor/scalable/apps");
    const QProcessEnvironment env = baseEnv(root);
    const QStringList components = kEntryComponents;

    RunResult first = runTool(stageScript, {appRoot, kAppId}, env, root);
    T9_CHECK(ctx, first.started && first.exitCode == 0);
    if (!first.started || first.exitCode != 0) {
        reportFailure("stage-apps-layout first run", first);
    }

    T9_CHECK(ctx, QFileInfo(entries).isDir());
    T9_CHECK(ctx, QFileInfo(entriesApps).isDir());
    T9_CHECK(ctx, QFileInfo(entriesIcons).isDir());
    T9_CHECK_EQ(ctx,
                QDir(entriesApps).entryList(QDir::Files | QDir::NoDotAndDotDot).size(), 3);
    T9_CHECK_EQ(ctx,
                QDir(entriesIcons).entryList(QDir::Files | QDir::NoDotAndDotDot).size(), 3);

    for (const QString &component : components) {
        const QString desktopName = kAppId + QLatin1Char('.') + component
            + QStringLiteral(".desktop");
        const QString iconName = kAppId + QLatin1Char('.') + component + QStringLiteral(".svg");
        const QString binaryName = binaryNameFor(component);
        const QString desktopPath = entriesApps + QLatin1Char('/') + desktopName;
        const QString iconPath = entriesIcons + QLatin1Char('/') + iconName;
        const QString sourceDesktop = files + QStringLiteral("/share/applications/") + desktopName;
        const QString sourceIcon =
            files + QStringLiteral("/share/icons/hicolor/scalable/apps/") + iconName;
        const QString binaryPath = files + QStringLiteral("/bin/") + binaryName;

        const QFileInfo desktopInfo(desktopPath);
        const QFileInfo iconInfo(iconPath);
        T9_CHECK(ctx, desktopInfo.isFile() && !desktopInfo.isSymLink());
        T9_CHECK(ctx, iconInfo.isFile() && !iconInfo.isSymLink());
        T9_CHECK_EQ(ctx, desktopInfo.permissions(), kMode0644);
        T9_CHECK_EQ(ctx, iconInfo.permissions(), kMode0644);
        T9_CHECK_EQ(ctx, QFileInfo(binaryPath).permissions(), kMode0755);
        T9_CHECK(ctx, QFileInfo(binaryPath).isExecutable());

        const QByteArray desktop = readFile(desktopPath);
        const QByteArray icon = readFile(iconPath);
        T9_CHECK(ctx, !desktop.isEmpty());
        T9_CHECK(ctx, !icon.isEmpty());
        T9_CHECK_EQ(ctx, icon, readFile(sourceIcon));
        T9_CHECK_CONTAINS(ctx, icon, QByteArrayLiteral("<svg"));

        T9_CHECK_EQ(ctx, countPrefixLines(desktop, QStringLiteral("Exec=")), 1);
        const QString expectedExec = QStringLiteral("Exec=") + absoluteExecFor(component);
        T9_CHECK_EQ(ctx, countExactLine(desktop, expectedExec), 1);
        T9_CHECK_EQ(ctx, countExactLine(desktop, QStringLiteral("Exec=") + relativeExecFor(component)), 0);
        // 通用安装树副本保持相对 Exec，不改变 tst_install_tree 依赖的安装语义。
        T9_CHECK(ctx, QFileInfo(sourceDesktop).isFile());
        T9_CHECK_EQ(ctx, countExactLine(readFile(sourceDesktop),
                                        QStringLiteral("Exec=") + relativeExecFor(component)), 1);
        if (component == QStringLiteral("keyboard")) {
            // 第三入口由 entries 重写到 /opt/apps 下的包装器绝对路径，不直接调用系统 onboard。
            T9_CHECK_EQ(ctx, countExactLine(desktop,
                                            QStringLiteral("Exec=onboard --layout xiaobai-t9 --size 380x413")),
                        0);
            T9_CHECK(ctx, !desktop.contains("Exec=/usr/bin/onboard"));
            T9_CHECK(ctx, !QFileInfo(files + QStringLiteral("/bin/t9-keyboard")).exists());
            T9_CHECK_EQ(ctx, countExactLine(desktop, QStringLiteral("StartupNotify=false")), 1);
            T9_CHECK_EQ(ctx, countExactLine(desktop, QStringLiteral("Categories=Utility;")), 1);
        }

        // Icon 字段引用的名称必须能在 entries/icons 下找到同名 SVG。
        const QString iconValue = lineValue(desktop, QStringLiteral("Icon="));
        T9_CHECK(ctx, !iconValue.isEmpty());
        T9_CHECK_EQ(ctx, iconValue, kAppId + QLatin1Char('.') + component);
        T9_CHECK(ctx, QFileInfo(entriesIcons + QLatin1Char('/') + iconValue
                                + QStringLiteral(".svg")).isFile());
        T9_CHECK_EQ(ctx, countExactLine(desktop, QStringLiteral("X-Deepin-AppID=") + kAppId), 1);
        T9_CHECK_EQ(ctx, countExactLine(desktop, QStringLiteral("Type=Application")), 1);
        // StartupWMClass 必须与进程实际 WM_CLASS 精确匹配（见 linux/src/app_identity.cpp），
        // 使 dde-dock / 启动台能够把窗口与桌面图标正确关联（F-C14 / F-05）。
        const QString expectedWmClass =
            component == QStringLiteral("settings")
                ? QStringLiteral("t9-settings")
                : component == QStringLiteral("installer")
                      ? QStringLiteral("t9-installer")
                      : QStringLiteral("t9-onboard");
        T9_CHECK_EQ(ctx, countExactLine(desktop,
                                        QStringLiteral("StartupWMClass=") + expectedWmClass),
                    1);
        T9_CHECK_EQ(ctx, lineValue(desktop, QStringLiteral("StartupWMClass=")), expectedWmClass);

        // Exec 必须指向 /opt/apps/<appid>/files/bin 下的绝对路径，且目标真实可执行。
        const QString execValue = lineValue(desktop, QStringLiteral("Exec="));
        const QString absolutePrefix = QStringLiteral("/opt/apps/") + kAppId + QLatin1Char('/');
        T9_CHECK(ctx, execValue.startsWith(absolutePrefix));
        if (execValue.startsWith(absolutePrefix)) {
            const QString program = execValue.section(QLatin1Char(' '), 0, 0);
            const QString mapped = appRoot + QLatin1Char('/') + program.mid(absolutePrefix.size());
            T9_CHECK(ctx, QFileInfo(mapped).isExecutable());
            T9_CHECK_EQ(ctx, QFileInfo(mapped).canonicalFilePath(),
                        QFileInfo(binaryPath).canonicalFilePath());
        }
    }

    // 3) 重复执行幂等：仍只有三个桌面入口与三个图标，Exec 保持不变
    {
        RunResult second = runTool(stageScript, {appRoot, kAppId}, env, root);
        T9_CHECK(ctx, second.started && second.exitCode == 0);
        if (!second.started || second.exitCode != 0) {
            reportFailure("stage-apps-layout second run", second);
        }
        T9_CHECK_EQ(ctx,
                    QDir(entriesApps).entryList(QDir::Files | QDir::NoDotAndDotDot).size(), 3);
        T9_CHECK_EQ(ctx,
                    QDir(entriesIcons).entryList(QDir::Files | QDir::NoDotAndDotDot).size(), 3);
        for (const QString &component : components) {
            const QString desktopPath = entriesApps + QLatin1Char('/') + kAppId
                + QLatin1Char('.') + component + QStringLiteral(".desktop");
            const QString expectedExec = QStringLiteral("Exec=") + absoluteExecFor(component);
            T9_CHECK_EQ(ctx, countExactLine(readFile(desktopPath), expectedExec), 1);
            T9_CHECK_EQ(ctx, QFileInfo(desktopPath).permissions(), kMode0644);
        }
    }

    // 4) 非法输入失败且不产出 entries：目录名与 appid 不一致、缺少可执行文件或图标、Exec 异常
    {
        const QString wrongRoot = makeFakeAppRoot(root + QStringLiteral("/bad-id/opt/apps"),
                                                   repoRoot);
        QDir(wrongRoot + QStringLiteral("/entries")).removeRecursively();
        RunResult wrongId = runTool(stageScript, {wrongRoot, QStringLiteral("wrong.appid")},
                                    env, root);
        T9_CHECK(ctx, wrongId.started && wrongId.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(wrongRoot + QStringLiteral("/entries")).exists());

        const QString missingBinaryRoot =
            makeFakeAppRoot(root + QStringLiteral("/bad-binary/opt/apps"), repoRoot);
        QFile::remove(missingBinaryRoot + QStringLiteral("/files/bin/t9-settings"));
        RunResult missingBinary =
            runTool(stageScript, {missingBinaryRoot, kAppId}, env, root);
        T9_CHECK(ctx, missingBinary.started && missingBinary.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(missingBinaryRoot + QStringLiteral("/entries")).exists());

        const QString missingWrapperRoot =
            makeFakeAppRoot(root + QStringLiteral("/bad-wrapper/opt/apps"), repoRoot);
        QFile::remove(missingWrapperRoot + QStringLiteral("/files/bin/t9-onboard"));
        RunResult missingWrapper =
            runTool(stageScript, {missingWrapperRoot, kAppId}, env, root);
        T9_CHECK(ctx, missingWrapper.started && missingWrapper.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(missingWrapperRoot + QStringLiteral("/entries")).exists());

        const QString badExecRoot =
            makeFakeAppRoot(root + QStringLiteral("/bad-exec/opt/apps"), repoRoot);
        const QString badDesktop =
            badExecRoot + QStringLiteral("/files/share/applications/") + kAppId
            + QStringLiteral(".settings.desktop");
        QByteArray desktop = readFile(badDesktop);
        desktop.replace("Exec=t9-settings", "Exec=/usr/bin/other");
        T9_CHECK(ctx, writeFile(badDesktop, desktop, 0644));
        RunResult badExec = runTool(stageScript, {badExecRoot, kAppId}, env, root);
        T9_CHECK(ctx, badExec.started && badExec.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(badExecRoot + QStringLiteral("/entries")).exists());

        const QString badKeyboardExecRoot =
            makeFakeAppRoot(root + QStringLiteral("/bad-keyboard-exec/opt/apps"), repoRoot);
        const QString badKeyboardDesktop =
            badKeyboardExecRoot + QStringLiteral("/files/share/applications/") + kAppId
            + QStringLiteral(".keyboard.desktop");
        QByteArray keyboardDesktop = readFile(badKeyboardDesktop);
        keyboardDesktop.replace(
            QByteArrayLiteral("Exec=") + kKeyboardExec.toUtf8(),
            QByteArrayLiteral("Exec=/opt/apps/") + kAppId.toUtf8()
                + QByteArrayLiteral("/files/bin/t9-settings"));
        T9_CHECK(ctx, writeFile(badKeyboardDesktop, keyboardDesktop, 0644));
        RunResult badKeyboardExec =
            runTool(stageScript, {badKeyboardExecRoot, kAppId}, env, root);
        T9_CHECK(ctx, badKeyboardExec.started && badKeyboardExec.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(badKeyboardExecRoot + QStringLiteral("/entries")).exists());

        const QString badKeyboardSystemRoot =
            makeFakeAppRoot(root + QStringLiteral("/bad-keyboard-system/opt/apps"), repoRoot);
        const QString badKeyboardSystemDesktop =
            badKeyboardSystemRoot + QStringLiteral("/files/share/applications/") + kAppId
            + QStringLiteral(".keyboard.desktop");
        QByteArray keyboardSystemDesktop = readFile(badKeyboardSystemDesktop);
        keyboardSystemDesktop.replace(
            QByteArrayLiteral("Exec=") + kKeyboardExec.toUtf8(),
            QByteArrayLiteral("Exec=onboard --layout xiaobai-t9 --size 380x413"));
        T9_CHECK(ctx, writeFile(badKeyboardSystemDesktop, keyboardSystemDesktop, 0644));
        RunResult badKeyboardSystem =
            runTool(stageScript, {badKeyboardSystemRoot, kAppId}, env, root);
        T9_CHECK(ctx, badKeyboardSystem.started && badKeyboardSystem.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(badKeyboardSystemRoot + QStringLiteral("/entries")).exists());

        const QString missingKeyboardIconRoot =
            makeFakeAppRoot(root + QStringLiteral("/bad-keyboard-icon/opt/apps"), repoRoot);
        T9_CHECK(ctx, QFile::remove(missingKeyboardIconRoot
                                    + QStringLiteral("/files/share/icons/hicolor/scalable/apps/")
                                    + kAppId + QStringLiteral(".keyboard.svg")));
        RunResult missingKeyboardIcon =
            runTool(stageScript, {missingKeyboardIconRoot, kAppId}, env, root);
        T9_CHECK(ctx, missingKeyboardIcon.started && missingKeyboardIcon.exitCode != 0);
        T9_CHECK(ctx, !QFileInfo(missingKeyboardIconRoot + QStringLiteral("/entries")).exists());
    }

    // 5) 依赖库打包脚本：收集 Qt/DTK 等传递依赖到 files/lib，排除 glibc/动态加载器/fcitx
    {
        const QString bundleRoot = testRoot(QStringLiteral("package-bundle-deps"));
        const QString bundleAppRoot =
            makeFakeAppRoot(bundleRoot + QStringLiteral("/opt/apps"), repoRoot);
        const QByteArray elf = QByteArrayLiteral("\x7f" "ELF\x02\x01\x01")
            + QByteArray(32, '\0');
        T9_CHECK(ctx, writeFile(bundleAppRoot + QStringLiteral("/files/bin/t9-settings"), elf, 0755));
        T9_CHECK(ctx, writeFile(bundleAppRoot + QStringLiteral("/files/bin/t9-installer"), elf, 0755));
        const QString fakeLibs = bundleRoot + QStringLiteral("/fakelibs");
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libQt6Core.so.6"), "qt-core\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libdtk6widget.so.6"), "dtk-widget\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libdtk6gui.so.6"), "dtk-gui\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libstdc++.so.6"), "libstdcxx\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libc.so.6"), "glibc\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libfcitx-utils.so.0"), "fcitx\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/libQt6XcbQpa.so.6"), "qt-xcb-qpa\n", 0755));
        T9_CHECK(ctx, writeFile(fakeLibs + QStringLiteral("/ld-linux-x86-64.so.2"), "ld\n", 0755));
        const QString fakePlugins = bundleRoot + QStringLiteral("/qtplugins");
        T9_CHECK(ctx, writeFile(fakePlugins + QStringLiteral("/platforms/libqxcb.so"),
                                elf, 0755));
        const QString fakeLdd = bundleRoot + QStringLiteral("/fake-ldd");
        T9_CHECK(ctx, writeScript(fakeLdd, QStringLiteral(
            "case \"$1\" in\n"
            "  */t9-settings)\n"
            "    printf '\\tlinux-vdso.so.1 (0x00007fff)\\n'\n"
            "    printf '\\tlibQt6Core.so.6 => %1 (0x00007f)\\n'\n"
            "    printf '\\tlibc.so.6 => %2 (0x00007f)\\n'\n"
            "    printf '\\tlibfcitx-utils.so.0 => %3 (0x00007f)\\n'\n"
            "    printf '\\t%4 (0x00007f)\\n'\n"
            "    ;;\n"
            "  */t9-installer)\n"
            "    printf '\\tlibdtk6widget.so.6 => %5 (0x00007f)\\n'\n"
            "    printf '\\tlibstdc++.so.6 => %6 (0x00007f)\\n'\n"
            "    printf '\\tlibQt6Core.so.6 => %1 (0x00007f)\\n'\n"
            "    ;;\n"
            "  */libqxcb.so)\n"
            "    printf '\\tlibQt6XcbQpa.so.6 => %7 (0x00007f)\\n'\n"
            "    printf '\\tlibfcitx-core.so.0 => %3 (0x00007f)\\n'\n"
            "    ;;\n"
            "  */libchameleon.so)\n"
            "    printf '\\tlibdtk6gui.so.6 => %8 (0x00007f)\\n'\n"
            "    printf '\\tlibdtk6widget.so.6 => %5 (0x00007f)\\n'\n"
            "    ;;\n"
            "  *) exit 1 ;;\n"
            "esac\n")
            .arg(shellQuote(fakeLibs + QStringLiteral("/libQt6Core.so.6")),
                 shellQuote(fakeLibs + QStringLiteral("/libc.so.6")),
                 shellQuote(fakeLibs + QStringLiteral("/libfcitx-utils.so.0")),
                 shellQuote(fakeLibs + QStringLiteral("/ld-linux-x86-64.so.2")),
                 shellQuote(fakeLibs + QStringLiteral("/libdtk6widget.so.6")),
                 shellQuote(fakeLibs + QStringLiteral("/libstdc++.so.6")),
                 shellQuote(fakeLibs + QStringLiteral("/libQt6XcbQpa.so.6")),
                 shellQuote(fakeLibs + QStringLiteral("/libdtk6gui.so.6")))
            .toUtf8()));
        QProcessEnvironment bundleEnv = baseEnv(bundleRoot);
        bundleEnv.insert(QStringLiteral("T9_LDD"), fakeLdd);
        bundleEnv.insert(QStringLiteral("T9_QT_PLUGIN_DIR"), fakePlugins);
        RunResult bundled = runTool(bundleScript, {bundleAppRoot, kAppId}, bundleEnv, bundleRoot);
        T9_CHECK(ctx, bundled.started && bundled.exitCode == 0);
        if (bundled.exitCode != 0) {
            reportFailure("bundle-app-deps", bundled);
        }
        const QString libOut = bundleAppRoot + QStringLiteral("/files/lib/");
        T9_CHECK(ctx, readFile(libOut + QStringLiteral("libQt6Core.so.6")) == QByteArray("qt-core\n"));
        T9_CHECK(ctx, readFile(libOut + QStringLiteral("libdtk6widget.so.6")) == QByteArray("dtk-widget\n"));
        T9_CHECK(ctx, readFile(libOut + QStringLiteral("libdtk6gui.so.6")) == QByteArray("dtk-gui\n"));
        T9_CHECK(ctx, !QFileInfo::exists(libOut + QStringLiteral("libstdc++.so.6")));
        T9_CHECK(ctx, readFile(libOut + QStringLiteral("libQt6XcbQpa.so.6")) == QByteArray("qt-xcb-qpa\n"));
        T9_CHECK(ctx, !QFileInfo::exists(libOut + QStringLiteral("libc.so.6")));
        T9_CHECK(ctx, !QFileInfo::exists(libOut + QStringLiteral("ld-linux-x86-64.so.2")));
        T9_CHECK(ctx, !QFileInfo::exists(libOut + QStringLiteral("libfcitx-utils.so.0")));
        T9_CHECK(ctx, !QFileInfo::exists(libOut + QStringLiteral("libfcitx-core.so.0")));
        T9_CHECK(ctx, QFileInfo::exists(bundleAppRoot + QStringLiteral("/files/plugins/platforms/libqxcb.so")));
        T9_CHECK(ctx, QFileInfo::exists(bundleAppRoot + QStringLiteral("/files/plugins/styles/libchameleon.so")));
        T9_CHECK(ctx, readFile(bundleAppRoot + QStringLiteral("/files/plugins/styles/libchameleon.so"))
                           == readFile(vendoredDtkTheme));
        const QString qtConf =
            QString::fromUtf8(readFile(bundleAppRoot + QStringLiteral("/files/bin/qt.conf")));
        T9_CHECK_CONTAINS(ctx, qtConf, QStringLiteral("[Paths]"));
        T9_CHECK_CONTAINS(ctx, qtConf, QStringLiteral("Plugins = plugins"));
        const QString manifest =
            QString::fromUtf8(readFile(libOut + QStringLiteral("t9linux/bundled-libs.manifest")));
        T9_CHECK_CONTAINS(ctx, manifest, QStringLiteral("libQt6Core.so.6\t"));
        T9_CHECK_CONTAINS(ctx, manifest, QStringLiteral("libdtk6widget.so.6\t"));
        T9_CHECK_CONTAINS(ctx, manifest, QStringLiteral("libdtk6gui.so.6\t"));
        T9_CHECK_NOT_CONTAINS(ctx, manifest, QStringLiteral("libstdc++.so.6"));
        T9_CHECK_CONTAINS(ctx, manifest, QStringLiteral("libQt6XcbQpa.so.6\t"));
        T9_CHECK_NOT_CONTAINS(ctx, manifest, QStringLiteral("libc.so.6"));
        T9_CHECK_NOT_CONTAINS(ctx, manifest, QStringLiteral("libfcitx-utils.so.0"));
        T9_CHECK_CONTAINS(ctx, bundled.standardOutput, QStringLiteral("bundled 4 libraries"));
        RunResult bundledAgain = runTool(bundleScript, {bundleAppRoot, kAppId}, bundleEnv, bundleRoot);
        T9_CHECK(ctx, bundledAgain.started && bundledAgain.exitCode == 0);
        T9_CHECK_EQ(ctx, QDir(bundleAppRoot + QStringLiteral("/files/lib"))
                            .entryList(QStringList() << QStringLiteral("*.so.*"), QDir::Files)
                            .size(),
                    4);

        // 未解析依赖必须失败，且不做部分写入。
        const QString missingRoot = makeFakeAppRoot(
            bundleRoot + QStringLiteral("/missing/opt/apps"), repoRoot);
        T9_CHECK(ctx, writeFile(missingRoot + QStringLiteral("/files/bin/t9-settings"), elf, 0755));
        const QString fakeLddMissing = bundleRoot + QStringLiteral("/fake-ldd-missing");
        T9_CHECK(ctx, writeScript(fakeLddMissing,
            QStringLiteral("printf '\\tlibMissing.so.1 => not found\\n'\n").toUtf8()));
        QProcessEnvironment missingEnv = baseEnv(bundleRoot);
        missingEnv.insert(QStringLiteral("T9_LDD"), fakeLddMissing);
        RunResult missing = runTool(bundleScript, {missingRoot, kAppId}, missingEnv, bundleRoot);
        T9_CHECK(ctx, missing.started && missing.exitCode != 0);
        T9_CHECK_CONTAINS(ctx, missing.standardError, QStringLiteral("未解析"));
        T9_CHECK(ctx, !QFileInfo::exists(missingRoot + QStringLiteral("/files/lib/libMissing.so.1")));

        // 系统与仓库都缺少 DTK 样式插件时必须失败，避免静默打出无主题包。
        const QString missingThemeRoot = makeFakeAppRoot(
            bundleRoot + QStringLiteral("/missing-theme/opt/apps"), repoRoot);
        T9_CHECK(ctx, writeFile(missingThemeRoot + QStringLiteral("/files/bin/t9-settings"), elf, 0755));
        const QString emptyThemeDir = bundleRoot + QStringLiteral("/empty-dtk-theme");
        QDir().mkpath(emptyThemeDir);
        QProcessEnvironment missingThemeEnv = baseEnv(bundleRoot);
        missingThemeEnv.insert(QStringLiteral("T9_LDD"), fakeLdd);
        missingThemeEnv.insert(QStringLiteral("T9_QT_PLUGIN_DIR"), fakePlugins);
        missingThemeEnv.insert(QStringLiteral("T9_DTK_THEME_DIR"), emptyThemeDir);
        RunResult missingTheme = runTool(bundleScript, {missingThemeRoot, kAppId},
                                         missingThemeEnv, bundleRoot);
        T9_CHECK(ctx, missingTheme.started && missingTheme.exitCode != 0);
        T9_CHECK_CONTAINS(ctx, missingTheme.standardError, QStringLiteral("Chameleon"));
    }

    // 6) 依赖打包后的 shlibs:Depends 过滤：移除随包库所属包，保留 glibc 与未打包的 fcitx
    {
        const QString filterRoot = testRoot(QStringLiteral("package-filter-shlibdeps"));
        const QString substvars = filterRoot + QStringLiteral("/pkg.substvars");
        const QString manifest = filterRoot + QStringLiteral("/bundled-libs.manifest");
        T9_CHECK(ctx, writeFile(substvars,
            "shlibs:Depends=libc6 (>= 2.28), libqt6core6 (>= 6.8.0), "
            "libdtk6widget (>= 6.7), libstdc++6 (>= 5), libfcitx-utils0 (>= 0.9)\n"
            "misc:Depends=foo\n"));
        T9_CHECK(ctx, writeFile(manifest,
            "# Bundled runtime libraries\n"
            "libQt6Core.so.6\t/fake/libQt6Core.so.6\n"
            "libdtk6widget.so.6\t/fake/libdtk6widget.so.6\n"
            "libstdc++.so.6\t/fake/libstdc++.so.6\n"));
        const QString fakeDpkg = filterRoot + QStringLiteral("/fake-dpkg");
        T9_CHECK(ctx, writeScript(fakeDpkg, QStringLiteral(
            "case \"$2\" in\n"
            "  */libQt6Core.so.6) printf 'libqt6core6:amd64: %s\\n' \"$2\" ;;\n"
            "  */libdtk6widget.so.6) printf 'libdtk6widget:amd64: %s\\n' \"$2\" ;;\n"
            "  */libstdc++.so.6) printf 'libstdc++6:amd64: %s\\n' \"$2\" ;;\n"
            "  *) exit 1 ;;\n"
            "esac\n").toUtf8()));
        QProcessEnvironment filterEnv = baseEnv(filterRoot);
        filterEnv.insert(QStringLiteral("T9_DPKG"), fakeDpkg);
        RunResult filtered = runTool(filterScript, {substvars, manifest}, filterEnv, filterRoot);
        T9_CHECK(ctx, filtered.started && filtered.exitCode == 0);
        if (filtered.exitCode != 0) {
            reportFailure("filter-bundled-shlibdeps", filtered);
        }
        const QString filteredText = QString::fromUtf8(readFile(substvars));
        T9_CHECK_CONTAINS(ctx, filteredText, QStringLiteral("libc6 (>= 2.28)"));
        T9_CHECK_CONTAINS(ctx, filteredText, QStringLiteral("libfcitx-utils0 (>= 0.9)"));
        T9_CHECK_CONTAINS(ctx, filteredText, QStringLiteral("misc:Depends=foo"));
        T9_CHECK_NOT_CONTAINS(ctx, filteredText, QStringLiteral("libqt6core6"));
        T9_CHECK_NOT_CONTAINS(ctx, filteredText, QStringLiteral("libdtk6widget"));
        T9_CHECK_NOT_CONTAINS(ctx, filteredText, QStringLiteral("libstdc++6"));
    }

    // 7) build-deb.sh：两种依赖策略、参数校验与 dry-run 输出
    {
        const QString debRoot = testRoot(QStringLiteral("package-build-deb"));
        const QProcessEnvironment debEnv = baseEnv(debRoot);
        RunResult help = runTool(debBuildScript, {QStringLiteral("--help")}, debEnv, debRoot);
        T9_CHECK(ctx, help.started && help.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, help.standardOutput, QStringLiteral("--bundle-deps"));
        T9_CHECK_CONTAINS(ctx, help.standardOutput, QStringLiteral("--no-bundle-deps"));
        T9_CHECK_CONTAINS(ctx, help.standardOutput, QStringLiteral("KOS V10"));

        RunResult plain = runTool(debBuildScript, {QStringLiteral("--dry-run")}, debEnv, debRoot);
        T9_CHECK(ctx, plain.started && plain.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, plain.standardOutput, QStringLiteral("T9_BUNDLE_DEPS=0"));
        T9_CHECK_CONTAINS(ctx, plain.standardOutput, QStringLiteral("输出目录："));
        T9_CHECK_CONTAINS(ctx, plain.standardOutput, QStringLiteral(".deb"));

        const QString outDir = debRoot + QStringLiteral("/out");
        RunResult bundled = runTool(debBuildScript,
            {QStringLiteral("--bundle-deps"), QStringLiteral("--qt"), QStringLiteral("5"),
             QStringLiteral("--dtk"), QStringLiteral("5"), QStringLiteral("--jobs"),
             QStringLiteral("2"), QStringLiteral("--output-dir"), outDir, QStringLiteral("--dry-run")},
            debEnv, debRoot);
        T9_CHECK(ctx, bundled.started && bundled.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, bundled.standardOutput, QStringLiteral("T9_BUNDLE_DEPS=1"));
        T9_CHECK_CONTAINS(ctx, bundled.standardOutput, QStringLiteral("T9_QT_MAJOR=5"));
        T9_CHECK_CONTAINS(ctx, bundled.standardOutput, QStringLiteral("T9_DTK_MAJOR=5"));
        T9_CHECK_CONTAINS(ctx, bundled.standardOutput, QStringLiteral("DEB_BUILD_OPTIONS=parallel=2"));
        T9_CHECK_CONTAINS(ctx, bundled.standardOutput, QStringLiteral("输出目录：") + outDir);
        T9_CHECK(ctx, !QDir(outDir).exists());

        RunResult noBundle = runTool(debBuildScript,
            {QStringLiteral("--no-bundle-deps"), QStringLiteral("--dry-run")}, debEnv, debRoot);
        T9_CHECK(ctx, noBundle.started && noBundle.exitCode == 0);
        T9_CHECK_CONTAINS(ctx, noBundle.standardOutput, QStringLiteral("T9_BUNDLE_DEPS=0"));

        RunResult mismatch = runTool(debBuildScript,
            {QStringLiteral("--qt"), QStringLiteral("5"), QStringLiteral("--dtk"),
             QStringLiteral("6"), QStringLiteral("--dry-run")},
            debEnv, debRoot);
        T9_CHECK(ctx, mismatch.started && mismatch.exitCode != 0);
        T9_CHECK_CONTAINS(ctx, mismatch.standardError, QStringLiteral("必须一致"));
    }

    return finish(ctx, "tst_package_layout");
}
