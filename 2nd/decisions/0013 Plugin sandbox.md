# 0013 Plugin sandbox

- Status: Accepted (spike 5 gate passes)
- Date: 2026-12-03

## Context

Spike 5 of the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg): a callout written in JavaScript, run in QuickJS-ng, drawn by the compositor. Gate: 50 animated callouts on screen at 60 fps, and a plugin cannot read a file. If it fails, switch the plugin runtime to WebAssembly. The plan's plugin model: a folder with a manifest (name, version, declared permissions) and JavaScript that returns vector shapes and text for a given time; first-party callouts, arrows, blur and step numbers use the same API ([[decisions/0004 Qt 6 Quick and C++20 stack|0004]]).

## Decision

- **Runtime: QuickJS-ng v0.18.0**, fetched by CMake (`src/plugins`), built without its `std`/`os` library. One runtime and context per plugin, with a 32 MB heap limit, a 256 KB stack limit and an 8 ms budget per `render()` call enforced by the interrupt handler. Each instance's parameters are merged over the manifest's defaults by a host function the plugin cannot see, and frozen.
- **The plugin API is pure:** `render(time, params)` returns an array of shapes (`rect`, `ellipse`, `line`, `triangle`, `text`) in 1920 × 1080 canvas pixels. No globals reach outside the runtime (no file, network, module loader, timers or `print`). A manifest that declares any permission is refused until permission prompts exist. A failed call (exception, budget, bad value, over 2000 shapes) draws nothing for that instance and leaves the app running.
- **Plugins run on the render thread**, inside `synchronize()` while the GUI thread waits, at the exact time of the frame being drawn. QuickJS checks stack depth against the thread that created the runtime, so a runtime is created and used on one thread only.
- **Drawing: `render::ShapeRenderer` on QRhi**, after the video layers in the same pass. Shapes are instanced quads filled by signed-distance functions (sharp, anti-aliased, any scale); consecutive shapes share one draw call. Text is laid out by Qt once per string, size step and colour and cached as a texture.
- WebAssembly stays the fallback; nothing here needed it.

## Measurements (REMORSE, RTX 4090, 60 Hz monitor, Direct3D 11, 1920×1080 window area at 125%; four 1080p60 H.264 tracks underneath, 20 s playback)

| Callouts | Shapes | Script per frame (mean / max) | Draw calls | Playback | Gate |
|---|---|---|---|---|---|
| 50 | 250 | 0.42 / 2.31 ms | 100 | 59.90 fps, 0% behind, 99.4% of frames shown once | **Pass** |

- The sandbox tests (`tests/plugins/PluginTest.cpp`): the only globals are the language's own; `import()` and static imports fail; a manifest with permissions is refused; an endless loop stops at the budget (20 ms test budget, returns in well under a second) and the plugin keeps working; a plugin that allocates without end stops at its heap limit; bad return values fail the call with a reason.
- Scrubbing is unchanged with the callouts on (exact frame p95 98 ms).
- Text breaks a batch, so each callout costs two draw calls. Sorting text after shapes within a plugin's output would bring 50 callouts to two calls if draw calls ever matter; at this count they do not.
- Open: the budget is per call, so 50 instances of a slow plugin could take 50 × 8 ms in one frame. A per-frame budget across instances belongs with the plugin host in M5.
