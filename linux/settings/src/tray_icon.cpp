// SPDX-License-Identifier: GPL-3.0-or-later
#include "tray_icon.h"

#include <QAtomicInt>
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QMetaType>
#include <QTimer>
#include <QTypeInfo>
#include <QVariant>

#include <utility>

#include "t9linux/app_identity.h"

namespace t9 {

// 以下结构体只用于本翻译单元的 D-Bus 参数编组，均在 qDBusRegisterMetaType 中注册。
struct TrayIconPixmap {
    int width = 0;
    int height = 0;
    QByteArray data;
};

struct TrayIconPixmapList {
    QList<TrayIconPixmap> items;
};

struct TrayToolTip {
    QString iconName;
    TrayIconPixmapList iconPixmaps;
    QString title;
    QString description;
};

struct TrayMenuLayout {
    int id = 0;
    QVariantMap properties;
    QVariantList children;
};

struct TrayMenuProperties {
    int id = 0;
    QVariantMap properties;
};

struct TrayMenuPropertiesList {
    QList<TrayMenuProperties> items;
};

struct TrayMenuEventResult {
    int id = 0;
    QString error;
};

struct TrayMenuEventResultList {
    QList<TrayMenuEventResult> items;
};

struct TrayIntList {
    QList<int> values;
};

} // namespace t9

// Qt5 的 qDBusRegisterMetaType / qMetaTypeId 要求类型先经 Q_DECLARE_METATYPE 声明；
// Qt6 同样接受这些声明。声明必须早于下方 operator 中首次使用 qMetaTypeId<T>()，
// 否则 Qt 6.7 会报 “specialization of QMetaTypeId<...> after instantiation”。
Q_DECLARE_METATYPE(t9::TrayIconPixmap)
Q_DECLARE_METATYPE(t9::TrayIconPixmapList)
Q_DECLARE_METATYPE(t9::TrayToolTip)
Q_DECLARE_METATYPE(t9::TrayMenuLayout)
Q_DECLARE_METATYPE(t9::TrayMenuProperties)
Q_DECLARE_METATYPE(t9::TrayMenuPropertiesList)
Q_DECLARE_METATYPE(t9::TrayMenuEventResult)
Q_DECLARE_METATYPE(t9::TrayMenuEventResultList)
Q_DECLARE_METATYPE(t9::TrayIntList)

namespace t9 {

QDBusArgument &operator<<(QDBusArgument &argument, const TrayIconPixmap &pixmap)
{
    argument.beginStructure();
    argument << pixmap.width << pixmap.height << pixmap.data;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayIconPixmap &pixmap)
{
    argument.beginStructure();
    argument >> pixmap.width >> pixmap.height >> pixmap.data;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayIconPixmapList &pixmaps)
{
    argument.beginArray(qMetaTypeId<TrayIconPixmap>());
    for (const TrayIconPixmap &pixmap : pixmaps.items) {
        argument << pixmap;
    }
    argument.endArray();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayIconPixmapList &pixmaps)
{
    argument.beginArray();
    while (!argument.atEnd()) {
        TrayIconPixmap pixmap;
        argument >> pixmap;
        pixmaps.items.append(pixmap);
    }
    argument.endArray();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayToolTip &tooltip)
{
    argument.beginStructure();
    argument << tooltip.iconName << tooltip.iconPixmaps << tooltip.title << tooltip.description;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayToolTip &tooltip)
{
    argument.beginStructure();
    argument >> tooltip.iconName >> tooltip.iconPixmaps >> tooltip.title >> tooltip.description;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayMenuLayout &layout)
{
    argument.beginStructure();
    argument << layout.id << layout.properties << layout.children;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayMenuLayout &layout)
{
    argument.beginStructure();
    argument >> layout.id >> layout.properties >> layout.children;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayMenuProperties &properties)
{
    argument.beginStructure();
    argument << properties.id << properties.properties;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayMenuProperties &properties)
{
    argument.beginStructure();
    argument >> properties.id >> properties.properties;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayMenuPropertiesList &list)
{
    argument.beginArray(qMetaTypeId<TrayMenuProperties>());
    for (const TrayMenuProperties &item : list.items) {
        argument << item;
    }
    argument.endArray();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayMenuPropertiesList &list)
{
    argument.beginArray();
    while (!argument.atEnd()) {
        TrayMenuProperties item;
        argument >> item;
        list.items.append(item);
    }
    argument.endArray();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayMenuEventResult &result)
{
    argument.beginStructure();
    argument << result.id << result.error;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayMenuEventResult &result)
{
    argument.beginStructure();
    argument >> result.id >> result.error;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayMenuEventResultList &list)
{
    argument.beginArray(qMetaTypeId<TrayMenuEventResult>());
    for (const TrayMenuEventResult &item : list.items) {
        argument << item;
    }
    argument.endArray();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayMenuEventResultList &list)
{
    argument.beginArray();
    while (!argument.atEnd()) {
        TrayMenuEventResult item;
        argument >> item;
        list.items.append(item);
    }
    argument.endArray();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const TrayIntList &list)
{
    argument.beginArray(qMetaTypeId<int>());
    for (int value : list.values) {
        argument << value;
    }
    argument.endArray();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, TrayIntList &list)
{
    argument.beginArray();
    while (!argument.atEnd()) {
        int value = 0;
        argument >> value;
        list.values.append(value);
    }
    argument.endArray();
    return argument;
}

} // namespace t9

namespace t9 {

namespace {

QAtomicInt s_instanceCounter;

struct TrayMenuEvent {
    int id = 0;
    QString eventId;
};

/// 注册本文件用到的自定义 D-Bus 类型，只执行一次。
void ensureMetaTypes()
{
    static const bool registered = []() {
        (void)qDBusRegisterMetaType<TrayIconPixmap>();
        (void)qDBusRegisterMetaType<TrayIconPixmapList>();
        (void)qDBusRegisterMetaType<TrayToolTip>();
        (void)qDBusRegisterMetaType<TrayMenuLayout>();
        (void)qDBusRegisterMetaType<TrayMenuProperties>();
        (void)qDBusRegisterMetaType<TrayMenuPropertiesList>();
        (void)qDBusRegisterMetaType<TrayMenuEventResult>();
        (void)qDBusRegisterMetaType<TrayMenuEventResultList>();
        (void)qDBusRegisterMetaType<TrayIntList>();
        return true;
    }();
    Q_UNUSED(registered);
}

/// 兼容 Qt5（userType + qMetaTypeId）与 Qt6（metaType + fromType）的类型判断。
template <typename T>
bool variantHasType(const QVariant &value)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return value.metaType() == QMetaType::fromType<T>();
#else
    return value.userType() == qMetaTypeId<T>();
#endif
}

bool variantIsVariantList(const QVariant &value)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return value.metaType().id() == QMetaType::QVariantList;
#else
    return value.userType() == QMetaType::QVariantList;
#endif
}

