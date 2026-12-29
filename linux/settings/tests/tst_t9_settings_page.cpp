// SPDX-License-Identifier: GPL-3.0-or-later
// T9 完整设置页离屏测试：控件双向映射、19 组模糊音、page_size 边界、
// 应用/恢复默认（临时 XDG）、离线只读与未识别框架。
// 需要 QT_QPA_PLATFORM=offscreen（由 CMake/CTest 设置，也可手动指定）。
// 所有写入、外部命令都隔离在 T9_TEST_TMP 下的夹具目录中。
#include "../../tests/test_support.h"

#include <QAbstractButton>
#include <QApplication>
#include <DSwitchButton>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QPoint>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>

#include <DApplication>
#include <DArrowLineDrawer>

#include "settings_store.h"
#include "t9_settings_page.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

using namespace t9;
using namespace t9test;
using Dtk::Widget::DSwitchButton;

namespace {

DSwitchButton *findSwitch(QWidget *root, const QString &text)
{
    const QList<DSwitchButton *> boxes = root->findChildren<DSwitchButton *>();
    for (DSwitchButton *box : boxes) {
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

/// 开关使用 DTK 原生 DSwitchButton：检查可访问状态、可测试属性与开关指示的渲染变化。
bool hasVisibleStateIndicator(DSwitchButton *box)
{
    if (!box || box->width() < 24 || box->height() < 14)
        return false;
    const auto stateFor = [](bool checked) {
        return checked ? QStringLiteral("已开启") : QStringLiteral("已关闭");
    };
    const QString expected = stateFor(box->isChecked());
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
    const QString toggledExpected = stateFor(!original);
    const bool toggledSynced = box->accessibleDescription() == toggledExpected
                               && box->property("t9StateText").toString() == toggledExpected
                               && box->property("t9Checked").toBool() == !original;
    box->setChecked(original);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (first.width() < 16 || first.height() < 16)
        return false;
    const QImage &onImage = original ? first : second;
    const QImage &offImage = original ? second : first;
    const int indicatorDiff = changedPixelsInRect(onImage, offImage, onImage.rect());
    return indicatorDiff >= 20 && box->isChecked() == original && toggledSynced
           && box->accessibleDescription() == expected
           && box->property("t9StateText").toString() == expected;
}

/// DTK 原生开关的键盘可达性：可通过 Tab 焦点定位并获得焦点，且不改变开关状态。
bool hasVisibleFocusIndicator(DSwitchButton *box)
{
    if (!box || !box->isVisible())
        return false;
    if (!(box->focusPolicy() & Qt::TabFocus))
        return false;
    const bool original = box->isChecked();
    QWidget *previousFocus = QApplication::focusWidget();
    if (box->hasFocus())
        box->clearFocus();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    box->setFocus(Qt::TabFocusReason);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const bool gotFocus = box->hasFocus();
    if (previousFocus && previousFocus != box)
        previousFocus->setFocus(Qt::OtherFocusReason);
    else
        box->clearFocus();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return gotFocus && box->isChecked() == original;
}

void pressSpace(DSwitchButton *box)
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

QLabel *findVisibleLabelContaining(QWidget *root, const QString &needle)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (QLabel *label : labels) {
        if (label->isVisible() && label->text().contains(needle))
            return label;
    }
    return nullptr;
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

QString scalarText(const QString &path, const QString &key, bool *found = nullptr)
{
    return SettingsStore::patchScalar(readFile(path), key, found);
}

DSwitchButton *fuzzyBox(QWidget *page, int index)
{
    return page->findChild<DSwitchButton *>(QStringLiteral("t9FuzzyRule%1").arg(index));
}

QString ruleText(int index)
{
    return QString::fromUtf8(t9FuzzyRules().at(index).rule);
}

QString labelText(int index)
{
    return QString::fromUtf8(t9FuzzyRules().at(index).label);
}

struct PageFixture {
    QString root;
    QString sysroot;
    QString bin;
    QString rimeDir;
    QString sharedDir;
    QString customPath;
    QString defaultCustomPath;
    QString bmzsPath;
    QProcessEnvironment env;
};

PageFixture prepareFixture(const QString &name)
{
    PageFixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + QStringLiteral("/sysroot");
    f.bin = f.root + QStringLiteral("/bin");
    f.rimeDir = f.root + QStringLiteral("/xdg-data/fcitx5/rime");
    f.sharedDir = f.sysroot + QStringLiteral("/usr/share/rime-data");
    f.customPath = f.rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml");
    f.defaultCustomPath = f.rimeDir + QStringLiteral("/default.custom.yaml");
    f.bmzsPath = f.rimeDir + QStringLiteral("/bmzs.txt");

    writeFile(f.sysroot + QStringLiteral("/etc/os-release"),
              "PRETTY_NAME=\"Test Linux 25\"\nVERSION_ID=\"25\"\nID=testlinux\n");
    writeFile(f.sharedDir + QStringLiteral("/default.yaml"), "schema_list: []\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/addon/rime.conf"), "[Addon]\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/inputmethod/rime.conf"), "[InputMethod]\n");

    // 所需方案文件（用户目录）：emoji / 颜文字 / 学习 / 编码提示全部就绪。
    writeFile(f.rimeDir + QStringLiteral("/xiaobai_simp.schema.yaml"), "schema:\n  schema_id: xiaobai_simp\n");
    writeFile(f.rimeDir + QStringLiteral("/xiaobai_simp.dict.yaml"), "name: xiaobai_simp\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/t9_code_comment.lua"), "-- fixture\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/xiaobai_learning.lua"), "-- fixture\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/xiaobai_emoji.lua"), "-- fixture\n");
    writeFile(f.rimeDir + QStringLiteral("/lua/xiaobai_kaomoji.lua"), "-- fixture\n");
    writeFile(f.rimeDir + QStringLiteral("/dicts/ywz.dict.yaml"), "name: ywz\n");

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
    writeScript(f.bin + QStringLiteral("/pkexec"), "exit 0\n");

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    return f;
}

Environment makeEnvironment(const PageFixture &f)
{
    Environment e;
    e.osPrettyName = QStringLiteral("Test Linux 25");
    e.osVersionId = QStringLiteral("25");
    e.activeFramework = FcitxFramework::Fcitx5;
    e.qtRuntimeVersion = QStringLiteral("fixture");
    e.dtkVersion = QStringLiteral("fixture");
    e.fcitx5.installed = true;
    e.fcitx5.running = true;
    e.fcitx5.rimeAddonAvailable = true;
    e.fcitx5.binaryPath = f.bin + QStringLiteral("/fcitx5");
    e.fcitx5.remotePath = f.bin + QStringLiteral("/fcitx5-remote");
    e.rime.rimeSharedDataDirs << f.sharedDir;
    e.rime.rimeSharedDefaultFound = true;
    e.rime.librimeFound = true;
    e.rime.librimeVersion = QStringLiteral("fixture");
    e.rime.rimePlugins << QStringLiteral("lua");
    e.rime.rimeDeployerFound = true;
    e.rime.rimeDeployerPath = f.bin + QStringLiteral("/rime_deployer");
    e.sysroot = f.sysroot;
    e.pkexecPath = f.bin + QStringLiteral("/pkexec");
    e.pkexecFound = true;
    return e;
}

