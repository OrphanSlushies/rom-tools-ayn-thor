/* backup: the Backups page's side of app/thor-backup.sh. The script does the work as root, on its own; this starts it,
   hands it the settings and reads the small files it leaves in data_dir/backup. All of it runs on its own thread.
   Call everything here with E.mu held. */
#pragma once
#include "engine.h"

#define BK_SAVES "romtools.saves"    /* the game saves outside the apps' own folders */
#define BK_SYSTEM "romtools.system"  /* Wi-Fi networks, settings, default apps, AYN's button setup */
typedef struct {
    char pkg[128], name[100];
    long when;                 /* newest backup, 0 = none */
    long long bytes;
    char ver[40];
    long older[4]; int nolder; /* earlier backups, newest first */
    bool installed, off;       /* off: left out by you */
    char problem[260];
} BkApp;

typedef struct {
    bool ready;                /* the first look is done */
    int root;                  /* -1 not asked yet, 0 no, 1 yes */
    int card;                  /* -1 not known yet, 0 no card, 1 there */
    long long card_free, used;
    bool automatic;
    BkApp *app; int n;
    /* what is running */
    bool running, stopping;
    char mode[12], pkg[128], phase[12];
    int index, count;
    long long done, total;
    /* the last finished run */
    long last_when; char last_mode[12], last_why[16], last_text[300];
    int last_saved, last_same, last_failed, last_later;
} BkInfo;
extern BkInfo g_bk;

void bk_start(void);                               /* engine_start: writes the script, starts the thread */
void bk_set_auto(bool on);
void bk_set_off(const char *pkg, bool off);
void bk_now(const char *pkg);                      /* NULL: everything that changed */
void bk_restore(const char *pkg, long older);      /* 0: the newest */
void bk_restore_all(bool missing);                 /* missing: only apps that are not installed */
void bk_forget(const char *pkg);
void bk_stop(void);
const char *bk_name(const char *pkg);
