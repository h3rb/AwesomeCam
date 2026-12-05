# 0030 Keyframes

Date: 2026-12-05. Status: accepted.

## Context

Release 1 lists keyframes: moving a picture-in-picture, sliding a webcam aside, a slow push in. Until now a clip's place came only from its track (track 0 full frame, the others fixed corner tiles), so nothing on the timeline could move over time except zooms and transitions.

## Decision

- A video clip can carry keyframes in its params: `[{at, x, y, scale, opacity, rotation}]`. `x`, `y` move the centre in canvas pixels from where the track puts it; `scale` is about the centre; `opacity` multiplies the layer's own; `rotation` adds degrees.
- **Timed in the clip's file**, not the timeline. A trim, split, cut or move then needs no special handling: each keyframe stays on the frame it was set on, and both halves of a split keep every keyframe, so the motion runs on across the cut.
- Between keyframes the values ease in and out (smoothstep); before the first and after the last they hold. One easing for everything keeps the toolbar simple; per-keyframe easing can come later as an optional field.
- Motion is applied before the transition, so a clip that slides in keeps its own motion. The recorded cursor follows the same motion (without rotation).
- Editing is by value at the playhead: changing a value sets a keyframe there. Commands: `clip.set-keyframe`, `clip.delete-keyframe`.

## Consequences

- No drag handle on the preview yet; X and Y are typed or stepped. A handle like the zoom frame's is the natural next step.
- Plugin clips (callouts, annotations) are not keyframed; they animate in their own scripts.
