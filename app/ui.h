#pragma once
#include "gfx.h"

enum { K_UP = 1, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_X, K_Y, K_L1, K_R1, K_BACK, K_SELECT };
/* screen actions a window asks the platform to do (ui_take_action) */
enum { SA_NONE, SA_MOVE, SA_OPEN_OTHER, SA_CLOSE_THIS };
typedef struct UiState UiState;   /* one per window: each window has its own page, scroll and dialogs */
enum { P_DOWN, P_MOVE, P_UP, P_CANCEL };

extern bool g_has_access;                 /* set by the platform layer */
void plat_request_access(void);           /* opens Android's "All files access" page */
extern const char *g_crash_report;
extern bool g_sys_dark;                   /* Android's dark mode (the Appearance "System" choice follows it) */        /* set by the platform layer when the last run crashed; shown once */

UiState *ui_new(void);
void ui_set_screens(UiState *s, int screens, int here, bool other_open);   /* here: 0 top, 1 bottom, -1 unknown */
int ui_take_action(UiState *s);           /* SA_*: a screen action the user picked */
void ui_pointer(UiState *s, int action, float x, float y);
bool ui_key(UiState *s, int key);         /* false: not used (BACK then goes to the system) */
bool ui_frame(UiState *s, Canvas *c);     /* draws; returns true while it wants another frame soon */
void ui_open_page(UiState *s, int page);  /* for the screenshot tool: 0 Sort, 1 Library, 2 Activity, 3 Settings, 4 Storage */
void ui_debug_open(UiState *s, int what, int arg);   /* for the screenshot tool */
