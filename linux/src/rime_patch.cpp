// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/rime_patch.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace t9 {

namespace {

const QByteArray kBom("\xEF\xBB\xBF");

struct KeyLine {
    QString keyRaw;
    QString keyNorm;
    QString value;
    int colonIndex = -1;
};

struct ParsedEntry {
    QString keyRaw;
    QString keyNorm;
    int indent = 0;
    int keyIndex = -1;
    int nodeEnd = -1;
    QString inlineValue;
};

struct ParsedDoc {
    bool hasPatch = false;
    bool patchInlineEmpty = false;
    int patchLine = -1;
    int blockEnd = 0;
    int baseIndent = -1;
    QList<ParsedEntry> entries;
};

struct RawDoc {
    QStringList lines;
    QString eol;
    bool bom = false;
};

bool isBlank(const QString &line)
{
    return line.trimmed().isEmpty();
}

bool isComment(const QString &line)
{
    return line.trimmed().startsWith(QLatin1Char('#'));
}

/// 返回前导空格数；若前导空白中包含制表符则 *tab=true。
int leadingSpaces(const QString &line, bool *tab)
{
    int count = 0;
    if (tab) {
        *tab = false;
    }
    for (const QChar ch : line) {
        if (ch == QLatin1Char(' ')) {
            count++;
        } else if (ch == QLatin1Char('\t')) {
            if (tab) {
                *tab = true;
            }
            return count;
        } else {
            break;
        }
    }
    return count;
}

QString normalizeKey(const QString &raw)
{
    if (raw.size() >= 2 && raw.startsWith(QLatin1Char('"')) && raw.endsWith(QLatin1Char('"'))) {
        QString inner = raw.mid(1, raw.size() - 2);
        inner.replace(QLatin1String("\\\""), QLatin1String("\""));
        inner.replace(QLatin1String("\\\\"), QLatin1String("\\"));
        return inner;
    }
    if (raw.size() >= 2 && raw.startsWith(QLatin1Char('\'')) && raw.endsWith(QLatin1Char('\''))) {
        QString inner = raw.mid(1, raw.size() - 2);
        inner.replace(QLatin1String("''"), QLatin1String("'"));
        return inner;
    }
    return raw;
}

bool loadRaw(const QByteArray &content, RawDoc *raw, QString *error)
{
    QByteArray bytes = content;
    if (bytes.startsWith(kBom)) {
        raw->bom = true;
        bytes = bytes.mid(kBom.size());
    }
    const QString text = QString::fromUtf8(bytes);
    if (text.toUtf8() != bytes) {
        if (error) {
            *error = QStringLiteral("文件不是有效的 UTF-8 文本");
        }
        return false;
    }
    raw->eol = text.contains(QLatin1String("\r\n")) ? QStringLiteral("\r\n") : QStringLiteral("\n");
    if (text.isEmpty()) {
        raw->lines.clear();
        return true;
    }
    QString normalized = text;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    if (normalized.endsWith(QLatin1Char('\n'))) {
        normalized.chop(1);
    }
    raw->lines = normalized.split(QLatin1Char('\n'));
    return true;
}

QByteArray assembleRaw(const RawDoc &raw)
{
    if (raw.lines.isEmpty()) {
        return QByteArray();
    }
    const QString text = raw.lines.join(raw.eol) + raw.eol;
    QByteArray bytes = text.toUtf8();
    if (raw.bom) {
        bytes.prepend(kBom);
    }
    return bytes;
}

// 解析一行 `key: value`。line 的前导空格数由调用方保证等于 indent。
bool parseKeyLine(const QString &line, int indent, KeyLine *out, QString *error)
{
    const int len = line.size();
    if (indent >= len) {
        if (error) {
            *error = QStringLiteral("空的键行");
        }
        return false;
    }
    const QChar first = line.at(indent);
    int colon = -1;
    if (first == QLatin1Char('"') || first == QLatin1Char('\'')) {
        int j = indent + 1;
        bool closed = false;
        while (j < len) {
            const QChar ch = line.at(j);
            if (first == QLatin1Char('"') && ch == QLatin1Char('\\')) {
                j += 2;
                continue;
            }
            if (ch == first) {
                if (first == QLatin1Char('\'') && j + 1 < len && line.at(j + 1) == QLatin1Char('\'')) {
                    j += 2;
                    continue;
                }
                closed = true;
                break;
            }
            j++;
        }
        if (!closed) {
            if (error) {
                *error = QStringLiteral("引号未闭合");
            }
            return false;
        }
        int k = j + 1;
        while (k < len && line.at(k) == QLatin1Char(' ')) {
            k++;
        }
        if (k >= len || line.at(k) != QLatin1Char(':')) {
            if (error) {
                *error = QStringLiteral("缺少冒号");
            }
            return false;
        }
        colon = k;
    } else {
        for (int j = indent; j < len; ++j) {
            const QChar ch = line.at(j);
            if (ch == QLatin1Char('#')) {
                const bool precededBySpace = (j == indent) || line.at(j - 1).isSpace();
                if (precededBySpace) {
                    break;
                }
            }
            if (ch == QLatin1Char(':') && (j + 1 == len || line.at(j + 1).isSpace())) {
                colon = j;
                break;
            }
        }
    }
    if (colon < 0) {
        if (error) {
            *error = QStringLiteral("无法解析为 YAML 键值行：%1").arg(line.trimmed());
        }
        return false;
    }
    const QString keyRaw = line.mid(indent, colon - indent).trimmed();
    if (keyRaw.isEmpty()) {
        if (error) {
            *error = QStringLiteral("键名为空");
        }
        return false;
    }
    out->keyRaw = keyRaw;
    out->keyNorm = normalizeKey(keyRaw);
    out->colonIndex = colon;
    out->value = line.mid(colon + 1).trimmed();
    return true;
}

bool parseDocument(const QStringList &lines, ParsedDoc *doc, QString *error)
{
    doc->hasPatch = false;
    doc->patchInlineEmpty = false;
    doc->patchLine = -1;
    doc->blockEnd = lines.size();
    doc->baseIndent = -1;
    doc->entries.clear();

    bool patchInlineHasValue = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        if (isBlank(line) || isComment(line)) {
            continue;
        }
        bool tab = false;
        const int indent = leadingSpaces(line, &tab);
        if (tab) {
            if (error) {
                *error = QStringLiteral("第 %1 行缩进中包含制表符").arg(i + 1);
            }
            return false;
        }
        if (indent != 0) {
            continue;
        }
        const QString trimmed = line.trimmed();
        if (trimmed == QLatin1String("---") || trimmed == QLatin1String("...")) {
            if (error) {
                *error = QStringLiteral("不支持 YAML 文档标记（%1）").arg(trimmed);
            }
            return false;
        }
        if (trimmed.startsWith(QLatin1Char('[')) || trimmed.startsWith(QLatin1Char('{'))) {
            if (error) {
                *error = QStringLiteral("顶层类型不是映射，无法安全合并");
            }
            return false;
        }
        KeyLine kl;
        QString parseError;
        if (!parseKeyLine(line, 0, &kl, &parseError)) {
            if (error) {
                *error = QStringLiteral("第 %1 行无法解析：%2").arg(i + 1).arg(parseError);
            }
            return false;
        }
        if (kl.keyNorm == QLatin1String("patch")) {
            if (doc->hasPatch) {
                if (error) {
                    *error = QStringLiteral("存在多个顶层 patch 键，无法安全合并");
                }
                return false;
            }
            doc->hasPatch = true;
            doc->patchLine = i;
            const QString value = kl.value;
            if (value.isEmpty() || value.startsWith(QLatin1Char('#'))) {
                patchInlineHasValue = false;
            } else if (value == QLatin1String("{}")) {
                patchInlineHasValue = true;
                doc->patchInlineEmpty = true;
            } else {
                if (error) {
                    *error = QStringLiteral("不支持内联写法（第 %1 行），请把 patch 写成块映射").arg(i + 1);
                }
                return false;
            }
        }
    }

