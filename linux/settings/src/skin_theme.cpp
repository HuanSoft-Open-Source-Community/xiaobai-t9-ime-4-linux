// SPDX-License-Identifier: GPL-3.0-or-later
// classicui 主题模型实现。详见 skin_theme.h。
#include "skin_theme.h"

#include "skin_ini.h"

#include <QRegularExpression>
#include <QSet>
#include <QVector>

namespace t9 {

namespace {

enum class ValueKind {
    Color,
    Bool,
    Int,
    Enum,
    String,
};

struct KeyDef {
    QString path;
    QString def;
};

QVector<KeyDef> buildKeyDefs()
{
    QVector<KeyDef> defs;
    auto add = [&defs](const QString &path, const QString &def) {
        defs.push_back({path, def});
    };
    auto addBox = [&add](const QString &prefix) {
        add(prefix + QStringLiteral("Left"), QStringLiteral("0"));
        add(prefix + QStringLiteral("Right"), QStringLiteral("0"));
        add(prefix + QStringLiteral("Top"), QStringLiteral("0"));
        add(prefix + QStringLiteral("Bottom"), QStringLiteral("0"));
    };
    auto addImageGroup = [&add, &addBox](const QString &g) {
        add(g + QStringLiteral("/Image"), QString());
        add(g + QStringLiteral("/Color"), QStringLiteral("#ffffffff"));
        add(g + QStringLiteral("/BorderColor"), QStringLiteral("#ffffff00"));
        add(g + QStringLiteral("/BorderWidth"), QStringLiteral("0"));
        add(g + QStringLiteral("/Overlay"), QString());
        add(g + QStringLiteral("/Gravity"), QStringLiteral("Top Left"));
        add(g + QStringLiteral("/OverlayOffsetX"), QStringLiteral("0"));
        add(g + QStringLiteral("/OverlayOffsetY"), QStringLiteral("0"));
        add(g + QStringLiteral("/HideOverlayIfOversize"), QStringLiteral("False"));
        addBox(g + QStringLiteral("/Margin/"));
        addBox(g + QStringLiteral("/OverlayClipMargin/"));
    };

    // Metadata
    add(QStringLiteral("Metadata/Name"), QString());
    add(QStringLiteral("Metadata/Name[zh_CN]"), QString());
    add(QStringLiteral("Metadata/Description"), QString());
    add(QStringLiteral("Metadata/Description[zh_CN]"), QString());
    add(QStringLiteral("Metadata/Version"), QStringLiteral("1"));
    add(QStringLiteral("Metadata/Author"), QString());

    // InputPanel
    add(QStringLiteral("InputPanel/NormalColor"), QStringLiteral("#000000ff"));
    add(QStringLiteral("InputPanel/HighlightColor"), QStringLiteral("#ffffffff"));
    add(QStringLiteral("InputPanel/HighlightBackgroundColor"), QStringLiteral("#a5a5a5ff"));
    add(QStringLiteral("InputPanel/HighlightCandidateColor"), QStringLiteral("#ffffffff"));
    add(QStringLiteral("InputPanel/EnableBlur"), QStringLiteral("False"));
    add(QStringLiteral("InputPanel/BlurMask"), QString());
    add(QStringLiteral("InputPanel/FullWidthHighlight"), QStringLiteral("True"));
    add(QStringLiteral("InputPanel/PageButtonAlignment"), QStringLiteral("Bottom"));
    addBox(QStringLiteral("InputPanel/BlurMargin/"));
    addBox(QStringLiteral("InputPanel/ContentMargin/"));
    addBox(QStringLiteral("InputPanel/TextMargin/"));
    addBox(QStringLiteral("InputPanel/ShadowMargin/"));
    addImageGroup(QStringLiteral("InputPanel/Background"));
    addImageGroup(QStringLiteral("InputPanel/Highlight"));
    addBox(QStringLiteral("InputPanel/Highlight/HighlightClickMargin/"));
    add(QStringLiteral("InputPanel/PrevPage/Image"), QString());
    addBox(QStringLiteral("InputPanel/PrevPage/ClickMargin/"));
    add(QStringLiteral("InputPanel/NextPage/Image"), QString());
    addBox(QStringLiteral("InputPanel/NextPage/ClickMargin/"));

    // Menu
    add(QStringLiteral("Menu/NormalColor"), QStringLiteral("#000000ff"));
    add(QStringLiteral("Menu/HighlightCandidateColor"), QStringLiteral("#ffffffff"));
    add(QStringLiteral("Menu/Spacing"), QStringLiteral("0"));
    addBox(QStringLiteral("Menu/ContentMargin/"));
    addBox(QStringLiteral("Menu/TextMargin/"));
    addImageGroup(QStringLiteral("Menu/Background"));
    addImageGroup(QStringLiteral("Menu/Highlight"));
    addImageGroup(QStringLiteral("Menu/Separator"));
    addImageGroup(QStringLiteral("Menu/CheckBox"));
    addImageGroup(QStringLiteral("Menu/SubMenu"));
    return defs;
}

const QVector<KeyDef> &keyDefs()
{
    static const QVector<KeyDef> defs = buildKeyDefs();
    return defs;
}

QString lastSegment(const QString &path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? path : path.mid(slash + 1);
}

ValueKind valueKind(const QString &path)
{
    const QString last = lastSegment(path);
    if (last == QLatin1String("PageButtonAlignment") || last == QLatin1String("Gravity")) {
        return ValueKind::Enum;
    }
    if (last == QLatin1String("Version") || last == QLatin1String("Spacing") || last == QLatin1String("BorderWidth")
        || last == QLatin1String("OverlayOffsetX") || last == QLatin1String("OverlayOffsetY")
        || ((last == QLatin1String("Left") || last == QLatin1String("Right") || last == QLatin1String("Top")
             || last == QLatin1String("Bottom"))
            && path.contains(QLatin1String("Margin")))) {
        return ValueKind::Int;
    }
    if (last == QLatin1String("EnableBlur") || last == QLatin1String("FullWidthHighlight")
        || last == QLatin1String("HideOverlayIfOversize")) {
        return ValueKind::Bool;
    }
    if (last.endsWith(QLatin1String("Color"))) {
        return ValueKind::Color;
    }
    return ValueKind::String;
}

const QStringList &pageButtonAlignments()
{
    static const QStringList values = {
        QStringLiteral("Top"),        QStringLiteral("First Candidate"), QStringLiteral("Center"),
        QStringLiteral("Last Candidate"), QStringLiteral("Bottom"),
    };
    return values;
}

const QStringList &gravities()
{
    static const QStringList values = {
        QStringLiteral("Top Left"),     QStringLiteral("Top Center"),    QStringLiteral("Top Right"),
        QStringLiteral("Center Left"),  QStringLiteral("Center"),        QStringLiteral("Center Right"),
        QStringLiteral("Bottom Left"),  QStringLiteral("Bottom Center"), QStringLiteral("Bottom Right"),
    };
    return values;
}

bool isEnumValueAllowed(const QString &path, const QString &value, QString *canonical = nullptr)
{
    const QString last = lastSegment(path);
    const QStringList &allowed = (last == QLatin1String("Gravity")) ? gravities() : pageButtonAlignments();
    for (const QString &candidate : allowed) {
        if (candidate.compare(value, Qt::CaseInsensitive) == 0) {
            if (canonical) {
                *canonical = candidate;
            }
            return true;
        }
    }
    return false;
}

bool isSafeImageFileName(const QString &name)
{
    if (name.isEmpty() || name.size() > 128) {
        return false;
    }
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    if (!re.match(name).hasMatch()) {
        return false;
    }
    if (!name.endsWith(QLatin1String(".png"), Qt::CaseInsensitive)) {
        return false;
    }
    return true;
}

bool isAccentToken(const QString &token)
{
    return skinAccentColorFieldTokens().contains(token);
}

QString stripControlChars(const QString &value)
{
    QString out;
    out.reserve(value.size());
    for (const QChar c : value) {
        const ushort u = c.unicode();
        if (u < 0x20 || u == 0x7f) {
            continue;
        }
        out += c;
    }
    return out;
}

QStringList nativeBorderCheckGroups()
{
    return {
        QStringLiteral("InputPanel/Background"), QStringLiteral("InputPanel/Highlight"),
        QStringLiteral("Menu/Background"),      QStringLiteral("Menu/Highlight"),
        QStringLiteral("Menu/Separator"),       QStringLiteral("Menu/CheckBox"),
        QStringLiteral("Menu/SubMenu"),
    };
}

const char *const kPresetIds[] = {
    "xiaobai-t9-qinglang-light",
    "xiaobai-t9-qinglang-dark",
    "xiaobai-t9-contrast-light",
    "xiaobai-t9-contrast-dark",
};

} // namespace

// ---------------------------------------------------------------------------
// 角色与模式
// ---------------------------------------------------------------------------

QString skinRoleId(SkinImageRole role)
{
    switch (role) {
    case SkinImageRole::Panel:
        return QStringLiteral("panel");
    case SkinImageRole::Highlight:
        return QStringLiteral("highlight");
    case SkinImageRole::PrevPage:
        return QStringLiteral("prev");
    case SkinImageRole::NextPage:
        return QStringLiteral("next");
    case SkinImageRole::MenuBackground:
        return QStringLiteral("menu-bg");
    case SkinImageRole::MenuHighlight:
        return QStringLiteral("menu-highlight");
    case SkinImageRole::CheckBox:
        return QStringLiteral("check");
    case SkinImageRole::SubMenu:
        return QStringLiteral("arrow");
    }
    return QString();
}

QString skinRoleFileName(SkinImageRole role)
{
    return skinRoleId(role) + QLatin1String(".png");
}

QString skinRoleGroupPath(SkinImageRole role)
{
    switch (role) {
    case SkinImageRole::Panel:
        return QStringLiteral("InputPanel/Background");
    case SkinImageRole::Highlight:
        return QStringLiteral("InputPanel/Highlight");
    case SkinImageRole::PrevPage:
        return QStringLiteral("InputPanel/PrevPage");
    case SkinImageRole::NextPage:
        return QStringLiteral("InputPanel/NextPage");
    case SkinImageRole::MenuBackground:
        return QStringLiteral("Menu/Background");
    case SkinImageRole::MenuHighlight:
        return QStringLiteral("Menu/Highlight");
    case SkinImageRole::CheckBox:
        return QStringLiteral("Menu/CheckBox");
    case SkinImageRole::SubMenu:
        return QStringLiteral("Menu/SubMenu");
    }
    return QString();
}

QString skinRoleImageKey(SkinImageRole role)
{
    return skinRoleGroupPath(role) + QStringLiteral("/Image");
}

QString skinRoleMarginPrefix(SkinImageRole role)
{
    switch (role) {
    case SkinImageRole::PrevPage:
    case SkinImageRole::NextPage:
        return skinRoleGroupPath(role) + QStringLiteral("/ClickMargin/");
    default:
        return skinRoleGroupPath(role) + QStringLiteral("/Margin/");
    }
}

bool skinRoleFromId(const QString &id, SkinImageRole *role)
{
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole candidate = static_cast<SkinImageRole>(i);
        if (skinRoleId(candidate) == id) {
            if (role) {
                *role = candidate;
            }
            return true;
        }
    }
    return false;
}

