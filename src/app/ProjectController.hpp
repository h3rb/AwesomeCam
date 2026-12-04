// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/CommandBus.hpp"
#include "camawesome/core/Timeline.hpp"

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <functional>

namespace camawesome::app {

// The open project, for QML: owns the timeline model and the command bus that changes it. Every edit the
// UI makes goes through run() (or a helper built on it), so it is undoable and an agent could make it too.
class ProjectController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // For PreviewItem.clips: [{id, path, track, start, in, duration}], seconds.
    Q_PROPERTY(QVariantList clips READ clips NOTIFY changed)
    // For the timeline strip: [{id, name, kind, clips: [{id, name, start, duration}]}].
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)
    Q_PROPERTY(double duration READ duration NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString undoText READ undoText NOTIFY changed)
    Q_PROPERTY(QString redoText READ redoText NOTIFY changed)
    Q_PROPERTY(bool modified READ modified NOTIFY changed)
    Q_PROPERTY(QString filePath READ filePath NOTIFY changed)
    // The last refusal or failure, for a status line; cleared by the next success.
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    // How a file's duration and streams are found; the app probes with FFmpeg, tests pass their own.
    struct Probe {
        double seconds = 0;
        bool video = true;
        bool audio = false;
    };
    using Prober = std::function<Probe(const QString& path)>;

    explicit ProjectController(QObject* parent = nullptr);
    void setProber(Prober prober) { prober_ = std::move(prober); }

    QVariantList clips() const;
    QVariantList tracks() const;
    double duration() const;
    bool canUndo() const { return bus_.canUndo(); }
    bool canRedo() const { return bus_.canRedo(); }
    QString undoText() const;
    QString redoText() const;
    bool modified() const { return modified_; }
    QString filePath() const { return filePath_; }
    QString error() const { return error_; }

    // Runs a command by name; returns its result, or an invalid QVariant (and sets error) when refused.
    Q_INVOKABLE QVariant run(const QString& name, const QVariantMap& params = {});
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    // Adds each file as media on a new track of its own, from 0 s: one undo step. Returns false and
    // sets error if any file could not be read (the ones that could are still added).
    Q_INVOKABLE bool addFiles(const QStringList& paths);
    Q_INVOKABLE bool addUrls(const QList<QUrl>& urls);
    // Puts a file at the end of the first video track (a new "Screen" track if there is none): where
    // a finished recording goes. One undo step. Returns the new clip's id, or "" (and sets error).
    Q_INVOKABLE QString appendFile(const QString& path);
    Q_INVOKABLE bool hasMedia(const QString& path) const;
    // Splits whichever clips run under `seconds`: one undo step.
    Q_INVOKABLE bool splitAt(double seconds);
    Q_INVOKABLE void newProject();
    // camawesome-project/0 JSON. Paths stay as they were added (absolute).
    Q_INVOKABLE bool save(const QString& path);
    Q_INVOKABLE bool saveUrl(const QUrl& url) { return save(url.toLocalFile()); }
    Q_INVOKABLE bool load(const QString& path);
    Q_INVOKABLE bool loadUrl(const QUrl& url) { return load(url.toLocalFile()); }

    core::CommandBus& bus() { return bus_; }
    const core::Project& project() const { return project_; }

signals:
    void changed();
    void errorChanged();

private:
    void setError(const QString& e);

    core::Project project_;
    core::CommandBus bus_;
    Prober prober_;
    bool modified_ = false;
    QString filePath_;
    QString error_;
};

} // namespace camawesome::app
