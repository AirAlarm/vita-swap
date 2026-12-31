/* Simulate Vita I/O and time; run the real installer and boot worker. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "paths.h"

typedef int SceUID;
typedef unsigned SceSize;
typedef int SceInt32;
typedef long long SceOff;
typedef struct { int year, month, day, hour, minute, second, microsecond; } SceDateTime;
typedef struct { SceDateTime st_mtime; SceOff st_size; } SceIoStat;
enum { SCE_O_RDONLY=1, SCE_O_WRONLY=2, SCE_O_CREAT=4, SCE_O_TRUNC=8, SCE_O_EXCL=16 };
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); failures++; } } while (0)

static int sceIoGetstat(const char *path, SceIoStat *st);
#include "probe.h"
#ifdef CHECK_TAIHEN
#include <taihen/parser.h>
static void count_plugin(const char *name, void *param)
{
    int *counts = param;
    if (!strcmp(name, "ur0:tai/henkaku.suprx")) counts[0]++;
    else if (!strcmp(name, SHELL_PLUGIN)) counts[1]++;
    else CHECK(!"unexpected main plugin");
}
#endif

static struct File {char name[100], data[4096]; int size, pos, flags;} files[24];
static int edits, cut, tick, launches, busy, changed, no_card, other_app, sync_error, launch_error;
static int refresh_start, refresh_end, db_changed, launch_after;
static const char *stat_error;
static jmp_buf power;
static const char original[] = "*KERNEL\r\nur0:tai/vitaswap.skprx\r\n*main\r\nur0:tai/henkaku.suprx";

static int find(const char *name)
{
    for (int i = 0; i < 24; i++)
        if (!strcmp(files[i].name, name)) return i;
    return -1;
}

static void step(void)
{
    if (++edits == cut) longjmp(power, 1);
}

static int put(const char *name, const void *data, int n)
{
    int i = find(name);
    if (i < 0) i = find("");
    if (i < 0 || n >= 4096) abort();
    strcpy(files[i].name, name);
    memcpy(files[i].data, data, n);
    files[i].data[n] = 0;
    files[i].size = n;
    return i;
}

static int sceIoGetstat(const char *path, SceIoStat *st)
{
    memset(st, 0, sizeof(*st));
    if (stat_error && !strcmp(path, stat_error)) return -12345;
    if (no_card && !strncmp(path, "ux0:", 4)) return -1;
    if (!strcmp(path, APP_DB "-journal") && tick < busy) return 0;
    int i = find(path);
    if (i < 0) return VS_NOENT;
    st->st_size = files[i].size;
    st->st_mtime.year = 2026;
    st->st_mtime.second = tick >= (!strcmp(path, APP_DB) ? db_changed : changed);
    return 0;
}

static int sceIoOpen(const char *path, int flags, int mode)
{
    /* VitaSDK psp2common/kernel/iofilemgr.h: unsafe homebrew must set system bits. */
    if ((flags & SCE_O_CREAT) && (mode & 0006) != 0006)
        return (int)0x80010016;
    int i = find(path);
    if (flags & SCE_O_WRONLY) {
        CHECK(!strncmp(path, LOCAL_DIR "/", strlen(LOCAL_DIR)+1) ||
              !strcmp(path, CONFIG) || !strcmp(path, SHELL_PLUGIN) ||
              !strcmp(path, PENDING_DB) || !strcmp(path, PENDING_TMP));
        if (i >= 0 && (flags & SCE_O_EXCL)) return -1;
        if (i < 0 && !(flags & SCE_O_CREAT)) return -1;
        if (i < 0 || (flags & SCE_O_TRUNC)) {
            step();
            i = put(path, "", 0);
        }
    }
    if (i < 0) return VS_NOENT;
    files[i].pos = 0;
    files[i].flags = flags;
    return i;
}
static int sceIoClose(int fd) { (void)fd; return 0; }
static int sceIoSyncByFd(int fd, int flags) { (void)fd; (void)flags; return sync_error; }
static int sceIoSync(const char *dev, int flags)
{
    CHECK(!strcmp(dev, "ur0:") || !strcmp(dev, "ux0:"));
    (void)flags;
    return sync_error;
}
static int sceIoRead(int fd, void *out, unsigned size)
{
    struct File *f = &files[fd];
    int n = f->size - f->pos;
    if (n > (int)size) n = size;
    memcpy(out, f->data + f->pos, n);
    f->pos += n;
    return n;
}
static int sceIoPwrite(int fd, const void *src, unsigned size, SceOff offset)
{
    struct File *f = &files[fd];
    if (offset < 0 || offset + size >= 4096 || !(f->flags & SCE_O_WRONLY)) abort();
    for (unsigned i = 0; i < size; i++) {
        step();
        f->data[offset+i] = ((const char *)src)[i];
        if (offset+i >= f->size) f->size = offset + i + 1;
    }
    f->data[f->size] = 0;
    return size;
}
static int sceIoWrite(int fd, const void *src, unsigned size)
{
    int n = sceIoPwrite(fd, src, size, files[fd].pos);
    files[fd].pos += n;
    return n;
}
static int sceIoRemove(const char *path)
{
    int i = find(path);
    if (i < 0) return VS_NOENT;
    CHECK(!strncmp(path, LOCAL_DIR "/", strlen(LOCAL_DIR)+1) || !strcmp(path, SHELL_PLUGIN) ||
          !strcmp(path, PENDING_DB) || !strcmp(path, PENDING_TMP));
    step();
    files[i].name[0] = 0;
    return 0;
}
static int sceIoRename(const char *from, const char *to)
{
    int i = find(from);
    if (i < 0 || find(to) >= 0) return -1;
    CHECK(!strncmp(from, LOCAL_DIR "/", strlen(LOCAL_DIR)+1) || !strcmp(from, SHELL_PLUGIN) ||
          !strcmp(from, PENDING_DB) || !strcmp(from, PENDING_TMP));
    CHECK(!strncmp(to, LOCAL_DIR "/", strlen(LOCAL_DIR)+1) || !strcmp(to, SHELL_PLUGIN) ||
          !strcmp(to, PENDING_DB) || !strcmp(to, PENDING_TMP));
    step();
    strcpy(files[i].name, to);
    return 0;
}
static int sceKernelDelayThread(unsigned us) { CHECK(us == 500000); tick++; return 0; }
static int sceAppMgrGetRunningAppIdListForShell(int *id, int count)
{
    CHECK(count >= 2);
    *id = 1;
    return other_app ? 2 : (tick >= refresh_start && tick < refresh_end);
}
static int sceAppMgrGetProcessIdByAppIdForShell(int id) { return id; }
static int sceAppMgrGetNameById(int pid, char *out) { (void)pid; strcpy(out, "NPXS10079"); return 0; }
static int sceAppMgrLaunchAppByUri(int flags, const char *uri)
{
    CHECK(flags == 0xFFFFF && !strcmp(uri, "psgm:play?titleid=VSWP00002"));
    CHECK(find(PROBE_ARM) < 0 && find(PROBE_TRACE) >= 0);
    if (tick < launch_after)
        return -12345;
    launches++;
    return launch_error;
}

