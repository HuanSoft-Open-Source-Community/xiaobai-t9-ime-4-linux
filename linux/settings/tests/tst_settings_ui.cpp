// SPDX-License-Identifier: MIT
// 控制中心离屏 UI 测试：完整夹具 + 离线模式 + 未识别输入法框架。
// 需要 QT_QPA_PLATFORM=offscreen（由 CMake/CTest 设置，也可手动指定）。
// 所有写入、外部命令与截图都隔离在 T9_TEST_TMP 下的夹具目录中。
#include "../../tests/test_support.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <DApplication>

#include "mainwindow.h"
#include "settings_store.h"
#include "t9linux/xdg_paths.h"

using namespace t9;
using namespace t9test;

namespace {

QPushButton *findButton(QWidget *root, const QString &text)
{
    const QList<QPushButton *> buttons = root->findChildren<QPushButton *>();
    for (QPushButton *button : buttons) {
        if (button->text() == text)
            return button;
    }
    return nullptr;
}

QCheckBox *findCheckBox(QWidget *root, const QString &text)
{
    const QList<QCheckBox *> boxes = root->findChildren<QCheckBox *>();
    for (QCheckBox *box : boxes) {
        if (box->text() == text)
            return box;
    }
    return nullptr;
}

int changedPixelsInRect(const QImage &a, const QImage &b, const QRect &region)
{
    const QRect r = region.intersected(a.rect()).intersected(b.rect());
    int changed = 0;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        const QRgb *lineA = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const QRgb *lineB = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            if (lineA[x] != lineB[x])
                ++changed;
        }
    }
    return changed;
}

/// 断言复选框具备可访问状态文本、可测试属性，并实际渲染出可见的勾选指示与状态徽标：
/// 程序化切换选中态前后，左侧指示框区域与状态徽标区域必须有明显像素变化。
bool hasVisibleStateIndicator(QCheckBox *box)
{
    if (!box || !box->isVisible() || box->width() < 40 || box->height() < 16)
        return false;
    const QString expected = box->isChecked() ? QStringLiteral("已开启") : QStringLiteral("已关闭");
    if (box->accessibleDescription() != expected)
        return false;
    if (box->property("t9StateText").toString() != expected
        || box->property("t9Checked").toBool() != box->isChecked())
        return false;

    const bool original = box->isChecked();
    const QImage first = box->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    box->setChecked(!original);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const QImage second = box->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    box->setChecked(original);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (first.width() < 40 || first.height() < 16)
        return false;
    const QImage &onImage = original ? first : second;
    const QImage &offImage = original ? second : first;
    const int indicatorDiff = changedPixelsInRect(onImage, offImage, QRect(0, 0, 26, onImage.height()));
    const int badgeDiff = changedPixelsInRect(onImage, offImage,
                                              QRect(26, 0, onImage.width() - 26, onImage.height()));
    return indicatorDiff >= 60 && badgeDiff >= 30 && box->isChecked() == original
           && box->accessibleDescription() == expected
           && box->property("t9StateText").toString() == expected;
}

/// 断言键盘焦点可见：聚焦前后左侧指示框区域的焦点框必须产生可见像素变化。
bool hasVisibleFocusIndicator(QCheckBox *box)
{
    if (!box || !box->isVisible() || box->width() < 40 || box->height() < 16)
        return false;
    QWidget *previousFocus = QApplication::focusWidget();
    if (box->hasFocus())
        box->clearFocus();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const QImage unfocused = box->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    box->setFocus(Qt::TabFocusReason);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const bool gotFocus = box->hasFocus();
    const QImage focused = box->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    if (previousFocus && previousFocus != box)
        previousFocus->setFocus(Qt::OtherFocusReason);
    else
        box->clearFocus();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const int focusDiff = changedPixelsInRect(unfocused, focused,
                                              QRect(0, 0, 26, unfocused.height()));
    return gotFocus && focusDiff >= 20;
}

void pressSpace(QCheckBox *box)
{
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QCoreApplication::sendEvent(box, &press);
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QCoreApplication::sendEvent(box, &release);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

bool hasLabelContaining(QWidget *root, const QString &needle)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (QLabel *label : labels) {
        if (label->text().contains(needle))
            return true;
    }
    return false;
}

bool hasLabelExact(QWidget *root, const QString &text)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (QLabel *label : labels) {
        if (label->text() == text)
            return true;
    }
    return false;
}

