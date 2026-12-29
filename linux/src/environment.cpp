// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/environment.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSysInfo>

#include <algorithm>

#include <QtGlobal>
#ifdef __linux__
#include <features.h>
#endif
#if defined(__GLIBC__)
#include <gnu/libc-version.h>
#endif

#include "t9linux/fcitx_controller.h"
#include "t9linux/process.h"
#include "t9linux/rime_deployer.h"
#include "t9linux/rime_runtime.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

namespace {

QString readTextFile(const QString &path)
{
    if (path.isEmpty()) {
        return QString();
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

QString parseKeyValue(const QString &content, const QString &key)
{
    const QStringList lines = content.split(QLatin1Char('\n'));
    const QString prefix = key + QLatin1Char('=');
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (!line.startsWith(prefix)) {
            continue;
        }
        QString value = line.mid(prefix.size()).trimmed();
        if (value.size() >= 2 && value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) {
            value = value.mid(1, value.size() - 2);
        } else if (value.size() >= 2 && value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))) {
            value = value.mid(1, value.size() - 2);
        }
        return value;
    }
    return QString();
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

QString joinConfig(const QString &base, const QString &relative)
{
    if (base.isEmpty()) {
        return QString();
    }
    return base + QLatin1Char('/') + relative;
}

void probeRime(const XdgPaths &paths,
               const QProcessEnvironment &env,
               Environment *environment)
{
    RimeRuntimeInfo &rime = environment->rime;
    const QString triple = multiarchTriple();

    QStringList libraryDirs;
    if (!triple.isEmpty()) {
        libraryDirs << QStringLiteral("/usr/lib/") + triple;
    }
    libraryDirs << QStringLiteral("/usr/lib64") << QStringLiteral("/usr/lib")
                << QStringLiteral("/usr/local/lib") << QStringLiteral("/usr/local/lib64");

    QString libraryPath;
    for (const QString &dir : libraryDirs) {
        const QString mappedDir = paths.resolveSystemPath(dir);
        const QStringList names = {QStringLiteral("librime.so.1"), QStringLiteral("librime.so")};
        for (const QString &name : names) {
            const QString candidate = mappedDir + QLatin1Char('/') + name;
            if (QFileInfo(candidate).isFile() || QFileInfo(candidate).isSymLink()) {
                if (QFileInfo(candidate).exists()) {
                    libraryPath = candidate;
                    break;
                }
            }
        }
        if (!libraryPath.isEmpty()) {
            break;
        }
    }
    if (!libraryPath.isEmpty()) {
        rime.librimeFound = true;
        rime.librimeLibraryPath = libraryPath;
        const QString canonical = QFileInfo(libraryPath).canonicalFilePath();
        const QString fileName = canonical.isEmpty() ? QFileInfo(libraryPath).fileName()
                                                     : QFileInfo(canonical).fileName();
        const QRegularExpression versionRe(
                QStringLiteral("^librime\\.so\\.([0-9][0-9A-Za-z.+~-]*)$"));
        const QRegularExpressionMatch match = versionRe.match(fileName);
        if (match.hasMatch()) {
            rime.librimeVersion = match.captured(1);
        }
    }

    QStringList pluginDirs;
    if (!triple.isEmpty()) {
        pluginDirs << QStringLiteral("/usr/lib/") + triple + QStringLiteral("/rime-plugins");
    }
    pluginDirs << QStringLiteral("/usr/lib/rime-plugins") << QStringLiteral("/usr/local/lib/rime-plugins");

    QStringList plugins;
    for (const QString &dir : pluginDirs) {
        const QString mappedDir = paths.resolveSystemPath(dir);
        QDir directory(mappedDir);
        if (!directory.exists()) {
            continue;
        }
        if (!rime.rimePluginSearchDirs.contains(mappedDir)) {
            rime.rimePluginSearchDirs.append(mappedDir);
        }
        const QStringList entries = directory.entryList(QStringList() << QStringLiteral("*.so"),
                                                        QDir::Files | QDir::NoDotAndDotDot,
                                                        QDir::Name);
        for (const QString &entry : entries) {
            QString name = entry;
            if (name.endsWith(QStringLiteral(".so"))) {
                name.chop(3);
            }
            if (name.startsWith(QStringLiteral("librime-"))) {
                name = name.mid(8);
            }
            if (!name.isEmpty() && !plugins.contains(name)) {
                plugins.append(name);
            }
        }
    }
    plugins.sort();
    rime.rimePlugins = plugins;

    rime.rimeDeployerPath = Executables::find(QStringLiteral("rime_deployer"), env);
    rime.rimeDeployerFound = !rime.rimeDeployerPath.isEmpty();

    const QStringList sharedCandidates = RimeDeployer::sharedDataDirs(paths);
    for (const QString &dir : sharedCandidates) {
        if (QFileInfo(dir).isDir()) {
            rime.rimeSharedDataDirs.append(dir);
        }
    }
    for (const QString &dir : rime.rimeSharedDataDirs) {
        if (QFileInfo(dir + QStringLiteral("/default.yaml")).isFile()) {
            rime.rimeSharedDefaultFound = true;
            break;
        }
    }
}

FcitxInfo probeFcitx(FcitxFramework framework,
                     const XdgPaths &paths,
                     const QProcessEnvironment &env,
                     bool detectRunning)
{
    FcitxInfo info;
    const QString daemonName = framework == FcitxFramework::Fcitx5 ? QStringLiteral("fcitx5")
                                                                    : QStringLiteral("fcitx");
    const QString remoteName = framework == FcitxFramework::Fcitx5 ? QStringLiteral("fcitx5-remote")
                                                                    : QStringLiteral("fcitx-remote");
    info.binaryPath = Executables::find(daemonName, env);
    info.remotePath = Executables::find(remoteName, env);

    const QString configBase = paths.fcitxConfigDir(framework);
    const QStringList dataDirs = paths.dataDirs();
    if (framework == FcitxFramework::Fcitx5) {
        info.addonConfigPath = joinConfig(configBase, QStringLiteral("conf/rime.conf"));
        QString addonConf;
        QString inputMethodConf;
        for (const QString &dir : dataDirs) {
            if (addonConf.isEmpty()) {
                const QString candidate = dir + QStringLiteral("/fcitx5/addon/rime.conf");
                if (QFileInfo(candidate).isFile()) {
                    addonConf = candidate;
                }
            }
            if (inputMethodConf.isEmpty()) {
                const QString candidate = dir + QStringLiteral("/fcitx5/inputmethod/rime.conf");
                if (QFileInfo(candidate).isFile()) {
                    inputMethodConf = candidate;
                }
            }
        }
        info.rimeAddonAvailable = !addonConf.isEmpty() && !inputMethodConf.isEmpty();
        if (info.rimeAddonAvailable) {
            info.addonDetail = addonConf;
        } else if (addonConf.isEmpty()) {
            info.addonDetail = QStringLiteral("缺少 fcitx5/addon/rime.conf（fcitx5-rime）");
        } else {
            info.addonDetail = QStringLiteral("缺少 fcitx5/inputmethod/rime.conf（fcitx5-rime）");
        }
    } else {
        QString addonConf;
        for (const QString &dir : dataDirs) {
            const QString candidate = dir + QStringLiteral("/fcitx/addon/fcitx-rime.conf");
            if (QFileInfo(candidate).isFile()) {
                addonConf = candidate;
                break;
            }
        }
        info.rimeAddonAvailable = !addonConf.isEmpty();
        info.addonDetail = info.rimeAddonAvailable
                ? addonConf
                : QStringLiteral("缺少 fcitx/addon/fcitx-rime.conf（fcitx-rime）");
    }

    info.installed = !info.binaryPath.isEmpty();
    if (detectRunning && !info.remotePath.isEmpty()) {
        const FcitxController controller(framework, paths);
        info.running = controller.isRunning(nullptr, 2000);
    }
    return info;
}

} // namespace

