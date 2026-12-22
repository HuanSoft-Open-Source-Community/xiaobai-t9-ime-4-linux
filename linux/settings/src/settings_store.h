// SPDX-License-Identifier: MIT
// 控制中心 T9 设置的持久化：只写用户 Rime 目录中的 custom patch 与 bmzs.txt。
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

/// 首版支持的全部 T9 设置（与 t9configui 对照见 docs/tool-mapping.md 第 5 节）。
struct T9Settings {
    bool learning = true;       ///< xiaobai/learning：选词/改词记忆
    bool combine = true;        ///< xiaobai/combine：短语组合
    bool spellingHints = true;  ///< translator/spelling_hints：编码提示（99 开 / 0 关）
    bool completion = false;    ///< custom_phrase/enable_completion：超四字联想
    bool digitCode = false;     ///< bmzs.txt：编码展示（true=数字 1，false=拼音 0）
    int pageSize = 9;           ///< menu/page_size：候选数量（1..9，T9 默认 9）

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
///                                            custom_phrase/enable_completion
///   <rimeUserDir>/default.custom.yaml      : menu/page_size
///   <rimeUserDir>/bmzs.txt                 : 编码展示（"1" 数字 / "0" 拼音）
///
/// 写入使用公共核心库 FileTransaction（备份 + 原子替换 + 可回滚），只替换上述受管键，
/// 保留用户已有的其他补丁项、注释与换行风格。
class SettingsStore {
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

    // 供诊断/测试读取受管键当前 YAML 标量文本（未找到或文件不存在返回空，found=false）。
    static QString patchScalar(const QByteArray &content, const QString &key, bool *found = nullptr);

private:
    XdgPaths paths_;
    FcitxFramework framework_;
};

} // namespace t9
