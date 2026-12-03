# 0010 Audio capture and drift correction

- Status: Accepted
- Date: 2026-12-03

## Context

Spike 2b of the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg), split from spike 2 ([[decisions/0009 Windows capture and encode pipeline|0009]]): two microphones on separate tracks, plus system audio (Friend added it; the plan's stack table already lists loopback). Pass gate: audio drift under one frame after 30 minutes, i.e. under 8.3 ms at 120 fps. Audio capture sits behind a platform interface in Qt-free code so PipeWire (spike 3) can slot in.

## Decision

- **Capture: WASAPI shared mode**, one stream per endpoint, event-driven with a 10 ms poll (loopback signals only while sound plays). Microphones are capture endpoints; system audio is a render endpoint in loopback mode. The engine converts to 32-bit float at the device's own rate (`AUTOCONVERTPCM`). The capture thread runs under MMCSS "Pro Audio" and only copies samples into a 10 s queue.
- **Timing: the packet's QPC timestamp** from `IAudioCaptureClient::GetBuffer`, the same clock as the video frames. Not the device's position counter: the C922 counts it at its native rate, off by a factor of three.
- **One file, a track per source, one origin.** `media::Recording` owns a shared muxer; video and each audio track are timed from the same QPC origin. Tracks are named after their device.
- **Codec: FLAC, 24-bit, 48 kHz** by default (lossless for editing, no encoder delay). AAC and Opus selectable. Mono sources stay mono; everything else becomes stereo. FFmpeg swresample does rate, layout and format.
- **Drift and gap correction (`AudioSync`)**, pure logic with unit tests. Each packet's capture time is compared with where its samples will land:
  - Drift: averaged over 1 s, closed over the next second by swresample compensation, capped at 0.2% speed change.
  - Steps: over 4 ms off on two packets in a row (or over 50 ms on one) means lost data or resumed system audio. Closed at once with silence or a trim. One stray timestamp never triggers it.
  - While a device sends nothing (quiet system audio), the track is filled with silence up to 0.2 s behind now, and the next packet is lined up exactly.
- **Gate**: per track, the 1-second-averaged sync error after the first 2 s stays under one frame at `--fps`; no queue drops or encoder errors; microphones deliver audio.

## Measurements (REMORSE, 30 minutes each, 120 fps gate = 8.3 ms)

| Run | Track | Max sync error (1 s avg) | Notes |
|---|---|---|---|
| 2: 1280×720 120 fps video + audio, corrected | Behringer UMC204HD (USB) | 3.05 ms | 1,314 lost-data steps closed; about 8.9 s of samples never arrived |
| | Logitech BRIO 300 (USB) | 0.045 ms | 1.18 ms uncorrected |
| | System audio, Sound Blaster AE-9 S/PDIF | 0.23 ms | mostly silent: 16,385 quiet fills |
| 3: audio only, corrected | Sound Blaster AE-9 microphone | 3.52 ms | 10 discontinuities flagged by the card |
| | Logitech C922 (USB) | 0.17 ms | −0.13 ppm |
| 3: same, no drift correction | Sound Blaster AE-9 microphone | 3.98 ms | drift of about 23 ms caught only by 5 step corrections |
| 1 (before the step fix), no drift correction | System audio, AE-9 | 20.8 ms | fails the gate |

- CPU for all of it: 0.2 to 0.5% of the machine. Video in run 2 lost 1.6% of frames on the virtual 120 Hz display, the known spike 2 issue, unrelated to audio.
- USB webcam microphones run within 1 ppm of QPC (device timestamps and arrival times agree). The AE-9, a PCIe card with its own crystal, drifts about 8 to 12 ppm: 14 to 23 ms per 30 minutes, nearly three frames at 120 fps.
- **The UMC204HD loses data without flagging it**: 44 to 48 kHz delivered, varying second to second, while its position counter and timestamps agree. Counting samples would leave it 9 seconds out of sync after 30 minutes. Cause unknown (driver, USB, or two streams open on it during the test). #question
- The first run exposed both fixes: a 100 ms step limit let lost data pile up to 100 ms, and slow recovery after system-audio silences left 9 ms. The 4 ms step limit and exact realignment after silence fixed both.

## Consequences

- Spike 2b passes on REMORSE: every track under 3.6 ms after 30 minutes, with and without video.
- The sync error is measured against the devices' own timestamps. It cannot see a constant input latency and trusts Windows' timestamps; arrival-time drift agreed with them on every device measured. An end-to-end check (a click and a flash recorded together, measured in the file) is left for the editor's sync tools.
- Lost data becomes short silences in the right place. A device that loses 2% of its data still sounds bad; the bench reports gaps so a user can be warned.
- Not tested: Bluetooth headsets (variable latency), devices removed mid-recording (the track ends as silence), exclusive-mode apps holding a device.
- Docs: `docs/dev/audio.md`.
