// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <memory>

class QMenu;
class QAction;
class QSystemTrayIcon;

namespace camawesome::app {

// The notification-area icon: grey when idle, red while recording (with the time in its tooltip).
// A click shows the window; its menu starts or stops a recording, shows the window, or quits.
// `available` is false where the desktop has no tray (some Linux desktops); the window still works.
class RecordTray : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool recording READ recording WRITE setRecording NOTIFY recordingChanged)
    Q_PROPERTY(double seconds READ seconds WRITE setSeconds NOTIFY secondsChanged)
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)

public:
    explicit RecordTray(QObject* parent = nullptr);
    ~RecordTray() override;

    bool recording() const { return recording_; }
    void setRecording(bool r);
    double seconds() const { return seconds_; }
    void setSeconds(double s);
    bool available() const;
    bool visible() const;
    void setVisible(bool v);

signals:
    void toggleRequested();
    void showRequested();
    void quitRequested();
    void recordingChanged();
    void secondsChanged();
    void visibleChanged();

private:
    void updateIcon();
    void updateTip();

    bool recording_ = false;
    double seconds_ = 0;
    std::unique_ptr<QMenu> menu_;
    QAction* toggle_ = nullptr;
    QSystemTrayIcon* icon_ = nullptr;
};

} // namespace camawesome::app
