/* VitaSwap: saves this console's home screen layout to the card, puts the card's
 * layout on this console, and saves diagnostic reports.
 *
 * SceShell has app.db open while an app runs, so the app never writes it. It
 * changes a copy, checks it, and leaves it for the boot plugin (boot.c), which
 * puts it in place at the restart. One job per start, so nothing is freed. */
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/openpsid.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/registrymgr.h>
#include <psp2/rtc.h>
#include <psp2/sqlite.h>
#include <psp2/sysmodule.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "layout.h"
#include "memdb.h"
#include "menu.h"
#include "paths.h"
#include "probe.h"
#include "report.h"

#define LAYOUT_PREV CARD_DIR "/layout.prev.txt"
#define ICON_LAYOUT "ux0:iconlayout.ini"
#define UNDO        LOCAL_DIR "/layout_before_restore.txt"
#define THEME       LOCAL_DIR "/theme.txt"
#define CONFIG_OLD  LOCAL_DIR "/config.before.txt"
#define PLUGIN      "ur0:tai/vitaswap.skprx"

#define TEXT_SIZE   (4 * 1024 * 1024)
#define FILE_MAX    (32 * 1024 * 1024)
#define REPORT_SIZE (512 * 1024)
#define FRAME_SIZE  (2 * 1024 * 1024)           /* a multiple of 256 KB */

unsigned int _newlib_heap_size_user = 96 * 1024 * 1024;

/* ---- files ---- */

static int exists(const char *path)
{
    SceIoStat stat;

    return sceIoGetstat(path, &stat) >= 0;
}

/* a whole file with a NUL after it, or NULL */
static char *read_file(const char *path, int *size)
{
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    char *data = NULL;
    int done = 0;

    if (fd < 0)
        return NULL;

    SceOff length = sceIoLseek(fd, 0, SCE_SEEK_END);

    if (length >= 0 && length <= FILE_MAX && sceIoLseek(fd, 0, SCE_SEEK_SET) == 0)
        data = malloc((size_t)length + 1);
    while (data && done < length) {
        int n = sceIoRead(fd, data + done, (SceSize)(length - done));

        if (n <= 0) {
            free(data);
            data = NULL;
            break;
        }
        done += n;
    }
    sceIoClose(fd);
    if (data) {
        data[done] = 0;
        if (size)
            *size = done;
    }
    return data;
}

/* writes a file and reads it back */
static int write_file(const char *path, const void *data, int size)
{
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    int done = 0, ret = 0, back_size = 0;
    char *back;

    if (fd < 0)
        return fd;
    while (done < size && ret >= 0) {
        ret = sceIoWrite(fd, (const char *)data + done, size - done);
        if (ret == 0)
            ret = -1;
        done += ret > 0 ? ret : 0;
    }
    if (ret >= 0)
        ret = sceIoSyncByFd(fd, 0);
    sceIoClose(fd);
    if (ret < 0)
        return ret;
    back = read_file(path, &back_size);
    ret = back && back_size == size && memcmp(back, data, size) == 0 ? 0 : -1;
    free(back);
    return ret;
}

/* The new file is complete and checked before the old one goes. */
static int replace_file(const char *path, const void *data, int size)
{
    char temp[128];
    int ret;

    snprintf(temp, sizeof(temp), "%s.vstemp", path);
    ret = write_file(temp, data, size);
    if (ret < 0) {
        sceIoRemove(temp);
        return ret;
    }
    sceIoRemove(path);
    if (sceIoRename(temp, path) >= 0)
        return 0;
    return write_file(path, data, size);        /* the old file is gone: never leave nothing */
}

static int auto_state_on(void)
{
    int size;
    AutoState *state = (AutoState *)read_file(AUTO_STATE, &size);
    int on = state && size == (int)sizeof(*state) && state->magic == AUTO_MAGIC;

    free(state);
    return on;
}

static int save_auto_state(void)
{
    SceIoStat st;
    AutoState state;

    if (sceIoGetstat("ux0:id.dat", &st) < 0 || st.st_size <= 0)
        return -1;
    state.magic = AUTO_MAGIC;
    state.stamp = st.st_mtime;
    return write_file(AUTO_STATE, &state, sizeof(state));
}

static int clear_auto_state(void)
{
    probe_step = AUTO_STATE;
    return exists(AUTO_STATE) ? sceIoRemove(AUTO_STATE) : 0;
}

