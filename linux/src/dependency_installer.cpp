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

QString DependencyInstaller::packageForEnvironment(const Environment &environment, const QString &packageName)
{
    if (!isUosEnvironment(environment)) {
        return packageName;
    }
    if (packageName == QLatin1String("rime-prelude") || packageName == QLatin1String("rime-essay")) {
        return QStringLiteral("librime-data");
    }
    if (packageName == QLatin1String("rime-data-stroke")) {
        return QStringLiteral("librime-data-stroke");
    }
    // UOS 20 方案数据包的官方源命名（librime-data-*）。
    if (packageName == QLatin1String("rime-data-bopomofo")) {
        return QStringLiteral("librime-data-bopomofo");
    }
    if (packageName == QLatin1String("rime-data-cangjie5")) {
        return QStringLiteral("librime-data-cangjie5");
    }
    if (packageName == QLatin1String("rime-data-terra-pinyin")) {
        return QStringLiteral("librime-data-terra-pinyin");
    }
    if (packageName == QLatin1String("rime-data-luna-pinyin")) {
        return QStringLiteral("librime-data-luna-pinyin");
    }
    if (packageName == QLatin1String("libopencc-data")) {
        return QStringLiteral("libopencc2-data");
    }
    if (packageName == QLatin1String("pkexec")) {
        return QStringLiteral("policykit-1");
    }
    if (packageName == QLatin1String("librime-plugin-lua") || packageName == QLatin1String("librime-plugin-octagram")
        || packageName == QLatin1String("fcitx5") || packageName == QLatin1String("fcitx5-rime")) {
        return QString();
    }
    return packageName;
}

QStringList DependencyInstaller::missingPackageSuggestions(const Environment &environment,
                                                           const QStringList &missingSchemaIds)
{
    QStringList packages;
    const bool uos = isUosEnvironment(environment);
    const auto addPackage = [&environment, &packages](const QString &packageName) {
        appendUnique(packages, packageForEnvironment(environment, packageName));
    };

    // fcitx 框架与 Rime 插件。UOS V20 只按 fcitx4 栈验收，不产生任何 fcitx5 建议。
    if (uos) {
        if (!environment.fcitx4.installed) {
            addPackage(QStringLiteral("fcitx"));
            addPackage(QStringLiteral("fcitx-rime"));
        } else if (!environment.fcitx4.rimeAddonAvailable) {
            addPackage(QStringLiteral("fcitx-rime"));
        }
    } else if (!environment.fcitx5.installed && !environment.fcitx4.installed) {
        addPackage(QStringLiteral("fcitx5"));
        addPackage(QStringLiteral("fcitx5-rime"));
    } else {
        if (environment.fcitx5.installed && !environment.fcitx5.rimeAddonAvailable) {
            addPackage(QStringLiteral("fcitx5-rime"));
        }
        if (environment.fcitx4.installed && !environment.fcitx4.rimeAddonAvailable) {
            // UOS V20 使用 fcitx-rime 包名。
            addPackage(QStringLiteral("fcitx-rime"));
        }
    }

    // librime 及 t9 方案依赖的内置插件（lua、octagram）。
    if (!environment.rime.librimeFound) {
        addPackage(QStringLiteral("librime1"));
    }
    if (!environment.rime.rimeDeployerFound) {
        addPackage(QStringLiteral("librime-bin"));
    }
    const bool luaFromBundledRuntime = environment.activeFramework == FcitxFramework::Fcitx4
            && environment.rime.runtimeValid;
    if (!environment.rime.rimePlugins.contains(QStringLiteral("lua")) && !luaFromBundledRuntime) {
        addPackage(QStringLiteral("librime-plugin-lua"));
    }
    if (!environment.rime.rimePlugins.contains(QStringLiteral("octagram"))) {
        addPackage(QStringLiteral("librime-plugin-octagram"));
    }

    // onboard 屏幕键盘及 gsettings。
    if (!environment.onboard.installed) {
        addPackage(QStringLiteral("onboard"));
    } else if (environment.onboard.settingsToolPath.isEmpty()) {
        addPackage(QStringLiteral("libglib2.0-bin"));
    }

    // 可选提权入口依赖。
    if (!environment.pkexecFound) {
        addPackage(QStringLiteral("pkexec"));
    }

    // Rime 方案数据：按发行版把缺失方案映射到官方源包名（去重、保持顺序）。
    // 未知或没有对应包的方案跳过；仅生成建议，不自动安装、不提权。
    // 若调用方未显式给出 missingSchemaIds 且环境有共享数据目录，则自动分析
    // 共享 default.yaml 与已安装方案文件，推导出缺失方案（与主树语义一致）。
    QStringList effectiveSchemaIds = missingSchemaIds;
    if (effectiveSchemaIds.isEmpty() && !environment.rime.rimeSharedDataDirs.isEmpty()) {
        const RimeSchemaListAnalysis analysis =
                RimeCustomPatch::analyzeSharedSchemaList(environment.rime.rimeSharedDataDirs);
        if (analysis.parsed && !analysis.missingSchemas.isEmpty()) {
            effectiveSchemaIds = analysis.missingSchemas;
        }
    }

    for (const QString &schemaId : effectiveSchemaIds) {
        QString package;
        if (schemaId == QLatin1String("bopomofo") || schemaId == QLatin1String("bopomofo_tw")) {
            package = QStringLiteral("rime-data-bopomofo");
        } else if (schemaId == QLatin1String("cangjie5")) {
            package = QStringLiteral("rime-data-cangjie5");
        } else if (schemaId == QLatin1String("terra_pinyin")) {
            package = QStringLiteral("rime-data-terra-pinyin");
        } else if (schemaId == QLatin1String("stroke")) {
            package = QStringLiteral("rime-data-stroke");
        } else if (schemaId == QLatin1String("luna_pinyin") || schemaId == QLatin1String("luna_pinyin_simp")
                   || schemaId == QLatin1String("luna_pinyin_fluency") || schemaId == QLatin1String("luna_pinyin_tw")
                   || schemaId == QLatin1String("luna_quanpin")) {
            package = QStringLiteral("rime-data-luna-pinyin");
        } else {
            continue;
        }
        // UOS 20 官方源包名为 librime-data-*；经 packageForEnvironment 转换，
        // 其它环境原样返回。
        addPackage(package);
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
