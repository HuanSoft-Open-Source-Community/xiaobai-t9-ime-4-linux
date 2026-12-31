// SPDX-License-Identifier: GPL-3.0-or-later
// tst_skin_store：皮肤核心库单元测试（不依赖 QtTest；临时文件仅落在 T9_TEST_TMP）。
//
// 覆盖：
//  - 四预设生成与关键键（清朗 PNG、高对比原生边框、不改字体/DPI 等非皮肤键）；
//  - 状态目录/基线/备份与事务回滚；
//  - classicui.conf 键级 INI 修补（保留注释与其他键）；
//  - 外部修改冲突（主题目录摘要、classicui 受管键）；
//  - 导入导出往返、恶意包拒绝（哈希/大小/路径穿越/符号链接/额外文件）；
//  - 删除被引用主题时同事务改绑；图片校验与离线预览。

#include "skin_image.h"
#include "skin_ini.h"
#include "skin_store.h"
#include "skin_theme.h"

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"
#include "../../tests/test_support.h"

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QStringList>

using namespace t9;
using namespace t9test;

namespace t9 {
inline QDebug operator<<(QDebug dbg, SkinReloadStatus s)
{
    return dbg << static_cast<int>(s);
}
inline QDebug operator<<(QDebug dbg, SkinThemeSource s)
{
    return dbg << static_cast<int>(s);
}
} // namespace t9

namespace {

size_t ri(SkinImageRole role)
{
    return static_cast<size_t>(role);
}

QString q(const char *utf8)
{
    return QString::fromUtf8(utf8);
}

struct Fixture {
    QString root;
    QProcessEnvironment env;
    XdgPaths paths;
    SkinStore store;
    int reloadCalls = 0;
    SkinReloadResult nextReload;

    explicit Fixture(const QString &name, FcitxFramework framework = FcitxFramework::Fcitx5)
        : root(testRoot(name)),
          env(baseEnv(root, root + QStringLiteral("/sysroot"))),
          paths(env),
          store(paths, framework)
    {
        nextReload.status = SkinReloadStatus::Reloaded;
        nextReload.detail = QStringLiteral("fixture reload");
        store.setReloadHandler([this]() {
            ++reloadCalls;
            return nextReload;
        });
    }

    QString themes() const { return store.themesRoot(); }
    QString stateDir() const { return store.stateRoot(); }
    QString conf() const { return store.classicuiPath(); }