/* ---- screen ---- */

static uint32_t s_picture[UI_W * UI_H];         /* drawn here: reading display memory is slow */
static uint32_t *s_frame;
static int s_theme;

/* the page of the current job */
static const char *s_title, *s_notice;
static char s_text[4096];
static const char *s_heading;                   /* set by finish(): the job is over */
static int s_good, s_cancelled;

static int screen_init(void)
{
    SceUID block = sceKernelAllocMemBlock("display", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FRAME_SIZE, NULL);
    int ret;

    if (block < 0)
        return block;
    ret = sceKernelGetMemBlockBase(block, (void **)&s_frame);
    if (ret < 0)
        return ret;
    memset(s_frame, 0, FRAME_SIZE);

    SceDisplayFrameBuf frame = { sizeof(frame), s_frame, UI_W, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, UI_W, UI_H };

    return sceDisplaySetFrameBuf(&frame, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

static void show_page(const char *hints)
{
    if (s_heading)
        ui_result(s_picture, s_title, s_good, s_heading, s_text, hints);
    else
        ui_page(s_picture, s_title, s_text, s_notice, hints);
    memcpy(s_frame, s_picture, sizeof(s_picture));
}

/* adds to the page */
static __attribute__((format(printf, 1, 2))) void print(const char *format, ...)
{
    size_t used = strlen(s_text);
    va_list args;

    va_start(args, format);
    vsnprintf(s_text + used, sizeof(s_text) - used, format, args);
    va_end(args);
    show_page("");
}

static void clear_page(void)
{
    s_text[0] = 0;
    s_notice = NULL;
}

/* the job's last page, which main() shows */
static __attribute__((format(printf, 3, 4))) void finish(int good, const char *heading, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    vsnprintf(s_text, sizeof(s_text), format, args);
    va_end(args);
    s_heading = heading;
    s_good = good;
}

static void failed(const char *what, int code)
{
    finish(0, "Not completed", "%s (%d, 0x%08X).\nThe home screen was not changed.", what, code, code);
}

static unsigned wait_button(unsigned wanted)
{
    SceCtrlData pad;
    unsigned before = ~0u;

    for (;;) {
        sceCtrlReadBufferPositive(0, &pad, 1);

        unsigned pressed = pad.buttons & ~before & wanted;

        if (pressed)
            return pressed;
        before = pad.buttons;
    }
}

static int confirm(const char *yes)
{
    char hints[96];
    int agreed;

    snprintf(hints, sizeof(hints), CONFIRM_HINTS, yes);
    show_page(hints);
    agreed = wait_button(SCE_CTRL_CROSS | SCE_CTRL_CIRCLE) == SCE_CTRL_CROSS;
    clear_page();
    if (!agreed) {
        s_cancelled = 1;
        print("Cancelled. Nothing was changed.\n");
    }
    return agreed;
}

/* Kept on this console, not on the card: each console has its own choice. */
static void load_theme(void)
{
    char *name = read_file(THEME, NULL);

    s_theme = name && strcmp(name, "light") == 0 ? UI_LIGHT : UI_DARK;
    free(name);
    ui_set_theme(s_theme);
}

static void switch_theme(void)
{
    const char *name = s_theme == UI_DARK ? "light" : "dark";

    write_file(THEME, name, strlen(name));      /* when it fails, only the next start forgets it */
    s_theme = !s_theme;
    ui_set_theme(s_theme);
}

/* the chosen item; START leaves the app */
static int choose(const char *title, const char *note, int tone, const UiItem *items, int count)
{
    int selected = 0;

    for (;;) {
        if (items == s_menu)
            ui_menu(s_picture, title, note, tone, items, selected, HOME_HINTS);
        else
            ui_consoles(s_picture, title, note, items, selected, MENU_HINTS);
        memcpy(s_frame, s_picture, sizeof(s_picture));

        unsigned button = wait_button(SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_CROSS | SCE_CTRL_START |
                                      (items == s_menu ? SCE_CTRL_SELECT | SCE_CTRL_TRIANGLE : 0));

        if (button & SCE_CTRL_START)
            sceKernelExitProcess(0);
        if (button & SCE_CTRL_TRIANGLE)
            return MENU_COUNT;
        if (button & SCE_CTRL_CROSS)
            return selected;
        if (button & SCE_CTRL_SELECT)
            switch_theme();
        else
            selected = (selected + (button & SCE_CTRL_DOWN ? 1 : count - 1)) % count;
    }
}
/* ---- jobs ---- */

static int load_sqlite(void)
{
    static SceSqliteMallocMethods methods;
    int ret = sceSysmoduleLoadModule(SCE_SYSMODULE_SQLITE);

    if (ret < 0)
        return ret;
    methods.xMalloc = (void *(*)(int))malloc;
    methods.xRealloc = (void *(*)(void *, int))realloc;
    methods.xFree = free;
    return sceSqliteConfigMallocMethods(&methods);
}

static int no_sidecars(void)
{
    return probe_absent(APP_DB "-journal") && probe_absent(APP_DB "-wal") && probe_absent(APP_DB "-shm");
}

/* Two equal reads with no visible SQLite sidecars. Not a lock. */
static int read_live(MemDb *base, MemDb *work)
{
    for (int i = 0; i < 10; i++) {
        if (!no_sidecars()) {
            sceKernelDelayThread(500 * 1000);
            continue;
        }
        base->data = (unsigned char *)read_file(APP_DB, &base->size);
        work->data = (unsigned char *)read_file(APP_DB, &work->size);
        if (base->data && work->data && base->size == work->size &&
            memcmp(base->data, work->data, base->size) == 0 && no_sidecars())
            return 0;
        free(base->data);
        free(work->data);
        sceKernelDelayThread(500 * 1000);
    }
    return -1;
}

/* opens a copy of app.db; base is what it was made from */
static sqlite3 *open_copy(MemDb *base, MemDb *work)
{
    sqlite3 *db;
    int ret = load_sqlite();

    if (ret < 0) {
        failed("The system's SQLite did not load", ret);
        return NULL;
    }
    if (read_live(base, work) < 0) {
        failed("The home screen database is busy or unreadable. Try again", -1);
        return NULL;
    }
    ret = memdb_open(work, &db);
    if (ret != SQLITE_OK) {
        failed("The copy of the database did not open", ret);
        return NULL;
    }
    return db;
}

/* The home-screen plugin leaves a raw database copy after a normal change.
 * Export it before automatic restore; keep the old text if it is unreadable. */
static int import_pending_layout(void)
{
    MemDb mem;
    sqlite3 *db = NULL;
    char *old = NULL, *text = NULL;
    int db_size = 0, old_size = 0, ret;

    memset(&mem, 0, sizeof(mem));
    mem.data = (unsigned char *)read_file(PENDING_DB, &db_size);
    if (mem.data == NULL)
        return 0;
    mem.size = db_size;
    old = read_file(LAYOUT, &old_size);
    text = malloc(TEXT_SIZE);
    if (text == NULL) {
        free(mem.data);
        free(old);
        return -1;
    }
    ret = load_sqlite();
    if (ret >= 0) {
        ret = memdb_open(&mem, &db);
        if (ret == SQLITE_OK) {
            ret = layout_export_keep_hidden(db, old && old_size > 0 ? old : NULL, text, TEXT_SIZE);
            sqlite3_close(db);
        }
    }
    if (ret == LAYOUT_OK) {
        if (!old || strcmp(old, text) != 0) {
            if (old && replace_file(LAYOUT_PREV, old, old_size) < 0)
                ret = -1;
            else if (replace_file(LAYOUT, text, (int)strlen(text)) < 0)
                ret = -1;
        }
        if (ret == LAYOUT_OK) {
            sceIoRemove(PENDING_DB);
            sceIoSync("ux0:", 0);
        }
    }
    free(text);
    free(old);
    free(mem.data);
    return ret == LAYOUT_OK ? 0 : -1;
}

static void save_layout(void)
{
    MemDb base, work;
    char *text = malloc(TEXT_SIZE), *ini = malloc(TEXT_SIZE);
    char *old = read_file(LAYOUT, NULL);
    char *previous[] = { old, read_file(LAYOUT_PREV, NULL), NULL };
    sqlite3 *db;
    int ret = LAYOUT_BAD_TEXT;

    print("Saves THIS console's layout to the card, for both consoles.\n");
    if (!confirm("Save"))
        return;
    print("Saving...\n");
    if (text == NULL || ini == NULL) {
        failed("Not enough memory", -1);
        return;
    }
    db = open_copy(&base, &work);
    if (db == NULL)
        return;
    /* The list of hidden icons comes from the last layout that can be read. */
    for (int i = 0; i < 3 && ret == LAYOUT_BAD_TEXT; i++)
        if (previous[i] || i == 2)
            ret = layout_export(db, previous[i], text, TEXT_SIZE);
    if (ret == LAYOUT_OK)
        ret = layout_ini(db, ini, TEXT_SIZE);
    sqlite3_close(db);
    if (ret != LAYOUT_OK) {
        failed("The layout could not be read", ret);
        return;
    }
    if (old == NULL || strcmp(old, text) != 0) {
        if (old)
            ret = replace_file(LAYOUT_PREV, old, strlen(old));
        if (ret >= 0)
            ret = replace_file(LAYOUT, text, strlen(text));
        if (ret < 0) {
            failed("The layout could not be saved", ret);
            return;
        }
    }
    /* Sony's file has outdated folder pages after some moves (RESEARCH.md, F3). */
    ret = replace_file(ICON_LAYOUT, ini, strlen(ini));
    if (ret < 0) {
        failed("Saved, but iconlayout.ini could not be updated", ret);
        return;
    }
    sceIoSync("ux0:", 0);
    finish(1, "Saved", "You can turn the console off and move the card.");
}

static int install_plugin(void)
{
    int size = 0, old_size = 0, ret;
    char *plugin = read_file("app0:vitaswap.skprx", &size), *old = read_file(PLUGIN, &old_size);
    char *config = read_file(CONFIG, NULL), *changed;

    if (plugin == NULL || config == NULL)
        return -1;
    if (old == NULL || old_size != size || memcmp(old, plugin, size) != 0) {
        ret = replace_file(PLUGIN, plugin, size);
        if (ret < 0)
            return ret;
    }
    changed = malloc(strlen(config) + 256);
    if (changed == NULL)
        return -1;
    ret = config_add_kernel(config, PLUGIN, changed, strlen(config) + 256);
    if (ret <= 0)
        return ret;
    if (!exists(CONFIG_OLD)) {
        ret = write_file(CONFIG_OLD, config, strlen(config));
        if (ret < 0)
            return ret;
    }
    return replace_file(CONFIG, changed, strlen(changed));
}

static void startup_setup(void)
{
    int check = probe_install(PROBE_CHECK);
    unsigned key;

    if (check < 0) {
        print(PROBE_BLOCKED, probe_step, (unsigned)check);
        show_page(BLOCKED_HINTS);
        key = wait_button(SCE_CTRL_SQUARE | SCE_CTRL_CIRCLE);
        clear_page();
        if (key != SCE_CTRL_SQUARE) {
            s_cancelled = 1;
            print("Cancelled. Nothing was changed.");
            return;
        }
    } else {
        int on = auto_state_on();

        if (on) {
            print("%s", AUTO_ON_TEXT);
            show_page(AUTO_ON_HINTS);
        } else {
            s_notice = PROBE_NOTICE;
            print("%s", PROBE_TEXT);
            show_page(PROBE_HINTS);
        }
        key = wait_button((on ? 0 : SCE_CTRL_CROSS) | SCE_CTRL_SQUARE | SCE_CTRL_CIRCLE);
        clear_page();
        if (key == SCE_CTRL_CIRCLE) {
            s_cancelled = 1;
            print("Cancelled. Nothing was changed.");
            return;
        }
    }
    if (key == SCE_CTRL_CROSS) {
        print("Enabling automatic restore...");
        int ret = probe_install(PROBE_AUTO_ENABLE);
        if (ret < 0) {
            finish(0, "Check automatic restore", "%s\nCode: 0x%08X\nNo layout was applied.",
                   probe_step, (unsigned)ret);
            return;
        }
        ret = save_auto_state();
        if (ret < 0) {
            finish(0, "Automatic restore not saved", "The startup plugin is installed, but its "
                   "state could not be saved (%d, 0x%08X).\nAutomatic restore is off.", ret, ret);
            return;
        }
        finish(1, "Automatic restore on", "After a card swap updates the home screen, VitaSwap "
               "restores the saved layout and restarts.\nThe automatic run will not ask for confirmation.");
    } else {
        print("Disabling automatic restore...");
        int ret = clear_auto_state();
        if (ret >= 0)
            ret = probe_install(PROBE_DISABLE);
        if (ret < 0) {
            finish(0, "Check automatic restore", "%s\nCode: 0x%08X\nNo layout was applied.",
                   probe_step, (unsigned)ret);
            return;
        }
        finish(1, "Automatic restore off", "The startup plugin is disabled for the next boot.\n"
               "The manual restore plugin is unchanged.");
    }
}

enum { RESTORE_MANUAL, RESTORE_PREVIEW, RESTORE_AUTO };

static int restore_layout(const char *path, int mode)
{
    int automatic = mode == RESTORE_AUTO;
    MemDb base, work, now, now2;
    int length;
    char *text, *before = malloc(TEXT_SIZE), *after = malloc(TEXT_SIZE);
    char *ini = malloc(TEXT_SIZE);
    char problem[256] = "The layout could not be prepared";
    LayoutReport r;
    sqlite3 *db;
    int ret;

    if (automatic)
        import_pending_layout();
    text = read_file(path, &length);
    if (text == NULL) {
        finish(0, "No saved layout", "There is no file %s", path);
        return 1;
    }
    if (!length || strlen(text) != (size_t)length || length >= TEXT_SIZE) {
        failed("Invalid saved layout", -1);
        return 1;
    }
    if (before == NULL || after == NULL || ini == NULL) {
        failed("Not enough memory", -1);
        return 1;
    }
    print("Preparing...\n");
    db = open_copy(&base, &work);
    if (db == NULL)
        return 1;
    ret = layout_export(db, NULL, before, TEXT_SIZE);
    if (ret == LAYOUT_OK) {
        ret = layout_apply(db, text, &r);
        if (ret != LAYOUT_OK && r.problem)
            snprintf(problem, sizeof(problem), "The layout could not be prepared: %s", r.problem);
    }
    if (ret == LAYOUT_OK)
        ret = layout_export(db, NULL, after, TEXT_SIZE);
    if (ret == LAYOUT_OK)
        ret = layout_ini(db, ini, TEXT_SIZE);
    sqlite3_close(db);
    if (ret != LAYOUT_OK) {
        failed(problem, ret);
        return 1;
    }
    clear_page();
    if (mode == RESTORE_PREVIEW) {
        finish(1, "Startup test: preview only",
               "%s\n%d matching icons, %d missing, %d extra.\n"
               "%d duplicates would be hidden. Nothing applied.\nReopen VitaSwap to save a diagnostic report.",
               strcmp(before, after) ? "Layouts differ." : "Layouts match.", r.placed, r.missing, r.added, r.hidden);
        return 1;
    }
    if (strcmp(before, after) == 0) {
        ret = replace_file(ICON_LAYOUT, ini, strlen(ini));
        if (ret < 0) {
            failed("iconlayout.ini could not be updated", ret);
            return 1;
        }
        if (automatic) {
            ret = save_auto_state();
            if (ret < 0) {
                failed("The automatic restore state could not be saved", ret);
                return 1;
            }
            return 0;
        }
        finish(1, "Nothing to change", "This console already has this layout.");
        return 1;
    }
    if (automatic) {
        print("Restoring the saved layout...\n");
    } else {
        print("%d icons in place, %d folders, %d pages\n", r.placed, r.folders, r.pages);
        print("%d not in the saved layout, put at the end\n", r.added);
        print("%d in the saved layout, not on this console\n", r.missing);
        print("%d duplicate icons removed (no game is deleted)\n", r.hidden);
    }
    s_notice = RESTART_NOTICE;
    if (!automatic && !confirm("Apply and restart"))
        return 1;
    print("Storing the layout...\n");
    if (exists(CARD_CONFIG)) {
        finish(0, "Not supported yet", "The card has its own " CARD_CONFIG ".\nThe home screen was not changed.");
        return 1;
    }

    ret = install_plugin();
    if (ret < 0) {
        failed("The boot plugin could not be installed", ret);
        return 1;
    }
    ret = replace_file(UNDO, before, strlen(before));
    if (ret >= 0)
        ret = write_file(DB_BASE, base.data, base.size);
    if (ret >= 0)
        ret = write_file(DB_NEW ".vstemp", work.data, work.size);
    if (ret >= 0)
        ret = replace_file(ICON_LAYOUT, ini, strlen(ini));
    if (ret >= 0 && (read_live(&now, &now2) < 0 || now.size != base.size || memcmp(now.data, base.data, now.size)))
        ret = -1;
    if (ret >= 0)
        ret = sceIoRename(DB_NEW ".vstemp", DB_NEW);        /* from here on the plugin will act */
    if (ret < 0) {
        sceIoRemove(DB_NEW ".vstemp");
        failed("The new layout could not be stored", ret);
        return 1;
    }
    if (automatic && save_auto_state() < 0)
        print("Automatic restore state could not be updated.\n");
    sceIoSync("ux0:", 0);
    sceIoSync("ur0:", 0);
    print("Restarting...\n");
    ret = scePowerRequestColdReset();
    sceKernelDelayThread(10 * 1000 * 1000);
    finish(0, "Restart needed", "The layout is ready, but the restart did not happen (0x%08X).\nRestart the console now.", ret);
    return 1;
}

/* two equal reads and no journal: nothing was being written */
static void read_for_report(DiagInput *in)
{
    int again_size = 0;
    char *again;

    in->db = read_file(APP_DB, &in->db_size);
    if (in->db == NULL)
        return;
    again = read_file(APP_DB, &again_size);
    in->db_settled = again && again_size == in->db_size && memcmp(in->db, again, again_size) == 0 &&
                     !exists(APP_DB "-journal");
    free(again);
}

/* reads only; the report is the one file it writes */
static ProbeTrace *read_trace(const char *path)
{
    int size;
    ProbeTrace *trace = (ProbeTrace *)read_file(path, &size);
    if (trace && size == sizeof(*trace) && trace->magic == PROBE_MAGIC &&
        trace->status >= PROBE_TIMEOUT && trace->status <= PROBE_AUTO_REQUEST)
        return trace;
    free(trace);
    return NULL;
}

static void save_report(const char *console)
{
    DiagInput in;
    SceDateTime now;
    SceKernelOpenPsId psid;
    SceKernelSystemSwVersion version;
    char time[40], path[128];
    char *report = malloc(REPORT_SIZE);
    int ret, complete;

    if (report == NULL) {
        finish(0, "Not saved", "Not enough memory.");
        return;
    }
    print("Reading the home screen files...\n");
    memset(&in, 0, sizeof(in));
    memset(&now, 0, sizeof(now));
    memset(&version, 0, sizeof(version));
    version.size = sizeof(version);

    ret = load_sqlite();
    if (ret < 0) {
        finish(0, "Not saved", "The system's SQLite did not load (0x%08X).", ret);
        return;
    }
    sceRtcGetCurrentClockLocalTime(&now);
    snprintf(time, sizeof(time), "%04d-%02d-%02d_%02d-%02d-%02d", now.year, now.month, now.day,
             now.hour, now.minute, now.second);

    in.console = console;
    in.time = time;
    in.id_dat = read_file("ux0:id.dat", NULL);
    in.icon_layout = read_file(ICON_LAYOUT, NULL);
    in.boot_config = read_file("ur0:tai/boot_config.txt", NULL);
    in.ux0_config = read_file(CARD_CONFIG, NULL);
    in.ur0_config = read_file(CONFIG, NULL);
    read_for_report(&in);

    in.have_psid = sceKernelGetOpenPsId(&psid) >= 0;
    if (in.have_psid)
        memcpy(in.psid, &psid, sizeof(in.psid));
    in.have_account = sceRegMgrGetKeyBin("/CONFIG/NP", "account_id", &in.account, sizeof(in.account)) >= 0;
    in.have_version = sceKernelGetSystemSwVersion(&version) >= 0;
    in.version = version.version;
    in.have_rebuild_flag = sceRegMgrGetKeyInt("/CONFIG/SHELL", "appdb_rebuild_flag", &in.rebuild_flag) >= 0;

    complete = diag_report(&in, report, REPORT_SIZE) == 0;
    ProbeTrace *trace = read_trace(PROBE_LAST);
    if (trace) {
        static const char *const status[] = { "timeout", "other app", "launch requested", "launch failed",
                                              "automatic restore requested" };
        size_t used = strlen(report);
        int n = snprintf(report + used, REPORT_SIZE - used,
            "\nStartup test: %s, result 0x%08X\n"
            "Half-second samples from worker start (-1 = not seen): card=%d refresh=%d "
            "last_sidecar_or_error=%d last_db_change=%d last_id_timestamp_change=%d end=%d\n",
            status[trace->status], (unsigned)trace->error, trace->card, trace->refresh, trace->journal,
            trace->db_change, trace->stamp_change, trace->end);
        if (n < 0 || (size_t)n >= REPORT_SIZE - used) complete = 0;
    } else if (exists(PROBE_ARM) || exists(PROBE_USED)) {
        size_t used = strlen(report);
        snprintf(report + used, REPORT_SIZE - used, "\nStartup test: %s\n",
                 exists(PROBE_ARM) ? "armed, not consumed" : "consumed, no complete trace yet");
    }
    snprintf(path, sizeof(path), CARD_DIR "/report_%s_%s.txt", console, time);
    ret = exists(path) ? -1 : write_file(path, report, strlen(report));     /* never replaces an earlier one */
    if (ret < 0) {
        finish(0, "Not saved", "The report could not be written to the card (0x%08X).", ret);
        return;
    }
    finish(1, "Saved", "%s%s%s", path,
           complete ? "" : "\nThe report is INCOMPLETE. Please send it anyway: it says why.",
           in.db == NULL || in.db_settled ? "" :
           "\nThe home screen database was being written. Please wait a moment and run the report again.");
}

/* What the plugin did at the last start: a place in s_results, or -1. */
static int last_result(void)
{
    char *text = read_file(BOOT_RESULT, NULL);
    int result = -1;

    if (exists(DB_NEW)) {
        sceIoRemove(DB_NEW);
        result = RESULT_NOT_RUN;
    } else if (text) {
        result = text[0] >= BOOT_DONE && text[0] <= BOOT_FAILED ? text[0] - BOOT_DONE : BOOT_FAILED - BOOT_DONE;
    }
    sceIoRemove(BOOT_RESULT);
    return result;
}

int main(void)
{
    int result, job;

    if (screen_init() < 0)
        sceKernelExitProcess(0);
    load_theme();
    ProbeTrace *trace = read_trace(PROBE_TRACE);
    if (trace) {
        sceIoRemove(PROBE_LAST);
        if (sceIoRename(PROBE_TRACE, PROBE_LAST) >= 0) {
            if (trace->status == PROBE_REQUEST) {
                s_title = "Startup test";
                restore_layout(LAYOUT, RESTORE_PREVIEW);
                show_page(EXIT_HINTS);
                wait_button(SCE_CTRL_START);
                sceKernelExitProcess(0);
                return 0;
            }
            if (trace->status == PROBE_AUTO_REQUEST && auto_state_on()) {
                s_title = "Automatic restore";
                if (restore_layout(LAYOUT, RESTORE_AUTO) == 0) {
                    sceKernelExitProcess(0);
                    return 0;
                }
                show_page(EXIT_HINTS);
                wait_button(SCE_CTRL_START);
                sceKernelExitProcess(0);
                return 0;
            }
        }
    }
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(CARD_DIR, 0777);
    sceIoMkdir("ur0:data", 0777);
    sceIoMkdir(LOCAL_DIR, 0777);

    result = last_result();
    for (;;) {
        s_cancelled = 0;
        job = choose("VitaSwap", result < 0 ? "One home screen for both consoles" : s_results[result],
                     result < 0 ? UI_PLAIN : result == 0 ? UI_GOOD : UI_BAD, s_menu, MENU_COUNT);
        s_title = job == MENU_COUNT ? "Automatic restore" : s_menu[job].name;
        if (job == MENU_COUNT)
            startup_setup();
        else if (job == MENU_RESTORE)
            restore_layout(LAYOUT, RESTORE_MANUAL);
        else if (job == MENU_SAVE)
            save_layout();
        else if (job == MENU_UNDO)
            restore_layout(UNDO, RESTORE_MANUAL);
        else
            save_report(s_consoles[choose(s_title, "Which console is this?", UI_PLAIN, s_consoles, 2)].name);
        if (!s_cancelled)
            break;
    }
    show_page(EXIT_HINTS);
    wait_button(SCE_CTRL_START);
    sceKernelExitProcess(0);
    return 0;
}
