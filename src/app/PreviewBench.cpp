// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreviewBench.hpp"

#include "PreviewItem.hpp"

#include <QFile>
#include <QQuickWindow>
#include <QScreen>

#include <algorithm>
#include <cstdio>
#include <numeric>

namespace canawesome::app {

namespace {

enum Phase { Load, Play, Jumps, ShortJumps, Steps, Done };

double percentile(std::vector<double> v, double p)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const auto idx = static_cast<std::size_t>(std::min<double>(static_cast<double>(v.size() - 1), p * static_cast<double>(v.size() - 1) + 0.5));
    return v[idx];
}

QString summary(const std::vector<double>& ms)
{
    if (ms.empty()) return QStringLiteral("none");
    return QStringLiteral("median %1 ms, p95 %2 ms, max %3 ms (%4 seeks)")
        .arg(percentile(ms, 0.5), 0, 'f', 1)
        .arg(percentile(ms, 0.95), 0, 'f', 1)
        .arg(*std::max_element(ms.begin(), ms.end()), 0, 'f', 1)
        .arg(ms.size());
}

constexpr double kSeekTimeoutMs = 3000;

} // namespace

PreviewBench::PreviewBench(PreviewItem* item, Options options, QObject* parent)
    : QObject(parent), item_(item), options_(std::move(options))
{
    timer_.setInterval(1);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &PreviewBench::tick);
}

void PreviewBench::start()
{
    beginPhase(Load);
    timer_.start();
}

void PreviewBench::line(const QString& s)
{
    report_ += s + QLatin1Char('\n');
    std::fprintf(stdout, "%s\n", s.toUtf8().constData());
    std::fflush(stdout);
}

void PreviewBench::beginPhase(int phase)
{
    phase_ = phase;
    phaseStart_ = Clock::now();
    seeksDone_ = 0;
    seekActive_ = false;
    if (phase == Play) {
        item_->seek(0);
        item_->resetLog();
        item_->play();
        phaseStart_ = Clock::now();
    }
}

void PreviewBench::startSeek()
{
    const double dur = item_->duration();
    const double fps = item_->frameRate();
    seekStart_ = Clock::now();
    switch (phase_) {
    case Jumps: {
        std::uniform_real_distribution<double> d(0.0, std::max(0.0, dur - 1.0));
        item_->seek(d(rng_));
        break;
    }
    case ShortJumps: {
        std::uniform_real_distribution<double> d(-1.0, 1.0);
        item_->seek(std::clamp(item_->position() + d(rng_), 0.0, std::max(0.0, dur - 1.0 / fps)));
        break;
    }
    default:
        item_->stepFrames(1);
        break;
    }
    seekActive_ = true;
}

bool PreviewBench::seekShown(double& ms, double& firstMs)
{
    std::lock_guard lock(item_->logMutex);
    const auto& log = item_->log;
    const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - seekStart_).count();
    if (elapsed > kSeekTimeoutMs) {
        ms = kSeekTimeoutMs;
        firstMs = kSeekTimeoutMs;
        const std::int64_t t = item_->playheadNs();
        QStringList tracks;
        for (std::size_t i = 0; i < item_->trackCount(); ++i) {
            if (!item_->hasTrack(i)) continue;
            const auto s = item_->track(i).stats();
            tracks << QStringLiteral("%1 ready %2 decoded %3 seeks %4").arg(i).arg(item_->track(i).ready(t)).arg(s.decoded).arg(s.seeks);
        }
        std::fprintf(stderr, "seek to %.3f s timed out: shown id %llu of %llu, swap pending %d, syncs %llu; %s\n",
                     static_cast<double>(t) / 1e9, static_cast<unsigned long long>(log.seekShownId),
                     static_cast<unsigned long long>(item_->seekId()), log.swapPending ? 1 : 0,
                     static_cast<unsigned long long>(log.syncs), tracks.join(QStringLiteral("; ")).toUtf8().constData());
        return true;
    }
    if (log.swapPending || log.seekShownSwap < seekStart_) return false;
    ms = std::chrono::duration<double, std::milli>(log.seekShownSwap - seekStart_).count();
    firstMs = log.seekFirstSwap >= seekStart_ ? std::chrono::duration<double, std::milli>(log.seekFirstSwap - seekStart_).count() : ms;
    return true;
}

