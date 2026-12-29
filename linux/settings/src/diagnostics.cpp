// SPDX-License-Identifier: GPL-3.0-or-later
#include "diagnostics.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include "t9linux/dependency_installer.h"
#include "t9linux/fcitx_controller.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/process.h"
#include "t9linux/rime_patch.h"
#include "t9linux/version.h"

namespace t9 {

namespace {

const QString kGroupEnv = QStringLiteral("运行环境");
const QString kGroupRime = QStringLiteral("Rime 数据");
const QString kGroupSchema = QStringLiteral("方案状态");
const QString kGroupOnboard = QStringLiteral("屏幕键盘");

const QString kSchemaId = QStringLiteral("xiaobai_simp");
const QString kActionOpenInstaller = QStringLiteral("open-installer");
const QString kActionDeployRime = QStringLiteral("deploy-rime");
const QString kActionReloadFcitx = QStringLiteral("reload-fcitx");
const QString kActionStartFcitx = QStringLiteral("start-fcitx");
const QString kActionActivateRime = QStringLiteral("activate-rime");
const QString kActionStartOnboard = QStringLiteral("start-onboard");
const QString kActionInstallRimeRuntime = QStringLiteral("install-rime-runtime");

bool readText(const QString &path, bool *exists, QByteArray *content)
{
    *exists = false;
    content->clear();
    const QFileInfo info(path);
    if (!info.exists()) {
        return true;
    }
    *exists = true;
    if (!info.isFile()) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    *content = file.readAll();
    return file.error() == QFileDevice::NoError;
}

QString sessionType(const QProcessEnvironment &env)
{
    const QString type = env.value(QStringLiteral("XDG_SESSION_TYPE")).trimmed().toLower();
    if (type == QLatin1String("wayland")) {
        return QStringLiteral("Wayland");
    }
    if (type == QLatin1String("x11")) {
        return QStringLiteral("X11");
    }
    if (!env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty()) {
        return Diagnostics::tr("Wayland（由 WAYLAND_DISPLAY 推断）");
    }
    if (!env.value(QStringLiteral("DISPLAY")).isEmpty()) {
        return Diagnostics::tr("X11（由 DISPLAY 推断）");
    }
    return QString();
}

QString queryCurrentInputMethod(const QProcessEnvironment &env, FcitxFramework framework,
                                QString *error)
{
    if (framework == FcitxFramework::Fcitx4) {
        // fcitx4 的 fcitx-remote 不接受 -n（-n 不是名称查询而是切换指令）。
        *error = Diagnostics::tr("fcitx4 的 fcitx-remote 不提供当前输入法名称查询（不支持 -n）");
        return QString();
    }
    const QString remoteName = framework == FcitxFramework::Fcitx5 ? QStringLiteral("fcitx5-remote")
                                                                   : QStringLiteral("fcitx-remote");
    const QString program = Executables::find(remoteName, env);
    if (program.isEmpty()) {
        *error = Diagnostics::tr("未找到 %1").arg(remoteName);
        return QString();
    }
    const ProcessResult result = Process::run(program, QStringList() << QStringLiteral("-n"), 2000);
    if (!result.success()) {
        *error = result.errorString.isEmpty()
                         ? Diagnostics::tr("%1 退出码 %2").arg(remoteName).arg(result.exitCode)
                         : result.errorString;
        return QString();
    }
    const QString out = QString::fromUtf8(result.standardOutput).trimmed();
    const QString firstLine = out.section(QLatin1Char('\n'), 0, 0).trimmed();
    if (firstLine.isEmpty()) {
        *error = Diagnostics::tr("%1 -n 没有输出").arg(remoteName);
        return QString();
    }
    return firstLine;
}

/// 读取 fcitx5 Rime 插件的当前方案（只读 D-Bus 调用）。成功返回 true。
bool queryCurrentSchema(QString *schema, QString *error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        *error = Diagnostics::tr("无法连接会话 D-Bus：%1").arg(bus.lastError().message());
        return false;
    }
    const QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.fcitx.Fcitx5"), QStringLiteral("/rime"),
        QStringLiteral("org.fcitx.Fcitx.Rime1"), QStringLiteral("GetCurrentSchema"));
    const QDBusMessage reply = bus.call(message, QDBus::Block, 1500);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        *error = reply.errorMessage().isEmpty() ? Diagnostics::tr("D-Bus 调用失败") : reply.errorMessage();
        return false;
    }
    if (reply.arguments().isEmpty()) {
        *error = Diagnostics::tr("D-Bus 返回为空");
        return false;
    }
    *schema = reply.arguments().first().toString().trimmed();
    if (schema->isEmpty()) {
        *error = Diagnostics::tr("当前没有活动方案");
        return false;
    }
    return true;
}

} // namespace