/// 拆开 D-Bus variant 参数；收到 v 类型时 Qt 会包一层 QDBusVariant。
QVariant unwrapVariant(const QVariant &value)
{
    if (variantHasType<QDBusVariant>(value)) {
        return value.value<QDBusVariant>().variant();
    }
    return value;
}

/// 解析 ai 参数：Qt 会按签名交付 QDBusArgument，同时兼容已解包为列表的情况。
QList<int> demarshalIntList(const QVariant &value)
{
    QList<int> result;
    if (variantHasType<QDBusArgument>(value)) {
        const QDBusArgument argument = value.value<QDBusArgument>();
        argument.beginArray();
        while (!argument.atEnd()) {
            int item = 0;
            argument >> item;
            result.append(item);
        }
        argument.endArray();
        return result;
    }
    if (variantHasType<TrayIntList>(value)) {
        return value.value<TrayIntList>().values;
    }
    if (variantIsVariantList(value)) {
        const QVariantList list = value.toList();
        for (const QVariant &item : list) {
            result.append(item.toInt());
        }
        return result;
    }
    if (value.canConvert<QList<int>>()) {
        return value.value<QList<int>>();
    }
    return result;
}

/// 解析 as 参数：Qt 通常交付 QStringList，同时兼容 QDBusArgument 与 QVariantList。
QStringList demarshalStringList(const QVariant &value)
{
    if (variantHasType<QDBusArgument>(value)) {
        QStringList result;
        const QDBusArgument argument = value.value<QDBusArgument>();
        argument.beginArray();
        while (!argument.atEnd()) {
            QString item;
            argument >> item;
            result.append(item);
        }
        argument.endArray();
        return result;
    }
    if (variantIsVariantList(value)) {
        QStringList result;
        const QVariantList list = value.toList();
        for (const QVariant &item : list) {
            result.append(item.toString());
        }
        return result;
    }
    return value.toStringList();
}

/// 解析 EventGroup 的 a(isvu) 参数。
QList<TrayMenuEvent> demarshalMenuEvents(const QVariant &value)
{
    QList<TrayMenuEvent> events;
    auto readEvent = [&events](const QDBusArgument &argument) {
        argument.beginStructure();
        TrayMenuEvent event;
        QDBusVariant data;
        uint timestamp = 0;
        argument >> event.id >> event.eventId >> data >> timestamp;
        argument.endStructure();
        events.append(event);
    };
    if (variantHasType<QDBusArgument>(value)) {
        const QDBusArgument argument = value.value<QDBusArgument>();
        argument.beginArray();
        while (!argument.atEnd()) {
            readEvent(argument);
        }
        argument.endArray();
        return events;
    }
    if (variantIsVariantList(value)) {
        const QVariantList list = value.toList();
        for (const QVariant &item : list) {
            if (variantHasType<QDBusArgument>(item)) {
                readEvent(item.value<QDBusArgument>());
            }
        }
    }
    return events;
}

/// 处理 org.freedesktop.DBus.Properties 的 Get/GetAll/Set 消息。
QDBusMessage handleProperties(const QDBusMessage &message,
                              const QString &interfaceName,
                              const std::function<QVariant(const QString &)> &lookup,
                              const std::function<QVariantMap()> &all)
{
    const QString member = message.member();
    const QList<QVariant> arguments = message.arguments();
    if (member == QLatin1String("Get")) {
        if (arguments.size() != 2) {
            return message.createErrorReply(QDBusError::InvalidArgs, TrayIcon::tr("Properties.Get 需要接口名与属性名"));
        }
        const QString requestedInterface = arguments.at(0).toString();
        const QString name = arguments.at(1).toString();
        if (requestedInterface != interfaceName) {
            return message.createErrorReply(QDBusError::UnknownInterface, TrayIcon::tr("未知接口：%1").arg(requestedInterface));
        }
        const QVariant value = lookup(name);
        if (!value.isValid()) {
            return message.createErrorReply(QDBusError::UnknownProperty, TrayIcon::tr("未知属性：%1").arg(name));
        }
        QDBusMessage reply = message.createReply();
        reply << QVariant::fromValue(QDBusVariant(value));
        return reply;
    }
    if (member == QLatin1String("GetAll")) {
        if (arguments.size() != 1) {
            return message.createErrorReply(QDBusError::InvalidArgs, TrayIcon::tr("Properties.GetAll 需要接口名"));
        }
        const QString requestedInterface = arguments.at(0).toString();
        if (requestedInterface != interfaceName) {
            return message.createErrorReply(QDBusError::UnknownInterface, TrayIcon::tr("未知接口：%1").arg(requestedInterface));
        }
        QDBusMessage reply = message.createReply();
        reply << all();
        return reply;
    }
    if (member == QLatin1String("Set")) {
        if (arguments.size() != 3) {
            return message.createErrorReply(QDBusError::InvalidArgs, TrayIcon::tr("Properties.Set 需要接口名、属性名与属性值"));
        }
        const QString requestedInterface = arguments.at(0).toString();
        const QString name = arguments.at(1).toString();
        if (requestedInterface != interfaceName) {
            return message.createErrorReply(QDBusError::UnknownInterface, TrayIcon::tr("未知接口：%1").arg(requestedInterface));
        }
        if (!lookup(name).isValid()) {
            return message.createErrorReply(QDBusError::UnknownProperty, TrayIcon::tr("未知属性：%1").arg(name));
        }
        return message.createErrorReply(QDBusError::PropertyReadOnly, TrayIcon::tr("属性 %1 为只读").arg(name));
    }
    return message.createErrorReply(QDBusError::UnknownMethod, TrayIcon::tr("未知方法：%1").arg(member));
}

QString standardIntrospection()
{
    return QStringLiteral(
        "<interface name=\"org.freedesktop.DBus.Introspectable\">"
        "<method name=\"Introspect\"><arg name=\"xml_data\" type=\"s\" direction=\"out\"/></method>"
        "</interface>"
        "<interface name=\"org.freedesktop.DBus.Peer\">"
        "<method name=\"Ping\"/>"
        "</interface>"
        "<interface name=\"org.freedesktop.DBus.Properties\">"
        "<method name=\"Get\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"property_name\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"value\" type=\"v\" direction=\"out\"/></method>"
        "<method name=\"GetAll\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"values\" type=\"a{sv}\" direction=\"out\"/></method>"
        "<method name=\"Set\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"property_name\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"value\" type=\"v\" direction=\"in\"/></method>"
        "</interface>");
}

} // namespace

TrayIcon::TrayIcon(const XdgPaths &paths, const Environment &environment)
    : paths_(paths)
    , environment_(environment)
    , adapter_(paths)
{
    ensureMetaTypes();
    status_.state = TrayState::Stopped;
    status_.onboardInstalled = environment_.onboard.installed;
    status_.detail = tr("托盘未启动");
    // 构造即探测一次 Onboard 安装/运行状态，使 status() 在 start() 之前也准确。
    probeOnboardState();
}

