# 0018 Autosave journal

- Status: Accepted
- Date: 2026-12-04

## Context

A crash or a killed process must not lose editing work. The command bus already sees every change as a named command with JSON params, through one observer ([[decisions/0017 Command bus|0017]]).

## Decision

- **A journal per running app**, written as JSON Lines by `core::Journal`. The first line holds the project as it was when the journal started (the base) and metadata (the project's file, the pid and the start time). After that comes one line per execute, undo or redo, with the command's name and params. Each line is flushed as it is written.
- **Only undoable commands are journaled.** Queries and `record.*` are left out, because replaying `record.start` would start recording.
- **The journal restarts** with a new base whenever the project is created, opened or saved. A clean exit deletes it. A journal with no changes after its base is deleted without asking.
- **Location:** `<app data>/autosave/session-<time>-<pid>.journal`, or the portable data folder in portable mode. A `QLockFile` beside each journal marks the run that owns it. A journal whose lock is free (its process is gone) is offered for recovery.
- **Recovery** replays the base and then every line through the bus, so the project and its undo history both come back. The recovered journal becomes this run's journal, so a second crash keeps everything. If a line cannot be replayed, replay stops there and the journal starts afresh from what was recovered. A line cut off mid-write is ignored.
- **UI:** a banner above the tabs: "AwesomeCam closed before N change(s) to … were saved. Recover / Discard".

## Alternatives

- **Snapshot the whole project on a timer:** simpler, but it loses up to one interval of work, rewrites the whole project each time, and loses the undo history.
- **Snapshot after every change:** always current, but it rewrites the whole project on every drag, and still loses history.

## Limits

- Groups are not journaled, so after recovery a grouped action (such as adding several files) takes one undo per command.
- Media files are referenced by path. Recovery does not check that they still exist; the preview reports any that are missing.
