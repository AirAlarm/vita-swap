# VitaSwap

[English](README.md) | [Русский](README.ru.md)

VitaSwap is an open-source PS Vita app and plugin pair that keeps one shared LiveArea home-screen layout when the same SD2Vita card is moved between a PCH-1000 (Fat) and a PCH-2000 (Slim). It targets firmware 3.65 with Enso/taiHEN and a card mounted as `ux0:` through YAMT or StorageMgr.

When the card is inserted into another console, SceShell detects the change through `ux0:id.dat` and rebuilds `ur0:shell/db/app.db`. Apps can change places during the rebuild, and folders under `ux0:pspemu/PSP/GAME` can produce duplicate Adrenaline bubbles. VitaSwap stores the layout as portable text on the card, prepares a corrected `app.db` in memory, and swaps it in before SceShell opens the database on the next boot.

This is an early beta. **Never remove the card while the console is powered on.** Always power off fully before moving the card.

### What is synchronized

VitaSwap synchronizes icon and folder positions, the order inside folders, and the list of hidden duplicate icons. Wallpapers, page colours, and the placement of system apps stay per-console. Games, saves, licences, account data, and activation files are never modified.

### How it works

- The portable layout is stored in `ux0:data/vitaswap/layout.txt`; the previous layout is copied to `layout.prev.txt`.
- `VitaSwap.vpk` contains the app and two plugins: `vitaswap.skprx` (boot) and `vitaswap.suprx` (background worker).
- The app opens `app.db` only as an in-memory copy through the system SQLite. It prepares a validated replacement at `ur0:shell/db/app.db.vsnew` and a matching `ux0:iconlayout.ini`.
- The boot plugin loads through taiHEN before SceShell. If `.vsnew` exists, it preserves the old database as `.vsbase` and atomically puts the new one in place before `app.db` is opened. Without `.vsnew` it does nothing.
- The background worker is enabled from the Triangle screen in the app. After a card swap it waits for storage activity to settle, then asks the system to launch VitaSwap through `psgm:play?titleid=VSWP00002`. Refused launches are retried.
- On a clean boot the worker watches `app.db`. After a stable, idle period it copies a snapshot to `ux0:data/vitaswap/pending.db`; the next restore imports that snapshot into `layout.txt`.
- IDs listed under `hide` stay hidden during automatic snapshot import, so duplicate Adrenaline icons cannot reappear from a snapshot that still showed them.
- Per-console settings and backups live in `ur0:data/vitaswap/`; the automatic state is the 20-byte `auto.state` file.
- Enabling automatic mode backs up `ur0:tai/config.txt` to `config.before-probe.txt` and adds `ur0:tai/vitaswap.suprx`. Disabling comments out only that added entry.

All changes are staged and validated before use. On an error the previous database remains untouched. The plugins never edit `id.dat`, accounts, licences, or format storage.

### Requirements and safety

- PS Vita PCH-1000 or PCH-2000 on firmware 3.65 with Enso/taiHEN and a working `ux0:` SD2Vita setup.
- VitaShell with unsafe homebrew enabled.
- Both consoles should be signed in to the same PSN account. VitaSwap does not bypass account or licence checks.
- Back up the card and `app.db` before first use.
- Never delete `app.db` or copy it manually between consoles.
- Cancel any prompt that offers to format the card, and decline system updates.
- Do not save a layout while duplicate or scrambled icons are visible.
- No hot-swapping: power off fully, move the card, then power on.

### Installation

1. Download `VitaSwap-0.20.vpk` from Releases and copy it to the card, for example to `ux0:data/vitaswap/`.
2. Install the VPK with VitaShell on both consoles.
3. On the console with the clean, correct home screen, open VitaSwap and choose **Save this console's layout to the card**.
4. Power off fully, move the card to the other console, and boot it. Let any database update finish.
5. On the second console open VitaSwap, choose **Use the card's layout on this console**, and confirm with X. The console restarts and should show the same layout.
6. For automatic restore, press Triangle in VitaSwap on each console and enable it with X; Square disables it. After installing a new VitaSwap build, turn automatic mode off and on once on each console so the replacement background plugin is installed.

Automatic mode is optional; manual save and restore work without it.

### Menu actions

- **Use the card's layout on this console** — apply the saved layout and restart the console.
- **Save this console's layout to the card** — save this console's current layout for the other console.
- **Undo the last restore** — restore this console's layout from before the last apply.
- **Save a diagnostic report** — read system files and write a report to `ux0:data/vitaswap/`. Reports can include installed title IDs; review before sharing.
- **Triangle** — automatic restore screen: X enables, Square disables, Circle cancels back to the menu.
- **SELECT** — switch between dark and light themes. The choice is remembered per console.

### Recovery

If a boot hangs, power off fully and power on while holding **L** to skip taiHEN plugins. This also skips the storage driver, so the card may not mount. If VitaShell is available, comment out with `#` only the added `ur0:tai/vitaswap.suprx` line in `ur0:tai/config.txt`. Keep `henkaku.suprx`, `vitaswap.skprx`, and the storage driver intact; do not replace the entire config with an old copy or accept a format prompt.

### Building

On Windows you need:

- VitaSDK with the PS Vita toolchain;
- CMake 3.16+ and Ninja;
- Python 3 with the `ziglang` package (the host tests use `python -m ziglang cc`);
- SQLite amalgamation sources (`sqlite3.c`, `sqlite3.h`), for example extracted from `sqlite-amalgamation-3550000`;
- PowerShell 5+ or PowerShell 7.

`app/build.ps1` runs all PC tests before building the VPK:

```powershell
python -m pip install ziglang
pwsh app/build.ps1 `
  -Sdk "$env:USERPROFILE\.local\vitasdk" `
  -Tools "$env:USERPROFILE\.local\vita-buildtools" `
  -Sqlite "$env:USERPROFILE\.local\vita-buildtools\sqlite\sqlite-amalgamation-3550000"
```

The three path arguments are optional if the default paths in the script are used. The output is `app/build/VitaSwap.vpk`. Individual test scripts:

```powershell
pwsh layout/test.ps1 -Tools "$env:USERPROFILE\.local\vita-buildtools" -Sqlite "$env:USERPROFILE\.local\vita-buildtools\sqlite\sqlite-amalgamation-3550000"
pwsh diag/test.ps1   -Tools "$env:USERPROFILE\.local\vita-buildtools" -Sqlite "$env:USERPROFILE\.local\vita-buildtools\sqlite\sqlite-amalgamation-3550000"
```

Artwork generation is described in `design/NOTES.md`; it needs Python/Pillow and the M PLUS Rounded 1c font (OFL; licence in `app/assets/OFL.txt`). Normal builds use the generated `app/art.h` and `app/font.h` as-is.

### Status and limitations

- Manual restore and automatic restore were tested on PCH-1000 hardware through version 0.17.
- Version 0.20 changes automatic startup so it no longer depends on the scheduled `NPXS10079` task, which may never appear on an offline boot. This path is covered by PC simulations and still needs hardware confirmation on PCH-2000.
- Only firmware 3.65 with Enso/taiHEN is supported.
- Hot-swapping is not supported.

### License and credits

Project code is MIT-licensed; see `LICENSE`. The UI uses M PLUS Rounded 1c under the SIL Open Font License 1.1 (`app/assets/OFL.txt`). The early-boot file-swap approach and its time limit follow PS-Vita-Recovery-Menu-Project (MIT); see `THIRD-PARTY.md`.
