/* Install only on explicit confirmation. Never remove or truncate config.txt. */
#ifndef PROBE_TEST
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdlib.h>
#include <string.h>
#endif
#include "probe.h"

/* One foreground job. Keep the first failing Vita call, even across cleanup. */
const char *probe_step;
static int io_error;

static int ok(int result)
{
    if (result < 0 && !io_error) io_error = result;
    return result >= 0;
}

static char *load(const char *path, int *size)
{
    SceIoStat st;
    if (!ok(sceIoGetstat(path, &st)) || st.st_size <= 0 || st.st_size > 256 * 1024)
        return NULL;
    *size = (int)st.st_size;
    char *data = malloc(*size + 1);
    if (!data) return NULL;
    int fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    int n = !ok(fd) ? -1 : sceIoRead(fd, data, *size);
    if (fd >= 0) ok(sceIoClose(fd));
    if (!ok(n) || n != *size || io_error) {
        free(data);
        return NULL;
    }
    data[n] = 0;
    return data;
}

static int matches(const char *path, const void *data, int size)
{
    int n;
    char *copy = load(path, &n);
    int ok = copy && n == size && !memcmp(data, copy, size);
    free(copy);
    return ok;
}

static int missing(const char *path)
{
    SceIoStat st;
    probe_step = path;
    int ret = sceIoGetstat(path, &st);
    if (ret == VS_NOENT) return 1;
    ok(ret);
    return 0;
}

/* Allow replacing the plugin only when our config entry and backup own it. */
static int plugin_ok(const char *path, const void *data, int size, int owned)
{
    if (missing(path)) return 1;
    if (io_error) return 0;
    if (matches(path, data, size) && !io_error) return 1;
    return owned && !io_error;
}

/* Stage and verify before replacing. Preserve one differing plugin, never a backup file. */
static int publish(const char *path, const void *data, int size, int replace)
{
    const char *tmp = LOCAL_DIR "/probe.tmp";
    int existed = !missing(path);
    if (io_error) return -1;
    if (existed && matches(path, data, size) && !io_error) return 0;
    if (io_error || (existed && !replace)) return -1;
    int fd = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (!ok(fd)) return -1;
    int n = sceIoWrite(fd, data, size);
    int written = ok(n) && n == size && ok(sceIoSyncByFd(fd, 0));
    if (!ok(sceIoClose(fd)) || !written || !matches(tmp, data, size) || io_error) return -1;
    if (existed) {
        int old_missing = missing(PROBE_OLD);
        if (io_error) return -1;
        probe_step = path;
        if (old_missing) {
            if (!ok(sceIoRename(path, PROBE_OLD)) || !ok(sceIoSync("ur0:", 0))) return -1;
        } else if (!ok(sceIoRemove(path))) {
            return -1;
        }
    }
    probe_step = path;
    if (!ok(sceIoRename(tmp, path)) || !ok(sceIoSync("ur0:", 0))) return -1;
    return matches(path, data, size) && !io_error ? 0 : -1;
}

static int edit(char *cfg, int offset, const char *bytes, int length)
{
    probe_step = "Edit " CONFIG;
    if (!matches(CONFIG, cfg, (int)strlen(cfg))) return -1;
    int fd = sceIoOpen(CONFIG, SCE_O_WRONLY, 0);
    if (!ok(fd)) return -1;
    int n = sceIoPwrite(fd, bytes, length, offset);
    int written = ok(n) && n == length && ok(sceIoSyncByFd(fd, 0));
    if (!ok(sceIoClose(fd)) || !written) return -1;
    memcpy(cfg + offset, bytes, length);
    return matches(CONFIG, cfg, (int)strlen(cfg)) ? 0 : -1;
}

static int discard(const char *path)
{
    probe_step = path;
    int ret = sceIoRemove(path);
    return ret == VS_NOENT || ok(ret) ? 0 : -1;
}

