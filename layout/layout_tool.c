/* PC tool around layout.c, for database files that are copies. It works through
 * memdb.c, as the console app does.
 *   layout_tool export app.db out.txt [previous.txt]   (keeps its hide lines)
 *   layout_tool ini    app.db out.ini
 *   layout_tool apply  app.db layout.txt               (changes app.db) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"
#include "memdb.h"

#define SIZE (4 * 1024 * 1024)

/* the file with a 0 after it; stops the program when it cannot be read */
static char *load(const char *path, int *size)
{
    FILE *f = fopen(path, "rb");
    char *data = calloc(1, SIZE);
    size_t n = f && data ? fread(data, 1, SIZE, f) : SIZE;

    if (n == SIZE || ferror(f)) {
        fprintf(stderr, "cannot read %s\n", path);
        exit(1);
    }
    fclose(f);
    if (size)
        *size = (int)n;
    return data;
}

static int save(const char *path, const void *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(data, 1, size, f) == size;

    if (f && fclose(f) != 0)
        ok = 0;
    if (!ok)
        fprintf(stderr, "cannot write %s\n", path);
    return ok;
}

int main(int argc, char **argv)
{
    int exporting = argc > 1 && strcmp(argv[1], "export") == 0;
    int applying = argc > 1 && strcmp(argv[1], "apply") == 0;
    sqlite3 *db = NULL;
    MemDb m;
    int ret;

    if (!(argc == 4 || (argc == 5 && exporting)) || (!exporting && !applying && strcmp(argv[1], "ini"))) {
        fputs("usage: layout_tool export|ini|apply app.db file [previous layout, for export]\n", stderr);
        return 2;
    }
    m.data = (unsigned char *)load(argv[2], &m.size);
    if (memdb_open(&m, &db) != SQLITE_OK) {
        fprintf(stderr, "cannot open %s\n", argv[2]);
        return 1;
    }
    if (applying) {
        LayoutReport r;

        ret = layout_apply(db, load(argv[3], NULL), &r);
        printf("result %d (%s): pages %d, folders %d, placed %d, added %d, missing %d, hidden %d, no picture %d\n",
               ret, r.problem ? r.problem : "ok", r.pages, r.folders, r.placed, r.added, r.missing, r.hidden,
               r.no_picture);
        sqlite3_close(db);
        return ret != LAYOUT_OK || !save(argv[2], m.data, m.size);
    }

    char *text = malloc(SIZE);

    ret = exporting ? layout_export(db, argc == 5 ? load(argv[4], NULL) : NULL, text, SIZE)
                    : layout_ini(db, text, SIZE);
    printf("result %d\n", ret);
    sqlite3_close(db);
    return ret != LAYOUT_OK || !save(argv[3], text, strlen(text));
}
