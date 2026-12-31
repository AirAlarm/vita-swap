/* What the report says and how it is worked out. The meaning of the files and
 * tables read here is described, with its evidence, in docs/RESEARCH.md. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include "report.h"

#define MAX_ICONS   1024
#define PAGES       10
#define SLOTS       10
#define ICON_LIMIT  500
#define WAITING     (-100000000)
#define FOLDER_MIN  (-20000000)
#define FOLDER_END  (-10000000)
#define TYPE_FOLDER 5

typedef struct {
    int page, pos, type, inner; /* inner: the page inside a folder */
    int on_card;
    char id[32];
    char title[128];            /* read for folders only */
} Icon;

typedef struct {
    int valid, seen;
    int page, pos, folder_page, folder_pos;
    char id[32];
    char folder[128];
} Entry;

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
        n = o->left ? (int)strlen(o->p) : 0;
    }
    o->p += n;
    o->left -= n;
}

void sha1(const void *data, size_t len, unsigned char out[20])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t total = (len + 8) / 64 * 64 + 64;

    for (size_t block = 0; block < total; block += 64) {
        uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];

        for (int i = 0; i < 16; i++) {
            w[i] = 0;
            for (int j = 0; j < 4; j++) {
                size_t at = block + i * 4 + j;
                unsigned char byte = at < len ? ((const unsigned char *)data)[at] : at == len ? 0x80 : 0;

                if (at >= total - 8)
                    byte = (unsigned char)((uint64_t)len * 8 >> (8 * (total - 1 - at)));
                w[i] = w[i] << 8 | byte;
            }
        }
#define ROL(x, n) ((x) << (n) | (x) >> (32 - (n)))
        for (int i = 16; i < 80; i++)
            w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        for (int i = 0; i < 80; i++) {
            uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d :
                         i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
            uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            uint32_t t = ROL(a, 5) + f + e + k + w[i];

            e = d; d = c; c = ROL(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 20; i++)
        out[i] = (unsigned char)(h[i / 4] >> (24 - 8 * (i % 4)));
}

static void sha1_hex(const void *data, size_t len, char out[41])
{
    unsigned char digest[20];

    sha1(data, len, digest);
    for (int i = 0; i < 20; i++)
        sprintf(out + i * 2, "%02x", digest[i]);
}

static int same_hex(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b))
        a++, b++;
    return *a == *b;
}

/* the next line of *text into line, without its end; 0 when there is none */
static int next_line(const char **text, char *line, size_t size)
{
    size_t len, n;

    /* SceShell starts its files with a UTF-8 byte order mark */
    if (strncmp(*text, "\xEF\xBB\xBF", 3) == 0)
        *text += 3;
    len = strcspn(*text, "\n");
    if (**text == 0)
        return 0;
    n = len < size ? len : size - 1;
    memcpy(line, *text, n);
    line[n] = 0;
    if (n && line[n - 1] == '\r')
        line[n - 1] = 0;
    *text += len + ((*text)[len] == '\n');
    return 1;
}

/* the value of key in a KEY=value text, "" when it is not there */
static void get_field(const char *text, const char *key, char *out, size_t size)
{
    char line[512];
    size_t len = strlen(key);

    out[0] = 0;
    while (text && next_line(&text, line, sizeof(line)))
        if (strncmp(line, key, len) == 0 && line[len] == '=')
            snprintf(out, size, "%s", line + len + 1);
}

/* one tab-separated hexadecimal number; folder pages are written as 32-bit negatives */
static int get_number(const char **p, int *out)
{
    char *end;

    if (!isxdigit((unsigned char)**p))
        return 0;
    *out = (int)(uint32_t)strtoull(*p, &end, 16);
    if (*end != '\t' && *end != 0)
        return 0;
    *p = *end ? end + 1 : end;
    return 1;
}

