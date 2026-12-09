# 0032 Sidebar and modifiers

Date: 2026-12-08. Status: accepted.

## Context

The owner asked for a right sidebar with Media and Modifiers, drag-and-drop to the timeline and the picture, a composite divider, a long list of transitions, a Decolor filter with a VHS setting, templates, entrance and exit animations, and spinning 3D models.

## Decision

- **Drags try the real thing.** A drag over the picture runs the drop as commands inside one undo group and undoes that group when the pointer leaves. The preview and the timeline show exactly what letting go will do, with no second preview path to keep in step. Over the sidebar, letting go is a no-op and the ghost shows a "no" ring. Over the timeline, the strip says where a new track will go before the release.
- **Staging is not placing.** Files dropped on Media are listed (`mediaFiles`) but go on no track until dragged. Fonts, captions and 3D models are media kinds of their own.
- **One composite divider a project**, as a track of kind `composite`. Only filter tracks may follow it; they act on the composited frame. This reuses filter clips for whole-picture fades instead of adding a second compositing pass.
- **Transitions are data.** Each catalog entry is a clip transition (`dissolve`, `fade`, `slide`, `push`, `zoom`) plus an optional shader effect over the change as a frame-scope filter clip. Users add their own as `.json` files with ShaderToy-style code and a small helper prelude. Entrances and exits are catalog entries too.
- **Templates are annotations.** A template is an overlay clip with a `template` annotation holding its places; fitting it writes ordinary crop, keyframe, shape and border settings on the clips. Nothing in the renderer knows about templates, so a project with one still opens and exports if the template feature changes.
- **Models are overlay plugin clips** with spin, tilt, size, colour and an optional move.

## Consequences

- Templates assume 16:9 sources (others are cropped to fit).
- Adding a track shifts the corner tiles of the tracks after it, so a drop's final place can differ slightly from where it was tried while the timeline grows.
