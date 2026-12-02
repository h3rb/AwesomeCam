# 0003 Macusanite vault for project memory

- Status: Accepted
- Date: 2026-12-02
- Supersedes: [[decisions/0001 Obsidian vault for project memory|0001]]

## Context

[[decisions/0001 Obsidian vault for project memory|0001]] chose Obsidian on a misreading: "Macusanite vault" meant Friend's own tool, Macusanite (https://github.com/h3rb/Macusanite), not Obsidian. Macusanite reads the same Markdown and `[[wikilinks]]`, and adds a worldbuilding node graph, a CLI, and an MCP server that agents can use directly.

## Decision

`2nd/` is a Macusanite vault. Its metadata lives in `2nd/.macusanite/`. A portable copy of the Macusanite CLI and MCP server (v0.1.19) is bundled in `2nd/.tools/macusanite/`, so the vault carries its own tooling. Obsidian config is removed.

## Consequences

- Agents can read and write the vault through the CLI or MCP, not only by editing files.
- The bundled copy needs Node. The desktop window is installed separately.
- Obsidian-only features (daily notes, template insertion) are gone; log entries and decisions are created by copying the plain templates in `templates/`.
- The vault metadata, index cache, and undo history are committed, so a fresh clone opens fast with its history intact. View state, backup settings, and session logs are not.
