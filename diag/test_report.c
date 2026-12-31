/* PC test of the report, on a made-up app.db with SceShell's table layout. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include "report.h"

static int s_failed;
static char s_out[65536];

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); s_failed++; } } while (0)
#define HAS(text) CHECK(strstr(s_out, text) != NULL)
#define HAS_NOT(text) CHECK(strstr(s_out, text) == NULL)

#define MID "0123456789ABCDEF0123456789ABCDEF"
#define AID "1122334455667788"
#define DIG "FEDCBA9876543210FEDCBA9876543210FEDCBA98"

static const char s_sql[] =
    "CREATE TABLE tbl_appinfo_page(pageId INTEGER PRIMARY KEY NOT NULL,pageNo INT NOT NULL,themeFile TEXT);"
    "CREATE TABLE tbl_appinfo_icon(pageId REFERENCES tbl_appinfo_page(pageId) ON DELETE RESTRICT NOT NULL,"
    "pos INT NOT NULL,title TEXT COLLATE NOCASE,type NOT NULL,titleId TEXT,reserved01,PRIMARY KEY(pageId,pos));"
    "CREATE TABLE tbl_appinfo(titleId TEXT NOT NULL,key INTEGER NOT NULL,val,PRIMARY KEY(titleId,key));"
    "CREATE TABLE tbl_config(ikey INTEGER PRIMARY KEY NOT NULL,val);"
    "INSERT INTO tbl_config VALUES(1,'" MID "');"
    "INSERT INTO tbl_appinfo_page VALUES(1,-100000000,NULL),(2,0,NULL),(3,1,'ur0:x.dds'),(4,-10000001,NULL),(5,-10000002,NULL);"
    "INSERT INTO tbl_appinfo_icon VALUES"
    "(2,0,'Sys',0,'NPXS10015',NULL),(2,1,'Same',0,'SAME00001',NULL),(2,2,'Moved',0,'MOVE00001',NULL),"
    "(2,3,'Games',5,NULL,-10000001),(3,0,'games',5,NULL,-10000002),(3,1,'Games',5,NULL,-10000003),"
    "(4,0,'In',0,'FOLD00001',NULL),(4,1,'In2',0,'FOLD00002',NULL),(1,0,'Wait',0,'WAIT00001',NULL),"
    "(3,2,'New',0,'NEWA00001',NULL),(3,3,'Bad',0,'BADL00001',NULL);"
    "INSERT INTO tbl_appinfo VALUES('SAME00001',2593862978,'ux0:app/SAME00001'),"
    "('MOVE00001',-1701104318,'ux0:app/MOVE00001'),('FOLD00001',2593862978,'ux0:app/FOLD00001'),"
    "('FOLD00002',2593862978,'ux0:app/FOLD00002'),('WAIT00001',2593862978,'ux0:app/WAIT00001'),"
    "('NEWA00001',2593862978,'ux0:app/NEWA00001'),('BADL00001',2593862978,'ux0:app/BADL00001'),"
    "('NPXS10015',2593862978,'vs0:app/NPXS10015');"
    /* state 60, schema 7, language 1, region 2 */
    "PRAGMA user_version=4261692;";

static const char s_layout[] =
    "\xEF\xBB\xBF" "SAME00001=00000000\t00000001\r\n"
    "MOVE00001=00000000\t00000000\r\n"
    "FOLD00001=ff67697f\t00000000\t00000000\t00000003\tGames\r\n"
    "FOLD00002=ff67697f\t00000001\t00000001\t00000003\tGames\r\n"
    "BADL00001=0000000a\t00000000\r\n"
    "GONE00001=00000002\t00000005";

static void hex(const void *data, size_t len, char *out)
{
    unsigned char digest[20];

    sha1(data, len, digest);
    for (int i = 0; i < 20; i++)
        sprintf(out + i * 2, "%02X", digest[i]);
}

