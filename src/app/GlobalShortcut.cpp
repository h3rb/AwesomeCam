// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "GlobalShortcut.hpp"

#include <QCoreApplication>
#include <QKeySequence>

#ifdef _WIN32
#include <windows.h>
#endif
#ifdef AWESOMECAM_PORTAL_SHORTCUTS
#include "PortalShortcuts.hpp"
#endif

namespace awesomecam::app {

#ifdef _WIN32
namespace {
int nextId = 1;
}
#endif

GlobalShortcut::GlobalShortcut(QObject* parent) : QObject(parent)
{
    QCoreApplication::instance()->installNativeEventFilter(this);
}

GlobalShortcut::~GlobalShortcut()
{
    release(); // the portal holds a QPointer, which clears itself
    if (QCoreApplication::instance() != nullptr) QCoreApplication::instance()->removeNativeEventFilter(this);
}

void GlobalShortcut::setSequence(const QString& s)
{
    if (s == sequence_) return;
    sequence_ = s;
    emit sequenceChanged();
    update();
}

void GlobalShortcut::setEnabled(bool e)
{
    if (e == enabled_) return;
    enabled_ = e;
    emit enabledChanged();
    update();
}

void GlobalShortcut::setDescription(const QString& text)
{
    if (text == description_) return;
    description_ = text;
    emit descriptionChanged();
}

bool GlobalShortcut::registered() const
{
#ifdef AWESOMECAM_PORTAL_SHORTCUTS
    return enabled_ && PortalShortcuts::instance()->bound(sequence_);
#else
    return id_ != 0;
#endif
}

void GlobalShortcut::release()
{
    if (id_ == 0) return;
#ifdef _WIN32
    UnregisterHotKey(nullptr, id_);
#endif
    id_ = 0;
    emit registeredChanged();
}

void GlobalShortcut::update()
{
#ifdef AWESOMECAM_PORTAL_SHORTCUTS
    // The portal binding stays while the shortcut is disabled: binding again can mean another dialog.
    // Activations are dropped while disabled.
    if (sequence_.isEmpty() || PortalShortcuts::preferredTrigger(sequence_).isEmpty()) {
        PortalShortcuts::instance()->remove(this);
    } else {
        PortalShortcuts::instance()->add(this);
    }
    emit registeredChanged();
#endif
    release();
    if (!enabled_ || sequence_.isEmpty()) return;
#ifdef _WIN32
    const QKeySequence seq(sequence_, QKeySequence::PortableText);
    if (seq.isEmpty()) return;
    const QKeyCombination combo = seq[0];
    const Qt::Key key = combo.key();
    UINT vk = 0;
    if (key >= Qt::Key_A && key <= Qt::Key_Z) vk = 'A' + (key - Qt::Key_A);
    else if (key >= Qt::Key_0 && key <= Qt::Key_9) vk = '0' + (key - Qt::Key_0);
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F24) vk = VK_F1 + (key - Qt::Key_F1);
    if (vk == 0) return;
    const Qt::KeyboardModifiers mods = combo.keyboardModifiers();
    UINT m = MOD_NOREPEAT;
    if (mods & Qt::ControlModifier) m |= MOD_CONTROL;
    if (mods & Qt::ShiftModifier) m |= MOD_SHIFT;
    if (mods & Qt::AltModifier) m |= MOD_ALT;
    if (mods & Qt::MetaModifier) m |= MOD_WIN;
    const int id = nextId++;
    // A null window posts WM_HOTKEY to this (the GUI) thread's queue; Qt passes it to native event filters.
    if (RegisterHotKey(nullptr, id, m, vk)) {
        id_ = id;
        emit registeredChanged();
    }
#endif
}

bool GlobalShortcut::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result)
{
    Q_UNUSED(result)
#ifdef _WIN32
    if (id_ != 0 && eventType == "windows_generic_MSG") {
        const auto* msg = static_cast<const MSG*>(message);
        if (msg->message == WM_HOTKEY && static_cast<int>(msg->wParam) == id_) {
            emit activated();
            return true;
        }
    }
#else
    Q_UNUSED(eventType)
    Q_UNUSED(message)
#endif
    return false;
}

} // namespace awesomecam::app
