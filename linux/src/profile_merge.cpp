// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/profile_merge.h"

#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace t9 {

namespace {

struct Section {
    QString name;
    int header = -1;
    int end = -1; // 不含
};

struct EntryRef {
    QString key;
    QString value;
    int line = -1;
};

bool isSkippable(const QString &line)
{
    const QString trimmed = line.trimmed();
    return trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'));
}

bool parseProfile(const QByteArray &content,
                  QStringList *linesOut,
                  QList<Section> *sectionsOut,
                  QString *eolOut,
                  QString *error)
{
    const QString text = QString::fromUtf8(content);
    if (text.toUtf8() != content) {
        if (error) {
            *error = QStringLiteral("profile 不是有效的 UTF-8 文本");
        }
        return false;
    }
    if (eolOut) {
        *eolOut = text.contains(QLatin1String("\r\n")) ? QStringLiteral("\r\n") : QStringLiteral("\n");
    }
    QString normalized = text;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    if (normalized.endsWith(QLatin1Char('\n'))) {
        normalized.chop(1);
    }
    QStringList lines;
    if (!normalized.isEmpty()) {
        lines = normalized.split(QLatin1Char('\n'));
    }
    QList<Section> sections;
    int current = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        if (isSkippable(line)) {
            continue;
        }
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1Char('['))) {
            if (!trimmed.endsWith(QLatin1Char(']')) || trimmed.size() <= 2) {
                if (error) {
                    *error = QStringLiteral("profile 第 %1 行的节名不合法").arg(i + 1);
                }
                return false;
            }
            if (current >= 0) {
                sections[current].end = i;
            }
            Section section;
            section.name = trimmed.mid(1, trimmed.size() - 2).trimmed();
            section.header = i;
            section.end = lines.size();
            sections.append(section);
            current = sections.size() - 1;
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            if (error) {
                *error = QStringLiteral("profile 第 %1 行无法解析（既不是节也不是键值）").arg(i + 1);
            }
            return false;
        }
        const QString key = line.left(eq).trimmed();
        if (key.isEmpty()) {
            if (error) {
                *error = QStringLiteral("profile 第 %1 行键名为空").arg(i + 1);
            }
            return false;
        }
    }
    if (linesOut) {
        *linesOut = lines;
    }
    if (sectionsOut) {
        *sectionsOut = sections;
    }
    return true;
}

QByteArray assembleProfile(const QStringList &lines, const QString &eol)
{
    if (lines.isEmpty()) {
        return QByteArray();
    }
    return (lines.join(eol) + eol).toUtf8();
}

