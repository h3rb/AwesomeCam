# Recorder

The app's Record tab: what a person uses to make a recording, and the code behind it. The pipeline underneath is the one `camawesome-cli capture` measures ([capture.md](capture.md), [audio.md](audio.md)). Why it is built this way: [decision 0016](../../2nd/decisions/0016%20Recorder%20session%20and%20window.md).

## Using it

1. Pick the screen: a display, a window, or none (audio and webcam only), and the frame rate (30, 60 or 120).
2. Tick the microphones to record. Each goes on its own track, named after the device. The default microphone starts ticked.
3. Optionally record what the speakers play (its own track) and a webcam (its own video track).
4. Record (or Ctrl+Shift+R), then Stop. Files go to `Videos/CamAwesome` by default, named `Recording <date> <time>.mkv`; the folder is remembered. MKV keeps track names and survives crashes best; MP4 is offered for players that need it.
5. "Open in preview" loads the recording in the Preview tab.

While recording, each track shows frames written and dropped, or how loud it has been. If the app or the computer stops mid-recording, the next start shows a banner: the file plays already, and Repair gives it its length and seek index (the cut-off original is kept as `<name>.cut-off.mkv`).

## Code

| Path | What |
|---|---|
| `src/recorder/` | `recorder::Session`: one recording (screen, webcam, microphones, system audio, cursor data) on `capture` and `media`. `findUnfinished()`, `recoverUnfinished()`. Qt-free |
| `src/app/RecorderController.*` | The Record tab's model: device lists, start/stop, live track status, unfinished recordings |
| `src/app/qml/RecorderPage.qml` | The Record tab |

- **Unfinished marker:** `Session::start()` writes `<file>.recording` before the first byte of the recording and `stop()` removes it. A marker left behind means the writer never closed the file. A marker whose file does not exist is removed when found.
- **Cursor data:** `<file>.input.jsonl`, the same format as `camawesome-cli capture --input`, written at stop (a crash loses it; the video is what matters).
- `Session` and `camawesome-cli capture` set up the same pipeline separately: the CLI adds pacing statistics, CPU and GPU meters and pass gates that the app does not need. Changes to how tracks are created belong in both until the CLI is moved onto `Session`.

## Smoke test

```powershell
build\windows-msvc-release\camawesome.exe --record 6 --grab rec.png
```

Records the main display and the default microphone for 6 s through the Record tab, saves a screenshot of the window halfway, prints the file and each track's frames, and exits. It records the real screen: delete the file afterwards.