    if (!doc->hasPatch) {
        return true;
    }

    // 定位 patch 块结束位置：下一个顶层（列 0）内容行。
    int blockEnd = lines.size();
    for (int j = doc->patchLine + 1; j < lines.size(); ++j) {
        const QString &line = lines.at(j);
        if (isBlank(line) || isComment(line)) {
            continue;
        }
        bool tab = false;
        const int indent = leadingSpaces(line, &tab);
        if (tab) {
            if (error) {
                *error = QStringLiteral("第 %1 行缩进中包含制表符").arg(j + 1);
            }
            return false;
        }
        if (indent == 0) {
            blockEnd = j;
            break;
        }
    }
    doc->blockEnd = blockEnd;

    QSet<QString> seenKeys;
    int base = -1;
    int i = doc->patchLine + 1;
    while (i < blockEnd) {
        const QString &line = lines.at(i);
        if (isBlank(line) || isComment(line)) {
            i++;
            continue;
        }
        bool tab = false;
        const int indent = leadingSpaces(line, &tab);
        if (tab) {
            if (error) {
                *error = QStringLiteral("第 %1 行缩进中包含制表符").arg(i + 1);
            }
            return false;
        }
        const QString trimmed = line.mid(indent);
        if (trimmed.startsWith(QLatin1Char('-'))) {
            if (base == -1) {
                if (error) {
                    *error = QStringLiteral("patch 的值必须是映射而不是列表（第 %1 行）").arg(i + 1);
                }
                return false;
            }
            if (indent <= base) {
                if (error) {
                    *error = QStringLiteral("patch 块结构无法解析（第 %1 行）").arg(i + 1);
                }
                return false;
            }
            // 更深缩进的列表项本应已被上一项作为续行消费；到达此处说明结构异常。
            if (error) {
                *error = QStringLiteral("patch 块结构无法解析（第 %1 行）").arg(i + 1);
            }
            return false;
        }
        if (base == -1) {
            base = indent;
        }
        if (indent != base) {
            if (error) {
                *error = QStringLiteral("patch 块缩进不一致（第 %1 行）").arg(i + 1);
            }
            return false;
        }
        KeyLine kl;
        QString parseError;
        if (!parseKeyLine(line, indent, &kl, &parseError)) {
            if (error) {
                *error = QStringLiteral("第 %1 行无法解析：%2").arg(i + 1).arg(parseError);
            }
            return false;
        }
        if (seenKeys.contains(kl.keyNorm)) {
            if (error) {
                *error = QStringLiteral("patch 中存在重复键：%1").arg(kl.keyNorm);
            }
            return false;
        }
        seenKeys.insert(kl.keyNorm);

        const QString inlineValue = kl.value.startsWith(QLatin1Char('#')) ? QString() : kl.value;

        int lastContent = i;
        int j = i + 1;
        while (j < blockEnd) {
            const QString &next = lines.at(j);
            if (isBlank(next)) {
                j++;
                continue;
            }
            bool nextTab = false;
            const int nextIndent = leadingSpaces(next, &nextTab);
            if (nextTab) {
                if (error) {
                    *error = QStringLiteral("第 %1 行缩进中包含制表符").arg(j + 1);
                }
                return false;
            }
            if (nextIndent > indent) {
                lastContent = j;
                j++;
                continue;
            }
            // 同级或更浅的非空行（含注释）结束当前节点。
            break;
        }
        if (!inlineValue.isEmpty() && lastContent > i) {
            if (error) {
                *error = QStringLiteral("第 %1 行的键已有内联值，却存在额外缩进内容").arg(i + 1);
            }
            return false;
        }

        ParsedEntry entry;
        entry.keyRaw = kl.keyRaw;
        entry.keyNorm = kl.keyNorm;
        entry.indent = indent;
        entry.keyIndex = i;
        entry.nodeEnd = lastContent;
        entry.inlineValue = inlineValue;
        doc->entries.append(entry);
        i = lastContent + 1;
    }
    doc->baseIndent = base;
    Q_UNUSED(patchInlineHasValue);
    return true;
}

void spliceLines(QStringList &lines, int start, int count, const QStringList &inserted)
{
    QStringList out;
    out.reserve(lines.size() - count + inserted.size());
    for (int i = 0; i < start && i < lines.size(); ++i) {
        out.append(lines.at(i));
    }
    for (const QString &line : inserted) {
        out.append(line);
    }
    for (int i = start + count; i < lines.size(); ++i) {
        out.append(lines.at(i));
    }
    lines = out;
}

