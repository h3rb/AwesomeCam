# 0015 Webcam capture on Windows

- Status: Accepted
- Date: 2026-12-03

## Context

The recorder 0.1 (M2 in the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg)) records a webcam beside the screen. The editor needs it as its own track (picture-in-picture, crop, background removal later), timed against the screen and microphones on one clock ([[decisions/0009 Windows capture and encode pipeline|0009]], [[decisions/0010 Audio capture and drift correction|0010]]).

## Decision

- **Media Foundation source reader** (`capture::CameraCapture`, `src/capture/src/win/MfCamera.cpp`). With advanced video processing on, the reader decodes MJPG and converts YUY2 or NV12 to 32-bit RGB, so one code path handles every camera, including virtual ones. The closest mode to the wanted size, then rate, is picked (default 1920×1080 at 30 fps).
- **Frames are copied into a BGRA texture on the camera's own D3D11 device**, and a second hardware encoder (the same `D3D11FfmpegEncoder` as the screen) writes them to **their own video track**, titled with the camera's name. Its own device keeps the camera and screen threads off each other's immediate context. The copy is about 250 MB/s at 1080p30, small next to the screen path. Zero-copy (the reader's D3D11 mode) can come later if a profile shows the need.
- **Frame times:** the driver's capture time (`MFSampleExtension_DeviceReferenceSystemTime`) when present, else the reader's sample time, else arrival time. Both of the first two are QPC in 100 ns, the capture clock. A value is used only if it falls within a second before the frame's arrival.
- `camawesome-cli capture --webcam NAME [--webcam-size WxH] [--webcam-fps N]`; `--list` lists cameras. Linux has no camera backend yet (V4L2 or the camera portal, with M3).

## Measurements (REMORSE, `capture --no-video --webcam X --seconds 3`, NVENC)

| Camera | Mode chosen | Rate kept | Clock | Capture to arrival |
|---|---|---|---|---|
| Logitech C922 | 1920×1080 at 30 | 30.00 fps | sample time | 31 ms |
| Logitech C922 | 1280×720 at 60 (`--webcam-size 1280x720 --webcam-fps 60`) | 60.00 fps | sample time | 2 ms |
| Logitech BRIO 300 | 1920×1080 at 30 | 30.00 fps | sample time | 56 ms |
| HDA Webcam USB | 1920×1080 at 30 | 30.00 fps | sample time | 90 ms; first frame after 1.1 s |
| Animaze Virtual Camera | 1280×720 RGB24 at 30 | 30.02 fps | arrival | – |

- None of these cameras sends the driver's capture time; all real ones give a sample time on the capture clock. Using arrival time instead would put the camera 30 to 90 ms late against the screen and the microphones.
- A 60 s recording of display 1 at 60 fps with the BRIO and a microphone: 1795 camera frames (30.0 fps), none dropped, recorder CPU 0.6% of the machine.
- Not measured: the camera's true end-to-end latency (light to sample time). Checking it needs a clap or a flash seen by the camera and heard by a microphone, which needs a person.