TrayIcon::~TrayIcon()
{
    callbacks_ = Callbacks();
    shutdownBusObjects();
    started_ = false;
    status_.sessionBus = false;
}

void TrayIcon::setCallbacks(Callbacks callbacks)
{
    callbacks_ = std::move(callbacks);
}

bool TrayIcon::start()
{
    if (started_ && itemRegistered_) {
        return true;
    }
    if (started_) {
        // 上一次启动未完成注册（例如当时没有会话总线），先清理再重试。
        shutdownBusObjects();
    }
    menuRevision_ = 1;
    started_ = true;
    watcherAvailable_ = false;
    watcherRegistered_ = false;
    watcherRegistrationPending_ = false;
    watcherRegistrationFailed_ = false;
    watcherRegistrationError_.clear();
    hostRegistered_ = false;
    serviceName_.clear();
    ++watcherGeneration_;

    QDBusConnection bus = QDBusConnection::sessionBus();
    status_.sessionBus = bus.isConnected();
    probeOnboardState();
    if (!status_.sessionBus) {
        publishStatus();
        return false;
    }

    const bool sniRegistered = bus.registerVirtualObject(sniPath(), this);
    const bool menuRegistered = sniRegistered && bus.registerVirtualObject(menuPath(), this);
    if (!sniRegistered || !menuRegistered) {
        if (menuRegistered) {
            bus.unregisterObject(menuPath(), QDBusConnection::UnregisterNode);
        }
        if (sniRegistered) {
            bus.unregisterObject(sniPath(), QDBusConnection::UnregisterNode);
        }
        publishStatus();
        return false;
    }
    const QString name = servicePrefix()
        + QString::number(QCoreApplication::applicationPid())
        + QLatin1Char('-')
        + QString::number(s_instanceCounter.fetchAndAddOrdered(1));
    if (!bus.registerService(name)) {
        bus.unregisterObject(menuPath(), QDBusConnection::UnregisterNode);
        bus.unregisterObject(sniPath(), QDBusConnection::UnregisterNode);
        publishStatus();
        return false;
    }
    serviceName_ = name;
    itemRegistered_ = true;

    serviceWatcher_ = new QDBusServiceWatcher(watcherService(), bus,
                                              QDBusServiceWatcher::WatchForRegistration
                                                  | QDBusServiceWatcher::WatchForUnregistration,
                                              this);
    QObject::connect(serviceWatcher_, &QDBusServiceWatcher::serviceRegistered, this,
                     [this](const QString &service) {
                         if (service == watcherService()) {
                             setWatcherAvailable(true);
                         }
                     });
    QObject::connect(serviceWatcher_, &QDBusServiceWatcher::serviceUnregistered, this,
                     [this](const QString &service) {
                         if (service == watcherService()) {
                             setWatcherAvailable(false);
                         }
                     });

    publishStatus();
    probeWatcher();
    return true;
}

void TrayIcon::stop()
{
    shutdownBusObjects();
    started_ = false;
    status_.sessionBus = false;
    watcherAvailable_ = false;
    watcherRegistered_ = false;
    watcherRegistrationPending_ = false;
    watcherRegistrationFailed_ = false;
    watcherRegistrationError_.clear();
    hostRegistered_ = false;
    serviceName_.clear();
    publishStatus();
}

void TrayIcon::shutdownBusObjects()
{
    ++watcherGeneration_;
    if (serviceWatcher_) {
        QObject::disconnect(serviceWatcher_, nullptr, this, nullptr);
        serviceWatcher_->deleteLater();
        serviceWatcher_ = nullptr;
    }
    if (itemRegistered_ && status_.sessionBus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            if (!serviceName_.isEmpty()) {
                bus.unregisterService(serviceName_);
            }
            bus.unregisterObject(menuPath(), QDBusConnection::UnregisterNode);
            bus.unregisterObject(sniPath(), QDBusConnection::UnregisterNode);
        }
    }
    itemRegistered_ = false;
}

void TrayIcon::refresh()
{
    probeOnboardState();
    if (!started_) {
        publishStatus();
        return;
    }
    if (status_.sessionBus && itemRegistered_) {
        if (!watcherAvailable_) {
            probeWatcher();
        } else if (watcherRegistered_) {
            probeHostRegistered();
        } else if (!watcherRegistrationPending_) {
            registerWithWatcher();
        }
    }
    publishStatus();
}

void TrayIcon::probeOnboardState()
{
    const bool installed = environment_.onboard.installed || adapter_.isInstalled();
    bool running = false;
    if (installed) {
        QString error;
        running = adapter_.isRunning(&error);
    }
    const bool installedChanged = status_.onboardInstalled != installed;
    const bool runningChanged = status_.onboardRunning != running;
    status_.onboardInstalled = installed;
    status_.onboardRunning = running;

    if (runningChanged && started_ && status_.sessionBus && itemRegistered_) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            QDBusMessage signal = QDBusMessage::createSignal(sniPath(), sniInterface(), QStringLiteral("NewStatus"));
            signal << sniStatusString();
            bus.send(signal);
        }
    }
    if (installedChanged) {
        bumpMenuRevision();
    }
}

void TrayIcon::publishStatus()
{
    TrayStatus next;
    next.onboardInstalled = status_.onboardInstalled;
    next.onboardRunning = status_.onboardRunning;
    next.sessionBus = status_.sessionBus;
    next.registered = itemRegistered_;
    next.watcherAvailable = watcherAvailable_;
    next.hostRegistered = hostRegistered_;
    next.state = TrayState::Stopped;
    next.detail = tr("托盘未启动");
    if (started_) {
        if (!status_.sessionBus) {
            next.state = TrayState::NoSessionBus;
            next.detail = tr("当前会话没有可用的 D-Bus，托盘图标暂不可用");
        } else if (!itemRegistered_) {
            next.state = TrayState::Unregistered;
            next.detail = tr("托盘图标注册失败，暂不可用");
        } else if (!watcherAvailable_) {
            next.state = TrayState::NoWatcher;
            next.detail = tr("未检测到 StatusNotifierWatcher，托盘图标暂不显示");
        } else if (watcherRegistrationFailed_) {
            next.state = TrayState::NoWatcher;
            next.detail = tr("向 StatusNotifierWatcher 注册托盘项失败：%1")
                              .arg(watcherRegistrationError_.isEmpty() ? tr("未知错误")
                                                                       : watcherRegistrationError_);
        } else if (!watcherRegistered_) {
            next.state = TrayState::NoHost;
            next.detail = tr("正在向 StatusNotifierWatcher 注册托盘项");
        } else if (!hostRegistered_) {
            next.state = TrayState::NoHost;
            next.detail = tr("当前桌面没有 StatusNotifierHost，托盘图标暂不显示");
        } else {
            next.state = TrayState::Active;
            next.detail = tr("托盘图标已由桌面宿主接管");
        }
    }
    if (next.state == status_.state && next.sessionBus == status_.sessionBus
        && next.registered == status_.registered && next.watcherAvailable == status_.watcherAvailable
        && next.hostRegistered == status_.hostRegistered
        && next.onboardInstalled == status_.onboardInstalled
        && next.onboardRunning == status_.onboardRunning && next.detail == status_.detail) {
        return;
    }
    status_ = next;
    if (callbacks_.stateChanged) {
        callbacks_.stateChanged(status_);
    }
}

