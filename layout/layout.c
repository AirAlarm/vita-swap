/* See layout.h. How SceShell uses these tables is in docs/RESEARCH.md. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"

#define HEADER       "vitaswap-layout 1"
#define PAGES        10
#define SLOTS        10
#define MAX_ITEMS    500
#define MAX_FOLDERS  (PAGES * SLOTS)
#define MAX_HIDDEN   64
#define MAX_PICTURE  65536          /* bytes; SceShell's are 16640 */
#define STATE        60             /* user_version bits 0-7 on 3.65 */
#define SCHEMA       7              /* bits 8-15 */
#define HOLD_PAGE    "-99000000"    /* exists only inside our transaction */
#define FOLDER_RANGE "BETWEEN -20000000 AND -10000001"
#define FIRST_FOLDER (-10000001)
#define LAST_FOLDER  (-20000000)
#define ON_CARD(id)  "EXISTS(SELECT 1 FROM tbl_appinfo a WHERE a.titleId=" id \
                     " AND a.key=2593862978 AND a.val LIKE 'ux0:%')"

typedef struct { int folder, page, pos; char id[32]; } Item;    /* folder -1: on a page */

typedef struct {
    int page, pos;
    char name[256];
    const char *picture;            /* hexadecimal, inside the text */
    size_t picture_len;
} Folder;

typedef struct {
    Item items[MAX_ITEMS];
    Folder folders[MAX_FOLDERS];
    char hidden[MAX_HIDDEN][32];
    int item_count, folder_count, hidden_count;
} Layout;

/* ---- text ---- */

typedef struct { char *p; size_t left; int full; } Out;

static void put(Out *o, const char *format, ...)
{
    va_list args;
    int n;

    va_start(args, format);
    n = vsnprintf(o->p, o->left, format, args);
    va_end(args);
    if (n < 0 || (size_t)n >= o->left) {
        o->full = 1;
        o->left = 0;
        return;
    }
    o->p += n;
    o->left -= n;
}

