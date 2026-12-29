// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/dependency_installer.h"

#include "t9linux/rime_patch.h"

#include <QRegularExpression>
#include <QSet>

namespace t9 {

namespace {

void setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

void appendUnique(QStringList &list, const QString &item)
{
    if (!item.isEmpty() && !list.contains(item)) {
        list.append(item);
    }
}

bool isSupportedManager(const QString &name)
{
    return name == QLatin1String("apt-get") || name == QLatin1String("apt")
           || name == QLatin1String("dnf") || name == QLatin1String("yum");
}

} // namespace

bool DependencyInstaller::isValidPackageName(const QString &name)
{
    if (name.isEmpty()) {
        return false;
    }
    static const QRegularExpression re(QStringLiteral("\\A[a-z0-9][a-z0-9+.-]*\\z"));
    return re.match(name).hasMatch();
}

QStringList DependencyInstaller::missingPackageSuggestions(const Environment &environment,
                                                           const QStringList &missingSchemaIds)
{
    QStringList packages;

    // fcitx 框架与 Rime 插件
    if (!environment.fcitx5.installed && !environment.fcitx4.installed) {
        appendUnique(packages, QStringLiteral("fcitx5"));
        appendUnique(packages, QStringLiteral("fcitx5-rime"));
    } else {
        if (environment.fcitx5.installed && !environment.fcitx5.rimeAddonAvailable) {
            appendUnique(packages, QStringLiteral("fcitx5-rime"));
        }
        if (environment.fcitx4.installed && !environment.fcitx4.rimeAddonAvailable) {
            // 设计建议：Debian 系常见包名，旧栈未验证。
            appendUnique(packages, QStringLiteral("fcitx-rime"));
        }
    }

    // librime 及 t9 方案依赖的内置插件（lua、octagram）。
    if (!environment.rime.librimeFound) {
        appendUnique(packages, QStringLiteral("librime1"));
    }
    if (!environment.rime.rimeDeployerFound) {
        appendUnique(packages, QStringLiteral("librime-bin"));
    }
    const bool luaFromBundledRuntime = environment.activeFramework == FcitxFramework::Fcitx4
            && environment.rime.runtimeValid;
    if (!environment.rime.rimePlugins.contains(QStringLiteral("lua")) && !luaFromBundledRuntime) {
        appendUnique(packages, QStringLiteral("librime-plugin-lua"));
    }
    if (!environment.rime.rimePlugins.contains(QStringLiteral("octagram"))) {
        appendUnique(packages, QStringLiteral("librime-plugin-octagram"));
    }

    // onboard 屏幕键盘及 gsettings。
    if (!environment.onboard.installed) {
        appendUnique(packages, QStringLiteral("onboard"));
    } else if (environment.onboard.settingsToolPath.isEmpty()) {
        appendUnique(packages, QStringLiteral("libglib2.0-bin"));
    }

    // 可选提权入口依赖。
    if (!environment.pkexecFound) {
        appendUnique(packages, QStringLiteral("pkexec"));
    }

    // Rime 方案数据：当调用方未显式传入 missingSchemaIds 时，自动从 environment 的
    // 共享数据目录分析缺失方案。按发行版（osPrettyName，大小写不敏感）把缺失方案
    // 映射到官方源包名（去重、保持顺序）：
    //   UOS/UnionTech → librime-data-*
    //   Deepin        → rime-data-*
    //   其它/空       → 不产生方案包建议
    // 未知方案、分析失败、无 sharedDirs、无 default.yaml 均不产生任何方案包建议。
    // 仅生成建议，不自动安装、不提权。
    QStringList effectiveSchemaIds = missingSchemaIds;
    if (effectiveSchemaIds.isEmpty() && !environment.rime.rimeSharedDataDirs.isEmpty()) {
        const RimeSchemaListAnalysis analysis =
                RimeCustomPatch::analyzeSharedSchemaList(environment.rime.rimeSharedDataDirs);
        if (analysis.parsed && !analysis.missingSchemas.isEmpty()) {
            effectiveSchemaIds = analysis.missingSchemas;
        }
    }

    if (!effectiveSchemaIds.isEmpty()) {
        // 确定发行版前缀：大小写不敏感匹配 osPrettyName。
        QString prefix;
        const QString osName = environment.osPrettyName.toLower();
        if (osName.contains(QLatin1String("uos")) || osName.contains(QLatin1String("uniontech"))) {
            prefix = QStringLiteral("librime-data-");
        } else if (osName.contains(QLatin1String("deepin"))) {
            prefix = QStringLiteral("rime-data-");
        }

        if (!prefix.isEmpty()) {
            for (const QString &schemaId : effectiveSchemaIds) {
                QString package;
                if (schemaId == QLatin1String("bopomofo") || schemaId == QLatin1String("bopomofo_tw")) {
                    package = prefix + QStringLiteral("bopomofo");
                } else if (schemaId == QLatin1String("cangjie5")) {
                    package = prefix + QStringLiteral("cangjie5");
                } else if (schemaId == QLatin1String("terra_pinyin")) {
                    package = prefix + QStringLiteral("terra-pinyin");
                } else if (schemaId == QLatin1String("stroke")) {
                    package = prefix + QStringLiteral("stroke");
                } else if (schemaId == QLatin1String("luna_pinyin")
                           || schemaId == QLatin1String("luna_pinyin_simp")
                           || schemaId == QLatin1String("luna_pinyin_fluency")
                           || schemaId == QLatin1String("luna_pinyin_tw")
                           || schemaId == QLatin1String("luna_quanpin")) {
                    package = prefix + QStringLiteral("luna-pinyin");
                } else {
                    continue;
                }
                appendUnique(packages, package);
            }
        }
    }
    return packages;
}

Command DependencyInstaller::buildInstallCommand(const QStringList &packages,
                                                 const QString &packageManagerName,
                                                 const QProcessEnvironment &environment,
                                                 QString *error)
{
    if (error) {
        error->clear();
    }
    const QString managerName = packageManagerName.trimmed().isEmpty()
                                    ? QStringLiteral("apt-get")
                                    : packageManagerName.trimmed();
    if (!isSupportedManager(managerName)) {
        setError(error, QStringLiteral("不支持的包管理器：%1（支持 apt-get、apt、dnf、yum）").arg(managerName));
        return Command();
    }
    if (packages.isEmpty()) {
        setError(error, QStringLiteral("没有需要安装的软件包"));
        return Command();
    }
    QStringList uniquePackages;
    for (const QString &package : packages) {
        if (!isValidPackageName(package)) {
            setError(error, QStringLiteral("软件包名不合法：%1").arg(package));
            return Command();
        }
        if (!uniquePackages.contains(package)) {
            uniquePackages.append(package);
        }
    }

    const QString pkexecPath = Executables::find(QStringLiteral("pkexec"), environment);
    if (pkexecPath.isEmpty()) {
        setError(error, QStringLiteral("未找到 pkexec（polkit），无法构建提权安装命令"));
        return Command();
    }
    const QString managerPath = Executables::find(managerName, environment);
    if (managerPath.isEmpty()) {
        setError(error, QStringLiteral("未找到包管理器：%1").arg(managerName));
        return Command();
    }

    Command command;
    command.program = pkexecPath;
    command.arguments << managerPath << QStringLiteral("install") << QStringLiteral("-y");
    if (managerName == QLatin1String("apt-get") || managerName == QLatin1String("apt")) {
        command.arguments << QStringLiteral("--no-install-recommends");
    }
    command.arguments.append(uniquePackages);
    return command;
}

Command DependencyInstaller::buildInstallCommand(const QStringList &packages, QString *error)
{
    return buildInstallCommand(packages, QStringLiteral("apt-get"),
                               QProcessEnvironment::systemEnvironment(), error);
}

} // namespace t9
