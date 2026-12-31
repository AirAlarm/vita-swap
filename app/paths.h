#pragma once
/* What the app and the boot plugin agree on. */

#define APP_DB      "ur0:shell/db/app.db"
#define DB_BASE     "ur0:shell/db/app.db.vsbase"    /* app.db as it was; kept as a backup */
#define DB_NEW      "ur0:shell/db/app.db.vsnew"     /* its existence is the request to the plugin */

#define LOCAL_DIR   "ur0:data/vitaswap"
#define CARD_DIR    "ux0:data/vitaswap"
#define LAYOUT      CARD_DIR "/layout.txt"
#define CONFIG      "ur0:tai/config.txt"
#define CARD_CONFIG "ux0:tai/config.txt"
#define BOOT_RESULT LOCAL_DIR "/boot_result.txt"    /* one of these: */
#define BOOT_DONE    '0'
#define BOOT_LATE    '1'
#define BOOT_CHANGED '2'
#define BOOT_FAILED  '3'
