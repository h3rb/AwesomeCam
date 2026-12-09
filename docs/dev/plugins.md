# Plugins

How effects such as callouts are written in JavaScript, how the host keeps them in a sandbox, and how they reach the screen. Why it is built this way: [decision 0013](../../2nd/decisions/0013%20Plugin%20sandbox.md).

## What a plugin is

A folder with two files:

```
plugins/callout/
  manifest.json   name, version, declared parameters, permissions (must be empty for now)
  main.js         defines render(time, params) and returns shapes
```

```json
{
  "name": "Callout",
  "version": "0.1.0",
  "api": 1,
  "permissions": [],
  "params": {
    "text": { "type": "string", "default": "Click here" },
    "x": { "type": "number", "default": 760 }
  }
}
```

```js
function render(time, p) {
  if (time < 0) return [];
  return [
    { type: "rect", x: p.x - 100, y: p.y - 30, w: 200, h: 60, radius: 14, fill: "#ffcc33", stroke: "#1b1b1f", strokeWidth: 3 },
    { type: "text", x: p.x, y: p.y + 12, text: p.text, size: 36, fill: "#1b1b1f", align: "center", bold: true },
  ];
}
```

- `time` is seconds since the clip started on the timeline (negative before it starts). `params` is the instance's parameters merged over the manifest's defaults, frozen.
- Coordinates are canvas pixels on a 1920 × 1080 canvas, whatever the output size.
- Shapes: `rect` (`x y w h`, optional `radius`), `ellipse` (`x y w h`), `line` (`x y x2 y2`, `strokeWidth`), `triangle` (`x y x2 y2 x3 y3`), `text` (`x`, baseline `y`, `text`, `size`, `align` left/center/right, `bold`). Every shape takes `fill`, `stroke`, `strokeWidth`, `opacity` and `rotation` (degrees, about the shape's centre). Colours are `#rgb`, `#rrggbb` or `#rrggbbaa`.
- A call that throws, runs past its time budget, or returns anything but an array of known shapes fails on its own: the host logs it, draws nothing for that instance on that frame and carries on.

The built-in plugins live in `src/plugins/builtin/` and are copied to `plugins/` next to the app at build and install time.

## Adding your own

In the app: **Plugins ▾ › Add or remove plugins…**. A plugin can come from:

- **a .zip file** holding the plugin folder, or `manifest.json` and `main.js` at its top;
- **a folder** holding `manifest.json` and `main.js`;
- **a GitHub link**: `owner/repo`, the repository's link, or the link of the plugin's folder in it (`https://github.com/owner/repo/tree/main/plugins/glow`). The app downloads the repository's archive (public repositories, 50 MB at most) and takes the plugin from it.

When a zip or repository holds more than one plugin, link to (or, for a zip, name with `inside`) the folder of the one you want.

Whatever the source, the plugin is loaded once in the sandbox and shown before anything is copied: its name, version, description and settings, and whether it replaces one you added before. **Install** then copies `manifest.json` and `main.js`, and nothing else, into `plugins/<name>` in the app's data folder (`%APPDATA%\AwesomeCam\plugins`, or `data\plugins` in the portable app). The name is the plugin's folder name (for a GitHub plugin at the repository's top, the repository's name; for a zip with the plugin files at its top, the zip's name). A plugin cannot take a built-in plugin's name. **Remove** deletes it again; clips that use it stay in the project and draw nothing until it is back.

The same steps are commands (`plugins.inspect`, `plugins.install`, `plugins.remove`, `plugins.fetch`; see [commands](commands.md)), so the CLI and agents can add plugins too. The code: `src/app/PluginStore.cpp` (commands, download) and `src/app/PluginPackage.cpp` (links and zips, tested in `tests/app/PluginPackageTest.cpp`).

Publishing a plugin: put its folder in a public GitHub repository, one folder per plugin, and share the folder's link.

## Plugin API 1 (frozen)

`"api"` in the manifest names the plugin API the plugin was written for. Leaving it out means 1. The host runs `plugins::kPluginApi` (1 in Release 1) and refuses a plugin that asks for a newer API, with a message telling the user to update AwesomeCam.

API 1 is frozen as of Release 1. It covers:

- **Files:** a folder holding `manifest.json` and `main.js`. Nothing else in the folder is read; installing a plugin copies only those two files.
- **Manifest keys:** `name` (required), `version`, `api`, `description`, `permissions` (must be empty), and `params` (each a bare default or `{ "type", "default", "description" }`).
- **The call:** a global `function render(time, params)`, plain script, returning an array of shapes. `time` and `params` are as described above.
- **Shapes and their fields:** exactly the list above, on the 1920 × 1080 canvas.
- **Limits:** the sandbox table below. Limits may be raised later but are not lowered within API 1.

What later versions may do without raising the API: add shape types, add optional shape fields and manifest keys (an API 1 host ignores fields it does not know), and add host behaviour that a plugin has to opt into. Anything that would change what an existing API 1 plugin draws, or stop it loading, needs API 2, and a host that runs API 2 keeps running API 1 plugins.

## The sandbox

`plugins::Plugin` (`src/plugins/src/Plugin.cpp`) runs each plugin in its own QuickJS-ng runtime.

| Limit | Default | Where |
|---|---|---|
| JavaScript heap | 32 MB | `PluginLimits::memoryBytes` (`JS_SetMemoryLimit`) |
| JavaScript stack | 256 KB | `PluginLimits::stackBytes` |
| Time per `render()` call | 8 ms (one frame at 120 Hz) | `PluginLimits::callBudgetMs`, enforced by the interrupt handler |
| Shapes per call | 2000 | `kMaxShapes` |

- **Nothing outside the runtime is reachable.** The context is created without QuickJS's `std`/`os` modules (`QJS_BUILD_LIBC OFF`), there is no module loader (so `import` fails), and no `print`, timers, `fetch` or `require`. The host reads `manifest.json` and `main.js`; the plugin never can. `tests/plugins/PluginTest.cpp` checks each of these.
- **Permissions are refused.** A manifest that asks for any permission does not load. When permissions arrive (files, network), each one will be granted by the user and exposed as a narrow host function.
- **A runtime belongs to one thread.** QuickJS measures stack depth against the thread that created it, so the preview creates and calls its plugins on the render thread only, inside `synchronize()`, while the GUI thread waits.

## Drawing

`render::ShapeRenderer` (`src/render/src/ShapeRenderer.cpp`) draws the shapes after the video layers, in the same render pass.

- Rectangles, ellipses, lines and triangles are one instanced quad each, filled by a signed-distance function in `shaders/shape.frag`, so edges and strokes stay sharp and anti-aliased at any output size. Consecutive non-text shapes go out in one draw call.
- Text is laid out by Qt (`QPainter`) once per string, size step and colour, cached as a texture, and drawn as a quad. Unused text is dropped after 180 frames.

## Running it

```powershell
build\windows-msvc-release\awesomecam.exe --callouts 50 a.mp4 b.mp4
build\windows-msvc-release\awesomecam.exe --callouts 50 --bench 20 --size 1920x1080 a.mp4 b.mp4 c.mp4 d.mp4
build\windows-msvc-release\awesomecam.exe --callouts 50 --grab shot.png --at 4 a.mp4
```

`--callouts N` scatters N instances of the built-in Callout over the canvas (seeded, so every run draws the same scene). `--bench` adds a `plugins` line with script time per frame, shape and draw-call counts and failed calls; any failed call fails the gate. `--grab` saves the window at a timeline position and exits.

## Shader extensions

Filters can be extended without JavaScript: a GLSL fragment shader in ShaderToy's form becomes a filter (the `shader` filter type, `core/Filters.hpp`).

- **Where they come from:** the built-in examples (`src/app/UserShaders.cpp`), the user's presets in the data folder's `shaders/` (saved from the code editor), and any `*.glsl` in a folder under `plugins/`, next to the app or in the user's plugins folder. A first line `// name: ...` names one; otherwise its file name does.
- **What the shader sees:** `mainImage(out vec4 fragColor, in vec2 fragCoord)`, with `fragCoord` in pixels from the frame's bottom left; `iResolution`, `iTime` (seconds into the clip), `iFrame`, `iParams` (Settings 1 to 4), `iColor` (the Colour setting), each named in the inspector by a comment line such as `// p1: Wave count` (`p1` to `p4`, `color`, `image`); `texture(iChannel0, uv)` reads the picture under the filter and `texture(iChannel1, uv)` the chosen Picture (a still, an animated GIF or a video, which plays from the start of the clip and holds its last frame), both with uv from the bottom left, the right way up on every graphics API. The output is straight (not premultiplied) colour; the host applies the filter's Strength and passes what lies off the frame through.
- **Faces:** `hasFace(i)`, `faceEyes(i)` (both eyes as `xy` and `zw`) and `faceMouth(i)` (the mouth's corners), for `i` 0 to 7 (`FACES` is 8), in the same uv as `fragCoord / iResolution.xy`: the two most prominent faces that `faces.find` found in the video under the filter. The built-in face effects (`core::kFaceBlurShader` and the others) are written with them.
- **How it runs:** `render::Effects` wraps the code (`wrapUserShader`) and compiles it on the render thread with Qt Shader Tools' `QShaderBaker` (glslang and SPIRV-Cross, LGPL/GPL like the rest of Qt) for the backend in use: HLSL 5 on Direct3D, SPIR-V on Vulkan, GLSL on OpenGL, MSL on Metal. Each compiled shader is cached by its code. Code that does not compile leaves the picture as it was; `render::checkUserShader` gives the editor the compiler's messages.
- **The project keeps the code**, not the preset's path, so a project opens the same on a machine without the preset.
- **The Picture heightmap and Depth of field (depth map) filters** are the same path with built-in code (`core::kHeightmapShader`, `core::kDepthBlurShader`).

## Spike 5 result

On REMORSE (60 Hz, Direct3D 11), with four 1080p60 tracks playing underneath: 50 callouts (250 shapes) cost 0.42 ms of script per frame (max 2.3 ms), draw in 100 draw calls, and playback stays at 59.9 fps with no track behind. Details in [decision 0013](../../2nd/decisions/0013%20Plugin%20sandbox.md).