static int is_slot(int page, int pos)
{
    return page >= 0 && page < PAGES && pos >= 0 && pos < SLOTS;
}

static int is_folder_page(int page)
{
    return page >= FOLDER_MIN && page < FOLDER_END;
}

static int read_layout(const char *text, Entry *entries)
{
    char line[512];
    int count = 0;

    while (text && count < MAX_ICONS && next_line(&text, line, sizeof(line))) {
        char *value = strchr(line, '=');
        const char *p;
        Entry *e = &entries[count];

        if (value == NULL || line[0] == ';' || line[0] == '#')
            continue;
        *value++ = 0;
        p = value;
        memset(e, 0, sizeof(*e));
        snprintf(e->id, sizeof(e->id), "%s", line);
        if (get_number(&p, &e->page) && get_number(&p, &e->pos)) {
            if (is_slot(e->page, e->pos)) {
                e->valid = 1;
            } else if (is_folder_page(e->page) && e->pos >= 0 && e->pos < SLOTS &&
                       get_number(&p, &e->folder_page) && get_number(&p, &e->folder_pos)) {
                e->valid = is_slot(e->folder_page, e->folder_pos);
                snprintf(e->folder, sizeof(e->folder), "%s", p);
            }
        }
        count++;
    }
    return count;
}

static void copy_column(sqlite3_stmt *st, int column, char *out, size_t size)
{
    const unsigned char *text = sqlite3_column_text(st, column);

    snprintf(out, size, "%s", text ? (const char *)text : "");
}

/* the first column of the first row as text; 0 when there is none */
static int query_text(sqlite3 *db, const char *sql, char *out, size_t size)
{
    sqlite3_stmt *st = NULL;
    int found = 0;

    out[0] = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW) {
        copy_column(st, 0, out, size);
        found = 1;
    }
    sqlite3_finalize(st);
    return found;
}

/* The icons in page order, or -1. The path key is matched signed and unsigned:
 * how SceShell stores numbers above 0x7FFFFFFF is not confirmed. */
static int read_icons(sqlite3 *db, Icon *icons, int *more)
{
    static const char sql[] =
        "SELECT p.pageNo, i.pos, i.type, i.reserved01, i.titleId, "
        "CASE WHEN i.type=5 THEN i.title END, "
        "EXISTS(SELECT 1 FROM tbl_appinfo a WHERE a.titleId=i.titleId "
        "AND a.key IN (2593862978, -1701104318) AND a.val LIKE 'ux0:%') "
        "FROM tbl_appinfo_icon i JOIN tbl_appinfo_page p ON p.pageId=i.pageId "
        "ORDER BY p.pageNo<0, p.pageNo, i.pos";
    sqlite3_stmt *st = NULL;
    int count = 0, rc;

    *more = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK)
        return -1;
    while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
        Icon *i = &icons[count];

        if (count == MAX_ICONS) {
            *more = 1;
            rc = SQLITE_DONE;
            break;
        }
        i->page = sqlite3_column_int(st, 0);
        i->pos = sqlite3_column_int(st, 1);
        i->type = sqlite3_column_int(st, 2);
        i->inner = sqlite3_column_int(st, 3);
        copy_column(st, 4, i->id, sizeof(i->id));
        copy_column(st, 5, i->title, sizeof(i->title));
        i->on_card = sqlite3_column_int(st, 6);
        count++;
    }
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? count : -1;
}

static const Icon *find_folder(const Icon *icons, int count, int inner)
{
    for (int i = 0; i < count; i++)
        if (icons[i].type == TYPE_FOLDER && icons[i].inner == inner)
            return &icons[i];
    return NULL;
}

static void put_place(Out *o, int page, int pos, const char *folder, int folder_page, int folder_pos)
{
    if (is_folder_page(page))
        put(o, "slot %d in folder \"%s\" (%d) at page %d slot %d", pos, folder, page, folder_page, folder_pos);
    else if (page == WAITING)
        put(o, "waiting, no place");
    else
        put(o, "page %d slot %d", page, pos);
}