QList<EntryRef> sectionEntries(const QStringList &lines, const Section &section)
{
    QList<EntryRef> result;
    for (int i = section.header + 1; i < section.end; ++i) {
        const QString &line = lines.at(i);
        if (isSkippable(line)) {
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        EntryRef ref;
        ref.key = line.left(eq).trimmed();
        ref.value = line.mid(eq + 1).trimmed();
        ref.line = i;
        result.append(ref);
    }
    return result;
}

const Section *findSection(const QList<Section> &sections, const QString &name)
{
    for (const Section &section : sections) {
        if (section.name == name) {
            return &section;
        }
    }
    return nullptr;
}

QString findSectionValue(const QStringList &lines,
                         const QList<Section> &sections,
                         const QString &sectionName,
                         const QString &key)
{
    const Section *section = findSection(sections, sectionName);
    if (!section) {
        return QString();
    }
    const QList<EntryRef> entries = sectionEntries(lines, *section);
    for (const EntryRef &entry : entries) {
        if (entry.key == key) {
            return entry.value;
        }
    }
    return QString();
}

void insertAfterLastContent(QStringList &lines, const Section &section, const QString &newLine)
{
    int insertAt = section.header + 1;
    for (int i = section.end - 1; i > section.header; --i) {
        if (!lines.at(i).trimmed().isEmpty()) {
            insertAt = i + 1;
            break;
        }
    }
    lines.insert(insertAt, newLine);
}

void appendSection(QStringList &lines,
                   const QString &name,
                   const QList<QPair<QString, QString>> &entries)
{
    if (!lines.isEmpty() && !lines.last().trimmed().isEmpty()) {
        lines.append(QString());
    }
    lines.append(QLatin1Char('[') + name + QLatin1Char(']'));
    for (const auto &entry : entries) {
        lines.append(entry.first + QLatin1Char('=') + entry.second);
    }
}

/// 重新解析并在目标节内设置键；节不存在时创建。返回是否发生了修改。
bool setSectionKey(QStringList &lines,
                   const QString &sectionName,
                   const QString &key,
                   const QString &value,
                   const QList<QPair<QString, QString>> &newSectionDefaults,
                   QString *error)
{
    QList<Section> sections;
    if (!parseProfile(lines.join(QLatin1Char('\n')).toUtf8(), nullptr, &sections, nullptr, error)) {
        return false;
    }
    const Section *section = findSection(sections, sectionName);
    if (!section) {
        QList<QPair<QString, QString>> entries = newSectionDefaults;
        bool hasKey = false;
        for (auto &entry : entries) {
            if (entry.first == key) {
                entry.second = value;
                hasKey = true;
                break;
            }
        }
        if (!hasKey) {
            entries.append(qMakePair(key, value));
        }
        appendSection(lines, sectionName, entries);
        return true;
    }
    const QList<EntryRef> entries = sectionEntries(lines, *section);
    for (const EntryRef &entry : entries) {
        if (entry.key == key) {
            if (entry.value == value) {
                return false;
            }
            lines[entry.line] = key + QLatin1Char('=') + value;
            return true;
        }
    }
    insertAfterLastContent(lines, *section, key + QLatin1Char('=') + value);
    return true;
}

const QRegularExpression &groupSectionRe()
{
    static const QRegularExpression re(QStringLiteral("^Groups/([0-9]+)$"));
    return re;
}

QString findFirstGroupName(const QStringList &lines, const QList<Section> &sections)
{
    const Section *order = findSection(sections, QStringLiteral("GroupOrder"));
    if (order) {
        const QList<EntryRef> entries = sectionEntries(lines, *order);
        const EntryRef *chosen = nullptr;
        int chosenKey = 0;
        for (const EntryRef &entry : entries) {
            bool ok = false;
            const int numeric = entry.key.toInt(&ok);
            if (!chosen) {
                chosen = &entry;
                chosenKey = ok ? numeric : 0;
                if (ok) {
                    continue;
                }
            }
            if (ok && numeric < chosenKey) {
                chosen = &entry;
                chosenKey = numeric;
            }
        }
        if (chosen && !chosen->value.isEmpty()) {
            return chosen->value;
        }
    }
    int best = -1;
    QString name;
    for (const Section &section : sections) {
        const QRegularExpressionMatch match = groupSectionRe().match(section.name);
        if (!match.hasMatch()) {
            continue;
        }
        const int idx = match.captured(1).toInt();
        if (best < 0 || idx < best) {
            best = idx;
            name = section.name;
        }
    }
    if (best >= 0) {
        const QString groupName = findSectionValue(lines, sections, name, QStringLiteral("Name"));
        return groupName;
    }
    return QString();
}

bool fusionSectionNameExists(const QList<Section> &sections, const QString &name)
{
    return findSection(sections, name) != nullptr;
}

/// fcitx5：建立/定位首个分组。返回分组节名（例如 Groups/0）与分组显示名。
bool ensureFcitx5Group(QStringList &lines,
                       QString *groupSection,
                       QString *groupName,
                       QString *error)
{
    for (int guard = 0; guard < 4; ++guard) {
        QList<Section> sections;
        if (!parseProfile(lines.join(QLatin1Char('\n')).toUtf8(), nullptr, &sections, nullptr, error)) {
            return false;
        }
        const QString orderedName = findFirstGroupName(lines, sections);
        const Section *chosen = nullptr;
        int lowestNumeric = -1;
        QString lowestName;
        for (const Section &section : sections) {
            const QRegularExpressionMatch match = groupSectionRe().match(section.name);
            if (!match.hasMatch()) {
                continue;
            }
            const int idx = match.captured(1).toInt();
            if (lowestNumeric < 0 || idx < lowestNumeric) {
                lowestNumeric = idx;
                lowestName = section.name;
            }
            if (!orderedName.isEmpty()) {
                const QString nameValue = findSectionValue(lines, sections, section.name, QStringLiteral("Name"));
                if (nameValue == orderedName) {
                    chosen = &section;
                    break;
                }
            }
        }
        if (!chosen && lowestNumeric >= 0) {
            for (const Section &section : sections) {
                if (section.name == lowestName) {
                    chosen = &section;
                    break;
                }
            }
        }
        if (!chosen) {
            // 没有分组：创建 Groups/<n>。
            int n = 0;
            while (fusionSectionNameExists(sections, QStringLiteral("Groups/%1").arg(n))) {
                n++;
            }
            const QString name = orderedName.isEmpty() ? QStringLiteral("Default") : orderedName;
            const QString sectionName = QStringLiteral("Groups/%1").arg(n);
            QList<QPair<QString, QString>> entries;
            entries.append(qMakePair(QStringLiteral("Name"), name));
            entries.append(qMakePair(QStringLiteral("Default Layout"), QStringLiteral("us")));
            appendSection(lines, sectionName, entries);
            *groupSection = sectionName;
            *groupName = name;
            return true;
        }
        QString nameValue = findSectionValue(lines, sections, chosen->name, QStringLiteral("Name"));
        if (nameValue.isEmpty()) {
            nameValue = orderedName.isEmpty() ? QStringLiteral("Default") : orderedName;
            if (!setSectionKey(lines, chosen->name, QStringLiteral("Name"), nameValue, {}, error)) {
                return false;
            }
            continue;
        }
        *groupSection = chosen->name;
        *groupName = nameValue;
        return true;
    }
    if (error) {
        *error = QStringLiteral("无法确定 fcitx5 默认分组");
    }
    return false;
}

bool ensureFcitx5GroupOrder(QStringList &lines, const QString &groupName, QString *error)
{
    QList<Section> sections;
    if (!parseProfile(lines.join(QLatin1Char('\n')).toUtf8(), nullptr, &sections, nullptr, error)) {
        return false;
    }
    const Section *order = findSection(sections, QStringLiteral("GroupOrder"));
    if (order) {
        const QList<EntryRef> entries = sectionEntries(lines, *order);
        int maxKey = -1;
        for (const EntryRef &entry : entries) {
            if (entry.value == groupName) {
                return false;
            }
            bool ok = false;
            const int numeric = entry.key.toInt(&ok);
            if (ok && numeric > maxKey) {
                maxKey = numeric;
            }
        }
        const int newKey = maxKey + 1;
        const QString newLine = QStringLiteral("%1=%2").arg(newKey).arg(groupName);
        insertAfterLastContent(lines, *order, newLine);
        return true;
    }
    QList<QPair<QString, QString>> entries;
    entries.append(qMakePair(QStringLiteral("0"), groupName));
    appendSection(lines, QStringLiteral("GroupOrder"), entries);
    return true;
}

struct ItemLocation {
    bool found = false;
    QString sectionName;
    int maxIndex = -1;
};

ItemLocation findFcitx5Item(const QStringList &lines, const QList<Section> &sections,
                            const QString &groupSection, const QString &imName)
{
    ItemLocation location;
    const QRegularExpression matchRe(QStringLiteral("^%1/Items/([0-9]+)$")
                                             .arg(QRegularExpression::escape(groupSection)));
    for (const Section &section : sections) {
        const QRegularExpressionMatch match = matchRe.match(section.name);
        if (!match.hasMatch()) {
            continue;
        }
        const int idx = match.captured(1).toInt();
        if (idx > location.maxIndex) {
            location.maxIndex = idx;
        }
        const QString nameValue = findSectionValue(lines, sections, section.name, QStringLiteral("Name"));
        if (nameValue == imName) {
            location.found = true;
            location.sectionName = section.name;
        }
    }
    return location;
}

bool fcitx5Contains(const QByteArray &profile, const QString &imName)
{
    QStringList lines;
    QList<Section> sections;
    if (!parseProfile(profile, &lines, &sections, nullptr, nullptr)) {
        return false;
    }
    const QRegularExpression itemRe(QStringLiteral("^Groups/[0-9]+/Items/[0-9]+$"));
    for (const Section &section : sections) {
        if (!itemRe.match(section.name).hasMatch()) {
            continue;
        }
        if (findSectionValue(lines, sections, section.name, QStringLiteral("Name")) == imName) {
            return true;
        }
    }
    return false;
}

bool fcitx5Enable(const QByteArray &existing,
                  const QString &imName,
                  bool makeDefault,
                  QByteArray *merged,
                  bool *changed,
                  QString *error)
{
    const QString text = QString::fromUtf8(existing);
    QString eol = text.contains(QLatin1String("\r\n")) ? QStringLiteral("\r\n") : QStringLiteral("\n");
    QStringList lines;
    QList<Section> sections;
    if (!parseProfile(existing, &lines, &sections, &eol, error)) {
        return false;
    }
    bool mutated = false;
    if (lines.isEmpty() || !sections.isEmpty()) {
        // 正常路径：空文件也进入这里（sections 为空但 lines 可能为空）。
    }
    QString groupSection;
    QString groupName;
    if (!ensureFcitx5Group(lines, &groupSection, &groupName, error)) {
        return false;
    }
    if (!parseProfile(lines.join(QLatin1Char('\n')).toUtf8(), nullptr, &sections, nullptr, error)) {
        return false;
    }
    const bool hadGroupBefore = false;
    Q_UNUSED(hadGroupBefore);

    // 分组是否有 DefaultIM；若不存在则记录。
    const QString existingDefault = findSectionValue(lines, sections, groupSection, QStringLiteral("DefaultIM"));

    if (ensureFcitx5GroupOrder(lines, groupName, error)) {
        mutated = true;
    } else if (error && !error->isEmpty()) {
        return false;
    }

    if (!parseProfile(lines.join(QLatin1Char('\n')).toUtf8(), nullptr, &sections, nullptr, error)) {
        return false;
    }
    ItemLocation item = findFcitx5Item(lines, sections, groupSection, imName);
    if (!item.found) {
        const int newIndex = item.maxIndex + 1;
        const QString itemSection = QStringLiteral("%1/Items/%2").arg(groupSection).arg(newIndex);
        QList<QPair<QString, QString>> entries;
        entries.append(qMakePair(QStringLiteral("Name"), imName));
        entries.append(qMakePair(QStringLiteral("Layout"), QString()));
        appendSection(lines, itemSection, entries);
        mutated = true;
    }

    const bool shouldSetDefault = makeDefault || existingDefault.trimmed().isEmpty();
    if (shouldSetDefault) {
        if (setSectionKey(lines, groupSection, QStringLiteral("DefaultIM"), imName, {}, error)) {
            mutated = true;
        }
    }
    if (!mutated) {
        *merged = existing;
        if (changed) {
            *changed = false;
        }
        return true;
    }
    *merged = assembleProfile(lines, eol);
    if (changed) {
        *changed = true;
    }
    return true;
}

QStringList splitEnabledIMList(const QString &value)
{
    QStringList tokens;
    const QStringList raw = value.split(QLatin1Char(','));
    for (const QString &part : raw) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            tokens.append(trimmed);
        }
    }
    return tokens;
}