    QString ensureDir(const QString &rel) const
    {
        const QString d = root + QLatin1Char('/') + rel;
        QDir().mkpath(d);
        return d;
    }
};

QByteArray pngBytes(int w, int h, const QColor &color = QColor(20, 40, 60, 255))
{
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(color);
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    buffer.close();
    return out;
}

/// 生成一个仅有 4×4 内容、但 IHDR 声明超大尺寸的 PNG（用于校验头部尺寸上限）。
QByteArray pngWithDeclaredSize(int w, int h)
{
    QByteArray data = pngBytes(4, 4, QColor(1, 2, 3, 255));
    auto put = [&data](int off, quint32 v) {
        data[off] = char((v >> 24) & 0xff);
        data[off + 1] = char((v >> 16) & 0xff);
        data[off + 2] = char((v >> 8) & 0xff);
        data[off + 3] = char(v & 0xff);
    };
    put(16, quint32(w));
    put(20, quint32(h));
    return data;
}

QString sha256Hex(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QStringList fileNames(const QString &dir)
{
    QStringList list = QDir(dir).entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    list.sort();
    return list;
}

bool copyFilesFlat(const QString &src, const QString &dst)
{
    QDir().mkpath(dst);
    const QFileInfoList files = QDir(src).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : files) {
        if (!QFile::copy(fi.absoluteFilePath(), dst + QLatin1Char('/') + fi.fileName())) {
            return false;
        }
    }
    return true;
}

const SkinThemeEntry *findEntry(const SkinLibrary &lib, const QString &id)
{
    for (const SkinThemeEntry &e : lib.themes) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

QJsonObject readJsonObject(const QString &path)
{
    return QJsonDocument::fromJson(readFile(path)).object();
}

bool writeJsonObject(const QString &path, const QJsonObject &obj)
{
    return writeFile(path, QJsonDocument(obj).toJson(QJsonDocument::Indented));
}

void setPackageAsset(QJsonObject *manifest, const QString &file, const QByteArray &data)
{
    QJsonArray assets = manifest->value(QStringLiteral("assets")).toArray();
    for (int i = 0; i < assets.size(); ++i) {
        QJsonObject a = assets.at(i).toObject();
        if (a.value(QStringLiteral("file")).toString() == file) {
            a.insert(QStringLiteral("sha256"), sha256Hex(data));
            a.insert(QStringLiteral("size"), data.size());
            assets[i] = a;
        }
    }
    manifest->insert(QStringLiteral("assets"), assets);
}

/// 复制导出包到独立目录并加载其清单，供篡改用例使用。
QString copyPackage(const Fixture &f, const QString &pkgDir, const QString &name, QJsonObject *manifest)
{
    const QString dst = f.ensureDir(QStringLiteral("attack/") + name);
    QDir(dst).removeRecursively();
    QDir(f.root).mkpath(QStringLiteral("attack") + QLatin1Char('/') + name);
    const QString pkg = dst + QStringLiteral("/pkg");
    copyFilesFlat(pkgDir, pkg);
    if (manifest) {
        *manifest = readJsonObject(pkg + QStringLiteral("/skin.json"));
    }
    return pkg;
}

// ===========================================================================
// 1. 四预设生成与关键键
// ===========================================================================

void testPresetMaterialization(Context &ctx)
{
    Fixture f(QStringLiteral("presets"));
    T9_CHECK(ctx, f.store.writeBlockers().isEmpty());

    {
        const SkinLibrary empty = f.store.library();
        T9_CHECK_EQ(ctx, empty.presets.size(), 4);
        T9_CHECK_EQ(ctx, empty.themes.size(), 0);
        T9_CHECK(ctx, !empty.classicuiPresent);
        T9_CHECK(ctx, empty.classicuiValid);
        T9_CHECK_EQ(ctx, empty.activeTheme, QStringLiteral("default"));
        T9_CHECK_EQ(ctx, empty.activeDarkTheme, QStringLiteral("default-dark"));
        T9_CHECK(ctx, !empty.useDarkTheme);
        T9_CHECK(ctx, empty.writable);
        T9_CHECK(ctx, !empty.hasExternalChanges);
        T9_CHECK(ctx, empty.warnings.isEmpty());
    }

    // --- 预设定义：ID、名称、关键键与配方 ---
    T9_CHECK_EQ(ctx, skinPresets().size(), 4);
    T9_CHECK(ctx, skinIsValidThemeId(QStringLiteral("xiaobai-t9-qinglang-light")));
    T9_CHECK(ctx, skinIsValidThemeId(QStringLiteral("xiaobai-t9-contrast-dark")));
    T9_CHECK(ctx, !skinIsValidThemeId(QStringLiteral("bad id")));
    T9_CHECK(ctx, !skinIsValidThemeId(QStringLiteral("../evil")));
    T9_CHECK(ctx, !skinIsValidThemeId(QString()));

    SkinTheme qt;
    SkinRecipeSet qr;
    std::array<SkinImageMode, kSkinImageRoleCount> qm{};
    T9_CHECK(ctx, skinPresetTheme(QStringLiteral("xiaobai-t9-qinglang-light"), &qt, &qr, &qm));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Metadata/Name")), QStringLiteral("Qinglang Light"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Metadata/Name[zh_CN]")), q("清朗·浅色"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Metadata/Version")), QStringLiteral("1"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#1b1f27ff"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/HighlightBackgroundColor")), QStringLiteral("#dde8ffcc"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/HighlightCandidateColor")), QStringLiteral("#0b5fd0ff"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/Background/Image")), QStringLiteral("panel.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/Background/Margin/Left")), QStringLiteral("15"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/ShadowMargin/Bottom")), QStringLiteral("6"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/Highlight/Image")), QStringLiteral("highlight.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/PrevPage/Image")), QStringLiteral("prev.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/NextPage/Image")), QStringLiteral("next.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Menu/Background/Image")), QStringLiteral("menu-bg.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Menu/Highlight/Image")), QStringLiteral("menu-highlight.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Menu/CheckBox/Image")), QStringLiteral("check.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("Menu/SubMenu/Image")), QStringLiteral("arrow.png"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/PageButtonAlignment")), QStringLiteral("Bottom"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/FullWidthHighlight")), QStringLiteral("True"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/EnableBlur")), QStringLiteral("False"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/Background/Color")), QStringLiteral("#f7f9fcf2"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/Background/BorderColor")), QStringLiteral("#c9d2dfff"));
    T9_CHECK_EQ(ctx, qt.value(QStringLiteral("InputPanel/Background/BorderWidth")), QStringLiteral("1"));
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        T9_CHECK(ctx, qm[static_cast<size_t>(i)] == SkinImageMode::Generated);
    }
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Panel)].radius, 8);
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Panel)].borderWidth, 1);
    T9_CHECK(ctx, qr.roles[ri(SkinImageRole::Panel)].shadow);
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Panel)].shadowDy, 2);
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Panel)].shadowBlur, 4);
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#f7f9fcf2"));
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Panel)].border, QStringLiteral("#c9d2dfff"));
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Highlight)].radius, 4);
    T9_CHECK_EQ(ctx, qr.roles[ri(SkinImageRole::Highlight)].fill, QStringLiteral("#dbe7ffcc"));
    T9_CHECK(ctx, !qr.roles[ri(SkinImageRole::Highlight)].shadow);

    SkinTheme dt;
    SkinRecipeSet dr;
    std::array<SkinImageMode, kSkinImageRoleCount> dm{};
    T9_CHECK(ctx, skinPresetTheme(QStringLiteral("xiaobai-t9-qinglang-dark"), &dt, &dr, &dm));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("Metadata/Name")), QStringLiteral("Qinglang Dark"));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("Metadata/Name[zh_CN]")), q("清朗·深色"));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#eef2f8ff"));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("InputPanel/HighlightBackgroundColor")), QStringLiteral("#34527ac0"));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("InputPanel/HighlightCandidateColor")), QStringLiteral("#8fc4ffff"));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("InputPanel/Background/Color")), QStringLiteral("#1d232bf2"));
    T9_CHECK_EQ(ctx, dt.value(QStringLiteral("InputPanel/Background/BorderColor")), QStringLiteral("#3a4553ff"));
    T9_CHECK_EQ(ctx, dr.roles[ri(SkinImageRole::MenuBackground)].fill, QStringLiteral("#1d232bf7"));

    SkinTheme ct;
    SkinRecipeSet cr;
    std::array<SkinImageMode, kSkinImageRoleCount> cm{};
    T9_CHECK(ctx, skinPresetTheme(QStringLiteral("xiaobai-t9-contrast-light"), &ct, &cr, &cm));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("Metadata/Name")), QStringLiteral("High Contrast Light"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("Metadata/Name[zh_CN]")), q("高对比·浅色"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#000000ff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/HighlightBackgroundColor")), QStringLiteral("#e6e6e6ff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/HighlightCandidateColor")), QStringLiteral("#ffffffff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Background/Image")), QString());
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Background/Color")), QStringLiteral("#ffffffff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Background/BorderColor")), QStringLiteral("#000000ff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Background/BorderWidth")), QStringLiteral("1"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Background/Margin/Left")), QStringLiteral("1"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Highlight/Image")), QString());
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Highlight/Color")), QStringLiteral("#000000ff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/Highlight/BorderWidth")), QStringLiteral("0"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("InputPanel/ShadowMargin/Left")), QStringLiteral("0"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("Menu/Background/Image")), QString());
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("Menu/Background/BorderColor")), QStringLiteral("#000000ff"));
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("Menu/CheckBox/Image")), QString());
    T9_CHECK_EQ(ctx, ct.value(QStringLiteral("Menu/SubMenu/Image")), QString());
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        T9_CHECK(ctx, cm[static_cast<size_t>(i)] == SkinImageMode::Native);
    }

    SkinTheme cdt;
    SkinRecipeSet cdr;
    std::array<SkinImageMode, kSkinImageRoleCount> cdm{};
    T9_CHECK(ctx, skinPresetTheme(QStringLiteral("xiaobai-t9-contrast-dark"), &cdt, &cdr, &cdm));
    T9_CHECK_EQ(ctx, cdt.value(QStringLiteral("Metadata/Name")), QStringLiteral("High Contrast Dark"));
    T9_CHECK_EQ(ctx, cdt.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#ffffffff"));
    T9_CHECK_EQ(ctx, cdt.value(QStringLiteral("InputPanel/HighlightBackgroundColor")), QStringLiteral("#333333ff"));
    T9_CHECK_EQ(ctx, cdt.value(QStringLiteral("InputPanel/HighlightCandidateColor")), QStringLiteral("#000000ff"));
    T9_CHECK_EQ(ctx, cdt.value(QStringLiteral("InputPanel/Background/Color")), QStringLiteral("#000000ff"));
    T9_CHECK_EQ(ctx, cdt.value(QStringLiteral("InputPanel/Background/BorderColor")), QStringLiteral("#ffffffff"));
    T9_CHECK(ctx, !skinPresetTheme(QStringLiteral("nope"), nullptr, nullptr, nullptr));

    // 预设模板读取（未物化）：只读、无路径。
    {
        const SkinThemeDataResult pre = f.store.themeData(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, pre.ok);
        T9_CHECK(ctx, !pre.managed);
        T9_CHECK(ctx, pre.readOnly);
        T9_CHECK(ctx, pre.path.isEmpty());
        T9_CHECK(ctx, pre.pngFiles.isEmpty());
        T9_CHECK(ctx, pre.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
        T9_CHECK_EQ(ctx, pre.theme.value(QStringLiteral("Metadata/Name")), QStringLiteral("Qinglang Light"));
        const SkinDraftResult ld = f.store.loadDraft(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, !ld.ok);
        T9_CHECK_CONTAINS(ctx, ld.error, QStringLiteral("内置预设不是受管主题"));
    }

    // --- 应用清朗（配对） ---
    {
        const SkinOperationResult r = f.store.applyPreset(QStringLiteral("xiaobai-t9-qinglang-light"),
                                                          SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, r.ok);
        T9_CHECK(ctx, !r.conflict);
        T9_CHECK_EQ(ctx, r.themeId, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK_EQ(ctx, r.themeIds, QStringList({QStringLiteral("xiaobai-t9-qinglang-light"),
                                                  QStringLiteral("xiaobai-t9-qinglang-dark")}));
        T9_CHECK(ctx, r.transactionId.startsWith(QStringLiteral("tx-")));
        T9_CHECK_EQ(ctx, f.reloadCalls, 1);
        T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Reloaded);
        T9_CHECK(ctx, r.reload.verified());
        T9_CHECK(ctx, r.warnings.isEmpty());

        const QString lightDir = f.themes() + QStringLiteral("/xiaobai-t9-qinglang-light");
        const QString darkDir = f.themes() + QStringLiteral("/xiaobai-t9-qinglang-dark");
        T9_CHECK(ctx, QFileInfo(lightDir + QStringLiteral("/theme.conf")).isFile());
        T9_CHECK(ctx, QFileInfo(darkDir + QStringLiteral("/theme.conf")).isFile());
        const QStringList expectedPngs = {QStringLiteral("arrow.png"), QStringLiteral("check.png"),
                                          QStringLiteral("highlight.png"), QStringLiteral("menu-bg.png"),
                                          QStringLiteral("menu-highlight.png"), QStringLiteral("next.png"),
                                          QStringLiteral("panel.png"), QStringLiteral("prev.png")};
        T9_CHECK_EQ(ctx, fileNames(lightDir), QStringList({QStringLiteral("arrow.png"), QStringLiteral("check.png"),
                                                          QStringLiteral("highlight.png"),
                                                          QStringLiteral("menu-bg.png"),
                                                          QStringLiteral("menu-highlight.png"),
                                                          QStringLiteral("next.png"),
                                                          QStringLiteral("panel.png"),
                                                          QStringLiteral("prev.png"),
                                                          QStringLiteral("theme.conf")}));
        T9_CHECK_EQ(ctx, fileNames(darkDir).size(), expectedPngs.size() + 1);

        // PNG 符合 9-slice 几何：清朗面板 46×46、高亮 28×28、符号 18/18/16/12。
        const QImage panel(lightDir + QStringLiteral("/panel.png"));
        T9_CHECK(ctx, !panel.isNull());
        T9_CHECK_EQ(ctx, panel.width(), 46);
        T9_CHECK_EQ(ctx, panel.height(), 46);
        T9_CHECK(ctx, panel.pixelColor(0, 0).alpha() == 0);
        T9_CHECK(ctx, panel.pixelColor(panel.width() / 2, panel.height() / 2).alpha() > 200);
        const QImage highlight(lightDir + QStringLiteral("/highlight.png"));
        T9_CHECK_EQ(ctx, highlight.width(), 28);
        T9_CHECK_EQ(ctx, highlight.height(), 28);
        T9_CHECK_EQ(ctx, highlight.pixelColor(14, 14).alpha(), 0xcc);
        const QImage prev(lightDir + QStringLiteral("/prev.png"));
        T9_CHECK_EQ(ctx, prev.width(), 18);
        T9_CHECK_EQ(ctx, prev.height(), 18);
        const QImage check(lightDir + QStringLiteral("/check.png"));
        T9_CHECK_EQ(ctx, check.width(), 16);
        int checkInk = 0;
        for (int y = 0; y < check.height(); ++y) {
            for (int x = 0; x < check.width(); ++x) {
                if (check.pixelColor(x, y).alpha() > 0) {
                    ++checkInk;
                }
            }
        }
        T9_CHECK(ctx, checkInk > 0);
        const QImage arrow(lightDir + QStringLiteral("/arrow.png"));
        T9_CHECK_EQ(ctx, arrow.width(), 12);
        T9_CHECK_EQ(ctx, arrow.height(), 12);

        // theme.conf 规范化：8 位小写颜色、没有字体/DPI 等非皮肤键。
        const QString confText = QString::fromUtf8(readFile(lightDir + QStringLiteral("/theme.conf")));
        T9_CHECK_CONTAINS(ctx, confText, QStringLiteral("NormalColor=#1b1f27ff"));
        T9_CHECK_CONTAINS(ctx, confText, QStringLiteral("Image=panel.png"));
        T9_CHECK_CONTAINS(ctx, confText,
                          QByteArray("[InputPanel/Background/Margin]\nLeft=15\nRight=15\nTop=15\nBottom=15"));
        T9_CHECK_CONTAINS(ctx, confText, q("[InputPanel]"));
        T9_CHECK_CONTAINS(ctx, confText, q("[Metadata]"));
        T9_CHECK_NOT_CONTAINS(ctx, confText, QStringLiteral("Font"));
        T9_CHECK_NOT_CONTAINS(ctx, confText, QStringLiteral("DPI"));
        T9_CHECK_NOT_CONTAINS(ctx, confText, QStringLiteral("ScaleWithDPI"));
        T9_CHECK_NOT_CONTAINS(ctx, confText, QStringLiteral("Tray"));

        // classicui.conf 只写三个受管键。
        const QByteArray ini = readFile(f.conf());
        T9_CHECK_EQ(ctx, ini,
                    QByteArray("Theme=xiaobai-t9-qinglang-light\n"
                               "DarkTheme=xiaobai-t9-qinglang-dark\n"
                               "UseDarkTheme=True\n"));
        T9_CHECK_NOT_CONTAINS(ctx, ini, "Font");
        T9_CHECK_NOT_CONTAINS(ctx, ini, "DPI");
        T9_CHECK_NOT_CONTAINS(ctx, ini, "Tray");

        // 状态/基线/备份目录存在且权限收紧。
        T9_CHECK(ctx, QFileInfo(f.stateDir()).isDir());
        T9_CHECK(ctx, QFileInfo(f.stateDir() + QStringLiteral("/state.json")).isFile());
        T9_CHECK(ctx, QFileInfo(f.stateDir() + QStringLiteral("/baselines/xiaobai-t9-qinglang-light/theme.conf")).isFile());
        T9_CHECK(ctx, QFileInfo(f.stateDir() + QStringLiteral("/baselines/xiaobai-t9-qinglang-dark/theme.conf")).isFile());
        QFileDevice::Permissions statePerm = QFileInfo(f.stateDir() + QStringLiteral("/state.json")).permissions();
        T9_CHECK(ctx, statePerm.testFlag(QFileDevice::ReadOwner));
        T9_CHECK(ctx, statePerm.testFlag(QFileDevice::WriteOwner));
        T9_CHECK(ctx, !statePerm.testFlag(QFileDevice::ReadGroup));
        T9_CHECK(ctx, !statePerm.testFlag(QFileDevice::ReadOther));
        QFileDevice::Permissions themePerm = QFileInfo(lightDir + QStringLiteral("/theme.conf")).permissions();
        T9_CHECK(ctx, themePerm.testFlag(QFileDevice::ReadOwner));
        T9_CHECK(ctx, themePerm.testFlag(QFileDevice::ReadGroup));
        T9_CHECK(ctx, themePerm.testFlag(QFileDevice::ReadOther));

        // 主题库与主题数据。
        const SkinLibrary lib = f.store.library();
        T9_CHECK(ctx, lib.writable);
        T9_CHECK(ctx, !lib.hasExternalChanges);
        T9_CHECK(ctx, lib.classicuiPresent);
        T9_CHECK(ctx, lib.classicuiValid);
        T9_CHECK_EQ(ctx, lib.activeTheme, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK_EQ(ctx, lib.activeDarkTheme, QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, lib.useDarkTheme);
        T9_CHECK_EQ(ctx, lib.themes.size(), 2);
        const SkinThemeEntry *light = findEntry(lib, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, light != nullptr);
        if (light) {
            T9_CHECK(ctx, light->managed);
            T9_CHECK(ctx, !light->readOnly);
            T9_CHECK(ctx, light->active);
            T9_CHECK(ctx, !light->activeDark);
            T9_CHECK(ctx, light->complete);
            T9_CHECK(ctx, !light->externalChanged);
            T9_CHECK_EQ(ctx, light->source, SkinThemeSource::Managed);
            T9_CHECK_EQ(ctx, light->origin, QStringLiteral("preset"));
            T9_CHECK_EQ(ctx, light->presetId, QStringLiteral("xiaobai-t9-qinglang-light"));
            T9_CHECK_EQ(ctx, light->family, QStringLiteral("qinglang"));
            T9_CHECK(ctx, !light->dark);
            T9_CHECK_EQ(ctx, light->name, QStringLiteral("Qinglang Light"));
            T9_CHECK_EQ(ctx, light->nameZh, q("清朗·浅色"));
        }
        const SkinThemeEntry *dark = findEntry(lib, QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, dark != nullptr);
        if (dark) {
            T9_CHECK(ctx, dark->activeDark);
            T9_CHECK(ctx, dark->dark);
            T9_CHECK_EQ(ctx, dark->family, QStringLiteral("qinglang"));
        }

        const SkinThemeDataResult td = f.store.themeData(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, td.ok);
        T9_CHECK(ctx, td.managed);
        T9_CHECK(ctx, !td.readOnly);
        T9_CHECK_EQ(ctx, td.origin, QStringLiteral("preset"));
        T9_CHECK_EQ(ctx, td.path, lightDir);
        T9_CHECK_EQ(ctx, td.pngFiles.size(), 8);
        T9_CHECK(ctx, !td.externalChanged);
        T9_CHECK(ctx, td.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
        T9_CHECK(ctx, td.modes[ri(SkinImageRole::PrevPage)] == SkinImageMode::Generated);
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].radius, 8);
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].shadowBlur, 4);
        T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#1b1f27ff"));

        const SkinDraftResult ld = f.store.loadDraft(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, ld.ok);
        T9_CHECK(ctx, !ld.externalChanged);
        T9_CHECK(ctx, ld.draft.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
        T9_CHECK_EQ(ctx, ld.draft.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#1b1f27ff"));
        T9_CHECK_EQ(ctx, ld.draft.recipes.roles[ri(SkinImageRole::CheckBox)].fill, QStringLiteral("#1b1f27ff"));

        // 重复应用：无变化不重写、不重载。
        const SkinOperationResult again = f.store.applyPreset(QStringLiteral("xiaobai-t9-qinglang-light"),
                                                              SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, again.ok);
        T9_CHECK(ctx, !again.conflict);
        T9_CHECK_EQ(ctx, f.reloadCalls, 1);
        T9_CHECK_EQ(ctx, again.reload.status, SkinReloadStatus::NotAttempted);
        T9_CHECK_EQ(ctx, readFile(f.conf()), ini);
    }

    // --- 应用高对比（仅浅色）：不改 DarkTheme，不生成图片 ---
    {
        const SkinOperationResult r = f.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::LightOnly);
        T9_CHECK(ctx, r.ok);
        T9_CHECK_EQ(ctx, r.themeId, QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK_EQ(ctx, r.themeIds, QStringList({QStringLiteral("xiaobai-t9-contrast-light")}));
        T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Reloaded);
        T9_CHECK_EQ(ctx, f.reloadCalls, 2);
        T9_CHECK_EQ(ctx, readFile(f.conf()),
                    QByteArray("Theme=xiaobai-t9-contrast-light\n"
                               "DarkTheme=xiaobai-t9-qinglang-dark\n"
                               "UseDarkTheme=False\n"));
        const QString dir = f.themes() + QStringLiteral("/xiaobai-t9-contrast-light");
        T9_CHECK_EQ(ctx, fileNames(dir), QStringList({QStringLiteral("theme.conf")}));
        const QByteArray conf = readFile(dir + QStringLiteral("/theme.conf"));
        T9_CHECK_CONTAINS(ctx, conf, "NormalColor=#000000ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "Image=\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderColor=#000000ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderWidth=1\n");

        const SkinThemeDataResult td = f.store.themeData(QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK(ctx, td.ok);
        T9_CHECK(ctx, td.pngFiles.isEmpty());
        for (int i = 0; i < kSkinImageRoleCount; ++i) {
            T9_CHECK(ctx, td.modes[static_cast<size_t>(i)] == SkinImageMode::Native);
        }
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].borderWidth, 1);
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#ffffffff"));
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].border, QStringLiteral("#000000ff"));
        T9_CHECK(ctx, !td.recipes.roles[ri(SkinImageRole::Panel)].shadow);

        const SkinLibrary lib = f.store.library();
        T9_CHECK_EQ(ctx, lib.themes.size(), 3);
        const SkinThemeEntry *c = findEntry(lib, QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK(ctx, c != nullptr);
        if (c) {
            T9_CHECK(ctx, c->active);
            T9_CHECK_EQ(ctx, c->name, QStringLiteral("High Contrast Light"));
            T9_CHECK_EQ(ctx, c->nameZh, q("高对比·浅色"));
            T9_CHECK_EQ(ctx, c->family, QStringLiteral("contrast"));
        }
        const SkinThemeEntry *qd = findEntry(lib, QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, qd != nullptr);
        if (qd) {
            T9_CHECK(ctx, !qd->active);
            T9_CHECK(ctx, qd->activeDark);
            T9_CHECK(ctx, !lib.useDarkTheme);
        }
    }

    // --- 应用高对比（配对）：新增深色只写 theme.conf ---
    {
        const SkinOperationResult r = f.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, r.ok);
        T9_CHECK_EQ(ctx, r.themeId, QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK_EQ(ctx, r.themeIds, QStringList({QStringLiteral("xiaobai-t9-contrast-light"),
                                                  QStringLiteral("xiaobai-t9-contrast-dark")}));
        T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Reloaded);
        T9_CHECK_EQ(ctx, f.reloadCalls, 3);
        T9_CHECK_EQ(ctx, readFile(f.conf()),
                    QByteArray("Theme=xiaobai-t9-contrast-light\n"
                               "DarkTheme=xiaobai-t9-contrast-dark\n"
                               "UseDarkTheme=True\n"));
        const QString dir = f.themes() + QStringLiteral("/xiaobai-t9-contrast-dark");
        T9_CHECK_EQ(ctx, fileNames(dir), QStringList({QStringLiteral("theme.conf")}));
        const QByteArray conf = readFile(dir + QStringLiteral("/theme.conf"));
        T9_CHECK_CONTAINS(ctx, conf, "NormalColor=#ffffffff\n");
        T9_CHECK_CONTAINS(ctx, conf, "Image=\n");
        T9_CHECK_CONTAINS(ctx, conf, "Color=#000000ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderColor=#ffffffff\n");
        T9_CHECK_CONTAINS(ctx, conf, "HighlightBackgroundColor=#333333ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "HighlightCandidateColor=#000000ff\n");
    }

    // --- 仅深色模式与按预设 ID 传参 ---
    {
        const SkinOperationResult r = f.store.applyPreset(QStringLiteral("xiaobai-t9-qinglang-dark"),
                                                          SkinPresetApplyMode::DarkOnly);
        T9_CHECK(ctx, r.ok);
        T9_CHECK_EQ(ctx, r.themeId, QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK_EQ(ctx, r.themeIds, QStringList({QStringLiteral("xiaobai-t9-qinglang-dark")}));
        T9_CHECK_EQ(ctx, readFile(f.conf()),
                    QByteArray("Theme=xiaobai-t9-qinglang-dark\n"
                               "DarkTheme=xiaobai-t9-contrast-dark\n"
                               "UseDarkTheme=False\n"));
        T9_CHECK_EQ(ctx, f.reloadCalls, 4);
    }
    {
        const SkinOperationResult bad = f.store.applyPreset(QStringLiteral("nope"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, !bad.ok);
        T9_CHECK_CONTAINS(ctx, bad.error, QStringLiteral("未知的预设或预设族"));
        T9_CHECK_EQ(ctx, f.reloadCalls, 4);
    }

    // --- 事务历史（新→旧） ---
    {
        const QList<SkinTransactionInfo> txs = f.store.transactions();
        T9_CHECK_EQ(ctx, txs.size(), 4);
        if (txs.size() == 4) {
            T9_CHECK_EQ(ctx, txs.at(0).type, QStringLiteral("apply-preset"));
            T9_CHECK_EQ(ctx, txs.at(0).themeId, QStringLiteral("xiaobai-t9-qinglang-dark"));
            T9_CHECK_EQ(ctx, txs.at(3).themeId, QStringLiteral("xiaobai-t9-qinglang-light"));
            T9_CHECK(ctx, !txs.at(0).rolledBack);
            T9_CHECK(ctx, txs.at(0).id == txs.at(0).id && !txs.at(0).createdAt.isEmpty());
            T9_CHECK(ctx, txs.at(0).changedPaths.contains(f.conf()));
        }
    }
}

// ===========================================================================
// 2. classicui 键级 INI 修补
// ===========================================================================

void testIniPatcher(Context &ctx)
{
    // 注释/空行/其它键/行内注释全部逐字节保留，仅改键值。
    {
        const QByteArray original = "# top\n"
                                    "Font=\"Noto Sans 11\"\n"
                                    "\n"
                                    "Theme=default # inline\n"
                                    "DarkTheme=\"default-dark\"\n"
                                    "UseDarkTheme=False\n";
        const QList<SkinIniChange> changes = {
            SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("xiaobai-t9-qinglang-light")},
            SkinIniChange{QStringLiteral("UseDarkTheme"), true, QStringLiteral("True")},
        };
        const SkinIniPatchResult pr = SkinIni::patch(original, changes);
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, QByteArray("# top\n"
                                                "Font=\"Noto Sans 11\"\n"
                                                "\n"
                                                "Theme=xiaobai-t9-qinglang-light # inline\n"
                                                "DarkTheme=\"default-dark\"\n"
                                                "UseDarkTheme=True\n"));
        T9_CHECK_EQ(ctx, pr.edits.size(), 2);
        if (pr.edits.size() == 2) {
            T9_CHECK(ctx, pr.edits.at(0).hadKey);
            T9_CHECK(ctx, pr.edits.at(0).changed);
            T9_CHECK_EQ(ctx, pr.edits.at(0).oldValue, QStringLiteral("default"));
            T9_CHECK_EQ(ctx, pr.edits.at(1).oldValue, QStringLiteral("False"));
        }
    }
    // 缺失键追加到末尾（文件仍处于顶层）。
    {
        const QByteArray original = "# only\nFont=\"X 11\"\n";
        const QList<SkinIniChange> changes = {
            SkinIniChange{QStringLiteral("DarkTheme"), true, QStringLiteral("default-dark")},
            SkinIniChange{QStringLiteral("UseDarkTheme"), true, QStringLiteral("False")},
        };
        const SkinIniPatchResult pr = SkinIni::patch(original, changes);
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, QByteArray("# only\nFont=\"X 11\"\nDarkTheme=default-dark\nUseDarkTheme=False\n"));
        T9_CHECK_EQ(ctx, pr.edits.size(), 2);
        if (pr.edits.size() == 2) {
            T9_CHECK(ctx, !pr.edits.at(0).hadKey);
            T9_CHECK(ctx, pr.edits.at(0).changed);
        }
    }
    // 段内同名键不受影响；文件以未结束的段结尾时拒绝追加新键。
    {
        const QByteArray original = "Theme=default\n[Ext]\nTheme=keep\nNum=3\n";
        const SkinIniPatchResult ok = SkinIni::patch(
            original, {SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("new")}});
        T9_CHECK(ctx, ok.ok);
        T9_CHECK_EQ(ctx, ok.content, QByteArray("Theme=new\n[Ext]\nTheme=keep\nNum=3\n"));
        const SkinIniPatchResult bad = SkinIni::patch(
            original, {SkinIniChange{QStringLiteral("Other"), true, QStringLiteral("x")}});
        T9_CHECK(ctx, !bad.ok);
        T9_CHECK_CONTAINS(ctx, bad.error, QStringLiteral("以未结束的段结尾"));
    }
    // CRLF 换行逐字节保留。
    {
        const QByteArray original = "A=1\r\n# c\r\nTheme=default\r\nB=2\r\n";
        const SkinIniPatchResult pr =
            SkinIni::patch(original, {SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("x")}});
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, QByteArray("A=1\r\n# c\r\nTheme=x\r\nB=2\r\n"));
        const QByteArray crlfAppend = "A=1\r\nB=2\r\n";
        const SkinIniPatchResult pa =
            SkinIni::patch(crlfAppend, {SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("x")}});
        T9_CHECK(ctx, pa.ok);
        T9_CHECK_EQ(ctx, pa.content, QByteArray("A=1\r\nB=2\r\nTheme=x\r\n"));
    }
    // 含空格的值加引号；可被重新解析回原值。
    {
        const QByteArray original = "PageButtonAlignment=Bottom\n";
        const SkinIniPatchResult pr = SkinIni::patch(
            original, {SkinIniChange{QStringLiteral("PageButtonAlignment"), true, QStringLiteral("Last Candidate")}});
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, QByteArray("PageButtonAlignment=\"Last Candidate\"\n"));
        QMap<QString, QString> parsed;
        QStringList dups;
        QString err;
        T9_CHECK(ctx, SkinIni::parse(pr.content, &parsed, &dups, &err));
        T9_CHECK_EQ(ctx, parsed.value(QStringLiteral("PageButtonAlignment")), QStringLiteral("Last Candidate"));
    }
    // 重复键只改最后一个生效行并告警。
    {
        const QByteArray original = "Theme=one\n# mid\nTheme=two\n";
        const SkinIniPatchResult pr =
            SkinIni::patch(original, {SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("three")}});
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, QByteArray("Theme=one\n# mid\nTheme=three\n"));
        T9_CHECK_EQ(ctx, pr.edits.size(), 1);
        if (pr.edits.size() == 1) {
            T9_CHECK(ctx, pr.edits.at(0).duplicate);
        }
        T9_CHECK(ctx, !pr.warnings.isEmpty());
    }
    // 值未变：逐字节不变。
    {
        const QByteArray original = "Theme=keep # c\n";
        const SkinIniPatchResult pr =
            SkinIni::patch(original, {SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("keep")}});
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, original);
        T9_CHECK_EQ(ctx, pr.edits.size(), 1);
        if (pr.edits.size() == 1) {
            T9_CHECK(ctx, !pr.edits.at(0).changed);
        }
    }
    // 删除键（present=false）删除行并保留其它内容。
    {
        const QByteArray original = "A=1\nTheme=default # c\nB=2\n";
        const SkinIniPatchResult pr = SkinIni::patch(
            original, {SkinIniChange{QStringLiteral("Theme"), false, QString()}});
        T9_CHECK(ctx, pr.ok);
        T9_CHECK_EQ(ctx, pr.content, QByteArray("A=1\nB=2\n"));
    }
    // 非法输入拒绝：坏引号、坏节头。
    {
        const SkinIniPatchResult pr =
            SkinIni::patch("Theme=\"unterminated\n", {SkinIniChange{QStringLiteral("Theme"), true, QStringLiteral("x")}});
        T9_CHECK(ctx, !pr.ok);
        T9_CHECK(ctx, !pr.error.isEmpty());
        QMap<QString, QString> parsed;
        QString err;
        T9_CHECK(ctx, !SkinIni::parse("Theme=\"unterminated\n", &parsed, nullptr, &err));
        T9_CHECK(ctx, !SkinIni::parse("[Unclosed\nA=1\n", &parsed, nullptr, &err));
    }
}

