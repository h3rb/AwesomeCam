// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "ProjectController.hpp"

class QLocalServer;
class QLocalSocket;

namespace awesomecam::app {

// The agent socket: JSON-RPC 2.0 over a local socket (a named pipe on Windows, a Unix socket elsewhere),
// one request per line, answered on the GUI thread by the project's command bus (core::rpc). Only the
// signed-in user can connect, and it listens only while `enabled`, which is off by default.
// `awesomecam-cli call METHOD [PARAMS]` is a client.
class AgentServer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(awesomecam::app::ProjectController* project READ project WRITE setProject NOTIFY projectChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY statusChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY statusChanged)
    Q_PROPERTY(int clients READ clients NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    // The socket's default name; awesomecam-cli uses the same one.
    static constexpr const char* kDefaultName = "awesomecam-agent";
    // Longest request line accepted; a client that sends more is disconnected.
    static constexpr qsizetype kMaxLine = 4 * 1024 * 1024;

    explicit AgentServer(QObject* parent = nullptr);
    ~AgentServer() override;

    ProjectController* project() const { return project_; }
    void setProject(ProjectController* project);
    bool enabled() const { return enabled_; }
    void setEnabled(bool on);
    QString name() const { return name_; }
    void setName(const QString& name);
    bool listening() const;
    int clients() const { return clients_; }
    QString status() const { return status_; }

signals:
    void projectChanged();
    void enabledChanged();
    void statusChanged();

private:
    void restart();
    void stop();
    void accept();
    void serve(QLocalSocket* socket);
    void setStatus(const QString& s);

    QPointer<ProjectController> project_;
    bool enabled_ = false;
    QString name_ = QString::fromLatin1(kDefaultName);
    QLocalServer* server_ = nullptr;
    int clients_ = 0;
    QString status_;
};

} // namespace awesomecam::app
