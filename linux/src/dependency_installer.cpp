// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/dependency_installer.h"

#include "t9linux/rime_patch.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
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

bool isAptManager(const QString &name)
{
    return name == QLatin1String("apt-get") || name == QLatin1String("apt");
}

QString effectiveManagerName(const QString &packageManagerName)
{
    const QString trimmed = packageManagerName.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("apt-get") : trimmed;
}

bool validatePackages(const QStringList &packages, QStringList *uniquePackages, QString *error)
{
    if (packages.isEmpty()) {
        setError(error, QStringLiteral("没有需要安装的软件包"));
        return false;
    }
    QStringList unique;
    for (const QString &package : packages) {
        if (!DependencyInstaller::isValidPackageName(package)) {
            setError(error, QStringLiteral("软件包名不合法：%1").arg(package));
            return false;
        }
        if (!unique.contains(package)) {
            unique.append(package);
        }
    }
    if (uniquePackages) {
        *uniquePackages = unique;
    }
    return true;
}

QString resolveSystemInstallerPath(const Environment &environment,
                                   const QProcessEnvironment &processEnvironment)
{
    const QString configured = environment.systemPackageInstallerPath.trimmed();
    if (!configured.isEmpty() && QFileInfo(configured).isFile() && QFileInfo(configured).isExecutable()) {
        return configured;
    }
    QString found = Executables::find(QStringLiteral("deepin-deb-installer"), processEnvironment);
    if (found.isEmpty()) {
        found = Executables::find(QStringLiteral("dde-deb-installer"), processEnvironment);
    }
    return found;
}

QStringList parseDownloadSpecs(const QString &output, QStringList *expectedFiles, QString *error)
{
    QStringList specs;
    QStringList files;
    static const QRegularExpression uriLine(
        QStringLiteral("^\\s*'([^']+)'\\s+(\\S+\\.deb)\\s+\\d+\\s+\\S+"));
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QRegularExpressionMatch match = uriLine.match(line);
        if (!match.hasMatch()) {
            continue;
        }
        const QString fileName = match.captured(2).trimmed();
        QString stem = fileName;
        if (stem.endsWith(QStringLiteral(".deb"))) {
            stem.chop(4);
        }
        const QStringList parts = stem.split(QLatin1Char('_'));
        if (parts.size() < 3) {
            setError(error, QStringLiteral("无法解析依赖包文件名：%1").arg(fileName));
            return QStringList();
        }
        const QString packageName = parts.first();
        const QString architecture = parts.last();
        if (!DependencyInstaller::isValidPackageName(packageName)) {
            setError(error, QStringLiteral("依赖包名不合法：%1（来自 %2）").arg(packageName, fileName));
            return QStringList();
        }
        const QString spec = architecture == QLatin1String("all")
                ? packageName
                : packageName + QLatin1Char(':') + architecture;
        if (!specs.contains(spec)) {
            specs.append(spec);
        }
        if (!files.contains(fileName)) {
            files.append(fileName);
        }
    }
    if (expectedFiles) {
        *expectedFiles = files;
    }
    return specs;
}

