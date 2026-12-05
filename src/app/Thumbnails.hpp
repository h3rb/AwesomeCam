// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace camawesome::media {
struct DecodedFrame;
class VideoDecoder;
} // namespace camawesome::media

namespace camawesome::app {

// Small pictures of video files for the timeline strip: image://thumbnails/<file>@<milliseconds>, where
// <file> is the percent-encoded path. Each is the keyframe at or before that time, decoded in software on
// one low-priority worker thread; QML's image cache keeps it.
class Thumbnails : public QQuickAsyncImageProvider {
public:
    Thumbnails();
    ~Thumbnails() override;
    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

    // The frame of `path` at `ms`, `height` pixels high. Null if the file cannot be read. Any thread.
    QImage frameAt(const QString& path, qint64 ms, int height);
    // The picture as RGB, scaled to `height` pixels high (nearest sample; a thumbnail needs no better).
    static QImage toImage(const media::DecodedFrame& frame, int height);

private:
    // Decoders not in use, newest last: a strip of pictures asks for the same file many times, and opening
    // costs more than seeking.
    std::mutex mutex_;
    std::vector<std::pair<QString, std::unique_ptr<media::VideoDecoder>>> idle_;
    QThreadPool pool_;
};

} // namespace camawesome::app
