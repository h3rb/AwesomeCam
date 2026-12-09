// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "RecordTray.hpp"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSystemTrayIcon>

namespace canawesome::app {

namespace {

// Drawn rather than shipped: a ring when idle, a filled red dot while recording.
QIcon trayIcon(bool recording)
{
    QIcon icon;
    for (const int size : {16, 20, 24, 32, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal pen = size / 8.0;
        const QRectF r(pen, pen, size - 2 * pen, size - 2 * pen);
        if (recording) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0xff, 0x4d, 0x4d));
            p.drawEllipse(r);
        } else {
            p.setPen(QPen(QColor(0xc8, 0xc8, 0xcc), pen));
            p.setBrush(QColor(0xff, 0x4d, 0x4d, 0x60));
            p.drawEllipse(r);
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QString clock(double seconds)
{
    const int s = qMax(0, static_cast<int>(seconds));
    return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
                     : QStringLiteral("%1:%2").arg(s / 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

RecordTray::RecordTray(QObject* parent) : QObject(parent)
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    menu_ = std::make_unique<QMenu>();
    toggle_ = menu_->addAction(tr("Start recording"), this, &RecordTray::toggleRequested);
    menu_->addAction(tr("Show CanAwesome"), this, &RecordTray::showRequested);
    menu_->addSeparator();
    menu_->addAction(tr("Quit"), this, &RecordTray::quitRequested);

    icon_ = new QSystemTrayIcon(this);
    icon_->setContextMenu(menu_.get());
    connect(icon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) emit showRequested();
    });
    updateIcon();
    updateTip();
    icon_->show();
}

RecordTray::~RecordTray() = default;

bool RecordTray::available() const
{
    return icon_ != nullptr;
}

bool RecordTray::visible() const
{
    return icon_ != nullptr && icon_->isVisible();
}

void RecordTray::setVisible(bool v)
{
    if (icon_ == nullptr || v == icon_->isVisible()) return;
    icon_->setVisible(v);
    emit visibleChanged();
}

void RecordTray::setRecording(bool r)
{
    if (r == recording_) return;
    recording_ = r;
    emit recordingChanged();
    updateIcon();
    updateTip();
}

void RecordTray::setSeconds(double s)
{
    // The tooltip shows whole seconds; skip the rest of the 4 Hz status updates.
    const bool newSecond = static_cast<int>(s) != static_cast<int>(seconds_);
    seconds_ = s;
    emit secondsChanged();
    if (newSecond) updateTip();
}

void RecordTray::updateIcon()
{
    if (icon_ == nullptr) return;
    icon_->setIcon(trayIcon(recording_));
    toggle_->setText(recording_ ? tr("Stop recording") : tr("Start recording"));
}

void RecordTray::updateTip()
{
    if (icon_ == nullptr) return;
    icon_->setToolTip(recording_ ? tr("CanAwesome: recording %1").arg(clock(seconds_)) : tr("CanAwesome"));
}

} // namespace canawesome::app