QString enabledIMName(const QString &token)
{
    const int colon = token.indexOf(QLatin1Char(':'));
    return (colon >= 0 ? token.left(colon) : token).trimmed();
}

QString enabledIMValue(const QString &token)
{
    const int colon = token.indexOf(QLatin1Char(':'));
    return colon >= 0 ? token.mid(colon + 1).trimmed() : QString();
}

bool enabledIMValueIsTrue(const QString &value)
{
    const QString v = value.trimmed().toLower();
    return v == QLatin1String("true") || v == QLatin1String("1") || v == QLatin1String("yes")
           || v == QLatin1String("on");
}

/// fcitx4：真实 profile 为 [Profile] 段的 EnabledIMList=name:True,... 与 IMName=...
/// （而非 inputMethod=True 逐键条目）；仅修改 limName 对应项与 IMName，保留其他输入法顺序。
bool fcitx4Enable(const QByteArray &existing,
                  const QString &imName,
                  bool makeDefault,
                  QByteArray *merged,
                  bool *changed,
                  QString *error)
{
    QStringList lines;
    QList<Section> sections;
    QString eol;
    if (!parseProfile(existing, &lines, &sections, &eol, error)) {
        return false;
    }
    bool mutated = false;
    const Section *profile = findSection(sections, QStringLiteral("Profile"));
    if (!profile) {
        QList<QPair<QString, QString>> entries;
        entries.append(qMakePair(QStringLiteral("EnabledIMList"), imName + QStringLiteral(":True")));
        if (makeDefault) {
            entries.append(qMakePair(QStringLiteral("IMName"), imName));
        }
        appendSection(lines, QStringLiteral("Profile"), entries);
        mutated = true;
    } else {
        const QList<EntryRef> entries = sectionEntries(lines, *profile);
        const EntryRef *listEntry = nullptr;
        for (const EntryRef &entry : entries) {
            if (entry.key == QLatin1String("EnabledIMList")) {
                listEntry = &entry;
                break;
            }
        }
        if (!listEntry) {
            insertAfterLastContent(lines, *profile,
                                   QStringLiteral("EnabledIMList=") + imName + QStringLiteral(":True"));
            mutated = true;
        } else {
            QStringList tokens = splitEnabledIMList(listEntry->value);
            bool found = false;
            bool listChanged = false;
            for (QString &token : tokens) {
                if (enabledIMName(token) != imName) {
                    continue;
                }
                found = true;
                if (!enabledIMValueIsTrue(enabledIMValue(token))) {
                    token = imName + QStringLiteral(":True");
                    listChanged = true;
                }
            }
            if (!found) {
                tokens.append(imName + QStringLiteral(":True"));
                listChanged = true;
            }
            if (listChanged) {
                lines[listEntry->line] = QStringLiteral("EnabledIMList=") + tokens.join(QLatin1Char(','));
                mutated = true;
            }
        }
        if (makeDefault) {
            QString keyError;
            const bool keyChanged = setSectionKey(lines, QStringLiteral("Profile"), QStringLiteral("IMName"),
                                                  imName, {}, &keyError);
            if (!keyError.isEmpty()) {
                if (error) {
                    *error = keyError;
                }
                return false;
            }
            if (keyChanged) {
                mutated = true;
            }
        }
    }
    *merged = mutated ? assembleProfile(lines, eol) : existing;
    if (changed) {
        *changed = mutated;
    }
    return true;
}