void PreviewBench::tick()
{
    const double phaseMs = std::chrono::duration<double, std::milli>(Clock::now() - phaseStart_).count();
    switch (phase_) {
    case Load: {
        bool ready = item_->trackCount() > 0;
        for (std::size_t i = 0; i < item_->trackCount(); ++i) ready = ready && (!item_->hasTrack(i) || item_->track(i).ready(item_->trackTimeNow(i)));
        if (ready && phaseMs > 500) {
            line(QStringLiteral("tracks      %1, %2 fps").arg(item_->trackCount()).arg(item_->frameRate(), 0, 'f', 2));
            for (const QString& s : item_->status().split(QLatin1Char('\n'))) line(QStringLiteral("            ") + s);
            if (auto* w = item_->window(); w != nullptr && w->screen() != nullptr) {
                line(QStringLiteral("display     %1 Hz, window %2x%3 px, graphics %4")
                         .arg(w->screen()->refreshRate(), 0, 'f', 1)
                         .arg(static_cast<int>(item_->width() * w->devicePixelRatio()))
                         .arg(static_cast<int>(item_->height() * w->devicePixelRatio()))
                         .arg(w->rendererInterface()->graphicsApi() == QSGRendererInterface::Direct3D11 ? QStringLiteral("Direct3D 11")
                              : w->rendererInterface()->graphicsApi() == QSGRendererInterface::Vulkan  ? QStringLiteral("Vulkan")
                              : w->rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL  ? QStringLiteral("OpenGL")
                                                                                                         : QStringLiteral("other")));
            }
            beginPhase(Play);
        } else if (phaseMs > 15000) {
            line(QStringLiteral("load failed: %1").arg(item_->status()));
            timer_.stop();
            emit finished(1);
        }
        return;
    }
    case Play: {
        if (phaseMs < options_.playSeconds * 1000 && item_->playing()) return;
        item_->pause();
        playedSeconds_ = phaseMs / 1000.0;
        std::lock_guard lock(item_->logMutex);
        const auto& log = item_->log;
        std::vector<double> intervals;
        for (std::size_t i = 1; i < log.swaps.size(); ++i) {
            intervals.push_back(std::chrono::duration<double, std::milli>(log.swaps[i] - log.swaps[i - 1]).count());
        }
        const double median = percentile(intervals, 0.5);
        renderFps_ = intervals.empty() ? 0 : 1000.0 * static_cast<double>(intervals.size()) /
                                                 std::accumulate(intervals.begin(), intervals.end(), 0.0);
        p99IntervalMs_ = percentile(intervals, 0.99);
        hitches_ = static_cast<std::uint64_t>(std::count_if(intervals.begin(), intervals.end(), [&](double v) { return v > 1.5 * median; }));
        const double trackSyncs = static_cast<double>(log.playingSyncs) * static_cast<double>(item_->trackCount());
        notCoveredPct_ = trackSyncs > 0 ? 100.0 * static_cast<double>(log.notCovered) / trackSyncs : 100.0;
        shownPct_.clear();
        for (std::size_t i = 0; i < log.distinctFrames.size(); ++i) {
            const double expected = item_->hasTrack(i) ? playedSeconds_ * item_->track(i).info().frameRate : 0;
            shownPct_.push_back(expected > 0 ? std::min(100.0, 100.0 * static_cast<double>(log.distinctFrames[i]) / expected) : 0);
        }
        uploadMBps_ = static_cast<double>(log.uploadedBytes) / 1e6 / playedSeconds_;
        pluginMsPerFrame_ = log.pluginSyncs > 0 ? log.pluginMs / static_cast<double>(log.pluginSyncs) : 0;
        pluginMaxMs_ = log.pluginMaxMs;
        pluginFailures_ = log.pluginFailures;
        shapes_ = log.shapes;
        shapeDrawCalls_ = log.shapeDrawCalls;
        pluginError_ = log.pluginError;
        phase_ = Jumps;
        phaseStart_ = Clock::now();
        return;
    }
    case Jumps:
    case ShortJumps:
    case Steps: {
        const int count = phase_ == Jumps ? options_.jumps : phase_ == ShortJumps ? options_.shortJumps : options_.steps;
        auto& out = phase_ == Jumps ? jumpMs_ : phase_ == ShortJumps ? shortMs_ : stepMs_;
        if (!seekActive_) {
            if (seeksDone_ >= count) {
                beginPhase(phase_ + 1);
                if (phase_ == Done) report();
                return;
            }
            startSeek();
            return;
        }
        double ms = 0, firstMs = 0;
        if (seekShown(ms, firstMs)) {
            (phase_ == Jumps ? jumpFirstMs_ : phase_ == ShortJumps ? shortFirstMs_ : stepFirstMs_).push_back(firstMs);
            out.push_back(ms);
            ++seeksDone_;
            seekActive_ = false;
        }
        return;
    }
    default:
        return;
    }
}

