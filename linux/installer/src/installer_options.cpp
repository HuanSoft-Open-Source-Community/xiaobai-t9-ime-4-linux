// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 一键部署安装工具 - 命令行选项解析实现
#include "installer_options.h"

#include "t9linux/app_identity.h"
#include "t9linux/i18n.h"
#include "t9linux/version.h"

#include <QCoreApplication>

namespace t9 {
namespace installer {

namespace {

    struct CliStrings {
        Q_DECLARE_TR_FUNCTIONS(InstallerCli)
    };

bool fail(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

QString modeOptionName(RunMode mode)
{
    switch (mode) {
    case RunMode::Check:
        return QStringLiteral("--check");
    case RunMode::Install:
        return QStringLiteral("--install");
    case RunMode::Uninstall:
        return QStringLiteral("--uninstall");
    case RunMode::DepsPlan:
        return QStringLiteral("--deps-plan");
    case RunMode::InstallDeps:
        return QStringLiteral("--install-deps");
    case RunMode::Screenshot:
        return QStringLiteral("--screenshot");
    case RunMode::SelfTest:
        return QStringLiteral("--self-test");
    case RunMode::Gui:
        break;
    }
    return CliStrings::tr("（GUI）");
}

} // namespace

bool parseCliOptions(const QStringList &arguments, CliOptions *options, QString *error)
{
    if (!options) {
        return fail(error, CliStrings::tr("内部错误：options 为空"));
    }
    CliOptions result;
    bool explicitYes = false;
    bool explicitPage = false;
    bool explicitTransaction = false;

    auto setMode = [&](RunMode mode, const QString &option) -> bool {
        if (result.mode != RunMode::Gui) {
            return fail(error, CliStrings::tr("只能指定一个操作模式（冲突选项：%1，已指定：%2）")
                                   .arg(option, modeOptionName(result.mode)));
        }
        result.mode = mode;
        return true;
    };

    // 返回 1 表示命中并成功取值，0 表示不是该选项，-1 表示命中但取值失败。
    auto valueFor = [&](int *index, const QString &arg, const QString &name, QString *value) -> int {
        if (arg == name) {
            if (*index + 1 >= arguments.size()) {
                fail(error, CliStrings::tr("选项 %1 缺少参数").arg(name));
                return -1;
            }
            *value = arguments.at(++(*index));
            if (value->isEmpty()) {
                fail(error, CliStrings::tr("选项 %1 的参数不能为空").arg(name));
                return -1;
            }
            return 1;
        }
        if (arg.startsWith(name + QLatin1Char('='))) {
            *value = arg.mid(name.size() + 1);
            if (value->isEmpty()) {
                fail(error, CliStrings::tr("选项 %1 的参数不能为空").arg(name));
                return -1;
            }
            return 1;
        }
        return 0;
    };

    for (int i = 0; i < arguments.size(); ++i) {
        const QString arg = arguments.at(i);
        if (arg == QLatin1String("--help") || arg == QLatin1String("-h")) {
            result.help = true;
            continue;
        }
        if (arg == QLatin1String("--version")) {
            result.version = true;
            continue;
        }
        if (arg == QLatin1String("--check")) {
            if (!setMode(RunMode::Check, arg)) {
                return false;
            }
            continue;
        }
        if (arg == QLatin1String("--install")) {
            if (!setMode(RunMode::Install, arg)) {
                return false;
            }
            continue;
        }
        if (arg == QLatin1String("--uninstall")) {
            if (!setMode(RunMode::Uninstall, arg)) {
                return false;
            }
            continue;
        }
        if (arg == QLatin1String("--deps-plan")) {
            if (!setMode(RunMode::DepsPlan, arg)) {
                return false;
            }
            continue;
        }
        if (arg == QLatin1String("--install-deps")) {
            if (!setMode(RunMode::InstallDeps, arg)) {
                return false;
            }
            continue;
        }
        if (arg == QLatin1String("--self-test")) {
            // --self-test 可与 --screenshot 组合（--screenshot 只提供自检截图路径）。
            if (result.mode == RunMode::Screenshot) {
                result.mode = RunMode::SelfTest;
            } else if (!setMode(RunMode::SelfTest, arg)) {
                return false;
            }
            continue;
        }
        if (arg == QLatin1String("--json")) {
            result.json = true;
            continue;
        }
        if (arg == QLatin1String("--yes")) {
            result.yes = true;
            explicitYes = true;
            continue;
        }
        if (arg == QLatin1String("--force")) {
            result.force = true;
            continue;
        }
        if (arg == QLatin1String("--no-onboard")) {
            result.noOnboard = true;
            continue;
        }
        if (arg == QLatin1String("--no-deploy")) {
            result.noDeploy = true;
            continue;
        }
        if (arg == QLatin1String("--no-reload")) {
            result.noReload = true;
            continue;
        }
        if (arg == QLatin1String("--no-configure-fcitx")) {
            result.noConfigureFcitx = true;
            continue;
        }
        if (arg == QLatin1String("--no-enable-schema")) {
            result.noEnableSchema = true;
            continue;
        }

        QString value;
        int rc = valueFor(&i, arg, QStringLiteral("--framework"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            result.framework = value.trimmed().toLower();
            continue;
        }
        rc = valueFor(&i, arg, QStringLiteral("--scheme-dir"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            result.schemeDir = value;
            continue;
        }
        rc = valueFor(&i, arg, QStringLiteral("--resources-dir"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            result.resourcesDir = value;
            continue;
        }
        rc = valueFor(&i, arg, QStringLiteral("--lang"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            bool ok = false;
            const QString tag = t9::i18n::canonicalLanguageTag(value, &ok);
            if (!ok) {
                return fail(error, CliStrings::tr("--lang 仅支持 auto、zh_CN 或 en_US：%1").arg(value));
            }
            result.language = tag;
            continue;
        }
        rc = valueFor(&i, arg, QStringLiteral("--screenshot"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            if (result.mode == RunMode::Gui) {
                if (!setMode(RunMode::Screenshot, QStringLiteral("--screenshot"))) {
                    return false;
                }
            } else if (result.mode != RunMode::SelfTest && result.mode != RunMode::Screenshot) {
                return fail(error, CliStrings::tr("只能指定一个操作模式（冲突选项：--screenshot，已指定：%1）")
                                       .arg(modeOptionName(result.mode)));
            }
            result.outputPath = value;
            continue;
        }
        rc = valueFor(&i, arg, QStringLiteral("--transaction"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            result.transactionId = value;
            explicitTransaction = true;
            continue;
        }
        rc = valueFor(&i, arg, QStringLiteral("--page"), &value);
        if (rc < 0) {
            return false;
        }
        if (rc == 1) {
            bool ok = false;
            const int page = value.toInt(&ok);
            if (!ok || page < 0 || page > 3) {
                return fail(error, CliStrings::tr("--page 必须是 0 到 3 之间的整数：%1").arg(value));
            }
            result.page = page;
            explicitPage = true;
            continue;
        }

        return fail(error, CliStrings::tr("未知选项：%1（使用 --help 查看用法）").arg(arg));
    }

    // --help / --version 优先于其他校验，便于用户随时查看帮助。
    if (result.help || result.version) {
        *options = result;
        return true;
    }

    if (result.framework != QLatin1String("auto") && result.framework != QLatin1String("fcitx5")
        && result.framework != QLatin1String("fcitx4") && result.framework != QLatin1String("5")
        && result.framework != QLatin1String("4")) {
        return fail(error, CliStrings::tr("--framework 仅支持 auto、fcitx5 或 fcitx4：%1").arg(result.framework));
    }
    if (result.json && result.mode == RunMode::Gui) {
        return fail(error, CliStrings::tr("--json 只能与 --check、--install、--uninstall、--deps-plan 或 --install-deps 一起使用"));
    }
    if (explicitYes && result.mode != RunMode::Install && result.mode != RunMode::Uninstall
        && result.mode != RunMode::InstallDeps) {
        return fail(error, CliStrings::tr("--yes 只能与 --install、--uninstall 或 --install-deps 一起使用"));
    }
    if ((result.mode == RunMode::Install || result.mode == RunMode::Uninstall
         || result.mode == RunMode::InstallDeps)
        && !result.yes) {
        return fail(error, CliStrings::tr("非交互模式 %1 必须显式追加 --yes，以确认会写入用户目录")
                               .arg(modeOptionName(result.mode)));
    }
    if (explicitTransaction && result.mode != RunMode::Uninstall) {
        return fail(error, CliStrings::tr("--transaction 只能与 --uninstall 一起使用"));
    }
    if (explicitPage && result.mode != RunMode::Screenshot) {
        return fail(error, CliStrings::tr("--page 只能与 --screenshot 一起使用"));
    }

    *options = result;
    return true;
}

QString cliUsage(const QString &programName)
{
    const QString program = programName.isEmpty() ? QStringLiteral("t9-installer") : programName;
    const QString body = QCoreApplication::translate(
               "InstallerCli",
               "\n"
               "用法：\n"
               "  %1                         启动原生 DTK/Qt 图形安装向导（默认）\n"
               "  %1 --check [--json] [选项]   环境检查（只读，不写任何文件）\n"
               "  %1 --install --yes [--json] [选项]\n"
               "                             一键部署到当前用户目录（安装前自动备份，失败自动回滚）\n"
               "  %1 --uninstall [--transaction ID] --yes [--json]\n"
               "                             卸载并恢复最近一次（或指定）安装事务\n"
               "  %1 --deps-plan [--json] [选项]\n"
               "                             只读列出缺失依赖与建议的安装方式\n"
               "  %1 --install-deps --yes [--json] [选项]\n"
               "                             安装缺失依赖（UOS：apt download 到临时目录后调用系统软件包安装器；其他环境：pkexec）\n"
               "  %1 --screenshot <文件.png> [--page 0..3] [选项]\n"
               "                             离屏渲染安装向导页面并保存截图\n"
               "  %1 --self-test [--screenshot <文件.png>] [选项]\n"
               "                             离屏启动并自检（窗口、页面、诊断数据）\n"
               "  %1 --help | --version\n"
               "\n"
               "通用选项：\n"
               "  --framework <auto|fcitx5|fcitx4>  选择输入法框架（默认 auto：UOS V20 选 fcitx4，其他环境优先 fcitx5）\n"
               "  --lang <auto|zh_CN|en_US>         界面语言（默认 auto：T9_LANG、系统 locale；未找到翻译时回退中文）\n"
               "  --scheme-dir <目录>               指定 Rime 方案源目录（含 manifest.json）\n"
               "  --resources-dir <目录>            指定 Onboard 布局资源目录（含 xiaobai-t9.onboard 与 xiaobai-t9.svg）\n"
               "  --no-enable-schema                不合并 default.custom.yaml 启用方案\n"
               "  --no-configure-fcitx              不写入 fcitx 用户配置（profile）\n"
               "  --no-deploy                       不执行 rime_deployer 部署\n"
               "  --no-reload                       不重载输入法\n"
               "  --no-onboard                      不安装 Onboard T9 用户布局\n"
               "  --force                           覆盖安装（冲突文件先备份；默认开启）\n"
               "  --json                            以 JSON 输出结果（非交互模式）\n"
               "  --yes                             确认写入用户目录（非交互写入模式必填）\n"
               "  --page <0..3>                     截图页面：0 环境检查、1 安装、2 卸载与回滚、3 诊断日志\n"
               "  --transaction <ID>                指定要回滚的安装事务 ID\n"
               "\n"
               "说明：\n"
               "  - 所有写入仅限当前用户的 XDG 目录与用户 Rime 目录；绝不修改 /usr/share/rime-data。\n"
               "  - 方案启用通过用户 Rime 目录的 default.custom.yaml（patch/schema_list/+）完成。\n"
               "  - UOS 依赖安装使用 apt download 下载到临时目录，再调用系统软件包安装器批量安装，无需开发者模式。\n"
               "  - 其他环境通过 pkexec 调用系统包管理器，需用户在授权对话框中确认。\n"
               "  - fcitx4 在 UOS V20 验证（默认输入法框架）；其他环境的 fcitx4 仅保留检测与适配。")
        .arg(program);
    return QStringLiteral("%1 %2\n%3")
        .arg(t9::app_identity::installerDisplayName(), QStringLiteral(T9_LINUX_VERSION), body);
}

QString cliVersion()
{
    return QCoreApplication::translate("InstallerCli", "t9-installer %1（%2）")
        .arg(QStringLiteral(T9_LINUX_VERSION), t9::buildSummary());
}

} // namespace installer
} // namespace t9