int main(void)
{
    char text[64], did[41], id_dat[512];
    sqlite3 *db = NULL;
    sqlite3_int64 size = 0;
    DiagInput in;

    hex("", 0, text);
    CHECK(strcmp(text, "DA39A3EE5E6B4B0D3255BFEF95601890AFD80709") == 0);
    hex("abc", 3, text);
    CHECK(strcmp(text, "A9993E364706816ABA3E25717850C26C9CD0D89D") == 0);
    hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, text);
    CHECK(strcmp(text, "84983E441C3BD26EBAAE4AA1F95129E5E54670F1") == 0);

    CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
    CHECK(sqlite3_exec(db, s_sql, NULL, NULL, NULL) == SQLITE_OK);
    unsigned char *image = sqlite3_serialize(db, "main", &size, 0);
    sqlite3_close(db);
    CHECK(image != NULL);
    if (image == NULL)
        return 1;
    unsigned char *original = malloc(size);
    memcpy(original, image, size);

    memset(&in, 0, sizeof(in));
    memcpy(in.psid, "0123456789abcdef", 16);
    hex(in.psid, 16, did);
    snprintf(id_dat, sizeof(id_dat), "\xEF\xBB\xBF" "MID=" MID "\r\nDID=%s\r\nAID=" AID "\r\nOID=SecretName\r\nSVR=03650000\r\nDIG=" DIG "\r\n", did);
    in.console = "PCH-1000";
    in.time = "now";
    in.id_dat = id_dat;
    in.icon_layout = s_layout;
    in.boot_config = "# ur0:tai/yamt_old.skprx\n- load\tur0:tai/YAMT.skprx\n";
    in.db = image;
    in.db_size = (int)size;
    in.db_settled = 1;
    in.have_psid = in.have_account = in.have_version = in.have_rebuild_flag = 1;
    in.account = 0x1122334455667788ULL;
    in.version = 0x03650000;
    in.rebuild_flag = 1;

    CHECK(diag_report(&in, s_out, sizeof(s_out)) == 0);
    puts(s_out);
    HAS("Integrity: ok");
    HAS("State 60 (59 on 3.60, 60 on 3.65), schema 7 (7 on 3.65), language 1, region 2, format 0, model 0");
    HAS("Home pages: 2\n");
    HAS("Pages with their own background: 1\n");
    HAS("Card ID known to this console: yes");
    HAS("Card names this console as owner: yes");
    HAS("Same account on both: yes");
    HAS("Console is at least the card's version: yes");
    HAS("driver line: - load\tur0:tai/YAMT.skprx");
    HAS_NOT("yamt_old");
    HAS("ux0:tai/config.txt: not found");
    HAS("MOVE00001: home screen page 0 slot 2; file page 0 slot 0");
    HAS("MOVE00001: its slot, page 0 slot 0, is taken by NPXS10015");
    HAS("FOLD00002: home screen slot 1 in folder \"Games\" (-10000001) at page 0 slot 3; "
        "file slot 1 in folder \"Games\" (-10000001) at page 1 slot 3");
    HAS_NOT("FOLD00001: ");
    HAS("NEWA00001: not in the file");
    HAS("BADL00001: unusable line in the file");
    HAS("GONE00001: in the file, not on the home screen");
    HAS("Icons: 11 (limit 500), folders: 3, waiting without a place: 1");
    HAS("Card apps on the home screen: 7");
    HAS("iconlayout.ini: present, 6 lines, 1 unusable");
    HAS("Same place in both: 2\n");
    HAS("Different place: 2\n");
    HAS("Missing from the file: 1\n");
    HAS("Only in the file: 1\n");
    HAS("Slots taken by a non-card app: 1\n");
    HAS("Repeated folder names: 1\n");

    /* nothing private gets out */
    HAS_NOT(MID); HAS_NOT(did); HAS_NOT(AID); HAS_NOT("SecretName"); HAS_NOT(DIG);
    for (char *p = did; *p; p++)
        if (*p >= 'A' && *p <= 'F')
            *p += 'a' - 'A';
    HAS_NOT(did);

    /* another console: other owner, other account, spoofed older version */
    in.psid[0] ^= 1;
    in.account = 5;
    in.version = 0x03600000;
    CHECK(diag_report(&in, s_out, sizeof(s_out)) == 0);
    HAS("Card names this console as owner: NO");
    HAS("Same account on both: NO");
    HAS("Console is at least the card's version: NO");

    /* the database can neither be opened for writing nor changed */
    db = NULL;
    CHECK(sqlite3_open_v2("app.db", &db, SQLITE_OPEN_READWRITE, MEMVFS_NAME) != SQLITE_OK);
    sqlite3_close(db);
    CHECK(sqlite3_open_v2("app.db", &db, SQLITE_OPEN_READONLY, MEMVFS_NAME) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "DELETE FROM tbl_config", NULL, NULL, NULL) != SQLITE_OK);
    sqlite3_close(db);
    CHECK(memcmp(image, original, size) == 0);

    /* failures are reported, never hidden */
    CHECK(diag_report(&in, s_out, 300) == -1);
    CHECK(strlen(s_out) < 300);
    in.db_size = (int)size / 2;
    diag_report(&in, s_out, sizeof(s_out));
    HAS_NOT("Integrity: ok");
    memset(image, 0x55, size);
    in.db_size = (int)size;
    CHECK(diag_report(&in, s_out, sizeof(s_out)) == -1);
    HAS("Cannot read app.db");
    HAS("Card ID known to this console: unknown");
    in.db = NULL;
    in.id_dat = in.icon_layout = NULL;
    CHECK(diag_report(&in, s_out, sizeof(s_out)) == -1);
    HAS("app.db: NOT READABLE");
    HAS("ux0:id.dat: NOT READABLE");

    free(original);
    sqlite3_free(image);
    puts(s_failed ? "TESTS FAILED" : "ALL TESTS PASSED");
    return s_failed != 0;
}
