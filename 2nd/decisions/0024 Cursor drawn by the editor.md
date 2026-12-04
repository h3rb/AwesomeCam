# 0024 Cursor drawn by the editor

- Status: Accepted
- Date: 2026-12-04

## Context

Recordings leave the cursor out of the video (`CaptureOptions::drawCursor` is off) and save its path and clicks in `<video>.input.jsonl`, so that the editor can draw it. Until now nothing did, so recordings showed no cursor at all. Cursor highlighting, smoothing and click effects are part of the educator milestone with callouts and zooms in the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg).

## Decision

- **The editor draws the cursor** of every video clip whose recording has an input log, on by default, as shapes through the shape renderer: a white arrow with a dark outline, and a ring that grows and fades for 0.5 s at each left click. Drawn under callouts and zoomed with the picture.
- **One path, two users**: `core::parseCursorPath`, `core::cursorAt` and `core::clickRingsAt` decide where it is, and `plugins::appendCursorShapes` how it looks. The preview and the export both call them, so they agree.
- **Settings are clip params** (`cursor`, `cursorScale`, `cursorSmooth`, `clickRings`) set by `clip.set-cursor`. Media clips now save params when they have any, so the settings survive a save, and a split keeps them on both halves.
- **Smoothing** averages the recorded position over a window around each frame (15 taps), which turns jitter and jumps into glides; 0.25 s from the app's Smooth box.
- **Placement** follows the clip's layer (`render::placeTrack`), so a picture-in-picture recording's cursor stays on its tile.

## Alternatives

- **Draw the cursor into the video while recording:** simplest, but then it can't be hidden, enlarged, smoothed or zoomed sharply, which are the reasons the recorder saves it as data.
- **A cursor plugin in QuickJS:** the input log can be long (thousands of events a minute); parsing and searching it in the sandbox every frame would cost far more than a binary search in C++.

## Limits

- One arrow shape, whatever the recorded cursor was (I-beam, hand, resize). The input log has no cursor shape yet.
- The arrow assumes the recording fills its layer the same way the captured area did (as auto zoom does).
- The preview parses each log once, on the UI thread; a very long log may pause the UI briefly the first time.
