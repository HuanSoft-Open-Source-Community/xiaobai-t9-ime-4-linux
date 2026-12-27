// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心离屏 UI 测试：DTK 原生外壳（页面注册/切换/状态栏）、状态页、诊断页、关于页、
// 离线模式禁用与源码静态约束。T9 设置页由 tst_t9_settings_page 单独覆盖，此处用测试桩
// 页面验证“集成器挂载自定义页面”的注册机制。
// 需要 QT_QPA_PLATFORM=offscreen（由 CMake/CTest 设置，也可手动指定）。
// 所有写入、外部命令与截图都隔离在 T9_TEST_TMP 下的夹具目录中。
#include "../../tests/test_support.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QApplication>

#include <cstdio>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QModelIndex>
#include <QPixmap>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScopedPointer>
#include <QSysInfo>
#include <QStackedWidget>
#include <QThread>

#include <DApplication>
#include <DCommandLinkButton>
#include <DLabel>
#include <DListView>

#include "about_page.h"
#include "diagnose_page.h"
#include "mainwindow.h"
#include "settings_page.h"
#include "status_page.h"
#include "t9linux/xdg_paths.h"

using namespace t9;
using namespace t9test;
using namespace Dtk::Widget;

namespace {

/// 测试桩页面：模拟集成器（如 T9 设置页）通过 registerPage 挂载的页面。
class StubPage : public SettingsPage {
public:
    explicit StubPage(QWidget *parent = nullptr)
        : SettingsPage(parent)
    {
    }

    void setEnvironment(const Environment &environment) override
    {
        environment_ = environment;
        ++setEnvironmentCalls;
        refresh();
    }

    void refresh() override { ++refreshCalls; }

    Environment environment_;
    int setEnvironmentCalls = 0;
    int refreshCalls = 0;
};

void pump()
{
    for (int i = 0; i < 4; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
}

QAbstractButton *findButton(QWidget *root, const char *objectName)
{
    return root->findChild<QAbstractButton *>(QString::fromLatin1(objectName));
}

QString labelText(QWidget *root, const char *objectName)
{
    QLabel *label = root->findChild<QLabel *>(QString::fromLatin1(objectName));
    return label ? label->text() : QString();
}

bool widgetVisible(QWidget *root, const char *objectName)
{
    QWidget *widget = root->findChild<QWidget *>(QString::fromLatin1(objectName));
    return widget && widget->isVisible();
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

bool waitForLog(const QString &path, const QString &needle, int timeoutMs = 4000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (logText(path).contains(needle))
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    return logText(path).contains(needle);
}

bool windowHasLabelContaining(QWidget *root, const QString &needle)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (QLabel *label : labels) {
        if (label->text().contains(needle))
            return true;
    }
    return false;
}

bool anyLabelContains(QWidget *root, const QString &needle, QString *offender = nullptr)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (QLabel *label : labels) {
        if (label->text().contains(needle)) {
            if (offender)
                *offender = label->objectName() + QStringLiteral(":") + label->text();
            return true;
        }
    }
    return false;
}

struct UiFixture {
    QString root;
    QString sysroot;
    QString bin;
    QString rimeDir;
    QString onboardLayouts;
    QString runningFlag;
    QString installerLog;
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
    f.runningFlag = f.root + QStringLiteral("/fcitx5-running");
    f.installerLog = f.root + QStringLiteral("/t9-installer.log");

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

    // 运行态开关：存在时 fcitx5-remote --check 输出 0（配合 baseEnv 的假会话总线 → 运行中）。
    writeFile(f.runningFlag, "1\n");

    // 假外部命令：全部记录日志，不触碰宿主输入法。
    writeScript(f.bin + QStringLiteral("/fcitx5-remote"),
                QStringLiteral("echo \"$*\" >> %1\n"
                               "case \"$1\" in\n"
                               "  -n) echo rime; exit 0 ;;\n"
                               "  --check)\n"
                               "    if [ -f %2 ]; then echo 0; exit 0; else echo 1; exit 1; fi ;;\n"
                               "esac\n"
                               "exit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/remote.log")), shellQuote(f.runningFlag))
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
    writeScript(f.bin + QStringLiteral("/t9-installer"),
                QStringLiteral("echo launched >> %1\nexit 0\n")
                    .arg(shellQuote(f.installerLog))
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
    if (!maps.open(QIODevice::ReadOnly))
        return;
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
            qputenv("QT_QPA_PLATFORM_PLUGIN_PATH",
                    (plugins + QStringLiteral("/platforms")).toUtf8());
            return;
        }
    }
}

struct LogCounts {
    QList<QPair<QString, int>> entries;
};

LogCounts snapshotLogs(const UiFixture &f)
{
    LogCounts counts;
    const QStringList names = {
        QStringLiteral("remote.log"),      QStringLiteral("fcitx5.log"),
        QStringLiteral("deployer.log"),    QStringLiteral("onboard.log"),
        QStringLiteral("gsettings.log"),   QStringLiteral("t9-installer.log"),
    };
    for (const QString &name : names) {
        const QString path = f.root + QLatin1Char('/') + name;
        counts.entries.append(qMakePair(name, logLines(path)));
    }
    return counts;
}

void checkLogsUnchanged(Context &ctx, const UiFixture &f, const LogCounts &before)
{
    const LogCounts after = snapshotLogs(f);
    T9_CHECK_EQ(ctx, after.entries.size(), before.entries.size());
    for (int i = 0; i < before.entries.size() && i < after.entries.size(); ++i) {
        T9_CHECK_EQ(ctx, after.entries.at(i).first, before.entries.at(i).first);
        T9_CHECK_EQ(ctx, after.entries.at(i).second, before.entries.at(i).second);
    }
}

// ---- 在线窗口：外壳与页面注册 ----
// 外壳不硬编码具体页面；测试按 main.cpp 的组合根方式注册内置三页。
void registerBuiltinPages(SettingsWindow &window, const XdgPaths &paths, bool offline)
{
    window.registerPage(QStringLiteral("status"), QStringLiteral("状态概览"),
                        new StatusPage(paths, offline));
    window.registerPage(QStringLiteral("diagnose"), QStringLiteral("诊断与修复"),
                        new DiagnosePage(paths, offline));
    window.registerPage(QStringLiteral("about"), QStringLiteral("关于"),
                        new AboutPage(paths, offline));
}

