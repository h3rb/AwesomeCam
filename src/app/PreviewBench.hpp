// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace camawesome::app {

class PreviewItem;

// Spike 4's gate, run against the real window: play the loaded tracks for a while, then jump around the
// timeline, and report playback smoothness and how long each jump takes to show the exact frame.
// Gate: 60 fps playback with every track keeping up, and scrub response under 100 ms (95th percentile).
class PreviewBench : public QObject {
    Q_OBJECT
public:
    struct Options {
        double playSeconds = 20;
        int jumps = 40;
        int shortJumps = 40;
        int steps = 40;
        QString reportPath; // also written here when set
    };

    PreviewBench(PreviewItem* item, Options options, QObject* parent = nullptr);
    void start();

signals:
    void finished(int exitCode);

private:
    using Clock = std::chrono::steady_clock;
    void tick();
    void beginPhase(int phase);
    void startSeek();
    bool seekShown(double& ms, double& firstMs);
    void report();
    void line(const QString& s);

    PreviewItem* item_;
    Options options_;
    QTimer timer_;
    int phase_ = 0;
    Clock::time_point phaseStart_{};
    Clock::time_point seekStart_{};
    int seeksDone_ = 0;
    bool seekActive_ = false;
    std::mt19937 rng_{20261203};
    std::vector<double> jumpMs_, shortMs_, stepMs_;
    std::vector<double> jumpFirstMs_, shortFirstMs_, stepFirstMs_; // first new picture on every track
    QString report_;
    // Playback results
    double renderFps_ = 0, p99IntervalMs_ = 0, playedSeconds_ = 0;
    std::uint64_t hitches_ = 0;
    double notCoveredPct_ = 0;
    std::vector<double> shownPct_;
    double uploadMBps_ = 0;
    double pluginMsPerFrame_ = 0, pluginMaxMs_ = 0;
    std::uint64_t pluginFailures_ = 0;
    std::size_t shapes_ = 0, shapeDrawCalls_ = 0;
    std::string pluginError_;
};

} // namespace camawesome::app
