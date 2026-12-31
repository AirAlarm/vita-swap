#pragma once
/* A database file held in memory, readable and writable through SQLite. The
 * console's own app.db is never opened: a copy is changed here and written out. */
#include <sqlite3.h>

typedef struct {
    unsigned char *data;        /* from malloc; may move while the database is open */
    int size, capacity;
} MemDb;

/* Set data and size first. One database at a time. Returns an SQLite code;
 * close *db in either case. */
int memdb_open(MemDb *m, sqlite3 **db);
