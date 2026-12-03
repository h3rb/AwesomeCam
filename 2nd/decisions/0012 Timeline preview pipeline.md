# 0012 Timeline preview pipeline

- Status: Accepted (spike 4 gate passes with one-second keyframes)
- Date: 2026-12-03

## Context

Spike 4 of the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg): decode four 1080p tracks, composite them on the GPU in Qt Quick, and scrub the timeline. Gate: 60 fps playback and scrub response under 100 ms. If it fails, re-examine the compositor approach before building on it. The plan's compositor is our own 2D layer compositor on Qt RHI shaders ([[decisions/0004 Qt 6 Quick and C++20 stack|0004]]). The recorder writes H.264/HEVC with one keyframe every two seconds ([[decisions/0009 Windows capture and encode pipeline|0009]]).

## Decision

- **Compositor: `render::Compositor` on QRhi**, drawn inside Qt Quick by a `QQuickRhiItem`. Each layer gets its frame's planes as textures (R8 luma, RG8 or R8 chroma), the fragment shader converts YUV to RGB (BT.709 or BT.601, limited or full range), and layers blend with premultiplied alpha under a per-layer transform and opacity. Shaders are GLSL compiled by Qt Shader Tools (`qsb`) for every RHI backend. The headless render worker will reuse it.
- **Decoding: FFmpeg, software and frame-threaded by default.** D3D11VA works (`--hw auto`) but reaches a seek target four times slower (about 4 ms against 0.8 to 1 ms per frame through FFmpeg, read-back included), and seeking is what decides scrub latency. Frames come out in system memory. Hardware decoding skips the read-back of frames it passes over during a seek.
- **One `media::FrameSource` per track** on its own thread. Playing: decode up to 8 frames ahead. Jumping: seek to the keyframe, show it at once, then decode on to the exact frame. A jump up to 1 s ahead decodes forward without seeking, and a newer jump replaces one still decoding. The renderer never waits for a decoder.
- **Playback clock in whole display refreshes**, started at the first refresh after Play and in the middle of a frame. Wall-clock sampling at 60 Hz with 60 fps content skipped and repeated about 9% of frames, because render-thread jitter crossed frame edges. Locking the clock to refreshes cut that to under 0.5%.
- **The recorder now writes a keyframe every second** (`gop_size = fps`, Windows and Linux). With two-second keyframes, exact-frame scrubbing misses the gate (p95 152 ms). With one-second keyframes it passes (p95 98 ms). The compression cost has not been measured yet.
- Qt Shader Tools becomes a build dependency of the app. `scripts/install-qt.py` installs add-on modules (`qtshadertools`), and so do CI and `setup-linux.sh`.

## Measurements (REMORSE, RTX 4090, 60 Hz monitor, Direct3D 11, 1920×1080 window area at 125%; four 30 s 1080p60 H.264 clips, 20 s playback, 40 seeks per row)

| Clips, decoder | Playback | Frames shown once | Random jump: exact (median / p95) | first picture (p95) | Jump within 1 s: exact p95 | Frame step p95 | Gate |
|---|---|---|---|---|---|---|---|
| 1 s GOP, software | 59.94 fps, 0% behind | 99.5% | 74 / 98 ms | 68 ms | 82 ms | 16 ms | **Pass** |
| 2 s GOP, software | 60.00 fps, 0% behind | 99.9% | 98 / 152 ms | 67 ms | 137 ms | 19 ms | Scrub fails |
| 1 s GOP, D3D11VA | 59.95 fps, 0% behind | 99.7% | 166 / 264 ms | 47 ms | 249 ms | 16 ms | Scrub fails |
| 2 s GOP, D3D11VA, before skipping read-back | 60.00 fps | 99.0% | 331 / 651 ms | – | 480 ms | 16 ms | Scrub fails |

- Uploads run at about 745 MB/s for four 1080p60 tracks, with no track behind the playhead. The playback gate passes with room to spare on this machine.
- A first new picture appears on every track within about 70 ms (p95) in every configuration, so scrubbing feels immediate even when the exact frame is still decoding.
- The exact-frame pass with one-second keyframes is narrow (p95 97.9 ms against 100). Faster options, if the gate is tightened or 4K timelines need it: decode into D3D11 textures with no read-back (QRhi has no NV12 plane views, so this needs native texture interop), keep a small cache of decoded frames around the playhead, or use proxy files for heavy footage.

## Consequences

- The compositor approach stands; nothing in the spike argues for re-examining it. Spike 5 (plugin sandbox) can draw through the same compositor.
- Recordings made before this change keep two-second keyframes and scrub more slowly (p95 about 150 ms for an exact frame; first picture still under 70 ms).
- Open: compression cost of one-second keyframes; CPU load of four-track software playback (not measured); a 120 Hz display run; 4K tracks; audio playback in the preview.
- Code: `src/media` (`VideoDecoder`, `FrameSource`), `src/render` (`Compositor`, shaders), `src/app` (`PreviewItem`, `PreviewBench`). Docs: `docs/dev/preview.md`.
