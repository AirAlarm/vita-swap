/* vitaswap.skprx: puts the database the VitaSwap app prepared in place, before
 * SceShell opens it. Without a prepared database it does nothing at all.
 *
 * With Enso, taiHEN loads this before SceShell starts, so the work is done in
 * module_start itself. The idea of swapping files at early boot, and the time
 * limit, come from PS-Vita-Recovery-Menu-Project (MIT). */
#ifndef BOOT_TEST
#include <psp2kern/io/fcntl.h>
#include <psp2kern/io/stat.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/threadmgr.h>
#endif
#include "paths.h"

#define EARLY_BOOT_US (45LL * 1000 * 1000)      /* later, SceShell may have app.db open */

static char s_a[4096], s_b[4096];

static int exists(const char *path)
{
    SceIoStat stat;

    return ksceIoGetstat(path, &stat) >= 0;
}

static int same_files(const char *path_a, const char *path_b)
{
    SceUID a = ksceIoOpen(path_a, SCE_O_RDONLY, 0), b = ksceIoOpen(path_b, SCE_O_RDONLY, 0);
    int same = a >= 0 && b >= 0, n = 1;

    while (same && n > 0) {
        n = ksceIoRead(a, s_a, sizeof(s_a));
        same = n >= 0 && ksceIoRead(b, s_b, sizeof(s_b)) == n;
        for (int i = 0; same && i < n; i++)
            same = s_a[i] == s_b[i];
    }
    if (a >= 0)
        ksceIoClose(a);
    if (b >= 0)
        ksceIoClose(b);
    return same;
}

static char swap(void)
{
    if (ksceKernelGetSystemTimeWide() > EARLY_BOOT_US)
        return BOOT_LATE;
    /* No app.db: power was lost between the two steps below, so finish the job. */
    if (exists(APP_DB)) {
        /* The new database was made from DB_BASE. If app.db has changed since, for
         * example by an installation, the new one would undo that. */
        if (exists(APP_DB "-journal") || !same_files(APP_DB, DB_BASE))
            return BOOT_CHANGED;
        if (ksceIoRemove(APP_DB) < 0)
            return BOOT_FAILED;
    }
    if (ksceIoRename(DB_NEW, APP_DB) < 0) {
        ksceIoRename(DB_BASE, APP_DB);          /* the same bytes as the one removed */
        return BOOT_FAILED;
    }
    return BOOT_DONE;
}

void _start() __attribute__((weak, alias("module_start")));
int module_start(SceSize argc, const void *args)
{
    (void)argc; (void)args;
    if (exists(DB_NEW)) {
        char result = swap();
        SceUID fd;

        if (result != BOOT_DONE)
            ksceIoRemove(DB_NEW);               /* never tried again at the next boot */
        fd = ksceIoOpen(BOOT_RESULT, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
        if (fd >= 0) {
            ksceIoWrite(fd, &result, 1);
            ksceIoClose(fd);
        }
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args)
{
    (void)argc; (void)args;
    return SCE_KERNEL_STOP_SUCCESS;
}
