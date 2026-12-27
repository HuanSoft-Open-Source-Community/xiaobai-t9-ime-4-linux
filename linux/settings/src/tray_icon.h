// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心内置托盘：通过 StatusNotifierItem（SNI）在桌面托盘区注册图标，菜单通过
// DBusMenu 导出。托盘并入控制中心进程，不新增第三个程序；无会话 D-Bus、无
// StatusNotifierWatcher 或无 StatusNotifierHost 时静默降级，状态仍可通过 status() 读取。
#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

#include "t9linux/environment.h"
#include "t9linux/onboard_adapter.h"
#include "t9linux/xdg_paths.h"

class QDBusServiceWatcher;

namespace t9 {

/// 托盘菜单/图标触发的动作。
enum class TrayAction {
    ShowOnboard,
    HideOnboard,
    ToggleOnboard,
    OpenControlCenter,
};

/// 托盘运行状态；除 Active 外的取值都表示静默降级（图标不显示，但对象可构造、状态可读、动作可调用）。
enum class TrayState {
    Stopped,      ///< 尚未启动或已停止
    NoSessionBus, ///< 无可用会话 D-Bus
    Unregistered, ///< 会话总线可用，但托盘对象或服务名注册失败
    NoWatcher,    ///< 未发现 StatusNotifierWatcher（或向它注册失败）
    NoHost,       ///< Watcher 存在，但当前没有 StatusNotifierHost 接收托盘项
    Active,       ///< 托盘项已由桌面宿主接管
};

struct TrayStatus {
    TrayState state = TrayState::Stopped;
    bool sessionBus = false;
    bool registered = false;
    bool watcherAvailable = false;
    bool hostRegistered = false;
    bool onboardInstalled = false;
    bool onboardRunning = false;
    QString detail;
};

/// 控制中心内置托盘控制器。
///
/// 仅通过现有 OnboardAdapter 控制 Onboard（用户主动操作，绝不合成按键事件，也不监听/
/// 拦截全局键盘事件）。所有提示通过 callbacks().actionFinished / stateChanged 反馈，
/// 不弹 QMessageBox。
class TrayIcon : public QDBusVirtualObject {
    Q_DECLARE_TR_FUNCTIONS(TrayIcon)

public:
    struct Callbacks {
        /// “打开控制中心”动作（由集成层注入：显示并激活控制中心窗口）；未注入时动作失败并反馈。
        std::function<void()> openControlCenter;
        /// 托盘状态（含降级原因）变化时通知。
        std::function<void(const TrayStatus &status)> stateChanged;
        /// 动作执行结果（可直接展示的说明），用于状态栏/通知；无监听者时静默。
        std::function<void(const QString &message, bool ok)> actionFinished;
    };

    TrayIcon(const XdgPaths &paths, const Environment &environment);
    ~TrayIcon() override;

    TrayIcon(const TrayIcon &) = delete;
    TrayIcon &operator=(const TrayIcon &) = delete;

    /// 启动托盘：导出 SNI 对象并向 StatusNotifierWatcher 注册。无会话总线/无宿主时静默降级，
    /// 不抛错、不弹窗。返回托盘项是否成功导出到会话总线（降级时返回 false）。
    bool start();
    /// 停止托盘：注销服务名与对象、释放监听。可重复调用。
    void stop();
    bool isStarted() const { return started_; }

    const TrayStatus &status() const { return status_; }
    bool isActive() const { return status_.state == TrayState::Active; }
    bool onboardInstalled() const { return status_.onboardInstalled; }
    bool onboardRunning() const { return status_.onboardRunning; }

    void setCallbacks(Callbacks callbacks);
    const Callbacks &callbacks() const { return callbacks_; }

    /// 重新探测 Onboard 安装/运行状态与 Watcher/Host 状态，刷新菜单与 SNI 状态；不弹窗。
    void refresh();

    /// 动作入口（菜单、SNI 激活与集成层共用）。结果通过 callbacks().actionFinished 反馈。
    void triggerAction(TrayAction action);