bool validatePatchKey(const QString &key, QString *error)
{
    if (key.isEmpty()) {
        if (error) {
            *error = QStringLiteral("补丁键不能为空");
        }
        return false;
    }
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_./+=-]*$"));
    if (!re.match(key).hasMatch()) {
        if (error) {
            *error = QStringLiteral("补丁键包含不安全字符：%1").arg(key);
        }
        return false;
    }
    return true;
}

// 将 valueYaml 渲染为以 indent 为键缩进的 YAML 行。失败时写入 error。
bool renderEntryLines(const QString &keyRaw,
                      const QString &valueYaml,
                      int indent,
                      QStringList *out,
                      QString *error)
{
    QString normalized = valueYaml;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QStringList valueLines = normalized.split(QLatin1Char('\n'));
    while (!valueLines.isEmpty() && valueLines.last().trimmed().isEmpty()) {
        valueLines.removeLast();
    }
    while (!valueLines.isEmpty() && valueLines.first().trimmed().isEmpty()) {
        valueLines.removeFirst();
    }
    const QString indentStr(indent, QLatin1Char(' '));
    if (valueLines.isEmpty()) {
        out->append(indentStr + keyRaw + QLatin1Char(':'));
        return true;
    }
    for (const QString &line : valueLines) {
        bool tab = false;
        leadingSpaces(line, &tab);
        if (tab) {
            if (error) {
                *error = QStringLiteral("补丁值缩进中包含制表符");
            }
            return false;
        }
    }
    const QString firstTrimmed = valueLines.first().trimmed();
    if (firstTrimmed.startsWith(QLatin1Char('#'))) {
        if (error) {
            *error = QStringLiteral("补丁值不能以注释开头（键 %1）").arg(keyRaw);
        }
        return false;
    }
    static const QRegularExpression blockScalarRe(QStringLiteral("^[|>][+-]?[0-9]?$"));
    if (valueLines.size() == 1 && blockScalarRe.match(firstTrimmed).hasMatch()) {
        if (error) {
            *error = QStringLiteral("不支持将块标量作为补丁值（键 %1）").arg(keyRaw);
        }
        return false;
    }
    const bool singleLine = valueLines.size() == 1;
    const bool startsWithDash = firstTrimmed == QLatin1String("-")
            || firstTrimmed.startsWith(QLatin1String("- "));
    const bool blockScalar = firstTrimmed.startsWith(QLatin1Char('|'))
            || firstTrimmed.startsWith(QLatin1Char('>'));
    if (singleLine && !startsWithDash && !blockScalar) {
        out->append(indentStr + keyRaw + QStringLiteral(": ") + valueLines.first());
        return true;
    }
    out->append(indentStr + keyRaw + QLatin1Char(':'));
    const QString childIndent(indent + 2, QLatin1Char(' '));
    for (const QString &line : valueLines) {
        if (line.trimmed().isEmpty()) {
            out->append(QString());
        } else {
            out->append(childIndent + line);
        }
    }
    return true;
}

bool validateEntries(const QList<RimePatchEntry> &entries, QString *error)
{
    QSet<QString> seen;
    for (const RimePatchEntry &entry : entries) {
        if (!validatePatchKey(entry.key, error)) {
            return false;
        }
        if (seen.contains(entry.key)) {
            if (error) {
                *error = QStringLiteral("补丁项重复：%1").arg(entry.key);
            }
            return false;
        }
        seen.insert(entry.key);
    }
    return true;
}

bool parseContent(const QByteArray &content,
                  RawDoc *raw,
                  ParsedDoc *doc,
                  QString *error)
{
    if (!loadRaw(content, raw, error)) {
        return false;
    }
    return parseDocument(raw->lines, doc, error);
}

QString stripYamlComment(const QString &line)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar ch = line.at(i);
        if (inDouble) {
            if (ch == QLatin1Char('\\')) {
                ++i;
                continue;
            }
            if (ch == QLatin1Char('"')) {
                inDouble = false;
            }
            continue;
        }
        if (inSingle) {
            if (ch == QLatin1Char('\'')) {
                if (i + 1 < line.size() && line.at(i + 1) == QLatin1Char('\'')) {
                    ++i;
                    continue;
                }
                inSingle = false;
            }
            continue;
        }
        if (ch == QLatin1Char('"')) {
            inDouble = true;
        } else if (ch == QLatin1Char('\'')) {
            inSingle = true;
        } else if (ch == QLatin1Char('#') && (i == 0 || line.at(i - 1).isSpace())) {
            return line.left(i);
        }
    }
    return line;
}

QString unquoteScalar(const QString &raw)
{
    QString text = raw.trimmed();
    if (text.size() >= 2 && text.startsWith(QLatin1Char('"')) && text.endsWith(QLatin1Char('"'))) {
        text = text.mid(1, text.size() - 2);
        text.replace(QLatin1String("\\\""), QLatin1String("\""));
        text.replace(QLatin1String("\\\\"), QLatin1String("\\"));
        return text;
    }
    if (text.size() >= 2 && text.startsWith(QLatin1Char('\'')) && text.endsWith(QLatin1Char('\''))) {
        text = text.mid(1, text.size() - 2);
        text.replace(QLatin1String("''"), QLatin1String("'"));
        return text;
    }
    return text;
}

bool splitFlowTokens(const QString &inner, QStringList *tokens, QString *error)
{
    tokens->clear();
    QString current;
    int depth = 0;
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < inner.size(); ++i) {
        const QChar ch = inner.at(i);
        if (inDouble) {
            current += ch;
            if (ch == QLatin1Char('\\') && i + 1 < inner.size()) {
                current += inner.at(++i);
            } else if (ch == QLatin1Char('"')) {
                inDouble = false;
            }
            continue;
        }
        if (inSingle) {
            current += ch;
            if (ch == QLatin1Char('\'')) {
                if (i + 1 < inner.size() && inner.at(i + 1) == QLatin1Char('\'')) {
                    current += inner.at(++i);
                } else {
                    inSingle = false;
                }
            }
            continue;
        }
        if (ch == QLatin1Char('"')) {
            inDouble = true;
            current += ch;
            continue;
        }
        if (ch == QLatin1Char('\'')) {
            inSingle = true;
            current += ch;
            continue;
        }
        if (ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
            ++depth;
            current += ch;
            continue;
        }
        if (ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
            --depth;
            if (depth < 0) {
                if (error) {
                    *error = QStringLiteral("列表括号不匹配");
                }
                return false;
            }
            current += ch;
            continue;
        }
        if (ch == QLatin1Char(',') && depth == 0) {
            const QString token = current.trimmed();
            if (!token.isEmpty()) {
                tokens->append(token);
            }
            current.clear();
            continue;
        }
        current += ch;
    }
    if (depth != 0 || inSingle || inDouble) {
        if (error) {
            *error = QStringLiteral("列表括号或引号不匹配");
        }
        return false;
    }
    const QString tail = current.trimmed();
    if (!tail.isEmpty()) {
        tokens->append(tail);
    }
    return true;
}