void PreviewBench::report()
{
    timer_.stop();
    double decodeMs = 0;
    std::uint64_t underruns = 0, seeks = 0, retargets = 0, interim = 0;
    for (std::size_t i = 0; i < item_->trackCount(); ++i) {
        if (!item_->hasTrack(i)) continue;
        const auto s = item_->track(i).stats();
        decodeMs += s.decodeMsPerFrame;
        underruns += s.underruns;
        seeks += s.seeks;
        retargets += s.retargets;
        interim += s.interimFrames;
    }
    QStringList shown;
    for (double p : shownPct_) shown << QStringLiteral("%1%").arg(p, 0, 'f', 1);
    line(QStringLiteral("playback    %1 s: %2 fps presented, p99 interval %3 ms, %4 hitches")
             .arg(playedSeconds_, 0, 'f', 1)
             .arg(renderFps_, 0, 'f', 2)
             .arg(p99IntervalMs_, 0, 'f', 2)
             .arg(hitches_));
    line(QStringLiteral("            tracks behind the playhead %1% of refreshes; frames shown per track %2")
             .arg(notCoveredPct_, 0, 'f', 2)
             .arg(shown.join(QStringLiteral(", "))));
    line(QStringLiteral("            decode %1 ms/frame (average per track), upload %2 MB/s")
             .arg(item_->trackCount() > 0 ? decodeMs / static_cast<double>(item_->trackCount()) : 0, 0, 'f', 2)
             .arg(uploadMBps_, 0, 'f', 0));
    if (item_->callouts() > 0) {
        line(QStringLiteral("plugins     %1 callouts: %2 ms of script per frame (max %3), %4 shapes in %5 draw calls, %6 failed calls%7")
                 .arg(item_->callouts())
                 .arg(pluginMsPerFrame_, 0, 'f', 2)
                 .arg(pluginMaxMs_, 0, 'f', 2)
                 .arg(shapes_)
                 .arg(shapeDrawCalls_)
                 .arg(pluginFailures_)
                 .arg(pluginError_.empty() ? QString() : QStringLiteral(" (%1)").arg(QString::fromStdString(pluginError_))));
    }
    line(QStringLiteral("scrub       exact frame on every track, then first new picture:"));
    line(QStringLiteral("            random jumps: %1").arg(summary(jumpMs_)));
    line(QStringLiteral("              first picture: %1").arg(summary(jumpFirstMs_)));
    line(QStringLiteral("            jumps within 1 s: %1").arg(summary(shortMs_)));
    line(QStringLiteral("              first picture: %1").arg(summary(shortFirstMs_)));
    line(QStringLiteral("            frame steps: %1").arg(summary(stepMs_)));
    line(QStringLiteral("            keyframe seeks %1 (keyframe shown first %2), decoded forward instead %3, underruns %4")
             .arg(seeks).arg(interim).arg(retargets).arg(underruns));

    const bool playOk = renderFps_ >= 59.0 && notCoveredPct_ < 1.0 && pluginFailures_ == 0;
    const double p95 = std::max({percentile(jumpMs_, 0.95), percentile(shortMs_, 0.95), percentile(stepMs_, 0.95)});
    const bool scrubOk = p95 < 100.0;
    line(QStringLiteral("gate        playback %1 (>= 59 fps presented, tracks behind < 1%); scrub %2 (p95 %3 ms < 100 ms)")
             .arg(playOk ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
             .arg(scrubOk ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
             .arg(p95, 0, 'f', 1));
    if (!options_.reportPath.isEmpty()) {
        QFile f(options_.reportPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(report_.toUtf8());
    }
    emit finished(playOk && scrubOk ? 0 : 2);
}

} // namespace canawesome::app
