# 0027 Transitions

- Status: Accepted
- Date: 2026-12-04

## Context

The README promises "cool transitions" in a linear editor. A video clip that cuts straight to the next one is all the timeline had. Transitions need a place in the project, one look in the preview and the export, and no change to how clips are placed: clips on a track never overlap, and edits such as move, trim and split must keep working unchanged.

## Decision

- **A transition belongs to a video clip's start**, kept in its params as `transition: {type, duration}` and set with `clip.set-transition` (`none` removes it). Types: dissolve, fade through black, slide in, push and zoom. They are built from what the compositor already does: opacity, position and scale per layer.
- **It plays over the start of the clip.** When the clip touches the one before it on the same track, that clip keeps showing past its end for the transition's length and the two blend. It goes further into its file, or holds its last frame where the file ends. When nothing touches, the clip comes in over what is below it (black on the first track). The timeline's length and every clip's place stay the same.
- **Worked out from the project each time** (`core::clipTransitions`), so moving clips apart or together needs no bookkeeping. A split keeps the transition on the left half.
- **One set of looks** (`core::transitionLook`, `core::clipLookAt`) used by the preview and the export, so they match.

## Alternatives

- **Transitions centred on the cut (half before, half after),** as some editors do. That needs both clips to have media past their edges, or the timeline to change around the cut. Putting the transition at the incoming clip's start keeps the timeline as it is.
- **Transition objects on their own track:** more to keep in step when clips move. A property of the clip moves with it.
- **Plugin transitions:** a good later step for custom looks. The built-in ones need no sandbox round trip per frame.

## Limits

- No wipes or other masked transitions yet: the compositor has no masks.
- The outgoing clip's sound is not extended. Only the picture plays on.

## Update: transitions out (2026-12-05)

- A clip can also have a transition at its end (`clip.set-transition` with `at: "end"`, kept as `transitionOut`). It plays over the clip's last `duration`: its way in, played backwards, and leaving to the left where the way in comes from the right. That is how the last clip fades to black.
- A touching next clip's transition in replaces it, so a cut never has two transitions.
- With nothing on the other side, "fade through black" runs as a plain fade over its whole length, so it doesn't sit on black for half the time. The toolbar still shows the type that was set.
- A split keeps the way in on the left half and the way out on the right half.
