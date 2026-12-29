// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心 T9 设置的持久化：只写用户 Rime 目录中的 custom patch 与 bmzs.txt。
//
// 受管键与取值规则见 docs/control-center.md：除 bmzs.txt 外全部写在用户级
// xiaobai_simp.custom.yaml / default.custom.yaml 的 patch: 下；绝不触碰共享
// schema、/usr/share/rime-data 或部署生成的方案文件。
#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QList>
#include <QString>
#include <QStringList>

#include <array>

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

/// 模糊音规则：label 为界面展示名，rule 为写入 speller/algebra 的规则文本。
struct T9FuzzyRule {
    const char *label;
    const char *rule;
};

/// 上游 t9configui 的 19 组模糊音，固定顺序（与上游界面行序一致）。
const QList<T9FuzzyRule> &t9FuzzyRules();
/// 模糊音组数（=19），用于固定大小的开关数组。
constexpr int kT9FuzzyRuleCount = 19;

/// 7 键（分隔符）行为：分隔模式使用 speller/delimiter，筛选模式改用两条 xform。
enum class T9DelimiterMode {
    Separator, ///< 7 键分隔：speller/delimiter: "7"，不插入 xform
    Filter,    ///< 7 键筛选：speller/delimiter: ""，插入 xform/^;/7/ 与 xform/;/7/
};

/// 方向键行为：控制光标（默认）或翻页，仅替换 key_binder/bindings 的 Left/Right。
enum class T9ArrowMode {
    Cursor, ///< Left/Right 发送 Left/Right
    Paging, ///< Left/Right 发送 Page_Up/Page_Down
};

/// 控制中心管理的全部 T9 设置（上游 t9configui 设置项与 Linux 映射见
/// docs/control-center.md）。
struct T9Settings {
    bool learning = true;       ///< xiaobai/learning：选词/改词记忆
    bool combine = true;        ///< xiaobai/combine：短语组合
    bool spellingHints = true;  ///< translator/spelling_hints：编码提示（99 开 / 0 关）
    bool completion = false;    ///< custom_phrase/enable_completion：超四字联想
    bool emoji = true;          ///< xiaobai/emoji：emoji 联想（缺省视为开启）
    bool kaomoji = false;       ///< xiaobai/kaomoji：颜文字联想
    bool duoyima = false;       ///< speller/algebra 中的多一码规则
    T9DelimiterMode delimiter = T9DelimiterMode::Separator; ///< 7 键分隔 / 筛选
    T9ArrowMode arrow = T9ArrowMode::Cursor;                ///< 方向键：控制光标 / 翻页
    std::array<bool, kT9FuzzyRuleCount> fuzzy{};            ///< 19 组模糊音开关
    int pageSize = 9;           ///< menu/page_size：候选数量（1..9，T9 默认 9）
    bool digitCode = false;     ///< bmzs.txt：编码展示（true=数字 1，false=拼音 0）

    static T9Settings defaults() { return T9Settings(); }

    bool operator==(const T9Settings &other) const;
    bool operator!=(const T9Settings &other) const { return !(*this == other); }
};

struct SettingsLoadResult {
    bool ok = true;
    T9Settings settings;
    QStringList warnings; ///< 可恢复的问题（例如异常值按默认显示），不阻止界面展示
    QString error;        ///< 不可解析时说明原因；此时 settings 为默认值
};

struct SettingsApplyResult {
    bool ok = false;
    QString error;
    bool changed = false;      ///< 是否有文件内容变化
    bool rimeChanged = false;  ///< 是否改动了需要 rime_deployer 重新部署的补丁文件
    QStringList changedPaths;
    T9Settings settings;
};

/// 受管键全部写入用户级补丁；绝不触碰共享 schema 或 /usr/share/rime-data/default.yaml。
///
/// 文件布局（fcitx5；fcitx4 为 $XDG_CONFIG_HOME/fcitx/rime，代码级兼容未验证）：
///   <rimeUserDir>/xiaobai_simp.custom.yaml : xiaobai/learning、xiaobai/combine、
///                                            translator/spelling_hints、
///                                            custom_phrase/enable_completion、
///                                            xiaobai/emoji、xiaobai/kaomoji、
///                                            speller/delimiter、speller/algebra、
///                                            key_binder/bindings
///   <rimeUserDir>/default.custom.yaml      : menu/page_size
///   <rimeUserDir>/bmzs.txt                 : 编码展示（"1" 数字 / "0" 拼音）
///
/// 写入使用公共核心库 FileTransaction（备份 + 原子替换 + 可回滚），只替换上述受管键，
/// 保留用户已有的其他补丁项、注释与换行风格。
class SettingsStore {
    Q_DECLARE_TR_FUNCTIONS(SettingsStore)

public:
    SettingsStore(const XdgPaths &paths, FcitxFramework framework);

    FcitxFramework framework() const { return framework_; }
    bool isAvailable() const { return framework_ != FcitxFramework::Unknown; }
    QString rimeUserDir() const;

    QString schemaCustomPath() const;
    QString defaultCustomPath() const;
    QString bmzsPath() const;

    SettingsLoadResult load() const;

    /// 把 settings 的全部受管键显式写入用户目录。失败时不留下半写入状态（事务回滚）。
    SettingsApplyResult apply(const T9Settings &settings,
                              const QString &transactionLabel = QStringLiteral("t9-settings")) const;

    /// 校验并规范化输入；pageSize 必须位于 1..9。
    static bool normalize(const T9Settings &input, T9Settings *normalized, QString *error = nullptr);

    /// “恢复 T9 默认”时从用户补丁中移除的受管键。
    static QStringList managedSchemaKeys();
    static QStringList managedDefaultKeys();

    /// 按 §5.7.2 生成 speller/algebra 规则行（不含列表前缀 `- `）。
    static QStringList algebraLines(const T9Settings &settings);
    /// 按 §5.7.4 生成 key_binder/bindings 映射行（不含列表前缀 `- `）。
    /// 同时覆盖小键盘 KP_*、Shift+KP_* 及 NumLock 开关下的导航键变体。
    /// librimeVersion 为空或 <1.5 时禁用 send_sequence，主键区 1–9 使用 KP_N 单键映射。
    static QStringList bindingsLines(const T9Settings &settings, const QString &librimeVersion = QString());
    /// speller/delimiter 的 YAML 标量文本：`"7"` 或 `""`。
    static QString delimiterYaml(const T9Settings &settings);

    // 供诊断/测试读取受管键当前 YAML 标量文本（未找到或文件不存在返回空，found=false）。
    static QString patchScalar(const QByteArray &content, const QString &key, bool *found = nullptr);

private:
    XdgPaths paths_;
    FcitxFramework framework_;

    /// 读取当前环境的 librime 版本，供 apply() 决定 key_binder 分支。
    QString detectLibraryVersion() const;
};

} // namespace t9
