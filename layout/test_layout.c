/* PC test of the portable layout, on made-up databases with SceShell's tables. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"
#include "memdb.h"

static int s_failed;

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); s_failed++; } } while (0)
#define TEXT 262144

static const char s_schema[] =
    "CREATE TABLE tbl_appinfo_page(pageId INTEGER PRIMARY KEY NOT NULL ,pageNo INT NOT NULL,themeFile TEXT,"
    "bgColor INT,texWidth INT,texHeight INT,imageWidth INT,imageHeight INT,reserved01,reserved02,reserved03,"
    "reserved04,reserved05);"
    "CREATE TABLE tbl_appinfo_icon(pageId REFERENCES tbl_appinfo_page(pageId) ON DELETE RESTRICT NOT NULL,"
    "pos INT NOT NULL,iconPath TEXT,title TEXT COLLATE NOCASE,type NOT NULL,command TEXT, titleId TEXT,"
    "icon0Type NOT NULL,parentalLockLv INT,status INT,reserved01,reserved02,reserved03,reserved04,reserved05,"
    "PRIMARY KEY(pageId, pos));"
    "CREATE TABLE tbl_appinfo(titleId TEXT NOT NULL,key INTEGER NOT NULL,val,PRIMARY KEY(titleId, key));"
    "CREATE TRIGGER tgr_deletePage2 AFTER DELETE ON tbl_appinfo_page WHEN OLD.pageNo >= 0 BEGIN UPDATE "
    "tbl_appinfo_page SET pageNo=pageNo-1 WHERE tbl_appinfo_page.pageNo>OLD.pageNo; END;"
    "CREATE TRIGGER tgr_insertPage2 BEFORE INSERT ON tbl_appinfo_page WHEN NEW.pageNo >= 0 BEGIN UPDATE "
    "tbl_appinfo_page SET pageNo=pageNo+1 WHERE tbl_appinfo_page.pageNo>=NEW.pageNo; END;"
    "PRAGMA foreign_keys=ON; PRAGMA recursive_triggers=ON;"
    "INSERT INTO tbl_appinfo_page(pageNo) VALUES(-100000000);";

static void run(sqlite3 *db, const char *format, ...)
{
    char sql[1024];
    va_list args;

    va_start(args, format);
    vsnprintf(sql, sizeof(sql), format, args);
    va_end(args);
    if (sqlite3_exec(db, sql, NULL, NULL, NULL) != SQLITE_OK) {
        printf("FAIL setup: %s\n  %s\n", sqlite3_errmsg(db), sql);
        s_failed++;
    }
}

/* region is the only thing that differs between the owner's consoles */
static sqlite3 *new_db(int region, int pages)
{
    sqlite3 *db = NULL;

    sqlite3_open(":memory:", &db);
    sqlite3_exec(db, s_schema, NULL, NULL, NULL);
    run(db, "PRAGMA user_version=%d", 60 | 7 << 8 | 1 << 16 | region << 21);
    for (int i = 0; i < pages; i++)
        run(db, "INSERT INTO tbl_appinfo_page(pageNo) VALUES(%d)", i);
    return db;
}

static void app(sqlite3 *db, int page, int pos, const char *id)
{
    const char *where = strncmp(id, "NPXS", 4) == 0 ? "vs0" : "ux0";

    run(db, "INSERT INTO tbl_appinfo_icon(pageId,pos,title,type,titleId,icon0Type) SELECT pageId,%d,'t',0,'%s',5 "
            "FROM tbl_appinfo_page WHERE pageNo=%d", pos, id, page);
    run(db, "INSERT INTO tbl_appinfo VALUES('%s',2593862978,'%s:app/%s')", id, where, id);
}

static void folder(sqlite3 *db, int page, int pos, int inner, const char *name, const char *picture)
{
    run(db, "INSERT INTO tbl_appinfo_page(pageNo) VALUES(%d)", inner);
    run(db, "INSERT INTO tbl_appinfo_icon(pageId,pos,title,type,icon0Type,reserved01,reserved05) SELECT pageId,%d,"
            "'%s',5,7,%d,%s FROM tbl_appinfo_page WHERE pageNo=%d", pos, name, inner, picture, page);
}

