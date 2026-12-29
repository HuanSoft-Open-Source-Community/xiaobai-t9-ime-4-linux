// SPDX-License-Identifier: GPL-3.0-or-later
// 皮肤核心库：预设物化、主题发现、事务化应用/编辑/删除/重置、导入导出、外部变更检测与重载。
//
// 设计依据 docs/control-center.md，同时适配两套基线：
//  - fcitx5：$XDG_DATA_HOME/fcitx5/themes/<id>/{theme.conf,*.png} 与
//    $XDG_CONFIG_HOME/fcitx5/conf/classicui.conf 的 Theme/DarkTheme/UseDarkTheme；
//  - fcitx4：$XDG_CONFIG_HOME/fcitx/skin/<id>/{theme.conf,fcitx_skin.conf,*.png} 与
//    $XDG_CONFIG_HOME/fcitx/conf/fcitx-classic-ui.config 的 [ClassicUI] SkinType；
//  - 状态/基线/备份/暂存位于主题库根下 .xiaobai-t9/{state.json,baselines,backups,staging}；
//  - 所有写入仅用户 XDG，键级 INI 修补保留注释与其他键；
//  - 外部/系统主题只读，可复制为受管主题，不可原地改写或删除；
//  - 重载 fcitx5 走 D-Bus ReloadAddonConfig("classicui")，fcitx4 走 D-Bus ReloadAddonConfig("ui")。
#pragma once

#include "skin_theme.h"

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

#include <QCoreApplication>
#include <QImage>
#include <QList>
#include <QStringList>

#include <array>
#include <functional>

