// SPDX-License-Identifier: GPL-3.0-or-later
// 键级 INI 修补：类 fcitx 配置格式（Section + Key=Value + 行首 #/; 注释）。
//
// 目标：修改少数键时保留注释、空行、键顺序、未知键、重复键、换行风格与 BOM，
// 未改动行逐字节不动。仅供皮肤核心库内部（classicui.conf 的 Theme/DarkTheme/UseDarkTheme）使用。
#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace t9 {

/// 一次键修改请求：present=false 表示删除该键行（所有同名行）。
struct SkinIniChange {
    QString key;
    bool present = true;
    QString value;
};

/// 单键修改结果记录（供事务日志与回滚）。
struct SkinIniEdit {
    QString key;
    bool hadKey = false;   ///< 修改前该键是否存在
    QString oldValue;      ///< 修改前生效值（最后一个同名键的值）
    QString newValue;      ///< 修改后的期望值
    bool changed = false;  ///< 文件是否真的发生变化
    bool duplicate = false; ///< 修改前存在多个同名键
};

struct SkinIniPatchResult {
    bool ok = false;
    QString error;
    QByteArray content;           ///< 修补后的完整内容（ok=false 时无效）
    QList<SkinIniEdit> edits;     ///< 与请求一一对应
    QStringList warnings;         ///< 重复键等非致命提示
};

/// 解析单个“=”右侧的原始值：去引号、处理反斜杠转义、去掉引号后的行内注释。
/// 无引号值时，仅当前面是空白（且不在值首）的 # 或 ; 才视为行内注释。
/// 引号未闭合、引号后有多余内容时 ok=false。
QString skinIniParseValue(const QString &raw, bool *ok = nullptr);

/// 按 fcitx INI 规则格式化值：含空格/制表符/#/;/引号/反斜杠或首尾空白时加双引号并转义。
QString skinIniFormatValue(const QString &value);

/// key=格式化后的值。
QString skinIniFormatKeyValue(const QString &key, const QString &value);

/// 结构校验：UTF-8、引号、段名、键值省略等；不判断业务键。
bool skinIniValidate(const QByteArray &content, QString *error = nullptr);

/// classicui.conf 键级修补。
class SkinIni {
public:
    /// 解析全部键值（重复键最后一个生效；段内键记录为 "Section/Key"）。
    static bool parse(const QByteArray &content, QMap<QString, QString> *values,
                      QStringList *duplicates = nullptr, QString *error = nullptr);
    /// 按请求逐键修补。只替换最后一个生效键行并保留该行前缀与行内注释；
    /// 键不存在时在末尾追加；present=false 时删除该键的所有行。
    /// 结果会重新解析校验；未发生任何值变化时返回与输入逐字节相同的内容。
    static SkinIniPatchResult patch(const QByteArray &content, const QList<SkinIniChange> &changes);
};

} // namespace t9
