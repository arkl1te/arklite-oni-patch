/* Shared by Arklite's source files: minimal Win32, the log, patching and string helpers. */
#pragma once
#include "oni.h"

/* ---- Minimal Win32 --------------------------------------------------------------------- */

#define WINAPI __stdcall
typedef void *HANDLE;
typedef __builtin_va_list va_list;
#define va_start(ap, x) __builtin_va_start(ap, x)
#define va_end(ap)      __builtin_va_end(ap)

typedef struct {
	u32  dwFileAttributes;
	u32  ftCreationTime[2], ftLastAccessTime[2], ftLastWriteTime[2];
	u32  nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
	char cFileName[260];
	char cAlternateFileName[14];
} WIN32_FIND_DATAA;

#define INVALID_HANDLE_VALUE      ((HANDLE)-1)
#define INVALID_FILE_ATTRIBUTES   0xffffffffu
#define FILE_ATTRIBUTE_DIRECTORY  0x10
#define PAGE_EXECUTE_READWRITE    0x40
#define MAX_PATH                  260

__declspec(dllimport) int    WINAPI VirtualProtect(void *, u32, u32, u32 *);
__declspec(dllimport) int    WINAPI FlushInstructionCache(HANDLE, const void *, u32);
__declspec(dllimport) HANDLE WINAPI GetCurrentProcess(void);
__declspec(dllimport) HANDLE WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
__declspec(dllimport) int    WINAPI WriteFile(HANDLE, const void *, u32, u32 *, void *);
__declspec(dllimport) HANDLE WINAPI FindFirstFileA(const char *, WIN32_FIND_DATAA *);
__declspec(dllimport) int    WINAPI FindNextFileA(HANDLE, WIN32_FIND_DATAA *);
__declspec(dllimport) int    WINAPI FindClose(HANDLE);
__declspec(dllimport) u32    WINAPI GetFileAttributesA(const char *);
__declspec(dllimport) int    WINAPI CreateDirectoryA(const char *, void *);
__declspec(dllimport) u32    WINAPI GetFullPathNameA(const char *, u32, char *, char **);
__declspec(dllimport) u32    WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, u32, const char *);
__declspec(dllimport) u32    WINAPI GetEnvironmentVariableA(const char *, char *, u32);
__declspec(dllimport) u32    WINAPI GetPrivateProfileIntA(const char *, const char *, int, const char *);
__declspec(dllimport) int    WINAPI WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
__declspec(dllimport) int    WINAPI wvsprintfA(char *, const char *, va_list);
__declspec(dllimport) HANDLE WINAPI GetModuleHandleA(const char *);
__declspec(dllimport) void * WINAPI AddVectoredExceptionHandler(u32, void *);

/* ---- common.c ---------------------------------------------------------------------------- */

/* A test build (build.sh with ARKLITE_TEST=1; package.sh test) keeps everything of its own in
 * AE\arklite-test\ (test_build.c): itself, its options, logs, saves and Oni's persist.dat. The
 * release's files are never opened by it. OWN_DIR prefixes every path of Arklite's own files. */
#define TEST_DIR "arklite-test"
#ifdef ARKLITE_TEST
#define OWN_DIR  TEST_DIR "\\"
#else
#define OWN_DIR  ""
#endif

/* Logs and dumps go to AE\logs\<name>_<date>_<time>.<ext> (a test build's to AE\arklite-test\logs),
 * the newest LOG_KEEP of each name kept */
#define LOG_DIR  OWN_DIR "logs"
#define LOG_KEEP     50   /* logs and the other text files: about 0.1-1 MB each */
#define LOG_KEEP_BIN 10   /* the desync dumps (.bin): about 16 MB each (the tick file) */
HANDLE log_file_create(const char *name, char *path);   /* path: MAX_PATH, gets the file's name */
void log_open(const char *name);
const char *log_path(void);                   /* this session's log, e.g. logs\Arklite_2026-10-29_01-00-27.log */
void log_msg(const char *f, ...);              /* one line, CRLF appended */
void log_write(HANDLE h, const void *bytes, u32 n);   /* n bytes for a log file, queued in order with log_msg's (written by a thread) */
void log_flush(void);                          /* everything queued, written now (before a log file is closed or read) */

/* Rewrite an instruction after checking its current bytes; logs and returns 0 on a mismatch. */
int patch_push_imm32(u32 addr, u32 expected, u32 value);
int patch_call(u32 addr, u32 expected, u32 target);
int dev_mode(void);        /* Oni's developer mode is on: Arklite's keys that are developer keys too do nothing */
int dev_mode_ctrl(void);   /* ...and Ctrl is down (the developer keys on letters need it) */
void dev_mode_off(void);   /* as the cheat turns it off: a release build allows it in no network game */
int patch_byte(u32 addr, u8 expected, u8 value);
/* Unchecked building blocks, for patches that verify many sites before writing any. */
int  code_matches(u32 addr, const u8 *expected, u32 n);
void patch_write(u32 addr, const void *bytes, u32 n);

/* Move a window right after another in its parent's child list (drawing order). */
void win_insert_after(WMtWindow *win, WMtWindow *after);

const char *ini_path(void);                    /* full path of AE\Arklite.ini */
void ini_comment(const char *section, const char *comment);   /* a ';' line under [section], once */

unsigned str_len(const char *s);
int  str_cpy(char *d, unsigned size, const char *s);   /* always NUL-terminates, 0 if truncated */
char to_upper(char c);
int  str_ieq_n(const char *a, const char *b, unsigned n);
int  str_contains_i(const char *s, const char *sub);
void fmt(char *buf, const char *f, ...);       /* wvsprintfA: at most 1024 bytes */
const char *skip_space(const char *s);
int  parse_float(const char **s, float *out);  /* "-12.5": advances *s; 0 if no number */

/* ---- text.c: characters beyond ASCII (Spanish, Russian, Japanese, Chinese) ---------------- *
 * Arklite's text is ASCII plus two-byte codes (both bytes >= 0x80) that Oni's fonts draw. */
void text_install(void);
void window_pos_install(void);       /* window_pos.c: the game window stays where it was dragged (windowed) */
void text_frame(void);                         /* every frame: fonts, typing, the IME */
int  text_put(char *d, u32 c);                 /* the character c (Unicode) as 1 or 2 bytes into d; 0: none */
u32  text_get(const char *s, int *n);          /* the character at s (Unicode, '?' if broken), n its bytes */
int  text_next(const char *s, int i);          /* the index after the character at i */
int  text_prev(const char *s, int i);          /* the index of the character before i */
int  text_wide(const char *s, int i);          /* the character at i is two bytes */
int  text_has_wide(const char *s);
int  text_clean(char *d, unsigned size, const char *s);   /* printable ASCII and whole codes only; d == s is fine */
int  text_from_utf8(char *d, unsigned size, const char *s);
int  text_to_utf8(char *d, unsigned size, const char *s);
int  text_to_utf16(u16 *d, unsigned count, const char *s);
int  text_to_utf8_n(char *d, unsigned size, const char *s, int n);     /* s[0, n) */
int  text_to_utf16_n(u16 *d, unsigned count, const char *s, int n);
void ini_text(const char *section, const char *key, const char *fallback, char *out, unsigned size);
void ini_text_write(const char *section, const char *key, const char *value);   /* \uXXXX beyond ASCII */
void text_font_add(u8 *font);                  /* big_font.c: its fonts get the glyphs too */
void text_font_remove(u8 *font);
void text_multibyte_begin(void);              /* Oni reads two-byte characters until the matching end (Daodan reads bytes) */
void text_multibyte_end(void);
int  text_advance(int points, int style, const char *s);   /* a two-byte character's advance in Oni's Tahoma (0: none) */
const char *text_composition(void);            /* what the IME is composing for the chat ("" if nothing) */
void text_ime_spot(int x, int y, int h, int screen_w, int screen_h);   /* the IME's windows at the chat's field */
#define TEXT_TARGET_CHAT  1
#define TEXT_TARGET_NAME  2
#define TEXT_TARGET_FIELD 3

/* ---- custom_game.c ----------------------------------------------------------------------- */

void custom_game_install(void);
void custom_game_rejoin(void);   /* the next main menu (the pause menu) opens Custom Game's Join page at once */
/* oni_4gb.c: Oni-4GB.exe for network games (see the file) */
int  oni4gb_running(void);           /* this Oni has more than 2 GB */
int  oni4gb_offer(void);             /* Join's Play, Host's Host: ask to switch (2 GB, and Oni-4GB.exe is here) */
int  oni4gb_switch(const char *address, int spectate, const char *folder, u32 level, const u32 *l0);   /* 1: started, this Oni closes */
/* Host's Host: Oni-4GB.exe hosts the map (folder, or the numbered level) with these settings. 1: started, this Oni closes */
int  oni4gb_switch_host(const char *folder, u32 level, u32 port, u32 players, u32 minutes, int score, u32 rules, const char *name);
void oni4gb_wait_parent(void);       /* DllMain: the Oni that started this one goes first */
int  oni4gb_take_join(char *address, u32 asize, int *spectate, char *folder, u32 fsize, u32 *level, u32 *l0, int *have_l0);
int  oni4gb_take_host(char *folder, u32 fsize, u32 *level, u32 *port, u32 *players, u32 *minutes, int *score, u32 *rules,
                      char *name, u32 nsize);   /* the host oni4gb_switch_host carried over (taken once): 1 if any */
int  mp_menu_confirm(const char *title, const char *text, const char *ok, const char *cancel);   /* mp_menu.c: 1 OK, 0 Cancel/Esc */
const char *custom_game_level_ini(u32 level);   /* level.ini of the custom level in that slot, or 0 */
const char *custom_game_level_dir(u32 level);   /* that level's folder (ends with '\'), or 0 */
const char *custom_game_level_folder(u32 level); /* that folder's name in CustomLevels, or 0 */
int  custom_game_remount(u32 level);             /* list its files again and mount them (net.c's map download) */
u32  custom_game_free_slots(void);               /* bit s (20..31): a custom map can go in level s here (net.c "Level slots") */
int  custom_game_move_slot(u32 level);           /* the mounted custom map in that slot instead: 1 done or there, 0 can't */
int  custom_game_mount_folder(u32 level, const char *folder);   /* CustomLevels\<folder> in that slot instead */
int  custom_game_folder_path(const char *folder, char *out, u32 size);   /* CustomLevels\<folder>\, there or not */
u32  custom_game_debug_spawn(void);              /* ARKLITE_SPAWN's object id while loading the autostarted level, or 0 */
const char *custom_game_level_name(u32 level);   /* the custom level's name (level.ini), or 0 */
int  custom_game_has_folder(const char *folder);  /* CustomLevels\<folder> holds a level */
int  custom_game_folder_dir(const char *folder, char *out, u32 size);   /* its folder (ends with '\\'), 1 if it holds a level */
int  custom_game_map_problem(const char *dir, char *why, u32 why_size);   /* 1: the map in dir can be mounted here; else why */
/* The map a /callvote names (folder or level.ini name, whole, else a unique start): 1 found, 0 none,
 * -1 more than one (name and name2: two of them) */
int  custom_game_find_map(const char *what, char *folder, u32 fsize, char *name, u32 nsize, char *name2, u32 n2size,
                          int *spawns);
/* A multiplayer map of the host's (the F1 screen's Call Vote page; net.c sends the list to the joiners) */
#define NET_VOTE_MAPS_MAX 128
typedef struct { char folder[64], name[48]; u32 spawns; } NetMapEntry;
/* The CustomLevels maps with 2+ player spawns, by name, looked for on a thread: the count (-1: the first look
 * isn't done), *maps the list, *serial new with every change; refresh: look again if the last look is 10 s old */
int  custom_game_mp_maps(const NetMapEntry **maps, u32 *serial, int refresh);

/* ---- volume.c ----------------------------------------------------------------------------- */

void volume_install(void);
int  volume_channel_is_music(u8 *channel);   /* channel owned by a Music play (call under the sound lock) */
u32  volume_music_playing(u32 *ids, u32 max, u32 except);   /* audible Music plays' ids, except that one */
void volume_music_fade(long db);              /* hundredths of a dB off every Music channel (0: none) */
void volume_hush(int on);                   /* every channel silent while on (net.c: a joiner's loading popup) */
/* arklite.c: stop every playing channel as the pause menu does (0x483660 plays them again), the
 * level's music on unless keep_music is 0 */
void sound_pause_channels(int keep_music);

/* ---- more_options.c ----------------------------------------------------------------------- */

enum { PAUSE_MUSIC_KEEP, PAUSE_MUSIC_THEME, PAUSE_MUSIC_SILENCE };

void  more_options_install(void);
/* The values the Options dialog edits (options.c), indexed by MO_*: HUD Scale (percent), HUD
 * Centering (percent, MO_CENTER_43 for 4:3), Pause Background (percent), Show FPS (0/1), the pause
 * music (PAUSE_MUSIC_*), mouse sensitivity (thousandths) */
