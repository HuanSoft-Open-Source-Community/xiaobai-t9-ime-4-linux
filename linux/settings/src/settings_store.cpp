// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include "t9linux/environment.h"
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
const QString kKeyEmoji = QStringLiteral("xiaobai/emoji");
const QString kKeyKaomoji = QStringLiteral("xiaobai/kaomoji");
const QString kKeyDelimiter = QStringLiteral("speller/delimiter");
const QString kKeyAlgebra = QStringLiteral("speller/algebra");
const QString kKeyBindings = QStringLiteral("key_binder/bindings");
const QString kKeyPageSize = QStringLiteral("menu/page_size");

/// 多一码规则与 7 键筛选规则（docs/control-center.md）。
const QString kDuoyimaRule = QStringLiteral("derive/^([a-z]{1})([a-z])$/$1/");
const QString kFilterLeadingXform = QStringLiteral("xform/^;/7/");
const QString kFilterTrailingXform = QStringLiteral("xform/;/7/");

/// 16 条固定基础规则（顺序不可变，见 §5.7.2）。
QStringList baseAlgebraRules()
{
    return {
        QStringLiteral("erase/^xx$/"),
        QStringLiteral("abbrev/^([a-z]).+$/$1/"),
        QStringLiteral("abbrev/^([zcs]h).+$/$1/"),
        QStringLiteral("derive/^([nl])ve$/$1ue/"),
        QStringLiteral("derive/^([jqxy])u/$1v/"),
        QStringLiteral("derive/un$/uen/"),
        QStringLiteral("derive/ui$/uei/"),
        QStringLiteral("derive/iu$/iou/"),
        QStringLiteral("derive/([aeiou])ng$/$1gn/"),
        QStringLiteral("derive/([dtngkhrzcs])o(u|ng)$/$1o/"),
        QStringLiteral("derive/ong$/on/"),
        QStringLiteral("derive/ao$/oa/"),
        QStringLiteral("derive/([iu])a(o|ng?)$/a$1$2/"),
        QStringLiteral("derive/^(\\w+);(\\w+)$/$1$2/"),
        QStringLiteral("derive/^(\\w+);\\w+$/$1/"),
        QStringLiteral("erase/^;.*$/"),
    };
}

