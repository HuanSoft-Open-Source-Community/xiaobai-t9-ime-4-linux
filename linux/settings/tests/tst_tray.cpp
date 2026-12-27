// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心内置托盘测试：无会话 D-Bus 环境下的构造、菜单/动作映射、静默降级与
// 状态来源（OnboardAdapter / Environment）验证。所有写入都在 T9_TEST_TMP 内。
#include "../../tests/test_support.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QList>
#include <QPair>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVariant>

#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"
#include "tray_icon.h"

using namespace t9;
using namespace t9test;

namespace {

/// 与 tst_onboard_adapter 相同：隔离环境，并显式指向不存在的会话总线，
/// 保证测试永远不会触碰宿主真实会话 D-Bus。
QProcessEnvironment isolatedEnv(const QString &root, const QString &sysroot)
{
    QProcessEnvironment env = baseEnv(root, sysroot);
    env.insert(QStringLiteral("PATH"), root + QStringLiteral("/bin"));
    env.insert(QStringLiteral("XDG_DATA_DIRS"), QStringLiteral("/usr/share"));
    env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
               QStringLiteral("unix:path=") + root + QStringLiteral("/no-such-bus"));
    env.remove(QStringLiteral("DBUS_STARTER_ADDRESS"));
    env.remove(QStringLiteral("DBUS_STARTER_BUS_TYPE"));
    return env;
}

/// 写入“已安装 Onboard”的夹具：假 onboard 可执行文件 + xiaobai-t9 用户布局。
void installOnboardFixture(const QString &root, const QString &marker)
{
    writeScript(root + QStringLiteral("/bin/onboard"),
                QByteArray("printf started > ") + shellQuote(marker).toUtf8() + "\n");
    writeFile(root + QStringLiteral("/xdg-data/onboard/layouts/xiaobai-t9.onboard"),
              "<layout/>\n");
}

struct Recorder {
    QList<TrayStatus> states;
    QList<QPair<QString, bool>> finished;
    int opened = 0;
};

TrayIcon::Callbacks callbacksFor(Recorder *recorder)
{
    TrayIcon::Callbacks callbacks;
    callbacks.stateChanged = [recorder](const TrayStatus &status) { recorder->states.append(status); };
    callbacks.actionFinished = [recorder](const QString &message, bool ok) {
        recorder->finished.append(qMakePair(message, ok));
    };
    callbacks.openControlCenter = [recorder]() { ++recorder->opened; };
    return callbacks;
}

} // namespace