/* everything the module may touch, as one text */
static char *dump(sqlite3 *db)
{
    static const char *const queries[] = {
        "PRAGMA user_version",
        "SELECT group_concat(x,';') FROM (SELECT pageId||','||pageNo||','||quote(themeFile) x FROM tbl_appinfo_page ORDER BY pageId)",
        ("SELECT group_concat(x,';') FROM (SELECT pageId||','||pos||','||type||','||quote(titleId)||quote(title)||"
        "quote(reserved01)||quote(reserved05) x FROM tbl_appinfo_icon ORDER BY pageId,pos)"),
        "SELECT group_concat(x,';') FROM (SELECT titleId||key||val x FROM tbl_appinfo ORDER BY titleId,key)",
    };
    char *out = calloc(1, TEXT);

    for (int i = 0; i < 4; i++) {
        sqlite3_stmt *st = NULL;

        CHECK(sqlite3_prepare_v2(db, queries[i], -1, &st, NULL) == SQLITE_OK);
        if (sqlite3_step(st) == SQLITE_ROW && sqlite3_column_text(st, 0))
            strcat(strcat(out, (const char *)sqlite3_column_text(st, 0)), "\n");
        sqlite3_finalize(st);
    }
    return out;
}

static int count(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *st = NULL;
    int n = -1;

    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
        n = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return n;
}

/* apply must fail with this code and leave the database as it was */
static void refuse(sqlite3 *db, const char *text, int code, int line)
{
    LayoutReport r;
    char *before = dump(db), *after;
    int ret = layout_apply(db, text, &r);

    after = dump(db);
    if (ret != code || r.problem == NULL || strcmp(before, after) != 0 || !sqlite3_get_autocommit(db)) {
        printf("FAIL line %d: returned %d (%s), expected %d, unchanged=%d\n", line, ret,
               r.problem ? r.problem : "-", code, strcmp(before, after) == 0);
        s_failed++;
    }
    free(before);
    free(after);
}
#define REFUSE(db, text, code) refuse(db, text, code, __LINE__)

static sqlite3 *first_console(void)
{
    sqlite3 *db = new_db(7, 2);

    app(db, 0, 0, "GAME00001");
    app(db, 0, 3, "GAME00002");
    folder(db, 0, 4, -11111111, "R\xC3\xA9tro 100%", "x'0aff'");
    app(db, -11111111, 0, "GAME00003");
    app(db, -11111111, 8, "GAME00004");
    folder(db, 1, 1, -12222222, "System", "x'01'");
    app(db, -12222222, 2, "NPXS10001");
    app(db, 1, 9, "NPXS10015");
    return db;
}

static const char s_first[] =
    "vitaswap-layout 1\n"
    "icon\t0\t0\tGAME00001\n"
    "icon\t0\t3\tGAME00002\n"
    "folder\t0\t4\tR\xC3\xA9tro 100%25\t0aff\n"
    "inside\t0\tGAME00003\n"
    "inside\t8\tGAME00004\n"
    "folder\t1\t1\tSystem\t01\n"
    "inside\t2\tNPXS10001\n"
    "icon\t1\t9\tNPXS10015\n"
    "end\n";

/* the same apps, system ones where the games should be, plus two only it has */
static sqlite3 *second_console(void)
{
    sqlite3 *db = new_db(1, 4);

    folder(db, 0, 3, -13333333, "System", "x'99'");
    app(db, -13333333, 0, "NPXS10015");
    app(db, 0, 0, "NPXS10001");
    folder(db, 0, 1, -14444444, "Community", "x'98'");
    app(db, -14444444, 5, "GAME00001");
    app(db, 1, 0, "GAME00004");
    app(db, 1, 1, "DUPE00001");
    app(db, 2, 7, "GAME00002");
    app(db, 3, 0, "NEWA00001");
    app(db, 3, 9, "GAME00003");
    return db;
}