static const char *yes_no(int value) { return value ? "yes" : "NO"; }

static void report_identity(Out *o, const DiagInput *in, const char *stored_mid)
{
    char mid[256], did[256], aid[256], svr[256], hex[41];

    put(o, "\n[Card identity]\n");
    if (in->id_dat == NULL) {
        put(o, "ux0:id.dat: NOT READABLE\n");
        return;
    }
    get_field(in->id_dat, "MID", mid, sizeof(mid));
    get_field(in->id_dat, "DID", did, sizeof(did));
    get_field(in->id_dat, "AID", aid, sizeof(aid));
    get_field(in->id_dat, "SVR", svr, sizeof(svr));

    /* MID is random, so a shortened hash tells cards apart and reveals nothing */
    if (mid[0]) {
        char salted[300];

        snprintf(salted, sizeof(salted), "vitaswap-diag:%s", mid);
        sha1_hex(salted, strlen(salted), hex);
        put(o, "Card tag (not the real ID): %.8s\n", hex);
    } else {
        put(o, "Card tag: card has no ID\n");
    }
    if (stored_mid == NULL)
        put(o, "Card ID known to this console: unknown, app.db not read\n");
    else
        put(o, "Card ID known to this console: %s\n", yes_no(mid[0] && strcmp(mid, stored_mid) == 0));
    if (did[0] == 0) {
        put(o, "Card names this console as owner: NO, no owner in id.dat\n");
    } else if (in->have_psid) {
        sha1_hex(in->psid, sizeof(in->psid), hex);
        put(o, "Card names this console as owner: %s\n", yes_no(same_hex(did, hex)));
    } else {
        put(o, "Card names this console as owner: unknown\n");
    }

    unsigned long long card_account = strtoull(aid, NULL, 16);

    put(o, "Card has a PSN account: %s\n", yes_no(card_account != 0));
    if (in->have_account) {
        put(o, "Console is signed in: %s\n", yes_no(in->account != 0));
        put(o, "Same account on both: %s\n", yes_no(card_account == in->account));
    } else {
        put(o, "Console account: unknown\n");
    }
    unsigned card_version = (unsigned)strtoul(svr, NULL, 16);

    put(o, "Highest system version seen by card: %08X\n", card_version);
    if (in->have_version) {
        put(o, "System version reported by console: %08X\n", in->version);
        put(o, "Console is at least the card's version: %s\n", yes_no(in->version >= card_version));
    } else {
        put(o, "System version reported by console: unknown\n");
    }
}

/* the storage driver lines that are not commented out */
static void report_config(Out *o, const char *name, const char *text)
{
    static const char *const drivers[] = { "yamt", "storagemgr", "gamesd", "usbmc" };
    char line[512];

    put(o, "%s: %s\n", name, text ? "present" : "not found");
    while (text && next_line(&text, line, sizeof(line))) {
        char *p = line, lower[512];
        size_t i;

        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '#')
            continue;
        for (i = 0; p[i]; i++)
            lower[i] = (char)tolower((unsigned char)p[i]);
        lower[i] = 0;
        for (i = 0; i < sizeof(drivers) / sizeof(*drivers); i++)
            if (strstr(lower, drivers[i])) {
                put(o, "  driver line: %s\n", p);
                break;
            }
    }
}