bool parseSchemaListItem(const QString &rawItem, QString *id, QString *error)
{
    const QString item = stripYamlComment(rawItem).trimmed();
    if (item.isEmpty()) {
        if (error) {
            *error = QStringLiteral("schema_list 中存在空项");
        }
        return false;
    }
    if (item.startsWith(QLatin1Char('{'))) {
        if (!item.endsWith(QLatin1Char('}'))) {
            if (error) {
                *error = QStringLiteral("schema_list 的映射项缺少右花括号");
            }
            return false;
        }
        const QString inner = item.mid(1, item.size() - 2);
        QStringList parts;
        if (!splitFlowTokens(inner, &parts, error)) {
            return false;
        }
        for (const QString &part : parts) {
            const int colon = part.indexOf(QLatin1Char(':'));
            if (colon <= 0) {
                continue;
            }
            if (unquoteScalar(part.left(colon)) != QLatin1String("schema")) {
                continue;
            }
            const QString value = unquoteScalar(part.mid(colon + 1));
            if (!RimeCustomPatch::isValidSchemaId(value)) {
                if (error) {
                    *error = QStringLiteral("方案标识不合法：%1").arg(value);
                }
                return false;
            }
            *id = value;
            return true;
        }
        if (error) {
            *error = QStringLiteral("schema_list 映射项缺少 schema 字段");
        }
        return false;
    }
    const int colon = item.indexOf(QLatin1Char(':'));
    QString value;
    if (colon > 0) {
        if (unquoteScalar(item.left(colon)) != QLatin1String("schema")) {
            if (error) {
                *error = QStringLiteral("schema_list 项格式不受支持：%1").arg(item);
            }
            return false;
        }
        value = unquoteScalar(item.mid(colon + 1));
    } else {
        value = unquoteScalar(item);
    }
    if (!RimeCustomPatch::isValidSchemaId(value)) {
        if (error) {
            *error = QStringLiteral("方案标识不合法：%1").arg(value);
        }
        return false;
    }
    *id = value;
    return true;
}

bool parseFlowSchemaList(const QString &text, QStringList *ids, QString *error)
{
    const QString trimmed = stripYamlComment(text).trimmed();
    if (!trimmed.startsWith(QLatin1Char('[')) || !trimmed.endsWith(QLatin1Char(']'))) {
        if (error) {
            *error = QStringLiteral("schema_list 内联列表缺少方括号");
        }
        return false;
    }
    const QString inner = trimmed.mid(1, trimmed.size() - 2);
    QStringList tokens;
    if (!splitFlowTokens(inner, &tokens, error)) {
        return false;
    }
    for (const QString &token : tokens) {
        QString id;
        if (!parseSchemaListItem(token, &id, error)) {
            return false;
        }
        if (!ids->contains(id)) {
            ids->append(id);
        }
    }
    return true;
}

bool parseSchemaListLines(const QStringList &lines, QStringList *ids, QString *error)
{
    ids->clear();
    bool found = false;
    int i = 0;
    while (i < lines.size()) {
        const QString &rawLine = lines.at(i);
        if (isBlank(rawLine) || isComment(rawLine)) {
            ++i;
            continue;
        }
        bool tab = false;
        const int indent = leadingSpaces(rawLine, &tab);
        if (indent > 0) {
            ++i;
            continue;
        }
        const QString trimmed = stripYamlComment(rawLine).trimmed();
        static const QRegularExpression keyRe(QStringLiteral("^schema_list[ \\t]*:(.*)$"));
        const QRegularExpressionMatch match = keyRe.match(trimmed);
        if (!match.hasMatch()) {
            ++i;
            continue;
        }
        if (tab) {
            if (error) {
                *error = QStringLiteral("schema_list 缩进中包含制表符");
            }
            return false;
        }
        if (found) {
            if (error) {
                *error = QStringLiteral("schema_list 重复定义");
            }
            return false;
        }
        found = true;
        const QString rest = match.captured(1).trimmed();
        if (!rest.isEmpty()) {
            if (!rest.startsWith(QLatin1Char('['))) {
                if (error) {
                    *error = QStringLiteral("schema_list 既不是内联列表也不是块列表");
                }
                return false;
            }
            if (!parseFlowSchemaList(rest, ids, error)) {
                return false;
            }
            ++i;
            continue;
        }
        ++i;
        while (i < lines.size()) {
            const QString &line = lines.at(i);
            if (isBlank(line) || isComment(line)) {
                ++i;
                continue;
            }
            bool itemTab = false;
            const int itemIndent = leadingSpaces(line, &itemTab);
            if (itemIndent == 0) {
                break;
            }
            if (itemTab) {
                if (error) {
                    *error = QStringLiteral("schema_list 缩进中包含制表符");
                }
                return false;
            }
            const QString content = stripYamlComment(line).trimmed();
            if (!content.startsWith(QLatin1Char('-'))) {
                if (error) {
                    *error = QStringLiteral("schema_list 不是块列表");
                }
                return false;
            }
            QString id;
            if (!parseSchemaListItem(content.mid(1).trimmed(), &id, error)) {
                return false;
            }
            if (!ids->contains(id)) {
                ids->append(id);
            }
            ++i;
        }
    }
    return true;
}

