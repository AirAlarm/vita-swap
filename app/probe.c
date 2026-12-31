/* One armed boot, one bounded worker. No SQLite, hooks, database writes or reset. */
#ifndef PROBE_TEST
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#endif
#include "probe.h"

static int same_date(const SceDateTime *a, const SceDateTime *b)
{
    return a->year == b->year && a->month == b->month && a->day == b->day &&
           a->hour == b->hour && a->minute == b->minute && a->second == b->second &&
           a->microsecond == b->microsecond;
}

/* Recovery Menu's launch heuristic. This is a background title, not a ready flag. */
static int refresh_only(void)
{
    SceInt32 ids[2];
    int count = sceAppMgrGetRunningAppIdListForShell(ids, 2);
    if (count <= 0) return 0;
    if (count != 1) return -1;
    SceUID pid = sceAppMgrGetProcessIdByAppIdForShell(ids[0]);
    char name[32];
    if (pid <= 0 || sceAppMgrGetNameById(pid, name) < 0) return 0;
    for (int i = 0; i < 10; i++)
        if (name[i] != "NPXS10079"[i]) return -1;
    return 1;
}

static int record(const ProbeTrace *trace)
{
    int fd = sceIoOpen(PROBE_TRACE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return 0;
    int ok = sceIoWrite(fd, trace, sizeof(*trace)) == (int)sizeof(*trace) && sceIoSyncByFd(fd, 0) >= 0;
    return sceIoClose(fd) >= 0 && ok && sceIoSync("ur0:", 0) >= 0;
}

static int s_monitor;

static int storage_idle(void)
{
    return probe_absent(APP_DB "-journal") && probe_absent(APP_DB "-wal") &&
           probe_absent(APP_DB "-shm");
}

static int read_auto_state(SceDateTime *stamp)
{
    AutoState state;
    SceIoStat st;
    if (sceIoGetstat(AUTO_STATE, &st) < 0 || st.st_size != (SceOff)sizeof(state))
        return 0;
    int fd = sceIoOpen(AUTO_STATE, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;
    int n = sceIoRead(fd, &state, (unsigned)sizeof(state));
    sceIoClose(fd);
    if (n != (int)sizeof(state) || state.magic != AUTO_MAGIC) return 0;
    *stamp = state.stamp;
    return 1;
}

static void observe(void)
{
    ProbeArm arm;
    ProbeTrace trace = { PROBE_MAGIC, PROBE_TIMEOUT, -1, -1, -1, -1, -1, 0, 0 };
    SceIoStat id, db, st;
    SceDateTime stamp, last_date;
    SceOff last_size = 0;
    int have_db = 0, quiet = 0, automatic = 0, saw_stamp = 0;

    s_monitor = 0;
    if (sceIoGetstat(PROBE_ARM, &st) >= 0) {
        if (st.st_size != (SceOff)sizeof(arm) || !probe_absent(PROBE_USED) ||
            sceIoRename(PROBE_ARM, PROBE_USED) < 0 ||
            sceIoSync("ur0:", 0) < 0) return;
        int fd = sceIoOpen(PROBE_USED, SCE_O_RDONLY, 0);
        if (fd < 0) return;
        int n = sceIoRead(fd, &arm, (unsigned)sizeof(arm));
        sceIoClose(fd);
        if (n != (int)sizeof(arm) || arm.magic != PROBE_MAGIC) return;
        stamp = arm.stamp;
    } else if (read_auto_state(&stamp)) {
        automatic = 1;
    } else {
        return;
    }

    int limit = automatic ? AUTO_WAIT_SAMPLES : 360;

    for (int t = 0; t < limit; t++) {
        trace.end = t;
        int refresh = refresh_only();
        if (refresh < 0 && !automatic) {
            trace.status = PROBE_BUSY;
            break;
        }
        if (refresh == 1 && trace.refresh < 0) trace.refresh = t;
        int card = sceIoGetstat("ux0:id.dat", &id) >= 0 && id.st_size > 0;
        if (card && trace.card < 0) trace.card = t;
        int change = 0;
        if (card && !same_date(&stamp, &id.st_mtime)) {
            if (trace.stamp_change < 0) trace.stamp_change = t;
            stamp = id.st_mtime;
            saw_stamp = 1;
            change = 1;
        }
        int idle = storage_idle();
        if (!idle) trace.journal = t;
        if (sceIoGetstat(APP_DB, &db) < 0 || db.st_size <= 0) {
            have_db = 0;
        } else {
            if (have_db && (last_size != db.st_size || !same_date(&last_date, &db.st_mtime))) {
                if (trace.db_change < 0) trace.db_change = t;
                change = 1;
            }
            last_date = db.st_mtime;
            last_size = db.st_size;
            have_db = 1;
        }
        if (card && idle && have_db && !change && probe_absent(DB_NEW) &&
            sceIoGetstat(LAYOUT, &st) >= 0 && st.st_size > 0 &&
            sceIoGetstat("ux0:app/VSWP00002/eboot.bin", &st) >= 0 && st.st_size > 0)
            quiet = quiet < 7 ? quiet + 1 : quiet;
        else
            quiet = 0;
        if (automatic && !saw_stamp && quiet >= 7) {
            s_monitor = 1;
            return;
        }
        int ready = automatic ? refresh >= 0 : refresh == 1;
        if (quiet >= 7 && ready && (!automatic || saw_stamp)) {
            trace.status = automatic ? PROBE_AUTO_REQUEST : PROBE_REQUEST;
            trace.error = 0;
            if (!record(&trace)) return;
            if (automatic) {
                if (refresh_only() >= 0) {
                    int result = sceAppMgrLaunchAppByUri(0xFFFFF, "psgm:play?titleid=VSWP00002");
                    if (result == 0) return;
                    trace.status = PROBE_FAILED;
                    trace.error = result;
                    record(&trace);
                }
                quiet = 0;                  /* try again after seven quiet samples */
            } else {
                if (refresh_only() != 1) {
                    trace.status = PROBE_BUSY;
                    break;
                }
                int result = sceAppMgrLaunchAppByUri(0xFFFFF, "psgm:play?titleid=VSWP00002");
                if (result == 0) return;
                trace.status = PROBE_FAILED;
                trace.error = result;
                break;
            }
        }
        if (sceKernelDelayThread(500000) < 0) break;
    }
    record(&trace);
}

static int copy_pending_db(void)
{
    SceIoStat before, after, temp;
    static unsigned char buffer[4096];
    int in = -1, out = -1, ret = -1, total = 0;

    if (!storage_idle())
        return -1;
    if (sceIoGetstat(APP_DB, &before) < 0 || before.st_size <= 0 || before.st_size > 16 * 1024 * 1024)
        return -1;
    in = sceIoOpen(APP_DB, SCE_O_RDONLY, 0);
    if (in < 0)
        return -1;
    out = sceIoOpen(PENDING_TMP, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (out < 0) {
        sceIoClose(in);
        return -1;
    }
    for (;;) {
        int n = sceIoRead(in, buffer, (unsigned)sizeof(buffer));
        if (n < 0) break;
        if (n == 0) {
            ret = 0;
            break;
        }
        int done = 0;
        while (done < n) {
            int written = sceIoWrite(out, buffer + done, (unsigned)(n - done));
            if (written <= 0) break;
            done += written;
        }
        if (done != n) break;
        total += n;
    }
    if (ret == 0 && total != (int)before.st_size)
        ret = -1;
    if (ret == 0 && sceIoSyncByFd(out, 0) < 0)
        ret = -1;
    if (sceIoClose(in) < 0 && ret == 0)
        ret = -1;
    if (sceIoClose(out) < 0 && ret == 0)
        ret = -1;
    if (ret < 0) {
        sceIoRemove(PENDING_TMP);
        return -1;
    }
    if (sceIoGetstat(APP_DB, &after) < 0 || after.st_size != before.st_size ||
        !same_date(&after.st_mtime, &before.st_mtime) || !storage_idle() ||
        sceIoGetstat(PENDING_TMP, &temp) < 0 || temp.st_size != before.st_size) {
        sceIoRemove(PENDING_TMP);
        return -1;
    }
    sceIoRemove(PENDING_DB);
    if (sceIoRename(PENDING_TMP, PENDING_DB) < 0 || sceIoSync("ux0:", 0) < 0)
        return -1;
    return 0;
}

static int watch_step(SceDateTime *last_date, SceOff *last_size, int *dirty, int *quiet)
{
    SceDateTime stamp;
    SceIoStat st;

    if (!read_auto_state(&stamp))
        return 0;
    int refresh = refresh_only();
    if (refresh < 0)
        return 1;
    if (sceIoGetstat(APP_DB, &st) < 0 || st.st_size <= 0)
        return 1;
    int changed = 0;
    if (st.st_size != *last_size || !same_date(&st.st_mtime, last_date)) {
        *last_date = st.st_mtime;
        *last_size = st.st_size;
        *dirty = 1;
        *quiet = 0;
        changed = 1;
    }
    if (!*dirty || changed)
        return 1;
    int card = sceIoGetstat("ux0:id.dat", &st) >= 0 && st.st_size > 0;
    if (refresh < 0 || !card || !storage_idle() || !probe_absent(DB_NEW)) {
        *quiet = 0;
        return 1;
    }
    if (++*quiet < 3)
        return 1;
    if (copy_pending_db() == 0) {
        *dirty = 0;
        *quiet = 0;
    } else {
        *quiet = 0;
    }
    return 1;
}

#ifndef PROBE_TEST
static SceUID worker = -1;

static void watch(void)
{
    SceIoStat st;
    SceDateTime last_date;
    SceOff last_size;
    int dirty = 0, quiet = 0;

    if (sceIoGetstat(APP_DB, &st) < 0 || st.st_size <= 0)
        return;
    last_date = st.st_mtime;
    last_size = st.st_size;
    for (;;) {
        if (!watch_step(&last_date, &last_size, &dirty, &quiet))
            return;
        if (sceKernelDelayThread(500000) < 0)
            return;
    }
}

static int run(SceSize size, void *args)
{
    (void)size; (void)args;
    observe();
    if (s_monitor)
        watch();
    return 0;
}

void _start() __attribute__((weak, alias("module_start")));
int module_start(SceSize size, const void *args)
{
    (void)size; (void)args;
    worker = sceKernelCreateThread("VitaSwapProbe", run, 0xA0, 0x4000, 0, 0, NULL);
    if (worker < 0) return SCE_KERNEL_START_NO_RESIDENT;
    if (sceKernelStartThread(worker, 0, NULL) < 0) {
        sceKernelDeleteThread(worker);
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize size, const void *args)
{
    (void)size; (void)args;
    SceUInt timeout = 1000;
    if (sceKernelWaitThreadEnd(worker, NULL, &timeout) < 0) return SCE_KERNEL_STOP_CANCEL;
    sceKernelDeleteThread(worker);
    return SCE_KERNEL_STOP_SUCCESS;
}
#endif