enum { MO_HUD_SCALE, MO_HUD_CENTER, MO_PAUSE_BG, MO_SHOW_FPS, MO_PAUSE_MUSIC, MO_SENS, MO_CURSOR, MO_SKIP_STOCK, MO_MENU_SCALE,
       MO_MENU_REDRAW, MO_MENU_SMOOTH, MO_COUNT };
#define MO_HUD_SCALE_MIN  50
#define MO_HUD_SCALE_MAX  300
#define MO_HUD_SCALE_STEP 5
#define MO_CENTER_43      (-1)
#define MO_CENTER_STEP    5
#define MO_SENS_DEFAULT   1000
#define MO_SENS_SLIDE_MIN 100      /* the slider: 0.10..4.00 in steps of 0.05 */
#define MO_SENS_SLIDE_STEP 50
#define MO_SENS_STEPS     78
#define MO_CURSOR_MIN     50       /* the menu cursor's scale, percent */
#define MO_CURSOR_MAX     400
#define MO_CURSOR_STEP    25
void  cursor_draw(void *partspec, int x, int y);   /* the menus' arrow at screen (x, y), at the cursor and Menu UI Scales (char_menu.c, fx_menu.c, music.c) */
int   mo_skip_stock(void);                 /* Options opens Arklite's page straight away ([options] skip_stock_options) */
int   menu_scale_percent(void);            /* Menu UI Scale, percent ([options] menu_scale; menu_scale.c) */
int   menu_redraw(void);                   /* scaled menu pictures redrawn, not just doubled ([options] menu_redraw) */
int   menu_smooth_pictures(void);          /* scaled background pictures smoothed whole ([options] menu_smooth_pictures) */
#define MO_MENU_SCALE_STEP 25              /* from 100% up to what fits the screen (menu_scale_fit) */
#define MO_MENU_SCALE_MAX  400
void  menu_scale_install(void);            /* menu_scale.c */
int   menu_scale_fit(void);                /* the biggest Menu UI Scale 640 x 480 fits the screen at, percent */
void  ONI_FC menu_scale_display(void);     /* WMrDisplay (0x476140), at the scale */
void  mo_get(int *v);
void  mo_defaults(int *v);
void  mo_set(const int *v, int save);      /* in use at once; save: Arklite.ini too */
int   mo_sens_tidy(int t);                 /* clamped to 0.001..99.99, hundredths from 10 up */
void  mo_sens_text(char *out, int t);      /* 1.000, 12.50 */
const char *mo_center_text(int v);         /* "4:3", "35%" */

/* ---- options.c: Options > More... (Display, Audio, Gameplay, Input, Controller, Other) ------ */

void options_more_button(WMtWindow *dialog);   /* volume.c: Oni's Options page gets More... */
int  options_more_command(WMtWindow *dialog, u32 id, u32 notify);   /* 1: it was More... (Arklite's Options ran) */
void volume_dialog_rows(WMtWindow *dialog);      /* volume.c: Music and Voice under Sound */
void volume_dialog_refresh(WMtWindow *dialog);   /* volume.c: the three sliders show the values in use */
int  options_capturing(void);              /* the key table waits for a key: lists get no keys */
int  options_slider(WMtWindow *w);         /* one of the dialog's sliders (volume.c: a click on the track jumps there) */

/* ---- keys.c: Arklite's keys (Arklite.ini [keys]) and Oni's (key_config.txt) ----------------- */

enum { AK_SCREENSHOT, AK_PHOTO, AK_CHAT, AK_CHAR_MENU, AK_READY, AK_VOTE_YES, AK_VOTE_NO, AK_MUSIC, AK_COUNT };
void keys_install(void);
u32  ak_vk(int k);                         /* its VK_ code, for GetAsyncKeyState */
u8   ak_key(int k);                        /* its Oni key code */
u8   ak_default(int k);
const char *ak_label(int k);               /* "Photo mode" */
const char *ak_text(int k);                /* its key, for hints: "F4" */
int  ak_is_wm_key(int k, u32 wp);          /* WM_KEYDOWN's wParam is that key */
void ak_set(const u8 *keys);               /* AK_COUNT key codes: in use and saved */
u8   key_code(const char *name);           /* Oni's key name -> key code (0: none) */
void key_label(u8 code, char *out);        /* what the player reads ("Left Shift"), 32 bytes */
u32  key_vk(u8 code);                      /* key code -> VK_ code (0: none) */
u8   key_from_vk(u32 vk);                  /* VK_ code -> key code (0: none) */
int  oni_actions(void);                    /* the table's Oni actions */
const char *oni_action_label(int i);
int  oni_bindings_load(u8 (*keys)[2]);     /* from key_config.txt; 0 if there's none */
int  oni_bindings_save(const u8 (*keys)[2]);   /* key_config.txt written and Oni bound again */
void oni_bindings_defaults(u8 (*keys)[2]); /* Oni's own defaults */
int  oni_action_down(u32 action);          /* a key bound to that action (Oni's description) is down */
#define ONI_ACTION_PAUSESCREEN 0x52de0c

/* Settings the Options dialog edits elsewhere: in use at once, saved when save is set */
int  volume_get(int c);                    /* 0 sound, 1 music, 2 voice: 0..100 */
void volume_set(int c, int v, int save);
/* Player 2's controller: its buttons and triggers (PAD_*), each mapped to an action bit (27 jump ...
 * 40 fire3; 0 none); the sticks always move and aim */
enum { PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_LT, PAD_RT, PAD_L3, PAD_R3, PAD_BACK, PAD_START,
       PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_INPUTS };
typedef struct {
	int pad, aim, invert;        /* XInput 0-3, aim speed 1-20, Y inverted */
	int vertical, dead_zone;     /* vertical aim in percent of the horizontal (10-100), dead zone percent (5-50) */
	int fine_aim, southpaw;      /* squared stick curve; move with the right stick, aim with the left */
	u8 map[PAD_INPUTS];
} PadSettings;
void players_pad_get(PadSettings *p);
void players_pad_set(const PadSettings *p, int save);
void players_pad_defaults(PadSettings *p);
int  players_pad_inputs(int pad);          /* buttons down (bit PAD_*), -1: not connected */
void lagometer_set(int on, int save);
int  invis_original_self(void);            /* [multiplayer] original_cloak_shader */
void invis_set_original_self(int on, int save);
enum { SHOT_JPEG, SHOT_PNG, SHOT_BMP };
void screenshot_format_get(int *format, int *quality);   /* quality 1..10 (JPEG) */
void screenshot_format_set(int format, int quality, int save);
int   pause_music_mode(void);
u32   pause_background_alpha(void);   /* 0..255 */
float hud_scale(void);                /* 1.0 = original size */
float hud_center(void);               /* HUD Centering: 0 = rings in the corners, 1 = side by side in the middle */
int   hud_center_43(void);            /* HUD Centering is 4:3 (the default): the rings where a 4:3 screen has them */
int   show_fps(void);                 /* the FPS counter is on */

/* ---- hud_scale.c -------------------------------------------------------------------------- */

void hud_scale_install(void);
/* mp_hud.c owns the text sprite call (0x42deae) and the timer call (0x50061f) and hands the HUD's
 * own text to these, which scale it with the rest of the HUD */
u32  ONI_FC hud_text_sprite(const float *points, const void *uvs);   /* for 0x41a5e0 */
void ONI_FC hud_timer_display(void *center);                         /* for 0x4fd500 */
/* How far HUD Centering moves a block toward the middle: the block reaches extent px in from its
 * screen edge (left side, or the right), and at 100% stops halfGap px short of the middle.
 * Positive moves right (left side), negative left. */
int  hud_center_shift(int width, int left, int extent, int halfGap);
/* How far HUD Centering moves the left (or right) ring, in px; negative to the left */
int  hud_ring_shift(int left);
/* The HUD Centering slider's step (step percent each) nearest to 4:3 at this resolution */
int  hud_center_43_step(int step);

/* ---- hud_smooth.c ------------------------------------------------------------------------- */

void hud_smooth_frame(void);                   /* before the HUD draws at a scale other than 1 */
u8  *hud_smooth_swap(float scale, u32 *saved); /* the draw's texture, now our resampled copy, or 0 */
enum { SMOOTH_LANCZOS, SMOOTH_AREA, SMOOTH_REDRAW, SMOOTH_PICTURE };   /* the copies' filters (hud_smooth.c) */
void smooth_picture_tile(u8 *picture, u8 *tile);   /* a background picture (TXMB) draws this tile (menu_scale.c) */
void smooth_picture(u8 *picture);                  /* ... and every tile of this one (the splash) */
u8  *smooth_swap(float scale, int filter, u32 *saved);   /* the same with a filter: SMOOTH_* (menu_scale.c) */
void hud_smooth_restore(u8 *texture, u32 saved);
int  smooth_gl_ready(void);                     /* the GL functions smooth_bind uses are loaded */
void smooth_bind(u32 name);                    /* on texture unit 0, as Oni's driver binds; it binds again after */
void smooth_store_default(void);               /* GL's pixel store at its defaults (Oni leaves its own set)... */
void smooth_store_restore(void);               /* ...and back */

/* ---- menu_text.c -------------------------------------------------------------------------- */

void menu_text_install(void);
void menu_text_begin(float scale, float cx, float cy);   /* around a menu frame drawn at a scale */
void menu_text_end(void);
void menu_text_begin_plain(float cx, float cy);   /* around a menu frame drawn at 100%: plain Tahoma only */
int  menu_text_label_widths(u8 *out);    /* 100%'s plain face (the version label's at 125%): advances of ' '..'~' */
int  menu_text_label_on(void);           /* menu_text.c draws (else Oni's own glyphs show) */
float menu_scale_now(void);              /* menu_scale.c: the menus' scale as last drawn (1: 100%) */
typedef u32 (ONI_FC *MenuPrimFn)(const float *, const void *);
int  menu_text_draw(MenuPrimFn sprite, const float *points, const float *uvs, float scale, float cx, float cy);

/* ---- random_class.c----------------------------------------------------------------------- */

void random_class_install(void);
void geom_lists_install(void);         /* geom_lists.c: room for every see-through and transparent quad in view */

/* ---- particle_table.c --------------------------------------------------------------------- */

void particle_table_install(void);

/* ---- texture_clamp.c ---------------------------------------------------------------------- */

void texture_clamp_install(void);

/* ---- char_limit.c ------------------------------------------------------------------------- */

void char_limit_install(void);
u32  char_limit_gs_offset(u32 offset);   /* a stock game state offset, where it is now */
void char_limit_level_begin(void);       /* the shadow sweep's log counts start over */

/* ---- lockstep.c -------------------------------------------------------------------------- */

void lockstep_install(void);   /* ARKLITE_RECORD / ARKLITE_REPLAY: input record and replay */
void lockstep_exit(void);      /* finish the recording or the replay report */

/* Arklite's own game state: variables the game's ticks change and depend on (a tick's RNG, the
 * players' score and respawns, item respawns). They go in their own section, .tstate, which is
 * all of Arklite that rollback.c snapshots and puts back; everything else Arklite keeps (the
 * network, the log, menus, recordings) must never be rewound. */
#define TICK_STATE __attribute__((section(".tstate")))

/* ---- rollback.c ------------------------------------------------------------------------ */
void rollback_install(void);     /* ARKLITE_MEMSURVEY: which memory the game's ticks write */
void rollback_frame(void);       /* lockstep.c: at every frame's update */
void rollback_tick_begin(void);  /* lockstep.c: around every tick */
void rollback_tick_end(void);
/* ARKLITE_ROLLBACK_TEST: runs the tick (body(action)) itself, twice from the same memory, and
 * returns 1, or 0 when the caller runs it */
int  rollback_test_tick(void *action, void (*body)(void *));
int  rollback_net_begin(void);            /* net.c: snapshots from the next tick on */
void rollback_free_space(u32 *total_mb, u32 *largest_mb);   /* Oni's free address space, in MB */
void rollback_net_end(void);
void rollback_phase_text(char *out, u32 size);   /* a tick's parts' average time since the last call (net.c's 30 s line) */
void rollback_gap_allow(void);            /* net.c hooked the frame's camera call after the tick loop... */
void rollback_update_end(void);           /* ...which calls this: protection kept between ticks ends */
void rollback_gap_hold(int on);           /* a re-run's last tick keeps the protection for the frame's own ticks */
void rollback_gap_close(void);            /* net_update's end: a protection still kept is opened */
int  rollback_restore_tick(u32 tick);     /* back to the start of tick: 1, or 0 if not kept */
void rollback_impulses(int on);           /* one-shot sounds off while ticks run again */
u32  rollback_ambients_stopped(void);     /* ambient sounds stopped because their ticks were taken back */
u32  rollback_known_pages(void);
const char *rollback_check_path(void);   /* this run's Arklite-rollbackcheck file, "" if none */
int  rollback_check_begin(void);          /* after a rollback's re-run: keep its result */
int  rollback_check_end(const char *what); /* after the same ticks ran again: 1 same, 0 game state differs */
void rollback_check_stats(u32 *checks, u32 *bad);
void rollback_keep(const void *p, u32 n); /* memory a rewind never puts back (HUD textures) */
#define ROLLBACK_KEPT_TICKS 12            /* RB_SLOTS: how far back the game can go */
/* Checkpoints (/callvote resync, net.c "Resync"): a tick's snapshot kept longer than the ring */
#define ROLLBACK_CHECKPOINTS 6
int  rollback_checkpoint_take(u32 tick, u32 keep_below);   /* the ring's snapshot of tick kept as a checkpoint (none
                                            * older than keep_below replaced): 1, 0 not kept or no room */