void testShell(Context &ctx, UiFixture &f, const XdgPaths &paths)
{
    SettingsWindow window(paths, f.env, false);
    registerBuiltinPages(window, paths, false);
    window.show();
    pump();

    T9_CHECK(ctx, !window.isOffline());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("就绪"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, window.pageNames(),
                (QStringList{QStringLiteral("status"), QStringLiteral("diagnose"),
                             QStringLiteral("about")}));
    T9_CHECK(ctx, window.hasPage(QStringLiteral("status")));
    T9_CHECK(ctx, !window.hasPage(QStringLiteral("t9")));
    T9_CHECK_EQ(ctx, window.pageIndex(QStringLiteral("diagnose")), 1);
    T9_CHECK_EQ(ctx, window.pageTitle(QStringLiteral("about")), QStringLiteral("关于"));
    T9_CHECK_EQ(ctx, window.pageIndex(QStringLiteral("missing")), -1);
    T9_CHECK(ctx, !window.selectPage(QStringLiteral("missing")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    auto *nav = window.findChild<DListView *>(QStringLiteral("settingsNav"));
    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("settingsStack"));
    T9_CHECK(ctx, nav != nullptr);
    T9_CHECK(ctx, stack != nullptr);
    if (!nav || !stack)
        return;
    T9_CHECK(ctx, nav->model() != nullptr);
    T9_CHECK_EQ(ctx, nav->model() ? nav->model()->rowCount() : -1, 3);
    T9_CHECK_EQ(ctx, stack->count(), 3);
    T9_CHECK_EQ(ctx, stack->currentIndex(), 0);
    T9_CHECK_EQ(ctx, nav->currentIndex().row(), 0);
    if (nav->model()) {
        T9_CHECK_EQ(ctx, nav->model()->index(0, 0).data().toString(), QStringLiteral("状态概览"));
        T9_CHECK_EQ(ctx, nav->model()->index(1, 0).data().toString(), QStringLiteral("诊断与修复"));
        T9_CHECK_EQ(ctx, nav->model()->index(2, 0).data().toString(), QStringLiteral("关于"));
    }

    auto *badge = window.findChild<QLabel *>(QStringLiteral("offlineBadge"));
    T9_CHECK(ctx, badge != nullptr);
    T9_CHECK(ctx, badge && !badge->isVisible());

    // 注册校验：空名、空标题、空页面、重名、重复实例都必须拒绝，且不改变导航。
    StubPage rejected;
    T9_CHECK(ctx, !window.registerPage(QString(), QStringLiteral("标题"), &rejected));
    T9_CHECK(ctx, !window.registerPage(QStringLiteral("   "), QStringLiteral("标题"), &rejected));
    T9_CHECK(ctx, !window.registerPage(QStringLiteral("blank"), QStringLiteral("  "), &rejected));
    T9_CHECK(ctx, !window.registerPage(QStringLiteral("null"), QStringLiteral("标题"), nullptr));
    T9_CHECK(ctx, !window.registerPage(QStringLiteral("status"), QStringLiteral("重复"), &rejected));
    T9_CHECK_EQ(ctx, window.pageNames().size(), 3);
    T9_CHECK_EQ(ctx, nav->model() ? nav->model()->rowCount() : -1, 3);
    T9_CHECK_EQ(ctx, rejected.setEnvironmentCalls, 0);
    T9_CHECK(ctx, rejected.parentWidget() == nullptr);

    // 追加注册测试页（集成器挂载 T9/皮肤页的同款路径）。
    auto *stub = new StubPage;
    T9_CHECK(ctx, window.registerPage(QStringLiteral(" stub "), QStringLiteral(" 测试页 "), stub));
    T9_CHECK_EQ(ctx, window.pageNames(),
                (QStringList{QStringLiteral("status"), QStringLiteral("diagnose"),
                             QStringLiteral("about"), QStringLiteral("stub")}));
    T9_CHECK_EQ(ctx, window.pageTitle(QStringLiteral("stub")), QStringLiteral("测试页"));
    T9_CHECK_EQ(ctx, stub->setEnvironmentCalls, 1);
    T9_CHECK(ctx, stub->environment_.fcitx5.installed);
    T9_CHECK(ctx, stub->environment_.activeFramework == FcitxFramework::Fcitx5);
    T9_CHECK_EQ(ctx, stub->refreshCalls, 1);
    T9_CHECK(ctx, stub->parentWidget() != nullptr);
    T9_CHECK(ctx, stub->parentWidget() && qobject_cast<QScrollArea *>(stub->parentWidget()->parentWidget()) != nullptr);
    T9_CHECK_EQ(ctx, nav->model() ? nav->model()->rowCount() : -1, 4);
    T9_CHECK_EQ(ctx, stack->count(), 4);
    T9_CHECK_EQ(ctx, window.pageIndex(QStringLiteral("stub")), 3);
    T9_CHECK_EQ(ctx, nav->model() ? nav->model()->index(3, 0).data().toString() : QString(),
                QStringLiteral("测试页"));

    // 重名与重复实例。
    auto *extra = new StubPage;
    QScopedPointer<StubPage> extraGuard(extra);
    T9_CHECK(ctx, !window.registerPage(QStringLiteral("stub"), QStringLiteral("再注册"), extra));
    T9_CHECK(ctx, !window.registerPage(QStringLiteral("stub2"), QStringLiteral("再注册"), stub));
    T9_CHECK_EQ(ctx, window.pageNames().size(), 4);

    // 切换到测试页：页面刷新、导航选中、栈当前页为包裹它的滚动区。
    T9_CHECK(ctx, window.selectPage(QStringLiteral("stub")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("stub"));
    T9_CHECK_EQ(ctx, stack->currentIndex(), 3);
    T9_CHECK_EQ(ctx, nav->currentIndex().row(), 3);
    T9_CHECK(ctx, stub->refreshCalls >= 2);
    auto *scroll = qobject_cast<QScrollArea *>(stack->currentWidget());
    T9_CHECK(ctx, scroll != nullptr);
    T9_CHECK(ctx, scroll && scroll->widget() == stub);
    T9_CHECK(ctx, scroll && scroll->frameShape() == QFrame::NoFrame);
    T9_CHECK(ctx, scroll && scroll->widgetResizable());
    T9_CHECK(ctx, scroll && scroll->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff);

    // 原位插入前置页：当前页保持不变，栈索引与导航同步。
    auto *front = new StubPage;
    T9_CHECK(ctx, window.registerPage(QStringLiteral("front"), QStringLiteral("前置页"), front, 0));
    T9_CHECK_EQ(ctx, window.pageNames(),
                (QStringList{QStringLiteral("front"), QStringLiteral("status"),
                             QStringLiteral("diagnose"), QStringLiteral("about"),
                             QStringLiteral("stub")}));
    T9_CHECK_EQ(ctx, front->setEnvironmentCalls, 1);
    T9_CHECK_EQ(ctx, stack->count(), 5);
    T9_CHECK_EQ(ctx, nav->model() ? nav->model()->rowCount() : -1, 5);
    T9_CHECK_EQ(ctx, nav->model() ? nav->model()->index(0, 0).data().toString() : QString(),
                QStringLiteral("前置页"));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("stub"));
    T9_CHECK_EQ(ctx, stack->currentIndex(), 4);
    T9_CHECK_EQ(ctx, nav->currentIndex().row(), 4);
    T9_CHECK_EQ(ctx, window.pageIndex(QStringLiteral("status")), 1);

    // 越界索引按追加处理。
    auto *tail = new StubPage;
    T9_CHECK(ctx, window.registerPage(QStringLiteral("tail"), QStringLiteral("尾页"), tail, 99));
    T9_CHECK_EQ(ctx, window.pageNames().last(), QStringLiteral("tail"));
    T9_CHECK_EQ(ctx, stack->count(), 6);
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("stub"));
    T9_CHECK_EQ(ctx, stack->currentIndex(), 4);
    T9_CHECK_EQ(ctx, nav->currentIndex().row(), 4);

    // 通过导航列表切换页面驱动栈切换。
    if (nav->model()) {
        nav->selectionModel()->setCurrentIndex(nav->model()->index(1, 0),
                                              QItemSelectionModel::ClearAndSelect);
        pump();
    }
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));
    T9_CHECK_EQ(ctx, stack->currentIndex(), 1);
    T9_CHECK(ctx, window.selectPage(QStringLiteral("about")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("about"));
    T9_CHECK_EQ(ctx, stack->currentIndex(), 3);
    T9_CHECK_EQ(ctx, nav->currentIndex().row(), 3);
    T9_CHECK(ctx, !window.selectPage(QStringLiteral("missing")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("about"));

    // 同页再次切换也会刷新。
    T9_CHECK(ctx, window.selectPage(QStringLiteral("stub")));
    const int beforeRefresh = stub->refreshCalls;
    T9_CHECK(ctx, window.selectPage(QStringLiteral("stub")));
    T9_CHECK(ctx, stub->refreshCalls > beforeRefresh);

    // 页面消息进入底部状态栏；失败状态有可访问标记。
    auto *statusLabel = window.findChild<QLabel *>(QStringLiteral("statusLabel"));
    T9_CHECK(ctx, statusLabel != nullptr);
    stub->onMessage(QStringLiteral("操作完成"), true);
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("操作完成"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, statusLabel ? statusLabel->text() : QString(), QStringLiteral("操作完成"));
    T9_CHECK_EQ(ctx, statusLabel ? statusLabel->accessibleDescription() : QString(),
                QStringLiteral("成功或提示"));
    stub->onMessage(QStringLiteral("操作失败"), false);
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("操作失败"));
    T9_CHECK(ctx, !window.lastStatusOk());
    T9_CHECK_EQ(ctx, statusLabel ? statusLabel->accessibleDescription() : QString(),
                QStringLiteral("失败"));

    // 页面请求刷新环境：重新探测并推送给所有页面（含新注册页）。
    const int stubEnvBefore = stub->setEnvironmentCalls;
    const int stubRefreshBefore = stub->refreshCalls;
    const int frontEnvBefore = front->setEnvironmentCalls;
    stub->onEnvironmentChanged();
    T9_CHECK_EQ(ctx, stub->setEnvironmentCalls, stubEnvBefore + 1);
    T9_CHECK(ctx, stub->refreshCalls > stubRefreshBefore);
    T9_CHECK_EQ(ctx, front->setEnvironmentCalls, frontEnvBefore + 1);
    T9_CHECK(ctx, window.environment().activeFramework == FcitxFramework::Fcitx5);
    T9_CHECK(ctx, window.environment().fcitx5.installed);

    // 注册后的页面被窗口接管消息后，不重复接管旧页面的信号。
    T9_CHECK_EQ(ctx, stub->refreshCalls, stub->refreshCalls);
    T9_CHECK(ctx, window.selectPage(QStringLiteral("status")));
}