bool fcitx4Enabled(const QByteArray &profile, const QString &imName, bool *found)
{
    if (found) {
        *found = false;
    }
    QStringList lines;
    QList<Section> sections;
    if (!parseProfile(profile, &lines, &sections, nullptr, nullptr)) {
        return false;
    }
    const Section *section = findSection(sections, QStringLiteral("Profile"));
    if (!section) {
        return false;
    }
    const QList<EntryRef> entries = sectionEntries(lines, *section);
    for (const EntryRef &entry : entries) {
        if (entry.key != QLatin1String("EnabledIMList")) {
            continue;
        }
        const QStringList tokens = splitEnabledIMList(entry.value);
        for (const QString &token : tokens) {
            if (enabledIMName(token) != imName) {
                continue;
            }
            if (found) {
                *found = true;
            }
            const QString value = enabledIMValue(token);
            return value.isEmpty() || enabledIMValueIsTrue(value);
        }
    }
    return false;
}

bool validImName(const QString &imName, QString *error)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.@-]*$"));
    if (!re.match(imName).hasMatch()) {
        if (error) {
            *error = QStringLiteral("输入法标识不合法：%1").arg(imName);
        }
        return false;
    }
    return true;
}

} // namespace

bool FcitxProfile::enableInputMethod(const QByteArray &existing,
                                     FcitxFramework framework,
                                     const QString &imName,
                                     bool makeDefault,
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
    if (framework == FcitxFramework::Unknown) {
        if (error) {
            *error = QStringLiteral("未指定输入法框架（fcitx4/fcitx5）");
        }
        return false;
    }
    if (!validImName(imName, error)) {
        return false;
    }
    if (framework == FcitxFramework::Fcitx5) {
        return fcitx5Enable(existing, imName, makeDefault, merged, changed, error);
    }
    return fcitx4Enable(existing, imName, makeDefault, merged, changed, error);
}

