# 0019 Agent socket

- Status: Accepted
- Date: 2026-12-04

## Context

Every edit and recording control already goes through the command bus as a named command with a JSON Schema ([[decisions/0017 Command bus|0017]]). The goal is that an AI agent or a script can edit a project in a running app, with the person watching and able to undo, and without screen scraping.

## Decision

- **JSON-RPC 2.0 over a local socket, one request per line.** `core::rpc` maps a request onto `CommandBus::execute`, `undo` and `redo`, and maps bus errors onto JSON-RPC codes, with the bus's own code in `error.data.code`. `commands.list` returns every command's schema, so an agent can discover what it may do.
- **The app's `QLocalServer`**: a named pipe on Windows, a Unix socket on Linux, named `awesomecam-agent`, with `UserAccessOption` so only the signed-in user can connect.
- **Off by default.** It's turned on by a toolbar switch (saved) or `--agent` (one run). The toolbar shows how many clients are connected.
- **Runs on the GUI thread**, one request at a time, like a click. Agent edits show up live, land in the undo history and the autosave journal, and can be undone from the UI.
- **One listener per name.** Before listening, the app checks whether something already answers. On Windows a second process could otherwise open more instances of the same pipe, and clients would reach either app.
- **`awesomecam-cli call`** is a dependency-free client (Win32 pipe or AF_UNIX), so scripts and agents with only a shell can use it.

## Alternatives

- **HTTP on localhost:** familiar to agents, but any local process (and any web page, through DNS rebinding) can reach a TCP port unless there is a token. A user-only pipe needs no token.
- **MCP server built into the app:** the natural fit for Claude, but MCP is still moving and needs a transport anyway. An MCP adapter can sit in front of this socket later, using `commands.list` for its tool list.
- **Drive the UI (accessibility or synthetic input):** brittle and slow.

## Limits

- No authentication beyond the operating system's user check. Any program running as the user can edit the open project while the switch is on.
- Long operations (`record.stop` while the file closes, probing large files) block the UI while they run, as they would from a click.
- One app per socket name. A second app can use another name only through code, not yet in the UI.
