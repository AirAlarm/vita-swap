/* PC check of the screens: the words fit, long text stays inside the picture,
 * and each screen is written to a .ppm file, in both themes, to look at. */
#include <stdio.h>
#include <string.h>
#include "menu.h"

static uint32_t s_guarded[UI_W * (UI_H + 2)];
#define OUT (s_guarded + UI_W)
static const char *s_folder;
static int s_theme, s_failed;

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); s_failed++; } } while (0)

static void show(const char *name)
{
    char path[512];
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s_%s.ppm", s_folder, s_theme == UI_LIGHT ? "light" : "dark", name);
    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f == NULL)
        return;
    fprintf(f, "P6 %d %d 255\n", UI_W, UI_H);
    for (int i = 0; i < UI_W * UI_H; i++) {
        unsigned char p[3] = { OUT[i] & 0xFF, OUT[i] >> 8 & 0xFF, OUT[i] >> 16 & 0xFF };

        fwrite(p, 1, 3, f);
    }
    fclose(f);
}

static void check_items(const UiItem *items, int count, int left)
{
    for (int i = 0; i < count; i++) {
        CHECK(left + ui_text_width(UI_BODY_BOLD, items[i].name) <= 870);        /* the arrow of the selected row */
        CHECK(left + ui_text_width(UI_SMALL, items[i].detail) <= 870);
        CHECK(46 + ui_text_width(UI_TITLE, items[i].name) <= 820);  /* also a page title, left of the emblem */
    }
}

static void screens(void)
{
    static char lots[4000];
    const char *hints = HOME_HINTS;

    ui_set_theme(s_theme);
    CHECK(46 + ui_text_width(UI_SMALL_BOLD, hints) <= 734);
    CHECK(734 + ui_text_width(UI_SMALL_BOLD, UI_SELECT "Theme") <= UI_W - 46);
    CHECK(46 + ui_text_width(UI_SMALL_BOLD, PROBE_HINTS) <= UI_W - 46);
    CHECK(46 + ui_text_width(UI_SMALL_BOLD, AUTO_ON_HINTS) <= UI_W - 46);
    ui_page(OUT, "Automatic restore", PROBE_TEXT, PROBE_NOTICE, PROBE_HINTS);
    show("startup_test");
    ui_page(OUT, "Automatic restore", AUTO_ON_TEXT, NULL, AUTO_ON_HINTS);
    show("startup_on");
    char blocked[256];
    snprintf(blocked, sizeof(blocked), PROBE_BLOCKED, "ur0:data/vitaswap/config.before-probe.txt", 0x80010002u);
    ui_page(OUT, "Startup test", blocked, NULL, BLOCKED_HINTS);
    show("startup_blocked");

    ui_menu(OUT, "VitaSwap", s_results[0], UI_GOOD, s_menu, 0, hints);
    show("menu");
    ui_menu(OUT, "VitaSwap", s_results[RESULT_NOT_RUN], UI_BAD, s_menu, 3, hints);
    show("menu_failed");
    ui_menu(OUT, "VitaSwap", "One home screen for both consoles", UI_PLAIN, s_menu, 1, hints);
    show("menu_first");
    ui_consoles(OUT, s_menu[MENU_REPORT].name, "Which console is this?", s_consoles, 0, MENU_HINTS);
    show("consoles");
    ui_consoles(OUT, s_menu[MENU_REPORT].name, "Which console is this?", s_consoles, 1, MENU_HINTS);
    show("consoles_slim");
    ui_page(OUT, s_menu[MENU_RESTORE].name,
            "102 icons in place, 7 folders, 8 pages\n0 not in the saved layout, put at the end\n"
            "0 in the saved layout, not on this console\n6 duplicate icons removed (no game is deleted)\n",
            RESTART_NOTICE, UI_CROSS "Apply and restart" UI_GAP UI_CIRCLE "Cancel");
    show("confirm");
    ui_page(OUT, s_menu[MENU_SAVE].name, "Cancelled. Nothing was changed.\n", NULL, EXIT_HINTS);
    show("cancelled");
    ui_result(OUT, s_menu[MENU_REPORT].name, 1, "Saved",
              "ux0:data/vitaswap/report_PCH-1000_2026-12-31_11-26-36.txt", EXIT_HINTS);
    show("report");
    ui_result(OUT, s_menu[MENU_REPORT].name, 1, "Saved",
              "ux0:data/vitaswap/report_PCH-1000_2026-12-31_11-26-36.txt\n"
              "The report is INCOMPLETE. Please send it anyway: it says why.\n"
              "The home screen database was being written. Please wait a moment and run the report again.", EXIT_HINTS);
    show("report_long");
    ui_result(OUT, s_menu[MENU_RESTORE].name, 0, "Not completed",
              "The home screen database is busy or unreadable. Try again (-1, 0xFFFFFFFF).\n"
              "The home screen was not changed.", EXIT_HINTS);
    show("failed");

    /* no spaces, unknown characters and far too many lines must not leave the picture */
    memset(lots, 'W', sizeof(lots) - 1);
    memset(lots + 1000, '\n', 100);
    lots[2000] = (char)0xE9;
    ui_page(OUT, lots, lots, lots, lots);
    ui_result(OUT, lots, 0, lots, lots, lots);
    for (int i = 0; i < UI_W; i++)
        CHECK(s_guarded[i] == 0 && s_guarded[UI_W * (UI_H + 1) + i] == 0);
}

int main(int argc, char **argv)
{
    s_folder = argc > 1 ? argv[1] : ".";
    check_items(s_menu, MENU_COUNT, 112);
    check_items(s_consoles, 2, 288);
    for (int i = 0; i <= RESULT_NOT_RUN; i++)
        CHECK(86 + ui_text_width(UI_BODY_BOLD, s_results[i]) <= UI_W - 46);
    for (s_theme = UI_DARK; s_theme <= UI_LIGHT; s_theme++)
        screens();
    puts(s_failed ? "SCREEN TESTS FAILED" : "SCREEN TESTS PASSED");
    return s_failed != 0;
}
