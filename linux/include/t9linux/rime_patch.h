// SPDX-License-Identifier: GPL-3.0-or-later
// Rime 用户级补丁（default.custom.yaml）的安全合并与共享方案清单只读解析。
//
// 写入只处理用户目录中的 default.custom.yaml；共享目录的 default.yaml 仅只读解析，
// 绝不修改共享数据目录。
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

/// 共享 default.yaml 中 schema_list 的只读分析结果。
struct RimeSchemaListAnalysis {
    bool parsed = false;             // default.yaml 存在且 schema_list 可解析
    QStringList listedSchemas;       // schema_list 中列出的方案（保持原顺序）
    QStringList availableSchemas;    // 共享数据目录内存在 <id>.schema.yaml 的方案
    QStringList missingSchemas;      // 已列出但共享目录缺失 <id>.schema.yaml 的方案
    QString error;
};

/// librime 版本判据（单一共享实现）：>=1.5 支持 key_binder 的 send_sequence；
/// 空、未知或版本解析失败一律返回 false（按 UOS 20 librime 1.4.0 退化处理）。
/// 语义与 SettingsStore::bindingsLines 及安装器 schema 适配共用，禁止重复实现。
bool rimeSupportsSendSequence(const QString &librimeVersion);

/// 按 librime 版本适配用户目录中的 schema 文件 key_binder/bindings：
/// - 判据为 true 时原样返回（>=1.5 保持上游模板字节不变）；
/// - 判据为 false 时，仅将 key_binder/bindings 区块内精确的 10 条
///   `{accept: N, send_sequence: "{N}{Return}", when: always}`（N=1..9 后 0）
///   替换为 `{accept: N, send: KP_N, when: always}`（N=1..9；0 保持 `send: 0`），
///   保留缩进、换行风格、注释与其余字节；
/// - 0 条匹配视为已适配，原样通过；部分缺失或替换后仍残留 send_sequence 时
///   返回 false 且不写出半成品（*adapted 保持输入不变）。
/// 不修改源文件/共享目录，纯内存转换。
bool adaptSchemaBindingsForLibrime(const QByteArray &source,
                                   const QString &librimeVersion,
                                   QByteArray *adapted,
                                   QString *error = nullptr);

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

    /// 解析共享 default.yaml（只读）顶层 schema_list 中的方案 id。
    /// 支持块列表（- schema: id / - id）与内联列表（[id, ...] / [{schema: id}]）；
    /// 忽略注释与空行。无法识别结构时返回 false。
    static bool parseSchemaList(const QByteArray &content,
                                QStringList *schemaIds,
                                QString *error = nullptr);

    /// 只读分析共享数据目录的 default.yaml：
    /// 列出 schema_list 方案、其中文件存在的可用方案与缺失方案。
    /// 不修改任何共享文件。
    static RimeSchemaListAnalysis analyzeSharedSchemaList(const QStringList &sharedDirs);

    /// 检查方案文件 <dir>/<id>.schema.yaml 是否存在于任一给定目录。
    static bool schemaFileExists(const QStringList &dirs, const QString &schemaId);

    /// 从用户 default.custom.yaml 的 patch.schema_list 与 patch.schema_list/+
    /// 中提取已列出的方案 id（按出现顺序去重；无法解析时返回空列表）。
    static QStringList listedSchemaIds(const QByteArray &content);

    /// 生成有效方案清单：
    /// - sharedAvailable 为共享 default.yaml 中文件存在/可用的方案（保持顺序）；
    /// - userSchemaIds 为用户补丁列出的方案，其中在 availableDirs 内存在文件
    ///   （或等于 enableSchemaId，安装时将写入用户目录）的有效方案按用户顺序保留；
    /// - 最后确保 enableSchemaId 出现（非空时）。
    /// 结果仅含合法 schema id、无重复。
    static QStringList effectiveSchemaList(const QStringList &sharedAvailable,
                                           const QStringList &userSchemaIds,
                                           const QStringList &availableDirs,
                                           const QString &enableSchemaId);

    /// 将有效清单安全写回用户 default.custom.yaml（显式 schema_list 覆盖）：
    /// - 保留其它 patch 键、顶层键、注释与换行风格；
    /// - 合并用户原有 schema_list / schema_list/+ 的有效项后移除 schema_list/+，
    ///   避免旧 append 再叠加共享 default.yaml 中失效的方案；
    /// - 幂等；不修改共享目录。
    static bool mergeEffectiveSchemaList(const QByteArray &existing,
                                         const QStringList &effectiveSchemas,
                                         QByteArray *merged,
                                         bool *changed = nullptr,
                                         QString *error = nullptr);
};

} // namespace t9
