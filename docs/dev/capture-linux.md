# Screen capture on Linux

How recording works on Linux, how to test it without a Linux desktop, and what the numbers mean. Why it is built this way: [decision 0011](../../2nd/decisions/0011%20Linux%20capture%20pipeline.md). The Windows side: [capture.md](capture.md). Audio tracks: [audio.md](audio.md).

## Pipeline

```
xdg-desktop-portal ScreenCast ─┐                       ┌─ DMA-BUF ─▶ VA-API import ─▶ VA video processor ─▶ NV12 ─▶ h264_vaapi
  (or GNOME's own ScreenCast)  ├─▶ PipeWire node ─▶ pw_stream ─┤                                                         ──▶ .mkv
                               │   (src/capture/src/linux)     └─ shared memory ─▶ upload + VPP, or swscale ─▶ NV12 ─▶ h264_vaapi / h264_nvenc / libx264
cursor metadata ───────────────┘ ─▶ <file>.input.jsonl (positions only)
PipeWire audio nodes (mics, sink monitors) ─▶ one track each, same file
```

- **Session.** `--session portal` (default) asks `org.freedesktop.portal.ScreenCast`, the only route a Flatpak can take and the one every Wayland desktop with a portal backend offers (GNOME, KDE, wlroots). The desktop shows its own picker. We ask for `persist_mode=2` and save the restore token in `~/.local/state/camawesome/`, so later runs skip the picker where the backend allows. `--session mutter` calls `org.gnome.Mutter.ScreenCast` directly: the same PipeWire stream with no dialog, for benches and headless GNOME only.
- **Frames.** A `pw_stream` per capture. We offer BGRx/BGRA/RGBx/RGBA at any size, `framerate 0/1` (frames come when the screen changes) and `maxFramerate` = `--fps`, so the rate stays adjustable up to 120 and beyond. With `--dmabuf` we also offer DMA-BUF (linear or implicit modifier) ahead of shared memory. Each callback takes the newest buffer and gives older ones straight back.
- **Timestamps.** The buffer's `spa_meta_header.pts`, which GNOME stamps with `CLOCK_MONOTONIC`, the same clock as audio and input. If a producer uses another clock (more than 1 s from now), arrival time is used instead.
- **Crop.** `spa_meta_videocrop` from the compositor, then `--region` (desktop coordinates), applied by the encoder.
- **Cursor.** Not drawn into the frames by default: portal cursor mode *metadata* where the backend offers it (GNOME, KDE), otherwise embedded. Positions from the metadata go to `<file>.input.jsonl`. Wayland gives applications no clicks; that needs the opt-in input helper the dev plan defers.
- **Displays.** `capture --list` reads `wl_output` (connector name, mode, refresh rate). The portal picks the screen itself, so `--display` only labels the run and names the connector for `--session mutter`. Window lists do not exist on Wayland: `--window 1` asks the portal for a window instead.

## Encoders (`src/media/src/linux/LinuxFfmpegEncoder.cpp`)

`--encoder auto` tries them in this order:

| Encoder | Input | When |
|---|---|---|
| `h264_vaapi` / `hevc_vaapi` | NV12 VA surface from the VA video processor (crop, scale, RGB to BT.709 NV12 in one GPU pass). DMA-BUF frames are imported with no copy; shared-memory frames are uploaded once. Without VPP, swscale converts on the CPU | Intel, AMD, and Mesa's d3d12 driver where WSL exposes `/dev/dri` |
| `h264_nvenc` / `hevc_nvenc` | NV12 from swscale (CPU) | NVIDIA: its Linux driver has no VA-API encode. Also the encoder that works inside WSL2 on REMORSE |
| `libx264` / `libopenh264` (`libx265` for HEVC) | NV12 from swscale | Nothing else opened. Marked "(software)" in the stats |

`--convert cpu` forces swscale on the VA-API path. Frames that arrive as shared memory are converted (or uploaded) inside the PipeWire callback, because PipeWire reuses the buffer as soon as the callback returns; the encoder itself runs on its own thread behind an 8-frame queue, like Windows.

FFmpeg comes from the distribution (6.1 on Ubuntu 24.04; `AudioTrack.cpp` handles both the 6.x and 7.1+ sample-format APIs).

## Audio (`src/capture/src/linux/PipeWireAudio.cpp`)