int main(int argc, char *argv[])
{
    Context ctx;
    // 必须在创建任何 Qt D-Bus 连接之前把进程环境指向不存在的总线，避免触碰宿主会话总线。
    const QString busRoot = testRoot(QStringLiteral("tst_tray_bus"));
    qputenv("DBUS_SESSION_BUS_ADDRESS",
            (QStringLiteral("unix:path=") + busRoot + QStringLiteral("/no-such-bus")).toUtf8());
    qunsetenv("DBUS_STARTER_ADDRESS");
    qunsetenv("DBUS_STARTER_BUS_TYPE");

    QCoreApplication app(argc, argv);
    const QDBusConnection bus = QDBusConnection::sessionBus();
    T9_CHECK(ctx, !bus.isConnected());

    // ---------- 菜单/动作的静态映射与本地化标签 ----------
    {
        T9_CHECK_EQ(ctx, TrayIcon::menuItemIds(),
                    QList<int>({TrayIcon::MenuShowId, TrayIcon::MenuHideId, TrayIcon::MenuToggleId,
                                TrayIcon::MenuSeparatorId, TrayIcon::MenuOpenControlCenterId}));
        TrayAction action = TrayAction::OpenControlCenter;
        T9_CHECK(ctx, TrayIcon::actionForMenuItem(TrayIcon::MenuShowId, &action));
        T9_CHECK(ctx, action == TrayAction::ShowOnboard);
        T9_CHECK(ctx, TrayIcon::actionForMenuItem(TrayIcon::MenuHideId, &action));
        T9_CHECK(ctx, action == TrayAction::HideOnboard);
        T9_CHECK(ctx, TrayIcon::actionForMenuItem(TrayIcon::MenuToggleId, &action));
        T9_CHECK(ctx, action == TrayAction::ToggleOnboard);
        T9_CHECK(ctx, TrayIcon::actionForMenuItem(TrayIcon::MenuOpenControlCenterId, &action));
        T9_CHECK(ctx, action == TrayAction::OpenControlCenter);
        T9_CHECK(ctx, !TrayIcon::actionForMenuItem(TrayIcon::MenuSeparatorId, &action));
        T9_CHECK(ctx, !TrayIcon::actionForMenuItem(TrayIcon::MenuRootId, &action));
        T9_CHECK(ctx, !TrayIcon::actionForMenuItem(99, &action));
        T9_CHECK(ctx, !TrayIcon::actionForMenuItem(TrayIcon::MenuToggleId, nullptr));

        const QString root = testRoot(QStringLiteral("tst_tray_labels"));
        const XdgPaths paths(isolatedEnv(root, QString()));
        const Environment environment;
        TrayIcon tray(paths, environment);
        T9_CHECK_EQ(ctx, tray.menuItemLabel(TrayIcon::MenuShowId),
                    TrayIcon::tr("显示屏幕键盘"));
        T9_CHECK_EQ(ctx, tray.menuItemLabel(TrayIcon::MenuHideId),
                    TrayIcon::tr("隐藏屏幕键盘"));
        T9_CHECK_EQ(ctx, tray.menuItemLabel(TrayIcon::MenuToggleId),
                    TrayIcon::tr("切换屏幕键盘"));
        T9_CHECK_EQ(ctx, tray.menuItemLabel(TrayIcon::MenuOpenControlCenterId),
                    TrayIcon::tr("打开控制中心"));
        T9_CHECK_EQ(ctx, tray.menuItemLabel(TrayIcon::MenuSeparatorId), QString());
        T9_CHECK_EQ(ctx, tray.menuItemLabel(TrayIcon::MenuRootId), QString());
        T9_CHECK_EQ(ctx, tray.menuItemLabel(99), QString());
    }

    // ---------- 无会话总线：构造、静默降级、菜单动作仍可用 ----------
    {
        const QString root = testRoot(QStringLiteral("tst_tray_nobus"));
        const QProcessEnvironment env = isolatedEnv(root, root + QStringLiteral("/sysroot"));
        const XdgPaths paths(env);
        const Environment environment;
        TrayIcon tray(paths, environment);
        Recorder recorder;
        TrayIcon::Callbacks partial = callbacksFor(&recorder);
        partial.openControlCenter = nullptr;
        tray.setCallbacks(partial);

        T9_CHECK(ctx, !tray.isStarted());
        T9_CHECK(ctx, tray.status().state == TrayState::Stopped);
        T9_CHECK(ctx, !tray.isActive());
        T9_CHECK_EQ(ctx, tray.status().detail, TrayIcon::tr("托盘未启动"));
        T9_CHECK(ctx, !tray.status().sessionBus);
        T9_CHECK(ctx, !tray.status().registered);
        T9_CHECK(ctx, !tray.status().watcherAvailable);
        T9_CHECK(ctx, !tray.status().hostRegistered);
        T9_CHECK(ctx, !tray.onboardInstalled());
        T9_CHECK(ctx, !tray.onboardRunning());
        T9_CHECK(ctx, recorder.states.isEmpty());

        // 未安装 Onboard 时屏幕键盘菜单项禁用：activateMenuItem 返回 false 且不触发动作。
        T9_CHECK(ctx, !tray.activateMenuItem(TrayIcon::MenuShowId));
        T9_CHECK(ctx, !tray.activateMenuItem(TrayIcon::MenuHideId));
        T9_CHECK(ctx, !tray.activateMenuItem(TrayIcon::MenuToggleId));
        T9_CHECK(ctx, !tray.activateMenuItem(TrayIcon::MenuSeparatorId));
        T9_CHECK(ctx, !tray.activateMenuItem(99));
        T9_CHECK(ctx, recorder.finished.isEmpty());
        T9_CHECK(ctx, tray.lastMessage().isEmpty());

        // 打开控制中心：未注入回调时失败并反馈，不崩溃、不弹窗。
        tray.triggerAction(TrayAction::OpenControlCenter);
        T9_CHECK_EQ(ctx, tray.lastMessage(),
                    TrayIcon::tr("控制中心窗口尚未接入托盘，无法打开"));
        T9_CHECK(ctx, !tray.lastMessageOk());
        T9_CHECK_EQ(ctx, recorder.finished.size(), 1);
        T9_CHECK(ctx, recorder.opened == 0);

        // 注入回调后触发一次，动作直达回调。
        tray.setCallbacks(callbacksFor(&recorder));
        T9_CHECK(ctx, tray.activateMenuItem(TrayIcon::MenuOpenControlCenterId));
        T9_CHECK_EQ(ctx, recorder.opened, 1);
        T9_CHECK_EQ(ctx, tray.lastMessage(), TrayIcon::tr("已打开控制中心"));
        T9_CHECK(ctx, tray.lastMessageOk());
        T9_CHECK_EQ(ctx, recorder.finished.size(), 2);
        T9_CHECK_EQ(ctx, recorder.finished.last().first, TrayIcon::tr("已打开控制中心"));
        T9_CHECK(ctx, recorder.finished.last().second);

        // 未安装 Onboard：显示/隐藏/切换均失败并给出可展示的说明。
        tray.triggerAction(TrayAction::ShowOnboard);
        T9_CHECK_EQ(ctx, tray.lastMessage(),
                    TrayIcon::tr("未安装 Onboard，无法显示屏幕键盘。请通过部署安装器安装后重试。"));
        T9_CHECK(ctx, !tray.lastMessageOk());
        tray.triggerAction(TrayAction::HideOnboard);
        T9_CHECK_EQ(ctx, tray.lastMessage(),
                    TrayIcon::tr("未安装 Onboard，无法隐藏屏幕键盘。请通过部署安装器安装后重试。"));
        T9_CHECK(ctx, !tray.lastMessageOk());
        tray.triggerAction(TrayAction::ToggleOnboard);
        T9_CHECK_EQ(ctx, tray.lastMessage(),
                    TrayIcon::tr("未安装 Onboard，无法切换屏幕键盘。请通过部署安装器安装后重试。"));
        T9_CHECK(ctx, !tray.lastMessageOk());

        // 启动：无会话 D-Bus 时静默降级，返回 false，状态可读。
        T9_CHECK(ctx, !tray.start());
        T9_CHECK(ctx, tray.isStarted());
        T9_CHECK(ctx, tray.status().state == TrayState::NoSessionBus);
        T9_CHECK(ctx, !tray.status().sessionBus);
        T9_CHECK(ctx, !tray.status().registered);
        T9_CHECK(ctx, !tray.isActive());
        T9_CHECK_EQ(ctx, tray.status().detail,
                    TrayIcon::tr("当前会话没有可用的 D-Bus，托盘图标暂不可用"));
        T9_CHECK_EQ(ctx, recorder.states.size(), 1);
        T9_CHECK(ctx, recorder.states.first().state == TrayState::NoSessionBus);

        // 重复 start 仍降级；refresh 不产生重复状态通知、不崩溃。
        T9_CHECK(ctx, !tray.start());
        T9_CHECK(ctx, tray.status().state == TrayState::NoSessionBus);
        T9_CHECK_EQ(ctx, recorder.states.size(), 1);
        tray.refresh();
        T9_CHECK(ctx, tray.status().state == TrayState::NoSessionBus);
        T9_CHECK_EQ(ctx, recorder.states.size(), 1);

        // stop 幂等，状态回到 Stopped 并通知一次。
        tray.stop();
        T9_CHECK(ctx, !tray.isStarted());
        T9_CHECK(ctx, tray.status().state == TrayState::Stopped);
        T9_CHECK_EQ(ctx, tray.status().detail, TrayIcon::tr("托盘未启动"));
        T9_CHECK_EQ(ctx, recorder.states.size(), 2);
        T9_CHECK(ctx, recorder.states.last().state == TrayState::Stopped);
        tray.stop();
        T9_CHECK_EQ(ctx, recorder.states.size(), 2);
        T9_CHECK(ctx, !tray.start());
        T9_CHECK(ctx, tray.status().state == TrayState::NoSessionBus);
        tray.stop();

        // 未启动时 refresh 保持 Stopped。
        tray.refresh();
        T9_CHECK(ctx, tray.status().state == TrayState::Stopped);
        T9_CHECK_EQ(ctx, recorder.states.size(), 4);
    }

    // ---------- 无会话总线但 Onboard 已安装：动作走 OnboardAdapter 并在失败时反馈 ----------
    {
        const QString root = testRoot(QStringLiteral("tst_tray_installed_nobus"));
        const QString marker = root + QStringLiteral("/onboard-started");
        installOnboardFixture(root, marker);
        const QProcessEnvironment env = isolatedEnv(root, root + QStringLiteral("/sysroot"));
        const XdgPaths paths(env);
        Environment environment;
        TrayIcon tray(paths, environment);
        Recorder recorder;
        tray.setCallbacks(callbacksFor(&recorder));

        T9_CHECK(ctx, tray.onboardInstalled());
        T9_CHECK(ctx, !tray.onboardRunning());
        T9_CHECK(ctx, tray.status().state == TrayState::Stopped);
        T9_CHECK(ctx, !tray.status().sessionBus);

        // 已安装时菜单项启用；动作本身因无法连接会话 D-Bus 而失败，不启动进程、不崩溃。
        T9_CHECK(ctx, tray.activateMenuItem(TrayIcon::MenuShowId));
        T9_CHECK(ctx, !tray.lastMessageOk());
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("显示屏幕键盘失败："));
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("无法连接会话 D-Bus"));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 1);

        T9_CHECK(ctx, tray.activateMenuItem(TrayIcon::MenuHideId));
        T9_CHECK(ctx, !tray.lastMessageOk());
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("隐藏屏幕键盘失败："));
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("无法连接会话 D-Bus"));

        T9_CHECK(ctx, tray.activateMenuItem(TrayIcon::MenuToggleId));
        T9_CHECK(ctx, !tray.lastMessageOk());
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("切换屏幕键盘失败："));
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("无法连接会话 D-Bus"));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 3);
        T9_CHECK(ctx, recorder.finished.last().second == false);

        // 未走到启动分支：假 onboard 不应被执行。
        T9_CHECK(ctx, !QFile::exists(marker));

        // 直接触发（如 SNI 激活）与菜单项走同一路径。
        tray.triggerAction(TrayAction::ToggleOnboard);
        T9_CHECK(ctx, !tray.lastMessageOk());
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("切换屏幕键盘失败："));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 4);

        // 启动后状态降级为 NoSessionBus，Onboard 安装状态保持。
        T9_CHECK(ctx, !tray.start());
        T9_CHECK(ctx, tray.status().state == TrayState::NoSessionBus);
        T9_CHECK(ctx, tray.onboardInstalled());
        T9_CHECK(ctx, !tray.onboardRunning());
        tray.stop();
        T9_CHECK(ctx, tray.status().state == TrayState::Stopped);
        T9_CHECK(ctx, tray.onboardInstalled());
    }

    // ---------- 状态来自 OnboardAdapter / Environment，而非硬编码 ----------
    {
        const QString rootA = testRoot(QStringLiteral("tst_tray_env_installed"));
        installOnboardFixture(rootA, rootA + QStringLiteral("/onboard-started"));
        const XdgPaths pathsA(isolatedEnv(rootA, rootA + QStringLiteral("/sysroot")));
        const Environment environmentA;
        TrayIcon installed(pathsA, environmentA);
        T9_CHECK(ctx, installed.onboardInstalled());

        const QString rootB = testRoot(QStringLiteral("tst_tray_env_missing"));
        const XdgPaths pathsB(isolatedEnv(rootB, rootB + QStringLiteral("/sysroot")));
        const Environment environmentB;
        TrayIcon missing(pathsB, environmentB);
        T9_CHECK(ctx, !missing.onboardInstalled());
        missing.triggerAction(TrayAction::ShowOnboard);
        T9_CHECK_CONTAINS(ctx, missing.lastMessage(), QStringLiteral("未安装 Onboard"));

        // Environment 标记已安装但 PATH 中没有 onboard：托盘仍按已安装处理（不启动 Onboard 前
        // 先进入 D-Bus 失败分支，而不是“未安装”分支）。
        const QString rootC = testRoot(QStringLiteral("tst_tray_env_flag"));
        const XdgPaths pathsC(isolatedEnv(rootC, rootC + QStringLiteral("/sysroot")));
        Environment environmentC;
        environmentC.onboard.installed = true;
        TrayIcon flagged(pathsC, environmentC);
        T9_CHECK(ctx, flagged.onboardInstalled());
        T9_CHECK(ctx, !missing.onboardInstalled());
        flagged.triggerAction(TrayAction::ShowOnboard);
        T9_CHECK_CONTAINS(ctx, flagged.lastMessage(), QStringLiteral("显示屏幕键盘失败："));
        T9_CHECK_CONTAINS(ctx, flagged.lastMessage(), QStringLiteral("无法连接会话 D-Bus"));

        // 两个不同夹具分别得到已安装/未安装状态，证明状态随注入环境变化。
        installed.refresh();
        missing.refresh();
        T9_CHECK(ctx, installed.onboardInstalled());
        T9_CHECK(ctx, !missing.onboardInstalled());

        // 未启动托盘时菜单项启用状态跟随已安装状态。
        T9_CHECK(ctx, installed.activateMenuItem(TrayIcon::MenuToggleId));
        T9_CHECK_CONTAINS(ctx, installed.lastMessage(), QStringLiteral("切换屏幕键盘失败："));
        T9_CHECK(ctx, missing.activateMenuItem(TrayIcon::MenuToggleId) == false);
    }

    // ---------- D-Bus 对象自省与消息入口（无总线也可验证映射） ----------
    {
        const QString root = testRoot(QStringLiteral("tst_tray_dbus_surface"));
        installOnboardFixture(root, root + QStringLiteral("/onboard-started"));
        const XdgPaths paths(isolatedEnv(root, root + QStringLiteral("/sysroot")));
        const Environment environment;
        TrayIcon tray(paths, environment);
        Recorder recorder;
        tray.setCallbacks(callbacksFor(&recorder));

        T9_CHECK(ctx, !tray.start());
        T9_CHECK(ctx, tray.status().state == TrayState::NoSessionBus);

        const QString sniXml = tray.introspect(TrayIcon::sniPath());
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("<node>"));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("org.kde.StatusNotifierItem"));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("org.freedesktop.DBus.Properties"));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("org.freedesktop.DBus.Introspectable"));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("<method name=\"Activate\">"));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("<method name=\"SecondaryActivate\">"));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("name=\"Menu\""));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("name=\"IconPixmap\" type=\"a(iiay)\""));
        T9_CHECK_CONTAINS(ctx, sniXml, QStringLiteral("name=\"ToolTip\" type=\"(sa(iiay)ss)\""));

        const QString menuXml = tray.introspect(TrayIcon::menuPath());
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("com.canonical.dbusmenu"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"GetLayout\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"GetGroupProperties\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"GetProperty\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"Event\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"EventGroup\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"AboutToShow\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("<method name=\"AboutToShowGroup\">"));
        T9_CHECK_CONTAINS(ctx, menuXml, QStringLiteral("LayoutUpdated"));
        T9_CHECK_EQ(ctx, tray.introspect(QStringLiteral("/Unknown")), QString());

        // 非方法调用不由虚拟对象处理。
        QDBusMessage signalMessage =
            QDBusMessage::createSignal(TrayIcon::sniPath(), TrayIcon::sniInterface(),
                                       QStringLiteral("NewTitle"));
        T9_CHECK(ctx, !tray.handleMessage(signalMessage, bus));

        // 未知路径不处理。
        QDBusMessage unknownPath = QDBusMessage::createMethodCall(
            QStringLiteral("org.test"), QStringLiteral("/Unknown"), TrayIcon::sniInterface(),
            QStringLiteral("Activate"));
        unknownPath << 0 << 0;
        T9_CHECK(ctx, !tray.handleMessage(unknownPath, bus));

        // DBusMenu Event("clicked") 与菜单项 id 映射到对应动作。
        QDBusMessage click = QDBusMessage::createMethodCall(
            QStringLiteral("org.test"), TrayIcon::menuPath(), TrayIcon::menuInterface(),
            QStringLiteral("Event"));
        click << TrayIcon::MenuToggleId << QStringLiteral("clicked")
              << QVariant::fromValue(QDBusVariant(QVariant())) << 0u;
        T9_CHECK(ctx, tray.handleMessage(click, bus));
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("切换屏幕键盘失败："));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 1);

        // 分隔符的 clicked 事件不触发动作，但仍被正常处理。
        QDBusMessage separatorClick = QDBusMessage::createMethodCall(
            QStringLiteral("org.test"), TrayIcon::menuPath(), TrayIcon::menuInterface(),
            QStringLiteral("Event"));
        separatorClick << TrayIcon::MenuSeparatorId << QStringLiteral("clicked")
                       << QVariant::fromValue(QDBusVariant(QVariant())) << 0u;
        T9_CHECK(ctx, tray.handleMessage(separatorClick, bus));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 1);

        // SNI Activate 切换屏幕键盘；SecondaryActivate 打开控制中心。
        QDBusMessage activate = QDBusMessage::createMethodCall(
            QStringLiteral("org.test"), TrayIcon::sniPath(), TrayIcon::sniInterface(),
            QStringLiteral("Activate"));
        activate << 0 << 0;
        T9_CHECK(ctx, tray.handleMessage(activate, bus));
        T9_CHECK_CONTAINS(ctx, tray.lastMessage(), QStringLiteral("切换屏幕键盘失败："));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 2);

        QDBusMessage secondary = QDBusMessage::createMethodCall(
            QStringLiteral("org.test"), TrayIcon::sniPath(), TrayIcon::sniInterface(),
            QStringLiteral("SecondaryActivate"));
        secondary << 0 << 0;
        T9_CHECK(ctx, tray.handleMessage(secondary, bus));
        T9_CHECK_EQ(ctx, recorder.opened, 1);
        T9_CHECK_EQ(ctx, tray.lastMessage(), TrayIcon::tr("已打开控制中心"));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 3);

        // 参数个数不对的 Activate 不被执行（错误回复由虚拟对象发出，无总线时静默丢弃）。
        QDBusMessage badActivate = QDBusMessage::createMethodCall(
            QStringLiteral("org.test"), TrayIcon::sniPath(), TrayIcon::sniInterface(),
            QStringLiteral("Activate"));
        T9_CHECK(ctx, tray.handleMessage(badActivate, bus));
        T9_CHECK_EQ(ctx, recorder.finished.size(), 3);

        tray.stop();
    }

    return finish(ctx, "tst_tray");
}