namespace t9 {

/// 重载尝试结果。
enum class SkinReloadStatus {
    NotAttempted, ///< 本次操作未请求重载
    Reloaded,     ///< fcitx5 已确认重载
    Skipped,      ///< 无可用会话总线，明确跳过（不算成功）
    Unverified,   ///< 会话总线存在但无法确认 fcitx5 已重载（如服务未运行/超时）
    Failed,       ///< 重载调用返回错误
};

struct SkinReloadResult {
    SkinReloadStatus status = SkinReloadStatus::NotAttempted;
    QString detail;
    /// 仅 Reloaded 才表示已确认生效；其余状态都不能向用户宣称成功。
    bool verified() const { return status == SkinReloadStatus::Reloaded; }
};

/// 测试/集成可注入的重载处理函数。
using SkinReloadHandler = std::function<SkinReloadResult()>;

/// 一次写操作的统一结果。用户可见文案可由 UI 用 tr() 包装，本结构提供中文细节与机器可判状态。
struct SkinOperationResult {
    bool ok = false;
    QString error;         ///< ok=false 时的原因（含冲突说明）
    bool conflict = false; ///< 因检测到外部修改而中止（未写入任何内容）
    QString transactionId; ///< 成功写入时的事务 ID（回滚操作则为被回滚事务 ID）
    QString themeId;       ///< 主要受影响主题 ID
    QStringList themeIds;  ///< 事务涉及的全部主题 ID
    QStringList warnings;
    QStringList changedPaths; ///< 实际变更的绝对路径
    SkinReloadResult reload;
    QString packagePath;      ///< 导出包目录（exportTheme）
    bool importedDirectly = false; ///< 旧式无 skin.json 主题目录直接导入
};

/// 预设应用模式（对应 fcitx 原生语义，不引入隐藏状态）。
enum class SkinPresetApplyMode {
    Paired,    ///< 跟随系统：UseDarkTheme=True + Theme=浅色 + DarkTheme=深色
    LightOnly, ///< 固定浅色：UseDarkTheme=False + Theme=浅色（DarkTheme 不变）
    DarkOnly,  ///< 固定深色：UseDarkTheme=False + Theme=深色（DarkTheme 不变）
};

enum class SkinThemeSource {
    Managed, ///< 登记在 state.json 的受管主题
    User,    ///< 未登记的用户主题（只读）
    System,  ///< 系统主题（只读）
};

/// 主题库条目（只读查询结果）。显示名/描述取自 theme.conf Metadata，找不到时回退目录 ID/预设名。
struct SkinThemeEntry {
    QString id;
    QString name;
    QString nameZh;
    QString description;
    QString descriptionZh;
    SkinThemeSource source = SkinThemeSource::User;
    QString origin;   ///< preset / custom / imported / user / system
    QString presetId; ///< 关联的内置预设 ID（若有）
    QString family;   ///< qinglang / contrast / 空
    bool dark = false;
    bool managed = false;
    bool readOnly = true;
    bool active = false;     ///< 当前 classicui.conf Theme
    bool activeDark = false; ///< 当前 classicui.conf DarkTheme
    bool externalChanged = false; ///< 受管主题目录或 classicui 受管键与登记值不一致
    bool complete = true;         ///< 目录与 theme.conf 完整可读
    QString error;                ///< complete=false 或解析失败的原因
    QStringList warnings;
};

/// 主题库快照（只读）。
struct SkinLibrary {
    QList<SkinPresetInfo> presets;
    QList<SkinThemeEntry> themes;
    QString activeTheme;
    QString activeDarkTheme;
    bool useDarkTheme = false;
    bool classicuiPresent = false;
    bool classicuiValid = true;
    QString classicuiError;
    QStringList classicuiWarnings;
    bool writable = true;
    QStringList blockers;      ///< 阻止写入的原因（writeBlockers()）
    QStringList warnings;      ///< 发现阶段的非致命提示
    bool hasExternalChanges = false;
};

/// 单个图片组自定义 PNG 来源。data 非空时优先于 sourcePath。
struct SkinCustomImage {
    QByteArray data;
    QString sourcePath;
    QString fileName;
};

/// 草稿：完整主题配置 + 八组图片模式与配方（内存态）。
struct SkinDraft {
    SkinTheme theme;
    SkinRecipeSet recipes{};
    std::array<SkinImageMode, kSkinImageRoleCount> modes{};
    std::array<SkinCustomImage, kSkinImageRoleCount> customImages{};
};

struct SkinDraftResult {
    bool ok = false;
    QString error;
    SkinDraft draft;
    bool externalChanged = false;
    QStringList warnings;
};

/// 主题数据读结果（用于预览/对照，不写盘）。
struct SkinThemeDataResult {
    bool ok = false;
    QString error;
    QString themeId;
    QString path; ///< 主题目录（预设模板为空）
    bool managed = false;
    bool readOnly = true;
    QString origin;
    SkinTheme theme;
    SkinRecipeSet recipes{};
    std::array<SkinImageMode, kSkinImageRoleCount> modes{};
    QStringList pngFiles; ///< 主题目录中被引用的 PNG（文件名）
    QStringList warnings;
    bool externalChanged = false;
};

/// 事务历史条目。
struct SkinTransactionInfo {
    QString id;
    QString type; ///< apply-preset / apply-theme / apply-theme-pair / copy / delete / reset / save / import / rollback
    QString themeId;
    QString createdAt; ///< ISO 8601 UTC
    bool rolledBack = false;
    QStringList themeIds;
    QStringList changedPaths;
};

/// 皮肤核心库。所有方法同步执行；非线程安全（UI 线程使用）。
class SkinStore {
    Q_DECLARE_TR_FUNCTIONS(SkinStore)

public:
    explicit SkinStore(const XdgPaths &paths, FcitxFramework framework = FcitxFramework::Fcitx5);

    /// 注入重载处理（测试/集成用）；未设置时 fcitx5/fcitx4 均使用会话 D-Bus ReloadAddonConfig。
    void setReloadHandler(SkinReloadHandler handler);
    FcitxFramework framework() const { return framework_; }

    // ----- 路径 -----
    QString themesRoot() const;    ///< fcitx5 themes 根或 fcitx4 skin 根
    QString stateRoot() const;     ///< 主题库根下 .xiaobai-t9
    QString classicuiPath() const; ///< classicui.conf / fcitx-classic-ui.config

    /// 当前环境下阻止写入的原因（空=可写）。所有写操作开始前都会检查。
    QStringList writeBlockers() const;

