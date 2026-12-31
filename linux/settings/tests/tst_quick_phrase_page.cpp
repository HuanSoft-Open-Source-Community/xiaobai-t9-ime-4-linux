// SPDX-License-Identifier: GPL-3.0-or-later
// 快捷短语词库与页面测试：词库事务读写、标记/符号链接校验、控件双向映射、
// 保存后复用 Rime 部署/重载、离线与未识别框架禁用、部署失败如实提示。
#include "../../tests/test_support.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QImage>
#include <QLabel>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QThread>

#include <DApplication>
#include <DIconButton>
#include <DLineEdit>
#include <DLabel>

#include "quick_phrase_page.h"
#include "quick_phrase_store.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

using namespace t9;
using namespace t9test;
using Dtk::Widget::DIconButton;
using Dtk::Widget::DLineEdit;

namespace {

constexpr int kQuickPhraseAnimationWaitMs = 260;

struct Fixture {
    QString root;
    QString sysroot;
    QString bin;
    QString rimeDir;
    QString sharedDir;
    QString dictPath;
    QString deployerLog;
    QString reloadLog;
    QProcessEnvironment env;
};

Fixture prepareFixture(const QString &name)
{
    Fixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + QStringLiteral("/sysroot");
    f.bin = f.root + QStringLiteral("/bin");
    f.rimeDir = f.root + QStringLiteral("/xdg-data/fcitx5/rime");
    f.sharedDir = f.sysroot + QStringLiteral("/usr/share/rime-data");
    f.dictPath = f.rimeDir + QStringLiteral("/dicts/xiaobai_quick_phrase.dict.yaml");
    f.deployerLog = f.root + QStringLiteral("/deployer.log");
    f.reloadLog = f.root + QStringLiteral("/reload.log");

    writeFile(f.sysroot + QStringLiteral("/etc/os-release"),
              "PRETTY_NAME=\"Test Linux 25\"\nVERSION_ID=\"25\"\nID=testlinux\n");
    writeFile(f.sharedDir + QStringLiteral("/default.yaml"), "schema_list: []\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/addon/rime.conf"), "[Addon]\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/inputmethod/rime.conf"), "[InputMethod]\n");

    writeScript(f.bin + QStringLiteral("/fcitx5-remote"),
                QStringLiteral("echo \"$*\" >> %1\n"
                               "case \"$1\" in\n"
                               "  -n) echo rime; exit 0 ;;\n"
                               "  --check) exit 0 ;;\n"
                               "  -r) exit 0 ;;\n"
                               "esac\n"
                               "exit 0\n")
                    .arg(shellQuote(f.reloadLog))
                    .toUtf8());
    writeScript(f.bin + QStringLiteral("/fcitx5"),
                QStringLiteral("echo \"$*\" >> %1\nexit 0\n").arg(shellQuote(f.reloadLog)).toUtf8());
    writeScript(f.bin + QStringLiteral("/rime_deployer"),
                QStringLiteral("echo \"$*\" >> %1\nexit 0\n").arg(shellQuote(f.deployerLog)).toUtf8());
    writeScript(f.bin + QStringLiteral("/pkexec"), "exit 0\n");

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    return f;
}

Environment makeEnvironment(const Fixture &f, FcitxFramework framework = FcitxFramework::Fcitx5)
{
    Environment e;
    e.osPrettyName = QStringLiteral("Test Linux 25");
    e.osVersionId = QStringLiteral("25");
    e.activeFramework = framework;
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

int logLines(const QString &path)
{
    const QString text = QString::fromUtf8(readFile(path));
    int lines = 0;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty()) {
            ++lines;
        }
    }
    return lines;
}

QString logText(const QString &path)
{
    return QString::fromUtf8(readFile(path));
}

struct AnimationProbe {
    bool sawIntermediateButtonWidth = false;
    bool sawIntermediateOpacity = false;
    int minEditWidth = 0;
    int maxEditWidth = 0;
    int samples = 0;
};

