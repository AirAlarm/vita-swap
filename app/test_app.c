/* PC test of the boot plugin, on a made-up file system that can fail or lose
 * power at any step, and of the config.txt change. */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "config.h"

/* the parts of the kernel boot.c uses */
typedef int SceUID;
typedef unsigned SceSize;
typedef struct { int unused; } SceIoStat;
#define SCE_O_RDONLY 1
#define SCE_O_WRONLY 2
#define SCE_O_CREAT 4
#define SCE_O_TRUNC 8
#define SCE_KERNEL_START_SUCCESS 0
#define SCE_KERNEL_STOP_SUCCESS 0

#define FILES 8
#define MAX_DATA 10000

static struct { char path[64]; char data[MAX_DATA]; int size, used; } s_files[FILES];
static struct { int file, at, open; } s_open[8];
static int s_calls, s_fail_at, s_cut_at;    /* counts calls that change something */
static long long s_time;
static jmp_buf s_power;
static int s_failed;

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); s_failed++; } } while (0)

static int find(const char *path)
{
    for (int i = 0; i < FILES; i++)
        if (s_files[i].used && strcmp(s_files[i].path, path) == 0)
            return i;
    return -1;
}

static int put_file(const char *path, const char *data, int size)
{
    int i = find(path);

    for (int j = 0; i < 0 && j < FILES; j++)
        if (!s_files[j].used)
            i = j;
    strcpy(s_files[i].path, path);
    memcpy(s_files[i].data, data, size);
    s_files[i].size = size;
    s_files[i].used = 1;
    return i;
}

/* before a change: may lose power, or refuse it */
static int refuse(void)
{
    s_calls++;
    if (s_calls == s_cut_at)
        longjmp(s_power, 1);
    return s_calls == s_fail_at;
}

static int ksceIoGetstat(const char *path, SceIoStat *stat) { (void)stat; return find(path) < 0 ? -1 : 0; }

static SceUID ksceIoOpen(const char *path, int flags, int mode)
{
    int file = find(path), i = 0;

    (void)mode;
    if (flags & SCE_O_CREAT) {
        if (refuse())
            return -1;
        file = put_file(path, "", 0);
    }
    if (file < 0)
        return -1;
    while (s_open[i].open)
        i++;
    s_open[i].file = file;
    s_open[i].at = 0;
    s_open[i].open = 1;
    return i;
}

static int ksceIoClose(SceUID fd) { s_open[fd].open = 0; return 0; }

static int ksceIoRead(SceUID fd, void *buf, SceSize size)
{
    int left = s_files[s_open[fd].file].size - s_open[fd].at, n = left < (int)size ? left : (int)size;

    memcpy(buf, s_files[s_open[fd].file].data + s_open[fd].at, n);
    s_open[fd].at += n;
    return n;
}

static int ksceIoWrite(SceUID fd, const void *buf, SceSize size)
{
    if (refuse())
        return -1;
    memcpy(s_files[s_open[fd].file].data, buf, size);
    s_files[s_open[fd].file].size = size;
    return size;
}

static int ksceIoRemove(const char *path)
{
    if (refuse() || find(path) < 0)
        return -1;
    s_files[find(path)].used = 0;
    return 0;
}

/* like the console's, it does not replace an existing file */
static int ksceIoRename(const char *from, const char *to)
{
    if (refuse() || find(from) < 0 || find(to) >= 0)
        return -1;
    strcpy(s_files[find(from)].path, to);
    return 0;
}

static long long ksceKernelGetSystemTimeWide(void) { return s_time; }

#define BOOT_TEST
/* the alias attribute does not exist for Windows programs */
#define _start() unused_start(void)
#define __attribute__(x)
#include "boot.c"
#undef __attribute__

static char s_old[9000], s_new[9500];

static void reset(int fail_at, int cut_at)
{
    memset(s_files, 0, sizeof(s_files));
    memset(s_open, 0, sizeof(s_open));
    put_file(APP_DB, s_old, sizeof(s_old));
    put_file(DB_BASE, s_old, sizeof(s_old));
    put_file(DB_NEW, s_new, sizeof(s_new));
    s_calls = 0;
    s_fail_at = fail_at;
    s_cut_at = cut_at;
    s_time = 5000000;
}

static int holds(const char *path, const char *data, int size)
{
    int i = find(path);

    return i >= 0 && s_files[i].size == size && memcmp(s_files[i].data, data, size) == 0;
}
#define IS_OLD holds(APP_DB, s_old, sizeof(s_old))
#define IS_NEW holds(APP_DB, s_new, sizeof(s_new))

static int result(void) { return find(BOOT_RESULT) < 0 ? -1 : s_files[find(BOOT_RESULT)].data[0]; }