void testClassicUiPatching(Context &ctx)
{
    Fixture f(QStringLiteral("classicui"));
    QDir().mkpath(QFileInfo(f.conf()).absolutePath());
    const QByteArray original = "# 顶部注释\n"
                                "Font=\"Noto Sans CJK SC 11\"\n"
                                "# 主题\n"
                                "Theme=default  # 保留行内注释\n"
                                "# 深色主题\n"
                                "DarkTheme=default-dark\n"
                                "UseDarkTheme=False\n"
                                "MenuFont=\"Noto Sans CJK SC 11\"\n"
                                "[Custom]\n"
                                "Key=Value  # 段内键\n";
    T9_CHECK(ctx, writeFile(f.conf(), original));

    const SkinOperationResult r = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
    T9_CHECK(ctx, r.ok);
    T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Reloaded);
    T9_CHECK_EQ(ctx, readFile(f.conf()),
                QByteArray("# 顶部注释\n"
                           "Font=\"Noto Sans CJK SC 11\"\n"
                           "# 主题\n"
                           "Theme=xiaobai-t9-qinglang-light # 保留行内注释\n"
                           "# 深色主题\n"
                           "DarkTheme=xiaobai-t9-qinglang-dark\n"
                           "UseDarkTheme=True\n"
                           "MenuFont=\"Noto Sans CJK SC 11\"\n"
                           "[Custom]\n"
                           "Key=Value  # 段内键\n"));
    const QByteArray afterFirst = readFile(f.conf());
    T9_CHECK_NOT_CONTAINS(ctx, afterFirst, "Font=xiaobai");
    T9_CHECK_NOT_CONTAINS(ctx, afterFirst, "DPI");
    T9_CHECK_NOT_CONTAINS(ctx, afterFirst, "Tray");

    // 再次应用同一预设：不重写文件、不重载。
    const int calls = f.reloadCalls;
    const SkinOperationResult again = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
    T9_CHECK(ctx, again.ok);
    T9_CHECK_EQ(ctx, readFile(f.conf()), afterFirst);
    T9_CHECK_EQ(ctx, f.reloadCalls, calls);
    T9_CHECK_EQ(ctx, again.reload.status, SkinReloadStatus::NotAttempted);

    // 缺键追加 + 已有键原地替换 + 缩进/等号空格保留。
    {
        Fixture g(QStringLiteral("classicui-append"));
        QDir().mkpath(QFileInfo(g.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(g.conf(), "# 仅注释\nFont = \"Noto Sans 11\"\n"));
        const SkinOperationResult a = g.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::LightOnly);
        T9_CHECK(ctx, a.ok);
        T9_CHECK_EQ(ctx, readFile(g.conf()),
                    QByteArray("# 仅注释\nFont = \"Noto Sans 11\"\nTheme=xiaobai-t9-contrast-light\nUseDarkTheme=False\n"));
        const SkinOperationResult b = g.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, b.ok);
        T9_CHECK_EQ(ctx, readFile(g.conf()),
                    QByteArray("# 仅注释\nFont = \"Noto Sans 11\"\nTheme=xiaobai-t9-qinglang-light\n"
                               "UseDarkTheme=True\nDarkTheme=xiaobai-t9-qinglang-dark\n"));
        // 原文件里的键行带等号空格（不是本库写入的）：保留 `Key = ` 风格。
        Fixture h(QStringLiteral("classicui-spacing"));
        QDir().mkpath(QFileInfo(h.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(h.conf(), "Font = \"Noto Sans 11\"\nTheme = default\nDarkTheme = default-dark\n"
                                          "UseDarkTheme = false\n"));
        const SkinOperationResult c = h.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, c.ok);
        T9_CHECK_EQ(ctx, readFile(h.conf()),
                    QByteArray("Font = \"Noto Sans 11\"\nTheme = xiaobai-t9-qinglang-light\n"
                               "DarkTheme = xiaobai-t9-qinglang-dark\nUseDarkTheme = True\n"));
    }

    // 损坏的 classicui.conf：只读查询报告不可解析，写操作拒绝且不修改文件。
    {
        Fixture b(QStringLiteral("classicui-broken"));
        QDir().mkpath(QFileInfo(b.conf()).absolutePath());
        const QByteArray broken = "Theme=\"unterminated\n";
        T9_CHECK(ctx, writeFile(b.conf(), broken));
        const SkinLibrary lib = b.store.library();
        T9_CHECK(ctx, lib.classicuiPresent);
        T9_CHECK(ctx, !lib.classicuiValid);
        T9_CHECK(ctx, !lib.classicuiError.isEmpty());
        T9_CHECK(ctx, !lib.warnings.isEmpty());
        const SkinOperationResult a = b.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, !a.ok);
        T9_CHECK_CONTAINS(ctx, a.error, QStringLiteral("解析失败"));
        T9_CHECK_EQ(ctx, readFile(b.conf()), broken);
        T9_CHECK_EQ(ctx, b.reloadCalls, 0);
        T9_CHECK(ctx, !QFileInfo(b.themes() + QStringLiteral("/xiaobai-t9-qinglang-light")).exists());
    }
}

// ===========================================================================
// 3. 外部修改冲突检测
// ===========================================================================

void testExternalChangeConflicts(Context &ctx)
{
    Fixture f(QStringLiteral("external"));
    QDir().mkpath(QFileInfo(f.conf()).absolutePath());
    T9_CHECK(ctx, writeFile(f.conf(), "# keep\nFont=\"X 10\"\nTheme=default\nDarkTheme=default-dark\n"
                                      "UseDarkTheme=False\n"));

    const SkinOperationResult first = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
    T9_CHECK(ctx, first.ok);
    const QByteArray iniAfterFirst = readFile(f.conf());
    const QString lightDir = f.themes() + QStringLiteral("/xiaobai-t9-qinglang-light");
    const QByteArray themeAfterFirst = readFile(lightDir + QStringLiteral("/theme.conf"));
    const int callsAfterFirst = f.reloadCalls;

    // --- 主题目录被外部修改 ---
    T9_CHECK(ctx, writeFile(lightDir + QStringLiteral("/theme.conf"), themeAfterFirst + "\n# external edit\n"));
    {
        const SkinLibrary lib = f.store.library();
        T9_CHECK(ctx, lib.hasExternalChanges);
        const SkinThemeEntry *e = findEntry(lib, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, e != nullptr);
        if (e) {
            T9_CHECK(ctx, e->externalChanged);
            T9_CHECK(ctx, !e->warnings.isEmpty());
        }
    }
    {
        const SkinOperationResult r = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, !r.ok);
        T9_CHECK(ctx, r.conflict);
        T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("检测到外部修改"));
        T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK_EQ(ctx, readFile(f.conf()), iniAfterFirst);
        T9_CHECK_CONTAINS(ctx, readFile(lightDir + QStringLiteral("/theme.conf")), "# external edit");
        T9_CHECK_EQ(ctx, f.reloadCalls, callsAfterFirst);
    }
    {
        const SkinDraftResult ld = f.store.loadDraft(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, ld.ok);
        T9_CHECK(ctx, ld.externalChanged);
        const SkinOperationResult sv = f.store.saveTheme(QStringLiteral("xiaobai-t9-qinglang-light"), ld.draft, false);
        T9_CHECK(ctx, !sv.ok);
        T9_CHECK(ctx, sv.conflict);
        T9_CHECK_CONTAINS(ctx, sv.error, QStringLiteral("检测到外部修改"));
        const SkinOperationResult rs = f.store.resetTheme(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, !rs.ok);
        T9_CHECK(ctx, rs.conflict);
        const SkinOperationResult dl = f.store.deleteTheme(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, !dl.ok);
        T9_CHECK(ctx, dl.conflict);
        T9_CHECK_CONTAINS(ctx, readFile(lightDir + QStringLiteral("/theme.conf")), "# external edit");
    }
    {
        // force=true 才允许覆盖外部修改。
        const SkinOperationResult r =
            f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired, true);
        T9_CHECK(ctx, r.ok);
        T9_CHECK_EQ(ctx, readFile(lightDir + QStringLiteral("/theme.conf")), themeAfterFirst);
        T9_CHECK(ctx, !f.store.library().hasExternalChanges);
        T9_CHECK_EQ(ctx, readFile(f.conf()), iniAfterFirst);
    }

    // --- classicui.conf 受管键被外部修改（这次改删除的键，确保与其它写操作互不干扰） ---
    const bool wasDeleted = !readFile(f.conf()).contains("DarkTheme=");
    Q_UNUSED(wasDeleted);
    {
        Fixture g(QStringLiteral("external-key"));
        QDir().mkpath(QFileInfo(g.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(g.conf(), "# keep\nFont=\"X 10\"\nTheme=default\nDarkTheme=default-dark\n"
                                          "UseDarkTheme=False\n"));
        const SkinOperationResult a = g.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, a.ok);
        const QByteArray base = readFile(g.conf());
        QByteArray modified = base;
        modified.replace("UseDarkTheme=True", "UseDarkTheme=False");
        T9_CHECK(ctx, modified != base);
        T9_CHECK(ctx, writeFile(g.conf(), modified));
        const int calls = g.reloadCalls;
        {
            const SkinLibrary lib = g.store.library();
            T9_CHECK(ctx, lib.hasExternalChanges);
            T9_CHECK_CONTAINS(ctx, lib.warnings.join(QLatin1Char('\n')),
                              QStringLiteral("classicui.conf 的键 UseDarkTheme 已被外部修改"));
        }
        {
            const SkinOperationResult r = g.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
            T9_CHECK(ctx, !r.ok);
            T9_CHECK(ctx, r.conflict);
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("classicui.conf 的键 UseDarkTheme 已被外部修改"));
            T9_CHECK_EQ(ctx, readFile(g.conf()), modified);
            T9_CHECK_EQ(ctx, g.reloadCalls, calls);
            const SkinThemeDataResult td = g.store.themeData(QStringLiteral("xiaobai-t9-qinglang-light"));
            T9_CHECK(ctx, td.ok);
            T9_CHECK(ctx, !td.externalChanged);
        }
        {
            // 只读/无关操作仍可做：copy 未引用该键的预设不写 classicui。
            const SkinOperationResult cp = g.store.copyTheme(QStringLiteral("xiaobai-t9-qinglang-light"),
                                                             QStringLiteral("Copy Without Apply"));
            T9_CHECK(ctx, cp.ok);
            T9_CHECK_EQ(ctx, readFile(g.conf()), modified);
        }
        {
            const SkinOperationResult r =
                g.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired, true);
            T9_CHECK(ctx, r.ok);
            T9_CHECK_CONTAINS(ctx, readFile(g.conf()), "UseDarkTheme=True\n");
            T9_CHECK(ctx, !g.store.library().hasExternalChanges);
        }
        {
            // 非受管键变化（注释追加）不构成冲突：写入时保留并被接受，基准刷新。
            QByteArray c = readFile(g.conf());
            c.append("# user comment\n");
            T9_CHECK(ctx, writeFile(g.conf(), c));
            T9_CHECK(ctx, !g.store.library().hasExternalChanges);
            const SkinOperationResult r = g.store.applyPreset(QStringLiteral("contrast"),
                                                              SkinPresetApplyMode::LightOnly);
            T9_CHECK(ctx, r.ok);
            T9_CHECK_CONTAINS(ctx, readFile(g.conf()), "# user comment\n");
            T9_CHECK_CONTAINS(ctx, readFile(g.conf()), "Theme=xiaobai-t9-contrast-light\n");
            T9_CHECK(ctx, !g.store.library().hasExternalChanges);
        }
    }

    // --- 未物化预设与不存在主题的 applyTheme/applyThemePair 拒绝 ---
    {
        Fixture h(QStringLiteral("external-apply"));
        QDir().mkpath(QFileInfo(h.conf()).absolutePath());
        const SkinOperationResult r1 = h.store.applyTheme(QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, !r1.ok);
        T9_CHECK_CONTAINS(ctx, r1.error, QStringLiteral("尚未物化"));
        const SkinOperationResult r2 = h.store.applyTheme(QStringLiteral("no-such-theme"));
        T9_CHECK(ctx, !r2.ok);
        T9_CHECK_CONTAINS(ctx, r2.error, QStringLiteral("主题不存在"));
        const SkinOperationResult r3 = h.store.applyThemePair(QStringLiteral("xiaobai-t9-qinglang-light"),
                                                              QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, !r3.ok);
        T9_CHECK_CONTAINS(ctx, r3.error, QStringLiteral("尚未物化"));
        T9_CHECK(ctx, !QFileInfo(h.conf()).exists());
        T9_CHECK_EQ(ctx, h.reloadCalls, 0);
    }

    // --- 外部用户主题 / 系统主题：只读，可复制/应用/导出 ---
    {
        Fixture u(QStringLiteral("external-user"));
        QDir().mkpath(QFileInfo(u.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(u.conf(), "Font=\"X 10\"\nTheme=default\nDarkTheme=default-dark\nUseDarkTheme=False\n"));
        const QString managedDir = f.themes() + QStringLiteral("/xiaobai-t9-qinglang-light");
        T9_CHECK(ctx, copyFilesFlat(managedDir, u.themes() + QStringLiteral("/my-theme")));
        QString myConf = QString::fromUtf8(readFile(u.themes() + QStringLiteral("/my-theme/theme.conf")));
        myConf.replace(QStringLiteral("Qinglang Light"), QStringLiteral("My Theme"));
        T9_CHECK(ctx, writeFile(u.themes() + QStringLiteral("/my-theme/theme.conf"), myConf.toUtf8()));

        // 系统主题位于 sysroot。
        const QString sysDir = u.root + QStringLiteral("/sysroot/usr/share/fcitx5/themes/sys-theme");
        T9_CHECK(ctx, copyFilesFlat(managedDir, sysDir));

        {
            const SkinLibrary lib = u.store.library();
            T9_CHECK_EQ(ctx, lib.themes.size(), 2);
            const SkinThemeEntry *mine = findEntry(lib, QStringLiteral("my-theme"));
            T9_CHECK(ctx, mine != nullptr);
            if (mine) {
                T9_CHECK(ctx, !mine->managed);
                T9_CHECK(ctx, mine->readOnly);
                T9_CHECK_EQ(ctx, mine->source, SkinThemeSource::User);
                T9_CHECK_EQ(ctx, mine->origin, QStringLiteral("user"));
                T9_CHECK_EQ(ctx, mine->name, QStringLiteral("My Theme"));
                T9_CHECK(ctx, mine->complete);
            }
            const SkinThemeEntry *sys = findEntry(lib, QStringLiteral("sys-theme"));
            T9_CHECK(ctx, sys != nullptr);
            if (sys) {
                T9_CHECK(ctx, !sys->managed);
                T9_CHECK(ctx, sys->readOnly);
                T9_CHECK_EQ(ctx, sys->source, SkinThemeSource::System);
                T9_CHECK_EQ(ctx, sys->origin, QStringLiteral("system"));
            }
        }
        {
            const SkinOperationResult bad = u.store.deleteTheme(QStringLiteral("my-theme"));
            T9_CHECK(ctx, !bad.ok);
            T9_CHECK_CONTAINS(ctx, bad.error, QStringLiteral("只能删除受管主题"));
            const SkinOperationResult badSave = u.store.saveTheme(QStringLiteral("my-theme"), SkinDraft());
            T9_CHECK(ctx, !badSave.ok);
            T9_CHECK_CONTAINS(ctx, badSave.error, QStringLiteral("只能保存受管主题"));
            const SkinDraftResult ld = u.store.loadDraft(QStringLiteral("my-theme"));
            T9_CHECK(ctx, !ld.ok);
            T9_CHECK_CONTAINS(ctx, ld.error, QStringLiteral("仅受管主题可编辑"));
        }
        {
            const SkinOperationResult r = u.store.applyTheme(QStringLiteral("my-theme"));
            T9_CHECK(ctx, r.ok);
            T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Reloaded);
            T9_CHECK_CONTAINS(ctx, readFile(u.conf()), "Theme=my-theme\n");
            T9_CHECK_CONTAINS(ctx, readFile(u.conf()), "UseDarkTheme=False\n");
            T9_CHECK_CONTAINS(ctx, readFile(u.conf()), "DarkTheme=default-dark\n");
            const SkinThemeDataResult td = u.store.themeData(QStringLiteral("my-theme"));
            T9_CHECK(ctx, td.ok);
            T9_CHECK(ctx, td.readOnly);
            T9_CHECK(ctx, !td.managed);
            T9_CHECK_EQ(ctx, td.origin, QStringLiteral("user"));
            T9_CHECK_EQ(ctx, td.pngFiles.size(), 8);
        }
        {
            // 复制用户主题（显示名覆盖 Name 与 Name[zh_CN]）。
            const SkinOperationResult cp = u.store.copyTheme(QStringLiteral("my-theme"), q("我的主题"), true);
            T9_CHECK(ctx, cp.ok);
            T9_CHECK_EQ(ctx, cp.themeId, QStringLiteral("my-theme-copy"));
            T9_CHECK_EQ(ctx, cp.themeIds, QStringList({QStringLiteral("my-theme-copy")}));
            T9_CHECK_EQ(ctx, readFile(u.conf()).contains("Theme=my-theme-copy\n"), true);
            T9_CHECK_CONTAINS(ctx, readFile(u.conf()), "UseDarkTheme=False\n");
            const SkinThemeDataResult td = u.store.themeData(QStringLiteral("my-theme-copy"));
            T9_CHECK(ctx, td.ok);
            T9_CHECK(ctx, td.managed);
            T9_CHECK_EQ(ctx, td.origin, QStringLiteral("custom"));
            T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Metadata/Name")), q("我的主题"));
            T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Metadata/Name[zh_CN]")), q("我的主题"));
            T9_CHECK(ctx, QFileInfo(u.stateDir() + QStringLiteral("/baselines/my-theme-copy/theme.conf")).isFile());
            T9_CHECK_EQ(ctx, fileNames(u.themes() + QStringLiteral("/my-theme-copy")).size(), 9);
        }
        {
            // 复制系统主题与未物化预设（不先落盘）。
            const SkinOperationResult cp = u.store.copyTheme(QStringLiteral("sys-theme"));
            T9_CHECK(ctx, cp.ok);
            T9_CHECK_EQ(ctx, cp.themeId, QStringLiteral("sys-theme-copy"));
            const SkinThemeDataResult td = u.store.themeData(QStringLiteral("sys-theme-copy"));
            T9_CHECK(ctx, td.ok);
            T9_CHECK_EQ(ctx, td.origin, QStringLiteral("custom"));
            T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Metadata/Name")), QStringLiteral("Qinglang Light Copy"));
            T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Metadata/Name[zh_CN]")), q("清朗·浅色 副本"));

            const SkinOperationResult cp2 = u.store.copyTheme(QStringLiteral("xiaobai-t9-contrast-light"));
            T9_CHECK(ctx, cp2.ok);
            T9_CHECK_EQ(ctx, cp2.themeId, QStringLiteral("xiaobai-t9-contrast-light-copy"));
            const SkinThemeDataResult td2 = u.store.themeData(QStringLiteral("xiaobai-t9-contrast-light-copy"));
            T9_CHECK(ctx, td2.ok);
            T9_CHECK(ctx, td2.managed);
            T9_CHECK(ctx, !QFileInfo(u.themes() + QStringLiteral("/xiaobai-t9-contrast-light")).exists());
            for (int i = 0; i < kSkinImageRoleCount; ++i) {
                T9_CHECK(ctx, td2.modes[static_cast<size_t>(i)] == SkinImageMode::Native);
            }
            T9_CHECK_EQ(ctx, fileNames(u.themes() + QStringLiteral("/xiaobai-t9-contrast-light-copy")).size(), 1);
            const SkinOperationResult missing = u.store.copyTheme(QStringLiteral("nope"));
            T9_CHECK(ctx, !missing.ok);
            T9_CHECK_CONTAINS(ctx, missing.error, QStringLiteral("来源主题不存在"));
        }
    }
}

