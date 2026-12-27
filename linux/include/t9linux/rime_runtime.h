// SPDX-License-Identifier: GPL-3.0-or-later
// 随包 Rime Lua 运行库：校验、部署到当前用户 fcitx4 库目录与运行期自检。
//
// 背景：UOS 20 等系统的 fcitx4 使用不带 Lua 插件的 librime，T9 方案依赖
// rime.lua 中的 lua_translator / lua_filter。本模块只操作当前用户的
// $XDG_CONFIG_HOME/fcitx/lib 与 $XDG_DATA_HOME/t9linux/rime-lua，
// 绝不修改 /usr/share/fcitx 或 /usr/share/rime-data 等系统目录。
#pragma once

#include <QString>
#include <QStringList>

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

/// 随包运行库中的单个文件（来自 manifest.json）。
struct RimeRuntimeFile {
    QString name;      // 文件名（不含目录，例如 fcitx-rime.so）
    qint64 size = 0;
    QString sha256;    // 小写十六进制
};

/// 随包运行库清单及其校验结果。
struct RimeRuntimeBundle {
    QString directory;       // 随包目录
    bool present = false;    // manifest.json 是否存在
    bool valid = false;      // 清单与所有文件校验是否通过
    QString version;         // 运行库版本（manifest.version）
    QString librimeVersion;
    QString luaVersion;
    QString fcitxRimeVersion;
    QString detail;          // 校验失败原因（中文、可直接展示）
    QList<RimeRuntimeFile> files;
};

/// 部署/自检结果。
struct RimeRuntimeResult {
    bool ok = false;
    bool changed = false;   // 是否写入/替换了文件
    bool skipped = false;   // 未执行部署（例如非 fcitx4 或缺少随包运行库）
    QString error;          // ok=false 时的明确原因
    QStringList warnings;   // 非致命告警
    QStringList changedPaths;
    QString markerPath;
};

/// Rime Lua 运行库管理器（纯函数式，无全局状态）。
class RimeRuntime {
public:
    static constexpr const char *kBundleDirName = "rime-lua";
    static constexpr const char *kManifestName = "manifest.json";
    static constexpr const char *kTransactionLabel = "t9-rime-lua";

    /// 检查随包目录：manifest.json 格式、允许的文件集合、大小与 SHA-256。
    /// 随包目录内的 librime.so.1 允许为指向目录内 librime.so.1.<ver> 的符号链接；
    /// 目标用户目录永远写入普通文件、拒绝符号链接。
    static RimeRuntimeBundle inspectBundle(const QString &directory);

    /// 按应用目录解析随包运行库位置。
    /// 查找顺序：显式 overrideDirectory > 编译期 T9_BUNDLED_RIME_RUNTIME_DIR >
    /// <appDir>/../<multiarch lib>/t9linux/rime-lua > <appDir>/../lib/t9linux/rime-lua >
    /// <appDir>/../lib64/t9linux/rime-lua > <appDir>/../share/t9linux/rime-lua。
    static RimeRuntimeBundle resolveBundle(const QString &appDir,
                                          const QString &overrideDirectory = QString(),
                                          const QString &systemRoot = QString());

    /// 运行库仅面向 fcitx4（fcitx5 使用系统自带 librime 插件栈）。
    static bool supportsFramework(FcitxFramework framework);
    static QString userLibDir(const XdgPaths &paths);
    static QString markerPath(const XdgPaths &paths);
    static QString bundleInstallDir(const XdgPaths &paths);
    static QStringList targetPaths(const XdgPaths &paths, const RimeRuntimeBundle &bundle);

    /// 检查当前用户目录中是否已完整部署指定随包版本（文件哈希一致 + 标记记录一致）。
    static bool isDeployed(const XdgPaths &paths, const RimeRuntimeBundle &bundle, QString *detail = nullptr);

    /// 部署/更新随包运行库到当前用户目录：
    /// - 只写 $XDG_CONFIG_HOME/fcitx/lib 与标记文件，经 FileTransaction 原子提交，失败回滚；
    /// - 目标为符号链接或非普通文件、或已有文件既非本程序部署也非相同内容且未 force 时拒绝覆盖；
    /// - 全部已是最新时不做任何写入。
    static RimeRuntimeResult deployBundled(const XdgPaths &paths,
                                           const RimeRuntimeBundle &bundle,
                                           bool force = false);

    /// 运行期入口：非 fcitx4 跳过；找不到随包目录给出告警并安全跳过（不阻断启动）；
    /// 随包损坏/目标冲突返回 ok=false 与明确 error。
    static RimeRuntimeResult ensureInstalled(const XdgPaths &paths,
                                             FcitxFramework framework,
                                             const QString &appDir = QString(),
                                             const QString &overrideDirectory = QString(),
                                             bool force = false,
                                             const QString &systemRoot = QString());
};

} // namespace t9