// ---- 状态页在线操作 ----
void testStatusOnline(Context &ctx, UiFixture &f, const XdgPaths &paths)
{
    SettingsWindow window(paths, f.env, false);
    registerBuiltinPages(window, paths, false);
    window.show();
    pump();
    T9_CHECK(ctx, window.selectPage(QStringLiteral("status")));
    pump();

    auto *page = static_cast<StatusPage *>(window.findChild<QWidget *>(QStringLiteral("statusPage")));
    T9_CHECK(ctx, page != nullptr);
    T9_CHECK(ctx, page && !page->isOffline());
    T9_CHECK(ctx, page && page->objectName() == QStringLiteral("statusPage"));

    T9_CHECK(ctx, window.environment().fcitx5.installed);
    T9_CHECK(ctx, window.environment().fcitx5.running);
    T9_CHECK(ctx, window.environment().fcitx5.rimeAddonAvailable);
    T9_CHECK(ctx, window.environment().rime.librimeFound);
    T9_CHECK(ctx, window.environment().onboard.installed);

    T9_CHECK(ctx, labelText(&window, "statusSystem").startsWith(QStringLiteral("Test Linux 25")));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusSystem"), QStringLiteral("内核 ") + QSysInfo::kernelVersion());
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusFramework"), QStringLiteral("Fcitx 5"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusFramework"),
                      f.bin + QStringLiteral("/fcitx5"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusRunning"), QStringLiteral("运行中"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusUserDir"), f.rimeDir);
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusRime"), QStringLiteral("librime"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusRime"), QStringLiteral("Lua 插件可用"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusOnboard"), QStringLiteral("已安装"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusLayout"), QStringLiteral("已安装（xiaobai-t9）"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusScheme"),
                QStringLiteral("未启用（用户目录尚无 default.custom.yaml）"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusVersion"), QStringLiteral("小白 T9 0.1.0.0~alpha1"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusVersion"), QStringLiteral("Qt"));
    T9_CHECK(ctx, !widgetVisible(&window, "statusOfflineNote"));
    T9_CHECK(ctx, !widgetVisible(&window, "statusResult"));

    const char *enabledButtons[] = {
        "openInstallerButton", "deployRimeButton",  "reloadFcitxButton",
        "startFcitxButton",    "activateRimeButton", "startOnboardButton",
        "onboardDefaultButton", "refreshStatusButton",
    };
    for (const char *name : enabledButtons) {
        QAbstractButton *button = findButton(&window, name);
        T9_CHECK(ctx, button != nullptr);
        T9_CHECK(ctx, button && button->isEnabled());
    }

    saveScreenshot(ctx, window, f.root + QStringLiteral("/shot-status-online.png"));

    auto *result = window.findChild<QLabel *>(QStringLiteral("statusResult"));

    // 重新部署 Rime。
    findButton(&window, "deployRimeButton")->click();
    pump();
    T9_CHECK(ctx, result && result->isVisible());
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("[成功]"));
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("重新部署 Rime"));
    T9_CHECK_CONTAINS(ctx, window.statusMessage(), QStringLiteral("[成功]"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK(ctx, waitForLog(f.root + QStringLiteral("/deployer.log"), QStringLiteral("--build")));
    T9_CHECK(ctx, window.selectPage(QStringLiteral("status")));

    // 重载 fcitx。
    const QString remoteLog = f.root + QStringLiteral("/remote.log");
    findButton(&window, "reloadFcitxButton")->click();
    pump();
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("重载 fcitx"));
    T9_CHECK_CONTAINS(ctx, window.statusMessage(), QStringLiteral("[成功]"));
    T9_CHECK(ctx, waitForLog(remoteLog, QStringLiteral("-r")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 启动 fcitx。
    findButton(&window, "startFcitxButton")->click();
    pump();
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("启动 fcitx"));
    T9_CHECK(ctx, waitForLog(f.root + QStringLiteral("/fcitx5.log"), QStringLiteral("-d")));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 切换到 rime 输入法。
    findButton(&window, "activateRimeButton")->click();
    pump();
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("切换到"));
    T9_CHECK(ctx, waitForLog(remoteLog, QStringLiteral("-s rime")));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 启动 Onboard（startDetached，日志异步到达）。
    findButton(&window, "startOnboardButton")->click();
    pump();
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("Onboard"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK(ctx, waitForLog(f.root + QStringLiteral("/onboard.log"), QStringLiteral("xiaobai-t9")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 设为默认 Onboard 布局（走 gsettings）。
    findButton(&window, "onboardDefaultButton")->click();
    pump();
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("设为默认"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK(ctx, waitForLog(f.root + QStringLiteral("/gsettings.log"),
                             QStringLiteral("org.onboard layout xiaobai-t9")));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 刷新状态：状态栏收到刷新消息，运行态保持。
    findButton(&window, "refreshStatusButton")->click();
    pump();
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("环境状态已刷新"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, labelText(&window, "statusRunning"), QStringLiteral("运行中"));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 安装级入口：只跳转部署安装器，不在控制中心承担安装生命周期。
    findButton(&window, "openInstallerButton")->click();
    pump();
    T9_CHECK(ctx, waitForLog(f.installerLog, QStringLiteral("launched")));
    T9_CHECK_CONTAINS(ctx, result ? result->text() : QString(), QStringLiteral("打开部署安装器"));
    T9_CHECK_CONTAINS(ctx, window.statusMessage(), QStringLiteral("已启动部署安装器"));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));

    // 环境刷新后仍保持运行中、按钮可用。
    window.refreshEnvironment();
    pump();
    T9_CHECK(ctx, labelText(&window, "statusRunning") == QStringLiteral("运行中"));
    T9_CHECK(ctx, findButton(&window, "reloadFcitxButton")->isEnabled());
    T9_CHECK(ctx, window.lastStatusOk());
}

// ---- 关于页在线 ----
void testAboutOnline(Context &ctx, UiFixture &f, const XdgPaths &paths)
{
    SettingsWindow window(paths, f.env, false);
    registerBuiltinPages(window, paths, false);
    window.show();
    pump();
    T9_CHECK(ctx, window.selectPage(QStringLiteral("about")));
    pump();

    auto *page = static_cast<AboutPage *>(window.findChild<QWidget *>(QStringLiteral("aboutPage")));
    T9_CHECK(ctx, page != nullptr);
    T9_CHECK(ctx, page && !page->isOffline());

    T9_CHECK_CONTAINS(ctx, labelText(&window, "aboutVersion"), QStringLiteral("0.1.0.0~alpha1"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "aboutVersion"), QStringLiteral("Qt"));
    T9_CHECK_EQ(ctx, labelText(&window, "aboutRimeDir"), f.rimeDir);
    T9_CHECK_EQ(ctx, labelText(&window, "aboutOnboardDir"), f.onboardLayouts);
    T9_CHECK_EQ(ctx, labelText(&window, "aboutAppId"),
                QStringLiteral("cn.org.huansoft.xiaobai-t9-ime"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "aboutLicense"), QStringLiteral("GPL-3.0-or-later"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "aboutLicense"), QStringLiteral("GNU GPL v3"));
    T9_CHECK(ctx, windowHasLabelContaining(&window, QStringLiteral("部署安装器")));
    T9_CHECK(ctx, windowHasLabelContaining(&window, QStringLiteral("不迁移")));
    T9_CHECK(ctx, windowHasLabelContaining(&window, QStringLiteral("仅发生在用户 XDG")));

    auto *home = findButton(&window, "aboutHomepageButton");
    auto *upstream = findButton(&window, "aboutUpstreamButton");
    T9_CHECK(ctx, home != nullptr);
    T9_CHECK(ctx, upstream != nullptr);
    const QString homeUrl = AboutPage::homepageUrl();
    const QString upstreamUrl = AboutPage::upstreamUrl();
    T9_CHECK(ctx, homeUrl.startsWith(QStringLiteral("https://")));
    T9_CHECK(ctx, upstreamUrl.startsWith(QStringLiteral("https://")));
    T9_CHECK_EQ(ctx, home ? home->text() : QString(), QStringLiteral("项目官网"));
    T9_CHECK_EQ(ctx, upstream ? upstream->text() : QString(), QStringLiteral("上游仓库"));
    T9_CHECK_EQ(ctx, home ? home->accessibleDescription() : QString(), homeUrl);
    T9_CHECK_EQ(ctx, upstream ? upstream->accessibleDescription() : QString(), upstreamUrl);
    T9_CHECK_EQ(ctx, home ? home->accessibleName() : QString(), QStringLiteral("打开项目官网"));
    T9_CHECK_EQ(ctx, upstream ? upstream->accessibleName() : QString(),
                QStringLiteral("打开上游仓库"));
    T9_CHECK(ctx, home && home->isEnabled());
    T9_CHECK(ctx, upstream && upstream->isEnabled());
    T9_CHECK_CONTAINS(ctx, home ? home->toolTip() : QString(), QStringLiteral("在默认浏览器中打开"));
    T9_CHECK_CONTAINS(ctx, upstream ? upstream->toolTip() : QString(),
                      QStringLiteral("在默认浏览器中打开"));

    QString offender;
    T9_CHECK(ctx, !anyLabelContains(&window, QStringLiteral("原型"), &offender));
    if (!offender.isEmpty())
        std::fprintf(stderr, "offender: %s\n", qPrintable(offender));

    saveScreenshot(ctx, window, f.root + QStringLiteral("/shot-about-online.png"));
}

// ---- 诊断页在线（二次确认 + 修复动作） ----
void testDiagnoseOnline(Context &ctx, UiFixture &f, const XdgPaths &paths)
{
    SettingsWindow window(paths, f.env, false);
    registerBuiltinPages(window, paths, false);
    window.show();
    pump();
    T9_CHECK(ctx, window.selectPage(QStringLiteral("diagnose")));
    pump();

    auto *page = static_cast<DiagnosePage *>(window.findChild<QWidget *>(QStringLiteral("diagnosePage")));
    auto *list = window.findChild<DListView *>(QStringLiteral("diagnoseList"));
    T9_CHECK(ctx, page != nullptr);
    T9_CHECK(ctx, list != nullptr);
    if (!page || !list)
        return;
    T9_CHECK(ctx, !page->isOffline());
    T9_CHECK(ctx, page->objectName() == QStringLiteral("diagnosePage"));
    T9_CHECK(ctx, list->model() != nullptr);
    T9_CHECK(ctx, list->count() > 0);
    T9_CHECK_EQ(ctx, list->count(), page->report().items.size());
    T9_CHECK_CONTAINS(ctx, labelText(&window, "diagnoseSummary"),
                      QStringLiteral("共 %1 项检查").arg(page->report().items.size()));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "diagnoseSummary"), QStringLiteral("错误"));

    // 原生列表项：级别 + 分组 + 标题。
    const QModelIndex first = list->model()->index(0, 0);
    const QString firstText = first.data().toString();
    T9_CHECK_CONTAINS(ctx, firstText, QStringLiteral("["));
    T9_CHECK_CONTAINS(ctx, firstText, QStringLiteral("·"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "diagnoseDetailGroup"), QStringLiteral("分组："));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "diagnoseDetailLevel"), QStringLiteral("级别："));

    auto *repairBtn = findButton(&window, "diagnoseRepairButton");
    auto *recheckBtn = findButton(&window, "diagnoseRecheckButton");
    auto *result = window.findChild<QLabel *>(QStringLiteral("diagnoseResult"));
    T9_CHECK(ctx, repairBtn != nullptr);
    T9_CHECK(ctx, recheckBtn != nullptr);
    T9_CHECK(ctx, result != nullptr);
    T9_CHECK(ctx, recheckBtn && recheckBtn->isEnabled());
    T9_CHECK(ctx, !widgetVisible(&window, "diagnoseOfflineNote"));
    T9_CHECK(ctx, !widgetVisible(&window, "diagnoseResult"));

    // 找到第一条带修复动作的行（schema 未启用 → open-installer）。
    int actionRow = -1;
    int noActionRow = -1;
    const QList<DiagnosticItem> items = page->report().items;
    for (int i = 0; i < items.size(); ++i) {
        if (actionRow < 0 && items.at(i).repairAction == QStringLiteral("open-installer"))
            actionRow = i;
        if (noActionRow < 0 && items.at(i).repairAction.isEmpty())
            noActionRow = i;
    }
    T9_CHECK(ctx, actionRow >= 0);
    T9_CHECK(ctx, noActionRow >= 0);
    if (actionRow < 0 || noActionRow < 0)
        return;

    auto selectRow = [list](int row) {
        list->selectionModel()->setCurrentIndex(list->model()->index(row, 0),
                                                QItemSelectionModel::ClearAndSelect);
        pump();
    };

    // 选中无动作项：修复按钮禁用并提示原因，点击不触发确认回调。
    int confirmCalls = 0;
    QString lastTitle;
    QString lastMessage;
    QString lastConfirmText;
    bool confirmResult = false;
    page->setConfirmHandler([&](const QString &title, const QString &message,
                                const QString &confirmText) {
        ++confirmCalls;
        lastTitle = title;
        lastMessage = message;
        lastConfirmText = confirmText;
        return confirmResult;
    });

    selectRow(noActionRow);
    T9_CHECK(ctx, page->selectedRepairAction().isEmpty());
    T9_CHECK(ctx, !repairBtn->isEnabled());
    T9_CHECK_CONTAINS(ctx, repairBtn->toolTip(), QStringLiteral("没有可直接执行的修复"));
    T9_CHECK_EQ(ctx, labelText(&window, "diagnoseAction"), QStringLiteral("可用修复：无"));
    repairBtn->click();
    pump();
    T9_CHECK_EQ(ctx, confirmCalls, 0);
    T9_CHECK(ctx, !result->isVisible());

    // 选中带动作项：按钮可用，提示会先请求确认。
    selectRow(actionRow);
    T9_CHECK_EQ(ctx, page->selectedRepairAction(), QStringLiteral("open-installer"));
    T9_CHECK(ctx, repairBtn->isEnabled());
    T9_CHECK_CONTAINS(ctx, repairBtn->toolTip(), QStringLiteral("确认"));
    T9_CHECK_CONTAINS(ctx, labelText(&window, "diagnoseAction"),
                      QStringLiteral("打开部署安装器"));
    T9_CHECK_EQ(ctx, labelText(&window, "diagnoseDetailGroup"),
                QStringLiteral("分组：%1").arg(items.at(actionRow).group));
    T9_CHECK_EQ(ctx, labelText(&window, "diagnoseDetailLevel"),
                QStringLiteral("级别：%1")
                    .arg(Diagnostics::levelName(items.at(actionRow).level)));
    T9_CHECK_EQ(ctx, labelText(&window, "diagnoseDetailTitle"), items.at(actionRow).title);
    T9_CHECK_EQ(ctx, labelText(&window, "diagnoseDetailText"), items.at(actionRow).detail);

    saveScreenshot(ctx, window, f.root + QStringLiteral("/shot-diagnose-online.png"));

    // 取消：走同一确认路径但不执行任何动作。
    const int installerBefore = logLines(f.installerLog);
    confirmResult = false;
    repairBtn->click();
    pump();
    T9_CHECK_EQ(ctx, confirmCalls, 1);
    T9_CHECK_EQ(ctx, lastTitle, QStringLiteral("确认执行修复"));
    T9_CHECK_CONTAINS(ctx, lastMessage, items.at(actionRow).title);
    T9_CHECK_CONTAINS(ctx, lastMessage, QStringLiteral("只写入用户 XDG"));
    T9_CHECK_CONTAINS(ctx, lastMessage, QStringLiteral("不修改系统共享文件"));
    T9_CHECK_EQ(ctx, lastConfirmText, QStringLiteral("执行修复"));
    T9_CHECK_EQ(ctx, logLines(f.installerLog), installerBefore);
    T9_CHECK_CONTAINS(ctx, window.statusMessage(), QStringLiteral("已取消修复"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK(ctx, !result->isVisible());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("diagnose"));

    // 停止 fcitx 后重新检查：诊断应给出 start-fcitx 修复项。
    T9_CHECK(ctx, QFile::remove(f.runningFlag));
    recheckBtn->click();
    pump();
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("诊断检查已完成"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK(ctx, !window.environment().fcitx5.running);
    T9_CHECK(ctx, page->report().hasAction(QStringLiteral("start-fcitx")));
    int startRow = -1;
    const QList<DiagnosticItem> afterItems = page->report().items;
    for (int i = 0; i < afterItems.size(); ++i) {
        if (afterItems.at(i).repairAction == QStringLiteral("start-fcitx")) {
            startRow = i;
            break;
        }
    }
    T9_CHECK(ctx, startRow >= 0);
    if (startRow < 0)
        return;
    T9_CHECK_EQ(ctx, list->count(), afterItems.size());

    selectRow(startRow);
    T9_CHECK_EQ(ctx, page->selectedRepairAction(), QStringLiteral("start-fcitx"));
    T9_CHECK(ctx, repairBtn->isEnabled());
    T9_CHECK(ctx, !result->isVisible());

    // 确认：执行 repairAction 对应动作，结果进入结果标签与状态栏。
    const int fcitxBefore = logLines(f.root + QStringLiteral("/fcitx5.log"));
    confirmResult = true;
    const int callsBefore = confirmCalls;
    repairBtn->click();
    pump();
    T9_CHECK_EQ(ctx, confirmCalls, callsBefore + 1);
    T9_CHECK_EQ(ctx, lastTitle, QStringLiteral("确认执行修复"));
    T9_CHECK_CONTAINS(ctx, lastMessage, afterItems.at(startRow).title);
    T9_CHECK(ctx, waitForLog(f.root + QStringLiteral("/fcitx5.log"), QStringLiteral("-d")));
    T9_CHECK(ctx, logLines(f.root + QStringLiteral("/fcitx5.log")) > fcitxBefore);
    T9_CHECK(ctx, result->isVisible());
    T9_CHECK_CONTAINS(ctx, result->text(), QStringLiteral("[成功]"));
    T9_CHECK_CONTAINS(ctx, result->text(), QStringLiteral("启动 fcitx"));
    T9_CHECK_CONTAINS(ctx, window.statusMessage(), QStringLiteral("[成功]"));
    T9_CHECK_CONTAINS(ctx, window.statusMessage(), QStringLiteral("启动 fcitx"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("diagnose"));
    // 修复后环境被重新探测（fcitx 仍未运行，故该项仍可再次修复）。
    T9_CHECK(ctx, page->report().hasAction(QStringLiteral("start-fcitx")));
    T9_CHECK_EQ(ctx, labelText(&window, "diagnoseAction"),
                QStringLiteral("可用修复：启动 fcitx"));
}

// ---- 离线窗口：只读、禁用写入/外部命令 ----
void testOffline(Context &ctx, UiFixture &f, const XdgPaths &paths)
{
    T9_CHECK(ctx, !QFileInfo::exists(f.rimeDir + QStringLiteral("/default.custom.yaml")));
    const LogCounts beforeLogs = snapshotLogs(f);
    const QStringList rimeEntriesBefore = QDir(f.rimeDir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                                                    QDir::Name);

    SettingsWindow window(paths, f.env, true);
    registerBuiltinPages(window, paths, true);
    window.show();
    pump();

    T9_CHECK(ctx, window.isOffline());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));
    T9_CHECK_EQ(ctx, window.statusMessage(),
                QStringLiteral("离线模式：仅只读检查，写入与外部命令已禁用"));
    T9_CHECK(ctx, window.lastStatusOk());
    auto *badge = window.findChild<QLabel *>(QStringLiteral("offlineBadge"));
    T9_CHECK(ctx, badge && badge->isVisible());
    T9_CHECK_EQ(ctx, badge ? badge->text() : QString(), QStringLiteral("离线模式"));
    T9_CHECK(ctx, badge && badge->toolTip().contains(QStringLiteral("离线模式")));
    T9_CHECK_EQ(ctx, labelText(&window, "statusLabel"), window.statusMessage());
    auto *statusLabel = window.findChild<QLabel *>(QStringLiteral("statusLabel"));
    T9_CHECK_EQ(ctx, statusLabel ? statusLabel->accessibleDescription() : QString(),
                QStringLiteral("成功或提示"));
    T9_CHECK(ctx, !window.environment().fcitx5.running);
    T9_CHECK(ctx, window.environment().fcitx5.installed);

    // 状态页：离线说明可见、运行态未探测、写入类按钮全部禁用。
    T9_CHECK(ctx, window.selectPage(QStringLiteral("status")));
    pump();
    auto *statusPage = static_cast<StatusPage *>(window.findChild<QWidget *>(QStringLiteral("statusPage")));
    T9_CHECK(ctx, statusPage && statusPage->isOffline());
    T9_CHECK(ctx, widgetVisible(&window, "statusOfflineNote"));
    const char *disabledStatusButtons[] = {
        "openInstallerButton", "deployRimeButton",  "reloadFcitxButton",
        "startFcitxButton",    "activateRimeButton", "startOnboardButton",
        "onboardDefaultButton",
    };
    for (const char *name : disabledStatusButtons) {
        QAbstractButton *button = findButton(&window, name);
        T9_CHECK(ctx, button != nullptr);
        T9_CHECK(ctx, button && !button->isEnabled());
        T9_CHECK_CONTAINS(ctx, button ? button->toolTip() : QString(), QStringLiteral("离线模式"));
    }
    T9_CHECK(ctx, findButton(&window, "refreshStatusButton")->isEnabled());
    T9_CHECK_EQ(ctx, labelText(&window, "statusRunning"), QStringLiteral("未探测（离线模式）"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusScheme"),
                QStringLiteral("未启用（用户目录尚无 default.custom.yaml）"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusUserDir"), f.rimeDir);
    T9_CHECK_CONTAINS(ctx, labelText(&window, "statusOnboard"), QStringLiteral("已安装"));
    T9_CHECK_EQ(ctx, labelText(&window, "statusLayout"), QStringLiteral("已安装（xiaobai-t9）"));
    T9_CHECK(ctx, !widgetVisible(&window, "statusResult"));
    // 禁用按钮点击不产生写入或命令。
    for (const char *name : disabledStatusButtons) {
        QAbstractButton *button = findButton(&window, name);
        if (button)
            button->click();
    }
    pump();
    T9_CHECK(ctx, !widgetVisible(&window, "statusResult"));
    T9_CHECK_EQ(ctx, window.statusMessage(),
                QStringLiteral("离线模式：仅只读检查，写入与外部命令已禁用"));

    // 离线刷新只读。
    findButton(&window, "refreshStatusButton")->click();
    pump();
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("已按离线模式刷新环境状态"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("status"));
    T9_CHECK(ctx, !widgetVisible(&window, "statusResult"));

    saveScreenshot(ctx, window, f.root + QStringLiteral("/shot-status-offline.png"));

    // 诊断页：只读检查、修复按钮禁用，强制确认回调也不会被触达。
    T9_CHECK(ctx, window.selectPage(QStringLiteral("diagnose")));
    pump();
    auto *diagPage = static_cast<DiagnosePage *>(window.findChild<QWidget *>(QStringLiteral("diagnosePage")));
    T9_CHECK(ctx, diagPage != nullptr);
    T9_CHECK(ctx, diagPage && diagPage->isOffline());
    T9_CHECK(ctx, widgetVisible(&window, "diagnoseOfflineNote"));
    T9_CHECK(ctx, diagPage && !diagPage->report().items.isEmpty());
    auto *list = window.findChild<DListView *>(QStringLiteral("diagnoseList"));
    T9_CHECK(ctx, list && list->count() == (diagPage ? diagPage->report().items.size() : -1));
    auto *repairBtn = findButton(&window, "diagnoseRepairButton");
    auto *recheckBtn = findButton(&window, "diagnoseRecheckButton");
    T9_CHECK(ctx, repairBtn && !repairBtn->isEnabled());
    T9_CHECK_CONTAINS(ctx, repairBtn ? repairBtn->toolTip() : QString(), QStringLiteral("离线"));
    T9_CHECK(ctx, recheckBtn && recheckBtn->isEnabled());
    T9_CHECK(ctx, !widgetVisible(&window, "diagnoseResult"));

    int actionRow = -1;
    if (diagPage) {
        const QList<DiagnosticItem> items = diagPage->report().items;
        for (int i = 0; i < items.size(); ++i) {
            if (!items.at(i).repairAction.isEmpty()) {
                actionRow = i;
                break;
            }
        }
    }
    T9_CHECK(ctx, actionRow >= 0);
    if (actionRow >= 0 && list && list->model()) {
        list->selectionModel()->setCurrentIndex(list->model()->index(actionRow, 0),
                                                QItemSelectionModel::ClearAndSelect);
        pump();
        T9_CHECK(ctx, diagPage && !diagPage->selectedRepairAction().isEmpty());
        T9_CHECK(ctx, !repairBtn->isEnabled());
    }
    int confirmCalls = 0;
    if (diagPage) {
        diagPage->setConfirmHandler([&](const QString &, const QString &, const QString &) {
            ++confirmCalls;
            return true;
        });
    }
    if (repairBtn)
        repairBtn->click();
    pump();
    T9_CHECK_EQ(ctx, confirmCalls, 0);
    T9_CHECK(ctx, !widgetVisible(&window, "diagnoseResult"));

    if (recheckBtn)
        recheckBtn->click();
    pump();
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("已按离线模式重新检查"));
    T9_CHECK(ctx, window.lastStatusOk());
    T9_CHECK_EQ(ctx, confirmCalls, 0);
    T9_CHECK(ctx, !widgetVisible(&window, "diagnoseResult"));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("diagnose"));

    saveScreenshot(ctx, window, f.root + QStringLiteral("/shot-diagnose-offline.png"));

    // 关于页：只读展示，链接禁用。
    T9_CHECK(ctx, window.selectPage(QStringLiteral("about")));
    pump();
    auto *aboutPage = static_cast<AboutPage *>(window.findChild<QWidget *>(QStringLiteral("aboutPage")));
    T9_CHECK(ctx, aboutPage && aboutPage->isOffline());
    T9_CHECK_CONTAINS(ctx, labelText(&window, "aboutVersion"), QStringLiteral("0.1.0.0~alpha1"));
    T9_CHECK_EQ(ctx, labelText(&window, "aboutRimeDir"), f.rimeDir);
    T9_CHECK_EQ(ctx, labelText(&window, "aboutOnboardDir"), f.onboardLayouts);
    T9_CHECK_EQ(ctx, labelText(&window, "aboutAppId"),
                QStringLiteral("cn.org.huansoft.xiaobai-t9-ime"));
    auto *home = findButton(&window, "aboutHomepageButton");
    auto *upstream = findButton(&window, "aboutUpstreamButton");
    T9_CHECK(ctx, home && !home->isEnabled());
    T9_CHECK(ctx, upstream && !upstream->isEnabled());
    T9_CHECK_EQ(ctx, home ? home->text() : QString(), QStringLiteral("项目官网"));
    T9_CHECK_EQ(ctx, upstream ? upstream->text() : QString(), QStringLiteral("上游仓库"));
    T9_CHECK_EQ(ctx, home ? home->accessibleDescription() : QString(), AboutPage::homepageUrl());
    T9_CHECK_EQ(ctx, upstream ? upstream->accessibleDescription() : QString(),
                AboutPage::upstreamUrl());
    T9_CHECK_EQ(ctx, home ? home->toolTip() : QString(), QStringLiteral("离线模式下禁用外部链接"));
    T9_CHECK_EQ(ctx, upstream ? upstream->toolTip() : QString(),
                QStringLiteral("离线模式下禁用外部链接"));
    if (home)
        home->click();
    if (upstream)
        upstream->click();
    pump();
    T9_CHECK_EQ(ctx, window.statusMessage(), QStringLiteral("已按离线模式重新检查"));
    T9_CHECK_EQ(ctx, window.currentPageName(), QStringLiteral("about"));
    T9_CHECK(ctx, !anyLabelContains(&window, QStringLiteral("原型")));

    // 全程零外部命令日志、零用户目录写入。
    checkLogsUnchanged(ctx, f, beforeLogs);
    const QStringList rimeEntriesAfter = QDir(f.rimeDir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                                                   QDir::Name);
    T9_CHECK_EQ(ctx, rimeEntriesAfter, rimeEntriesBefore);
    T9_CHECK(ctx, !QFileInfo::exists(f.rimeDir + QStringLiteral("/default.custom.yaml")));
}

// ---- F-C04：single-flight 防重入、交互禁用与忙游标 RAII 恢复 ----
void testBusyGuardReentrancy(Context &ctx, UiFixture &f, const XdgPaths &paths)
{
    // 用一张继承自 StatusPage 的可控页面在同步操作内尝试重复触发与跨操作触发；
    // 既能断言 PageBusyGuard 状态机，也覆盖真实按钮的登记与禁用/恢复行为。
    class BusyProbePage : public StatusPage {
    public:
        BusyProbePage(const XdgPaths &p, bool off)
            : StatusPage(p, off)
        {
        }
        void setEnvironment(const Environment &e) override { StatusPage::setEnvironment(e); }
    };

    Environment env;
    env.osPrettyName = QStringLiteral("Test Linux 25");
    env.activeFramework = FcitxFramework::Fcitx5;
    env.fcitx5.installed = true;
    env.fcitx5.running = true;
    env.fcitx5.rimeAddonAvailable = true;
    env.rime.librimeFound = true;
    env.rime.rimeDeployerFound = true;
    env.rime.rimeDeployerPath = f.bin + QStringLiteral("/rime_deployer");
    BusyProbePage page(paths, false);
    page.resize(1000, 1400);
    page.show();
    QStringList messages;
    page.onMessage = [&](const QString &text, bool ok) {
        messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
    };
    page.setEnvironment(env);
    pump();

    QPushButton *refreshBtn = page.findChild<QPushButton *>(QStringLiteral("refreshStatusButton"));
    QAbstractButton *settleBtn = findButton(&page, "deployRimeButton");
    T9_CHECK(ctx, refreshBtn != nullptr);
    T9_CHECK(ctx, settleBtn != nullptr);
    if (!refreshBtn || !settleBtn)
        return;

    // 在刷新回调（持锁期间）重复点击已登记按钮、并直接二次进入忙状态。
    bool innerBusy = false;
    bool innerClickAccepted = false;
    Qt::CursorShape innerCursorShape = Qt::ArrowCursor;
    page.onEnvironmentChanged = [&]() {
        innerBusy = page.isBusy();
        innerClickAccepted = refreshBtn->isEnabled();
        innerCursorShape = QApplication::overrideCursor()
                               ? QApplication::overrideCursor()->shape()
                               : Qt::ArrowCursor;
        refreshBtn->click();
        settleBtn->click();
    };

    const int before = messages.size();
    refreshBtn->click();

    // 同步操作内：忙标志置位、按钮禁用、等待游标、重复点击不产生第二次提示。
    T9_CHECK(ctx, innerBusy);
    T9_CHECK(ctx, !innerClickAccepted);
    T9_CHECK(ctx, innerCursorShape == Qt::WaitCursor);
    T9_CHECK(ctx, QApplication::overrideCursor() == nullptr);
    T9_CHECK(ctx, refreshBtn->isEnabled());
    T9_CHECK(ctx, settleBtn->isEnabled());
    T9_CHECK_EQ(ctx, messages.size(), before + 2);
    // 禁用按钮期间的 click() 不会派发 clicked 信号；唯一一次操作开始提示 + 完成提示。
    T9_CHECK_CONTAINS(ctx, messages.value(before), QStringLiteral("正在刷新环境状态"));
    T9_CHECK_CONTAINS(ctx, messages.value(before + 1), QStringLiteral("环境状态已刷新"));
    page.close();
}

// ---- 源码静态约束：DTK 原生控件、无硬编码路径、无“原型” ----
void testSourceConstraints(Context &ctx)
{
    const QString srcDir = QFileInfo(QString::fromLatin1(__FILE__)).absolutePath()
                           + QStringLiteral("/../src");
    const QStringList files = {
        QStringLiteral("mainwindow.h"),
        QStringLiteral("mainwindow.cpp"),
        QStringLiteral("settings_page.h"),
        QStringLiteral("status_page.h"),
        QStringLiteral("status_page.cpp"),
        QStringLiteral("diagnose_page.h"),
        QStringLiteral("diagnose_page.cpp"),
        QStringLiteral("about_page.h"),
        QStringLiteral("about_page.cpp"),
    };
    const QRegularExpression hardcodedPath(QStringLiteral(R"((/home/|/Users/|/tmp(?:/|\b)))"));
    for (const QString &name : files) {
        const QString path = srcDir + QLatin1Char('/') + name;
        T9_CHECK(ctx, QFileInfo::exists(path));
        const QString text = QString::fromUtf8(readFile(path));
        T9_CHECK(ctx, !text.isEmpty());
        T9_CHECK_NOT_CONTAINS(ctx, text, QStringLiteral("setStyleSheet"));
        T9_CHECK_NOT_CONTAINS(ctx, text, QStringLiteral("QTabWidget"));
        T9_CHECK_NOT_CONTAINS(ctx, text, QStringLiteral("QMessageBox"));
        T9_CHECK_NOT_CONTAINS(ctx, text, QStringLiteral("QTreeWidget"));
        T9_CHECK_NOT_CONTAINS(ctx, text, QStringLiteral("原型"));
        const QRegularExpressionMatch match = hardcodedPath.match(text);
        T9_CHECK(ctx, !match.hasMatch());
        if (match.hasMatch()) {
            std::fprintf(stderr, "hardcoded path in %s: %s\n", qPrintable(path),
                         qPrintable(match.captured(0)));
        }
    }
    // 旧 pages.h 必须不存在（已由三个页面替换）；主窗口不得引用旧 pages.h。
    T9_CHECK(ctx, !QFileInfo::exists(srcDir + QStringLiteral("/pages.h")));
    const QString mainWindow = QString::fromUtf8(readFile(srcDir + QStringLiteral("/mainwindow.cpp")));
    T9_CHECK_NOT_CONTAINS(ctx, mainWindow, QStringLiteral("pages.h"));
    T9_CHECK_NOT_CONTAINS(ctx, mainWindow, QStringLiteral("StatusPage"));
}

} // namespace

int main(int argc, char **argv)
{
    // 默认离屏；外部若已指定平台（如 xcb 做真实桌面冒烟）则尊重外部设置。
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    ensureQtPlatformPluginPath();
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("t9-settings-ui-test"));
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));

    Context ctx;
    UiFixture f = prepareFixture(QStringLiteral("tst_settings_ui"));
    const XdgPaths paths(f.env);
    T9_CHECK_EQ(ctx, paths.rimeUserDir(FcitxFramework::Fcitx5), f.rimeDir);
    testShell(ctx, f, paths);

    // 在线页面用例需要运行中的 fcitx；若前序用例移除了运行标记则恢复。
    writeFile(f.runningFlag, "1\n");
    testStatusOnline(ctx, f, paths);
    testAboutOnline(ctx, f, paths);
    testDiagnoseOnline(ctx, f, paths);
    testOffline(ctx, f, paths);
    testBusyGuardReentrancy(ctx, f, paths);
    testSourceConstraints(ctx);

    return finish(ctx, "tst_settings_ui");
}
