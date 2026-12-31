// SPDX-License-Identifier: GPL-3.0-or-later
#include "quick_phrase_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include "t9linux/transaction.h"

namespace t9 {

namespace {

const char *const kQuickPhraseMarker = "#quick phrase";

QString markerLine()
{
    return QString::fromLatin1(kQuickPhraseMarker);
}

bool readExistingFile(const QString &path, bool *exists, QByteArray *content, QString *error)
{
    *exists = false;
    content->clear();
    const QFileInfo info(path);
    if (!info.exists() && !info.isSymLink()) {
        return true;
    }
    if (info.isSymLink()) {
        if (error) {
            *error = QuickPhraseStore::tr("快捷短语词库路径是符号链接，拒绝操作：%1").arg(path);
        }
        return false;
    }
    *exists = true;
    if (!info.isFile()) {
        if (error) {
            *error = QuickPhraseStore::tr("快捷短语词库路径不是普通文件：%1").arg(path);
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QuickPhraseStore::tr("无法读取快捷短语词库 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    *content = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = QuickPhraseStore::tr("读取快捷短语词库 %1 失败：%2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

QStringList splitLines(const QByteArray &content)
{
    QString text = QString::fromUtf8(content);
    if (text.startsWith(QChar(0xfeff))) {
        text.remove(0, 1);
    }
    QStringList lines = text.split(QLatin1Char('\n'));
    for (QString &line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
    }
    return lines;
}

} // namespace

QuickPhraseStore::QuickPhraseStore(const XdgPaths &paths, FcitxFramework framework)
    : paths_(paths), framework_(framework)
{
}

QString QuickPhraseStore::filePath() const
{
    const QString rimeDir = paths_.rimeUserDir(framework_);
    if (rimeDir.isEmpty()) {
        return QString();
    }
    return rimeDir + QLatin1Char('/') + relativePath();
}

QByteArray QuickPhraseStore::templateContent()
{
    return QByteArrayLiteral("---\n"
                             "name: xiaobai_quick_phrase\n"
                             "version: \"2025-04-02\"\n"
                             "sort: original\n"
                             "...\n"
                             "#quick phrase\n");
}

bool QuickPhraseStore::normalize(const QuickPhrases &input, QuickPhrases *normalized,
                                 QString *error)
{
    if (error) {
        error->clear();
    }
    QuickPhrases out;
    for (int i = 0; i < kQuickPhraseSlotCount; ++i) {
        const QString phrase = input.entries.at(static_cast<size_t>(i)).trimmed();
        for (const QChar ch : phrase) {
            if (ch.unicode() < 0x20 || ch.unicode() == 0x7f) {
                if (error) {
                    *error = tr("第 %1 条快捷短语包含制表符或控制字符").arg(i + 1);
                }
                return false;
            }
        }
        if (phrase.startsWith(QLatin1Char('#'))) {
            if (error) {
                *error = tr("第 %1 条快捷短语不能以 # 开头").arg(i + 1);
            }
            return false;
        }
        out.entries[static_cast<size_t>(i)] = phrase;
    }
    if (normalized) {
        *normalized = out;
    }
    return true;
}

QByteArray QuickPhraseStore::buildContent(const QByteArray &existing, bool exists,
                                          const QuickPhrases &phrases, QString *error)
{
    if (error) {
        error->clear();
    }
    QStringList outputLines;
    if (!exists) {
        outputLines = splitLines(templateContent());
    } else {
        const QStringList lines = splitLines(existing);
        int markerIndex = -1;
        for (int i = 0; i < lines.size(); ++i) {
            if (lines.at(i).contains(markerLine())) {
                markerIndex = i;
                break;
            }
        }
        if (markerIndex < 0) {
            if (error) {
                *error = tr("快捷短语词库缺少 #quick phrase 标记，拒绝覆盖现有文件");
            }
            return QByteArray();
        }
        for (int i = 0; i <= markerIndex; ++i) {
            outputLines.append(lines.at(i));
        }
    }

    QStringList rendered;
    for (const QString &line : outputLines) {
        if (rendered.isEmpty() && line.isEmpty() && exists) {
            continue;
        }
        rendered.append(line);
    }
    while (rendered.size() > 1 && rendered.last().isEmpty()) {
        rendered.removeLast();
    }
    for (int i = 0; i < kQuickPhraseSlotCount; ++i) {
        const QString phrase = phrases.entries.at(static_cast<size_t>(i));
        if (phrase.isEmpty()) {
            continue;
        }
        rendered.append(QStringLiteral("%1\t766%2").arg(phrase).arg(i + 1));
    }
    return rendered.join(QLatin1Char('\n')).toUtf8() + '\n';
}

QuickPhraseLoadResult QuickPhraseStore::load() const
{
    QuickPhraseLoadResult result;
    result.path = filePath();
    if (!isAvailable() || result.path.isEmpty()) {
        result.ok = false;
        result.error = tr("未识别到受支持的输入法框架（fcitx4 / fcitx5）");
        return result;
    }

    bool exists = false;
    QByteArray content;
    QString error;
    if (!readExistingFile(result.path, &exists, &content, &error)) {
        result.ok = false;
        result.error = error;
        return result;
    }
    result.exists = exists;
    if (!exists) {
        return result;
    }

    const QStringList lines = splitLines(content);
    int markerIndex = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).contains(markerLine())) {
            markerIndex = i;
            break;
        }
    }
    if (markerIndex < 0) {
        result.ok = false;
        result.error = tr("快捷短语词库缺少 #quick phrase 标记：%1").arg(result.path);
        return result;
    }

    static const QRegularExpression codeRe(QStringLiteral("^766([1-9])$"));
    for (int i = markerIndex + 1; i < lines.size(); ++i) {
        const QString line = lines.at(i);
        if (line.trimmed().isEmpty() || line.trimmed().startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QStringList parts = line.split(QLatin1Char('\t'));
        if (parts.size() < 2) {
            continue;
        }
        const auto match = codeRe.match(parts.at(1).trimmed());
        if (!match.hasMatch()) {
            continue;
        }
        const QString phrase = parts.at(0).trimmed();
        if (phrase.isEmpty()) {
            continue;
        }
        const int slot = match.captured(1).toInt();
        result.phrases.entries[static_cast<size_t>(slot - 1)] = phrase;
    }
    return result;
}

QuickPhraseSaveResult QuickPhraseStore::save(const QuickPhrases &phrases,
                                             const QString &transactionLabel) const
{
    QuickPhraseSaveResult result;
    result.path = filePath();
    if (!isAvailable() || result.path.isEmpty()) {
        result.error = tr("未识别到受支持的输入法框架（fcitx4 / fcitx5），无法写入快捷短语词库");
        return result;
    }

    QuickPhrases normalized;
    QString error;
    if (!normalize(phrases, &normalized, &error)) {
        result.error = error;
        return result;
    }

    bool exists = false;
    QByteArray existing;
    if (!readExistingFile(result.path, &exists, &existing, &error)) {
        result.error = error;
        return result;
    }
    const QByteArray content = buildContent(existing, exists, normalized, &error);
    if (content.isNull()) {
        result.error = error;
        return result;
    }
    if (exists && content == existing) {
        result.ok = true;
        result.changed = false;
        return result;
    }

    FileTransaction tx(paths_, transactionLabel);
    if (!tx.begin(&error)) {
        result.error = error;
        return result;
    }
    if (!tx.writeFile(result.path, content, 0644, &error)) {
        tx.rollback();
        result.error = error;
        return result;
    }
    if (!tx.commit(&error)) {
        tx.rollback();
        result.error = error;
        return result;
    }
    result.ok = true;
    result.changed = true;
    result.changedPaths = tx.changedPaths();
    if (result.changedPaths.isEmpty()) {
        result.changedPaths.append(result.path);
    }
    return result;
}

} // namespace t9