#define PROBE_TEST
#include "probe_install.c"
#include "probe.c"

static void reset(void)
{
    memset(files, 0, sizeof(files));
    edits = tick = launches = busy = no_card = other_app = sync_error = launch_error = launch_after = 0;
    changed = db_changed = 1000;
    refresh_start = 2;
    refresh_end = 360;
    stat_error = NULL;
    put(CONFIG, original, strlen(original));
    put("app0:vitaswap.suprx", "shell", 5);
    put("ux0:app/VSWP00002/eboot.bin", "app", 3);
    put(LAYOUT, "layout", 6);
    put(APP_DB, "db", 2);
    put("ux0:id.dat", "id", 2);
}
static void auto_state(int second)
{
    AutoState state;
    memset(&state, 0, sizeof(state));
    state.magic = AUTO_MAGIC;
    state.stamp.year = 2026;
    state.stamp.second = second;
    put(AUTO_STATE, &state, sizeof(state));
}

static void test_auto_restore(void)
{
    reset();
    observe();
    CHECK(!launches && find(PROBE_TRACE) < 0 && find(PROBE_USED) < 0);

    reset(); auto_state(0);
    observe();
    CHECK(!launches && find(PROBE_TRACE) < 0 && find(PROBE_USED) < 0);

    reset(); auto_state(0); changed = 176; db_changed = 179; busy = 181;
    refresh_start = 180; refresh_end = 200;
    observe();
    CHECK(launches == 1 && find(PROBE_TRACE) >= 0 && find(PROBE_USED) < 0);
    ProbeTrace trace;
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.status == PROBE_AUTO_REQUEST && trace.refresh == 180 &&
          trace.db_change == 179 && trace.stamp_change == 176 && trace.end == 187);

    /* launch is refused until the console is ready: retry after quiet samples */
    reset(); auto_state(0); changed = 176; db_changed = 179; busy = 181;
    launch_after = 500;
    observe();
    CHECK(launches == 1 && find(PROBE_TRACE) >= 0);
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.status == PROBE_AUTO_REQUEST && trace.error == 0 && trace.end == 502);

    /* a stamp change alone is enough: no refresh task is needed */
    reset(); auto_state(0); changed = 176; db_changed = 1000; busy = 181;
    refresh_start = refresh_end = 0;
    observe();
    CHECK(launches == 1);
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.status == PROBE_AUTO_REQUEST && trace.refresh == -1 && trace.end == 187);

    /* app.db change without a stamp change: clean boot, start monitoring, no trace */
    reset(); auto_state(0); changed = 1000; db_changed = 179; busy = 181;
    observe();
    CHECK(!launches && find(PROBE_TRACE) < 0);

    /* another foreground app blocks launch until timeout */
    reset(); auto_state(0); changed = 176; db_changed = 179; busy = 181;
    other_app = 1;
    observe();
    CHECK(!launches && find(PROBE_TRACE) >= 0);
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.status == PROBE_TIMEOUT && trace.end == AUTO_WAIT_SAMPLES - 1);

    reset(); auto_state(0); changed = 176; db_changed = 179; busy = 181;
    no_card = 1;
    observe();
    CHECK(!launches && find(PROBE_TRACE) >= 0);
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.status == PROBE_TIMEOUT && trace.end == AUTO_WAIT_SAMPLES - 1);

    reset(); auto_state(0); changed = 176; db_changed = 179; busy = 181;
    launch_after = AUTO_WAIT_SAMPLES + 1;
    observe();
    CHECK(!launches && find(PROBE_TRACE) >= 0);
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.status == PROBE_FAILED && trace.error == -12345 && trace.end == AUTO_WAIT_SAMPLES - 1);

    reset(); put(AUTO_STATE, "bad", 3);
    observe();
    CHECK(!launches && !tick && find(PROBE_TRACE) < 0);
}