    /// 按 DBusMenu 菜单项 id 触发动作；分隔符、禁用项或未知 id 返回 false。
    bool activateMenuItem(int id);

    /// 菜单项 id 与动作的映射；分隔符/根节点/未知 id 返回 false。
    static bool actionForMenuItem(int id, TrayAction *action);
    /// 菜单项本地化标签；分隔符/根节点/未知 id 返回空字符串。
    QString menuItemLabel(int id) const;
    /// 当前菜单包含的全部菜单项 id（按显示顺序，含分隔符）。
    static QList<int> menuItemIds();

    /// 最近一次动作反馈文本与成功标记。
    QString lastMessage() const { return lastMessage_; }
    bool lastMessageOk() const { return lastMessageOk_; }

    // ---- D-Bus 对象身份（StatusNotifierItem / DBusMenu 规范固定值） ----
    static QString servicePrefix() { return QStringLiteral("org.kde.StatusNotifierItem-"); }
    static QString sniPath() { return QStringLiteral("/StatusNotifierItem"); }
    static QString sniInterface() { return QStringLiteral("org.kde.StatusNotifierItem"); }
    static QString menuPath() { return QStringLiteral("/MenuBar"); }
    static QString menuInterface() { return QStringLiteral("com.canonical.dbusmenu"); }
    static QString watcherService() { return QStringLiteral("org.kde.StatusNotifierWatcher"); }
    static QString watcherPath() { return QStringLiteral("/StatusNotifierWatcher"); }
    static QString watcherInterface() { return QStringLiteral("org.kde.StatusNotifierWatcher"); }

    static constexpr int MenuRootId = 0;
    static constexpr int MenuShowId = 1;
    static constexpr int MenuHideId = 2;
    static constexpr int MenuToggleId = 3;
    static constexpr int MenuSeparatorId = 4;
    static constexpr int MenuOpenControlCenterId = 5;

    QString serviceName() const { return serviceName_; }

    // ---- QDBusVirtualObject（/StatusNotifierItem 与 /MenuBar 共用本对象） ----
    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

private:
    void shutdownBusObjects();
    void probeOnboardState();
    void publishStatus();
    void probeWatcher();
    void probeHostRegistered();
    void setWatcherAvailable(bool available);
    void registerWithWatcher();
    void bumpMenuRevision();

    void showOnboard();
    void hideOnboard();
    void toggleOnboard();
    void openControlCenter();
    bool startOnboard(QString *error);
    void finishAction(bool ok, const QString &message);

    bool menuItemEnabled(int id) const;
    QString sniStatusString() const;
    QVariantMap sniAllProperties() const;
    QVariant sniProperty(const QString &name) const;
    QVariant toolTip() const;
    QByteArray iconPixels() const;
    QString sniIntrospection() const;
    QString menuIntrospection() const;
    QVariant menuProperty(const QString &name) const;
    QVariantMap menuItemProperties(int id) const;
    QVariant layoutFor(int id, int depth, const QStringList &propertyNames) const;
    QVariant menuGroupProperties(const QList<int> &ids, const QStringList &propertyNames) const;
    bool handleMenuItemEvent(int id, const QString &eventId);
    QDBusMessage handleSniMessage(const QDBusMessage &message);
    QDBusMessage handleMenuMessage(const QDBusMessage &message);

    XdgPaths paths_;
    Environment environment_;
    OnboardAdapter adapter_;
    Callbacks callbacks_;
    TrayStatus status_;
    QString serviceName_;
    QString lastMessage_;
    bool lastMessageOk_ = true;
    quint32 menuRevision_ = 1;
    bool started_ = false;
    bool itemRegistered_ = false;
    bool watcherAvailable_ = false;
    bool watcherRegistered_ = false;
    bool watcherRegistrationPending_ = false;
    bool watcherRegistrationFailed_ = false;
    QString watcherRegistrationError_;
    bool hostRegistered_ = false;
    quint32 watcherGeneration_ = 0;
    QDBusServiceWatcher *serviceWatcher_ = nullptr;
};

} // namespace t9