static int files_open(void)
{
    int n = 0;

    for (int i = 0; i < 8; i++)
        n += s_open[i].open;
    return n;
}

static void test_boot(void)
{
    static char other[9000];

    memset(s_old, 'o', sizeof(s_old));
    memset(s_new, 'n', sizeof(s_new));

    /* no request: not one change */
    reset(0, 0);
    s_files[find(DB_NEW)].used = 0;
    module_start(0, NULL);
    CHECK(s_calls == 0 && IS_OLD);

    reset(0, 0);
    module_start(0, NULL);
    CHECK(IS_NEW && result() == BOOT_DONE && find(DB_NEW) < 0 && holds(DB_BASE, s_old, sizeof(s_old)));
    CHECK(files_open() == 0);
    int steps = s_calls;

    /* refused: too late, a journal, a changed, longer or missing original */
    reset(0, 0);
    s_time = 60000000;
    module_start(0, NULL);
    CHECK(IS_OLD && result() == BOOT_LATE && find(DB_NEW) < 0);
    reset(0, 0);
    put_file(APP_DB "-journal", "j", 1);
    module_start(0, NULL);
    CHECK(IS_OLD && result() == BOOT_CHANGED && find(DB_NEW) < 0 && find(APP_DB "-journal") >= 0);
    memcpy(other, s_old, sizeof(other));
    other[8999] = 'x';
    for (int size = 8998; size <= 9000; size++) {
        if (size == 8999)
            continue;
        reset(0, 0);
        put_file(APP_DB, other, size);
        module_start(0, NULL);
        CHECK(holds(APP_DB, other, size) && result() == BOOT_CHANGED && find(DB_NEW) < 0 && files_open() == 0);
    }
    reset(0, 0);
    s_files[find(DB_BASE)].used = 0;
    module_start(0, NULL);
    CHECK(IS_OLD && result() == BOOT_CHANGED && files_open() == 0);

    /* any single step refused: app.db is whole, and the next boot leaves it whole */
    for (int i = 1; i <= steps; i++) {
        reset(i, 0);
        module_start(0, NULL);
        CHECK(IS_OLD || IS_NEW);
        module_start(0, NULL);
        CHECK(IS_OLD || IS_NEW);
    }
    /* power lost before any step: after the next boot app.db is the new one */
    for (int i = 1; i <= steps; i++) {
        reset(0, i);
        if (setjmp(s_power) == 0) {
            module_start(0, NULL);
            CHECK(!"power was not lost");
        }
        memset(s_open, 0, sizeof(s_open));
        s_cut_at = 0;
        module_start(0, NULL);
        CHECK(IS_NEW && find(DB_NEW) < 0);
    }
    printf("boot steps that can fail: %d\n", steps);
}

static void test_config(void)
{
    static const char plugin[] = "ur0:tai/vitaswap.skprx";
    char out[256];

    CHECK(config_add_kernel("# c\r\n*KERNEL\r\nur0:tai/a.skprx\r\n*main\r\nur0:x\r\n", plugin, out, sizeof(out)) == 1);
    CHECK(strcmp(out, "# c\r\n*KERNEL\r\nur0:tai/vitaswap.skprx\r\nur0:tai/a.skprx\r\n*main\r\nur0:x\r\n") == 0);
    CHECK(config_add_kernel(out, plugin, out, sizeof(out)) == 0);
    CHECK(config_add_kernel("*KERNEL", plugin, out, sizeof(out)) == 1);
    CHECK(strcmp(out, "*KERNEL\nur0:tai/vitaswap.skprx\n") == 0);
    /* commented out, or in another section, does not count */
    CHECK(config_add_kernel("*main\nur0:tai/vitaswap.skprx\n*KERNEL\n#ur0:tai/vitaswap.skprx\n", plugin, out, sizeof(out)) == 1);
    CHECK(strcmp(out, "*main\nur0:tai/vitaswap.skprx\n*KERNEL\nur0:tai/vitaswap.skprx\n#ur0:tai/vitaswap.skprx\n") == 0);
    CHECK(config_add_kernel("*KERNEL\n*main\n*KERNEL\n  ur0:tai/vitaswap.skprx \n", plugin, out, sizeof(out)) == 0);
    CHECK(config_add_kernel("", plugin, out, sizeof(out)) == -1);
    CHECK(config_add_kernel("#*KERNEL\n*KERNELS\n*main\n", plugin, out, sizeof(out)) == -1);
    CHECK(config_add_kernel("*KERNEL\n", plugin, out, 20) == -1);
}

int main(void)
{
    test_boot();
    test_config();
    puts(s_failed ? "TESTS FAILED" : "ALL TESTS PASSED");
    return s_failed != 0;
}
