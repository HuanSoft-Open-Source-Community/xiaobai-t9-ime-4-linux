// SPDX-License-Identifier: GPL-3.0-or-later
// 一键部署安装服务：把 scheme/ 方案文件事务式安装到 fcitx 用户目录并启用方案。
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "t9linux/environment.h"
#include "t9linux/fcitx_controller.h"
#include "t9linux/process.h"
#include "t9linux/rime_deployer.h"
#include "t9linux/rime_patch.h"
#include "t9linux/rime_runtime.h"
#include "t9linux/transaction.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

struct InstallRequest {
    QString sourceRimeDir;                  // 必填：scheme/ 方案文件源目录（含 manifest.json）
    FcitxFramework framework = FcitxFramework::Unknown; // 必填（Unknown 时尝试自动探测）
    bool enableSchema = true;               // 合并 default.custom.yaml 启用方案
    bool configureFcitx = true;             // 在 fcitx profile 中启用 rime 并设为默认
    bool deployRime = true;                 // 调用 rime_deployer --build
    bool reloadFcitx = true;                // 部署后若 fcitx 运行中则重载
    bool force = true;                      // 默认允许覆盖更新（事务先备份原文件）
    bool installOnboard = false;            // 安装 onboard T9 用户布局（xiaobai-t9.onboard + xiaobai-t9.svg）
    QString onboardResourceDir;             // onboard 布局资源源目录（installOnboard 时必填）
    bool installRimeRuntime = true;         // fcitx4：部署随包 Rime Lua 运行库到用户库目录
    QString rimeRuntimeDir;                 // 随包 Rime Lua 运行库目录（留空则从环境探测结果/应用目录解析）
    QList<RimePatchEntry> extraPatches;     // 额外写入 patch 的项（可选）
    QString deployerPath;                   // 可选：显式 rime_deployer
    int deployTimeoutMs = 180000;
    int reloadTimeoutMs = 5000;
};

struct InstallResult {
    bool ok = false;
    bool rolledBack = false;
    bool reloaded = false;
    bool deployed = false;
    QString error;
    QStringList warnings;
    QStringList plan;
    QString transactionId;
    QString frameworkId;
    QString rimeUserDir;
    QString profilePath;
    QString sharedDataDir;
    RimeDeployResult deploy;
    ProcessResult reloadProcess;
    QStringList writtenPaths;
    QStringList onboardTargets;             // 已安装的 onboard 用户布局目标文件
    bool rimeRuntimeDeployed = false;       // 随包 Rime Lua 运行库部署成功（或已是最新）
    bool rimeRuntimeChanged = false;        // 本次是否实际写入/替换了运行库文件
    QStringList rimeRuntimeTargets;         // 运行库目标文件
};

struct UninstallResult {
    bool ok = false;
    bool reloaded = false;
    bool redeployed = false;
    QString error;
    QString transactionId;
    int transactionsRestored = 0;
    QStringList restoredPaths;
    QStringList warnings;
};

class InstallService {
public:
    explicit InstallService(const XdgPaths &paths = XdgPaths());

    /// 事务标签，用于 list/restoreLatest/restoreAll 过滤。
    static QString transactionLabel() { return QStringLiteral("t9linux-install"); }

    /// 由环境探测结果补全请求（框架、rime_deployer）。
    static InstallRequest populateRequest(InstallRequest request, const Environment &environment);

    /// 只做校验与计划生成，不写入任何文件。
    bool preflight(const InstallRequest &request,
                   QStringList *plan = nullptr,
                   QString *error = nullptr) const;

    InstallResult install(const InstallRequest &request) const;
    InstallResult installWithRunner(const InstallRequest &request, const ProcessRunner &runner) const;

    /// 卸载：恢复最近一次（或指定）安装事务；可选重载 fcitx 与重新部署 Rime（失败仅告警）。
    UninstallResult uninstall(const QString &transactionId = QString(),
                              bool reloadFcitx = true,
                              bool redeployRime = true) const;

private:
    struct ActiveFramework {
        FcitxFramework framework = FcitxFramework::Unknown;
        FcitxController controller;
    };

    XdgPaths paths_;
};

} // namespace t9
