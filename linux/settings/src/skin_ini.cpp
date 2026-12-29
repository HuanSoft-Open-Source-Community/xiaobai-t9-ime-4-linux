// SPDX-License-Identifier: GPL-3.0-or-later
// 键级 INI 修补实现。详见 skin_ini.h。
#include "skin_ini.h"

#include <QSet>
#include <QVector>

namespace t9 {

namespace {

struct ValueParts {
    QString value;
    int commentStart = -1; ///< 原始值串（'=' 之后）中行内注释 '#'/';' 的起始下标，-1 表示无
    bool ok = true;
};

ValueParts analyzeValue(const QString &raw)
{
    ValueParts parts;
    const int n = raw.size();
    int i = 0;
    while (i < n && (raw[i] == QLatin1Char(' ') || raw[i] == QLatin1Char('\t'))) {
        ++i;
    }
    if (i < n && raw[i] == QLatin1Char('"')) {
        QString out;
        int j = i + 1;
        bool closed = false;
        while (j < n) {
            const QChar c = raw[j];
            if (c == QLatin1Char('\\') && j + 1 < n) {
                out += raw[j + 1];
                j += 2;
                continue;
            }
            if (c == QLatin1Char('"')) {
                ++j;
                closed = true;
                break;
            }
            out += c;
            ++j;
        }
        if (!closed) {
            parts.ok = false;
            parts.value = raw.mid(i).trimmed();
            return parts;
        }
        // 引号之后只允许空白或注释
        int k = j;
        while (k < n && (raw[k] == QLatin1Char(' ') || raw[k] == QLatin1Char('\t'))) {
            ++k;
        }
        if (k < n) {
            if (raw[k] == QLatin1Char('#') || raw[k] == QLatin1Char(';')) {
                parts.commentStart = k;
            } else {
                parts.ok = false;
            }
        }
        parts.value = out;
        return parts;
    }

    int commentAt = -1;
    for (int j = i; j < n; ++j) {
        const QChar c = raw[j];
        if ((c == QLatin1Char('#') || c == QLatin1Char(';')) && j > i
            && (raw[j - 1] == QLatin1Char(' ') || raw[j - 1] == QLatin1Char('\t'))) {
            commentAt = j;
            break;
        }
    }
    const int end = commentAt >= 0 ? commentAt : n;
    parts.value = raw.mid(i, end - i).trimmed();
    parts.commentStart = commentAt;
    return parts;
}

struct Line {
    QString text;
    QByteArray ending; ///< "\n"、"\r\n" 或 ""
};

QVector<Line> splitLines(const QString &text)
{
    QVector<Line> lines;
    int pos = 0;
    const int n = text.size();
    while (pos < n) {
        const int nl = text.indexOf(QLatin1Char('\n'), pos);
        if (nl < 0) {
            lines.push_back({text.mid(pos), QByteArray()});
            break;
        }
        QString seg = text.mid(pos, nl - pos);
        QByteArray ending("\n");
        if (seg.endsWith(QLatin1Char('\r'))) {
            seg.chop(1);
            ending = QByteArray("\r\n");
        }
        lines.push_back({seg, ending});
        pos = nl + 1;
    }
    return lines;
}

bool readLineKey(const QString &line, QString *key, int *eqPos)
{
    int i = 0;
    const int n = line.size();
    while (i < n && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t'))) {
        ++i;
    }
    if (i >= n) {
        return false;
    }
    const QChar c = line[i];
    if (c == QLatin1Char('#') || c == QLatin1Char(';') || c == QLatin1Char('[')) {
        return false;
    }
    const int eq = line.indexOf(QLatin1Char('='), i);
    if (eq < 0) {
        return false;
    }
    const QString k = line.mid(i, eq - i).trimmed();
    if (k.isEmpty()) {
        return false;
    }
    if (key) {
        *key = k;
    }
    if (eqPos) {
        *eqPos = eq;
    }
    return true;
}

bool isSectionHeader(const QString &line, QString *name)
{
    int i = 0;
    while (i < line.size() && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t'))) {
        ++i;
    }
    if (i >= line.size() || line[i] != QLatin1Char('[')) {
        return false;
    }
    const int close = line.indexOf(QLatin1Char(']'), i + 1);
    if (close < 0) {
        return false;
    }
    if (name) {
        *name = line.mid(i + 1, close - i - 1).trimmed();
    }
    return true;
}

bool decodeStrictUtf8(const QByteArray &content, QString *text, QByteArray *bom, QString *error)
{
    *text = QString::fromUtf8(content);
    if (text->toUtf8() != content) {
        if (error) {
            *error = QStringLiteral("文件不是有效的 UTF-8 文本");
        }
        return false;
    }
    if (text->contains(QChar(0))) {
        if (error) {
            *error = QStringLiteral("文件包含 NUL 字符");
        }
        return false;
    }
    *bom = QByteArray();
    if (text->startsWith(QChar(0xFEFF))) {
        bom->append("\xEF\xBB\xBF");
        text->remove(0, 1);
    }
    return true;
}

} // namespace

QString skinIniParseValue(const QString &raw, bool *ok)
{
    const ValueParts parts = analyzeValue(raw);
    if (ok) {
        *ok = parts.ok;
    }
    return parts.value;
}

QString skinIniFormatValue(const QString &value)
{
    if (value.isEmpty()) {
        return QString();
    }
    bool needQuote = value.trimmed() != value;
    if (!needQuote) {
        for (const QChar c : value) {
            const ushort u = c.unicode();
            if (u == ' ' || u == '\t' || u == '"' || u == '\\') {
                needQuote = true;
                break;
            }
        }
    }
    if (!needQuote) {
        return value;
    }
    QString escaped;
    escaped.reserve(value.size() + 2);
    escaped += QLatin1Char('"');
    for (const QChar c : value) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('"')) {
            escaped += QLatin1Char('\\');
        }
        escaped += c;
    }
    escaped += QLatin1Char('"');
    return escaped;
}

