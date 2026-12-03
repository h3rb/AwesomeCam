# 0011 Linux capture pipeline

- Status: Accepted as the design; the plan's gate (1080p60 on Ubuntu 24.04 GNOME, real hardware) is still open
- Date: 2026-12-03

## Context

Spike 3 of the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg): Linux capture through the xdg-desktop-portal ScreenCast and PipeWire, DMA-BUF frames into VA-API, on Ubuntu 24.04 GNOME (Wayland). Gate: 1080p at 60 fps sustained, and record the highest rate GNOME actually delivers. Fallback named in the plan: accept 60 fps on Wayland for release 1 and build a KMS helper later. The frame rate must stay adjustable towards 120 fps, as on Windows ([[decisions/0009 Windows capture and encode pipeline|0009]]). PipeWire audio slots in behind the interface from [[decisions/0010 Audio capture and drift correction|0010]].

The only Linux available for now is Ubuntu 24.04 in WSL2 on REMORSE. WSL2 has no desktop that can be captured, no portal, no PipeWire, and (on this kernel) no `/dev/dri`. Friend asked for the WSL2 limits to be stated plainly and the design kept ready for native Linux.

## Decision

- **Session: the ScreenCast portal by default**, the only route a Flatpak has and the one GNOME, KDE and wlroots all implement. Cursor mode *metadata* where offered, `persist_mode=2` with the restore token saved under `~/.local/state/camawesome/` so the picker appears once. **`--session mutter`** calls GNOME's own `org.gnome.Mutter.ScreenCast` (what the GNOME portal backend uses underneath) for benches and headless GNOME, where nobody can click a picker. D-Bus through GIO, which every Linux desktop already ships.
- **Frames: PipeWire `pw_stream`**, BGRx/BGRA/RGBx/RGBA, variable rate (`framerate 0/1`) capped by `maxFramerate` = the requested fps. Timestamps from `spa_meta_header.pts` (`CLOCK_MONOTONIC` on GNOME), the same clock as audio and input. Compositor crop metadata honoured; `--region` applied by the encoder.
- **Zero copy when possible**: with `--dmabuf` the stream offers DMA-BUF (linear or implicit modifier) and the encoder imports it as a VA surface (`VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2`), then the **VA video processor** does crop, scale and BGRx to BT.709 NV12 in one GPU pass, the Linux twin of the D3D11 video processor. Off by default until it has run on real hardware.
- **Shared-memory frames** (no render node, or a compositor that will not share GPU buffers): uploaded into a VA surface and converted by the VPP, or converted by swscale on the CPU. The copy happens inside the PipeWire callback because the buffer goes back to the compositor when it returns.
- **Encoders, `auto` order: VA-API, then NVENC, then software** (libx264/libopenh264, flagged). NVIDIA's Linux driver has no VA-API encode, so NVENC is a first-class path, not a fallback; it takes CPU NV12 for now (a CUDA/EGL import of DMA-BUF is future work). FFmpeg is the distribution's (6.1 on Ubuntu 24.04); `AudioTrack.cpp` supports FFmpeg 6 and 7.
- **Audio: one PipeWire stream per device**, sources for microphones and sink monitors for system audio, at the device's rate, timed from the graph cycle's monotonic time minus the stream delay. `AudioSync` is shared with Windows.
- **Input: cursor positions from stream metadata only.** Wayland gives applications no clicks; the opt-in input helper stays deferred, as the plan says.
- **`ScreenCapture::prepare()`** added to the platform interface: opens the session and negotiates the stream before encoders are set up, because on Linux the portal decides the source and its size. Windows keeps the default (no-op).
- **Test desktop: `scripts/linux-test-desktop.sh`** runs the bench inside a private D-Bus session with headless gnome-shell (virtual monitor, `WxH@R`) or headless sway with xdg-desktop-portal-wlr set to pick the output unattended.

## Measurements (REMORSE, WSL2 Ubuntu 24.04, kernel 6.6.87.2, gnome-shell 46 headless, NVENC through WSL)

