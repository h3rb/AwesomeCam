// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/media/FrameSource.hpp"

#include <QQuickRhiItem>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace camawesome::app {

// The timeline preview: up to four video tracks decoded on their own threads and composited on the GPU
// (render/Compositor) inside the Qt Quick scene. Track 1 fills the canvas; tracks 2 to 4 sit on top as
// picture-in-picture layers so blending and transforms are exercised.
class PreviewItem : public QQuickRhiItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList sources READ sources WRITE setSources NOTIFY sourcesChanged)
    Q_PROPERTY(QString hardware READ hardware WRITE setHardware NOTIFY hardwareChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY sourcesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int callouts READ callouts WRITE setCallouts NOTIFY calloutsChanged)

public:
    using Clock = std::chrono::steady_clock;

    explicit PreviewItem(QQuickItem* parent = nullptr);
    ~PreviewItem() override;

    QStringList sources() const { return paths_; }
    void setSources(const QStringList& paths);
    QString hardware() const { return hardware_; }
    void setHardware(const QString& hw);
    bool playing() const { return playing_; }
    double position() const; // seconds
    double duration() const; // seconds
    QString status() const { return status_; }
    // How many instances of the built-in Callout plugin to draw over the tracks (spike 5's load test).
    int callouts() const { return callouts_; }
    void setCallouts(int n);

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void stepFrames(int count);

    // For the bench (GUI thread).
    std::int64_t playheadNs() const;
    std::size_t trackCount() const { return tracks_.size(); }
    media::FrameSource& track(std::size_t i) { return *tracks_[i]; }
    double frameRate() const;
    std::uint64_t seekId() const { return seekId_; }

    // Filled on the render thread while the GUI thread is blocked in synchronize, read by the bench on
    // the GUI thread under the mutex.
    struct RenderLog {
        std::vector<Clock::time_point> swaps;          // frameSwapped times
        std::vector<std::uint64_t> distinctFrames;     // per track: frames shown while playing
        std::uint64_t syncs = 0;
        std::uint64_t playingSyncs = 0;
        std::uint64_t notCovered = 0;                  // track-syncs while playing whose frame was not current
        // Seek tracking: when every track first showed the frame for the seek target.
        std::uint64_t seekId = 0;
        std::uint64_t seekShownId = 0;
        Clock::time_point seekShownSync{};
        Clock::time_point seekShownSwap{};
        bool swapPending = false;
        // When every track first showed a new picture after the jump (the keyframe, or the exact frame).
        std::uint64_t seekFirstId = 0;
        Clock::time_point seekFirstSwap{};
        bool firstSwapPending = false;
        std::uint64_t uploadedFrames = 0;
        std::uint64_t uploadedBytes = 0;
        // Plugins, while playing: time in their render() calls per refresh, shapes and draw calls.
        std::uint64_t pluginSyncs = 0;
        double pluginMs = 0;
        double pluginMaxMs = 0;
        std::uint64_t pluginFailures = 0;
        std::size_t shapes = 0;
        std::size_t shapeDrawCalls = 0;
        std::string pluginError;
    };
    std::mutex logMutex;
    RenderLog log;
    void resetLog();

signals:
    void sourcesChanged();
    void hardwareChanged();
    void playingChanged();
    void positionChanged();
    void statusChanged();
    void calloutsChanged();

protected:
    QQuickRhiItemRenderer* createRenderer() override;

private:
    friend class PreviewRenderer;
    void openSources();
    void onFrame();

    QStringList paths_;
    // Software by default: frame-threaded decoding reaches a seek target about four times faster than
    // D3D11VA with read-back (spike 4, decision 0012).
    QString hardware_ = QStringLiteral("software");
    QString status_;
    std::vector<std::unique_ptr<media::FrameSource>> tracks_;
    bool playing_ = false;
    std::int64_t basePosNs_ = 0;    // playhead at baseTime_ (or the paused position)
    Clock::time_point baseTime_{};
    std::int64_t durationNs_ = 0;
    bool playStartPending_ = false;
    std::int64_t refreshNs_ = 0;   // display refresh period while playing (0: unknown, use the raw clock)
    std::uint64_t seekId_ = 0;
    int callouts_ = 0;
};

} // namespace camawesome::app
