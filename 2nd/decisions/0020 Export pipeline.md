# 0020 Export pipeline

- Status: Accepted
- Date: 2026-12-04

## Context

The editor needs to turn a timeline into a video file. The plan calls for a headless copy of the preview's compositor (a render worker), so an export looks exactly like the preview and the command line can render without a window ([[decisions/0012 Timeline preview pipeline|0012]]). The recorder already has hardware encoders and a muxer that take D3D11 textures and audio packets ([[decisions/0009 Windows capture and encode pipeline|0009]]).

## Decision

- **The same `render::Compositor` on a headless QRhi** (Direct3D 11), drawing into an offscreen BGRA texture at the export size. The track layout moved to `render::placeTrack()` so the preview and the export share it.
- **One D3D11 device for compositing and encoding.** It is created by the exporter with video support and imported into QRhi, so the rendered texture goes straight to the recorder's hardware encoder (the video processor converts it to NV12). Frames never come back to the CPU.
- **Reuse the recorder's `Recording`** (encoder, AAC track, muxer) with a new `offline` option: submissions wait for room instead of dropping, and the audio writer stops filling silence by the wall clock.
- **Sound**: every audio stream of every clip is decoded, resampled to 48 kHz stereo and summed into one track, sample-exact against the frame clock.
- **Runs in-process on a worker thread** (`ExportController`), and on the main thread for `awesomecam --export`. A separate render-worker process can come later; the exporter has no UI dependencies, so it moves as is.
- Windows first. Linux will need the compositor on Vulkan or OpenGL with a read-back (or DMA-BUF export) into the VA-API encoder.

## Alternatives

- **An FFmpeg filter graph** (overlay, scale, amix): quick, but it would not match the preview's compositor, and every future effect (callouts, cursor, zoom) would be written twice.
- **Read back each frame and encode in software:** works everywhere, but much slower and CPU-heavy at 1080p60 and above.

## Limits

- Clips are summed with their volume and linear fades (`clip.set-audio`), then a peak limiter (`media::Limiter`, ceiling -0.2 dBFS, 80 ms release) turns the mix down where it would clip. It has no look-ahead, so the first sample of a loud peak is turned down at once.
- A mono file is spread to stereo at -3 dB per side (FFmpeg's default mix).
- Callouts and other plugins aren't drawn in exports yet (the preview only draws them in the bench).
- One export at a time.
