# 0029 Plugin API 1

Date: 2026-12-05. Status: accepted.

## Context

Release 1 lets people install their own plugins. Once plugins exist outside this repository, a change to what the host gives a plugin can break someone else's work, so the contract needs a version and a promise.

## Decision

- The manifest names the plugin API it was written for in `"api"`. Leaving it out means 1, so plugins written before this record keep loading.
- The host runs `plugins::kPluginApi`, which is 1 for Release 1, and refuses a plugin that asks for a newer API with a message to update CamAwesome.
- API 1 is frozen: the files, manifest keys, `render(time, params)`, the shape list and the sandbox limits as `docs/dev/plugins.md` lists them on 2026-12-05.
- Additive changes (new shape types, new optional fields and keys) stay in API 1. A change that would alter what an existing plugin draws, or stop it loading, raises the API, and the new host keeps running API 1 plugins.

## Consequences

- An API 1 plugin that uses a shape type added later fails on an older host with "unknown shape type". That is acceptable: the failure is per call and says why.
- Permissions are still refused. Granting one will add host functions, which is additive.
