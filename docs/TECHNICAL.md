# How VitaSwap works

This is a sanitized technical overview. It deliberately omits console-specific
reports, diagnostic snapshots and title IDs from testing.

## The problem

SceShell stores the LiveArea database at `ur0:shell/db/app.db`. Icons and folders
are rows in `tbl_appinfo_icon` and pages in `tbl_appinfo_page`; each icon is
identified by its title ID. The card carries `ux0:id.dat` with console identity
fields (MID, DID, DIG, AID, SVR). On firmware 3.65, SceShell treats the inserted
card as changed when the MID differs from the value stored in `app.db`, or when
the DID in `id.dat` is not the console's own DID.

After a swap SceShell rebuilds the `ux0:` part of the local database: it removes
card apps from the list and rescans installed content. Existing folders, system
items and card content can end up competing for the same slots, and scan roots
such as `ux0:pspemu/PSP/GAME` can add duplicate icons for PSP/PS1 launchers.
Sony also keeps a portable layout helper at `ux0:iconlayout.ini`, but it has
known limits: its parser only handles pages up to 9, it does not cover
wallpapers, page colours or system-app positions, and third-party layout tools
typically update `app.db` without updating `iconlayout.ini`.

The layout written by a rebuild can be saved back to the card, so a scrambled
layout on one console can propagate back to the other on the next swap.

## Portable layout

`layout/layout.c` exports the home screen as tab-separated text:

```
vitaswap-layout 1
folder  page  slot  name  picture-hex
inside  slot  title-id
icon    page  slot  title-id
hide    title-id
end
```

- `folder` describes a folder and its optional picture blob.
- `inside` lists the apps belonging to the folder above.
- `icon` is a top-level app icon.
- `hide` is a card app that should not get an icon (used for duplicate
  Adrenaline bubbles from PSP/EMU folders).
- A missing `end` line means the file is incomplete.

Import runs inside one SQLite transaction. On any parse or SQL error the
database is left unchanged. Export validates its own output before returning it.
The layout stores title IDs, not console-specific database page IDs, so it can
be applied to either console while each console keeps its own `user_version`
region/model bits.

`layout_export_keep_hidden` is the automatic-snapshot variant: every ID in the
previous layout's `hide` list stays hidden even if the snapshot contains a
visible icon for it again. Manual saving still drops a hide entry when the user
puts that icon back.

## Components

| Component | Path | Role |
| --- | --- | --- |
| App | `app/main.c` | Menu, manual save/restore/undo, diagnostic report, automatic-state settings |
| Boot plugin | `app/boot.c` → `vitaswap.skprx` | Runs before SceShell; installs prepared `.vsnew` database before shell opens it |
| Background worker | `app/probe.c` → `vitaswap.suprx` | Detects swap / database changes, requests one launch, saves pending snapshots |
| Layout engine | `layout/layout.c` | Portable text export/import and `iconlayout.ini` generation |
| Memory DB | `layout/memdb.c` | Opens an in-memory SQLite VFS for a copied `app.db` |
| Report | `diag/report.c` | Read-only diagnostic report text |

### Manual restore

1. The app reads `ur0:shell/db/app.db` twice with no SQLite sidecar visible, and
   works on the in-memory copy only.
2. It loads the portable text from `ux0:data/vitaswap/layout.txt`, applies it to
   the copy in one transaction, exports the result for verification and builds
   `ux0:iconlayout.ini`.
3. It writes the current database to `ur0:shell/db/app.db.vsbase` (undo) and the
   replacement to `ur0:shell/db/app.db.vsnew.vstemp`, verifies the live database
   has not changed meanwhile, then renames it to `.vsnew`.
4. It also installs the boot plugin and adds its line to `ur0:tai/config.txt`
   once, keeping `config.before-probe.txt`.
5. On the next cold reset, `vitaswap.skprx` runs in early boot and moves `.vsnew`
   into `app.db` with `.vsbase` kept as the previous copy.

### Automatic restore

When the user enables automatic restore from the Triangle screen, the app writes
`ur0:data/vitaswap/auto.state` containing the current `id.dat` timestamp and
installs `vitaswap.suprx` as a `*main` shell plugin. The worker:

- Reads `auto.state` on boot. If the card's `id.dat` timestamp differs, it waits
  for SQLite sidecars to disappear and storage to stay quiet for seven
  half-second samples.
- Checks that no other foreground app is active, records a launch request and
  asks the system to launch `psgm:play?titleid=VSWP00002`. If the launch is
  refused, it retries every seven quiet samples for up to one hour.
- The launched VitaSwap verifies automatic state, imports `pending.db` if present
  and applies the layout; if the layout differs it prepares `.vsnew` and resets
  once. If the layout already matches it simply updates the saved timestamp.

The worker deliberately does not require the scheduled `NPXS10079` task; that
task may not run on an offline boot.

### Automatic save

On a clean boot with automatic state enabled, once storage has been quiet for
seven polls without a timestamp change, the worker watches `mtime` and size of
`app.db`. When `app.db` changes while the home screen is in front and storage is
idle for three more polls, it copies `app.db` to `pending.tmp` and renames it to
`pending.db`. It does not open SQLite and never writes the live database. The
next automatic restore imports the snapshot into the portable text, preserving
the hidden ID list.

## Safety properties

- The live `app.db` is never opened for writing by the app or worker.
- All database edits are applied to a memory copy and committed in one
  transaction after validation.
- Prepared files are renamed only after read-back checks; the previous files are
  kept as `.vsbase` and `layout.prev.txt`.
- `id.dat`, account registry keys, activation files, licences and game folders
  are never modified.
- The app never formats storage and never deletes the real `app.db`.
- Duplicate Adrenaline bubbles are hidden; the PSP/EMU folders themselves are
  left untouched because Adrenaline bubbles launch from them.
- PC tests include 901 random layout arrangements, forced failures, and
  simulated power cuts during install, upgrade and worker file writes.

## Limits

- Firmware 3.65 with Enso/taiHEN only.
- Layout sync is icon/folder position only; wallpapers, page colours and
  per-console system-app positions are not synchronized.
- Reports are intentionally verbose and can list installed title IDs; treat them
  as private unless reviewed.
- Hardware verification is limited to the console models and firmware stated in
  the release notes.