QStringList Environment::issues() const
{
    QStringList list;
    if (activeFramework == FcitxFramework::Unknown) {
        list.append(isUosEnvironment(*this) ? QStringLiteral("未检测到 fcitx4 输入法框架")
                                            : QStringLiteral("未检测到 fcitx4 或 fcitx5 输入法框架"));
    } else {
        const FcitxInfo &active = activeFramework == FcitxFramework::Fcitx5 ? fcitx5 : fcitx4;
        if (!active.installed) {
            list.append(QStringLiteral("未找到 %1 可执行文件").arg(fcitxFrameworkDisplayName(activeFramework)));
        }
        if (!active.rimeAddonAvailable) {
            list.append(QStringLiteral("%1 的 Rime 输入法插件不可用：%2")
                                .arg(fcitxFrameworkDisplayName(activeFramework), active.addonDetail));
        }
    }
    if (rime.rimeSharedDataDirs.isEmpty()) {
        list.append(QStringLiteral("未找到 Rime 共享数据目录（/usr/share/rime-data）"));
    } else if (!rime.rimeSharedDefaultFound) {
        list.append(QStringLiteral("Rime 共享数据目录缺少 default.yaml"));
    }
    if (!rime.librimeFound) {
        list.append(QStringLiteral("未找到 librime 运行库（librime1）"));
    }
    if (activeFramework == FcitxFramework::Fcitx4 && !rime.rimeLuaReady) {
        list.append(QStringLiteral("当前 fcitx4 的 librime 缺少 Lua 插件，且尚未部署随包 Rime Lua 运行库；"
                                   "T9 方案的选词记忆、emoji 与编码显示将不可用（可重新启动 t9-onboard 或运行安装器修复）"));
    }
    if (!rime.rimeDeployerFound) {
        list.append(QStringLiteral("未找到 rime_deployer（librime-bin）"));
    }
    if (!onboard.installed) {
        list.append(QStringLiteral("未检测到 onboard 虚拟键盘"));
    }
    if (isUosEnvironment(*this)) {
        if (!systemPackageInstallerFound) {
            list.append(QStringLiteral("未找到系统软件包安装器（deepin-deb-installer），无法提供图形化依赖安装"));
        }
    } else if (!pkexecFound) {
        list.append(QStringLiteral("未找到 pkexec，无法提供图形化依赖安装"));
    }
    return list;
}

