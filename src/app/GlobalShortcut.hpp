// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace awesomecam::app {

// A keyboard shortcut that works while another application has focus, such as Ctrl+Shift+R to start and
// stop recording from anywhere. Windows: RegisterHotKey. Linux: the desktop's GlobalShortcuts portal
// (PortalShortcuts), where the desktop may ask the user first and may let them pick other keys. Elsewhere,
// or when the portal is missing, `registered` stays false; keep a window Shortcut for that case.
// Supports Ctrl, Shift, Alt and Meta with a letter, digit or F1–F24.
class GlobalShortcut : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString sequence READ sequence WRITE setSequence NOTIFY sequenceChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    // What the shortcut does, for the desktop's shortcut settings (Linux portal). Defaults to the sequence.
    Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)
    // False when the platform has no global shortcuts or another program already holds this one.
    Q_PROPERTY(bool registered READ registered NOTIFY registeredChanged)

public:
    explicit GlobalShortcut(QObject* parent = nullptr);
    ~GlobalShortcut() override;

    QString sequence() const { return sequence_; }
    void setSequence(const QString& s);
    bool enabled() const { return enabled_; }
    void setEnabled(bool e);
    QString description() const { return description_; }
    void setDescription(const QString& text);
    bool registered() const;

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

signals:
    void activated();
    void sequenceChanged();
    void enabledChanged();
    void descriptionChanged();
    void registeredChanged();

private:
    void update();
    void release();

    QString sequence_;
    QString description_;
    bool enabled_ = true;
    int id_ = 0;
};

} // namespace awesomecam::app