static void test_basic(char *out)
{
    sqlite3 *a = first_console(), *b = second_console();
    LayoutReport r;
    char text[1024], *before, *after;

    CHECK(layout_export(a, NULL, out, TEXT) == LAYOUT_OK);
    CHECK(strcmp(out, s_first) == 0);

    /* applying a console's own layout changes nothing in it */
    CHECK(layout_apply(a, s_first, &r) == LAYOUT_OK);
    CHECK(r.placed == 6 && r.added == 0 && r.missing == 0 && r.folders == 2 && r.pages == 2);
    CHECK(layout_export(a, NULL, out, TEXT) == LAYOUT_OK && strcmp(out, s_first) == 0);

    CHECK(layout_ini(a, out, TEXT) == LAYOUT_OK);
    CHECK(strcmp(out, "\xEF\xBB\xBF"
        "GAME00003=ff567539\t00000000\t00000000\t00000004\tR\xC3\xA9tro 100%\r\n"
        "GAME00004=ff567539\t00000008\t00000000\t00000004\tR\xC3\xA9tro 100%\r\n"
        "GAME00001=00000000\t00000000\r\n"
        "GAME00002=00000000\t00000003\r\n") == 0);

    /* the other console, with one app hidden */
    snprintf(text, sizeof(text), "%.*shide\tDUPE00001\nhide\tNPXS10001x\nend\n", (int)(strlen(s_first) - 4), s_first);
    CHECK(layout_apply(b, text, &r) == LAYOUT_OK);
    CHECK(r.placed == 6 && r.added == 1 && r.hidden == 1 && r.folders == 2 && r.pages == 3 && r.no_picture == 0);
    CHECK(count(b, "PRAGMA user_version") == (60 | 7 << 8 | 1 << 16 | 1 << 21));
    CHECK(count(b, "SELECT COUNT(*) FROM tbl_appinfo WHERE titleId='DUPE00001'") == 1);
    CHECK(count(b, "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE type=5 AND reserved01=-13333333 AND title='System' "
                   "AND reserved05=x'01'") == 1);
    CHECK(count(b, "SELECT COUNT(*) FROM tbl_appinfo_page WHERE pageNo IN (-14444444,-99000000)") == 0);
    CHECK(count(b, "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE typeof(reserved01)='integer' AND type=5") == 2);
    CHECK(layout_export(b, text, out, TEXT) == LAYOUT_OK);
    CHECK(strstr(out, "icon\t2\t0\tNEWA00001\nhide\tDUPE00001\nhide\tNPXS10001x\nend\n") != NULL);
    CHECK(strncmp(out, s_first, strlen(s_first) - 4) == 0);

    /* the new app and the hidden one reach the first console */
    app(a, 0, 1, "DUPE00001");
    app(a, 0, 2, "NEWA00001");
    CHECK(layout_apply(a, out, &r) == LAYOUT_OK);
    before = malloc(TEXT);
    CHECK(layout_export(a, out, before, TEXT) == LAYOUT_OK && strcmp(before, out) == 0);
    free(before);

    /* an icon the user put back is no longer hidden */
    run(a, "INSERT INTO tbl_appinfo_icon(pageId,pos,type,titleId,icon0Type) SELECT pageId,5,0,'DUPE00001',5 "
           "FROM tbl_appinfo_page WHERE pageNo=0");
    CHECK(layout_export(a, text, out, TEXT) == LAYOUT_OK);
    CHECK(strstr(out, "hide\tDUPE00001") == NULL && strstr(out, "icon\t0\t5\tDUPE00001\n") != NULL);
    CHECK(layout_export_keep_hidden(a, text, out, TEXT) == LAYOUT_OK);
    CHECK(strstr(out, "icon\t0\t5\tDUPE00001\n") == NULL && strstr(out, "hide\tDUPE00001\n") != NULL);

    /* system apps are never hidden */
    CHECK(layout_apply(a, "vitaswap-layout 1\nhide\tNPXS10015\nend\n", &r) == LAYOUT_OK && r.hidden == 0);
    CHECK(count(a, "SELECT COUNT(*) FROM tbl_appinfo_icon WHERE titleId='NPXS10015'") == 1);

    /* no app of a folder or a page is here: neither is made */
    sqlite3_close(b);
    b = new_db(1, 1);
    app(b, 0, 0, "NPXS10015");
    CHECK(layout_apply(b, s_first, &r) == LAYOUT_OK);
    CHECK(r.pages == 1 && r.folders == 0 && r.missing == 5);
    CHECK(layout_export(b, NULL, out, TEXT) == LAYOUT_OK);
    CHECK(strcmp(out, "vitaswap-layout 1\nicon\t0\t9\tNPXS10015\nend\n") == 0);

    /* output too small */
    before = dump(b);
    CHECK(layout_export(b, NULL, out, 30) == LAYOUT_SPACE);
    CHECK(layout_ini(a, out, 30) == LAYOUT_SPACE);
    after = dump(b);
    CHECK(strcmp(before, after) == 0);
    free(before);
    free(after);
    sqlite3_close(a);
    sqlite3_close(b);
}