void TrayIcon::probeWatcher()
{
    if (!started_ || !status_.sessionBus) {
        return;
    }
    const quint32 generation = watcherGeneration_;
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
                                                       QStringLiteral("/org/freedesktop/DBus"),
                                                       QStringLiteral("org.freedesktop.DBus"),
                                                       QStringLiteral("NameHasOwner"));
    call << watcherService();
    QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(call);
    auto *pendingWatcher = new QDBusPendingCallWatcher(pending, this);
    QObject::connect(pendingWatcher, &QDBusPendingCallWatcher::finished, this,
                     [this, generation](QDBusPendingCallWatcher *callWatcher) {
                         callWatcher->deleteLater();
                         if (!started_ || generation != watcherGeneration_) {
                             return;
                         }
                         const QDBusMessage reply = callWatcher->reply();
                         const bool available = reply.type() == QDBusMessage::ReplyMessage
                             && !reply.arguments().isEmpty() && reply.arguments().constFirst().toBool();
                         if (available) {
                             setWatcherAvailable(true);
                         } else {
                             publishStatus();
                         }
                     });
}

void TrayIcon::setWatcherAvailable(bool available)
{
    if (!started_ || watcherAvailable_ == available) {
        return;
    }
    ++watcherGeneration_;
    watcherAvailable_ = available;
    watcherRegistered_ = false;
    watcherRegistrationPending_ = false;
    watcherRegistrationFailed_ = false;
    watcherRegistrationError_.clear();
    hostRegistered_ = false;
    if (available) {
        registerWithWatcher();
    }
    publishStatus();
}

void TrayIcon::registerWithWatcher()
{
    if (!started_ || !watcherAvailable_ || watcherRegistrationPending_ || serviceName_.isEmpty()) {
        return;
    }
    watcherRegistrationPending_ = true;
    watcherRegistrationFailed_ = false;
    watcherRegistrationError_.clear();
    const quint32 generation = watcherGeneration_;
    QDBusMessage call = QDBusMessage::createMethodCall(watcherService(), watcherPath(), watcherInterface(),
                                                       QStringLiteral("RegisterStatusNotifierItem"));
    call << serviceName_;
    QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(call);
    auto *pendingWatcher = new QDBusPendingCallWatcher(pending, this);
    QObject::connect(pendingWatcher, &QDBusPendingCallWatcher::finished, this,
                     [this, generation](QDBusPendingCallWatcher *callWatcher) {
                         callWatcher->deleteLater();
                         if (!started_ || generation != watcherGeneration_) {
                             return;
                         }
                         watcherRegistrationPending_ = false;
                         const QDBusMessage reply = callWatcher->reply();
                         if (reply.type() == QDBusMessage::ErrorMessage) {
                             watcherRegistrationFailed_ = true;
                             watcherRegistrationError_ = reply.errorMessage();
                         } else {
                             watcherRegistered_ = true;
                             probeHostRegistered();
                         }
                         publishStatus();
                     });
    publishStatus();
}

void TrayIcon::probeHostRegistered()
{
    if (!started_ || !watcherRegistered_) {
        return;
    }
    const quint32 generation = watcherGeneration_;
    QDBusMessage call = QDBusMessage::createMethodCall(watcherService(), watcherPath(),
                                                       QStringLiteral("org.freedesktop.DBus.Properties"),
                                                       QStringLiteral("Get"));
    call << watcherInterface() << QStringLiteral("IsStatusNotifierHostRegistered");
    QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(call);
    auto *pendingWatcher = new QDBusPendingCallWatcher(pending, this);
    QObject::connect(pendingWatcher, &QDBusPendingCallWatcher::finished, this,
                     [this, generation](QDBusPendingCallWatcher *callWatcher) {
                         callWatcher->deleteLater();
                         if (!started_ || generation != watcherGeneration_) {
                             return;
                         }
                         const QDBusMessage reply = callWatcher->reply();
                         bool hostRegistered = false;
                         if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                             hostRegistered = unwrapVariant(reply.arguments().constFirst()).toBool();
                         }
                         if (hostRegistered_ != hostRegistered) {
                             hostRegistered_ = hostRegistered;
                             if (hostRegistered) {
                                 probeOnboardState();
                             }
                         }
                         publishStatus();
                     });
}

void TrayIcon::bumpMenuRevision()
{
    ++menuRevision_;
    if (!started_ || !status_.sessionBus || !itemRegistered_) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage signal = QDBusMessage::createSignal(menuPath(), menuInterface(), QStringLiteral("LayoutUpdated"));
    signal << menuRevision_ << 0;
    bus.send(signal);
}

QString TrayIcon::sniStatusString() const
{
    return status_.onboardRunning ? QStringLiteral("Active") : QStringLiteral("Passive");
}

QByteArray TrayIcon::iconPixels() const
{
    constexpr int size = 32;
    constexpr int radius = 7;
    QByteArray pixels(size * size * 4, '\0');
    auto putPixel = [&pixels, size](int x, int y, quint8 red, quint8 green, quint8 blue, quint8 alpha) {
        const int offset = (y * size + x) * 4;
        pixels[offset] = static_cast<char>(alpha);
        pixels[offset + 1] = static_cast<char>(red);
        pixels[offset + 2] = static_cast<char>(green);
        pixels[offset + 3] = static_cast<char>(blue);
    };
    const auto insideRoundedRect = [radius](int x, int y) {
        if ((x < radius || x >= size - radius) && (y < radius || y >= size - radius)) {
            const int centerX = x < radius ? radius : size - 1 - radius;
            const int centerY = y < radius ? radius : size - 1 - radius;
            return (x - centerX) * (x - centerX) + (y - centerY) * (y - centerY) <= radius * radius;
        }
        return true;
    };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (insideRoundedRect(x, y)) {
                // 品牌蓝圆角方块。
                putPixel(x, y, 0x2f, 0x6b, 0xff, 0xff);
            }
        }
    }
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            const int centerX = 8 + column * 8;
            const int centerY = 8 + row * 8;
            for (int y = centerY - 2; y <= centerY + 2; ++y) {
                for (int x = centerX - 2; x <= centerX + 2; ++x) {
                    if ((x - centerX) * (x - centerX) + (y - centerY) * (y - centerY) <= 4) {
                        putPixel(x, y, 0xff, 0xff, 0xff, 0xff);
                    }
                }
            }
        }
    }
    return pixels;
}

