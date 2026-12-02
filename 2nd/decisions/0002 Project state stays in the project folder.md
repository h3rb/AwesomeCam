# 0002 Project state stays in the project folder

- Status: Accepted
- Date: 2026-12-02

## Context

Freebuff Desktop keeps its chats outside the project, in `~/.config/freebuff-desktop/projects/` and `%APPDATA%\Freebuff`, and its cloud threads keep their messages on Codebuff's servers. At handoff, none of Freebuff's work was in the project folder. Friend asked that project state no longer depend on any tool's roaming or app data.

## Decision

All project knowledge (state, decisions, open tasks, findings) lives in this vault, inside the project folder. Each agent writes its findings here before a session ends. A short-lived `project-data/` folder created for the same purpose was folded into the vault so there is one source of truth.

## Consequences

- Copying or cloning the project carries its full history.
- Tool-specific folders such as `.freebuff/` hold pointers only and are not a source of truth.
- Agents must update the [[Dev Log]] and [[Decisions]] as part of finishing work.