int  rollback_checkpoint_has(u32 tick);
u32  rollback_checkpoint_newest(u32 tick);   /* the newest checkpoint <= tick, 0xffffffff none */
u32  rollback_checkpoints_drop_after(u32 tick);   /* checkpoints of ticks after tick dropped (a rollback went back before them): how many */
int  rollback_tick_kept(u32 tick);           /* rollback_restore_tick(tick) would work */
int  rollback_checkpoint_restore(u32 tick); /* back to the start of tick from its checkpoint (later ones dropped): 1, 0 none */
void rollback_checkpoints_drop(void);
#define NET_UPDATE_MAX      ROLLBACK_KEPT_TICKS   /* ticks in one update at most (a rollback's re-run: net.c update_cap) */
/* level0 patches (level0_patch.c): a level0 file as zstd frames against one the other PC has */
int  l0p_make(const char *base, u32 base_hash, const char *target, u32 target_hash, const char *out, const char **why);
int  l0p_check(const char *patch, u32 base_size, u32 base_hash, u32 size, u32 hash);
int  l0p_apply(const char *patch, const char *base, u32 base_hash, const char *out, int (*progress)(u32, u32), const char **why);
void lockstep_get_seeds(u32 *game, u32 *tick_local);   /* the game RNG and the tick-local stream */
/* The running tick's draws from the tick-local stream, by the particle class whose code drew (lockstep.c "Who
 * drew"): net.c's tick ring keeps one a tick for the desync dump */
#define DRAW_CLASSES 14
typedef struct {
	u32 total, other, more;   /* all draws; those outside any particle class's code; those of classes past the list */
	struct { u16 cls, n; } by[DRAW_CLASSES];   /* class number and its draws, in the order of the first draw; n 0: unused */
} TickDraws;
void lockstep_get_draws(TickDraws *out);
const char *lockstep_particle_class_name(u32 index);   /* 0: no such class */
void memory_log(const char *when);   /* rollback.c: a "memory:" line with Oni's address space and what's free of it */
void lockstep_set_seeds(u32 game, u32 tick_local);
void lockstep_level_begin(void);   /* players.c, as every level begins: the path search's neighbour order to 0 */
int  lockstep_replay_spawn_seed(u32 *seed);   /* replaying: the recording's spawn seed (1), else 0 */
void lockstep_fpu_watch(u32 cw);        /* net.c: the session's x87 control word, logged if a tick starts with another (0: off); MXCSR too */
u32  lockstep_fpu_fingerprint(void);    /* this PC's x87 results under the control word now, hashed (equal on every PC of a session) */
u32  lockstep_mxcsr(void);              /* SSE's control register (0 without SSE) */
int lockstep_impulses_mute(int muted);    /* rollback re-runs ticks: only new one-shot sounds play (1), else off (0) */
void lockstep_sounds_quiet(int on);       /* a resync's re-run of old ticks: no one-shot sound plays at all */
/* net.c's recording of a networked game (same format, player 2's record per tick) */
int  lockstep_net_record_begin(u32 level, const char *path);
void lockstep_net_record_frame(u32 n, const u32 (*p1)[12], const u32 (*p2)[12]);
void lockstep_net_record_frame_end(void);
void lockstep_net_record_end(const char *why);

/* ---- net.c ------------------------------------------------------------------------------- */

void net_install(void);        /* ARKLITE_HOST / ARKLITE_JOIN: two PCs in lockstep over UDP */
void net_exit(void);
void net_window_closing(void);  /* chat.c: Oni's window got WM_ENDSESSION (Windows logs off): the goodbye now */
void net_main_menu(void);      /* the main menu opened: the network game this PC was in is over */
void net_join_trouble_frame(void);   /* after each frame's update: a notice due while joining? (live_menu.c) */
void net_join_notice_run(void);      /* the notice, modal; then the Join page if its button was pressed */
void net_join_notice_skip(void);     /* it couldn't run this frame (a menu up): asked again */
int  net_active(void);
void net_aim_tick(int slot, const u8 *chr, u32 *rec);   /* in the tick: the aim slot's record applies (net.c) */
int  net_synced(void);   /* in a session every PC runs the same (warm-up or match): multiplayer rules, players or not */
/* Custom Game picks what the next level is: alone, hosting, or joining */
#define NET_DEFAULT_PORT    27777
#define NET_SERVER_NAME_MAX 48
void net_menu_local(void);     /* Play (a mode set at startup stays) */
/* time_limit in minutes, score_limit in points (below 0: reached going down); 0: none */
void net_menu_host(u32 port, const char *name, u32 max_players, u32 time_limit, int score_limit, u32 char_rules);
/* The host's mutators (the Host page's Mutators; protocol 21: LOBBY carries them). The first three
 * let players pick characters that are otherwise left out; Daodan gives every character Konoko's
 * overhealing power (Muro's glow on men is only its look). */
#define NET_CHARS_MUTANT_MURO 1   /* mutantmuro */
#define NET_CHARS_SHINATAMA   2   /* SH_generic, SH_dream_lab and Hasegawa (Shinzom_generic) */
#define NET_CHARS_MINI_STRIKER 4  /* striker_dream_lab, the half-size striker */
#define NET_CHARS_ALL         7
#define NET_MUT_DAODAN        8   /* every class Konoko's superHypo 1, superShield 0 (mp_rules.c) */
#define NET_MUT_NO_WEAPONS    16  /* no weapons in the map, none at the spawns (mutators.c) */
#define NET_MUT_FAST_SCREAMER 32  /* the Screaming Cell flies twice as fast */
#define NET_MUT_FAST_PLASMA   64  /* the Plasma Rifle fires twice as fast */
#define NET_MUT_BOMBS         128 /* everyone dies as the Mad Bomber: a blast 3 s later */
#define NET_MUT_FAST_BALL     256 /* the Super Ball Gun's ball flies twice as fast */
#define NET_MUT_JAMMING       512 /* each shot may jam the gun: drops and a reload fix it (mutators.c) */
#define NET_MUT_ONE_MOVESET   1024 /* a match: everyone plays a random character with the one moveset it picks (players.c, char_menu.c) */
#define NET_MUT_SHORT_GRABS   2048 /* throws grab from 25% less far (mutators.c) */
#define NET_MUT_ONE_CHARACTER 4096 /* a match: everyone plays one character the match picks, any of its variations;
                                      it cancels One Moveset (net_mutators_cancelled; players.c, char_menu.c) */
#define NET_MUT_MOD(i)        (0x10000u << (i))
#define NET_MUT_MODS          0xffff0000u
#define NET_MUTATORS_ALL      (8191 | NET_MUT_MODS)
int  net_mutator(u32 bit);             /* the game has that mutator (never when not networked) */
u32  net_mutators_cancelled(u32 rules); /* the mutators of rules that another one of them turns off (One Character: One Moveset) */
u32  net_char_rules(void);             /* NET_CHARS_*: the game's (every one when not networked) */
u32  net_protocol(void);              /* this Arklite's network protocol (net.c PROTO) */
int  net_mutator_daodan(void);         /* the game has the Daodan mutator (never when not networked) */
/* the mutators Arklite.ini saved: [host] mutant_muro, shinatama_hasegawa, mini_striker, daodan,
 * no_weapons, fast_screamer, fast_plasma, bombs, fast_ball, jamming_guns, one_moveset, short_grabs,
 * one_character */
u32  net_host_char_rules_saved(void);
#define NET_PLAYERS_MAX     8      /* the Host dialog's Max players: 2 to this (a dedicated server's too); 8
                                      since roadmap step 1 (user, 2026-11-30: "Raise it once and for all"; the
                                      netcode's places since B, 2026-11-29; Windows' 2 GB edge: Oni-4GB.exe) */
#define NET_PLAYER_SLOTS    9      /* the players' places: slot 0 is the host's (a dedicated server's own,
                                      always watching), so a dedicated server still takes 8 players */
#define NET_WATCHERS_MAX    3      /* spectators' places past them (the Join page's Spectate, a joiner's
                                      /spectate): never in the session's players, so no one waits for them */
#define NET_SLOTS           (NET_PLAYER_SLOTS + NET_WATCHERS_MAX)   /* the netcode's places (32 at most: u32
                                      masks; the players' places a u16 in the history and recordings) */