/// 断言当前控件值等于默认设置。
bool widgetsAreDefaults(T9SettingsPage &page)
{
    return page.settingsFromWidgets() == T9Settings::defaults();
}

/// 断言所有 19 组模糊音都按预期勾选。
bool fuzzyWidgetsMatch(T9SettingsPage &page, const std::array<bool, kT9FuzzyRuleCount> &expected)
{
    for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
        DSwitchButton *box = fuzzyBox(&page, i);
        if (!box || box->isChecked() != expected.at(static_cast<size_t>(i)))
            return false;
    }
    return true;
}

/// 断言所有 19 组模糊音控件都处于期望的可用状态。
bool fuzzyWidgetsEnabled(T9SettingsPage &page, bool enabled)
{
    for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
        DSwitchButton *box = fuzzyBox(&page, i);
        if (!box || box->isEnabled() != enabled)
            return false;
    }
    return true;
}

/// 与 tst_settings_ui 一致：从已加载的 libQt6Gui 推导 Qt 插件目录。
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
        if (fields.isEmpty())
            continue;
        const QString library = fields.last();
        if (!library.startsWith(QLatin1Char('/')))
            continue;
        const QString plugins = QFileInfo(library).absolutePath() + QLatin1Char('/')
                                + qtMajor + QStringLiteral("/plugins");
        if (QDir(plugins + QStringLiteral("/platforms")).exists()) {
            qputenv("QT_PLUGIN_PATH", plugins.toUtf8());
            qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", (plugins + QStringLiteral("/platforms")).toUtf8());
            return;
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    ensureQtPlatformPluginPath();
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("t9-settings-test"));
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));

    Context ctx;
    PageFixture f = prepareFixture(QStringLiteral("tst_t9_settings_page"));
    const XdgPaths paths(f.env);
    T9_CHECK_EQ(ctx, paths.rimeUserDir(FcitxFramework::Fcitx5), f.rimeDir);
    const Environment env = makeEnvironment(f);

    const QString deployLog = f.root + QStringLiteral("/deployer.log");
    const QString remoteLog = f.root + QStringLiteral("/remote.log");
    const QString fcitxLog = f.root + QStringLiteral("/fcitx5.log");

    // ================= A. 默认状态、控件结构、19 组规则与双向映射 =================
    {
        T9SettingsPage page(paths, false);
        page.resize(900, 2200);
        page.show();
        QStringList messages;
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        // 页内标题精简；内部键名与路径下沉到控件提示，不铺在界面上。
        T9_CHECK(ctx, hasLabelExact(&page, QStringLiteral("T9 设置")));
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("受管键")));
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("用户方案目录：")));
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("所需方案文件")));
        T9_CHECK(ctx, findVisibleLabelContaining(&page, QStringLiteral("离线模式")) == nullptr);
        auto *fileStatusLabel = page.findChild<QLabel *>(QStringLiteral("t9FileStatus"));
        T9_CHECK(ctx, fileStatusLabel && !fileStatusLabel->isVisible());

        // 展开模糊音抽屉并模拟窗口从宽到窄变化后，内容不得被 DDrawer 的居中对齐
        // 推挤出可视区域；两列共 19 个开关都应完整落在抽屉宽度内。
        if (auto *drawer = page.findChild<Dtk::Widget::DArrowLineDrawer *>(QStringLiteral("t9FuzzyDrawer"))) {
            drawer->setAnimationDuration(0);
            page.resize(1000, 2200);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            page.resize(760, 2200);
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
            for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
                DSwitchButton *box = fuzzyBox(&page, i);
                T9_CHECK(ctx, box != nullptr);
                if (!box)
                    continue;
                QWidget *row = box->parentWidget();
                const QPoint topLeft = row->mapTo(drawer, QPoint(0, 0));
                T9_CHECK(ctx, topLeft.x() >= 0);
                T9_CHECK(ctx, topLeft.x() + row->width() <= drawer->width());
            }
            page.resize(900, 2200);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        }

        // 复选框与数值控件。
        DSwitchButton *learning = findSwitch(&page, QStringLiteral("选词与改词记忆"));
        DSwitchButton *combine = findSwitch(&page, QStringLiteral("短语组合"));
        DSwitchButton *spellingHints = findSwitch(&page, QStringLiteral("编码提示"));
        DSwitchButton *completion = findSwitch(&page, QStringLiteral("超四字联想"));
        DSwitchButton *digitCode = findSwitch(&page, QStringLiteral("数字编码提示"));
        DSwitchButton *emoji = findSwitch(&page, QStringLiteral("emoji 联想"));
        DSwitchButton *kaomoji = findSwitch(&page, QStringLiteral("颜文字联想"));
        DSwitchButton *duoyima = findSwitch(&page, QStringLiteral("多一码"));
        DSwitchButton *deploy = findSwitch(&page, QStringLiteral("应用后重新部署 Rime"));
        DSwitchButton *reload = findSwitch(&page, QStringLiteral("应用后重载 fcitx"));
        QSpinBox *pageSize = page.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"));
        QRadioButton *delimiterSeparator = page.findChild<QRadioButton *>(QStringLiteral("t9DelimiterSeparator"));
        QRadioButton *delimiterFilter = page.findChild<QRadioButton *>(QStringLiteral("t9DelimiterFilter"));
        QRadioButton *arrowCursor = page.findChild<QRadioButton *>(QStringLiteral("t9ArrowCursor"));
        QRadioButton *arrowPaging = page.findChild<QRadioButton *>(QStringLiteral("t9ArrowPaging"));
        QPushButton *applyBtn = page.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
        QPushButton *resetBtn = page.findChild<QPushButton *>(QStringLiteral("t9ResetButton"));
        QPushButton *reloadBtn = page.findChild<QPushButton *>(QStringLiteral("t9ReloadButton"));

        T9_CHECK(ctx, learning && combine && spellingHints && completion && digitCode && emoji && kaomoji
                            && duoyima && deploy && reload && pageSize && delimiterSeparator && delimiterFilter
                            && arrowCursor && arrowPaging && applyBtn && resetBtn && reloadBtn);
        // 唯一的 QSpinBox（供外壳/测试按类型查找）。
        T9_CHECK_EQ(ctx, page.findChildren<QSpinBox *>().size(), 1);
        if (!learning || !combine || !spellingHints || !completion || !digitCode || !emoji || !kaomoji
            || !duoyima || !deploy || !reload || !pageSize || !delimiterSeparator || !delimiterFilter
            || !arrowCursor || !arrowPaging || !applyBtn || !resetBtn || !reloadBtn) {
            return finish(ctx, "tst_t9_settings_page");
        }
        T9_CHECK(ctx, learning->toolTip().contains(QStringLiteral("xiaobai/learning")));
        T9_CHECK(ctx, pageSize->toolTip().contains(QStringLiteral("menu/page_size")));
        T9_CHECK(ctx, digitCode->toolTip().contains(QStringLiteral("bmzs.txt")));
        T9_CHECK_EQ(ctx, applyBtn->text(), QStringLiteral("应用设置"));
        T9_CHECK_EQ(ctx, resetBtn->text(), QStringLiteral("恢复默认"));
        T9_CHECK_EQ(ctx, reloadBtn->text(), QStringLiteral("重新读取"));

        // 默认值：与 T9Settings::defaults() 一致。
        T9_CHECK(ctx, learning->isChecked());
        T9_CHECK(ctx, combine->isChecked());
        T9_CHECK(ctx, spellingHints->isChecked());
        T9_CHECK(ctx, !completion->isChecked());
        T9_CHECK(ctx, emoji->isChecked());
        T9_CHECK(ctx, !kaomoji->isChecked());
        T9_CHECK(ctx, !duoyima->isChecked());
        T9_CHECK(ctx, !digitCode->isChecked());
        T9_CHECK_EQ(ctx, pageSize->value(), 9);
        T9_CHECK_EQ(ctx, pageSize->minimum(), 1);
        T9_CHECK_EQ(ctx, pageSize->maximum(), 9);
        T9_CHECK(ctx, delimiterSeparator->isChecked());
        T9_CHECK(ctx, !delimiterFilter->isChecked());
        T9_CHECK(ctx, arrowCursor->isChecked());
        T9_CHECK(ctx, !arrowPaging->isChecked());
        T9_CHECK(ctx, deploy->isChecked());
        T9_CHECK(ctx, reload->isChecked());
        T9_CHECK(ctx, widgetsAreDefaults(page));
        T9_CHECK(ctx, applyBtn->isEnabled());
        T9_CHECK(ctx, resetBtn->isEnabled());
        T9_CHECK(ctx, reloadBtn->isEnabled());
        T9_CHECK_EQ(ctx, messages.size(), 0);

        // 19 组模糊音：逐项存在、文案与规则一致、默认全部关闭。
        int fuzzyFound = 0;
        for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
            DSwitchButton *box = fuzzyBox(&page, i);
            T9_CHECK(ctx, box != nullptr);
            if (!box)
                continue;
            ++fuzzyFound;
            T9_CHECK_EQ(ctx, box->text(), labelText(i));
            T9_CHECK(ctx, !box->isChecked());
            T9_CHECK(ctx, box->toolTip().contains(ruleText(i)));
            T9_CHECK(ctx, box->isEnabled());
        }
        T9_CHECK_EQ(ctx, fuzzyFound, 19);
        T9_CHECK_EQ(ctx, t9FuzzyRules().size(), 19);

        // DSwitchButton：可访问状态、开关指示、状态标签与键盘焦点可见。
        T9_CHECK(ctx, hasVisibleStateIndicator(learning));
        T9_CHECK(ctx, hasVisibleStateIndicator(completion));
        T9_CHECK(ctx, hasVisibleStateIndicator(emoji));
        T9_CHECK(ctx, hasVisibleStateIndicator(kaomoji));
        T9_CHECK(ctx, hasVisibleStateIndicator(duoyima));
        T9_CHECK(ctx, hasVisibleStateIndicator(digitCode));
        T9_CHECK(ctx, hasVisibleStateIndicator(fuzzyBox(&page, 0)));
        T9_CHECK(ctx, hasVisibleStateIndicator(fuzzyBox(&page, 18)));
        T9_CHECK(ctx, hasVisibleFocusIndicator(learning));

        // 键盘空格切换并与状态文本同步。
        pressSpace(completion);
        T9_CHECK(ctx, completion->isChecked());
        T9_CHECK_EQ(ctx, completion->accessibleDescription(), QStringLiteral("已开启"));
        T9_CHECK(ctx, hasVisibleStateIndicator(completion));
        pressSpace(completion);
        T9_CHECK(ctx, !completion->isChecked());
        T9_CHECK_EQ(ctx, completion->accessibleDescription(), QStringLiteral("已关闭"));

        // 双向映射：控件 → 设置。
        learning->setChecked(false);
        combine->setChecked(false);
        spellingHints->setChecked(false);
        completion->setChecked(true);
        emoji->setChecked(false);
        kaomoji->setChecked(true);
        duoyima->setChecked(true);
        digitCode->setChecked(true);
        pageSize->setValue(5);
        delimiterFilter->setChecked(true);
        arrowPaging->setChecked(true);
        T9_CHECK(ctx, !delimiterSeparator->isChecked());
        T9_CHECK(ctx, !arrowCursor->isChecked());
        const int selectedRules[] = {0, 4, 10, 18};
        for (int index : selectedRules)
            fuzzyBox(&page, index)->setChecked(true);

        T9Settings edited = page.settingsFromWidgets();
        T9_CHECK(ctx, !edited.learning);
        T9_CHECK(ctx, !edited.combine);
        T9_CHECK(ctx, !edited.spellingHints);
        T9_CHECK(ctx, edited.completion);
        T9_CHECK(ctx, !edited.emoji);
        T9_CHECK(ctx, edited.kaomoji);
        T9_CHECK(ctx, edited.duoyima);
        T9_CHECK(ctx, edited.digitCode);
        T9_CHECK_EQ(ctx, edited.pageSize, 5);
        T9_CHECK(ctx, edited.delimiter == T9DelimiterMode::Filter);
        T9_CHECK(ctx, edited.arrow == T9ArrowMode::Paging);
        for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
            const bool want = i == 0 || i == 4 || i == 10 || i == 18;
            T9_CHECK_EQ(ctx, edited.fuzzy.at(static_cast<size_t>(i)), want);
        }

        // 设置 → 控件：refresh() 从磁盘重新读取（当前磁盘仍为默认值）并重置控件，不产生操作消息。
        const int before = messages.size();
        page.refresh();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        T9_CHECK(ctx, widgetsAreDefaults(page));
        T9_CHECK(ctx, learning->isChecked());
        T9_CHECK(ctx, completion->isChecked() == false);
        T9_CHECK_EQ(ctx, pageSize->value(), 9);
        T9_CHECK(ctx, delimiterSeparator->isChecked());
        T9_CHECK(ctx, arrowCursor->isChecked());
        T9_CHECK(ctx, fuzzyWidgetsMatch(page, T9Settings::defaults().fuzzy));
        T9_CHECK_EQ(ctx, messages.size(), before);

        // 磁盘上没有受管文件：读取不写文件、不执行外部命令。
        T9_CHECK(ctx, !QFile::exists(f.customPath));
        T9_CHECK(ctx, !QFile::exists(f.defaultCustomPath));
        T9_CHECK(ctx, !QFile::exists(f.bmzsPath));
        T9_CHECK(ctx, !QFile::exists(deployLog));
        T9_CHECK(ctx, !QFile::exists(remoteLog));
        page.close();
    }

    // ================= B. 应用设置（临时 XDG）、保留用户键、回显与 19 组模糊音写入 =================
    {
        // 预置用户自有键：应用后必须原样保留。
        writeFile(f.customPath, "patch:\n  simplifier/opencc_config: t2s.json\n");
        writeFile(f.defaultCustomPath, "patch:\n  schema_list:\n    - schema: xiaobai_simp\n");

        T9SettingsPage page(paths, false);
        page.resize(900, 2200);
        page.show();
        QStringList messages;
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, messages.isEmpty());

        DSwitchButton *learning = findSwitch(&page, QStringLiteral("选词与改词记忆"));
        DSwitchButton *combine = findSwitch(&page, QStringLiteral("短语组合"));
        DSwitchButton *spellingHints = findSwitch(&page, QStringLiteral("编码提示"));
        DSwitchButton *completion = findSwitch(&page, QStringLiteral("超四字联想"));
        DSwitchButton *digitCode = findSwitch(&page, QStringLiteral("数字编码提示"));
        DSwitchButton *emoji = findSwitch(&page, QStringLiteral("emoji 联想"));
        DSwitchButton *kaomoji = findSwitch(&page, QStringLiteral("颜文字联想"));
        DSwitchButton *duoyima = findSwitch(&page, QStringLiteral("多一码"));
        DSwitchButton *deploy = findSwitch(&page, QStringLiteral("应用后重新部署 Rime"));
        DSwitchButton *reload = findSwitch(&page, QStringLiteral("应用后重载 fcitx"));
        QSpinBox *pageSize = page.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"));
        QRadioButton *delimiterFilter = page.findChild<QRadioButton *>(QStringLiteral("t9DelimiterFilter"));
        QRadioButton *delimiterSeparator = page.findChild<QRadioButton *>(QStringLiteral("t9DelimiterSeparator"));
        QRadioButton *arrowCursor = page.findChild<QRadioButton *>(QStringLiteral("t9ArrowCursor"));
        QRadioButton *arrowPaging = page.findChild<QRadioButton *>(QStringLiteral("t9ArrowPaging"));
        QPushButton *applyBtn = page.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
        QPushButton *resetBtn = page.findChild<QPushButton *>(QStringLiteral("t9ResetButton"));
        QPushButton *reloadBtn = page.findChild<QPushButton *>(QStringLiteral("t9ReloadButton"));
        T9_CHECK(ctx, learning && combine && spellingHints && completion && digitCode && emoji && kaomoji
                            && duoyima && deploy && reload && pageSize && delimiterFilter && delimiterSeparator
                            && arrowCursor && arrowPaging && applyBtn && resetBtn && reloadBtn);
        if (!learning || !combine || !spellingHints || !completion || !digitCode || !emoji || !kaomoji
            || !duoyima || !deploy || !reload || !pageSize || !delimiterFilter || !delimiterSeparator
            || !arrowCursor || !arrowPaging || !applyBtn || !resetBtn || !reloadBtn) {
            return finish(ctx, "tst_t9_settings_page");
        }

        learning->setChecked(false);
        combine->setChecked(false);
        spellingHints->setChecked(false);
        completion->setChecked(true);
        emoji->setChecked(false);
        kaomoji->setChecked(true);
        duoyima->setChecked(true);
        digitCode->setChecked(true);
        pageSize->setValue(5);
        delimiterFilter->setChecked(true);
        arrowPaging->setChecked(true);
        const int selectedRules[] = {0, 4, 10, 18};
        for (int index : selectedRules)
            fuzzyBox(&page, index)->setChecked(true);
        const T9Settings expected = page.settingsFromWidgets();

        const int deployBefore = logLines(deployLog);
        applyBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        // 应用反馈：先提示正在写入，再展示成功结果（不静默）。
        T9_CHECK(ctx, messages.size() >= 2);
        T9_CHECK(ctx, messages.first().startsWith(QStringLiteral("ok:")));
        T9_CHECK(ctx, messages.first().contains(QStringLiteral("正在写入 T9 设置")));
        T9_CHECK(ctx, messages.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK(ctx, messages.last().contains(QStringLiteral("设置已保存")));
        QLabel *resultLabel = findVisibleLabelContaining(&page, QStringLiteral("成功：应用设置"));
        T9_CHECK(ctx, resultLabel != nullptr);

        // 部署与重载按勾选项执行（只调用夹具假命令）。
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBefore + 1);
        T9_CHECK(ctx, logText(deployLog).contains(QStringLiteral("--build")));
        T9_CHECK(ctx, logText(remoteLog).contains(QStringLiteral("-r")));

        // 写入文件内容：仅用户 XDG 下的受管文件。
        bool found = false;
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("xiaobai/learning"), &found),
                    QStringLiteral("false"));
        T9_CHECK(ctx, found);
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("xiaobai/combine")), QStringLiteral("false"));
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("translator/spelling_hints")), QStringLiteral("0"));
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("custom_phrase/enable_completion")),
                    QStringLiteral("true"));
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("xiaobai/emoji")), QStringLiteral("false"));
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("xiaobai/kaomoji")), QStringLiteral("true"));
        found = false;
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("speller/delimiter"), &found), QString());
        T9_CHECK(ctx, found);
        T9_CHECK_EQ(ctx, scalarText(f.defaultCustomPath, QStringLiteral("menu/page_size"), &found),
                    QStringLiteral("5"));
        T9_CHECK(ctx, found);
        T9_CHECK_EQ(ctx, readFile(f.bmzsPath), QByteArrayLiteral("1\n"));
        // 用户自有键原样保留。
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("simplifier/opencc_config")),
                    QStringLiteral("t2s.json"));
        T9_CHECK(ctx, readFile(f.defaultCustomPath).contains("xiaobai_simp"));
        // 启用规则的写入与筛选模式 xform、翻页绑定。
        const QByteArray schemaContent = readFile(f.customPath);
        T9_CHECK(ctx, schemaContent.contains(ruleText(0).toUtf8()));
        T9_CHECK(ctx, schemaContent.contains(ruleText(4).toUtf8()));
        T9_CHECK(ctx, schemaContent.contains(ruleText(10).toUtf8()));
        T9_CHECK(ctx, schemaContent.contains(ruleText(18).toUtf8()));
        T9_CHECK(ctx, !schemaContent.contains(ruleText(1).toUtf8()));
        T9_CHECK(ctx, schemaContent.contains("xform/^;/7/"));
        T9_CHECK(ctx, schemaContent.contains("{accept: Left, send: Page_Up, when: has_menu}"));
        T9_CHECK(ctx, schemaContent.contains("{accept: Right, send: Page_Down, when: has_menu}"));
        T9_CHECK(ctx, !schemaContent.contains("{accept: Left, send: Left, when: has_menu}"));
        // 其它用户方案文件未被改动。
        T9_CHECK_EQ(ctx, readFile(f.rimeDir + QStringLiteral("/xiaobai_simp.schema.yaml")),
                    QByteArrayLiteral("schema:\n  schema_id: xiaobai_simp\n"));
        T9_CHECK_EQ(ctx, readFile(f.sharedDir + QStringLiteral("/default.yaml")),
                    QByteArrayLiteral("schema_list: []\n"));

        // 应用后页面回读磁盘，控件与设置保持一致。
        T9_CHECK(ctx, page.settingsFromWidgets() == expected);
        T9_CHECK(ctx, !learning->isChecked());
        T9_CHECK(ctx, completion->isChecked());
        T9_CHECK(ctx, digitCode->isChecked());
        T9_CHECK_EQ(ctx, pageSize->value(), 5);
        T9_CHECK(ctx, delimiterFilter->isChecked());
        T9_CHECK(ctx, arrowPaging->isChecked());
        T9_CHECK(ctx, fuzzyWidgetsMatch(page, expected.fuzzy));
        page.close();

        // 新实例读取磁盘 → 控件回显（设置 → 控件双向映射）。
        T9SettingsPage page2(paths, false);
        page2.resize(900, 2200);
        page2.show();
        QStringList messages2;
        page2.onMessage = [&](const QString &text, bool ok) {
            messages2 << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page2.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, messages2.isEmpty());
        T9_CHECK(ctx, page2.settingsFromWidgets() == expected);
        DSwitchButton *learning2 = findSwitch(&page2, QStringLiteral("选词与改词记忆"));
        DSwitchButton *completion2 = findSwitch(&page2, QStringLiteral("超四字联想"));
        DSwitchButton *digitCode2 = findSwitch(&page2, QStringLiteral("数字编码提示"));
        DSwitchButton *kaomoji2 = findSwitch(&page2, QStringLiteral("颜文字联想"));
        QSpinBox *pageSize2 = page2.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"));
        QRadioButton *filter2 = page2.findChild<QRadioButton *>(QStringLiteral("t9DelimiterFilter"));
        QRadioButton *paging2 = page2.findChild<QRadioButton *>(QStringLiteral("t9ArrowPaging"));
        T9_CHECK(ctx, learning2 && completion2 && digitCode2 && kaomoji2 && pageSize2 && filter2 && paging2);
        if (!learning2 || !completion2 || !digitCode2 || !kaomoji2 || !pageSize2 || !filter2 || !paging2) {
            return finish(ctx, "tst_t9_settings_page");
        }
        T9_CHECK(ctx, !learning2->isChecked());
        T9_CHECK(ctx, completion2->isChecked());
        T9_CHECK(ctx, digitCode2->isChecked());
        T9_CHECK(ctx, kaomoji2->isChecked());
        T9_CHECK_EQ(ctx, pageSize2->value(), 5);
        T9_CHECK(ctx, filter2->isChecked());
        T9_CHECK(ctx, paging2->isChecked());
        T9_CHECK(ctx, fuzzyWidgetsMatch(page2, expected.fuzzy));

        // 19 组模糊音逐项切换：仅影响对应 fuzzy[i]。
        for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
            DSwitchButton *box = fuzzyBox(&page2, i);
            if (!box) {
                T9_CHECK(ctx, false);
                continue;
            }
            const bool before = box->isChecked();
            T9_CHECK_EQ(ctx, before, expected.fuzzy.at(static_cast<size_t>(i)));
            box->setChecked(!before);
            const T9Settings flipped = page2.settingsFromWidgets();
            bool othersUnchanged = true;
            for (int j = 0; j < kT9FuzzyRuleCount; ++j) {
                const bool want = j == i ? !before : expected.fuzzy.at(static_cast<size_t>(j));
                if (flipped.fuzzy.at(static_cast<size_t>(j)) != want)
                    othersUnchanged = false;
            }
            T9_CHECK(ctx, othersUnchanged);
            box->setChecked(before);
        }
        T9_CHECK(ctx, page2.settingsFromWidgets() == expected);

        // 全部 19 组开启 → 写入后每条规则均出现在 speller/algebra 中。
        QPushButton *applyBtn2 = page2.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
        QPushButton *resetBtn2 = page2.findChild<QPushButton *>(QStringLiteral("t9ResetButton"));
        QPushButton *reloadBtn2 = page2.findChild<QPushButton *>(QStringLiteral("t9ReloadButton"));
        T9_CHECK(ctx, applyBtn2 && resetBtn2 && reloadBtn2);
        if (!applyBtn2 || !resetBtn2 || !reloadBtn2)
            return finish(ctx, "tst_t9_settings_page");
        for (int i = 0; i < kT9FuzzyRuleCount; ++i)
            fuzzyBox(&page2, i)->setChecked(true);
        applyBtn2->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, !messages2.isEmpty() && messages2.last().startsWith(QStringLiteral("ok:成功：")));
        {
            std::array<bool, kT9FuzzyRuleCount> allOnExpected{};
            allOnExpected.fill(true);
            T9_CHECK(ctx, fuzzyWidgetsMatch(page2, allOnExpected));
            T9_CHECK(ctx, page2.settingsFromWidgets().fuzzy == allOnExpected);
            const QByteArray allOn = readFile(f.customPath);
            int present = 0;
            for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
                if (allOn.contains(ruleText(i).toUtf8()))
                    ++present;
            }
            T9_CHECK_EQ(ctx, present, 19);
            for (int i = 0; i < kT9FuzzyRuleCount; ++i)
                T9_CHECK(ctx, fuzzyBox(&page2, i)->isChecked());
        }

        // 全部 19 组关闭 → 写入后不再包含任何模糊音规则。
        for (int i = 0; i < kT9FuzzyRuleCount; ++i)
            fuzzyBox(&page2, i)->setChecked(false);
        applyBtn2->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, !messages2.isEmpty() && messages2.last().startsWith(QStringLiteral("ok:成功：")));
        {
            const QByteArray allOff = readFile(f.customPath);
            for (int i = 0; i < kT9FuzzyRuleCount; ++i)
                T9_CHECK(ctx, !allOff.contains(ruleText(i).toUtf8()));
            T9_CHECK(ctx, fuzzyWidgetsMatch(page2, T9Settings::defaults().fuzzy));
        }

        // page_size 边界：1..9，越界由控件夹紧，写入值同步。
        pageSize2->setValue(42);
        T9_CHECK_EQ(ctx, pageSize2->value(), 9);
        T9_CHECK_EQ(ctx, page2.settingsFromWidgets().pageSize, 9);
        pageSize2->setValue(0);
        T9_CHECK_EQ(ctx, pageSize2->value(), 1);
        T9_CHECK_EQ(ctx, page2.settingsFromWidgets().pageSize, 1);
        pageSize2->setValue(-3);
        T9_CHECK_EQ(ctx, pageSize2->value(), 1);
        pageSize2->setValue(1);
        applyBtn2->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, !messages2.isEmpty() && messages2.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK_EQ(ctx, scalarText(f.defaultCustomPath, QStringLiteral("menu/page_size")),
                    QStringLiteral("1"));
        pageSize2->setValue(9);
        applyBtn2->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, !messages2.isEmpty() && messages2.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK_EQ(ctx, scalarText(f.defaultCustomPath, QStringLiteral("menu/page_size")),
                    QStringLiteral("9"));
        // page_size 只写 default.custom.yaml，用户 schema_list 键保留。
        T9_CHECK(ctx, readFile(f.defaultCustomPath).contains("xiaobai_simp"));

        // ================= C. 恢复默认（保留用户自有键，移除受管键） =================
        // 先在磁盘上制造非默认状态（在线页写入），同时保留用户键。
        {
            DSwitchButton *completion3 = findSwitch(&page2, QStringLiteral("超四字联想"));
            DSwitchButton *digitCode3 = findSwitch(&page2, QStringLiteral("数字编码提示"));
            DSwitchButton *emoji3 = findSwitch(&page2, QStringLiteral("emoji 联想"));
            DSwitchButton *duoyima3 = findSwitch(&page2, QStringLiteral("多一码"));
            QRadioButton *filter3 = page2.findChild<QRadioButton *>(QStringLiteral("t9DelimiterFilter"));
            QRadioButton *paging3 = page2.findChild<QRadioButton *>(QStringLiteral("t9ArrowPaging"));
            T9_CHECK(ctx, completion3 && digitCode3 && emoji3 && duoyima3 && filter3 && paging3);
            if (!completion3 || !digitCode3 || !emoji3 || !duoyima3 || !filter3 || !paging3)
                return finish(ctx, "tst_t9_settings_page");
            completion3->setChecked(true);
            digitCode3->setChecked(true);
            emoji3->setChecked(false);
            duoyima3->setChecked(true);
            pageSize2->setValue(4);
            filter3->setChecked(true);
            paging3->setChecked(true);
            fuzzyBox(&page2, 3)->setChecked(true);
            applyBtn2->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, !messages2.isEmpty() && messages2.last().startsWith(QStringLiteral("ok:成功：")));
            T9_CHECK(ctx, page2.settingsFromWidgets() != T9Settings::defaults());
        }

        const int deployBeforeReset = logLines(deployLog);
        resetBtn2->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, messages2.size() >= 2);
        T9_CHECK(ctx, messages2.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK(ctx, messages2.last().contains(QStringLiteral("已移除 T9 受管设置")));
        T9_CHECK(ctx, findVisibleLabelContaining(&page2, QStringLiteral("成功：")) != nullptr);
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeReset + 1);
        T9_CHECK(ctx, logText(deployLog).contains(QStringLiteral("--build")));

        // 受管键全部移除，用户自有键保留，bmzs.txt 删除。
        for (const QString &key : {QStringLiteral("xiaobai/learning"), QStringLiteral("xiaobai/combine"),
                                   QStringLiteral("translator/spelling_hints"),
                                   QStringLiteral("custom_phrase/enable_completion"),
                                   QStringLiteral("xiaobai/emoji"), QStringLiteral("xiaobai/kaomoji"),
                                   QStringLiteral("speller/delimiter"), QStringLiteral("speller/algebra"),
                                   QStringLiteral("key_binder/bindings")}) {
            bool keyFound = true;
            scalarText(f.customPath, key, &keyFound);
            T9_CHECK(ctx, !keyFound);
        }
        bool pageSizeFound = true;
        scalarText(f.defaultCustomPath, QStringLiteral("menu/page_size"), &pageSizeFound);
        T9_CHECK(ctx, !pageSizeFound);
        T9_CHECK(ctx, !QFile::exists(f.bmzsPath));
        T9_CHECK(ctx, scalarText(f.customPath, QStringLiteral("simplifier/opencc_config"))
                        == QStringLiteral("t2s.json"));
        T9_CHECK(ctx, readFile(f.defaultCustomPath).contains("xiaobai_simp"));
        // 控件恢复默认。
        T9_CHECK(ctx, widgetsAreDefaults(page2));
        T9_CHECK(ctx, fuzzyWidgetsMatch(page2, T9Settings::defaults().fuzzy));
        T9_CHECK_EQ(ctx, pageSize2->value(), 9);

        // 已是默认时再次恢复默认：成功提示且不再部署/重载。
        const int deployBeforeNoop = logLines(deployLog);
        const int remoteBeforeNoop = logLines(remoteLog);
        resetBtn2->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, messages2.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK(ctx, messages2.last().contains(QStringLiteral("已是默认值")));
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeNoop);
        T9_CHECK_EQ(ctx, logLines(remoteLog), remoteBeforeNoop);
        page2.close();
    }

    // ================= D. 离线模式：只读、禁用写入与外部命令 =================
    {
        // 先在线写入一份非默认配置（临时 XDG），供离线页读取回显。
        writeFile(f.customPath, "patch:\n  simplifier/opencc_config: t2s.json\n");
        writeFile(f.defaultCustomPath, "patch:\n  schema_list:\n    - schema: xiaobai_simp\n");
        {
            T9SettingsPage online(paths, false);
            online.resize(900, 2200);
            online.show();
            online.setEnvironment(env);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            DSwitchButton *learning = findSwitch(&online, QStringLiteral("选词与改词记忆"));
            DSwitchButton *completion = findSwitch(&online, QStringLiteral("超四字联想"));
            DSwitchButton *digitCode = findSwitch(&online, QStringLiteral("数字编码提示"));
            QSpinBox *pageSize = online.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"));
            QPushButton *applyBtn = online.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
            T9_CHECK(ctx, learning && completion && digitCode && pageSize && applyBtn);
            if (!learning || !completion || !digitCode || !pageSize || !applyBtn)
                return finish(ctx, "tst_t9_settings_page");
            learning->setChecked(false);
            completion->setChecked(true);
            digitCode->setChecked(true);
            pageSize->setValue(4);
            applyBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            online.close();
        }

        T9SettingsPage offlinePage(paths, true);
        offlinePage.resize(900, 2200);
        offlinePage.show();
        QStringList messages;
        int envChanged = 0;
        offlinePage.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        offlinePage.onEnvironmentChanged = [&]() { ++envChanged; };
        offlinePage.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        // 离线仍显示磁盘配置。
        DSwitchButton *learning = findSwitch(&offlinePage, QStringLiteral("选词与改词记忆"));
        DSwitchButton *completion = findSwitch(&offlinePage, QStringLiteral("超四字联想"));
        DSwitchButton *digitCode = findSwitch(&offlinePage, QStringLiteral("数字编码提示"));
        QSpinBox *pageSize = offlinePage.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"));
        QPushButton *applyBtn = offlinePage.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
        QPushButton *resetBtn = offlinePage.findChild<QPushButton *>(QStringLiteral("t9ResetButton"));
        QPushButton *reloadBtn = offlinePage.findChild<QPushButton *>(QStringLiteral("t9ReloadButton"));
        T9_CHECK(ctx, learning && completion && digitCode && pageSize && applyBtn && resetBtn && reloadBtn);
        if (!learning || !completion || !digitCode || !pageSize || !applyBtn || !resetBtn || !reloadBtn)
            return finish(ctx, "tst_t9_settings_page");
        T9_CHECK(ctx, !learning->isChecked());
        T9_CHECK(ctx, completion->isChecked());
        T9_CHECK(ctx, digitCode->isChecked());
        T9_CHECK_EQ(ctx, pageSize->value(), 4);

        // 离线状态由外壳状态栏提示；页内不再铺离线说明，写入与外部命令入口全部禁用。
        T9_CHECK(ctx, findVisibleLabelContaining(&offlinePage, QStringLiteral("离线模式")) == nullptr);
        T9_CHECK(ctx, applyBtn->toolTip().isEmpty() || !applyBtn->isEnabled());
        T9_CHECK(ctx, !applyBtn->isEnabled());
        T9_CHECK(ctx, !resetBtn->isEnabled());
        T9_CHECK(ctx, reloadBtn->isEnabled());
        T9_CHECK(ctx, !learning->isEnabled());
        T9_CHECK(ctx, offlinePage.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"))->isEnabled()
                        == false);
        for (const char *name : {"t9DelimiterSeparator", "t9DelimiterFilter", "t9ArrowCursor", "t9ArrowPaging"}) {
            QRadioButton *radio = offlinePage.findChild<QRadioButton *>(QString::fromLatin1(name));
            T9_CHECK(ctx, radio != nullptr && !radio->isEnabled());
        }
        T9_CHECK(ctx, fuzzyWidgetsEnabled(offlinePage, false));
        T9_CHECK(ctx, !findSwitch(&offlinePage, QStringLiteral("多一码"))->isEnabled());
        T9_CHECK(ctx, !findSwitch(&offlinePage, QStringLiteral("应用后重新部署 Rime"))
                            ->isEnabled());
        T9_CHECK(ctx, !findSwitch(&offlinePage, QStringLiteral("应用后重载 fcitx"))
                            ->isEnabled());
        T9_CHECK(ctx, offlinePage.findChild<DSwitchButton *>(QStringLiteral("t9FuzzyRule0"))->isEnabled() == false);

        // 离线点击应用/恢复默认：无效果、无消息、无外部命令、文件不变。
        const QByteArray customBefore = readFile(f.customPath);
        const QByteArray defaultBefore = readFile(f.defaultCustomPath);
        const QByteArray bmzsBefore = readFile(f.bmzsPath);
        const int deployBeforeOffline = logLines(deployLog);
        const int remoteBeforeOffline = logLines(remoteLog);
        const int fcitxBeforeOffline = logLines(fcitxLog);
        applyBtn->click();
        resetBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        T9_CHECK_EQ(ctx, messages.size(), 0);
        T9_CHECK_EQ(ctx, envChanged, 0);
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeOffline);
        T9_CHECK_EQ(ctx, logLines(remoteLog), remoteBeforeOffline);
        T9_CHECK_EQ(ctx, logLines(fcitxLog), fcitxBeforeOffline);
        T9_CHECK_EQ(ctx, readFile(f.customPath), customBefore);
        T9_CHECK_EQ(ctx, readFile(f.defaultCustomPath), defaultBefore);
        T9_CHECK_EQ(ctx, readFile(f.bmzsPath), bmzsBefore);

        // 重新读取在离线可用：仅重读磁盘，不触发外部命令与环境刷新。
        reloadBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK(ctx, messages.size() >= 2);
        T9_CHECK(ctx, messages.first().contains(QStringLiteral("正在重新读取设置")));
        T9_CHECK(ctx, messages.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK(ctx, messages.last().contains(QStringLiteral("已从磁盘重新读取设置")));
        T9_CHECK(ctx, findVisibleLabelContaining(&offlinePage, QStringLiteral("成功：已从磁盘重新读取设置。"))
                            != nullptr);
        T9_CHECK_EQ(ctx, envChanged, 0);
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeOffline);
        T9_CHECK_EQ(ctx, logLines(remoteLog), remoteBeforeOffline);
        T9_CHECK(ctx, !learning->isChecked() && completion->isChecked() && digitCode->isChecked());
        T9_CHECK_EQ(ctx, pageSize->value(), 4);

        // 再次注入环境也不执行外部命令。
        offlinePage.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        T9_CHECK_EQ(ctx, envChanged, 0);
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeOffline);
        T9_CHECK_EQ(ctx, logLines(remoteLog), remoteBeforeOffline);
        offlinePage.close();
    }

    // ================= E. 未识别输入法框架：禁用写入，仅可重新读取 =================
    {
        Environment unknown = makeEnvironment(f);
        unknown.activeFramework = FcitxFramework::Unknown;

        T9SettingsPage page(paths, false);
        page.resize(900, 2200);
        page.show();
        QStringList messages;
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.setEnvironment(unknown);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        DSwitchButton *learning = findSwitch(&page, QStringLiteral("选词与改词记忆"));
        QPushButton *applyBtn = page.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
        QPushButton *resetBtn = page.findChild<QPushButton *>(QStringLiteral("t9ResetButton"));
        QPushButton *reloadBtn = page.findChild<QPushButton *>(QStringLiteral("t9ReloadButton"));
        T9_CHECK(ctx, learning && applyBtn && resetBtn && reloadBtn);
        if (!learning || !applyBtn || !resetBtn || !reloadBtn)
            return finish(ctx, "tst_t9_settings_page");
        T9_CHECK(ctx, !learning->isEnabled());
        T9_CHECK(ctx, !applyBtn->isEnabled());
        T9_CHECK(ctx, !resetBtn->isEnabled());
        T9_CHECK(ctx, reloadBtn->isEnabled());
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("未识别输入法框架")));
        T9_CHECK(ctx, findVisibleLabelContaining(&page, QStringLiteral("请安装并启用 fcitx5-rime")) != nullptr);
        T9_CHECK(ctx, !hasLabelContaining(&page, QStringLiteral("用户方案目录：")));
        T9_CHECK(ctx, widgetsAreDefaults(page));
        T9_CHECK(ctx, fuzzyWidgetsEnabled(page, false));
        T9_CHECK(ctx, page.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"))->isEnabled() == false);

        const QByteArray customBefore = readFile(f.customPath);
        const int deployBeforeUnknown = logLines(deployLog);
        applyBtn->click();
        resetBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        T9_CHECK_EQ(ctx, messages.size(), 0);
        T9_CHECK_EQ(ctx, readFile(f.customPath), customBefore);
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeUnknown);

        // 离线 + 未识别框架：仍可重新读取（只读）。
        T9SettingsPage offlineUnknown(paths, true);
        offlineUnknown.resize(900, 2200);
        offlineUnknown.show();
        QStringList messages2;
        offlineUnknown.onMessage = [&](const QString &text, bool ok) {
            messages2 << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        offlineUnknown.setEnvironment(unknown);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QPushButton *reloadBtn2 = offlineUnknown.findChild<QPushButton *>(QStringLiteral("t9ReloadButton"));
        T9_CHECK(ctx, reloadBtn2 && reloadBtn2->isEnabled());
        T9_CHECK(ctx, findVisibleLabelContaining(&offlineUnknown, QStringLiteral("离线模式")) == nullptr);
        if (reloadBtn2) {
            reloadBtn2->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            // F-C11：未识别框架下按真实重载结果提示失败，不无条件报成功。
            T9_CHECK(ctx, !messages2.isEmpty()
                            && messages2.last().startsWith(QStringLiteral("fail:失败：")));
            T9_CHECK(ctx, messages2.last().contains(QStringLiteral("读取设置失败")));
        }
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeUnknown);
        page.close();
        offlineUnknown.close();
    }

    // ================= F. 应用失败展示错误（不静默） =================
    {
        // 让假 rime_deployer 失败：写入本身成功，但部署失败必须明确展示。
        writeScript(f.bin + QStringLiteral("/rime_deployer"),
                    QStringLiteral("echo \"$*\" >> %1\n"
                                   "echo \"deploy boom\" >&2\n"
                                   "exit 1\n")
                        .arg(shellQuote(deployLog))
                        .toUtf8());

        T9SettingsPage page(paths, false);
        page.resize(900, 2200);
        page.show();
        QStringList messages;
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        DSwitchButton *completion = findSwitch(&page, QStringLiteral("超四字联想"));
        QPushButton *applyBtn = page.findChild<QPushButton *>(QStringLiteral("t9ApplyButton"));
        T9_CHECK(ctx, completion && applyBtn);
        if (!completion || !applyBtn)
            return finish(ctx, "tst_t9_settings_page");
        T9_CHECK(ctx, completion->isChecked()); // 磁盘上已为开启
        completion->setChecked(false);
        applyBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        T9_CHECK(ctx, messages.size() >= 2);
        T9_CHECK(ctx, messages.last().startsWith(QStringLiteral("fail:失败：")));
        T9_CHECK(ctx, messages.last().contains(QStringLiteral("Rime 部署失败")));
        QLabel *resultLabel = findVisibleLabelContaining(&page, QStringLiteral("失败："));
        T9_CHECK(ctx, resultLabel != nullptr);
        T9_CHECK(ctx, hasLabelContaining(&page, QStringLiteral("deploy boom")));
        // 写入已落盘（事务已提交），页面回读磁盘状态。
        T9_CHECK_EQ(ctx, scalarText(f.customPath, QStringLiteral("custom_phrase/enable_completion")),
                    QStringLiteral("false"));
        T9_CHECK(ctx, !completion->isChecked());
        // 页面回读磁盘上已有的非默认状态（D 段写入），不能被失败的操作重置。
        T9_CHECK(ctx, !findSwitch(&page, QStringLiteral("选词与改词记忆"))->isChecked());
        T9_CHECK(ctx, findSwitch(&page, QStringLiteral("数字编码提示"))->isChecked());
        QSpinBox *pageSize = page.findChild<QSpinBox *>(QStringLiteral("t9PageSizeSpin"));
        T9_CHECK(ctx, pageSize && pageSize->value() == 4);
        // 失败后仍可继续操作（按钮未被永久禁用）。
        T9_CHECK(ctx, applyBtn->isEnabled());
        page.close();

        // 恢复假 deployer，避免影响后续（当前为最后一段）。
        writeScript(f.bin + QStringLiteral("/rime_deployer"),
                    QStringLiteral("echo \"$*\" >> %1\nexit 0\n").arg(shellQuote(deployLog)).toUtf8());
    }

    // ================= G. 回归：key_binder/bindings 写盘后能回读（librime 1.4.0 退化表不误判） =================
    {
        // 按 captain 书面裁决（.tmp/uos-control-center-audit/captain-ruling-fc03.md），
        // 默认空版本对应 librime <1.5 的退化全量表：主键区 1–9 映射为
        // `{accept: N, send: KP_N, when: always}`（仅选择候选，不进入 speller 编码）、
        // 0 为 send: 0，不含 send_sequence；1.5+ 才使用 send_sequence。此前 parseBindingMap 会把单字段
        // 映射项判为非映射，导致每次 load() 误报“与 T9 模板不一致”并强制回光标模式。
        const XdgPaths gPaths(f.env);
        SettingsStore gStore(gPaths, FcitxFramework::Fcitx5);
        T9Settings gExpected = T9Settings::defaults();
        gExpected.arrow = T9ArrowMode::Paging;
        const SettingsApplyResult gApplied = gStore.apply(gExpected, QStringLiteral("t9-test"));
        T9_CHECK(ctx, gApplied.ok);
        const QByteArray gContent = readFile(f.customPath);
        T9_CHECK(ctx, gContent.contains("{accept: Left, send: Page_Up, when: has_menu}"));
        T9_CHECK(ctx, gContent.contains("{accept: Right, send: Page_Down, when: has_menu}"));
        T9_CHECK(ctx, gContent.contains("{accept: 1, send: KP_1, when: always}"));
        T9_CHECK(ctx, gContent.contains("{accept: 9, send: KP_9, when: always}"));
        T9_CHECK(ctx, gContent.contains("{accept: 0, send: 0, when: always}"));
        T9_CHECK(ctx, gContent.contains("{accept: Shift+KP_1, send: 1, when: always}"));
        T9_CHECK(ctx, gContent.contains("{accept: KP_End, send: 1, when: always}"));
        T9_CHECK(ctx, gContent.contains("{accept: Shift+KP_Home, send: 7, when: always}"));
        T9_CHECK(ctx, !gContent.contains("send_sequence"));

        const SettingsLoadResult gLoaded = gStore.load();
        T9_CHECK(ctx, gLoaded.ok);
        T9_CHECK(ctx, gLoaded.settings.arrow == T9ArrowMode::Paging);
        T9_CHECK(ctx, gLoaded.settings == gExpected);
        for (const QString &w : gLoaded.warnings) {
            T9_CHECK(ctx, !w.contains(QStringLiteral("key_binder/bindings")));
        }

        // 光标模式（模板默认绑定）同样能无警告回读。
        gExpected.arrow = T9ArrowMode::Cursor;
        T9_CHECK(ctx, gStore.apply(gExpected, QStringLiteral("t9-test")).ok);
        const SettingsLoadResult gLoadedCursor = gStore.load();
        T9_CHECK(ctx, gLoadedCursor.ok);
        T9_CHECK(ctx, gLoadedCursor.settings.arrow == T9ArrowMode::Cursor);
        T9_CHECK(ctx, gLoadedCursor.settings == gExpected);
        for (const QString &w : gLoadedCursor.warnings) {
            T9_CHECK(ctx, !w.contains(QStringLiteral("key_binder/bindings")));
        }
    }

    return finish(ctx, "tst_t9_settings_page");
}
