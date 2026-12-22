// SPDX-License-Identifier: MIT
#include "settings_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include "t9linux/fcitx_controller.h"
#include "t9linux/rime_patch.h"
#include "t9linux/transaction.h"

namespace t9 {

namespace {

const QString kSchemaCustomFile = QStringLiteral("xiaobai_simp.custom.yaml");
const QString kDefaultCustomFile = QStringLiteral("default.custom.yaml");
const QString kBmzsFile = QStringLiteral("bmzs.txt");

const QString kKeyLearning = QStringLiteral("xiaobai/learning");
const QString kKeyCombine = QStringLiteral("xiaobai/combine");
const QString kKeyHints = QStringLiteral("translator/spelling_hints");
const QString kKeyCompletion = QStringLiteral("custom_phrase/enable_completion");
const QString kKeyPageSize = QStringLiteral("menu/page_size");

bool readTextFile(const QString &path, bool *exists, QByteArray *content, QString *error)
{
    *exists = false;
    content->clear();
    const QFileInfo info(path);
    if (!info.exists()) {
        return true;
    }
    *exists = true;
    if (!info.isFile()) {
        if (error) {
            *error = QStringLiteral("路径不是普通文件：%1").arg(path);
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    *content = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = QStringLiteral("读取 %1 失败：%2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

/// 补丁块中顶层子键的标量文本（去引号、去行尾注释）；未找到或为 null/空返回 false。
bool findPatchScalar(const QByteArray &content, const QString &key, QString *value)
{
    const QString text = QString::fromUtf8(content);
    const QStringList lines = text.split(QLatin1Char('\n'));
    static const QRegularExpression topKeyRe(QStringLiteral("^([A-Za-z0-9_./-]+):(.*)$"));
    static const QRegularExpression childKeyRe(QStringLiteral("^[ \\t]+([A-Za-z0-9_./-]+):(.*)$"));

    bool inPatch = false;
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const bool indented = line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t'));
        if (!indented) {
            inPatch = false;
            const auto top = topKeyRe.match(line);
            if (!top.hasMatch()) {
                continue;
            }
            const QString topKey = top.captured(1);
            const QString topRest = top.captured(2).trimmed();
            if (topKey == QLatin1String("patch") && (topRest.isEmpty() || topRest.startsWith(QLatin1Char('#')))) {
                inPatch = true;
            }
            continue;
        }
        if (!inPatch) {
            continue;
        }
        const auto child = childKeyRe.match(line);
        if (!child.hasMatch() || child.captured(1) != key) {
            continue;
        }
        QString rest = child.captured(2).trimmed();
        if (rest.startsWith(QLatin1Char('#')) || rest.isEmpty()) {
            return false; // 显式空值 / 仅注释，视为未设置
        }
        if (rest.startsWith(QLatin1Char('\'')) || rest.startsWith(QLatin1Char('"'))) {
            const QChar quote = rest.at(0);
            const int end = rest.indexOf(quote, 1);
            if (end > 0) {
                *value = rest.mid(1, end - 1);
                return true;
            }
            *value = rest.mid(1);
            return true;
        }
        // 去掉未加引号值的行尾注释（" #..."）
        const int comment = rest.indexOf(QStringLiteral(" #"));
        if (comment >= 0) {
            rest = rest.left(comment).trimmed();
        }
        if (rest.compare(QLatin1String("null"), Qt::CaseInsensitive) == 0
            || rest == QLatin1String("~") || rest == QLatin1String("{}")) {
            return false;
        }
        *value = rest;
        return true;
    }
    return false;
}

bool parseYamlBool(const QString &text, bool *out)
{
    const QString v = text.trimmed().toLower();
    if (v == QLatin1String("true") || v == QLatin1String("yes") || v == QLatin1String("on")
        || v == QLatin1String("1")) {
        *out = true;
        return true;
    }
    if (v == QLatin1String("false") || v == QLatin1String("no") || v == QLatin1String("off")
        || v == QLatin1String("0")) {
        *out = false;
        return true;
    }
    return false;
}

QString yamlBool(bool value)
{
    return value ? QStringLiteral("true") : QStringLiteral("false");
}

} // namespace

bool T9Settings::operator==(const T9Settings &other) const
{
    return learning == other.learning && combine == other.combine && spellingHints == other.spellingHints
        && completion == other.completion && digitCode == other.digitCode && pageSize == other.pageSize;
}

SettingsStore::SettingsStore(const XdgPaths &paths, FcitxFramework framework)
    : paths_(paths), framework_(framework)
{
}

QString SettingsStore::rimeUserDir() const
{
    if (framework_ == FcitxFramework::Unknown) {
        return QString();
    }
    return FcitxController(framework_, paths_).rimeUserDir();
}

QString SettingsStore::schemaCustomPath() const
{
    const QString dir = rimeUserDir();
    return dir.isEmpty() ? QString() : QDir(dir).filePath(kSchemaCustomFile);
}

QString SettingsStore::defaultCustomPath() const
{
    const QString dir = rimeUserDir();
    return dir.isEmpty() ? QString() : QDir(dir).filePath(kDefaultCustomFile);
}

QString SettingsStore::bmzsPath() const
{
    const QString dir = rimeUserDir();
    return dir.isEmpty() ? QString() : QDir(dir).filePath(kBmzsFile);
}

QString SettingsStore::patchScalar(const QByteArray &content, const QString &key, bool *found)
{
    QString value;
    const bool ok = findPatchScalar(content, key, &value);
    if (found) {
        *found = ok;
    }
    return ok ? value : QString();
}

SettingsLoadResult SettingsStore::load() const
{
    SettingsLoadResult result;
    result.settings = T9Settings::defaults();

    if (!isAvailable()) {
        result.ok = false;
        result.error = QStringLiteral("未检测到 fcitx 框架（fcitx5 / fcitx4），无法定位 Rime 用户目录");
        return result;
    }
    const QString dir = rimeUserDir();
    if (dir.isEmpty()) {
        result.ok = false;
        result.error = QStringLiteral("无法确定 Rime 用户目录");
        return result;
    }

    bool exists = false;
    QByteArray content;
    QString readError;

    // 1) 方案级补丁：xiaobai_simp.custom.yaml
    if (!readTextFile(schemaCustomPath(), &exists, &content, &readError)) {
        result.ok = false;
        result.error = readError;
        return result;
    }
    if (exists) {
        struct BoolBinding {
            const char *key;
            bool *field;
            const char *label;
        };
        BoolBinding bools[] = {
            {"xiaobai/learning", &result.settings.learning, "xiaobai/learning"},
            {"xiaobai/combine", &result.settings.combine, "xiaobai/combine"},
            {"translator/spelling_hints", nullptr, "translator/spelling_hints"},
            {"custom_phrase/enable_completion", &result.settings.completion,
             "custom_phrase/enable_completion"},
        };
        for (const BoolBinding &binding : bools) {
            QString raw;
            if (!findPatchScalar(content, QString::fromLatin1(binding.key), &raw)) {
                continue;
            }
            if (qstrcmp(binding.key, "translator/spelling_hints") == 0) {
                bool ok = false;
                const int n = raw.trimmed().toInt(&ok);
                if (ok) {
                    result.settings.spellingHints = n > 0;
                } else {
                    bool b = false;
                    if (parseYamlBool(raw, &b)) {
                        result.settings.spellingHints = b;
                    } else {
                        result.warnings << QStringLiteral("%1 的值“%2”无法识别，按默认（开启）处理")
                                               .arg(QString::fromLatin1(binding.label), raw);
                    }
                }
                continue;
            }
            bool parsed = false;
            if (!parseYamlBool(raw, &parsed)) {
                result.warnings << QStringLiteral("%1 的值“%2”无法识别，按默认处理")
                                       .arg(QString::fromLatin1(binding.label), raw);
                continue;
            }
            *binding.field = parsed;
        }
    }

    // 2) 全局补丁：default.custom.yaml 的 menu/page_size
    if (!readTextFile(defaultCustomPath(), &exists, &content, &readError)) {
        result.ok = false;
        result.error = readError;
        return result;
    }
    if (exists) {
        QString raw;
        if (findPatchScalar(content, kKeyPageSize, &raw)) {
            bool ok = false;
            const int n = raw.trimmed().toInt(&ok);
            if (ok && n >= 1 && n <= 9) {
                result.settings.pageSize = n;
            } else {
                result.warnings << QStringLiteral("menu/page_size 的值“%1”超出 1..9 或无法解析，按默认 9 处理").arg(raw);
            }
        }
    }

    // 3) 编码展示开关：bmzs.txt
    if (!readTextFile(bmzsPath(), &exists, &content, &readError)) {
        result.ok = false;
        result.error = readError;
        return result;
    }
    if (exists) {
        const QString raw = QString::fromUtf8(content);
        const QString compact = raw;
        QString stripped;
        for (const QChar ch : compact) {
            if (!ch.isSpace()) {
                stripped.append(ch);
            }
        }
        if (stripped == QLatin1String("1")) {
            result.settings.digitCode = true;
        } else if (stripped.isEmpty() || stripped == QLatin1String("0")) {
            result.settings.digitCode = false;
        } else {
            result.warnings << QStringLiteral("bmzs.txt 内容不是 1 或 0（实际“%1”），按拼音编码处理")
                                   .arg(stripped.left(16));
            result.settings.digitCode = false;
        }
    }

    return result;
}

bool SettingsStore::normalize(const T9Settings &input, T9Settings *normalized, QString *error)
{
    T9Settings out = input;
    if (out.pageSize < 1 || out.pageSize > 9) {
        if (error) {
            *error = QStringLiteral("候选数量必须在 1 到 9 之间（当前 %1）").arg(input.pageSize);
        }
        return false;
    }
    if (error) {
        error->clear();
    }
    if (normalized) {
        *normalized = out;
    }
    return true;
}

SettingsApplyResult SettingsStore::apply(const T9Settings &settings, const QString &transactionLabel) const
{
    SettingsApplyResult result;
    if (!isAvailable()) {
        result.error = QStringLiteral("未检测到 fcitx 框架（fcitx5 / fcitx4），无法写入 Rime 用户配置");
        return result;
    }
    T9Settings normalized;
    if (!normalize(settings, &normalized, &result.error)) {
        result.settings = T9Settings::defaults();
        return result;
    }
    result.settings = normalized;

    const QString dir = rimeUserDir();
    if (dir.isEmpty()) {
        result.error = QStringLiteral("无法确定 Rime 用户目录");
        return result;
    }
    if (!QDir().mkpath(dir)) {
        result.error = QStringLiteral("无法创建 Rime 用户目录：%1").arg(dir);
        return result;
    }

    bool exists = false;
    QByteArray schemaExisting;
    if (!readTextFile(schemaCustomPath(), &exists, &schemaExisting, &result.error)) {
        return result;
    }
    QByteArray defaultExisting;
    if (!readTextFile(defaultCustomPath(), &exists, &defaultExisting, &result.error)) {
        return result;
    }
    QByteArray bmzsExisting;
    bool bmzsExists = false;
    if (!readTextFile(bmzsPath(), &bmzsExists, &bmzsExisting, &result.error)) {
        return result;
    }

    const QList<RimePatchEntry> schemaEntries = {
        {kKeyLearning, yamlBool(normalized.learning)},
        {kKeyCombine, yamlBool(normalized.combine)},
        {kKeyHints, normalized.spellingHints ? QStringLiteral("99") : QStringLiteral("0")},
        {kKeyCompletion, yamlBool(normalized.completion)},
    };
    QByteArray schemaMerged;
    if (!RimeCustomPatch::merge(schemaExisting, schemaEntries, &schemaMerged, &result.error)) {
        result.error = QStringLiteral("生成 %1 失败：%2").arg(kSchemaCustomFile, result.error);
        return result;
    }

    const QList<RimePatchEntry> defaultEntries = {{kKeyPageSize, QString::number(normalized.pageSize)}};
    QByteArray defaultMerged;
    if (!RimeCustomPatch::merge(defaultExisting, defaultEntries, &defaultMerged, &result.error)) {
        result.error = QStringLiteral("生成 %1 失败：%2").arg(kDefaultCustomFile, result.error);
        return result;
    }

    const QByteArray bmzsDesired = normalized.digitCode ? QByteArrayLiteral("1\n") : QByteArrayLiteral("0\n");

    const bool schemaChanged = schemaMerged != schemaExisting;
    const bool defaultChanged = defaultMerged != defaultExisting;
    const bool bmzsChanged = !bmzsExists || bmzsExisting != bmzsDesired;
    if (!schemaChanged && !defaultChanged && !bmzsChanged) {
        result.ok = true;
        result.changed = false;
        result.rimeChanged = false;
        return result;
    }

    FileTransaction tx(paths_, transactionLabel);
    if (!tx.begin(&result.error)) {
        return result;
    }
    if (schemaChanged && !tx.writeFile(schemaCustomPath(), schemaMerged, 0644, &result.error)) {
        tx.rollback();
        return result;
    }
    if (defaultChanged && !tx.writeFile(defaultCustomPath(), defaultMerged, 0644, &result.error)) {
        tx.rollback();
        return result;
    }
    if (bmzsChanged && !tx.writeFile(bmzsPath(), bmzsDesired, 0644, &result.error)) {
        tx.rollback();
        return result;
    }
    if (!tx.commit(&result.error)) {
        tx.rollback();
        return result;
    }

    result.ok = true;
    result.changed = true;
    result.rimeChanged = schemaChanged || defaultChanged;
    result.changedPaths = tx.changedPaths();
    return result;
}

} // namespace t9