static void test_full(void)
{
    sqlite3 *db = new_db(7, 10);
    char id[16], *text = malloc(TEXT);
    LayoutReport r;

    /* ten pages with one gap, and one app waiting for a place */
    for (int i = 0; i < 100; i++) {
        snprintf(id, sizeof(id), "FULL%05d", i);
        if (i != 42)
            app(db, i / 10, i % 10, id);
    }
    CHECK(layout_export(db, NULL, text, TEXT) == LAYOUT_OK);
    app(db, -100000000, 0, "WAIT00001");
    CHECK(layout_apply(db, text, &r) == LAYOUT_OK && r.added == 1);
    CHECK(count(db, "SELECT COUNT(*) FROM tbl_appinfo_icon i JOIN tbl_appinfo_page p ON p.pageId=i.pageId "
                    "WHERE titleId='WAIT00001' AND pageNo=4 AND pos=2") == 1);
    app(db, -100000000, 0, "WAIT00002");
    REFUSE(db, text, LAYOUT_FULL);
    sqlite3_close(db);
    free(text);
}

static void test_bad_text(void)
{
    static const char *const bad[] = {
        "", "end\n", "vitaswap-layout 2\nend\n", "vitaswap-layout 1\n",
        "vitaswap-layout 1\nend\nicon\t0\t0\tA\n",
        "vitaswap-layout 1\nicon\t10\t0\tA\nend\n", "vitaswap-layout 1\nicon\t-1\t0\tA\nend\n",
        "vitaswap-layout 1\nicon\t0\t0\nend\n", "vitaswap-layout 1\nicon\t0\t0\tA\tB\nend\n",
        "vitaswap-layout 1\nicon\t0\t0\tA'B\nend\n", "vitaswap-layout 1\nicon\t0\t0\t\nend\n",
        "vitaswap-layout 1\nicon\t0\t0\tA\nicon\t0\t0\tB\nend\n",
        "vitaswap-layout 1\nicon\t0\t0\tA\nicon\t0\t1\tA\nend\n",
        "vitaswap-layout 1\nicon\t0\t0\tA\nhide\tA\nend\n",
        "vitaswap-layout 1\nicon\t0\t0\tA\nfolder\t0\t0\tF\t\nend\n",
        "vitaswap-layout 1\ninside\t0\tA\nend\n", "vitaswap-layout 1\nwhat\t0\nend\n",
        "vitaswap-layout 1\nfolder\t0\t0\tF\t0\nend\n", "vitaswap-layout 1\nfolder\t0\t0\tF\t0g\nend\n",
        "vitaswap-layout 1\nfolder\t0\t0\tF%0\t\nend\n", "vitaswap-layout 1\nfolder\t0\t0\tF%00\t\nend\n",
    };
    sqlite3 *db = second_console();
    char text[1024];

    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); i++)
        REFUSE(db, bad[i], LAYOUT_BAD_TEXT);
    /* a write cut short at any byte */
    for (size_t n = 0; n < strlen(s_first) - 1; n++) {
        memcpy(text, s_first, n);
        text[n] = 0;
        REFUSE(db, text, LAYOUT_BAD_TEXT);
    }
    sqlite3_close(db);
}

