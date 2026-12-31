# Changelog

All releases are for PS Vita firmware 3.65 with Enso/taiHEN unless noted. Dates are 2026.

## 0.20 — 2026-12-31

- Automatic restore no longer requires the scheduled `NPXS10079` task. It now triggers on the `id.dat` timestamp change, waits for quiet storage and a free home screen, and retries a refused launch for up to one hour.
- Automatic mode waits through another foreground app and starts the layout-change watcher after a quiet clean boot.
- Automatic snapshot import keeps existing `hide` IDs hidden, preventing duplicate Adrenaline icons from returning if a snapshot was taken while they were visible.
- Cancelling a confirmation or the automatic-restore setup returns to the main menu instead of closing the app.
- LiveArea: shorter tagline ("One layout, two consoles"), version text in the template, recomposed gate artwork clear of the Start button, and drawn triangle/square button badges.
- Updated package version to 0.20. The app executable is unchanged from 0.19; the startup plugin, template and version metadata changed.

## 0.19 — internal build, superseded by 0.20

- Cancel-to-menu behaviour, hide-list protection during automatic snapshot import, and the LiveArea/artwork changes listed above. Uploaded to the test card but not published separately; 0.20 contains all of it plus the startup fix.

## 0.18 — 2026-12-31

- Added automatic saving: the background worker watches stable `app.db` changes on a clean boot and writes a snapshot to `ux0:data/vitaswap/pending.db`.
- Automatic restore imports that snapshot into the portable layout and keeps `layout.prev.txt` as the previous version.
- Added simulation tests for clean monitoring, delayed snapshots, sidecar blocking, missing card, pending restore and disabled state.

## 0.17 — 2026-12-31

- Replaced text labels for Triangle and Square with drawn badge glyphs matching X, Circle, START and SELECT.
- Automatic restore confirmed on the PCH-1000 return swap: duplicates removed and saved layout restored after a restart.

## 0.16 — 2026-12-31

- Added opt-in automatic restore controlled from the Triangle screen: X enables it, Square disables it.
- Added per-console automatic state in `ur0:data/vitaswap/auto.state` and one-shot launch from the background worker after a swap database update.

## 0.15 — 2026-12-31

- Added safe upgrade of an owned startup plugin, keeping the previous worker as `probe.previous.suprx`.
- Confirmed automatic preview launch after database updates on both consoles and a return-swap boot on PCH-1000.

## 0.14 — 2026-12-31

- Shortened the startup-task check: storage stability is checked separately, and the startup task is required at the decision point and immediately before launch.

## 0.11–0.13 — 2026-12-31

- Added one-time startup test and timeout diagnostics.
- Fixed startup file permissions (`0666` file mode) so the system read/write permission check no longer fails with `0x80010016` during configuration backup.
- Added preflight file checks with specific failing step and Vita error code.
- Confirmed automatic one-shot launch on a normal PCH-1000 boot.

## 0.1 — 2026-12-31

- Initial manual save/restore of the home-screen layout between a PCH-1000 and PCH-2000 sharing one SD2Vita.
- Added the early-boot database swap plugin, portable layout format, duplicate-icon hiding and a diagnostic report.
- Added PC tests covering layout arrangements, simulated power cuts and file replacement safety.

## Earlier research prototype

- Separate read-only `VitaSwapDiag` report app and layout research; merged into VitaSwap and no longer built separately.