int DiagnosticReport::count(DiagnosticLevel level) const
{
    int n = 0;
    for (const DiagnosticItem &item : items) {
        if (item.level == level) {
            ++n;
        }
    }
    return n;
}

bool DiagnosticReport::hasAction(const QString &action) const
{
    for (const DiagnosticItem &item : items) {
        if (item.level != DiagnosticLevel::Ok && item.repairAction == action) {
            return true;
        }
    }
    return false;
}

QStringList DiagnosticReport::repairActions() const
{
    QStringList actions;
    for (const DiagnosticItem &item : items) {
        if (item.level != DiagnosticLevel::Ok && !item.repairAction.isEmpty()
            && !actions.contains(item.repairAction)) {
            actions.append(item.repairAction);
        }
    }
    return actions;
}

QStringList DiagnosticReport::orderedRepairActions() const
{
    static const QStringList executionOrder = {
        QStringLiteral("install-rime-runtime"),
        QStringLiteral("deploy-rime"),
        QStringLiteral("start-fcitx"),
        QStringLiteral("reload-fcitx"),
        QStringLiteral("activate-rime"),
        QStringLiteral("start-onboard"),
        QStringLiteral("open-installer"),
    };
    QStringList remaining = repairActions();
    QStringList ordered;
    for (const QString &action : executionOrder) {
        if (remaining.contains(action)) {
            ordered.append(action);
            remaining.removeAll(action);
        }
    }
    ordered.append(remaining);
    return ordered;
}

Diagnostics::Diagnostics(const XdgPaths &paths, const Environment &environment)
    : paths_(paths), environment_(environment)
{
}

QString Diagnostics::levelName(DiagnosticLevel level)
{
    switch (level) {
    case DiagnosticLevel::Ok:
        return tr("正常");
    case DiagnosticLevel::Info:
        return tr("提示");
    case DiagnosticLevel::Warning:
        return tr("警告");
    case DiagnosticLevel::Error:
        return tr("错误");
    }
    return QString();
}

QString Diagnostics::repairActionLabel(const QString &action)
{
    if (action == kActionOpenInstaller) {
        return tr("打开部署安装器");
    }
    if (action == kActionDeployRime) {
        return tr("重新部署 Rime");
    }
    if (action == kActionReloadFcitx) {
        return tr("重载 fcitx 配置");
    }
    if (action == kActionStartFcitx) {
        return tr("启动 fcitx");
    }
    if (action == kActionActivateRime) {
        return tr("切换到 rime 输入法");
    }
    if (action == kActionStartOnboard) {
        return tr("启动屏幕键盘");
    }
    if (action == kActionInstallRimeRuntime) {
        return tr("部署 Rime Lua 运行库");
    }
    return action;
}

QStringList Diagnostics::repairActions()
{
    return QStringList() << kActionOpenInstaller << kActionDeployRime << kActionReloadFcitx
                         << kActionStartFcitx << kActionActivateRime << kActionStartOnboard
                         << kActionInstallRimeRuntime;
}

