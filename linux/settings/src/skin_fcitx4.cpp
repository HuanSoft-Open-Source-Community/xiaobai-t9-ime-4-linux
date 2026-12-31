#include "skin_fcitx4.h"

#include "skin_ini.h"

#include <QColor>
#include <QFileInfo>
#include <QImage>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>

namespace t9 {

namespace {

bool isSafePngName(const QString &name)
{
    if (name.isEmpty() || name.size() > 128) {
        return false;
    }
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    if (!re.match(name).hasMatch()) {
        return false;
    }
    return name.endsWith(QLatin1String(".png"), Qt::CaseInsensitive);
}

QString averagePngColor(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isSymLink() || !fi.isFile()) {
        return QString();
    }
    QImage image(path);
    if (image.isNull()) {
        return QString();
    }
    const QImage scaled = image.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (scaled.isNull()) {
        return QString();
    }
    const QColor color = QColor::fromRgba(scaled.pixel(0, 0));
    if (!color.isValid()) {
        return QString();
    }
    return SkinTheme::formatColor(color);
}

QString safeImage(const QString &raw, const QString &themeDir, bool *exists = nullptr)
{
    const QString name = raw.trimmed();
    if (exists) {
        *exists = false;
    }
    if (name.isEmpty() || name.compare(QLatin1String("NONE"), Qt::CaseInsensitive) == 0) {
        return QString();
    }
    if (!isSafePngName(name) || themeDir.isEmpty()) {
        return QString();
    }
    const QFileInfo fi(themeDir + QLatin1Char('/') + name);
    if (fi.isSymLink() || !fi.isFile()) {
        return QString();
    }
    if (exists) {
        *exists = true;
    }
    return name;
}



} // namespace

QString fcitx4ColorToHex(const QString &raw)
{
    QStringList parts;
    const QStringList rawParts = raw.trimmed().split(QRegularExpression(QStringLiteral("\\s+")));
    for (const QString &part : rawParts) {
        if (!part.isEmpty()) {
            parts.append(part);
        }
    }
    if (parts.size() != 3) {
        return QString();
    }
    int rgb[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        bool ok = false;
        const int value = parts.at(i).toInt(&ok);
        if (!ok || value < 0 || value > 255) {
            return QString();
        }
        rgb[i] = value;
    }
    return QStringLiteral("#%1%2%3ff")
        .arg(rgb[0], 2, 16, QLatin1Char('0'))
        .arg(rgb[1], 2, 16, QLatin1Char('0'))
        .arg(rgb[2], 2, 16, QLatin1Char('0'));
}

QString fcitx4ColorFromHex(const QString &hex, const QString &fallback)
{
    bool ok = false;
    const QString normalized = SkinTheme::normalizeColor(hex, &ok);
    const QString effective = ok ? normalized : SkinTheme::normalizeColor(fallback, &ok);
    if (!ok) {
        return QStringLiteral("0 0 0");
    }
    const int r = effective.mid(1, 2).toInt(nullptr, 16);
    const int g = effective.mid(3, 2).toInt(nullptr, 16);
    const int b = effective.mid(5, 2).toInt(nullptr, 16);
    return QStringLiteral("%1 %2 %3").arg(r).arg(g).arg(b);
}

