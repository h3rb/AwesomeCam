# 0028 Export framing and the look

Date: 2026-12-05. Status: accepted.

## Context

Release 1 needs exports for phones and feeds (9:16, 1:1) and the polished "recording on a background" look. The timeline is one 16:9 canvas (1920 x 1080), which the preview, the export, every plugin and the zoom track all assume.

## Decision

- **Framing.** The canvas stays 16:9. An export of another shape places it in the frame with `render::stageRect`: `fit` (all of it, with bars; nothing spills into the bars) or `fill` (cover the frame, keep a focus point in view). Everything drawn on the canvas moves with it. Captions get their own place, larger in a tall frame. No per-shape editing: what you edit at 16:9 is what each shape shows.
- **The look** is one setting for the whole project (`project.set-look`): padding, corner radius, shadow and a background (gradient presets or a colour). The picture, with everything on the canvas, is drawn inside the inset; the background and shadow are shapes drawn before the compositor; corners are rounded in the compositor's layer shader. One look per project, not per clip, so a video looks consistent and the setting stays simple.

## Consequences

- A vertical crop of a wide recording can cut off what matters; `focusX`/`focusY` move the crop, and a cropped preview in the editor is a later step.
- Per-clip looks, image backgrounds and blur would extend the same Look struct.
