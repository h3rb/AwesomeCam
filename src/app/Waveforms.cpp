// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Waveforms.hpp"

#include "camawesome/media/AudioReader.hpp"

#include <QMetaObject>

#include <algorithm>
#include <cmath>
#include <exception>

namespace camawesome::app {

namespace {

// A low rate is plenty for an outline and decodes faster to resample.
constexpr int kRate = 8000;
constexpr int kFramesPerPeak = kRate / Waveforms::kPeaksPerSecond;

} // namespace

Waveforms::Waveforms(QObject* parent)
    : QObject(parent)
{
}

Waveforms::~Waveforms()
{
    stop_ = true;
    for (auto& w : workers_) w.join();
}

std::shared_ptr<const std::vector<float>> Waveforms::all(const QString& path, double durationS)
{
    const auto found = done_.constFind(path);
    if (found != done_.constEnd()) return found.value();
    request(path, durationS);
    return nullptr;
}

void Waveforms::request(const QString& path, double durationS)
{
    if (!pending_.contains(path) && durationS > 0) {
        pending_.insert(path, true);
        const std::int64_t total = static_cast<std::int64_t>(std::ceil(durationS * kPeaksPerSecond));
        workers_.emplace_back([this, path, total] {
            auto result = std::make_shared<std::vector<float>>();
            try {
                // Stereo, and the louder channel: a mono mix of a two-channel recording reads up to 3 dB
                // louder than either channel, and Normalize must see the real peak.
                constexpr std::size_t kChannels = 2;
                auto reader = media::AudioReader::open(path.toStdString(), kRate, static_cast<int>(kChannels));
                if (reader->streams() > 0) {
                    result->reserve(static_cast<std::size_t>(total));
                    std::vector<float> chunk(static_cast<std::size_t>(kFramesPerPeak) * kPeaksPerSecond * kChannels);
                    const std::size_t perPeak = static_cast<std::size_t>(kFramesPerPeak) * kChannels;
                    while (static_cast<std::int64_t>(result->size()) < total && !stop_) {
                        reader->read(chunk.data(), static_cast<int>(chunk.size() / kChannels));
                        for (std::size_t i = 0; i < chunk.size() && static_cast<std::int64_t>(result->size()) < total; i += perPeak) {
                            float peak = 0;
                            for (std::size_t k = i; k < i + perPeak; ++k) peak = (std::max)(peak, std::fabs(chunk[k]));
                            result->push_back((std::min)(peak, 1.0f));
                        }
                    }
                }
            } catch (const std::exception&) {
                result->clear(); // no outline for a file that will not decode
            }
            if (stop_) return;
            QMetaObject::invokeMethod(this, [this, path, result] { finish(path, result); }, Qt::QueuedConnection);
        });
    }
}

QVariantList Waveforms::peaks(const QString& path, double durationS, double from, double to, int count)
{
    QVariantList out;
    if (path.isEmpty() || count <= 0 || to <= from) return out;
    const auto found = done_.constFind(path);
    if (found == done_.constEnd()) {
        request(path, durationS);
        return out;
    }
    const std::vector<float>& p = *found.value();
    if (p.empty()) return out;
    out.reserve(count);
    const double step = (to - from) / count;
    const auto last = static_cast<std::int64_t>(p.size()) - 1;
    for (int i = 0; i < count; ++i) {
        auto a = static_cast<std::int64_t>(std::floor((from + step * i) * kPeaksPerSecond));
        auto b = static_cast<std::int64_t>(std::floor((from + step * (i + 1)) * kPeaksPerSecond));
        a = std::clamp<std::int64_t>(a, 0, last);
        b = std::clamp<std::int64_t>(b, a + 1, last + 1);
        float peak = 0;
        for (std::int64_t k = a; k < b; ++k) peak = (std::max)(peak, p[static_cast<std::size_t>(k)]);
        out.append(static_cast<double>(peak));
    }
    return out;
}

void Waveforms::finish(const QString& path, std::shared_ptr<std::vector<float>> peaks)
{
    pending_.remove(path);
    done_.insert(path, std::move(peaks));
    emit ready(path);
}

} // namespace camawesome::app
