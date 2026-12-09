// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/core/CommandBus.hpp"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTemporaryDir>

#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace canawesome::app {

// The plugins.* commands: list the plugins, look at one before adding it, add one from a folder, a .zip
// file or a GitHub link, and remove one the user added. Every way in ends the same: the plugin is loaded
// once in the sandbox to check it, then only its manifest.json and main.js are copied into the user's
// plugins folder (ExportController::userPluginsDir). The built-in plugins cannot be replaced or removed.
//
// A GitHub link is downloaded in the background (plugins.fetch, then plugins.fetch-status until it is no
// longer running), unpacked into a temporary folder, and installed from there with plugins.install.
class PluginStore : public QObject {
    Q_OBJECT

public:
    explicit PluginStore(QObject* parent = nullptr);
    ~PluginStore() override;

    void addCommands(core::CommandBus& bus);

    // The most a GitHub download may be. A plugin is two small files; a repository archive is all of it.
    static constexpr qint64 kMaxDownloadBytes = 50 * 1024 * 1024;

signals:
    void fetchChanged();

private:
    void fetchDone();

    QNetworkAccessManager* net_ = nullptr;
    QPointer<QNetworkReply> reply_;
    QByteArray received_;
    qint64 total_ = 0; // bytes downloaded by the last fetch
    QString url_;     // as the user gave it
    QString inside_;  // the folder in the repository, from the link
    QString fallbackName_;
    QString error_;
    QString fetchedName_;
    std::unique_ptr<QTemporaryDir> fetched_; // the last download, unpacked into plugin/
    bool cancelled_ = false;
};

} // namespace canawesome::app
