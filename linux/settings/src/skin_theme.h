// SPDX-License-Identifier: GPL-3.0-or-later
// classicui 主题模型：完整规范化 theme.conf 的全部已知键、图片组、生成配方与内置预设。
//
// 规范依据 docs/skin-audit.md §4（theme.conf 可配置能力）与 §7（目标皮肤设置模型）。
// 真实来源（真值层）始终是 $XDG_DATA_HOME/fcitx5/themes/<id>/theme.conf 与同目录 PNG；
// 本模型只负责解析、校验、规范化序列化与预设定义，不触碰磁盘。
#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <array>

namespace t9 {

/// 8 个图片组（docs/skin-audit.md §7.3）。每个角色对应 theme.conf 中的一个图片配置节。
enum class SkinImageRole {
    Panel,          ///< 输入背景 [InputPanel/Background]
    Highlight,      ///< 输入高亮 [InputPanel/Highlight]
    PrevPage,       ///< 上一页按钮 [InputPanel/PrevPage]
    NextPage,       ///< 下一页按钮 [InputPanel/NextPage]
    MenuBackground, ///< 菜单背景 [Menu/Background]
    MenuHighlight,  ///< 菜单高亮 [Menu/Highlight]
    CheckBox,       ///< 勾选 [Menu/CheckBox]
    SubMenu,        ///< 子菜单箭头 [Menu/SubMenu]
};

/// 图片组数量（=8），用于固定大小数组。
constexpr int kSkinImageRoleCount = 8;

/// 图片组三态：生成 PNG / 原生颜色边框 / 自定义 PNG。
enum class SkinImageMode {
    Generated,
    Native,
    Custom,
};

/// 稳定文件名角色名：panel/highlight/prev/next/menu-bg/menu-highlight/check/arrow。
QString skinRoleId(SkinImageRole role);
/// 生成图片文件名（<role>.png）。
QString skinRoleFileName(SkinImageRole role);
/// 图片配置节路径（如 "InputPanel/Background"、"InputPanel/PrevPage"）。
QString skinRoleGroupPath(SkinImageRole role);
/// 主题中该角色的 Image 键规范路径（如 "InputPanel/Background/Image"）。
QString skinRoleImageKey(SkinImageRole role);
/// 图片组对应的 Margin/ClickMargin 规范前缀（如 "InputPanel/Background/Margin/"）。
QString skinRoleMarginPrefix(SkinImageRole role);
/// 是否可解析角色名；未知返回 false。
bool skinRoleFromId(const QString &id, SkinImageRole *role);
/// 图片组三态的稳定序列化名（generated/native/custom）。
QString skinImageModeId(SkinImageMode mode);
bool skinImageModeFromId(const QString &id, SkinImageMode *mode);

/// 四边边距（Left/Right/Top/Bottom）。
struct SkinBox {
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;

    bool operator==(const SkinBox &other) const
    {
        return left == other.left && right == other.right && top == other.top && bottom == other.bottom;
    }
    bool operator!=(const SkinBox &other) const { return !(*this == other); }
};

/// 生成配方（docs/skin-audit.md §7.4）：圆角 + 描边 + 可选投影；符号类角色只用 fill（线条/墨色）。
struct SkinRoleRecipe {
    bool shadow = false;    ///< 是否绘制投影（高亮/符号角色不使用）
    int shadowDx = 0;       ///< 投影偏移 X（-16..16）
    int shadowDy = 0;       ///< 投影偏移 Y（-16..16）
    int shadowBlur = 0;     ///< 投影模糊半径（0..16）
    QString shadowColor;    ///< 规范化颜色 #rrggbbaa
    int radius = 0;         ///< 圆角（0..32）；高亮默认 R_h=max(0,R-4)
    int borderWidth = 0;    ///< 描边宽度（0..8）
    QString fill;           ///< 填充色；符号角色为线条/墨色
    QString border;         ///< 描边色

    bool operator==(const SkinRoleRecipe &other) const;
    bool operator!=(const SkinRoleRecipe &other) const { return !(*this == other); }
};

/// 8 组生成配方（按 SkinImageRole 顺序）。
struct SkinRecipeSet {
    std::array<SkinRoleRecipe, kSkinImageRoleCount> roles{};
    bool operator==(const SkinRecipeSet &other) const { return roles == other.roles; }
    bool operator!=(const SkinRecipeSet &other) const { return !(*this == other); }
};

/// classicui 主题（theme.conf 全量已知键 + AccentColorField 列表）。
///
/// 值始终以规范字符串保存：颜色为小写 #rrggbbaa；bool 为 True/False；整数为十进制；
/// 枚举为规范英文 token（不本地化）；边距拆为 Left/Right/Top/Bottom 四个键。
/// 键的规范路径形如 "InputPanel/NormalColor"、"Menu/Background/Margin/Left"。
class SkinTheme {
public:
    SkinTheme();

