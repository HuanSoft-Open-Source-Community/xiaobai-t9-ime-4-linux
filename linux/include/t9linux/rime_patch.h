// SPDX-License-Identifier: MIT
// Rime 用户级补丁（default.custom.yaml）的安全合并。
//
// 只处理用户目录中的 default.custom.yaml；绝不读写系统共享目录的 default.yaml。
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace t9 {

/// `patch:` 映射下的一项，例如 key = "schema_list/+"，valueYaml = "- schema: xiaobai_simp"。
/// valueYaml 为相对缩进（不含基础缩进）的 YAML 节点内容，可包含多行。
struct RimePatchEntry {
    QString key;
    QString valueYaml;

    RimePatchEntry() = default;
    RimePatchEntry(const QString &k, const QString &v) : key(k), valueYaml(v) {}
};

class RimeCustomPatch {
public:
    /// 将 entries 安全合并入已有的 default.custom.yaml 内容：
    /// - 保留用户已有 patch 项、注释、顶层其它键与换行风格；
    /// - 同名键仅替换其值节点；不存在则追加到 patch 块末尾；
    /// - 空文件时创建 `patch:` 块；
    /// - 无法安全处理的结构（重复 patch 键、内联 flow 映射、制表符缩进、嵌套键冲突等）
    ///   返回 false 并通过 error 说明原因，绝不产出损坏内容。
    static bool merge(const QByteArray &existing,
                      const QList<RimePatchEntry> &entries,
                      QByteArray *merged,
                      QString *error = nullptr);

    /// 从 patch 块中删除指定顶层键；块为空时移除整个 patch 块。
    static bool removeKeys(const QByteArray &existing,
                           const QStringList &keys,
                           QByteArray *removed,
                           QString *error = nullptr);

    /// 列出 patch 块直接子项的键名（按出现顺序）。
    static bool listPatchKeys(const QByteArray &content,
                              QStringList *keys,
                              QString *error = nullptr);

    /// 判断 schemaId 是否已出现在 patch 的 schema_list 或 schema_list/+ 中。
    /// 仅检查用户补丁内容；若 neverTouched=false 且补丁中完全未提及 schema_list，
    /// 则由调用方决定是否追加。
    static bool containsSchema(const QByteArray &content, const QString &schemaId);

    /// 确保 xiaobai 方案被启用：若尚未出现，则向 patch 追加 schema_list/+ 列表项；
    /// 不替换用户已有的 schema_list 或已有的 schema_list/+ 项。
    /// changed 反映输出是否与输入不同。
    static bool enableSchema(const QByteArray &existing,
                             const QString &schemaId,
                             QByteArray *merged,
                             bool *changed = nullptr,
                             QString *error = nullptr);

    /// 构造追加单个方案的补丁项。
    static RimePatchEntry schemaListAppendEntry(const QString &schemaId);

    /// 校验 Rime schema id（仅允许字母、数字、下划线、点、连字符）。
    static bool isValidSchemaId(const QString &schemaId);

    /// custom patch 文件名："default" -> default.custom.yaml，其它合法 id -> <id>.custom.yaml。
    /// schemaId 非法时返回空字符串。
    static QString customFileName(const QString &schemaId);

    /// 方案级 custom patch（例如用户目录下的 xiaobai_simp.custom.yaml）安全合并：
    /// 与 merge() 相同的保留与冲突规则；只处理用户目录文本，绝不读写共享 schema。
    static bool mergeSchemaCustom(const QByteArray &existing,
                                  const QString &schemaId,
                                  const QList<RimePatchEntry> &entries,
                                  QByteArray *merged,
                                  QString *error = nullptr);
};

} // namespace t9