static void report_layout(Out *o, const DiagInput *in, const Icon *icons, int count, int more)
{
    Entry *entries = calloc(MAX_ICONS, sizeof(*entries));
    int total, bad = 0, card = 0, folders = 0, waiting = 0, same = 0, differ = 0, absent = 0;
    int leftover = 0, blocked = 0, twins = 0;

    if (entries == NULL) {
        put(o, "Not enough memory to compare the layout\n");
        return;
    }
    total = read_layout(in->icon_layout, entries);
    for (int i = 0; i < total; i++)
        bad += !entries[i].valid;

    put(o, "\n[Differences between the home screen and iconlayout.ini]\n");
    for (int i = 0; i < count; i++) {
        const Icon *icon = &icons[i], *folder = NULL;
        Entry *entry = NULL;
        int ok;

        waiting += icon->page == WAITING;
        if (icon->type == TYPE_FOLDER) {
            folders++;
            for (int j = 0; j < i; j++)
                if (icons[j].type == TYPE_FOLDER && strcmp(icons[j].title, icon->title) == 0) {
                    put(o, "Same folder name twice: \"%s\"\n", icon->title);
                    twins++;
                    break;
                }
            continue;
        }
        if (!icon->on_card)
            continue;
        card++;
        for (int j = 0; j < total && entry == NULL; j++)
            if (strcmp(entries[j].id, icon->id) == 0)
                entry = &entries[j];
        if (entry)
            entry->seen = 1;
        if (icon->page == WAITING)
            continue;
        if (is_folder_page(icon->page))
            folder = find_folder(icons, count, icon->page);
        if (entry == NULL || !entry->valid) {
            put(o, "%s: %s in the file\n", icon->id, entry ? "unusable line" : "not");
            absent += entry == NULL;
            continue;
        }
        ok = entry->page == icon->page && entry->pos == icon->pos;
        if (is_folder_page(icon->page))
            ok = ok && folder && entry->folder_page == folder->page &&
                 entry->folder_pos == folder->pos && strcmp(entry->folder, folder->title) == 0;
        if (ok) {
            same++;
            continue;
        }
        differ++;
        put(o, "%s: home screen ", icon->id);
        put_place(o, icon->page, icon->pos, folder ? folder->title : "?", folder ? folder->page : -1,
                  folder ? folder->pos : -1);
        put(o, "; file ");
        put_place(o, entry->page, entry->pos, entry->folder, entry->folder_page, entry->folder_pos);
        put(o, "\n");
    }
    for (int i = 0; i < total; i++) {
        const Entry *e = &entries[i];
        int in_folder = is_folder_page(e->page);
        int page = in_folder ? e->folder_page : e->page, pos = in_folder ? e->folder_pos : e->pos;

        if (!e->seen) {
            leftover++;
            put(o, "%s: in the file, not on the home screen as a card app\n", e->id);
        }
        /* a slot this card needs, held by something the rebuild does not move */
        for (int j = 0; e->valid && j < count; j++)
            if (icons[j].page == page && icons[j].pos == pos && !icons[j].on_card &&
                icons[j].type != TYPE_FOLDER) {
                blocked++;
                put(o, "%s: its slot, page %d slot %d, is taken by %s\n", e->id, page, pos, icons[j].id);
            }
    }

    put(o, "\n[Layout summary]\n");
    put(o, "Icons: %d%s (limit %d), folders: %d, waiting without a place: %d\n", count,
        more ? " or more" : "", ICON_LIMIT, folders, waiting);
    put(o, "Card apps on the home screen: %d\n", card);
    if (card == 0)
        put(o, "  No card apps recognised: the comparison above means nothing\n");
    put(o, "iconlayout.ini: %s, %d lines, %d unusable\n", in->icon_layout ? "present" : "NOT READABLE", total, bad);
    put(o, "Same place in both: %d\n", same);
    put(o, "Different place: %d\n", differ);
    put(o, "Missing from the file: %d\n", absent);
    put(o, "Only in the file: %d\n", leftover);
    put(o, "Slots taken by a non-card app: %d\n", blocked);
    put(o, "Repeated folder names: %d\n", twins);

    put(o, "\n[Home screen]\n");
    for (int i = 0; i < count; i++) {
        const Icon *icon = &icons[i];

        put(o, "%d\t%d\t", icon->page, icon->pos);
        if (icon->type == TYPE_FOLDER)
            put(o, "folder %d \"%s\"\n", icon->inner, icon->title);
        else
            put(o, "%s\t%s\n", icon->id, icon->on_card ? "card" : "console");
    }
    free(entries);
}