// ===========================================================================
// 4. 保存编辑、自定义图片、重置、删除改绑
// ===========================================================================

void testSaveResetAndDelete(Context &ctx)
{
    Fixture f(QStringLiteral("edit"));
    QDir().mkpath(QFileInfo(f.conf()).absolutePath());
    T9_CHECK(ctx, writeFile(f.conf(), "Font=\"X 10\"\n"));
    const SkinOperationResult applied = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
    T9_CHECK(ctx, applied.ok);
    const QString lightId = QStringLiteral("xiaobai-t9-qinglang-light");
    const QString darkId = QStringLiteral("xiaobai-t9-qinglang-dark");
    const QString lightDir = f.themes() + QLatin1Char('/') + lightId;
    const QString darkDir = f.themes() + QLatin1Char('/') + darkId;
    const QByteArray presetConf = readFile(lightDir + QStringLiteral("/theme.conf"));
    const QByteArray presetPanel = readFile(lightDir + QStringLiteral("/panel.png"));
    T9_CHECK_EQ(ctx, readFile(f.conf()),
                QByteArray("Font=\"X 10\"\nTheme=xiaobai-t9-qinglang-light\nDarkTheme=xiaobai-t9-qinglang-dark\n"
                           "UseDarkTheme=True\n"));

    // --- 编辑配方/颜色并保存（apply=true 固定绑定） ---
    {
        SkinDraftResult ld = f.store.loadDraft(lightId);
        T9_CHECK(ctx, ld.ok);
        SkinDraft d = ld.draft;
        d.recipes.roles[ri(SkinImageRole::Panel)].radius = 12;
        d.recipes.roles[ri(SkinImageRole::Panel)].fill = QStringLiteral("#e8eef8ff");
        d.recipes.roles[ri(SkinImageRole::Panel)].shadow = true;
        d.recipes.roles[ri(SkinImageRole::Panel)].shadowDy = 4;
        d.recipes.roles[ri(SkinImageRole::Panel)].shadowBlur = 8;
        d.theme.setValue(QStringLiteral("InputPanel/NormalColor"), QStringLiteral("#112233"));
        T9_CHECK(ctx, SkinStore::validateDraft(d));
        QString verr;
        T9_CHECK(ctx, !SkinStore::validateDraft(SkinDraft(), &verr)); // 空草稿：无名称/非法配方
        const int callsBefore = f.reloadCalls;
        const SkinOperationResult sv = f.store.saveTheme(lightId, d, true);
        T9_CHECK(ctx, sv.ok);
        T9_CHECK_EQ(ctx, sv.themeId, lightId);
        T9_CHECK_EQ(ctx, sv.themeIds, QStringList({lightId}));
        T9_CHECK(ctx, sv.transactionId.startsWith(QStringLiteral("tx-")));
        T9_CHECK_EQ(ctx, sv.reload.status, SkinReloadStatus::Reloaded);
        T9_CHECK_EQ(ctx, f.reloadCalls, callsBefore + 1);
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=xiaobai-t9-qinglang-light\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Font=\"X 10\"\n");

        const QByteArray conf = readFile(lightDir + QStringLiteral("/theme.conf"));
        T9_CHECK_CONTAINS(ctx, conf, "NormalColor=#112233ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "Color=#e8eef8ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderColor=#c9d2dfff\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderWidth=1\n");
        T9_CHECK_CONTAINS(ctx, conf,
                          QByteArray("[InputPanel/ShadowMargin]\nLeft=8\nRight=8\nTop=8\nBottom=12"));
        T9_CHECK_CONTAINS(ctx, conf,
                          QByteArray("[InputPanel/Background/Margin]\nLeft=25\nRight=25\nTop=25\nBottom=25"));
        // 新几何：radius 12 + border 1 + shadow pad（blur 8，向下偏移 4）→ margin 25 → 画布 2*25+16 = 66。
        const QImage panel(lightDir + QStringLiteral("/panel.png"));
        T9_CHECK_EQ(ctx, panel.width(), 66);
        T9_CHECK_EQ(ctx, panel.height(), 66);

        const SkinThemeDataResult td = f.store.themeData(lightId);
        T9_CHECK(ctx, td.ok);
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].radius, 12);
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].shadowBlur, 8);
        T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#112233ff"));
        T9_CHECK(ctx, td.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
        T9_CHECK(ctx, !td.externalChanged);

        // 重置：恢复基线（预设原始内容）。
        const SkinOperationResult rs = f.store.resetTheme(lightId);
        T9_CHECK(ctx, rs.ok);
        T9_CHECK_EQ(ctx, rs.themeId, lightId);
        T9_CHECK_EQ(ctx, rs.reload.status, SkinReloadStatus::Reloaded);
        T9_CHECK_EQ(ctx, readFile(lightDir + QStringLiteral("/theme.conf")), presetConf);
        T9_CHECK_EQ(ctx, readFile(lightDir + QStringLiteral("/panel.png")), presetPanel);
        const SkinDraftResult after = f.store.loadDraft(lightId);
        T9_CHECK(ctx, after.ok);
        T9_CHECK(ctx, !after.externalChanged);
        T9_CHECK_EQ(ctx, after.draft.recipes.roles[ri(SkinImageRole::Panel)].radius, 8);
        T9_CHECK_EQ(ctx, after.draft.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#1b1f27ff"));
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=xiaobai-t9-qinglang-light\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
    }

    // --- 8 组三态：自定义 PNG、原生、生成 ---
    const QByteArray customCheck = pngBytes(16, 16, QColor(10, 20, 30, 255));
    const QString customCheckName =
        QStringLiteral("custom-check-%1.png").arg(sha256Hex(customCheck).left(12));
    {
        SkinDraftResult ld = f.store.loadDraft(lightId);
        T9_CHECK(ctx, ld.ok);
        SkinDraft d = ld.draft;
        d.modes[ri(SkinImageRole::CheckBox)] = SkinImageMode::Custom;
        d.customImages[ri(SkinImageRole::CheckBox)].data = customCheck;
        d.customImages[ri(SkinImageRole::CheckBox)].fileName = QStringLiteral("my-check.png");
        d.modes[ri(SkinImageRole::SubMenu)] = SkinImageMode::Native;
        d.theme.setValue(QStringLiteral("Menu/SubMenu/Color"), QStringLiteral("#112233"));
        d.modes[ri(SkinImageRole::PrevPage)] = SkinImageMode::Native;
        d.modes[ri(SkinImageRole::MenuBackground)] = SkinImageMode::Native;
        d.theme.setValue(QStringLiteral("Menu/Background/Color"), QStringLiteral("#224466"));
        d.theme.setValue(QStringLiteral("Menu/Background/BorderColor"), QStringLiteral("#000000"));
        d.theme.setValue(QStringLiteral("Menu/Background/BorderWidth"), QStringLiteral("0"));
        T9_CHECK(ctx, SkinStore::validateDraft(d));
        const SkinOperationResult sv = f.store.saveTheme(lightId, d, false);
        T9_CHECK(ctx, sv.ok);
        T9_CHECK_EQ(ctx, sv.reload.status, SkinReloadStatus::Reloaded); // 激活主题被修改
        T9_CHECK_EQ(ctx, readFile(lightDir + QStringLiteral("/theme.conf")).contains("Image=arrow.png"), false);
        const QByteArray conf = readFile(lightDir + QStringLiteral("/theme.conf"));
        T9_CHECK_CONTAINS(ctx, conf, "Image=" + customCheckName.toUtf8());
        T9_CHECK_CONTAINS(ctx, conf, "[Menu/SubMenu]");
        T9_CHECK_CONTAINS(ctx, conf, "Color=#112233ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "[Menu/Background]");
        T9_CHECK_CONTAINS(ctx, conf, "Color=#224466ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderColor=#000000ff\n");
        T9_CHECK_CONTAINS(ctx, conf, "BorderWidth=0\n");
        T9_CHECK_CONTAINS(ctx, conf, "[InputPanel/PrevPage]");
        const QStringList files = fileNames(lightDir);
        T9_CHECK(ctx, files.contains(customCheckName));
        T9_CHECK(ctx, !files.contains(QStringLiteral("check.png")));
        T9_CHECK(ctx, !files.contains(QStringLiteral("arrow.png")));
        T9_CHECK(ctx, !files.contains(QStringLiteral("menu-bg.png")));
        T9_CHECK(ctx, !files.contains(QStringLiteral("prev.png")));
        T9_CHECK_EQ(ctx, readFile(lightDir + QLatin1Char('/') + customCheckName), customCheck);

        const SkinThemeDataResult td = f.store.themeData(lightId);
        T9_CHECK(ctx, td.ok);
        T9_CHECK(ctx, td.modes[ri(SkinImageRole::CheckBox)] == SkinImageMode::Custom);
        T9_CHECK(ctx, td.modes[ri(SkinImageRole::SubMenu)] == SkinImageMode::Native);
        T9_CHECK(ctx, td.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
        T9_CHECK(ctx, td.pngFiles.contains(customCheckName));
        T9_CHECK(ctx, !td.pngFiles.contains(QStringLiteral("check.png")));
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::SubMenu)].fill, QStringLiteral("#112233ff"));
        T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#f7f9fcf2")); // 已重置回基线配方
        T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Menu/CheckBox/Image")), customCheckName);
        // 沿用现有自定义图片：草稿不重新选图也能保存（重置后回到基线）。
        const SkinOperationResult again = f.store.saveTheme(lightId, d, false);
        T9_CHECK(ctx, again.ok);
        T9_CHECK(ctx, fileNames(lightDir).contains(customCheckName));
        const SkinOperationResult rs = f.store.resetTheme(lightId);
        T9_CHECK(ctx, rs.ok);
        const QStringList resetFiles = fileNames(lightDir);
        T9_CHECK(ctx, resetFiles.contains(QStringLiteral("check.png")));
        T9_CHECK(ctx, !resetFiles.contains(customCheckName));
        T9_CHECK(ctx, resetFiles.contains(QStringLiteral("arrow.png")));
        T9_CHECK(ctx, resetFiles.contains(QStringLiteral("menu-bg.png")));
        T9_CHECK(ctx, resetFiles.contains(QStringLiteral("prev.png")));
        T9_CHECK_EQ(ctx, readFile(lightDir + QStringLiteral("/theme.conf")), presetConf);
    }

    // --- 删除被引用主题：同事务改绑 ---
    {
        // 先应用高对比配对，再复制浅色并固定绑定，删除副本 → 改绑同族浅色预设。
        const SkinOperationResult ap = f.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, ap.ok);
        const SkinOperationResult cp =
            f.store.copyTheme(QStringLiteral("xiaobai-t9-contrast-light"), QStringLiteral("C2"), true);
        T9_CHECK(ctx, cp.ok);
        const QString copyId = cp.themeId;
        T9_CHECK_EQ(ctx, copyId, QStringLiteral("xiaobai-t9-contrast-light-copy"));
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), ("Theme=" + copyId + "\n").toUtf8());
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
        {
            const SkinOperationResult del = f.store.deleteTheme(copyId);
            T9_CHECK(ctx, del.ok);
            T9_CHECK_EQ(ctx, del.themeId, copyId);
            T9_CHECK_EQ(ctx, del.transactionId.startsWith(QStringLiteral("tx-")), true);
            T9_CHECK_EQ(ctx, del.reload.status, SkinReloadStatus::Reloaded);
            T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=xiaobai-t9-contrast-light\n");
            T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "DarkTheme=xiaobai-t9-contrast-dark\n");
            T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
            T9_CHECK(ctx, !QFileInfo(f.themes() + QLatin1Char('/') + copyId).exists());
            T9_CHECK(ctx, !findEntry(f.store.library(), copyId));
        }

        // 删除激活的深色主题：DarkTheme 改绑 default-dark（同族被删），Theme 不变。
        const SkinOperationResult delDark = f.store.deleteTheme(QStringLiteral("xiaobai-t9-contrast-dark"));
        T9_CHECK(ctx, delDark.ok);
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=xiaobai-t9-contrast-light\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "DarkTheme=default-dark\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
        T9_CHECK(ctx, delDark.reload.verified());
        {
            const SkinLibrary lib = f.store.library();
            const SkinThemeEntry *e = findEntry(lib, QStringLiteral("xiaobai-t9-contrast-dark"));
            T9_CHECK(ctx, e == nullptr);
            T9_CHECK_EQ(ctx, lib.activeDarkTheme, QStringLiteral("default-dark"));
            T9_CHECK_EQ(ctx, lib.activeTheme, QStringLiteral("xiaobai-t9-contrast-light"));
            T9_CHECK(ctx, !lib.hasExternalChanges);
        }

        // 删除激活的浅色主题：同族浅色被删 → Theme 改绑 default。
        const SkinOperationResult delLight = f.store.deleteTheme(QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK(ctx, delLight.ok);
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=default\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "DarkTheme=default-dark\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
        T9_CHECK(ctx, !findEntry(f.store.library(), QStringLiteral("xiaobai-t9-contrast-light")));

        // 非激活受管主题删除：不写 classicui、不重载。
        const SkinOperationResult c2 = f.store.copyTheme(QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, c2.ok);
        const QString nonActive = c2.themeId;
        T9_CHECK_EQ(ctx, nonActive, QStringLiteral("xiaobai-t9-qinglang-dark-copy"));
        const QByteArray before = readFile(f.conf());
        const int calls = f.reloadCalls;
        const SkinOperationResult delNA = f.store.deleteTheme(nonActive);
        T9_CHECK(ctx, delNA.ok);
        T9_CHECK_EQ(ctx, readFile(f.conf()), before);
        T9_CHECK_EQ(ctx, f.reloadCalls, calls);
        T9_CHECK_EQ(ctx, delNA.reload.status, SkinReloadStatus::NotAttempted);
        T9_CHECK_EQ(ctx, fileNames(f.themes()).contains(nonActive), false);

        // 删除不存在的主题 / 外部主题。
        const SkinOperationResult missing = f.store.deleteTheme(QStringLiteral("no-such-theme"));
        T9_CHECK(ctx, !missing.ok);
        T9_CHECK_CONTAINS(ctx, missing.error, QStringLiteral("主题不存在"));
        const SkinOperationResult ext = f.store.deleteTheme(lightId);
        T9_CHECK(ctx, ext.ok); // 仍是受管主题（来源预设），可以删除
        T9_CHECK(ctx, !findEntry(f.store.library(), lightId));

        // 预设可再次物化（ID 再次可用）。
        const SkinOperationResult reapplied = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, reapplied.ok);
        T9_CHECK_EQ(ctx, reapplied.themeId, lightId);
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()),
                          QByteArray("Theme=xiaobai-t9-qinglang-light\n"
                                     "DarkTheme=xiaobai-t9-qinglang-dark\n"
                                     "UseDarkTheme=True\n"));
    }

}

