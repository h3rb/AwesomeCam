# 0021 Callouts as plugin clips

- Status: Accepted
- Date: 2026-12-04

## Context

Callouts (speech bubbles with arrows) are the first annotation educators need. The plugin sandbox already draws them ([[decisions/0013 Plugin sandbox|0013]]), but only in the preview bench. They need to be on the timeline, editable, undoable, saved, and drawn in both the preview and the export ([[decisions/0020 Export pipeline|0020]]).

## Decision

- **A callout is a clip.** `core::Clip` gains `plugin` and `params`. A plugin clip has no media; its `in` is the animation time at its start.
- **It lives on an `overlay` track**, drawn above all video tracks. `place()` refuses a callout on a media track and media on an overlay track.
- **The existing clip commands work on callouts as they are** (move, trim, split, delete, undo, the journal, the agent socket and MCP). Two new commands: `callout.add` (it picks the lowest overlay track with room, so callouts at the same time stack) and `callout.set` (it merges params).
- **One renderer path:** the preview and the export both instantiate the plugin per clip and call `render(instance, t - start + in)`. Plugins have no "remove instance", so the preview reloads the plugin whenever the set of callouts changes; that takes milliseconds.

## Alternatives

- **A separate list of annotations beside the tracks:** every clip command (move, trim, split, delete) would need a twin, and so would agents.
- **Burning callouts into a video layer at edit time:** loses editability.

## Limits

- Callouts are placed with two handles on the preview (box and arrow tip) and their text in the toolbar. Colour and size are set by command or agent only.
- Only the built-in `callout` plugin is offered in the UI.