QString skinIniFormatKeyValue(const QString &key, const QString &value)
{
    return key + QLatin1Char('=') + skinIniFormatValue(value);
}

bool skinIniValidate(const QByteArray &content, QString *error)
{
    QString text;
    QByteArray bom;
    if (!decodeStrictUtf8(content, &text, &bom, error)) {
        return false;
    }
    const QVector<Line> lines = splitLines(text);
    int lineNo = 0;
    for (const Line &line : lines) {
        ++lineNo;
        int i = 0;
        while (i < line.text.size() && (line.text[i] == QLatin1Char(' ') || line.text[i] == QLatin1Char('\t'))) {
            ++i;
        }
        if (i >= line.text.size()) {
            continue;
        }
        const QChar c = line.text[i];
        if (c == QLatin1Char('#') || c == QLatin1Char(';')) {
            continue;
        }
        if (c == QLatin1Char('[')) {
            const int close = line.text.indexOf(QLatin1Char(']'), i + 1);
            if (close < 0) {
                if (error) {
                    *error = QStringLiteral("第 %1 行：段名缺少 ]").arg(lineNo);
                }
                return false;
            }
            if (line.text.mid(i + 1, close - i - 1).trimmed().isEmpty()) {
                if (error) {
                    *error = QStringLiteral("第 %1 行：段名为空").arg(lineNo);
                }
                return false;
            }
            const QString rest = line.text.mid(close + 1).trimmed();
            if (!rest.isEmpty() && !rest.startsWith(QLatin1Char('#')) && !rest.startsWith(QLatin1Char(';'))) {
                if (error) {
                    *error = QStringLiteral("第 %1 行：段名后存在非法内容").arg(lineNo);
                }
                return false;
            }
            continue;
        }
        const int eq = line.text.indexOf(QLatin1Char('='), i);
        if (eq < 0) {
            if (error) {
                *error = QStringLiteral("第 %1 行：不是合法的“键=值”").arg(lineNo);
            }
            return false;
        }
        const QString key = line.text.mid(i, eq - i).trimmed();
        if (key.isEmpty()) {
            if (error) {
                *error = QStringLiteral("第 %1 行：键名为空").arg(lineNo);
            }
            return false;
        }
        for (const QChar kc : key) {
            if (kc.isSpace() || kc.unicode() < 0x20 || kc.unicode() == 0x7f) {
                if (error) {
                    *error = QStringLiteral("第 %1 行：键名非法").arg(lineNo);
                }
                return false;
            }
        }
        bool vok = false;
        skinIniParseValue(line.text.mid(eq + 1), &vok);
        if (!vok) {
            if (error) {
                *error = QStringLiteral("第 %1 行：值引号未闭合或引号后存在多余内容").arg(lineNo);
            }
            return false;
        }
    }
    return true;
}