/// 字母到数字编码的映射：a,b,c→8；d,e,f→9；g,h,i→4；j,k,l→5；m,n,o→6；
/// p,q,r,s→1；t,u,v→2；w,x,y,z→3（§5.7.2）。
QChar digitForLetter(char letter)
{
    // 必须覆盖全部 26 个字母（p,q,r,s→1 与 w,x,y,z→3 各 4 个），
    // 少于 26 字符会让 `z` 取到尾 NUL 并写出非法 xform（见 t10 F1 / t17）。
    static const char kMapping[] = "88899944455566611112223333";
    static_assert(sizeof(kMapping) - 1 == 26, "kMapping must cover a..z");
    if (letter < 'a' || letter > 'z') {
        return QLatin1Char('?');
    }
    return QLatin1Char(kMapping[letter - 'a']);
}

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
            *error = SettingsStore::tr("路径不是普通文件：%1").arg(path);
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = SettingsStore::tr("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }
    *content = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) {
            *error = SettingsStore::tr("读取 %1 失败：%2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

/// patch 块中某个直接子键的节点信息：内联标量或后续缩进块。
struct PatchNode {
    bool found = false;
    bool hasInlineValue = false;
    QString inlineValue; ///< 键行冒号后的原始文本（未去注释）
    QStringList lines;   ///< 后续缩进块的行（已去首尾空白，空行保留）
    int keyIndent = -1;
};

bool findPatchNode(const QByteArray &content, const QString &key, PatchNode *node)
{
    *node = PatchNode();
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
        node->found = true;
        int indent = 0;
        while (indent < line.size()
               && (line.at(indent) == QLatin1Char(' ') || line.at(indent) == QLatin1Char('\t'))) {
            ++indent;
        }
        node->keyIndent = indent;
        QString rest = child.captured(2).trimmed();
        if (!rest.isEmpty() && !rest.startsWith(QLatin1Char('#'))) {
            node->hasInlineValue = true;
            node->inlineValue = rest;
            return true;
        }
        for (int j = i + 1; j < lines.size(); ++j) {
            QString next = lines.at(j);
            if (next.endsWith(QLatin1Char('\r'))) {
                next.chop(1);
            }
            const QString nextTrimmed = next.trimmed();
            if (nextTrimmed.isEmpty()) {
                node->lines << QString();
                continue;
            }
            int nextIndent = 0;
            while (nextIndent < next.size()
                   && (next.at(nextIndent) == QLatin1Char(' ') || next.at(nextIndent) == QLatin1Char('\t'))) {
                ++nextIndent;
            }
            if (nextIndent <= node->keyIndent) {
                break;
            }
            node->lines << nextTrimmed;
        }
        return true;
    }
    return false;
}

/// 补丁块中顶层子键的标量文本（去引号、去行尾注释）；未找到或为 null/空返回 false。
bool findPatchScalar(const QByteArray &content, const QString &key, QString *value)
{
    PatchNode node;
    if (!findPatchNode(content, key, &node) || !node.hasInlineValue) {
        return false;
    }
    QString rest = node.inlineValue;
    if (rest.startsWith(QLatin1Char('#')) || rest.isEmpty()) {
        return false;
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

/// 解析 patch 块中某个键的 YAML 列表（块列表或内联 flow 列表）；返回 false 表示不是列表。
bool parsePatchList(const PatchNode &node, QStringList *items)
{
    items->clear();
    if (node.hasInlineValue) {
        QString value = node.inlineValue;
        const int comment = value.indexOf(QStringLiteral(" #"));
        if (comment >= 0) {
            value = value.left(comment).trimmed();
        }
        if (!value.startsWith(QLatin1Char('[')) || !value.endsWith(QLatin1Char(']'))) {
            return false;
        }
        const QString inner = value.mid(1, value.size() - 2).trimmed();
        if (inner.isEmpty()) {
            return true;
        }
        const QStringList parts = inner.split(QLatin1Char(','));
        for (QString part : parts) {
            part = part.trimmed();
            if (part.size() >= 2
                && ((part.startsWith(QLatin1Char('"')) && part.endsWith(QLatin1Char('"')))
                    || (part.startsWith(QLatin1Char('\'')) && part.endsWith(QLatin1Char('\''))))) {
                part = part.mid(1, part.size() - 2);
            }
            items->append(part);
        }
        return true;
    }
    for (const QString &raw : node.lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line == QLatin1String("-")) {
            items->append(QString());
            continue;
        }
        if (!line.startsWith(QStringLiteral("- "))) {
            return false;
        }
        QString item = line.mid(2).trimmed();
        if (item.startsWith(QLatin1Char('#'))) {
            continue; // 被注释掉的列表项
        }
        const int comment = item.indexOf(QStringLiteral(" #"));
        if (comment >= 0) {
            item = item.left(comment).trimmed();
        }
        if (item.size() >= 2
            && ((item.startsWith(QLatin1Char('"')) && item.endsWith(QLatin1Char('"')))
                || (item.startsWith(QLatin1Char('\'')) && item.endsWith(QLatin1Char('\''))))) {
            item = item.mid(1, item.size() - 2);
        }
        items->append(item);
    }
    return true;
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

/// 列表项渲染为补丁值：每行 `- <item>`。
QString renderListYaml(const QStringList &items)
{
    QStringList lines;
    lines.reserve(items.size());
    for (const QString &item : items) {
        lines << (QStringLiteral("- ") + item);
    }
    return lines.join(QLatin1Char('\n'));
}

QString fuzzyRuleAt(int index)
{
    return QString::fromLatin1(t9FuzzyRules().at(index).rule);
}

/// 从 key_binder/bindings 的列表项中读取 accept/send。
/// 同时识别 `{accept: X, send: Y, ...}` 与新版 `{accept: X, send_sequence: "...", ...}`：
/// 旧用户配置中的 send_sequence 项必须能被 load() 完整读取，再由 apply() 按当前
/// librime 版本迁移重写；仅 accept 无 send/send_sequence 的项不视为映射。
bool parseBindingMap(const QString &item, QString *accept, QString *send)
{
    static const QRegularExpression acceptRe(QStringLiteral("\\baccept:\\s*([A-Za-z0-9_+]+)"));
    static const QRegularExpression sendRe(QStringLiteral("\\bsend:\\s*([A-Za-z0-9_+]+)"));
    static const QRegularExpression sequenceRe(QStringLiteral("\\bsend_sequence:\\s*\"([^\"]*)\""));
    if (!item.startsWith(QLatin1Char('{')) || !item.endsWith(QLatin1Char('}'))) {
        return false;
    }
    const auto a = acceptRe.match(item);
    if (!a.hasMatch()) {
        return false;
    }
    const auto s = sendRe.match(item);
    const auto seq = sequenceRe.match(item);
    if (!s.hasMatch() && !seq.hasMatch()) {
        return false;
    }
    *accept = a.captured(1);
    *send = s.hasMatch() ? s.captured(1) : seq.captured(1);
    return true;
}

} // namespace

const QList<T9FuzzyRule> &t9FuzzyRules()
{
    static const QList<T9FuzzyRule> rules = {
        {"zh, ch, sh => z, c, s", "derive/^([zcs])h/$1/"},
        {"z, c, s => zh, ch, sh", "derive/^([zcs])([^h])/$1h$2/"},
        {"n => l", "derive/^n/l/"},
        {"l => n", "derive/^l/n/"},
        {"r => l", "derive/^r/l/"},
        {"ren => yin, reng => ying", "derive/^ren/yin/"},
        {"r => y", "derive/^r/y/"},
        {"hu => fu", "derive/^hu$/fu/"},
        {"hong => feng", "derive/^hong$/feng/"},
        {"hui => fei, hun => fen", "derive/^hu([in])$/fe$1/"},
        {"fa => hua", "derive/^f([ao])/hu$1/"},
        {"meng = mong", "derive/^([bpmf])eng$/$1ong/"},
        {"en => eng, in => ing", "derive/([ei])n$/$1ng/"},
        {"eng => en, ing => in", "derive/([ei])ng$/$1n/"},
        {"un => iong", "derive/^un/iong/"},
        {"iong => un", "derive/^iong/un/"},
        {"an => ang", "derive/^an/ang/"},
        {"ian => iang", "derive/^ian/iang/"},
        {"uan => uang", "derive/^uan/uang/"},
    };
    return rules;
}

bool T9Settings::operator==(const T9Settings &other) const
{
    return learning == other.learning && combine == other.combine && spellingHints == other.spellingHints
        && completion == other.completion && emoji == other.emoji && kaomoji == other.kaomoji
        && duoyima == other.duoyima && delimiter == other.delimiter && arrow == other.arrow
        && fuzzy == other.fuzzy && pageSize == other.pageSize && digitCode == other.digitCode;
}

QStringList SettingsStore::managedSchemaKeys()
{
    return {
        kKeyLearning,
        kKeyCombine,
        kKeyHints,
        kKeyCompletion,
        kKeyEmoji,
        kKeyKaomoji,
        kKeyDelimiter,
        kKeyAlgebra,
        kKeyBindings,
    };
}

QStringList SettingsStore::managedDefaultKeys()
{
    return {kKeyPageSize};
}

QStringList SettingsStore::algebraLines(const T9Settings &settings)
{
    QStringList lines = baseAlgebraRules();
    if (settings.duoyima) {
        lines << kDuoyimaRule;
    }
    for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
        if (settings.fuzzy.at(static_cast<size_t>(i))) {
            lines << fuzzyRuleAt(i);
        }
    }
    for (char letter = 'a'; letter <= 'z'; ++letter) {
        lines << QStringLiteral("xform/^%1/%2/").arg(QLatin1Char(letter)).arg(digitForLetter(letter));
    }
    if (settings.delimiter == T9DelimiterMode::Filter) {
        lines << kFilterLeadingXform;
    }
    for (char letter = 'a'; letter <= 'z'; ++letter) {
        lines << QStringLiteral("xform/%1/%2/").arg(QLatin1Char(letter)).arg(digitForLetter(letter));
    }
    if (settings.delimiter == T9DelimiterMode::Filter) {
        lines << kFilterTrailingXform;
    }
    return lines;
}

QStringList SettingsStore::bindingsLines(const T9Settings &settings, const QString &librimeVersion)
{
    static const QList<QPair<int, QString>> kKeypadNavKeys = {
        {1, QStringLiteral("KP_End")},   {2, QStringLiteral("KP_Down")},
        {3, QStringLiteral("KP_Next")},  {4, QStringLiteral("KP_Left")},
        {5, QStringLiteral("KP_Begin")}, {6, QStringLiteral("KP_Right")},
        {7, QStringLiteral("KP_Home")},  {8, QStringLiteral("KP_Up")},
        {9, QStringLiteral("KP_Prior")},
    };
    QStringList lines;
    // 小键盘数字（num_<num>）用于输入 T9 编码。UOS/Onboard 在 NumLock 关闭时
    // 会附带 Shift 发送 Shift+KP_<num>；NumLock 开启时 Onboard 仍附带 Shift 发送
    // KP_End/KP_Home 等导航键；物理小键盘 NumLock 关闭时发送无修饰的导航键。
    // 这些变体统一映射为编码数字，避免编码键落到主键区数字上。
    lines << QStringLiteral("{accept: KP_0, send: space, when: has_menu}");
    lines << QStringLiteral("{accept: Shift+KP_0, send: space, when: has_menu}");
    lines << QStringLiteral("{accept: KP_Insert, send: space, when: has_menu}");
    lines << QStringLiteral("{accept: Shift+KP_Insert, send: space, when: has_menu}");
    for (const auto &nav : kKeypadNavKeys) {
        const int n = nav.first;
        const QString &navKey = nav.second;
        lines << QStringLiteral("{accept: KP_%1, send: %1, when: always}").arg(n);
        lines << QStringLiteral("{accept: Shift+KP_%1, send: %1, when: always}").arg(n);
        lines << QStringLiteral("{accept: %1, send: %2, when: always}").arg(navKey).arg(n);
        lines << QStringLiteral("{accept: Shift+%1, send: %2, when: always}").arg(navKey).arg(n);
    }
    for (int n = 1; n <= 9; ++n) {
        lines << QStringLiteral("{accept: %1, send: KP_%1, when: has_menu}").arg(n);
    }
    // 数字键直接上屏：按 captain 裁决（captain-ruling-fc03.md），librime <1.5 或版本未知
    // 时禁用 send_sequence，且主键区 1–9 仅映射为 KP_N 选择候选（不得再以 send: N 进入
    // speller 输入编码）；1.4.0 缺少 send_sequence 导致无候选时无法直接上屏原始数字的差距
    // 已在 impl/core/report.md 如实登记。librime >=1.5 保持原 send_sequence 绑定不变。
    if (rimeSupportsSendSequence(librimeVersion)) {
        for (int n = 1; n <= 9; ++n) {
            lines << QStringLiteral("{accept: %1, send_sequence: \"{%1}{Return}\", when: always}").arg(n);
        }
        lines << QStringLiteral("{accept: 0, send_sequence: \"{0}{Return}\", when: always}");
    } else {
        for (int n = 1; n <= 9; ++n) {
            lines << QStringLiteral("{accept: %1, send: KP_%1, when: always}").arg(n);
        }
        lines << QStringLiteral("{accept: 0, send: 0, when: always}");
    }
    lines << QStringLiteral("{accept: KP_Divide, send: Page_Up, when: has_menu}");
    lines << QStringLiteral("{accept: KP_Multiply, send: Page_Down, when: has_menu}");
    lines << QStringLiteral("{accept: KP_Subtract, send: Up, when: has_menu}");
    lines << QStringLiteral("{accept: KP_Add, send: Down, when: has_menu}");
    if (settings.arrow == T9ArrowMode::Paging) {
        lines << QStringLiteral("{accept: Left, send: Page_Up, when: has_menu}");
        lines << QStringLiteral("{accept: Right, send: Page_Down, when: has_menu}");
    } else {
        lines << QStringLiteral("{accept: Left, send: Left, when: has_menu}");
        lines << QStringLiteral("{accept: Right, send: Right, when: has_menu}");
    }
    for (const QString &decimalKey : {QStringLiteral("KP_Decimal"), QStringLiteral("Shift+KP_Decimal"),
                                     QStringLiteral("KP_Delete"), QStringLiteral("Shift+KP_Delete")}) {
        lines << QStringLiteral("{accept: %1, send: BackSpace, when: composing}").arg(decimalKey);
        lines << QStringLiteral("{accept: %1, send: BackSpace, when: has_menu}").arg(decimalKey);
    }
    lines << QStringLiteral("{accept: KP_Enter, send: Return, when: has_menu}");
    return lines;
}

/// 探测当前 librime 版本（与 Environment 探测一致）；失败返回空串，
/// 按 captain 裁决空版本走 1.4.0 兼容的 send: 分支。
QString SettingsStore::detectLibraryVersion() const
{
    Environment environment;
    return environment.rime.librimeVersion;
}

QString SettingsStore::delimiterYaml(const T9Settings &settings)
{
    return settings.delimiter == T9DelimiterMode::Filter ? QStringLiteral("\"\"") : QStringLiteral("\"7\"");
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
        result.error = tr("未检测到 fcitx 框架（fcitx5 / fcitx4），无法定位 Rime 用户目录");
        return result;
    }
    const QString dir = rimeUserDir();
    if (dir.isEmpty()) {
        result.ok = false;
        result.error = tr("无法确定 Rime 用户目录");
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
        // 1.1 布尔开关
        struct BoolBinding {
            const QString &key;
            bool *field;
            bool defaultValue;
        };
        const BoolBinding bools[] = {
            {kKeyLearning, &result.settings.learning, true},
            {kKeyCombine, &result.settings.combine, true},
            {kKeyCompletion, &result.settings.completion, false},
            {kKeyEmoji, &result.settings.emoji, true},
            {kKeyKaomoji, &result.settings.kaomoji, false},
        };
        for (const BoolBinding &binding : bools) {
            QString raw;
            if (!findPatchScalar(content, binding.key, &raw)) {
                continue;
            }
            bool parsed = false;
            if (!parseYamlBool(raw, &parsed)) {
                result.warnings << tr("%1 的值“%2”无法识别，按默认（%3）处理")
                                       .arg(binding.key, raw,
                                            binding.defaultValue ? tr("开启") : tr("关闭"));
                continue;
            }
            *binding.field = parsed;
        }

        // 1.2 编码提示：99 开 / 0 关（兼容 bool 写法）
        {
            QString raw;
            if (findPatchScalar(content, kKeyHints, &raw)) {
                bool ok = false;
                const int n = raw.trimmed().toInt(&ok);
                if (ok) {
                    result.settings.spellingHints = n > 0;
                } else {
                    bool b = false;
                    if (parseYamlBool(raw, &b)) {
                        result.settings.spellingHints = b;
                    } else {
                        result.warnings << tr("%1 的值“%2”无法识别，按默认（开启）处理")
                                               .arg(kKeyHints, raw);
                    }
                }
            }
        }

        // 1.3 7 键分隔符
        bool delimiterFound = false;
        bool delimiterEmpty = false;
        {
            QString raw;
            delimiterFound = findPatchScalar(content, kKeyDelimiter, &raw);
            if (delimiterFound) {
                if (raw.isEmpty()) {
                    delimiterEmpty = true;
                } else if (raw != QLatin1String("7")) {
                    result.warnings << tr("%1 的值“%2”不是 T9 模板值（7），按 7 键分隔展示；"
                                          "下次应用会整表重写")
                                           .arg(kKeyDelimiter, raw);
                }
            }
        }

        // 1.4 speller/algebra：按模板比对，非模板内容保守展示且不静默清空
        bool algebraTemplateOk = false;
        T9Settings algebraSettings;
        bool algebraHasFilterXforms = false;
        PatchNode algebraNode;
        const bool algebraFound = findPatchNode(content, kKeyAlgebra, &algebraNode);
        if (algebraFound) {
            QStringList items;
            if (!parsePatchList(algebraNode, &items)) {
                result.warnings << tr("%1 不是可识别的 T9 规则列表，按保守值展示（模糊音全关、"
                                      "多一码关、7 键分隔）；下次应用会整表重写")
                                       .arg(kKeyAlgebra);
            } else {
                algebraSettings = T9Settings::defaults();
                algebraSettings.duoyima = items.contains(kDuoyimaRule);
                for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
                    algebraSettings.fuzzy.at(static_cast<size_t>(i)) =
                        items.contains(fuzzyRuleAt(i));
                }
                const bool leading = items.contains(kFilterLeadingXform);
                const bool trailing = items.contains(kFilterTrailingXform);
                algebraHasFilterXforms = leading && trailing;
                algebraSettings.delimiter = (delimiterEmpty && algebraHasFilterXforms)
                    ? T9DelimiterMode::Filter
                    : T9DelimiterMode::Separator;
                if (items != algebraLines(algebraSettings)) {
                    result.warnings << tr("%1 与 T9 模板不一致，按保守值展示（模糊音全关、"
                                          "多一码关、7 键分隔）；下次应用会整表重写")
                                           .arg(kKeyAlgebra);
                } else {
                    algebraTemplateOk = true;
                }
            }
        }
        if (delimiterEmpty && !algebraHasFilterXforms) {
            result.warnings << tr("%1 为空，但 %2 缺少 7 键筛选规则（xform/^;/7/ 与 xform/;/7/），"
                                  "按 7 键分隔展示")
                                   .arg(kKeyDelimiter, kKeyAlgebra);
        }
        if (!delimiterEmpty && algebraHasFilterXforms) {
            result.warnings << tr("%1 包含 7 键筛选规则，但 %2 不是空字符串，按 7 键分隔展示")
                                   .arg(kKeyAlgebra, kKeyDelimiter);
        }
        if (algebraTemplateOk) {
            result.settings.fuzzy = algebraSettings.fuzzy;
            result.settings.duoyima = algebraSettings.duoyima;
            result.settings.delimiter = algebraSettings.delimiter;
        } else {
            result.settings.fuzzy.fill(false);
            result.settings.duoyima = false;
            result.settings.delimiter = T9DelimiterMode::Separator;
        }

        // 1.5 key_binder/bindings：仅读取 Left/Right 的 send，其余按模板比对
        PatchNode bindingsNode;
        if (findPatchNode(content, kKeyBindings, &bindingsNode)) {
            QStringList items;
            T9ArrowMode arrow = T9ArrowMode::Cursor;
            bool usable = false;
            if (parsePatchList(bindingsNode, &items)) {
                bool foundLeft = false;
                bool foundRight = false;
                bool allMaps = true;
                QString leftSend;
                QString rightSend;
                for (const QString &item : items) {
                    QString accept;
                    QString send;
                    if (!parseBindingMap(item, &accept, &send)) {
                        allMaps = false;
                        break;
                    }
                    if (accept == QLatin1String("Left")) {
                        foundLeft = true;
                        leftSend = send;
                    } else if (accept == QLatin1String("Right")) {
                        foundRight = true;
                        rightSend = send;
                    }
                }
                if (allMaps && foundLeft && foundRight) {
                    const bool leftPaging = leftSend == QLatin1String("Page_Up");
                    const bool rightPaging = rightSend == QLatin1String("Page_Down");
                    const bool leftCursor = leftSend == QLatin1String("Left");
                    const bool rightCursor = rightSend == QLatin1String("Right");
                    if (leftPaging && rightPaging) {
                        arrow = T9ArrowMode::Paging;
                    } else if (leftCursor && rightCursor) {
                        arrow = T9ArrowMode::Cursor;
                    } else {
                        allMaps = false;
                    }
                    if (allMaps) {
                        T9Settings candidate = T9Settings::defaults();
                        candidate.arrow = arrow;
                        // 读取旧用户配置中的 10 条 send_sequence 时按其版本模板比对，
                        // 使 load() 能识别旧模板；apply() 会按当前版本重写为对应绑定。
                        usable = items == bindingsLines(candidate, QStringLiteral("1.17.0"))
                            || items == bindingsLines(candidate, QStringLiteral("1.4.0"));
                    }
                } else {
                    allMaps = false;
                }
            }
            if (!usable) {
                result.warnings << tr("%1 与 T9 模板不一致，按方向键控制光标展示；下次应用会整表重写")
                                       .arg(kKeyBindings);
                result.settings.arrow = T9ArrowMode::Cursor;
            } else {
                result.settings.arrow = arrow;
            }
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
                result.warnings << tr("menu/page_size 的值“%1”超出 1..9 或无法解析，按默认 9 处理")
                                       .arg(raw);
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
        QString stripped;
        for (const QChar ch : raw) {
            if (!ch.isSpace()) {
                stripped.append(ch);
            }
        }
        if (stripped == QLatin1String("1")) {
            result.settings.digitCode = true;
        } else if (stripped.isEmpty() || stripped == QLatin1String("0")) {
            result.settings.digitCode = false;
        } else {
            result.warnings << tr("bmzs.txt 内容不是 1 或 0（实际“%1”），按拼音编码处理")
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
            *error = tr("候选数量必须在 1 到 9 之间（当前 %1）").arg(input.pageSize);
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
        result.error = tr("未检测到 fcitx 框架（fcitx5 / fcitx4），无法写入 Rime 用户配置");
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
        result.error = tr("无法确定 Rime 用户目录");
        return result;
    }
    if (!QDir().mkpath(dir)) {
        result.error = tr("无法创建 Rime 用户目录：%1").arg(dir);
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
        {kKeyEmoji, yamlBool(normalized.emoji)},
        {kKeyKaomoji, yamlBool(normalized.kaomoji)},
        {kKeyDelimiter, delimiterYaml(normalized)},
        {kKeyAlgebra, renderListYaml(algebraLines(normalized))},
        {kKeyBindings, renderListYaml(bindingsLines(normalized, detectLibraryVersion()))},
    };
    QByteArray schemaMerged;
    if (!RimeCustomPatch::merge(schemaExisting, schemaEntries, &schemaMerged, &result.error)) {
        result.error = tr("生成 %1 失败：%2").arg(kSchemaCustomFile, result.error);
        return result;
    }

    const QList<RimePatchEntry> defaultEntries = {{kKeyPageSize, QString::number(normalized.pageSize)}};
    QByteArray defaultMerged;
    if (!RimeCustomPatch::merge(defaultExisting, defaultEntries, &defaultMerged, &result.error)) {
        result.error = tr("生成 %1 失败：%2").arg(kDefaultCustomFile, result.error);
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