QVariant TrayIcon::toolTip() const
{
    TrayToolTip tooltip;
    tooltip.iconName = app_identity::settingsIconName();
    tooltip.iconPixmaps.items.append(TrayIconPixmap{32, 32, iconPixels()});
    tooltip.title = tr("小白 T9 屏幕键盘");
    tooltip.description = tr("控制 Onboard 屏幕键盘");
    return QVariant::fromValue(tooltip);
}

QVariantMap TrayIcon::sniAllProperties() const
{
    QVariantMap properties;
    static const char *const names[] = {
        "Category",
        "Id",
        "Title",
        "Status",
        "WindowId",
        "IconName",
        "IconPixmap",
        "OverlayIconName",
        "OverlayIconPixmap",
        "AttentionIconName",
        "AttentionIconPixmap",
        "AttentionMovieName",
        "ToolTip",
        "ItemIsMenu",
        "Menu",
    };
    for (const char *name : names) {
        properties.insert(QLatin1String(name), sniProperty(QLatin1String(name)));
    }
    return properties;
}

QVariant TrayIcon::sniProperty(const QString &name) const
{
    ensureMetaTypes();
    if (name == QLatin1String("Category")) {
        return QStringLiteral("ApplicationStatus");
    }
    if (name == QLatin1String("Id")) {
        return QStringLiteral("xiaobai-t9");
    }
    if (name == QLatin1String("Title")) {
        return tr("小白 T9 屏幕键盘");
    }
    if (name == QLatin1String("Status")) {
        return sniStatusString();
    }
    if (name == QLatin1String("WindowId")) {
        return QVariant::fromValue<uint>(0);
    }
    if (name == QLatin1String("IconName")) {
        return app_identity::settingsIconName();
    }
    if (name == QLatin1String("IconPixmap")) {
        TrayIconPixmapList pixmaps;
        pixmaps.items.append(TrayIconPixmap{32, 32, iconPixels()});
        return QVariant::fromValue(pixmaps);
    }
    if (name == QLatin1String("OverlayIconName") || name == QLatin1String("AttentionIconName")
        || name == QLatin1String("AttentionMovieName")) {
        return QString();
    }
    if (name == QLatin1String("OverlayIconPixmap") || name == QLatin1String("AttentionIconPixmap")) {
        return QVariant::fromValue(TrayIconPixmapList());
    }
    if (name == QLatin1String("ToolTip")) {
        return toolTip();
    }
    if (name == QLatin1String("ItemIsMenu")) {
        return false;
    }
    if (name == QLatin1String("Menu")) {
        return QVariant::fromValue(QDBusObjectPath(menuPath()));
    }
    return QVariant();
}

QString TrayIcon::sniIntrospection() const
{
    return QStringLiteral(
        "<interface name=\"org.kde.StatusNotifierItem\">"
        "<property name=\"Category\" type=\"s\" access=\"read\"/>"
        "<property name=\"Id\" type=\"s\" access=\"read\"/>"
        "<property name=\"Title\" type=\"s\" access=\"read\"/>"
        "<property name=\"Status\" type=\"s\" access=\"read\"/>"
        "<property name=\"WindowId\" type=\"u\" access=\"read\"/>"
        "<property name=\"IconName\" type=\"s\" access=\"read\"/>"
        "<property name=\"IconPixmap\" type=\"a(iiay)\" access=\"read\"/>"
        "<property name=\"OverlayIconName\" type=\"s\" access=\"read\"/>"
        "<property name=\"OverlayIconPixmap\" type=\"a(iiay)\" access=\"read\"/>"
        "<property name=\"AttentionIconName\" type=\"s\" access=\"read\"/>"
        "<property name=\"AttentionIconPixmap\" type=\"a(iiay)\" access=\"read\"/>"
        "<property name=\"AttentionMovieName\" type=\"s\" access=\"read\"/>"
        "<property name=\"ToolTip\" type=\"(sa(iiay)ss)\" access=\"read\"/>"
        "<property name=\"ItemIsMenu\" type=\"b\" access=\"read\"/>"
        "<property name=\"Menu\" type=\"o\" access=\"read\"/>"
        "<method name=\"ContextMenu\">"
        "<arg name=\"x\" type=\"i\" direction=\"in\"/><arg name=\"y\" type=\"i\" direction=\"in\"/></method>"
        "<method name=\"Activate\">"
        "<arg name=\"x\" type=\"i\" direction=\"in\"/><arg name=\"y\" type=\"i\" direction=\"in\"/></method>"
        "<method name=\"SecondaryActivate\">"
        "<arg name=\"x\" type=\"i\" direction=\"in\"/><arg name=\"y\" type=\"i\" direction=\"in\"/></method>"
        "<method name=\"Scroll\">"
        "<arg name=\"delta\" type=\"i\" direction=\"in\"/><arg name=\"orientation\" type=\"s\" direction=\"in\"/></method>"
        "<signal name=\"NewTitle\"/>"
        "<signal name=\"NewIcon\"/>"
        "<signal name=\"NewAttentionIcon\"/>"
        "<signal name=\"NewOverlayIcon\"/>"
        "<signal name=\"NewToolTip\"/>"
        "<signal name=\"NewStatus\"><arg name=\"status\" type=\"s\"/></signal>"
        "</interface>");
}