bool parseEntrySchemaIds(const ParsedEntry &entry,
                         const RawDoc &raw,
                         QStringList *ids,
                         QString *error)
{
    if (!entry.inlineValue.isEmpty()) {
        const QString text = stripYamlComment(entry.inlineValue).trimmed();
        if (text.startsWith(QLatin1Char('['))) {
            return parseFlowSchemaList(text, ids, error);
        }
        if (text.startsWith(QLatin1Char('{'))) {
            QString id;
            if (!parseSchemaListItem(text, &id, error)) {
                return false;
            }
            if (!ids->contains(id)) {
                ids->append(id);
            }
            return true;
        }
        if (error) {
            *error = QStringLiteral("schema_list 不是列表");
        }
        return false;
    }
    for (int i = entry.keyIndex + 1; i <= entry.nodeEnd; ++i) {
        const QString &line = raw.lines.at(i);
        if (isBlank(line) || isComment(line)) {
            continue;
        }
        const QString content = stripYamlComment(line).trimmed();
        if (!content.startsWith(QLatin1Char('-'))) {
            if (error) {
                *error = QStringLiteral("schema_list 不是块列表");
            }
            return false;
        }
        QString id;
        if (!parseSchemaListItem(content.mid(1).trimmed(), &id, error)) {
            return false;
        }
        if (!ids->contains(id)) {
            ids->append(id);
        }
    }
    return true;
}

} // namespace

bool RimeCustomPatch::isValidSchemaId(const QString &schemaId)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]*$"));
    return re.match(schemaId).hasMatch();
}

RimePatchEntry RimeCustomPatch::schemaListAppendEntry(const QString &schemaId)
{
    return RimePatchEntry(QStringLiteral("schema_list/+"),
                          QStringLiteral("- schema: ") + schemaId);
}

