/* The music player (P, user request 2026-11-27): in a multiplayer level, a player over the running
 * game in the layout of a Winamp skin's main window and playlist, built from Oni's own menu art,
 * that picks the music this PC hears. Client side only: nothing reaches the game state, the action
 * records or the network, so it can't desync anything. P does nothing in developer mode.
 *
 * What plays. The playlist is "Level music" (whatever the map's scripts play, as without the
 * player) and every music ambient loaded: names starting mus_ or atm_ (Oni's soundtrack and
 * atmospheres, sorted as SS2 keeps them), main_menu_win (the main theme) and any other ambient a
 * level started with sound_music_start in this session (a mod map's own track; volume.c tells us),
 * and every one the scripts on disk play as music, read once at startup (mods' music in level0:
 * see "The scripts' music").
 * A track is an ambient, as the scripts play music: SS2 plays its in sound, then its loop's parts
 * (permutations) in a random order for as long as it plays. One whose loop has no sound in this
 * level0 (atm_cl08, atm_cl14, atm_ft61 in AE's: cut content) isn't listed.
 *   - a chosen track: our own play of its ambient (volume_music_start, the Music category), started
 *     outside the ticks; the level's music plays on unheard (volume_level_mute: DirectSound volume
 *     only), so its scripts, which stop and change their music by name, run exactly as on every
 *     other PC. Stop silences the level's music the same way. A track left (another chosen, Stop)
 *     fades out over FADE_MS and ends (SSrAmbient_SetVolume 0x482000, then SSrAmbient_Halt), never
 *     by SS2's stop, whose out sound waits for the loop's part to end (up to 15 s over the next).
 *   - Pause stops the channels of the music heard (ours, or the level's) as the pause menu stops a
 *     channel (volume_music_pause); closing the pause menu plays every paused channel again
 *     (0x483660, called at 0x4d3069), so ours are paused again at once there. Every frame the music
 *     heard is checked too: a new channel (the level's next track, a part's channel) pauses.
 *   - our plays (the last OWN_MAX, so a track's out sound isn't silenced when the next starts) are
 *     never the level's, and rollback never takes them (music_play_owned, rollback.c): started
 *     between ticks, a resync's checkpoint restore stopped every ambient started since.
 *   - one that ended anyway (a level load, level0 swapped) starts again (once a second at most).
 * Choice, Shuffle, Repeat and the playlist's place last the session; the Shuffle, Repeat and
 * playlist buttons, the entries unchecked and the window's place are saved (Arklite.ini [music]).
 *
 * Checkboxes (user request 2026-11-27): an entry unchecked is never a step's: Next, Previous (Shuffle's
 * history too), Shuffle's pick and the playlist playing on pass over it; a double click, Enter or
 * Eject still plays it. Nothing else checked: the entry heard again (if checked), else the level's
 * music. Saved at each toggle by name ([music] unchecked, comma separated, other level0s' names
 * kept; level_unchecked for "Level music").
 *
 * A track's length: its in sound and each part of its loop once (SSrSoundData_GetDuration 0x47f790,
 * 60ths), the time to hear all of it; the playlist shows it, the time and the position bar count
 * through it. Repeat on (the default) loops the track as Oni does (the time starts over at its
 * length); off, the next track starts when it has played its length (Shuffle: a random one), so
 * the playlist plays on. The level's music is the level's: no advance from it.
 *
 * The window. Main: title, playlist and close buttons; the time in LCD digits (big_font.c's
 * clock, the finale's) beside play, pause or stop; the track's name (scrolling when long), its
 * rate, kbps and stereo or mono, the Music volume (the Options slider's value, saved); the position
 * bar; previous, play, pause, stop, next, eject (back to the level's music), shuffle, repeat.
 * Playlist: the entries with their checkbox (the checkbox's box tiled at CHECK, a vector X as
 * ps_oniUI_checkbox_on's) and length, the one playing in green, an unchecked one dim, the selected
 * one on the list's highlight, a scroll bar; under it the keys. Winamp's keys: Z previous, X play, C pause,
 * V stop, B next, S shuffle, R repeat; arrows, Page Up/Down, Home, End select, Enter plays, Space
 * checks; P or Esc closes. Mouse: buttons and checkboxes act on release over them, double click plays an entry, the wheel and
 * the scroll bar scroll, the title rows drag the window, the volume drags.
 *
 * Drawing (mp_hud.c's console display hook, over everything): the parts in the menus' own pixels
 * at the menus' scale (menu_scale_overlay_begin: Menu UI Scale, their smoothed copies of the art,
 * menu_text.c's Tahoma at the size), Oni's PartSpecs: ps_oniUI_outline (each window's frame, over
 * ps_black_none_none at BACK_ALPHA), ps_oniUI_background (the LCD, title and list boxes),
 * ps_oniUI_hilite (a pressed button, the selected row), ps_oniUI_progressbar_track/_fill,
 * ps_oniUI_sl_track/_thumb (volume), ps_oniUI_sb_v_track, ps_oniUI_thumb and the arrows (scroll
 * bar), and buttons from the checkbox's 18x18 box tiled as mp_menu.c's box buttons (3 px ends 1:1,
 * the 12 px dithered middle repeated, so sizes are 6 + 4n). Then, in screen pixels, every symbol
 * on the buttons and the LCD digits: vector shapes (signed distance, a pixel of antialiasing) made
 * at their size on screen into one white ARGB4444 texture (ATLAS), tinted as drawn. The cursor last.
 * While it's up this PC's player gets no input, as with F2 (char_menu.c): net.c, live_menu.c,
 * chat.c and menu_wheel.c check music_menu_open. */
#include "arklite.h"

void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

typedef struct { int x, y; } POINT;
typedef struct { int left, top, right, bottom; } RECT;
__declspec(dllimport) short WINAPI GetAsyncKeyState(int);
__declspec(dllimport) void * WINAPI GetForegroundWindow(void);
__declspec(dllimport) u32  WINAPI GetWindowThreadProcessId(void *, u32 *);
__declspec(dllimport) u32  WINAPI GetCurrentProcessId(void);
__declspec(dllimport) int  WINAPI GetCursorPos(POINT *);
__declspec(dllimport) int  WINAPI ScreenToClient(void *, POINT *);
__declspec(dllimport) int  WINAPI GetClientRect(void *, RECT *);
__declspec(dllimport) u32  WINAPI GetTickCount(void);
__declspec(dllimport) int  WINAPI CloseHandle(HANDLE);
__declspec(dllimport) int  WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) u32  WINAPI GetFileSize(HANDLE, u32 *);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int  WINAPI VirtualFree(void *, u32, u32);
#define MEM_COMMIT     0x1000
#define MEM_RESERVE    0x2000
#define MEM_RELEASE    0x8000
#define PAGE_READWRITE 0x04

/* ---- Engine -------------------------------------------------------------------------------- */

#define ONrLevel_GetCurrent     ((u16 (ONI_FC *)(void))0x5054c0)
#define ONgGameState            (*(u8 **)0x5ece7c)
#define LIrMode_GetGameInput    ((u32 (ONI_FC *)(void))0x403f60)
#define LIrMode_SetGameInput    ((void (ONI_FC *)(u32))0x403f70)
#define M3rScreen_Width         ((u16 (ONI_FC *)(void))0x41e0f0)
#define M3rScreen_Height        ((u16 (ONI_FC *)(void))0x41e130)
#define TMrInstance_GetDataPtr  ((u16 (ONI_FC *)(u32, const char *, void *))0x4232e0)
#define M3rTextureMap_New       ((u16 (ONI_FC *)(u32, u32, u32, u32, u32, const char *, u8 **))0x41eb00)
#define M3rDraw_State_Push      ((void (ONI_FC *)(void))0x41e1f0)
#define M3rDraw_State_Pop       ((void (ONI_FC *)(void))0x41e2b0)
#define M3rDraw_State_SetPtr    ((void (ONI_FC *)(u32, const void *))0x41e1b0)
#define M3rDraw_State_SetInt    ((void (ONI_FC *)(u32, u32))0x41e170)
#define M3rDraw_State_Commit    ((void (ONI_FC *)(void))0x41e340)
#define M3rDraw_Sprite          ((u32 (ONI_FC *)(const float *, const float *))0x41a5e0)
#define PSrPartSpec_Draw        ((void (ONI_FC *)(void *, u32, const float *, u32, u32, u32))0x46a610)   /* ECX partspec, EDX parts, [at], [w], [h], [alpha] */
#define WMrCursor_Get           ((u8 *(ONI_FC *)(u32))0x4687d0)
#define WM_CURSOR_ARROW         1
#define PS_MIDDLE_MIDDLE        0x10
#define PS_ALL                  0xffff
#define TAG_PSpc                0x50537063
#define PSPC_TEXTURE(ps)        (*(u8 **)((u8 *)(ps) + 72))   /* lt[3][3], br[3][3] {x, y int16}, then the TXMP */
#define STATE_APPEARANCE        0
#define STATE_INTERPOLATION     1
#define STATE_FILL              2
#define STATE_TEXTURE           4
#define STATE_SHADE             7
#define STATE_ALPHA             9
#define PIXEL_ARGB4444          0
#define TXMP_W(t)               (*(u16 *)((t) + 0x84))
#define TXMP_H(t)               (*(u16 *)((t) + 0x86))
#define TXMP_TEXELS(t)          (*(u8 **)((t) + 0x94))
#define TXMP_DIRTY(t)           (*(u8 *)((t) + 0xa0))

/* The game's text context (mp_hud.c): family +0, color +0xc, size +0x10, style +0x14 (0 plain, 1 bold) */
#define ONgTextContext          (*(u8 **)0x5ece70)
#define TSrContext_SetColor     ((u16 (ONI_FC *)(void *, u32))0x42ee50)
#define TSrContext_Measure      ((u16 (ONI_FC *)(void *, const char *, short *))0x42e920)
#define TSrContext_GetFont      ((void *(ONI_FC *)(void *, u32))0x42e8c0)
#define TSrFont_LineHeight      ((u16 (ONI_FC *)(void *))0x42eec0)
#define TSrContext_SetSize      ((u16 (ONI_FC *)(void *, u32))0x42ed50)
#define TSrContext_Draw         ((u16 (ONI_FC *)(void *, const char *, u32, u32, short *))0x42df00)
#define CTX_COLOR(c)            (*(u32 *)((c) + 0xc))
#define CTX_SIZE(c)             (*(u16 *)((c) + 0x10))
#define CTX_STYLE(c)            (*(u32 *)((c) + 0x14))
#define CONTEXT_FONT            3

/* SS2. Ambients: SSgAmbientSounds (a UUtMemory_Array: +4 count, +0x10 the SStAmbient pointers,
 * sorted by name); Oni's name table (*0x61fa28, AUrHashTable_Find 0x437880: ECX table, EDX
 * &{name, 0}, the element's +4 the ambient), as OSrMusic_Start (0x512750) looks one up. SStAmbient:
 * name[32] +0, priority +0x20 (3 highest, as music gets), base track +0x48, in sound +0x50 (SStGroup:
 * its permutations +0x30, an array of 0x38-byte entries, the SNDD at +0x14). SNDD: channels +6
 * (u16), samples a second +8, bytes a second +0xc. */
#define SSgAmbientSounds        (*(u8 **)0x5eb718)
#define OSgAmbientTable         (*(void **)0x61fa28)
#define AUrHashTable_Find       ((u32 *(ONI_FC *)(void *, void *))0x437880)
#define SSrSoundData_GetDuration ((u32 (ONI_FC *)(void *))0x47f790)   /* 60ths */
#define SSrAmbient_Halt         ((void (ONI_FC *)(u32))0x481d90)   /* at once */
#define SSrAmbient_SetVolume    ((void (ONI_FC *)(u32, u32, float, float))0x482000)   /* ECX the play, [volume], [seconds] */
#define SSrChannels_Resume      ((void (*)(void))0x483660)
#define ONcPauseMenu_ResumeCall 0x4d3069
#define MARRAY_COUNT(a)         (*(u32 *)((u8 *)(a) + 4))
#define MARRAY_DATA(a)          (*(u8 **)((u8 *)(a) + 0x10))
#define AMB_PRIORITY(a)         (*(u32 *)((u8 *)(a) + 0x20))
#define AMB_BASE(a)             (*(u8 **)((u8 *)(a) + 0x48))
#define AMB_IN(a)               (*(u8 **)((u8 *)(a) + 0x50))
#define GROUP_PERMS(g)          (*(u8 **)((g) + 0x30))
#define PERM_SIZE               0x38
#define PERM_SOUND(p)           (*(u8 **)((p) + 0x14))
#define SNDD_CHANNELS(s)        (*(u16 *)((s) + 6))
#define SNDD_RATE(s)            (*(u32 *)((s) + 8))
#define SNDD_BYTES_SEC(s)       (*(u32 *)((s) + 0xc))

