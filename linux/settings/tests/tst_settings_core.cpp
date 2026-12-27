// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心业务层测试：SettingsStore / SettingsService / Diagnostics。
// 全部写入与命令执行都隔离在 T9_TEST_TMP 下的夹具目录中。
#include "../../tests/test_support.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#include "diagnostics.h"
#include "settings_service.h"
#include "settings_store.h"
#include "t9linux/app_identity.h"
#include "t9linux/environment.h"
#include "t9linux/rime_patch.h"
#include "t9linux/xdg_paths.h"

using namespace t9;
using namespace t9test;

namespace {

struct Fixture {
    QString root;
    QString sysroot;
    QString bin;
    QString shared;
    QProcessEnvironment env;
};

// onboard 通过 QProcess::startDetached 异步启动，夹具脚本落盘存在延迟，轮询等待。
QString waitForFileContains(const QString &path, const QString &needle, int timeoutMs = 4000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        const QString text = QString::fromUtf8(readFile(path));
        if (text.contains(needle))
            return text;
        QThread::msleep(20);
    }
    return QString::fromUtf8(readFile(path));
}

Fixture makeFixture(const QString &name)
{
    Fixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + QStringLiteral("/sysroot");
    f.bin = f.root + QStringLiteral("/bin");
    f.shared = f.sysroot + QStringLiteral("/usr/share/rime-data");

    writeFile(f.sysroot + QStringLiteral("/etc/os-release"),
              "PRETTY_NAME=\"Test Linux 25\"\nVERSION_ID=\"25\"\nID=testlinux\n");
    writeFile(f.shared + QStringLiteral("/default.yaml"), "schema_list: []\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/fcitx5/addon/rime.conf"), "[Addon]\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/opencc/t2s.json"), "{}\n");
    writeFile(f.sysroot + QStringLiteral("/usr/share/onboard/layouts/Phone.onboard"), "<layout/>\n");

    // 假 fcitx5-remote：所有调用记录到 remote.log；--check/-r/-s rime 成功，-n 输出 rime。
    writeScript(f.bin + QStringLiteral("/fcitx5-remote"),
                QStringLiteral("echo \"$*\" >> %1\n"
                               "case \"$1\" in\n"
                               "  -n) echo rime; exit 0 ;;\n"
                               "  --check) exit 0 ;;\n"
                               "  -r) exit 0 ;;\n"
                               "  -s) [ \"$2\" = rime ] && exit 0; exit 2 ;;\n"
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
    // 假部署安装器：方案启用、依赖/方案安装由 t9-installer 负责，控制中心只负责启动入口。
    writeScript(f.bin + QStringLiteral("/") + app_identity::installerExecutableName(),
                QStringLiteral("echo \"started $*\" >> %1\nexit 0\n")
                    .arg(shellQuote(f.root + QStringLiteral("/installer.log")))
                    .toUtf8());

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    return f;
}

Environment makeEnvironment(const Fixture &f)
{
    Environment e;
    e.osPrettyName = QStringLiteral("Test Linux 25");
    e.activeFramework = FcitxFramework::Fcitx5;
    e.qtRuntimeVersion = QStringLiteral("fixture");
    e.dtkVersion = QStringLiteral("fixture");
    e.fcitx5.installed = true;
    e.fcitx5.running = true;
    e.fcitx5.rimeAddonAvailable = true;
    e.fcitx5.addonDetail = QStringLiteral("fixture: fcitx5-rime");
    e.fcitx5.binaryPath = f.bin + QStringLiteral("/fcitx5");
    e.fcitx5.remotePath = f.bin + QStringLiteral("/fcitx5-remote");
    e.rime.rimeSharedDataDirs << f.shared;
    e.rime.rimeSharedDefaultFound = true;
    e.rime.librimeFound = true;
    e.rime.librimeVersion = QStringLiteral("fixture");
    e.rime.librimeLibraryPath = f.sysroot + QStringLiteral("/usr/lib/librime.so.1");
    e.rime.rimePlugins << QStringLiteral("lua");
    e.rime.rimeDeployerFound = true;
    e.rime.rimeDeployerPath = f.bin + QStringLiteral("/rime_deployer");
    e.onboard.installed = true;
    e.onboard.binaryPath = f.bin + QStringLiteral("/onboard");
    e.onboard.layoutsDir = f.sysroot + QStringLiteral("/usr/share/onboard/layouts");
    e.onboard.layouts << QStringLiteral("Phone");
    return e;
}

QString scalar(const QString &path, const QString &key, bool *found = nullptr)
{
    const QByteArray content = readFile(path);
    return SettingsStore::patchScalar(content, key, found);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Context ctx;

    Fixture f = makeFixture(QStringLiteral("tst_settings_core"));
    const XdgPaths paths(f.env);
    const Environment envInfo = makeEnvironment(f);
    const QString rimeDir = f.root + QStringLiteral("/xdg-data/fcitx5/rime");

    // ---------- Unknown 框架：不做任何猜测 ----------
    {
        const SettingsStore unknown(paths, FcitxFramework::Unknown);
        T9_CHECK(ctx, !unknown.isAvailable());
        T9_CHECK_EQ(ctx, unknown.rimeUserDir(), QString());
        const SettingsLoadResult loaded = unknown.load();
        T9_CHECK(ctx, !loaded.ok);
        T9_CHECK_CONTAINS(ctx, loaded.error, QStringLiteral("未检测到 fcitx 框架"));

        SettingsService svc(paths, envInfo);
        T9_CHECK(ctx, svc.isSupported());
        SettingsService unknownSvc(paths, Environment());
        T9_CHECK(ctx, !unknownSvc.isSupported());
        const ApplySettingsResult applied = unknownSvc.applySettings(T9Settings::defaults(), false, false);
        T9_CHECK(ctx, !applied.ok);
        T9_CHECK_CONTAINS(ctx, applied.detail, QStringLiteral("未检测到"));
    }

    // ---------- fcitx5 / fcitx4 用户目录与默认值 ----------
    {
        const SettingsStore store5(paths, FcitxFramework::Fcitx5);
        T9_CHECK(ctx, store5.isAvailable());
        T9_CHECK_EQ(ctx, store5.rimeUserDir(), rimeDir);
        T9_CHECK_EQ(ctx, store5.schemaCustomPath(), rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"));
        T9_CHECK_EQ(ctx, store5.defaultCustomPath(), rimeDir + QStringLiteral("/default.custom.yaml"));
        T9_CHECK_EQ(ctx, store5.bmzsPath(), rimeDir + QStringLiteral("/bmzs.txt"));

        const SettingsLoadResult loaded = store5.load();
        T9_CHECK(ctx, loaded.ok);
        T9_CHECK(ctx, loaded.warnings.isEmpty());
        T9_CHECK(ctx, loaded.settings == T9Settings::defaults());
        T9_CHECK(ctx, loaded.settings.learning);
        T9_CHECK(ctx, loaded.settings.combine);
        T9_CHECK(ctx, loaded.settings.spellingHints);
        T9_CHECK(ctx, !loaded.settings.completion);
        T9_CHECK(ctx, !loaded.settings.digitCode);
        T9_CHECK_EQ(ctx, loaded.settings.pageSize, 9);

        const SettingsStore store4(paths, FcitxFramework::Fcitx4);
        T9_CHECK_EQ(ctx, store4.rimeUserDir(), f.root + QStringLiteral("/xdg-config/fcitx/rime"));
        T9_CHECK_EQ(ctx, store4.rimeUserDir(), paths.rimeUserDir(FcitxFramework::Fcitx4));
    }

    // ---------- normalize 校验 ----------
    {
        T9Settings out;
        QString error;
        T9Settings bad = T9Settings::defaults();
        bad.pageSize = 0;
        T9_CHECK(ctx, !SettingsStore::normalize(bad, &out, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("1"));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("9"));
        bad.pageSize = 10;
        T9_CHECK(ctx, !SettingsStore::normalize(bad, &out, &error));
        bad.pageSize = 1;
        T9_CHECK(ctx, SettingsStore::normalize(bad, &out, &error));
        T9_CHECK_EQ(ctx, out.pageSize, 1);
        T9_CHECK(ctx, out.learning);
    }

    // ---------- 写入设置：保留用户已有补丁内容，只改受管键 ----------
    T9Settings changed;
    changed.learning = false;
    changed.combine = false;
    changed.spellingHints = false;
    changed.completion = true;
    changed.digitCode = true;
    changed.pageSize = 5;
    {
        const SettingsStore store(paths, FcitxFramework::Fcitx5);
        T9_CHECK(ctx, QDir().mkpath(rimeDir));
        writeFile(rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"),
                  "# 用户注释：保留我\n"
                  "patch:\n"
                  "  custom_phrase/dict_file: custom_phrase.txt\n"
                  "  xiaobai/learning: true\n");

        const SettingsApplyResult applied = store.apply(changed);
        T9_CHECK(ctx, applied.ok);
        T9_CHECK(ctx, applied.changed);
        T9_CHECK(ctx, applied.rimeChanged);
        T9_CHECK_EQ(ctx, applied.changedPaths.size(), 3);
        T9_CHECK(ctx, applied.settings == changed);

        const QByteArray schema = readFile(store.schemaCustomPath());
        const QString schemaText = QString::fromUtf8(schema);
        T9_CHECK_CONTAINS(ctx, schemaText, QStringLiteral("# 用户注释：保留我"));
        T9_CHECK_CONTAINS(ctx, schemaText, QStringLiteral("custom_phrase/dict_file: custom_phrase.txt"));
        T9_CHECK_EQ(ctx, scalar(store.schemaCustomPath(), QStringLiteral("xiaobai/learning")),
                    QStringLiteral("false"));
        T9_CHECK_EQ(ctx, scalar(store.schemaCustomPath(), QStringLiteral("xiaobai/combine")),
                    QStringLiteral("false"));
        T9_CHECK_EQ(ctx, scalar(store.schemaCustomPath(), QStringLiteral("translator/spelling_hints")),
                    QStringLiteral("0"));
        T9_CHECK_EQ(ctx, scalar(store.schemaCustomPath(), QStringLiteral("custom_phrase/enable_completion")),
                    QStringLiteral("true"));
        T9_CHECK_EQ(ctx, scalar(store.defaultCustomPath(), QStringLiteral("menu/page_size")),
                    QStringLiteral("5"));
        T9_CHECK_EQ(ctx, QString::fromUtf8(readFile(store.bmzsPath())).trimmed(), QStringLiteral("1"));
        T9_CHECK_EQ(ctx, scalar(store.schemaCustomPath(), QStringLiteral("custom_phrase/dict_file")),
                    QStringLiteral("custom_phrase.txt"));

        const SettingsLoadResult loaded = store.load();
        T9_CHECK(ctx, loaded.ok);
        T9_CHECK(ctx, loaded.warnings.isEmpty());
        T9_CHECK(ctx, loaded.settings == changed);

        // 再次写入相同设置：不应有任何变更。
        const SettingsApplyResult again = store.apply(changed);
        T9_CHECK(ctx, again.ok);
        T9_CHECK(ctx, !again.changed);
        T9_CHECK(ctx, !again.rimeChanged);
        T9_CHECK(ctx, again.changedPaths.isEmpty());

        // 仅改 bmzs.txt（编码展示）：rimeChanged 应为 false。
        T9Settings onlyDigit = changed;
        onlyDigit.digitCode = false;
        const SettingsApplyResult digit = store.apply(onlyDigit);
        T9_CHECK(ctx, digit.ok);
        T9_CHECK(ctx, digit.changed);
        T9_CHECK(ctx, !digit.rimeChanged);
        T9_CHECK_EQ(ctx, digit.changedPaths, QStringList() << store.bmzsPath());
        T9_CHECK_EQ(ctx, QString::fromUtf8(readFile(store.bmzsPath())).trimmed(), QStringLiteral("0"));
    }

    // ---------- 回归（t17）：26 字母映射完整（z→3），algebra 52 条 xform 且无 NUL ----------
    {
        const QString mapping = QStringLiteral("88899944455566611112223333");
        T9_CHECK_EQ(ctx, mapping.size(), 26);

        const T9Settings defaults = T9Settings::defaults();
        const QStringList lines = SettingsStore::algebraLines(defaults);
        int xformCount = 0;
        bool hasNul = false;
        for (const QString &line : lines) {
            if (line.startsWith(QStringLiteral("xform/")))
                ++xformCount;
            if (line.contains(QChar(0)))
                hasNul = true;
        }
        T9_CHECK_EQ(ctx, xformCount, 52);
        T9_CHECK(ctx, !hasNul);
        for (int i = 0; i < 26; ++i) {
            const QChar letter = QLatin1Char(static_cast<char>('a' + i));
            const QChar digit = mapping.at(i);
            // 两条 xform（带 ^ 与不带 ^）都要覆盖该字母，末尾 z 不能落成 NUL。
            T9_CHECK_CONTAINS(ctx, lines, QStringLiteral("xform/^%1/%2/").arg(letter).arg(digit));
            T9_CHECK_CONTAINS(ctx, lines, QStringLiteral("xform/%1/%2/").arg(letter).arg(digit));
        }
        T9_CHECK_CONTAINS(ctx, lines, QStringLiteral("xform/^z/3/"));
        T9_CHECK_CONTAINS(ctx, lines, QStringLiteral("xform/z/3/"));

        T9Settings filter = defaults;
        filter.delimiter = T9DelimiterMode::Filter;
        const QStringList filterLines = SettingsStore::algebraLines(filter);
        int filterXformCount = 0;
        bool filterHasNul = false;
        for (const QString &line : filterLines) {
            if (line.startsWith(QStringLiteral("xform/")))
                ++filterXformCount;
            if (line.contains(QChar(0)))
                filterHasNul = true;
        }
        T9_CHECK_EQ(ctx, filterXformCount, 54);
        T9_CHECK(ctx, !filterHasNul);
        T9_CHECK_CONTAINS(ctx, filterLines, QStringLiteral("xform/^z/3/"));
        T9_CHECK_CONTAINS(ctx, filterLines, QStringLiteral("xform/z/3/"));
        T9_CHECK_CONTAINS(ctx, filterLines, QStringLiteral("xform/^;/7/"));
        T9_CHECK_CONTAINS(ctx, filterLines, QStringLiteral("xform/;/7/"));

        // 落盘内容：52 条 xform（含 z 两条）、无 NUL/替换字符，且保留用户注释与其他键。
        Fixture m = makeFixture(QStringLiteral("tst_settings_mapping"));
        const XdgPaths mPaths(m.env);
        const QString mRimeDir = m.root + QStringLiteral("/xdg-data/fcitx5/rime");
        const SettingsStore mStore(mPaths, FcitxFramework::Fcitx5);
        T9_CHECK(ctx, QDir().mkpath(mRimeDir));
        writeFile(mStore.schemaCustomPath(),
                  "# 用户注释：保留我\n"
                  "patch:\n"
                  "  custom_phrase/dict_file: custom_phrase.txt\n");
        const SettingsApplyResult saved = mStore.apply(defaults);
        T9_CHECK(ctx, saved.ok);
        T9_CHECK(ctx, saved.changed);
        T9_CHECK(ctx, saved.rimeChanged);

        const QByteArray schema = readFile(mStore.schemaCustomPath());
        T9_CHECK(ctx, !schema.contains('\0'));
        const QString schemaText = QString::fromUtf8(schema);
        T9_CHECK(ctx, !schemaText.contains(QChar(0)));
        T9_CHECK(ctx, !schemaText.contains(QChar(0xFFFD)));
        T9_CHECK_EQ(ctx, schemaText.count(QStringLiteral("xform/")), 52);
        T9_CHECK_CONTAINS(ctx, schemaText, QStringLiteral("- xform/^z/3/"));
        T9_CHECK_CONTAINS(ctx, schemaText, QStringLiteral("- xform/z/3/"));
        T9_CHECK_CONTAINS(ctx, schemaText, QStringLiteral("# 用户注释：保留我"));
        T9_CHECK_EQ(ctx, scalar(mStore.schemaCustomPath(), QStringLiteral("custom_phrase/dict_file")),
                    QStringLiteral("custom_phrase.txt"));

        const SettingsLoadResult reloaded = mStore.load();
        T9_CHECK(ctx, reloaded.ok);
        T9_CHECK(ctx, reloaded.warnings.isEmpty());
        T9_CHECK(ctx, reloaded.settings == defaults);
    }

    // ---------- 设置异常值按默认显示并给出 warning ----------
    {
        const SettingsStore store(paths, FcitxFramework::Fcitx5);
        writeFile(store.schemaCustomPath(),
                  "patch:\n"
                  "  xiaobai/learning: maybe\n"
                  "  custom_phrase/enable_completion: true\n");
        writeFile(store.defaultCustomPath(), "patch:\n  menu/page_size: 42\n");
        writeFile(store.bmzsPath(), "x\n");
        const SettingsLoadResult loaded = store.load();
        T9_CHECK(ctx, loaded.ok);
        T9_CHECK(ctx, !loaded.warnings.isEmpty());
        T9_CHECK(ctx, loaded.settings.learning); // 异常值回退默认 true
        T9_CHECK(ctx, loaded.settings.completion);
        T9_CHECK_EQ(ctx, loaded.settings.pageSize, 9);
        T9_CHECK(ctx, !loaded.settings.digitCode);
    }

    // ---------- SettingsService：写入后部署与重载 ----------
    {
        // 重置夹具中的设置文件，回到干净状态再走服务层。
        QDir(rimeDir).removeRecursively();
        QDir().mkpath(rimeDir);
        SettingsService svc(paths, envInfo);

        const ApplySettingsResult applied = svc.applySettings(changed, true, true);
        T9_CHECK(ctx, applied.ok);
        T9_CHECK(ctx, applied.changed);
        T9_CHECK(ctx, applied.rimeChanged);
        T9_CHECK(ctx, applied.deployed);
        T9_CHECK(ctx, applied.reloaded);
        T9_CHECK_CONTAINS(ctx, applied.detail, QStringLiteral("设置已保存"));
        T9_CHECK_CONTAINS(ctx, applied.detail, QStringLiteral("Rime 已重新部署"));
        T9_CHECK_CONTAINS(ctx, applied.detail, QStringLiteral("fcitx 已重载"));
        const QString deployerLog = QString::fromUtf8(readFile(f.root + QStringLiteral("/deployer.log")));
        T9_CHECK_CONTAINS(ctx, deployerLog, QStringLiteral("--build"));
        T9_CHECK_CONTAINS(ctx, deployerLog, rimeDir);
        T9_CHECK_CONTAINS(ctx, deployerLog, f.shared);
        const QString remoteLog = QString::fromUtf8(readFile(f.root + QStringLiteral("/remote.log")));
        T9_CHECK_CONTAINS(ctx, remoteLog, QStringLiteral("--check"));
        T9_CHECK_CONTAINS(ctx, remoteLog, QStringLiteral("-r"));

        // 只改编码展示：不触发部署。
        QFile::remove(f.root + QStringLiteral("/deployer.log"));
        T9Settings onlyDigit = changed;
        onlyDigit.digitCode = false;
        const ApplySettingsResult digit = svc.applySettings(onlyDigit, true, true);
        T9_CHECK(ctx, digit.ok);
        T9_CHECK(ctx, digit.changed);
        T9_CHECK(ctx, !digit.rimeChanged);
        T9_CHECK(ctx, !digit.deployed);
        T9_CHECK(ctx, !digit.reloaded);
        T9_CHECK_CONTAINS(ctx, digit.detail, QStringLiteral("无需重新部署"));
        T9_CHECK(ctx, !QFileInfo::exists(f.root + QStringLiteral("/deployer.log")));

        // 相同设置：不写入、不部署。
        const ApplySettingsResult noop = svc.applySettings(onlyDigit, true, true);
        T9_CHECK(ctx, noop.ok);
        T9_CHECK(ctx, !noop.changed);
        T9_CHECK_CONTAINS(ctx, noop.detail, QStringLiteral("设置未变化"));
    }

    // ---------- Diagnostics：缺失项、修复动作、方案启用边界的安装器入口 ----------
    {
        SettingsService svc(paths, envInfo);
        // 让 Rime 目录回到初始：删除受管文件。
        QDir(rimeDir).removeRecursively();
        QDir().mkpath(rimeDir);

        Diagnostics diag(paths, envInfo);
        const DiagnosticReport before = diag.collect(false);
        // 控制中心不再提供 enable-schema；方案启用属于部署安装器，诊断只给出安装器入口。
        T9_CHECK(ctx, before.hasAction(QStringLiteral("open-installer")));
        T9_CHECK(ctx, !before.hasAction(QStringLiteral("enable-schema")));
        T9_CHECK(ctx, before.hasErrors());
        T9_CHECK(ctx, before.hasAction(QStringLiteral("deploy-rime")) == false);
        T9_CHECK(ctx, before.hasAction(QStringLiteral("start-onboard")) == false);
        bool sawSchemeFilesError = false;
        bool sawOfflineRunning = false;
        bool sawOnboardLayoutWarning = false;
        bool sawSchemaEnableBoundary = false;
        for (const DiagnosticItem &item : before.items) {
            if (item.id == QLatin1String("scheme-files")) {
                T9_CHECK(ctx, item.level == DiagnosticLevel::Error);
                T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("xiaobai_simp.dict.yaml"));
                sawSchemeFilesError = true;
            }
            if (item.id == QLatin1String("fcitx-running")) {
                T9_CHECK(ctx, item.level == DiagnosticLevel::Info);
                T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("离线模式"));
                sawOfflineRunning = true;
            }
            if (item.id == QLatin1String("onboard-t9-layout")) {
                T9_CHECK(ctx, item.level == DiagnosticLevel::Warning);
                T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("xiaobai-t9.onboard"));
                sawOnboardLayoutWarning = true;
            }
            if (item.id == QLatin1String("schema-enabled")) {
                T9_CHECK(ctx, item.level == DiagnosticLevel::Warning);
                T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("方案启用由部署安装器负责"));
                T9_CHECK_EQ(ctx, item.repairAction, QStringLiteral("open-installer"));
                sawSchemaEnableBoundary = true;
            }
        }
        T9_CHECK(ctx, sawSchemeFilesError);
        T9_CHECK(ctx, sawOfflineRunning);
        T9_CHECK(ctx, sawOnboardLayoutWarning);
        T9_CHECK(ctx, sawSchemaEnableBoundary);
        T9_CHECK(ctx, !before.hasAction(QStringLiteral("start-onboard")));

        // 方案启用由安装器负责：模拟安装器写入 default.custom.yaml，控制中心侧不调用任何
        // enableSchema 服务方法（该方法已按边界移除）。
        const QString defaultCustomPath = rimeDir + QStringLiteral("/default.custom.yaml");
        T9_CHECK(ctx, !QFileInfo::exists(defaultCustomPath));
        QByteArray enabledCustom;
        bool customChanged = false;
        QString customError;
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(readFile(defaultCustomPath),
                                                    QStringLiteral("xiaobai_simp"), &enabledCustom,
                                                    &customChanged, &customError));
        T9_CHECK(ctx, customChanged);
        T9_CHECK(ctx, writeFile(defaultCustomPath, enabledCustom));
        const QString defaultCustom = QString::fromUtf8(readFile(defaultCustomPath));
        T9_CHECK(ctx, RimeCustomPatch::containsSchema(defaultCustom.toUtf8(), QStringLiteral("xiaobai_simp")));

        // 补齐方案文件（含 6 个必需文件）、共享 stroke 数据与 Onboard 用户布局。
        writeFile(rimeDir + QStringLiteral("/xiaobai_simp.schema.yaml"), "schema:\n  schema_id: xiaobai_simp\n");
        writeFile(rimeDir + QStringLiteral("/xiaobai_simp.dict.yaml"), "name: xiaobai_simp\n");
        writeFile(rimeDir + QStringLiteral("/lua/t9_code_comment.lua"), "-- fixture\n");
        writeFile(rimeDir + QStringLiteral("/lua/xiaobai_learning.lua"), "-- fixture\n");
        writeFile(rimeDir + QStringLiteral("/lua/xiaobai_emoji.lua"), "-- fixture\n");
        writeFile(rimeDir + QStringLiteral("/lua/xiaobai_kaomoji.lua"), "-- fixture\n");
        writeFile(f.shared + QStringLiteral("/stroke.dict.yaml"), "name: stroke\n");
        writeFile(f.shared + QStringLiteral("/stroke.schema.yaml"),
                  "schema:\n  schema_id: stroke\n");
        const QString layoutDir = paths.dataDir(QStringLiteral("onboard")) + QStringLiteral("/layouts");
        writeFile(layoutDir + QStringLiteral("/xiaobai-t9.onboard"), "<layout/>\n");
        writeFile(layoutDir + QStringLiteral("/xiaobai-t9.svg"), "<svg/>\n");

        const DiagnosticReport after = diag.collect(false);
        T9_CHECK(ctx, !after.hasErrors());
        T9_CHECK(ctx, !after.hasAction(QStringLiteral("enable-schema")));
        T9_CHECK(ctx, !after.hasAction(QStringLiteral("open-installer")));
        T9_CHECK(ctx, after.repairActions().isEmpty());
        T9_CHECK(ctx, after.count(DiagnosticLevel::Error) == 0);
        bool schemeOk = false;
        bool layoutOk = false;
        bool enabledOk = false;
        bool strokeOk = false;
        for (const DiagnosticItem &item : after.items) {
            if (item.id == QLatin1String("scheme-files") && item.level == DiagnosticLevel::Ok) {
                schemeOk = true;
            }
            if (item.id == QLatin1String("onboard-t9-layout") && item.level == DiagnosticLevel::Ok) {
                layoutOk = true;
            }
            if (item.id == QLatin1String("schema-enabled") && item.level == DiagnosticLevel::Ok) {
                enabledOk = true;
            }
            if (item.id == QLatin1String("rime-stroke") && item.level == DiagnosticLevel::Ok) {
                strokeOk = true;
            }
        }
        T9_CHECK(ctx, schemeOk);
        T9_CHECK(ctx, layoutOk);
        T9_CHECK(ctx, enabledOk);
        T9_CHECK(ctx, strokeOk);
        T9_CHECK_EQ(ctx, Diagnostics::levelName(DiagnosticLevel::Ok), QStringLiteral("正常"));
        T9_CHECK_EQ(ctx, Diagnostics::repairActionLabel(QStringLiteral("open-installer")),
                    QStringLiteral("打开部署安装器"));
        // enable-schema 已移除：标签回退为原动作名，修复动作列表也不包含它。
        T9_CHECK_EQ(ctx, Diagnostics::repairActionLabel(QStringLiteral("enable-schema")),
                    QStringLiteral("enable-schema"));
        T9_CHECK_EQ(ctx, Diagnostics::repairActionLabel(QStringLiteral("start-onboard")),
                    QStringLiteral("启动屏幕键盘"));
        T9_CHECK_EQ(ctx, Diagnostics::repairActionLabel(QStringLiteral("install-rime-runtime")),
                    QStringLiteral("部署 Rime Lua 运行库"));
        const QStringList knownActions = Diagnostics::repairActions();
        T9_CHECK_EQ(ctx, knownActions.size(), 7);
        T9_CHECK(ctx, knownActions.contains(QStringLiteral("open-installer")));
        T9_CHECK(ctx, knownActions.contains(QStringLiteral("install-rime-runtime")));
        T9_CHECK(ctx, !knownActions.contains(QStringLiteral("enable-schema")));
        T9_CHECK_EQ(ctx, before.items.size(), 21);
        T9_CHECK_EQ(ctx, after.items.size(), 21);

        // 在线诊断（detectRunning=true）：识别到受支持框架时追加 input-method 与 current-schema 两项，
        // 无论服务是否运行都共 23 项；运行中执行只读查询，未运行只给出跳过说明且不调用查询命令。
        // 进程环境指向不存在的会话总线，避免单体测试触碰宿主 D-Bus。
        qputenv("DBUS_SESSION_BUS_ADDRESS",
                (QStringLiteral("unix:path=") + f.root + QStringLiteral("/no-session-bus")).toUtf8());
        {
            const DiagnosticReport online = Diagnostics(paths, envInfo).collect(true);
            T9_CHECK_EQ(ctx, online.items.size(), 23);
            bool sawRunning = false;
            bool sawInputMethod = false;
            bool sawCurrentSchema = false;
            for (const DiagnosticItem &item : online.items) {
                if (item.id == QLatin1String("fcitx-running")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Ok);
                    sawRunning = true;
                }
                if (item.id == QLatin1String("input-method")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Ok);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("rime"));
                    sawInputMethod = true;
                }
                if (item.id == QLatin1String("current-schema")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Info);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("D-Bus"));
                    sawCurrentSchema = true;
                }
            }
            T9_CHECK(ctx, sawRunning && sawInputMethod && sawCurrentSchema);
        }
        {
            Environment stoppedEnv = envInfo;
            stoppedEnv.fcitx5.running = false;
            QFile::remove(f.root + QStringLiteral("/remote.log"));
            const DiagnosticReport stopped = Diagnostics(paths, stoppedEnv).collect(true);
            T9_CHECK_EQ(ctx, stopped.items.size(), 23);
            bool sawInputMethod = false;
            bool sawCurrentSchema = false;
            for (const DiagnosticItem &item : stopped.items) {
                if (item.id == QLatin1String("input-method")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Info);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("未运行"));
                    sawInputMethod = true;
                }
                if (item.id == QLatin1String("current-schema")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Info);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("未运行"));
                    sawCurrentSchema = true;
                }
            }
            T9_CHECK(ctx, sawInputMethod && sawCurrentSchema);
            const QString log = QString::fromUtf8(readFile(f.root + QStringLiteral("/remote.log")));
            T9_CHECK(ctx, !log.contains(QStringLiteral("-n")));
        }

        // UOS 20 + fcitx4：输入法名称查询必须跳过（fcitx-remote 不支持 -n），
        // Rime 数据与 Lua 插件文案应面向 UOS 默认源，不提示不存在的包。
        {
            Fixture g = makeFixture(QStringLiteral("tst_settings_uos"));
            writeFile(g.sysroot + QStringLiteral("/etc/os-release"),
                      "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
            writeScript(g.bin + QStringLiteral("/fcitx"),
                        "exit 0\n");
            const QString fcitx4Log = g.root + QStringLiteral("/fcitx4-remote.log");
            writeScript(g.bin + QStringLiteral("/fcitx-remote"),
                        (QStringLiteral("printf '%s\\n' \"$*\" >> ") + shellQuote(fcitx4Log)
                         + QStringLiteral("\necho 1\nexit 0\n"))
                            .toUtf8());

            Environment uosEnv = makeEnvironment(g);
            uosEnv.osId = QStringLiteral("uos");
            uosEnv.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
            uosEnv.activeFramework = FcitxFramework::Fcitx4;
            uosEnv.fcitx4.installed = true;
            uosEnv.fcitx4.running = true;
            uosEnv.fcitx4.rimeAddonAvailable = true;
            uosEnv.fcitx4.addonDetail = QStringLiteral("fixture: fcitx-rime");
            uosEnv.fcitx4.binaryPath = g.bin + QStringLiteral("/fcitx");
            uosEnv.fcitx4.remotePath = g.bin + QStringLiteral("/fcitx-remote");
            uosEnv.rime.rimePlugins.clear();
            uosEnv.rime.rimeSharedDataDirs.clear();
            uosEnv.rime.rimeSharedDefaultFound = false;

            const XdgPaths uosPaths(g.env);
            qputenv("DBUS_SESSION_BUS_ADDRESS",
                    (QStringLiteral("unix:path=") + g.root + QStringLiteral("/no-session-bus")).toUtf8());
            const DiagnosticReport uosReport = Diagnostics(uosPaths, uosEnv).collect(true);
            T9_CHECK_EQ(ctx, uosReport.items.size(), 23);

            bool sawFramework = false;
            bool sawInputMethod = false;
            bool sawCurrentSchema = false;
            bool sawLua = false;
            bool sawShared = false;
            bool sawStroke = false;
            for (const DiagnosticItem &item : uosReport.items) {
                T9_CHECK_NOT_CONTAINS(ctx, item.detail, QStringLiteral("fcitx5"));
                if (item.id == QLatin1String("fcitx-framework")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Ok);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("fcitx4"));
                    T9_CHECK_NOT_CONTAINS(ctx, item.detail, QStringLiteral("未验证"));
                    sawFramework = true;
                }
                if (item.id == QLatin1String("fcitx-running")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Ok);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("Fcitx 4"));
                }
                if (item.id == QLatin1String("input-method")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Info);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("fcitx4"));
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("不支持 -n"));
                    sawInputMethod = true;
                }
                if (item.id == QLatin1String("current-schema")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Info);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("fcitx4"));
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("未实现"));
                    sawCurrentSchema = true;
                }
                if (item.id == QLatin1String("rime-lua")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Error);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("UOS 20"));
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("手动安装"));
                    T9_CHECK_NOT_CONTAINS(ctx, item.detail, QStringLiteral("librime-plugin-lua"));
                    T9_CHECK(ctx, item.repairAction == QLatin1String("open-installer"));
                    sawLua = true;
                }
                if (item.id == QLatin1String("rime-shared-data")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Error);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("librime-data"));
                    T9_CHECK_NOT_CONTAINS(ctx, item.detail, QStringLiteral("fcitx5-rime"));
                    sawShared = true;
                }
                if (item.id == QLatin1String("rime-stroke")) {
                    T9_CHECK(ctx, item.level == DiagnosticLevel::Warning);
                    T9_CHECK_CONTAINS(ctx, item.detail, QStringLiteral("librime-data-stroke"));
                    T9_CHECK_NOT_CONTAINS(ctx, item.detail, QStringLiteral("（rime-data-stroke）"));
                    sawStroke = true;
                }
            }
            T9_CHECK(ctx, sawFramework && sawInputMethod && sawCurrentSchema);
            T9_CHECK(ctx, sawLua && sawShared && sawStroke);
            // 查询被跳过：完全不启动 fcitx-remote，因此不存在 -n 调用。
            T9_CHECK(ctx, !QFileInfo::exists(fcitx4Log));
        }
        // UOS 上未探测到 fcitx4：提示只要求安装 fcitx + fcitx-rime，不提 fcitx5。
        {
            Fixture h = makeFixture(QStringLiteral("tst_settings_uos_unknown"));
            writeFile(h.sysroot + QStringLiteral("/etc/os-release"),
                      "PRETTY_NAME=\"UOS Desktop 20 Professional\"\nVERSION_ID=\"20\"\nID=uos\n");
            Environment uosUnknown = makeEnvironment(h);
            uosUnknown.osId = QStringLiteral("uos");
            uosUnknown.osPrettyName = QStringLiteral("UOS Desktop 20 Professional");
            uosUnknown.activeFramework = FcitxFramework::Unknown;
            const DiagnosticReport unknownReport = Diagnostics(XdgPaths(h.env), uosUnknown).collect(false);
            const DiagnosticItem *framework = nullptr;
            for (const DiagnosticItem &item : unknownReport.items) {
                if (item.id == QLatin1String("fcitx-framework")) {
                    framework = &item;
                }
            }
            T9_CHECK(ctx, framework != nullptr);
            if (framework) {
                T9_CHECK_CONTAINS(ctx, framework->detail, QStringLiteral("未检测到 fcitx4 输入法框架"));
                T9_CHECK_NOT_CONTAINS(ctx, framework->detail, QStringLiteral("fcitx5"));
            }
        }

        // 修复动作：打开安装器 / 部署 / 重载 / 启动 fcitx / 切换 rime / 启动 onboard / 未知动作。
        QFile::remove(f.root + QStringLiteral("/deployer.log"));
        QFile::remove(f.root + QStringLiteral("/remote.log"));
        QFile::remove(f.root + QStringLiteral("/fcitx5.log"));
        QFile::remove(f.root + QStringLiteral("/onboard.log"));
        QFile::remove(f.root + QStringLiteral("/installer.log"));

        const OperationResult openInstaller = svc.repair(QStringLiteral("open-installer"));
        T9_CHECK(ctx, openInstaller.ok);
        T9_CHECK_CONTAINS(ctx, openInstaller.detail, app_identity::installerExecutableName());
        T9_CHECK_CONTAINS(ctx, waitForFileContains(f.root + QStringLiteral("/installer.log"),
                                                   QStringLiteral("started")),
                          QStringLiteral("started"));
        T9_CHECK(ctx, svc.repair(QStringLiteral("deploy-rime")).ok);
        T9_CHECK(ctx, svc.repair(QStringLiteral("reload-fcitx")).ok);
        T9_CHECK(ctx, svc.repair(QStringLiteral("start-fcitx")).ok);
        T9_CHECK(ctx, svc.repair(QStringLiteral("activate-rime")).ok);
        T9_CHECK(ctx, svc.repair(QStringLiteral("start-onboard")).ok);
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + QStringLiteral("/deployer.log"))),
                          QStringLiteral("--build"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + QStringLiteral("/remote.log"))),
                          QStringLiteral("-r"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + QStringLiteral("/remote.log"))),
                          QStringLiteral("-s rime"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + QStringLiteral("/fcitx5.log"))),
                          QStringLiteral("-d"));
        T9_CHECK_CONTAINS(ctx, waitForFileContains(f.root + QStringLiteral("/onboard.log"),
                                                   QStringLiteral("xiaobai-t9")),
                          QStringLiteral("xiaobai-t9"));
        T9_CHECK(ctx, svc.setOnboardDefaultLayout().ok);
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + QStringLiteral("/gsettings.log"))),
                          QStringLiteral("set org.onboard layout xiaobai-t9"));

        const OperationResult unknownRepair = svc.repair(QStringLiteral("no-such-action"));
        T9_CHECK(ctx, !unknownRepair.ok);
        T9_CHECK_CONTAINS(ctx, unknownRepair.detail, QStringLiteral("未知的修复动作"));
    }

    // ---------- resetDefaults：只移除受管键，保留用户其他补丁 ----------
    {
        // 在上一个测试留下的设置文件基础上追加用户自定义键再恢复默认。
        writeFile(rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"),
                  "patch:\n"
                  "  custom_phrase/dict_file: custom_phrase.txt\n"
                  "  xiaobai/learning: false\n"
                  "  menu/page_size: 7\n");
        writeFile(rimeDir + QStringLiteral("/bmzs.txt"), "1\n");
        writeFile(rimeDir + QStringLiteral("/default.custom.yaml"),
                  "patch:\n"
                  "  schema_list:\n"
                  "    - schema: xiaobai_simp\n"
                  "  menu/page_size: 6\n");
        QFile::remove(f.root + QStringLiteral("/deployer.log"));

        SettingsService svc(paths, envInfo);
        const ApplySettingsResult reset = svc.resetDefaults(true, true);
        T9_CHECK(ctx, reset.ok);
        T9_CHECK(ctx, reset.changed);
        T9_CHECK(ctx, reset.rimeChanged);
        T9_CHECK(ctx, reset.deployed);
        T9_CHECK(ctx, reset.reloaded);
        T9_CHECK_CONTAINS(ctx, reset.detail, QStringLiteral("已移除 T9 受管设置"));
        T9_CHECK(ctx, !reset.warnings.isEmpty());
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(f.root + QStringLiteral("/deployer.log"))),
                          QStringLiteral("--build"));

        bool found = false;
        T9_CHECK_EQ(ctx, scalar(rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"),
                                QStringLiteral("xiaobai/learning"), &found), QString());
        T9_CHECK(ctx, !found);
        T9_CHECK_EQ(ctx, scalar(rimeDir + QStringLiteral("/xiaobai_simp.custom.yaml"),
                                QStringLiteral("custom_phrase/dict_file")),
                    QStringLiteral("custom_phrase.txt"));
        T9_CHECK_EQ(ctx, scalar(rimeDir + QStringLiteral("/default.custom.yaml"),
                                QStringLiteral("menu/page_size"), &found), QString());
        T9_CHECK(ctx, !found);
        const QString defaultCustom = QString::fromUtf8(readFile(rimeDir + QStringLiteral("/default.custom.yaml")));
        T9_CHECK(ctx, RimeCustomPatch::containsSchema(defaultCustom.toUtf8(), QStringLiteral("xiaobai_simp")));
        T9_CHECK(ctx, !QFileInfo::exists(rimeDir + QStringLiteral("/bmzs.txt")));

        const SettingsStore store(paths, FcitxFramework::Fcitx5);
        const SettingsLoadResult loaded = store.load();
        T9_CHECK(ctx, loaded.ok);
        T9_CHECK(ctx, loaded.settings == T9Settings::defaults());

        // 再次恢复：无变化，不部署。
        QFile::remove(f.root + QStringLiteral("/deployer.log"));
        const ApplySettingsResult again = svc.resetDefaults(true, true);
        T9_CHECK(ctx, again.ok);
        T9_CHECK(ctx, !again.changed);
        T9_CHECK(ctx, !QFileInfo::exists(f.root + QStringLiteral("/deployer.log")));
    }

    // ---------- 失败路径：fcitx 未运行时不重载；未知框架的 store 不写文件 ----------
    {
        SettingsService svc(paths, envInfo);
        T9Settings s = T9Settings::defaults();
        s.pageSize = 8;
        const ApplySettingsResult applied = svc.applySettings(s, true, false);
        T9_CHECK(ctx, applied.ok);
        T9_CHECK(ctx, applied.deployed);
        T9_CHECK(ctx, !applied.reloaded);
        T9_CHECK_CONTAINS(ctx, applied.detail, QStringLiteral("已跳过重载 fcitx"));
    }

    // ---------- 回归：--check 退出 0 且 stdout=1 不视为运行中，服务层拒绝重载 ----------
    {
        Fixture g = makeFixture(QStringLiteral("tst_settings_stdout1"));
        writeScript(g.bin + QStringLiteral("/fcitx5-remote"),
                    QStringLiteral("echo \"$*\" >> %1\n"
                                   "case \"$1\" in\n"
                                   "  --check) echo 1; exit 0 ;;\n"
                                   "  -n) echo rime; exit 0 ;;\n"
                                   "  -r) exit 0 ;;\n"
                                   "  -s) [ \"$2\" = rime ] && exit 0; exit 2 ;;\n"
                                   "esac\n"
                                   "exit 0\n")
                        .arg(shellQuote(g.root + QStringLiteral("/remote.log")))
                        .toUtf8());
        const XdgPaths gPaths(g.env);
        const Environment gEnv = makeEnvironment(g);
        SettingsService gsvc(gPaths, gEnv);
        const OperationResult rel = gsvc.reloadFcitx();
        T9_CHECK(ctx, !rel.ok);
        T9_CHECK_CONTAINS(ctx, rel.detail, QStringLiteral("未运行，无法重载配置"));
        T9_CHECK_CONTAINS(ctx, QString::fromUtf8(readFile(g.root + QStringLiteral("/remote.log"))),
                          QStringLiteral("--check"));
        T9_CHECK_NOT_CONTAINS(ctx, QString::fromUtf8(readFile(g.root + QStringLiteral("/remote.log"))),
                              QStringLiteral("-r"));

        QFile::remove(g.root + QStringLiteral("/remote.log"));
        const OperationResult rep = gsvc.repair(QStringLiteral("reload-fcitx"));
        T9_CHECK(ctx, !rep.ok);
        T9_CHECK_CONTAINS(ctx, rep.detail, QStringLiteral("未运行，无法重载配置"));
        T9_CHECK_NOT_CONTAINS(ctx, QString::fromUtf8(readFile(g.root + QStringLiteral("/remote.log"))),
                              QStringLiteral("-r"));

        T9Settings s = T9Settings::defaults();
        s.pageSize = 7;
        const ApplySettingsResult ap = gsvc.applySettings(s, true, true);
        T9_CHECK(ctx, ap.ok);
        T9_CHECK(ctx, ap.deployed);
        T9_CHECK(ctx, !ap.reloaded);
        T9_CHECK_CONTAINS(ctx, ap.detail, QStringLiteral("fcitx 未运行，跳过重载"));
        T9_CHECK_NOT_CONTAINS(ctx, QString::fromUtf8(readFile(g.root + QStringLiteral("/remote.log"))),
                              QStringLiteral("-r"));
    }

    return finish(ctx, "tst_settings_core");
}