QString skinImageModeId(SkinImageMode mode)
{
    switch (mode) {
    case SkinImageMode::Generated:
        return QStringLiteral("generated");
    case SkinImageMode::Native:
        return QStringLiteral("native");
    case SkinImageMode::Custom:
        return QStringLiteral("custom");
    }
    return QString();
}

bool skinImageModeFromId(const QString &id, SkinImageMode *mode)
{
    if (id == QLatin1String("generated")) {
        if (mode) {
            *mode = SkinImageMode::Generated;
        }
        return true;
    }
    if (id == QLatin1String("native")) {
        if (mode) {
            *mode = SkinImageMode::Native;
        }
        return true;
    }
    if (id == QLatin1String("custom")) {
        if (mode) {
            *mode = SkinImageMode::Custom;
        }
        return true;
    }
    return false;
}

bool SkinRoleRecipe::operator==(const SkinRoleRecipe &other) const
{
    return shadow == other.shadow && shadowDx == other.shadowDx && shadowDy == other.shadowDy
           && shadowBlur == other.shadowBlur && shadowColor == other.shadowColor && radius == other.radius
           && borderWidth == other.borderWidth && fill == other.fill && border == other.border;
}

const QStringList &skinAccentColorFieldTokens()
{
    static const QStringList tokens = {
        QStringLiteral("Input Panel Border"),
        QStringLiteral("Input Panel Highlight Candidate Background"),
        QStringLiteral("Input Panel Highlight Candidate Border"),
        QStringLiteral("Input Panel Highlight"),
        QStringLiteral("Input Panel Background"),
        QStringLiteral("Menu Background"),
        QStringLiteral("Menu Border"),
        QStringLiteral("Menu Selected Item Background"),
        QStringLiteral("Menu Selected Item Border"),
        QStringLiteral("Menu Separator"),
    };
    return tokens;
}

