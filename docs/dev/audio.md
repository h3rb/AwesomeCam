# Audio capture

How microphones and system audio get into a recording, how they stay in sync with the video, and how to measure it. Why it is built this way: [decision 0010](../../2nd/decisions/0010%20Audio%20capture%20and%20drift%20correction.md). Screen capture: [capture.md](capture.md).

## Pipeline (Windows)

```
WASAPI mic ─────────┐  float, device rate      swresample: rate, layout,       FLAC (24-bit) ─┐
WASAPI mic ─────────┤──────────────────────▶   and a slight stretch that   ──▶ one track each ─┼─▶ .mkv
WASAPI loopback ────┘  packet timestamps (QPC)  AudioSync asks for              (or AAC, Opus)  │
Screen (spike 2) ─────────────────────────────────────────────────────────────────────────────┘
```

- **One stream per device, one track per stream.** Each microphone and the system audio land on separate tracks, named after the device, so the editor can mute, level or replace each one.
- **System audio** is the output device opened in loopback mode: what the speakers play, before the speakers. It sends nothing while nothing plays; the track is filled with silence so it stays as long as the recording and the file interleaves cleanly.
- **Shared mode, float.** The Windows audio engine converts each device to 32-bit float at its own rate. FFmpeg's swresample converts to 48 kHz, mono (mono sources) or stereo (everything else; surround is downmixed).
- **FLAC by default**: lossless, so the editor starts from the original samples, and it has no encoder delay to offset. `--audio-codec aac|opus` for smaller files.
- **One file, one origin.** `media::Recording` owns the file. Video and every audio track are timed from the same origin on the capture clock (QPC), so nothing needs lining up afterwards. Matroska keeps the file playable after a crash.
- Each track encodes on its own thread. The capture thread only copies samples into a queue (10 s deep), so a slow disk never makes the device drop data.

## Clock drift

Every sound card has its own crystal. It runs a little fast or slow against the clock that stamps the video frames, so counting samples alone lets a track slide out of sync over a long recording. Measured on REMORSE:

| Device | Connection | Drift | Uncorrected after 30 min |
|---|---|---|---|
| Behringer UMC204HD | USB | loses data in bursts: delivers 44 to 48 kHz instead of 48 kHz, unflagged | seconds |
| Sound Blaster AE-9 (system audio) | PCIe | about −8 ppm | about 14 ms |
| Logitech BRIO 300, C922 | USB webcams | under 1 ppm | about 1 ms |

`AudioSync` (in `src/media`, pure logic with unit tests) compares each packet's capture time with where its samples will land in the file:

- **Drift** (under 4 ms off): averaged over a second, then closed over the next second by stretching the audio through swresample's compensation, capped at 0.2% speed change. Inaudible.
- **Steps** (over 4 ms off on two packets in a row, or over 50 ms on one): the device lost data, system audio resumed after a silence, or the first packet. Silence is inserted or samples trimmed at once, so what follows lands at the right time. Device timestamps jitter well under a millisecond, and a single stray timestamp never triggers it.

Some devices lose data without saying so. The UMC204HD on REMORSE delivered 44 to 48 kHz, varying from second to second, while reporting no discontinuity; its own position counter agrees, so the samples never reached Windows. Counting samples would put it seconds out of sync in half an hour; the step correction keeps it in place, with the lost moments as short silences.

Two independent drift figures are reported for each track: one from the device's own packet timestamps, one from when packets arrived. If they disagree, the device timestamps are suspect.

## Measuring

```powershell
awesomecam-cli capture --list
awesomecam-cli capture --no-video --seconds 1800 --out audio.mkv --mic "IN 1-2" --mic BRIO --system-audio --fps 120 --gate
awesomecam-cli capture --display 1 --fps 60 --seconds 600 --out rec.mkv --mic default-mic --system-audio --gate
```

`--mic` takes `default-mic`, a device id, or part of a name from `--list`; repeat it for more microphones. `--system-audio` records the default output device, `--system-device NAME` another one. `--no-video` runs audio alone, for long drift runs without gigabytes of video. `--no-drift-correction` trusts the device clocks, to show how far they drift (steps are still closed). `--audio-timestamps P` logs every packet to `P.N.txt` (capture time, arrival time, frames, device position) for digging into a misbehaving device.

Per track the bench prints the device's rate and channels, levels (peak and RMS, so a dead or muted microphone shows), the measured drift, and the sync error.

| Measure | Pass |
|---|---|
| Sync error, averaged per second, after the first 2 s | under one frame at `--fps` (8.3 ms at 120 fps) on every track |
| Writer queue drops, encoder errors | none |
| Microphones | delivered audio (system audio may stay silent) |

The video criteria from [capture.md](capture.md) apply when video is recorded.

Limits of the numbers:

- **The sync error is measured against the devices' own timestamps.** It shows the track follows the capture clock. It cannot see a fixed latency (a microphone's input delay is constant and does not grow), and it trusts that Windows timestamps packets honestly. The arrival-time drift figure is the check on that.
- **Drift is not measured** on a track that lost data or had quiet periods (system audio), because the sample count no longer follows the device clock.
- Audio capture is not testable in CI or WSL2. Unit tests cover `AudioSync` and the drift estimator.

## Code

| Path | What |
|---|---|
| `src/capture/include/awesomecam/capture/Audio.hpp` | Platform-neutral interface: device list, `AudioCapture`, packets with capture timestamps |
| `src/capture/src/win/WasapiCapture.cpp` | WASAPI backend, microphones and loopback |
| `src/media/include/awesomecam/media/AudioSync.hpp` | Drift and gap correction, drift estimator (unit-tested) |
| `src/media/include/awesomecam/media/Recording.hpp` | One file, a track per source, a shared origin |
| `src/media/src/ffmpeg/` | Muxer, audio track encoder, recording (FFmpeg) |
