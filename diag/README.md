# VitaSwap Diagnostic

A small, read-only report app for PS Vita and PS TV. It collects one text report
about the home screen database, card identity fields and storage setup. This is
used to plan support for firmware 3.60 and PS TV; it is not needed for normal
VitaSwap use.

The app has been rebuilt from the current report code and tested on a PC only.
It has not yet been run on a 3.60 console or a PS TV. Please report the result.

## Download

[VitaSwapDiag.vpk](https://raw.githubusercontent.com/AirAlarm/vita-swap/diag/diag/build/VitaSwapDiag.vpk)
(61 KB, version 01.02, on the `diag` branch)

## Requirements

- PS Vita (PCH-1000 or PCH-2000) or PS TV on firmware 3.60 or 3.65 with
  Enso/taiHEN running.
- VitaShell with unsafe homebrew enabled. The app needs this to read
  `ur0:shell/db/app.db`.
- No VitaSwap installation, plugins or config edits are needed.

## How to run

1. Copy `VitaSwapDiag.vpk` to the console (for example to `ux0:data/`).
2. Install it with VitaShell and open **VitaSwap Diagnostic** from the LiveArea.
3. Wait until the screen says **Report complete.** It shows the saved path:
   - `ux0:data/vitaswap/report_PSTV_YYYY-MM-DD_HH-MM-SS.txt` on a PS TV
   - `ux0:data/vitaswap/report_Vita_YYYY-MM-DD_HH-MM-SS.txt` on a Vita
4. Press **START** to exit.
5. Copy the report file off the card (VitaShell file transfer or FTP) and send
   it, for example as an attachment on the GitHub issue.

The app labels both PCH-1000 and PCH-2000 as `Vita`. If you send reports from
more than one console, say which file came from which model.

If you can test a card swap, run the app once on each console and send both
reports, saying which console each came from and whether the console was
booted before or after the swap.

## What the report contains

- Integrity, state, schema, language, region, format and model from
  `app.db`'s `user_version` (state is 59 on 3.60 and 60 on 3.65).
- System software version reported by the console and the highest version in
  `id.dat`.
- Whether the card's ID is known to this console, whether the card names this
  console as owner, and whether the card and console PSN accounts match.
- Active storage driver lines from the three `config.txt` locations.
- A comparison of the home screen against `ux0:iconlayout.ini`, plus the full
  list of home screen icons and folders.

The report **never includes** raw card `MID`, `DID`, `AID`, `OID` or `DIG`
values, or the PSN account ID. It does list installed title IDs on the home
screen. Review the file before posting it publicly.

## Safety

- The app only reads `ur0:shell/db/app.db` into memory through the system
  SQLite; it never opens it for writing.
- It does not modify `app.db`, `id.dat`, `iconlayout.ini`, any `config.txt`,
  the layout, plugins or settings, and it does not restart the console.
- The only write is a new report file under `ux0:data/vitaswap/` (the folder is
  created if missing). An existing report file is never overwritten.
- The app can be closed without saving; nothing is pending on exit.

## Building from source

Requires VitaSDK, CMake, Ninja and SQLite headers (`sqlite3.h`), as described in
the main README. From the repository root:

```powershell
$env:VITASDK = "$HOME/.local/vitasdk"
cmake -S diag -B diag/build/vita -G Ninja `
  -DSQLITE_INCLUDE "$HOME/.local/vita-buildtools/sqlite/sqlite-amalgamation-3550000"
cmake --build diag/build/vita
```

The output is `diag/build/vita/VitaSwapDiag.vpk` (title ID `VSWP00001`). The
PC report tests are run separately with `pwsh diag/test.ps1`.