// ===========================================================================
// 5. 导入导出往返
// ===========================================================================

void testImportExportRoundTrip(Context &ctx)
{
    Fixture f(QStringLiteral("import-export"));
    QDir().mkpath(QFileInfo(f.conf()).absolutePath());
    T9_CHECK(ctx, writeFile(f.conf(), "Font=\"X 10\"\n"));
    const SkinOperationResult applied = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
    T9_CHECK(ctx, applied.ok);
    const QString lightId = QStringLiteral("xiaobai-t9-qinglang-light");
    const QString lightDir = f.themes() + QLatin1Char('/') + lightId;
    const QString exportRoot = f.ensureDir(QStringLiteral("export"));
    const QByteArray originalThemeConf = readFile(lightDir + QStringLiteral("/theme.conf"));

    SkinOperationResult ex;
    {
        ex = f.store.exportTheme(lightId, exportRoot);
        T9_CHECK(ctx, ex.ok);
        T9_CHECK_EQ(ctx, ex.themeId, lightId);
        T9_CHECK_EQ(ctx, ex.packagePath, exportRoot + QStringLiteral("/xiaobai-t9-qinglang-light.t9skin"));
        T9_CHECK_EQ(ctx, ex.changedPaths, QStringList({ex.packagePath}));
        const QString pkg = ex.packagePath;
        T9_CHECK(ctx, QFileInfo(pkg).isDir());
        T9_CHECK_EQ(ctx, fileNames(pkg).size(), 10); // skin.json + theme.conf + 8 PNG
        T9_CHECK(ctx, fileNames(pkg).contains(QStringLiteral("skin.json")));
        T9_CHECK(ctx, fileNames(pkg).contains(QStringLiteral("panel.png")));

        const QJsonObject root = readJsonObject(pkg + QStringLiteral("/skin.json"));
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("format")).toString(), QStringLiteral("xiaobai-t9-skin"));
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("version")).toInt(), 1);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("schemaVersion")).toInt(), 1);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("sourceThemeId")).toString(), lightId);
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("name")).toObject().value(QStringLiteral("default")).toString(),
                    QStringLiteral("Qinglang Light"));
        T9_CHECK_EQ(ctx, root.value(QStringLiteral("name")).toObject().value(QStringLiteral("zh_CN")).toString(),
                    q("清朗·浅色"));
        T9_CHECK(ctx, !root.value(QStringLiteral("createdAt")).toString().isEmpty());
        const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
        T9_CHECK_EQ(ctx, assets.size(), 9);
        if (!assets.isEmpty()) {
            T9_CHECK_EQ(ctx, assets.at(0).toObject().value(QStringLiteral("file")).toString(),
                        QStringLiteral("theme.conf"));
        }
        for (const QJsonValue &v : assets) {
            const QJsonObject a = v.toObject();
            const QString file = a.value(QStringLiteral("file")).toString();
            const QByteArray bytes = readFile(pkg + QLatin1Char('/') + file);
            T9_CHECK(ctx, !bytes.isEmpty());
            T9_CHECK_EQ(ctx, a.value(QStringLiteral("sha256")).toString(), sha256Hex(bytes));
            T9_CHECK_EQ(ctx, a.value(QStringLiteral("size")).toInt(), bytes.size());
        }
        const QJsonObject gen = root.value(QStringLiteral("generator")).toObject();
        T9_CHECK_EQ(ctx, gen.value(QStringLiteral("version")).toInt(), 1);
        const QJsonObject roles = gen.value(QStringLiteral("roles")).toObject();
        T9_CHECK_EQ(ctx, roles.size(), 8);
        T9_CHECK_EQ(ctx, roles.value(QStringLiteral("panel")).toObject().value(QStringLiteral("mode")).toString(),
                    QStringLiteral("generated"));
        T9_CHECK(ctx, roles.value(QStringLiteral("panel")).toObject().value(QStringLiteral("shadow")).toBool());
        T9_CHECK_EQ(ctx, roles.value(QStringLiteral("panel")).toObject().value(QStringLiteral("radius")).toInt(), 8);
        T9_CHECK_EQ(ctx, roles.value(QStringLiteral("panel")).toObject().value(QStringLiteral("borderWidth")).toInt(), 1);
        T9_CHECK_EQ(ctx, roles.value(QStringLiteral("check")).toObject().value(QStringLiteral("mode")).toString(),
                    QStringLiteral("generated"));
        T9_CHECK_EQ(ctx, readFile(pkg + QStringLiteral("/theme.conf")), originalThemeConf);

        // 重复导出同一包：拒绝。
        const SkinOperationResult ex2 = f.store.exportTheme(lightId, exportRoot);
        T9_CHECK(ctx, !ex2.ok);
        T9_CHECK_CONTAINS(ctx, ex2.error, QStringLiteral("导出包目录已存在"));
    }

    // --- 导出目标限制 ---
    {
        const SkinOperationResult rel = f.store.exportTheme(lightId, QStringLiteral("relative/dest"));
        T9_CHECK(ctx, !rel.ok);
        T9_CHECK_CONTAINS(ctx, rel.error, QStringLiteral("绝对路径"));
        const SkinOperationResult missingDir = f.store.exportTheme(lightId, f.root + QStringLiteral("/no-such-dir"));
        T9_CHECK(ctx, !missingDir.ok);
        T9_CHECK_CONTAINS(ctx, missingDir.error, QStringLiteral("必须已存在"));
        const QString themesTarget = f.ensureDir(QStringLiteral("xdg-data/fcitx5/themes"));
        const SkinOperationResult inThemes = f.store.exportTheme(lightId, themesTarget);
        T9_CHECK(ctx, !inThemes.ok);
        T9_CHECK_CONTAINS(ctx, inThemes.error, QStringLiteral("不能位于 fcitx 配置目录或主题目录内"));
        const QString configTarget = f.ensureDir(QStringLiteral("xdg-config/fcitx5"));
        const SkinOperationResult inConfig = f.store.exportTheme(lightId, configTarget);
        T9_CHECK(ctx, !inConfig.ok);
        T9_CHECK_CONTAINS(ctx, inConfig.error, QStringLiteral("不能位于 fcitx 配置目录或主题目录内"));
        const QString confTarget = f.ensureDir(QStringLiteral("xdg-config/fcitx5/conf"));
        const SkinOperationResult inConf = f.store.exportTheme(lightId, confTarget);
        T9_CHECK(ctx, !inConf.ok);
        T9_CHECK_CONTAINS(ctx, inConf.error, QStringLiteral("不能位于 fcitx 配置目录或主题目录内"));
        T9_CHECK_EQ(ctx, fileNames(themesTarget).size(), 0);
        const SkinOperationResult noTheme = f.store.exportTheme(QStringLiteral("nope"), exportRoot);
        T9_CHECK(ctx, !noTheme.ok);
        T9_CHECK_CONTAINS(ctx, noTheme.error, QStringLiteral("主题不存在"));
    }

    // --- 导入往返：生成新 ID，不覆盖已有主题/预设 ---
    {
        const QString pkg = f.store.exportTheme(lightId, f.ensureDir(QStringLiteral("export-import"))).packagePath;
        SkinOperationResult im = f.store.importTheme(pkg);
        T9_CHECK(ctx, im.ok);
        T9_CHECK(ctx, !im.importedDirectly);
        T9_CHECK_EQ(ctx, im.themeId, QStringLiteral("xiaobai-t9-qinglang-light-2"));
        T9_CHECK_EQ(ctx, im.themeIds, QStringList({im.themeId}));
        T9_CHECK_CONTAINS(ctx, im.warnings.join(QLatin1Char('\n')), QStringLiteral("不可用，已使用"));
        const QString newDir = f.themes() + QLatin1Char('/') + im.themeId;
        T9_CHECK_EQ(ctx, fileNames(newDir), fileNames(lightDir));
        for (const QString &fn : fileNames(newDir)) {
            T9_CHECK_EQ(ctx, readFile(newDir + QLatin1Char('/') + fn), readFile(lightDir + QLatin1Char('/') + fn));
        }
        T9_CHECK_EQ(ctx, readFile(f.conf()),
                    QByteArray("Font=\"X 10\"\nTheme=xiaobai-t9-qinglang-light\n"
                               "DarkTheme=xiaobai-t9-qinglang-dark\nUseDarkTheme=True\n"));
        const SkinDraftResult ld = f.store.loadDraft(im.themeId);
        T9_CHECK(ctx, ld.ok);
        T9_CHECK(ctx, ld.draft.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
        T9_CHECK_EQ(ctx, ld.draft.recipes.roles[ri(SkinImageRole::Panel)].radius, 8);
        T9_CHECK_EQ(ctx, ld.draft.recipes.roles[ri(SkinImageRole::Panel)].shadowBlur, 4);
        T9_CHECK_EQ(ctx, ld.draft.recipes.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#f7f9fcf2"));
        T9_CHECK_EQ(ctx, ld.draft.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#1b1f27ff"));
        const SkinLibrary importedLib = f.store.library();
        const SkinThemeEntry *e = findEntry(importedLib, im.themeId);
        T9_CHECK(ctx, e != nullptr);
        if (e) {
            T9_CHECK(ctx, e->managed);
            T9_CHECK(ctx, !e->active);
            T9_CHECK_EQ(ctx, e->origin, QStringLiteral("imported"));
            T9_CHECK_EQ(ctx, e->name, QStringLiteral("Qinglang Light"));
            T9_CHECK_EQ(ctx, e->family, QStringLiteral("qinglang"));
        }

        // 再次导入：继续分配新 ID，显示名覆盖 Name/Name[zh_CN]。
        const SkinOperationResult im2 = f.store.importTheme(pkg, q("自定义浅色"), true);
        T9_CHECK(ctx, im2.ok);
        T9_CHECK_EQ(ctx, im2.themeId, QStringLiteral("xiaobai-t9-qinglang-light-3"));
        T9_CHECK_EQ(ctx, im2.reload.status, SkinReloadStatus::Reloaded);
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=xiaobai-t9-qinglang-light-3\n");
        T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "UseDarkTheme=False\n");
        const SkinThemeDataResult td = f.store.themeData(im2.themeId);
        T9_CHECK(ctx, td.ok);
        T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Metadata/Name")), q("自定义浅色"));
        T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("Metadata/Name[zh_CN]")), q("自定义浅色"));
    }

    // --- 旧式无 skin.json 主题目录：净化导入并报告未引用文件/未知键 ---
    {
        Fixture g(QStringLiteral("legacy-import"));
        QDir().mkpath(QFileInfo(g.conf()).absolutePath());
        T9_CHECK(ctx, g.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired).ok);
        const QString src = g.themes() + QStringLiteral("/xiaobai-t9-qinglang-light");
        const QString legacyDir = g.root + QStringLiteral("/legacy-skin");
        T9_CHECK(ctx, copyFilesFlat(src, legacyDir));
        T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/unused.txt"), "junk"));
        QByteArray conf = readFile(legacyDir + QStringLiteral("/theme.conf"));
        conf.append("SomeUnknownKey=1\n");
        T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/theme.conf"), conf));
        // 先在主题目录内部腾出名字：legacy-skin 不在 themes/ 中，应直接使用该 ID。
        const SkinOperationResult im = g.store.importTheme(legacyDir);
        T9_CHECK(ctx, im.ok);
        T9_CHECK(ctx, im.importedDirectly);
        T9_CHECK_EQ(ctx, im.themeId, QStringLiteral("legacy-skin"));
        const QString text = im.warnings.join(QLatin1Char('\n'));
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("未引用的文件已忽略"));
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("unused.txt"));
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("已忽略未知键"));
        T9_CHECK_CONTAINS(ctx, text, QStringLiteral("SomeUnknownKey"));
        const QString dst = g.themes() + QStringLiteral("/legacy-skin");
        T9_CHECK(ctx, !fileNames(dst).contains(QStringLiteral("unused.txt")));
        T9_CHECK_EQ(ctx, fileNames(dst).size(), 9);
        T9_CHECK_NOT_CONTAINS(ctx, readFile(dst + QStringLiteral("/theme.conf")), "SomeUnknownKey");
        const SkinDraftResult ld = g.store.loadDraft(QStringLiteral("legacy-skin"));
        T9_CHECK(ctx, ld.ok);
        T9_CHECK_EQ(ctx, ld.draft.recipes.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#f7f9fcf2"));
        T9_CHECK(ctx, ld.draft.modes[ri(SkinImageRole::CheckBox)] == SkinImageMode::Custom); // 无 generator → 推断为自定义
    }

    // --- 预设（未物化）可直接导出：只包含 theme.conf（原生）或内存生成的 PNG ---
    {
        Fixture h(QStringLiteral("preset-export"));
        const QString nativeDest = h.ensureDir(QStringLiteral("dest-native"));
        const SkinOperationResult exN =
            h.store.exportTheme(QStringLiteral("xiaobai-t9-contrast-light"), nativeDest);
        T9_CHECK(ctx, exN.ok);
        T9_CHECK_EQ(ctx, fileNames(exN.packagePath),
                    QStringList({QStringLiteral("skin.json"), QStringLiteral("theme.conf")}));
        const QJsonObject rn = readJsonObject(exN.packagePath + QStringLiteral("/skin.json"));
        T9_CHECK_EQ(ctx, rn.value(QStringLiteral("generator")).toObject().value(QStringLiteral("roles")).toObject()
                             .value(QStringLiteral("panel")).toObject().value(QStringLiteral("mode")).toString(),
                    QStringLiteral("native"));
        {
            const SkinOperationResult im = h.store.importTheme(exN.packagePath);
            T9_CHECK(ctx, im.ok);
            T9_CHECK_EQ(ctx, im.themeId, QStringLiteral("xiaobai-t9-contrast-light-2"));
            const SkinThemeDataResult td = h.store.themeData(im.themeId);
            T9_CHECK(ctx, td.ok);
            T9_CHECK(ctx, td.pngFiles.isEmpty());
            T9_CHECK(ctx, td.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Native);
            T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].borderWidth, 1);
            T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#ffffffff"));
            T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("InputPanel/Background/Image")), QString());
        }
        const QString genDest = h.ensureDir(QStringLiteral("dest-gen"));
        const SkinOperationResult exG = h.store.exportTheme(QStringLiteral("xiaobai-t9-qinglang-dark"), genDest);
        T9_CHECK(ctx, exG.ok);
        T9_CHECK_EQ(ctx, fileNames(exG.packagePath).size(), 10);
        {
            const SkinOperationResult im = h.store.importTheme(exG.packagePath);
            T9_CHECK(ctx, im.ok);
            T9_CHECK_EQ(ctx, im.themeId, QStringLiteral("xiaobai-t9-qinglang-dark-2"));
            const SkinThemeDataResult td = h.store.themeData(im.themeId);
            T9_CHECK(ctx, td.ok);
            T9_CHECK_EQ(ctx, td.pngFiles.size(), 8);
            T9_CHECK(ctx, td.modes[ri(SkinImageRole::Panel)] == SkinImageMode::Generated);
            T9_CHECK_EQ(ctx, td.recipes.roles[ri(SkinImageRole::Panel)].fill, QStringLiteral("#1d232bf2"));
            T9_CHECK_EQ(ctx, td.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#eef2f8ff"));
        }
    }
}

// ===========================================================================
// 6. 恶意/损坏包拒绝
// ===========================================================================