bool RimeCustomPatch::merge(const QByteArray &existing,
                            const QList<RimePatchEntry> &entries,
                            QByteArray *merged,
                            QString *error)
{
    if (!merged) {
        if (error) {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    if (entries.isEmpty()) {
        *merged = existing;
        return true;
    }
    if (!validateEntries(entries, error)) {
        return false;
    }
    RawDoc raw;
    ParsedDoc doc;
    if (!parseContent(existing, &raw, &doc, error)) {
        return false;
    }

    // 预先校验并渲染所有替换项 / 追加项；任何失败都不产生输出。
    QStringList lines = raw.lines;
    const int baseIndent = doc.baseIndent > 0 ? doc.baseIndent : 2;
    QHash<QString, QStringList> replacementByKey;
    QStringList appendLines;
    for (const RimePatchEntry &entry : entries) {
        int existingIndex = -1;
        for (int k = 0; k < doc.entries.size(); ++k) {
            if (doc.entries.at(k).keyNorm == entry.key) {
                existingIndex = k;
                break;
            }
        }
        QStringList rendered;
        if (existingIndex >= 0) {
            const ParsedEntry &pe = doc.entries.at(existingIndex);
            if (!renderEntryLines(pe.keyRaw, entry.valueYaml, pe.indent, &rendered, error)) {
                return false;
            }
            replacementByKey.insert(entry.key, rendered);
        } else {
            if (!renderEntryLines(entry.key, entry.valueYaml, baseIndent, &rendered, error)) {
                return false;
            }
            appendLines.append(rendered);
        }
    }

    if (!appendLines.isEmpty()) {
        if (!doc.hasPatch) {
            lines.append(QStringLiteral("patch:"));
            lines.append(appendLines);
        } else {
            if (doc.patchInlineEmpty) {
                lines[doc.patchLine] = QStringLiteral("patch:");
            }
            int contentEnd = doc.patchLine;
            for (const ParsedEntry &pe : doc.entries) {
                contentEnd = qMax(contentEnd, pe.nodeEnd);
            }
            spliceLines(lines, contentEnd + 1, 0, appendLines);
        }
    }

    // 替换已有键的值节点（倒序处理，避免行号偏移影响）。
    for (int k = doc.entries.size() - 1; k >= 0; --k) {
        const ParsedEntry &pe = doc.entries.at(k);
        if (!replacementByKey.contains(pe.keyNorm)) {
            continue;
        }
        const QStringList &rendered = replacementByKey.value(pe.keyNorm);
        spliceLines(lines, pe.keyIndex, pe.nodeEnd - pe.keyIndex + 1, rendered);
    }

    RawDoc outRaw;
    outRaw.lines = lines;
    outRaw.eol = raw.eol;
    outRaw.bom = raw.bom;
    *merged = assembleRaw(outRaw);
    return true;
}

bool RimeCustomPatch::removeKeys(const QByteArray &existing,
                                 const QStringList &keys,
                                 QByteArray *removed,
                                 QString *error)
{
    if (!removed) {
        if (error) {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    RawDoc raw;
    ParsedDoc doc;
    if (!parseContent(existing, &raw, &doc, error)) {
        return false;
    }
    if (!doc.hasPatch || keys.isEmpty()) {
        *removed = existing;
        return true;
    }
    QSet<QString> wanted;
    for (const QString &key : keys) {
        wanted.insert(key);
    }
    QList<int> matched;
    for (int k = 0; k < doc.entries.size(); ++k) {
        if (wanted.contains(doc.entries.at(k).keyNorm)) {
            matched.append(k);
        }
    }
    if (matched.isEmpty()) {
        *removed = existing;
        return true;
    }
    QStringList lines = raw.lines;
    for (int m = matched.size() - 1; m >= 0; --m) {
        const ParsedEntry &pe = doc.entries.at(matched.at(m));
        spliceLines(lines, pe.keyIndex, pe.nodeEnd - pe.keyIndex + 1, QStringList());
    }
    const bool anyRemaining = matched.size() < doc.entries.size();
    if (!anyRemaining) {
        spliceLines(lines, doc.patchLine, 1, QStringList());
    }
    bool allBlank = true;
    for (const QString &line : lines) {
        if (!line.trimmed().isEmpty()) {
            allBlank = false;
            break;
        }
    }
    if (allBlank) {
        lines.clear();
    }
    RawDoc outRaw;
    outRaw.lines = lines;
    outRaw.eol = raw.eol;
    outRaw.bom = raw.bom;
    *removed = assembleRaw(outRaw);
    return true;
}

bool RimeCustomPatch::listPatchKeys(const QByteArray &content,
                                    QStringList *keys,
                                    QString *error)
{
    RawDoc raw;
    ParsedDoc doc;
    if (!parseContent(content, &raw, &doc, error)) {
        return false;
    }
    if (keys) {
        keys->clear();
        for (const ParsedEntry &pe : doc.entries) {
            keys->append(pe.keyNorm);
        }
    }
    return true;
}

bool RimeCustomPatch::containsSchema(const QByteArray &content, const QString &schemaId)
{
    if (!isValidSchemaId(schemaId)) {
        return false;
    }
    RawDoc raw;
    ParsedDoc doc;
    if (!parseContent(content, &raw, &doc, nullptr)) {
        return false;
    }
    if (!doc.hasPatch) {
        return false;
    }
    const QString escaped = QRegularExpression::escape(schemaId);
    const QRegularExpression mappingRe(
            QStringLiteral("\\bschema[ \\t]*:[ \\t]*[\"']?%1[\"']?(?![A-Za-z0-9_.-])").arg(escaped));
    const QRegularExpression bareItemRe(
            QStringLiteral("^[ \\t]*-[ \\t]*[\"']?%1[\"']?[ \\t]*(?:#.*)?$").arg(escaped));
    const QRegularExpression flowTokenRe(
            QStringLiteral("(?:[\\[,][ \\t]*|^[ \\t]*)%1[ \\t]*(?=[,\\]])").arg(escaped));
    for (const ParsedEntry &pe : doc.entries) {
        if (!pe.keyNorm.startsWith(QLatin1String("schema_list"))) {
            continue;
        }
        QStringList chunks;
        if (!pe.inlineValue.isEmpty()) {
            chunks.append(pe.inlineValue);
            const QString flow = pe.inlineValue;
            if (flow.contains(flowTokenRe)) {
                return true;
            }
        }
        for (int i = pe.keyIndex + 1; i <= pe.nodeEnd; ++i) {
            chunks.append(raw.lines.at(i));
            if (bareItemRe.match(raw.lines.at(i)).hasMatch()) {
                return true;
            }
        }
        for (const QString &chunk : chunks) {
            if (mappingRe.match(chunk).hasMatch()) {
                return true;
            }
        }
    }
    return false;
}

bool RimeCustomPatch::enableSchema(const QByteArray &existing,
                                   const QString &schemaId,
                                   QByteArray *merged,
                                   bool *changed,
                                   QString *error)
{
    if (changed) {
        *changed = false;
    }
    if (!merged) {
        if (error) {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    if (!isValidSchemaId(schemaId)) {
        if (error) {
            *error = QStringLiteral("方案标识不合法：%1").arg(schemaId);
        }
        return false;
    }
    RawDoc raw;
    ParsedDoc doc;
    if (!parseContent(existing, &raw, &doc, error)) {
        return false;
    }
    if (containsSchema(existing, schemaId)) {
        *merged = existing;
        return true;
    }

    const ParsedEntry *appendEntry = nullptr;
    for (const ParsedEntry &pe : doc.entries) {
        if (pe.keyNorm == QLatin1String("schema_list/+")) {
            appendEntry = &pe;
            break;
        }
    }
    if (!appendEntry) {
        const QList<RimePatchEntry> entries = {schemaListAppendEntry(schemaId)};
        if (!merge(existing, entries, merged, error)) {
            return false;
        }
        if (changed) {
            *changed = true;
        }
        return true;
    }

    QStringList lines = raw.lines;
    const QString itemText = QStringLiteral("- schema: ") + schemaId;
    const QString &inlineValue = appendEntry->inlineValue;
    if (!inlineValue.isEmpty()) {
        const QString trimmed = inlineValue.trimmed();
        if (trimmed.startsWith(QLatin1Char('['))) {
            const int close = trimmed.lastIndexOf(QLatin1Char(']'));
            if (close < 0) {
                if (error) {
                    *error = QStringLiteral("schema_list/+ 的内联列表缺少右括号");
                }
                return false;
            }
            const QString inner = trimmed.mid(1, close - 1).trimmed();
            const QString tail = trimmed.mid(close + 1);
            const QString newInner = inner.isEmpty()
                    ? QStringLiteral("{schema: %1}").arg(schemaId)
                    : inner + QStringLiteral(", {schema: %1}").arg(schemaId);
            const QString indentStr(appendEntry->indent, QLatin1Char(' '));
            lines[appendEntry->keyIndex] = indentStr + appendEntry->keyRaw + QStringLiteral(": [")
                    + newInner + QLatin1Char(']') + tail;
            RawDoc outRaw;
            outRaw.lines = lines;
            outRaw.eol = raw.eol;
            outRaw.bom = raw.bom;
            *merged = assembleRaw(outRaw);
            if (changed) {
                *changed = true;
            }
            return true;
        }
        if (error) {
            *error = QStringLiteral("无法安全修改内联写法的 schema_list/+（请改为块列表）");
        }
        return false;
    }

    // 块形式。
    int seqIndent = appendEntry->indent + 2;
    bool hasBlockContent = false;
    for (int i = appendEntry->keyIndex + 1; i <= appendEntry->nodeEnd; ++i) {
        const QString &line = lines.at(i);
        if (isBlank(line) || isComment(line)) {
            continue;
        }
        bool tab = false;
        const int ind = leadingSpaces(line, &tab);
        const QString content = line.mid(ind);
        if (content == QLatin1String("-") || content.startsWith(QLatin1String("- "))) {
            if (!hasBlockContent) {
                seqIndent = ind;
            }
            hasBlockContent = true;
        } else if (!hasBlockContent) {
            if (error) {
                *error = QStringLiteral("schema_list/+ 不是块列表，无法安全追加方案");
            }
            return false;
        }
    }
    const QString newLine(seqIndent, QLatin1Char(' '));
    spliceLines(lines, appendEntry->nodeEnd + 1, 0, QStringList() << (newLine + itemText));
    RawDoc outRaw;
    outRaw.lines = lines;
    outRaw.eol = raw.eol;
    outRaw.bom = raw.bom;
    *merged = assembleRaw(outRaw);
    if (changed) {
        *changed = true;
    }
    return true;
}

QString RimeCustomPatch::customFileName(const QString &schemaId)
{
    if (!isValidSchemaId(schemaId)) {
        return QString();
    }
    return schemaId + QStringLiteral(".custom.yaml");
}

bool RimeCustomPatch::mergeSchemaCustom(const QByteArray &existing,
                                        const QString &schemaId,
                                        const QList<RimePatchEntry> &entries,
                                        QByteArray *merged,
                                        QString *error)
{
    if (!isValidSchemaId(schemaId)) {
        if (error) {
            *error = QStringLiteral("方案标识不合法：%1").arg(schemaId);
        }
        return false;
    }
    return merge(existing, entries, merged, error);
}

bool RimeCustomPatch::parseSchemaList(const QByteArray &content,
                                      QStringList *schemaIds,
                                      QString *error)
{
    if (!schemaIds) {
        if (error) {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    RawDoc raw;
    if (!loadRaw(content, &raw, error)) {
        return false;
    }
    return parseSchemaListLines(raw.lines, schemaIds, error);
}

bool RimeCustomPatch::schemaFileExists(const QStringList &dirs, const QString &schemaId)
{
    if (!isValidSchemaId(schemaId)) {
        return false;
    }
    const QString fileName = schemaId + QStringLiteral(".schema.yaml");
    for (const QString &dir : dirs) {
        if (dir.trimmed().isEmpty()) {
            continue;
        }
        if (QFileInfo(dir + QLatin1Char('/') + fileName).isFile()) {
            return true;
        }
    }
    return false;
}

RimeSchemaListAnalysis RimeCustomPatch::analyzeSharedSchemaList(const QStringList &sharedDirs)
{
    RimeSchemaListAnalysis result;
    QString defaultPath;
    for (const QString &dir : sharedDirs) {
        if (dir.trimmed().isEmpty()) {
            continue;
        }
        const QString candidate = dir + QStringLiteral("/default.yaml");
        if (QFileInfo(candidate).isFile()) {
            defaultPath = candidate;
            break;
        }
    }
    if (defaultPath.isEmpty()) {
        result.error = QStringLiteral("未找到共享 default.yaml");
        return result;
    }
    QFile file(defaultPath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("无法读取共享 default.yaml：%1（%2）")
                           .arg(defaultPath, file.errorString());
        return result;
    }
    const QByteArray content = file.readAll();
    file.close();
    QString parseError;
    if (!parseSchemaList(content, &result.listedSchemas, &parseError)) {
        result.error = QStringLiteral("无法解析共享 default.yaml 的 schema_list：%1").arg(parseError);
        return result;
    }
    result.parsed = true;
    for (const QString &id : result.listedSchemas) {
        if (schemaFileExists(sharedDirs, id)) {
            if (!result.availableSchemas.contains(id)) {
                result.availableSchemas.append(id);
            }
        } else if (!result.missingSchemas.contains(id)) {
            result.missingSchemas.append(id);
        }
    }
    return result;
}

QStringList RimeCustomPatch::listedSchemaIds(const QByteArray &content)
{
    QStringList ids;
    RawDoc raw;
    ParsedDoc doc;
    if (!parseContent(content, &raw, &doc, nullptr)) {
        return ids;
    }
    for (const ParsedEntry &pe : doc.entries) {
        if (pe.keyNorm != QLatin1String("schema_list")
            && pe.keyNorm != QLatin1String("schema_list/+")) {
            continue;
        }
        QStringList entryIds;
        if (!parseEntrySchemaIds(pe, raw, &entryIds, nullptr)) {
            continue;
        }
        for (const QString &id : entryIds) {
            if (!ids.contains(id)) {
                ids.append(id);
            }
        }
    }
    return ids;
}

QStringList RimeCustomPatch::effectiveSchemaList(const QStringList &sharedAvailable,
                                                 const QStringList &userSchemaIds,
                                                 const QStringList &availableDirs,
                                                 const QString &enableSchemaId)
{
    QStringList result;
    auto appendUniqueValid = [&result](const QString &id) {
        if (isValidSchemaId(id) && !result.contains(id)) {
            result.append(id);
        }
    };
    for (const QString &id : sharedAvailable) {
        appendUniqueValid(id);
    }
    for (const QString &id : userSchemaIds) {
        if (!isValidSchemaId(id)) {
            continue;
        }
        if (!enableSchemaId.isEmpty() && id == enableSchemaId) {
            appendUniqueValid(id);
        } else if (schemaFileExists(availableDirs, id)) {
            appendUniqueValid(id);
        }
    }
    if (!enableSchemaId.isEmpty() && isValidSchemaId(enableSchemaId)) {
        appendUniqueValid(enableSchemaId);
    }
    return result;
}

bool RimeCustomPatch::mergeEffectiveSchemaList(const QByteArray &existing,
                                               const QStringList &effectiveSchemas,
                                               QByteArray *merged,
                                               bool *changed,
                                               QString *error)
{
    if (changed) {
        *changed = false;
    }
    if (!merged) {
        if (error) {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    QStringList unique;
    for (const QString &id : effectiveSchemas) {
        if (!isValidSchemaId(id)) {
            if (error) {
                *error = QStringLiteral("方案标识不合法：%1").arg(id);
            }
            return false;
        }
        if (!unique.contains(id)) {
            unique.append(id);
        }
    }
    if (unique.isEmpty()) {
        if (error) {
            *error = QStringLiteral("有效方案清单为空");
        }
        return false;
    }
    QStringList valueLines;
    for (const QString &id : unique) {
        valueLines.append(QStringLiteral("- schema: ") + id);
    }
    const QString valueYaml = valueLines.join(QLatin1Char('\n'));
    const QList<RimePatchEntry> entries = {
        RimePatchEntry(QStringLiteral("schema_list"), valueYaml)};
    QByteArray working;
    if (!merge(existing, entries, &working, error)) {
        return false;
    }
    QByteArray cleaned;
    if (!removeKeys(working, QStringList() << QStringLiteral("schema_list/+"), &cleaned, error)) {
        return false;
    }
    *merged = cleaned;
    if (changed) {
        *changed = (cleaned != existing);
    }
    return true;
}

namespace {

/// 解析主版本.次版本；无法识别时返回 false。
bool parseLibraryVersion(const QString &version, int *major, int *minor)
{
    static const QRegularExpression versionRe(QStringLiteral("^([0-9]+)\\.([0-9]+)"));
    const QRegularExpressionMatch match = versionRe.match(version.trimmed());
    if (!match.hasMatch()) {
        return false;
    }
    *major = match.captured(1).toInt();
    *minor = match.captured(2).toInt();
    return true;
}

void setAdaptError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

/// 在 YAML 文本行中定位 `key: value` 型键；返回键起始列与冒号位置。
bool keyColumn(const QString &line, int *colon, int *indent)
{
    bool tab = false;
    const int spaces = leadingSpaces(line, &tab);
    if (tab) {
        return false;
    }
    *indent = spaces;
    const int colonPos = line.indexOf(QLatin1Char(':'), spaces);
    if (colonPos <= spaces) {
        return false;
    }
    *colon = colonPos;
    return true;
}

QString keyText(const QString &line, int indent, int colon)
{
    return normalizeKey(line.mid(indent, colon - indent).trimmed());
}

/// 精确匹配数字选词上屏绑定中的一条，并给出退化后的替换文本。
bool matchDigitSequenceBinding(const QString &line, int indent, QString *replacement)
{
    // 花括号体内允许 {1}{Return} 这类嵌套花括号，贪婪匹配到行尾最后一支右花括号。
    static const QRegularExpression itemRe(
            QStringLiteral("^\\s*-\\s*\\{(.*)\\}\\s*(?:#.*)?$"));
    const QRegularExpressionMatch match = itemRe.match(line.mid(indent));
    if (!match.hasMatch()) {
        return false;
    }
    const QString body = match.captured(1);
    static const QRegularExpression acceptRe(
            QStringLiteral("(?:^|[,{])\\s*accept\\s*:\\s*([0-9]+)\\s*(?:,|$)"));
    static const QRegularExpression seqRe(
            QStringLiteral("(?:^|[,{])\\s*send_sequence\\s*:\\s*[\"']\\{([0-9]+)\\}\\{Return\\}[\"']\\s*(?:,|$)"));
    static const QRegularExpression whenRe(
            QStringLiteral("(?:^|[,{])\\s*when\\s*:\\s*always\\s*(?:,|$)"));
    const QRegularExpressionMatch a = acceptRe.match(body);
    const QRegularExpressionMatch s = seqRe.match(body);
    const QRegularExpressionMatch w = whenRe.match(body);
    if (!a.hasMatch() || !s.hasMatch() || !w.hasMatch()) {
        return false;
    }
    const QString digit = a.captured(1);
    if (digit != s.captured(1)
        || !(digit == QStringLiteral("0")
             || (digit.size() == 1 && digit.at(0) >= QLatin1Char('1')
                 && digit.at(0) <= QLatin1Char('9')))) {
        return false;
    }
    const QString suffix = line.mid(indent + match.capturedEnd(0));
    const QString sendKey = digit == QStringLiteral("0")
                                ? digit
                                : QStringLiteral("KP_%1").arg(digit);
    *replacement = line.left(indent)
                   + QStringLiteral("- {accept: %1, send: %2, when: always}").arg(digit, sendKey) + suffix;
    return true;
}

} // namespace

bool rimeSupportsSendSequence(const QString &librimeVersion)
{
    int major = 0;
    int minor = 0;
    if (!parseLibraryVersion(librimeVersion, &major, &minor)) {
        return false;
    }
    return major > 1 || (major == 1 && minor >= 5);
}

bool adaptSchemaBindingsForLibrime(const QByteArray &source,
                                   const QString &librimeVersion,
                                   QByteArray *adapted,
                                   QString *error)
{
    if (!adapted) {
        setAdaptError(error, QStringLiteral("输出参数为空"));
        return false;
    }
    if (rimeSupportsSendSequence(librimeVersion)) {
        *adapted = source;
        return true;
    }
    RawDoc raw;
    if (!loadRaw(source, &raw, error)) {
        return false;
    }
    // 定位顶层 key_binder 块及其 bindings 子块（按 YAML 缩进结构，不做全局文本替换）。
    int keyBinderIndent = -1;
    int keyBinderLine = -1;
    int bindingsIndent = -1;
    int bindingsLine = -1;
    for (int i = 0; i < raw.lines.size(); ++i) {
        const QString &line = raw.lines.at(i);
        if (isBlank(line) || isComment(line)) {
            continue;
        }
        int colon = -1;
        int indent = -1;
        if (!keyColumn(line, &colon, &indent)) {
            continue;
        }
        const QString key = keyText(line, indent, colon);
        if (keyBinderLine < 0) {
            if (indent == 0 && key == QStringLiteral("key_binder")) {
                keyBinderIndent = 0;
                keyBinderLine = i;
            }
            continue;
        }
        if (indent <= keyBinderIndent) {
            break;
        }
        if (bindingsLine < 0 && key == QStringLiteral("bindings")) {
            bindingsIndent = indent;
            bindingsLine = i;
            break;
        }
    }
    if (bindingsLine < 0) {
        // 无 key_binder/bindings 区块：视为已适配/无需适配，原样通过。
        *adapted = source;
        return true;
    }

    QSet<QString> foundDigits;
    QList<int> replaceLines;
    QStringList replacements;
    static const QRegularExpression acceptRe(
            QStringLiteral("(?:^|[,{])\\s*accept\\s*:\\s*([0-9]+)\\s*(?:,|$)"));
    static const QRegularExpression seqRe(
            QStringLiteral("(?:^|[,{])\\s*send_sequence\\s*:"));
    for (int i = bindingsLine + 1; i < raw.lines.size(); ++i) {
        const QString &line = raw.lines.at(i);
        if (isBlank(line) || isComment(line)) {
            continue;
        }
        bool tab = false;
        const int indent = leadingSpaces(line, &tab);
        if (tab) {
            continue;
        }
        if (indent <= bindingsIndent) {
            break;
        }
        const QString trimmed = line.mid(indent);
        if (!trimmed.startsWith(QLatin1Char('-'))) {
            continue;
        }
        const QRegularExpressionMatch acceptMatch = acceptRe.match(line);
        QString replacement;
        if (matchDigitSequenceBinding(line, indent, &replacement)) {
            foundDigits.insert(acceptMatch.captured(1));
            replaceLines.append(i);
            replacements.append(replacement);
            continue;
        }
        if (seqRe.match(line).hasMatch() && acceptMatch.hasMatch()) {
            setAdaptError(error, QStringLiteral("key_binder/bindings 中存在未预期的 send_sequence 绑定：%1")
                                       .arg(line.trimmed()));
            return false;
        }
    }

    if (foundDigits.isEmpty()) {
        // 0 条匹配：已适配（幂等）或本模板本无该 10 条绑定。
        *adapted = source;
        return true;
    }
    if (foundDigits.size() != 10) {
        setAdaptError(error,
                      QStringLiteral("key_binder/bindings 中数字上屏 send_sequence 绑定不完整（找到 %1/10 条），拒绝部分适配")
                              .arg(foundDigits.size()));
        return false;
    }
    for (int k = 0; k < replaceLines.size(); ++k) {
        raw.lines[replaceLines.at(k)] = replacements.at(k);
    }
    QByteArray candidate = assembleRaw(raw);
    *adapted = candidate;
    return true;
}

} // namespace t9
