#pragma once
/* The menus' words, shared by the app and the PC preview, which checks that they
 * fit. design/draw.py reads the words from here too. */
#include "ui.h"

enum { MENU_RESTORE, MENU_SAVE, MENU_UNDO, MENU_REPORT, MENU_COUNT };

static const UiItem s_menu[MENU_COUNT] = {
    { "Use the card's layout on this console", "Applies the saved layout, then restarts the console" },
    { "Save this console's layout to the card", "The other console can then use it" },
    { "Undo the last restore", "Brings back the layout this console had before" },
    { "Save a diagnostic report", "Reads the home screen files and changes none of them" },
};

static const UiItem s_consoles[2] = {
    { "PCH-1000", "Fat" },
    { "PCH-2000", "Slim" },
};

/* in the order of BOOT_DONE, BOOT_LATE, BOOT_CHANGED and BOOT_FAILED (paths.h) */
#define RESULT_NOT_RUN 4
static const char *const s_results[] = {
    "Last restore: done.",
    "Last restore: not applied, the plugin started too late.",
    "Last restore: not applied, the home screen had changed.",
    "Last restore: not applied, a file step failed.",
    "Last restore: not applied, the boot plugin did not run.",
};

#define MENU_HINTS    UI_CROSS "Select" UI_GAP UI_START "Exit"
#define HOME_HINTS    MENU_HINTS UI_GAP UI_TRIANGLE "Auto restore"
#define PROBE_HINTS   UI_CROSS "Turn on" UI_GAP UI_SQUARE "Disable" UI_GAP UI_CIRCLE "Cancel"
#define AUTO_ON_HINTS UI_SQUARE "Turn off" UI_GAP UI_CIRCLE "Cancel"
#define PROBE_TEXT    "Startup checks passed. No files changed.\n" \
                      "Turn on automatic restore for this console.\n" \
                      "After a card swap updates the home screen,\n" \
                      "VitaSwap restores the saved layout and restarts."
#define AUTO_ON_TEXT  "Automatic restore is ON for this console.\n" \
                      "After a card swap updates the home screen,\n" \
                      "VitaSwap restores the saved layout and restarts.\n" \
                      "You can turn it off from this screen."
#define PROBE_BLOCKED "Startup check blocked. No files changed.\n%s\nCode: 0x%08X\nUse the buttons below to disable it or exit."
#define BLOCKED_HINTS UI_SQUARE "Disable" UI_GAP UI_CIRCLE "Exit"
#define PROBE_NOTICE  "Turning it on backs up ur0:tai/config.txt and adds a home screen plugin to it."
#define CONFIRM_HINTS UI_CROSS "%s" UI_GAP UI_CIRCLE "Cancel"
#define EXIT_HINTS    UI_START "Exit"

#define RESTART_NOTICE "The console restarts to apply it. The first time, a small plugin is added to ur0:tai/config.txt."