int logLines(const QString &path)
{
    const QString text = QString::fromUtf8(readFile(path));
    int lines = 0;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            ++lines;
    }
    return lines;
}

QString logText(const QString &path)
{
    return QString::fromUtf8(readFile(path));
}

QString scalar(const QString &path, const QString &key, bool *found = nullptr)
{
    return SettingsStore::patchScalar(readFile(path), key, found);
}

QTreeWidgetItem *findTreeItem(QTreeWidget *tree, const QString &title)
{
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = tree->topLevelItem(i);
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem *child = group->child(j);
            if (child->text(1) == title)
                return child;
        }
    }
    return nullptr;
}

QTreeWidgetItem *firstActionItem(QTreeWidget *tree)
{
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = tree->topLevelItem(i);
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem *child = group->child(j);
            if (!child->data(0, Qt::UserRole).toString().isEmpty())
                return child;
        }
    }
    return nullptr;
}

struct UiFixture {
    QString root;
    QString sysroot;
    QString bin;
    QString rimeDir;
    QString onboardLayouts;
    QProcessEnvironment env;
};

UiFixture prepareFixture(const QString &name)
{
    UiFixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + QStringLiteral("/sysroot");
    f.bin = f.root + QStringLiteral("/bin");
    f.rimeDir = f.root + QStringLiteral("/xdg-data/fcitx5/rime");
    f.onboardLayouts = f.root + QStringLiteral("/xdg-data/onboard/layouts");

    writeFile(f.sysroot + QStringLiteral("/etc/os-release"),
              "PRETTY_NAME=\"Test Linux 25\"\nVERSION_ID=\"25\"\nID=testlinux\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/rime-data/default.yaml"), "schema_list: []\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/addon/rime.conf"), "[Addon]\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/inputmethod/rime.conf"), "[InputMethod]\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/opencc/t2s.json"), "{}\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/onboard/layouts/Phone.onboard"), "<layout/>\n");
    writeFile(f.sysroot + QStringLiteral("/usr/lib/librime.so.1"), "fixture\n");
    writeFile(f.sysroot + QStringLiteral("/usr/lib/rime-plugins/librime-lua.so"), "fixture\n");

    // T9 方案成员文件（用户目录），default.custom.yaml 故意留空以产生可修复项。
    writeFile(f.rimeDir + QStringLiteral("/xiaobai_simp.schema.yaml"), "schema:\n  schema_id: xiaobai_simp\n");
    writeFile(f.rimeDir + QStringLiteral("/xiaobai_simp.dict.yaml"), "name: xiaobai_simp\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/t9_code_comment.lua"), "-- fixture\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/xiaobai_learning.lua"), "-- fixture\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/xiaobai_emoji.lua"), "-- fixture\n");

    // Onboard 用户布局。
    writeFile(f.onboardLayouts + QStringLiteral("/xiaobai-t9.onboard"), "<layout/>\n");
    writeFile(f.onboardLayouts + QStringLiteral("/xiaobai-t9.svg"), "<svg/>\n");

    // 假外部命令：全部记录日志，不触碰宿主输入法。
    writeScript(f.bin + QStringLiteral("/fcitx5-remote"),
                QStringLiteral("echo \"$*\" >> %1\n"
                               "case \"$1\" in\n"
                               "  -n) echo rime; exit 0 ;;\n"
                               "  --check) exit 0 ;;\n"
                               "esac\n"
                               "exit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/remote.log")))
                    .toUtf8());
    writeScript(f.bin + QStringLiteral("/fcitx5"),
                QStringLiteral("echo \"$*\" >> %1\nexit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/fcitx5.log")))
                    .toUtf8());
    writeScript(f.bin + QStringLiteral("/rime_deployer"),
                QStringLiteral("echo \"$*\" >> %1\nexit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/deployer.log")))
                    .toUtf8());
    writeScript(f.bin + QStringLiteral("/onboard"),
                QStringLiteral("echo \"$*\" >> %1\nexit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/onboard.log")))
                    .toUtf8());
    writeScript(f.bin + QStringLiteral("/gsettings"),
                QStringLiteral("echo \"$*\" >> %1\nexit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/gsettings.log")))
                    .toUtf8());
    writeScript(f.bin + QStringLiteral("/pkexec"), "exit 0\n");

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    return f;
}