void testImportRejectsMalicious(Context &ctx)
{
    Fixture f(QStringLiteral("import-reject"));
    QDir().mkpath(QFileInfo(f.conf()).absolutePath());
    T9_CHECK(ctx, f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired).ok);
    const QString lightId = QStringLiteral("xiaobai-t9-qinglang-light");
    const QString exportRoot = f.ensureDir(QStringLiteral("export"));
    const SkinOperationResult ex = f.store.exportTheme(lightId, exportRoot);
    T9_CHECK(ctx, ex.ok);
    const QString goodPkg = ex.packagePath;
    const int initialThemes = f.store.library().themes.size();

    auto expectReject = [&ctx, &f, &goodPkg, initialThemes](const QString &name, const QString &expectSubstring,
                                             const std::function<void(const QString &pkg, QJsonObject *manifest)> &tamper) {
        QJsonObject manifest;
        const QString pkg = copyPackage(f, goodPkg, name, &manifest);
        const QJsonObject diskBefore = readJsonObject(pkg + QStringLiteral("/skin.json"));
        tamper(pkg, &manifest);
        // 仅修改清单对象的用例：把清单写回磁盘（直接重写 skin.json 的用例保持其改动）。
        if (readJsonObject(pkg + QStringLiteral("/skin.json")) == diskBefore && manifest != diskBefore) {
            writeJsonObject(pkg + QStringLiteral("/skin.json"), manifest);
        }
        const SkinOperationResult im = f.store.importTheme(pkg);
        T9_CHECK(ctx, !im.ok);
        T9_CHECK_CONTAINS(ctx, im.error, expectSubstring);
        T9_CHECK_EQ(ctx, f.store.library().themes.size(), initialThemes);
        T9_CHECK_EQ(ctx, fileNames(f.themes()).size(), 0);
        return im;
    };

    // 非法 JSON / 字段。
    expectReject(QStringLiteral("bad-json"), QStringLiteral("不是有效 JSON"),
                 [](const QString &pkg, QJsonObject *) { writeFile(pkg + QStringLiteral("/skin.json"), "{not json"); });
    expectReject(QStringLiteral("bad-format"), QStringLiteral("format 必须为 xiaobai-t9-skin"),
                 [](const QString &, QJsonObject *m) { m->insert(QStringLiteral("format"), QStringLiteral("other")); });
    expectReject(QStringLiteral("bad-version"), QStringLiteral("仅支持 skin.json version 1"),
                 [](const QString &, QJsonObject *m) { m->insert(QStringLiteral("version"), 2); });
    expectReject(QStringLiteral("bad-schema"), QStringLiteral("schemaVersion"),
                 [](const QString &, QJsonObject *m) { m->insert(QStringLiteral("schemaVersion"), 2); });
    expectReject(QStringLiteral("no-assets"), QStringLiteral("缺少 assets 清单"),
                 [](const QString &, QJsonObject *m) { m->remove(QStringLiteral("assets")); });

    // 内容与清单不一致：改 PNG 内容（同长度不同字节的哈希不匹配）。
    expectReject(QStringLiteral("hash-mismatch"), QStringLiteral("与清单不一致"),
                 [](const QString &pkg, QJsonObject *) {
                     QByteArray bytes = readFile(pkg + QStringLiteral("/panel.png"));
                     bytes[bytes.size() - 1] = char(bytes[bytes.size() - 1] ^ 0x01);
                     writeFile(pkg + QStringLiteral("/panel.png"), bytes);
                 });
    // 文件大小与清单不一致。
    expectReject(QStringLiteral("size-mismatch"), QStringLiteral("与清单不一致"),
                 [](const QString &pkg, QJsonObject *m) {
                     writeFile(pkg + QStringLiteral("/panel.png"),
                               pngBytes(46, 46, QColor(9, 9, 9, 255)));
                     Q_UNUSED(m);
                 });
    // 清单里列了不存在文件 / 缺少被引用文件。
    expectReject(QStringLiteral("missing-file"), QStringLiteral("清单列出的文件不存在"),
                 [](const QString &pkg, QJsonObject *) { QFile::remove(pkg + QStringLiteral("/panel.png")); });
    // 清单列了额外但不存在的文件（引用缺失）。
    expectReject(QStringLiteral("missing-ref"), QStringLiteral("包内不存在的图片"),
                 [](const QString &pkg, QJsonObject *m) {
                     QFile::remove(pkg + QStringLiteral("/prev.png"));
                     QJsonArray assets = m->value(QStringLiteral("assets")).toArray();
                     for (int i = 0; i < assets.size(); ++i) {
                         QJsonObject a = assets.at(i).toObject();
                         if (a.value(QStringLiteral("file")).toString() == QStringLiteral("prev.png")) {
                             assets.removeAt(i);
                             break;
                         }
                     }
                     m->insert(QStringLiteral("assets"), assets);
                 });
    // 包内多出未登记文件。
    expectReject(QStringLiteral("extra-file"), QStringLiteral("未列入清单的文件"),
                 [](const QString &pkg, QJsonObject *) {
                     writeFile(pkg + QStringLiteral("/extra.txt"), "x");
                 });
    // 路径穿越 / 绝对路径 / 非法文件名。
    expectReject(QStringLiteral("traversal"), QStringLiteral("非法文件名"),
                 [](const QString &pkg, QJsonObject *m) {
                     QJsonObject a;
                     a.insert(QStringLiteral("file"), QStringLiteral("../evil.png"));
                     a.insert(QStringLiteral("sha256"), sha256Hex(QByteArray("x")));
                     a.insert(QStringLiteral("size"), 1);
                     QJsonArray assets = m->value(QStringLiteral("assets")).toArray();
                     assets.append(a);
                     m->insert(QStringLiteral("assets"), assets);
                     Q_UNUSED(pkg);
                 });
    expectReject(QStringLiteral("absolute"), QStringLiteral("非法文件名"),
                 [](const QString &, QJsonObject *m) {
                     QJsonObject a;
                     a.insert(QStringLiteral("file"), QStringLiteral("/etc/passwd"));
                     a.insert(QStringLiteral("sha256"), sha256Hex(QByteArray("x")));
                     a.insert(QStringLiteral("size"), 1);
                     QJsonArray assets = m->value(QStringLiteral("assets")).toArray();
                     assets.append(a);
                     m->insert(QStringLiteral("assets"), assets);
                 });
    // 清单包含 theme.conf 之外的子目录名。
    expectReject(QStringLiteral("nested-name"), QStringLiteral("非法文件名"),
                 [](const QString &, QJsonObject *m) {
                     QJsonObject a;
                     a.insert(QStringLiteral("file"), QStringLiteral("sub/evil.png"));
                     a.insert(QStringLiteral("sha256"), sha256Hex(QByteArray("x")));
                     a.insert(QStringLiteral("size"), 1);
                     QJsonArray assets = m->value(QStringLiteral("assets")).toArray();
                     assets.append(a);
                     m->insert(QStringLiteral("assets"), assets);
                 });
    // 符号链接替换 PNG。
    expectReject(QStringLiteral("symlink-asset"), QStringLiteral("符号链接"),
                 [](const QString &pkg, QJsonObject *) {
                     const QString target = pkg + QStringLiteral("/panel-real.png");
                     QFile::rename(pkg + QStringLiteral("/panel.png"), target);
                     QDir().mkpath(pkg + QStringLiteral("/../"));
                     QFile::link(target, pkg + QStringLiteral("/panel.png"));
                 });
    // 不是 PNG 的图片数据（同哈希更新清单，让后续 PNG 校验拦截）。
    expectReject(QStringLiteral("not-png"), QStringLiteral("校验失败"),
                 [](const QString &pkg, QJsonObject *m) {
                     const QByteArray bogus = "this is not a png file at all";
                     writeFile(pkg + QStringLiteral("/check.png"), bogus);
                     setPackageAsset(m, QStringLiteral("check.png"), bogus);
                 });
    // PNG 超过 2 MiB（同哈希更新清单）。
    expectReject(QStringLiteral("oversize-png"), QStringLiteral("2 MiB 上限"),
                 [](const QString &pkg, QJsonObject *m) {
                     const QByteArray huge(2 * 1024 * 1024 + 1, '\0');
                     writeFile(pkg + QStringLiteral("/check.png"), huge);
                     setPackageAsset(m, QStringLiteral("check.png"), huge);
                 });
    // PNG 尺寸超限（伪造 IHDR 宽高）。
    expectReject(QStringLiteral("huge-dimension"), QStringLiteral("4096"),
                 [](const QString &pkg, QJsonObject *m) {
                     const QByteArray bad = pngWithDeclaredSize(5000, 16);
                     writeFile(pkg + QStringLiteral("/check.png"), bad);
                     setPackageAsset(m, QStringLiteral("check.png"), bad);
                 });
    // 主题引用包内不存在的图片（theme.conf 指向未提供文件）。
    expectReject(QStringLiteral("dangling-ref"), QStringLiteral("包内不存在的图片"),
                 [](const QString &pkg, QJsonObject *m) {
                     QByteArray conf = readFile(pkg + QStringLiteral("/theme.conf"));
                     conf.replace("Image=prev.png", "Image=missing.png");
                     writeFile(pkg + QStringLiteral("/theme.conf"), conf);
                     setPackageAsset(m, QStringLiteral("theme.conf"), conf);
                 });
    // 损坏的 theme.conf。
    expectReject(QStringLiteral("bad-theme-conf"), QStringLiteral("theme.conf 解析失败"),
                 [](const QString &pkg, QJsonObject *m) {
                     const QByteArray bad = "NotAKey\n";
                     writeFile(pkg + QStringLiteral("/theme.conf"), bad);
                     setPackageAsset(m, QStringLiteral("theme.conf"), bad);
                 });
    // generator 声明为原生但 theme.conf 仍有 Image。
    expectReject(QStringLiteral("mode-mismatch"), QStringLiteral("标为原生模式"),
                 [](const QString &, QJsonObject *m) {
                     QJsonObject gen = m->value(QStringLiteral("generator")).toObject();
                     QJsonObject roles = gen.value(QStringLiteral("roles")).toObject();
                     QJsonObject p = roles.value(QStringLiteral("panel")).toObject();
                     p.insert(QStringLiteral("mode"), QStringLiteral("native"));
                     roles.insert(QStringLiteral("panel"), p);
                     gen.insert(QStringLiteral("roles"), roles);
                     m->insert(QStringLiteral("generator"), gen);
                 });
    // 源目录里的符号链接 / 子目录 / 非目录。
    {
        const QString dirWithLink = f.ensureDir(QStringLiteral("attack/dir-link"));
        T9_CHECK(ctx, copyFilesFlat(goodPkg, dirWithLink));
        T9_CHECK(ctx, QFile::link(goodPkg + QStringLiteral("/panel.png"), dirWithLink + QStringLiteral("/link.png")));
        const SkinOperationResult r = f.store.importTheme(dirWithLink);
        T9_CHECK(ctx, !r.ok);
        T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("符号链接"));

        const QString dirWithSub = f.ensureDir(QStringLiteral("attack/dir-sub"));
        T9_CHECK(ctx, copyFilesFlat(goodPkg, dirWithSub));
        QDir().mkpath(dirWithSub + QStringLiteral("/sub"));
        const SkinOperationResult r2 = f.store.importTheme(dirWithSub);
        T9_CHECK(ctx, !r2.ok);
        T9_CHECK_CONTAINS(ctx, r2.error, QStringLiteral("子目录"));

        const SkinOperationResult r3 = f.store.importTheme(f.root + QStringLiteral("/attack/missing"));
        T9_CHECK(ctx, !r3.ok);
        const SkinOperationResult r4 = f.store.importTheme(QStringLiteral("relative/dir"));
        T9_CHECK(ctx, !r4.ok);
        T9_CHECK_CONTAINS(ctx, r4.error, QStringLiteral("绝对路径"));
        const QString linkDir = f.root + QStringLiteral("/attack/linkdir");
        QFile::link(goodPkg, linkDir);
        const SkinOperationResult r5 = f.store.importTheme(linkDir);
        T9_CHECK(ctx, !r5.ok);
        T9_CHECK_CONTAINS(ctx, r5.error, QStringLiteral("符号链接"));
    }

    // 拒绝后环境和主题库未被破坏，合法包仍可导入。
    {
        const SkinLibrary lib = f.store.library();
        T9_CHECK_EQ(ctx, lib.themes.size(), initialThemes);
        T9_CHECK(ctx, findEntry(lib, lightId) != nullptr);
        T9_CHECK(ctx, !lib.hasExternalChanges);
        QStringList themeDirs = QDir(f.themes()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        themeDirs.removeAll(QStringLiteral(".xiaobai-t9"));
        themeDirs.sort();
        T9_CHECK_EQ(ctx, themeDirs,
                    QStringList({QStringLiteral("xiaobai-t9-qinglang-dark"),
                                 QStringLiteral("xiaobai-t9-qinglang-light")}));
        const SkinOperationResult ok = f.store.importTheme(goodPkg);
        T9_CHECK(ctx, ok.ok);
        T9_CHECK_EQ(ctx, ok.themeId, QStringLiteral("xiaobai-t9-qinglang-light-2"));
    }
}

// ===========================================================================
// 7. 事务回滚
// ===========================================================================