/* ---- Keys ---------------------------------------------------------------------------------- */

#define VK_LBUTTON 0x01
#define VK_RETURN  0x0d
#define VK_ESCAPE  0x1b
#define VK_PRIOR   0x21
#define VK_NEXT    0x22
#define VK_END     0x23
#define VK_HOME    0x24
#define VK_UP      0x26
#define VK_DOWN    0x28
#define VK_SPACE   0x20
#define VK_B       0x42
#define VK_C       0x43
#define VK_R       0x52
#define VK_S       0x53
#define VK_V       0x56
#define VK_X       0x58
#define VK_Z       0x5a

/* ---- Look ---------------------------------------------------------------------------------- */

#define ORANGE      0xffff7f00u   /* the menus' titles and text (255 127 0 in the stock WMDDs) */
#define GREEN       0xff50dc50u   /* the entry playing, a button that's on */
#define WHITE       0xffffffffu
#define GRAY        0xffa0a0a0u
#define DIM         0xff706050u   /* an empty field */
#define BACK_ALPHA  150           /* the black under each window's frame */
#define GHOST       41            /* the LCD stopped: every segment faint (16%) */

/* The layout, in the menus' pixels (at 100%) */
#define PLAYER_W    352
#define MAIN_H      150
#define LIST_H      244
#define WIN_GAP     2
#define PAD         12
#define ROW1_Y      18            /* the title row: inside the frame's dark area (its inner band ends 12 px down), */
#define ROW1_H      18            /* the title and the buttons on it centered on one line */
#define LCD_W       108
#define LCD_H       46
#define LCD_INK     24            /* the digits' height */
#define TBOX_H      20
#define TBOX_GAP    4             /* between the LCD and the title box */
#define INFO_W      148           /* rate, kbps and stereo, then the volume */
#define POS_H       12
#define BTN_W       30
#define BTN_H       22
#define BTN_STEP    32
#define SMALL_W     26
#define ICON        16            /* a transport symbol's box */
#define ROW_H       14
#define CHECK       10            /* a row's checkbox (the checkbox's box tiled: 6 + 4n) */
#define CHECK_X     4             /* ...from the list's left, */
#define TEXT_X      18            /* its text */
#define SB_W        16
#define SB_ARROW    16
#define SB_THUMB_MIN 12
#define VOL_H       18
#define THUMB_W     9
#define THUMB_H     14
#define REPEAT_MS   400           /* a held scroll arrow or key repeats after this, */
#define REPEAT_STEP_MS 50         /* every this */
#define DOUBLE_MS   500
#define MARQUEE_MS  300           /* a long title moves a character this often */
#define VOLUME_SHOW_MS 1000       /* "Volume: N%" in the title box after a change */

#define MAX_TRACKS  320
#define MAX_LEVEL_TRACKS 32
#define MAX_SCRIPT_TRACKS 256     /* names the scripts on disk play as music */
#define MAX_MUSIC_VARS 128        /* ...the words they hand sound_music_start (variables or names) */
#define MAX_SCANNED 256           /* CustomLevels folders whose scripts were read */
#define SCAN_DEPTH  6             /* subfolders read this deep */
#define SCAN_FILE_MAX (4u << 20)  /* a .bsl bigger than this is skipped */
#define MAX_UNCHECKED 512         /* names unchecked, any level0's */
#define OWN_MAX     4
#define HISTORY     32
#define RETRY_MS    1000
#define FADE_MS     400           /* a track left fades out this long, then ends */

enum { ST_PLAYING, ST_PAUSED, ST_STOPPED };
enum { B_PREV, B_PLAY, B_PAUSE, B_STOP, B_NEXT, B_EJECT, B_SHUFFLE, B_REPEAT, B_LIST, B_CLOSE, BUTTONS };
enum { IC_PREV, IC_PLAY, IC_PAUSE, IC_STOP, IC_NEXT, IC_EJECT, IC_SHUFFLE, IC_REPEAT, IC_LIST, IC_CLOSE, IC_CHECK, IC_DIGIT };   /* IC_DIGIT + 0..10 ("0".."9", ":") */

typedef struct { int x, y, w, h; } Rect;
typedef struct { char name[32]; u32 ms; u32 rate, channels, kbps; } Track;

/* ---- State --------------------------------------------------------------------------------- */

static Track g_list[MAX_TRACKS];     /* 0 is the level's music */
static u8 g_unchecked[MAX_TRACKS];   /* the entry's box unchecked: no step lands on it */
static char g_uncheckedNames[MAX_UNCHECKED][32];   /* ...saved by name (Arklite.ini [music] unchecked) */
static int g_nunchecked;
static int g_n = 1, g_dirty = 1;
static char g_levelTracks[MAX_LEVEL_TRACKS][32];   /* sound_music_start's names this session */
static int g_nlevelTracks;
static char g_scriptTracks[MAX_SCRIPT_TRACKS][32];   /* the scripts' music names (read once, at startup) */
static char g_hostTracks[MAX_SCRIPT_TRACKS][32];     /* joiner: the host's scripts' music names (net.c PKT_MUSIC) */
static int g_nhostTracks;
static int g_nscriptTracks;
static char g_musicVars[MAX_MUSIC_VARS][32];
static int g_nmusicVars;
static char g_scanned[MAX_SCANNED][64];   /* CustomLevels folders read */
static int g_nscanned;

static int g_cur;                    /* the entry heard: 0 the level's music */
static char g_curName[32];           /* ...its name, found again when the list is made again */
static int g_state = ST_PLAYING;
static int g_shuffle, g_repeat = 1, g_showList = 1, g_settingsLoaded;
static u32 g_own[OWN_MAX] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu }, g_nown;
static u32 g_play = 0xffffffffu;     /* our play of g_cur */
static struct { u32 id, at; } g_fading[OWN_MAX];   /* our plays fading out: halted at their time */
static u32 g_retryAt, g_failLogged;
static u32 g_levelPlay = 0xffffffffu;   /* the level's music play the clock counts */
static char g_levelName[32];
static u32 g_start, g_pausedAt, g_pausedMs;   /* the clock: elapsed = (now or g_pausedAt) - g_start - g_pausedMs */
static int g_clockPaused;
static int g_applied;                /* the choice is in force (a multiplayer level) */
static int g_history[HISTORY], g_hpos, g_hcount;   /* Shuffle's tracks played, for Previous */
static u32 g_rand = 0x2545f491u;

/* The window */
static int g_open, g_savedInput, g_level, g_inWindow;
static int g_mx, g_my;               /* the mouse, in the menus' pixels */
static int g_sx, g_sy;               /* ...and on the screen */
static int g_dx = 0x7fffffff, g_dy;  /* the main window's top left from the menus' area's (0x7fffffff: centered) */
static int g_sel, g_top;             /* the selected entry, the first row shown */
static int g_pressed = -1;           /* the button held down */
static int g_checkPressed = -1;      /* the entry whose checkbox is held down */
static int g_drag;                   /* 1 the window, 2 the volume, 3 the scroll thumb */
static int g_grabX, g_grabY;
static u32 g_volumeShownAt;
static int g_logPlace;               /* the window's place goes to the log at the next draw */
static int g_volumeShown;
static u32 g_lastClickAt;
static int g_lastClickRow = -1;
static u32 g_repeatAt;               /* a held arrow (key or scroll button): when it repeats next */
static int g_repeatKey;
static u8 g_down[256], g_mute[256];

/* What the last layout put where (layout()) */
static struct {
	Rect main, list_win, main_title, list_title, btn[BUTTONS], lcd, tbox, vol, pos, box, sb_up, sb_dn, sb_track, sb_thumb;
	int rows, sb_on;
	float s, cx, cy;                 /* the menus' scale and its middle (menu_scale_overlay_begin) */
} L;

/* ---- Helpers ------------------------------------------------------------------------------- */

