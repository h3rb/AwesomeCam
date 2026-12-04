# 0023 Zoom clips

- Status: Accepted
- Date: 2026-12-04

## Context

Zoom-and-pan is the next milestone feature after callouts in the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg) ("callouts and auto-zoom" for educators). A recording at 1440p or 4K shows a small click target as a few pixels in a 1080p export. Recordings already save cursor and click positions next to the video (`.input.jsonl`), so zooms can later be placed from clicks automatically.

## Decision

- **A zoom is a clip** on one track of kind `zoom`, with `plugin: "zoom"` and params `scale` (1 to 8), `x`, `y` (the point zoomed on, in 1920x1080 canvas units, like callouts) and `ease` (seconds spent zooming in and out). Being a clip, it moves, trims, splits, deletes and undoes like any other with no new code; `zoom.add` and `zoom.set` set its params.
- **Zooms never overlap**, so there is one zoom track, made on first use and kept on top.
- **One function decides the view**: `core::zoomViewAt()` (smoothstep ease, view kept inside the canvas). The preview and the export both map layer rectangles and the callout canvas through it, so they always agree, and callouts zoom with the picture (an arrow stays on its target).
- **The preview clips to its letterbox** with a scissor in the compositor and shape renderer, so a zoomed picture never spills into the bars.
- **Editing**: a selected zoom shows the whole picture with its frame drawn over it; drag the frame to aim, set the scale on the toolbar.

- **Auto zoom** (`core::planZooms`) reads the clicks a recording saved and adds ordinary zoom clips, so every automatic zoom can be moved, retimed, aimed or deleted by hand. Only left clicks count; a click group must fit in one view at the chosen scale, else it splits.

## Alternatives

- **Keyframed transforms on each clip:** more general (the plan's graph editor), but a zoom of the whole picture is what screen recordings need first, and it would put the same zoom on every track by hand.
- **A camera plugin in QuickJS:** plugins draw shapes; moving the video is the compositor's job, and running the camera through the sandbox would add latency to every frame for no gain.

## Limits

- Two zooms that touch (the second starts where the first ends, within 1 ms) pan straight from one to the other over the second one's ease; zooms with any gap between them zoom out and back in.
- Auto zoom assumes the recording fills the canvas (track 0); a picture-in-picture recording's clicks would aim at the wrong place.
- Zoomed text in callouts is scaled up from its rasterised size, so it can look soft at high scales.