#define NET_PING_PASS_MS    150    /* a round trip to the host past this is slow (user, 2026-12-04): the F1 screen shows
                                      it in yellow; a slow player's own controls lag, not the others' (net.c "A slow
                                      player pays") */
#define NET_TIME_LIMIT_MAX  999
#define NET_SCORE_LIMIT_MAX 999
#define NET_MOTD_MAX        (CHAT_MAX - 13)  /* the message of the day (Arklite.ini [host] motd): a chat line after "Server MOTD: " */
void net_menu_join(const char *address);   /* host[:port] */
void net_menu_join_as(const char *address, int watch);   /* watch: the Join page's Spectate */
const char *net_spectate_move(int on);   /* a joiner's /spectate (1), /join (0): the line to show; 0 on the host */
int  net_queue_place(int who);            /* place who's place in the queue to play, from 1; 0: not in it */
/* A dedicated server (server.c): hosting, with this PC's own player always watching and never
 * counted as one of the players; no drawing, no sound, a console for the admin */
void net_menu_dedicated(u32 port, const char *name, u32 max_players, u32 time_limit, int score_limit, u32 char_rules);
int  net_dedicated(void);      /* this PC runs a dedicated server, or (joiner) plays on one */
int  net_dedicated_host(void); /* this PC runs a dedicated server */
/* What a player with no mods downloads to join this PC's game the first time (the Host dialog):
 * the map, a custom level's folder (dir ends with '\\'; 0: an original level, nothing), 0 when it
 * can't be sent; level0, measured on a thread: 1 known, 0 still measuring, -1 unknown */
int  net_join_map_bytes(const char *dir, u32 *bytes);
int  net_join_level0_bytes(u32 *bytes);
/* The dedicated server's console commands (server.c reads them, net.c does them); each returns a
 * line for the console */
typedef struct {
	int used, slot, playing, watching, joining, gone, ping, score, admin;
	char name[24], addr[32];
} NetPlayerRow;
int  net_server_players(NetPlayerRow *rows, int max);   /* the joiners, in slot order */
int  net_server_say(const char *text);                  /* a server line to every player; 0 if nobody's there */
int  net_server_find(const char *who);                  /* a slot by number (2..) or name; -1 none, -2 more than one */
const char *net_server_admin(int slot, int on);          /* admin <player> / unadmin <player>: the F1 screen's Admin page for that player */
const char *net_server_kick(int slot, u32 minutes, const char *reason);   /* minutes 0: until the server closes */
u32  net_server_port(void);                              /* the game's UDP port (the Linux console: TCP) */
const char *net_server_unban(const char *who);          /* number from bans, name, IP, "all", or "" (only one out) */
const char *net_server_bans(char *out, u32 size);
const char *net_server_start(void);                     /* the match now (from the warm-up) */
const char *net_server_warmup(void);                    /* back to a warm-up now (from a match) */
const char *net_server_status(char *out, u32 size);
void net_server_set_limits(int minutes, int score, int have_minutes, int have_score);
void net_server_set_name(const char *name);
void net_server_set_max_players(u32 n);
void net_server_quit(void);                             /* goodbye to everyone, then Oni closes */
void net_host_char_rules_save(u32 rules);               /* the mutators into Arklite.ini [host] (net_host_char_rules_saved reads them) */
/* The host's multiplayer maps for the Call Vote page (net.c "Map list for votes"): the count, -1 while they're
 * coming; asked every frame the page shows. refresh: a new F1 screen (the list asked for again) */
int  net_vote_maps(const NetMapEntry **maps);
void net_vote_maps_refresh(void);
/* server.c */
void server_install(void);                 /* the main loop's draw block (skipped while a dedicated server runs) */
void server_start(void);                   /* net.c: a dedicated server begins: console, no window, no sound */
int  server_running(void);
void server_print(const char *f, ...);     /* a line on the console (and in the log) */
void server_chat_line(const char *line);   /* chat.c: what the chat shows reaches the console too */
/* Joining without the host's map: downloads its CustomLevels\<folder> from the host (after
 * net_menu_join, from the menu, in the loading popup); 1 when it's here. Else why not: */
int  net_map_fetch(char *folder, u32 size, u32 level);   /* folder: the host's map, changed when it's on another now */
int  net_join_fetch_host_map(char *folder, u32 size);    /* ARKLITE_JOIN + a missing ARKLITE_AUTOSTART map: the host's */
const char *net_map_fetch_error(void);
void net_load_file(const char *ref, u32 count);   /* custom_game.c open hook: the loading popup's file line and bar */
void net_join_level0(const u32 *l0);   /* Join's Play, after net_menu_join: the host's level0 from the first load when it's here */
/* What a server says about itself, for the Join list */
#define NET_INFO_MODS       48            /* mods a server's answer names (it says how many it has) */
#define NET_INFO_MEASURING  0xfffffffeu   /* l0_bytes: the host is still measuring it */
#define NET_INFO_UNKNOWN    0xffffffffu
typedef struct {
	u32 token, ping_ms;        /* NET_PING_UNKNOWN: the answer didn't echo its time (an older Arklite's, another protocol) */
	int same_version;          /* it runs this Arklite's protocol (else nothing below is known, but what the server list says) */
	u32 proto;                 /* its protocol (net.c PROTO) */
	char version[16];          /* its Arklite version, from its answer (protocol 32 on) or the server list ("0.7.0"; "": not known) */
	u32 level, players, max_players, spectators, max_spectators, in_match, server_id;
	u32 from_addr;             /* where the reply came from (network order) */
	u16 from_port;
	char name[NET_SERVER_NAME_MAX], folder[64], map[48];
	/* from the server itself (not the helper's list): what joining it downloads, its mods */
	int has_download;
	u32 l0[2], l0_bytes, map_hash, map_bytes, map_ok, nmods;
	u32 mods[NET_INFO_MODS][2];   /* package number, bytes */
	/* from the server itself too (protocol 25's longer answer): the Join page's Contents and Players */
	int has_contents;
	u32 rules;                 /* NET_CHARS_* and NET_MUT_*: its mutators */
	u32 nnames, watching;      /* the players' names in the level, and a bit per name for a spectator */
	char names[NET_SLOTS][24]; /* MP_NAME_MAX */
	/* ...and the Status tab (protocol 25's longest answer) */
	int has_status;
	char admin[24];            /* the hosting PC's player name */
	u32 type;                  /* NET_TYPE_* */
	u32 uptime_s, time_limit, dedicated;
	int score_limit, time_left_s;   /* time_left_s -1: no match on or no time limit */
	int scores[NET_SLOTS], pings[NET_SLOTS];   /* by names[]; ping -1: not known */
} NetServerInfo;
#define NET_PING_UNKNOWN 0xffffffffu
enum { NET_TYPE_DEATHMATCH };
/* What this PC downloads to join that server: *bytes and how it's known */
enum { NETDL_EXACT, NETDL_ABOUT, NETDL_MEASURING, NETDL_UNKNOWN, NETDL_IMPOSSIBLE };
int  net_join_download(const NetServerInfo *s, u32 *bytes);
void net_join_download_forget(void);   /* the Join page opened: maps on disk are hashed again */
/* host[:port] looked up on a thread, one at a time: start (0 if one is still going), then poll
 * every frame: -1 not yet, 0 not found, 1 addr/port (network order) */
int  net_resolve_start(const char *address);
int  net_resolve_poll(u32 *addr, u16 *port);
void net_query_send(u32 token, u32 addr, u16 port);
void net_query_broadcast(u32 token);   /* this PC and the local network */
int  net_query_poll(NetServerInfo *out);   /* 1: a reply came, in *out */
/* This game's info for the F1 screen's Server Info (net.c "Server info in a game"): 1 known, *since_ms how old
 * (the host's: 0); a joiner asks the host every second while it's asked every frame */
int  net_game_info(NetServerInfo *out, u32 *since_ms);
#define NET_CHAR_IMAGE_SIZE (0x16a0 + 0x2838)   /* a character and its active data */
int  net_char_image(u32 index, u8 *img);   /* the character's state without drawing's fields; 0 if not in use */
u32  net_update(u32 count, void *actions, u32 *ticks_run);   /* the game update while it's on */
void net_tick_done(void);      /* after every tick */
#define NET_READY_MIN_PLAYERS 2   /* fewer players: no F3, "The match will begin when more players join." (net.c ready_frame) */
enum { NETHUD_OFF, NETHUD_LOBBY, NETHUD_STARTING, NETHUD_MATCH };
typedef struct {
	int state;                 /* NETHUD_* */
	int local_player;          /* this PC's player: 0 the host (Konoko), 1.. the joiners, in joining order */
	int local_char;            /* players_char() of this PC's character (a joiner's lobby: 1) */
	int joiner;                /* this PC joined (else it hosts) */
	int ready, connected;      /* this PC pressed F3; the host is / is heard */
	int warmup;                /* the synced session is the warm-up, not the match */
	int match_on;              /* lobby: a match is on without this PC, it plays from the next one */
	u32 players, ready_count, needed;
	int players_known;         /* players is the host's count (a joiner: heard since this level began) */
	int countdown_ms;          /* -1: none */
	u32 problem;               /* NETBAD_*: what keeps the joiner out (joiner: of the host's game; host: a joiner) */
	int desynced;              /* a state hash differed in this match */
	u32 oos;                   /* joiner: players the host says are out of sync with it (bit per place; this PC's own left out) */
	u32 present;               /* the players in this lobby or match, a bit per player (gone ones not) */
	u32 gone, left;            /* match: players who stopped answering, and of them those who left (they stand) */
	u32 spectators;            /* the spectators' places taken (bits PLS..: net.c "Spectators"), this PC's own included */
	int silent_ms, silent_who; /* match: nothing from that player's PC for this long (0: under 1.5 s) */
	int lost;                  /* joiner's match: 1 the host stopped answering, 2 it left */
	u32 time_limit;            /* the match's limits (the host's): minutes, 0 none */
	int score_limit;           /* 0: none; below 0: reached going down */
	int ping_ms[NET_SLOTS];   /* each player's last round trip to the host (the host's row: a joiner's own), -1: not known */
	int over;                  /* match: a limit was reached, the game stands until everyone pressed fire */
	int over_ready;            /* this PC's player pressed fire */
	u32 over_players, over_ready_count;
	int over_left_ms;          /* until everyone goes back to the lobby anyway */
	int over_guard_ms;         /* fire does nothing yet (net.c END_GUARD_MS): the result is read first */
	int joining;               /* joiner: 1 catching up with the session in progress, 2 in sync, not in the game yet */
	int joining_pct;           /* joining 1: how far (0..100) */
	int fight_ms;              /* match (not warm-up) just began on this PC, or a resync: "FIGHT!" this much longer */
	int rewound_secs;          /* with fight_ms, after a resync: "Rewound N seconds..." under it (0: none) */
	char punch_me[32];         /* joiner, the host silent: this PC's internet address, for the host's /punch ("" none) */
	char slot_note[96];        /* problem NETBAD_SLOT: what happens about the level slot (net.c "Level slots") */
} NetHud;
/* What differs between the two PCs, so the host doesn't let the joiner in */
enum {
	NETBAD_PROTO = 1, NETBAD_DLL = 2, NETBAD_DAODAN = 4, NETBAD_DAODAN_INI = 8, NETBAD_LEVEL0 = 16,
	NETBAD_MAP = 32, NETBAD_PLAYERS = 64, NETBAD_FULL = 128, NETBAD_KICKED = 256, NETBAD_SPECTATE = 512,
	NETBAD_SLOT = 1024,   /* the host's level slot isn't this PC's: they agree on one (net.c "Level slots") */
	NETBAD_MODS = 2048,
};
#define NETBAD_LAST NETBAD_MODS
const char *net_kick_note(void);   /* joiner: why the server removed this PC, and for how long ("" none) */
/* Votes (net.c "Votes"): /callvote map <name>, /callvote kick <player> [reason], /callvote restart, resync, scorelimit
 * <points>, timelimit <minutes>; the host runs them. A
 * vote lasts NET_VOTE_SECONDS; it passes when more than half of the players answered Yes, and its
 * command follows 3 s later. Only players vote, never spectators. */
#define NET_VOTE_SECONDS 30
enum { NET_VOTE_NONE, NET_VOTE_OPEN, NET_VOTE_PASSED, NET_VOTE_FAILED };
enum { NET_VOTE_MAP = 1, NET_VOTE_KICK, NET_VOTE_RESTART, NET_VOTE_RESYNC, NET_VOTE_SCORE, NET_VOTE_TIME };
typedef struct {
	int state, kind;           /* NET_VOTE_* (NONE: nothing to show) */
	int yes, no, voters;       /* voters: the players who may vote now */
	int ms_left;               /* open: until it ends */
	int mine;                  /* this PC's player's answer: 0 none, 1 yes, 2 no */
	int may;                   /* this PC's player may vote */
	char caller[24];           /* MP_NAME_MAX */
	char subject[64];          /* the map's name, the player's, or the new limit (a number) */
	char reason[64];           /* kick: why ("" none) */
} NetVote;
int  net_vote(NetVote *v);                 /* 1: a vote to show (open, or its result for a moment) */
/* its three rows (the F1 screen's and the HUD's): "Vote now:" / "Vote passed" / "Vote failed", what it's about, the count
 * ("" once it ended); size >= 256 (row2 is written unbounded: a map's two names) */
void net_vote_rows(const NetVote *v, char *row1, char *row2, char *row3, u32 size);
const char *net_vote_call(const char *args);   /* "map <name>" / "kick <player> [reason]": 0 asked, else why not */
const char *net_vote_cast(int yes);        /* 0: answered, else why not */
u32  net_player_id(int slot);              /* the player's number (/players): by internet address, from 1; 0 none */
const char *net_server_map(const char *what);   /* the console's map <name>: changes it now */
void net_hud(NetHud *h);
void net_fly_move(float *pos, float *vel, float dt);   /* pos moves by vel * dt, stopped and slid along the level's walls */
int  net_watching(void);         /* this PC's player watches: the player it shows, -2 free flight; -1 not watching */
u8  *net_view_character(void);  /* the character this PC's screen shows: its player's, or the watched one */
u8  *net_swapped_konoko(void);   /* Konoko while the joiner's display runs with player 2 in gs+0xac, else 0 */
const char *net_problem_text(u32 bit);   /* what one NETBAD_* bit names */

/* ---- upnp.c ------------------------------------------------------------------------------ */

void upnp_start(u16 port);              /* host: ask the router to forward UDP port here (its own thread; [net] upnp=0: off) */
void upnp_stop(void);                   /* the forwarding taken back (waits up to 2 s for the router) */
const char *upnp_take_message(void);    /* the outcome, once, for the host's chat; 0: nothing new */

/* ---- stun.c ------------------------------------------------------------------------------ */

void stun_reset(u32 sock);              /* a new socket (or a reused handle): ask about it again at once */
void stun_frame(u32 sock, u32 now);     /* each frame the socket is open: asks every 25 s ([net] stun, stun2) */
int  stun_packet(const u8 *p, u32 n, const void *from);   /* 1: a STUN server's answer, taken */
int  stun_text(u32 sock, char *out);    /* that socket's internet address "a.b.c.d:port" (0, "": not known) */
int  stun_take_change(u32 sock);        /* 1 once after that socket's became known or changed */
int  stun_mapping(u32 sock, u32 *addr, u16 *port);   /* sock's address as the STUN server saw it (network order); 0: not known */

/* Hole punching (net.c): /ip and /punch */
int  net_my_address(char *out);         /* this PC's game (or Join list) socket's internet address; 0 if not known */
/* helper.c: the server list and introductions ([net] helper) */
void helper_set_proto(u16 proto);
void helper_version(char *out, u32 size);    /* this Arklite's version as the server list carries it ("0.7.0") */
int  helper_version_is_mine(const char *v);
int  helper_on(void);                  /* [net] helper names one */
void helper_frame(u32 sock, u32 now);   /* each frame the socket is open: its key */
int  helper_packet(u32 sock, const u8 *p, u32 n, const void *from);   /* 1: the helper's, taken */
int  helper_beat_due(u32 sock, u32 now);   /* host: then helper_beat */
void helper_beat(u32 sock, const NetServerInfo *game);
int  helper_take_news(void);           /* host: 1 listed, 0 refused, 2 silent, 3 hidden; -1 nothing new */
int  helper_take_intro(u32 *addr, u16 *port, int *spray);   /* host: a player to knock toward (spray: guess its port too) */
void helper_list(u32 sock);            /* the Join list: ask for the list from the first page */
int  helper_list_next(NetServerInfo *out);   /* a game on it (from_addr/from_port its address) */
void helper_intro(u32 sock, u32 addr, u16 port);   /* introduce this socket to that host */
int  helper_intro_ack(u32 sock, u32 *asked_addr, u16 *asked_port, int *known, u32 *addr, u16 *port);
void helper_closed(u32 sock);
void helper_probe_frame(u32 now, int on);   /* host with its remote PCs at one address: probes to the master server, a witness */
int  helper_probe_usual(u32 now);           /* ...the usual round trip to it (ms), -1 not known */
int  helper_probe_late(u32 from, u32 to, u32 now);   /* ...how late the probes sent from..to were (ms), -1 not known */
/* Strict NATs (helper.c): guessing the strict side's port, then the helper's relay */
enum { REACH_NONE, REACH_DIRECT, REACH_GUESS, REACH_RELAY, REACH_FAILED, REACH_OK };
void helper_reach(u32 sock, u32 addr, u16 port, u32 now);   /* joiner: this socket wants that host, unheard (each frame) */
int  helper_route_out(u32 sock, u32 *addr, u16 *port);      /* joiner: where packets for that host really go (1: rewritten) */
void helper_route_in(u32 sock, u32 *addr, u16 *port, int knock);   /* joiner: a host's route's source back to the host's */
int  helper_reach_state(u32 sock, u32 addr, u16 port, u32 now);    /* REACH_* */
u32  helper_relay_peer(u32 addr, u16 port, u16 *real_port); /* host: a relay address's player's own IP; 0: not one */
void net_knock(u32 sock, u32 addr, u16 port);              /* helper.c's port guessing: a small knock from that socket */
void net_relay_reused(u32 addr, u16 port);                 /* host: a relay port now carries another player */
void net_helper_reach(u32 addr, u16 port);                 /* the Join list's socket: helper_reach */
int  net_helper_reach_state(u32 addr, u16 port);           /* ...helper_reach_state */
void net_helper_list(void);            /* the Join list's socket: helper_list */
void net_helper_intro(u32 addr, u16 port);   /* ...helper_intro */
int  net_helper_intro_ack(u32 *asked_addr, u16 *asked_port, int *known, u32 *addr, u16 *port);   /* ...its answers */
const char *net_punch(const char *address);   /* host: knock toward that player for a minute; what to tell the user */

/* ---- mp_menu.c --------------------------------------------------------------------------- */

/* Custom Game's pages (Join, Host, Solo: the tabs on top of each), the Host settings */
enum { CG_PAGE_JOIN, CG_PAGE_HOST, CG_PAGE_SOLO, CG_PAGES };
#define MPMENU_TAB 0x100   /* mp_menu_join's answer when a tab was clicked: MPMENU_TAB + the page */
void mp_menu_install(void);   /* text fields: keys and caret */
/* The page tabs at the top of a Custom Game page (src: one of its buttons, for class and font),
 * page's checked; ui_page_tab: the page a click on control id asks for, -1 when id is no tab or
 * page's own (checked again) */
void ui_page_tabs(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *src, int page);
int  ui_page_tab(WMtWindow *dialog, u32 id, int page);
/* 1: Host (net.c is set up), 0: Cancel; map_dir: a custom level's folder (ends with '\\'), 0 for others */
/* Host Game: maps (the Map dropdown), start the one shown first; map_dir(i, out, size): a custom
 * level's folder, ending with '\\' (1), or 0 for an original level. The chosen map (| MPMENU_HOST_4GB: OK in
 * the 4GB popup, net.c not set up yet), -1: Cancel. */
/* This PC's installed AE mods (package numbers of 8000 and up): up to max {number, bytes}, the count
 * of all of them returned (scanned once) */
u32  ui_installed_mods(u32 (*out)[2], u32 max);
int  mp_menu_host(const char *const *maps, int nmaps, int start, int (*map_dir)(int, char *, u32));
#define MPMENU_HOST_4GB 0x40000000   /* mp_menu_host's answer | this: OK in the 4GB popup; mp_menu_host_4gb goes on */
int  mp_menu_host_4gb(const char *folder, u32 level);   /* 1: Oni-4GB.exe hosts; 0: this Oni hosts (net.c set up) */
/* 1: Join (net.c is set up), 0: Back, MPMENU_TAB + page: another page's tab; the host's map: its
 * CustomLevels folder ("" for a numbered level) and level */
int  mp_menu_join(char *folder, u32 folder_size, u32 *level);
void mp_menu_join_failed(const char *folder, const char *why);   /* the map download stopped: the Join list says why */
int  mp_menu_notice(int (*state)(const char **text, const char **button));   /* "Join Game" notice, one button: 1 pressed, 0 closed by state() */

/* Building dialogs from code, shared with custom_game.c's level list */
#define WMcClass_EditField 7
#define WMcClass_ListBox   8
#define WMcClass_Label     0x14
#define WMrWindow_SetEnabled ((u8 (ONI_FC *)(WMtWindow *, u32))0x475580)
#define WMrWindow_GetBytes   ((u8 *(ONI_FC *)(WMtWindow *, u32))0x474dc0)   /* the class's data (volume.c: GetData) */
/* List box (class 8, proc 0x46c720); style 0x80000 keeps copies of the strings, 0x10000 has a scroll bar */
#define LBcMessage_DeleteString 0x46   /* p2 index */
#define LBcMessage_GetNumLines  0x48
#define LBcMessage_GetSelection 0x49   /* index, or -1 */
#define LBcMessage_ReplaceString 0x4d  /* p1 text, p2 index */
#define LBcMessage_Reset        0x4e
#define LBcMessage_SetSelection 0x53   /* p1 notify, p2 index (-1: none); scrolls it into view */
#define LBcMessage_Scroll       0x58   /* p1 4 << 16, p2 first line */
#define LBcStyle_Strings        0x80000
#define LBcStyle_ScrollBar      0x10000
/* Edit field (class 7, proc 0x46b9c0); style 0x10000 takes only digits, '.' and '-' */
#define EFcMessage_GetText      0x40   /* p1 buffer, p2 size */
#define EFcMessage_SetMaxLength 0x41   /* p1 characters */
#define EFcMessage_SetText      0x42   /* p1 text */
#define EFcStyle_Numbers        0x10000
#define EFcNotify_Changed       0xa    /* sent with the field's id after every key that changed it */
/* A new window like src (class unless cls != 0, flags, style unless style != ~0, font), placed after
 * anchor in the drawing order (earlier children draw on top) */
WMtWindow *ui_add(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *src, u32 cls, u32 style,
                  const char *text, u32 id, int x, int y, int w, int h);
void ui_set_frame(WMtWindow *w, int x, int y, int width, int height);
void ui_list_set_frame(WMtWindow *w, int x, int y, int width, int height);   /* a listbox: its row count follows */
void ui_set_text(WMtWindow *w, const char *text);
void ui_popup_backing(WMtWindow *popup);   /* its dropped-down menu gets a solid backing */
void ui_set_text_fit(WMtWindow *w, const char *text);   /* cut with "..." to the window's width */
/* Tahoma Bold 10 (the menus' font): width in pixels, and src cut with "..." to fit width */
int  ui_text_width(const char *s);
void ui_fit(char *dst, unsigned size, const char *src, int width);
/* Tahoma 10 plain (not bold) for a window: its font info's style 0. ui_set_text_fit and ui_label
 * measure by the window's style. */
void ui_set_plain(WMtWindow *w);
int  ui_text_width_style(const char *s, int bold);
void ui_fit_style(char *dst, unsigned size, const char *src, int width, int bold);
int  ui_field_focused(void);           /* one of Arklite's menu text fields has the keyboard */
int  ui_field_type(u32 c);             /* a character typed beyond ASCII into it; 0: not taken */
/* A label (copy of font's font) with its text cut to w */
enum { UI_LEFT, UI_CENTER, UI_RIGHT };
#define UI_LABEL_STYLE 0x110000   /* the Options dialog's labels: vertically centered */
#define UI_ORANGE      0xffff7f00   /* the menus' text */
#define UI_BLUE        0xff689be4   /* the Options dialog's frame headers */
#define UI_GRAY        0xff808080   /* what can't be chosen (the Join list's other versions) */
#define UI_YELLOW      0xffffc857   /* warnings: done, but worth a look (red only for errors) */
#define LBcStyle_OwnerDraw 0x100000 /* the list asks its dialog to draw each row's text (msg 0x36) */
#define LBcMessage_DrawRow 0x36
int  ui_list_draw_row(u32 p2, u32 color);   /* from the dialog proc on msg 0x36: that row's text in color */
void ui_list_draw_text(u32 p2, int x, int width, const char *text, u32 color);   /* text at x in the row, cut to width */
WMtWindow *ui_label(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *font, const char *text, int x, int y, int w, int h, int align);
void *ui_frame_hook(void (*fn)(void));   /* called every frame while a dialog is up; returns the old one */
void ui_class_wrap(WMtWindow *w, void *fn, void **orig);   /* w's class proc wrapped by fn; *orig taken once, ever */
void ui_frame_hook_call(void *old);       /* from fn: the hook it replaced */
/* Text fields with Arklite's editing (selection, caret, keys): begin when the dialog is made
 * (Enter = default_id while no field is edited), frame from its frame hook, end when it closes */
void ui_fields_begin(WMtWindow *dialog, u32 default_id);
void ui_fields_frame(void);
void ui_fields_end(void);
/* A field for numbers like 1.250 (digits and one '.', at most max characters). Each key that
 * changes it sends its dialog Command id | EFcNotify_Changed << 16; Enter, Tab, Escape or a click
 * elsewhere send id | UI_NOTIFY_CONFIRMED << 16, for the dialog to write its value back tidy. */
#define UI_NOTIFY_CONFIRMED 0x100   /* Arklite's own; Oni's notify codes are small */
WMtWindow *ui_field_decimal(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *font, u32 id, int x, int y, int w,
                            u32 max, const char *text);
int  ui_parse_thousandths(const char *s, int *out);   /* "1.25" -> 1250; 0 if it isn't a number */
/* A field for whole numbers from lo to hi (a '-' may start it when lo < 0), at most max characters;
 * each key that changes it sends Command id | EFcNotify_Changed << 16, Enter puts it in range */
WMtWindow *ui_field_integer(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *font, u32 id, int x, int y, int w,
                            u32 max, const char *text, int lo, int hi);
/* A text field (at most max characters), and any field's text or whole number (0: not a number) */
WMtWindow *ui_field_text(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *font, u32 id, int x, int y, int w, u32 max,
                         const char *text);
void ui_field_get_text(WMtWindow *e, char *buf, u32 size);
void ui_field_set_text(WMtWindow *e, const char *text);   /* cut to the field's width */
int  ui_field_get_number(WMtWindow *e, int *out);
/* A box of the small buttons' art, w x h (both 6 + 4n), its title in Tahoma plain (the Join page's Refresh); the
 * dialog's small and box buttons forgotten when it closes */
WMtWindow *ui_box_button(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *src, const char *text, u32 id, int x, int y, int w, int h);
void ui_small_buttons_end(void);
/* Over a live dialog in a game (the F1 screen), tracked by live_menu.c: the OK/Cancel question (1 OK, 0 Cancel,
 * -1 not shown) and the Host page's Mutators popup over *rules (1: OK, *rules changed) */
int  mp_menu_confirm_live(const char *title, const char *text, const char *ok, const char *cancel);
int  mp_menu_mutators(u32 *rules);
int  mp_menu_mutators_count(u32 rules);
/* The F1 screen's Server Info: a list of the Join page's Status and Contents rows (one at a time), its rows
 * (made every frame; fresh: back to the top), its owner-drawn row (msg 0x36), and its end when the dialog closes */
WMtWindow *ui_info_list(WMtWindow *dialog, WMtWindow *anchor, WMtWindow *font, u32 id, int x, int y, int w, int h);
void ui_info_rows(const NetServerInfo *s, u32 since_ms, int fresh);
int  ui_info_draw_row(u32 p2);
void ui_info_list_end(void);

/* ---- mp_board.c -------------------------------------------------------------------------- */

void mp_board_install(void);   /* the F1 screen: Scoreboard tab, the match's goal on Objective */
void mp_board_goal(char *out, u32 minutes, int score);   /* that goal, one sentence (192 bytes) */

/* ---- mp_hud.c ---------------------------------------------------------------------------- */

void mp_hud_install(void);     /* lobby text ("Press F3 to be ready"), countdown and score on screen */
enum { MP_LEFT, MP_CENTER, MP_RIGHT };
void mp_hud_text(const char *s, int x, int y, int align, u32 color);   /* only while the HUD draws */
void mp_hud_text_plain(const char *s, int x, int y, int align, u32 color);   /* not bold */
u32  mp_hud_style(u32 style);   /* the HUD text style from here on (0 plain, the HUD's bold); returns the one before */
int  mp_hud_line_height(void);
int  mp_hud_px(int px);         /* px at the reference height (1050), at this screen's height */
void mp_hud_prepare(void);      /* hud_textures_prepare: the fonts' textures and this screen's fonts */
void mp_hud_ready_said(const char *name, int len);   /* chat.c: the server's "Name is ready", on screen a moment */

/* ---- big_font.c --------------------------------------------------------------------------- */

void  big_font_install(void);   /* from mp_hud_install */
void  big_font_prepare(void);   /* every font texture made (before rollback starts) */
int   big_clock_prepare(int screen_h);   /* the big clock's digits for this screen height; 0: none */
float big_clock_ink_per_em(void);      /* the digits' height over the font's em */
float big_clock_width(const char *s, float ink);   /* the clock's characters only, digits ink px tall */
float big_clock_cover(int c, float x, float y, float ink);   /* a clock character's coverage (c 0-9, 10 ':') at (x, y) of its box (music.c) */
void  big_clock_draw(const char *s, float cx, float cy, float ink, u32 rgb, u32 alpha);   /* centred */
/* The family to draw with: family itself, or a copy with Tahoma points (plain and bold),
 * big_points, vote_points, ready_points and minute_points (bold) appended where family lacks them, made from the system's Tahoma */
void *big_font_family(void *family, int points, int big_points, int vote_points, int ready_points, int minute_points,
                      int jam_points, int corner_points);
void *big_font_private(void *font);   /* a font's private data: big_font.c's own, or Oni's */
u16   big_font_unicode(int code);      /* a byte of Oni's text (its font's code page) as Unicode, 0: none */
int  mp_hud_text_width(const char *s, int n);   /* the first n characters (n < 0: all), trailing spaces included */
int  mp_hud_text_width_plain(const char *s, int n);   /* the same in mp_hud_text_plain's style */

/* ---- mp_names.c -------------------------------------------------------------------------- */

#define MP_NAME_MAX 24
void mp_names_install(void);   /* Arklite.ini [multiplayer] name, [players] p2_name */
const char *mp_name(int who);  /* 0: Konoko (the host), 1..: the other players */
const char *mp_name_local(void);          /* this PC's player's */
u32  mp_name_serial(void);                /* changes with this PC's name */
void mp_name_set(int who, const char *name);   /* net.c: another PC's player's ("" unknown) */
int  mp_name_known(int who);                    /* another PC's player has a name (not "Player N") */
int  mp_name_change(const char *name);    /* this PC's player's new name: saved and announced; 0 unchanged */
void net_name_changed(const char *before, const char *after);   /* net.c: "Before is now known as After" */
int  mp_name_editing(void);               /* typed in the F2 menu */
void mp_name_edit_begin(void);
void mp_name_edit_end(int keep);          /* keep: saved in Arklite.ini */
const char *mp_name_edit_text(void);      /* what's typed so far (the name when not editing) */
void mp_names_draw(int width, int height);   /* from the HUD: the name of the player faced */
void mp_names_say(int who, const char *text);   /* chat.c: a message over that player's head for a while */

/* ---- status_icon.c ------------------------------------------------------------------------ */

/* What a player is doing, as an animated icon over their head (network games) */
enum { STATUS_NONE, STATUS_CHAT, STATUS_COMMAND, STATUS_CHARACTER, STATUS_STATS, STATUS_AWAY, STATUS_MUSIC, STATUS_KINDS };
int  status_local(void);                  /* this PC's player's now (STATUS_*) */
void status_set(int who, int status);     /* net.c: a player's, as their PC said */
int  status_of(int who);                  /* STATUS_NONE once nothing was heard of it for a while */
void status_icons_prepare(void);          /* hud_textures_prepare: before rollback starts */
void status_icons_frame(void);            /* mp_names.c, each frame: icons come and go */
int  status_icon_shown(int who);
int  status_icon_draw(int who, int x, int bottom);   /* centred on x over bottom; returns its top */
int  status_art_rgba(u8 *t, u8 *rgba, int max_texels, int *w, int *h);   /* a TXMP's texels as RGBA (memory or GL) */

/* ---- mp_corner.c: the pictures of the HUD's top left corner (mp_hud.c draws its text) ---------- */
void corner_prepare(void);                                   /* hud_textures_prepare: before rollback starts */
int  corner_widest(void);                                    /* the panel's widest picture */
void corner_panel(int x, int y, int w, int h, int k);        /* the mini-scoreboard's panel, k px a texel at its edges */
void corner_hilite(int x, int y, int w, int h, int k, int first);   /* this PC's player's row (first place: green, else red) */
void corner_box(int x, int y, int w, int h, int k);          /* the score limit's box (the panel's art) */
int  corner_box_widest(void);                                /* the box's widest picture */
int  chat_typing_command(void);           /* chat.c: the chat is open on a line that starts with / */
int  live_menu_screen(void);              /* live_menu.c: the pause menu or the F1 screen is up (not a console page) */
int  smooth_read_rgba(u8 *texture, u8 *rgba, int max_texels, int *w, int *h);   /* hud_smooth.c: a texture back from GL */

/* ---- chat.c ------------------------------------------------------------------------------- */

/* Chat in network games: Enter opens it, Enter sends, Esc closes (see chat.c) */
#define CHAT_MAX 128                  /* characters + 1 */
/* The F1 screen (mp_board.c), net.c "The admin's settings": the hosting PC's player changes the server */
typedef struct {
	char name[NET_SERVER_NAME_MAX], motd[NET_MOTD_MAX];
	u32 max_players, time_limit;   /* the limits: the next match's */
	int score_limit;
	u32 rules, rules_now;          /* the mutators: the next session's, and the session's now */
} NetAdmin;
int  net_admin_get(NetAdmin *a);                        /* 0: no Admin page here; 1: this PC hosts; 2: the dedicated server's console made this PC's player an admin */
const char *net_admin_apply(const NetAdmin *a, int *restart_needed);   /* 0 done (else why not); restart_needed: mutators wait for a restart */
const char *net_admin_restart(void);                    /* everyone reloads into a warm-up; 0 done, else why not */
int  net_admin_reply(char *text, u32 size);             /* an admin (2): the server's new answer, -1 none; 0 refused, 1 applied, 2 mutators wait, 3 restarting */
void mp_sound(const char *impulse);   /* a level 0 impulse by name, no position; outside a tick */
void chat_install(void);              /* Arklite.ini [chat] */
void menu_wheel_install(void);        /* menu_wheel.c: the mouse wheel in Oni's menus */
int  menu_wheel_hud_take(void);       /* notches turned while the F2 menu (or another over the game) is up (up is positive) */
void screenshot_install(void);       /* screenshot.c: F12 saves the frame to screenshots\ */
void screenshot_request(void);       /* save the next frame drawn, as F12 does */
int  screenshot_pending(void);       /* the next frame drawn will be saved */
int  screenshot_hides_ui(void);      /* this frame is an Alt shot's: no crosshair or laser sight (photo.c) */
void screenshot_clean_point(void);   /* photo.c's letterbox hook: an Alt shot's frame is read here, before the 2D pass */
int  screenshot_key(u32 key);        /* Oni key code key is an F-key bound to "screenshot" (shots in menus too) */
int  menu_wheel_photo_take(void);    /* menu_wheel.c: whole notches turned while photo mode is on (up is positive) */

/* ---- photo.c ----------------------------------------------------------------------------- */

/* Photo mode (single player only): F4 stops the game and frees the camera */
void photo_install(void);
int  photo_update(u32 count, void *actions, u32 *ticks_run, u32 *err);   /* lockstep.c's update hook, first: 1 if it ran the frame */
int  photo_active(void);
int  photo_owns_camera(void);        /* net.c's camera hook does nothing */
int  photo_hides(u8 *c);             /* net.c's on-screen test: c isn't drawn */
int  photo_overlay_take(void);       /* screenshot.c, each frame: its hints or grid were drawn in it (and forgets) */
int  photo_hides_hud(void);          /* photo mode is on without Show HUD (hud_scale.c: no subtitles) */
void photo_draw(int width, int height);   /* mp_hud.c's always-on draw call, its fine font set */
void chat_frame(void);                /* every frame, after the update */
void chat_draw(int width, int height);   /* from the HUD */
int  chat_typing(void);               /* the chat is open */
int  chat_blocking(void);             /* open (or Enter/Esc that closed it still down): the game gets the mouse but no keyboard */
/* The F1 Move List's rows (chat.c chat_move_rows, drawn by mp_board.c). keys: the input in the chat's
 * notation, each run of one kind after its MOVE_MARK_* byte (bytes 1-7: never in Arklite's text) */
enum { MOVE_MARK_PUNCH = 1, MOVE_MARK_KICK, MOVE_MARK_DIR, MOVE_MARK_CROUCH, MOVE_MARK_JUMP, MOVE_MARK_ACTION, MOVE_MARK_PLAIN };
typedef struct { char situation[64], keys[96], name[64], note[96]; } MoveListRow;
int  chat_move_rows(MoveListRow *out, int max, char *title, u32 tsize);   /* -1: no character, -2: no moves known */
void chat_receive(int who, const char *text);   /* net.c: player who (another PC's) said it */
void chat_server(const char *text);   /* net.c: a server line ("Name entered the game") */
void chat_warning(const char *text);  /* net.c: a line for this PC alone, in yellow ("Your ping ... is high") */
void chat_spectate(int on);           /* /spectate (1) or /join (0), as typed (the F1 screen's Spectate and Join) */
int  chat_wrap(const char *s, int width, int *starts, int max);   /* line starts of s wrapped to width (HUD text); returns the count */
int  net_chat_send(const char *text); /* net.c: to the other PCs; 0 if there's nobody */
int  net_chat_whisper(int to, const char *text);   /* net.c: to player to only (through the host); 0 if it can't go */
void chat_whisper_receive(int who, const char *text);   /* net.c: player who whispered it to this PC's player */
int  chat_muted(int who);             /* the F1 scoreboard muted that player's messages */
void chat_set_muted(int who, int on);

/* ---- char_menu.c ------------------------------------------------------------------------- */

/* Word 11 of an action record (never read by the tick): PLAYERS_CHOICE_TAG | (ONCC instance
 * number + 1) is the class that record's player comes back as, the tag alone the map's class.
 * Bit 31 (out of the tag's mask): PLAYERS_BUSY_FLAG, that player has the chat, F2, F1 or the pause
 * menu open (a state in every record of a network game; players.c "Busy") */
/* Layout (protocol 35, recordings .akn 3, .akr 9, 2026-11-29): bits 0-10 class, 11 spectate, 12-15 emote, 16-23 who's
 * in, 24 who's in given, 25 the tag, 26-30 free, 31 busy. Oni leaves word 11 at 0 (no key or axis of its action table
 * writes analog 9; recordings made before Arklite used it held 0 in every record) and Arklite writes the whole word
 * every frame, so one tag bit tells Arklite's word from an empty one (until protocol 34: a 10-bit tag 0x7fa00000 in
 * mask 0x7fe00000 and 4 bits of who's in at 16-19, flag bit 20: net.c rec_word11_old reads those recordings) */
#define PLAYERS_CHOICE_TAG 0x02000000u
#define PLAYERS_CHOICE_MASK 0x02000000u
#define PLAYERS_BUSY_FLAG  0x80000000u
/* In the host's (Konoko's) word 11 of a network game: PLAYERS_PRESENT_FLAG | the players who
 * have a character, a bit per player 1..8 at PLAYERS_PRESENT_SHIFT (player 0, the host, is always
 * there; players.c adds and removes them in that tick; net.c sets it, see "Joining a game in
 * progress") */
#define PLAYERS_PRESENT_FLAG 0x01000000u
#define PLAYERS_PRESENT_SHIFT 16
#define PLAYERS_PRESENT_BITS 0xffu
/* Bits 12-15 of anyone's word 11: an emote for that tick (PLAYERS_EMOTE_*, players.c); bit 11:
 * that player watches (/spectate, a state in every record, not a request); so the class number
 * is the low 11 bits */
#define PLAYERS_CLASS_MASK  0x000007ffu
#define PLAYERS_SPECTATE_FLAG 0x00000800u
#define PLAYERS_EMOTE_MASK  0x0000f000u
#define PLAYERS_EMOTE_SHIFT 12
enum { PLAYERS_EMOTE_TAUNT = 1, PLAYERS_EMOTE_TAUNT2, PLAYERS_EMOTE_SNEEZE, PLAYERS_EMOTE_IDLE /* .. +n-1: idle n */ };
#define PLAYERS_EMOTE_IDLES 3
void *players_emote_anim(u8 *c, int emote);   /* the animation it plays on that character, or 0 */
void players_emote_request(int emote);        /* chat.c: this PC's player, at its next record */
u32  players_emote_take(void);                /* net.c: the request's word 11 bits (once) */
/* Spectating (/spectate, /join): this PC's wish rides in every record (players_spectate_word);
 * every PC applies it in the same tick (players.c "Spectating") */
void players_spectate_want(int on);           /* chat.c: this PC's player watches (1) or plays (0) */
int  players_spectate_wanted(void);
u32  players_spectate_word(void);             /* net.c make_input: PLAYERS_SPECTATE_FLAG or 0 */
int  players_spectating(int who);             /* tick state: slot who watches */
u32  players_spectators(void);                /* a bit per slot */
int  players_hidden(u8 *c);                   /* not drawn: a watching host's parked Konoko */
int  players_parked(const u8 *c);             /* tick state: c is a watching host's parked Konoko (dead in place) */
void players_set_dedicated(int on);           /* net.c: the host is a dedicated server: one more player, from Konoko's placement */
void char_menu_install(void);
void char_menu_level0_changed(void);   /* class numbers changed: the roster is resolved again */
void char_menu_rules_changed(void);    /* net_char_rules() changed: the roster is resolved again */
int  char_menu_class_allowed(int number);   /* ONCC instance number: may a player pick it (net_char_rules) */
int  char_menu_moveset(u32 seed);           /* One Moveset: the moveset for this seed, the same on every PC: its id, 0 none */
int  char_menu_moveset_has(int number);     /* ...the class (ONCC number) has its moves and is allowed */
int  char_menu_moveset_pick(int who);       /* ...player who's random class (ONCC number), -1 none */
void char_menu_moveset_label(char *out, unsigned size);   /* ...its characters, "Comguy, Cop" */
void char_menu_moveset_level(void);        /* ...a level is being set up: found again when next asked */
int  players_one_moveset(void);             /* One Moveset in a match: char_menu_moveset's id, 0 none */
int  char_menu_pick_family(u32 seed);       /* One Character: a character (family) for this seed, the same on every PC; -1 none */
int  char_menu_family_main(int family);     /* ...its first class (ONCC number), -1 none */
int  char_menu_family_has(int family, int number);   /* ...the class is one of its variations, allowed */
const char *char_menu_family_label(int family);
int  players_one_family(void);              /* One Character in a match: the family everyone plays, -1 none */
const char *net_ready_command(int on);      /* /ready (1), /unready (0): 0 asked, else why not */
int  char_menu_class_female(const char *name);   /* a woman (the Daodan mutator's particles) */
void respawn_fx_level0_changed(void);  /* its base classes come from the new level 0 */
void level0_swap_install(void);
char *level0_swap_ref(char *ref);      /* the file to open for a level file table entry */
int  level0_swap(const char *dir);     /* with no level loaded: level 0 from dir (level0_swap.c) */
int  level0_swaps(void);              /* swaps done in this Oni session */
int  char_menu_open(void);     /* the F2 menu is up: this PC's player gets no input */
void hud_textures_prepare(void);   /* net.c, before rollback starts: the HUD's textures made */
u8  *hud_solid(u16 argb1555, const char *name);   /* an 8x8 texture of one color (kept until Oni exits) */
void hud_rect(u8 *texture, int x, int y, int w, int h, u32 alpha);   /* stretched over the rectangle, from the HUD */
void hud_rect_shade(u8 *texture, int x, int y, int w, int h, u32 shade, u32 alpha);   /* ...tinted (0xAARRGGBB), screen pixels */
u8  *hud_texture(int w, int h, const char *name);   /* a w x h ARGB1555 texture (rounded up to powers of two; kept until Oni exits) */
/* map_preview.c: the Join page's Status picture of a server's map, looked for and decoded on a thread */
enum { MAPPIC_LOOKING, MAPPIC_MISSING, MAPPIC_NONE, MAPPIC_READY };   /* MISSING: not on this PC; NONE: no picture */
#define MAPPIC_W      200     /* the picture fits in MAPPIC_W x MAPPIC_ROWS * MAPPIC_ROW_H, its shape kept */
#define MAPPIC_ROWS   5       /* drawn a list row at a time */
#define MAPPIC_ROW_H  15
#define MAPPIC_SLICES 8       /* textures of MAPPIC_W x MAPPIC_ROW_H: a picture up to 120 px tall (map_preview_box) */
int  map_preview(const char *folder, const char *name, int *w, int *h);   /* MAPPIC_*; asked every frame it's shown */
/* the same fitted into bw x bh (bw <= MAPPIC_W, bh <= MAPPIC_SLICES * MAPPIC_ROW_H): the F1 screen's Call Vote page */
int  map_preview_box(const char *folder, const char *name, int bw, int bh, int *w, int *h);
void map_preview_draw(int slice, int x, int y);   /* that row of the ready picture, its top left at x, y (menu pixels) */
void map_preview_forget(void);                    /* the Join page (or F1) opened: maps may have come or gone */
void map_preview_prepare(void);                   /* hud_textures_prepare: its textures, before rollback starts */
void char_menu_frame(void);    /* every frame, after the update: keys and mouse */
void char_menu_draw(int width, int height);   /* from the HUD */
u32  char_menu_record_word(void);             /* this PC's choice, for word 11 of its records */
void char_menu_tag(u32 count, void *actions); /* writes it into this PC's records of the frame */
/* The map scripts' settings (BSL ark_characterscreen_*, see "Map scripts" in char_menu.c) */
void char_menu_level_begin(void);    /* players.c: a level loads, before its spawns and main() */
void char_menu_level_spawns(void);   /* players.c: its spawns are counted (multiplayer_map() known) */
int  char_menu_instant(void);        /* tick state: a choice changes a living player at once, even in a match */
/* Arklite's BSL variables (char_menu.c "Map scripts"): registered when the game registers its own */
#define BSL_INT    0
#define BSL_STRING 1
#define BSL_FLOAT  2
#define BSL_BOOL   3
#define BSL_VOID   4
void bsl_var_register(const char *name, u32 type, void *address, void (*assigned)(void));   /* name: a static string */
int  bsl_tick_change_ok(void);       /* a tick-state variable may change now (not the console in a network game) */

/* ---- mods.c: global scripts' items, events, mutators and speed boosts -------------------- */
void mods_install(void);
void mods_bsl_register(void);
void mods_level_begin(void);
void mods_global_dir(const char *dir);   /* the global scripts' folder below AE (ends with '\\'); 0: this PC's own (net.c) */
int  mods_global_dir_ok(void);            /* Oni can be pointed at another folder */
void mods_tick(void);
int  mods_mutator_count(void);
const char *mods_mutator_id(int i);
const char *mods_mutator_name(int i);
const char *mods_mutator_about(int i);

/* ---- players.c --------------------------------------------------------------------------- */

void players_install(void);
const u32 *players_begin_frame(void);         /* player 2's record for this frame, or 0 */
void players_replay_frame(const u32 *record); /* replay: this frame's recorded one instead */
/* Players in a game: slot 0 Konoko, 1..PLAYERS_MAX-1 the next Player-flagged placements */
#define PLAYERS_MAX NET_PLAYER_SLOTS   /* places; a listen host's game has NET_PLAYERS_MAX at most */
void players_net_frame(const u32 (*records)[NET_UPDATE_MAX][12], u32 n);   /* networked: slot s's tick i gets records[s][i] (slot 0 unused) */
void players_set_count(u32 n);                /* players spawned at the next level load (2 by default) */
u32  players_count(void);
int  players_spawn_points(void);              /* the level's Player-flagged placements */
void players_set_spawn_seed(u32 seed);        /* the next level load's spawn picks (net.c: the host's, on every PC) */
u32  players_spawn_seed(void);                /* this level's (lockstep.c keeps it in a recording) */
u32  players_load_seed(void);                 /* the loading level's, picked now if not yet (random_class.c) */
void players_level_begin(void);               /* particle_table.c: a level loads, its spawns get a new seed */
u8  *players_char(int who);                   /* slot who's character, or 0 */
void players_note_hit(u8 *victim, u8 *attacker, u32 owner);   /* from TakeDamage, in a tick */
int  players_can_change(int who);            /* alive: an F2 choice applies at once */
int  players_score(int who);                  /* by slot */
int  players_enabled(void);                   /* Arklite.ini [players] p2 isn't 0 */
u32  players_respawn_ticks(void);             /* [multiplayer] respawn_delay, in ticks */
void players_set_respawn_ticks(u32 ticks);    /* the network host's, on the joiner */
void players_reset_scores(void);              /* and the class choices: the match starts */
void players_tick_record(const u32 *record);  /* in the tick: Konoko's record (its choice word) */
int  players_can_join(int who);               /* the map has a spawn placement for slot who */
/* A network match's limits (net.c): on from the match's start (0 ticks / score 0: none); a
 * negative score limit is reached going down (suicides). Checked in ticks, so rollback corrects it. */
void players_set_limits(int on, u32 ticks, int score);
u32  players_over_tick(void);                 /* tick + 1 in which a limit was reached, 0: not over */
u32  players_sudden_tick(void);               /* tick + 1 in which the time ran out with the lead tied (sudden death), 0: not */
int  players_time_left(void);                 /* ticks, -1: no time limit */
int  players_time_played(void);               /* a match's ticks so far (stopped as it ends), -1: no match */
int  players_winner(u32 mask);                /* the best of mask's players (a bit per slot), -1 for a draw */
int  players_ranking(u32 mask, int *out);     /* mask's players, best first; returns how many */
u8  *players_anim_lookup(u8 *trac, u32 type, u32 state, u32 var);   /* Oni's 0x427f00 without its random pick */
int  players_killcam(u8 *c);                  /* c fell to the level's kill camera: this PC's camera stays */
int  multiplayer_active(void);                /* a player 2 is in the game: no pausing, no auto-aim */
int  multiplayer_map(void);                   /* two or more Player-flagged characters (spawn points) */

/* ---- obituary.c -------------------------------------------------------------------------- */

/* How a death was caused: the kill feed's icon (OBIT_SKULL 0, so a zeroed cause is a skull) */
enum { OBIT_SKULL, OBIT_MELEE, OBIT_SUPER, OBIT_BLAST, OBIT_FALL, OBIT_WEAPON };
void obituary_install(void);   /* the kill feed; super moves told apart from other melee hits */
int  obit_hit_cause(u8 *attacker, u32 owner, u8 **weapon);   /* in TakeDamage: OBIT_*, *weapon its ONWC */
u8  *obit_weapon_class(u8 *c);                 /* the ONWC of the weapon c holds, or 0 */
void obit_add(int killer, int victim, int kind, u8 *weapon);   /* in a tick; killer -1: nobody */
void obit_reset(void);
void obit_textures_prepare(void);              /* hud_textures_prepare: before rollback starts */
void obit_draw(int x, int y, int local);       /* from the HUD: lines from y down, left edge x */
int  obit_width(void);                          /* the feed's widest line, for HUD Centering */

/* ---- mp_rules.c -------------------------------------------------------------------------- */

void mp_rules_install(void);   /* multiplayer maps: free for all, damage x1.25, overhealing drains 1.25x faster */
void mp_rules_level(void);     /* a level's characters are about to be made: Ninjabot's weapon hand, the Daodan mutator */
void mp_rules_level_end(void); /* a level unloads: the classes the Daodan mutator changed are put back */
void mp_rules_level_begin(void);  /* a level loads: ark_characters_alwaystaunt starts over */
void mp_rules_bsl_register(void); /* ark_characters_alwaystaunt (char_menu.c registers Arklite's variables) */

/* ---- dialog.c ---------------------------------------------------------------------------- */
void dialog_install(void);
void dialog_bsl_register(void);   /* ark_sound_dialog_play_interrupt, _stop_all, _play_overlap (char_menu.c calls it with the game's table) */
void dialog_level_begin(void);    /* players.c: a level loads (the overlapping lines and subtitles known start over) */
/* mutators.c: the gameplay mutators' data, set at a level's load and put back at its unload; bombs going off */
void mutators_level(void);
void mutators_level_end(void);
void mutators_tick(void);
void mutators_install(void);   /* Jamming Guns' and Short Grabs' calls (they do nothing without the mutator) */
int  mutators_jammed(const u8 *c, int *drops, int *reloads);   /* c's gun in hand is jammed: drops and reloads still needed */
/* lockstep.c: the particle calls that pick the effects stream for decorative particles */
u8 *ONI_FC lockstep_p3_create_particle(u8 *cls, u32 time);
u8 *ONI_FC lockstep_p3_create_effect(void *spec, void *data);
u8 ONI_FC lockstep_p3_send_event(u8 *cls, u8 *particle, u32 event, float time);
void wm_check(void);   /* live_menu.c: before every WMrUpdate: gone windows still in the desktop list, active, focused or timed */
u32  lockstep_sounds_moved(void);                     /* net.c: one-shot sounds a late input moved, not played twice */
void lockstep_glass_rewound(void);                    /* rollback.c: after every restore (lockstep.c "Broken glass") */
void lockstep_decor_level_log(void);                  /* every tick (lockstep.c), after the game's */
int  mutators_body_gone(const u8 *c);      /* a player whose bomb went off: not drawn */
int  players_spawn_weapons(int blank);     /* players.c: the spawn placements' weapons, ammo and force fields blanked (1: how many counts weren't 0) or back (0) */

/* ---- regen.c ----------------------------------------------------------------------------- */

void regen_install(void);      /* players' Barabas regeneration: crouch, let go of crouch, Action */
/* A player's tick input on its way into the character (players.c): in itself, or copy (12 words)
 * changed while the character regenerates */
u32 *regen_input(u8 *chr, u32 *in, u32 *copy);

/* ---- items.c ----------------------------------------------------------------------------- */

void items_install(void);
void items_tick(void);   /* in a multiplayer game's tick: taken items come back after a while */
u32  items_default_ticks(void);             /* [multiplayer] item_respawn, in ticks */
void items_set_default_ticks(u32 ticks);    /* the network host's, on the joiner */
void items_player_respawned(const float *pos);   /* respawn_fx.c's particle, there */
void respawn_fx_install(void);                 /* keeps level 0's classes the effect is made from */
void respawn_fx_load(u32 level);               /* before a level's classes are set up */
const char *respawn_fx_root(void);             /* the particle class a respawn fires */
void items_stop_firing(void);               /* release every held trigger: the firing loop sounds end */

/* ---- live_menu.c ------------------------------------------------------------------------- */

void live_menu_install(void);
int  live_menu_open(void);     /* the pause menu is open and the game runs behind it */
void live_menu_request(void);  /* open it after this frame's update */
void live_menu_help_request(void);   /* the F1 screen after this frame's update (net.c, network games) */
void live_menu_notice_request(void);   /* net_join_notice_run after this frame's update (net.c "Joining stops when the host goes") */
void live_menu_close(void);    /* end every live dialog (as Esc does), before a level reload */
/* WMrDialog_ModalBegin for every dialog (lockstep.c wraps the calls): in a multiplayer game a
 * dialog outside a tick runs with the game going on behind it, one inside a tick isn't shown */
int  lockstep_in_tick(void);   /* lockstep.c: inside a tick, on its thread */
void lockstep_jello_clear(void);           /* lockstep.c: every see-through mark off, before an update of a network game */
u32  lockstep_jello_tick(int on, u32 was);   /* lockstep.c: the camera's see-through marks off around a tick's camera call */
int  lockstep_recording(void); /* lockstep.c: ARKLITE_RECORD or ARKLITE_REPLAY is on */
u16  live_menu_modal(u32 id, WMtWindow *parent, WMtDialogProc proc, u32 param, u32 *result, int in_tick);

/* ---- vertex_light.c ---------------------------------------------------------------------- */

void bench_frame(void);           /* every frame: ARKLITE_BENCH timing (bench.c) */
void weapon_check_level(void);    /* each level: weapon classes without a model, by file (weapon_check.c) */
void weapon_check_frame(void);    /* every frame: a weapon on the ground whose class lost its model */
void bench_present(void);         /* after each SwapBuffers: the frame's drawing time (bench.c) */
int  net_playback_phase(void);    /* -1 no playback, 0 fast part, 1 at the game's speed, 2 ended (net.c) */
void vertex_light_level_end(void);   /* from any level unload */
void vertex_light_install(void);     /* flickering lights' ambients play only while they fail */
void vertex_light_frame(void);   /* every frame: animated corners of a custom level (vertexlight.bin) */
void spin_particle_frame(void);  /* every frame: particles in a custom level's spinning groups (spin_particle.c) */
void spin_particle_level_end(void);   /* from any level unload (particle_table.c) */

/* ---- crash_log.c -------------------------------------------------------------------------- */

u32  crash_game_tick(void);               /* the game's tick, read with care (0: no level) */
void crash_log_install(void *instance);   /* log faults with registers and stack */
void crash_log_exit(void);                /* log the stack when the process exits */
int  modules_changed(char *out, u32 size);   /* the DLLs in Oni outside the Windows folder, by name: 1 if changed since last asked */

/* ---- heap_check.c: Oni's small-block heap checked at every free, with a journal ------------- */
void heap_check_install(void);
void *__cdecl heap_sbh_alloc(u32 n);                        /* rollback.c's allocation hook goes through these */
int __cdecl heap_sbh_resize(u8 *header, void *block, u32 n);
void heap_check_rewound(u32 from, u32 to);                  /* rollback.c: the game put back from tick from to to */
void heap_check_fault(const char *reg, u32 v);              /* crash_log.c: the journal on the block v points into */
void heap_check_level_end(void);                            /* particle_table.c: logs the level's counts */
int  net_rerun(void);                  /* net.c: ticks run now are a rollback's re-run (1) or a rollback check's (2), else 0 */


/* ---- report.c: problem reports ------------------------------------------------------------ */
enum { REPORT_DESYNC = 1, REPORT_CRASH = 2, REPORT_DROP = 3, REPORT_HEAP = 4, REPORT_MATCH = 5, REPORT_BUG = 6,
       REPORT_MEMORY = 7 /* (2026-12-05) rollback couldn't get its memory: a joiner gives up, a host plays on out of sync */ };
int  lagometer_on(void);               /* lagometer.c: the Lag-o-meter ([hud] lagometer, /lagometer) */
void lagometer_toggle(void);
void lagometer_frame(u32 ran, u32 guessed, u32 depth, int waited);   /* net.c, every rolling frame */
void lagometer_packet(int player, int late);                        /* net.c, an input stream came in */
void lagometer_link(u32 lost);   /* net.c, an input packet came in: the packets lost before it ("Lost input packets") */
void lagometer_draw(int width, int height);                         /* mp_hud.c */
void net_ping_text(char *out, u32 size);   /* net.c: each other player's ping, on one line ("   " between; /bug's report) */
#define NET_PING_ENTRY 48                  /* "<name> 12345 ms" (a name is 23 bytes at most) */
int  net_ping_entries(char out[][NET_PING_ENTRY], int max);   /* net.c: the same, one entry each (the Lag-o-meter's lines) */
const char *bug_report(const char *text);   /* bug.c: /bug <text>; returns what the chat says */
void bug_mark(void);                      /* bug.c: the chat opens in a network game: the moment its /bug reports */
void bug_frame(void);                     /* lockstep.c, every level frame */
void bug_camera_text(char *out);          /* bug.c: "camera at X Y Z, looking X Y Z (the view x1000), F degrees high" (96 bytes), or "no camera" */
void lagometer_note(char *out, u32 size); /* lagometer.c: its last samples as text (bug.c) */
int  net_rec_snapshot(const char *path);  /* net.c: the session's recording so far, 0 if none */
void screenshot_request_to(const char *stem);   /* screenshot.c: the next frame as stem.png */
void screenshot_request_quiet(const char *stem);   /* ...without the sound and the log line (bug.c's chat-opening frame) */
int  screenshot_written(char *out, u32 size);   /* that shot is on disk: 1 once, its path */
void report_bug(const char *session, int slot, u32 tick, const char *note, const char *shot, const char *rec);
int  report_on(void);                     /* report.c: reports are sent */
int  report_net_sent(u32 reason, const char *session);   /* the helper took this session's report of reason */
void sysinfo_frame(void);              /* lockstep.c, every level frame: the machine and setup dump when due */
void sysinfo_write(const char *why);   /* the dump now (main thread, GL current) */
const char *sysinfo_path(void);        /* this run's dump: <log>.profile.txt */
int  sysinfo_busy(void);               /* it is being written now */
void sysinfo_path_for_log(const char *log, char *out, u32 size);
void report_install(void *instance);   /* [reports] send; sends a crash's log left by the last run */
void report_net(u32 reason, const char *session, int slot, u32 tick, const char *dump1, const char *dump2, const char *extra);
void report_crash(void);               /* the fault handler: this log goes at the next start */
const char *net_session_id(void);      /* net.c: the session's ID, "none" outside one */
int  net_local_slot(void);
u32  players_came_in_tick(int who);   /* players.c: the tick who came into this session's game, 0xffffffff: not in it */             /* net.c: this PC's player slot, -1 off the network */

/* ---- flare_depth.c: lens flare depth tests ---------------------------------------------------- */
void flare_depth_install(void);
void flare_depth_present(void);        /* screenshot.c, at every SwapBuffers */
int  screenshot_hooked(void);          /* screenshot.c: both SwapBuffers calls are hooked */

/* ---- invis.c: the phase cloak in network games ----------------------------------------------- */
void motion_blur_install(void);        /* motion_blur.c: afterimages without depth writes */
void sort_buffer_install(void);        /* sort_buffer.c: Oni's see-through sort buffer 16384 objects, not 4096 */
void sort_buffer_level_log(void);      /* its most and dropped objects of the level before */
void invis_install(void);
/* The cloaked player's own look (invis.c): the knobs the O key's menu (fx_menu.c) changes */
enum { FX_OPACITY, FX_WATER_PERIOD, FX_WATER_RADIUS, FX_WATER_VERTEX, FX_WATER_VCELLS, FX_WATER_TEXTURE, FX_WATER_TCELLS,
       FX_STENCIL, FX_STENCIL_LEVELS, FX_STENCIL_SOFT, FX_OUTLINE_PX, FX_OUTLINE_R, FX_OUTLINE_G, FX_OUTLINE_B,
       FX_OUTLINE_ALPHA, FX_FRINGE_PX, FX_FRINGE_ANGLE, FX_ZOOM, FX_ZOOM_PULSE, FX_COUNT };
/* The filters, applied to the body in the order the menu sets (invis.c "The filter chain") */
enum { FXF_OPACITY, FXF_WATER, FXF_TONES, FXF_OUTLINE, FXF_FRINGE, FXF_ZOOM, FXF_COUNT };
typedef struct {
	const char *key, *label;   /* key: Arklite.ini [cloak_fx] */
	int filter;                /* FXF_* */
	float def, min, max;
	int decimals;
	float value;
} InvisFx;
const char *invis_fx_filter_name(int filter);
int  invis_fx_order(int k);             /* the filter at place k of the chain (0: first) */
void invis_fx_move(int k, int dir);     /* the filter at place k moves earlier (-1) or later (1) */
int  invis_fx_count(void);
InvisFx *invis_fx(int i);
void invis_fx_reset(void);              /* every knob and the order back to the defaults */
void invis_fx_save(void);               /* into Arklite.ini [cloak_fx] and the log */
void invis_fx_preview(int on);          /* this PC's player shows the look, cloaked or not (drawing only) */
int  invis_cloak_me(void);              /* off the network: this PC's player cloaked for 30 s (0: can't) */
int  float_parse(const char *s, float *out);           /* 1 if s is a number */
void float_text(char *out, u32 size, float v, int decimals);
/* fx_menu.c: O opens the cloak effect's menu on the right of the screen. Off (0, user, 2026-11-19):
 * O does nothing and Arklite.ini [cloak_fx] isn't read, so the filter chain (only with [multiplayer]
 * cloak_preset=1) gets invis.c's defaults, the user's preset. 1 also turns the chain on */
#define CLOAK_FX_MENU 0
void fx_menu_frame(void);               /* every frame after the update (live_menu.c) */
void fx_menu_draw(int width, int height);   /* inside mp_hud.c's text setup */
int  fx_menu_open(void);

/* ---- music.c: the music player (P), multiplayer levels only, this PC alone ----------------- */
void music_install(void);
void music_frame(void);                 /* every frame after the update (live_menu.c): keys, mouse, the music */
void music_draw(void);                  /* mp_hud.c's console display hook: the window over everything */
int  music_menu_open(void);             /* its window is up: this PC's player gets no input */
void hud_menu_events_drop(void);        /* a menu over the game closes: the input events Oni queued meanwhile dropped */
void music_prepare(void);               /* hud_textures_prepare: its texture, before a match */
void music_level_spawns(void);          /* players.c: a level's characters spawn, before its main() */
void music_level_track(const char *name);   /* volume.c: a level started that music (listed from now on) */
void music_scripts_folder(const char *folder, int changed);   /* custom_game.c: CustomLevels\<folder> mounted (its scripts' music listed) */
int  music_names_count(void);           /* net.c host: its scripts' music names (PKT_MUSIC) */
u32  music_names_pack(int *from, char *out, u32 size);
void music_host_names(const char *buf, u32 len);   /* net.c joiner: the host's names, listed while it plays there */
void music_host_names_clear(void);      /* net.c: left the host */
int  music_host_names_count(void);
int  music_play_owned(u32 id);          /* an SS2 play the player started (rollback never takes it) */
/* volume.c: the player's plays and the level's music */
u32  volume_music_start(void *ambient); /* our play of that ambient (Music): its id, 0xffffffff if none */
int  volume_play_alive(u32 id);         /* still meant to sound (not ended or stopping) */
int  volume_play_alive_or_ending(u32 id);   /* still there (sounding or its out sound) */
int  volume_level_music_now(u32 *id, char *name);   /* the level's newest music play meant to sound; name[32] */
void volume_music_pause(int own, int pause);   /* the player's plays' channels (own) or the level's music's: paused or on */
void volume_level_mute(int on);         /* the level's music unheard (it plays on) */
void volume_keep_music(int on);         /* net.c's reload_level: the music heard goes on through it (1 before, 0 after) */
void volume_keep_frame(u32 now);        /* music.c, every frame: the kept music after the load */
int  volume_keeping(void);              /* a play is kept through a reload */
int  volume_kept_play(u32 id);          /* that play is the one kept (rollback.c never stops it) */
void volume_keep_level_starts(void);    /* music.c: the level starts (its music's wait from now) */
u32  music_heard_own(void);             /* the player's own track while heard, else 0xffffffff */
/* menu_scale.c: drawn like the menus (their scale about their middle, copies, Tahoma) */
int  menu_scale_overlay_begin(float *scale, float *cx, float *cy);
void menu_scale_overlay_end(int kind);
void sprite_aspect_install(void);      /* sprite_aspect.c: screen-facing sprites keep their shape on wide screens */
int  invis_hidden(u8 *c);              /* cloaked (or still fading back in): no name tag over it */

/* test_build.c: test builds (TEST_DIR, OWN_DIR above) */
void test_build_install(void);         /* a test build: Oni's persist.dat in AE\arklite-test\ (at load, before Oni reads it) */
void test_build_present(void *dc);     /* screenshot.c's SwapBuffers hook: a test build's label and window title */
void version_label_present(void *dc);  /* screenshot.c's SwapBuffers hook: "Arklite v<version>" in the menus' bottom left */
void net_helper_address(char *out, u32 size);   /* [net] helper; a test build's default is the dev helper */
int  test_build_installed(char *desc, u32 size); /* AE\arklite-test\ holds a test build: 1, desc its "commit date" */
int  test_build_chosen(void);          /* the loader runs the test build at the next start */
int  test_build_choose(int on);        /* ...or not: 1 done */