    /// 全部已知键的规范顺序（序列化顺序）。
    static const QStringList &knownKeys();
    static bool isKnownKey(const QString &path);
    /// 默认值（已规范化）；未知键返回空字符串。
    static QString defaultValue(const QString &path);

    /// 全部键取默认值的主题（Metadata/Name 为空，保存前必须填写）。
    static SkinTheme defaults();

    /// 解析 theme.conf。lenient=false 时任何非法值都报错；lenient=true 时非法值回退默认并记入 warnings。
    /// 未知键总是被丢弃并记入 unknownKeys（形如 "Section/Key"）。成功时 out 为完整规范化主题。
    static bool parse(const QByteArray &content, SkinTheme *out, QString *error,
                      QStringList *unknownKeys = nullptr, QStringList *warnings = nullptr,
                      bool lenient = true);

    /// 校验并规范化全部键（严格模式）。检查类型、范围、枚举、图片文件名与非空 Metadata/Name。
    bool normalize(QString *error, QStringList *warnings = nullptr);
    /// 内容是否合法（= normalize 成功）。
    bool isValid(QString *error = nullptr) const;

    /// 完整规范化序列化：按节分组写出所有已知键，不保留注释与未知键。
    QByteArray serialize() const;

    QString value(const QString &path) const;
    /// 写入已知键；路径未知返回 false（不保存）。
    bool setValue(const QString &path, const QString &value);
    /// 按类型校验并规范化单个值；非法返回空并设置 ok=false。
    static QString normalizeValue(const QString &path, const QString &value, bool *ok = nullptr);

    /// 颜色工具：解析 #RRGGBB / #RRGGBBAA（大小写均可）；输出小写 #rrggbbaa。
    static QString normalizeColor(const QString &value, bool *ok = nullptr);
    static QString formatColor(const QColor &color);
    static QColor toColor(const QString &value);

    QStringList accentColorFields() const { return accentFields_; }
    void setAccentColorFields(const QStringList &fields) { accentFields_ = fields; }

    bool operator==(const SkinTheme &other) const;
    bool operator!=(const SkinTheme &other) const { return !(*this == other); }

private:
    QMap<QString, QString> values_;
    QStringList accentFields_;
};

/// 内置预设（模板）的只读描述。目录 ID 为 xiaobai-t9-<preset>-<light|dark>。
struct SkinPresetInfo {
    QString id;        ///< 规范目录 ID（也是预设模板 ID）
    QString family;    ///< "qinglang" / "contrast"
    bool dark = false; ///< 浅色/深色
    QString nameEn;    ///< 英文名（Qinglang Light）
    QString nameZh;    ///< 中文名（清朗·浅色）
    QString descriptionEn;
    QString descriptionZh;
    QString familyNameEn; ///< Qinglang / High Contrast
    QString familyNameZh; ///< 清朗 / 高对比
};

/// 四个内置预设，固定顺序：清朗浅、清朗深、高对比浅、高对比深。
const QList<SkinPresetInfo> &skinPresets();
bool skinFindPreset(const QString &id, SkinPresetInfo *info = nullptr);

/// 预设的完整主题定义（规范化 theme.conf 值）、生成配方与图片组模式。
bool skinPresetTheme(const QString &id, SkinTheme *theme, SkinRecipeSet *recipes,
                     std::array<SkinImageMode, kSkinImageRoleCount> *modes);

/// 从主题现有颜色推导默认生成配方（用于外部主题复制/导入且无配方时）。
SkinRecipeSet skinInferRecipes(const SkinTheme &theme);
/// 根据主题 Image 字段推断图片组模式（无生成配方时非空图片按 Custom 处理）。
std::array<SkinImageMode, kSkinImageRoleCount> skinInferModes(const SkinTheme &theme);

/// 主题目录 ID 规则：[a-z0-9][a-z0-9._-]{0,63}；预留 .xiaobai-t9 与 xiaobai-t9-preview-*。
bool skinIsValidThemeId(const QString &id, QString *error = nullptr);

/// AccentColorField 允许的 10 个规范 token（名称与 fcitx theme.h 的 ColorField 枚举一致）。
const QStringList &skinAccentColorFieldTokens();

} // namespace t9
