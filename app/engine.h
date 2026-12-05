/* engine: the sorter and library manager. All file work runs on one worker thread.
   The UI thread holds E.mu while it draws a frame; every engine_* call below expects that lock held. */
#pragma once
#include "plat.h"

#define MAXP 1024
#define APP_VERSION "1.7.0"

typedef struct {
    char downloads[MAXP], int_roms[MAXP], sd_roms[MAXP];
    bool use_sd, extract_zips, auto_sort, delete_archives;
    int theme;                   /* 0 follow Android (System), 1 Light, 2 Dark */
    int style;                   /* 0 Clean UI Kit, 1 Glass UI Kit */
    bool move_unknown;           /* move files that aren't recognized to _Unsorted (off: leave them) */
    bool sort_apks;              /* sort .apk files into Roms/android (off: leave them to be installed) */
    bool hz120;                  /* smooth scrolling at 120 Hz on the top screen (off: 60, saves battery) */
    int start_screen;            /* 0 where it's opened, 1 top, 2 bottom, 3 both */
    bool preview;                /* show what will happen (and the space it needs) before Sort now */
} Settings;

enum { ST_INT = 0, ST_SD = 1 };
enum { DK_ROM, DK_EXTRACT, DK_UNSORTED, DK_WAIT, DK_ARCHIVE, DK_PART, DK_UNPACK, DK_PARTS, DK_SKIP, DK_IGNORE };
/* DK_SKIP: not recognized as a ROM, left in Downloads (shown, can be filed by hand)
   DK_IGNORE: everyday files (photos, video, documents, installers): never shown or touched */

typedef struct { char key[16], folder[32], title[32]; } SystemDef;
extern const SystemDef g_systems[];
extern const int g_nsystems;

typedef struct { char name[256]; long long size, unpacked; int kind, sys, storage, nparts; bool failed, arc_ok; char note[300]; char dext[8];
                 long long need; bool nofit, held; } DlItem;   /* held: put back by Undo, so auto-sort leaves it */   /* need: bytes it takes up on its storage (0 when it only moves on the same one); nofit: more than is free */   /* dext: disc image type (iso, ciso...) for the system picker */
typedef struct { char folder[128]; int sys; long long bytes[2]; int files[2]; bool present[2]; } LibSys;
typedef struct { char name[256]; int storage; bool dir; long long bytes; int files; } DirEntry;

typedef struct {
    bool busy, indeterminate;
    char label[128], detail[300];
    long long done, total;
    int files_done, files_total;
    double t0;
    int area;   /* PA_SORT: sorting downloads (Sort page); PA_LIB: library work (Library page) */
} Progress;
enum { PA_SORT, PA_LIB };

/* the last sort that can be undone (read from the move journal) */
typedef struct { char name[200]; bool ok; char why[120]; int files; } UndoItem;
#define UNDO_MAX 48
typedef struct { bool avail; long id; long when; char label[64]; int nitems, nok, nfiles; UndoItem items[UNDO_MAX]; } UndoInfo;

#define LOGN 400
typedef struct {
    pthread_mutex_t mu;
    Settings cfg;
    char data_dir[MAXP];
    bool sd_ok, int_ok;
    long long free_b[2], total_b[2];
    DlItem *dl; int ndl; bool dl_valid;
    LibSys *lib; int nlib; bool lib_valid;
    char dir_folder[128]; DirEntry *dir; int ndir; bool dir_valid;
    Progress prog;
    UndoInfo undo;
    char log[LOGN][240]; int log_head, log_count;
    int sorted_count;
    volatile int stop;
    volatile bool visible;
    int version;                         /* bumps whenever something the UI shows changes */
    void (*notify)(void);                /* wakes the UI thread (set by the platform layer) */
} Engine;
extern Engine E;

void engine_start(const char *data_dir);    /* loads settings, starts the worker */
void engine_save(void);
const char *sys_title(int sys);
int sys_by_folder(const char *folder);
int storage_for(const Settings *cfg, bool sd_ok, const char *folder);
const char *storage_base(const Settings *cfg, int st);
const char *log_line(int i);                 /* 0 = oldest */
void engine_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* requests (queued; results appear in E.*) */
void engine_refresh(void);                   /* downloads list + storage info */
void engine_sort_all(void);
void engine_sort_one(const char *name, int force_sys);   /* force_sys: -2 = decide, -1 = _Unsorted */
void engine_scan_library(void);
void engine_list_folder(const char *folder);
void engine_move_entry(const char *folder, int st, const char *name, const char *to_folder, int to_st);
void engine_delete_entry(const char *folder, int st, const char *name);
void engine_fix_folder(const char *folder);
void engine_stop(void);
void engine_retry(const char *name);          /* forget a failed unpack so it is tried again */
void engine_undo_last(void);                 /* puts the files of the last sort back where they came from */
extern int g_cache_hits;                      /* archive/disc checks answered from the saved cache (tests) */

/* helpers shared with the UI */
void fmt_size(char *out, size_t n, double b);
void fmt_span(char *out, size_t n, double s);
bool is_dir(const char *p);

/* systems that use a disc image type (iso, ciso, cso, chd, bin...); returns how many were written */
int disc_systems(const char *ext, int *out, int max);