int probe_install(int action)
{
    static const char block[] = "\n#main\n#" SHELL_PLUGIN "\n";
    SceIoStat id;
    int size, n, ret = -1;
    io_error = 0;
    probe_step = "Read " CONFIG;
    char *cfg = load(CONFIG, &size), *plugin = NULL;
    if (!cfg || strlen(cfg) != (size_t)size) goto done;
    char *line = strstr(cfg, SHELL_PLUGIN);
    int at = line ? (int)(line - cfg) - 8 : size;
    /* Refuse to change a hand-installed entry, a duplicate or a different section. */
    if (action == PROBE_DISABLE) {
        if (discard(PROBE_ARM) < 0 || !ok(sceIoSync("ur0:", 0))) goto done;
    }
    probe_step = "Plugin entry in " CONFIG;
    if (line && (at < 0 || strstr(line + 1, SHELL_PLUGIN) ||
        (strncmp(cfg + at, block, sizeof(block)-1) &&
         strncmp(cfg + at, "\n*main\n#" SHELL_PLUGIN "\n", sizeof(block)-1) &&
         strncmp(cfg + at, "\n*main\n " SHELL_PLUGIN "\n", sizeof(block)-1)))) goto done;
    if (action == PROBE_DISABLE) {
        if (!line) goto done;
        if (line[-1] == ' ' && edit(cfg, at + 7, "#", 1) < 0) goto done;
        ret = sceIoSync("ur0:", 0);
        goto done;
    }
    if (line && (size_t)(size - at) != sizeof(block)-1) goto done;
    if (!missing(CARD_CONFIG) || !missing(DB_NEW) || !missing(PROBE_ARM)) goto done;
    probe_step = "Check *main in " CONFIG;
    if (strchr(cfg, '!') || !strstr(cfg, "*main") || !matches(CONFIG, cfg, size)) goto done;
    probe_step = "ux0:id.dat";
    if (!ok(sceIoGetstat(probe_step, &id)) || id.st_size <= 0) goto done;
    SceIoStat st;
    probe_step = LAYOUT;
    if (!ok(sceIoGetstat(LAYOUT, &st)) || st.st_size <= 0) goto done;
    int backed_up = !missing(PROBE_BACKUP);
    if (io_error) goto done;
    if (backed_up && !matches(PROBE_BACKUP, cfg, at)) goto done;
    if (io_error) goto done;
    int owned = line && backed_up;
    probe_step = "app0:vitaswap.suprx";
    plugin = load(probe_step, &n);
    if (!plugin || !plugin_ok(SHELL_PLUGIN, plugin, n, owned)) goto done;
    if (action != PROBE_ENABLE && action != PROBE_AUTO_ENABLE) {
        if (action == PROBE_CHECK) ret = 0;
        goto done;
    }
    if (publish(PROBE_BACKUP, cfg, at, 0) < 0 || publish(SHELL_PLUGIN, plugin, n, owned) < 0) goto done;
    if (!line) {
        char *larger = realloc(cfg, size + sizeof(block));
        if (!larger) goto done;
        cfg = larger;
        cfg[size + sizeof(block) - 1] = 0;
        if (edit(cfg, size, block, sizeof(block) - 1) < 0) goto done;
    }
    /* Even a short append above leaves only comments. Activate the section first. */
    if (cfg[at+1] == '#' && edit(cfg, at+1, "*", 1) < 0) goto done;
    if (cfg[at+7] == '#' && edit(cfg, at+7, " ", 1) < 0) goto done;
    if (discard(PROBE_USED) < 0 || discard(PROBE_TRACE) < 0 || discard(PROBE_LAST) < 0 ||
        !ok(sceIoSync("ur0:", 0))) goto done;
    if (action == PROBE_AUTO_ENABLE) {
        ret = 0;
        goto done;
    }
    ProbeArm arm = { PROBE_MAGIC, id.st_mtime };
    ret = publish(PROBE_ARM, &arm, sizeof(arm), 0);
done:
    free(plugin);
    free(cfg);
    return io_error ? io_error : ret;
}
