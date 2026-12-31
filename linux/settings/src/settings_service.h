// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心业务层：读取/写入 T9 设置、Rime 部署、fcitx 重载、Onboard 启动与运行期修复。
//
// 边界（见 docs/control-center.md）：控制中心只负责日常使用与个性化；
// 依赖安装、方案/Onboard 文件安装升级、方案启用、事务回滚/卸载属于部署安装器
// （t9-installer）职责，这里只提供“打开部署安装器”跳转入口。
#pragma once

#include <QCoreApplication>
#include <QString>
#include <QStringList>

#include "diagnostics.h"
#include "quick_phrase_store.h"
#include "settings_store.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

struct OperationResult {
    bool ok = false;
    QString title;
    QString detail;
    QStringList warnings;
};

struct ApplySettingsResult {
    bool ok = false;
    bool changed = false;
    bool deployed = false;
    bool reloaded = false;
    bool rimeChanged = false;
    QString title;
    QString detail;
    QStringList warnings;
    QStringList changedPaths;
    T9Settings settings;
};

/// 统一封装控制中心需要的写操作。所有写入仅发生在用户 XDG 目录；
/// 部署/重载/启动命令通过公共核心库执行，失败时如实返回，不吞错。
class SettingsService {
    Q_DECLARE_TR_FUNCTIONS(SettingsService)

public:
    SettingsService(const XdgPaths &paths, const Environment &environment);

    FcitxFramework framework() const { return environment_.activeFramework; }
    bool isSupported() const { return environment_.activeFramework != FcitxFramework::Unknown; }
    const XdgPaths &paths() const { return paths_; }

    SettingsLoadResult loadSettings() const;

    /// 保存全部 T9 设置（经 FileTransaction），再按需部署 Rime 与重载 fcitx。
    /// 仅修改 bmzs.txt 时不需要重新部署（t9_code_comment.lua 每次调用直接读取该文件）。
    ApplySettingsResult applySettings(const T9Settings &settings, bool deploy = true, bool reload = true);

    /// 保存快捷短语词库（dicts/xiaobai_quick_phrase.dict.yaml），再按需部署 Rime 与重载 fcitx。
    ApplySettingsResult applyQuickPhrases(const QuickPhrases &phrases, bool deploy = true, bool reload = true);

    /// 仅移除本项目写入的受管 patch 键与 bmzs.txt，保留用户其他补丁内容。
    ApplySettingsResult resetDefaults(bool deploy = true, bool reload = true);

    OperationResult deployRime();
    OperationResult reloadFcitx();
    OperationResult startFcitx();
    OperationResult activateRime();
    OperationResult startOnboard();
    /// 通过用户级 gsettings（org.onboard layout）把 xiaobai-t9 设为 Onboard 默认布局；
    /// 不直接修改系统配置，也不向运行中的 Onboard 注入按键或事件。
    OperationResult setOnboardDefaultLayout();

    /// 启动部署安装器（t9-installer）：安装级缺失/损坏统一由安装器处理。
    OperationResult openInstaller();

    /// 执行 Diagnostics 报告中的修复动作。
    OperationResult repair(const QString &action);
    OperationResult installRimeRuntime();

private:
    OperationResult runDeploy();
    OperationResult runReload();
    bool fcitxRunningNow(QString *error);
    /// fcitx4 部署策略：先停守护进程、再部署 Rime、最后启动；失败时尽力恢复。
    OperationResult runDeployFcitx4Safely();
    void finishAfterWrite(ApplySettingsResult *result, bool rimeChanged, bool deployRequested,
                          bool reloadRequested, QStringList *parts);

    XdgPaths paths_;
    Environment environment_;
};

} // namespace t9
