// SPDX-License-Identifier: GPL-3.0-or-later
// tst_skin_page：皮肤设置页（SkinPage）离屏界面测试（不依赖 QtTest；临时文件仅落在 T9_TEST_TMP）。
//
// 覆盖：
//  - 离线浏览/离线预览（不写盘、不重载），预设/受管/非受管标识与当前高亮；
//  - 图片组三态切换（生成/原生/自定义）、PNG 选择拒绝与接受、图片组重置、保存编辑与保存并应用；
//  - 应用预设/应用主题/深浅色配对/创建副本/删除/重置基线的按钮状态与二次确认；
//  - 导入导出：路径拒绝、取消、成功导入回选；
//  - 外部变更冲突（classicui 受管键、主题目录摘要）：取消不覆盖，确认后强制写入。

#include "skin_page.h"
#include "skin_store.h"
#include "skin_theme.h"

#include "t9linux/environment.h"
#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"
#include "../../tests/test_support.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QApplication>
#include <QBuffer>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QMouseEvent>
#include <QPixmap>
#include <QPoint>
#include <QProcessEnvironment>
#include <QStringList>

#include <DApplication>
#include <DArrowLineDrawer>
#include <DComboBox>
#include <DLabel>
#include <DLineEdit>
#include <DListView>
#include <DPushButton>
#include <DSwitchButton>
#include <DWarningButton>

using namespace t9;
using namespace t9test;

namespace t9 {
inline QDebug operator<<(QDebug dbg, SkinImageMode m)
{
    return dbg << static_cast<int>(m);
}
inline QDebug operator<<(QDebug dbg, SkinReloadStatus s)
{
    return dbg << static_cast<int>(s);
}
} // namespace t9

namespace {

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

/// 与 tst_t9_settings_page 一致：从已加载的 libQt6Gui 推导 Qt 插件目录。
void ensureQtPlatformPluginPath()
{
    if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM_PLUGIN_PATH")
        || !qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        return;
    }
    QFile maps(QStringLiteral("/proc/self/maps"));
    if (!maps.open(QIODevice::ReadOnly)) {
        return;
    }
    const QStringList lines = QString::fromLatin1(maps.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        QString qtMajor;
        if (line.contains(QStringLiteral("libQt6Gui.so"))) {
            qtMajor = QStringLiteral("qt6");
        } else if (line.contains(QStringLiteral("libQt5Gui.so"))) {
            qtMajor = QStringLiteral("qt5");
        } else {
            continue;
        }
        const QStringList fields = line.simplified().split(QLatin1Char(' '));
        if (fields.isEmpty()) {
            continue;
        }
        const QString library = fields.last();
        if (!library.startsWith(QLatin1Char('/'))) {
            continue;
        }
        const QString plugins = QFileInfo(library).absolutePath() + QLatin1Char('/') + qtMajor
                                + QStringLiteral("/plugins");
        if (QDir(plugins + QStringLiteral("/platforms")).exists()) {
            qputenv("QT_PLUGIN_PATH", plugins.toUtf8());
            qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", (plugins + QStringLiteral("/platforms")).toUtf8());
            return;
        }
    }
}

struct Fixture {
    QString root;
    QProcessEnvironment env;
    XdgPaths paths;
    SkinStore store;
    int reloadCalls = 0;
    SkinReloadResult nextReload;
    bool seedOk = false;
    QString customId;    ///< 我的主题（copy of 清朗·浅色）
    QString custom2Id;   ///< 创建副本测试用（界面操作产生）

    explicit Fixture(const QString &name)
        : root(testRoot(name)), env(baseEnv(root, root + QStringLiteral("/sysroot"))), paths(env),
          store(paths, FcitxFramework::Fcitx5)
    {
        nextReload.status = SkinReloadStatus::Reloaded;
        nextReload.detail = QStringLiteral("fixture reload");
        store.setReloadHandler([this]() {
            ++reloadCalls;
            return nextReload;
        });

        // 物化 清朗·浅色 预设为受管主题并绑定，再复制为“我的主题”。
        const SkinOperationResult applied = store.applyPreset(QStringLiteral("qinglang"), SkinPresetApplyMode::LightOnly, false);
        const SkinOperationResult copied = store.copyTheme(applied.themeId, QStringLiteral("我的主题"), false, false);
        customId = copied.themeId;
        seedOk = applied.ok && copied.ok && applied.themeId == QStringLiteral("xiaobai-t9-qinglang-light")
                 && copied.themeId == QStringLiteral("xiaobai-t9-qinglang-light-copy");
        reloadCalls = 0;

        // 未登记的只读用户主题（受管/非受管标识覆盖）。
        writeFile(store.themesRoot() + QStringLiteral("/user-plain/theme.conf"),
                  QByteArray("[Metadata]\nName=Plain User\nName[zh_CN]=朴素用户主题\n"
                             "Description=Unmanaged user theme\n"
                             "[InputPanel]\nNormalColor=#ff112233\n"));
    }

    QString themes() const { return store.themesRoot(); }
    QString conf() const { return store.classicuiPath(); }
    QString ensureDir(const QString &rel) const
    {
        const QString d = root + QLatin1Char('/') + rel;
        QDir().mkpath(d);
        return d;
    }
};

Environment makeEnvironment()
{
    Environment environment;
    environment.activeFramework = FcitxFramework::Fcitx5;
    return environment;
}

void expandEditor(QWidget *root)
{
    if (auto *drawer = root->findChild<Dtk::Widget::DArrowLineDrawer *>(QStringLiteral("skinEditorFrame"))) {
        drawer->setAnimationDuration(0);
        drawer->setExpand(true);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
    }
}

QStringList rowTexts(QWidget *root)
{
    QStringList out;
    auto *list = root->findChild<QListView *>(QStringLiteral("skinList"));
    if (!list || !list->model()) {
        return out;
    }
    for (int row = 0; row < list->model()->rowCount(); ++row) {
        out << list->model()->index(row, 0).data(Qt::DisplayRole).toString();
    }
    return out;
}

bool hasRowContaining(QWidget *root, const QString &needle)
{
    const QStringList rows = rowTexts(root);
    for (const QString &text : rows) {
        if (text.contains(needle)) {
            return true;
        }
    }
    return false;
}

bool selectRowContaining(QWidget *root, const QString &needle)
{
    auto *list = root->findChild<QListView *>(QStringLiteral("skinList"));
    if (!list || !list->model()) {
        return false;
    }
    for (int row = 0; row < list->model()->rowCount(); ++row) {
        const QModelIndex index = list->model()->index(row, 0);
        if (index.data(Qt::DisplayRole).toString().contains(needle)) {
            list->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            return true;
        }
    }
    return false;
}

bool hasLabelExact(QWidget *root, const QString &text)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (const QLabel *label : labels) {
        if (label->text() == text) {
            return true;
        }
    }
    return false;
}

bool hasLabelContaining(QWidget *root, const QString &needle)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (const QLabel *label : labels) {
        if (label->text().contains(needle)) {
            return true;
        }
    }
    return false;
}

QString labelText(QWidget *root, const QString &name)
{
    auto *label = root->findChild<QLabel *>(name);
    return label ? label->text() : QString();
}

bool buttonEnabled(QWidget *root, const QString &name)
{
    auto *button = root->findChild<QAbstractButton *>(name);
    return button && button->isEnabled();
}

