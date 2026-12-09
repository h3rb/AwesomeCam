// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortalShortcuts.hpp"

#include "GlobalShortcut.hpp"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QKeySequence>
#include <QTimer>

namespace {

constexpr auto kService = "org.freedesktop.portal.Desktop";
constexpr auto kPath = "/org/freedesktop/portal/desktop";
constexpr auto kInterface = "org.freedesktop.portal.GlobalShortcuts";

// One entry of BindShortcuts' a(sa{sv}).
struct PortalShortcut {
    QString id;
    QVariantMap properties;
};

QDBusArgument& operator<<(QDBusArgument& arg, const PortalShortcut& s)
{
    arg.beginStructure();
    arg << s.id << s.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, PortalShortcut& s)
{
    arg.beginStructure();
    arg >> s.id >> s.properties;
    arg.endStructure();
    return arg;
}

} // namespace

Q_DECLARE_METATYPE(PortalShortcut)

namespace canawesome::app {

PortalShortcuts* PortalShortcuts::instance()
{
    static QPointer<PortalShortcuts> self;
    if (self.isNull()) self = new PortalShortcuts(QCoreApplication::instance());
    return self.data();
}

PortalShortcuts::PortalShortcuts(QObject* parent) : QObject(parent)
{
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<QList<PortalShortcut>>();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        unavailable_ = true;
        return;
    }
    bus.connect(QString::fromLatin1(kService), QString::fromLatin1(kPath), QString::fromLatin1(kInterface),
                QStringLiteral("Activated"), this,
                SLOT(onActivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
}

QString PortalShortcuts::preferredTrigger(const QString& portableSequence)
{
    const QKeySequence seq(portableSequence, QKeySequence::PortableText);
    if (seq.isEmpty()) return {};
    const QKeyCombination combo = seq[0];
    const Qt::Key key = combo.key();
    QString keysym;
    if (key >= Qt::Key_A && key <= Qt::Key_Z) keysym = QChar(u'a' + (key - Qt::Key_A));
    else if (key >= Qt::Key_0 && key <= Qt::Key_9) keysym = QChar(u'0' + (key - Qt::Key_0));
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F35) keysym = QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    if (keysym.isEmpty()) return {};
    QStringList parts;
    const Qt::KeyboardModifiers mods = combo.keyboardModifiers();
    if (mods & Qt::ControlModifier) parts << QStringLiteral("CTRL");
    if (mods & Qt::AltModifier) parts << QStringLiteral("ALT");
    if (mods & Qt::ShiftModifier) parts << QStringLiteral("SHIFT");
    if (mods & Qt::MetaModifier) parts << QStringLiteral("LOGO");
    parts << keysym;
    return parts.join(u'+');
}

void PortalShortcuts::add(GlobalShortcut* shortcut)
{
    for (const auto& m : std::as_const(members_)) {
        if (m == shortcut) {
            schedule(); // its sequence may have changed
            return;
        }
    }
    members_.append(shortcut);
    schedule();
}

void PortalShortcuts::remove(GlobalShortcut* shortcut)
{
    // Its binding stays in the session until the next rebind; activations for it are ignored.
    members_.removeIf([shortcut](const QPointer<GlobalShortcut>& m) { return m.isNull() || m == shortcut; });
}

void PortalShortcuts::schedule()
{
    if (unavailable_ || scheduled_) return;
    scheduled_ = true;
    // Batched: QML creates the shortcuts one by one while the page loads; they go to the portal together.
    QTimer::singleShot(0, this, [this] {
        scheduled_ = false;
        sync();
    });
}

void PortalShortcuts::sync()
{
    if (unavailable_) return;
    if (phase_ != Phase::Idle) {
        dirty_ = true;
        return;
    }
    bool missing = false;
    for (const auto& m : std::as_const(members_)) {
        if (!m.isNull() && !m->sequence().isEmpty() && !bound_.contains(m->sequence())) missing = true;
    }
    if (!missing) return;
    if (!session_.isEmpty()) {
        // Rebinding in an open session is not allowed everywhere: start a new one.
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(QString::fromLatin1(kService), session_,
                                                                          QStringLiteral("org.freedesktop.portal.Session"),
                                                                          QStringLiteral("Close")),
                                           QDBus::NoBlock);
        session_.clear();
        bound_.clear();
        notify();
    }
    createSession();
}

