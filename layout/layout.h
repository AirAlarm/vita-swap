#pragma once
/* The portable home screen layout: saved from one console's app.db as text and
 * applied to another's. Plain SQLite with no console calls, so it is tested on
 * a PC. The caller opens the database; apply must be given a copy, never the
 * live file.
 *
 * The text, fields separated by tabs, pages and slots 0-9:
 *   vitaswap-layout 1
 *   folder  page  slot  name  picture in hexadecimal, may be empty
 *   inside  slot  title ID          (in the folder above)
 *   icon    page  slot  title ID
 *   hide    title ID                (a card app that gets no icon)
 *   end                             (missing: the file was cut short) */
#include <stddef.h>
#include <sqlite3.h>

enum {
    LAYOUT_OK = 0,
    LAYOUT_BAD_TEXT = -1,       /* the layout text is damaged */
    LAYOUT_UNSUPPORTED = -2,    /* not a database we know how to change */
    LAYOUT_SQL = -3,
    LAYOUT_FULL = -4,           /* no room for every icon */
    LAYOUT_CHECK = -5,          /* the result failed its own check */
    LAYOUT_SPACE = -6           /* out is too small, or out of memory */
};

typedef struct {
    int pages, folders;
    int placed;                 /* icons put where the layout has them */
    int added;                  /* icons the layout does not know, put at the end */
    int missing;                /* in the layout, not on this console */
    int hidden;
    int no_picture;             /* new folders the layout has no picture for */
    const char *problem;        /* what failed, or NULL */
} LayoutReport;

/* previous: the earlier layout, whose hide lines are kept, or NULL. */
int layout_export(sqlite3 *db, const char *previous, char *out, size_t size);

/* Automatic snapshot import: keep every hidden ID hidden even if the snapshot
 * has an icon for it again. */
int layout_export_keep_hidden(sqlite3 *db, const char *previous, char *out, size_t size);

/* One transaction: on any error the database is as it was. */
int layout_apply(sqlite3 *db, const char *text, LayoutReport *report);

/* The text of ux0:iconlayout.ini that matches db. */
int layout_ini(sqlite3 *db, char *out, size_t size);
