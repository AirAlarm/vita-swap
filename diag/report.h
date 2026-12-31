#pragma once
/* The diagnostic report. No console calls here, so it is tested on a PC. */
#include <stddef.h>
#include <stdint.h>

/* Texts are NUL-terminated, or NULL when the file could not be read. */
typedef struct {
    const char *console;        /* what the user picked, e.g. "PCH-1000" */
    const char *time;
    const char *id_dat;         /* ux0:id.dat */
    const char *icon_layout;    /* ux0:iconlayout.ini */
    const char *boot_config;    /* ur0:tai/boot_config.txt */
    const char *ux0_config;     /* ux0:tai/config.txt */
    const char *ur0_config;     /* ur0:tai/config.txt */
    const void *db;             /* ur0:shell/db/app.db */
    int db_size;
    int db_settled;             /* 0: it was being written while we read it */
    int have_psid, have_account, have_version, have_rebuild_flag;
    unsigned char psid[16];
    uint64_t account;
    unsigned version;
    int rebuild_flag;
} DiagInput;

/* Writes the report into out. Never writes MID, DID, AID, OID or DIG values.
 * Returns 0, or -1 when app.db could not be read or out is too small (the
 * report then says so, as far as it fits). */
int diag_report(const DiagInput *in, char *out, size_t size);

/* Registers the read-only in-memory file layer for db. Returns an SQLite code. */
#define MEMVFS_NAME "vitaswap_mem"
int memvfs_set(const void *db, int size);

void sha1(const void *data, size_t len, unsigned char out[20]);