// The portal answers on a Request object whose path we can work out before calling, so the answer cannot
// arrive before we listen for it.
QString PortalShortcuts::watchRequest()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!request_.isEmpty()) {
        bus.disconnect(QString::fromLatin1(kService), request_, QStringLiteral("org.freedesktop.portal.Request"),
                       QStringLiteral("Response"), this, SLOT(onResponse(uint, QVariantMap)));
    }
    const QString token = QStringLiteral("canawesome%1").arg(++token_);
    QString sender = bus.baseService().mid(1);
    sender.replace(u'.', u'_');
    request_ = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    bus.connect(QString::fromLatin1(kService), request_, QStringLiteral("org.freedesktop.portal.Request"),
                QStringLiteral("Response"), this, SLOT(onResponse(uint, QVariantMap)));
    return token;
}

void PortalShortcuts::createSession()
{
    phase_ = Phase::Creating;
    dirty_ = false;
    const QString token = watchRequest();
    QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                       QString::fromLatin1(kInterface), QStringLiteral("CreateSession"));
    call << QVariantMap{{QStringLiteral("handle_token"), token},
                        {QStringLiteral("session_handle_token"), QStringLiteral("canawesome_shortcuts%1").arg(token_)}};
    auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (w->isError()) {
            unavailable_ = true; // no portal or no GlobalShortcuts on this desktop
            finish(false);
        }
    });
}

void PortalShortcuts::bind()
{
    phase_ = Phase::Binding;
    binding_.clear();
    QList<PortalShortcut> list;
    for (const auto& m : std::as_const(members_)) {
        if (m.isNull() || m->sequence().isEmpty() || binding_.contains(m->sequence())) continue;
        binding_.insert(m->sequence());
        QVariantMap props{{QStringLiteral("description"), m->description().isEmpty() ? m->sequence() : m->description()}};
        const QString trigger = preferredTrigger(m->sequence());
        if (!trigger.isEmpty()) props.insert(QStringLiteral("preferred_trigger"), trigger);
        list.append({m->sequence(), props});
    }
    const QString token = watchRequest();
    QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                       QString::fromLatin1(kInterface), QStringLiteral("BindShortcuts"));
    call << QVariant::fromValue(QDBusObjectPath(session_)) << QVariant::fromValue(list) << QString()
         << QVariantMap{{QStringLiteral("handle_token"), token}};
    auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (w->isError()) finish(false);
    });
}

void PortalShortcuts::onResponse(uint response, const QVariantMap& results)
{
    if (phase_ == Phase::Creating) {
        if (response != 0) {
            unavailable_ = true;
            finish(false);
            return;
        }
        const QVariant handle = results.value(QStringLiteral("session_handle"));
        session_ = handle.canConvert<QDBusObjectPath>() && handle.userType() == qMetaTypeId<QDBusObjectPath>()
                       ? handle.value<QDBusObjectPath>().path()
                       : handle.toString();
        if (session_.isEmpty()) {
            unavailable_ = true;
            finish(false);
            return;
        }
        bind();
    } else if (phase_ == Phase::Binding) {
        // 1: the user said no in the desktop's dialog. Their choice holds until the app starts again.
        if (response == 0) bound_ = binding_;
        else unavailable_ = true;
        finish(response == 0);
    }
}

void PortalShortcuts::finish(bool ok)
{
    Q_UNUSED(ok)
    phase_ = Phase::Idle;
    notify();
    if (dirty_) {
        dirty_ = false;
        schedule();
    }
}

void PortalShortcuts::notify()
{
    for (const auto& m : std::as_const(members_)) {
        if (!m.isNull()) emit m->registeredChanged();
    }
}

void PortalShortcuts::onActivated(const QDBusObjectPath& session, const QString& id, qulonglong timestamp, const QVariantMap& options)
{
    Q_UNUSED(timestamp)
    Q_UNUSED(options)
    if (session.path() != session_) return;
    for (const auto& m : std::as_const(members_)) {
        if (!m.isNull() && m->enabled() && m->sequence() == id) emit m->activated();
    }
}

} // namespace canawesome::app
