# 0001 Obsidian vault for project memory

- Status: Superseded by [[decisions/0003 Macusanite vault for project memory|0003]]
- Date: 2026-12-02

## Context

Work on CamAwesome spans several agents and sessions (Freebuff, then Claude). Context that lives only in a chat is lost when the chat ends.

## Decision

Keep project memory as plain Markdown in an Obsidian vault at `2nd/`, versioned with the code. History, dev log, and decisions each have a home note. Raw datasets go in `2nd/raw/` and stay out of git.

## Consequences

- Any agent or person can read the vault without Obsidian; it is just Markdown.
- Wikilinks render as plain text outside Obsidian.
- Large data needs another home (Git LFS or external storage) if it must be shared.