static void test_bad_database(char *out)
{
    static const char *const damage[] = {
        "PRAGMA user_version=59", "PRAGMA user_version=2108",       /* state 59; schema 8 */
        "DROP TABLE tbl_appinfo_icon",
        "UPDATE tbl_appinfo_page SET pageNo=7 WHERE pageNo=3",
        "UPDATE tbl_appinfo_icon SET reserved01=-15555555 WHERE title='System'",
        "UPDATE tbl_appinfo_icon SET pos=12 WHERE titleId='GAME00001'",
        "UPDATE tbl_appinfo_icon SET titleId='GAME00001' WHERE titleId='GAME00002'",
        "UPDATE tbl_appinfo_icon SET titleId=NULL WHERE titleId='GAME00002'",
        "INSERT INTO tbl_appinfo_page(pageNo) VALUES(-5)",
    };
    /* a failure at each stage of the change */
    static const char *const faults[] = {
        "BEFORE INSERT ON tbl_appinfo_page WHEN NEW.pageNo=-99000000", "BEFORE UPDATE OF pageId ON tbl_appinfo_icon",
        "BEFORE UPDATE OF pos ON tbl_appinfo_icon WHEN NEW.pos=8", "BEFORE INSERT ON tbl_appinfo_icon",
        "BEFORE UPDATE OF reserved05 ON tbl_appinfo_icon", "BEFORE DELETE ON tbl_appinfo_icon",
        "BEFORE DELETE ON tbl_appinfo_page WHEN OLD.pageNo=-14444444",
        "BEFORE DELETE ON tbl_appinfo_page WHEN OLD.pageNo=-99000000", "BEFORE DELETE ON tbl_appinfo_page WHEN OLD.pageNo=3",
    };
    char text[1024];

    for (size_t i = 0; i < sizeof(damage) / sizeof(*damage); i++) {
        sqlite3 *db = second_console();
        LayoutReport r;

        run(db, "%s", damage[i]);
        if (i == 2)
            CHECK(layout_apply(db, s_first, &r) == LAYOUT_UNSUPPORTED && sqlite3_get_autocommit(db));
        else
            REFUSE(db, s_first, LAYOUT_UNSUPPORTED);
        CHECK(layout_export(db, NULL, out, TEXT) == LAYOUT_UNSUPPORTED);
        CHECK(layout_ini(db, out, TEXT) == LAYOUT_UNSUPPORTED);
        sqlite3_close(db);
    }
    snprintf(text, sizeof(text), "%.*shide\tDUPE00001\nend\n", (int)(strlen(s_first) - 4), s_first);
    for (size_t i = 0; i < sizeof(faults) / sizeof(*faults); i++) {
        sqlite3 *db = second_console();

        run(db, "CREATE TRIGGER fault %s BEGIN SELECT RAISE(ABORT,'fault'); END", faults[i]);
        REFUSE(db, text, LAYOUT_SQL);
        sqlite3_close(db);
    }
}

static unsigned s_seed = 1;
static int pick(int n) { s_seed = s_seed * 1103515245u + 12345u; return (int)((s_seed >> 16) % (unsigned)n); }

/* the apps 0..apps-1 in a random arrangement without empty pages or folders */
static sqlite3 *random_db(int region, int apps)
{
    int slots[100], order[100], n = 0, next = 0, inner = -10000001 - pick(1000), names = pick(4);
    int pages = 1 + pick(10);
    sqlite3 *db;
    char text[64];

    if (pages > apps)
        pages = apps;
    db = new_db(region, pages);
    for (int i = 0; i < apps; i++)
        order[i] = i;
    for (int i = apps - 1; i > 0; i--) {
        int j = pick(i + 1), t = order[i];

        order[i] = order[j];
        order[j] = t;
    }
    /* one slot on each page first, then the others in a random order */
    for (int p = 0; p < pages; p++)
        slots[n++] = p * 10 + pick(10);
    for (int tries = 0; tries < 2000 && n < pages * 10; tries++) {
        int s = pick(pages * 10), used = 0;

        for (int i = 0; i < n; i++)
            used |= slots[i] == s;
        if (!used)
            slots[n++] = s;
    }
    for (int s = 0; s < n && next < apps; s++) {
        int left = apps - next, pages_left = s < pages ? pages - s - 1 : 0;

        /* a folder when there is a choice, and whenever the slots would run out */
        if (left > pages_left + 1 && (pick(4) == 0 || left - pages_left > n - s)) {
            int size = 1 + pick(10), first = pick(10);

            if (size > left - pages_left)
                size = left - pages_left;
            snprintf(text, sizeof(text), "Folder %d", names++);
            folder(db, slots[s] / 10, slots[s] % 10, inner, text, pick(2) ? "x'c0de'" : "x'beef00'");
            for (int i = 0; i < size; i++) {
                snprintf(text, sizeof(text), order[next] % 5 ? "GAME%05d" : "NPXS%05d", order[next]);
                next++;
                app(db, inner, (first + i) % 10, text);
            }
            inner--;
        } else {
            snprintf(text, sizeof(text), order[next] % 5 ? "GAME%05d" : "NPXS%05d", order[next]);
            next++;
            app(db, slots[s] / 10, slots[s] % 10, text);
        }
    }
    if (next < apps) {      /* did not fit: not an arrangement of all the apps */
        sqlite3_close(db);
        return NULL;
    }
    return db;
}