// ---------------------------------------------------------------------------
// SkinTheme
// ---------------------------------------------------------------------------

SkinTheme::SkinTheme()
{
    for (const KeyDef &d : keyDefs()) {
        values_.insert(d.path, d.def);
    }
}

const QStringList &SkinTheme::knownKeys()
{
    static const QStringList keys = [] {
        QStringList list;
        list.reserve(keyDefs().size());
        for (const KeyDef &d : keyDefs()) {
            list.append(d.path);
        }
        return list;
    }();
    return keys;
}

bool SkinTheme::isKnownKey(const QString &path)
{
    for (const KeyDef &d : keyDefs()) {
        if (d.path == path) {
            return true;
        }
    }
    return false;
}

QString SkinTheme::defaultValue(const QString &path)
{
    for (const KeyDef &d : keyDefs()) {
        if (d.path == path) {
            return d.def;
        }
    }
    return QString();
}

SkinTheme SkinTheme::defaults()
{
    return SkinTheme();
}

QString SkinTheme::normalizeColor(const QString &value, bool *ok)
{
    if (ok) {
        *ok = false;
    }
    const QString s = value.trimmed();
    if (!s.startsWith(QLatin1Char('#'))) {
        return QString();
    }
    const QString hex = s.mid(1);
    if (hex.size() != 6 && hex.size() != 8) {
        return QString();
    }
    for (const QChar c : hex) {
        const ushort u = c.toLower().unicode();
        if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f'))) {
            return QString();
        }
    }
    QString out = hex.toLower();
    if (out.size() == 6) {
        out += QLatin1String("ff");
    }
    if (ok) {
        *ok = true;
    }
    return QStringLiteral("#") + out;
}

QString SkinTheme::formatColor(const QColor &color)
{
    if (!color.isValid()) {
        return QString();
    }
    return QStringLiteral("#%1%2%3%4")
        .arg(color.red(), 2, 16, QLatin1Char('0'))
        .arg(color.green(), 2, 16, QLatin1Char('0'))
        .arg(color.blue(), 2, 16, QLatin1Char('0'))
        .arg(color.alpha(), 2, 16, QLatin1Char('0'));
}

QColor SkinTheme::toColor(const QString &value)
{
    bool ok = false;
    const QString normalized = normalizeColor(value, &ok);
    if (!ok) {
        return QColor();
    }
    const int r = normalized.mid(1, 2).toInt(nullptr, 16);
    const int g = normalized.mid(3, 2).toInt(nullptr, 16);
    const int b = normalized.mid(5, 2).toInt(nullptr, 16);
    const int a = normalized.mid(7, 2).toInt(nullptr, 16);
    return QColor(r, g, b, a);
}

QString SkinTheme::normalizeValue(const QString &path, const QString &value, bool *ok)
{
    if (ok) {
        *ok = false;
    }
    if (!isKnownKey(path)) {
        return QString();
    }
    const ValueKind kind = valueKind(path);
    const QString last = lastSegment(path);
    switch (kind) {
    case ValueKind::Color: {
        bool cok = false;
        const QString c = normalizeColor(value, &cok);
        if (!cok) {
            return QString();
        }
        if (ok) {
            *ok = true;
        }
        return c;
    }
    case ValueKind::Bool: {
        const QString v = value.trimmed();
        if (v.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
            if (ok) {
                *ok = true;
            }
            return QStringLiteral("True");
        }
        if (v.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) {
            if (ok) {
                *ok = true;
            }
            return QStringLiteral("False");
        }
        return QString();
    }
    case ValueKind::Int: {
        bool iok = false;
        const int n = value.trimmed().toInt(&iok, 10);
        if (!iok) {
            return QString();
        }
        if (last == QLatin1String("BorderWidth")) {
            if (n < 0 || n > 8) {
                return QString();
            }
        } else if (last == QLatin1String("Spacing")) {
            if (n < 0 || n > 96) {
                return QString();
            }
        } else if (last == QLatin1String("OverlayOffsetX") || last == QLatin1String("OverlayOffsetY")) {
            if (n < -4096 || n > 4096) {
                return QString();
            }
        } else if (last == QLatin1String("Version")) {
            if (n < 0 || n > 1000000) {
                return QString();
            }
        } else if (path.contains(QLatin1String("Margin"))) {
            if (n < 0 || n > 96) {
                return QString();
            }
        } else if (n < 0) {
            return QString();
        }
        if (ok) {
            *ok = true;
        }
        return QString::number(n);
    }
    case ValueKind::Enum: {
        const QString v = value.trimmed();
        QString canonical;
        if (!isEnumValueAllowed(path, v, &canonical)) {
            return QString();
        }
        if (ok) {
            *ok = true;
        }
        return canonical;
    }
    case ValueKind::String:
        break;
    }
    if (ok) {
        *ok = true;
    }
    return stripControlChars(value);
}