static int hex_digit(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
           c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* the next tab-separated field of a line that ends at end */
static int take(const char **p, const char *end, const char **field, size_t *len)
{
    const char *tab;

    if (*p > end)
        return 0;
    tab = memchr(*p, '\t', end - *p);
    if (tab == NULL)
        tab = end;
    *field = *p;
    *len = tab - *p;
    *p = tab + 1;
    return 1;
}

static int take_digit(const char **p, const char *end, int *out)
{
    const char *f;
    size_t n;

    if (!take(p, end, &f, &n) || n != 1 || !isdigit((unsigned char)*f))
        return 0;
    *out = *f - '0';
    return 1;
}

static int good_id(const char *id, size_t len)
{
    if (len == 0 || len >= 32)
        return 0;
    for (size_t i = 0; i < len; i++)
        if (!isalnum((unsigned char)id[i]) && id[i] != '_' && id[i] != '-')
            return 0;
    return 1;
}

static int take_id(const char **p, const char *end, char out[32])
{
    const char *f;
    size_t n;

    if (!take(p, end, &f, &n) || !good_id(f, n))
        return 0;
    memcpy(out, f, n);
    out[n] = 0;
    return 1;
}

/* a folder name: control characters and % are written as %XX */
static int take_name(const char **p, const char *end, char *out, size_t size)
{
    const char *f;
    size_t n, used = 0;

    if (!take(p, end, &f, &n))
        return 0;
    for (size_t i = 0; i < n; i++) {
        int c = (unsigned char)f[i];

        if (c == '%') {
            if (i + 2 >= n || hex_digit(f[i + 1]) < 0 || hex_digit(f[i + 2]) < 0)
                return 0;
            c = hex_digit(f[i + 1]) << 4 | hex_digit(f[i + 2]);
            i += 2;
        }
        if (c == 0 || used + 1 >= size)
            return 0;
        out[used++] = (char)c;
    }
    out[used] = 0;
    return 1;
}

static int take_picture(const char **p, const char *end, Folder *folder)
{
    if (!take(p, end, &folder->picture, &folder->picture_len) || folder->picture_len % 2 ||
        folder->picture_len > MAX_PICTURE * 2)
        return 0;
    for (size_t i = 0; i < folder->picture_len; i++)
        if (hex_digit(folder->picture[i]) < 0)
            return 0;
    return 1;
}

static int is(const char *f, size_t n, const char *word)
{
    return strlen(word) == n && memcmp(f, word, n) == 0;
}

/* no title and no slot may be named twice */
static int consistent(const Layout *l)
{
    char home[PAGES][SLOTS] = { { 0 } }, inside[MAX_FOLDERS][SLOTS] = { { 0 } };

    for (int i = 0; i < l->folder_count; i++)
        if (home[l->folders[i].page][l->folders[i].pos]++)
            return 0;
    for (int i = 0; i < l->item_count; i++) {
        const Item *a = &l->items[i];
        char *slot = a->folder < 0 ? &home[a->page][a->pos] : &inside[a->folder][a->pos];

        if ((*slot)++)
            return 0;
        for (int j = 0; j < i; j++)
            if (strcmp(a->id, l->items[j].id) == 0)
                return 0;
        for (int j = 0; j < l->hidden_count; j++)
            if (strcmp(a->id, l->hidden[j]) == 0)
                return 0;
    }
    return 1;
}

static int parse(const char *text, Layout *l)
{
    int line = 0;

    memset(l, 0, sizeof(*l));
    while (*text) {
        const char *end = text + strcspn(text, "\n"), *next = *end ? end + 1 : end, *p = text, *word = text;
        size_t n = 0;
        int ok = 0;

        if (end > text && end[-1] == '\r')
            end--;
        take(&p, end, &word, &n);
        if (line++ == 0) {
            ok = is(word, n, HEADER);
        } else if (is(word, n, "end")) {
            return p > end && *next == 0 && consistent(l) ? LAYOUT_OK : LAYOUT_BAD_TEXT;
        } else if (is(word, n, "folder") && l->folder_count < MAX_FOLDERS) {
            Folder *f = &l->folders[l->folder_count++];

            ok = take_digit(&p, end, &f->page) && take_digit(&p, end, &f->pos) &&
                 take_name(&p, end, f->name, sizeof(f->name)) && take_picture(&p, end, f);
        } else if ((is(word, n, "icon") || (is(word, n, "inside") && l->folder_count)) &&
                   l->item_count < MAX_ITEMS) {
            Item *i = &l->items[l->item_count++];

            i->folder = n == 4 ? -1 : l->folder_count - 1;
            ok = (n != 4 || take_digit(&p, end, &i->page)) && take_digit(&p, end, &i->pos) &&
                 take_id(&p, end, i->id);
        } else if (is(word, n, "hide") && l->hidden_count < MAX_HIDDEN) {
            ok = take_id(&p, end, l->hidden[l->hidden_count++]);
        }
        if (!ok || p <= end)        /* p <= end: more fields than there should be */
            return LAYOUT_BAD_TEXT;
        text = next;
    }
    return LAYOUT_BAD_TEXT;         /* no end line */
}

/* ---- database ---- */

/* The first column of the first row; missing when there is none or on an error. */
static sqlite3_int64 number(sqlite3 *db, const char *sql, sqlite3_int64 a, sqlite3_int64 missing)
{
    sqlite3_stmt *st = NULL;
    sqlite3_int64 value = missing;

    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, a);       /* refused when there is no parameter */
        if (sqlite3_step(st) == SQLITE_ROW && sqlite3_column_type(st, 0) != SQLITE_NULL)
            value = sqlite3_column_int64(st, 0);
    }
    sqlite3_finalize(st);
    return value;
}

/* Runs a change with parameters ?1 ?2 ?3 as numbers and ?4 as text.
 * Returns the number of rows changed, or -1. */
static int change(sqlite3 *db, const char *sql, sqlite3_int64 a, sqlite3_int64 b, sqlite3_int64 c,
                  const char *text)
{
    sqlite3_stmt *st = NULL;
    int ret = -1;

    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, a);
        sqlite3_bind_int64(st, 2, b);
        sqlite3_bind_int64(st, 3, c);
        if (text)
            sqlite3_bind_text(st, 4, text, -1, SQLITE_STATIC);
        if (sqlite3_step(st) == SQLITE_DONE)
            ret = sqlite3_changes(db);
    }
    sqlite3_finalize(st);
    return ret;
}

static int intact(sqlite3 *db)
{
    sqlite3_stmt *st = NULL;
    int ok = 0;

    if (sqlite3_prepare_v2(db, "PRAGMA integrity_check", -1, &st, NULL) == SQLITE_OK &&
        sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *text = sqlite3_column_text(st, 0);

        ok = text && strcmp((const char *)text, "ok") == 0;
    }
    sqlite3_finalize(st);
    return ok;
}