QByteArray fcitx4SkinConf(const SkinTheme &theme, const Fcitx4SkinImages &images)
{
    QByteArray out;
    auto section = [&out](const char *name) {
        if (!out.isEmpty()) {
            out += '\n';
        }
        out += '[' + QByteArray(name) + "]\n";
    };
    auto kv = [&out](const QString &key, const QString &value) {
        // fcitx4 的配置解析器不剥离引号：颜色/字符串均按原始文本写入。
        out += key.toUtf8() + '=' + value.trimmed().toUtf8() + '\n';
    };
    auto color = [&theme](const char *path, const char *fallback) {
        return fcitx4ColorFromHex(theme.value(QString::fromLatin1(path)), QString::fromLatin1(fallback));
    };
    auto imageOrNone = [](const QString &name) {
        return name.isEmpty() ? QStringLiteral("NONE") : name;
    };

    section("SkinInfo");
    kv(QStringLiteral("Name"), theme.value(QStringLiteral("Metadata/Name")));
    const QString zhName = theme.value(QStringLiteral("Metadata/Name[zh_CN]"));
    if (!zhName.trimmed().isEmpty()) {
        kv(QStringLiteral("Name[zh_CN]"), zhName);
    }
    kv(QStringLiteral("Version"), theme.value(QStringLiteral("Metadata/Version")));
    kv(QStringLiteral("Author"), theme.value(QStringLiteral("Metadata/Author")));
    const QString desc = theme.value(QStringLiteral("Metadata/Description"));
    if (!desc.trimmed().isEmpty()) {
        kv(QStringLiteral("Desc"), desc);
    }
    const QString zhDesc = theme.value(QStringLiteral("Metadata/Description[zh_CN]"));
    if (!zhDesc.trimmed().isEmpty()) {
        kv(QStringLiteral("Desc[zh_CN]"), zhDesc);
    }

    auto valueOr = [&theme](const char *path, const QString &fallback) {
        const QString value = theme.value(QString::fromLatin1(path));
        return value.trimmed().isEmpty() ? fallback : value;
    };
    const QString ink = valueOr("InputPanel/NormalColor", QStringLiteral("#ffffffff"));
    const QString accent = valueOr("InputPanel/HighlightCandidateColor", ink);
    const QString menuInk = valueOr("Menu/NormalColor", ink);
    section("SkinFont");
    kv(QStringLiteral("RespectDPI"), QStringLiteral("True"));
    kv(QStringLiteral("FontSize"), QStringLiteral("13"));
    kv(QStringLiteral("MenuFontSize"), QStringLiteral("10"));
    kv(QStringLiteral("TipColor"), color("InputPanel/HighlightColor", "#000000ff"));
    kv(QStringLiteral("InputColor"), color("InputPanel/NormalColor", "#000000ff"));
    kv(QStringLiteral("IndexColor"), color("InputPanel/HighlightColor", "#000000ff"));
    kv(QStringLiteral("FirstCandColor"), color("InputPanel/HighlightCandidateColor", "#000000ff"));
    kv(QStringLiteral("UserPhraseColor"), color("InputPanel/HighlightCandidateColor", "#000000ff"));
    kv(QStringLiteral("CodeColor"), color("InputPanel/HighlightColor", "#000000ff"));
    kv(QStringLiteral("OtherColor"), color("InputPanel/NormalColor", "#000000ff"));
    kv(QStringLiteral("ActiveMenuColor"), fcitx4ColorFromHex(menuInk, QStringLiteral("#ffffffff")));
    kv(QStringLiteral("InactiveMenuColor"), fcitx4ColorFromHex(menuInk, QStringLiteral("#ffffffff")));

    section("SkinMainBar");
    kv(QStringLiteral("BackImg"), imageOrNone(images.bar));
    kv(QStringLiteral("Logo"), QStringLiteral("NONE"));
    kv(QStringLiteral("Eng"), imageOrNone(images.eng));
    kv(QStringLiteral("Active"), imageOrNone(images.active));
    kv(QStringLiteral("MarginLeft"), QStringLiteral("3"));
    kv(QStringLiteral("MarginRight"), QStringLiteral("3"));
    kv(QStringLiteral("MarginTop"), QStringLiteral("3"));
    kv(QStringLiteral("MarginBottom"), QStringLiteral("3"));
    kv(QStringLiteral("UseCustomTextIconColor"), QStringLiteral("True"));
    kv(QStringLiteral("ActiveTextIconColor"), fcitx4ColorFromHex(accent, QStringLiteral("#000000ff")));
    kv(QStringLiteral("InactiveTextIconColor"), fcitx4ColorFromHex(ink, QStringLiteral("#000000ff")));

    section("SkinInputBar");
    kv(QStringLiteral("BackImg"), imageOrNone(images.panel));
    kv(QStringLiteral("MarginLeft"), QString::number(images.panelLeft));
    kv(QStringLiteral("MarginRight"), QString::number(images.panelRight));
    kv(QStringLiteral("MarginTop"), QString::number(images.panelTop));
    kv(QStringLiteral("MarginBottom"), QString::number(images.panelBottom));
    kv(QStringLiteral("InputPos"), QStringLiteral("0"));
    kv(QStringLiteral("OutputPos"), QStringLiteral("0"));
    kv(QStringLiteral("CursorColor"), fcitx4ColorFromHex(accent, QStringLiteral("#000000ff")));
    kv(QStringLiteral("BackArrow"), imageOrNone(images.prev));
    kv(QStringLiteral("ForwardArrow"), imageOrNone(images.next));
    const int backX = images.panelLeft + 2 * qMax(1, images.prevWidth) + 6;
    const int fwdX = images.panelLeft + qMax(1, images.nextWidth) + 4;
    kv(QStringLiteral("BackArrowX"), QString::number(backX));
    kv(QStringLiteral("BackArrowY"), QString::number(images.panelTop + 4));
    kv(QStringLiteral("ForwardArrowX"), QString::number(fwdX));
    kv(QStringLiteral("ForwardArrowY"), QString::number(images.panelTop + 4));

    section("SkinTrayIcon");
    kv(QStringLiteral("Active"), imageOrNone(images.active));
    kv(QStringLiteral("Inactive"), imageOrNone(images.inactive));
    kv(QStringLiteral("Inactive22"), imageOrNone(images.inactive22));
    kv(QStringLiteral("Inactive24"), imageOrNone(images.inactive24));
    kv(QStringLiteral("Inactive32"), imageOrNone(images.inactive32));
    kv(QStringLiteral("Inactive48"), imageOrNone(images.inactive48));
    kv(QStringLiteral("Inactive64"), imageOrNone(images.inactive64));
    kv(QStringLiteral("Inactive96"), imageOrNone(images.inactive96));
    kv(QStringLiteral("Inactive128"), imageOrNone(images.inactive128));

    section("SkinMenu");
    kv(QStringLiteral("BackImg"), imageOrNone(images.menuBackground));
    kv(QStringLiteral("MarginLeft"), QString::number(images.menuLeft));
    kv(QStringLiteral("MarginRight"), QString::number(images.menuRight));
    kv(QStringLiteral("MarginTop"), QString::number(images.menuTop));
    kv(QStringLiteral("MarginBottom"), QString::number(images.menuBottom));
    kv(QStringLiteral("ActiveColor"), color("Menu/Highlight/Color", "#a5a5a5ff"));
    kv(QStringLiteral("LineColor"), color("Menu/Separator/Color", "#bbbbbbff"));

    section("SkinKeyboard");
    kv(QStringLiteral("BackImg"), QStringLiteral("NONE"));
    kv(QStringLiteral("KeyColor"), fcitx4ColorFromHex(accent, QStringLiteral("#000000ff")));
    return out;
}