    // ----- 只读查询 -----
    /// 发现预设/受管/用户/系统主题并读取 classicui.conf 当前绑定；不写盘。
    SkinLibrary library() const;
    /// 读取单个主题的完整数据（受管/用户/系统；预设模板请直接用 skinPresetTheme）。
    SkinThemeDataResult themeData(const QString &themeId) const;
    /// 读取受管主题的编辑草稿（含状态中的配方与图片模式）。
    SkinDraftResult loadDraft(const QString &themeId) const;
    /// 最近事务（新→旧）。
    QList<SkinTransactionInfo> transactions() const;

    // ----- 写入操作 -----
    /// 应用内置预设。presetOrFamily 可为族名（qinglang/contrast）或任一预设 ID。
    SkinOperationResult applyPreset(const QString &presetOrFamily, SkinPresetApplyMode mode, bool force = false);
    /// 固定绑定单个主题（UseDarkTheme=False，Theme=themeId；DarkTheme 不变）。
    SkinOperationResult applyTheme(const QString &themeId, bool force = false);
    /// 配对绑定（UseDarkTheme=True，Theme=lightThemeId，DarkTheme=darkThemeId）。
    SkinOperationResult applyThemePair(const QString &lightThemeId, const QString &darkThemeId, bool force = false);
    /// 复制预设/受管/系统/用户主题为新的受管主题（来源只读，新主题基线=复制时快照）。
    SkinOperationResult copyTheme(const QString &sourceId, const QString &displayName = QString(),
                                  bool apply = false, bool force = false);
    /// 删除受管主题。被引用时同事务改绑同族配对预设，否则 default/default-dark。
    SkinOperationResult deleteTheme(const QString &themeId, bool force = false);
    /// 将受管主题恢复为基线快照（theme.conf + 资源）。
    SkinOperationResult resetTheme(const QString &themeId, bool force = false);
    /// 保存受管主题草稿（生成/复制图片、写完整规范化 theme.conf，原子换入）；apply=true 时同事务固定绑定并重载。
    SkinOperationResult saveTheme(const QString &themeId, const SkinDraft &draft, bool apply = false,
                                  bool force = false);
    /// 导入 .t9skin 目录包或旧式主题目录为新受管主题（不覆盖任何已有/系统主题）。
    SkinOperationResult importTheme(const QString &sourceDir, const QString &displayName = QString(),
                                    bool apply = false, bool force = false);
    /// 导出主题为 <destinationDir>/<id>.t9skin/ 目录包（拒绝写进 fcitx 配置/主题目录）。
    SkinOperationResult exportTheme(const QString &themeId, const QString &destinationDir);

    // ----- 回滚 -----
    SkinOperationResult rollbackTransaction(const QString &transactionId, bool force = false);
    /// 反向回滚全部未回滚事务；有冲突且 force=false 时在首个冲突处停止并返回 conflict。
    SkinOperationResult rollbackAll(bool force = false);

    // ----- 草稿校验与预览 -----
    /// 校验草稿可保存性（字段范围、模式与图片一致性、名称非空等）；不写盘。
    static bool validateDraft(const SkinDraft &draft, QString *error = nullptr);
    /// 校验本地 PNG 文件：常规文件（拒绝符号链接）、≤2 MiB、≤4096×4096、可完整解码。
    static bool validatePngFile(const QString &path, QString *error = nullptr);

private:
    XdgPaths paths_;
    FcitxFramework framework_;
    SkinReloadHandler reloadHandler_;

};

/// 离线预览：生成草稿中某图片组的实际显示图（不写盘、不调用 D-Bus）。
/// 生成模式按配方在内存生成；自定义模式从 themeDir/<Image> 读取（themeDir 为空或文件缺失时返回空图并设置 error）；
/// 原生模式返回空图（调用方应按 Color/BorderColor/BorderWidth/Margin 自绘矩形）。
QImage skinPreviewRoleImage(const SkinDraft &draft, SkinImageRole role, const QString &themeDir = QString(),
                            QString *error = nullptr);

} // namespace t9