/* What is wrong with the shape of the home screen, or NULL. True of any healthy
 * database, so it is asked before a change as well as after it. */
static const char *find_problem(sqlite3 *db)
{
    static const struct { const char *sql, *problem; } checks[] = {
        { "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE pageId NOT IN (SELECT pageId FROM tbl_appinfo_page)",
          "an icon is on a page that does not exist" },
        { "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE type<>5 AND IFNULL(titleId,'')=''",
          "an icon has no title ID" },
        { "SELECT COUNT(*) FROM (SELECT 1 FROM tbl_appinfo_icon WHERE type<>5 GROUP BY titleId HAVING COUNT(*)>1)",
          "a title has two icons" },
        { "SELECT COUNT(*) FROM tbl_appinfo_icon i JOIN tbl_appinfo_page p ON p.pageId=i.pageId "
          "WHERE i.pos<0 OR (i.pos>9 AND p.pageNo<>-100000000)",
          "an icon is outside slots 0-9" },
        { "SELECT COUNT(*) FROM tbl_appinfo_icon i JOIN tbl_appinfo_page p ON p.pageId=i.pageId "
          "WHERE i.type=5 AND p.pageNo<0",
          "a folder is not on a home page" },
        { "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE type=5 AND (IFNULL(reserved01,0) NOT " FOLDER_RANGE
          " OR reserved01 NOT IN (SELECT pageNo FROM tbl_appinfo_page))",
          "a folder has no page of its own" },
        { "SELECT COUNT(*) FROM (SELECT 1 FROM tbl_appinfo_icon WHERE type=5 GROUP BY reserved01 HAVING COUNT(*)>1)",
          "two folders share a page" },
        { "SELECT COUNT(*) FROM (SELECT 1 FROM tbl_appinfo_page GROUP BY pageNo HAVING COUNT(*)>1)",
          "two pages have the same number" },
        { "SELECT COUNT(*)<1 OR COUNT(*)>10 OR MAX(pageNo)<>COUNT(*)-1 FROM tbl_appinfo_page WHERE pageNo>=0",
          "the home pages are not numbered 0 to 9 without gaps" },
        { "SELECT COUNT(*) FROM tbl_appinfo_page WHERE pageNo<0 AND pageNo<>-100000000 AND pageNo NOT " FOLDER_RANGE,
          "there is a page of an unknown kind" },
    };

    for (size_t i = 0; i < sizeof(checks) / sizeof(*checks); i++)
        if (number(db, checks[i].sql, 0, 1) != 0)
            return checks[i].problem;
    return intact(db) ? NULL : "the integrity check failed";
}

static int supported(sqlite3 *db, const char **problem)
{
    sqlite3_int64 version = number(db, "PRAGMA user_version", 0, 0);

    *problem = "the database version is not the one of firmware 3.65";
    if ((version & 0xFF) != STATE || (version >> 8 & 0xFF) != SCHEMA)
        return 0;
    *problem = find_problem(db);
    return *problem == NULL;
}

/* the page with this home number, added when it is the next one; 0 on an error */
static sqlite3_int64 home_page(sqlite3 *db, int page_no)
{
    sqlite3_int64 id = number(db, "SELECT pageId FROM tbl_appinfo_page WHERE pageNo=?1", page_no, 0);

    if (id == 0 && page_no < PAGES &&
        change(db, "INSERT INTO tbl_appinfo_page(pageNo,bgColor,texWidth,texHeight,imageWidth,imageHeight,"
                   "reserved01) VALUES(?1,0,0,0,0,0,33554431)", page_no, 0, 0, NULL) == 1)
        id = sqlite3_last_insert_rowid(db);
    return id;
}

static int move_app(sqlite3 *db, sqlite3_int64 hold, const char *id, sqlite3_int64 page, int pos)
{
    return change(db, "UPDATE tbl_appinfo_icon SET pageId=?2,pos=?3 WHERE pageId=?1 AND type<>5 AND titleId=?4",
                  hold, page, pos, id);
}