void testRollback(Context &ctx)
{
    {
        Fixture f(QStringLiteral("rollback"));
        QDir().mkpath(QFileInfo(f.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(f.conf(), "# base\nFont=\"X 10\"\n"));
        const SkinOperationResult t1 = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
        T9_CHECK(ctx, t1.ok);
        const QString lightId = QStringLiteral("xiaobai-t9-qinglang-light");
        const QString darkId = QStringLiteral("xiaobai-t9-qinglang-dark");
        const QString lightDir = f.themes() + QLatin1Char('/') + lightId;
        const QString darkDir = f.themes() + QLatin1Char('/') + darkId;
        const QByteArray iniAfterApply = readFile(f.conf());

        // 修改激活主题（新建备份）
        {
            SkinDraftResult ld = f.store.loadDraft(lightId);
            T9_CHECK(ctx, ld.ok);
            ld.draft.recipes.roles[ri(SkinImageRole::Panel)].radius = 10;
            const SkinOperationResult sv = f.store.saveTheme(lightId, ld.draft, false);
            T9_CHECK(ctx, sv.ok);
            T9_CHECK_EQ(ctx, sv.reload.status, SkinReloadStatus::Reloaded);
        }
        const QByteArray iniAfterSave = readFile(f.conf());
        // 复制主题
        const SkinOperationResult cp = f.store.copyTheme(lightId, QStringLiteral("Rollback Copy"));
        T9_CHECK(ctx, cp.ok);
        const QString copyId = cp.themeId;
        // 删除激活的深色主题（改绑 default-dark）
        const SkinOperationResult del = f.store.deleteTheme(darkId);
        T9_CHECK(ctx, del.ok);
        const QByteArray iniAfterDelete = readFile(f.conf());

        QList<SkinTransactionInfo> txs = f.store.transactions();
        T9_CHECK_EQ(ctx, txs.size(), 4);
        if (txs.size() != 4) {
            return;
        }
        const QString txSave = txs.at(2).id;
        const QString txCopy = txs.at(1).id;
        const QString txDelete = txs.at(0).id;
        const QString txApply = txs.at(3).id;
        T9_CHECK_EQ(ctx, txs.at(0).type, QStringLiteral("delete"));
        T9_CHECK_EQ(ctx, txs.at(1).type, QStringLiteral("copy"));
        T9_CHECK_EQ(ctx, txs.at(2).type, QStringLiteral("save"));
        T9_CHECK_EQ(ctx, txs.at(3).type, QStringLiteral("apply-preset"));
        T9_CHECK_EQ(ctx, txs.at(2).themeId, lightId);

        // 回滚 copy：主题目录与登记都被移除。
        {
            const SkinOperationResult r = f.store.rollbackTransaction(txCopy);
            T9_CHECK(ctx, r.ok);
            T9_CHECK_EQ(ctx, r.transactionId, txCopy);
            T9_CHECK_EQ(ctx, r.themeId, copyId);
            T9_CHECK_EQ(ctx, r.themeIds, QStringList({copyId}));
            T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::NotAttempted);
            T9_CHECK(ctx, !QFileInfo(f.themes() + QLatin1Char('/') + copyId).exists());
            const SkinLibrary lib = f.store.library();
            T9_CHECK(ctx, findEntry(lib, copyId) == nullptr);
            T9_CHECK_EQ(ctx, findEntry(lib, lightId) != nullptr, true);
            T9_CHECK_EQ(ctx, readFile(f.conf()), iniAfterDelete);
            T9_CHECK_EQ(ctx, f.store.transactions().at(1).rolledBack, true);
        }
        // 回滚 delete：恢复深色主题目录与 DarkTheme 键，并触发重载。
        {
            const SkinOperationResult r = f.store.rollbackTransaction(txDelete);
            T9_CHECK(ctx, r.ok);
            T9_CHECK_EQ(ctx, r.themeId, darkId);
            T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Reloaded);
            T9_CHECK(ctx, QFileInfo(darkDir + QStringLiteral("/theme.conf")).isFile());
            T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "DarkTheme=xiaobai-t9-qinglang-dark\n");
            T9_CHECK_CONTAINS(ctx, readFile(f.conf()), "Theme=xiaobai-t9-qinglang-light\n");
            T9_CHECK(ctx, findEntry(f.store.library(), darkId) != nullptr);
            T9_CHECK(ctx, findEntry(f.store.library(), darkId)->activeDark);
        }
        // 回滚 save：恢复上一次目录内容（radius 8 / 画布 46）。
        {
            const SkinOperationResult r = f.store.rollbackTransaction(txSave);
            T9_CHECK(ctx, r.ok);
            T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::NotAttempted);
            const QImage panel(lightDir + QStringLiteral("/panel.png"));
            T9_CHECK_EQ(ctx, panel.width(), 46);
            const SkinDraftResult ld = f.store.loadDraft(lightId);
            T9_CHECK(ctx, ld.ok);
            T9_CHECK_EQ(ctx, ld.draft.recipes.roles[ri(SkinImageRole::Panel)].radius, 8);
            T9_CHECK_EQ(ctx, readFile(f.conf()), iniAfterSave);
            // 重复回滚被拒绝。
            const SkinOperationResult again = f.store.rollbackTransaction(txSave);
            T9_CHECK(ctx, !again.ok);
            T9_CHECK_CONTAINS(ctx, again.error, QStringLiteral("事务已回滚"));
            const SkinOperationResult missing = f.store.rollbackTransaction(QStringLiteral("tx-nope"));
            T9_CHECK(ctx, !missing.ok);
            T9_CHECK_CONTAINS(ctx, missing.error, QStringLiteral("事务不存在"));
        }
        // 回滚首事务：移除所有主题与基线，classicui.conf 恢复为仅含原有键（键行删除）。
        {
            const SkinOperationResult r = f.store.rollbackTransaction(txApply);
            T9_CHECK(ctx, r.ok);
            T9_CHECK(ctx, !QFileInfo(lightDir).exists());
            T9_CHECK(ctx, !QFileInfo(darkDir).exists());
            T9_CHECK(ctx, !QFileInfo(f.stateDir() + QStringLiteral("/baselines/xiaobai-t9-qinglang-light")).exists());
            T9_CHECK(ctx, !QFileInfo(f.stateDir() + QStringLiteral("/baselines/xiaobai-t9-qinglang-dark")).exists());
            const QByteArray ini = readFile(f.conf());
            T9_CHECK_EQ(ctx, ini, QByteArray("# base\nFont=\"X 10\"\n"));
            const SkinLibrary lib = f.store.library();
            T9_CHECK_EQ(ctx, lib.themes.size(), 0);
            T9_CHECK_EQ(ctx, lib.activeTheme, QStringLiteral("default"));
            T9_CHECK(ctx, !lib.hasExternalChanges);
            for (const SkinTransactionInfo &tx : f.store.transactions()) {
                T9_CHECK(ctx, tx.rolledBack);
            }
        }
        // 没有可回滚事务。
        {
            const SkinOperationResult r = f.store.rollbackAll();
            T9_CHECK(ctx, r.ok);
            T9_CHECK_CONTAINS(ctx, r.warnings.join(QLatin1Char('\n')), QStringLiteral("没有可回滚的事务"));
        }
    }

    // --- rollbackAll：冲突时整体不动作，force 才回滚 ---
    {
        Fixture g(QStringLiteral("rollback-all"));
        QDir().mkpath(QFileInfo(g.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(g.conf(), "Font=\"X 10\"\n"));
        T9_CHECK(ctx, g.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired).ok);
        const QString lightId = QStringLiteral("xiaobai-t9-qinglang-light");
        const QString darkId = QStringLiteral("xiaobai-t9-qinglang-dark");
        const SkinOperationResult cp = g.store.copyTheme(lightId, QStringLiteral("Extra"), true);
        T9_CHECK(ctx, cp.ok);
        const QString copyId = cp.themeId;
        T9_CHECK_CONTAINS(ctx, readFile(g.conf()), ("Theme=" + copyId + "\n").toUtf8());

        // 外部修改 classicui 的 DarkTheme（最近事务 copy 的 ini 写的是 Theme/UseDarkTheme，不碰 DarkTheme；
        // 但执行顺序为逆序：先 copy(Theme/UseDarkTheme)，再 applyPreset(DarkTheme 等)）。
        {
            QByteArray c = readFile(g.conf());
            c.replace("DarkTheme=xiaobai-t9-qinglang-dark", "DarkTheme=external-theme");
            T9_CHECK(ctx, writeFile(g.conf(), c));
        }
        {
            // 逆序首个事务 copy 的 ini 键（Theme=copy, UseDarkTheme=False）未被外部修改 → 先回滚 copy。
            // 随后 applyPreset 的 DarkTheme 冲突中止；已回滚的部分保留（逐个事务回滚语义）。
            const SkinOperationResult r = g.store.rollbackAll();
            T9_CHECK(ctx, !r.ok);
            T9_CHECK(ctx, r.conflict);
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("无法安全回滚"));
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("DarkTheme"));
            T9_CHECK(ctx, !QFileInfo(g.themes() + QLatin1Char('/') + copyId).exists());
            T9_CHECK(ctx, findEntry(g.store.library(), copyId) == nullptr);
            // 较新的 copy 事务先被回滚：Theme/UseDarkTheme 回到 applyPreset 写入的值，外部修改的 DarkTheme 原样保留。
            T9_CHECK_EQ(ctx, readFile(g.conf()),
                        QByteArray("Font=\"X 10\"\nTheme=xiaobai-t9-qinglang-light\n"
                                   "DarkTheme=external-theme\nUseDarkTheme=True\n"));
            T9_CHECK(ctx, QFileInfo(g.themes() + QLatin1Char('/') + lightId).exists());
            T9_CHECK(ctx, QFileInfo(g.themes() + QLatin1Char('/') + darkId).exists());
            T9_CHECK_EQ(ctx, g.store.transactions().at(0).rolledBack, true);
            T9_CHECK_EQ(ctx, g.store.transactions().at(1).rolledBack, false);
        }
        {
            // force 回滚剩余事务：主题全部移除，classicui 键行删除（原文件仅剩 Font）。
            const SkinOperationResult r = g.store.rollbackAll(true);
            T9_CHECK(ctx, r.ok);
            T9_CHECK(ctx, !QFileInfo(g.themes() + QLatin1Char('/') + lightId).exists());
            T9_CHECK(ctx, !QFileInfo(g.themes() + QLatin1Char('/') + darkId).exists());
            T9_CHECK_EQ(ctx, readFile(g.conf()), QByteArray("Font=\"X 10\"\n"));
            const SkinLibrary lib = g.store.library();
            T9_CHECK_EQ(ctx, lib.themes.size(), 0);
            for (const SkinTransactionInfo &tx : g.store.transactions()) {
                T9_CHECK(ctx, tx.rolledBack);
            }
        }
    }

    // --- 主题目录被外部修改后回滚冲突 ---
    {
        Fixture h(QStringLiteral("rollback-conflict"));
        QDir().mkpath(QFileInfo(h.conf()).absolutePath());
        T9_CHECK(ctx, writeFile(h.conf(), "Theme=default\n"));
        T9_CHECK(ctx, h.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::LightOnly).ok);
        const QString id = QStringLiteral("xiaobai-t9-contrast-light");
        const QString dir = h.themes() + QLatin1Char('/') + id;
        const QByteArray presetConf = readFile(dir + QStringLiteral("/theme.conf"));
        {
            SkinDraftResult ld = h.store.loadDraft(id);
            T9_CHECK(ctx, ld.ok);
            ld.draft.recipes.roles[ri(SkinImageRole::Panel)].radius = 10;
            const SkinOperationResult sv = h.store.saveTheme(id, ld.draft, false);
            T9_CHECK(ctx, sv.ok);
        }
        const QString txSave = h.store.transactions().at(0).id;
        // 外部追加内容：回滚 save（replace）应冲突。
        QByteArray tampered = readFile(dir + QStringLiteral("/theme.conf"));
        tampered.append("# external edit\n");
        T9_CHECK(ctx, writeFile(dir + QStringLiteral("/theme.conf"), tampered));
        const QByteArray iniBefore = readFile(h.conf());
        const int callsBefore = h.reloadCalls;
        const SkinOperationResult r = h.store.rollbackTransaction(txSave);
        T9_CHECK(ctx, !r.ok);
        T9_CHECK(ctx, r.conflict);
        T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("主题目录"));
        T9_CHECK_EQ(ctx, readFile(h.conf()), iniBefore);
        T9_CHECK_EQ(ctx, h.reloadCalls, callsBefore);
        T9_CHECK_EQ(ctx, readFile(dir + QStringLiteral("/theme.conf")), tampered);
        // force 回滚：当前被外部修改的目录移动到 rolledback/ 并移回旧备份。
        const SkinOperationResult rf = h.store.rollbackTransaction(txSave, true);
        T9_CHECK(ctx, rf.ok);
        T9_CHECK(ctx, QFileInfo(dir).exists());
        T9_CHECK_EQ(ctx, readFile(dir + QStringLiteral("/theme.conf")), presetConf);
        const SkinDraftResult back = h.store.loadDraft(id);
        T9_CHECK(ctx, back.ok);
        T9_CHECK_EQ(ctx, back.draft.recipes.roles[ri(SkinImageRole::Panel)].radius, 8);
    }
}

// ===========================================================================
// 8. 图片校验、预览与写入阻断
// ===========================================================================