void clickButton(QWidget *root, const QString &name)
{
    auto *button = root->findChild<QAbstractButton *>(name);
    if (!button) {
        return;
    }
    if (button->isEnabled()) {
        button->click();
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

bool comboEnabled(QWidget *root, int role)
{
    auto *combo = root->findChild<QComboBox *>(QStringLiteral("skinRoleMode%1").arg(role));
    return combo && combo->isEnabled();
}

void setComboMode(QWidget *root, int role, int index)
{
    auto *combo = root->findChild<QComboBox *>(QStringLiteral("skinRoleMode%1").arg(role));
    if (combo) {
        combo->setCurrentIndex(index);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

/// 统计两张图像素不同的数量；尺寸不同返回 -1。
int pixelDiff(const QImage &a, const QImage &b)
{
    if (a.size() != b.size()) {
        return -1;
    }
    int diff = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            if (a.pixel(x, y) != b.pixel(x, y)) {
                ++diff;
            }
        }
    }
    return diff;
}

QString lastMessage(const QStringList &messages)
{
    return messages.isEmpty() ? QString() : messages.last();
}

QString replaceThemeLine(const QByteArray &content, const QString &newValue)
{
    QStringList out;
    const QStringList lines = QString::fromUtf8(content).split(QLatin1Char('\n'));
    bool replaced = false;
    for (const QString &line : lines) {
        if (line.startsWith(QStringLiteral("Theme="))) {
            out << (QStringLiteral("Theme=") + newValue);
            replaced = true;
        } else {
            out << line;
        }
    }
    if (!replaced) {
        out << (QStringLiteral("Theme=") + newValue);
    }
    return out.join(QLatin1Char('\n'));
}

} // namespace

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    ensureQtPlatformPluginPath();
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("t9-skin-page-test"));
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));

    Context ctx;
    Fixture f(QStringLiteral("tst_skin_page"));
    T9_CHECK(ctx, f.seedOk);
    T9_CHECK(ctx, !f.customId.isEmpty());
    const XdgPaths paths(f.env);
    const Environment environment = makeEnvironment();
    const QString badPngPath = f.root + QStringLiteral("/not-png.png");
    writeFile(badPngPath, QByteArray("this is not a png"));
    const QString goodPngPath = f.root + QStringLiteral("/solid.png");
    writeFile(goodPngPath, pngBytes(28, 28, QColor(0xe6, 0x7e, 0x22, 0xff)));
    const QString goodJpgPath = f.root + QStringLiteral("/solid.jpg");
    {
        QImage jpeg(28, 28, QImage::Format_RGB32);
        jpeg.fill(QColor(0x22, 0x7e, 0xe6));
        T9_CHECK(ctx, jpeg.save(goodJpgPath, "JPG"));
    }

    // =====================================================================================
    // A. 离线页：仅浏览与离线预览；不写盘、不重载、不触发环境变更
    // =====================================================================================
    {
        const QByteArray confBefore = readFile(f.conf());
        const QStringList themesBefore =
            QDir(f.themes()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);

        SkinPage page(paths, true);
        page.resize(1000, 1700);
        page.show();
        int reloads = 0;
        int envChanges = 0;
        QStringList messages;
        page.setReloadHandler([&]() {
            ++reloads;
            SkinReloadResult r;
            r.status = SkinReloadStatus::Reloaded;
            return r;
        });
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.onEnvironmentChanged = [&]() { ++envChanges; };
        page.setEnvironment(environment);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        T9_CHECK(ctx, page.isOffline());
        T9_CHECK(ctx, !page.isWritable());

        // 页内标题与说明。
        T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("皮肤")));
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("仅作用于当前用户 XDG 目录")));
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("离线预览仅在内存中渲染")));
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("离线模式")));

        // 开关控件：DTK 原生 DSwitchButton（Chameleon 下 QCheckBox 勾选指示不绘制，不再使用）。
        auto *pairSwitch = page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinPairCheck"));
        auto *saveApplySwitch =
            page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinSaveApplyCheck"));
        T9_CHECK(ctx, pairSwitch != nullptr && pairSwitch->isCheckable() && !pairSwitch->isChecked());
        T9_CHECK(ctx, pairSwitch && pairSwitch->accessibleName() == QStringLiteral("跟随系统深浅色"));
        T9_CHECK(ctx, pairSwitch && pairSwitch->sizeHint().width() > 0);
        T9_CHECK(ctx, saveApplySwitch != nullptr && saveApplySwitch->isCheckable()
                          && !saveApplySwitch->isChecked());
        T9_CHECK(ctx, saveApplySwitch
                          && saveApplySwitch->accessibleName() == QStringLiteral("保存后立即应用"));
        T9_CHECK(ctx, saveApplySwitch && saveApplySwitch->sizeHint().width() > 0);
        T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("跟随系统深浅色")));
        T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("保存后立即应用")));
        auto *pairLabel = page.findChild<QLabel *>(QStringLiteral("skinPairLabel"));
        auto *saveApplyLabel = page.findChild<QLabel *>(QStringLiteral("skinSaveApplyLabel"));
        T9_CHECK(ctx, pairLabel && pairSwitch && pairLabel->isEnabled() == pairSwitch->isEnabled());
        T9_CHECK(ctx, saveApplyLabel && saveApplySwitch
                          && saveApplyLabel->isEnabled() == saveApplySwitch->isEnabled());

        // 主题列表：4 预设 + 受管主题（当前/受管）+ 自定义受管 + 只读用户主题。
        const QStringList rows = rowTexts(&page);
        T9_CHECK_EQ(ctx, rows.size(), 7);
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("清朗·浅色（内置）")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("清朗·深色（内置）")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("高对比·浅色（内置）")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("高对比·深色（内置）")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("清朗·浅色 · 当前")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("我的主题")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("朴素用户主题")));

        // 初始选中首个预设：离线预览 560×340，提示为空。
        T9_CHECK(ctx, page.selectedIsPreset());
        T9_CHECK_EQ(ctx, page.selectedThemeId(), QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK_EQ(ctx, page.previewImage().width(), 560);
        T9_CHECK_EQ(ctx, page.previewImage().height(), 340);
        T9_CHECK(ctx, !page.previewImage().isNull());
        T9_CHECK(ctx, page.previewError().isEmpty());
        auto *previewLabel = page.findChild<QLabel *>(QStringLiteral("skinPreview"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QPixmap previewPixmap = previewLabel ? previewLabel->pixmap() : QPixmap();
#else
        const QPixmap *previewPixmapPtr = previewLabel ? previewLabel->pixmap() : nullptr;
        const QPixmap previewPixmap = previewPixmapPtr ? *previewPixmapPtr : QPixmap();
#endif
        T9_CHECK(ctx, previewLabel && !previewPixmap.isNull());
        const QImage lightPreview = page.previewImage();

        // 离线时所有写入/编辑按钮均禁用。
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinApplyButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinPairCheck")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinCopyButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinImportButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinExportButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinDeleteButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinResetButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        for (int role = 0; role < kSkinImageRoleCount; ++role) {
            T9_CHECK(ctx, !comboEnabled(&page, role));
        }

        // 离线切换预设：预览随主题变化，但不写盘不重载。
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("清朗·深色（内置）")));
        T9_CHECK(ctx, page.selectedIsPreset());
        T9_CHECK_EQ(ctx, page.selectedThemeId(), QStringLiteral("xiaobai-t9-qinglang-dark"));
        const QImage darkPreview = page.previewImage();
        T9_CHECK(ctx, !darkPreview.isNull());
        T9_CHECK(ctx, pixelDiff(lightPreview, darkPreview) > 2000);

        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("高对比·浅色（内置）")));
        const QImage contrastPreview = page.previewImage();
        T9_CHECK(ctx, !contrastPreview.isNull());
        T9_CHECK(ctx, pixelDiff(lightPreview, contrastPreview) > 2000);
        T9_CHECK(ctx, pixelDiff(darkPreview, contrastPreview) > 2000);

        // 离线选择受管/只读用户主题：可预览但不可编辑，写入类按钮禁用。
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("我的主题")));
        T9_CHECK(ctx, !page.selectedIsPreset());
        T9_CHECK_EQ(ctx, page.selectedThemeId(), f.customId);
        T9_CHECK(ctx, !page.previewImage().isNull());
        T9_CHECK(ctx, page.previewError().isEmpty());
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("我的主题 · 受管主题")));
        for (int role = 0; role < kSkinImageRoleCount; ++role) {
            T9_CHECK(ctx, !comboEnabled(&page, role));
        }
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinApplyButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinCopyButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinDeleteButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinResetButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinExportButton")));

        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("朴素用户主题")));
        T9_CHECK(ctx, !page.selectedIsPreset());
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("用户主题 · 只读")));
        T9_CHECK(ctx, !page.previewImage().isNull());
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinDeleteButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinResetButton")));
        for (int role = 0; role < kSkinImageRoleCount; ++role) {
            T9_CHECK(ctx, !comboEnabled(&page, role));
        }

        // 浏览/预览没有产生任何写入、重载或环境变更。
        T9_CHECK_EQ(ctx, reloads, 0);
        T9_CHECK_EQ(ctx, envChanges, 0);
        T9_CHECK_EQ(ctx, messages.size(), 0);
        T9_CHECK(ctx, readFile(f.conf()) == confBefore);
        const QStringList themesAfter =
            QDir(f.themes()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
        T9_CHECK_EQ(ctx, themesAfter, themesBefore);
    }

    // =====================================================================================
    // B. 在线页：受管主题图片组编辑（三态/自定义 PNG/重置/保存/保存并应用）与重置基线
    // =====================================================================================
    SkinPage page(paths, false);
    page.resize(1000, 1900);
    page.show();
    int reloads = 0;
    int envChanges = 0;
    QStringList messages;
    QStringList confirmTitles;
    int confirmCalls = 0;
    bool confirmAccept = true;
    bool conflictAccept = true;
    SkinReloadResult pageReload;
    pageReload.status = SkinReloadStatus::Reloaded;
    pageReload.detail = QStringLiteral("page reload");
    QStringList chooserQueue;
    page.setReloadHandler([&]() {
        ++reloads;
        return pageReload;
    });
    page.setConfirmHandler([&](const QString &title, const QString &, const QString &) {
        ++confirmCalls;
        confirmTitles << title;
        if (title == QStringLiteral("检测到外部修改")) {
            return conflictAccept;
        }
        return confirmAccept;
    });
    page.setPathChooser([&](bool, const QString &, const QString &, const QString &) {
        return chooserQueue.isEmpty() ? QString() : chooserQueue.takeFirst();
    });
    page.onMessage = [&](const QString &text, bool ok) {
        messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
    };
    page.onEnvironmentChanged = [&]() { ++envChanges; };
    page.setEnvironment(environment);
    // 抽屉内容在页面宽度从宽到窄变化后仍须从 x=0 起排布且不超出抽屉宽度。
    {
        auto *drawer = page.findChild<Dtk::Widget::DArrowLineDrawer *>(QStringLiteral("skinEditorFrame"));
        T9_CHECK(ctx, drawer != nullptr);
        if (drawer) {
            drawer->setAnimationDuration(0);
            page.resize(1000, 1900);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            page.resize(760, 1900);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            drawer->setExpand(true);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            QWidget *content = drawer->getContent();
            T9_CHECK(ctx, content != nullptr);
            if (content) {
                const QPoint contentOrigin = content->mapTo(drawer, QPoint(0, 0));
                T9_CHECK(ctx, contentOrigin.x() >= 0 && contentOrigin.x() <= 2);
                T9_CHECK(ctx, content->width() <= drawer->width());
            }
            page.resize(1000, 1900);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        }
    }
    expandEditor(&page);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

    {
        T9_CHECK(ctx, page.isWritable());
        T9_CHECK(ctx, !page.isOffline());
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("当前：清朗·浅色")));
        T9_CHECK(ctx, page.selectedIsPreset());
        T9_CHECK_EQ(ctx, page.selectedThemeId(), QStringLiteral("xiaobai-t9-qinglang-light"));

        // 初始预设选择：应用/配对/复制/导入/导出可用；删除/重置/保存禁用（不可编辑）。
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinApplyButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinPairCheck")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinCopyButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinImportButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinExportButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinDeleteButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinResetButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        for (int role = 0; role < kSkinImageRoleCount; ++role) {
            T9_CHECK(ctx, !comboEnabled(&page, role));
        }
        auto *applyBtn = page.findChild<QAbstractButton *>(QStringLiteral("skinApplyButton"));
        T9_CHECK(ctx, applyBtn && applyBtn->text() == QStringLiteral("应用"));

        // ---- 选择受管主题：进入可编辑态 ----
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("我的主题")));
        T9_CHECK(ctx, !page.selectedIsPreset());
        T9_CHECK_EQ(ctx, page.selectedThemeId(), f.customId);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinEditNote")).contains(QStringLiteral("保存")));
        T9_CHECK(ctx, !page.isDirty());
        T9_CHECK(ctx, applyBtn && applyBtn->text() == QStringLiteral("应用"));
        for (int role = 0; role < kSkinImageRoleCount; ++role) {
            T9_CHECK(ctx, comboEnabled(&page, role));
        }
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinDeleteButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinResetButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveApplyCheck")));
        // 生成模式的角色显示生成文件名；自定义 PNG 按钮禁用；重置按钮禁用。
        const SkinDraft initialDraft = page.currentDraft();
        T9_CHECK(ctx, initialDraft.modes[0] == SkinImageMode::Generated);
        T9_CHECK_EQ(ctx, labelText(&page, QStringLiteral("skinRoleState0")), QStringLiteral("已生成"));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinRolePng0")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinRoleReset0")));
        const QImage initialPreview = page.previewImage();
        T9_CHECK(ctx, !initialPreview.isNull());
        T9_CHECK(ctx, page.previewError().isEmpty());

        // ---- 图片组三态：生成 → 原生 ----
        setComboMode(&page, 0, 1);
        T9_CHECK(ctx, page.currentDraft().modes[0] == SkinImageMode::Native);
        T9_CHECK(ctx, page.isDirty());
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinRoleReset0")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinRolePng0")));
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinRoleState0")) == QStringLiteral("原生样式"));
        T9_CHECK(ctx, pixelDiff(initialPreview, page.previewImage()) > 100);
        const QImage nativePreview = page.previewImage();

        // ---- 生成 → 自定义（沿用主题已有图片，不报错） ----
        setComboMode(&page, 0, 2);
        T9_CHECK(ctx, page.currentDraft().modes[0] == SkinImageMode::Custom);
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinRolePng0")));
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinRoleState0")) == QStringLiteral("panel.png"));
        T9_CHECK(ctx, page.previewError().isEmpty());
        T9_CHECK(ctx, pixelDiff(nativePreview, page.previewImage()) > 100);

        // 选择损坏的 .png 文件：被拒绝，不修改草稿。
        chooserQueue << badPngPath;
        clickButton(&page, QStringLiteral("skinRolePng0"));
        T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
        T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("选择图片")));
        T9_CHECK(ctx, page.currentDraft().customImages[0].data.isEmpty());
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("[失败] 选择图片")));

        // 选择有效 PNG：写入内存草稿，预览更新。
        chooserQueue << goodPngPath;
        clickButton(&page, QStringLiteral("skinRolePng0"));
        T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
        T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("solid.png")));
        T9_CHECK_EQ(ctx, page.currentDraft().customImages[0].fileName, QStringLiteral("solid.png"));
        T9_CHECK(ctx, !page.currentDraft().customImages[0].data.isEmpty());
        T9_CHECK(ctx, page.previewError().isEmpty());
        const QImage customPreview = page.previewImage();
        T9_CHECK(ctx, pixelDiff(nativePreview, customPreview) > 100);

        // 取消 PNG 选择：不产生消息、不改变草稿。
        chooserQueue << QString();
        const int msgCountBeforeCancel = messages.size();
        clickButton(&page, QStringLiteral("skinRolePng0"));
        T9_CHECK_EQ(ctx, messages.size(), msgCountBeforeCancel);

        // 选择常见非 PNG 图片：经系统 ffmpeg 转为 PNG 后进入草稿并可预览。
        chooserQueue << goodJpgPath;
        clickButton(&page, QStringLiteral("skinRolePng0"));
        T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
        T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已转换为 PNG")));
        T9_CHECK_EQ(ctx, page.currentDraft().customImages[0].fileName, QStringLiteral("solid.png"));
        T9_CHECK(ctx, page.currentDraft().customImages[0].data.startsWith(
                           QByteArray("\x89PNG\r\n\x1a\n", 8)));
        T9_CHECK(ctx, page.previewError().isEmpty());
        T9_CHECK(ctx, pixelDiff(nativePreview, page.previewImage()) > 100);

        // ---- 重置单个图片组：恢复读取时设置，草稿回到干净态 ----
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinRoleReset0")));
        clickButton(&page, QStringLiteral("skinRoleReset0"));
        T9_CHECK(ctx, page.currentDraft().modes[0] == initialDraft.modes[0]);
        T9_CHECK(ctx, page.currentDraft().customImages[0].data.isEmpty());
        T9_CHECK(ctx, !page.isDirty());
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinRoleReset0")));
        T9_CHECK_EQ(ctx, pixelDiff(initialPreview, page.previewImage()), 0);

        // ---- 修改两个原生角色并保存（不应用） ----
        setComboMode(&page, 1, 1);
        setComboMode(&page, 6, 1);
        T9_CHECK(ctx, page.currentDraft().modes[1] == SkinImageMode::Native);
        T9_CHECK(ctx, page.currentDraft().modes[6] == SkinImageMode::Native);
        T9_CHECK(ctx, page.isDirty());
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveApplyCheck")));
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            const int confirmBefore = confirmCalls;
            clickButton(&page, QStringLiteral("skinSaveButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 保存编辑")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore); // 非当前绑定主题：保存不重载
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, page.selectedThemeId() == f.customId);
        T9_CHECK(ctx, !page.isDirty());
        T9_CHECK(ctx, page.currentDraft().modes[1] == SkinImageMode::Native);
        T9_CHECK(ctx, page.currentDraft().modes[6] == SkinImageMode::Native);
        T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
        {
            const SkinThemeDataResult data = f.store.themeData(f.customId);
            T9_CHECK(ctx, data.ok && data.managed);
            T9_CHECK(ctx, data.modes[1] == SkinImageMode::Native);
            T9_CHECK(ctx, data.modes[6] == SkinImageMode::Native);
            T9_CHECK(ctx, data.theme.value(QStringLiteral("InputPanel/Highlight/Image")).isEmpty());
        }

        // ---- 保存后把高亮角色切为自定义但尚未选图：预览给出提示 ----
        setComboMode(&page, 1, 2);
        T9_CHECK(ctx, page.currentDraft().modes[1] == SkinImageMode::Custom);
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinRolePng1")));
        T9_CHECK(ctx, page.previewError().contains(QStringLiteral("未提供自定义图片")));
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinPreviewNote")).contains(QStringLiteral("预览提示")));
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinRoleState1")) == QStringLiteral("未选择图片"));
        T9_CHECK(ctx, page.isDirty());
        const QImage missingPreview = page.previewImage();
        T9_CHECK(ctx, !missingPreview.isNull());

        // 为高亮角色选择 PNG：预览恢复无错误，图像随自定义图片变化。
        chooserQueue << goodPngPath;
        clickButton(&page, QStringLiteral("skinRolePng1"));
        T9_CHECK(ctx, page.previewError().isEmpty());
        T9_CHECK_EQ(ctx, page.currentDraft().customImages[1].fileName, QStringLiteral("solid.png"));
        T9_CHECK(ctx, pixelDiff(missingPreview, page.previewImage()) > 100);
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinSaveButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 保存编辑")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, page.currentDraft().modes[1] == SkinImageMode::Custom);
        T9_CHECK(ctx, page.previewError().isEmpty());
        {
            const SkinThemeDataResult data = f.store.themeData(f.customId);
            T9_CHECK(ctx, data.ok);
            T9_CHECK(ctx, data.modes[1] == SkinImageMode::Custom);
            const QString fn = data.theme.value(QStringLiteral("InputPanel/Highlight/Image"));
            T9_CHECK(ctx, !fn.isEmpty());
            T9_CHECK(ctx, fn != QStringLiteral("highlight.png"));
            T9_CHECK(ctx, QFileInfo(f.themes() + QLatin1Char('/') + f.customId + QLatin1Char('/') + fn).isFile());
        }

        // ---- 重置基线：先取消（不写入），再确认（恢复基线） ----
        {
            const int evBefore = envChanges;
            const int confirmBefore = confirmCalls;
            confirmAccept = false;
            clickButton(&page, QStringLiteral("skinResetButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 1);
            T9_CHECK_EQ(ctx, confirmTitles.last(), QStringLiteral("重置到基线"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消重置")));
            T9_CHECK_EQ(ctx, envChanges, evBefore);
            T9_CHECK(ctx, page.currentDraft().modes[1] == SkinImageMode::Custom);

            confirmAccept = true;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinResetButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 2);
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 重置基线")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore); // 非当前绑定主题：重置不重载
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, page.selectedThemeId() == f.customId);
        T9_CHECK(ctx, page.currentDraft().modes == initialDraft.modes);
        T9_CHECK(ctx, page.previewError().isEmpty());
        T9_CHECK(ctx, pixelDiff(initialPreview, page.previewImage()) == 0);

        // ---- 保存并立即应用：同事务绑定并重载 ----
        setComboMode(&page, 2, 1);
        T9_CHECK(ctx, page.currentDraft().modes[2] == SkinImageMode::Native);
        T9_CHECK(ctx, page.isDirty());
        T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveApplyCheck")));
        auto *saveApply = page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinSaveApplyCheck"));
        T9_CHECK(ctx, saveApply != nullptr);
        if (saveApply) {
            saveApply->setChecked(true);
        }
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinSaveButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("保存并应用编辑")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, !page.isDirty());
        T9_CHECK(ctx, page.currentDraft().modes[2] == SkinImageMode::Native);
        T9_CHECK(ctx, page.library().activeTheme == f.customId);
        T9_CHECK(ctx, !page.library().useDarkTheme);
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("当前：我的主题")));
        T9_CHECK(ctx, readFile(f.conf()).contains("Theme=" + f.customId.toUtf8()));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("我的主题 · 当前")));
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinResult")).contains(QStringLiteral("[成功]")));
    }

    // =====================================================================================
    // B2. 颜色编辑：十六进制输入/校验/实时预览/重置/保存持久化/只读与离线禁用
    // =====================================================================================
    {
        // 新建独立受管主题，避免影响后续 C 段对“我的主题”的预期。
        const SkinOperationResult colorCopy =
            f.store.copyTheme(f.customId, QStringLiteral("颜色测试主题"), false, false);
        T9_CHECK(ctx, colorCopy.ok);
        const QString colorThemeId = colorCopy.themeId;
        T9_CHECK(ctx, !colorThemeId.isEmpty());
        page.refresh();
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("颜色测试主题")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        const QList<Dtk::Widget::DLineEdit *> edits = {
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit0")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit1")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit2")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit3")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit4")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit5")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit6")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit7")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit8")),
            page.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit9")),
        };
        bool allEdits = true;
        for (const Dtk::Widget::DLineEdit *edit : edits) {
            allEdits = allEdits && edit != nullptr;
        }
        T9_CHECK(ctx, allEdits);
        if (allEdits) {
            Dtk::Widget::DLineEdit *normalEdit = edits.at(0);
            Dtk::Widget::DLineEdit *highlightBgEdit = edits.at(2);
            Dtk::Widget::DLineEdit *panelBgEdit = edits.at(4);
            Dtk::Widget::DLineEdit *menuTextEdit = edits.at(6);
            Dtk::Widget::DLineEdit *menuHighlightEdit = edits.at(9);
            auto *colorError = page.findChild<QLabel *>(QStringLiteral("skinColorError"));
            T9_CHECK(ctx, colorError != nullptr);

            // 颜色项与 fcitx5 classicui 键一一对应。
            auto *name0 = page.findChild<QLabel *>(QStringLiteral("skinColorName0"));
            auto *name4 = page.findChild<QLabel *>(QStringLiteral("skinColorName4"));
            auto *name9 = page.findChild<QLabel *>(QStringLiteral("skinColorName9"));
            T9_CHECK_CONTAINS(ctx, name0 ? name0->toolTip() : QString(), QStringLiteral("InputPanel/NormalColor"));
            T9_CHECK_CONTAINS(ctx, name4 ? name4->toolTip() : QString(), QStringLiteral("InputPanel/Background/Color"));
            T9_CHECK_CONTAINS(ctx, name9 ? name9->toolTip() : QString(), QStringLiteral("Menu/Highlight/Color"));
            T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("候选文字")));
            T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("预编辑底色")));
            T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("菜单高亮底")));

            // 初始显示草稿值；受管主题可编辑，重置按钮禁用。
            const QStringList colorKeys = {
                QStringLiteral("InputPanel/NormalColor"),
                QStringLiteral("InputPanel/HighlightColor"),
                QStringLiteral("InputPanel/HighlightBackgroundColor"),
                QStringLiteral("InputPanel/HighlightCandidateColor"),
                QStringLiteral("InputPanel/Background/Color"),
                QStringLiteral("InputPanel/Highlight/Color"),
                QStringLiteral("Menu/NormalColor"),
                QStringLiteral("Menu/HighlightCandidateColor"),
                QStringLiteral("Menu/Background/Color"),
                QStringLiteral("Menu/Highlight/Color"),
            };
            T9_CHECK_EQ(ctx, edits.size(), colorKeys.size());
            const SkinDraft initialDraft = page.currentDraft();
            for (int i = 0; i < edits.size(); ++i) {
                T9_CHECK(ctx, edits.at(i)->isEnabled());
                T9_CHECK(ctx, !edits.at(i)->isAlert());
                T9_CHECK(ctx, edits.at(i)->text() == initialDraft.theme.value(colorKeys.at(i)));
                T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorReset%1").arg(i)));
            }
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinColorSwatch0")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorResetAllButton")));
            T9_CHECK(ctx, colorError && !colorError->isVisible());
            const QImage previewBaseline = page.previewImage();
            T9_CHECK(ctx, !previewBaseline.isNull());

            // 6 位十六进制：自动补全不透明 alpha，草稿脏、保存/重置可用、预览实时变化。
            normalEdit->setText(QStringLiteral("#112233"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#112233ff"));
            T9_CHECK(ctx, page.isDirty());
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveButton")));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinColorReset0")));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinColorResetAllButton")));
            T9_CHECK(ctx, colorError && !colorError->isVisible());
            T9_CHECK(ctx, pixelDiff(previewBaseline, page.previewImage()) > 50);

            // 8 位十六进制保留 alpha。
            normalEdit->setText(QStringLiteral("#44556680"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#44556680"));
            T9_CHECK(ctx, !normalEdit->isAlert());

            // 非法颜色：不写入草稿、不改变预览、显示错误并禁用保存。
            const QImage previewBeforeInvalid = page.previewImage();
            normalEdit->setText(QStringLiteral("not-a-color"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#44556680"));
            T9_CHECK(ctx, normalEdit->isAlert());
            T9_CHECK(ctx, colorError && colorError->isVisible());
            T9_CHECK(ctx, colorError && colorError->text().contains(QStringLiteral("颜色格式无效")));
            T9_CHECK(ctx, colorError && colorError->text().contains(QStringLiteral("候选文字")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
            T9_CHECK(ctx, pixelDiff(previewBeforeInvalid, page.previewImage()) == 0);

            // 修正为大写 6 位输入：规范化为小写 #rrggbbaa，错误提示消失，预览恢复更新。
            normalEdit->setText(QStringLiteral("#AABBCC"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#aabbccff"));
            T9_CHECK(ctx, !normalEdit->isAlert());
            T9_CHECK(ctx, colorError && !colorError->isVisible());
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveButton")));
            T9_CHECK(ctx, pixelDiff(previewBaseline, page.previewImage()) > 50);

            // 预编辑高亮文字/底色进入预览（各自单独生效）。
            const QImage previewAfterNormal = page.previewImage();
            edits.at(1)->setText(QStringLiteral("#ff00ff"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK(ctx, pixelDiff(previewAfterNormal, page.previewImage()) > 0);
            const QImage previewAfterHighlightText = page.previewImage();
            highlightBgEdit->setText(QStringLiteral("#00ff00"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK(ctx, pixelDiff(previewAfterHighlightText, page.previewImage()) > 0);
            // 还原预编辑颜色，避免干扰后续断言。
            clickButton(&page, QStringLiteral("skinColorReset1"));
            clickButton(&page, QStringLiteral("skinColorReset2"));

            // 图片组底色：主题键与配方 fill 同步（保存/预览一致），预览变化。
            const QImage previewBeforePanel = page.previewImage();
            panelBgEdit->setText(QStringLiteral("#123456"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/Background/Color")),
                        QStringLiteral("#123456ff"));
            T9_CHECK_EQ(ctx, page.currentDraft().recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill,
                        QStringLiteral("#123456ff"));
            T9_CHECK(ctx, pixelDiff(previewBeforePanel, page.previewImage()) > 50);
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinColorReset4")));

            // 菜单颜色同样实时反映到预览。
            const QImage previewBeforeMenu = page.previewImage();
            menuTextEdit->setText(QStringLiteral("#ffeedd"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("Menu/NormalColor")),
                        QStringLiteral("#ffeeddff"));
            T9_CHECK(ctx, pixelDiff(previewBeforeMenu, page.previewImage()) > 0);
            menuHighlightEdit->setText(QStringLiteral("#abcdef"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("Menu/Highlight/Color")),
                        QStringLiteral("#abcdefff"));
            T9_CHECK_EQ(ctx, page.currentDraft().recipes.roles[static_cast<size_t>(SkinImageRole::MenuHighlight)].fill,
                        QStringLiteral("#abcdefff"));

            // 单项重置：恢复主题键、配方 fill 与输入框文本；其他颜色保留。
            clickButton(&page, QStringLiteral("skinColorReset4"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/Background/Color")),
                        initialDraft.theme.value(QStringLiteral("InputPanel/Background/Color")));
            T9_CHECK_EQ(ctx, page.currentDraft().recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill,
                        initialDraft.recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill);
            T9_CHECK(ctx, panelBgEdit->text() == initialDraft.theme.value(QStringLiteral("InputPanel/Background/Color")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorReset4")));
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#aabbccff"));

            // 图片组重置会同步恢复其填充色（颜色输入框、主题键与配方一致）。
            panelBgEdit->setText(QStringLiteral("#223344"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill,
                        QStringLiteral("#223344ff"));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinRoleReset0")));
            clickButton(&page, QStringLiteral("skinRoleReset0"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/Background/Color")),
                        initialDraft.theme.value(QStringLiteral("InputPanel/Background/Color")));
            T9_CHECK_EQ(ctx, page.currentDraft().recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill,
                        initialDraft.recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill);
            T9_CHECK(ctx, panelBgEdit->text() == initialDraft.theme.value(QStringLiteral("InputPanel/Background/Color")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinRoleReset0")));
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#aabbccff"));

            // 重置全部颜色：恢复基线、清空错误、草稿不再脏、预览回到基线。
            normalEdit->setText(QStringLiteral("bad"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinColorResetAllButton")));
            clickButton(&page, QStringLiteral("skinColorResetAllButton"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK(ctx, !page.isDirty());
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinSaveButton")));
            T9_CHECK(ctx, colorError && !colorError->isVisible());
            T9_CHECK(ctx, !normalEdit->isAlert());
            T9_CHECK(ctx, normalEdit->text() == initialDraft.theme.value(QStringLiteral("InputPanel/NormalColor")));
            T9_CHECK(ctx, menuTextEdit->text() == initialDraft.theme.value(QStringLiteral("Menu/NormalColor")));
            T9_CHECK(ctx, pixelDiff(previewBaseline, page.previewImage()) == 0);
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorResetAllButton")));

            // 保存：仅保存不应用；写入主题文件并回读一致。
            auto *saveApply = page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinSaveApplyCheck"));
            T9_CHECK(ctx, saveApply != nullptr);
            if (saveApply) {
                saveApply->setChecked(false);
            }
            normalEdit->setText(QStringLiteral("#112233"));
            panelBgEdit->setText(QStringLiteral("#123456"));
            menuHighlightEdit->setText(QStringLiteral("#abcdef"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK(ctx, page.isDirty());
            clickButton(&page, QStringLiteral("skinSaveButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("保存编辑")));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, !page.isDirty());
            T9_CHECK_EQ(ctx, page.selectedThemeId(), colorThemeId);
            {
                const SkinThemeDataResult data = f.store.themeData(colorThemeId);
                T9_CHECK(ctx, data.ok);
                T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("InputPanel/NormalColor")),
                            QStringLiteral("#112233ff"));
                T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("InputPanel/Background/Color")),
                            QStringLiteral("#123456ff"));
                T9_CHECK_EQ(ctx, data.theme.value(QStringLiteral("Menu/Highlight/Color")),
                            QStringLiteral("#abcdefff"));
                T9_CHECK_EQ(ctx, data.recipes.roles[static_cast<size_t>(SkinImageRole::Panel)].fill,
                            QStringLiteral("#123456ff"));
                T9_CHECK_EQ(ctx, data.recipes.roles[static_cast<size_t>(SkinImageRole::MenuHighlight)].fill,
                            QStringLiteral("#abcdefff"));
                T9_CHECK(ctx, data.modes[static_cast<size_t>(SkinImageRole::Panel)] == SkinImageMode::Generated);
            }
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorReset0")));
            T9_CHECK(ctx, normalEdit->text() == QStringLiteral("#112233ff"));

            // 回读：重新 refresh 后颜色与预览保持一致。
            page.refresh();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("颜色测试主题")));
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")),
                        QStringLiteral("#112233ff"));
            T9_CHECK(ctx, normalEdit->text() == QStringLiteral("#112233ff"));
            T9_CHECK(ctx, panelBgEdit->text() == QStringLiteral("#123456ff"));
            T9_CHECK(ctx, menuHighlightEdit->text() == QStringLiteral("#abcdef")
                            || menuHighlightEdit->text() == QStringLiteral("#abcdefff"));
            T9_CHECK(ctx, !page.isDirty());

            // 预设只读：颜色输入/色块/重置全部禁用，程序化 setText 不会改草稿。
            T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("清朗·浅色（内置）")));
            const QString presetNormal = page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor"));
            for (const Dtk::Widget::DLineEdit *edit : edits) {
                T9_CHECK(ctx, !edit->isEnabled());
            }
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorSwatch0")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorResetAllButton")));
            normalEdit->setText(QStringLiteral("#000000"));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, page.currentDraft().theme.value(QStringLiteral("InputPanel/NormalColor")), presetNormal);

            // 未登记只读用户主题：同样禁用颜色编辑，并回显其主题值。
            T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("朴素用户主题")));
            T9_CHECK(ctx, !normalEdit->isEnabled());
            T9_CHECK(ctx, normalEdit->text().contains(QStringLiteral("112233")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinColorResetAllButton")));
        }

        // 离线页：颜色编辑禁用，不写盘。
        {
            SkinPage offlinePage(paths, true);
            offlinePage.setEnvironment(environment);
            T9_CHECK(ctx, selectRowContaining(&offlinePage, QStringLiteral("颜色测试主题")));
            auto *offlineEdit = offlinePage.findChild<Dtk::Widget::DLineEdit *>(QStringLiteral("skinColorEdit0"));
            T9_CHECK(ctx, offlineEdit != nullptr);
            T9_CHECK(ctx, offlineEdit && !offlineEdit->isEnabled());
            T9_CHECK(ctx, !buttonEnabled(&offlinePage, QStringLiteral("skinColorSwatch0")));
            T9_CHECK(ctx, !buttonEnabled(&offlinePage, QStringLiteral("skinColorResetAllButton")));
            T9_CHECK(ctx, !buttonEnabled(&offlinePage, QStringLiteral("skinSaveButton")));
        }
    }

    // =====================================================================================
    // C. 应用预设/应用主题/深浅配对/创建副本
    // =====================================================================================
    {
        auto *pairCheck = page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinPairCheck"));
        T9_CHECK(ctx, pairCheck != nullptr);

        // ---- 应用 高对比·浅色 预设，重载失败时给出明确警告 ----
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("高对比·浅色（内置）")));
        if (pairCheck) {
            pairCheck->setChecked(false);
        }
        pageReload.status = SkinReloadStatus::Failed;
        pageReload.detail = QStringLiteral("fixture reload failure");
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinApplyButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("应用预设")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("重载失败")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("fixture reload failure")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
        }
        pageReload.status = SkinReloadStatus::Reloaded;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, page.library().activeTheme, QStringLiteral("xiaobai-t9-contrast-light"));
        T9_CHECK(ctx, !page.library().useDarkTheme);
        T9_CHECK(ctx, page.selectedIsPreset());
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("高对比·浅色 · 当前")));
        T9_CHECK(ctx, readFile(f.conf()).contains("Theme=xiaobai-t9-contrast-light"));
        T9_CHECK(ctx, readFile(f.conf()).contains("UseDarkTheme=False"));
        T9_CHECK(ctx, !page.previewImage().isNull());
        T9_CHECK(ctx, page.previewError().isEmpty());
        // 重建主题列表后模型行数应与主题库一致，并用真实鼠标点击选中受管主题。
        auto *list = page.findChild<QListView *>(QStringLiteral("skinList"));
        T9_CHECK(ctx, list != nullptr && list->model() != nullptr);
        if (list && list->model()) {
            T9_CHECK_EQ(ctx, list->model()->rowCount(),
                        page.library().presets.size() + page.library().themes.size());
            int targetRow = -1;
            for (int row = 0; row < list->model()->rowCount(); ++row) {
                if (list->model()->index(row, 0).data(Qt::DisplayRole).toString().contains(QStringLiteral("我的主题"))) {
                    targetRow = row;
                    break;
                }
            }
            T9_CHECK(ctx, targetRow >= 0);
            if (targetRow >= 0) {
                const QModelIndex index = list->model()->index(targetRow, 0);
                const QRect rect = list->visualRect(index);
                T9_CHECK(ctx, rect.isValid());
                const QPointF localPos(rect.center());
                const QPointF globalPos(list->viewport()->mapToGlobal(rect.center()));
                QMouseEvent press(QEvent::MouseButtonPress, localPos, globalPos, Qt::LeftButton,
                                  Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(list->viewport(), &press);
                QMouseEvent release(QEvent::MouseButtonRelease, localPos, globalPos, Qt::LeftButton,
                                    Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(list->viewport(), &release);
                QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
                T9_CHECK_EQ(ctx, page.selectedThemeId(), f.customId);
            }
        }

        // ---- 勾选深浅配对但主题无同族深色：回退单主题并附提示 ----
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("我的主题")));
        if (pairCheck) {
            pairCheck->setChecked(true);
        }
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinApplyButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("应用主题")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("未找到同族的另一明暗主题")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, page.library().activeTheme, f.customId);
        T9_CHECK(ctx, !page.library().useDarkTheme);
        T9_CHECK(ctx, readFile(f.conf()).contains("UseDarkTheme=False"));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("我的主题 · 当前")));

        // ---- 预设按深浅配对应用：写入 Theme/DarkTheme/UseDarkTheme=True ----
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("清朗·浅色（内置）")));
        if (pairCheck) {
            pairCheck->setChecked(true);
        }
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinApplyButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("应用预设")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("清朗（浅深配对）")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, page.library().activeTheme, QStringLiteral("xiaobai-t9-qinglang-light"));
        T9_CHECK_EQ(ctx, page.library().activeDarkTheme, QStringLiteral("xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, page.library().useDarkTheme);
        T9_CHECK(ctx, readFile(f.conf()).contains("Theme=xiaobai-t9-qinglang-light"));
        T9_CHECK(ctx, readFile(f.conf()).contains("DarkTheme=xiaobai-t9-qinglang-dark"));
        T9_CHECK(ctx, readFile(f.conf()).contains("UseDarkTheme=True"));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("清朗·浅色 · 当前")));
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("清朗·深色 · 当前深色")));
        if (pairCheck) {
            pairCheck->setChecked(false);
        }

        // ---- 创建副本：新受管主题、名称带“副本”、自动回选 ----
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("我的主题")));
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinCopyButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 创建副本")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore); // 副本不绑定、不重载
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        f.custom2Id = page.selectedThemeId();
        T9_CHECK(ctx, !f.custom2Id.isEmpty());
        T9_CHECK(ctx, f.custom2Id != f.customId);
        T9_CHECK(ctx, !page.selectedIsPreset());
        T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("我的主题 副本")));
        T9_CHECK(ctx, labelText(&page, QStringLiteral("skinEditNote")).contains(QStringLiteral("保存")));
        {
            bool found = false;
            for (const SkinThemeEntry &entry : page.library().themes) {
                if (entry.id == f.custom2Id) {
                    found = true;
                    T9_CHECK(ctx, entry.managed);
                    T9_CHECK_EQ(ctx, entry.origin, QStringLiteral("custom"));
                    T9_CHECK_EQ(ctx, entry.nameZh, QStringLiteral("我的主题 副本"));
                }
            }
            T9_CHECK(ctx, found);
        }
    }

    // =====================================================================================
    // D. 删除（危险操作二次确认）、导出与导入（路径拒绝/取消/成功）
    // =====================================================================================
    {
        // ---- 删除副本：取消不删除，确认后删除并更新界面 ----
        T9_CHECK(ctx, page.selectedThemeId() == f.custom2Id);
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            const int confirmBefore = confirmCalls;
            confirmAccept = false;
            clickButton(&page, QStringLiteral("skinDeleteButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 1);
            T9_CHECK_EQ(ctx, confirmTitles.last(), QStringLiteral("删除受管主题"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消删除")));
            T9_CHECK_EQ(ctx, envChanges, evBefore);
            T9_CHECK_EQ(ctx, reloads, rlBefore);
            T9_CHECK(ctx, QDir(f.themes() + QLatin1Char('/') + f.custom2Id).exists());

            confirmAccept = true;
            clickButton(&page, QStringLiteral("skinDeleteButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 2);
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 删除主题")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore);
            T9_CHECK(ctx, !QDir(f.themes() + QLatin1Char('/') + f.custom2Id).exists());
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, page.selectedThemeId() != f.custom2Id);
        {
            bool stillThere = false;
            for (const SkinThemeEntry &entry : page.library().themes) {
                if (entry.id == f.custom2Id) {
                    stillThere = true;
                }
            }
            T9_CHECK(ctx, !stillThere);
        }

        // ---- 导出：取消、相对路径拒绝、写入主题目录拒绝、成功导出到用户选择目录 ----
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("我的主题")));
        T9_CHECK(ctx, page.selectedThemeId() == f.customId);
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            chooserQueue << QString();
            clickButton(&page, QStringLiteral("skinExportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消导出")));

            chooserQueue << QStringLiteral("relative-export-dir");
            clickButton(&page, QStringLiteral("skinExportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("导出目标必须是绝对路径")));

            chooserQueue << f.themes();
            clickButton(&page, QStringLiteral("skinExportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("导出目标不能位于 fcitx 配置目录或主题目录内")));
            T9_CHECK(ctx, !QDir(f.themes() + QLatin1Char('/') + f.customId + QStringLiteral(".t9skin")).exists());

            const QString exportDir = f.ensureDir(QStringLiteral("export-out"));
            chooserQueue << exportDir;
            clickButton(&page, QStringLiteral("skinExportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 导出主题")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("导出目录：")));
            T9_CHECK_EQ(ctx, envChanges, evBefore); // 导出不改变环境
            T9_CHECK_EQ(ctx, reloads, rlBefore);
            T9_CHECK(ctx, QFileInfo(f.root + QStringLiteral("/export-out/") + f.customId + QStringLiteral(".t9skin/skin.json")).isFile());
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinResult")).contains(QStringLiteral("[成功]")));

            // ---- 导入：取消、相对路径/不存在/含子目录拒绝、成功导入并回选 ----
            const QString packageDir = f.root + QStringLiteral("/export-out/") + f.customId + QStringLiteral(".t9skin");
            chooserQueue << QString();
            clickButton(&page, QStringLiteral("skinImportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消导入")));

            chooserQueue << QStringLiteral("relative/import-source");
            clickButton(&page, QStringLiteral("skinImportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("导入源必须是绝对路径")));

            chooserQueue << (f.root + QStringLiteral("/no-such-import-dir"));
            clickButton(&page, QStringLiteral("skinImportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("导入源不是目录")));

            f.ensureDir(QStringLiteral("bad-import/nested"));
            chooserQueue << (f.root + QStringLiteral("/bad-import"));
            clickButton(&page, QStringLiteral("skinImportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("导入源包含子目录")));

            T9_CHECK_EQ(ctx, envChanges, evBefore); // 以上全部失败/取消，未改变环境
            T9_CHECK_EQ(ctx, reloads, rlBefore);

            chooserQueue << packageDir;
            clickButton(&page, QStringLiteral("skinImportButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 导入主题")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        const QString importedId = page.selectedThemeId();
        T9_CHECK(ctx, !importedId.isEmpty());
        T9_CHECK(ctx, importedId != f.customId);
        T9_CHECK(ctx, !page.selectedIsPreset());
        T9_CHECK(ctx, page.selectedThemeId() == importedId);
        {
            bool found = false;
            for (const SkinThemeEntry &entry : page.library().themes) {
                if (entry.id == importedId) {
                    found = true;
                    T9_CHECK(ctx, entry.managed);
                    T9_CHECK_EQ(ctx, entry.origin, QStringLiteral("imported"));
                }
            }
            T9_CHECK(ctx, found);
        }
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("· 受管主题")));
    }

    // =====================================================================================
    // E. 外部变更冲突：先确认，取消不覆盖，确认后强制写入
    // =====================================================================================
    {
        // 先把“我的主题”设为当前绑定，作为后续冲突测试对象。
        T9_CHECK(ctx, selectRowContaining(&page, QStringLiteral("我的主题")));
        T9_CHECK(ctx, page.selectedThemeId() == f.customId);
        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            clickButton(&page, QStringLiteral("skinApplyButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, page.library().activeTheme, f.customId);
        T9_CHECK(ctx, !page.library().useDarkTheme);

        // ---- E1. classicui.conf 受管键被外部修改：应用冲突 ----
        writeFile(f.conf(), replaceThemeLine(readFile(f.conf()), QStringLiteral("external-theme")).toUtf8());
        clickButton(&page, QStringLiteral("skinReloadButton"));
        T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
        T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("重新读取")));
        T9_CHECK(ctx, page.library().hasExternalChanges);
        auto *externalNote = page.findChild<QLabel *>(QStringLiteral("skinExternalNote"));
        T9_CHECK(ctx, externalNote && externalNote->isVisible());
        T9_CHECK(ctx, externalNote && externalNote->text().contains(QStringLiteral("外部修改")));
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("当前：external-theme")));
        T9_CHECK(ctx, page.selectedThemeId() == f.customId);

        {
            const int evBefore = envChanges;
            const int rlBefore = reloads;
            const int confirmBefore = confirmCalls;
            conflictAccept = false;
            clickButton(&page, QStringLiteral("skinApplyButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 1);
            T9_CHECK_EQ(ctx, confirmTitles.last(), QStringLiteral("检测到外部修改"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消：检测到外部修改")));
            T9_CHECK_EQ(ctx, envChanges, evBefore);
            T9_CHECK_EQ(ctx, reloads, rlBefore);
            T9_CHECK(ctx, readFile(f.conf()).contains("Theme=external-theme"));
            T9_CHECK(ctx, page.library().hasExternalChanges);

            conflictAccept = true;
            clickButton(&page, QStringLiteral("skinApplyButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 2);
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("应用主题")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
            T9_CHECK(ctx, readFile(f.conf()).contains("Theme=" + f.customId.toUtf8()));
            T9_CHECK(ctx, !readFile(f.conf()).contains("Theme=external-theme"));
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, !page.library().hasExternalChanges);
        T9_CHECK(ctx, !page.findChild<QLabel *>(QStringLiteral("skinExternalNote"))->isVisible());

        // ---- E2. 主题目录被外部修改：保存冲突 ----
        {
            const QString themeConf = f.themes() + QLatin1Char('/') + f.customId + QStringLiteral("/theme.conf");
            QByteArray touched = readFile(themeConf);
            touched.append("\n# external touch\n");
            writeFile(themeConf, touched);
            page.refresh();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, page.library().hasExternalChanges);
            T9_CHECK(ctx, page.selectedThemeId() == f.customId);
            T9_CHECK(ctx, hasRowContaining(&page, QStringLiteral("我的主题 · 当前")) ||
                           hasRowContaining(&page, QStringLiteral("我的主题 · 当前")));
            T9_CHECK(ctx, page.findChild<QLabel *>(QStringLiteral("skinExternalNote"))->isVisible());

            setComboMode(&page, 0, 1); // 生成 → 原生，制造未保存修改
            auto *saveApplyBox =
                page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinSaveApplyCheck"));
            if (saveApplyBox) {
                saveApplyBox->setChecked(false); // 仅保存，不应用
            }
            T9_CHECK(ctx, page.isDirty());
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinSaveButton")));
            {
                const int evBefore = envChanges;
                const int rlBefore = reloads;
                const int confirmBefore = confirmCalls;
                conflictAccept = false;
                clickButton(&page, QStringLiteral("skinSaveButton"));
                T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 1);
                T9_CHECK_EQ(ctx, confirmTitles.last(), QStringLiteral("检测到外部修改"));
                T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
                T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消：检测到外部修改")));
                T9_CHECK_EQ(ctx, envChanges, evBefore);
                T9_CHECK_EQ(ctx, reloads, rlBefore);
                T9_CHECK(ctx, readFile(themeConf).contains("# external touch"));
                T9_CHECK(ctx, page.isDirty());

                conflictAccept = true;
                clickButton(&page, QStringLiteral("skinSaveButton"));
                T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 2);
                T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
                T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 保存编辑")));
                T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
                T9_CHECK_EQ(ctx, reloads, rlBefore + 1); // 当前绑定主题被保存：重载
                T9_CHECK(ctx, !readFile(themeConf).contains("# external touch"));
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, !page.library().hasExternalChanges);
            T9_CHECK(ctx, !page.isDirty());
            T9_CHECK(ctx, page.currentDraft().modes[0] == SkinImageMode::Native);
            T9_CHECK(ctx, !page.findChild<QLabel *>(QStringLiteral("skinExternalNote"))->isVisible());
        }

        // ---- E3. 主题目录被外部修改：删除冲突（先取消再确认） ----
        {
            const QString themeConf = f.themes() + QLatin1Char('/') + f.customId + QStringLiteral("/theme.conf");
            QByteArray touched = readFile(themeConf);
            touched.append("\n# external delete touch\n");
            writeFile(themeConf, touched);
            page.refresh();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, page.selectedThemeId() == f.customId);
            T9_CHECK(ctx, page.library().hasExternalChanges);

            const int evBefore = envChanges;
            const int rlBefore = reloads;
            const int confirmBefore = confirmCalls;
            confirmAccept = true;
            conflictAccept = false;
            clickButton(&page, QStringLiteral("skinDeleteButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 2);
            T9_CHECK_EQ(ctx, confirmTitles.at(confirmTitles.size() - 2), QStringLiteral("删除受管主题"));
            T9_CHECK_EQ(ctx, confirmTitles.last(), QStringLiteral("检测到外部修改"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已取消：检测到外部修改")));
            T9_CHECK_EQ(ctx, envChanges, evBefore);
            T9_CHECK_EQ(ctx, reloads, rlBefore);
            T9_CHECK(ctx, QDir(f.themes() + QLatin1Char('/') + f.customId).exists());
            T9_CHECK(ctx, readFile(themeConf).contains("# external delete touch"));

            conflictAccept = true;
            clickButton(&page, QStringLiteral("skinDeleteButton"));
            T9_CHECK_EQ(ctx, confirmCalls, confirmBefore + 4);
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("[成功] 删除主题")));
            T9_CHECK_EQ(ctx, envChanges, evBefore + 1);
            T9_CHECK_EQ(ctx, reloads, rlBefore + 1);
            T9_CHECK(ctx, !QDir(f.themes() + QLatin1Char('/') + f.customId).exists());
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, page.library().activeTheme != f.customId);
        T9_CHECK(ctx, !QDir(f.themes() + QLatin1Char('/') + f.customId).exists());
    }

    // =====================================================================================
    // F. 软键盘背景（Onboard）：独立于 fcitx5 皮肤的状态显示、预览、原子保存/清除与离线禁用
    // =====================================================================================
    {
        const QString bgDir = f.root + QStringLiteral("/xdg-config/t9linux");
        const QString bgPath = bgDir + QStringLiteral("/onboard-background.png");
        const QString bgPng1 = f.root + QStringLiteral("/onboard-1.png");
        const QString bgPng2 = f.root + QStringLiteral("/onboard-2.png");
        const QString bgBad = f.root + QStringLiteral("/onboard-bad.png");
        const QString bgJpg = f.root + QStringLiteral("/onboard-photo.jpg");
        writeFile(bgPng1, pngBytes(320, 200, QColor(0x33, 0x99, 0xcc, 0xff)));
        writeFile(bgPng2, pngBytes(64, 64, QColor(0xcc, 0x66, 0x33, 0xff)));
        writeFile(bgBad, QByteArray("not a png"));
        {
            QImage jpeg(320, 200, QImage::Format_RGB32);
            jpeg.fill(QColor(0xcc, 0x99, 0x33));
            T9_CHECK(ctx, jpeg.save(bgJpg, "JPG"));
        }
        QFile::remove(bgPath);

        // F1. 离线页：状态与说明可见、写入按钮禁用并给出离线提示；不写盘。
        {
            SkinPage page(paths, true);
            page.setEnvironment(environment);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("屏幕键盘背景")));
            T9_CHECK(ctx, page.findChild<QLabel *>(QStringLiteral("skinOnboardNote")) == nullptr);
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinOnboardStatus")).contains(QStringLiteral("默认背景")));
            auto *statusLabel = page.findChild<QLabel *>(QStringLiteral("skinOnboardStatus"));
            T9_CHECK_CONTAINS(ctx, statusLabel ? statusLabel->toolTip() : QString(), bgPath);
            T9_CHECK_CONTAINS(ctx, statusLabel ? statusLabel->toolTip() : QString(), QStringLiteral("重启 Onboard"));
            auto *previewLabel = page.findChild<QLabel *>(QStringLiteral("skinOnboardPreview"));
            T9_CHECK(ctx, previewLabel && previewLabel->text() == QStringLiteral("未设置"));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinOnboardChooseButton")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinOnboardClearButton")));
            auto *choose = page.findChild<QAbstractButton *>(QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, choose && choose->toolTip().contains(QStringLiteral("离线模式下写入已禁用")));
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, !QFileInfo::exists(bgPath));
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::NotSet);
        }

        // F2. 在线页：取消/非法/合法选择、替换、预览刷新、清除与符号链接处理。
        {
            SkinPage page(paths, false);
            page.resize(1000, 1700);
            page.show();
            int reloads = 0;
            int envChanges = 0;
            QStringList messages;
            page.setReloadHandler([&]() {
                ++reloads;
                SkinReloadResult r;
                r.status = SkinReloadStatus::Reloaded;
                return r;
            });
            page.onMessage = [&](const QString &text, bool ok) {
                messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
            };
            page.onEnvironmentChanged = [&]() { ++envChanges; };
            page.setEnvironment(environment);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardChooseButton")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinOnboardClearButton")));
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::NotSet);

            QStringList chooserCalls;
            QString chooserResult;
            page.setPathChooser([&](bool directory, const QString &title, const QString &startDir,
                                    const QString &nameFilter) {
                Q_UNUSED(startDir);
                Q_UNUSED(nameFilter);
                chooserCalls << (directory ? QStringLiteral("dir:") : QStringLiteral("file:")) + title;
                return chooserResult;
            });

            // 取消选择：不写盘、不发消息。
            chooserResult = QString();
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK_EQ(ctx, chooserCalls.size(), 1);
            T9_CHECK(ctx, !chooserCalls.isEmpty() && chooserCalls.last().startsWith(QStringLiteral("file:")));
            T9_CHECK(ctx, !chooserCalls.isEmpty() && chooserCalls.last().contains(QStringLiteral("图片")));
            T9_CHECK_EQ(ctx, messages.size(), 0);
            T9_CHECK(ctx, !QFileInfo::exists(bgPath));
            T9_CHECK_EQ(ctx, envChanges, 0);
            T9_CHECK_EQ(ctx, reloads, 0);

            // 非法 PNG：失败消息、不写盘、不影响皮肤状态。
            chooserResult = bgBad;
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("设置软键盘背景")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("PNG")));
            T9_CHECK(ctx, !QFileInfo::exists(bgPath));
            T9_CHECK_EQ(ctx, envChanges, 0);
            T9_CHECK_EQ(ctx, reloads, 0);
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::NotSet);

            // 符号链接源：拒绝选择，不写盘。
            const QString linkPng = f.root + QStringLiteral("/onboard-link.png");
            QFile::remove(linkPng);
            T9_CHECK(ctx, QFile::link(bgPng1, linkPng));
            chooserResult = linkPng;
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("fail:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("符号链接")));
            T9_CHECK(ctx, !QFileInfo::exists(bgPath));

            // 合法 PNG：原子写入、状态与缩略预览刷新、成功消息；不重载 fcitx5、不触发环境变更。
            chooserResult = bgPng1;
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, QFileInfo::exists(bgPath));
            T9_CHECK_EQ(ctx, readFile(bgPath), readFile(bgPng1));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已设置软键盘背景")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("onboard-1.png")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("重启 Onboard")));
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::Present);
            T9_CHECK_EQ(ctx, page.onboardStatus().fileName, QStringLiteral("onboard-background.png"));
            T9_CHECK_EQ(ctx, page.onboardStatus().size, qint64(readFile(bgPng1).size()));
            T9_CHECK_EQ(ctx, page.onboardStatus().preview.size(), QSize(160, 100));
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinOnboardStatus")).contains(QStringLiteral("已设置")));
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinOnboardStatus"))
                               .contains(QStringLiteral("onboard-background.png")));
            auto *previewLabel = page.findChild<QLabel *>(QStringLiteral("skinOnboardPreview"));
            T9_CHECK(ctx, previewLabel && previewLabel->text().isEmpty());
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardClearButton")));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardChooseButton")));
            T9_CHECK_EQ(ctx, envChanges, 0);
            T9_CHECK_EQ(ctx, reloads, 0);

            // 替换：新图片生效、大小与预览刷新、无临时文件残留。
            chooserResult = bgPng2;
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK_EQ(ctx, readFile(bgPath), readFile(bgPng2));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("onboard-2.png")));
            T9_CHECK_EQ(ctx, page.onboardStatus().size, qint64(readFile(bgPng2).size()));
            T9_CHECK_EQ(ctx, page.onboardStatus().preview.size(), QSize(64, 64));
            T9_CHECK_EQ(ctx,
                        QDir(bgDir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name),
                        QStringList() << QStringLiteral("onboard-background.png"));

            // 常见非 PNG 图片：经系统 ffmpeg 转为 PNG 后写入背景。
            chooserResult = bgJpg;
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("转换为 PNG")));
            T9_CHECK(ctx, readFile(bgPath).startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)));
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::Present);
            T9_CHECK(ctx, !page.onboardStatus().preview.isNull());
            T9_CHECK_EQ(ctx, page.onboardStatus().preview.size(), QSize(160, 100));

            // 外部符号链接：状态不可用且不读链接目标；清除按钮可用，点清除只删链接。
            const QString elsewhere = f.root + QStringLiteral("/onboard-elsewhere.png");
            writeFile(elsewhere, QByteArray("do not touch"));
            T9_CHECK(ctx, QFile::remove(bgPath));
            T9_CHECK(ctx, QFile::link(elsewhere, bgPath));
            page.refresh();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::Unusable);
            T9_CHECK_CONTAINS(ctx, page.onboardStatus().error, QStringLiteral("符号链接"));
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinOnboardStatus")).contains(QStringLiteral("不可用")));
            auto *unusableStatus = page.findChild<QLabel *>(QStringLiteral("skinOnboardStatus"));
            T9_CHECK_CONTAINS(ctx, unusableStatus ? unusableStatus->toolTip() : QString(), QStringLiteral("符号链接"));
            auto *previewAfterLink = page.findChild<QLabel *>(QStringLiteral("skinOnboardPreview"));
            T9_CHECK(ctx, previewAfterLink && previewAfterLink->text() == QStringLiteral("不可用"));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardChooseButton")));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardClearButton")));
            clickButton(&page, QStringLiteral("skinOnboardClearButton"));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, lastMessage(messages).contains(QStringLiteral("已清除软键盘背景")));
            T9_CHECK(ctx, !QFileInfo::exists(bgPath) && !QFileInfo(bgPath).isSymLink());
            T9_CHECK_EQ(ctx, readFile(elsewhere), QByteArray("do not touch"));
            T9_CHECK(ctx, QDir(bgDir).exists());
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::NotSet);
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinOnboardStatus")).contains(QStringLiteral("默认背景")));
            T9_CHECK(ctx, !buttonEnabled(&page, QStringLiteral("skinOnboardClearButton")));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardChooseButton")));
            T9_CHECK_EQ(ctx, envChanges, 0);
            T9_CHECK_EQ(ctx, reloads, 0);
        }

        // F3b. fcitx4（UOS 20）基线可写，但不支持深浅色配对。
        {
            SkinPage page(paths, false);
            page.resize(1000, 1700);
            page.show();
            Environment fcitx4 = environment;
            fcitx4.activeFramework = FcitxFramework::Fcitx4;
            page.setEnvironment(fcitx4);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, page.isWritable());
            T9_CHECK(ctx, page.library().blockers.isEmpty());
            auto *pairSwitch = page.findChild<Dtk::Widget::DSwitchButton *>(QStringLiteral("skinPairCheck"));
            T9_CHECK(ctx, pairSwitch && !pairSwitch->isEnabled());
            T9_CHECK(ctx, labelText(&page, QStringLiteral("skinSummary")).contains(QStringLiteral("fcitx4")));
            page.close();
        }

        // F3. 皮肤写入被框架阻断时，Onboard 背景仍可独立设置（不依赖 SkinStore 的写入条件）。
        {
            SkinPage page(paths, false);
            page.resize(1000, 1700);
            page.show();
            int envChanges = 0;
            QStringList messages;
            page.onMessage = [&](const QString &text, bool ok) {
                messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
            };
            page.onEnvironmentChanged = [&]() { ++envChanges; };
            Environment unknown = environment;
            unknown.activeFramework = FcitxFramework::Unknown;
            page.setEnvironment(unknown);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, !page.isWritable());
            T9_CHECK(ctx, !page.library().blockers.isEmpty());
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardChooseButton")));
            T9_CHECK(ctx, buttonEnabled(&page, QStringLiteral("skinOnboardClearButton")) ||
                           !QFileInfo::exists(bgPath));
            page.setPathChooser([&](bool, const QString &, const QString &, const QString &) {
                return QString(bgPng1);
            });
            clickButton(&page, QStringLiteral("skinOnboardChooseButton"));
            T9_CHECK(ctx, QFileInfo::exists(bgPath));
            T9_CHECK(ctx, lastMessage(messages).startsWith(QStringLiteral("ok:")));
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::Present);
            T9_CHECK_EQ(ctx, envChanges, 0);
            clickButton(&page, QStringLiteral("skinOnboardClearButton"));
            T9_CHECK(ctx, !QFileInfo::exists(bgPath));
            T9_CHECK(ctx, page.onboardStatus().state == OnboardBackgroundStatus::State::NotSet);
        }
    }

    return t9test::finish(ctx, "tst_skin_page");
}
