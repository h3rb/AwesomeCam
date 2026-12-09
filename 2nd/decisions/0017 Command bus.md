# 0017 Command bus

- Status: Accepted
- Date: 2026-12-03

## Context

The editor (M4 in the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg)) needs one way to change a project that the UI, the CLI, the agent socket and the MCP server all share. If those paths differ, agents can't do or undo what a person does, and Claude can't test the editor without clicking through it.

## Decision

- **`core::CommandBus`** (Qt-free, in `src/core`): commands are registered by name (`noun.verb`, lowercase, for example `clip.trim`), with a one-line summary and a JSON Schema for their params. Callers run them by name with JSON params and get JSON back.
- **The bus checks params before a handler runs.** It supports a small subset of JSON Schema: type, properties, required, `additionalProperties: false`, items, enum, minimum, maximum, minLength and default. Defaults are filled in. A refusal names the parameter and the problem (`params.at: must be at least 0`).
- **Errors carry codes** that map onto JSON-RPC: `unknown_command`, `invalid_params`, `failed`, `nothing_to_undo` and `nothing_to_redo`.
- **Undo:** a handler returns its result plus an undo function, and optionally a redo; without one, redo runs the handler again with the same params. `beginGroup`/`endGroup` make several commands one step (a drag, a multi-paste). Commands marked `undoable: false` (queries, `record.start`) leave no history. A new change clears redo.
- **`describe()`** lists every command with its schema, ready for `--help`, the socket's discovery call and MCP's tool list.
- **One observer** sees every execute, undo and redo with the command's name and params. This is the hook for the autosave journal and dirty flags.
- **JSON library:** nlohmann/json 3.12 (MIT, header-only), fetched by CMake like Catch2. A system package is used when present.
- **Threading:** one thread. The app calls the bus on the GUI thread, and the socket will marshal onto it.

## Alternatives

- **QUndoStack:** this ties `core` to Qt, which would leave the CLI and tests needing Qt, and it has no schema or names for agents.
- **A full JSON Schema validator** (json-schema-validator): another dependency, much larger than the handful of keywords commands need. If params grow complex, it can replace `validate()` without changing callers.
- **Typed C++ command classes with no JSON:** the UI would gain little, and every external caller would need a translation layer.

## Not done yet

- `record.start`/`record.stop` will wrap `recorder::Session`; the app's timeline UI does not use the model yet.
- The autosave journal, the agent socket and the MCP adapter (M4/M8).

## Timeline model (added)

`core::Project` (media, tracks, clips) with the first commands: `media.add`, `track.add`, `clip.add`/`move`/`trim`/`split`/`delete` and `project.get`. Params are in seconds and the model is in microseconds. Ids are deterministic, so redo reproduces them. Undo restores a snapshot of the project (simple and always correct; per-command inverses can come later if large projects need them). The save format is `canawesome-project/0` JSON. Core probes no media, so the caller supplies durations.