| Run | Delivered | Lost | Recorder CPU | gnome-shell CPU |
|---|---|---|---|---|
| GNOME 1080p, 60 Hz monitor, 60 fps, 10 s, capture only | 50.1 fps | 16.5% | 0.01% | 7.1% of machine (~2.3 cores) |
| GNOME 1080p, 60 Hz, 60 fps, 10 s, NVENC | 51.1 fps | 14.9% | 0.65% | 7.2% |
| GNOME 720p, 60 Hz, 60 fps, 10 s, NVENC | 50.9 fps | 15.2% | 0.32% | 3.8% |
| GNOME 1080p, 120 Hz, 120 fps, 10 s, capture only | 89.0 fps | 25.8% | 0.02% | 14.9% (~4.8 cores) |
| GNOME 720p, 120 Hz, 120 fps, 10 s, capture only | 98.1 fps | 18.3% | 0.02% | 7.5% |
| Synthetic 1080p 120 fps, 30 s, H.264 NVENC (CPU convert) | 120.0 fps | 0.03%, **pass** | 1.9% | – |
| Synthetic 4K 60 fps, 30 s, H.264 NVENC (CPU convert) | 55.7 fps | 7.2% | 3.5% | – |
| Synthetic 4K 120 fps, 30 s, HEVC NVENC (CPU convert) | 56.5 fps | 52.9% | 3.5% | – |
| GNOME 1080p60 + Windows mic and speakers through WSLg, 20 s | 51.3 fps | 14.4% | 0.79% | 9.3% |
| GNOME 1080p60 + WSLg mic + silent test sink, **10 min**, NVENC | 52.4 fps | 12.7% | 0.82% | 10.2% |

- **The frame-rate shortfall is GNOME's, not ours.** WSL2 has no GPU for gnome-shell, so it renders and copies frames with llvmpipe. Frame intervals sit at about 18.5 ms on a 60 Hz monitor and 10 ms on a 120 Hz one at every size tried, raising the stream's frame-rate cap changes nothing, and our callback takes microseconds. None of this describes GNOME on a real GPU.
- **The CPU conversion path caps out near 4K60**: swscale plus upload costs about 3.5 ms per 1080p frame and 14 ms per 4K frame in one thread. 1080p120 fits with room to spare. DMA-BUF plus the VA video processor exists to remove this cost.
- **VA-API does not initialise here.** This WSL2 kernel exposes no `/dev/dri` (a known regression in WSL's 6.6 kernels, [microsoft/WSL#11837](https://github.com/microsoft/wsl/issues/11837)), and Mesa's d3d12 VA driver fails through X11 and Wayland. The VA-API, VPP and DMA-BUF code compiles under GCC and Clang with warnings as errors but has not run.
- **The portal path has not completed a run.** The GNOME portal needs a click in its picker; xdg-desktop-portal-wlr 0.7.1 under headless sway with the pixman renderer fails with "unable to receive a valid format from wlr_screencopy". The D-Bus calls up to Start work (session, source selection, cursor modes); everything after Start is the same PipeWire stream that `--session mutter` exercised.
- **Audio works through PipeWire**: WSLg exposes Windows' default microphone and speakers as a PulseAudio server; PipeWire tunnels to it, and the bench recorded the real microphone (peak −40 dBFS) and the speaker monitor on their own tracks, sync error under 0.01 ms. **Ten minutes** (WSLg microphone plus a silent PipeWire test sink, so nothing played through the speakers): sync error max 0.007 ms on the microphone and 0.011 ms on the system track, 0 encoder drops, a 600.02 s file with H.264 and two titled FLAC tracks. That run filled 403 and 313 small gaps: the audio callback took one buffer per wake-up, so after a late wake-up the older buffer waited a cycle and looked like a gap. The callback now takes every waiting buffer and dates each from the next; a 20 s rerun went from 15 gaps to 1 (the start).

## Consequences

- The Linux recorder is built and runs end to end (portal or GNOME session, PipeWire, NVENC, Matroska with audio tracks), and the design is ready for native Linux without changes: real hardware switches on VA-API and, with `--dmabuf`, zero copy.
- **The plan's gate is not met yet, and WSL2 cannot meet it**: it needs Ubuntu 24.04 GNOME on a real GPU. Next, on a native machine (any spare PC or a USB boot of Ubuntu on REMORSE): `scripts/linux-test-desktop.sh` is not needed; log in to GNOME, run `camawesome-cli capture --gate --fps 60` then `--fps 120`, each with and without `--dmabuf`, on Intel or AMD for VA-API and on the RTX 4090 for NVENC. If GNOME stays under 60 fps there, the plan's fallback applies (60 fps on Wayland for release 1, KMS helper later).
- Open: the DMA-BUF import has only been written against the VA-API and PipeWire documentation (no run); NVIDIA needs a CUDA or EGL import to be zero copy; NVENC colour from CPU NV12 matches Windows (BT.709 limited) but has not been checked by eye. Device xruns are not reported per buffer on PipeWire, so `discontinuities` reads 0 on Linux.
- CI now installs the PipeWire, GLib and Wayland headers to build the Linux backend. The encoder (FFmpeg) is still not built in CI.
- Docs: `docs/dev/capture-linux.md`.