QString uniqueDownloadDirectory(const QString &baseRoot, QString *error)
{
    const QString root = QDir::cleanPath(baseRoot);
    if (root.isEmpty() || !QDir::isAbsolutePath(root)) {
        setError(error, QStringLiteral("临时目录不合法：%1").arg(baseRoot));
        return QString();
    }
    if (!QDir().mkpath(root)) {
        setError(error, QStringLiteral("无法创建临时目录根：%1").arg(root));
        return QString();
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    const QString stem = QStringLiteral("t9linux-deps-%1-%2")
                                 .arg(stamp)
                                 .arg(QCoreApplication::applicationPid());
    QString directory = QDir(root).filePath(stem);
    for (int suffix = 1; QFileInfo::exists(directory); ++suffix) {
        directory = QDir(root).filePath(stem + QStringLiteral("-%1").arg(suffix));
    }
    if (!QDir().mkpath(directory)) {
        setError(error, QStringLiteral("无法创建依赖下载临时目录：%1").arg(directory));
        return QString();
    }
    QFile::setPermissions(directory, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                         | QFileDevice::ExeOwner);
    return directory;
}

ProcessResult failedProcessResult(const QString &message)
{
    ProcessResult result;
    result.started = false;
    result.exitCode = -1;
    result.errorString = message;
    return result;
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
    // UOS 20（Debian 10 基线）与 KOS V10（Ubuntu 20.04 基线）使用同一套官方源包名。
    if (!isUosEnvironment(environment) && !isKylinV10Environment(environment)) {
        return packageName;
    }
    if (packageName == QLatin1String("rime-prelude") || packageName == QLatin1String("rime-essay")) {
        return QStringLiteral("librime-data");
    }
    if (packageName == QLatin1String("rime-data-stroke")) {
        return QStringLiteral("librime-data-stroke");
    }
    // UOS 20 / KOS V10 方案数据包的官方源命名（librime-data-*）。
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
    const bool fcitx4Default = uos || isKylinV10Environment(environment);
    const auto addPackage = [&environment, &packages](const QString &packageName) {
        appendUnique(packages, packageForEnvironment(environment, packageName));
    };

    // fcitx 框架与 Rime 插件。UOS V20 / KOS V10 只按 fcitx4 栈验收，不产生 fcitx5 建议。
    if (fcitx4Default) {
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
            // UOS V20 / KOS V10 使用 fcitx-rime 包名。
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

    // 可选提权入口依赖。UOS 使用系统软件包安装器本地安装，不依赖 pkexec。
    if (!isUosEnvironment(environment) && !environment.pkexecFound) {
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
        // UOS 20 / KOS V10 官方源包名为 librime-data-*；经 packageForEnvironment 转换，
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

bool DependencyInstaller::supportsSystemPackageInstaller(const Environment &environment,
                                                         const QProcessEnvironment &processEnvironment,
                                                         QString *error)
{
    if (error) {
        error->clear();
    }
    const QString managerName = effectiveManagerName(environment.packageManagerName);
    if (!isAptManager(managerName)) {
        setError(error, QStringLiteral("当前包管理器不支持 apt download 流程：%1").arg(managerName));
        return false;
    }
    if (Executables::find(QStringLiteral("apt"), processEnvironment).isEmpty()) {
        setError(error, QStringLiteral("未找到 apt（apt download 需要）"));
        return false;
    }
    if (Executables::find(QStringLiteral("apt-get"), processEnvironment).isEmpty()) {
        setError(error, QStringLiteral("未找到 apt-get（解析依赖下载列表需要）"));
        return false;
    }
    if (resolveSystemInstallerPath(environment, processEnvironment).isEmpty()) {
        setError(error, QStringLiteral("未找到系统软件包安装器（deepin-deb-installer）"));
        return false;
    }
    return true;
}

Command DependencyInstaller::buildDownloadListCommand(const QStringList &packages,
                                                      const QString &packageManagerName,
                                                      const QProcessEnvironment &processEnvironment,
                                                      QString *error)
{
    if (error) {
        error->clear();
    }
    const QString managerName = effectiveManagerName(packageManagerName);
    if (!isAptManager(managerName)) {
        setError(error, QStringLiteral("apt download 流程仅支持 apt-get 或 apt：%1").arg(managerName));
        return Command();
    }
    QStringList uniquePackages;
    if (!validatePackages(packages, &uniquePackages, error)) {
        return Command();
    }
    const QString managerPath = Executables::find(managerName, processEnvironment);
    if (managerPath.isEmpty()) {
        setError(error, QStringLiteral("未找到包管理器：%1").arg(managerName));
        return Command();
    }
    Command command;
    command.program = managerPath;
    command.arguments << QStringLiteral("install") << QStringLiteral("--print-uris")
                      << QStringLiteral("-y") << QStringLiteral("--no-install-recommends")
                      << QStringLiteral("--reinstall");
    command.arguments.append(uniquePackages);
    command.environment = processEnvironment;
    return command;
}

Command DependencyInstaller::buildDownloadCommand(const QStringList &packageSpecs,
                                                  const QString &downloadDirectory,
                                                  const QProcessEnvironment &processEnvironment,
                                                  QString *error)
{
    if (error) {
        error->clear();
    }
    if (packageSpecs.isEmpty()) {
        setError(error, QStringLiteral("没有需要下载的软件包"));
        return Command();
    }
    for (const QString &spec : packageSpecs) {
        QString package = spec;
        const int colon = spec.indexOf(QLatin1Char(':'));
        if (colon >= 0) {
            package = spec.left(colon);
            const QString arch = spec.mid(colon + 1);
            if (arch.isEmpty() || !isValidPackageName(package)
                || arch.contains(QLatin1Char('/'))) {
                setError(error, QStringLiteral("下载包标识不合法：%1").arg(spec));
                return Command();
            }
        }
        if (!isValidPackageName(package)) {
            setError(error, QStringLiteral("下载包名不合法：%1").arg(spec));
            return Command();
        }
    }
    const QString aptPath = Executables::find(QStringLiteral("apt"), processEnvironment);
    if (aptPath.isEmpty()) {
        setError(error, QStringLiteral("未找到 apt（apt download 需要）"));
        return Command();
    }
    Command command;
    command.program = aptPath;
    command.arguments << QStringLiteral("download");
    command.arguments.append(packageSpecs);
    command.workingDirectory = downloadDirectory;
    command.environment = processEnvironment;
    return command;
}

Command DependencyInstaller::buildSystemInstallerCommand(const Environment &environment,
                                                         const QProcessEnvironment &processEnvironment,
                                                         const QStringList &debFiles,
                                                         QString *error)
{
    if (error) {
        error->clear();
    }
    if (debFiles.isEmpty()) {
        setError(error, QStringLiteral("没有可安装的依赖包"));
        return Command();
    }
    for (const QString &file : debFiles) {
        if (file.trimmed().isEmpty() || !QDir::isAbsolutePath(file)) {
            setError(error, QStringLiteral("依赖包路径不合法：%1").arg(file));
            return Command();
        }
    }
    const QString installerPath = resolveSystemInstallerPath(environment, processEnvironment);
    if (installerPath.isEmpty()) {
        setError(error, QStringLiteral("未找到系统软件包安装器（deepin-deb-installer）"));
        return Command();
    }
    Command command;
    command.program = installerPath;
    command.arguments = debFiles;
    command.environment = processEnvironment;
    return command;
}

LocalPackageInstallResult DependencyInstaller::installWithSystemPackageInstaller(
    const Environment &environment, const QStringList &packages,
    const QProcessEnvironment &processEnvironment, const QString &tempRoot)
{
    LocalPackageInstallResult result;
    QString error;
    if (!supportsSystemPackageInstaller(environment, processEnvironment, &error)) {
        result.error = error;
        return result;
    }
    if (!validatePackages(packages, &result.packages, &error)) {
        result.error = error;
        return result;
    }

    QString baseRoot = tempRoot.trimmed();
    if (baseRoot.isEmpty()) {
        const QString envTmp = processEnvironment.value(QStringLiteral("TMPDIR")).trimmed();
        baseRoot = (!envTmp.isEmpty() && QDir::isAbsolutePath(envTmp)) ? envTmp : QDir::tempPath();
    }
    result.downloadDirectory = uniqueDownloadDirectory(baseRoot, &error);
    if (result.downloadDirectory.isEmpty()) {
        result.error = error;
        return result;
    }

    const QString managerName = effectiveManagerName(environment.packageManagerName);
    result.resolveCommand = buildDownloadListCommand(result.packages, managerName,
                                                     processEnvironment, &error);
    if (!result.resolveCommand.isValid()) {
        result.error = error;
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        return result;
    }

    result.resolveProcess = Process::run(result.resolveCommand, 120000);
    if (!result.resolveProcess.success()) {
        result.error = result.resolveProcess.summary();
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        return result;
    }

    QStringList expectedFiles;
    result.packageSpecs = parseDownloadSpecs(result.resolveProcess.stdoutText(), &expectedFiles, &error);
    if (!error.isEmpty()) {
        result.error = error;
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        return result;
    }
    if (result.packageSpecs.isEmpty()) {
        result.error = QStringLiteral("系统软件包管理器没有返回可下载的依赖包（可能已安装但文件不完整）：%1")
                           .arg(result.packages.join(QStringLiteral("、")));
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        return result;
    }

    result.downloadCommand = buildDownloadCommand(result.packageSpecs, result.downloadDirectory,
                                                  processEnvironment, &error);
    if (!result.downloadCommand.isValid()) {
        result.error = error;
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        return result;
    }
    result.downloadProcess = Process::run(result.downloadCommand, 600000);
    if (!result.downloadProcess.success()) {
        result.error = QStringLiteral("apt download 失败：%1").arg(result.downloadProcess.summary());
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        return result;
    }

    QStringList missingFiles;
    for (const QString &fileName : expectedFiles) {
        const QString path = QDir(result.downloadDirectory).filePath(fileName);
        if (QFileInfo(path).isFile()) {
            result.debFiles.append(path);
        } else {
            missingFiles.append(fileName);
        }
    }
    if (!missingFiles.isEmpty()) {
        result.error = QStringLiteral("依赖包下载不完整，缺少：%1").arg(missingFiles.join(QStringLiteral("、")));
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        result.debFiles.clear();
        return result;
    }

    result.installerCommand = buildSystemInstallerCommand(environment, processEnvironment,
                                                          result.debFiles, &error);
    if (!result.installerCommand.isValid()) {
        result.error = error;
        QDir(result.downloadDirectory).removeRecursively();
        result.downloadDirectory.clear();
        result.debFiles.clear();
        return result;
    }

    qint64 pid = 0;
    if (!QProcess::startDetached(result.installerCommand.program, result.installerCommand.arguments,
                                 result.downloadDirectory, &pid)) {
        result.error = QStringLiteral("启动系统软件包安装器失败：%1").arg(result.installerCommand.program);
        return result;
    }
    result.ok = true;
    result.launched = true;
    result.detail = QStringLiteral("已下载 %1 个依赖包到临时目录（%2），并启动系统软件包安装器，请在安装器中确认安装")
                        .arg(result.debFiles.size())
                        .arg(result.downloadDirectory);
    return result;
}

} // namespace t9