void saveScreenshot(Context &ctx, QWidget &window, const QString &path)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
    const QPixmap pixmap = window.grab();
    T9_CHECK(ctx, !pixmap.isNull());
    T9_CHECK(ctx, pixmap.width() > 100 && pixmap.height() > 100);
    T9_CHECK(ctx, pixmap.save(path, "PNG"));
    T9_CHECK(ctx, QFileInfo(path).size() > 0);
}

/// 离屏平台插件自动定位：从已加载的 libQt6Gui/libQt5Gui 路径推导 Qt 插件目录，
/// 使 CTest 在宿主 sysroot 包装器或自定义 Qt 前缀下无需手工设置 QT_PLUGIN_PATH。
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
        const QString plugins = QFileInfo(library).absolutePath() + QLatin1Char('/')
                                + qtMajor + QStringLiteral("/plugins");
        if (QDir(plugins + QStringLiteral("/platforms")).exists()) {
            qputenv("QT_PLUGIN_PATH", plugins.toUtf8());
            qputenv("QT_QPA_PLATFORM_PLUGIN_PATH",
                    (plugins + QStringLiteral("/platforms")).toUtf8());
            return;
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    // 默认离屏；外部若已指定平台（如 xcb 做真实桌面冒烟）则尊重外部设置。
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    ensureQtPlatformPluginPath();
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("t9-settings-test"));
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));

    Context ctx;
    UiFixture f = prepareFixture(QStringLiteral("tst_settings_ui"));
    const XdgPaths paths(f.env);
    T9_CHECK_EQ(ctx, paths.rimeUserDir(FcitxFramework::Fcitx5), f.rimeDir);
    const QString shotsDir = f.root + QStringLiteral("/screenshots");
    T9_CHECK(ctx, QDir().mkpath(shotsDir));

    // ================= 在线完整夹具 =================
    {
        SettingsWindow window(paths, f.env, false);
        window.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));
        T9_CHECK(ctx, !window.selectPage(QStringLiteral("no-such-page")));
        T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

        // ----- 状态概览页 -----
        QPushButton *enableBtn = findButton(&window, QStringLiteral("启用 T9 方案"));
        QPushButton *deployBtn = findButton(&window, QStringLiteral("重新部署 Rime"));
        QPushButton *reloadBtn = findButton(&window, QStringLiteral("重载 fcitx"));
        QPushButton *startFcitxBtn = findButton(&window, QStringLiteral("启动 fcitx"));
        QPushButton *onboardBtn = findButton(&window, QStringLiteral("启动屏幕键盘（Onboard）"));
        QPushButton *activateRimeBtn = findButton(&window, QStringLiteral("切换到 T9（rime）输入法"));
        QPushButton *onboardDefaultBtn = findButton(&window, QStringLiteral("设为默认 Onboard 布局"));
        QPushButton *refreshBtn = findButton(&window, QStringLiteral("刷新状态"));
        T9_CHECK(ctx, enableBtn && deployBtn && reloadBtn && startFcitxBtn && onboardBtn
                       && activateRimeBtn && onboardDefaultBtn && refreshBtn);
        if (enableBtn && deployBtn && reloadBtn && startFcitxBtn && onboardBtn
            && activateRimeBtn && onboardDefaultBtn && refreshBtn) {
            T9_CHECK(ctx, enableBtn->isEnabled());
            T9_CHECK(ctx, deployBtn->isEnabled());
            T9_CHECK(ctx, reloadBtn->isEnabled());
            T9_CHECK(ctx, startFcitxBtn->isEnabled());
            T9_CHECK(ctx, onboardBtn->isEnabled());
            T9_CHECK(ctx, activateRimeBtn->isEnabled());
            T9_CHECK(ctx, onboardDefaultBtn->isEnabled());
            T9_CHECK(ctx, refreshBtn->isEnabled());
            T9_CHECK(ctx, hasLabelExact(&window, QStringLiteral("运行中")));

            // 启用 T9 方案：写入用户目录、部署、重载，并刷新页面。
            enableBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            const QString defaultCustom = QString::fromUtf8(
                readFile(f.rimeDir + QStringLiteral("/default.custom.yaml")));
            T9_CHECK_CONTAINS(ctx, defaultCustom, QStringLiteral("xiaobai_simp"));
            T9_CHECK_CONTAINS(ctx, logText(f.root + QStringLiteral("/deployer.log")),
                              QStringLiteral("--build"));
            T9_CHECK_CONTAINS(ctx, logText(f.root + QStringLiteral("/remote.log")),
                              QStringLiteral("-r"));
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("[成功]")));
            T9_CHECK(ctx, enableBtn->isEnabled());
            saveScreenshot(ctx, window, shotsDir + QStringLiteral("/status.png"));

            // 重载 fcitx。
            const int remoteBefore = logLines(f.root + QStringLiteral("/remote.log"));
            reloadBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, logLines(f.root + QStringLiteral("/remote.log")) > remoteBefore);

            // 启动 Onboard（只通过 onboard 可执行文件 + 用户布局，不合成按键）。
            onboardBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 200);
            T9_CHECK_CONTAINS(ctx, logText(f.root + QStringLiteral("/onboard.log")),
                              QStringLiteral("xiaobai-t9"));

            // 切换输入法：经 fcitx5-remote -s rime（不注入按键）。
            const int remoteBeforeSwitch = logLines(f.root + QStringLiteral("/remote.log"));
            activateRimeBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, logLines(f.root + QStringLiteral("/remote.log")) > remoteBeforeSwitch);
            T9_CHECK_CONTAINS(ctx, logText(f.root + QStringLiteral("/remote.log")),
                              QStringLiteral("-s rime"));

            // 设为默认 Onboard 布局：经用户级 gsettings 写入，不触碰系统配置。
            onboardDefaultBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK_CONTAINS(ctx, logText(f.root + QStringLiteral("/gsettings.log")),
                              QStringLiteral("set org.onboard layout xiaobai-t9"));
        }

        // ----- T9 设置页 -----
        T9_CHECK(ctx, window.selectPage(QStringLiteral("t9")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("t9"));
        QCheckBox *learningBox = findCheckBox(&window, QStringLiteral("选词与改词记忆"));
        QCheckBox *combineBox = findCheckBox(&window, QStringLiteral("短语组合"));
        QCheckBox *hintsBox = findCheckBox(&window, QStringLiteral("编码提示"));
        QCheckBox *completionBox = findCheckBox(&window, QStringLiteral("超四字联想"));
        QCheckBox *digitBox = findCheckBox(&window, QStringLiteral("数字编码提示"));
        QCheckBox *deployBox = findCheckBox(&window, QStringLiteral("应用后重新部署 Rime（rime_deployer --build）"));
        QCheckBox *reloadBox = findCheckBox(&window, QStringLiteral("应用后重载 fcitx（仅在 fcitx 正在运行时）"));
        QSpinBox *pageSizeSpin = window.findChild<QSpinBox *>();
        QPushButton *applyBtn = findButton(&window, QStringLiteral("应用设置"));
        QPushButton *resetBtn = findButton(&window, QStringLiteral("恢复默认"));
        QPushButton *reloadReadBtn = findButton(&window, QStringLiteral("重新读取"));
        T9_CHECK(ctx, learningBox && combineBox && hintsBox && completionBox && digitBox);
        T9_CHECK(ctx, deployBox && reloadBox && pageSizeSpin && applyBtn && resetBtn && reloadReadBtn);
        if (learningBox && combineBox && hintsBox && completionBox && digitBox
            && deployBox && reloadBox && pageSizeSpin && applyBtn && resetBtn) {
            T9_CHECK(ctx, learningBox->isChecked());
            T9_CHECK(ctx, combineBox->isChecked());
            T9_CHECK(ctx, hintsBox->isChecked());
            T9_CHECK(ctx, !completionBox->isChecked());
            T9_CHECK(ctx, !digitBox->isChecked());
            T9_CHECK_EQ(ctx, pageSizeSpin->value(), 9);
            T9_CHECK_EQ(ctx, pageSizeSpin->minimum(), 1);
            T9_CHECK_EQ(ctx, pageSizeSpin->maximum(), 9);
            T9_CHECK(ctx, deployBox->isChecked());
            T9_CHECK(ctx, reloadBox->isChecked());
            T9_CHECK(ctx, applyBtn->isEnabled());
            T9_CHECK(ctx, resetBtn->isEnabled());
            T9_CHECK(ctx, reloadReadBtn->isEnabled());
            T9_CHECK(ctx, hasLabelExact(&window,
                                        QStringLiteral("用户方案目录：%1\n受管文件：xiaobai_simp.custom.yaml、default.custom.yaml、bmzs.txt")
                                            .arg(f.rimeDir)));
            // 复选框自绘指示框与“已开启/已关闭”状态文本，必须清晰可辨。
            T9_CHECK(ctx, hasVisibleStateIndicator(learningBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(combineBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(hintsBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(completionBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(digitBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(deployBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(reloadBox));
            // 键盘焦点框与空格键切换（不依赖主题默认 indicator）。
            T9_CHECK(ctx, hasVisibleFocusIndicator(learningBox));
            pressSpace(completionBox);
            T9_CHECK(ctx, completionBox->isChecked());
            T9_CHECK(ctx, hasVisibleStateIndicator(completionBox));
            pressSpace(completionBox);
            T9_CHECK(ctx, !completionBox->isChecked());
            T9_CHECK(ctx, hasVisibleStateIndicator(completionBox));

            const int deployBefore = logLines(f.root + QStringLiteral("/deployer.log"));
            learningBox->setChecked(false);
            combineBox->setChecked(false);
            hintsBox->setChecked(false);
            completionBox->setChecked(true);
            digitBox->setChecked(true);
            pageSizeSpin->setValue(5);
            T9_CHECK(ctx, hasVisibleStateIndicator(learningBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(completionBox));
            applyBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

            const QString schemaCustom = f.rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml");
            T9_CHECK_EQ(ctx, scalar(schemaCustom, QStringLiteral("xiaobai/learning")), QStringLiteral("false"));
            T9_CHECK_EQ(ctx, scalar(schemaCustom, QStringLiteral("xiaobai/combine")), QStringLiteral("false"));
            T9_CHECK_EQ(ctx, scalar(schemaCustom, QStringLiteral("translator/spelling_hints")), QStringLiteral("0"));
            T9_CHECK_EQ(ctx, scalar(schemaCustom, QStringLiteral("custom_phrase/enable_completion")), QStringLiteral("true"));
            T9_CHECK_EQ(ctx, scalar(f.rimeDir + QStringLiteral("/default.custom.yaml"), QStringLiteral("menu/page_size")),
                        QStringLiteral("5"));
            T9_CHECK_EQ(ctx, QString::fromUtf8(readFile(f.rimeDir + QStringLiteral("/bmzs.txt"))).trimmed(),
                        QStringLiteral("1"));
            T9_CHECK(ctx, logLines(f.root + QStringLiteral("/deployer.log")) > deployBefore);
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("设置已保存")));

            // 超范围页码由控件范围夹紧，不会写入非法值。
            pageSizeSpin->setValue(42);
            T9_CHECK_EQ(ctx, pageSizeSpin->value(), 9);

            // 恢复默认：移除受管键并保留启用方案；数字编码提示文件被删除。
            QCheckBox *completionAfter = findCheckBox(&window, QStringLiteral("超四字联想"));
            T9_CHECK(ctx, completionAfter && completionAfter->isChecked());
            resetBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("已移除 T9 受管设置")));
            T9_CHECK(ctx, learningBox->isChecked());
            T9_CHECK(ctx, combineBox->isChecked());
            T9_CHECK(ctx, hintsBox->isChecked());
            T9_CHECK(ctx, !completionBox->isChecked());
            T9_CHECK(ctx, !digitBox->isChecked());
            T9_CHECK_EQ(ctx, pageSizeSpin->value(), 9);
            T9_CHECK(ctx, !QFileInfo::exists(f.rimeDir + QStringLiteral("/bmzs.txt")));
            const QString defaultCustomAfter = QString::fromUtf8(
                readFile(f.rimeDir + QStringLiteral("/default.custom.yaml")));
            T9_CHECK_CONTAINS(ctx, defaultCustomAfter, QStringLiteral("xiaobai_simp"));
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("[成功]")));
            T9_CHECK(ctx, hasVisibleStateIndicator(learningBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(completionBox));
            saveScreenshot(ctx, window, shotsDir + QStringLiteral("/t9.png"));

            // 重新读取不应崩溃或改变当前值。
            reloadReadBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("已从磁盘重新读取设置")));
            T9_CHECK(ctx, learningBox->isChecked());
        }

        // ----- 诊断与修复页 -----
        // 故意移除 default.custom.yaml 中的方案条目，制造一个可执行的修复动作（启用 T9 方案）。
        writeFile(f.rimeDir + QStringLiteral("/default.custom.yaml"), "patch:\n  menu/page_size: 9\n");
        T9_CHECK(ctx, window.selectPage(QStringLiteral("diagnose")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("diagnose"));
        QTreeWidget *tree = window.findChild<QTreeWidget *>();
        QPushButton *recheckBtn = findButton(&window, QStringLiteral("重新检查"));
        QPushButton *repairBtn = findButton(&window, QStringLiteral("执行所选修复"));
        T9_CHECK(ctx, tree && recheckBtn && repairBtn);
        if (tree && recheckBtn && repairBtn) {
            T9_CHECK_EQ(ctx, tree->columnCount(), 4);
            T9_CHECK_EQ(ctx, tree->topLevelItemCount(), 4);
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("共 ")));
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("项检查：错误")));
            T9_CHECK(ctx, tree->topLevelItemCount() > 0 && tree->topLevelItem(0)->childCount() > 0);

            // 布局与方案完整、fcitx 在运行：没有 Error 项。
            QTreeWidgetItem *runningItem = findTreeItem(tree, QStringLiteral("输入法服务"));
            T9_CHECK(ctx, runningItem != nullptr);
            if (runningItem) {
                T9_CHECK_EQ(ctx, runningItem->text(0), QStringLiteral("正常"));
                T9_CHECK_CONTAINS(ctx, runningItem->text(2), QStringLiteral("正在运行"));
            }
            QTreeWidgetItem *inputMethodItem = findTreeItem(tree, QStringLiteral("当前输入法"));
            T9_CHECK(ctx, inputMethodItem != nullptr);
            if (inputMethodItem) {
                T9_CHECK_EQ(ctx, inputMethodItem->text(0), QStringLiteral("正常"));
                T9_CHECK_CONTAINS(ctx, inputMethodItem->text(2), QStringLiteral("rime"));
            }

            // 方案未启用项带“启用 T9 方案”动作；选择后执行修复。
            QTreeWidgetItem *enableItem = findTreeItem(tree, QStringLiteral("T9 方案启用状态"));
            T9_CHECK(ctx, enableItem != nullptr);
            if (enableItem) {
                T9_CHECK_EQ(ctx, enableItem->text(0), QStringLiteral("警告"));
                T9_CHECK_EQ(ctx, enableItem->text(3), QStringLiteral("启用 T9 方案"));
                T9_CHECK_EQ(ctx, enableItem->data(0, Qt::UserRole).toString(), QStringLiteral("enable-schema"));
            }
            QTreeWidgetItem *actionItem = firstActionItem(tree);
            T9_CHECK(ctx, actionItem != nullptr);
            if (actionItem) {
                tree->setCurrentItem(actionItem);
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                T9_CHECK(ctx, repairBtn->isEnabled());
                T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("可用修复：")));
                const int deployBefore = logLines(f.root + QStringLiteral("/deployer.log"));
                repairBtn->click();
                QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
                T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.rimeDir + QStringLiteral("/default.custom.yaml"))),
                                  QStringLiteral("xiaobai_simp"));
                T9_CHECK(ctx, logLines(f.root + QStringLiteral("/deployer.log")) > deployBefore);
                T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("[成功]")));
            }

            // 重新检查不改变结果类型。
            recheckBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("项检查：错误 0")));
            saveScreenshot(ctx, window, shotsDir + QStringLiteral("/diagnose.png"));
        }

        // ----- 关于页 -----
        T9_CHECK(ctx, window.selectPage(QStringLiteral("about")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("about"));
        T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("小白 T9")));
        T9_CHECK(ctx, hasLabelContaining(&window, QStringLiteral("t9skin")));
        saveScreenshot(ctx, window, shotsDir + QStringLiteral("/about.png"));
        window.close();
    }

    // ================= 离线模式 =================
    {
        // 清空默认设置，便于检查离线页面读取磁盘但不写入。
        QFile::remove(f.rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"));
        QFile::remove(f.rimeDir + QStringLiteral("/default.custom.yaml"));
        QFile::remove(f.rimeDir + QStringLiteral("/bmzs.txt"));

        SettingsWindow offlineWindow(paths, f.env, true);
        offlineWindow.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        T9_CHECK_EQ(ctx, offlineWindow.currentPageName(), QStringLiteral("status"));
        QPushButton *enableBtn = findButton(&offlineWindow, QStringLiteral("启用 T9 方案"));
        QPushButton *deployBtn = findButton(&offlineWindow, QStringLiteral("重新部署 Rime"));
        QPushButton *reloadBtn = findButton(&offlineWindow, QStringLiteral("重载 fcitx"));
        QPushButton *startFcitxBtn = findButton(&offlineWindow, QStringLiteral("启动 fcitx"));
        QPushButton *onboardBtn = findButton(&offlineWindow, QStringLiteral("启动屏幕键盘（Onboard）"));
        QPushButton *activateRimeBtn = findButton(&offlineWindow, QStringLiteral("切换到 T9（rime）输入法"));
        QPushButton *onboardDefaultBtn = findButton(&offlineWindow, QStringLiteral("设为默认 Onboard 布局"));
        QPushButton *refreshBtn = findButton(&offlineWindow, QStringLiteral("刷新状态"));
        T9_CHECK(ctx, enableBtn && deployBtn && reloadBtn && startFcitxBtn && onboardBtn
                       && activateRimeBtn && onboardDefaultBtn && refreshBtn);
        if (enableBtn && deployBtn && reloadBtn && startFcitxBtn && onboardBtn
            && activateRimeBtn && onboardDefaultBtn && refreshBtn) {
            T9_CHECK(ctx, !enableBtn->isEnabled());
            T9_CHECK(ctx, !deployBtn->isEnabled());
            T9_CHECK(ctx, !reloadBtn->isEnabled());
            T9_CHECK(ctx, !startFcitxBtn->isEnabled());
            T9_CHECK(ctx, !onboardBtn->isEnabled());
            T9_CHECK(ctx, !activateRimeBtn->isEnabled());
            T9_CHECK(ctx, !onboardDefaultBtn->isEnabled());
            T9_CHECK(ctx, refreshBtn->isEnabled());
            T9_CHECK(ctx, hasLabelExact(&offlineWindow, QStringLiteral("未探测（离线模式）")));
            T9_CHECK(ctx, hasLabelContaining(&offlineWindow, QStringLiteral("离线模式：已跳过运行态探测")));

            // 即便直接调用 click()，禁用按钮也不会触发写入或外部命令。
            const int remoteBefore = logLines(f.root + QStringLiteral("/remote.log"));
            const int deployBefore = logLines(f.root + QStringLiteral("/deployer.log"));
            const int gsettingsBefore = logLines(f.root + QStringLiteral("/gsettings.log"));
            enableBtn->click();
            deployBtn->click();
            reloadBtn->click();
            startFcitxBtn->click();
            onboardBtn->click();
            activateRimeBtn->click();
            onboardDefaultBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, !QFileInfo::exists(f.rimeDir + QStringLiteral("/default.custom.yaml")));
            T9_CHECK_EQ(ctx, logLines(f.root + QStringLiteral("/remote.log")), remoteBefore);
            T9_CHECK_EQ(ctx, logLines(f.root + QStringLiteral("/deployer.log")), deployBefore);
            T9_CHECK_EQ(ctx, logLines(f.root + QStringLiteral("/gsettings.log")), gsettingsBefore);
            saveScreenshot(ctx, offlineWindow, shotsDir + QStringLiteral("/offline-status.png"));
        }

        T9_CHECK(ctx, offlineWindow.selectPage(QStringLiteral("t9")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QCheckBox *learningBox = findCheckBox(&offlineWindow, QStringLiteral("选词与改词记忆"));
        QCheckBox *completionBox = findCheckBox(&offlineWindow, QStringLiteral("超四字联想"));
        QPushButton *applyBtn = findButton(&offlineWindow, QStringLiteral("应用设置"));
        QPushButton *resetBtn = findButton(&offlineWindow, QStringLiteral("恢复默认"));
        QPushButton *reloadReadBtn = findButton(&offlineWindow, QStringLiteral("重新读取"));
        T9_CHECK(ctx, learningBox && completionBox && applyBtn && resetBtn && reloadReadBtn);
        if (learningBox && completionBox && applyBtn && resetBtn && reloadReadBtn) {
            T9_CHECK(ctx, !learningBox->isEnabled());
            T9_CHECK(ctx, !completionBox->isEnabled());
            T9_CHECK(ctx, !applyBtn->isEnabled());
            T9_CHECK(ctx, !resetBtn->isEnabled());
            T9_CHECK(ctx, reloadReadBtn->isEnabled());
            T9_CHECK(ctx, learningBox->isChecked());
            T9_CHECK(ctx, !completionBox->isChecked());
            // 禁用态下已选/未选同样必须有可见指示与状态文本。
            T9_CHECK(ctx, hasVisibleStateIndicator(learningBox));
            T9_CHECK(ctx, hasVisibleStateIndicator(completionBox));
            const QString before = readFile(f.rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"));
            applyBtn->click();
            resetBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, readFile(f.rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml")) == before);
            reloadReadBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, hasLabelContaining(&offlineWindow, QStringLiteral("已从磁盘重新读取设置")));
        }

        T9_CHECK(ctx, offlineWindow.selectPage(QStringLiteral("diagnose")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QTreeWidget *tree = offlineWindow.findChild<QTreeWidget *>();
        QPushButton *repairBtn = findButton(&offlineWindow, QStringLiteral("执行所选修复"));
        T9_CHECK(ctx, tree && repairBtn);
        if (tree && repairBtn) {
            T9_CHECK_EQ(ctx, tree->topLevelItemCount(), 4);
            T9_CHECK(ctx, !repairBtn->isEnabled());
            QTreeWidgetItem *actionItem = firstActionItem(tree);
            T9_CHECK(ctx, actionItem != nullptr);
            if (actionItem) {
                tree->setCurrentItem(actionItem);
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                T9_CHECK(ctx, !repairBtn->isEnabled());
                const int onboardBefore = logLines(f.root + QStringLiteral("/onboard.log"));
                repairBtn->click();
                QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
                T9_CHECK_EQ(ctx, logLines(f.root + QStringLiteral("/onboard.log")), onboardBefore);
                T9_CHECK(ctx, hasLabelContaining(&offlineWindow, QStringLiteral("可用修复：")));
            }
            T9_CHECK(ctx, hasLabelContaining(&offlineWindow, QStringLiteral("项检查：错误")));
            // 离线诊断不依赖运行态：启用状态与方案文件由磁盘检查得出。
            QTreeWidgetItem *enabledItem = findTreeItem(tree, QStringLiteral("T9 方案启用状态"));
            T9_CHECK(ctx, enabledItem != nullptr);
            if (enabledItem)
                T9_CHECK_EQ(ctx, enabledItem->text(0), QStringLiteral("警告"));
        }
        offlineWindow.close();
    }

    // ================= 未识别输入法框架（无 PATH / 无系统根） =================
    {
        QProcessEnvironment emptyEnv;
        emptyEnv.insert(QStringLiteral("HOME"), f.root + QStringLiteral("/empty-home"));
        emptyEnv.insert(QStringLiteral("LANG"), QStringLiteral("C.UTF-8"));
        const XdgPaths emptyPaths(emptyEnv);
        SettingsWindow unknownWindow(emptyPaths, emptyEnv, true);
        unknownWindow.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QPushButton *enableBtn = findButton(&unknownWindow, QStringLiteral("启用 T9 方案"));
        QPushButton *onboardBtn = findButton(&unknownWindow, QStringLiteral("启动屏幕键盘（Onboard）"));
        QPushButton *activateRimeBtn = findButton(&unknownWindow, QStringLiteral("切换到 T9（rime）输入法"));
        QPushButton *onboardDefaultBtn = findButton(&unknownWindow, QStringLiteral("设为默认 Onboard 布局"));
        T9_CHECK(ctx, enableBtn && onboardBtn && activateRimeBtn && onboardDefaultBtn);
        if (enableBtn && onboardBtn && activateRimeBtn && onboardDefaultBtn) {
            T9_CHECK(ctx, !enableBtn->isEnabled());
            T9_CHECK(ctx, !onboardBtn->isEnabled());
            T9_CHECK(ctx, !activateRimeBtn->isEnabled());
            T9_CHECK(ctx, !onboardDefaultBtn->isEnabled());
        }
        T9_CHECK(ctx, unknownWindow.selectPage(QStringLiteral("t9")));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QCheckBox *learningBox = findCheckBox(&unknownWindow, QStringLiteral("选词与改词记忆"));
        QPushButton *applyBtn = findButton(&unknownWindow, QStringLiteral("应用设置"));
        T9_CHECK(ctx, learningBox && applyBtn);
        if (learningBox && applyBtn) {
            T9_CHECK(ctx, !learningBox->isEnabled());
            T9_CHECK(ctx, !applyBtn->isEnabled());
            T9_CHECK(ctx, hasVisibleStateIndicator(learningBox));
            T9_CHECK(ctx, hasLabelContaining(&unknownWindow, QStringLiteral("未识别到受支持的输入法框架")));
        }
        unknownWindow.close();
    }

    return finish(ctx, "tst_settings_ui");
}
