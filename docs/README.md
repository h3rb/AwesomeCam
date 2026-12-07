# Documentation

Published documentation for AwesomeCam: how to install, use, and build it.

Working notes, history, and decisions belong in the vault (`../2nd/`), not here. Move material into `docs/` once it describes how the product actually works.

Sections:

- `user/` – using AwesomeCam
  - [getting-started.md](user/getting-started.md) – install, record, edit, export, save and recover
- `dev/` – building, architecture, contributing
  - [building.md](dev/building.md) – toolchains and build commands
  - [standards.md](dev/standards.md) – ownership, documentation, versioning, changelog, signing, releases, updates
  - [cla-setup.md](dev/cla-setup.md) – one-time CLA Assistant setup
  - [capture.md](dev/capture.md) – screen capture and encoding, and the capture bench
  - [capture-linux.md](dev/capture-linux.md) – Linux capture (portal, PipeWire, VA-API) and testing it in WSL2
  - [audio.md](dev/audio.md) – microphones, system audio, clock drift correction
  - [preview.md](dev/preview.md) – timeline preview: decoding, the GPU compositor, the preview bench
  - [export.md](dev/export.md) – export: the compositor on a headless device into the hardware encoder, mixed sound, `--export`
  - [recorder.md](dev/recorder.md) – the app's Record tab and `recorder::Session`
  - [commands.md](dev/commands.md) – the command bus: how to add a command, params, undo, errors
  - [plugins.md](dev/plugins.md) – JavaScript plugins: the API, the sandbox, how shapes are drawn

Rules for writing here: [standards.md § Documentation](dev/standards.md#documentation).

---

AwesomeCam is made by the AwesomeCam Team. Copyright (C) 2026 Entergalactic LC, a Wyoming limited liability company.
