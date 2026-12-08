/* art: box art for the games on the Storage page, from the LaunchBox Games Database.
   Turning it on downloads the database's game list once (gamesdb.launchbox-app.com/Metadata.zip),
   keeps only a small index of the box art of the systems ROM Tools knows (data_dir/art/index.txt),
   then fetches each game's front cover the first time it is shown (images.launchbox-app.com) and
   keeps a small JPEG of it (data_dir/art/<system>/, about 15 KB a game). Everything runs on its own thread. */
#pragma once
#include "engine.h"

enum { ART_OFF, ART_GETTING, ART_READY, ART_FAILED };
typedef struct { uint32_t *px; int w, h; } ArtImg;      /* pixels in the canvas format (R in the low byte) */

typedef struct {
    int state;                 /* ART_* */
    char msg[200];             /* what's happening, or why it failed */
    long long done, total;     /* the game list download */
    int games;                 /* games in the index */
    long when;                 /* when the index was made */
    long long cache_bytes;     /* covers kept on this device */
    bool started;              /* the saved index (if any) has been read */
} ArtInfo;
extern ArtInfo g_art;          /* read and written under E.mu */

void art_start(void);                          /* engine_start: loads the index, starts the thread */
void art_get_list(void);                       /* downloads the game list (again) and builds the index */
void art_forget(void);                         /* deletes the index and every saved cover */
/* the cover of a game (sys: its system; name: its file or folder name). NULL while it isn't there:
   the first call asks for it, and the UI is woken when it arrives. Call with E.mu held. */
const ArtImg *art_cover(int sys, const char *name);
/* true when the game has no cover in the database (so a placeholder is final) */
bool art_missing(int sys, const char *name);
/* the words of a title that matter for matching: "legendofzeldaminishcap" from
   "Legend of Zelda, The - The Minish Cap (USA).gba" and from "The Legend of Zelda: The Minish Cap" */
void title_key(char *out, size_t n, const char *title);

/* platform: downloads url into dest (0 done, else failed), and reads a picture file into pixels
   (malloc'd, canvas format) no bigger than maxw x maxh. android_main.c and the tests supply them. */
int plat_fetch(const char *url, const char *dest, void (*progress)(long long done, long long total));
uint32_t *plat_decode_image(const char *path, int maxw, int maxh, int *w, int *h);
/* writes a small JPEG of the picture in src, no bigger than maxw x maxh (0 done): about 15 KB a cover */
int plat_make_thumb(const char *src, const char *dst, int maxw, int maxh);