static int report_database(Out *o, sqlite3 *db, char *mid, size_t mid_size)
{
    char text[256];

    if (!query_text(db, "PRAGMA integrity_check", text, sizeof(text))) {
        put(o, "Cannot read app.db: %s\n", sqlite3_errmsg(db));
        return -1;
    }
    put(o, "Integrity: %s\n", text);
    query_text(db, "PRAGMA user_version", text, sizeof(text));

    unsigned v = (unsigned)strtol(text, NULL, 10);

    put(o, "State %u (59 on 3.60, 60 on 3.65), schema %u (7 on 3.65), language %u, region %u, format %u, model %u\n",
        v & 0xFF, v >> 8 & 0xFF, v >> 16 & 0x1F, v >> 21 & 0x1F, v >> 26 & 7, v >> 30 & 1);
    query_text(db, "SELECT COUNT(*) FROM tbl_appinfo_page WHERE pageNo>=0", text, sizeof(text));
    put(o, "Home pages: %s\n", text);
    query_text(db, "SELECT COUNT(*) FROM tbl_appinfo_page WHERE pageNo>=0 AND themeFile<>''", text, sizeof(text));
    put(o, "Pages with their own background: %s\n", text);
    query_text(db, "SELECT val FROM tbl_config WHERE ikey=1", mid, mid_size);
    return 0;
}

int diag_report(const DiagInput *in, char *out, size_t size)
{
    Out o = { out, size, 0 };
    sqlite3 *db = NULL;
    Icon *icons = NULL;
    char mid[256] = "";
    int count = -1, more = 0, ok = 0;

    if (size == 0)
        return -1;
    out[0] = 0;
    put(&o, "VitaSwap diagnostic 2\nConsole: %s\nTime: %s\n", in->console, in->time);

    put(&o, "\n[Home screen database]\n");
    if (in->db == NULL || in->db_size < 100) {
        put(&o, "app.db: NOT READABLE\n");
    } else {
        const unsigned char *header = in->db;

        put(&o, "app.db: %d bytes, %s journal%s\n", in->db_size, header[18] == 2 ? "WAL" : "rollback",
            in->db_settled ? "" : ", WAS BEING WRITTEN, run the app again");
        if (memvfs_set(in->db, in->db_size) != SQLITE_OK ||
            sqlite3_open_v2("app.db", &db, SQLITE_OPEN_READONLY, MEMVFS_NAME) != SQLITE_OK)
            put(&o, "Cannot open app.db: %s\n", db ? sqlite3_errmsg(db) : "no SQLite");
        else
            ok = report_database(&o, db, mid, sizeof(mid)) == 0;
    }
    if (in->have_rebuild_flag)
        put(&o, "Rebuild flag: %d (0 asks for a rebuild)\n", in->rebuild_flag);
    else
        put(&o, "Rebuild flag: unknown\n");

    report_identity(&o, in, ok ? mid : NULL);

    put(&o, "\n[Storage driver and plugins]\n");
    report_config(&o, "ur0:tai/boot_config.txt", in->boot_config);
    report_config(&o, "ux0:tai/config.txt", in->ux0_config);
    report_config(&o, "ur0:tai/config.txt", in->ur0_config);

    if (ok) {
        icons = calloc(MAX_ICONS, sizeof(*icons));
        if (icons)
            count = read_icons(db, icons, &more);
        if (count >= 0)
            report_layout(&o, in, icons, count, more);
        else
            put(&o, "\nCannot read the icons: %s\n", icons ? sqlite3_errmsg(db) : "not enough memory");
    }
    free(icons);
    sqlite3_close(db);
    return count >= 0 && !o.full ? 0 : -1;
}