QString Environment::summary() const
{
    QStringList lines;
    lines << QStringLiteral("系统：%1 %2（内核 %3，架构 %4，glibc %5）")
                 .arg(osPrettyName.isEmpty() ? QStringLiteral("未知") : osPrettyName,
                      osVersionId,
                      kernelVersion.isEmpty() ? QStringLiteral("未知") : kernelVersion,
                      architecture.isEmpty() ? QStringLiteral("未知") : architecture,
                      glibcVersion.isEmpty() ? QStringLiteral("未知") : glibcVersion);
    lines << QStringLiteral("工具链：%1").arg(buildSummary());
    lines << QStringLiteral("输入法框架：%1%2")
                 .arg(fcitxFrameworkDisplayName(activeFramework),
                      activeFramework == FcitxFramework::Unknown
                              ? QString()
                              : (activeFramework == FcitxFramework::Fcitx5
                                         ? (fcitx5.running ? QStringLiteral("（运行中）") : QStringLiteral("（未运行）"))
                                         : (fcitx4.running ? QStringLiteral("（运行中）") : QStringLiteral("（未运行）"))));
    if (activeFramework != FcitxFramework::Unknown) {
        const FcitxInfo &active = activeFramework == FcitxFramework::Fcitx5 ? fcitx5 : fcitx4;
        lines << QStringLiteral("Rime 插件：%1（%2）")
                     .arg(active.rimeAddonAvailable ? QStringLiteral("可用") : QStringLiteral("不可用"),
                          active.addonDetail);
    }
    lines << QStringLiteral("librime：%1%2")
                 .arg(rime.librimeFound ? rime.librimeLibraryPath : QStringLiteral("未找到"),
                      rime.librimeVersion.isEmpty() ? QString() : QStringLiteral("（版本 %1）").arg(rime.librimeVersion));
    lines << QStringLiteral("librime 插件：%1")
                 .arg(rime.rimePlugins.isEmpty() ? QStringLiteral("无") : rime.rimePlugins.join(QStringLiteral("、")));
    lines << QStringLiteral("Rime Lua 运行库：%1（随包：%2；用户目录：%3；Lua 就绪：%4）")
                 .arg(rime.runtimeDeployed ? QStringLiteral("已部署")
                                           : (rime.runtimeValid ? QStringLiteral("未部署") : QStringLiteral("不可用")),
                      rime.runtimeBundled ? (rime.runtimeValid
                                                     ? rime.runtimeDirectory + QStringLiteral("（版本 %1）").arg(rime.runtimeVersion)
                                                     : rime.runtimeDirectory + QStringLiteral("（") + rime.runtimeDetail + QStringLiteral("）"))
                                          : QStringLiteral("未找到"),
                      rime.runtimeUserLibDir.isEmpty() ? QStringLiteral("无") : rime.runtimeUserLibDir,
                      rime.rimeLuaReady ? QStringLiteral("是") : QStringLiteral("否"));
    lines << QStringLiteral("rime_deployer：%1")
                 .arg(rime.rimeDeployerFound ? rime.rimeDeployerPath : QStringLiteral("未找到"));
    lines << QStringLiteral("Rime 共享数据：%1")
                 .arg(rime.rimeSharedDataDirs.isEmpty() ? QStringLiteral("未找到")
                                                        : rime.rimeSharedDataDirs.join(QStringLiteral("、")));
    lines << QStringLiteral("onboard：%1（布局：%2）")
                 .arg(onboard.installed ? onboard.binaryPath : QStringLiteral("未安装"),
                      onboard.layouts.isEmpty() ? QStringLiteral("无") : onboard.layouts.join(QStringLiteral("、")));
    if (isUosEnvironment(*this)) {
        lines << QStringLiteral("依赖安装入口：%1（apt download 到临时目录 + 系统软件包安装器）；下载工具：%2")
                     .arg(systemPackageInstallerFound ? systemPackageInstallerPath
                                                      : QStringLiteral("deepin-deb-installer 不可用"),
                          packageManagerPath.isEmpty() ? QStringLiteral("未找到")
                                                       : packageManagerName + QStringLiteral("（")
                                                             + packageManagerPath + QStringLiteral("）"));
    } else {
        lines << QStringLiteral("依赖安装入口：%1；包管理器：%2")
                     .arg(pkexecFound ? pkexecPath : QStringLiteral("pkexec 不可用"),
                          packageManagerName.isEmpty() || packageManagerPath.isEmpty()
                                  ? QStringLiteral("未找到")
                                  : packageManagerName + QStringLiteral("（") + packageManagerPath + QStringLiteral("）"));
    }
    if (!sysroot.isEmpty()) {
        lines << QStringLiteral("系统根前缀（T9_SYSROOT）：%1").arg(sysroot);
    }
    const QStringList issueList = issues();
    if (!issueList.isEmpty()) {
        lines << QStringLiteral("提醒：");
        for (const QString &issue : issueList) {
            lines << QStringLiteral("  - ") + issue;
        }
    }
    return lines.join(QLatin1Char('\n'));
}