One `pw_stream` per device: `Audio/Source` nodes are microphones; `Audio/Sink` nodes are recorded through their monitor (`stream.capture.sink`) for system audio. `default-mic` and `default-system` follow PipeWire's default devices. Samples arrive as 32-bit float at the device's own rate and channel count. The capture time is the graph cycle's `CLOCK_MONOTONIC` start minus the stream's reported delay. `AudioSync` (drift and gap correction) is shared with Windows.

PipeWire already runs every device against one graph clock and resamples followers, so drift between devices on one machine is mostly absorbed before it reaches us. Device-level xruns are not reported per buffer, so `discontinuities` stays 0 on Linux; gaps still show up in the sync statistics.

## Testing without a Linux desktop (WSL2, CI, SSH)

```bash
bash scripts/setup-linux-capture.sh        # once: PipeWire, portals, gnome-shell, sway, VA-API tools, ffmpeg
cmake --preset linux-gcc-release -DCAMAWESOME_WITH_FFMPEG=ON && cmake --build --preset linux-gcc-release
scripts/linux-test-desktop.sh gnome --size 1920x1080 --refresh 120 -- \
    build/linux-gcc-release/src/cli/camawesome-cli capture --session mutter --fps 120 --seconds 30 --gate --out /tmp/a.mkv
```

`linux-test-desktop.sh` starts a private D-Bus session, PipeWire and WirePlumber (unless already running), and a headless compositor that renders into memory:

- `gnome`: `gnome-shell --headless` with a virtual monitor (`WxH@R` works on GNOME 46). Use `--session mutter`: GNOME's portal picker would wait for a click nobody can make.
- `sway`: wlroots' headless backend, with xdg-desktop-portal-wlr set to pick the output without asking, so the real portal path runs unattended. **On WSL2 this does not work yet**: with no GPU, sway renders with pixman and xdg-desktop-portal-wlr 0.7.1 fails with "unable to receive a valid format from wlr_screencopy". Expected to work on a machine with a render node.

The bench starts `ffplay` with FFmpeg's `testsrc2` as the test pattern (`--pattern`, implied by `--gate`), forced onto Wayland (`SDL_VIDEODRIVER=wayland`) so it lands on the captured desktop rather than WSLg.

Real microphone and speakers inside WSL2: WSLg exposes Windows' default devices as a PulseAudio server. PipeWire can tunnel to it:

```bash
pw-cli -m load-module libpipewire-module-pulse-tunnel '{ tunnel.mode = source pulse.server.address = "unix:/mnt/wslg/PulseServer" node.name = wslg-mic }' &
pw-cli -m load-module libpipewire-module-pulse-tunnel '{ tunnel.mode = sink pulse.server.address = "unix:/mnt/wslg/PulseServer" node.name = wslg-speakers }' &
```

## Limits of WSL2 numbers

- **The compositor renders in software.** WSL2 has no GPU path for gnome-shell (Mesa falls back to llvmpipe), so GNOME's own frame rate is the bottleneck: about 51 fps on a 60 Hz virtual monitor and 89 to 98 fps on a 120 Hz one, with 2 to 5 cores busy in gnome-shell. Our process is well under 1% of the machine. These numbers say nothing about GNOME on real hardware.
- **No VA-API.** The WSL2 kernel on REMORSE (6.6.87.2) has no `/dev/dri`, and Mesa's d3d12 VA driver fails to initialise through X11 or Wayland. The VA-API and DMA-BUF code compiles but has not run. NVENC works through WSL's `libnvidia-encode`.
- **No DMA-BUF.** Without a render node the compositor can only hand out shared memory, so every frame costs one CPU copy and conversion: about 3.5 ms per 1080p frame and 14 ms per 4K frame in one thread. 1080p120 fits; 4K above about 60 fps does not on this path.
- **No clicks, no real cursor.** Headless desktops have no pointer, so cursor metadata never moves.

## Code

| Path | What |
|---|---|
| `src/capture/src/linux/ScreenCastSession.cpp` | Portal and GNOME ScreenCast over D-Bus (GIO), restore tokens |
| `src/capture/src/linux/PipeWireCapture.cpp` | `ScreenCapture` on `pw_stream`, cursor metadata, `monotonicNowNs` |
| `src/capture/src/linux/PipeWireAudio.cpp` | Audio devices from the PipeWire registry, one stream each |
| `src/capture/src/linux/WaylandOutputs.cpp` | `listDisplays()` from `wl_output` |
| `src/media/src/linux/LinuxFfmpegEncoder.cpp` | VA-API (VPP, DMA-BUF import), NVENC, software |
| `scripts/setup-linux-capture.sh`, `scripts/linux-test-desktop.sh` | Test environment |