static void test_auto_save(void)
{
    SceIoStat st;
    SceDateTime last;
    SceOff last_size;
    int dirty = 0, quiet = 0;

    reset(); auto_state(0); refresh_start = 0; refresh_end = 360; busy = 0;
    CHECK(sceIoGetstat(APP_DB, &st) == 0);
    last = st.st_mtime; last_size = st.st_size;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && !dirty && find(PENDING_DB) < 0);

    db_changed = 10; tick = 10;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && dirty && quiet == 0);
    for (int i = 0; i < 2; i++) {
        tick++;
        CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && dirty);
        CHECK(find(PENDING_DB) < 0);
    }
    tick++;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1);
    CHECK(!dirty && quiet == 0 && find(PENDING_DB) >= 0 && find(PENDING_TMP) < 0);
    CHECK(!strcmp(files[find(PENDING_DB)].data, "db") && files[find(PENDING_DB)].size == 2);

    reset(); auto_state(0); refresh_start = 0; refresh_end = 360; busy = 100; db_changed = 10;
    CHECK(sceIoGetstat(APP_DB, &st) == 0);
    last = st.st_mtime; last_size = st.st_size; dirty = quiet = 0;
    tick = 10;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && dirty);
    for (int i = 0; i < 5; i++) {
        tick++;
        CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && quiet == 0 && find(PENDING_DB) < 0);
    }

    reset(); auto_state(0); refresh_start = 0; refresh_end = 360; db_changed = 10;
    put(DB_NEW, "new", 3);
    CHECK(sceIoGetstat(APP_DB, &st) == 0);
    last = st.st_mtime; last_size = st.st_size; dirty = quiet = 0;
    tick = 10;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && dirty);
    for (int i = 0; i < 5; i++) {
        tick++;
        CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && quiet == 0 && find(PENDING_DB) < 0);
    }

    reset(); auto_state(0); refresh_start = 0; refresh_end = 360; db_changed = 10; no_card = 1;
    CHECK(sceIoGetstat(APP_DB, &st) == 0);
    last = st.st_mtime; last_size = st.st_size; dirty = quiet = 0;
    tick = 10;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && dirty);
    tick++;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && quiet == 0 && find(PENDING_DB) < 0);

    reset(); auto_state(0); refresh_start = 0; refresh_end = 360; db_changed = 10; other_app = 1;
    CHECK(sceIoGetstat(APP_DB, &st) == 0);
    last = st.st_mtime; last_size = st.st_size; dirty = quiet = 0;
    tick = 10;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1 && find(PENDING_DB) < 0);

    reset(); auto_state(0); refresh_start = 0; refresh_end = 360; db_changed = 10;
    CHECK(sceIoGetstat(APP_DB, &st) == 0);
    last = st.st_mtime; last_size = st.st_size; dirty = quiet = 0;
    tick = 10;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 1);
    files[find(AUTO_STATE)].name[0] = 0;
    CHECK(watch_step(&last, &last_size, &dirty, &quiet) == 0);
}