void testImageValidationPreviewAndBlockers(Context &ctx)
{
    Fixture f(QStringLiteral("images"));
    const QString imgDir = f.ensureDir(QStringLiteral("img"));
    const QByteArray good = pngBytes(8, 8, QColor(50, 60, 70, 255));
    const QString goodPath = imgDir + QStringLiteral("/good.png");
    T9_CHECK(ctx, writeFile(goodPath, good));
    {
        QSize size;
        QString err;
        T9_CHECK(ctx, skinValidatePngBytes(good, &size, &err));
        T9_CHECK_EQ(ctx, size, QSize(8, 8));
        T9_CHECK(ctx, err.isEmpty());
        T9_CHECK(ctx, !skinValidatePngBytes(QByteArray(), nullptr, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("PNG 数据为空"));
        T9_CHECK(ctx, !skinValidatePngBytes(QByteArray("not a png file at all, definitely not a png signature here"), nullptr, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("不是有效的 PNG"));
        T9_CHECK(ctx, !skinValidatePngBytes(QByteArray(2 * 1024 * 1024 + 1, 'x'), nullptr, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("2 MiB"));
        T9_CHECK(ctx, !skinValidatePngBytes(pngWithDeclaredSize(4097, 8), nullptr, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("4096"));
    }
    {
        QString err;
        T9_CHECK(ctx, SkinStore::validatePngFile(goodPath, &err));
        T9_CHECK(ctx, err.isEmpty());
        T9_CHECK(ctx, !SkinStore::validatePngFile(imgDir + QStringLiteral("/missing.png"), &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("不存在"));
        T9_CHECK(ctx, !SkinStore::validatePngFile(imgDir, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("不是常规文件"));
        const QString linkPath = imgDir + QStringLiteral("/link.png");
        T9_CHECK(ctx, QFile::link(goodPath, linkPath));
        T9_CHECK(ctx, !SkinStore::validatePngFile(linkPath, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("符号链接"));
        const QString bigPath = imgDir + QStringLiteral("/big.png");
        T9_CHECK(ctx, writeFile(bigPath, QByteArray(2 * 1024 * 1024 + 1, 'x')));
        T9_CHECK(ctx, !SkinStore::validatePngFile(bigPath, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("2 MiB"));
        const QString badPath = imgDir + QStringLiteral("/bad.png");
        T9_CHECK(ctx, writeFile(badPath, "nope"));
        T9_CHECK(ctx, !SkinStore::validatePngFile(badPath, &err));
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("PNG"));
    }

    // 预览：生成模式内存生成，原生模式返回空图，自定义模式读 data/themeDir。
    {
        T9_CHECK(ctx, f.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::LightOnly).ok);
        SkinDraftResult ld = f.store.loadDraft(QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK(ctx, ld.ok);
        QString err = QStringLiteral("keep");
        const QImage nativeImg = skinPreviewRoleImage(ld.draft, SkinImageRole::Panel, QString(), &err);
        T9_CHECK(ctx, nativeImg.isNull());
        T9_CHECK(ctx, err.isEmpty());

        SkinDraftResult lq = f.store.loadDraft(QStringLiteral("xiaobai-t9-contrast-light"));
        SkinDraft d = lq.draft;
        d.modes[ri(SkinImageRole::Panel)] = SkinImageMode::Generated;
        d.recipes.roles[ri(SkinImageRole::Panel)].radius = 8;
        d.recipes.roles[ri(SkinImageRole::Panel)].borderWidth = 1;
        d.recipes.roles[ri(SkinImageRole::Panel)].fill = QStringLiteral("#f7f9fcf2");
        d.recipes.roles[ri(SkinImageRole::Panel)].border = QStringLiteral("#c9d2dfff");
        d.recipes.roles[ri(SkinImageRole::Panel)].shadow = false;
        const QImage genImg = skinPreviewRoleImage(d, SkinImageRole::Panel);
        T9_CHECK(ctx, !genImg.isNull());
        T9_CHECK_EQ(ctx, genImg.width(), 34); // radius 8 + border 1 + pad 0 → margin 9 → 2*9+16
        T9_CHECK_EQ(ctx, genImg.height(), 34);

        d.modes[ri(SkinImageRole::CheckBox)] = SkinImageMode::Custom;
        d.customImages[ri(SkinImageRole::CheckBox)].data = good;
        const QImage customImg = skinPreviewRoleImage(d, SkinImageRole::CheckBox);
        T9_CHECK(ctx, !customImg.isNull());
        T9_CHECK_EQ(ctx, customImg.width(), 8);
        d.customImages[ri(SkinImageRole::CheckBox)].data.clear();
        err.clear();
        T9_CHECK(ctx, skinPreviewRoleImage(d, SkinImageRole::CheckBox, QString(), &err).isNull());
        T9_CHECK_CONTAINS(ctx, err, QStringLiteral("未提供自定义图片"));

        // 保存时拒绝过大的自定义图片与超限配方。
        SkinDraft bad = d;
        bad.modes[ri(SkinImageRole::CheckBox)] = SkinImageMode::Custom;
        bad.customImages[ri(SkinImageRole::CheckBox)].data = QByteArray(2 * 1024 * 1024 + 1, 'x');
        QString verr;
        T9_CHECK(ctx, !SkinStore::validateDraft(bad, &verr));
        T9_CHECK_CONTAINS(ctx, verr, QStringLiteral("自定义 PNG 非法"));
        SkinDraft badRecipe = d;
        badRecipe.recipes.roles[ri(SkinImageRole::Panel)].radius = 64;
        T9_CHECK(ctx, !SkinStore::validateDraft(badRecipe, &verr));
        T9_CHECK_CONTAINS(ctx, verr, QStringLiteral("配方非法"));
        // 自定义角色缺少图片且没有可沿用文件名。
        SkinDraft noImage = d;
        noImage.modes[ri(SkinImageRole::CheckBox)] = SkinImageMode::Custom;
        noImage.customImages[ri(SkinImageRole::CheckBox)] = SkinCustomImage();
        noImage.theme.setValue(QStringLiteral("Menu/CheckBox/Image"), QString());
        T9_CHECK(ctx, !SkinStore::validateDraft(noImage, &verr));
        T9_CHECK_CONTAINS(ctx, verr, QStringLiteral("尚未选择图片"));
        // validatePngFile 与 sourcePath 路径：自定义 PNG 来自文件。
        SkinDraft dSave = d;
        dSave.customImages[ri(SkinImageRole::CheckBox)].data = good;
        const SkinOperationResult sv = f.store.saveTheme(
            QStringLiteral("xiaobai-t9-contrast-light"), dSave, false);
        T9_CHECK(ctx, sv.ok);
        const QString savedDir = f.themes() + QStringLiteral("/xiaobai-t9-contrast-light");
        T9_CHECK(ctx, QFileInfo(savedDir + QStringLiteral("/panel.png")).isFile());
        T9_CHECK_CONTAINS(ctx, readFile(savedDir + QStringLiteral("/theme.conf")), "Image=panel.png");
        // 8 组图片自定义文件名 hash 规则。
        const QString customName = QStringLiteral("custom-check-%1.png").arg(sha256Hex(good).left(12));
        T9_CHECK(ctx, QFileInfo(savedDir + QLatin1Char('/') + customName).isFile());
    }

    // --- 写入阻断：相对 XDG、非 fcitx5、符号链接、损坏状态 ---
    {
        Fixture f2(QStringLiteral("blockers"));
        {
            QProcessEnvironment env = baseEnv(f2.root + QStringLiteral("/rel"));
            env.insert(QStringLiteral("XDG_CONFIG_HOME"), QStringLiteral("relative/config"));
            XdgPaths paths(env);
            SkinStore store(paths, FcitxFramework::Fcitx5);
            const QStringList blockers = store.writeBlockers();
            T9_CHECK(ctx, !blockers.isEmpty());
            T9_CHECK_CONTAINS(ctx, blockers.join(QLatin1Char('\n')), QStringLiteral("XDG_CONFIG_HOME"));
            store.setReloadHandler([&f2]() { return f2.nextReload; });
            const SkinOperationResult r = store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
            T9_CHECK(ctx, !r.ok);
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("无法写入"));
            T9_CHECK(ctx, !QFileInfo(store.themesRoot() + QStringLiteral("/xiaobai-t9-qinglang-light")).exists());
        }
        {
            SkinStore storeUnknown(f2.paths, FcitxFramework::Unknown);
            T9_CHECK_CONTAINS(ctx, storeUnknown.writeBlockers().join(QLatin1Char('\n')),
                              QStringLiteral("无法识别"));
            const SkinOperationResult r = storeUnknown.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
            T9_CHECK(ctx, !r.ok);
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("无法写入"));
        }
        {
            QProcessEnvironment env = baseEnv(f2.root + QStringLiteral("/fcitxenv"));
            env.insert(QStringLiteral("FCITX_CONFIG_HOME"), f2.root + QStringLiteral("/other-config"));
            XdgPaths paths(env);
            SkinStore store(paths, FcitxFramework::Fcitx5);
            T9_CHECK_CONTAINS(ctx, store.writeBlockers().join(QLatin1Char('\n')), QStringLiteral("FCITX_CONFIG_HOME"));
        }
        {
            // classicui.conf 是符号链接：拒绝读写。
            QDir().mkpath(QFileInfo(f2.conf()).absolutePath());
            const QString realConf = f2.root + QStringLiteral("/real-classicui.conf");
            T9_CHECK(ctx, writeFile(realConf, "Font=\"X\"\n"));
            T9_CHECK(ctx, QFile::link(realConf, f2.conf()));
            const QStringList blockers = f2.store.writeBlockers();
            T9_CHECK(ctx, !blockers.isEmpty());
            T9_CHECK_CONTAINS(ctx, blockers.join(QLatin1Char('\n')), QStringLiteral("符号链接"));
            const SkinLibrary lib = f2.store.library();
            T9_CHECK(ctx, lib.classicuiPresent);
            T9_CHECK(ctx, !lib.classicuiValid);
            T9_CHECK_CONTAINS(ctx, lib.classicuiError, QStringLiteral("符号链接"));
            T9_CHECK(ctx, !lib.writable);
            T9_CHECK(ctx, !lib.blockers.isEmpty());
            const SkinOperationResult r = f2.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
            T9_CHECK(ctx, !r.ok);
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("无法写入"));
            T9_CHECK_EQ(ctx, readFile(realConf), QByteArray("Font=\"X\"\n"));
        }
        {
            // 损坏的 state.json：写操作拒绝并提示状态文件损坏。
            Fixture f3(QStringLiteral("corrupt-state"));
            QDir().mkpath(QFileInfo(f3.conf()).absolutePath());
            T9_CHECK(ctx, f3.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired).ok);
            const QString statePath = f3.stateDir() + QStringLiteral("/state.json");
            T9_CHECK(ctx, writeFile(statePath, "{broken"));
            const QStringList blockers = f3.store.writeBlockers();
            T9_CHECK_CONTAINS(ctx, blockers.join(QLatin1Char('\n')), QStringLiteral("状态文件损坏"));
            const SkinOperationResult r = f3.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::LightOnly);
            T9_CHECK(ctx, !r.ok);
            T9_CHECK_CONTAINS(ctx, r.error, QStringLiteral("状态文件损坏"));
            const SkinLibrary lib = f3.store.library();
            T9_CHECK(ctx, !lib.writable);
            T9_CHECK(ctx, !lib.blockers.isEmpty());
        }
    }
}

// ===========================================================================
// 9. fcitx4（UOS 20）经典皮肤适配
// ===========================================================================

void testFcitx4Themes(Context &ctx)
{
    Fixture f(QStringLiteral("fcitx4-skin"), FcitxFramework::Fcitx4);
    T9_CHECK(ctx, f.store.writeBlockers().isEmpty());
    T9_CHECK_EQ(ctx, f.store.themesRoot(), f.root + QStringLiteral("/xdg-config/fcitx/skin"));
    T9_CHECK_EQ(ctx, f.store.classicuiPath(), f.root + QStringLiteral("/xdg-config/fcitx/conf/fcitx-classic-ui.config"));

    // 预置带注释与其它键的 fcitx4 classic-ui 配置。
    T9_CHECK(ctx, writeFile(f.conf(), QByteArray("[ClassicUI]\n# keep comment\nFont=Sans\nUseTray=True\n")));

    // 系统 fcitx4 主题（只有 fcitx_skin.conf，无 theme.conf）应可发现与读取。
    const QString sysDefault = f.root + QStringLiteral("/sysroot/usr/share/fcitx/skin/default");
    const QByteArray sysConf =
            "[SkinInfo]\nName=Default\nName[zh_CN]=默认\nDesc=Default Skin\nVersion=0.2\n"
            "[SkinFont]\nRespectDPI=True\nFontSize=13\nMenuFontSize=10\n"
            "TipColor=101 153 209\nInputColor=0 0 0\nIndexColor=101 153 209\n"
            "FirstCandColor=250 42 0\nUserPhraseColor=120 160 0\nCodeColor=109 123 140\n"
            "OtherColor=101 153 209\nActiveMenuColor=255 255 255\nInactiveMenuColor=87 87 87\n"
            "[SkinInputBar]\nBackImg=input.png\nMarginLeft=4\nMarginRight=4\nMarginTop=4\nMarginBottom=4\n"
            "BackArrow=prev.png\nForwardArrow=next.png\nBackArrowX=20\nBackArrowY=12\n"
            "ForwardArrowX=10\nForwardArrowY=12\n"
            "[SkinMenu]\nBackImg=menu.png\nMarginLeft=5\nMarginRight=5\nMarginTop=5\nMarginBottom=5\n"
            "ActiveColor=187 187 187\nLineColor=187 187 187\n";
    T9_CHECK(ctx, writeFile(sysDefault + QStringLiteral("/fcitx_skin.conf"), sysConf));
    T9_CHECK(ctx, writeFile(sysDefault + QStringLiteral("/input.png"), pngBytes(16, 16, QColor(250, 250, 250))));
    T9_CHECK(ctx, writeFile(sysDefault + QStringLiteral("/menu.png"), pngBytes(16, 16, QColor(250, 250, 250))));
    T9_CHECK(ctx, writeFile(sysDefault + QStringLiteral("/prev.png"), pngBytes(18, 18, QColor(80, 80, 80))));
    T9_CHECK(ctx, writeFile(sysDefault + QStringLiteral("/next.png"), pngBytes(18, 18, QColor(80, 80, 80))));

    {
        const SkinLibrary lib = f.store.library();
        T9_CHECK(ctx, lib.writable);
        T9_CHECK_EQ(ctx, lib.presets.size(), 4);
        const SkinThemeEntry *e = findEntry(lib, QStringLiteral("default"));
        T9_CHECK(ctx, e != nullptr);
        if (e) {
            T9_CHECK(ctx, e->complete);
            T9_CHECK_EQ(ctx, e->name, QStringLiteral("Default"));
            T9_CHECK_EQ(ctx, e->nameZh, QStringLiteral("默认"));
            T9_CHECK(ctx, e->source == SkinThemeSource::System);
            T9_CHECK(ctx, e->active);
        }
        SkinThemeDataResult data = f.store.themeData(QStringLiteral("default"));
        T9_CHECK(ctx, data.ok);
        T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("InputPanel/Background/Image")), QStringLiteral("input.png"));
        T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("InputPanel/NormalColor")), QStringLiteral("#000000ff"));
        T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("Menu/Background/Image")), QStringLiteral("menu.png"));
    }

    // 应用清朗浅色预设：写入 fcitx_skin.conf + SkinType，保留原注释与其它键。
    const SkinOperationResult applied = f.store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::LightOnly);
    T9_CHECK(ctx, applied.ok);
    T9_CHECK_EQ(ctx, applied.themeId, QStringLiteral("xiaobai-t9-qinglang-light"));
    T9_CHECK_EQ(ctx, f.reloadCalls, 1);
    const QString confAfterApply = QString::fromUtf8(readFile(f.conf()));
    T9_CHECK_CONTAINS(ctx, confAfterApply, QStringLiteral("SkinType=xiaobai-t9-qinglang-light"));
    T9_CHECK_CONTAINS(ctx, confAfterApply, QStringLiteral("# keep comment"));
    T9_CHECK_CONTAINS(ctx, confAfterApply, QStringLiteral("Font=Sans"));
    T9_CHECK_CONTAINS(ctx, confAfterApply, QStringLiteral("UseTray=True"));
    T9_CHECK_NOT_CONTAINS(ctx, confAfterApply, QStringLiteral("DarkTheme="));
    T9_CHECK_NOT_CONTAINS(ctx, confAfterApply, QStringLiteral("UseDarkTheme="));

    const QString lightDir = f.themes() + QStringLiteral("/xiaobai-t9-qinglang-light");
    T9_CHECK(ctx, QFileInfo(lightDir + QStringLiteral("/theme.conf")).isFile());
    T9_CHECK(ctx, QFileInfo(lightDir + QStringLiteral("/fcitx_skin.conf")).isFile());
    T9_CHECK(ctx, QFileInfo(lightDir + QStringLiteral("/panel.png")).isFile());
    const QString skinConf = QString::fromUtf8(readFile(lightDir + QStringLiteral("/fcitx_skin.conf")));
    T9_CHECK_CONTAINS(ctx, skinConf, QStringLiteral("[SkinInputBar]"));
    T9_CHECK_CONTAINS(ctx, skinConf, QStringLiteral("BackImg=panel.png"));
    T9_CHECK_CONTAINS(ctx, skinConf, QStringLiteral("[SkinMenu]"));
    T9_CHECK_CONTAINS(ctx, skinConf, QStringLiteral("BackImg=menu-bg.png"));
    T9_CHECK_CONTAINS(ctx, skinConf, QStringLiteral("[SkinFont]"));
    T9_CHECK_CONTAINS(ctx, skinConf, QStringLiteral("InputColor=27 31 39"));
    T9_CHECK_NOT_CONTAINS(ctx, skinConf, QStringLiteral("\"27 31 39\""));
    {
        const SkinLibrary lib = f.store.library();
        T9_CHECK(ctx, lib.classicuiPresent && lib.classicuiValid);
        T9_CHECK_EQ(ctx, lib.activeTheme, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, lib.activeDarkTheme.isEmpty());
        T9_CHECK(ctx, !lib.useDarkTheme);
    }

    // 高对比原生模式也要为 fcitx4 生成配套背景/箭头 PNG。
    const SkinOperationResult darkApplied =
            f.store.applyPreset(QStringLiteral("contrast"), SkinPresetApplyMode::DarkOnly);
    T9_CHECK(ctx, darkApplied.ok);
    T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.conf())),
                      QStringLiteral("SkinType=xiaobai-t9-contrast-dark"));
    const QString contrastDir = f.themes() + QStringLiteral("/xiaobai-t9-contrast-dark");
    const QString contrastSkinConf = QString::fromUtf8(readFile(contrastDir + QStringLiteral("/fcitx_skin.conf")));
    T9_CHECK_CONTAINS(ctx, contrastSkinConf, QStringLiteral("BackImg=fcitx4-panel.png"));
    T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/fcitx4-panel.png")).isFile());
    T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/fcitx4-menu-bg.png")).isFile());
    T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/fcitx4-prev.png")).isFile());
    T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/fcitx4-next.png")).isFile());
    T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/t9-active.png")).isFile());
    T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/t9-bar.png")).isFile());
    // Kylin fcitx4 4.2.9.8 的 skin.desc 将 SkinTrayIcon/Inactive22..128 定义为必填项，
    // 缺失会导致整份 fcitx_skin.conf 校验失败并回退默认皮肤。
    const QStringList trayKeys = {
        QStringLiteral("22"), QStringLiteral("24"), QStringLiteral("32"), QStringLiteral("48"),
        QStringLiteral("64"), QStringLiteral("96"), QStringLiteral("128"),
    };
    for (const QString &size : trayKeys) {
        T9_CHECK_CONTAINS(ctx, contrastSkinConf,
                          QStringLiteral("Inactive%1=t9-inactive%1.png").arg(size));
        T9_CHECK(ctx, QFileInfo(contrastDir + QStringLiteral("/t9-inactive%1.png").arg(size)).isFile());
    }

    // fcitx4 不支持深浅色配对。
    const SkinOperationResult pair = f.store.applyThemePair(QStringLiteral("xiaobai-t9-qinglang-light"),
                                                            QStringLiteral("xiaobai-t9-qinglang-dark"));
    T9_CHECK(ctx, !pair.ok);
    T9_CHECK_CONTAINS(ctx, pair.error, QStringLiteral("fcitx4"));

    // 系统 fcitx4 主题复制为受管主题，并可保存编辑。
    const SkinOperationResult copied = f.store.copyTheme(QStringLiteral("default"), QStringLiteral("我的 fcitx4"));
    T9_CHECK(ctx, copied.ok);
    T9_CHECK(ctx, !copied.themeId.isEmpty());
    const QString copyDir = f.themes() + QLatin1Char('/') + copied.themeId;
    T9_CHECK(ctx, QFileInfo(copyDir + QStringLiteral("/theme.conf")).isFile());
    T9_CHECK(ctx, QFileInfo(copyDir + QStringLiteral("/fcitx_skin.conf")).isFile());
    const SkinDraftResult draftRes = f.store.loadDraft(copied.themeId);
    T9_CHECK(ctx, draftRes.ok);
    const SkinOperationResult saved = f.store.saveTheme(copied.themeId, draftRes.draft, true, false);
    T9_CHECK(ctx, saved.ok);
    T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.conf())),
                      QStringLiteral("SkinType=") + copied.themeId);

    // 删除当前主题：fcitx4 回退到 default。
    const SkinOperationResult deleted = f.store.deleteTheme(copied.themeId);
    T9_CHECK(ctx, deleted.ok);
    T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.conf())), QStringLiteral("SkinType=default"));
    T9_CHECK_NOT_CONTAINS(ctx, QString::fromUtf8(readFile(f.conf())), QStringLiteral("DarkTheme="));

    // 旧式 fcitx4 主题目录（仅 fcitx_skin.conf）可直接导入。
    const QString legacyDir = f.ensureDir(QStringLiteral("legacy-fcitx4"));
    T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/fcitx_skin.conf"), sysConf));
    T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/input.png"), pngBytes(12, 12, QColor(30, 40, 50))));
    T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/menu.png"), pngBytes(12, 12, QColor(30, 40, 50))));
    T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/prev.png"), pngBytes(18, 18, QColor(90, 90, 90))));
    T9_CHECK(ctx, writeFile(legacyDir + QStringLiteral("/next.png"), pngBytes(18, 18, QColor(90, 90, 90))));
    const SkinOperationResult imported = f.store.importTheme(legacyDir, QStringLiteral("导入 fcitx4"));
    T9_CHECK(ctx, imported.ok);
    T9_CHECK(ctx, imported.importedDirectly);
    if (imported.ok) {
        const QString importDir = f.themes() + QLatin1Char('/') + imported.themeId;
        T9_CHECK(ctx, QFileInfo(importDir + QStringLiteral("/theme.conf")).isFile());
        T9_CHECK(ctx, QFileInfo(importDir + QStringLiteral("/fcitx_skin.conf")).isFile());
        T9_CHECK(ctx, QFileInfo(importDir + QStringLiteral("/input.png")).isFile());
        const SkinThemeDataResult data = f.store.themeData(imported.themeId);
        T9_CHECK(ctx, data.ok);
        T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("InputPanel/Background/Image")), QStringLiteral("input.png"));
        const QString exportOut = f.ensureDir(QStringLiteral("fcitx4-export"));
        const SkinOperationResult exported = f.store.exportTheme(imported.themeId, exportOut);
        T9_CHECK(ctx, exported.ok);
        T9_CHECK(ctx, QFileInfo(exported.packagePath + QStringLiteral("/skin.json")).isFile());
        T9_CHECK(ctx, QFileInfo(exported.packagePath + QStringLiteral("/theme.conf")).isFile());
        T9_CHECK(ctx, QFileInfo(exported.packagePath + QStringLiteral("/input.png")).isFile());
    }

    // 回滚可恢复 fcitx4 配置与受管主题。
    const SkinOperationResult rolled = f.store.rollbackAll(true);
    T9_CHECK(ctx, rolled.ok);
}

// ===========================================================================
// 10. 无 fcitx5 会话时的默认重载路径：不谎称成功
// ===========================================================================

void testReloadWithoutFcitxSession(Context &ctx)
{
    const QString root = testRoot(QStringLiteral("reload-offline"));
    // 产品通过 QDBusConnection::sessionBus() 读取进程环境中的会话总线地址；
    // 某些桌面会话（如 UOS）会预先设置可用的 DBUS_SESSION_BUS_ADDRESS，因此必须隔离进程环境，
    // 仅设置 XdgPaths 的 env 不足以保证“无会话总线”场景。本用例在进程末尾运行，
    // 结束后恢复原环境，避免影响后续用例。
    const bool hadSessionBus = qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    const QByteArray oldSessionBus = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    qputenv("DBUS_SESSION_BUS_ADDRESS",
            QByteArray("unix:path=") + QFile::encodeName(root) + QByteArray("/no-such-dbus-socket"));
    QProcessEnvironment env = baseEnv(root);
    XdgPaths paths(env);
    SkinStore store(paths, FcitxFramework::Fcitx5);
    QDir().mkpath(QFileInfo(store.classicuiPath()).absolutePath());
    T9_CHECK(ctx, writeFile(store.classicuiPath(), "# keep\n"));
    const SkinOperationResult r = store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::Paired);
    T9_CHECK(ctx, r.ok);
    T9_CHECK_EQ(ctx, r.reload.status, SkinReloadStatus::Skipped);
    T9_CHECK(ctx, !r.reload.verified());
    T9_CHECK_CONTAINS(ctx, r.reload.detail, QStringLiteral("未执行重载"));
    T9_CHECK_CONTAINS(ctx, r.warnings.join(QLatin1Char('\n')), QStringLiteral("未执行重载"));
    T9_CHECK_CONTAINS(ctx, readFile(store.classicuiPath()), "Theme=xiaobai-t9-qinglang-light\n");
    T9_CHECK_CONTAINS(ctx, readFile(store.classicuiPath()), "# keep\n");
    T9_CHECK(ctx, store.transactions().size() == 1);
    if (hadSessionBus) {
        qputenv("DBUS_SESSION_BUS_ADDRESS", oldSessionBus);
    } else {
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Context ctx;
    testPresetMaterialization(ctx);
    testIniPatcher(ctx);
    testClassicUiPatching(ctx);
    testExternalChangeConflicts(ctx);
    testSaveResetAndDelete(ctx);
    testImportExportRoundTrip(ctx);
    testImportRejectsMalicious(ctx);
    testRollback(ctx);
    testImageValidationPreviewAndBlockers(ctx);
    testFcitx4Themes(ctx);
    testReloadWithoutFcitxSession(ctx);
    return finish(ctx, "tst_skin_store");
}
