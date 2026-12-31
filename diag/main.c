/* Read-only VitaSwap diagnostic for PS Vita and PS TV on 3.60/3.65.
 * It changes nothing on the console except writing the report file to the card.
 * Report content and checks live in report.c; see docs/RESEARCH.md. */
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/openpsid.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/registrymgr.h>
#include <psp2/rtc.h>
#include <psp2/sqlite.h>
#include <psp2/sysmodule.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "debugScreen.h"
#include "report.h"

#define APP_DB      "ur0:shell/db/app.db"
#define CARD_DIR    "ux0:data/vitaswap"
#define ICON_LAYOUT "ux0:iconlayout.ini"
#define FILE_MAX    (32 * 1024 * 1024)
#define REPORT_SIZE (512 * 1024)

unsigned int _newlib_heap_size_user = 96 * 1024 * 1024;

static int absent(const char *path)
{
    SceIoStat stat;

    return sceIoGetstat(path, &stat) < 0;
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

static void wait_start(void)
{
    SceCtrlData pad;

    do {
        sceCtrlReadBufferPositive(0, &pad, 1);
        sceKernelDelayThread(50 * 1000);
    } while (!(pad.buttons & SCE_CTRL_START));
}

int main(void)
{
    DiagInput in;
    SceDateTime now;
    SceKernelOpenPsId psid;
    SceKernelSystemSwVersion version;
    char time[40], path[160], *report = NULL;
    int complete, ret, again_size = 0;
    char *again;

    psvDebugScreenInit();
    psvDebugScreenPrintf("VitaSwap diagnostic\n\n");

    memset(&in, 0, sizeof(in));
    memset(&now, 0, sizeof(now));
    memset(&version, 0, sizeof(version));
    version.size = sizeof(version);

    ret = load_sqlite();
    if (ret < 0) {
        psvDebugScreenPrintf("The system's SQLite did not load (0x%08X).\n", ret);
        psvDebugScreenPrintf("\nPress START to exit.\n");
        wait_start();
        sceKernelExitProcess(0);
        return 0;
    }

    sceRtcGetCurrentClockLocalTime(&now);
    snprintf(time, sizeof(time), "%04d-%02d-%02d_%02d-%02d-%02d", now.year, now.month, now.day,
             now.hour, now.minute, now.second);

    psvDebugScreenPrintf("Reading files...\n");
    in.console = sceKernelIsPSVitaTV() ? "PSTV" : "Vita";
    in.time = time;
    in.id_dat = read_file("ux0:id.dat", NULL);
    in.icon_layout = read_file(ICON_LAYOUT, NULL);
    in.boot_config = read_file("ur0:tai/boot_config.txt", NULL);
    in.ux0_config = read_file("ux0:tai/config.txt", NULL);
    in.ur0_config = read_file("ur0:tai/config.txt", NULL);
    in.db = read_file(APP_DB, &in.db_size);
    if (in.db != NULL) {
        again = read_file(APP_DB, &again_size);
        in.db_settled = again && again_size == in.db_size && memcmp(in.db, again, again_size) == 0 &&
                         absent(APP_DB "-journal") && absent(APP_DB "-wal") && absent(APP_DB "-shm");
        free(again);
    }

    in.have_psid = sceKernelGetOpenPsId(&psid) >= 0;
    if (in.have_psid)
        memcpy(in.psid, &psid, sizeof(in.psid));
    in.have_account = sceRegMgrGetKeyBin("/CONFIG/NP", "account_id", &in.account, sizeof(in.account)) >= 0;
    in.have_version = sceKernelGetSystemSwVersion(&version) >= 0;
    in.version = version.version;
    in.have_rebuild_flag = sceRegMgrGetKeyInt("/CONFIG/SHELL", "appdb_rebuild_flag", &in.rebuild_flag) >= 0;

    report = malloc(REPORT_SIZE);
    if (report == NULL) {
        psvDebugScreenPrintf("Not enough memory.\n");
        psvDebugScreenPrintf("\nPress START to exit.\n");
        wait_start();
        sceKernelExitProcess(0);
        return 0;
    }
    complete = diag_report(&in, report, REPORT_SIZE) == 0;

    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(CARD_DIR, 0777);
    snprintf(path, sizeof(path), CARD_DIR "/report_%s_%s.txt", in.console, time);
    if (absent(path))
        ret = write_file(path, report, (int)strlen(report));
    else
        ret = -1;                       /* never replace an earlier report */
    if (ret == 0) {
        psvDebugScreenPrintf("\n%s\nReport saved to:\n%s\n", complete ? "Report complete." : "Report is INCOMPLETE, send it anyway:",
                             path);
    } else {
        psvDebugScreenPrintf("\nThe report could not be written to the card (0x%08X).\n", ret);
    }
    psvDebugScreenPrintf("\nThe report lists installed title IDs. Review it before sharing.\n"
                         "The home screen, id.dat and config files were not changed.\n"
                         "\nCopy the file off the card and send it.\n"
                         "\nPress START to exit.\n");
    wait_start();
    sceKernelExitProcess(0);
    return 0;
}