bool parseFcitx4SkinConf(const QByteArray &content, const QString &themeId, const QString &themeDir,
                         SkinTheme *out, QString *error, QStringList *warnings)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (!out) {
        return fail(QStringLiteral("输出参数为空"));
    }
    QMap<QString, QString> values;
    QString err;
    if (!SkinIni::parse(content, &values, nullptr, &err)) {
        return fail(QStringLiteral("fcitx_skin.conf 解析失败：%1").arg(err));
    }
    SkinTheme theme = SkinTheme::defaults();
    auto text = [&values](const char *key) {
        return values.value(QString::fromLatin1(key)).trimmed();
    };
    auto setColor = [&](const char *fcitxKey, const char *themePath) {
        const QString raw = text(fcitxKey);
        if (raw.isEmpty()) {
            return false;
        }
        const QString hex = fcitx4ColorToHex(raw);
        if (hex.isEmpty()) {
            if (warnings) {
                *warnings << QStringLiteral("fcitx_skin.conf 颜色 %1=%2 非法，已忽略")
                                 .arg(QString::fromLatin1(fcitxKey), raw);
            }
            return false;
        }
        return theme.setValue(QString::fromLatin1(themePath), hex);
    };
    auto setText = [&](const char *fcitxKey, const char *themePath) {
        const QString value = text(fcitxKey);
        if (value.isEmpty()) {
            return false;
        }
        return theme.setValue(QString::fromLatin1(themePath), value);
    };
    auto setInt = [&](const char *fcitxKey, const char *themePath) {
        const QString raw = text(fcitxKey);
        if (raw.isEmpty()) {
            return false;
        }
        bool ok = false;
        const int value = raw.toInt(&ok);
        if (!ok || value < 0 || value > 96) {
            if (warnings) {
                *warnings << QStringLiteral("fcitx_skin.conf 整数 %1=%2 非法，已忽略")
                                 .arg(QString::fromLatin1(fcitxKey), raw);
            }
            return false;
        }
        return theme.setValue(QString::fromLatin1(themePath), QString::number(value));
    };
    auto setImage = [&](const char *fcitxKey, const char *themePath) {
        const QString raw = text(fcitxKey);
        if (raw.isEmpty() || raw.compare(QLatin1String("NONE"), Qt::CaseInsensitive) == 0) {
            return false;
        }
        bool exists = false;
        const QString name = safeImage(raw, themeDir, &exists);
        if (!exists) {
            if (warnings) {
                *warnings << QStringLiteral("fcitx_skin.conf 引用的图片 %1=%2 不存在或文件名非法，已忽略")
                                 .arg(QString::fromLatin1(fcitxKey), raw);
            }
            return false;
        }
        return theme.setValue(QString::fromLatin1(themePath), name);
    };

    QString name = text("SkinInfo/Name");
    if (name.isEmpty()) {
        name = themeId;
    }
    theme.setValue(QStringLiteral("Metadata/Name"), name);
    QString zhName = text("SkinInfo/Name[zh_CN]");
    if (zhName.isEmpty()) {
        zhName = name;
    }
    theme.setValue(QStringLiteral("Metadata/Name[zh_CN]"), zhName);
    setText("SkinInfo/Desc", "Metadata/Description");
    setText("SkinInfo/Desc[zh_CN]", "Metadata/Description[zh_CN]");
    setText("SkinInfo/Author", "Metadata/Author");
    const QString version = text("SkinInfo/Version");
    bool versionOk = false;
    const int versionInt = version.toInt(&versionOk);
    if (versionOk && versionInt >= 0 && versionInt <= 1000000) {
        theme.setValue(QStringLiteral("Metadata/Version"), QString::number(versionInt));
    }

    setColor("SkinFont/InputColor", "InputPanel/NormalColor");
    setColor("SkinFont/IndexColor", "InputPanel/HighlightColor");
    setColor("SkinFont/FirstCandColor", "InputPanel/HighlightCandidateColor");
    setColor("SkinMenu/ActiveColor", "InputPanel/HighlightBackgroundColor");
    setColor("SkinMenu/ActiveColor", "Menu/Highlight/Color");
    setColor("SkinFont/InactiveMenuColor", "Menu/NormalColor");
    if (text("SkinFont/InactiveMenuColor").isEmpty()) {
        setColor("SkinFont/InputColor", "Menu/NormalColor");
    }
    setColor("SkinFont/ActiveMenuColor", "Menu/HighlightCandidateColor");
    if (text("SkinFont/ActiveMenuColor").isEmpty()) {
        setColor("SkinFont/FirstCandColor", "Menu/HighlightCandidateColor");
    }
    setColor("SkinMenu/LineColor", "Menu/Separator/Color");

    if (setImage("SkinInputBar/BackImg", "InputPanel/Background/Image")) {
        const QString fn = theme.value(QStringLiteral("InputPanel/Background/Image"));
        const QString avg = averagePngColor(themeDir + QLatin1Char('/') + fn);
        if (!avg.isEmpty()) {
            theme.setValue(QStringLiteral("InputPanel/Background/Color"), avg);
        }
    }
    setInt("SkinInputBar/MarginLeft", "InputPanel/Background/Margin/Left");
    setInt("SkinInputBar/MarginRight", "InputPanel/Background/Margin/Right");
    setInt("SkinInputBar/MarginTop", "InputPanel/Background/Margin/Top");
    setInt("SkinInputBar/MarginBottom", "InputPanel/Background/Margin/Bottom");
    if (setImage("SkinInputBar/BackArrow", "InputPanel/PrevPage/Image")) {
        theme.setValue(QStringLiteral("InputPanel/PrevPage/ClickMargin/Left"), QStringLiteral("2"));
        theme.setValue(QStringLiteral("InputPanel/PrevPage/ClickMargin/Right"), QStringLiteral("2"));
        theme.setValue(QStringLiteral("InputPanel/PrevPage/ClickMargin/Top"), QStringLiteral("2"));
        theme.setValue(QStringLiteral("InputPanel/PrevPage/ClickMargin/Bottom"), QStringLiteral("2"));
    }
    if (setImage("SkinInputBar/ForwardArrow", "InputPanel/NextPage/Image")) {
        theme.setValue(QStringLiteral("InputPanel/NextPage/ClickMargin/Left"), QStringLiteral("2"));
        theme.setValue(QStringLiteral("InputPanel/NextPage/ClickMargin/Right"), QStringLiteral("2"));
        theme.setValue(QStringLiteral("InputPanel/NextPage/ClickMargin/Top"), QStringLiteral("2"));
        theme.setValue(QStringLiteral("InputPanel/NextPage/ClickMargin/Bottom"), QStringLiteral("2"));
    }
    if (setImage("SkinMenu/BackImg", "Menu/Background/Image")) {
        const QString fn = theme.value(QStringLiteral("Menu/Background/Image"));
        const QString avg = averagePngColor(themeDir + QLatin1Char('/') + fn);
        if (!avg.isEmpty()) {
            theme.setValue(QStringLiteral("Menu/Background/Color"), avg);
        }
    }
    setInt("SkinMenu/MarginLeft", "Menu/Background/Margin/Left");
    setInt("SkinMenu/MarginRight", "Menu/Background/Margin/Right");
    setInt("SkinMenu/MarginTop", "Menu/Background/Margin/Top");
    setInt("SkinMenu/MarginBottom", "Menu/Background/Margin/Bottom");

    const QString ink = theme.value(QStringLiteral("InputPanel/NormalColor"));
    if (theme.value(QStringLiteral("Menu/CheckBox/Color")).isEmpty()) {
        theme.setValue(QStringLiteral("Menu/CheckBox/Color"), ink);
    }
    if (theme.value(QStringLiteral("Menu/SubMenu/Color")).isEmpty()) {
        theme.setValue(QStringLiteral("Menu/SubMenu/Color"), ink);
    }

    QString nerr;
    if (!theme.normalize(&nerr)) {
        return fail(QStringLiteral("fcitx4 主题配置非法：%1").arg(nerr));
    }
    *out = theme;
    return true;
}

} // namespace t9