bool SkinIni::parse(const QByteArray &content, QMap<QString, QString> *values,
                    QStringList *duplicates, QString *error)
{
    if (!values) {
        return false;
    }
    values->clear();
    if (duplicates) {
        duplicates->clear();
    }
    if (!skinIniValidate(content, error)) {
        return false;
    }
    QString text;
    QByteArray bom;
    decodeStrictUtf8(content, &text, &bom, nullptr);
    const QVector<Line> lines = splitLines(text);
    QString section;
    QSet<QString> duplicateSet;
    for (const Line &line : lines) {
        QString secName;
        if (isSectionHeader(line.text, &secName) && line.text.trimmed().startsWith(QLatin1Char('['))) {
            section = secName;
            continue;
        }
        QString key;
        int eq = -1;
        if (!readLineKey(line.text, &key, &eq)) {
            continue;
        }
        const QString full = section.isEmpty() ? key : section + QLatin1Char('/') + key;
        const QString value = skinIniParseValue(line.text.mid(eq + 1));
        if (values->contains(full)) {
            if (duplicates && !duplicateSet.contains(full)) {
                duplicateSet.insert(full);
                duplicates->append(full);
            }
        }
        values->insert(full, value);
    }
    return true;
}

SkinIniPatchResult SkinIni::patch(const QByteArray &content, const QList<SkinIniChange> &changes)
{
    SkinIniPatchResult result;
    QString err;
    if (!skinIniValidate(content, &err)) {
        result.error = err;
        return result;
    }
    auto splitTarget = [](const QString &full, QString *section, QString *key) {
        const int slash = full.lastIndexOf(QLatin1Char('/'));
        if (slash > 0 && slash + 1 < full.size()) {
            *section = full.left(slash);
            *key = full.mid(slash + 1);
        } else {
            section->clear();
            *key = full;
        }
    };
    for (const SkinIniChange &change : changes) {
        if (change.key.isEmpty() || change.key.contains(QLatin1Char('='))
            || change.key.contains(QLatin1Char(' ')) || change.key.contains(QLatin1Char('\t'))
            || change.key.contains(QLatin1Char('\n')) || change.key.contains(QLatin1Char('\r'))) {
            result.error = QStringLiteral("键名非法：%1").arg(change.key);
            return result;
        }
    }

    QString text;
    QByteArray bom;
    decodeStrictUtf8(content, &text, &bom, nullptr);
    QVector<Line> lines = splitLines(text);

    bool crlf = false;
    bool lf = false;
    for (const Line &line : lines) {
        if (line.ending == "\r\n") {
            crlf = true;
        } else if (line.ending == "\n") {
            lf = true;
        }
    }
    const QByteArray dominant = crlf && !lf ? QByteArray("\r\n") : QByteArray("\n");
    bool trailingNewline = text.endsWith(QLatin1Char('\n'));

    // 查找目标段中的键行。section 为空表示文件顶层（无段上下文）。
    // sectionSpecified 为 true 时允许文件尚无该段，追加时自动创建 [Section]。
    struct SectionInfo {
        bool exists = false;
        int header = -1;
        int end = -1;
        QVector<int> matches;
    };
    auto findKeyLines = [&lines](const QString &section, const QString &key, bool sectionSpecified) {
        SectionInfo info;
        QString current;
        QVector<int> headers;
        for (int idx = 0; idx < lines.size(); ++idx) {
            QString secName;
            if (isSectionHeader(lines[idx].text, &secName)) {
                current = secName;
                headers.push_back(idx);
                if (sectionSpecified && current == section) {
                    info.exists = true;
                    info.header = idx;
                }
                continue;
            }
            const bool inTarget = sectionSpecified ? (current == section) : current.isEmpty();
            if (!inTarget) {
                continue;
            }
            QString k;
            if (readLineKey(lines[idx].text, &k, nullptr) && k == key) {
                info.matches.push_back(idx);
            }
        }
        if (sectionSpecified && info.exists) {
            const int header = info.header;
            int end = lines.size();
            for (int h : headers) {
                if (h > header) {
                    end = h;
                    break;
                }
            }
            info.end = end;
        }
        return info;
    };

    auto appendLine = [&lines, &dominant, &trailingNewline](const QString &lineText) {
        if (lines.isEmpty()) {
            lines.push_back({lineText, dominant});
            trailingNewline = true;
            return;
        }
        if (!trailingNewline) {
            lines.last().ending = dominant;
            lines.push_back({lineText, QByteArray()});
            trailingNewline = false;
        } else {
            lines.push_back({lineText, dominant});
            trailingNewline = true;
        }
    };

    for (const SkinIniChange &change : changes) {
        QString section;
        QString key;
        splitTarget(change.key, &section, &key);
        const bool sectionSpecified = !section.isEmpty();
        const SectionInfo info = findKeyLines(section, key, sectionSpecified);
        const QVector<int> &matches = info.matches;

        SkinIniEdit edit;
        edit.key = change.key;
        edit.hadKey = !matches.isEmpty();
        edit.newValue = change.present ? change.value : QString();
        edit.duplicate = matches.size() > 1;

        if (!change.present) {
            if (matches.isEmpty()) {
                result.edits.append(edit);
                continue;
            }
            const int last = matches.last();
            QString k;
            int eq = -1;
            readLineKey(lines[last].text, &k, &eq);
            edit.oldValue = skinIniParseValue(lines[last].text.mid(eq + 1));
            edit.changed = true;
            if (edit.duplicate) {
                result.warnings.append(QStringLiteral("键 %1 存在 %2 处定义，已全部删除").arg(change.key).arg(matches.size()));
            }
            QVector<bool> drop(lines.size(), false);
            for (const int idx : matches) {
                drop[idx] = true;
            }
            QVector<Line> kept;
            kept.reserve(lines.size() - matches.size());
            for (int idx = 0; idx < lines.size(); ++idx) {
                if (!drop[idx]) {
                    kept.push_back(lines[idx]);
                }
            }
            lines = kept;
            result.edits.append(edit);
            continue;
        }

        if (!matches.isEmpty()) {
            const int last = matches.last();
            const QString lineText = lines[last].text;
            int eq = -1;
            QString k;
            readLineKey(lineText, &k, &eq);
            const ValueParts parts = analyzeValue(lineText.mid(eq + 1));
            edit.oldValue = parts.value;
            if (parts.value == change.value) {
                // 值未变：不重写该行，保持原格式逐字节不变。
                result.edits.append(edit);
                continue;
            }
            edit.changed = true;
            const QString afterEq = lineText.mid(eq + 1);
            const bool keepSpace = !afterEq.isEmpty() && afterEq.at(0).isSpace();
            QString newLine = lineText.left(eq + 1) + (keepSpace ? QStringLiteral(" ") : QString())
                              + skinIniFormatValue(change.value);
            if (parts.commentStart >= 0) {
                newLine += QLatin1Char(' ') + lineText.mid(eq + 1 + parts.commentStart).trimmed();
            }
            lines[last].text = newLine;
            if (edit.duplicate) {
                result.warnings.append(
                    QStringLiteral("键 %1 存在 %2 处定义，仅修改最后生效的一行").arg(change.key).arg(matches.size()));
            }
            result.edits.append(edit);
            continue;
        }

        // 键不存在：追加到目标位置。
        const QString newLine = skinIniFormatKeyValue(key, change.value);
        if (!sectionSpecified) {
            const bool topLevelAtEnd = lines.isEmpty() || [&lines]() {
                QString current;
                for (const Line &line : lines) {
                    QString secName;
                    if (isSectionHeader(line.text, &secName)) {
                        current = secName;
                    }
                }
                return current.isEmpty();
            }();
            if (!topLevelAtEnd) {
                result.error = QStringLiteral("classicui.conf 以未结束的段结尾，无法安全追加键 %1").arg(change.key);
                return result;
            }
            appendLine(newLine);
        } else if (info.exists) {
            if (info.end >= lines.size()) {
                appendLine(newLine);
            } else {
                Line line;
                line.text = newLine;
                line.ending = dominant;
                lines.insert(info.end, line);
                trailingNewline = true;
            }
        } else {
            appendLine(QStringLiteral("[%1]").arg(section));
            appendLine(newLine);
        }
        edit.changed = true;
        result.edits.append(edit);
    }

    // 重建内容。
    QString rebuilt;
    for (const Line &line : lines) {
        rebuilt += line.text;
        rebuilt += QString::fromLatin1(line.ending);
    }
    QByteArray newContent = bom + rebuilt.toUtf8();

    // 重新解析校验：每个请求键的期望状态必须成立。
    QMap<QString, QString> verify;
    QString verifyError;
    if (!parse(newContent, &verify, nullptr, &verifyError)) {
        result.error = QStringLiteral("内部一致性校验失败：%1").arg(verifyError);
        return result;
    }
    for (int i = 0; i < changes.size(); ++i) {
        const SkinIniChange &change = changes[i];
        bool matched = false;
        if (change.present) {
            matched = verify.contains(change.key) && verify.value(change.key) == change.value;
        } else {
            matched = !verify.contains(change.key);
        }
        if (!matched) {
            result.error = QStringLiteral("内部一致性校验失败：键 %1 的修补结果不符合预期").arg(change.key);
            return result;
        }
        Q_UNUSED(i);
    }

    result.ok = true;
    result.content = newContent;
    return result;
}

} // namespace t9
