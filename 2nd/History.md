# History

Milestones only. Day-to-day detail lives in the [[Dev Log]].

| Date | Milestone |
|---|---|
| 2026-12-05 | Every Release 1 feature gap has a PR: keyframes, motion blur, noise removal, word-level edit by transcript, crash reports, Plugin API 1 frozen ([[decisions/0029 Plugin API 1\|0029]], [[decisions/0030 Keyframes\|0030]]). Left: the 120 fps hardware run and signing. See [[log/2026-12-05]]. |
| 2026-12-03 | Spike 5 passes: 50 animated callouts written in JavaScript (QuickJS-ng sandbox) draw over four playing 1080p60 tracks at 60 fps for 0.4 ms of script per frame, and a plugin has no way to reach files or the network ([[decisions/0013 Plugin sandbox\|0013]]). All four spikes have passed their gates on Windows. |
| 2026-12-03 | Spike 4 passes: four 1080p60 tracks play at 60 fps through the QRhi compositor, and every track shows the exact frame of a jump within 100 ms (p95) with one-second keyframes, which the recorder now writes ([[decisions/0012 Timeline preview pipeline\|0012]]). |
| 2026-12-03 | Spike 3: Linux capture (portal, PipeWire, VA-API/NVENC) built and running in WSL2 with headless GNOME; the 1080p60 gate needs native hardware ([[decisions/0011 Linux capture pipeline\|0011]]). |
| 2026-12-03 | Spike 2b passes: two microphones and system audio on their own tracks, under 3.6 ms sync error after 30 minutes ([[decisions/0010 Audio capture and drift correction\|0010]]). |
| 2026-12-03 | Spike 2: Windows screen capture and hardware encode pass at 30 and 60 fps; 120 fps at 96% on a virtual display ([[decisions/0009 Windows capture and encode pipeline\|0009]]). |
| 2026-12-02 | Qt 6 Quick / C++20 stack approved ([[decisions/0004 Qt 6 Quick and C++20 stack\|0004]]). License GPL-3.0-or-later with a CLA to Entergalactic LC ([[decisions/0008 GPL-3.0-or-later with CLA Assistant\|0008]]). Build scaffold, packaging, distribution layout, ownership, and development standards added. |
| 2026-12-02 | Project moved from the Freebuff harness to Claude. Macusanite vault, docs, and README set up. See [[log/2026-12-02]]. |