bool SkinTheme::normalize(QString *error, QStringList *warnings)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    for (const KeyDef &d : keyDefs()) {
        const QString raw = values_.contains(d.path) ? values_.value(d.path) : d.def;
        bool ok = false;
        const QString nv = normalizeValue(d.path, raw, &ok);
        if (!ok) {
            return fail(QStringLiteral("键 %1 的值 \"%2\" 非法").arg(d.path, raw));
        }
        values_.insert(d.path, nv);
    }
    if (values_.value(QStringLiteral("Metadata/Name")).trimmed().isEmpty()) {
        return fail(QStringLiteral("主题名称（Metadata/Name）不能为空"));
    }
    for (const QString &group : nativeBorderCheckGroups()) {
        const QString image = values_.value(group + QStringLiteral("/Image"));
        const int borderWidth = values_.value(group + QStringLiteral("/BorderWidth")).toInt();
        if (image.isEmpty() && borderWidth > 0) {
            const int marginMin = std::min({
                values_.value(group + QStringLiteral("/Margin/Left")).toInt(),
                values_.value(group + QStringLiteral("/Margin/Right")).toInt(),
                values_.value(group + QStringLiteral("/Margin/Top")).toInt(),
                values_.value(group + QStringLiteral("/Margin/Bottom")).toInt(),
            });
            if (borderWidth > marginMin) {
                return fail(QStringLiteral("原生模式 %1 的 BorderWidth(%2) 超过最小 Margin(%3)，边框无法完整显示")
                                .arg(group)
                                .arg(borderWidth)
                                .arg(marginMin));
            }
        }
    }
    for (const QString &key : {QStringLiteral("InputPanel/Background/Image"),
                               QStringLiteral("InputPanel/Background/Overlay"),
                               QStringLiteral("InputPanel/Highlight/Image"),
                               QStringLiteral("InputPanel/Highlight/Overlay"),
                               QStringLiteral("InputPanel/BlurMask"),
                               QStringLiteral("Menu/Background/Image"),
                               QStringLiteral("Menu/Background/Overlay"),
                               QStringLiteral("Menu/Highlight/Image"),
                               QStringLiteral("Menu/Highlight/Overlay"),
                               QStringLiteral("Menu/Separator/Image"),
                               QStringLiteral("Menu/Separator/Overlay"),
                               QStringLiteral("Menu/CheckBox/Image"),
                               QStringLiteral("Menu/CheckBox/Overlay"),
                               QStringLiteral("Menu/SubMenu/Image"),
                               QStringLiteral("Menu/SubMenu/Overlay"),
                               QStringLiteral("InputPanel/PrevPage/Image"),
                               QStringLiteral("InputPanel/NextPage/Image")}) {
        const QString name = values_.value(key);
        if (name.isEmpty()) {
            continue;
        }
        if (!isSafeImageFileName(name)) {
            return fail(QStringLiteral("键 %1 的图片文件名 \"%2\" 非法：仅允许主题目录内的安全 PNG 文件名")
                            .arg(key, name));
        }
    }
    QStringList deduped;
    for (const QString &token : accentFields_) {
        if (!isAccentToken(token)) {
            return fail(QStringLiteral("AccentColorField 值 \"%1\" 不是受支持的字段").arg(token));
        }
        if (deduped.contains(token)) {
            if (warnings) {
                warnings->append(QStringLiteral("AccentColorField 存在重复项 \"%1\"，已去重").arg(token));
            }
            continue;
        }
        deduped.append(token);
    }
    accentFields_ = deduped;
    return true;
}

bool SkinTheme::isValid(QString *error) const
{
    SkinTheme copy = *this;
    return copy.normalize(error);
}

QByteArray SkinTheme::serialize() const
{
    QByteArray out;
    QString currentSection;
    bool accentEmitted = accentFields_.isEmpty();
    auto sectionHeader = [&out](const QString &section) {
        out += '[' + section.toUtf8() + "]\n";
    };
    for (const KeyDef &d : keyDefs()) {
        const int slash = d.path.lastIndexOf(QLatin1Char('/'));
        const QString section = d.path.left(slash);
        const QString key = d.path.mid(slash + 1);
        if (section != currentSection) {
            if (section == QLatin1String("InputPanel") && !accentEmitted) {
                if (!out.isEmpty()) {
                    out += '\n';
                }
                sectionHeader(QStringLiteral("AccentColorField"));
                for (int i = 0; i < accentFields_.size(); ++i) {
                    out += QByteArray::number(i) + '=' + skinIniFormatValue(accentFields_[i]).toUtf8() + '\n';
                }
                accentEmitted = true;
            }
            if (!out.isEmpty()) {
                out += '\n';
            }
            sectionHeader(section);
            currentSection = section;
        }
        const QString value = values_.value(d.path, d.def);
        out += key.toUtf8() + '=' + skinIniFormatValue(value).toUtf8() + '\n';
    }
    return out;
}

QString SkinTheme::value(const QString &path) const
{
    if (!values_.contains(path)) {
        return defaultValue(path);
    }
    return values_.value(path);
}