bool FcitxProfile::containsInputMethod(const QByteArray &profile,
                                       FcitxFramework framework,
                                       const QString &imName)
{
    if (framework == FcitxFramework::Fcitx5) {
        return fcitx5Contains(profile, imName);
    }
    if (framework == FcitxFramework::Fcitx4) {
        bool found = false;
        fcitx4Enabled(profile, imName, &found);
        return found;
    }
    return false;
}

bool FcitxProfile::isInputMethodEnabled(const QByteArray &profile,
                                        FcitxFramework framework,
                                        const QString &imName)
{
    if (framework == FcitxFramework::Fcitx5) {
        return fcitx5Contains(profile, imName);
    }
    if (framework == FcitxFramework::Fcitx4) {
        return fcitx4Enabled(profile, imName, nullptr);
    }
    return false;
}

QString FcitxProfile::defaultInputMethod(const QByteArray &profile, FcitxFramework framework)
{
    if (framework != FcitxFramework::Fcitx5) {
        return QString();
    }
    QStringList lines;
    QList<Section> sections;
    if (!parseProfile(profile, &lines, &sections, nullptr, nullptr)) {
        return QString();
    }
    const QString groupName = findFirstGroupName(lines, sections);
    if (groupName.isEmpty()) {
        return QString();
    }
    for (const Section &section : sections) {
        if (!groupSectionRe().match(section.name).hasMatch()) {
            continue;
        }
        if (findSectionValue(lines, sections, section.name, QStringLiteral("Name")) == groupName) {
            return findSectionValue(lines, sections, section.name, QStringLiteral("DefaultIM"));
        }
    }
    const QString direct = findSectionValue(lines, sections, groupName, QStringLiteral("DefaultIM"));
    return direct;
}

} // namespace t9