static void test_preflight(void)
{
    static const char *paths[] = { CONFIG, CARD_CONFIG, DB_NEW, PROBE_ARM, "ux0:id.dat", LAYOUT,
                                   "app0:vitaswap.suprx", PROBE_BACKUP, SHELL_PLUGIN };
    reset();
    CHECK(probe_install(PROBE_CHECK) == 0 && !edits);
    CHECK(probe_install(PROBE_AUTO_ENABLE) == 0 && find(PROBE_ARM) < 0 && find(PROBE_BACKUP) >= 0);
    reset();
    CHECK(probe_install(PROBE_CHECK) == 0 && !edits);
    int result = probe_install(PROBE_ENABLE);
    if (result < 0)
        printf("Startup install: %s, 0x%08X\n", probe_step, (unsigned)result);
    CHECK(result == 0 && find(PROBE_BACKUP) >= 0 && find(PROBE_ARM) >= 0);
    if (result == 0) {
        observe();
        CHECK(find(PROBE_TRACE) >= 0 && launches == 1);
    }
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        reset();
        stat_error = paths[i];
        CHECK(probe_install(PROBE_CHECK) == -12345);
        CHECK(strstr(probe_step, paths[i]) != NULL && !edits);
        CHECK(probe_install(PROBE_ENABLE) == -12345 && !edits);
    }
    reset();
    put(PROBE_ARM, "test", 4);
    CHECK(probe_install(PROBE_CHECK) < 0 && strstr(probe_step, PROBE_ARM) && !edits);
    reset();
    sync_error = -9876;
    CHECK(probe_install(PROBE_ENABLE) == -9876 && strstr(probe_step, PROBE_BACKUP));
    CHECK(find(PROBE_ARM) < 0 && !strcmp(files[find(CONFIG)].data, original));
}
static void upgrade_state(const char *old, const char *newp)
{
    char cfg[512];
    reset();
    snprintf(cfg, sizeof(cfg), "%s\n*main\n ur0:tai/vitaswap.suprx\n", original);
    put(CONFIG, cfg, strlen(cfg));
    put(PROBE_BACKUP, original, strlen(original));
    put(SHELL_PLUGIN, old, strlen(old));
    put("app0:vitaswap.suprx", newp, strlen(newp));
}
static void test_plugin_upgrade(void)
{
    upgrade_state("oldprobe", "newprobe");
    CHECK(probe_install(PROBE_CHECK) == 0 && !edits);
    CHECK(probe_install(PROBE_ENABLE) == 0);
    CHECK(find(SHELL_PLUGIN) >= 0 && !strcmp(files[find(SHELL_PLUGIN)].data, "newprobe"));
    CHECK(find(PROBE_OLD) >= 0 && !strcmp(files[find(PROBE_OLD)].data, "oldprobe"));
    CHECK(find(PROBE_ARM) >= 0);
    CHECK(find(PROBE_BACKUP) >= 0 && !strcmp(files[find(PROBE_BACKUP)].data, original));
    reset();
    put(SHELL_PLUGIN, "other", 5);
    CHECK(probe_install(PROBE_CHECK) < 0 && find(PROBE_OLD) < 0 && !edits);
    upgrade_state("oldprobe", "newprobe");
    CHECK(probe_install(PROBE_ENABLE) == 0);
    int steps = edits;
    for (int c = 1; c <= steps; c++) {
        upgrade_state("oldprobe", "newprobe");
        cut = c;
        if (!setjmp(power)) {
            probe_install(PROBE_ENABLE);
            CHECK(!"missed upgrade power cut");
        }
        CHECK(find(PROBE_ARM) < 0);
        CHECK(find(PROBE_BACKUP) >= 0 && !strcmp(files[find(PROBE_BACKUP)].data, original));
        int i = find(SHELL_PLUGIN);
        if (i >= 0)
            CHECK(!strcmp(files[i].data, "oldprobe") || !strcmp(files[i].data, "newprobe"));
        cut = 0;
        CHECK(probe_install(PROBE_ENABLE) == 0);
        CHECK(find(SHELL_PLUGIN) >= 0 && !strcmp(files[find(SHELL_PLUGIN)].data, "newprobe"));
        CHECK(find(PROBE_ARM) >= 0);
    }
    printf("Upgrade power cuts checked: %d\n", steps);
    cut = 0;
}
static void test_registration(void)
{
    reset();
    CHECK(probe_install(1) == 0);
    int steps = edits;
    CHECK(find(PROBE_ARM) >= 0);
    CHECK(!strcmp(files[find(CONFIG)].data, "*KERNEL\r\nur0:tai/vitaswap.skprx\r\n*main\r\nur0:tai/henkaku.suprx\n*main\n ur0:tai/vitaswap.suprx\n"));
    CHECK(probe_install(0) == 0 && find(PROBE_ARM) < 0);
    CHECK(strstr(files[find(CONFIG)].data, "\n#ur0:tai/vitaswap.suprx\n") != NULL);
    CHECK(probe_install(1) == 0);
    CHECK(files[find(CONFIG)].size == (int)strlen(original)+ (int)strlen("\n*main\n ur0:tai/vitaswap.suprx\n"));
    struct File *config = &files[find(CONFIG)];
    strcat(config->data, "*OTHER\nur0:tai/another.suprx\n");
    config->size = strlen(config->data);
    CHECK(probe_install(0) == 0 && find(PROBE_ARM) < 0);
    CHECK(strstr(config->data, "\n#ur0:tai/vitaswap.suprx\n*OTHER\nur0:tai/another.suprx\n") != NULL);
    observe();
    CHECK(!launches);

    for (cut = 1; cut <= steps; cut++) {
        reset();
        if (!setjmp(power)) {
            probe_install(1);
            CHECK(!"missed power cut");
        }
        const char *cfg = files[find(CONFIG)].data;
        CHECK(!strncmp(cfg, original, strlen(original)));
#ifdef CHECK_TAIHEN
        int counts[2] = {0};
        CHECK(taihen_config_validate(cfg) == 0);
        taihen_config_parse(cfg, "main", count_plugin, counts);
        CHECK(counts[0] == 1 && counts[1] == !!strstr(cfg, "\n ur0:"));
#endif
        if (strstr(cfg, "\n ur0:")) {
            CHECK(strstr(cfg, "\n*main\n ur0:tai/vitaswap.suprx\n") != NULL);
            CHECK(find(SHELL_PLUGIN) >= 0 && find(PROBE_BACKUP) >= 0);
        }
        CHECK(find(PROBE_ARM) < 0);
    }
    printf("Install power cuts checked: %d\n", steps);
    cut = 0;
    reset(); put(CARD_CONFIG, "*main", 5);
    CHECK(probe_install(1) < 0 && !edits);
    reset(); put(CONFIG, "*!main\n", 7);
    CHECK(probe_install(1) < 0 && !edits);
    reset(); put(SHELL_PLUGIN, "other", 5);
    CHECK(probe_install(1) < 0 && find(PROBE_ARM) < 0);
    reset(); CHECK(!probe_install(1));
    CHECK(probe_install(1) < 0);
    CHECK(!probe_install(0));
    observe();
    CHECK(!launches);
}
static void test_swap_window(void)
{
    /* Fat trace through sample 189; task duration was not captured by 0.13. */
    for (int i = 0; i < 5; i++) {
        reset();
        CHECK(!probe_install(PROBE_ENABLE));
        changed = 176;
        db_changed = 179;
        busy = 181;
        refresh_start = 189;
        refresh_end = 190;
        if (i == 1) busy = 184;             /* only six quiet samples */
        if (i == 2) refresh_end = 189;      /* no task */
        if (i == 3) other_app = 1;
        if (i == 4) db_changed = 189;       /* new write at decision */
        observe();
        int index = find(PROBE_TRACE);
        CHECK(index >= 0);
        if (index < 0) continue;
        ProbeTrace trace;
        memcpy(&trace, files[index].data, sizeof(trace));
        if (!i) {
            printf("Brief task: status=%d card=%d refresh=%d journal=%d db=%d stamp=%d end=%d launches=%d\n",
                   trace.status, trace.card, trace.refresh, trace.journal, trace.db_change,
                   trace.stamp_change, trace.end, launches);
            CHECK(trace.status == PROBE_REQUEST && trace.end == 189 && launches == 1);
        } else {
            CHECK(!launches && trace.status == (i == 3 ? PROBE_BUSY : PROBE_TIMEOUT));
        }
        observe();
        CHECK(launches == (i == 0));
    }
}

