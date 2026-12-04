# 0022 Project-relative media paths

- Status: Accepted
- Date: 2026-12-04

## Context

A project file stored each media file's absolute path. Moving or copying a project folder together with its recordings (to another drive, another machine, a backup) broke every clip. This was an open question in the 2026-12-04 log.

## Decision

- **Save both paths.** Each media entry keeps `path` (absolute) and gains `relative`, the path from the project file's folder, written with `/`. A file on another drive has no relative path, so it only gets `path`.
- **Open: relative first, then absolute** (Friend, 2026-12-04: "relative to project file when available"). When `relative` points at a file that exists, the clip uses it, so a copied project folder uses its own copies of the media. Otherwise `path` stands. A project whose media resolved somewhere new opens as modified, so saving it records the new location.
- **Only the file format changes.** In memory and on the command bus, media paths stay absolute, so nothing else needed changing. `relative` is dropped on open; older projects without it open as before.

## Alternatives

- **Relative only:** breaks projects whose media sit elsewhere (a recordings folder) when the project file moves on its own.
- **A relink dialog** for missing media: still worth adding for files that are found neither way, but it is not needed for the common case of a moved folder.

## Limits

- Media found neither way still fails to open the project. A relink dialog is the follow-up.
