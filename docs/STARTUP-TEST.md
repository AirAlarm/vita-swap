# Testing automatic restore and save

These are manual checks for the 0.20 background worker. Treat any diagnostic
report as private until you have reviewed the title IDs in it.

## Preparation

1. Install `VitaSwap-0.20.vpk` on both consoles with the shared card inserted.
2. Make sure the saved layout on the card is clean and has no visible duplicates.
3. On each console open VitaSwap, press Triangle, turn automatic restore off
   with Square, close with START, reopen VitaSwap, press Triangle and enable it
   with X. This installs the matching background worker on that console.
4. Power off fully before every card move.

## Automatic restore

1. Move the card to the other console and boot normally. Let the database update
   finish.
2. Leave the console on the lock screen for more than three minutes, then unlock
   and stay on the home screen without opening another app.
3. VitaSwap should open by itself, prepare the saved layout, and restart the
   console once. After it restarts there should be no duplicate icons and the
   saved layout should be in place.
4. If another app is opened before the restore, closing it and returning to the
   home screen should still let the worker retry the launch while its one-hour
   wait is active.

## Automatic save

1. On the home screen, move a bubble to a different place (or install an app and
   position its bubble). Stay on the home screen for at least 3 seconds, then
   power off fully.
2. Move the card to the other console and boot normally. Wait for VitaSwap to
   open and restart by itself.
3. The bubble should now be in the same place on both consoles, with no
   duplicates.
4. Move the card back after a full power-off and confirm the same layout returns.

## Disable and recover

Open VitaSwap and press Triangle; press Square to disable automatic restore.
This removes the local automatic state and comments out only the added
`ur0:tai/vitaswap.suprx` line in `ur0:tai/config.txt`.

If startup hangs, power off and hold L during power-on to skip taiHEN plugins.
This also skips the storage driver, so the card may not mount. With VitaShell
available, comment out only the `ur0:tai/vitaswap.suprx` line with `#`; keep
`henkaku.suprx`, the storage driver and the manual `vitaswap.skprx` boot plugin
intact. Never accept a format prompt or replace the whole config with an old
copy.