bool SkinTheme::setValue(const QString &path, const QString &value)
{
    if (!isKnownKey(path)) {
        return false;
    }
    values_.insert(path, value);
    return true;
}

bool SkinTheme::parse(const QByteArray &content, SkinTheme *out, QString *error, QStringList *unknownKeys,
                      QStringList *warnings, bool lenient)
{
    if (!out) {
        if (error) {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    QString text = QString::fromUtf8(content);
    if (text.toUtf8() != content) {
        return fail(QStringLiteral("theme.conf 不是有效的 UTF-8 文本"));
    }
    if (text.contains(QChar(0))) {
        return fail(QStringLiteral("theme.conf 包含 NUL 字符"));
    }
    if (text.startsWith(QChar(0xFEFF))) {
        text.remove(0, 1);
    }

    SkinTheme theme = SkinTheme::defaults();
    QMap<QString, QString> raw;
    QMap<int, QString> accentMap;
    QStringList localUnknown;
    QStringList localWarnings;
    QSet<QString> unknownSet;
    QString section;
    const QStringList lines = text.split(QLatin1Char('\n'));
    int lineNo = 0;
    for (QString line : lines) {
        ++lineNo;
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        int i = 0;
        while (i < line.size() && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t'))) {
            ++i;
        }
        if (i >= line.size()) {
            continue;
        }
        const QChar c = line[i];
        if (c == QLatin1Char('#') || c == QLatin1Char(';')) {
            continue;
        }
        if (c == QLatin1Char('[')) {
            const int close = line.indexOf(QLatin1Char(']'), i + 1);
            if (close < 0) {
                return fail(QStringLiteral("第 %1 行：段名缺少 ]").arg(lineNo));
            }
            const QString name = line.mid(i + 1, close - i - 1).trimmed();
            if (name.isEmpty()) {
                return fail(QStringLiteral("第 %1 行：段名为空").arg(lineNo));
            }
            const QString rest = line.mid(close + 1).trimmed();
            if (!rest.isEmpty() && !rest.startsWith(QLatin1Char('#')) && !rest.startsWith(QLatin1Char(';'))) {
                return fail(QStringLiteral("第 %1 行：段名后存在非法内容").arg(lineNo));
            }
            section = name;
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='), i);
        if (eq < 0) {
            return fail(QStringLiteral("第 %1 行：不是合法的“键=值”").arg(lineNo));
        }
        const QString key = line.mid(i, eq - i).trimmed();
        if (key.isEmpty()) {
            return fail(QStringLiteral("第 %1 行：键名为空").arg(lineNo));
        }
        for (const QChar kc : key) {
            if (kc.isSpace() || kc.unicode() < 0x20 || kc.unicode() == 0x7f) {
                return fail(QStringLiteral("第 %1 行：键名非法").arg(lineNo));
            }
        }
        bool vok = false;
        const QString value = skinIniParseValue(line.mid(eq + 1), &vok);
        if (!vok) {
            return fail(QStringLiteral("第 %1 行：值引号未闭合或引号后存在多余内容").arg(lineNo));
        }
        if (section == QLatin1String("AccentColorField")) {
            bool iok = false;
            const int idx = key.toInt(&iok, 10);
            if (!iok || idx < 0 || QString::number(idx) != key) {
                if (!unknownSet.contains(section + QLatin1Char('/') + key)) {
                    unknownSet.insert(section + QLatin1Char('/') + key);
                    localUnknown.append(section + QLatin1Char('/') + key);
                }
                continue;
            }
            accentMap.insert(idx, value);
            continue;
        }
        const QString full = section.isEmpty() ? key : section + QLatin1Char('/') + key;
        if (!isKnownKey(full)) {
            if (!unknownSet.contains(full)) {
                unknownSet.insert(full);
                localUnknown.append(full);
            }
            continue;
        }
        raw.insert(full, value);
    }

    for (auto it = raw.constBegin(); it != raw.constEnd(); ++it) {
        bool ok = false;
        const QString nv = normalizeValue(it.key(), it.value(), &ok);
        if (!ok) {
            if (!lenient) {
                return fail(QStringLiteral("键 %1 的值 \"%2\" 非法").arg(it.key(), it.value()));
            }
            localWarnings.append(QStringLiteral("键 %1 的值 \"%2\" 非法，已回退默认值").arg(it.key(), it.value()));
            continue;
        }
        theme.values_.insert(it.key(), nv);
    }
    for (auto it = accentMap.constBegin(); it != accentMap.constEnd(); ++it) {
        const QString token = it.value().trimmed();
        if (!isAccentToken(token)) {
            if (!lenient) {
                return fail(QStringLiteral("AccentColorField 值 \"%1\" 不是受支持的字段").arg(token));
            }
            localWarnings.append(QStringLiteral("AccentColorField 值 \"%1\" 不受支持，已忽略").arg(token));
            continue;
        }
        if (!theme.accentFields_.contains(token)) {
            theme.accentFields_.append(token);
        }
    }
    *out = theme;
    if (unknownKeys) {
        *unknownKeys = localUnknown;
    }
    if (warnings) {
        *warnings = localWarnings;
    }
    return true;
}

bool SkinTheme::operator==(const SkinTheme &other) const
{
    return values_ == other.values_ && accentFields_ == other.accentFields_;
}

// ---------------------------------------------------------------------------
// 预设
// ---------------------------------------------------------------------------

const QList<SkinPresetInfo> &skinPresets()
{
    static const QList<SkinPresetInfo> presets = [] {
        QList<SkinPresetInfo> list;
        auto add = [&list](const char *id, const char *family, bool dark, const char *nameEn, const char *nameZh,
                           const char *descEn, const char *descZh, const char *familyEn, const char *familyZh) {
            SkinPresetInfo info;
            info.id = QString::fromLatin1(id);
            info.family = QString::fromLatin1(family);
            info.dark = dark;
            info.nameEn = QString::fromUtf8(nameEn);
            info.nameZh = QString::fromUtf8(nameZh);
            info.descriptionEn = QString::fromUtf8(descEn);
            info.descriptionZh = QString::fromUtf8(descZh);
            info.familyNameEn = QString::fromUtf8(familyEn);
            info.familyNameZh = QString::fromUtf8(familyZh);
            list.append(info);
        };
        add(kPresetIds[0], "qinglang", false, "Qinglang Light", "清朗·浅色",
            "Translucent rounded input panel with a soft shadow and blue selection highlights.",
            "半透明圆角输入面板、柔和投影与蓝色选中高亮。", "Qinglang", "清朗");
        add(kPresetIds[1], "qinglang", true, "Qinglang Dark", "清朗·深色",
            "Dark translucent rounded input panel with a soft shadow and blue selection highlights.",
            "深色半透明圆角输入面板、柔和投影与蓝色选中高亮。", "Qinglang", "清朗");
        add(kPresetIds[2], "contrast", false, "High Contrast Light", "高对比·浅色",
            "Solid opaque light surfaces with 1px black borders and no images for maximum legibility.",
            "纯色不透明浅色底与 1px 黑色描边，不使用图片，最大化可读性。", "High Contrast", "高对比");
        add(kPresetIds[3], "contrast", true, "High Contrast Dark", "高对比·深色",
            "Solid opaque dark surfaces with 1px white borders and no images for maximum legibility.",
            "纯色不透明深色底与 1px 白色描边，不使用图片，最大化可读性。", "High Contrast", "高对比");
        return list;
    }();
    return presets;
}

bool skinFindPreset(const QString &id, SkinPresetInfo *info)
{
    for (const SkinPresetInfo &preset : skinPresets()) {
        if (preset.id == id) {
            if (info) {
                *info = preset;
            }
            return true;
        }
    }
    return false;
}

SkinRecipeSet skinInferRecipes(const SkinTheme &theme)
{
    SkinRecipeSet set;
    auto symbol = [](const QString &fill) {
        SkinRoleRecipe r;
        r.fill = fill;
        r.border = QStringLiteral("#00000000");
        r.radius = 0;
        r.borderWidth = 0;
        r.shadow = false;
        r.shadowColor = QStringLiteral("#00000000");
        return r;
    };
    auto panel = [&theme](SkinImageRole role, int radius) {
        const QString group = skinRoleGroupPath(role);
        SkinRoleRecipe r;
        r.fill = theme.value(group + QStringLiteral("/Color"));
        r.border = theme.value(group + QStringLiteral("/BorderColor"));
        r.borderWidth = theme.value(group + QStringLiteral("/BorderWidth")).toInt();
        r.radius = radius;
        r.shadow = false;
        r.shadowDx = 0;
        r.shadowDy = 0;
        r.shadowBlur = 0;
        r.shadowColor = QStringLiteral("#00000000");
        return r;
    };
    set.roles[static_cast<int>(SkinImageRole::Panel)] = panel(SkinImageRole::Panel, 8);
    set.roles[static_cast<int>(SkinImageRole::Highlight)] = panel(SkinImageRole::Highlight, 4);
    set.roles[static_cast<int>(SkinImageRole::PrevPage)] = symbol(theme.value(QStringLiteral("InputPanel/NormalColor")));
    set.roles[static_cast<int>(SkinImageRole::NextPage)] = symbol(theme.value(QStringLiteral("InputPanel/NormalColor")));
    set.roles[static_cast<int>(SkinImageRole::MenuBackground)] = panel(SkinImageRole::MenuBackground, 8);
    set.roles[static_cast<int>(SkinImageRole::MenuHighlight)] = panel(SkinImageRole::MenuHighlight, 4);
    set.roles[static_cast<int>(SkinImageRole::CheckBox)] =
        symbol(theme.value(QStringLiteral("Menu/CheckBox/Color")));
    set.roles[static_cast<int>(SkinImageRole::SubMenu)] = symbol(theme.value(QStringLiteral("Menu/SubMenu/Color")));
    return set;
}

std::array<SkinImageMode, kSkinImageRoleCount> skinInferModes(const SkinTheme &theme)
{
    std::array<SkinImageMode, kSkinImageRoleCount> modes{};
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        const QString image = theme.value(skinRoleImageKey(role));
        modes[static_cast<size_t>(i)] = image.isEmpty() ? SkinImageMode::Native : SkinImageMode::Custom;
    }
    return modes;
}

bool skinPresetTheme(const QString &id, SkinTheme *theme, SkinRecipeSet *recipes,
                     std::array<SkinImageMode, kSkinImageRoleCount> *modes)
{
    SkinPresetInfo info;
    if (!skinFindPreset(id, &info)) {
        return false;
    }
    SkinTheme t = SkinTheme::defaults();
    bool ok = true;
    auto set = [&t, &ok](const char *path, const char *value) {
        const QString p = QString::fromLatin1(path);
        const QString v = QString::fromUtf8(value);
        bool vok = false;
        const QString nv = SkinTheme::normalizeValue(p, v, &vok);
        if (!vok) {
            ok = false;
            return;
        }
        t.setValue(p, nv);
    };
    auto setBox = [&set](const char *prefix, int l, int r, int tp, int b) {
        const QByteArray p(prefix);
        set((p + "Left").constData(), QByteArray::number(l).constData());
        set((p + "Right").constData(), QByteArray::number(r).constData());
        set((p + "Top").constData(), QByteArray::number(tp).constData());
        set((p + "Bottom").constData(), QByteArray::number(b).constData());
    };

    SkinRecipeSet rs;
    std::array<SkinImageMode, kSkinImageRoleCount> md{};
    md.fill(SkinImageMode::Native);

    auto symbolRecipe = [](const char *fill) {
        SkinRoleRecipe r;
        bool cok = false;
        r.fill = SkinTheme::normalizeColor(QString::fromLatin1(fill), &cok);
        r.border = QStringLiteral("#00000000");
        r.radius = 0;
        r.borderWidth = 0;
        r.shadow = false;
        r.shadowDx = 0;
        r.shadowDy = 0;
        r.shadowBlur = 0;
        r.shadowColor = QStringLiteral("#00000000");
        return r;
    };
    auto panelRecipe = [](const char *fill, const char *border, int borderWidth, int radius, bool shadow, int dx,
                          int dy, int blur, const char *shadowColor) {
        SkinRoleRecipe r;
        bool cok = false;
        r.fill = SkinTheme::normalizeColor(QString::fromLatin1(fill), &cok);
        r.border = SkinTheme::normalizeColor(QString::fromLatin1(border), &cok);
        r.borderWidth = borderWidth;
        r.radius = radius;
        r.shadow = shadow;
        r.shadowDx = dx;
        r.shadowDy = dy;
        r.shadowBlur = blur;
        r.shadowColor = SkinTheme::normalizeColor(QString::fromLatin1(shadowColor), &cok);
        return r;
    };

    if (info.family == QLatin1String("qinglang")) {
        const bool dark = info.dark;
        const char *ink = dark ? "#EEF2F8" : "#1B1F27";
        const char *hlText = dark ? "#8FC4FF" : "#0B5FD0";
        const char *hlBg = dark ? "#34527AC0" : "#DDE8FFCC";
        const char *hlFill = dark ? "#2C4B70CC" : "#DBE7FFCC";
        const char *panelFill = dark ? "#1D232BF2" : "#F7F9FCF2";
        const char *panelBorder = dark ? "#3A4553" : "#C9D2DF";
        const char *panelShadow = dark ? "#00000066" : "#00000033";
        const char *menuFill = dark ? "#1D232BF7" : "#F7F9FCF7";
        const char *menuShadow = dark ? "#00000066" : "#0000002E";
        const char *arrow = dark ? "#C3CBD6" : "#5A6472";
        const char *check = dark ? "#EEF2F8" : "#1B1F27";
        const char *separator = dark ? "#3A4550" : "#DCE3EC";

        set("Metadata/Name", dark ? "Qinglang Dark" : "Qinglang Light");
        set("Metadata/Name[zh_CN]", dark ? "清朗·深色" : "清朗·浅色");
        set("Metadata/Description",
            dark ? "Qinglang dark: translucent rounded panel, soft shadow, blue selection."
                 : "Qinglang light: translucent rounded panel, soft shadow, blue selection.");
        set("Metadata/Description[zh_CN]", dark ? "清朗深色：深色半透明圆角面板、柔和投影与蓝色选中。"
                                                : "清朗浅色：浅色半透明圆角面板、柔和投影与蓝色选中。");
        set("Metadata/Author", "Huansoft");
        set("Metadata/Version", "1");

        set("InputPanel/NormalColor", ink);
        set("InputPanel/HighlightColor", ink);
        set("InputPanel/HighlightBackgroundColor", hlBg);
        set("InputPanel/HighlightCandidateColor", hlText);
        set("InputPanel/EnableBlur", "False");
        set("InputPanel/FullWidthHighlight", "True");
        set("InputPanel/PageButtonAlignment", "Bottom");
        setBox("InputPanel/ContentMargin/", 16, 16, 14, 14);
        setBox("InputPanel/TextMargin/", 8, 8, 4, 4);
        setBox("InputPanel/ShadowMargin/", 4, 4, 4, 6);

        set("InputPanel/Background/Image", "panel.png");
        set("InputPanel/Background/Color", panelFill);
        set("InputPanel/Background/BorderColor", panelBorder);
        set("InputPanel/Background/BorderWidth", "1");
        setBox("InputPanel/Background/Margin/", 15, 15, 15, 15);

        set("InputPanel/Highlight/Image", "highlight.png");
        set("InputPanel/Highlight/Color", hlFill);
        set("InputPanel/Highlight/BorderColor", "#00000000");
        set("InputPanel/Highlight/BorderWidth", "0");
        setBox("InputPanel/Highlight/Margin/", 6, 6, 6, 6);

        set("InputPanel/PrevPage/Image", "prev.png");
        setBox("InputPanel/PrevPage/ClickMargin/", 2, 2, 2, 2);
        set("InputPanel/NextPage/Image", "next.png");
        setBox("InputPanel/NextPage/ClickMargin/", 2, 2, 2, 2);

        set("Menu/NormalColor", ink);
        set("Menu/HighlightCandidateColor", hlText);
        set("Menu/Spacing", "4");
        setBox("Menu/ContentMargin/", 12, 12, 12, 12);
        setBox("Menu/TextMargin/", 6, 6, 6, 6);
        set("Menu/Background/Image", "menu-bg.png");
        set("Menu/Background/Color", menuFill);
        set("Menu/Background/BorderColor", panelBorder);
        set("Menu/Background/BorderWidth", "1");
        setBox("Menu/Background/Margin/", 15, 15, 15, 15);
        set("Menu/Highlight/Image", "menu-highlight.png");
        set("Menu/Highlight/Color", hlFill);
        set("Menu/Highlight/BorderColor", "#00000000");
        set("Menu/Highlight/BorderWidth", "0");
        setBox("Menu/Highlight/Margin/", 6, 6, 6, 6);
        set("Menu/Separator/Color", separator);
        set("Menu/CheckBox/Image", "check.png");
        set("Menu/CheckBox/Color", check);
        set("Menu/SubMenu/Image", "arrow.png");
        set("Menu/SubMenu/Color", arrow);

        rs.roles[static_cast<int>(SkinImageRole::Panel)] =
            panelRecipe(panelFill, panelBorder, 1, 8, true, 0, 2, 4, panelShadow);
        rs.roles[static_cast<int>(SkinImageRole::Highlight)] =
            panelRecipe(hlFill, "#00000000", 0, 4, false, 0, 0, 0, "#00000000");
        rs.roles[static_cast<int>(SkinImageRole::PrevPage)] = symbolRecipe(arrow);
        rs.roles[static_cast<int>(SkinImageRole::NextPage)] = symbolRecipe(arrow);
        rs.roles[static_cast<int>(SkinImageRole::MenuBackground)] =
            panelRecipe(menuFill, panelBorder, 1, 8, true, 0, 2, 4, menuShadow);
        rs.roles[static_cast<int>(SkinImageRole::MenuHighlight)] =
            panelRecipe(hlFill, "#00000000", 0, 4, false, 0, 0, 0, "#00000000");
        rs.roles[static_cast<int>(SkinImageRole::CheckBox)] = symbolRecipe(check);
        rs.roles[static_cast<int>(SkinImageRole::SubMenu)] = symbolRecipe(arrow);
        md.fill(SkinImageMode::Generated);
    } else {
        // 高对比：全原生颜色/边框，不生成图片。
        const bool dark = info.dark;
        const char *ink = dark ? "#FFFFFF" : "#000000";
        const char *surface = dark ? "#000000" : "#FFFFFF";
        const char *border = dark ? "#FFFFFF" : "#000000";
        const char *hlBg = dark ? "#333333FF" : "#E6E6E6FF";
        const char *hlText = dark ? "#000000" : "#FFFFFF";

        set("Metadata/Name", dark ? "High Contrast Dark" : "High Contrast Light");
        set("Metadata/Name[zh_CN]", dark ? "高对比·深色" : "高对比·浅色");
        set("Metadata/Description",
            dark ? "High contrast dark: opaque black surfaces, white 1px borders, no images."
                 : "High contrast light: opaque white surfaces, black 1px borders, no images.");
        set("Metadata/Description[zh_CN]", dark ? "高对比深色：不透明纯黑底、1px 白色描边，不使用图片。"
                                                : "高对比浅色：不透明纯白底、1px 黑色描边，不使用图片。");
        set("Metadata/Author", "Huansoft");
        set("Metadata/Version", "1");

        set("InputPanel/NormalColor", ink);
        set("InputPanel/HighlightColor", ink);
        set("InputPanel/HighlightBackgroundColor", hlBg);
        set("InputPanel/HighlightCandidateColor", hlText);
        set("InputPanel/EnableBlur", "False");
        set("InputPanel/FullWidthHighlight", "True");
        set("InputPanel/PageButtonAlignment", "Bottom");
        setBox("InputPanel/ContentMargin/", 12, 12, 10, 10);
        setBox("InputPanel/TextMargin/", 8, 8, 4, 4);
        setBox("InputPanel/ShadowMargin/", 0, 0, 0, 0);

        set("InputPanel/Background/Image", "");
        set("InputPanel/Background/Color", surface);
        set("InputPanel/Background/BorderColor", border);
        set("InputPanel/Background/BorderWidth", "1");
        setBox("InputPanel/Background/Margin/", 1, 1, 1, 1);

        set("InputPanel/Highlight/Image", "");
        set("InputPanel/Highlight/Color", ink);
        set("InputPanel/Highlight/BorderWidth", "0");
        setBox("InputPanel/Highlight/Margin/", 4, 4, 2, 2);

        set("Menu/NormalColor", ink);
        set("Menu/HighlightCandidateColor", hlText);
        set("Menu/Spacing", "6");
        setBox("Menu/ContentMargin/", 8, 8, 8, 8);
        setBox("Menu/TextMargin/", 5, 5, 5, 5);
        set("Menu/Background/Image", "");
        set("Menu/Background/Color", surface);
        set("Menu/Background/BorderColor", border);
        set("Menu/Background/BorderWidth", "1");
        setBox("Menu/Background/Margin/", 1, 1, 1, 1);
        set("Menu/Highlight/Image", "");
        set("Menu/Highlight/Color", ink);
        set("Menu/Highlight/BorderWidth", "0");
        setBox("Menu/Highlight/Margin/", 4, 4, 2, 2);
        set("Menu/Separator/Color", ink);
        set("Menu/CheckBox/Image", "");
        set("Menu/CheckBox/Color", ink);
        set("Menu/SubMenu/Image", "");
        set("Menu/SubMenu/Color", ink);
    }

    if (!ok) {
        return false;
    }
    if (info.family == QLatin1String("contrast")) {
        rs = skinInferRecipes(t);
    }
    QString normError;
    if (!t.normalize(&normError)) {
        return false;
    }
    if (theme) {
        *theme = t;
    }
    if (recipes) {
        *recipes = rs;
    }
    if (modes) {
        *modes = md;
    }
    return true;
}

bool skinIsValidThemeId(const QString &id, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (id.isEmpty() || id.size() > 64) {
        return fail(QStringLiteral("主题 ID 长度必须在 1–64 之间"));
    }
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9._-]*$"));
    if (!re.match(id).hasMatch()) {
        return fail(QStringLiteral("主题 ID 只能包含小写字母、数字、点、下划线和连字符，并以小写字母或数字开头"));
    }
    if (id.startsWith(QLatin1String("xiaobai-t9-preview-"))) {
        return fail(QStringLiteral("xiaobai-t9-preview-* 为桌面预览预留前缀，不能用作主题 ID"));
    }
    return true;
}

} // namespace t9