QString TrayIcon::menuIntrospection() const
{
    return QStringLiteral(
        "<interface name=\"com.canonical.dbusmenu\">"
        "<property name=\"version\" type=\"u\" access=\"read\"/>"
        "<method name=\"GetLayout\">"
        "<arg name=\"parentId\" type=\"i\" direction=\"in\"/>"
        "<arg name=\"recursionDepth\" type=\"i\" direction=\"in\"/>"
        "<arg name=\"propertyNames\" type=\"as\" direction=\"in\"/>"
        "<arg name=\"revision\" type=\"u\" direction=\"out\"/>"
        "<arg name=\"layout\" type=\"(ia{sv}av)\" direction=\"out\"/>"
        "</method>"
        "<method name=\"GetGroupProperties\">"
        "<arg name=\"ids\" type=\"ai\" direction=\"in\"/>"
        "<arg name=\"propertyNames\" type=\"as\" direction=\"in\"/>"
        "<arg name=\"properties\" type=\"a(ia{sv})\" direction=\"out\"/>"
        "</method>"
        "<method name=\"GetProperty\">"
        "<arg name=\"id\" type=\"i\" direction=\"in\"/>"
        "<arg name=\"name\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"value\" type=\"v\" direction=\"out\"/>"
        "</method>"
        "<method name=\"Event\">"
        "<arg name=\"id\" type=\"i\" direction=\"in\"/>"
        "<arg name=\"eventId\" type=\"s\" direction=\"in\"/>"
        "<arg name=\"data\" type=\"v\" direction=\"in\"/>"
        "<arg name=\"timestamp\" type=\"u\" direction=\"in\"/>"
        "</method>"
        "<method name=\"EventGroup\">"
        "<arg name=\"events\" type=\"a(isvu)\" direction=\"in\"/>"
        "<arg name=\"idErrors\" type=\"a(is)\" direction=\"out\"/>"
        "</method>"
        "<method name=\"AboutToShow\">"
        "<arg name=\"id\" type=\"i\" direction=\"in\"/>"
        "<arg name=\"needUpdate\" type=\"b\" direction=\"out\"/>"
        "</method>"
        "<method name=\"AboutToShowGroup\">"
        "<arg name=\"ids\" type=\"ai\" direction=\"in\"/>"
        "<arg name=\"updatesNeeded\" type=\"ai\" direction=\"out\"/>"
        "<arg name=\"idErrors\" type=\"ai\" direction=\"out\"/>"
        "</method>"
        "<signal name=\"ItemsPropertiesUpdated\">"
        "<arg name=\"updatedProps\" type=\"a(ia{sv})\" direction=\"out\"/>"
        "<arg name=\"removedProps\" type=\"a(ias)\" direction=\"out\"/>"
        "</signal>"
        "<signal name=\"LayoutUpdated\">"
        "<arg name=\"revision\" type=\"u\" direction=\"out\"/>"
        "<arg name=\"parent\" type=\"i\" direction=\"out\"/>"
        "</signal>"
        "<signal name=\"ItemActivationRequested\">"
        "<arg name=\"id\" type=\"i\" direction=\"out\"/>"
        "<arg name=\"timestamp\" type=\"u\" direction=\"out\"/>"
        "</signal>"
        "</interface>");
}

QString TrayIcon::introspect(const QString &path) const
{
    QString body;
    if (path == sniPath()) {
        body = sniIntrospection();
    } else if (path == menuPath()) {
        body = menuIntrospection();
    } else {
        return QString();
    }
    return QStringLiteral(
               "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\" "
               "\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
               "<node>\n")
        + standardIntrospection() + body + QStringLiteral("</node>\n");
}

bool TrayIcon::handleMessage(const QDBusMessage &message, const QDBusConnection &connection)
{
    if (message.type() != QDBusMessage::MethodCallMessage) {
        return false;
    }
    ensureMetaTypes();
    QDBusMessage reply;
    if (message.path() == sniPath()) {
        reply = handleSniMessage(message);
    } else if (message.path() == menuPath()) {
        reply = handleMenuMessage(message);
    } else {
        return false;
    }
    if (message.isReplyRequired()) {
        connection.send(reply);
    }
    return true;
}

QDBusMessage TrayIcon::handleSniMessage(const QDBusMessage &message)
{
    const QString interface = message.interface();
    const QString member = message.member();
    const QList<QVariant> arguments = message.arguments();

    if (interface == QLatin1String("org.freedesktop.DBus.Introspectable")
        || (interface.isEmpty() && member == QLatin1String("Introspect"))) {
        if (member != QLatin1String("Introspect")) {
            return message.createErrorReply(QDBusError::UnknownMethod, tr("未知方法：%1").arg(member));
        }
        if (!arguments.isEmpty()) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("Introspect 不接受参数"));
        }
        QDBusMessage reply = message.createReply();
        reply << introspect(sniPath());
        return reply;
    }
    if (interface == QLatin1String("org.freedesktop.DBus.Properties")
        || (interface.isEmpty()
            && (member == QLatin1String("Get") || member == QLatin1String("GetAll")
                || member == QLatin1String("Set")))) {
        return handleProperties(
            message, sniInterface(), [this](const QString &name) { return sniProperty(name); },
            [this]() { return sniAllProperties(); });
    }
    if (interface == QLatin1String("org.freedesktop.DBus.Peer")
        || (interface.isEmpty() && member == QLatin1String("Ping"))) {
        if (member == QLatin1String("Ping")) {
            return message.createReply();
        }
        return message.createErrorReply(QDBusError::UnknownMethod, tr("未知方法：%1").arg(member));
    }
    if (!interface.isEmpty() && interface != sniInterface()) {
        return message.createErrorReply(QDBusError::UnknownInterface, tr("未知接口：%1").arg(interface));
    }
    if (member == QLatin1String("Activate") || member == QLatin1String("SecondaryActivate")
        || member == QLatin1String("ContextMenu")) {
        if (arguments.size() != 2) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("%1 需要两个整数坐标").arg(member));
        }
        if (member == QLatin1String("Activate")) {
            triggerAction(TrayAction::ToggleOnboard);
        } else if (member == QLatin1String("SecondaryActivate")) {
            triggerAction(TrayAction::OpenControlCenter);
        } else {
            QTimer::singleShot(0, this, [this]() { refresh(); });
        }
        return message.createReply();
    }
    if (member == QLatin1String("Scroll")) {
        if (arguments.size() != 2) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("Scroll 需要滚动量与方向参数"));
        }
        return message.createReply();
    }
    return message.createErrorReply(QDBusError::UnknownMethod, tr("未知方法：%1").arg(member));
}

QVariant TrayIcon::menuProperty(const QString &name) const
{
    if (name == QLatin1String("version")) {
        return QVariant::fromValue<uint>(3);
    }
    return QVariant();
}

QVariantMap TrayIcon::menuItemProperties(int id) const
{
    QVariantMap properties;
    if (id == MenuRootId) {
        properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
        return properties;
    }
    if (id == MenuSeparatorId) {
        properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
        properties.insert(QStringLiteral("visible"), true);
        properties.insert(QStringLiteral("enabled"), false);
        return properties;
    }
    TrayAction action = TrayAction::ShowOnboard;
    if (!actionForMenuItem(id, &action)) {
        return properties;
    }
    properties.insert(QStringLiteral("label"), menuItemLabel(id));
    properties.insert(QStringLiteral("enabled"), menuItemEnabled(id));
    properties.insert(QStringLiteral("visible"), true);
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
}

QVariant TrayIcon::layoutFor(int id, int depth, const QStringList &propertyNames) const
{
    TrayMenuLayout layout;
    layout.id = id;
    const QVariantMap allProperties = menuItemProperties(id);
    if (propertyNames.isEmpty()) {
        layout.properties = allProperties;
    } else {
        for (const QString &name : propertyNames) {
            const auto it = allProperties.constFind(name);
            if (it != allProperties.constEnd()) {
                layout.properties.insert(name, it.value());
            }
        }
    }
    if (id == MenuRootId && depth != 0) {
        const QList<int> children = menuItemIds();
        for (int childId : children) {
            layout.children.append(layoutFor(childId, depth > 0 ? depth - 1 : depth, propertyNames));
        }
    }
    return QVariant::fromValue(layout);
}

