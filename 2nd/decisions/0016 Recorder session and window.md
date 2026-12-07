# 0016 Recorder session and window

- Status: Accepted
- Date: 2026-12-03

## Context

The recorder 0.1 (M2 in the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg)) is the first public release: a person picks a screen, window or region, microphones and a webcam, and records. Until now only `awesomecam-cli capture` drove the pipeline, with its measurements and gates mixed into one function.

## Decision

- **`recorder::Session`** (`src/recorder`, Qt-free) owns one recording: screen capture with frame pacing, webcam, microphones and system audio, cursor data, one file. The app uses it; a future agent socket and the CLI can too.
- **The CLI keeps its own pipeline for now.** Its capture command measures pacing, CPU, GPU and sync and applies pass gates; moving it onto `Session` risks the spike 2 and 3 numbers for no user gain. Track setup is duplicated until it moves.
- **Unfinished-recording marker:** `<file>.recording`, written before recording starts and removed when the file is closed. The app looks for markers in its output folder and offers to repair (decision [[decisions/0014 Crash-safe recordings|0014]]). A marker is cheaper and surer than opening every file to look for a missing duration.
- **App layout:** two tabs, Record and Preview. Record is the default unless files are given on the command line. Fusion style with a dark palette, so the look is the same on Windows and Linux.
- **Defaults:** `Videos/AwesomeCam`, `Recording <date> <time>.mkv`, 60 fps, the default microphone ticked. Hotkey Ctrl+Shift+R, global on Windows (`RegisterHotKey`; if another program holds it, only while the window has focus). Linux needs the GlobalShortcuts portal (later).
- `awesomecam --record SECONDS [--grab FILE]` drives the Record tab for smoke tests.

## Checked

- `--record 6` on REMORSE: display 2 (3840×2160, main) at 60 fps and the UMC204HD input, 354 frames and 605 audio packets, nothing dropped.
- Killing the app mid-recording leaves the marker; the next start shows the repair banner. `tests/media/RepairTest.cpp` covers finding and repairing (FFmpeg builds).

## Region picker (added later)

A frameless, always-on-top overlay window per display (`RegionPicker.qml`), not a capture-and-crop of a screenshot: it is simple, follows the display's scaling, and the result goes straight into `SessionOptions::region`. Picking one display at a time keeps the region inside one capture source; a region spanning displays is out of scope for 0.1.

## Not done yet (for 0.1)

- (Countdown, minimizing while recording and the tray icon: done. The tray needs `QApplication` and Qt Widgets, about 6 MB more in the package, because the tray menu is a widget on Windows and Linux.)
- ~~Moving `stop()` off the GUI thread~~: done; `RecorderController::stop()` drains on a worker thread and shows "Saving…".