static float fsqrt(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
static float fabs_(float x) { return x < 0 ? -x : x; }
static float fmin_(float a, float b) { return a < b ? a : b; }
static float fmax_(float a, float b) { return a > b ? a : b; }
static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static int iround(float f) { return f < 0 ? -(int)(-f + 0.5f) : (int)(f + 0.5f); }
static int inside(const Rect *r, int x, int y) { return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int starts_i(const char *s, const char *p)
{
	while (*p) {
		char a = *s++, b = *p++;
		if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
		if (a != b) return 0;
	}
	return 1;
}

static u32 next_rand(void)   /* this PC's own (never the game's) */
{
	g_rand ^= g_rand << 13;
	g_rand ^= g_rand >> 17;
	g_rand ^= g_rand << 5;
	return g_rand;
}

static void time_text(char *out, u32 ms)   /* "3:07" */
{
	u32 s = ms / 1000;
	fmt(out, "%u:%02u", s / 60, s % 60);
}

/* ---- Settings ------------------------------------------------------------------------------ */

static void settings_load(void)
{
	if (g_settingsLoaded) return;
	g_settingsLoaded = 1;
	g_shuffle = GetPrivateProfileIntA("music", "shuffle", 0, ini_path()) != 0;
	g_repeat = GetPrivateProfileIntA("music", "repeat", 1, ini_path()) != 0;
	g_showList = GetPrivateProfileIntA("music", "playlist", 1, ini_path()) != 0;
	g_unchecked[0] = GetPrivateProfileIntA("music", "level_unchecked", 0, ini_path()) != 0;
	{   /* "name,name,..." */
		static char list[MAX_UNCHECKED * 33 + 1];
		char *p = list;
		GetPrivateProfileStringA("music", "unchecked", "", list, sizeof list, ini_path());
		while (*p && g_nunchecked < MAX_UNCHECKED) {
			char *e = p;
			while (*e && *e != ',') e++;
			if (e > p && e - p < 32) {
				for (int i = 0; i < e - p; i++) g_uncheckedNames[g_nunchecked][i] = p[i];
				g_uncheckedNames[g_nunchecked++][e - p] = 0;
			}
			p = *e ? e + 1 : e;
		}
	}
	if (GetPrivateProfileIntA("music", "placed", 0, ini_path())) {
		g_dx = (int)GetPrivateProfileIntA("music", "x", 0, ini_path());
		g_dy = (int)GetPrivateProfileIntA("music", "y", 0, ini_path());
	}
}

static void setting_save(const char *key, int v)
{
	char text[16];
	fmt(text, "%d", v);
	WritePrivateProfileStringA("music", key, text, ini_path());
}

/* ---- The playlist -------------------------------------------------------------------------- */

static int unchecked_find(const char *name)
{
	for (int i = 0; i < g_nunchecked; i++)
		if (str_ieq_n(g_uncheckedNames[i], name, 32)) return i;
	return -1;
}

/* The entry's checkbox clicked (or Space): saved at once */
static void check_toggle(int entry)
{
	if (entry < 0 || entry >= g_n) return;
	g_unchecked[entry] = !g_unchecked[entry];
	if (!entry) setting_save("level_unchecked", g_unchecked[0]);
	else {
		static char list[MAX_UNCHECKED * 33 + 1];
		int at = unchecked_find(g_list[entry].name), n = 0;
		if (g_unchecked[entry] && at < 0 && g_nunchecked < MAX_UNCHECKED)
			str_cpy(g_uncheckedNames[g_nunchecked++], 32, g_list[entry].name);
		if (!g_unchecked[entry] && at >= 0) {
			for (int i = at; i < g_nunchecked - 1; i++) str_cpy(g_uncheckedNames[i], 32, g_uncheckedNames[i + 1]);
			g_nunchecked--;
		}
		list[0] = 0;
		for (int i = 0; i < g_nunchecked; i++) {
			if (i) list[n++] = ',';
			str_cpy(list + n, sizeof list - (unsigned)n, g_uncheckedNames[i]);
			n += (int)str_len(list + n);
		}
		WritePrivateProfileStringA("music", "unchecked", g_nunchecked ? list : 0, ini_path());
	}
	log_msg("music: %s %s (%d unchecked)", entry ? g_list[entry].name : "the level's music",
	        g_unchecked[entry] ? "unchecked" : "checked", g_nunchecked + g_unchecked[0]);
}

static void *ambient_by_name(const char *name)
{
	struct { const char *name; void *ambient; } find = { name, 0 };
	u32 *e;
	if (!OSgAmbientTable || !name[0]) return 0;
	e = AUrHashTable_Find(OSgAmbientTable, &find);
	return e ? (void *)e[1] : 0;
}

/* The group's sounds: their durations (60ths) summed, and the first one */
static u32 group_ticks(u8 *group, u8 **first)
{
	u8 *perms, *data;
	u32 n, ticks = 0;
	if (!group || !(perms = GROUP_PERMS(group)) || !(data = MARRAY_DATA(perms))) return 0;
	n = MARRAY_COUNT(perms);
	for (u32 i = 0; i < n && i < 64; i++) {
		u8 *sound = PERM_SOUND(data + i * PERM_SIZE);
		if (!sound) continue;
		if (first && !*first) *first = sound;
		ticks += SSrSoundData_GetDuration(sound);
	}
	return ticks;
}

static void track_info(Track *t, void *ambient)
{
	u8 *body = 0, *in = 0;
	u32 ticks;
	t->ms = t->rate = t->channels = t->kbps = 0;
	if (!ambient) return;
	ticks = group_ticks(AMB_BASE(ambient), &body);
	if (ticks) ticks += group_ticks(AMB_IN(ambient), &in);   /* (no loop: no length) */
	t->ms = ticks * 1000 / 60;
	if (!body) body = in;
	if (body) {
		t->rate = SNDD_RATE(body);
		t->channels = SNDD_CHANNELS(body);
		t->kbps = (SNDD_BYTES_SEC(body) * 8 + 500) / 1000;
	}
}

static int listed(const char *name)
{
	if (starts_i(name, "mus_") || starts_i(name, "atm_") || str_ieq_n(name, "main_menu_win", 32)) return 1;
	for (int i = 0; i < g_nlevelTracks; i++)
		if (str_ieq_n(name, g_levelTracks[i], 32)) return 1;
	for (int i = 0; i < g_nscriptTracks; i++)
		if (str_ieq_n(name, g_scriptTracks[i], 32)) return 1;
	for (int i = 0; i < g_nhostTracks; i++)
		if (str_ieq_n(name, g_hostTracks[i], 32)) return 1;
	return 0;
}

/* ---- The scripts' music (user request 2026-12-04) -------------------------------------------- *
 * Mods' music is mostly in level0 (AE packages put it there: Omega Tournament's ~20 tracks), so
 * it's loaded on every map, but its names aren't mus_ or atm_. The scripts on disk say which
 * ambients are music: read once at startup (GameDataFolder\IGMD and CustomLevels, every .bsl),
 * and a CustomLevels folder not read yet when it's mounted (a map downloaded from a host).
 *   1. what sound_music_start is given: a "name", or a word (a bare name, or a variable: kept
 *      as both);
 *   2. every "name" one of those variables is set to (current_music = "CyberedAcidBox").
 * Only the names of ambients loaded are listed (playlist_build walks SSgAmbientSounds), so a name
 * that isn't one (a variable, a typo, a mod not installed) costs nothing. Missed: a name handed
 * through a function's parameter or put together from pieces; one the level plays is still listed
 * from then on (music_level_track). */

static int ident_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int ident_char(char c) { return ident_start(c) || (c >= '0' && c <= '9'); }
static const char *bsl_space(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }

/* the word at p into out[32] (empty when longer): its length */
static u32 word_at(const char *p, char *out)
{
	u32 n = 0;
	while (ident_char(p[n])) n++;
	if (n && n < 32) { for (u32 i = 0; i < n; i++) out[i] = p[i]; out[n] = 0; }
	else out[0] = 0;
	return n;
}

/* the "name" at p (p at its quote) into out[32] (empty when it isn't a name): past its end */
static const char *string_at(const char *p, char *out)
{
	u32 n = 0;
	int ok = 1;
	for (p++; *p && *p != '"' && *p != '\n'; p++, n++) {
		if (!ident_char(*p) || n >= 31) ok = 0;
		else out[n] = *p;
	}
	out[ok && n ? n : 0] = 0;
	return *p == '"' ? p + 1 : p;
}

static int name_in(char (*names)[32], int n, const char *name)
{
	for (int i = 0; i < n; i++)
		if (str_ieq_n(names[i], name, 32)) return 1;
	return 0;
}

/* Oni's own music, listed anyway (never a variable) */
static int listed_name(const char *name)
{
	return starts_i(name, "mus_") || starts_i(name, "atm_") || str_ieq_n(name, "main_menu_win", 32);
}

static void script_track(const char *name)
{
	if (!name[0] || listed_name(name) || name_in(g_scriptTracks, g_nscriptTracks, name) || g_nscriptTracks == MAX_SCRIPT_TRACKS) return;
	str_cpy(g_scriptTracks[g_nscriptTracks++], 32, name);
	g_dirty = 1;
}

/* pass 1: sound_music_start's names and variables; pass 2: the names those variables are set to */
static void scan_text(const char *p, int pass)
{
	char w[32], s[32];
	while (*p) {
		if (*p == '#') { while (*p && *p != '\n') p++; continue; }
		if (*p == '"') { p = string_at(p, s); continue; }
		if (!ident_start(*p)) { p++; continue; }
		p += word_at(p, w);
		if (pass == 1 && str_ieq_n(w, "sound_music_start", 32)) {
			const char *q = bsl_space(p);
			if (*q == '(') q = bsl_space(q + 1);
			if (*q == '"') string_at(q, s), script_track(s);
			else if (ident_start(*q)) {
				word_at(q, s);
				script_track(s);
				if (s[0] && !listed_name(s) && !name_in(g_musicVars, g_nmusicVars, s) && g_nmusicVars < MAX_MUSIC_VARS)
					str_cpy(g_musicVars[g_nmusicVars++], 32, s);
			}
		} else if (pass == 2 && w[0] && name_in(g_musicVars, g_nmusicVars, w)) {
			const char *q = p;
			while (*q == ' ' || *q == '\t') q++;
			if (*q == '=' && q[1] != '=') {
				q = bsl_space(q + 1);
				if (*q == '"') p = string_at(q, s), script_track(s);
			}
		}
	}
}

static int scan_file(const char *path, int pass)
{
	HANDLE f = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 1 | 2, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	u32 size, got = 0;
	char *buf;
	if (f == INVALID_HANDLE_VALUE) return 0;
	size = GetFileSize(f, 0);
	if (size == 0xffffffffu || !size || size > SCAN_FILE_MAX
	    || !(buf = VirtualAlloc(0, size + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))) {
		CloseHandle(f);
		return 0;
	}
	ReadFile(f, buf, size, &got, 0);
	CloseHandle(f);
	buf[got] = 0;
	scan_text(buf, pass);
	VirtualFree(buf, 0, MEM_RELEASE);
	return 1;
}

/* every .bsl under dir (ends with '\'): the files read */
static int scan_dir(const char *dir, int depth, int pass)
{
	WIN32_FIND_DATAA fd;
	char path[MAX_PATH + 4];
	HANDLE h;
	int files = 0;
	if (str_len(dir) + 2 > MAX_PATH) return 0;
	fmt(path, "%s*", dir);
	if ((h = FindFirstFileA(path, &fd)) == INVALID_HANDLE_VALUE) return 0;
	do {
		u32 n = str_len(fd.cFileName);
		if (fd.cFileName[0] == '.' || str_len(dir) + n + 2 > MAX_PATH) continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			if (depth < SCAN_DEPTH) {
				fmt(path, "%s%s\\", dir, fd.cFileName);
				files += scan_dir(path, depth + 1, pass);
			}
		} else if (n > 4 && str_ieq_n(fd.cFileName + n - 4, ".bsl", 5)) {
			fmt(path, "%s%s", dir, fd.cFileName);
			files += scan_file(path, pass);
		}
	} while (FindNextFileA(h, &fd));
	FindClose(h);
	return files;
}

static int scanned(const char *folder)
{
	u32 n = str_len(folder);
	for (int i = 0; i < g_nscanned; i++)
		if (str_len(g_scanned[i]) == n && str_ieq_n(g_scanned[i], folder, n)) return 1;
	return 0;
}

static void scanned_add(const char *folder)
{
	if (g_nscanned < MAX_SCANNED && !scanned(folder)) str_cpy(g_scanned[g_nscanned++], 64, folder);
}

/* startup: GameDataFolder\IGMD and every CustomLevels folder */
static void scripts_scan(void)
{
	char data[MAX_PATH], dir[MAX_PATH + 16];
	WIN32_FIND_DATAA fd;
	HANDLE h;
	u32 t0 = GetTickCount();
	int files = 0;

	if (!GetFullPathNameA("GameDataFolder\\", sizeof data, data, 0) || str_len(data) + 16 > MAX_PATH) return;
	for (int pass = 1; pass <= 2; pass++) {
		fmt(dir, "%sIGMD\\", data);
		files = scan_dir(dir, 0, pass);
		fmt(dir, "%sCustomLevels\\", data);
		files += scan_dir(dir, 0, pass);
	}
	fmt(dir, "%sCustomLevels\\*", data);
	if ((h = FindFirstFileA(dir, &fd)) != INVALID_HANDLE_VALUE) {
		do {
			if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.') scanned_add(fd.cFileName);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
	log_msg("music: %d names the scripts play as music (%d .bsl files, %d variables, %u ms)",
	        g_nscriptTracks, files, g_nmusicVars, GetTickCount() - t0);
}

/* custom_game.c: CustomLevels\<folder> mounted; read when new, or again when its files changed */
void music_scripts_folder(const char *folder, int changed)
{
	char dir[MAX_PATH];
	int before = g_nscriptTracks, files = 0;
	if (!folder[0] || (scanned(folder) && !changed) || !custom_game_folder_path(folder, dir, sizeof dir)) return;
	scanned_add(folder);
	for (int pass = 1; pass <= 2; pass++) files = scan_dir(dir, 0, pass);
	log_msg("music: CustomLevels\\%s's scripts: %d more music names (%d .bsl files)", folder,
	        g_nscriptTracks - before, files);
}

/* volume.c: a level's sound_music_start (in a tick: only noted here) */
void music_level_track(const char *name)
{
	if (!name[0] || listed(name) || g_nlevelTracks == MAX_LEVEL_TRACKS) return;
	str_cpy(g_levelTracks[g_nlevelTracks++], 32, name);
	g_dirty = 1;
}

/* ---- The host's music names ------------------------------------------------------------------ *
 * A joiner plays on the host's level0 (downloaded, "level0 swap"), and a mod's music in it is named
 * only by the host's scripts: those of an AE package's level folder aren't downloaded (the level0
 * swap takes level0's files, the mods' scripts download IGMD\global). 2026-12-05 (a joiner over a
 * phone's hotspot, Omega Tournament on the host): the host's player listed 83 tracks, the joiner's
 * 63, the ~20 the package's IGMD\omega_tournament scripts play missing. So the host sends its
 * scripts' names (net.c PKT_MUSIC) and the joiner lists them too while it plays there; a name that
 * isn't a loaded ambient costs nothing, as with the scripts' own (playlist_build). */

/* host: the names from index *from on, "name\0name\0..." into out (at most size bytes, whole names);
 * the bytes written. *from moves past them; it reaches music_names_count() at the end. */
int music_names_count(void) { return g_nscriptTracks; }

u32 music_names_pack(int *from, char *out, u32 size)
{
	u32 n = 0;
	while (*from < g_nscriptTracks) {
		u32 len = str_len(g_scriptTracks[*from]) + 1;
		if (n + len > size) break;
		memcpy(out + n, g_scriptTracks[*from], len);
		n += len;
		(*from)++;
	}
	return n;
}

/* joiner: names from the host (len bytes of "name\0..."): listed from now on, until it leaves */
void music_host_names(const char *buf, u32 len)
{
	u32 i = 0;
	while (i < len) {
		char name[32];
		u32 k = 0;
		while (i < len && buf[i]) {
			unsigned char c = (unsigned char)buf[i++];
			if (k < sizeof name - 1 && c > ' ' && c < 0x7f) name[k++] = (char)c;   /* (names are plain ASCII: anything else dropped) */
		}
		i++;   /* (its NUL) */
		name[k] = 0;
		if (!name[0] || listed(name) || g_nhostTracks == MAX_SCRIPT_TRACKS) continue;
		str_cpy(g_hostTracks[g_nhostTracks++], 32, name);
		g_dirty = 1;
	}
}

/* net.c: this PC left the host (its own level0 and scripts again) */
void music_host_names_clear(void)
{
	if (!g_nhostTracks) return;
	log_msg("music: %d names the host's scripts play as music dropped (left the host)", g_nhostTracks);
	g_nhostTracks = 0;
	g_dirty = 1;
}

int music_host_names_count(void) { return g_nhostTracks; }

static void playlist_build(void)
{
	u8 *array = SSgAmbientSounds, *data;
	u32 count;

	g_dirty = 0;
	g_n = 1;
	memset(&g_list[0], 0, sizeof g_list[0]);
	if (array && (data = MARRAY_DATA(array))) {
		count = MARRAY_COUNT(array);
		for (u32 i = 0; i < count && g_n < MAX_TRACKS; i++) {
			u8 *ambient = ((u8 **)data)[i];
			if (!ambient || !ambient[0] || !listed((const char *)ambient)) continue;
			Track *t = &g_list[g_n];
			str_cpy(t->name, sizeof t->name, (const char *)ambient);
			track_info(t, ambient);
			if (t->ms) g_n++;   /* (a loop with no sound in this level0: cut content, silent) */
		}
	}
	/* the entry heard, found again by its name */
	if (g_cur) {
		int found = 0;
		for (int i = 1; i < g_n && !found; i++)
			if (str_ieq_n(g_list[i].name, g_curName, 32)) { g_cur = i; found = 1; }
		if (!found) {   /* (gone from this level0: still heard, listed first after the level's) */
			if (g_n < MAX_TRACKS) {
				for (int i = g_n; i > 1; i--) g_list[i] = g_list[i - 1];
				g_n++;
			}
			memset(&g_list[1], 0, sizeof g_list[1]);
			str_cpy(g_list[1].name, sizeof g_list[1].name, g_curName);
			track_info(&g_list[1], ambient_by_name(g_curName));
			g_cur = 1;
		}
	}
	for (int i = 1; i < g_n; i++) g_unchecked[i] = unchecked_find(g_list[i].name) >= 0;
	if (g_sel >= g_n) g_sel = g_n - 1;
	log_msg("music: playlist of %d tracks", g_n - 1);
}

/* The entry's track (the level's music: what plays now) */
static const Track *entry_track(int i)
{
	static Track level;
	if (i > 0 && i < g_n) return &g_list[i];
	if (str_ieq_n(level.name, g_levelName, 32) && (level.ms || !g_levelName[0])) return &level;
	memset(&level, 0, sizeof level);
	str_cpy(level.name, sizeof level.name, g_levelName);
	track_info(&level, ambient_by_name(g_levelName));
	return &level;
}

/* ---- Playing ------------------------------------------------------------------------------- */

/* volume.c's music through a reload: our track while it's the one heard, else 0xffffffff */
u32 music_heard_own(void)
{
	return g_applied && g_cur && g_state == ST_PLAYING && volume_play_alive(g_play) ? g_play : 0xffffffffu;
}

int music_play_owned(u32 id)
{
	if (id == 0xffffffffu) return 0;
	for (int i = 0; i < OWN_MAX; i++)
		if (g_own[i] == id) return 1;
	return 0;
}

static void clock_restart(u32 now)
{
	g_start = now;
	g_pausedMs = 0;
	g_clockPaused = 0;
}

static void clock_pause(u32 now, int pause)
{
	if (pause && !g_clockPaused) g_pausedAt = now;
	if (!pause && g_clockPaused) g_pausedMs += now - g_pausedAt;
	g_clockPaused = pause;
}

static u32 elapsed(u32 now) { return (g_clockPaused ? g_pausedAt : now) - g_start - g_pausedMs; }

/* Where the time and the position bar are in the track: its length starts it over (Repeat) */
static u32 position(u32 now, u32 length)
{
	u32 e = elapsed(now);
	return length ? e % length : e;
}

static int own_start(int entry, u32 now)
{
	void *ambient = ambient_by_name(g_list[entry].name);
	u32 id;

	g_retryAt = now;
	if (!ambient) {
		if (g_failLogged != (u32)entry + 1) log_msg("music: %s isn't loaded", g_list[entry].name);
		g_failLogged = (u32)entry + 1;
		return 0;
	}
	AMB_PRIORITY(ambient) = 3;   /* music is always the highest priority (OSrMusic_Start) */
	id = volume_music_start(ambient);
	if (id == 0xffffffffu) {
		if (g_failLogged != (u32)entry + 1) log_msg("music: %s didn't start (no channel)", g_list[entry].name);
		g_failLogged = (u32)entry + 1;
		return 0;
	}
	g_failLogged = 0;
	g_own[g_nown++ % OWN_MAX] = id;
	g_play = id;
	clock_restart(now);
	log_msg("music: playing %s (play %u)", g_list[entry].name, id);
	return 1;
}

/* Our play's end: a fade over FADE_MS, then the play ends (fades_frame). Not its out sound: a track
 * stopped by SS2 (SSrAmbient_Stop) plays its loop's part to its end first, up to 15 s more, over the
 * next track. Paused (halt), every play of ours ends at once: nothing of it was heard. */
static void own_stop(int halt)
{
	u32 now = GetTickCount();
	if (halt) {
		for (int i = 0; i < OWN_MAX; i++) {
			if (g_own[i] != 0xffffffffu && volume_play_alive_or_ending(g_own[i])) SSrAmbient_Halt(g_own[i]);
			g_fading[i].id = 0;
		}
	} else if (g_play != 0xffffffffu) {
		int k = 0;
		while (k < OWN_MAX - 1 && g_fading[k].id) k++;
		if (g_fading[k].id) SSrAmbient_Halt(g_fading[k].id);   /* (all four fading: the oldest's end now) */
		SSrAmbient_SetVolume(g_play, 0, 0.0f, FADE_MS / 1000.0f);
		g_fading[k].id = g_play + 1;   /* (+1: 0 is free) */
		g_fading[k].at = now + FADE_MS;
	}
	g_play = 0xffffffffu;
}

static void fades_frame(u32 now)
{
	for (int k = 0; k < OWN_MAX; k++)
		if (g_fading[k].id && (int)(now - g_fading[k].at) >= 0) {
			SSrAmbient_Halt(g_fading[k].id - 1);
			g_fading[k].id = 0;
		}
}

static void set_cur(int entry)
{
	g_cur = entry;
	str_cpy(g_curName, sizeof g_curName, entry ? g_list[entry].name : "");
}

/* What the level's music, and ours, should be now */
static void apply(void)
{
	volume_level_mute(g_cur != 0 || g_state != ST_PLAYING);
}

/* Play the entry (from its start, ours) */
static void play_entry(int entry, u32 now)
{
	int was_paused = g_state == ST_PAUSED;

	if (entry < 0 || entry >= g_n) return;
	if (g_cur && g_cur != entry) {
		g_history[g_hpos] = g_cur;
		g_hpos = (g_hpos + 1) % HISTORY;
		if (g_hcount < HISTORY) g_hcount++;
	}
	own_stop(was_paused);
	if (was_paused && !g_cur) volume_music_pause(0, 0);
	set_cur(entry);
	g_state = ST_PLAYING;
	apply();
	if (entry) own_start(entry, now);
	else {
		g_levelPlay = 0xffffffffu;   /* (the clock: the level's track found again) */
		clock_restart(now);
	}
}

static void do_play(u32 now)
{
	if (g_state == ST_PAUSED) {   /* on from where it is */
		volume_music_pause(g_cur != 0, 0);
		clock_pause(now, 0);
		g_state = ST_PLAYING;
		apply();
		return;
	}
	if (!g_cur) {
		g_state = ST_PLAYING;
		apply();
		return;
	}
	play_entry(g_cur, now);   /* (playing: from its start, as Winamp does) */
}

static void do_pause(u32 now)
{
	if (g_state == ST_PAUSED) { do_play(now); return; }
	if (g_state != ST_PLAYING) return;
	volume_music_pause(g_cur != 0, 1);
	clock_pause(now, 1);
	g_state = ST_PAUSED;
	apply();
}

static void do_stop(u32 now)
{
	if (g_state == ST_STOPPED) return;
	own_stop(g_state == ST_PAUSED);
	if (!g_cur && g_state == ST_PAUSED) volume_music_pause(0, 0);   /* (on, unheard) */
	g_state = ST_STOPPED;
	clock_restart(now);
	apply();
}

/* The next or previous checked entry (Shuffle: a random checked track, back through the ones played).
 * Nothing else checked: the one heard again if it's checked, else the level's music. */
static int step_entry(int dir)
{
	if (g_n < 2) return 0;
	if (g_shuffle) {
		int n = 0, k;
		while (dir < 0 && g_hcount > 0) {
			int e;
			g_hpos = (g_hpos + HISTORY - 1) % HISTORY;
			g_hcount--;
			e = g_history[g_hpos];
			if (e > 0 && e < g_n && e != g_cur && !g_unchecked[e]) return e;
		}
		for (int e = 1; e < g_n; e++) n += e != g_cur && !g_unchecked[e];
		if (!n) return g_cur > 0 && !g_unchecked[g_cur] ? g_cur : 0;
		k = (int)(next_rand() % (u32)n);
		for (int e = 1; e < g_n; e++)
			if (e != g_cur && !g_unchecked[e] && k-- == 0) return e;
	}
	for (int k = 1; k <= g_n; k++) {   /* (k == g_n: the one heard) */
		int e = ((g_cur + dir * k) % g_n + g_n) % g_n;
		if (!g_unchecked[e]) return e;
	}
	return 0;
}

static void do_step(int dir, u32 now)
{
	int e = step_entry(dir), hpos = g_hpos, hcount = g_hcount;
	if (g_state == ST_STOPPED) {   /* stopped: the choice moves, nothing plays */
		set_cur(e);
		apply();
	} else {
		play_entry(e, now);
		if (dir < 0 && g_shuffle) g_hpos = hpos, g_hcount = hcount;   /* (back: the one left isn't pushed again) */
	}
	g_sel = g_cur;
}

/* Every frame of a multiplayer level */
static void playback_frame(u32 now)
{
	fades_frame(now);
	apply();
	if (g_cur) {
		const Track *t = entry_track(g_cur);
		if (g_state == ST_PLAYING) {
			if (!volume_play_alive(g_play)) {
				if (now - g_retryAt >= RETRY_MS) {   /* ended (a level load, level0 swapped): again */
					g_play = 0xffffffffu;
					own_start(g_cur, now);
				}
			} else if (!g_repeat && t->ms && elapsed(now) >= t->ms) {
				do_step(1, now);   /* the playlist plays on */
			}
		} else if (g_state == ST_PAUSED) {
			volume_music_pause(1, 1);   /* (a part's new channel) */
		}
	} else {
		u32 id;
		char name[32];
		volume_level_music_now(&id, name);
		if (id != g_levelPlay) {   /* the level's next track: its clock */
			g_levelPlay = id;
			if (name[0] && !str_ieq_n(name, g_levelName, 32)) log_msg("music: the level plays %s (play %u)", name, id);
			str_cpy(g_levelName, sizeof g_levelName, name);
			clock_restart(now);
			if (g_state == ST_PAUSED) clock_pause(now, 1);
		}
		if (g_state == ST_PAUSED) volume_music_pause(0, 1);
	}
}

/* The pause menu's close plays every paused channel again: ours paused stay paused */
static void channels_resume(void)
{
	SSrChannels_Resume();
	if (g_applied && g_state == ST_PAUSED) volume_music_pause(g_cur != 0, 1);
}

/* players.c, as a level's characters spawn (before its main() starts its music) */
void music_level_spawns(void)
{
	g_dirty = 1;
	if (!volume_keeping()) {   /* (kept through the reload: the same track, its clock goes on) */
		g_levelPlay = 0xffffffffu;
		g_levelName[0] = 0;
	}
	volume_keep_level_starts();
	/* the level's music starts silent if the choice wants it, before the first frame */
	volume_level_mute((g_cur != 0 || g_state != ST_PLAYING) && (net_active() || multiplayer_map()));
}

/* A multiplayer level on this PC: the player works */
static int mp_level(void)
{
	NetHud h;
	if (!ONgGameState || !ONrLevel_GetCurrent() || net_dedicated_host()) return 0;
	net_hud(&h);
	return h.state != NETHUD_OFF || (multiplayer_active() && multiplayer_map());
}

/* ---- The window: layout -------------------------------------------------------------------- */

static Rect rect(int x, int y, int w, int h) { Rect r = { x, y, w, h }; return r; }

/* The menus' pixels of a point on the screen, and back */
static float to_menu_x(float x) { return (x - L.cx) / L.s + L.cx; }
static float to_menu_y(float y) { return (y - L.cy) / L.s + L.cy; }
static int screen_x(float x) { return iround((x - L.cx) * L.s + L.cx); }
static int screen_y(float y) { return iround((y - L.cy) * L.s + L.cy); }

static void layout(void)
{
	int ox = iround(L.cx) - 320, oy = iround(L.cy) - 240, total = MAIN_H + (g_showList ? WIN_GAP + LIST_H : 0);
	int x0, y0, ty, tx, tw;

	if (g_dx == 0x7fffffff) {   /* centered in the menus' area */
		g_dx = (640 - PLAYER_W) / 2;
		g_dy = (480 - MAIN_H - WIN_GAP - LIST_H) / 2;
	}
	/* on the screen, whatever its size or scale */
	{
		int left = (int)to_menu_x(0) + 1, top = (int)to_menu_y(0) + 1;
		int right = (int)to_menu_x((float)M3rScreen_Width()) - 1, bottom = (int)to_menu_y((float)M3rScreen_Height()) - 1;
		x0 = clampi(ox + g_dx, left, right - PLAYER_W > left ? right - PLAYER_W : left);
		y0 = clampi(oy + g_dy, top, bottom - total > top ? bottom - total : top);
	}

	L.main = rect(x0, y0, PLAYER_W, MAIN_H);
	L.main_title = rect(x0, y0, PLAYER_W, ROW1_Y + ROW1_H);
	L.btn[B_CLOSE] = rect(x0 + PLAYER_W - PAD - 18, y0 + ROW1_Y, 18, ROW1_H);
	L.btn[B_LIST] = rect(L.btn[B_CLOSE].x - 30, y0 + ROW1_Y, SMALL_W, ROW1_H);
	ty = y0 + ROW1_Y + ROW1_H + 6;
	L.lcd = rect(x0 + PAD, ty, LCD_W, LCD_H);
	tx = x0 + PAD + LCD_W + TBOX_GAP;
	tw = x0 + PLAYER_W - PAD - tx;
	L.tbox = rect(tx, ty, tw, TBOX_H);
	L.vol = rect(tx + INFO_W, ty + 24, tw - INFO_W, VOL_H);
	L.pos = rect(x0 + PAD, ty + LCD_H + 6, PLAYER_W - 2 * PAD, POS_H);
	for (int b = B_PREV; b <= B_NEXT; b++) L.btn[b] = rect(x0 + PAD + (b - B_PREV) * BTN_STEP, L.pos.y + POS_H + 6, BTN_W, BTN_H);
	L.btn[B_EJECT] = rect(x0 + PAD + 5 * BTN_STEP + 4, L.pos.y + POS_H + 6, SMALL_W, BTN_H);
	L.btn[B_REPEAT] = rect(x0 + PLAYER_W - PAD - SMALL_W, L.pos.y + POS_H + 6, SMALL_W, BTN_H);
	L.btn[B_SHUFFLE] = rect(L.btn[B_REPEAT].x - SMALL_W - 4, L.pos.y + POS_H + 6, SMALL_W, BTN_H);

	if (g_showList) {
		int ly = y0 + MAIN_H + WIN_GAP;
		L.list_win = rect(x0, ly, PLAYER_W, LIST_H);
		L.list_title = rect(x0, ly, PLAYER_W, ROW1_Y + ROW1_H);
		L.box = rect(x0 + PAD, ly + ROW1_Y + ROW1_H + 6, PLAYER_W - 2 * PAD - SB_W - 4, LIST_H - (ROW1_Y + ROW1_H + 6) - 30);
		L.rows = (L.box.h - 6) / ROW_H;
		L.sb_up = rect(x0 + PLAYER_W - PAD - SB_W, L.box.y, SB_W, SB_ARROW);
		L.sb_dn = rect(L.sb_up.x, L.box.y + L.box.h - SB_ARROW, SB_W, SB_ARROW);
		L.sb_track = rect(L.sb_up.x, L.box.y + SB_ARROW, SB_W, L.box.h - 2 * SB_ARROW);
		L.sb_on = g_n > L.rows;
		g_top = clampi(g_top, 0, g_n > L.rows ? g_n - L.rows : 0);
		if (L.sb_on) {
			int th = L.sb_track.h * L.rows / g_n, span;
			if (th < SB_THUMB_MIN) th = SB_THUMB_MIN;
			span = L.sb_track.h - th;
			L.sb_thumb = rect(L.sb_track.x + 1, L.sb_track.y + (g_n > L.rows ? span * g_top / (g_n - L.rows) : 0), SB_W - 2, th);
		}
	} else {
		L.list_win = L.list_title = L.box = L.sb_up = L.sb_dn = L.sb_track = L.sb_thumb = rect(0, 0, 0, 0);
		L.rows = 0;
		L.sb_on = 0;
	}
}

static void scroll_to_sel(void)
{
	if (!L.rows) return;
	if (g_sel < g_top) g_top = g_sel;
	if (g_sel >= g_top + L.rows) g_top = g_sel - L.rows + 1;
	g_top = clampi(g_top, 0, g_n > L.rows ? g_n - L.rows : 0);
}

/* The row's checkbox (row: the entry's index), and where a click on it counts: the row's height, from
 * the list's left to the text */
static Rect check_rect(int row) { return rect(L.box.x + CHECK_X, L.box.y + 3 + (row - g_top) * ROW_H + (ROW_H - CHECK) / 2, CHECK, CHECK); }
static Rect check_hit(int row) { return rect(L.box.x, L.box.y + 3 + (row - g_top) * ROW_H, TEXT_X - 2, ROW_H); }

/* ---- The window: input --------------------------------------------------------------------- */

int music_menu_open(void) { return g_open; }

static int allowed(void)
{
	return mp_level() && !live_menu_open() && !chat_blocking() && !char_menu_open() && !fx_menu_open() &&
	       !mp_name_editing() && !dev_mode();
}

/* A menu over the game (this one, F2's) closes: with the game's input off, Oni queued every key and
 * click as a menu event (LIrInputEvent_Get 0x403eb0 takes them one at a time, ECX the event), and the
 * next dialog read them: the Esc that closed the menu closed the pause menu the next Esc opened, in
 * the same frame. They were the menu's: dropped, before the game's input is on again. */
#define LIrInputEvent_Get       ((u32 (ONI_FC *)(void *))0x403eb0)
void hud_menu_events_drop(void)
{
	u32 ev[16];   /* (LItInputEvent: type, where, key, modifiers) */
	for (int n = 0; n < 1024 && (LIrInputEvent_Get(ev) & 0xff); n++) {}
}

static void close_menu(void)
{
	if (!g_open) return;
	g_open = 0;
	g_pressed = g_checkPressed = -1;
	if (g_drag == 2) volume_set(1, volume_get(1), 1);   /* (a drag the close cut short: saved) */
	g_drag = 0;
	hud_menu_events_drop();
	LIrMode_SetGameInput(g_savedInput);
}

static void open_menu(void)
{
	settings_load();
	if (g_dirty) playlist_build();
	g_open = 1;
	g_level = ONrLevel_GetCurrent();
	g_sel = g_cur;
	g_savedInput = LIrMode_GetGameInput();
	LIrMode_SetGameInput(0);
	g_pressed = g_checkPressed = -1;
	g_drag = 0;
	menu_wheel_hud_take();   /* (notches from before) */
	g_logPlace = 1;
	g_top = g_sel - 3;       /* (kept in range by the layout) */
}

static int key(int vk, int focus, int *released)
{
	int down = focus && (GetAsyncKeyState(vk) & 0x8000) != 0, was = g_down[vk];
	g_down[vk] = (u8)down;
	if (g_mute[vk]) {   /* the key that opened the menu, until it's let go */
		if (!down) g_mute[vk] = 0;
		if (released) *released = 0;
		return 0;
	}
	if (released) *released = was && !down;
	return down && !was;
}

/* A held key or arrow button: 1 as it goes down, then again every REPEAT_STEP_MS after REPEAT_MS */
static int repeating(int id, int pressed, int held, u32 now)
{
	if (pressed) {
		g_repeatKey = id;
		g_repeatAt = now + REPEAT_MS;
		return 1;
	}
	if (held && g_repeatKey == id && (int)(now - g_repeatAt) >= 0) {
		g_repeatAt = now + REPEAT_STEP_MS;
		return 1;
	}
	return 0;
}

static void volume_from_mouse(void)
{
	int travel = L.vol.w - THUMB_W, v;
	if (travel <= 0) return;
	v = (g_mx - L.vol.x - THUMB_W / 2) * 100 / travel;
	volume_set(1, clampi(v, 0, 100), 0);   /* heard at once; saved when let go */
	g_volumeShown = 1;
	g_volumeShownAt = GetTickCount();
}

static void button_act(int b, u32 now)
{
	switch (b) {
	case B_PREV: do_step(-1, now); scroll_to_sel(); break;   /* (the entry shown: Space checks it) */
	case B_PLAY: do_play(now); break;
	case B_PAUSE: do_pause(now); break;
	case B_STOP: do_stop(now); break;
	case B_NEXT: do_step(1, now); scroll_to_sel(); break;
	case B_EJECT: play_entry(0, now); g_sel = 0; scroll_to_sel(); break;   /* back to the level's music */
	case B_SHUFFLE: g_shuffle = !g_shuffle; setting_save("shuffle", g_shuffle); break;
	case B_REPEAT: g_repeat = !g_repeat; setting_save("repeat", g_repeat); break;
	case B_LIST: g_showList = !g_showList; setting_save("playlist", g_showList); break;
	case B_CLOSE: close_menu(); break;
	}
}

static void place_save(void)
{
	setting_save("placed", 1);
	setting_save("x", g_dx);
	setting_save("y", g_dy);
}

static void input(u32 now)
{
	u32 pid = 0;
	void *w = GetForegroundWindow();
	int focus, toggle, esc_up, click, lheld, enter, space, up, down, pgup, pgdn, home, end, wheel;
	int k_prev, k_play, k_pause, k_stop, k_next, k_shuffle, k_repeat;

	if (w) GetWindowThreadProcessId(w, &pid);
	focus = w && pid == GetCurrentProcessId();
	toggle = key((int)ak_vk(AK_MUSIC), focus, 0);
	key(VK_ESCAPE, focus, &esc_up);
	click = key(VK_LBUTTON, focus, 0);
	lheld = g_down[VK_LBUTTON];
	enter = key(VK_RETURN, focus, 0);
	space = key(VK_SPACE, focus, 0);
	up = key(VK_UP, focus, 0);
	down = key(VK_DOWN, focus, 0);
	pgup = key(VK_PRIOR, focus, 0);
	pgdn = key(VK_NEXT, focus, 0);
	home = key(VK_HOME, focus, 0);
	end = key(VK_END, focus, 0);
	k_prev = key(VK_Z, focus, 0);
	k_play = key(VK_X, focus, 0);
	k_pause = key(VK_C, focus, 0);
	k_stop = key(VK_V, focus, 0);
	k_next = key(VK_B, focus, 0);
	k_shuffle = key(VK_S, focus, 0);
	k_repeat = key(VK_R, focus, 0);

	if (!g_open) {
		if (toggle && allowed()) open_menu();
		return;
	}
	if (!allowed() || ONrLevel_GetCurrent() != g_level) {
		close_menu();
		return;
	}
	wheel = menu_wheel_hud_take();

	/* the mouse, in screen pixels, then the menus' */
	g_inWindow = 0;
	if (focus) {
		POINT pt;
		RECT rc;
		if (GetCursorPos(&pt) && ScreenToClient(w, &pt) && GetClientRect(w, &rc) && rc.right > 0 && rc.bottom > 0) {
			g_sx = pt.x * M3rScreen_Width() / rc.right;
			g_sy = pt.y * M3rScreen_Height() / rc.bottom;
			g_inWindow = pt.x >= 0 && pt.y >= 0 && pt.x < rc.right && pt.y < rc.bottom;
		}
	}
	if (L.s <= 0) {   /* not drawn yet: no place to point at */
		if (toggle || esc_up) close_menu();
		return;
	}
	{
		float mx = to_menu_x((float)g_sx), my = to_menu_y((float)g_sy);
		g_mx = mx < 0 ? (int)mx - 1 : (int)mx;
		g_my = my < 0 ? (int)my - 1 : (int)my;
	}
	layout();

	/* drags */
	if (g_drag && !lheld) {
		if (g_drag == 1) {
			place_save();
			g_logPlace = 1;
		}
		if (g_drag == 2) volume_set(1, volume_get(1), 1);
		g_drag = 0;
	}
	if (g_drag == 1) {
		g_dx = g_mx - g_grabX - (iround(L.cx) - 320);
		g_dy = g_my - g_grabY - (iround(L.cy) - 240);
		layout();
	} else if (g_drag == 2) {
		volume_from_mouse();
	} else if (g_drag == 3 && L.sb_on) {
		int span = L.sb_track.h - L.sb_thumb.h, y = g_my - g_grabY - L.sb_track.y;
		if (span > 0) g_top = (clampi(y, 0, span) * (g_n - L.rows) + span / 2) / span;
	}

	/* buttons: pressed, then acted on when let go over them */
	if (click && g_inWindow) {
		g_pressed = -1;
		for (int b = 0; b < BUTTONS; b++)
			if (inside(&L.btn[b], g_mx, g_my)) g_pressed = b;
		if (g_pressed < 0) {
			if (inside(&L.vol, g_mx, g_my)) {
				g_drag = 2;
				volume_from_mouse();
			} else if (L.sb_on && inside(&L.sb_thumb, g_mx, g_my)) {
				g_drag = 3;
				g_grabY = g_my - L.sb_thumb.y;
			} else if (L.sb_on && inside(&L.sb_track, g_mx, g_my)) {   /* a page up or down */
				g_top += g_my < L.sb_thumb.y ? -(L.rows - 1) : L.rows - 1;
			} else if (inside(&L.box, g_mx, g_my)) {
				int row = g_top + (g_my - L.box.y - 3) / ROW_H;
				if (g_my >= L.box.y + 3 && row >= 0 && row < g_n && row < g_top + L.rows) {
					Rect hit = check_hit(row);
					if (inside(&hit, g_mx, g_my)) {   /* its checkbox: toggled when let go over it */
						g_checkPressed = row;
						g_lastClickRow = -1;
					} else if (row == g_lastClickRow && now - g_lastClickAt < DOUBLE_MS) {
						play_entry(row, now);
						g_lastClickRow = -1;
					} else {
						g_lastClickRow = row;
						g_lastClickAt = now;
					}
					g_sel = row;
				}
			} else if (inside(&L.main_title, g_mx, g_my) || inside(&L.list_title, g_mx, g_my)) {
				g_drag = 1;
				g_grabX = g_mx - L.main.x;
				g_grabY = g_my - L.main.y;
			}
		}
	}
	{
		int on_up = L.sb_on && inside(&L.sb_up, g_mx, g_my), on_dn = L.sb_on && inside(&L.sb_dn, g_mx, g_my);
		if (repeating(1000, click && on_up, lheld && on_up, now)) g_top--;
		if (repeating(1001, click && on_dn, lheld && on_dn, now)) g_top++;
	}
	if (g_checkPressed >= 0 && !lheld) {
		int row = g_checkPressed;
		g_checkPressed = -1;
		if (row < g_n && row >= g_top && row < g_top + L.rows) {
			Rect hit = check_hit(row);
			if (inside(&hit, g_mx, g_my)) check_toggle(row);
		}
	}
	if (g_pressed >= 0 && !lheld) {
		int b = g_pressed;
		g_pressed = -1;
		if (inside(&L.btn[b], g_mx, g_my)) button_act(b, now);
		if (!g_open) return;
		layout();
	}
	if (wheel && g_showList) g_top -= wheel * 3;

	/* keys */
	if (k_prev) button_act(B_PREV, now);
	if (k_play) do_play(now);
	if (k_pause) do_pause(now);
	if (k_stop) do_stop(now);
	if (k_next) button_act(B_NEXT, now);
	if (k_shuffle) button_act(B_SHUFFLE, now);
	if (k_repeat) button_act(B_REPEAT, now);
	{
		int step = 0;
		if (repeating(VK_UP, up, g_down[VK_UP], now)) step = -1;
		if (repeating(VK_DOWN, down, g_down[VK_DOWN], now)) step = 1;
		if (repeating(VK_PRIOR, pgup, g_down[VK_PRIOR], now)) step = -(L.rows > 1 ? L.rows - 1 : 1);
		if (repeating(VK_NEXT, pgdn, g_down[VK_NEXT], now)) step = L.rows > 1 ? L.rows - 1 : 1;
		if (step || home || end) {
			g_sel = home ? 0 : end ? g_n - 1 : clampi(g_sel + step, 0, g_n - 1);
			scroll_to_sel();
		}
	}
	if (enter) play_entry(g_sel, now);
	if (space) check_toggle(g_sel);
	if (toggle || esc_up) close_menu();
}

/* Every frame, after the update (live_menu.c's main loop hook): the keys and mouse, the music */
void music_frame(void)
{
	u32 now = GetTickCount();

	settings_load();
	volume_keep_frame(now);   /* (the music kept through a reload: before the level's music is read) */
	if (!mp_level()) {
		if (g_open) close_menu();
		volume_level_mute(0);   /* (out of multiplayer: the level's music as always) */
		if (g_applied) {   /* ...and ours ends */
			g_applied = 0;
			own_stop(g_state == ST_PAUSED);
			volume_music_pause(0, 0);
			if (g_state == ST_PAUSED) g_state = ST_STOPPED;   /* (nothing left to go on with) */
		}
		/* the keys still read, so a P held from the menus doesn't open it on the level's first frame */
		{
			u32 pid = 0;
			void *w = GetForegroundWindow();
			if (w) GetWindowThreadProcessId(w, &pid);
			key((int)ak_vk(AK_MUSIC), w && pid == GetCurrentProcessId(), 0);
		}
		return;
	}
	g_applied = 1;
	if (g_dirty && g_open) playlist_build();
	input(now);
	playback_frame(now);
}

/* ---- The window: drawing ------------------------------------------------------------------- */

static void *part(const char *name)
{
	void *p = 0;
	return TMrInstance_GetDataPtr(TAG_PSpc, name, &p) ? 0 : p;
}

static struct { void *outline, *black, *background, *hilite, *box, *pb_track, *pb_fill, *sl_track, *sl_thumb,
                *sb_track, *thumb, *up, *up_pressed, *dn, *dn_pressed; int looked, ok; } P;

static int parts_ready(void)
{
	if (P.looked) return P.ok;
	P.looked = 1;
	P.outline = part("ps_oniUI_outline");
	P.black = part("ps_black_none_none");
	P.background = part("ps_oniUI_background");
	P.hilite = part("ps_oniUI_hilite");
	P.box = part("ps_oniUI_checkbox_off");
	P.pb_track = part("ps_oniUI_progressbar_track");
	P.pb_fill = part("ps_oniUI_progressbar_fill");
	P.sl_track = part("ps_oniUI_sl_track");
	P.sl_thumb = part("ps_oniUI_sl_thumb");
	P.sb_track = part("ps_oniUI_sb_v_track");
	P.thumb = part("ps_oniUI_thumb");
	P.up = part("ps_oniUI_arrow_up_idle");
	P.up_pressed = part("ps_oniUI_arrow_up_pressed");
	P.dn = part("ps_oniUI_arrow_dn_idle");
	P.dn_pressed = part("ps_oniUI_arrow_dn_pressed");
	P.ok = P.outline && P.black && P.background && P.hilite && P.box && P.pb_track && P.pb_fill && P.sl_track &&
	       P.sl_thumb && P.sb_track && P.thumb && P.up && P.up_pressed && P.dn && P.dn_pressed;
	if (!P.ok) log_msg("music: psui_oniUI's parts missing, no player");
	return P.ok;
}

static void ps(void *partspec, u32 parts, int x, int y, int w, int h, u32 alpha)
{
	float at[4] = { (float)x, (float)y, 0.5f, 2.0f };
	if (partspec && w > 0 && h > 0) PSrPartSpec_Draw(partspec, parts, at, (u32)w, (u32)h, alpha);
}

/* Texels [u0, u0 + w) x [v0, v0 + h) of a part's texture at (x, y), one a pixel */
static void texels(u8 *texture, int u0, int v0, int w, int h, int x, int y)
{
	float tw, th, uv[8], pts[8] = { (float)x, (float)y, 0.5f, 2.0f, (float)(x + w), (float)(y + h), 0.5f, 2.0f };
	if (!texture || w <= 0 || h <= 0 || !(tw = TXMP_W(texture)) || !(th = TXMP_H(texture))) return;
	uv[0] = uv[4] = u0 / tw;
	uv[2] = uv[6] = (u0 + w) / tw;
	uv[1] = uv[3] = v0 / th;
	uv[5] = uv[7] = (v0 + h) / th;
	M3rDraw_State_Push();
	M3rDraw_State_SetPtr(STATE_TEXTURE, texture);
	M3rDraw_State_SetInt(STATE_APPEARANCE, 3);
	M3rDraw_State_SetInt(STATE_INTERPOLATION, 0);
	M3rDraw_State_SetInt(STATE_SHADE, 0xffffffffu);
	M3rDraw_State_SetInt(STATE_ALPHA, 255);
	M3rDraw_State_SetInt(STATE_FILL, 2);
	M3rDraw_State_Commit();
	M3rDraw_Sprite(pts, uv);
	M3rDraw_State_Pop();
}

/* A single-slice part (an arrow, the slider's thumb) at its size */
static void single(void *partspec, int x, int y)
{
	const short *p = partspec;
	texels(PSPC_TEXTURE(partspec), p[0], p[1], p[18] - p[0], p[19] - p[1], x, y);
}

/* The pieces of one axis of a box button: {offset, length, slice offset}: a 3 px end, the middle in
 * runs of the slice's 12 middle texels, a 3 px end (mp_menu.c box_axis) */
static int box_axis(int len, int (*seg)[3])
{
	int n = 0, at = 3, left = len - 6;
	seg[n][0] = 0, seg[n][1] = 3, seg[n++][2] = 0;
	while (left > 0 && n < 30) {
		int run = left < 12 ? left : 12;
		seg[n][0] = at, seg[n][1] = run, seg[n++][2] = 3;
		at += run;
		left -= run;
	}
	seg[n][0] = len - 3, seg[n][1] = 3, seg[n++][2] = 15;
	return n;
}

static void box(const Rect *r, int pressed)
{
	const short *p = P.box;
	int cols[32][3], rows[32][3], nc, nr;
	if (pressed) {
		ps(P.hilite, PS_ALL, r->x, r->y, r->w, r->h, 255);
		return;
	}
	nc = box_axis(r->w, cols);
	nr = box_axis(r->h, rows);
	for (int c = 0; c < nc; c++)
		for (int k = 0; k < nr; k++)
			texels(PSPC_TEXTURE(P.box), p[0] + cols[c][2], p[1] + rows[k][2], cols[c][1], rows[k][1],
			       r->x + cols[c][0], r->y + rows[k][0]);
}

/* A window: black under the frame's inside, the frame */
static void window(const Rect *r)
{
	ps(P.black, PS_MIDDLE_MIDDLE, r->x + 6, r->y + 8, r->w - 12, r->h - 14, BACK_ALPHA);
	ps(P.outline, PS_ALL, r->x, r->y, r->w, r->h, 255);
}

/* Text in the game's text context, Tahoma (menu_text.c draws it at the size); y the line's top */
static u32 g_ctxColor, g_ctxStyle;
static u16 g_ctxSize;

static void text_begin(void)
{
	u8 *ctx = ONgTextContext;
	g_ctxColor = CTX_COLOR(ctx);
	g_ctxSize = CTX_SIZE(ctx);
	g_ctxStyle = CTX_STYLE(ctx);
}

static void text_end(void)
{
	u8 *ctx = ONgTextContext;
	CTX_STYLE(ctx) = g_ctxStyle;
	TSrContext_SetSize(ctx, g_ctxSize);
	TSrContext_SetColor(ctx, g_ctxColor);
}

static void font(int points)   /* bold, as the menus' */
{
	u8 *ctx = ONgTextContext;
	CTX_STYLE(ctx) = 1;
	TSrContext_SetSize(ctx, (u32)points);
}

static int text_width(const char *s)
{
	short r[4] = { 0 };
	if (!s[0]) return 0;
	TSrContext_Measure(ONgTextContext, s, r);
	return r[2] - r[0];
}

static int line_height(void)
{
	void *f = TSrContext_GetFont(ONgTextContext, CONTEXT_FONT);
	if (!f) f = TSrContext_GetFont(ONgTextContext, 0);
	return f ? TSrFont_LineHeight(f) : 11;
}

static void text(const char *s, int x, int y, int align, u32 color)
{
	u8 *ctx = ONgTextContext;
	short at[2];
	if (!s[0]) return;
	if (align == MP_CENTER) x -= text_width(s) / 2;
	else if (align == MP_RIGHT) x -= text_width(s);
	at[0] = (short)x;
	at[1] = (short)(y + line_height());   /* the point is the line's bottom */
	TSrContext_SetColor(ctx, color);
	TSrContext_Draw(ctx, s, color >> 24, 0, at);
}

/* s cut with ".." to width (from the start index of a marquee) */
static void fit(char *out, unsigned size, const char *s, int width)
{
	int n = (int)str_len(s), dots;
	str_cpy(out, size, s);
	if (text_width(out) <= width) return;
	dots = text_width("..");
	while (n > 1) {
		n--;
		out[n] = 0;
		if (text_width(out) + dots <= width) break;
	}
	if ((unsigned)n + 3 <= size) {
		out[n] = out[n + 1] = '.';
		out[n + 2] = 0;
	}
}

static void entry_label(char *out, unsigned size, int i)
{
	if (i) { fmt(out, "%d. %s", i + 1, g_list[i].name); return; }
	if (g_levelName[0]) fmt(out, "1. Level music (%s)", g_levelName);
	else str_cpy(out, size, "1. Level music");
}

/* ---- Symbols: vector shapes made at their size on screen ------------------------------------- */

#define ATLAS       512
#define MAX_ICONS   64
static u8 *g_atlas;
static u16 g_atlasTexels[ATLAS * ATLAS];
static struct { int kind, w, h, x, y; } g_icon[MAX_ICONS];
static int g_nicons, g_shelfX, g_shelfY, g_shelfH, g_atlasFull;

/* music_prepare (hud_textures_prepare, before a networked match: a rewind never puts it back) */
void music_prepare(void)
{
	if (g_atlas) return;
	if (M3rTextureMap_New(8, 8, PIXEL_ARGB4444, 1, 0, "arklite_music", &g_atlas) || !g_atlas) {
		log_msg("music: can't make its texture, no symbols");
		g_atlas = 0;
		return;
	}
	TXMP_W(g_atlas) = TXMP_H(g_atlas) = ATLAS;
	TXMP_TEXELS(g_atlas) = (u8 *)g_atlasTexels;
	TXMP_DIRTY(g_atlas) = 1;
	rollback_keep(g_atlas - 8, 8 + 0xa4);
}

static void atlas_clear(void)
{
	memset(g_atlasTexels, 0, sizeof g_atlasTexels);
	g_nicons = g_shelfX = g_shelfY = g_shelfH = 0;
	if (g_atlas) TXMP_DIRTY(g_atlas) = 1;
}

typedef struct { float x, y; } V2;

/* Signed distance to a convex polygon (the farthest edge's half plane; either winding) */
static float sd_poly(float px, float py, const V2 *p, int n)
{
	float area = 0, d = -1e9f, sg;
	for (int i = 0; i < n; i++) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
	sg = area > 0 ? 1.0f : -1.0f;
	for (int i = 0; i < n; i++) {
		float ex = p[(i + 1) % n].x - p[i].x, ey = p[(i + 1) % n].y - p[i].y, l = fsqrt(ex * ex + ey * ey);
		if (l <= 0) continue;
		d = fmax_(d, ((px - p[i].x) * ey - (py - p[i].y) * ex) / l * sg);
	}
	return d;
}

static float sd_box(float px, float py, float x0, float y0, float x1, float y1)
{
	V2 p[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
	return sd_poly(px, py, p, 4);
}

static float sd_tri(float px, float py, float ax, float ay, float bx, float by, float cx, float cy)
{
	V2 p[3] = { { ax, ay }, { bx, by }, { cx, cy } };
	return sd_poly(px, py, p, 3);
}

static float sd_seg(float px, float py, float ax, float ay, float bx, float by, float r)
{
	float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
	float h = sat((wx * vx + wy * vy) / (vx * vx + vy * vy)), dx = wx - vx * h, dy = wy - vy * h;
	return fsqrt(dx * dx + dy * dy) - r;
}

/* A symbol's distance at (x, y), in its box's height (the box is 1 tall, centred across) */
static float icon_dist(int kind, float X, float Y)
{
	float d;
	switch (kind) {
	case IC_PLAY: return sd_tri(X, Y, 0.25f, 0.14f, 0.85f, 0.5f, 0.25f, 0.86f);
	case IC_PAUSE: return fmin_(sd_box(X, Y, 0.22f, 0.16f, 0.42f, 0.84f), sd_box(X, Y, 0.58f, 0.16f, 0.78f, 0.84f));
	case IC_STOP: return sd_box(X, Y, 0.2f, 0.2f, 0.8f, 0.8f);
	case IC_PREV:
		d = fmin_(sd_box(X, Y, 0.06f, 0.2f, 0.18f, 0.8f), sd_tri(X, Y, 0.56f, 0.2f, 0.56f, 0.8f, 0.18f, 0.5f));
		return fmin_(d, sd_tri(X, Y, 0.92f, 0.2f, 0.92f, 0.8f, 0.54f, 0.5f));
	case IC_NEXT:
		d = fmin_(sd_box(X, Y, 0.82f, 0.2f, 0.94f, 0.8f), sd_tri(X, Y, 0.08f, 0.2f, 0.46f, 0.5f, 0.08f, 0.8f));
		return fmin_(d, sd_tri(X, Y, 0.44f, 0.2f, 0.82f, 0.5f, 0.44f, 0.8f));
	case IC_EJECT: return fmin_(sd_tri(X, Y, 0.5f, 0.14f, 0.88f, 0.56f, 0.12f, 0.56f), sd_box(X, Y, 0.12f, 0.68f, 0.88f, 0.84f));
	case IC_CLOSE: return fmin_(sd_seg(X, Y, 0.24f, 0.24f, 0.76f, 0.76f, 0.075f), sd_seg(X, Y, 0.76f, 0.24f, 0.24f, 0.76f, 0.075f));
	case IC_CHECK: return fmin_(sd_seg(X, Y, 0.27f, 0.27f, 0.73f, 0.73f, 0.09f), sd_seg(X, Y, 0.73f, 0.27f, 0.27f, 0.73f, 0.09f));   /* the checkbox's X (ps_oniUI_checkbox_on's) */
	case IC_LIST:
		d = sd_box(X, Y, 0.14f, 0.2f, 0.86f, 0.32f);
		d = fmin_(d, sd_box(X, Y, 0.14f, 0.45f, 0.86f, 0.57f));
		return fmin_(d, sd_box(X, Y, 0.14f, 0.7f, 0.86f, 0.82f));
	case IC_REPEAT: {   /* a loop (a rounded rectangle's outline), open on top, its arrow pointing right */
		float qx = fmax_(fabs_(X - 0.5f) - 0.22f, 0), qy = fmax_(fabs_(Y - 0.51f) - 0.07f, 0);
		float ring = fabs_(fsqrt(qx * qx + qy * qy) - 0.16f) - 0.057f;
		ring = fmax_(ring, -sd_box(X, Y, 0.5f, 0.18f, 0.66f, 0.38f));
		return fmin_(ring, sd_tri(X, Y, 0.5f, 0.12f, 0.72f, 0.28f, 0.5f, 0.44f));
	}
	case IC_SHUFFLE: {   /* two lines crossing, each ending in an arrow */
		const float t = 0.055f;
		d = sd_seg(X, Y, 0.1f, 0.3f, 0.3f, 0.3f, t);
		d = fmin_(d, sd_seg(X, Y, 0.3f, 0.3f, 0.62f, 0.7f, t));
		d = fmin_(d, sd_seg(X, Y, 0.62f, 0.7f, 0.76f, 0.7f, t));
		d = fmin_(d, sd_seg(X, Y, 0.1f, 0.7f, 0.3f, 0.7f, t));
		d = fmin_(d, sd_seg(X, Y, 0.3f, 0.7f, 0.62f, 0.3f, t));
		d = fmin_(d, sd_seg(X, Y, 0.62f, 0.3f, 0.76f, 0.3f, t));
		d = fmin_(d, sd_tri(X, Y, 0.74f, 0.16f, 0.92f, 0.3f, 0.74f, 0.44f));
		return fmin_(d, sd_tri(X, Y, 0.74f, 0.56f, 0.92f, 0.7f, 0.74f, 0.84f));
	}
	}
	return 1;
}

/* An LCD character's advance (screen px) for digits ink px tall: big_font.c's clock */
/* An LCD character's advance and cell (screen px) for digits ink px tall: big_font.c's clock (Forsaken's
 * layout, in units of ink / 46: a digit's 23 wide box in a 32 advance, the colon's 6 in 16) */
static int lcd_advance(int c, int ink) { return (int)(ink * (c == 10 ? 16.0f : 32.0f) / 46.0f + 0.5f); }
static float lcd_box(int c, float ink) { return ink * (c == 10 ? 6.0f : 23.0f) / 46.0f; }
static int lcd_cell_w(int c, int ink) { return lcd_advance(c, ink) + 2; }   /* (a pixel of margin each side) */

static int icon_get(int kind, int w, int h)
{
	int i, x, y;
	for (i = 0; i < g_nicons; i++)
		if (g_icon[i].kind == kind && g_icon[i].w == w && g_icon[i].h == h) return i;
	if (!g_atlas || w <= 0 || h <= 0 || w > ATLAS || h > ATLAS || g_nicons == MAX_ICONS) {
		g_atlasFull = 1;
		return -1;
	}
	if (g_shelfX + w + 1 > ATLAS) {   /* the next shelf */
		g_shelfY += g_shelfH + 1;
		g_shelfX = g_shelfH = 0;
	}
	if (g_shelfY + h > ATLAS) {
		g_atlasFull = 1;
		return -1;
	}
	x = g_shelfX;
	y = g_shelfY;
	g_shelfX += w + 1;
	if (h > g_shelfH) g_shelfH = h;
	for (int yy = 0; yy < h; yy++)
		for (int xx = 0; xx < w; xx++) {
			float a;
			if (kind >= IC_DIGIT) {   /* the character's box centred in its advance (w - 2) */
				int c = kind - IC_DIGIT;
				float ink = (float)(h - 2), left = 1 + ((float)(w - 2) - lcd_box(c, ink)) * 0.5f;
				a = big_clock_cover(c, xx + 0.5f - left, yy + 0.5f - 1, ink);
			} else {
				float u = (float)h, X = (xx + 0.5f - (w - u) * 0.5f) / u, Y = (yy + 0.5f) / u;
				a = sat(0.5f - icon_dist(kind, X, Y) * u);
			}
			int A = (int)(a * 15 + 0.5f);
			g_atlasTexels[(y + yy) * ATLAS + x + xx] = A ? (u16)(A << 12 | 0xfff) : 0;
		}
	g_icon[g_nicons].kind = kind;
	g_icon[g_nicons].w = w;
	g_icon[g_nicons].h = h;
	g_icon[g_nicons].x = x;
	g_icon[g_nicons].y = y;
	TXMP_DIRTY(g_atlas) = 1;
	return g_nicons++;
}

/* The symbol at screen pixels (x, y), w x h, tinted */
static void icon_draw(int kind, int x, int y, int w, int h, u32 color, u32 alpha)
{
	int i = icon_get(kind, w, h);
	float uv[8], pts[8] = { (float)x, (float)y, 0.5f, 2.0f, (float)(x + w), (float)(y + h), 0.5f, 2.0f };
	if (i < 0) return;
	uv[0] = uv[4] = (float)g_icon[i].x / ATLAS;
	uv[2] = uv[6] = (float)(g_icon[i].x + w) / ATLAS;
	uv[1] = uv[3] = (float)g_icon[i].y / ATLAS;
	uv[5] = uv[7] = (float)(g_icon[i].y + h) / ATLAS;
	M3rDraw_State_Push();
	M3rDraw_State_SetPtr(STATE_TEXTURE, g_atlas);
	M3rDraw_State_SetInt(STATE_APPEARANCE, 3);
	M3rDraw_State_SetInt(STATE_INTERPOLATION, 0);
	M3rDraw_State_SetInt(STATE_SHADE, 0xff000000u | (color & 0xffffff));
	M3rDraw_State_SetInt(STATE_ALPHA, alpha);
	M3rDraw_State_SetInt(STATE_FILL, 2);
	M3rDraw_State_Commit();
	M3rDraw_Sprite(pts, uv);
	M3rDraw_State_Pop();
}

/* A symbol in a box of the menus' pixels, on whole screen pixels */
static void icon_menu(int kind, int x, int y, int w, int h, u32 color)
{
	int sx = screen_x((float)x), sy = screen_y((float)y);
	icon_draw(kind, sx, sy, screen_x((float)(x + w)) - sx, screen_y((float)(y + h)) - sy, color, 255);
}

/* "mm:ss" in LCD digits from (x, y) of the menus' pixels; lit 0: every segment faint (stopped) */
static void lcd_draw(const char *s, int x, int y, int lit)
{
	int ink = iround(LCD_INK * L.s), pen = screen_x((float)x), top = screen_y((float)y);
	if (ink < 6) return;
	for (; *s; s++) {
		int c = *s == ':' ? 10 : *s - '0';
		if (c < 0 || c > 10) continue;
		icon_draw(IC_DIGIT + (lit ? c : c == 10 ? 10 : 8), pen - 1, top, lcd_cell_w(c, ink), ink + 2, ORANGE, lit ? 255 : GHOST);
		pen += lcd_advance(c, ink);
	}
}

/* ---- The window: drawing it ----------------------------------------------------------------- */

static const int g_btnIcon[BUTTONS] = { IC_PREV, IC_PLAY, IC_PAUSE, IC_STOP, IC_NEXT, IC_EJECT, IC_SHUFFLE, IC_REPEAT, IC_LIST, IC_CLOSE };

static int button_on(int b)
{
	switch (b) {
	case B_SHUFFLE: return g_shuffle;
	case B_REPEAT: return g_repeat;
	case B_LIST: return g_showList;
	case B_PLAY: return g_state == ST_PLAYING;
	case B_PAUSE: return g_state == ST_PAUSED;
	case B_STOP: return g_state == ST_STOPPED;
	}
	return 0;
}

/* The parts and the text, at the menus' scale */
static void draw_parts(u32 now)
{
	char line[160], cut[160];
	const Track *t = entry_track(g_cur);
	u32 len = t->ms, pos = g_state == ST_STOPPED ? 0 : position(now, len);
	int lh;

	/* main window */
	window(&L.main);
	text_begin();
	font(10);
	lh = line_height();
	text("MUSIC", L.main.x + PAD, L.main.y + ROW1_Y + (ROW1_H - lh) / 2, MP_LEFT, ORANGE);
	for (int b = 0; b < BUTTONS; b++) box(&L.btn[b], b == g_pressed && inside(&L.btn[b], g_mx, g_my));
	ps(P.background, PS_ALL, L.lcd.x, L.lcd.y, L.lcd.w, L.lcd.h, 255);
	ps(P.background, PS_ALL, L.tbox.x, L.tbox.y, L.tbox.w, L.tbox.h, 255);

	/* the title box: the entry and its length, scrolling a character at a time when long */
	if (g_volumeShown && now - g_volumeShownAt < VOLUME_SHOW_MS) fmt(line, "Volume: %d%%", volume_get(1));
	else {
		char len_text[16];
		g_volumeShown = 0;
		entry_label(line, sizeof line, g_cur);
		if (len) {
			time_text(len_text, len);
			fmt(line + str_len(line), " (%s)", len_text);
		}
	}
	{
		int room = L.tbox.w - 10;
		if (text_width(line) > room) {   /* "text  ***  text" moving left */
			char loop[340];
			int n = (int)str_len(line), start, k = 0;
			fmt(loop, "%s  ***  %s  ***  ", line, line);
			start = (int)(now / MARQUEE_MS % (u32)(n + 7));
			while (loop[start + k] && k < (int)sizeof cut - 1) { cut[k] = loop[start + k]; k++; }
			cut[k] = 0;
			while (k > 0 && text_width(cut) > room) cut[--k] = 0;
		} else
			str_cpy(cut, sizeof cut, line);
		text(cut, L.tbox.x + 5, L.tbox.y + (L.tbox.h - lh) / 2, MP_LEFT, ORANGE);
	}

	/* rate, kbps, stereo or mono */
	font(7);
	{
		int y = L.vol.y + (VOL_H - line_height()) / 2, x = L.tbox.x;
		if (t->rate) {   /* one after another, 5 px apart, as many as fit before the volume */
			int gap = 5, end = L.vol.x - 4;
			fmt(line, "%u kbps", t->kbps);
			if (x + text_width(line) <= end) text(line, x, y, MP_LEFT, ORANGE);
			x += text_width(line) + gap;
			fmt(line, "%u kHz", (t->rate + 500) / 1000);
			if (x + text_width(line) <= end) text(line, x, y, MP_LEFT, ORANGE);
			x += text_width(line) + gap;
			if (x + text_width(t->channels > 1 ? "stereo" : "mono") <= end) text(t->channels > 1 ? "stereo" : "mono", x, y, MP_LEFT, GREEN);
		} else
			text("-", x, y, MP_LEFT, DIM);
	}
	/* the Music volume */
	ps(P.sl_track, PS_ALL, L.vol.x, L.vol.y, L.vol.w, L.vol.h, 255);
	single(P.sl_thumb, L.vol.x + (L.vol.w - THUMB_W) * volume_get(1) / 100, L.vol.y + (VOL_H - THUMB_H) / 2);
	/* the position bar */
	ps(P.pb_track, PS_ALL, L.pos.x, L.pos.y, L.pos.w, L.pos.h, 255);
	if (len && g_state != ST_STOPPED) {
		int fw = (int)((float)(L.pos.w - 2) * (float)pos / (float)len);
		if (fw >= 8) ps(P.pb_fill, PS_ALL, L.pos.x + 1, L.pos.y + 1, fw, L.pos.h - 2, 255);
	}

	/* the playlist */
	if (g_showList) {
		window(&L.list_win);
		font(10);
		text("PLAYLIST", L.list_win.x + PAD, L.list_win.y + ROW1_Y + (ROW1_H - lh) / 2, MP_LEFT, ORANGE);
		font(7);
		fmt(line, "%d tracks", g_n - 1);
		text(line, L.list_win.x + PLAYER_W - PAD, L.list_win.y + ROW1_Y + (ROW1_H - line_height()) / 2, MP_RIGHT, GRAY);
		ps(P.background, PS_ALL, L.box.x, L.box.y, L.box.w, L.box.h, 255);
		font(10);
		for (int r = 0; r < L.rows && g_top + r < g_n; r++) {
			int i = g_top + r, y = L.box.y + 3 + r * ROW_H, right = L.box.x + L.box.w - 6, room;
			u32 color = i == g_cur ? GREEN : g_unchecked[i] ? DIM : ORANGE;
			const Track *e = entry_track(i);
			char len_text[16] = "";
			Rect check = check_rect(i), hit = check_hit(i);
			if (i == g_sel) ps(P.hilite, PS_ALL, L.box.x + 2, y, L.box.w - 4, ROW_H, 255);
			box(&check, i == g_checkPressed && inside(&hit, g_mx, g_my));
			if (e->ms) time_text(len_text, e->ms);
			room = right - (L.box.x + TEXT_X) - (len_text[0] ? text_width(len_text) + 8 : 0);
			entry_label(line, sizeof line, i);
			fit(cut, sizeof cut, line, room);
			text(cut, L.box.x + TEXT_X, y + (ROW_H - lh) / 2, MP_LEFT, color);
			if (len_text[0]) text(len_text, right, y + (ROW_H - lh) / 2, MP_RIGHT, color);
		}
		if (L.sb_on) {
			int up = g_down[VK_LBUTTON] && inside(&L.sb_up, g_mx, g_my), dn = g_down[VK_LBUTTON] && inside(&L.sb_dn, g_mx, g_my);
			single(up ? P.up_pressed : P.up, L.sb_up.x, L.sb_up.y);
			single(dn ? P.dn_pressed : P.dn, L.sb_dn.x, L.sb_dn.y);
			ps(P.sb_track, PS_ALL, L.sb_track.x, L.sb_track.y, L.sb_track.w, L.sb_track.h, 255);
			ps(P.thumb, PS_ALL, L.sb_thumb.x, L.sb_thumb.y, L.sb_thumb.w, L.sb_thumb.h, 255);
		}
		font(7);
		fmt(line, "Double-click: play   Space: check   Z X C V B   %s: close", ak_text(AK_MUSIC));
		fit(cut, sizeof cut, line, PLAYER_W - 2 * PAD - 4);
		text(cut, L.list_win.x + PAD + 2, L.list_win.y + LIST_H - 24, MP_LEFT, GRAY);
	}
	text_end();
}

/* The symbols and the digits, on whole screen pixels */
static void draw_symbols(u32 now)
{
	const Track *t = entry_track(g_cur);
	char time[16];
	u32 pos = position(now, t->ms), s;

	for (int b = 0; b < BUTTONS; b++) {
		const Rect *r = &L.btn[b];
		int pressed = b == g_pressed && inside(r, g_mx, g_my), on = button_on(b);
		int size = r->h - 6 < ICON ? r->h - 6 : ICON;
		u32 color = pressed ? WHITE : on && b != B_PLAY && b != B_STOP ? GREEN : ORANGE;
		if (b == B_PLAY && on) color = GREEN;
		icon_menu(g_btnIcon[b], r->x + (r->w - size) / 2, r->y + (r->h - size) / 2, size, size, color);
	}
	/* the playlist's checked boxes */
	for (int r = 0; g_showList && r < L.rows && g_top + r < g_n; r++) {
		Rect c = check_rect(g_top + r), hit = check_hit(g_top + r);
		if (!g_unchecked[g_top + r])
			icon_menu(IC_CHECK, c.x, c.y, c.w, c.h, g_top + r == g_checkPressed && inside(&hit, g_mx, g_my) ? WHITE : GREEN);
	}
	/* the LCD: what plays, the time (blinking while paused, faint when stopped) */
	icon_menu(g_state == ST_PLAYING ? IC_PLAY : g_state == ST_PAUSED ? IC_PAUSE : IC_STOP, L.lcd.x + 6, L.lcd.y + 7, 10, 10,
	          g_state == ST_PLAYING ? GREEN : ORANGE);
	s = pos / 1000;
	if (s > 99 * 60 + 59) s = 99 * 60 + 59;
	fmt(time, "%02u:%02u", s / 60, s % 60);
	lcd_draw(time, L.lcd.x + 22, L.lcd.y + (LCD_H - LCD_INK) / 2 + 2,
	         g_state == ST_PLAYING || (g_state == ST_PAUSED && now / 500 % 2 == 0));
}

/* mp_hud.c's console display hook, every frame: the window over everything */
void music_draw(void)
{
	u32 now = GetTickCount();
	int kind;

	if (!g_open || !ONgTextContext || !parts_ready()) return;
	if (!g_atlas) music_prepare();   /* (a game alone: no rewinds) */
	kind = menu_scale_overlay_begin(&L.s, &L.cx, &L.cy);
	{
		static float last_s;
		if (L.s != last_s || g_atlasFull) {   /* the symbols again for this scale */
			if (L.s != last_s) g_logPlace = 1;
			last_s = L.s;
			g_atlasFull = 0;
			atlas_clear();
		}
	}
	layout();
	if (g_logPlace && !g_drag) {   /* (opened, moved, or another scale) */
		g_logPlace = 0;
		log_msg("music: window at %d,%d at %d%% (middle %d,%d), %d tracks", L.main.x, L.main.y, iround(L.s * 100),
		        iround(L.cx), iround(L.cy), g_n - 1);
	}
	draw_parts(now);
	menu_scale_overlay_end(kind);
	draw_symbols(now);
	if (g_inWindow) {   /* the menus' arrow, as WMrCursor_Draw (0x468770) draws it */
		const u8 *cursor = WMrCursor_Get(WM_CURSOR_ARROW);
		if (cursor && *(void **)(cursor + 4)) cursor_draw(*(void **)(cursor + 4), g_sx, g_sy);
	}
}

void music_install(void)
{
	settings_load();
	scripts_scan();
	if (!patch_call(ONcPauseMenu_ResumeCall, (u32)SSrChannels_Resume, (u32)channels_resume))
		log_msg("music: the pause menu's resume call changed, closing it plays paused music again");
	log_msg("music: player on %s (shuffle %d, repeat %d, playlist %d)", ak_text(AK_MUSIC), g_shuffle, g_repeat, g_showList);
}