static void test_worker(void)
{
    reset(); observe();
    CHECK(!launches && !edits && !tick);
    CHECK(!probe_install(1));
    busy = 9; changed = db_changed = 5;
    observe();
    CHECK(launches == 1 && tick >= 15);
    ProbeTrace trace;
    memcpy(&trace, files[find(PROBE_TRACE)].data, sizeof(trace));
    CHECK(trace.refresh == 2 && trace.card == 0 && trace.journal == 8 &&
          trace.stamp_change == 5 && trace.db_change == 5 && trace.end == 15);
    observe();
    CHECK(launches == 1);
    for (int i = 0; i < 7; i++) {
        reset(); CHECK(!probe_install(1));
        if (i == 0) no_card = 1;
        if (i == 1) busy = 9999;
        if (i == 2) other_app = 1;
        if (i == 3) sync_error = -1;
        if (i == 4) put(APP_DB "-wal", "w", 1);
        if (i == 5) put(PROBE_ARM, "bad", 3);
        if (i == 6) put(DB_NEW, "new", 3);
        observe();
        CHECK(!launches && tick <= 360);
    }
    reset(); CHECK(!probe_install(1)); launch_error = -5;
    observe(); observe();
    CHECK(launches == 1);
    int steps = edits;
    reset(); CHECK(!probe_install(1));
    int before = edits;
    for (int i = before + 1; i <= steps; i++) {
        reset(); CHECK(!probe_install(1)); launch_error = -5;
        cut = i;
        if (!setjmp(power)) {
            observe();
            CHECK(!"missed worker power cut");
        }
        cut = 0;
        observe(); observe();
        CHECK(launches <= 1);
    }
    printf("Worker power cuts checked: %d\n", steps - before);
}
int main(void)
{
    test_preflight();
    if (failures) return 1;
    test_auto_restore();
    if (failures) return 1;
    test_auto_save();
    if (failures) return 1;
    test_plugin_upgrade();
    if (failures) return 1;
    test_registration();
    test_swap_window();
    test_worker();
    return failures != 0;
}