QVariant TrayIcon::menuGroupProperties(const QList<int> &ids, const QStringList &propertyNames) const
{
    TrayMenuPropertiesList list;
    for (int id : ids) {
        const QVariantMap allProperties = menuItemProperties(id);
        if (allProperties.isEmpty()) {
            continue;
        }
        TrayMenuProperties item;
        item.id = id;
        if (propertyNames.isEmpty()) {
            item.properties = allProperties;
        } else {
            for (const QString &name : propertyNames) {
                const auto it = allProperties.constFind(name);
                if (it != allProperties.constEnd()) {
                    item.properties.insert(name, it.value());
                }
            }
        }
        list.items.append(item);
    }
    return QVariant::fromValue(list);
}

bool TrayIcon::handleMenuItemEvent(int id, const QString &eventId)
{
    if (eventId != QLatin1String("clicked")) {
        return false;
    }
    return activateMenuItem(id);
}

QDBusMessage TrayIcon::handleMenuMessage(const QDBusMessage &message)
{
    const QString interface = message.interface();
    const QString member = message.member();
    const QList<QVariant> arguments = message.arguments();

    if (interface == QLatin1String("org.freedesktop.DBus.Introspectable")
        || (interface.isEmpty() && member == QLatin1String("Introspect"))) {
        if (member != QLatin1String("Introspect")) {
            return message.createErrorReply(QDBusError::UnknownMethod, tr("未知方法：%1").arg(member));
        }
        if (!arguments.isEmpty()) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("Introspect 不接受参数"));
        }
        QDBusMessage reply = message.createReply();
        reply << introspect(menuPath());
        return reply;
    }
    if (interface == QLatin1String("org.freedesktop.DBus.Properties")
        || (interface.isEmpty()
            && (member == QLatin1String("Get") || member == QLatin1String("GetAll")
                || member == QLatin1String("Set")))) {
        return handleProperties(
            message, menuInterface(), [this](const QString &name) { return menuProperty(name); },
            [this]() {
                QVariantMap allProperties;
                allProperties.insert(QStringLiteral("version"), menuProperty(QStringLiteral("version")));
                return allProperties;
            });
    }
    if (interface == QLatin1String("org.freedesktop.DBus.Peer")
        || (interface.isEmpty() && member == QLatin1String("Ping"))) {
        if (member == QLatin1String("Ping")) {
            return message.createReply();
        }
        return message.createErrorReply(QDBusError::UnknownMethod, tr("未知方法：%1").arg(member));
    }
    if (!interface.isEmpty() && interface != menuInterface()) {
        return message.createErrorReply(QDBusError::UnknownInterface, tr("未知接口：%1").arg(interface));
    }

    if (member == QLatin1String("GetLayout")) {
        if (arguments.size() != 3) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("GetLayout 需要菜单项编号、递归深度与属性名列表"));
        }
        bool parentOk = false;
        bool depthOk = false;
        const int parentId = arguments.at(0).toInt(&parentOk);
        const int depth = arguments.at(1).toInt(&depthOk);
        if (!parentOk || !depthOk) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("GetLayout 的参数类型不正确"));
        }
        if (parentId != MenuRootId && !menuItemIds().contains(parentId)) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("未知菜单项：%1").arg(parentId));
        }
        const QStringList names = demarshalStringList(arguments.at(2));
        QDBusMessage reply = message.createReply();
        reply << menuRevision_ << layoutFor(parentId, depth, names);
        return reply;
    }
    if (member == QLatin1String("GetGroupProperties")) {
        if (arguments.size() != 2) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("GetGroupProperties 需要菜单项编号列表与属性名列表"));
        }
        const QList<int> ids = demarshalIntList(arguments.at(0));
        const QStringList names = demarshalStringList(arguments.at(1));
        QDBusMessage reply = message.createReply();
        reply << menuGroupProperties(ids, names);
        return reply;
    }
    if (member == QLatin1String("GetProperty")) {
        if (arguments.size() != 2) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("GetProperty 需要菜单项编号与属性名"));
        }
        bool idOk = false;
        const int id = arguments.at(0).toInt(&idOk);
        const QString name = arguments.at(1).toString();
        if (!idOk || (id != MenuRootId && !menuItemIds().contains(id))) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("未知菜单项：%1").arg(id));
        }
        const QVariantMap properties = menuItemProperties(id);
        const auto it = properties.constFind(name);
        if (it == properties.constEnd()) {
            return message.createErrorReply(QDBusError::UnknownProperty, tr("未知属性：%1").arg(name));
        }
        QDBusMessage reply = message.createReply();
        reply << QVariant::fromValue(QDBusVariant(it.value()));
        return reply;
    }
    if (member == QLatin1String("Event")) {
        if (arguments.size() != 4) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("Event 需要菜单项编号、事件名、事件数据与时间戳"));
        }
        bool idOk = false;
        const int id = arguments.at(0).toInt(&idOk);
        if (!idOk) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("Event 的菜单项编号类型不正确"));
        }
        handleMenuItemEvent(id, arguments.at(1).toString());
        return message.createReply();
    }
    if (member == QLatin1String("EventGroup")) {
        if (arguments.size() != 1) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("EventGroup 需要事件列表"));
        }
        const QList<TrayMenuEvent> events = demarshalMenuEvents(arguments.at(0));
        TrayMenuEventResultList errors;
        for (const TrayMenuEvent &event : events) {
            if (event.id != MenuRootId && !menuItemIds().contains(event.id)) {
                errors.items.append(TrayMenuEventResult{event.id, tr("未知菜单项：%1").arg(event.id)});
                continue;
            }
            if (event.eventId == QLatin1String("clicked") && !activateMenuItem(event.id)) {
                errors.items.append(TrayMenuEventResult{event.id, tr("菜单项当前不可用")});
            }
        }
        QDBusMessage reply = message.createReply();
        reply << QVariant::fromValue(errors);
        return reply;
    }
    if (member == QLatin1String("AboutToShow")) {
        if (arguments.size() != 1) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("AboutToShow 需要菜单项编号"));
        }
        bool idOk = false;
        const int id = arguments.at(0).toInt(&idOk);
        if (!idOk || (id != MenuRootId && !menuItemIds().contains(id))) {
            return message.createErrorReply(QDBusError::InvalidArgs, tr("未知菜单项：%1").arg(id));
        }
        QTimer::singleShot(0, this, [this]() { refresh(); });
        QDBusMessage reply = message.createReply();
        reply << false;
        return reply;
    }
    if (member == QLatin1String("AboutToShowGroup")) {
        if (arguments.size() != 1) {
            return message.createErrorReply(QDBusError::InvalidArgs,
                                            tr("AboutToShowGroup 需要菜单项编号列表"));
        }
        const QList<int> ids = demarshalIntList(arguments.at(0));
        TrayIntList updates;
        TrayIntList errors;
        for (int id : ids) {
            if (id != MenuRootId && !menuItemIds().contains(id)) {
                errors.values.append(id);
            }
        }
        QTimer::singleShot(0, this, [this]() { refresh(); });
        QDBusMessage reply = message.createReply();
        reply << QVariant::fromValue(updates) << QVariant::fromValue(errors);
        return reply;
    }
    return message.createErrorReply(QDBusError::UnknownMethod, tr("未知方法：%1").arg(member));
}