Environment EnvironmentProbe::detect(const ProbeOptions &options)
{
    const QProcessEnvironment &env = options.environment;
    const XdgPaths paths(env);
    Environment result;
    result.sysroot = paths.systemRoot();

    QString osRelease = readTextFile(paths.resolveSystemPath(QStringLiteral("/etc/os-release")));
    if (osRelease.isEmpty()) {
        osRelease = readTextFile(paths.resolveSystemPath(QStringLiteral("/usr/lib/os-release")));
    }
    if (!osRelease.isEmpty()) {
        result.osPrettyName = parseKeyValue(osRelease, QStringLiteral("PRETTY_NAME"));
        result.osId = parseKeyValue(osRelease, QStringLiteral("ID"));
        result.osVersionId = parseKeyValue(osRelease, QStringLiteral("VERSION_ID"));
    }
    result.kernelVersion = QSysInfo::kernelVersion();
    result.architecture = QSysInfo::currentCpuArchitecture();
#if defined(__GLIBC__)
    result.glibcVersion = QString::fromLatin1(gnu_get_libc_version());
#endif

    result.qtMajor = T9_QT_MAJOR;
    result.qtRuntimeVersion = QString::fromLatin1(qVersion());
    result.dtkMajor = T9_DTK_MAJOR;
    result.dtkVersion = QString::fromLatin1(T9_DTK_VERSION);

    probeRime(paths, env, &result);
    const QString appDir = !options.appDir.isEmpty()
            ? options.appDir
            : (QCoreApplication::instance() ? QCoreApplication::applicationDirPath() : QString());
    const RimeRuntimeBundle bundle = RimeRuntime::resolveBundle(appDir, QString(), paths.systemRoot());
    result.rime.runtimeBundled = bundle.present;
    result.rime.runtimeValid = bundle.valid;
    result.rime.runtimeVersion = bundle.version;
    result.rime.runtimeDirectory = bundle.directory;
    result.rime.runtimeDetail = bundle.valid ? QString() : bundle.detail;
    result.rime.runtimeUserLibDir = RimeRuntime::userLibDir(paths);
    result.rime.runtimeMarkerPath = RimeRuntime::markerPath(paths);
    if (bundle.valid) {
        QString deployDetail;
        result.rime.runtimeDeployed = RimeRuntime::isDeployed(paths, bundle, &deployDetail);
    }
    result.fcitx5 = probeFcitx(FcitxFramework::Fcitx5, paths, env, options.detectRunning);
    result.fcitx4 = probeFcitx(FcitxFramework::Fcitx4, paths, env, options.detectRunning);

    const auto frameworkAvailable = [&result](FcitxFramework framework) -> bool {
        if (framework == FcitxFramework::Fcitx5) {
            return result.fcitx5.installed || result.fcitx5.rimeAddonAvailable;
        }
        if (framework == FcitxFramework::Fcitx4) {
            return result.fcitx4.installed || result.fcitx4.rimeAddonAvailable;
        }
        return false;
    };

    FcitxFramework selected = FcitxFramework::Unknown;
    if (isUosEnvironment(result) || isKylinV10Environment(result)) {
        // UOS V20 / KOS V10 自带 fcitx4：运行期只使用 fcitx4，即使 fcitx5 同时存在也不自动选择。
        if (frameworkAvailable(FcitxFramework::Fcitx4)) {
            selected = FcitxFramework::Fcitx4;
        }
    } else if (options.preferredFramework != FcitxFramework::Unknown
               && frameworkAvailable(options.preferredFramework)) {
        selected = options.preferredFramework;
    } else if (frameworkAvailable(FcitxFramework::Fcitx5)) {
        selected = FcitxFramework::Fcitx5;
    } else if (frameworkAvailable(FcitxFramework::Fcitx4)) {
        selected = FcitxFramework::Fcitx4;
    }
    result.activeFramework = selected;
    result.rime.rimeLuaReady = result.rime.rimePlugins.contains(QStringLiteral("lua"))
            || (selected == FcitxFramework::Fcitx4 && result.rime.runtimeDeployed);

    const QString onboardBinary = Executables::find(QStringLiteral("onboard"), env);
    result.onboard.installed = !onboardBinary.isEmpty();
    result.onboard.binaryPath = onboardBinary;
    QStringList layoutDirs;
    layoutDirs.append(paths.dataDir(QStringLiteral("onboard")) + QStringLiteral("/layouts"));
    layoutDirs.append(paths.onboardLayoutDirs());
    for (const QString &dir : layoutDirs) {
        QDir directory(dir);
        if (!directory.exists()) {
            continue;
        }
        if (result.onboard.layoutsDir.isEmpty()) {
            result.onboard.layoutsDir = dir;
        }
        const QStringList entries = directory.entryList(QStringList() << QStringLiteral("*.onboard"),
                                                        QDir::Files | QDir::NoDotAndDotDot,
                                                        QDir::Name);
        for (const QString &entry : entries) {
            QString name = entry;
            if (name.endsWith(QStringLiteral(".onboard"))) {
                name.chop(8);
            }
            if (!name.isEmpty() && !result.onboard.layouts.contains(name)) {
                result.onboard.layouts.append(name);
            }
        }
    }
    result.onboard.settingsToolPath = Executables::find(QStringLiteral("gsettings"), env);

    result.pkexecPath = Executables::find(QStringLiteral("pkexec"), env);
    result.pkexecFound = !result.pkexecPath.isEmpty();
    result.systemPackageInstallerPath = Executables::find(QStringLiteral("deepin-deb-installer"), env);
    result.systemPackageInstallerFound = !result.systemPackageInstallerPath.isEmpty();
    if (!result.systemPackageInstallerFound) {
        result.systemPackageInstallerPath = Executables::find(QStringLiteral("dde-deb-installer"), env);
        result.systemPackageInstallerFound = !result.systemPackageInstallerPath.isEmpty();
    }
    const QStringList managers = {QStringLiteral("apt-get"), QStringLiteral("apt"),
                                  QStringLiteral("dnf"), QStringLiteral("yum")};
    for (const QString &manager : managers) {
        const QString found = Executables::find(manager, env);
        if (!found.isEmpty()) {
            result.packageManagerName = manager;
            result.packageManagerPath = found;
            break;
        }
    }
    return result;
}

bool isUosEnvironment(const Environment &environment)
{
    if (!environment.osId.trimmed().isEmpty()) {
        return environment.osId.trimmed().compare(QStringLiteral("uos"), Qt::CaseInsensitive) == 0;
    }
    return environment.osPrettyName.contains(QStringLiteral("uos"), Qt::CaseInsensitive);
}

bool isKylinV10Environment(const Environment &environment)
{
    const QString id = environment.osId.trimmed().toLower();
    const QString pretty = environment.osPrettyName.toLower();
    const bool kylin = id == QLatin1String("kylin")
            || (id.isEmpty() && pretty.contains(QLatin1String("kylin")))
            || pretty.contains(QLatin1String("kylin"));
    if (!kylin) {
        return false;
    }
    const QString version = environment.osVersionId.trimmed().toLower();
    if (!version.isEmpty()) {
        return version == QLatin1String("v10") || version == QLatin1String("10");
    }
    return pretty.contains(QLatin1String("v10"));
}

} // namespace t9