/* any arrangement of the same apps becomes exactly the other one */
static void test_random(char *out)
{
    char *want = malloc(TEXT);
    int done = 0;

    for (int i = 0; i < 1000; i++) {
        int apps = 1 + pick(90);
        sqlite3 *a = random_db(7, apps), *b = random_db(1, apps);
        LayoutReport r;

        if (a && b) {
            int failed = s_failed;

            CHECK(layout_export(a, NULL, want, TEXT) == LAYOUT_OK);
            CHECK(layout_apply(b, want, &r) == LAYOUT_OK);
            CHECK(r.placed == apps && r.added == 0 && r.missing == 0);
            CHECK(layout_export(b, NULL, out, TEXT) == LAYOUT_OK && strcmp(want, out) == 0);
            if (failed != s_failed) {
                printf("random case %d, %d apps: %s\n", i, apps, r.problem ? r.problem : "-");
                i = 1000;
            }
            done++;
        }
        sqlite3_close(a);
        sqlite3_close(b);
    }
    printf("random arrangements: %d\n", done);
    CHECK(done > 300);
    free(want);
}

/* the way the console app works: a file's bytes in, changed bytes out */
static void test_memdb(char *out)
{
    sqlite3 *source = second_console(), *db = NULL;
    sqlite3_int64 size = 0;
    unsigned char *image = sqlite3_serialize(source, "main", &size, 0);
    size_t digits = 60000;
    char *text = malloc(TEXT), *end;
    LayoutReport r;
    MemDb m;

    /* a large folder picture, so that the file has to grow */
    end = text + sprintf(text, "vitaswap-layout 1\nicon\t0\t0\tGAME00001\nfolder\t0\t1\tBig\t");
    memset(end, 'a', digits);
    strcpy(end + digits, "\ninside\t0\tGAME00002\nicon\t0\t2\tDUPE00001\nicon\t0\t3\tGAME00003\n"
                         "icon\t0\t4\tGAME00004\nicon\t0\t5\tNEWA00001\nicon\t0\t6\tNPXS10001\nicon\t0\t7\tNPXS10015\nend\n");
    m.data = malloc(size);
    m.size = (int)size;
    memcpy(m.data, image, size);
    CHECK(memdb_open(&m, &db) == SQLITE_OK);
    CHECK(layout_apply(db, text, &r) == LAYOUT_OK);
    sqlite3_close(db);
    CHECK(m.size > size);

    /* SQLite's own reader agrees with what came out */
    CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
    CHECK(sqlite3_deserialize(db, "main", m.data, m.size, m.size, SQLITE_DESERIALIZE_READONLY) == SQLITE_OK);
    CHECK(layout_export(db, NULL, out, TEXT) == LAYOUT_OK && strcmp(out, text) == 0);
    sqlite3_close(db);

    /* a refused layout leaves every byte as it was */
    memcpy(m.data, image, size);
    m.size = (int)size;
    CHECK(memdb_open(&m, &db) == SQLITE_OK);
    CHECK(layout_apply(db, "vitaswap-layout 1\n", &r) == LAYOUT_BAD_TEXT);
    sqlite3_close(db);
    CHECK(m.size == size && memcmp(m.data, image, size) == 0);

    /* not a database, and half of one */
    m.size = (int)size / 2;
    memdb_open(&m, &db);
    CHECK(layout_apply(db, s_first, &r) != LAYOUT_OK);
    sqlite3_close(db);
    memset(m.data, 0x55, size);
    m.size = (int)size;
    memdb_open(&m, &db);
    CHECK(layout_apply(db, s_first, &r) != LAYOUT_OK);
    sqlite3_close(db);

    free(m.data);
    free(text);
    sqlite3_free(image);
    sqlite3_close(source);
}

int main(void)
{
    char *out = malloc(TEXT);

    test_basic(out);
    test_full();
    test_bad_text();
    test_bad_database(out);
    test_random(out);
    test_memdb(out);
    free(out);
    puts(s_failed ? "TESTS FAILED" : "ALL TESTS PASSED");
    return s_failed != 0;
}