static int set_picture(sqlite3 *db, sqlite3_int64 row, const Folder *folder)
{
    size_t size = folder->picture_len / 2;
    unsigned char *data = malloc(size);
    sqlite3_stmt *st = NULL;
    int ok = 0;

    if (data == NULL)
        return -1;
    for (size_t i = 0; i < size; i++)
        data[i] = (unsigned char)(hex_digit(folder->picture[i * 2]) << 4 | hex_digit(folder->picture[i * 2 + 1]));
    if (sqlite3_prepare_v2(db, "UPDATE tbl_appinfo_icon SET reserved05=?1 WHERE rowid=?2", -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_blob(st, 1, data, (int)size, SQLITE_STATIC);
        sqlite3_bind_int64(st, 2, row);
        ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(db) == 1;
    }
    sqlite3_finalize(st);
    free(data);
    return ok ? 0 : -1;
}

/* Puts a folder on a page with its apps. 1 placed, 0 none of its apps are here, -1 error.
 * This console's folder of the same name is used again, so it keeps its number. */
static int place_folder(sqlite3 *db, sqlite3_int64 hold, const Layout *l, int index, sqlite3_int64 page,
                        LayoutReport *r)
{
    const Folder *f = &l->folders[index];
    sqlite3_stmt *st = NULL;
    sqlite3_int64 row = 0, inner_no = 0, inner;
    int found = 0;

    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE pageId=?1 AND type<>5 AND titleId=?2",
                           -1, &st, NULL) != SQLITE_OK)
        return -1;
    for (int i = 0; i < l->item_count; i++) {
        if (l->items[i].folder != index)
            continue;
        sqlite3_reset(st);
        sqlite3_bind_int64(st, 1, hold);
        sqlite3_bind_text(st, 2, l->items[i].id, -1, SQLITE_STATIC);
        if (sqlite3_step(st) == SQLITE_ROW && sqlite3_column_int(st, 0))
            found++;
        else
            r->missing++;
    }
    sqlite3_finalize(st);
    if (found == 0)
        return 0;

    if (sqlite3_prepare_v2(db, "SELECT rowid,reserved01 FROM tbl_appinfo_icon WHERE pageId=?1 AND type=5 "
                               "AND title=?2 COLLATE BINARY ORDER BY pos LIMIT 1", -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_int64(st, 1, hold);
    sqlite3_bind_text(st, 2, f->name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW) {
        row = sqlite3_column_int64(st, 0);
        inner_no = sqlite3_column_int64(st, 1);
    }
    sqlite3_finalize(st);

    if (row) {
        if (change(db, "UPDATE tbl_appinfo_icon SET pageId=?1,pos=?2 WHERE rowid=?3", page, f->pos, row, NULL) != 1)
            return -1;
    } else {
        for (inner_no = FIRST_FOLDER; inner_no >= LAST_FOLDER; inner_no--)
            if (number(db, "SELECT COUNT(*) FROM tbl_appinfo_page WHERE pageNo=?1", inner_no, 1) == 0)
                break;
        if (inner_no < LAST_FOLDER ||
            change(db, "INSERT INTO tbl_appinfo_page(pageNo,bgColor,texWidth,texHeight,imageWidth,imageHeight,"
                       "reserved01) VALUES(?1,0,0,0,0,0,33554431)", inner_no, 0, 0, NULL) != 1 ||
            change(db, "INSERT INTO tbl_appinfo_icon(pageId,pos,reserved01,title,type,icon0Type,parentalLockLv,"
                       "status) VALUES(?1,?2,?3,?4,5,7,0,0)", page, f->pos, inner_no, f->name) != 1)
            return -1;
        row = sqlite3_last_insert_rowid(db);
        r->no_picture += f->picture_len == 0;
    }
    if (f->picture_len && set_picture(db, row, f) != 0)
        return -1;

    inner = number(db, "SELECT pageId FROM tbl_appinfo_page WHERE pageNo=?1", inner_no, 0);
    if (inner == 0)
        return -1;
    for (int i = 0; i < l->item_count; i++) {
        int n = l->items[i].folder == index ? move_app(db, hold, l->items[i].id, inner, l->items[i].pos) : 0;

        if (n < 0)
            return -1;
        r->placed += n;
    }
    r->folders++;
    return 1;
}

/* The apps still on the holding page go after the last icon, then on new pages, and
 * into gaps only when all ten pages are in use. */
static int place_rest(sqlite3 *db, sqlite3_int64 hold, LayoutReport *r)
{
    int page = r->pages ? r->pages - 1 : 0;
    int slot = r->pages ? (int)number(db, "SELECT MAX(i.pos)+1 FROM tbl_appinfo_icon i JOIN tbl_appinfo_page p "
                                          "ON p.pageId=i.pageId WHERE p.pageNo=?1", page, 0) : 0;
    int gaps = 0;
    sqlite3_int64 row;

    while ((row = number(db, "SELECT rowid FROM tbl_appinfo_icon WHERE pageId=?1 AND type<>5 ORDER BY pos LIMIT 1",
                         hold, 0)) != 0) {
        sqlite3_int64 id;

        if (slot == SLOTS) {
            slot = 0;
            if (++page == PAGES) {
                if (gaps++)
                    return LAYOUT_FULL;
                page = 0;
            }
        }
        id = home_page(db, page);
        if (id == 0)
            return LAYOUT_SQL;
        if (gaps) {
            /* changes nothing, but counts what is in the slot */
            int taken = change(db, "UPDATE tbl_appinfo_icon SET pos=pos WHERE pageId=?1 AND pos=?2", id, slot, 0, NULL);

            if (taken < 0)
                return LAYOUT_SQL;
            if (taken) {
                slot++;
                continue;
            }
        }
        if (change(db, "UPDATE tbl_appinfo_icon SET pageId=?1,pos=?2 WHERE rowid=?3", id, slot++, row, NULL) != 1)
            return LAYOUT_SQL;
        r->added++;
        if (page + 1 > r->pages)
            r->pages = page + 1;
    }
    return LAYOUT_OK;
}

static int rearrange(sqlite3 *db, const Layout *l, LayoutReport *r)
{
    static const char count_apps[] = "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE type<>5";
    sqlite3_int64 before = number(db, count_apps, 0, -1), hold;
    int n;

    /* Everything goes to a holding page first, so that no slot is in the way. */
    if (change(db, "INSERT INTO tbl_appinfo_page(pageNo) VALUES(" HOLD_PAGE ")", 0, 0, 0, NULL) != 1)
        return LAYOUT_SQL;
    hold = sqlite3_last_insert_rowid(db);
    if (change(db, "UPDATE tbl_appinfo_icon SET pageId=?1,pos=rowid+100", hold, 0, 0, NULL) < 0)
        return LAYOUT_SQL;

    /* A page none of whose apps are here is left out: SceShell deletes empty pages. */
    for (int p = 0; p < PAGES; p++) {
        sqlite3_int64 page = home_page(db, r->pages);
        int here = 0;

        if (page == 0)
            return LAYOUT_SQL;
        for (int i = 0; i < l->item_count; i++) {
            if (l->items[i].folder >= 0 || l->items[i].page != p)
                continue;
            n = move_app(db, hold, l->items[i].id, page, l->items[i].pos);
            if (n < 0)
                return LAYOUT_SQL;
            here += n;
            r->placed += n;
            r->missing += !n;
        }
        for (int i = 0; i < l->folder_count; i++) {
            if (l->folders[i].page != p)
                continue;
            n = place_folder(db, hold, l, i, page, r);
            if (n < 0)
                return LAYOUT_SQL;
            here += n;
        }
        r->pages += here > 0;
    }

    /* Only the icon goes: without the tbl_appinfo rows the app would look new. */
    for (int i = 0; i < l->hidden_count; i++) {
        n = change(db, "DELETE FROM tbl_appinfo_icon WHERE pageId=?1 AND type<>5 AND titleId=?4 AND "
                       "titleId NOT LIKE 'NPXS%' AND " ON_CARD("?4"), hold, 0, 0, l->hidden[i]);
        if (n < 0)
            return LAYOUT_SQL;
        r->hidden += n;
    }

    n = place_rest(db, hold, r);
    if (n != LAYOUT_OK)
        return n;

    /* What nothing uses any more. Pages go from the last one, as the delete trigger renumbers. */
    if (change(db, "DELETE FROM tbl_appinfo_icon WHERE pageId=?1 AND type=5", hold, 0, 0, NULL) < 0 ||
        change(db, "DELETE FROM tbl_appinfo_page WHERE pageNo " FOLDER_RANGE " AND pageNo NOT IN "
                   "(SELECT reserved01 FROM tbl_appinfo_icon WHERE type=5)", 0, 0, 0, NULL) < 0 ||
        change(db, "DELETE FROM tbl_appinfo_page WHERE pageId=?1", hold, 0, 0, NULL) != 1)
        return LAYOUT_SQL;
    for (int p = PAGES - 1; p >= r->pages; p--)
        if (change(db, "DELETE FROM tbl_appinfo_page WHERE pageNo=?1", p, 0, 0, NULL) < 0)
            return LAYOUT_SQL;

    r->problem = "the number of icons changed";
    if (before < 1 || number(db, count_apps, 0, -1) != before - r->hidden)
        return LAYOUT_CHECK;
    r->problem = "a page was left empty";
    if (number(db, "SELECT COUNT(*) FROM tbl_appinfo_page WHERE pageNo<>-100000000 AND "
                   "pageId NOT IN (SELECT pageId FROM tbl_appinfo_icon)", 0, 1) != 0)
        return LAYOUT_CHECK;
    r->problem = find_problem(db);
    return r->problem ? LAYOUT_CHECK : LAYOUT_OK;
}

int layout_apply(sqlite3 *db, const char *text, LayoutReport *r)
{
    Layout *l = malloc(sizeof(*l));
    int ret;

    memset(r, 0, sizeof(*r));
    if (l == NULL) {
        r->problem = "not enough memory";
        return LAYOUT_SPACE;
    }
    ret = parse(text, l);
    if (ret != LAYOUT_OK) {
        r->problem = "the saved layout is damaged";
    } else if (sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) {
        r->problem = "the database is in use or cannot be written";
        ret = LAYOUT_SQL;
    } else {
        ret = supported(db, &r->problem) ? rearrange(db, l, r) : LAYOUT_UNSUPPORTED;
        if (ret == LAYOUT_OK && sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK)
            ret = LAYOUT_SQL;
        if (ret == LAYOUT_SQL)
            r->problem = "a database step failed";
        if (ret == LAYOUT_FULL)
            r->problem = "there is no room for every icon";
        if (ret != LAYOUT_OK)
            sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
    }
    free(l);
    return ret;
}

static void put_name(Out *o, const unsigned char *name)
{
    for (; name && *name; name++)
        put(o, *name < 0x20 || *name == '%' || *name == 0x7F ? "%%%02x" : "%c", *name);
}

static int export_layout(sqlite3 *db, const char *previous, char *out, size_t size, int keep_hidden)
{
    Out o = { out, size, 0 };
    sqlite3_stmt *st = NULL;
    Layout *old = NULL;
    const char *problem;
    int ret = LAYOUT_SQL, rc;

    if (!supported(db, &problem))
        return LAYOUT_UNSUPPORTED;
    old = malloc(sizeof(*old));
    if (old == NULL)
        return LAYOUT_SPACE;
    if (previous) {
        ret = parse(previous, old);
        if (ret != LAYOUT_OK) {
            free(old);
            return ret;
        }
    }
    put(&o, HEADER "\n");
    /* each folder is followed by what is in it; icons waiting for a place are left out */
    rc = sqlite3_prepare_v2(db,
        "SELECT p.pageNo,i.pos,i.type,i.titleId,i.title,i.reserved05,f.pos FROM tbl_appinfo_icon i "
        "JOIN tbl_appinfo_page p ON p.pageId=i.pageId "
        "LEFT JOIN tbl_appinfo_icon f ON f.type=5 AND f.reserved01=p.pageNo "
        "LEFT JOIN tbl_appinfo_page fp ON fp.pageId=f.pageId "
        "WHERE p.pageNo>=0 OR f.pos IS NOT NULL "
        "ORDER BY IFNULL(fp.pageNo,p.pageNo),IFNULL(f.pos,i.pos),f.pos IS NOT NULL,i.pos", -1, &st, NULL);
    while (rc == SQLITE_OK && (ret = sqlite3_step(st)) == SQLITE_ROW) {
        const char *id = (const char *)sqlite3_column_text(st, 3);
        int hidden = 0;

        if (keep_hidden && previous && sqlite3_column_int(st, 2) != 5)
            for (int i = 0; i < old->hidden_count; i++)
                if (strcmp(old->hidden[i], id) == 0) {
                    hidden = 1;
                    break;
                }
        if (hidden)
            continue;
        if (sqlite3_column_int(st, 2) == 5) {
            const unsigned char *picture = sqlite3_column_blob(st, 5);
            int bytes = sqlite3_column_bytes(st, 5);

            if (bytes > MAX_PICTURE || sqlite3_column_bytes(st, 4) >= (int)sizeof(((Folder *)0)->name)) {
                sqlite3_finalize(st);
                free(old);
                return LAYOUT_UNSUPPORTED;
            }
            put(&o, "folder\t%d\t%d\t", sqlite3_column_int(st, 0), sqlite3_column_int(st, 1));
            put_name(&o, sqlite3_column_text(st, 4));
            put(&o, "\t");
            for (int i = 0; picture && i < bytes; i++)
                put(&o, "%02x", picture[i]);
            put(&o, "\n");
        } else if (!good_id(id, strlen(id))) {
            sqlite3_finalize(st);
            free(old);
            return LAYOUT_UNSUPPORTED;
        } else if (sqlite3_column_type(st, 6) != SQLITE_NULL) {
            put(&o, "inside\t%d\t%s\n", sqlite3_column_int(st, 1), id);
        } else {
            put(&o, "icon\t%d\t%d\t%s\n", sqlite3_column_int(st, 0), sqlite3_column_int(st, 1), id);
        }
    }
    sqlite3_finalize(st);
    if (rc != SQLITE_OK || ret != SQLITE_DONE) {
        free(old);
        return LAYOUT_SQL;
    }
    ret = LAYOUT_OK;

    /* Manual save drops a hide line when its icon was put back; sync keeps it hidden. */
    for (int i = 0; previous && i < old->hidden_count; i++) {
        char find[48];

        snprintf(find, sizeof(find), "\t%s\n", old->hidden[i]);
        if (keep_hidden || (!o.full && strstr(out, find) == NULL))
            put(&o, "hide\t%s\n", old->hidden[i]);
    }
    put(&o, "end\n");
    if (ret == LAYOUT_OK)
        ret = o.full ? LAYOUT_SPACE : parse(out, old);      /* never hand out what cannot be read back */
    free(old);
    return ret;
}

int layout_export(sqlite3 *db, const char *previous, char *out, size_t size)
{
    return export_layout(db, previous, out, size, 0);
}

int layout_export_keep_hidden(sqlite3 *db, const char *previous, char *out, size_t size)
{
    return export_layout(db, previous, out, size, 1);
}

int layout_ini(sqlite3 *db, char *out, size_t size)
{
    Out o = { out, size, 0 };
    sqlite3_stmt *st = NULL;
    const char *problem;
    int rc;

    if (!supported(db, &problem))
        return LAYOUT_UNSUPPORTED;
    put(&o, "\xEF\xBB\xBF");
    rc = sqlite3_prepare_v2(db,
        "SELECT i.titleId,p.pageNo,i.pos,fp.pageNo,f.pos,f.title FROM tbl_appinfo_icon i "
        "JOIN tbl_appinfo_page p ON p.pageId=i.pageId "
        "LEFT JOIN tbl_appinfo_icon f ON f.type=5 AND f.reserved01=p.pageNo "
        "LEFT JOIN tbl_appinfo_page fp ON fp.pageId=f.pageId "
        "WHERE i.type<>5 AND (p.pageNo>=0 OR f.pos IS NOT NULL) AND " ON_CARD("i.titleId")
        " ORDER BY p.pageNo,i.pos", -1, &st, NULL);
    if (rc != SQLITE_OK)
        return LAYOUT_SQL;
    while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
        put(&o, "%s=%08x\t%08x", sqlite3_column_text(st, 0), (unsigned)sqlite3_column_int(st, 1),
            (unsigned)sqlite3_column_int(st, 2));
        if (sqlite3_column_type(st, 4) != SQLITE_NULL) {
            const unsigned char *name = sqlite3_column_text(st, 5);

            for (const unsigned char *c = name; c && *c; c++)
                if (*c < 0x20) {
                    sqlite3_finalize(st);
                    return LAYOUT_UNSUPPORTED;
                }
            put(&o, "\t%08x\t%08x\t%s", (unsigned)sqlite3_column_int(st, 3), (unsigned)sqlite3_column_int(st, 4),
                name ? (const char *)name : "");
        }
        put(&o, "\r\n");
    }
    sqlite3_finalize(st);
    return rc != SQLITE_DONE ? LAYOUT_SQL : o.full ? LAYOUT_SPACE : LAYOUT_OK;
}
