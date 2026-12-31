/* An SQLite file layer over one buffer in memory. It has no way to write, so
 * SQLite cannot touch the console's app.db whatever the report asks of it. */
#include <string.h>
#include <sqlite3.h>
#include "report.h"

static const unsigned char *s_db;
static int s_size;

static int mem_close(sqlite3_file *f) { (void)f; return SQLITE_OK; }

static int mem_read(sqlite3_file *f, void *buf, int amount, sqlite3_int64 offset)
{
    int have = 0;

    (void)f;
    if (offset < s_size)
        have = s_size - offset < amount ? (int)(s_size - offset) : amount;
    if (have > 0)
        memcpy(buf, s_db + offset, have);
    if (have == amount)
        return SQLITE_OK;
    memset((char *)buf + have, 0, amount - have);
    return SQLITE_IOERR_SHORT_READ;
}

static int mem_write(sqlite3_file *f, const void *buf, int amount, sqlite3_int64 offset)
{
    (void)f; (void)buf; (void)amount; (void)offset;
    return SQLITE_READONLY;
}

static int mem_truncate(sqlite3_file *f, sqlite3_int64 size) { (void)f; (void)size; return SQLITE_READONLY; }
static int mem_sync(sqlite3_file *f, int flags) { (void)f; (void)flags; return SQLITE_OK; }
static int mem_size(sqlite3_file *f, sqlite3_int64 *size) { (void)f; *size = s_size; return SQLITE_OK; }
static int mem_lock(sqlite3_file *f, int level) { (void)f; (void)level; return SQLITE_OK; }
static int mem_reserved(sqlite3_file *f, int *out) { (void)f; *out = 0; return SQLITE_OK; }
static int mem_control(sqlite3_file *f, int op, void *arg) { (void)f; (void)op; (void)arg; return SQLITE_NOTFOUND; }
static int mem_sector(sqlite3_file *f) { (void)f; return 512; }
static int mem_device(sqlite3_file *f) { (void)f; return 0; }

static const sqlite3_io_methods s_methods = {
    1, mem_close, mem_read, mem_write, mem_truncate, mem_sync, mem_size, mem_lock, mem_lock,
    mem_reserved, mem_control, mem_sector, mem_device
};

static int mem_open(sqlite3_vfs *vfs, const char *name, sqlite3_file *f, int flags, int *out)
{
    (void)vfs; (void)name;
    f->pMethods = NULL;
    if (!(flags & SQLITE_OPEN_MAIN_DB) || (flags & SQLITE_OPEN_READWRITE))
        return SQLITE_CANTOPEN;
    f->pMethods = &s_methods;
    if (out)
        *out = flags;
    return SQLITE_OK;
}

static int mem_delete(sqlite3_vfs *vfs, const char *name, int sync) { (void)vfs; (void)name; (void)sync; return SQLITE_READONLY; }
static int mem_access(sqlite3_vfs *vfs, const char *name, int flags, int *out) { (void)vfs; (void)name; (void)flags; *out = 0; return SQLITE_OK; }

static int mem_path(sqlite3_vfs *vfs, const char *name, int size, char *out)
{
    (void)vfs;
    if ((int)strlen(name) >= size)
        return SQLITE_CANTOPEN;
    strcpy(out, name);
    return SQLITE_OK;
}

/* nothing is written, so neither randomness nor the time matters */
static int mem_random(sqlite3_vfs *vfs, int size, char *out) { (void)vfs; memset(out, 0, size); return size; }
static int mem_sleep(sqlite3_vfs *vfs, int us) { (void)vfs; return us; }
static int mem_time(sqlite3_vfs *vfs, double *out) { (void)vfs; *out = 2440587.5; return SQLITE_OK; }
static int mem_error(sqlite3_vfs *vfs, int size, char *out) { (void)vfs; if (size > 0) out[0] = 0; return 0; }

int memvfs_set(const void *db, int size)
{
    static sqlite3_vfs vfs;

    s_db = db;
    s_size = size;
    if (vfs.zName)
        return SQLITE_OK;
    vfs.iVersion = 1;
    vfs.szOsFile = sizeof(sqlite3_file);
    vfs.mxPathname = 64;
    vfs.xOpen = mem_open;
    vfs.xDelete = mem_delete;
    vfs.xAccess = mem_access;
    vfs.xFullPathname = mem_path;
    vfs.xRandomness = mem_random;
    vfs.xSleep = mem_sleep;
    vfs.xCurrentTime = mem_time;
    vfs.xGetLastError = mem_error;
    vfs.zName = MEMVFS_NAME;
    return sqlite3_vfs_register(&vfs, 0);
}
