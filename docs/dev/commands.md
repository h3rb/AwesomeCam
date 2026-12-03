# Commands

Everything that changes a project goes through `core::CommandBus` (`src/core/include/camawesome/core/CommandBus.hpp`). The UI, the CLI and (later) the agent socket and MCP server call the same commands by name with JSON params, so anything a person can do, an agent can do and undo. Why: [decision 0017](../../2nd/decisions/0017%20Command%20bus.md).

## Adding a command

```cpp
bus.add({"clip.rename", "Rename clip",
         Json::parse(R"({"type":"object","properties":{"index":{"type":"integer","minimum":0},
                         "name":{"type":"string"}},"required":["index","name"],"additionalProperties":false})")},
        [&model](const Json& p) {
            const auto i = p["index"].get<std::size_t>();
            const std::string before = model.clips[i], after = p["name"];
            model.clips[i] = after;
            CommandResult r;
            r.undo = [&model, i, before] { model.clips[i] = before; };
            r.redo = [&model, i, after] { model.clips[i] = after; };
            r.label = "Rename " + before; // "Undo Rename intro"
            return r;
        });
bus.execute("clip.rename", {{"index", 0}, {"name", "Opening"}});
```

- **Names** are lowercase `noun.verb`. The noun is the thing changed (`clip`, `track`, `callout`, `record`, `project`).
- **Params** are a JSON Schema object. The bus checks them and fills in defaults before your handler runs, so a handler can trust types and ranges. It still has to check things the schema can't express (does clip 4 exist?) and throw: any exception becomes a `failed` error carrying its message.
- **Undo** must restore exactly what the handler changed. Capture values, not pointers into state that later commands may move. Give a `redo` when running the handler again would not give the same result (anything that creates ids or reads the clock).
- **Queries** and irreversible actions set `undoable = false`.
- Several commands can make up one user action, such as a drag. Wrap them in `beginGroup(label)` / `endGroup()`.

## Errors

| Code | When |
|---|---|
| `unknown_command` | no command by that name |
| `invalid_params` | the params don't fit the schema; the message names the parameter |
| `failed` | the handler threw |
| `nothing_to_undo` / `nothing_to_redo` | the history is empty |

Tests: `tests/core/CommandBusTest.cpp`.
