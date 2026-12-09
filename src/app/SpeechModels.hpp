// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFile>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>

#include <memory>
#include <vector>

class QNetworkAccessManager;
class QNetworkReply;

namespace canawesome::app {

// Speech models for transcription (decision 0026), downloaded on request from the whisper.cpp model
// repository into the user's models folder, so nobody has to find and place a file by hand. One download
// at a time; it lands as <name>.part and is renamed once complete and checked.
class SpeechModels : public QObject {
    Q_OBJECT

public:
    explicit SpeechModels(QObject* parent = nullptr);
    ~SpeechModels() override;

    struct Known {
        const char* name;  // ggml-<name>.bin
        const char* label; // for people
        int megabytes;     // about
    };
    // The models offered, smallest first.
    static const std::vector<Known>& known();
    // Where downloads go: the user's data folder's models/ (one of Transcription::modelFolders()).
    static QString downloadFolder();
    static QString urlFor(const QString& name);

    // [{name, label, megabytes, installed, path}]
    [[nodiscard]] QVariantList list(const QString& folder = {}) const;

    // Starts downloading model `name` into `folder` (default downloadFolder()). False with `why` set when
    // it cannot start (unknown name, one already running, folder not writable).
    bool download(const QString& name, const QString& folder, QString* why);
    void cancel();

    [[nodiscard]] bool running() const { return reply_ != nullptr; }
    [[nodiscard]] int progress() const { return progress_; }
    [[nodiscard]] QString current() const { return name_; }
    [[nodiscard]] QString lastError() const { return error_; }
    [[nodiscard]] QString lastPath() const { return path_; }

signals:
    void changed();  // running, progress
    void finished(bool ok);

private:
    void done();

    QNetworkAccessManager* net_ = nullptr;
    QPointer<QNetworkReply> reply_;
    std::unique_ptr<QFile> file_;
    QString name_;
    QString path_;
    QString error_;
    int progress_ = 0;
    bool cancelled_ = false;
};

} // namespace canawesome::app
