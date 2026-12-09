# 0014 Crash-safe recordings

- Status: Accepted
- Date: 2026-12-03

## Context

The recorder 0.1 (M2 in the [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg)) promises crash-safe files. Recordings go through one shared FFmpeg muxer ([[decisions/0009 Windows capture and encode pipeline|0009]], [[decisions/0010 Audio capture and drift correction|0010]]). A muxer finishes a file in its trailer: Matroska writes its duration and seek index (cues), MP4 writes its whole index (`moov`). A recorder that is killed, crashes, or loses power never writes the trailer.

## Decision

- **Matroska stays the default.** The muxer closes a cluster every second (`cluster_time_limit=1000`) and flushes each packet's output to the file (`flush_packets`). A cut-off file plays everywhere; it lacks only its duration and cues.
- **MP4 is written fragmented** (`movflags=frag_keyframe+empty_moov+default_base_moof`): one fragment per keyframe, so one per second. Before, a cut-off MP4 could not be opened at all. FFmpeg's fragmented MP4 does not keep track titles, which is one more reason to keep Matroska as the default.
- **`media::repairRecording()` and `canawesome-cli repair IN [OUT]`** rewrite a cut-off recording into a closed file by copying packets up to the last whole one, without re-encoding. The app will offer it for unfinished recordings it finds at startup (not built yet).
- No sidecar "recording in progress" marker for now: a cut-off Matroska file is recognisable by its missing duration, which `repairRecording()` reports.

## Measurements (REMORSE, `scripts/crash-test.ps1`: `capture --synthetic --fps 60` with a microphone, killed with `Stop-Process -Force` after 8 s)

| Container | Before | After |
|---|---|---|
| Matroska | Plays; 6.82 s of 8.0 kept (lost 1.2 s); no duration | Plays; 7.09 s kept (lost 0.9 s); no duration until repaired |
| MP4 | **Unreadable** (no index) | Plays; 7.06 s kept (lost 0.95 s); video and FLAC audio |

- "Lost" counts from the moment the file appeared, so it includes the recorder's start-up before the first frame. The loss from the crash itself is at most one cluster or fragment (one second).
- `tests/media/RepairTest.cpp` copies a file mid-write through the recorder's muxer (what a crash leaves) and checks that all but the last second survives and that the repaired file has its length, for both containers. Passes on Windows (the project's FFmpeg build) and Linux (FFmpeg 6.1).
- Power loss can also lose what the OS had not yet written; flushing to the disk itself (`FlushFileBuffers`) every second was not added, since it would cost disk throughput at 120 fps for a rare case.
