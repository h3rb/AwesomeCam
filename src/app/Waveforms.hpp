// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

namespace camawesome::app {

// Loudness outlines of media files for the timeline strip. Each file's sound is decoded once, on a worker
// thread, into peaks: the loudest sample of either channel in each 1/100 s, from 0 to 1. Until a file is ready, peaks() is
// empty; `ready` says when to ask again.
class Waveforms : public QObject {
    Q_OBJECT

public:
    static constexpr int kPeaksPerSecond = 100;

    explicit Waveforms(QObject* parent = nullptr);
    ~Waveforms() override;

    // `count` peaks covering [from, to) seconds of the file, each the loudest of its part. Starts reading
    // the file the first time it is asked for. `durationS` is the file's length (reading stops there).
    QVariantList peaks(const QString& path, double durationS, double from, double to, int count);
    // All of a file's peaks (kPeaksPerSecond of them a second), or nullptr until they are ready (and then the
    // file is read, as peaks() does). An empty vector: the file has no sound it can read.
    std::shared_ptr<const std::vector<float>> all(const QString& path, double durationS);

signals:
    void ready(const QString& path);

private:
    void finish(const QString& path, std::shared_ptr<std::vector<float>> peaks);
    void request(const QString& path, double durationS); // starts reading a file not read or being read

    QHash<QString, std::shared_ptr<std::vector<float>>> done_; // empty vector: unreadable or silent
    QHash<QString, bool> pending_;
    std::vector<std::thread> workers_;
    std::atomic<bool> stop_{false};
};

} // namespace camawesome::app
