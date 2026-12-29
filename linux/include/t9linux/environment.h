// SPDX-License-Identifier: GPL-3.0-or-later
// 运行环境探测：Qt/DTK、librime 及插件、fcitx4/fcitx5、rime_deployer、onboard、pkexec。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "t9linux/framework.h"
#include "t9linux/version.h"

namespace t9 {

struct RimeRuntimeInfo {
    bool librimeFound = false;
    QString librimeLibraryPath;
    QString librimeVersion;
    QStringList rimePlugins;        // 发现的内置插件名，例如 lua / octagram / charcode
    QStringList rimePluginSearchDirs;
    bool rimeDeployerFound = false;
    QString rimeDeployerPath;
    QStringList rimeSharedDataDirs; // 实际存在的共享数据目录
    bool rimeSharedDefaultFound = false;

    // 随包 Rime Lua 运行库（fcitx4）与 Lua 就绪状态
    bool runtimeBundled = false;     // 找到随包运行库目录与 manifest.json
    bool runtimeValid = false;       // manifest 与文件校验通过
    bool runtimeDeployed = false;    // 当前用户 fcitx4 库目录已部署同版本运行库
    bool rimeLuaReady = false;       // 系统 librime 带 lua 插件，或 fcitx4 已部署随包运行库
    QString runtimeVersion;
    QString runtimeDirectory;
    QString runtimeDetail;
    QString runtimeUserLibDir;
    QString runtimeMarkerPath;
};

struct FcitxInfo {
    bool installed = false;
    bool running = false;
    bool rimeAddonAvailable = false;
    QString binaryPath;
    QString remotePath;
    QString addonConfigPath;
    QString addonDetail;
};

struct OnboardInfo {
    bool installed = false;
    QString binaryPath;
    QString layoutsDir;
    QStringList layouts;
    QString settingsToolPath;
};

struct Environment {
    QString osPrettyName;
    QString osId;
    QString osVersionId;
    QString kernelVersion;
    QString architecture;
    QString glibcVersion;

    int qtMajor = T9_QT_MAJOR;
    QString qtRuntimeVersion;
    int dtkMajor = T9_DTK_MAJOR;
    QString dtkVersion;

    RimeRuntimeInfo rime;
    FcitxInfo fcitx4;
    FcitxInfo fcitx5;
    FcitxFramework activeFramework = FcitxFramework::Unknown;

    OnboardInfo onboard;

    QString pkexecPath;
    bool pkexecFound = false;
    /// UOS 等环境使用的系统软件包安装器（deepin-deb-installer）。
    QString systemPackageInstallerPath;
    bool systemPackageInstallerFound = false;
    QString packageManagerPath;
    QString packageManagerName;

    QString sysroot;

    /// 缺失项或需要提醒用户的事项（中文、可直接展示）。
    QStringList issues() const;
    /// 多行诊断摘要。
    QString summary() const;
};

/// 是否为 UOS：优先按 /etc/os-release 的 ID=uos 判断，缺失 ID 时回退到 PRETTY_NAME 包含 UOS。
bool isUosEnvironment(const Environment &environment);

/// 是否为银河麒麟 KOS V10 系列（Ubuntu 20.04 基线，fcitx4/Rime 包名与 UOS 20 近似）：
/// ID=kylin（或 PRETTY_NAME 含 Kylin）且 VERSION_ID 为 v10/10。
bool isKylinV10Environment(const Environment &environment);

struct ProbeOptions {
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    /// 是否允许执行只读探测命令（如 fcitx5-remote --check）。测试可关闭。
    bool detectRunning = true;
    /// 指定优先框架（即使同时检测到多个，也优先选择它；未安装时仍回退自动选择）。
    FcitxFramework preferredFramework = FcitxFramework::Unknown;
    /// 应用可执行文件所在目录（用于解析随包 Rime Lua 运行库等应用资源；留空则用编译期路径）。
    QString appDir;
};

class EnvironmentProbe {
public:
    static Environment detect(const ProbeOptions &options = ProbeOptions());
};

} // namespace t9