DiagnosticReport Diagnostics::collect(bool detectRunning) const
{
    DiagnosticReport report;
    const QProcessEnvironment env = paths_.environment();
    const FcitxFramework framework = environment_.activeFramework;
    const bool uos = isUosEnvironment(environment_);
    const bool frameworkKnown = framework != FcitxFramework::Unknown;
    const FcitxInfo *fcitxInfo = nullptr;
    if (framework == FcitxFramework::Fcitx5) {
        fcitxInfo = &environment_.fcitx5;
    } else if (framework == FcitxFramework::Fcitx4) {
        fcitxInfo = &environment_.fcitx4;
    }
    FcitxController controller(framework, paths_);
    OnboardAdapter onboard(paths_);

    const auto add = [&report](const QString &id, const QString &group, const QString &title,
                               const QString &detail, DiagnosticLevel level,
                               const QString &action = QString()) {
        DiagnosticItem item;
        item.id = id;
        item.group = group;
        item.title = title;
        item.detail = detail;
        item.level = level;
        item.repairAction = action;
        report.items.append(item);
    };

    // ------------------------------------------------------------------
    // 运行环境
    // ------------------------------------------------------------------
    add(QStringLiteral("qt-runtime"), kGroupEnv, tr("Qt / DTK 运行时"),
        tr("Qt %1（运行库 %2）· DTK %3（%4）")
            .arg(T9_QT_MAJOR)
            .arg(environment_.qtRuntimeVersion.isEmpty() ? QString::fromLatin1(qVersion())
                                                         : environment_.qtRuntimeVersion)
            .arg(T9_DTK_MAJOR)
            .arg(environment_.dtkVersion.isEmpty() ? tr("未知") : environment_.dtkVersion),
        DiagnosticLevel::Ok);

    const QString session = sessionType(env);
    if (session.isEmpty()) {
        add(QStringLiteral("session-type"), kGroupEnv, tr("桌面会话"),
            tr("未设置 XDG_SESSION_TYPE / DISPLAY / WAYLAND_DISPLAY，无法判断桌面会话类型"),
            DiagnosticLevel::Warning);
    } else {
        add(QStringLiteral("session-type"), kGroupEnv, tr("桌面会话"),
            tr("会话类型：%1（仅用于诊断提示，不自动切换）").arg(session),
            DiagnosticLevel::Ok);
    }

    if (!frameworkKnown) {
        add(QStringLiteral("fcitx-framework"), kGroupEnv, tr("输入法框架"),
            uos ? tr("未检测到 fcitx4 输入法框架。请通过部署安装器安装 fcitx + fcitx-rime 依赖。")
                : tr("未检测到 fcitx5 或 fcitx4 输入法框架。请通过部署安装器安装 fcitx5 + fcitx5-rime 依赖。"),
            DiagnosticLevel::Error, kActionOpenInstaller);
    } else if (framework == FcitxFramework::Fcitx4) {
        add(QStringLiteral("fcitx-framework"), kGroupEnv, tr("输入法框架"),
            uos ? tr("检测到 fcitx4（UOS V20 默认输入法栈）。")
                : tr("fcitx4：%1").arg(environment_.fcitx4.installed ? environment_.fcitx4.binaryPath
                                                                    : tr("未找到可执行文件")),
            DiagnosticLevel::Ok);
    } else {
        add(QStringLiteral("fcitx-framework"), kGroupEnv, tr("输入法框架"),
            tr("fcitx5：%1").arg(environment_.fcitx5.installed ? environment_.fcitx5.binaryPath
                                                                : tr("未找到可执行文件")),
            DiagnosticLevel::Ok);
    }

    if (frameworkKnown) {
        if (detectRunning) {
            if (fcitxInfo && fcitxInfo->running) {
                add(QStringLiteral("fcitx-running"), kGroupEnv, tr("输入法服务"),
                    tr("%1 正在运行").arg(fcitxFrameworkDisplayName(framework)),
                    DiagnosticLevel::Ok);
            } else {
                add(QStringLiteral("fcitx-running"), kGroupEnv, tr("输入法服务"),
                    tr("%1 未运行").arg(fcitxFrameworkDisplayName(framework)),
                    DiagnosticLevel::Warning, kActionStartFcitx);
            }
        } else {
            add(QStringLiteral("fcitx-running"), kGroupEnv, tr("输入法服务"),
                tr("离线模式：未执行运行状态探测"), DiagnosticLevel::Info);
        }

        if (fcitxInfo && fcitxInfo->rimeAddonAvailable) {
            add(QStringLiteral("rime-addon"), kGroupEnv, tr("Rime 输入法插件"),
                tr("可用：%1").arg(fcitxInfo->addonDetail), DiagnosticLevel::Ok);
        } else {
            add(QStringLiteral("rime-addon"), kGroupEnv, tr("Rime 输入法插件"),
                tr("%1 的 Rime 插件不可用：%2")
                    .arg(fcitxFrameworkDisplayName(framework),
                         fcitxInfo ? fcitxInfo->addonDetail : tr("未找到配置")),
                DiagnosticLevel::Error, kActionOpenInstaller);
        }

        if (detectRunning && fcitxInfo && fcitxInfo->running) {
            if (framework == FcitxFramework::Fcitx4) {
                add(QStringLiteral("input-method"), kGroupEnv, tr("当前输入法"),
                    tr("fcitx4 的 fcitx-remote 不提供当前输入法名称查询（不支持 -n），已跳过"),
                    DiagnosticLevel::Info);
            } else {
                QString imError;
                const QString im = queryCurrentInputMethod(env, framework, &imError);
                if (im.isEmpty()) {
                    add(QStringLiteral("input-method"), kGroupEnv, tr("当前输入法"),
                        tr("无法读取当前输入法：%1").arg(imError), DiagnosticLevel::Info);
                } else if (im == QLatin1String("rime") || im.contains(QLatin1String("rime"))) {
                    add(QStringLiteral("input-method"), kGroupEnv, tr("当前输入法"),
                        tr("当前输入法：%1（Rime）").arg(im), DiagnosticLevel::Ok);
                } else {
                    add(QStringLiteral("input-method"), kGroupEnv, tr("当前输入法"),
                        tr("当前输入法为 %1，尚未切换到 rime").arg(im),
                        DiagnosticLevel::Warning, kActionActivateRime);
                }
            }
        } else if (detectRunning) {
            add(QStringLiteral("input-method"), kGroupEnv, tr("当前输入法"),
                tr("输入法服务未运行，跳过当前输入法查询"), DiagnosticLevel::Info);
        }
    }

    // ------------------------------------------------------------------
    // Rime 数据
    // ------------------------------------------------------------------
    const QString rimeUserDir = frameworkKnown ? controller.rimeUserDir() : QString();
    if (!frameworkKnown) {
        add(QStringLiteral("rime-user-dir"), kGroupRime, tr("Rime 用户目录"),
            tr("未检测到受支持的输入法框架，无法定位 Rime 用户目录"), DiagnosticLevel::Info);
    } else {
        const QFileInfo dirInfo(rimeUserDir);
        if (!dirInfo.exists()) {
            add(QStringLiteral("rime-user-dir"), kGroupRime, tr("Rime 用户目录"),
                tr("尚未创建：%1（安装方案或首次部署后生成）").arg(rimeUserDir),
                DiagnosticLevel::Warning, kActionOpenInstaller);
        } else if (!dirInfo.isDir() || !dirInfo.isWritable()) {
            add(QStringLiteral("rime-user-dir"), kGroupRime, tr("Rime 用户目录"),
                tr("目录不可写：%1").arg(rimeUserDir), DiagnosticLevel::Error);
        } else {
            add(QStringLiteral("rime-user-dir"), kGroupRime, tr("Rime 用户目录"),
                rimeUserDir, DiagnosticLevel::Ok);
        }
    }

    if (environment_.rime.rimeSharedDataDirs.isEmpty()) {
        add(QStringLiteral("rime-shared-data"), kGroupRime, tr("Rime 共享数据"),
            uos ? tr("未找到 Rime 共享数据目录（/usr/share/rime-data）；请通过部署安装器安装 librime-data 数据")
                : tr("未找到 Rime 共享数据目录（/usr/share/rime-data）；请通过部署安装器安装 librime-data / "
                     "fcitx5-rime 数据"),
            DiagnosticLevel::Error, kActionOpenInstaller);
    } else if (!environment_.rime.rimeSharedDefaultFound) {
        add(QStringLiteral("rime-shared-data"), kGroupRime, tr("Rime 共享数据"),
            tr("共享数据目录缺少 default.yaml：%1")
                .arg(environment_.rime.rimeSharedDataDirs.join(QStringLiteral("、"))),
            DiagnosticLevel::Warning, kActionOpenInstaller);
    } else {
        add(QStringLiteral("rime-shared-data"), kGroupRime, tr("Rime 共享数据"),
            environment_.rime.rimeSharedDataDirs.join(QStringLiteral("、")), DiagnosticLevel::Ok);
    }

    if (environment_.rime.librimeFound) {
        add(QStringLiteral("librime"), kGroupRime, tr("librime 运行库"),
            environment_.rime.librimeVersion.isEmpty()
                ? environment_.rime.librimeLibraryPath
                : tr("%1（%2）").arg(environment_.rime.librimeLibraryPath,
                                      environment_.rime.librimeVersion),
            DiagnosticLevel::Ok);
    } else {
        add(QStringLiteral("librime"), kGroupRime, tr("librime 运行库"),
            uos ? tr("未找到 librime.so（fcitx-rime 依赖）") : tr("未找到 librime.so（fcitx5-rime 依赖）"),
            DiagnosticLevel::Error,
            kActionOpenInstaller);
    }

    if (environment_.rime.rimeDeployerFound) {
        add(QStringLiteral("rime-deployer"), kGroupRime, tr("rime_deployer"),
            environment_.rime.rimeDeployerPath, DiagnosticLevel::Ok);
    } else {
        add(QStringLiteral("rime-deployer"), kGroupRime, tr("rime_deployer"),
            tr("未找到 rime_deployer，无法重新部署方案（通常由 librime-bin 提供）"),
            DiagnosticLevel::Error, kActionOpenInstaller);
    }

    if (environment_.rime.rimePlugins.contains(QStringLiteral("lua"))) {
        add(QStringLiteral("rime-lua"), kGroupRime, tr("Lua 插件"),
            tr("已发现 librime Lua 插件（方案中的选词记忆、emoji、编码显示依赖它）"),
            DiagnosticLevel::Ok);
    } else if (environment_.activeFramework == FcitxFramework::Fcitx4
               && environment_.rime.rimeLuaReady) {
        add(QStringLiteral("rime-lua"), kGroupRime, tr("Lua 插件"),
            tr("系统 librime 缺少 Lua 插件，已部署随包 Rime Lua 运行库（%1，用户目录 %2）")
                .arg(environment_.rime.runtimeVersion, environment_.rime.runtimeUserLibDir),
            DiagnosticLevel::Ok);
    } else if (environment_.activeFramework == FcitxFramework::Fcitx4
               && environment_.rime.runtimeValid) {
        add(QStringLiteral("rime-lua"), kGroupRime, tr("Lua 插件"),
            tr("系统 librime 缺少 Lua 插件，可部署随包 Rime Lua 运行库（%1）到用户目录，无需系统插件包")
                .arg(environment_.rime.runtimeVersion),
            DiagnosticLevel::Warning, kActionInstallRimeRuntime);
    } else {
        add(QStringLiteral("rime-lua"), kGroupRime, tr("Lua 插件"),
            uos ? tr("未发现 librime Lua 插件；UOS 20 默认软件源未提供该插件，选词记忆、emoji、编码显示等功能不可用"
                     "（需从可信来源手动安装与系统 librime 版本匹配的 Lua 插件）")
                : tr("未发现 librime Lua 插件（librime-plugin-lua）；选词记忆、emoji、编码显示等功能不可用"),
            DiagnosticLevel::Error, kActionOpenInstaller);
    }

    const QString openccPath = paths_.resolveSystemPath(QStringLiteral("/usr/share/opencc/t2s.json"));
    if (QFileInfo::exists(openccPath)) {
        add(QStringLiteral("opencc"), kGroupRime, tr("OpenCC 简繁转换"),
            openccPath, DiagnosticLevel::Ok);
    } else {
        add(QStringLiteral("opencc"), kGroupRime, tr("OpenCC 简繁转换"),
            tr("未找到 %1（librime 简繁转换配置）").arg(openccPath),
            DiagnosticLevel::Warning, kActionOpenInstaller);
    }

    // 笔画/倒查数据（发行版包 rime-data-stroke）：只读检查共享数据目录中的文件。
    QString strokeDictPath;
    QStringList strokeDirs = environment_.rime.rimeSharedDataDirs;
    if (strokeDirs.isEmpty()) {
        strokeDirs << paths_.resolveSystemPath(QStringLiteral("/usr/share/rime-data"));
    }
    for (const QString &dir : strokeDirs) {
        const QString candidate = QDir(dir).filePath(QStringLiteral("stroke.dict.yaml"));
        const QString schemaCandidate = QDir(dir).filePath(QStringLiteral("stroke.schema.yaml"));
        if (QFileInfo::exists(candidate) && QFileInfo::exists(schemaCandidate)) {
            strokeDictPath = candidate;
            break;
        }
    }
    if (!strokeDictPath.isEmpty()) {
        add(QStringLiteral("rime-stroke"), kGroupRime, tr("stroke 笔画数据"),
            tr("已发现 stroke.dict.yaml / stroke.schema.yaml：%1").arg(strokeDictPath),
            DiagnosticLevel::Ok);
    } else {
        const QString strokePackage =
            DependencyInstaller::packageForEnvironment(environment_, QStringLiteral("rime-data-stroke"));
        add(QStringLiteral("rime-stroke"), kGroupRime, tr("stroke 笔画数据"),
            tr("未找到 stroke.dict.yaml / stroke.schema.yaml（%1）；笔画与倒查相关功能不可用")
                .arg(strokePackage.isEmpty() ? QStringLiteral("rime-data-stroke") : strokePackage),
            DiagnosticLevel::Warning, kActionOpenInstaller);
    }

    // ------------------------------------------------------------------
    // 方案状态
    // ------------------------------------------------------------------
    const QString defaultCustom = frameworkKnown
            ? QDir(rimeUserDir).filePath(QStringLiteral("default.custom.yaml"))
            : QString();
    const QString schemaCustom = frameworkKnown
            ? QDir(rimeUserDir).filePath(QStringLiteral("xiaobai_simp.custom.yaml"))
            : QString();

    bool defaultExists = false;
    QByteArray defaultContent;
    bool defaultReadable = false;
    bool defaultValid = true;
    QString defaultError;
    if (frameworkKnown) {
        defaultReadable = readText(defaultCustom, &defaultExists, &defaultContent);
        if (defaultExists && defaultReadable) {
            QStringList keys;
            defaultValid = RimeCustomPatch::listPatchKeys(defaultContent, &keys, &defaultError);
        }
        if (!defaultExists) {
            add(QStringLiteral("default-custom"), kGroupSchema, QStringLiteral("default.custom.yaml"),
                tr("尚未创建用户补丁（部署安装器安装方案时会自动创建）"), DiagnosticLevel::Info);
        } else if (!defaultReadable) {
            add(QStringLiteral("default-custom"), kGroupSchema, QStringLiteral("default.custom.yaml"),
                tr("无法读取：%1").arg(defaultCustom), DiagnosticLevel::Error);
        } else if (!defaultValid) {
            add(QStringLiteral("default-custom"), kGroupSchema, QStringLiteral("default.custom.yaml"),
                tr("补丁结构无法解析：%1").arg(defaultError), DiagnosticLevel::Error);
        } else {
            add(QStringLiteral("default-custom"), kGroupSchema, QStringLiteral("default.custom.yaml"),
                tr("补丁结构可解析：%1").arg(defaultCustom), DiagnosticLevel::Ok);
        }

        if (!defaultExists) {
            add(QStringLiteral("schema-enabled"), kGroupSchema, tr("T9 方案启用状态"),
                tr("尚未启用 xiaobai_simp（缺少 default.custom.yaml）；方案启用由部署安装器负责"),
                DiagnosticLevel::Warning, kActionOpenInstaller);
        } else if (!defaultReadable) {
            add(QStringLiteral("schema-enabled"), kGroupSchema, tr("T9 方案启用状态"),
                tr("无法读取 default.custom.yaml，不能确认 xiaobai_simp 是否启用"),
                DiagnosticLevel::Error, kActionOpenInstaller);
        } else if (defaultValid) {
            if (RimeCustomPatch::containsSchema(defaultContent, kSchemaId)) {
                add(QStringLiteral("schema-enabled"), kGroupSchema, tr("T9 方案启用状态"),
                    tr("已在 default.custom.yaml 中启用 %1").arg(kSchemaId),
                    DiagnosticLevel::Ok);
            } else {
                add(QStringLiteral("schema-enabled"), kGroupSchema, tr("T9 方案启用状态"),
                    tr("default.custom.yaml 未启用 %1；方案启用由部署安装器负责").arg(kSchemaId),
                    DiagnosticLevel::Warning, kActionOpenInstaller);
            }
        } else {
            add(QStringLiteral("schema-enabled"), kGroupSchema, tr("T9 方案启用状态"),
                tr("default.custom.yaml 无法解析，无法确认 xiaobai_simp 是否启用"),
                DiagnosticLevel::Error, kActionOpenInstaller);
        }
    }

    if (frameworkKnown && !schemaCustom.isEmpty()) {
        bool exists = false;
        QByteArray content;
        const bool readable = readText(schemaCustom, &exists, &content);
        if (!exists) {
            add(QStringLiteral("schema-custom"), kGroupSchema, tr("方案补丁"),
                tr("未创建 xiaobai_simp.custom.yaml（使用方案默认设置）"),
                DiagnosticLevel::Info);
        } else if (!readable) {
            add(QStringLiteral("schema-custom"), kGroupSchema, tr("方案补丁"),
                tr("无法读取：%1").arg(schemaCustom), DiagnosticLevel::Error);
        } else {
            QStringList keys;
            QString err;
            if (RimeCustomPatch::listPatchKeys(content, &keys, &err)) {
                add(QStringLiteral("schema-custom"), kGroupSchema, tr("方案补丁"),
                    tr("xiaobai_simp.custom.yaml 可解析（%1 项补丁）").arg(keys.size()),
                    DiagnosticLevel::Ok);
            } else {
                add(QStringLiteral("schema-custom"), kGroupSchema, tr("方案补丁"),
                    tr("xiaobai_simp.custom.yaml 补丁结构无法解析：%1").arg(err),
                    DiagnosticLevel::Error);
            }
        }
    }

    if (frameworkKnown) {
        const QString bmzsPath = QDir(rimeUserDir).filePath(QStringLiteral("bmzs.txt"));
        if (!QFileInfo::exists(bmzsPath)) {
            add(QStringLiteral("bmzs"), kGroupSchema, tr("候选编码展示"),
                tr("未设置 bmzs.txt：按拼音编码显示（等价于 0）"),
                DiagnosticLevel::Info);
        } else {
            bool exists = false;
            QByteArray content;
            if (!readText(bmzsPath, &exists, &content)) {
                add(QStringLiteral("bmzs"), kGroupSchema, tr("候选编码展示"),
                    tr("无法读取 bmzs.txt"), DiagnosticLevel::Error);
            } else {
                const QString compact = QString::fromUtf8(content).remove(QRegularExpression(QStringLiteral("\\s+")));
                if (compact == QLatin1String("1")) {
                    add(QStringLiteral("bmzs"), kGroupSchema, tr("候选编码展示"),
                        tr("bmzs.txt = 1：候选注释显示数字编码"), DiagnosticLevel::Ok);
                } else if (compact.isEmpty() || compact == QLatin1String("0")) {
                    add(QStringLiteral("bmzs"), kGroupSchema, tr("候选编码展示"),
                        tr("bmzs.txt = 0：候选注释显示拼音编码"), DiagnosticLevel::Ok);
                } else {
                    add(QStringLiteral("bmzs"), kGroupSchema, tr("候选编码展示"),
                        tr("bmzs.txt 内容应为 1 或 0，当前为“%1”，方案按拼音处理").arg(compact.left(16)),
                        DiagnosticLevel::Warning);
                }
            }
        }
    }

    if (frameworkKnown) {
        const QStringList required = {
            QStringLiteral("xiaobai_simp.schema.yaml"),
            QStringLiteral("xiaobai_simp.dict.yaml"),
            QStringLiteral("lua/t9_code_comment.lua"),
            QStringLiteral("lua/xiaobai_learning.lua"),
            QStringLiteral("lua/xiaobai_emoji.lua"),
            QStringLiteral("lua/xiaobai_kaomoji.lua"),
        };
        QStringList missing;
        for (const QString &rel : required) {
            if (!QFileInfo::exists(QDir(rimeUserDir).filePath(rel))) {
                missing.append(rel);
            }
        }
        if (missing.isEmpty()) {
            add(QStringLiteral("scheme-files"), kGroupSchema, tr("方案文件"),
                tr("方案文件完整（%1 个）：%2").arg(required.size()).arg(rimeUserDir),
                DiagnosticLevel::Ok);
        } else {
            add(QStringLiteral("scheme-files"), kGroupSchema, tr("方案文件"),
                tr("方案文件不完整，缺少：%1；请通过部署安装器安装方案到 %2")
                    .arg(missing.join(QStringLiteral("、")), rimeUserDir),
                DiagnosticLevel::Error, kActionOpenInstaller);
        }
    }

    if (detectRunning && frameworkKnown && fcitxInfo && fcitxInfo->running) {
        if (framework == FcitxFramework::Fcitx5) {
            QString schema;
            QString err;
            if (queryCurrentSchema(&schema, &err)) {
                if (schema == kSchemaId) {
                    add(QStringLiteral("current-schema"), kGroupSchema, tr("当前 Rime 方案"),
                        tr("当前方案：%1").arg(schema), DiagnosticLevel::Ok);
                } else {
                    add(QStringLiteral("current-schema"), kGroupSchema, tr("当前 Rime 方案"),
                        tr("当前方案为 %1，不是 %2").arg(schema, kSchemaId),
                        DiagnosticLevel::Info);
                }
            } else {
                add(QStringLiteral("current-schema"), kGroupSchema, tr("当前 Rime 方案"),
                    tr("无法通过 D-Bus 读取当前方案：%1").arg(err), DiagnosticLevel::Info);
            }
        } else {
            add(QStringLiteral("current-schema"), kGroupSchema, tr("当前 Rime 方案"),
                tr("fcitx4 的当前方案查询暂未实现"), DiagnosticLevel::Info);
        }
    } else if (detectRunning && frameworkKnown) {
        add(QStringLiteral("current-schema"), kGroupSchema, tr("当前 Rime 方案"),
            tr("输入法服务未运行，跳过当前方案查询"), DiagnosticLevel::Info);
    }

    // ------------------------------------------------------------------
    // 屏幕键盘（Onboard）
    // ------------------------------------------------------------------
    const bool onboardInstalled = onboard.isInstalled();
    if (onboardInstalled) {
        add(QStringLiteral("onboard-installed"), kGroupOnboard, tr("Onboard"),
            tr("已安装：%1").arg(onboard.executable()), DiagnosticLevel::Ok);
    } else {
        add(QStringLiteral("onboard-installed"), kGroupOnboard, tr("Onboard"),
            tr("未安装 onboard，屏幕键盘不可用；请通过部署安装器安装依赖"),
            DiagnosticLevel::Warning, kActionOpenInstaller);
    }

    QStringList missingT9;
    if (!paths_.dataHome().isEmpty()) {
        const QString userLayoutDir = onboard.userLayoutsDir();
        if (!QFileInfo::exists(QDir(userLayoutDir).filePath(QStringLiteral("xiaobai-t9.onboard")))) {
            missingT9 << QStringLiteral("xiaobai-t9.onboard");
        }
        if (!QFileInfo::exists(QDir(userLayoutDir).filePath(QStringLiteral("xiaobai-t9.svg")))) {
            missingT9 << QStringLiteral("xiaobai-t9.svg");
        }
        if (missingT9.isEmpty()) {
            add(QStringLiteral("onboard-t9-layout"), kGroupOnboard, tr("T9 屏幕键盘布局"),
                tr("已安装用户布局：%1").arg(userLayoutDir), DiagnosticLevel::Ok);
        } else {
            add(QStringLiteral("onboard-t9-layout"), kGroupOnboard, tr("T9 屏幕键盘布局"),
                tr("用户布局不完整（缺少：%1）；请通过部署安装器安装 xiaobai-t9 布局到 %2")
                    .arg(missingT9.join(QStringLiteral("、")), userLayoutDir),
                DiagnosticLevel::Warning, kActionOpenInstaller);
        }
    }
    const bool t9LayoutReady = missingT9.isEmpty();
    if (onboardInstalled && onboard.availableLayouts().isEmpty()) {
        add(QStringLiteral("onboard-layouts"), kGroupOnboard, tr("Onboard 布局"),
            tr("未发现任何 Onboard 布局（系统 Phone/Compact 与用户 xiaobai-t9 均缺失）"),
            DiagnosticLevel::Warning, kActionOpenInstaller);
    } else if (onboardInstalled) {
        add(QStringLiteral("onboard-layouts"), kGroupOnboard, tr("Onboard 布局"),
            tr("可用布局：%1").arg(onboard.availableLayouts().join(QStringLiteral("、"))),
            DiagnosticLevel::Ok);
    }

    if (onboardInstalled && detectRunning) {
        QString err;
        const bool running = onboard.isRunning(&err);
        if (!err.isEmpty()) {
            add(QStringLiteral("onboard-running"), kGroupOnboard, tr("Onboard 运行状态"),
                tr("无法检测：%1").arg(err), DiagnosticLevel::Info);
        } else if (running) {
            add(QStringLiteral("onboard-running"), kGroupOnboard, tr("Onboard 运行状态"),
                tr("Onboard 正在运行"), DiagnosticLevel::Ok);
        } else {
            add(QStringLiteral("onboard-running"), kGroupOnboard, tr("Onboard 运行状态"),
                tr("Onboard 未运行"), DiagnosticLevel::Info,
                t9LayoutReady ? kActionStartOnboard : QString());
        }
    } else if (onboardInstalled) {
        add(QStringLiteral("onboard-running"), kGroupOnboard, tr("Onboard 运行状态"),
            tr("离线模式：未检测 Onboard 运行状态"), DiagnosticLevel::Info);
    }

    return report;
}

} // namespace t9