bool TrayIcon::actionForMenuItem(int id, TrayAction *action)
{
    if (!action) {
        return false;
    }
    switch (id) {
    case MenuShowId:
        *action = TrayAction::ShowOnboard;
        return true;
    case MenuHideId:
        *action = TrayAction::HideOnboard;
        return true;
    case MenuToggleId:
        *action = TrayAction::ToggleOnboard;
        return true;
    case MenuOpenControlCenterId:
        *action = TrayAction::OpenControlCenter;
        return true;
    default:
        return false;
    }
}

QList<int> TrayIcon::menuItemIds()
{
    return {MenuShowId, MenuHideId, MenuToggleId, MenuSeparatorId, MenuOpenControlCenterId};
}

QString TrayIcon::menuItemLabel(int id) const
{
    switch (id) {
    case MenuShowId:
        return tr("显示屏幕键盘");
    case MenuHideId:
        return tr("隐藏屏幕键盘");
    case MenuToggleId:
        return tr("切换屏幕键盘");
    case MenuOpenControlCenterId:
        return tr("打开控制中心");
    default:
        return QString();
    }
}

bool TrayIcon::menuItemEnabled(int id) const
{
    switch (id) {
    case MenuShowId:
    case MenuHideId:
    case MenuToggleId:
        return status_.onboardInstalled;
    case MenuOpenControlCenterId:
        return true;
    default:
        return false;
    }
}

bool TrayIcon::activateMenuItem(int id)
{
    TrayAction action = TrayAction::ShowOnboard;
    if (!actionForMenuItem(id, &action)) {
        return false;
    }
    if (!menuItemEnabled(id)) {
        return false;
    }
    triggerAction(action);
    return true;
}

void TrayIcon::triggerAction(TrayAction action)
{
    switch (action) {
    case TrayAction::ShowOnboard:
        showOnboard();
        break;
    case TrayAction::HideOnboard:
        hideOnboard();
        break;
    case TrayAction::ToggleOnboard:
        toggleOnboard();
        break;
    case TrayAction::OpenControlCenter:
        openControlCenter();
        break;
    }
}

void TrayIcon::finishAction(bool ok, const QString &message)
{
    lastMessage_ = message;
    lastMessageOk_ = ok;
    if (callbacks_.actionFinished) {
        callbacks_.actionFinished(message, ok);
    }
}

bool TrayIcon::startOnboard(QString *error)
{
    OnboardLaunchOptions options;
    const QString preferred = QStringLiteral("xiaobai-t9");
    if (adapter_.isLayoutAvailable(preferred)) {
        options.layout = preferred;
    } else {
        const QString fallback = adapter_.defaultLayout();
        if (fallback.isEmpty()) {
            if (error) {
                *error = tr("没有可用的 Onboard 布局，无法启动屏幕键盘");
            }
            return false;
        }
        options.layout = fallback;
    }
    options.size = QStringLiteral("380x413");
    return adapter_.start(options, error);
}

void TrayIcon::showOnboard()
{
    if (!status_.onboardInstalled) {
        finishAction(false, tr("未安装 Onboard，无法显示屏幕键盘。请通过部署安装器安装后重试。"));
        return;
    }
    QString error;
    if (adapter_.isRunning(&error)) {
        if (!adapter_.setVisible(true, &error)) {
            finishAction(false, tr("显示屏幕键盘失败：%1")
                                     .arg(error.isEmpty() ? tr("未知错误") : error));
            return;
        }
        finishAction(true, tr("已显示屏幕键盘"));
        return;
    }
    if (!error.isEmpty()) {
        finishAction(false, tr("显示屏幕键盘失败：%1").arg(error));
        return;
    }
    if (!startOnboard(&error)) {
        finishAction(false, tr("启动屏幕键盘失败：%1")
                                 .arg(error.isEmpty() ? tr("未知错误") : error));
        return;
    }
    finishAction(true, tr("已启动屏幕键盘"));
    QTimer::singleShot(1000, this, [this]() { refresh(); });
}

void TrayIcon::hideOnboard()
{
    if (!status_.onboardInstalled) {
        finishAction(false, tr("未安装 Onboard，无法隐藏屏幕键盘。请通过部署安装器安装后重试。"));
        return;
    }
    QString error;
    const bool running = adapter_.isRunning(&error);
    if (!running && !error.isEmpty()) {
        finishAction(false, tr("隐藏屏幕键盘失败：%1").arg(error));
        return;
    }
    if (!running) {
        finishAction(true, tr("屏幕键盘未运行"));
        return;
    }
    if (!adapter_.setVisible(false, &error)) {
        finishAction(false, tr("隐藏屏幕键盘失败：%1")
                                 .arg(error.isEmpty() ? tr("未知错误") : error));
        return;
    }
    finishAction(true, tr("已隐藏屏幕键盘"));
}

void TrayIcon::toggleOnboard()
{
    if (!status_.onboardInstalled) {
        finishAction(false, tr("未安装 Onboard，无法切换屏幕键盘。请通过部署安装器安装后重试。"));
        return;
    }
    QString error;
    const bool running = adapter_.isRunning(&error);
    if (!running && !error.isEmpty()) {
        finishAction(false, tr("切换屏幕键盘失败：%1").arg(error));
        return;
    }
    if (!running) {
        if (!startOnboard(&error)) {
            finishAction(false, tr("启动屏幕键盘失败：%1")
                                     .arg(error.isEmpty() ? tr("未知错误") : error));
            return;
        }
        finishAction(true, tr("已启动屏幕键盘"));
        QTimer::singleShot(1000, this, [this]() { refresh(); });
        return;
    }
    if (!adapter_.toggleVisible(&error)) {
        finishAction(false, tr("切换屏幕键盘失败：%1")
                                 .arg(error.isEmpty() ? tr("未知错误") : error));
        return;
    }
    finishAction(true, tr("已切换屏幕键盘"));
}

void TrayIcon::openControlCenter()
{
    if (!callbacks_.openControlCenter) {
        finishAction(false, tr("控制中心窗口尚未接入托盘，无法打开"));
        return;
    }
    callbacks_.openControlCenter();
    finishAction(true, tr("已打开控制中心"));
}

} // namespace t9
