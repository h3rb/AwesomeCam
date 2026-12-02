# CamAwesome

A better alternative to TechSmith Camtasia: screen recording and video editing.

This folder is a [Macusanite](https://github.com/h3rb/Macusanite) vault ([[decisions/0003 Macusanite vault for project memory|why]]).

## Where things are

- [[History]] – milestones, newest first
- [[Dev Log]] – dated working notes, one vein per day in `log/`
- [[Decisions]] – why things are the way they are
- `raw/` – datasets and reference material ([[raw/README|what goes there]])
- `docs/` (outside the vault) – published documentation

## Tools

- Desktop: open this folder with Macusanite (☰ → Load Vault…).
- CLI and MCP: bundled in `.tools/` and need only Node. Run `.tools/macusanite.cmd vault doctor` to check links. See `.tools/README.md`.

## Conventions

- New day, new log vein: copy [[templates/Log Entry]] to `log/YYYY-MM-DD.md` and add it to the [[Dev Log]].
- A choice someone might later question gets a decision vein from [[templates/Decision]], listed in [[Decisions]].
- Link generously with `[[wikilinks]]`. Tag open questions `#question`.
