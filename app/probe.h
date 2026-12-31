#pragma once
#include "paths.h"

/* ENOENT: vsh/app/common/src/sqlite/os_psp2.c, also recmenu/official_recovery.c. */
#define VS_NOENT ((int)0x80010002)
#define SHELL_PLUGIN "ur0:tai/vitaswap.suprx"
#define PROBE_BACKUP LOCAL_DIR "/config.before-probe.txt"
#define PROBE_OLD    LOCAL_DIR "/probe.previous.suprx"
#define PROBE_ARM    LOCAL_DIR "/probe.once"
#define PROBE_USED   LOCAL_DIR "/probe.used"
#define PROBE_TRACE  LOCAL_DIR "/probe.trace"
#define PROBE_LAST   LOCAL_DIR "/probe.last"
#define PROBE_MAGIC  0x56535031u
#define AUTO_STATE   LOCAL_DIR "/auto.state"
#define AUTO_MAGIC   0x56534153u
#define PENDING_DB   CARD_DIR "/pending.db"
#define PENDING_TMP  CARD_DIR "/pending.tmp"

typedef struct { unsigned magic; SceDateTime stamp; } ProbeArm;
typedef struct { unsigned magic; SceDateTime stamp; } AutoState;
enum { PROBE_TIMEOUT, PROBE_BUSY, PROBE_REQUEST, PROBE_FAILED, PROBE_AUTO_REQUEST };
/* Automatic restore waits up to an hour for a quiet launch to succeed. */
#define AUTO_WAIT_SAMPLES 7200
/* Times in half-second samples from the start of the worker, -1 if unseen. */
typedef struct {
    unsigned magic;
    int status, card, refresh, journal, db_change, stamp_change, end, error;
} ProbeTrace;

enum { PROBE_DISABLE, PROBE_ENABLE, PROBE_CHECK, PROBE_AUTO_ENABLE };
extern const char *probe_step;
int probe_install(int action);

static inline int probe_absent(const char *path)
{
    SceIoStat st;
    return sceIoGetstat(path, &st) == VS_NOENT;
}
