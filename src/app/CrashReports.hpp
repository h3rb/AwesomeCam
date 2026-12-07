// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Crash reports: when the app crashes on Windows, a minidump is written to <app data>/crashes, and the
// next start offers it to the user. Nothing is sent anywhere; the user decides whether to attach the file
// to a bug report. Elsewhere this is a no-op for now.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

namespace awesomecam::app {

class CrashReports : public QObject {
    Q_OBJECT
    // Reports written since the user last dismissed them, newest first (full paths).
    Q_PROPERTY(QStringList fresh READ fresh NOTIFY freshChanged)
    Q_PROPERTY(QString folder READ folder CONSTANT)

public:
    // Keeps this many reports; older ones are deleted at start-up.
    static constexpr int kKeep = 10;

    explicit CrashReports(QObject* parent = nullptr);

    // Installs the crash handler for this process. Call once, early, after the application name is set
    // and portable mode is decided (they choose the folder). Returns the folder reports go to.
    static QString install();

    // Ends the process the way a crash would, to test the handler (--crash-test).
    [[noreturn]] static void crashForTest();

    [[nodiscard]] QStringList fresh() const { return fresh_; }
    [[nodiscard]] QString folder() const;

    Q_INVOKABLE void openFolder() const;
    Q_INVOKABLE void dismiss();

signals:
    void freshChanged();

private:
    QStringList fresh_;
};

} // namespace awesomecam::app
