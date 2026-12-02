# Flathub

Status: **Planned** after 0.3 (dev plan). Free discovery on Linux; Flatpak handles updates.

- App ID: `io.github.h3rb.CamAwesome` (Flathub requires a reverse-DNS ID the publisher controls; a company domain can replace it before first submission, not after).
- Manifest lives in a separate Flathub repo once accepted; a local copy goes here for testing.
- Uses the KDE runtime for Qt. Screen capture goes through the xdg-desktop-portal, which matches the Linux capture plan.
- Self-updater must be off inside Flatpak (detect `FLATPAK_ID` at runtime).

Secrets: none (Flathub builds from public source).