/// 直接采样动画属性随时间的中间值，不依赖测试机/离屏平台实际合成渲染动画帧。
AnimationProbe sampleAnimation(DLineEdit *edit, DIconButton *button, int fullButtonWidth, int ms)
{
    AnimationProbe probe;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        const int width = button->maximumWidth();
        qreal opacity = 0.0;
        if (auto *effect = qobject_cast<QGraphicsOpacityEffect *>(button->graphicsEffect())) {
            opacity = effect->opacity();
        }
        if (width > 0 && width < fullButtonWidth) {
            probe.sawIntermediateButtonWidth = true;
        }
        if (opacity > 0.0 && opacity < 1.0) {
            probe.sawIntermediateOpacity = true;
        }
        const int editWidth = edit->width();
        if (probe.samples == 0) {
            probe.minEditWidth = editWidth;
            probe.maxEditWidth = editWidth;
        } else {
            probe.minEditWidth = qMin(probe.minEditWidth, editWidth);
            probe.maxEditWidth = qMax(probe.maxEditWidth, editWidth);
        }
        ++probe.samples;
        QThread::msleep(5);
    }
    return probe;
}

bool hasVisibleLabelContaining(QWidget *root, const QString &needle)
{
    const QList<QLabel *> labels = root->findChildren<QLabel *>();
    for (QLabel *label : labels) {
        if (label->isVisible() && label->text().contains(needle)) {
            return true;
        }
    }
    return false;
}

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
            qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", (plugins + QStringLiteral("/platforms")).toUtf8());
            return;
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    ensureQtPlatformPluginPath();
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("t9-settings-test"));
    app.setOrganizationName(QStringLiteral("xiaobai-t9"));

    Context ctx;
    Fixture f = prepareFixture(QStringLiteral("tst_quick_phrase_page"));
    const XdgPaths paths(f.env);
    const Environment env = makeEnvironment(f);
    const QString deployLog = f.deployerLog;
    const QString reloadLog = f.reloadLog;

    // ================= A. 词库核心：模板、规范校验与事务保存 =================
    {
        QuickPhraseStore store(paths, FcitxFramework::Fcitx5);
        T9_CHECK_EQ(ctx, store.filePath(), f.dictPath);

        const QuickPhraseLoadResult missing = store.load();
        T9_CHECK(ctx, missing.ok);
        T9_CHECK(ctx, !missing.exists);
        T9_CHECK_EQ(ctx, missing.path, f.dictPath);
        T9_CHECK(ctx, missing.phrases == QuickPhrases());

        QuickPhrases invalid;
        QuickPhrases normalized;
        QString error;
        invalid.entries[0] = QStringLiteral("含\t制表符");
        T9_CHECK(ctx, !QuickPhraseStore::normalize(invalid, &normalized, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("制表符"));
        invalid.entries[0] = QStringLiteral("含\n换行");
        T9_CHECK(ctx, !QuickPhraseStore::normalize(invalid, &normalized, &error));
        invalid.entries[0] = QStringLiteral("#井号开头");
        T9_CHECK(ctx, !QuickPhraseStore::normalize(invalid, &normalized, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("#"));

        QuickPhrases phrases;
        phrases.entries[0] = QStringLiteral("  你好  ");
        phrases.entries[8] = QStringLiteral("世界");
        T9_CHECK(ctx, QuickPhraseStore::normalize(phrases, &normalized, &error));
        T9_CHECK_EQ(ctx, normalized.entries[0], QStringLiteral("你好"));

        const QuickPhraseSaveResult first = store.save(phrases);
        T9_CHECK(ctx, first.ok);
        T9_CHECK(ctx, first.changed);
        T9_CHECK_EQ(ctx, first.path, f.dictPath);
        T9_CHECK(ctx, first.changedPaths.contains(f.dictPath));
        const QString saved = QString::fromUtf8(readFile(f.dictPath));
        T9_CHECK_CONTAINS(ctx, saved, QStringLiteral("name: xiaobai_quick_phrase"));
        T9_CHECK_CONTAINS(ctx, saved, QStringLiteral("#quick phrase\n"));
        T9_CHECK_CONTAINS(ctx, saved, QStringLiteral("你好\t7661\n"));
        T9_CHECK_CONTAINS(ctx, saved, QStringLiteral("世界\t7669\n"));

        const QuickPhraseLoadResult loaded = store.load();
        T9_CHECK(ctx, loaded.ok);
        T9_CHECK(ctx, loaded.exists);
        T9_CHECK_EQ(ctx, loaded.phrases.entries[0], QStringLiteral("你好"));
        T9_CHECK_EQ(ctx, loaded.phrases.entries[8], QStringLiteral("世界"));
        T9_CHECK(ctx, loaded.phrases.entries[1].isEmpty());

        const QuickPhraseSaveResult unchanged = store.save(phrases);
        T9_CHECK(ctx, unchanged.ok);
        T9_CHECK(ctx, !unchanged.changed);
        T9_CHECK_EQ(ctx, QString::fromUtf8(readFile(f.dictPath)), saved);

        // 保留 #quick phrase 之前的用户注释，清空被移除槽位。
        writeFile(f.dictPath,
                  "---\n"
                  "name: xiaobai_quick_phrase\n"
                  "version: \"2025-04-02\"\n"
                  "sort: original\n"
                  "columns: [text, code]\n"
                  "...\n"
                  "# user comment before marker\n"
                  "#quick phrase\n"
                  "旧短语\t7661\n"
                  "残留\t7662\n");
        QuickPhrases replacement;
        replacement.entries[1] = QStringLiteral("新的短语");
        const QuickPhraseSaveResult replaced = store.save(replacement);
        T9_CHECK(ctx, replaced.ok && replaced.changed);
        const QString replacedText = QString::fromUtf8(readFile(f.dictPath));
        T9_CHECK_CONTAINS(ctx, replacedText, QStringLiteral("# user comment before marker\n"));
        T9_CHECK_CONTAINS(ctx, replacedText, QStringLiteral("新的短语\t7662\n"));
        T9_CHECK_NOT_CONTAINS(ctx, replacedText, QStringLiteral("旧短语"));
        T9_CHECK_NOT_CONTAINS(ctx, replacedText, QStringLiteral("残留"));

        // 缺少标记：读取与保存都明确失败，且不破坏原文件。
        const QByteArray malformed("name: xiaobai_quick_phrase\n测试\t7661\n");
        writeFile(f.dictPath, malformed);
        const QuickPhraseLoadResult badLoad = store.load();
        T9_CHECK(ctx, !badLoad.ok);
        T9_CHECK_CONTAINS(ctx, badLoad.error, QStringLiteral("#quick phrase"));
        const QuickPhraseSaveResult badSave = store.save(replacement);
        T9_CHECK(ctx, !badSave.ok);
        T9_CHECK_CONTAINS(ctx, badSave.error, QStringLiteral("#quick phrase"));
        T9_CHECK_EQ(ctx, readFile(f.dictPath), malformed);

        // 符号链接目标拒绝读取与写入。
        const QString realTarget = f.root + QStringLiteral("/real-quick.dict.yaml");
        writeFile(realTarget, QByteArray("keep\n"));
        QFile::remove(f.dictPath);
        T9_CHECK(ctx, QFile::link(realTarget, f.dictPath));
        const QuickPhraseLoadResult linkLoad = store.load();
        T9_CHECK(ctx, !linkLoad.ok);
        T9_CHECK_CONTAINS(ctx, linkLoad.error, QStringLiteral("符号链接"));
        const QuickPhraseSaveResult linkSave = store.save(replacement);
        T9_CHECK(ctx, !linkSave.ok);
        T9_CHECK_CONTAINS(ctx, linkSave.error, QStringLiteral("符号链接"));
        T9_CHECK_EQ(ctx, readFile(realTarget), QByteArray("keep\n"));
        QFile::remove(f.dictPath);

        // 重新准备已存在词库，供页面测试使用。
        QuickPhrases initial;
        initial.entries[0] = QStringLiteral("旧短语");
        const QuickPhraseSaveResult setup = store.save(initial);
        T9_CHECK(ctx, setup.ok && setup.changed);
    }

    // ================= B. 页面：读取、保存部署、校验失败与重载 =================
    {
        QuickPhrasePage page(paths, false);
        page.resize(900, 900);
        page.show();
        QStringList messages;
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        QPushButton *saveBtn = page.findChild<QPushButton *>(QStringLiteral("quickPhraseSaveButton"));
        QPushButton *reloadBtn = page.findChild<QPushButton *>(QStringLiteral("quickPhraseReloadButton"));
        DLineEdit *edit1 = page.findChild<DLineEdit *>(QStringLiteral("quickPhraseEdit1"));
        DLineEdit *edit2 = page.findChild<DLineEdit *>(QStringLiteral("quickPhraseEdit2"));
        DIconButton *clear1 =
            page.findChild<DIconButton *>(QStringLiteral("quickPhraseClearButton1"));
        DIconButton *clear2 =
            page.findChild<DIconButton *>(QStringLiteral("quickPhraseClearButton2"));
        T9_CHECK(ctx, saveBtn && reloadBtn && edit1 && edit2 && clear1 && clear2);
        if (!saveBtn || !reloadBtn || !edit1 || !edit2 || !clear1 || !clear2) {
            return finish(ctx, "tst_quick_phrase_page");
        }
        T9_CHECK(ctx, saveBtn->isEnabled());
        T9_CHECK(ctx, reloadBtn->isEnabled());
        T9_CHECK(ctx, edit1->isEnabled());
        T9_CHECK_EQ(ctx, edit1->text(), QStringLiteral("旧短语"));
        T9_CHECK(ctx, hasVisibleLabelContaining(&page, QStringLiteral("xiaobai_quick_phrase.dict.yaml")));

        // 清空按钮：仅在有文字时出现，图标/动画存在，点击清空并联动文本框宽度避让。
        T9_CHECK(ctx, !clear1->icon().isNull());
        T9_CHECK(ctx, clear1->graphicsEffect() != nullptr);
        T9_CHECK(ctx, page.findChildren<QPropertyAnimation *>().size()
                           >= kQuickPhraseSlotCount * 2);
        T9_CHECK(ctx, clear1->isVisible());
        T9_CHECK(ctx, !clear2->isVisible());
        T9_CHECK(ctx, clear1->maximumWidth() > 0);
        T9_CHECK_EQ(ctx, clear2->maximumWidth(), 0);

        const int fullButtonWidth = clear1->maximumWidth();
        T9_CHECK(ctx, fullButtonWidth > 0);
        const int edit2FullWidth = edit2->width();
        T9_CHECK(ctx, edit2FullWidth > 0);
        edit2->setText(QStringLiteral("等待清空的短语"));
        T9_CHECK(ctx, clear2->isVisible());
        const AnimationProbe expand =
            sampleAnimation(edit2, clear2, fullButtonWidth, kQuickPhraseAnimationWaitMs);
        T9_CHECK(ctx, expand.sawIntermediateButtonWidth);
        T9_CHECK(ctx, expand.sawIntermediateOpacity);
        T9_CHECK(ctx, expand.samples >= 2);
        T9_CHECK(ctx, clear2->isVisible());
        T9_CHECK(ctx, clear2->width() > 0);
        T9_CHECK_EQ(ctx, clear2->maximumWidth(), fullButtonWidth);
        const int edit2FilledWidth = edit2->width();
        T9_CHECK(ctx, edit2FilledWidth < edit2FullWidth);
        T9_CHECK(ctx, expand.maxEditWidth > edit2FilledWidth);

        clear2->click();
        T9_CHECK(ctx, edit2->text().isEmpty());
        const AnimationProbe collapse =
            sampleAnimation(edit2, clear2, fullButtonWidth, kQuickPhraseAnimationWaitMs);
        T9_CHECK(ctx, collapse.sawIntermediateButtonWidth);
        T9_CHECK(ctx, collapse.sawIntermediateOpacity);
        T9_CHECK(ctx, collapse.samples >= 2);
        T9_CHECK(ctx, !clear2->isVisible());
        T9_CHECK_EQ(ctx, clear2->maximumWidth(), 0);
        T9_CHECK(ctx, edit2->width() > edit2FilledWidth);
        T9_CHECK(ctx, collapse.minEditWidth < edit2FullWidth);

        const int deployBefore = logLines(deployLog);
        const int reloadBefore = logLines(reloadLog);
        edit1->setText(QStringLiteral("新的短语"));
        edit2->setText(QStringLiteral("第二条"));
        saveBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

        const QString dictText = QString::fromUtf8(readFile(f.dictPath));
        T9_CHECK_CONTAINS(ctx, dictText, QStringLiteral("新的短语\t7661\n"));
        T9_CHECK_CONTAINS(ctx, dictText, QStringLiteral("第二条\t7662\n"));
        T9_CHECK_NOT_CONTAINS(ctx, dictText, QStringLiteral("旧短语"));
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBefore + 1);
        T9_CHECK_CONTAINS(ctx, logText(deployLog), QStringLiteral("--build"));
        T9_CHECK(ctx, logLines(reloadLog) > reloadBefore);
        T9_CHECK_CONTAINS(ctx, logText(reloadLog), QStringLiteral("-r"));
        T9_CHECK(ctx, !messages.isEmpty() && messages.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK(ctx, hasVisibleLabelContaining(&page, QStringLiteral("成功：保存快捷短语")));

        // 非法输入：阻止保存与部署，保留已落盘内容。
        const int deployBeforeInvalid = logLines(deployLog);
        edit1->setText(QStringLiteral("#非法"));
        saveBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeInvalid);
        T9_CHECK(ctx, !messages.isEmpty() && messages.last().startsWith(QStringLiteral("fail:失败：")));
        T9_CHECK_CONTAINS(ctx, messages.last(), QStringLiteral("快捷短语无效"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.dictPath)), QStringLiteral("新的短语\t7661"));

        // 重新读取丢弃未保存修改。
        edit1->setText(QStringLiteral("未保存"));
        reloadBtn->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        T9_CHECK_EQ(ctx, edit1->text(), QStringLiteral("新的短语"));
        T9_CHECK(ctx, messages.last().startsWith(QStringLiteral("ok:成功：")));
        T9_CHECK(ctx, page.phrasesFromWidgets().entries[1] == QStringLiteral("第二条"));
        page.close();

        // 离线模式：只读展示，控件与保存禁用，点击不写盘不部署。
        QuickPhrasePage offlinePage(paths, true);
        offlinePage.show();
        offlinePage.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QPushButton *offlineSave = offlinePage.findChild<QPushButton *>(QStringLiteral("quickPhraseSaveButton"));
        QPushButton *offlineReload = offlinePage.findChild<QPushButton *>(QStringLiteral("quickPhraseReloadButton"));
        DLineEdit *offlineEdit1 = offlinePage.findChild<DLineEdit *>(QStringLiteral("quickPhraseEdit1"));
        DIconButton *offlineClear1 =
            offlinePage.findChild<DIconButton *>(QStringLiteral("quickPhraseClearButton1"));
        T9_CHECK(ctx, offlineSave && offlineReload && offlineEdit1 && offlineClear1);
        if (offlineSave && offlineReload && offlineEdit1 && offlineClear1) {
            T9_CHECK(ctx, !offlineSave->isEnabled());
            T9_CHECK(ctx, offlineReload->isEnabled());
            T9_CHECK(ctx, !offlineEdit1->isEnabled());
            T9_CHECK(ctx, offlineClear1->isVisible());
            T9_CHECK(ctx, !offlineClear1->isEnabled());
            T9_CHECK_EQ(ctx, offlineEdit1->text(), QStringLiteral("新的短语"));
            const int deployBeforeOffline = logLines(deployLog);
            const QByteArray contentBeforeOffline = readFile(f.dictPath);
            offlineSave->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            T9_CHECK_EQ(ctx, logLines(deployLog), deployBeforeOffline);
            T9_CHECK_EQ(ctx, readFile(f.dictPath), contentBeforeOffline);
        }
        offlinePage.close();

        // 未识别框架：控件与保存禁用，重新读取如实报失败。
        Environment unknown = env;
        unknown.activeFramework = FcitxFramework::Unknown;
        QuickPhrasePage unknownPage(paths, false);
        unknownPage.show();
        QStringList unknownMessages;
        unknownPage.onMessage = [&](const QString &text, bool ok) {
            unknownMessages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        unknownPage.setEnvironment(unknown);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QPushButton *unknownSave =
            unknownPage.findChild<QPushButton *>(QStringLiteral("quickPhraseSaveButton"));
        QPushButton *unknownReload =
            unknownPage.findChild<QPushButton *>(QStringLiteral("quickPhraseReloadButton"));
        T9_CHECK(ctx, unknownSave && unknownReload);
        T9_CHECK(ctx, !unknownSave->isEnabled());
        T9_CHECK(ctx, unknownReload->isEnabled());
        T9_CHECK(ctx, hasVisibleLabelContaining(&unknownPage, QStringLiteral("未识别输入法框架")));
        unknownReload->click();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        T9_CHECK(ctx, !unknownMessages.isEmpty()
                        && unknownMessages.last().startsWith(QStringLiteral("fail:失败：")));
        unknownPage.close();
    }

    // ================= C. 部署失败如实提示（文件保留、不吞错） =================
    {
        writeScript(f.bin + QStringLiteral("/rime_deployer"),
                    QStringLiteral("echo \"$*\" >> %1\n"
                                   "echo \"deploy boom\" >&2\n"
                                   "exit 1\n")
                        .arg(shellQuote(deployLog))
                        .toUtf8());
        QuickPhrasePage page(paths, false);
        page.show();
        QStringList messages;
        page.onMessage = [&](const QString &text, bool ok) {
            messages << (ok ? QStringLiteral("ok:") : QStringLiteral("fail:")) + text;
        };
        page.setEnvironment(env);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        QPushButton *saveBtn = page.findChild<QPushButton *>(QStringLiteral("quickPhraseSaveButton"));
        DLineEdit *edit3 = page.findChild<DLineEdit *>(QStringLiteral("quickPhraseEdit3"));
        T9_CHECK(ctx, saveBtn && edit3);
        if (saveBtn && edit3) {
            edit3->setText(QStringLiteral("第三条"));
            saveBtn->click();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            T9_CHECK(ctx, !messages.isEmpty() && messages.last().startsWith(QStringLiteral("fail:失败：")));
            T9_CHECK_CONTAINS(ctx, messages.last(), QStringLiteral("Rime 部署失败"));
            T9_CHECK_CONTAINS(ctx, messages.last(), QStringLiteral("已保留但未生效"));
            T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.dictPath)),
                              QStringLiteral("第三条\t7663\n"));
            T9_CHECK(ctx, saveBtn->isEnabled());
        }
        page.close();
    }

    return finish(ctx, "tst_quick_phrase_page");
}
