// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusObjectPath>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantMap>

namespace awesomecam::app {

class GlobalShortcut;

// Linux: global shortcuts through the desktop's GlobalShortcuts portal (org.freedesktop.portal.GlobalShortcuts;
// KDE Plasma 6, GNOME 48 and later, Hyprland). One portal session holds every GlobalShortcut of the app, so
// the desktop asks the user once. A shortcut that is added later closes it and binds them all again in a
// new one. The user may give a shortcut other keys in the desktop's settings; the app follows the portal.
// Without the portal (older GNOME, X11 desktops, WSLg) nothing is bound and the window shortcuts work.
class PortalShortcuts : public QObject {
    Q_OBJECT

public:
    static PortalShortcuts* instance();

    void add(GlobalShortcut* shortcut);
    void remove(GlobalShortcut* shortcut);
    [[nodiscard]] bool bound(const QString& id) const { return bound_.contains(id); }

    // "Ctrl+Shift+R" as the XDG shortcut spec writes a trigger: "CTRL+SHIFT+r". Empty when it has no key.
    static QString preferredTrigger(const QString& portableSequence);

private slots:
    void onResponse(uint response, const QVariantMap& results);
    void onActivated(const QDBusObjectPath& session, const QString& id, qulonglong timestamp, const QVariantMap& options);

private:
    explicit PortalShortcuts(QObject* parent);
    void schedule();
    void sync();
    void createSession();
    void bind();
    void finish(bool ok);
    void notify();
    QString watchRequest();

    enum class Phase { Idle, Creating, Binding };
    QList<QPointer<GlobalShortcut>> members_;
    QSet<QString> bound_;
    QSet<QString> binding_;
    QString session_;
    QString request_;
    Phase phase_ = Phase::Idle;
    bool scheduled_ = false;
    bool dirty_ = false;
    bool unavailable_ = false; // no portal, or it refused: stop asking
    int token_ = 0;
};

} // namespace awesomecam::app
