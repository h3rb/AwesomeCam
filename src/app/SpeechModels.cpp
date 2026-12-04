// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "SpeechModels.hpp"

#include "Transcription.hpp"

#include <QDir>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace camawesome::app {

SpeechModels::SpeechModels(QObject* parent) : QObject(parent), net_(new QNetworkAccessManager(this)) {}

SpeechModels::~SpeechModels()
{
    if (reply_ != nullptr) {
        reply_->disconnect(this);
        reply_->abort();
    }
    if (file_) file_->remove();
}

const std::vector<SpeechModels::Known>& SpeechModels::known()
{
    static const std::vector<Known> models = {
        {"tiny.en", "Tiny, English", 75},
        {"base.en", "Base, English", 142},
        {"base", "Base, many languages", 142},
        {"small.en", "Small, English", 466},
        {"small", "Small, many languages", 466},
    };
    return models;
}

QString SpeechModels::downloadFolder()
{
    return Transcription::modelFolders().back();
}

QString SpeechModels::urlFor(const QString& name)
{
    return QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-%1.bin").arg(name);
}

QVariantList SpeechModels::list(const QString& folder) const
{
    QVariantList out;
    const QString dir = folder.isEmpty() ? downloadFolder() : folder;
    for (const Known& k : known()) {
        const QString file = QDir(dir).filePath(QStringLiteral("ggml-%1.bin").arg(QLatin1String(k.name)));
        out.append(QVariantMap{{QStringLiteral("name"), QLatin1String(k.name)},
                               {QStringLiteral("label"), QLatin1String(k.label)},
                               {QStringLiteral("megabytes"), k.megabytes},
                               {QStringLiteral("installed"), QFileInfo(file).isFile()},
                               {QStringLiteral("path"), file}});
    }
    return out;
}

bool SpeechModels::download(const QString& name, const QString& folder, QString* why)
{
    if (reply_ != nullptr) {
        *why = tr("a model is already downloading (%1)").arg(name_);
        return false;
    }
    bool knownName = false;
    for (const Known& k : known()) knownName = knownName || name == QLatin1String(k.name);
    if (!knownName) {
        *why = tr("unknown model %1").arg(name);
        return false;
    }
    const QString dir = folder.isEmpty() ? downloadFolder() : folder;
    if (!QDir().mkpath(dir)) {
        *why = tr("cannot create %1").arg(QDir::toNativeSeparators(dir));
        return false;
    }
    path_ = QDir(dir).filePath(QStringLiteral("ggml-%1.bin").arg(name));
    file_ = std::make_unique<QFile>(path_ + QStringLiteral(".part"));
    if (!file_->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *why = tr("cannot write %1").arg(QDir::toNativeSeparators(file_->fileName()));
        file_.reset();
        return false;
    }
    name_ = name;
    error_.clear();
    progress_ = 0;
    cancelled_ = false;
    QNetworkRequest request{QUrl(urlFor(name))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CamAwesome"));
    reply_ = net_->get(request);
    connect(reply_, &QNetworkReply::readyRead, this, [this] {
        if (reply_ != nullptr && file_) file_->write(reply_->readAll());
    });
    connect(reply_, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        const int p = total > 0 ? static_cast<int>(got * 100 / total) : 0;
        if (p == progress_) return;
        progress_ = p;
        emit changed();
    });
    connect(reply_, &QNetworkReply::finished, this, &SpeechModels::done);
    emit changed();
    return true;
}

void SpeechModels::cancel()
{
    if (reply_ == nullptr) return;
    cancelled_ = true;
    reply_->abort(); // finished() follows
}

void SpeechModels::done()
{
    QNetworkReply* reply = reply_;
    if (reply == nullptr) return;
    if (file_) file_->write(reply->readAll());
    const bool ok = reply->error() == QNetworkReply::NoError && !cancelled_;
    if (cancelled_) error_ = tr("cancelled");
    else if (!ok) error_ = reply->errorString();
    reply->deleteLater();
    reply_ = nullptr;
    bool good = false;
    if (file_) {
        file_->close();
        // A whisper.cpp model starts with the ggml magic; anything else (an error page) is not one.
        if (ok) {
            QFile check(file_->fileName());
            if (check.open(QIODevice::ReadOnly)) good = check.read(4) == QByteArrayLiteral("lmgg") && check.size() > 1'000'000;
            if (!good) error_ = tr("the download is not a speech model");
        }
        if (good) {
            QFile::remove(path_);
            good = file_->rename(path_);
            if (!good) error_ = tr("cannot move the model into place");
        }
        if (!good) file_->remove();
        file_.reset();
    }
    progress_ = good ? 100 : 0;
    emit changed();
    emit finished(good);
}

} // namespace camawesome::app
