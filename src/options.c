/* Arklite's Options: Oni's Options page (0x98, proc 0x4d25c0, wrapped in volume.c) gets a
 * "More..." button left of Close, which opens a second copy of the dialog over it, rebuilt at run
 * time (no dialog resource of its own) on the stock dialog's own background, titled "Options":
 *
 *   one big frame titled "Options"; on its left a column of tabs (toggle buttons) for Display,
 *   Audio, Gameplay, Input, Controller and Other; on its right a frame titled with the tab's name
 *   holding that tab's settings; a status line under it; Back, Close and Reset All under the big
 *   frame. The tab last open opens first again, for as long as Oni runs.
 *
 *   Display   Resolution, Quality, Gamma (Oni's); UI/HUD: HUD Scaling, HUD Centering, Pause Background,
 *             Cursor Scale, Menu UI Scale (menu_scale.c), Show FPS (more_options.c); Apply (the resolution).
 *   Audio     Sound, Music and Voice Volume (volume.c), Subtitles (Oni's), When Game Pauses.
 *   Gameplay  Difficulty (Oni's); Multiplayer: the Lag-o-meter, the original invisibility shader on
 *             one's own cloaked body (invis.c). (Problem reports stay on: only Arklite.ini's
 *             [reports] send turns them off, under a warning: a 2-player match needs both PCs'.)
 *   Input     Mouse sensitivity (more_options.c), Invert mouse (Oni's), the key bindings table
 *             (keys.c: Oni's actions in key_config.txt, Arklite's keys in Arklite.ini).
 *   Controller  (greyed out for now: PAGE_OFF) Player 2's controller (players.c): which one (and whether it's connected), aim
 *             speed, vertical aim, dead zone, Invert Y, fine aim, left-handed sticks, and its
 *             buttons in a table like the keys' (a click on a cell, then a button).
 *   Other     Screenshots: JPEG, PNG or BMP and the JPEG quality (screenshot.c); "Skip original
 *             options page" (more_options.c); "Redraw scaled menu pictures" (Menu UI Scale's
 *             pictures redrawn at twice their size, not doubled: hud_smooth.c) and "Smooth scaled
 *             background pictures" (backgrounds scaled whole with FSR 1's EASU instead); the test
 *             build switch when a test build is installed (test_build.c).
 *
 * Every change is saved and in use at once (Arklite.ini, Oni's persist.dat, key_config.txt), as
 * the old More page did, except the resolution: Apply, at the bottom of the Display page, switches
 * to the one chosen (it's greyed out until a different one is). Reset All puts every value to its
 * default and saves it (Oni's own first-run values for Oni's settings; the resolution stays).
 * Back (and Esc) goes back to Oni's page; Close closes both. With "Skip original options page"
 * Oni's page opens hidden and closes with ours: there's no Back, and Esc closes both.
 *
 * Oni's own controls (Resolution 101, Quality 100, Sound 102, Subtitles 107, Difficulty 108, Invert
 * 109, Gamma 110, and volume.c's Music 111 and Voice 112) are kept and moved onto the pages, so
 * whatever else changes them (Daodan greys out Gamma in a window) still does; their commands
 * come here instead of to the stock proc, which only switches the resolution, on Apply (its
 * MenuCommand handler does that, a restart message included).
 *
 * The key table: a click on a row's key (or second key) cell waits for a key: Esc gives up,
 * Delete or Backspace clears it, any other key or mouse button (mouse buttons for Oni's actions
 * only) takes the cell and leaves any other row that had it. While it waits, the dialog takes no
 * commands, lists no keys (menu_wheel.c) and Arklite's keys do nothing. */
#include "arklite.h"

__declspec(dllimport) short WINAPI GetAsyncKeyState(int);
__declspec(dllimport) u32 WINAPI GetTickCount(void);
void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

static int mem_differ(const void *a, const void *b, unsigned n)
{
	const u8 *x = a, *y = b;
	for (unsigned i = 0; i < n; i++) if (x[i] != y[i]) return 1;
	return 0;
}

/* ---- Oni ------------------------------------------------------------------------------------- */

/* Persist (Oni_Persistance.c), the Options dialog's: the setters save persist.dat */
#define ONrPersist_GetQuality    ((int (ONI_FC *)(void))0x50f0d0)
#define ONrPersist_SetQuality    ((void (ONI_FC *)(int))0x50f0e0)
#define ONrPersist_GetGamma      ((float (ONI_FC *)(void))0x50f450)
#define ONrPersist_SetGamma      ((void (WINAPI *)(float))0x50f3e0)   /* and sets the screen's gamma (0x407a60) */
#define ONrPersist_GetSubtitles  ((u8 (ONI_FC *)(void))0x50f190)
#define ONrPersist_SetSubtitles  ((void (ONI_FC *)(u32))0x50f1f0)
#define ONrPersist_GetInvert     ((u8 (ONI_FC *)(void))0x50f180)
#define ONrPersist_SetInvert     ((void (ONI_FC *)(u32))0x50f1a0)
#define ONrPersist_GetDifficulty ((int (ONI_FC *)(void))0x50f240)
#define ONrPersist_SetDifficulty ((void (ONI_FC *)(int))0x50f260)
/* ECX &engine, EDX &device, [&mode]: the display mode in use is the Resolution popup's item */
#define M3rManager_GetActiveDrawEngine ((void (ONI_FC *)(u16 *, u16 *, u16 *))0x41c080)
#define QUALITY_MAX      4      /* the stock Quality slider's range: 0..4 */

#define WMrDialog_CheckRadio      ((void (ONI_FC *)(WMtWindow *, u32, u32, u32))0x468bb0)   /* first, last, checked */
#define WMrCheckBox_GetCheck      ((u32 (ONI_FC *)(WMtWindow *))0x46b920)
#define WMrPopupMenu_Reset        ((u16 (ONI_FC *)(WMtWindow *))0x470c70)
#define WMrPopupMenu_AppendItem   ((u32 (ONI_FC *)(WMtWindow *, u32, const char *))0x4704d0)
#define WMrPopupMenu_SetSelection ((u32 (ONI_FC *)(WMtWindow *, u32))0x470d00)   /* and tells the dialog */
#define WMrWindow_GlobalToLocal   ((u8 (ONI_FC *)(WMtWindow *, const short *, short *))0x475060)
#define WMgCursorPosition         ((const short *)0x5ea4cc)
#define WMcMessage_MenuCommand    0x19      /* p1 low word the item, p2 the popup */
#define WMcMessage_Paint          0x2b
#define LBcMessage_DrawRow        0x36      /* to the dialog, from an owner-drawn list */
#define LBcMessage_AddString      0x45
#define LBcMessage_SetItemData    0x51      /* p1 data, p2 index */
#define LBcStyle_OwnerDraw        0x100000
#define BNcStyle_Toggle           0x80000   /* drawn pressed while toggled (WM_Button.c) */
#define PMcStyle_NoResize         0x10000
#define PMcStyle_BuildAtRuntime   0x20000   /* no menu template: items appended */
#define TMrInstance_GetDataPtr    ((u16 (ONI_FC *)(u32, const char *, void *))0x4232e0)
#define TAG_TXMB                  0x54584d42
#define PIC_TEXTURE(w)            (*(void **)((u8 *)(w) + 0x160))
#define DCrDraw_Begin             ((void *(ONI_FC *)(WMtWindow *))0x4694b0)
#define DCrDraw_End               ((void (ONI_FC *)(void *, WMtWindow *))0x469650)
#define DCrDrawPart               ((void (ONI_FC *)(void *, void *, u32, short *, int, int, u32))0x4698b0)
#define UI_OUTLINE                0x2c
#define WIN_TEXTCOLOR(w)          (*(u32 *)((u8 *)WIN_FONTINFO(w) + 8))
#define WHITE                     0xffffffffu
#define VK_LBUTTON                0x01
typedef u32 (ONI_FC *WMtProc)(WMtWindow *, u32, u32, u32);

/* ---- Ids and places ----------------------------------------------------------------------------- */

enum {
	ID_APPLY = 1, ID_BACK = 2, ID_CLOSE = 3,
	ID_QUALITY = 100, ID_RES = 101, ID_SOUND = 102, ID_SUBTITLES = 107, ID_DIFFICULTY = 108, ID_INVERT = 109,
	ID_GAMMA = 110, ID_MUSIC = 111, ID_VOICE = 112,
	ID_TAB = 200, ID_RESET = ID_TAB + 10,   /* (past the tabs: ID_TAB + 5 was the Other tab's too) */
	ID_HUD = 220, ID_CENTER, ID_PAUSE_BG, ID_FPS, ID_PAUSE_KEEP, ID_PAUSE_THEME, ID_PAUSE_SILENCE, ID_SENS,
	ID_SENS_FIELD, ID_KEYS, ID_PAD, ID_PAD_INVERT, ID_AIM, ID_LAGOMETER, ID_CLOAK, ID_FMT_JPEG,
	ID_FMT_PNG, ID_FMT_BMP, ID_SHOT_QUALITY, ID_TEST_BUILD, ID_CURSOR, ID_VERTICAL, ID_DEAD, ID_FINE, ID_SOUTHPAW,
	ID_PAD_LIST, ID_SKIP_STOCK, ID_MENU_SCALE, ID_MENU_REDRAW, ID_MENU_SMOOTH,
};
enum { PAGE_DISPLAY, PAGE_AUDIO, PAGE_GAMEPLAY, PAGE_INPUT, PAGE_CONTROLLER, PAGE_OTHER, PAGES };
static const char *const g_pageNames[PAGES] = { "Display", "Audio", "Gameplay", "Input", "Controller", "Other" };
/* The Controller tab is greyed out for now (user, 2026-11-29: "We'll enable it later"); its page
 * is still built, only never shown */
#define PAGE_OFF(p) ((p) == PAGE_CONTROLLER)

#define BUTTON_W   130
#define BUTTON_H   40
#define FRAME_X    190      /* the page's frame */
#define FRAME_Y    68
#define FRAME_W    396      /* (frames_install: ends where its fill meets the big frame's edges) */
#define FRAME_H    309
#define LABEL_X    207      /* a row: its label, its control, the value after it */
#define LABEL_W    138
#define CONTROL_X  348
#define SLIDER_W   150
#define VALUE_X    504
#define VALUE_W    72       /* everything ends by x 576, inside the frame's lines (580) */
#define CHECK_W    369
#define HEADER_X   217
#define ROW_Y(n)   (88 + 25 * (n))
#define ROW_H      20

/* ---- The values ------------------------------------------------------------------------------- */

#define ONI_ROWS 32
typedef struct {
	int vol[3], subtitles, pause_music;
	int res, quality, gamma, mo[MO_COUNT];
	int invert;
	PadSettings pad;   /* player 2's controller */
	u8 oni[ONI_ROWS][2], ak[AK_COUNT];
	int difficulty, lagometer, cloak;
	int shot_format, shot_quality, test;
} Values;

static Values g_saved, g_cur;   /* last saved (or found at the start), and what the dialog shows */
static WMtDialogProc g_original;

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int options_message(WMtWindow *dialog, u32 msg, u32 p1, u32 p2);
static void options_end(WMtWindow *dialog);
static void options_init(WMtWindow *dialog);
static int g_endX, g_endY;   /* where the copy was when it closed (a resolution change centers it again) */
static int g_closeAll;       /* Close (or the skip): Oni's page closes after ours */

static int current_mode(void)
{
	u16 engine = 0, device = 0, mode = 0;
	M3rManager_GetActiveDrawEngine(&engine, &device, &mode);
	return mode;
}

static void values_read(Values *v)
{
	memset(v, 0, sizeof *v);
	for (int c = 0; c < 3; c++) v->vol[c] = volume_get(c);
	v->subtitles = ONrPersist_GetSubtitles() != 0;
	mo_get(v->mo);
	v->pause_music = v->mo[MO_PAUSE_MUSIC];
	v->res = current_mode();
	v->quality = clamp(ONrPersist_GetQuality(), 0, QUALITY_MAX);
	v->gamma = clamp((int)(ONrPersist_GetGamma() * 100.0f + 0.5f), 0, 100);
	v->invert = ONrPersist_GetInvert() != 0;
	players_pad_get(&v->pad);
	if (!oni_bindings_load(v->oni)) oni_bindings_defaults(v->oni);
	for (int k = 0; k < AK_COUNT; k++) v->ak[k] = ak_key(k);
	v->difficulty = clamp(ONrPersist_GetDifficulty(), 0, 2);
	v->lagometer = lagometer_on();
	v->cloak = invis_original_self();
	screenshot_format_get(&v->shot_format, &v->shot_quality);
	v->test = test_build_chosen();
}

/* Defaults: Oni's first-run values (Oni_Persistance.c: quality 2 on any PC with 90 MB, gamma 0.5,
 * invert mouse on, subtitles off where there's sound, Normal; key_config.txt as Oni writes it) and
 * Arklite's own; the resolution and the test build switch stay */
static void values_defaults(Values *v)
{
	int res = v->res, test = v->test;
	memset(v, 0, sizeof *v);
	for (int c = 0; c < 3; c++) v->vol[c] = 100;
	mo_defaults(v->mo);
	v->pause_music = v->mo[MO_PAUSE_MUSIC];
	v->res = res;
	v->quality = 2;
	v->gamma = 50;
	v->invert = 1;
	players_pad_defaults(&v->pad);
	oni_bindings_defaults(v->oni);
	for (int k = 0; k < AK_COUNT; k++) v->ak[k] = ak_default(k);
	v->difficulty = 1;
	v->shot_format = SHOT_PNG;
	v->shot_quality = 9;
	v->test = test;
}

/* ---- The dialog's windows ---------------------------------------------------------------------- */

#define PAGE_MAX 48
static WMtWindow *g_dialog, *g_row, *g_font, *g_headerFont, *g_titleFont, *g_check, *g_slider, *g_close;
static WMtWindow *g_pageWin[PAGES][PAGE_MAX];
static int g_pageN[PAGES], g_page, g_building = PAGE_AUDIO;
static WMtWindow *g_tabs[PAGES], *g_pageTitle, *g_status, *g_keys;
static WMtWindow *g_value[16];   /* the value labels after the sliders, by slot */
static int g_refreshing;         /* the dialog sets its own controls: their notes aren't the player's */
static void *g_hookOld;
static int g_fieldsOn;

static void page_add(WMtWindow *w)
{
	if (w && g_pageN[g_building] < PAGE_MAX) g_pageWin[g_building][g_pageN[g_building]++] = w;
}

static WMtWindow *label(const char *text, int x, int y, int w)
{
	WMtWindow *l = ui_label(g_dialog, g_row, g_font, text, x, y, w, ROW_H, UI_LEFT);
	page_add(l);
	return l;
}

static WMtWindow *header(const char *text, int y)
{
	WMtWindow *l = ui_label(g_dialog, g_row, g_headerFont, text, HEADER_X, y, 250, ROW_H, UI_LEFT);
	page_add(l);
	return l;
}

static WMtWindow *checkbox(const char *text, u32 id, int x, int y, int w)
{
	WMtWindow *b = ui_add(g_dialog, g_row, g_check, 0, ~0u, text, id, x, y, w, ROW_H);
	page_add(b);
	return b;
}

/* A slider of ours with its value label in slot */
static WMtWindow *slider(u32 id, int y, int lo, int hi, int slot)
{
	WMtWindow *s = ui_add(g_dialog, g_row, g_slider, 0, ~0u, "", id, CONTROL_X, y, SLIDER_W, ROW_H);
	if (s) WMrSlider_SetRange(s, lo, hi);
	page_add(s);
	g_value[slot] = label("", VALUE_X, y, VALUE_W);
	return s;
}

/* One of Oni's own controls, moved onto the page being built (and before the frames in the list) */
static WMtWindow *stock(u32 id, int x, int y, int w, int h)
{
	WMtWindow *c = WMrDialog_GetItemByID(g_dialog, id);
	if (!c) {
		log_msg("options: Oni's control %u is missing", id);
		return 0;
	}
	win_insert_after(c, g_row);
	ui_set_frame(c, x, y, w > 0 ? w : WIN_W(c), h > 0 ? h : WIN_H(c));
	page_add(c);
	return c;
}

static int g_ourSliders[16], g_nSliders;
int options_slider(WMtWindow *w)
{
	if (!g_dialog || !w) return 0;
	for (int i = 0; i < g_nSliders; i++)
		if (WMrDialog_GetItemByID(g_dialog, (u32)g_ourSliders[i]) == w) return 1;
	return 0;
}

static WMtWindow *item(u32 id) { return g_dialog ? WMrDialog_GetItemByID(g_dialog, id) : 0; }

/* ---- Showing the values ------------------------------------------------------------------------ */

enum { V_SOUND, V_MUSIC, V_VOICE, V_QUALITY, V_GAMMA, V_HUD, V_CENTER, V_PAUSE_BG, V_AIM, V_SHOT_QUALITY, V_CURSOR,
       V_VERTICAL, V_DEAD, V_PAD_STATUS, V_MENU_SCALE };

static void value_text(int slot, const char *text) { if (g_value[slot]) ui_set_text(g_value[slot], text); }

static void value_percent(int slot, int v)
{
	char text[16];
	fmt(text, "%d%%", v);
	value_text(slot, text);
}

static void set_slider(u32 id, int v) { WMtWindow *s = item(id); if (s) WMrSlider_SetValue(s, v); }
static void set_check(u32 id, int on) { WMtWindow *b = item(id); if (b) WMrCheckBox_SetCheck(b, on != 0); }

static const char *const g_qualityNames[QUALITY_MAX + 1] = { "Lowest", "Low", "Medium", "High", "Highest" };

static int hud_step(int pct) { return (pct - MO_HUD_SCALE_MIN) / MO_HUD_SCALE_STEP; }
static int sens_step(int t) { return clamp((t - MO_SENS_SLIDE_MIN + MO_SENS_SLIDE_STEP / 2) / MO_SENS_SLIDE_STEP, 0, MO_SENS_STEPS); }

static void show_center(void)
{
	set_slider(ID_CENTER, g_cur.mo[MO_HUD_CENTER] == MO_CENTER_43 ? hud_center_43_step(MO_CENTER_STEP)
	                                                               : g_cur.mo[MO_HUD_CENTER] / MO_CENTER_STEP);
	value_text(V_CENTER, mo_center_text(g_cur.mo[MO_HUD_CENTER]));
}

static void show_sens_field(void)
{
	char text[16];
	WMtWindow *f = item(ID_SENS_FIELD);
	if (!f) return;
	mo_sens_text(text, g_cur.mo[MO_SENS]);
	WMrMessage_Send(f, EFcMessage_SetText, (u32)text, 0);
}

static void show_status(void);

/* Menu UI Scale: 100% up to what this resolution fits, greyed out when 100% is all; a setting above
 * that shows, and works, as the most it fits. The range too: Apply changes what fits. */
static void show_menu_scale(void)
{
	int fit = menu_scale_fit(), menu = g_cur.mo[MO_MENU_SCALE] < fit ? g_cur.mo[MO_MENU_SCALE] : fit;
	WMtWindow *s = item(ID_MENU_SCALE);
	if (s) {
		WMrSlider_SetRange(s, 0, (fit - 100) / MO_MENU_SCALE_STEP);
		WMrWindow_SetEnabled(s, fit > 100);
	}
	set_slider(ID_MENU_SCALE, (menu - 100) / MO_MENU_SCALE_STEP);
	value_percent(V_MENU_SCALE, menu);
}

static void show_all(void)
{
	char text[16];
	g_refreshing = 1;
	set_slider(ID_SOUND, g_cur.vol[0]);
	set_slider(ID_MUSIC, g_cur.vol[1]);
	set_slider(ID_VOICE, g_cur.vol[2]);
	for (int c = 0; c < 3; c++) value_percent(V_SOUND + c, g_cur.vol[c]);
	set_check(ID_SUBTITLES, g_cur.subtitles);
	for (int i = 0; i < 3; i++) set_check(ID_PAUSE_KEEP + i, g_cur.pause_music == i);

	if (item(ID_RES)) WMrPopupMenu_SetSelection(item(ID_RES), (u32)g_cur.res);
	set_slider(ID_QUALITY, g_cur.quality);
	value_text(V_QUALITY, g_qualityNames[clamp(g_cur.quality, 0, QUALITY_MAX)]);
	set_slider(ID_GAMMA, g_cur.gamma);
	value_percent(V_GAMMA, g_cur.gamma);
	set_slider(ID_HUD, hud_step(g_cur.mo[MO_HUD_SCALE]));
	value_percent(V_HUD, g_cur.mo[MO_HUD_SCALE]);
	show_center();
	set_slider(ID_PAUSE_BG, g_cur.mo[MO_PAUSE_BG]);
	value_percent(V_PAUSE_BG, g_cur.mo[MO_PAUSE_BG]);
	set_slider(ID_CURSOR, (g_cur.mo[MO_CURSOR] - MO_CURSOR_MIN) / MO_CURSOR_STEP);
	value_percent(V_CURSOR, g_cur.mo[MO_CURSOR]);
	show_menu_scale();
	set_check(ID_FPS, g_cur.mo[MO_SHOW_FPS]);
	set_check(ID_SKIP_STOCK, g_cur.mo[MO_SKIP_STOCK]);
	set_check(ID_MENU_REDRAW, g_cur.mo[MO_MENU_REDRAW]);
	set_check(ID_MENU_SMOOTH, g_cur.mo[MO_MENU_SMOOTH]);

	set_slider(ID_SENS, sens_step(g_cur.mo[MO_SENS]));
	show_sens_field();
	set_check(ID_INVERT, g_cur.invert);
	if (item(ID_PAD)) WMrPopupMenu_SetSelection(item(ID_PAD), (u32)g_cur.pad.pad);
	set_check(ID_PAD_INVERT, g_cur.pad.invert);
	set_check(ID_FINE, g_cur.pad.fine_aim);
	set_check(ID_SOUTHPAW, g_cur.pad.southpaw);
	set_slider(ID_AIM, g_cur.pad.aim);
	fmt(text, "%d", g_cur.pad.aim);
	value_text(V_AIM, text);
	set_slider(ID_VERTICAL, (g_cur.pad.vertical - 10) / 5);
	value_percent(V_VERTICAL, g_cur.pad.vertical);
	set_slider(ID_DEAD, g_cur.pad.dead_zone - 5);
	value_percent(V_DEAD, g_cur.pad.dead_zone);

	if (item(ID_DIFFICULTY)) WMrPopupMenu_SetSelection(item(ID_DIFFICULTY), (u32)g_cur.difficulty);
	set_check(ID_LAGOMETER, g_cur.lagometer);
	set_check(ID_CLOAK, g_cur.cloak);

	for (int i = 0; i < 3; i++) set_check(ID_FMT_JPEG + i, g_cur.shot_format == i);
	set_slider(ID_SHOT_QUALITY, g_cur.shot_quality);
	fmt(text, "%d", g_cur.shot_quality);
	value_text(V_SHOT_QUALITY, text);
	if (item(ID_SHOT_QUALITY)) WMrWindow_SetEnabled(item(ID_SHOT_QUALITY), g_cur.shot_format == SHOT_JPEG);
	set_check(ID_TEST_BUILD, g_cur.test);
	g_refreshing = 0;
	show_status();
}

/* ---- The key table ----------------------------------------------------------------------------- */

/* Rows: a heading, Oni's actions, a heading, Arklite's keys. Item data: the row's index here. */
#define KEY_ROWS_ONI   (1 + oni_actions())
#define KEY_ROWS       (KEY_ROWS_ONI + 1 + AK_COUNT)
#define COL_KEY        168      /* the key columns in the row (the list is about 370 px inside) */
#define COL_KEY2       258
#define COL_W          88
#define SCROLLBAR_W    18

static int g_capRow = -1, g_capSlot, g_capArmed, g_capGuard;
static int g_capPad;   /* the capture is the controller table's */
static char g_capNote[96];

static int row_oni(int row) { return row >= 1 && row < KEY_ROWS_ONI ? row - 1 : -1; }
static int row_ak(int row) { return row > KEY_ROWS_ONI && row < KEY_ROWS ? row - KEY_ROWS_ONI - 1 : -1; }

static void draw_key_row(u32 p2)
{
	u32 row = *(const u32 *)(p2 + 0x1c);   /* the item data */
	int o = row_oni((int)row), a = row_ak((int)row);
	char key[32];

	if (row == 0 || row == (u32)KEY_ROWS_ONI) {
		ui_list_draw_text(p2, 0, 360, row ? "Arklite (Arklite.ini)" : "Oni (key_config.txt)", UI_BLUE);
		return;
	}
	ui_list_draw_text(p2, 0, COL_KEY - 6, o >= 0 ? oni_action_label(o) : ak_label(a), UI_ORANGE);
	for (int s = 0; s < (o >= 0 ? 2 : 1); s++) {
		int x = s ? COL_KEY2 : COL_KEY;
		if (!g_capPad && g_capRow == (int)row && g_capSlot == s) {
			ui_list_draw_text(p2, x, COL_W, "Press a key...", WHITE);
			continue;
		}
		key_label(o >= 0 ? g_cur.oni[o][s] : g_cur.ak[a], key);
		ui_list_draw_text(p2, x, COL_W, key[0] ? key : "-", key[0] ? UI_ORANGE : 0xff808080u);
	}
}

/* The controller's buttons table: a row per action, its buttons (the inputs mapped to it, the
 * first two) in two columns; item data = row */
static const struct { u8 bit; const char *label; } g_padRows[] = {
	{ 27, "Jump" }, { 28, "Crouch" }, { 29, "Punch" }, { 30, "Kick" }, { 31, "Block" }, { 32, "Walk" },
	{ 33, "Action" }, { 34, "Use hypo" }, { 35, "Reload" }, { 36, "Swap weapon" }, { 37, "Drop" },
	{ 38, "Fire (or punch)" }, { 39, "Alternate fire (or kick)" }, { 40, "Crouch (fire 3)" },
};
#define PAD_ROWS ((int)(sizeof g_padRows / sizeof g_padRows[0]))
static const char *const g_padLabels[PAD_INPUTS] = {
	[PAD_A] = "A", [PAD_B] = "B", [PAD_X] = "X", [PAD_Y] = "Y", [PAD_LB] = "LB", [PAD_RB] = "RB", [PAD_LT] = "LT",
	[PAD_RT] = "RT", [PAD_L3] = "L3", [PAD_R3] = "R3", [PAD_BACK] = "Back", [PAD_START] = "Start",
	[PAD_UP] = "D-pad up", [PAD_DOWN] = "D-pad down", [PAD_LEFT] = "D-pad left", [PAD_RIGHT] = "D-pad right",
};
static WMtWindow *g_padList;

/* The slot'th input (0 or 1) mapped to the row's action, -1 for none */
static int pad_slot(int row, int slot)
{
	for (int i = 0; i < PAD_INPUTS; i++)
		if (g_cur.pad.map[i] == g_padRows[row].bit && !slot--) return i;
	return -1;
}

static void draw_pad_row(u32 p2)
{
	u32 row = *(const u32 *)(p2 + 0x1c);
	if (row >= (u32)PAD_ROWS) return;
	ui_list_draw_text(p2, 0, COL_KEY - 6, g_padRows[row].label, UI_ORANGE);
	for (int s = 0; s < 2; s++) {
		int x = s ? COL_KEY2 : COL_KEY, in = pad_slot((int)row, s);
		if (g_capPad && g_capRow == (int)row && g_capSlot == s) ui_list_draw_text(p2, x, COL_W, "Press a button...", WHITE);
		else ui_list_draw_text(p2, x, COL_W, in >= 0 ? g_padLabels[in] : "-", in >= 0 ? UI_ORANGE : 0xff808080u);
	}
}

static void capture_end(void)
{
	g_capRow = -1;
	g_capArmed = 0;
	g_capGuard = 1;   /* until every key is up: nothing reaches the dialog */
}

int options_capturing(void) { return g_dialog && (g_capRow >= 0 || g_capGuard); }

/* code into the row's slot; it leaves every other cell that had it */
static void capture_take(int row, int slot, u8 code)
{
	int o = row_oni(row), a = row_ak(row);
	for (int i = 0; i < oni_actions(); i++) {
		if (g_cur.oni[i][1] == code) g_cur.oni[i][1] = 0;
		if (g_cur.oni[i][0] == code) { g_cur.oni[i][0] = g_cur.oni[i][1]; g_cur.oni[i][1] = 0; }
	}
	for (int k = 0; k < AK_COUNT; k++) if (g_cur.ak[k] == code) g_cur.ak[k] = 0;
	if (o >= 0) {
		if (slot && !g_cur.oni[o][0]) slot = 0;
		g_cur.oni[o][slot] = code;
	} else if (a >= 0) {
		g_cur.ak[a] = code;
	}
}

static int any_key_down(void)
{
	for (int v = 1; v < 255; v++) if (GetAsyncKeyState(v) & 0x8000) return 1;
	return 0;
}

static void save_changes(void);

/* The controller table waits for a button: Esc (keyboard) gives up, Delete or Backspace clears the
 * cell, a button or trigger on player 2's controller takes it (and leaves the action it had) */
static void capture_pad_frame(void)
{
	int down = players_pad_inputs(g_cur.pad.pad), key_esc = (GetAsyncKeyState(0x1b) & 0x8000) != 0;
	int key_clear = (GetAsyncKeyState(0x08) & 0x8000) || (GetAsyncKeyState(0x2e) & 0x8000);
	int old = pad_slot(g_capRow, g_capSlot);

	if (!g_capArmed) {   /* the click, and any button held, let go first */
		if (!any_key_down() && down <= 0) g_capArmed = 1;
		return;
	}
	if (down < 0 && !key_esc && !key_clear) {
		str_cpy(g_capNote, sizeof g_capNote, "The controller isn't connected.");
		capture_end();
		show_status();
		return;
	}
	if (key_esc) {
		g_capNote[0] = 0;
	} else if (key_clear) {
		if (old >= 0) g_cur.pad.map[old] = 0;
		g_capNote[0] = 0;
		save_changes();
	} else if (down > 0) {
		int in = 0;
		while (!(down >> in & 1)) in++;
		if (old >= 0 && old != in) g_cur.pad.map[old] = 0;
		g_cur.pad.map[in] = g_padRows[g_capRow].bit;
		g_capNote[0] = 0;
		save_changes();
	} else {
		return;
	}
	capture_end();
	show_status();
}

static void capture_frame(void)
{
	static int lmb_was;
	int lmb = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;

	if (g_capGuard && g_capRow < 0) {
		if (!any_key_down()) g_capGuard = 0;
		lmb_was = lmb;
		return;
	}
	if (g_capRow >= 0 && g_capPad) {
		capture_pad_frame();
		lmb_was = lmb;
		return;
	}
	if (g_capRow >= 0) {
		if (!g_capArmed) {   /* the click that started it is let go first */
			if (!any_key_down()) g_capArmed = 1;
			lmb_was = lmb;
			return;
		}
		for (int v = 1; v < 255; v++) {
			u8 code;
			if (v == 0x10 || v == 0x11 || v == 0x12) continue;   /* (left and right ones come as their own) */
			if (!(GetAsyncKeyState(v) & 0x8000)) continue;
			if (v == 0x1b) {
				g_capNote[0] = 0;
			} else if (v == 0x08 || v == 0x2e) {
				int o = row_oni(g_capRow), a = row_ak(g_capRow);
				if (o >= 0) {
					g_cur.oni[o][g_capSlot] = 0;
					if (!g_capSlot) { g_cur.oni[o][0] = g_cur.oni[o][1]; g_cur.oni[o][1] = 0; }
				} else if (a >= 0) {
					g_cur.ak[a] = 0;
				}
				g_capNote[0] = 0;
				save_changes();
			} else if (!(code = key_from_vk((u32)v))) {
				str_cpy(g_capNote, sizeof g_capNote, "Oni can't use that key.");
			} else if (row_ak(g_capRow) >= 0 && code <= 4) {
				str_cpy(g_capNote, sizeof g_capNote, "Arklite's keys take keyboard keys only.");
			} else {
				capture_take(g_capRow, g_capSlot, code);
				g_capNote[0] = 0;
				save_changes();
			}
			capture_end();
			if (g_keys) WMrWindow_SetVisible(g_keys, 1);   /* (repaints the rows) */
			show_status();
			break;
		}
		lmb_was = lmb;
		return;
	}

	/* a click let go on a key cell starts a capture */
	if (lmb_was && !lmb && g_keys && g_page == PAGE_INPUT && WIN_VISIBLE(g_keys)) {
		short local[2];
		if (WMrWindow_GlobalToLocal(g_keys, WMgCursorPosition, local) && local[0] >= 0 && local[1] >= 0 &&
		    local[0] < WIN_W(g_keys) - SCROLLBAR_W && local[1] < WIN_H(g_keys)) {
			int sel = (int)WMrMessage_Send(g_keys, LBcMessage_GetSelection, 0, 0);
			int x = local[0] - 3, slot = x >= COL_KEY2 ? 1 : x >= COL_KEY ? 0 : -1;
			if (sel >= 0 && sel < KEY_ROWS && (row_oni(sel) >= 0 || row_ak(sel) >= 0) && slot >= 0 &&
			    !(row_ak(sel) >= 0 && slot == 1)) {
				g_capRow = sel;
				g_capSlot = slot;
				g_capPad = 0;
				g_capArmed = 0;
				g_capNote[0] = 0;
				show_status();
			}
		}
	}
	/* ...or on the controller table's */
	if (lmb_was && !lmb && g_padList && g_page == PAGE_CONTROLLER && WIN_VISIBLE(g_padList)) {
		short local[2];
		if (WMrWindow_GlobalToLocal(g_padList, WMgCursorPosition, local) && local[0] >= 0 && local[1] >= 0 &&
		    local[0] < WIN_W(g_padList) - SCROLLBAR_W && local[1] < WIN_H(g_padList)) {
			int sel = (int)WMrMessage_Send(g_padList, LBcMessage_GetSelection, 0, 0);
			int x = local[0] - 3, slot = x >= COL_KEY2 ? 1 : x >= COL_KEY ? 0 : -1;
			if (sel >= 0 && sel < PAD_ROWS && slot >= 0) {
				if (players_pad_inputs(g_cur.pad.pad) < 0) {
					fmt(g_capNote, "Controller %d isn't connected.", g_cur.pad.pad + 1);
				} else {
					if (slot == 1 && pad_slot(sel, 0) < 0) slot = 0;
					g_capRow = sel;
					g_capSlot = slot;
					g_capPad = 1;
					g_capArmed = 0;
					g_capNote[0] = 0;
				}
				show_status();
			}
		}
	}
	lmb_was = lmb;
}

/* ---- Status line ------------------------------------------------------------------------------- */

static void show_status(void)
{
	char text[128];
	if (!g_status) return;
	if (g_capRow >= 0 && g_capPad) {
		fmt(text, "Press a button for %s (Esc: cancel, Delete: clear).", g_padRows[g_capRow].label);
	} else if (g_capRow >= 0) {
		int o = row_oni(g_capRow);
		fmt(text, "Press a key for %s (Esc: cancel, Delete: clear).", o >= 0 ? oni_action_label(o) : ak_label(row_ak(g_capRow)));
	} else if (g_capNote[0]) {
		str_cpy(text, sizeof text, g_capNote);
	} else if (g_cur.res != current_mode()) {
		str_cpy(text, sizeof text, "Apply (Display) switches to the chosen resolution.");
	} else {
		text[0] = 0;
	}
	ui_set_text_fit(g_status, text);
	if (item(ID_APPLY)) WMrWindow_SetEnabled(item(ID_APPLY), g_cur.res != current_mode());
}

/* ---- Pages ------------------------------------------------------------------------------------- */

/* The tab last shown opens first next time, for as long as Oni runs (not saved: each start opens
 * on Display) */
static int g_lastPage = PAGE_DISPLAY;

static void show_page(int page)
{
	if (PAGE_OFF(page)) page = PAGE_DISPLAY;
	WMrWindow_SetFocus(g_dialog);   /* a field being edited is done before it hides */
	if (g_capRow >= 0) capture_end();
	for (int p = 0; p < PAGES; p++)
		for (int i = 0; i < g_pageN[p]; i++) WMrWindow_SetVisible(g_pageWin[p][i], p == page);
	g_page = page;
	WMrDialog_CheckRadio(g_dialog, ID_TAB, ID_TAB + PAGES - 1, ID_TAB + (u32)page);
	for (int p = 0; p < PAGES; p++) if (g_tabs[p]) WIN_TEXTCOLOR(g_tabs[p]) = PAGE_OFF(p) ? UI_GRAY : p == page ? WHITE : UI_ORANGE;
	if (g_pageTitle) ui_set_text(g_pageTitle, g_pageNames[page]);
	show_status();
}

/* An outline's eight edge parts without its middle (the fill). DCrDraw_PartSpec (0x4698b0) walks
 * the parts a column at a time and moves down only past a part it draws, so asking for every part
 * but the middle drew the middle column's bottom edge right under its top one. Instead: the left
 * and right columns with the middle top (the right column is placed past the middle only when a
 * middle part is drawn), then the middle bottom alone, put where the full outline has it. The
 * edge sizes are the drawer's own: its prepared part data (0x4242c0, ECX *0x659ae0, EDX the part)
 * +0x120 left width, +0x122 right width, +0x124 top height, +0x126 bottom height. */
#define PS_LEFT_COLUMN   0x007
#define PS_MIDDLE_TOP    0x008
#define PS_MIDDLE_BOTTOM 0x020
#define PS_RIGHT_COLUMN  0x1c0
#define PSrPartSpec_Prepared ((u8 *(ONI_FC *)(u32, void *))0x4242c0)
#define PSgPreparedTable     (*(u32 *)0x659ae0)

static void outline_edges(void *dc, void *outline, int w, int h)
{
	short at[2] = { 0, 0 };
	u8 *d = PSrPartSpec_Prepared(PSgPreparedTable, outline);
	int left, top, bottom;

	DCrDrawPart(dc, outline, PS_LEFT_COLUMN | PS_MIDDLE_TOP | PS_RIGHT_COLUMN, at, w, h, 0xff);
	if (!d) return;
	left = *(u16 *)(d + 0x120);
	top = *(u16 *)(d + 0x124);
	bottom = *(u16 *)(d + 0x126);
	if (w < left + *(u16 *)(d + 0x122) || h < top + bottom) return;   /* (the drawer shrinks the edges then) */
	at[0] = (short)left;
	at[1] = (short)(h - bottom);
	DCrDrawPart(dc, outline, PS_MIDDLE_BOTTOM, at, w, h, 0xff);
}

/* The two frames, one layer of fill everywhere (as Oni's own Options frames).
 *
 * The outline art (ps_oniUI_outline, TXMPnavi) is black at alpha 160 inside its border lines, in
 * its middle part (the fill) and in its eight edge parts alike, and transparent outside the lines:
 * the top 9 rows of the top edge, the last 3 columns of the right edge, the last 2 rows of the
 * bottom edge (texels: columns 1-46 left, 47-88 right; rows 1-51 top, 53-92 bottom; the lines
 * are texels 1-3 left, 10-12 top, 83-85 right, 86-90 bottom). Drawn the stock way, the page frame's
 * fill lay on the big frame's: twice as dark there (and the edge parts carry fill too, so leaving
 * out the page frame's middle still left dark bands).
 *
 * So the page frame is drawn whole, Oni's way, and the big frame is drawn with its fill only
 * outside the page frame's lines (its eight edges, then the middle part alone as rectangles
 * around the page frame). The page frame is sized so its fill ends where the big frame's edge
 * fill starts and its transparent margins lie on the big frame's fill: no part of the dialog
 * gets two layers, and none gets none. */
#define PS_MIDDLE_MIDDLE 0x10   /* the outline's fill alone, stretched over the rectangle */
#define IN_LEFT   3             /* the page frame's lines, from its edges: what the big frame fills under */
#define IN_TOP    12
#define IN_RIGHT(r)  ((r) - 36)  /* right edge r = 42 texels: 3 transparent + 3 line */
#define IN_BOTTOM(b) ((b) - 33)  /* bottom edge b = 40 texels: 2 transparent + 5 line */
static WMtWindow *g_big;
static WMtProc g_boxProc;

static void fill_rect(void *dc, void *outline, int x0, int y0, int x1, int y1)
{
	short at[2];
	if (x1 <= x0 || y1 <= y0) return;
	at[0] = (short)x0;
	at[1] = (short)y0;
	DCrDrawPart(dc, outline, PS_MIDDLE_MIDDLE, at, x1 - x0, y1 - y0, 0xff);
}

static u32 ONI_FC frame_proc(WMtWindow *w, u32 msg, u32 p1, u32 p2)
{
	u8 *ui, *d;
	void *outline, *dc;

	if (!w || w != g_big || msg != WMcMessage_Paint || !(ui = ONiUI_GetContext()) || !(outline = *(void **)(ui + UI_OUTLINE)) ||
	    !(d = PSrPartSpec_Prepared(PSgPreparedTable, outline)))
		return g_boxProc(w, msg, p1, p2);
	if ((dc = DCrDraw_Begin(w))) {
		int bw = WIN_W(w), bh = WIN_H(w), l = *(u16 *)(d + 0x120), r = *(u16 *)(d + 0x122);
		int t = *(u16 *)(d + 0x124), b = *(u16 *)(d + 0x126);
		/* the page frame's inside (within its lines), in the big frame's coordinates */
		int ix0 = FRAME_X + IN_LEFT - WIN_X(w), iy0 = FRAME_Y + IN_TOP - WIN_Y(w);
		int ix1 = FRAME_X + FRAME_W - IN_RIGHT(r) - WIN_X(w), iy1 = FRAME_Y + FRAME_H - IN_BOTTOM(b) - WIN_Y(w);
		int mx0 = l, my0 = t, mx1 = bw - r, my1 = bh - b;   /* the big frame's middle */
		outline_edges(dc, outline, bw, bh);
		if (ix0 < mx0) ix0 = mx0;
		if (iy0 < my0) iy0 = my0;
		if (ix1 > mx1) ix1 = mx1;
		if (iy1 > my1) iy1 = my1;
		fill_rect(dc, outline, mx0, my0, mx1, iy0);   /* above the page frame */
		fill_rect(dc, outline, mx0, iy1, mx1, my1);   /* under it */
		fill_rect(dc, outline, mx0, iy0, ix0, iy1);   /* left of it */
		fill_rect(dc, outline, ix1, iy0, mx1, iy1);   /* right of it */
		DCrDraw_End(dc, w);
	}
	return 0;
}

static void frames_install(WMtWindow *big)
{
	g_big = big;
	ui_class_wrap(big, frame_proc, (void **)&g_boxProc);   /* (mp_menu.c: never a loop with the Host page's shade) */
	{
		u8 *ui = ONiUI_GetContext(), *d = 0;
		void *outline = ui ? *(void **)(ui + UI_OUTLINE) : 0;
		if (outline) d = PSrPartSpec_Prepared(PSgPreparedTable, outline);
		if (d) log_msg("options: outline edges %u, %u, %u, %u (left, right, top, bottom)", *(u16 *)(d + 0x120),
		               *(u16 *)(d + 0x122), *(u16 *)(d + 0x124), *(u16 *)(d + 0x126));
	}
}

static int is_frame(WMtWindow *w, int y) { return WIN_X(w) == 5 && WIN_W(w) == 300 && WIN_Y(w) == y; }

static void build_audio(void)
{
	static const char *const names[3] = { "Sound Volume:", "Music Volume:", "Voice Volume:" };
	static const u32 ids[3] = { ID_SOUND, ID_MUSIC, ID_VOICE };
	g_building = PAGE_AUDIO;
	for (int c = 0; c < 3; c++) {
		label(names[c], LABEL_X, ROW_Y(c), LABEL_W);
		stock(ids[c], CONTROL_X, ROW_Y(c), SLIDER_W, ROW_H);
		g_value[V_SOUND + c] = label("", VALUE_X, ROW_Y(c), VALUE_W);
	}
	ui_set_text(stock(ID_SUBTITLES, LABEL_X, ROW_Y(3) + 5, CHECK_W, ROW_H), "Subtitles");   /* (Oni's says "On") */
	header("When Game Pauses", ROW_Y(5) - 5);
	checkbox("Keep playing level music", ID_PAUSE_KEEP, LABEL_X, ROW_Y(6) - 5, CHECK_W);
	checkbox("Play Main Theme (original)", ID_PAUSE_THEME, LABEL_X, ROW_Y(7) - 5, CHECK_W);
	checkbox("Silence", ID_PAUSE_SILENCE, LABEL_X, ROW_Y(8) - 5, CHECK_W);
}

static void build_display(void)
{
	g_building = PAGE_DISPLAY;
	label("Resolution:", LABEL_X, ROW_Y(0), LABEL_W);
	{
		WMtWindow *res = stock(ID_RES, CONTROL_X, ROW_Y(0), 205, 0);
		if (res) {
			WIN_STYLE(res) |= PMcStyle_NoResize;
			ui_popup_backing(res);
		}
	}
	label("Quality:", LABEL_X, ROW_Y(1), LABEL_W);
	stock(ID_QUALITY, CONTROL_X, ROW_Y(1), SLIDER_W, ROW_H);
	g_value[V_QUALITY] = label("", VALUE_X, ROW_Y(1), VALUE_W);
	label("Gamma:", LABEL_X, ROW_Y(2), LABEL_W);
	stock(ID_GAMMA, CONTROL_X, ROW_Y(2), SLIDER_W, ROW_H);
	g_value[V_GAMMA] = label("", VALUE_X, ROW_Y(2), VALUE_W);
	/* UI/HUD: a blue header a little under Gamma (like Audio's "When Game Pauses"), its rows under it */
#define UI_Y(n) (ROW_Y(n) + 10)
	header("UI/HUD", UI_Y(3));
	label("HUD Scaling:", LABEL_X, UI_Y(4), LABEL_W);
	slider(ID_HUD, UI_Y(4), 0, (MO_HUD_SCALE_MAX - MO_HUD_SCALE_MIN) / MO_HUD_SCALE_STEP, V_HUD);
	label("HUD Centering:", LABEL_X, UI_Y(5), LABEL_W);
	slider(ID_CENTER, UI_Y(5), 0, 100 / MO_CENTER_STEP, V_CENTER);
	label("Pause Background:", LABEL_X, UI_Y(6), LABEL_W);
	slider(ID_PAUSE_BG, UI_Y(6), 0, 100, V_PAUSE_BG);
	label("Cursor Scale:", LABEL_X, UI_Y(7), LABEL_W);
	slider(ID_CURSOR, UI_Y(7), 0, (MO_CURSOR_MAX - MO_CURSOR_MIN) / MO_CURSOR_STEP, V_CURSOR);
	/* Menu UI Scale (menu_scale.c): its range and greying from what fits, in show_menu_scale */
	label("Menu UI Scale:", LABEL_X, UI_Y(8), LABEL_W);
	slider(ID_MENU_SCALE, UI_Y(8), 0, (menu_scale_fit() - 100) / MO_MENU_SCALE_STEP, V_MENU_SCALE);
	/* (narrow: its row sits level with Apply, which starts at x VALUE_X + VALUE_W - 25 - BUTTON_W) */
	checkbox("Show FPS", ID_FPS, LABEL_X, UI_Y(9), VALUE_X + VALUE_W - 25 - BUTTON_W - 10 - LABEL_X);
#undef UI_Y
	/* Apply: only the resolution waits for it; full size, at the frame's bottom right (where the
	 * user placed it, 2026-11-22: its right edge 25 left of the value column's end, 3 higher than
	 * just above the frame's bottom line) */
	page_add(ui_add(g_dialog, g_row, g_close, 0, ~0u, "Apply", ID_APPLY, VALUE_X + VALUE_W - 25 - BUTTON_W,
	                FRAME_Y + FRAME_H - 7 - 6 - BUTTON_H, BUTTON_W, BUTTON_H));
}

static void build_input(void)
{
	g_building = PAGE_INPUT;
	label("Mouse sensitivity:", LABEL_X, ROW_Y(0), LABEL_W);
	{
		WMtWindow *s = ui_add(g_dialog, g_row, g_slider, 0, ~0u, "", ID_SENS, CONTROL_X, ROW_Y(0), SLIDER_W, ROW_H);
		char text[16];
		if (s) WMrSlider_SetRange(s, 0, MO_SENS_STEPS);
		page_add(s);
		mo_sens_text(text, g_cur.mo[MO_SENS]);
		page_add(ui_field_decimal(g_dialog, g_row, g_font, ID_SENS_FIELD, VALUE_X, ROW_Y(0), 51, 5, text));
	}
	ui_set_text(stock(ID_INVERT, LABEL_X, ROW_Y(1), CHECK_W, ROW_H), "Invert mouse");

	/* the key table: its heading and column names, the list (owner-drawn rows, item data = row) */
	header("Key bindings", ROW_Y(2) + 3);
	label("Key", HEADER_X - 10 + 3 + COL_KEY, ROW_Y(2) + 3, COL_W);
	label("Second key", HEADER_X - 10 + 3 + COL_KEY2, ROW_Y(2) + 3, COL_W + 20);
	g_keys = ui_add(g_dialog, g_row, g_font, WMcClass_ListBox, LBcStyle_Strings | LBcStyle_OwnerDraw | LBcStyle_ScrollBar,
	                "", ID_KEYS, HEADER_X - 10, ROW_Y(3) + 2, 369, FRAME_Y + FRAME_H - 11 - (ROW_Y(3) + 2));   /* (to the frame's bottom) */
	if (g_keys) {
		for (int r = 0; r < KEY_ROWS; r++) {
			u32 index = WMrMessage_Send(g_keys, LBcMessage_AddString, (u32)"", 0);
			WMrMessage_Send(g_keys, LBcMessage_SetItemData, (u32)r, index);
		}
	}
	page_add(g_keys);

}

/* Player 2's controller (players.c) */
static void build_controller(void)
{
	g_building = PAGE_CONTROLLER;
	label("Controller:", LABEL_X, ROW_Y(0), LABEL_W);
	{
		WMtWindow *diff = WMrDialog_GetItemByID(g_dialog, ID_DIFFICULTY);
		WMtWindow *pad = diff ? ui_add(g_dialog, g_row, diff, 0, WIN_STYLE(diff) | PMcStyle_NoResize | PMcStyle_BuildAtRuntime,
		                               "", ID_PAD, CONTROL_X, ROW_Y(0), 112, WIN_H(diff)) : 0;
		if (pad) {
			WMrPopupMenu_Reset(pad);
			for (u32 i = 0; i < 4; i++) {
				char text[16];
				fmt(text, "Controller %u", i + 1);
				WMrPopupMenu_AppendItem(pad, i, text);
			}
			ui_popup_backing(pad);
		}
		page_add(pad);
	}
	g_value[V_PAD_STATUS] = label("", CONTROL_X + 118, ROW_Y(0), VALUE_X + VALUE_W - CONTROL_X - 118);   /* (110: "Not connected" on one line) */
	label("Aim speed:", LABEL_X, ROW_Y(1), LABEL_W);
	slider(ID_AIM, ROW_Y(1), 1, 20, V_AIM);
	label("Vertical aim:", LABEL_X, ROW_Y(2), LABEL_W);
	slider(ID_VERTICAL, ROW_Y(2), 0, (100 - 10) / 5, V_VERTICAL);
	label("Dead zone:", LABEL_X, ROW_Y(3), LABEL_W);
	slider(ID_DEAD, ROW_Y(3), 0, 50 - 5, V_DEAD);
	checkbox("Invert Y", ID_PAD_INVERT, LABEL_X, ROW_Y(4), 150);
	checkbox("Fine aim near the center", ID_FINE, CONTROL_X, ROW_Y(4), VALUE_X + VALUE_W - CONTROL_X);
	checkbox("Left-handed: move with the right stick", ID_SOUTHPAW, LABEL_X, ROW_Y(5), CHECK_W);

	/* the buttons: the same table as the keys' */
	header("Buttons", ROW_Y(6) + 3);
	label("Button", HEADER_X - 10 + 3 + COL_KEY, ROW_Y(6) + 3, COL_W);
	label("Second button", HEADER_X - 10 + 3 + COL_KEY2, ROW_Y(6) + 3, COL_W + 20);
	g_padList = ui_add(g_dialog, g_row, g_font, WMcClass_ListBox, LBcStyle_Strings | LBcStyle_OwnerDraw | LBcStyle_ScrollBar,
	                   "", ID_PAD_LIST, HEADER_X - 10, ROW_Y(7) + 2, 369, FRAME_Y + FRAME_H - 11 - (ROW_Y(7) + 2));
	if (g_padList)
		for (int r = 0; r < PAD_ROWS; r++) {
			u32 index = WMrMessage_Send(g_padList, LBcMessage_AddString, (u32)"", 0);
			WMrMessage_Send(g_padList, LBcMessage_SetItemData, (u32)r, index);
		}
	page_add(g_padList);
}

/* "Connected" or not, next to the controller's number (the frame hook, twice a second) */
static void pad_status(void)
{
	static u32 last;
	u32 now = GetTickCount();
	if (!g_value[V_PAD_STATUS] || (now - last < 500 && last)) return;
	last = now;
	value_text(V_PAD_STATUS, players_pad_inputs(g_cur.pad.pad) >= 0 ? "Connected" : "Not connected");
}

static void build_gameplay(void)
{
	g_building = PAGE_GAMEPLAY;
	header("Single player", ROW_Y(0) - 3);
	label("Difficulty:", LABEL_X, ROW_Y(1) - 3, LABEL_W);
	{
		WMtWindow *d = stock(ID_DIFFICULTY, CONTROL_X, ROW_Y(1) - 3, 140, 0);
		if (d) {
			WIN_STYLE(d) |= PMcStyle_NoResize;
			ui_popup_backing(d);
		}
	}
	header("Multiplayer", ROW_Y(3) - 3);
	checkbox("Show lag-o-meter", ID_LAGOMETER, LABEL_X, ROW_Y(4) - 3, CHECK_W);
	checkbox("Use original invisibility shader", ID_CLOAK, LABEL_X, ROW_Y(5) - 3, CHECK_W);
}

static void build_other(void)
{
	char desc[64], text[96];
	g_building = PAGE_OTHER;
	header("Screenshots", ROW_Y(0) - 3);
	label("Format:", LABEL_X, ROW_Y(1) - 3, LABEL_W);
	checkbox("JPEG", ID_FMT_JPEG, CONTROL_X, ROW_Y(1) - 3, 70);
	checkbox("PNG", ID_FMT_PNG, CONTROL_X + 75, ROW_Y(1) - 3, 70);
	checkbox("BMP", ID_FMT_BMP, CONTROL_X + 150, ROW_Y(1) - 3, 70);
	label("Quality (JPEG):", LABEL_X, ROW_Y(2) - 3, LABEL_W);
	slider(ID_SHOT_QUALITY, ROW_Y(2) - 3, 1, 10, V_SHOT_QUALITY);
	{   /* a row's gap between sections; with the test build's section too, a smaller one */
		int test = test_build_installed(desc, sizeof desc), y = ROW_Y(4) - 3, gap = test ? 4 : 25;
		header("Options menu", y);
		checkbox("Skip original options page", ID_SKIP_STOCK, LABEL_X, y + 25, CHECK_W);
		y += 50 + gap;
		header("Menu UI Scale", y);
		checkbox("Redraw scaled menu pictures", ID_MENU_REDRAW, LABEL_X, y + 25, CHECK_W);
		checkbox("Smooth scaled background pictures", ID_MENU_SMOOTH, LABEL_X, y + 50, CHECK_W);
		y += 75 + gap;
		if (test) {
			header("Test build", y);
			fmt(text, "Test build %s (from the next start)", desc[0] ? desc : "(no build.txt)");
			checkbox(text, ID_TEST_BUILD, LABEL_X, y + 25, CHECK_W);
		}
	}
}

static void frame_hook(void)
{
	ui_frame_hook_call(g_hookOld);
	ui_fields_frame();
	if (g_dialog) {
		capture_frame();
		pad_status();
	}
}

static void options_init(WMtWindow *dialog)
{
	WMtWindow *close = WMrDialog_GetItemByID(dialog, ID_BACK);
	WMtWindow *frame[3] = { 0, 0, 0 }, *picture = 0, *hidden[64], *w;
	u32 n = 0;

	g_dialog = 0;
	g_row = g_font = g_headerFont = g_titleFont = g_check = g_slider = g_close = 0;
	g_pageTitle = g_status = g_keys = g_padList = g_big = 0;
	g_capPad = 0;
	memset(g_tabs, 0, sizeof g_tabs);
	memset(g_value, 0, sizeof g_value);
	memset(g_pageN, 0, sizeof g_pageN);
	g_capRow = -1;
	g_capGuard = g_capArmed = 0;
	g_capNote[0] = 0;
	g_nSliders = 0;

	{   /* Oni's controls to copy from: "Quality:" (precedes every frame), the blue "Graphics", the
	     * title, a checkbox, a slider */
		WMtWindow *row = 0, *head = 0, *title = 0;
		for (w = WIN_FIRSTCHILD(dialog); w; w = WIN_NEXT(w)) {
			if (WIN_X(w) == 30 && WIN_Y(w) == 65) row = w;
			else if (WIN_X(w) == 50 && WIN_Y(w) == 35) head = w;
			else if (WIN_X(w) == 5 && WIN_Y(w) == 10) title = w;
		}
		g_row = g_font = row;
		g_headerFont = head;
		g_titleFont = title;
		g_check = WMrDialog_GetItemByID(dialog, ID_SUBTITLES);
		g_slider = WMrDialog_GetItemByID(dialog, ID_GAMMA);
		if (!g_slider) g_slider = WMrDialog_GetItemByID(dialog, ID_SOUND);
	}
	for (w = WIN_FIRSTCHILD(dialog); w; w = WIN_NEXT(w)) {
		if (is_frame(w, 50)) frame[0] = w;
		else if (is_frame(w, 175)) frame[1] = w;
		else if (is_frame(w, 290)) frame[2] = w;
		else if (WIN_X(w) == 0 && WIN_Y(w) == 0) picture = w;
	}
	if (!close || !g_row || !g_headerFont || !g_titleFont || !g_check || !g_slider || !frame[0] || !frame[1] || !frame[2]) {
		log_msg("options: Oni's Options dialog isn't as expected, left as it is");
		return;
	}
	g_dialog = dialog;
	g_close = close;
	values_read(&g_saved);
	g_cur = g_saved;

	/* everything Oni put there goes, except the picture, the frames and the controls the pages take */
	for (w = WIN_FIRSTCHILD(dialog); w; w = WIN_NEXT(w)) {
		u32 id = WIN_ID(w);
		if (w == picture || w == frame[0] || w == frame[1] || w == frame[2] || w == close) continue;
		if (id == ID_QUALITY || id == ID_RES || id == ID_SOUND || id == ID_SUBTITLES || id == ID_DIFFICULTY ||
		    id == ID_INVERT || id == ID_GAMMA || id == ID_MUSIC || id == ID_VOICE) continue;
		if (n < 64) hidden[n++] = w;
	}
	/* (the picture stays: Oni's Options background) */

	ui_fields_begin(dialog, 0);   /* (no default button: Enter does nothing) */
	g_fieldsOn = 1;

	/* the frames: the big one (frame_proc: its fill only around the page's), the page's (before the big one in the list, so
	 * it's drawn over it; every control goes before both) */
	win_insert_after(frame[1], g_row);
	ui_set_frame(frame[0], 15, 25, 610, 390);
	frames_install(frame[0]);
	ui_set_frame(frame[1], FRAME_X, FRAME_Y, FRAME_W, FRAME_H);
	ui_label(dialog, g_row, g_titleFont, "Options", 60, 10, 150, 20, UI_LEFT);
	g_pageTitle = ui_label(dialog, g_row, g_titleFont, "", FRAME_X + 45, FRAME_Y - 15, 200, 20, UI_LEFT);
	g_status = ui_label(dialog, g_row, g_row, "", FRAME_X, FRAME_Y + FRAME_H + 3, FRAME_W, ROW_H, UI_LEFT);

	/* the tabs; Reset All and Back under the big frame */
	for (int p = 0; p < PAGES; p++)
		g_tabs[p] = ui_add(dialog, g_row, close, 0, WIN_STYLE(close) | BNcStyle_Toggle, g_pageNames[p], ID_TAB + (u32)p,
		                   39, 68 + 48 * p, BUTTON_W, BUTTON_H);   /* (user, 2026-11-20: 4 right and 22 down of 35, 46) */
	for (int p = 0; p < PAGES; p++) if (g_tabs[p] && PAGE_OFF(p)) WMrWindow_SetEnabled(g_tabs[p], 0);
	ui_add(dialog, g_row, close, 0, ~0u, "Reset All", ID_RESET, 440, 428, BUTTON_W, BUTTON_H);
	ui_set_text(close, "Back");
	ui_set_frame(close, 30, 428, BUTTON_W, BUTTON_H);
	/* Close next to Back, as on Oni's page (More..., Close): it closes both. With "Skip original
	 * options page" Oni's page is never seen, so there's no Back: Close alone, as Oni's Options had */
	ui_add(dialog, g_row, close, 0, ~0u, "Close", ID_CLOSE, 176, 428, BUTTON_W, BUTTON_H);
	if (mo_skip_stock()) WMrWindow_SetVisible(close, 0);

	g_refreshing = 1;
	build_audio();
	build_display();
	build_input();
	build_controller();
	build_gameplay();
	build_other();
	{
		static const int ids[] = { ID_SOUND, ID_MUSIC, ID_VOICE, ID_QUALITY, ID_GAMMA, ID_HUD, ID_CENTER, ID_PAUSE_BG,
		                           ID_SENS, ID_AIM, ID_SHOT_QUALITY, ID_CURSOR, ID_VERTICAL, ID_DEAD, ID_MENU_SCALE };
		for (u32 i = 0; i < sizeof ids / sizeof ids[0]; i++) g_ourSliders[g_nSliders++] = ids[i];
	}
	g_refreshing = 0;

	hidden[n < 64 ? n++ : 63] = frame[2];
	for (u32 i = 0; i < n; i++) WMrWindow_SetVisible(hidden[i], 0);
	g_hookOld = ui_frame_hook(frame_hook);
	show_all();
	show_page(g_lastPage);
	log_msg("options: dialog built (%d, %d, %d, %d, %d and %d windows on the pages)", g_pageN[0], g_pageN[1], g_pageN[2],
	        g_pageN[3], g_pageN[4], g_pageN[5]);
}

/* ---- Saving ---------------------------------------------------------------------------------- */

/* Every change is saved (and in use) at once, what changed only: Arklite.ini, Oni's persist.dat,
 * key_config.txt. The resolution waits for Apply (Display page). */
static void save_changes(void)
{
	int mo[MO_COUNT], mo0[MO_COUNT], res = g_saved.res;

	for (int c = 0; c < 3; c++) if (g_cur.vol[c] != g_saved.vol[c]) volume_set(c, g_cur.vol[c], 1);
	memcpy(mo, g_cur.mo, sizeof mo);
	mo[MO_PAUSE_MUSIC] = g_cur.pause_music;
	memcpy(mo0, g_saved.mo, sizeof mo0);
	mo0[MO_PAUSE_MUSIC] = g_saved.pause_music;
	if (mem_differ(mo, mo0, sizeof mo)) mo_set(mo, 1);
	if (g_cur.subtitles != (ONrPersist_GetSubtitles() != 0)) ONrPersist_SetSubtitles((u32)g_cur.subtitles);
	if (g_cur.invert != (ONrPersist_GetInvert() != 0)) ONrPersist_SetInvert((u32)g_cur.invert);
	if (g_cur.quality != ONrPersist_GetQuality()) ONrPersist_SetQuality(g_cur.quality);
	if (g_cur.difficulty != ONrPersist_GetDifficulty()) ONrPersist_SetDifficulty(g_cur.difficulty);
	if (clamp((int)(ONrPersist_GetGamma() * 100.0f + 0.5f), 0, 100) != g_cur.gamma) ONrPersist_SetGamma(g_cur.gamma / 100.0f);
	if (mem_differ(&g_cur.pad, &g_saved.pad, sizeof g_cur.pad)) players_pad_set(&g_cur.pad, 1);
	if (g_cur.lagometer != g_saved.lagometer) lagometer_set(g_cur.lagometer, 1);
	if (g_cur.cloak != g_saved.cloak) invis_set_original_self(g_cur.cloak, 1);
	if (g_cur.shot_format != g_saved.shot_format || g_cur.shot_quality != g_saved.shot_quality)
		screenshot_format_set(g_cur.shot_format, g_cur.shot_quality, 1);
	if (mem_differ(g_cur.oni, g_saved.oni, sizeof g_cur.oni)) oni_bindings_save((const u8 (*)[2])g_cur.oni);
	if (mem_differ(g_cur.ak, g_saved.ak, sizeof g_cur.ak)) ak_set(g_cur.ak);
	if (g_cur.test != g_saved.test && !test_build_choose(g_cur.test))
		log_msg("options: couldn't %s AE\\" TEST_DIR "\\active", g_cur.test ? "write" : "delete");
	g_saved = g_cur;
	g_saved.res = res;   /* (the resolution: on Apply) */
}

/* Apply: the stock handler switches the mode (it may tell the player to restart and quit) */
static void apply_resolution(void)
{
	WMtWindow *res = item(ID_RES);
	if (!res || g_cur.res == current_mode()) return;
	log_msg("options: resolution item %d applied", g_cur.res);
	g_original(g_dialog, WMcMessage_MenuCommand, (u32)g_cur.res, (u32)res);
	g_saved.res = g_cur.res = current_mode();
	g_refreshing = 1;
	show_menu_scale();   /* (the desktop has its new size now: WMrSetResolution, in the stock handler) */
	g_refreshing = 0;
}

/* ---- Messages ---------------------------------------------------------------------------------- */

static void note_slider(u32 id)
{
	WMtWindow *s = item(id);
	int v = s ? WMrSlider_GetValue(s) : 0;
	char text[16];

	switch (id) {
	case ID_SOUND: case ID_MUSIC: case ID_VOICE: {
		int c = id == ID_SOUND ? 0 : id == ID_MUSIC ? 1 : 2;
		g_cur.vol[c] = clamp(v, 0, 100);
		value_percent(V_SOUND + c, g_cur.vol[c]);
		break;
	}
	case ID_QUALITY:
		g_cur.quality = clamp(v, 0, QUALITY_MAX);
		value_text(V_QUALITY, g_qualityNames[g_cur.quality]);
		break;
	case ID_GAMMA:
		g_cur.gamma = clamp(v, 0, 100);
		value_percent(V_GAMMA, g_cur.gamma);
		break;
	case ID_HUD:
		g_cur.mo[MO_HUD_SCALE] = MO_HUD_SCALE_MIN + clamp(v, 0, (MO_HUD_SCALE_MAX - MO_HUD_SCALE_MIN) / MO_HUD_SCALE_STEP) * MO_HUD_SCALE_STEP;
		value_percent(V_HUD, g_cur.mo[MO_HUD_SCALE]);
		break;
	case ID_CENTER: {
		int step = clamp(v, 0, 100 / MO_CENTER_STEP);
		g_cur.mo[MO_HUD_CENTER] = step == hud_center_43_step(MO_CENTER_STEP) ? MO_CENTER_43 : step * MO_CENTER_STEP;
		value_text(V_CENTER, mo_center_text(g_cur.mo[MO_HUD_CENTER]));
		break;
	}
	case ID_PAUSE_BG:
		g_cur.mo[MO_PAUSE_BG] = clamp(v, 0, 100);
		value_percent(V_PAUSE_BG, g_cur.mo[MO_PAUSE_BG]);
		break;
	case ID_SENS:   /* a value between the steps (typed) stays until the thumb really moves */
		if (clamp(v, 0, MO_SENS_STEPS) == sens_step(g_cur.mo[MO_SENS])) return;
		g_cur.mo[MO_SENS] = MO_SENS_SLIDE_MIN + clamp(v, 0, MO_SENS_STEPS) * MO_SENS_SLIDE_STEP;
		show_sens_field();
		break;
	case ID_CURSOR:
		g_cur.mo[MO_CURSOR] = MO_CURSOR_MIN + clamp(v, 0, (MO_CURSOR_MAX - MO_CURSOR_MIN) / MO_CURSOR_STEP) * MO_CURSOR_STEP;
		value_percent(V_CURSOR, g_cur.mo[MO_CURSOR]);
		break;
	case ID_MENU_SCALE:   /* (menu_scale.c takes it once the button is up) */
		g_cur.mo[MO_MENU_SCALE] = 100 + clamp(v, 0, (menu_scale_fit() - 100) / MO_MENU_SCALE_STEP) * MO_MENU_SCALE_STEP;
		value_percent(V_MENU_SCALE, g_cur.mo[MO_MENU_SCALE]);
		break;
	case ID_AIM:
		g_cur.pad.aim = clamp(v, 1, 20);
		fmt(text, "%d", g_cur.pad.aim);
		value_text(V_AIM, text);
		break;
	case ID_VERTICAL:
		g_cur.pad.vertical = 10 + clamp(v, 0, 18) * 5;
		value_percent(V_VERTICAL, g_cur.pad.vertical);
		break;
	case ID_DEAD:
		g_cur.pad.dead_zone = 5 + clamp(v, 0, 45);
		value_percent(V_DEAD, g_cur.pad.dead_zone);
		break;
	case ID_SHOT_QUALITY:
		g_cur.shot_quality = clamp(v, 1, 10);
		fmt(text, "%d", g_cur.shot_quality);
		value_text(V_SHOT_QUALITY, text);
		break;
	}
	save_changes();
	if (id == ID_HUD && g_cur.mo[MO_HUD_CENTER] == MO_CENTER_43) {   /* 4:3's step moves with the rings' size */
		g_refreshing = 1;
		show_center();
		g_refreshing = 0;
	}
}

static int check_of(u32 id) { WMtWindow *b = item(id); return b && WMrCheckBox_GetCheck(b) != 0; }

static void note_click(u32 id)
{
	if (id >= ID_TAB && id < ID_TAB + PAGES) {
		if (PAGE_OFF((int)(id - ID_TAB))) return;
		show_page((int)(id - ID_TAB));
		return;
	}
	switch (id) {
	case ID_APPLY: apply_resolution(); return;
	case ID_RESET:
		values_defaults(&g_cur);
		save_changes();
		show_all();
		return;
	case ID_SUBTITLES: g_cur.subtitles = check_of(id); break;
	case ID_INVERT: g_cur.invert = check_of(id); break;
	case ID_FPS: g_cur.mo[MO_SHOW_FPS] = check_of(id); break;
	case ID_SKIP_STOCK: g_cur.mo[MO_SKIP_STOCK] = check_of(id); break;
	case ID_MENU_REDRAW: g_cur.mo[MO_MENU_REDRAW] = check_of(id); break;
	case ID_MENU_SMOOTH: g_cur.mo[MO_MENU_SMOOTH] = check_of(id); break;
	case ID_PAD_INVERT: g_cur.pad.invert = check_of(id); break;
	case ID_FINE: g_cur.pad.fine_aim = check_of(id); break;
	case ID_SOUTHPAW: g_cur.pad.southpaw = check_of(id); break;
	case ID_LAGOMETER: g_cur.lagometer = check_of(id); break;
	case ID_CLOAK: g_cur.cloak = check_of(id); break;
	case ID_TEST_BUILD: g_cur.test = check_of(id); break;
	case ID_PAUSE_KEEP: case ID_PAUSE_THEME: case ID_PAUSE_SILENCE:   /* three boxes, one choice */
		g_cur.pause_music = (int)(id - ID_PAUSE_KEEP);
		g_refreshing = 1;
		for (int i = 0; i < 3; i++) set_check(ID_PAUSE_KEEP + i, g_cur.pause_music == i);
		g_refreshing = 0;
		break;
	case ID_FMT_JPEG: case ID_FMT_PNG: case ID_FMT_BMP:
		g_cur.shot_format = (int)(id - ID_FMT_JPEG);
		g_refreshing = 1;
		for (int i = 0; i < 3; i++) set_check(ID_FMT_JPEG + i, g_cur.shot_format == i);
		g_refreshing = 0;
		if (item(ID_SHOT_QUALITY)) WMrWindow_SetEnabled(item(ID_SHOT_QUALITY), g_cur.shot_format == SHOT_JPEG);
		break;
	default:
		note_slider(id);
		show_status();
		return;
	}
	save_changes();
}

static int options_message(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	u32 id = p1 & 0xffff, code = p1 >> 16;

	if (!g_dialog || dialog != g_dialog) return -1;
	if (msg == WMcMessage_Destroy) {
		options_end(dialog);
		return -1;
	}
	if (msg == LBcMessage_DrawRow && id == ID_KEYS && p2) {
		draw_key_row(p2);
		return 1;
	}
	if (msg == LBcMessage_DrawRow && id == ID_PAD_LIST && p2) {
		draw_pad_row(p2);
		return 1;
	}
	if (msg == WMcMessage_MenuCommand) {
		u32 popup = p2 ? WIN_ID((WMtWindow *)p2) : 0;
		if (g_refreshing || options_capturing()) return 1;
		if (popup == ID_RES) g_cur.res = (int)id;
		else if (popup == ID_DIFFICULTY) g_cur.difficulty = clamp((int)id, 0, 2);
		else if (popup == ID_PAD) {
			g_cur.pad.pad = (int)(id & 3);
			save_changes();
		} else return -1;
		show_status();
		return 1;
	}
	if (msg != WMcMessage_Command) return -1;
	if (options_capturing()) return 1;   /* (the key pressed for the table, Esc included) */
	if (g_refreshing) return 1;

	if (id == ID_SENS_FIELD) {
		WMtWindow *f = item(ID_SENS_FIELD);
		char text[16];
		int t;
		if (code == UI_NOTIFY_CONFIRMED) {
			show_sens_field();
		} else if (code == EFcNotify_Changed && f) {   /* typing: at once, when it reads as a number */
			text[0] = 0;
			WMrMessage_Send(f, EFcMessage_GetText, (u32)text, sizeof text);
			text[sizeof text - 1] = 0;
			if (ui_parse_thousandths(text, &t) && t > 0 && mo_sens_tidy(t) != g_cur.mo[MO_SENS]) {
				g_cur.mo[MO_SENS] = mo_sens_tidy(t);
				save_changes();
				g_refreshing = 1;
				set_slider(ID_SENS, sens_step(g_cur.mo[MO_SENS]));
				g_refreshing = 0;
			}
		}
		show_status();
		return 1;
	}
	if ((id == ID_BACK || id == ID_CLOSE) && code == WMcNotify_Click) {   /* Back (or Esc), Close: everything is saved already */
		if (id == ID_CLOSE) g_closeAll = 1;   /* (options_more_command ends Oni's page too) */
		WMrWindow_SetFocus(g_dialog);   /* (a field being typed in is taken first) */
		WMrDialog_ModalEnd(g_dialog, 0);
		return 1;
	}
	if (code != WMcNotify_Click) return 1;
	note_click(id);
	show_status();
	return 1;
}

static void options_end(WMtWindow *dialog)
{
	if (dialog != g_dialog || !g_dialog) return;
	g_lastPage = g_page;
	g_endX = WIN_X(dialog);
	g_endY = WIN_Y(dialog);
	if (g_fieldsOn) {
		ui_frame_hook(g_hookOld);
		ui_fields_end();
		g_fieldsOn = 0;
	}
	g_dialog = 0;
	g_keys = g_status = g_pageTitle = g_big = 0;   /* (frame_proc: no other window is the big frame) */
	g_capRow = -1;
	g_capGuard = 0;
}

/* ---- More... on Oni's Options page ------------------------------------------------------------ */

#define ID_MORE               113
int options_more_command(WMtWindow *dialog, u32 id, u32 notify);
#define ONcOptions_Proc       ((WMtDialogProc)0x4d25c0)
#define ONcOptions_SetControls ((void (ONI_FC *)(WMtWindow *))0x4d2ad0)   /* the stock init's: every control from persist.dat */
#define WMcDialogID_Options   0x98

/* The copy's proc: Oni's own init (ranges, the resolution list, persist's values), volume.c's
 * rows, then the pages; every message the pages know is theirs, the rest Oni's */
static u8 ONI_FC more_proc(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	if (msg == WMcMessage_InitDialog) {
		u8 r = ONcOptions_Proc(dialog, msg, p1, p2);
		volume_dialog_rows(dialog);
		options_init(dialog);
		return r;
	}
	{
		int r = options_message(dialog, msg, p1, p2);
		if (r >= 0) return (u8)r;
	}
	return ONcOptions_Proc(dialog, msg, p1, p2);
}

/* "Skip original options page": Oni's page opens hidden, and in its first frame (the modal loop calls
 * the frame hook before it draws) Arklite's opens over it; when that closes, so does Oni's */
static WMtWindow *g_skipDialog;
static void *g_skipHookOld;

static void skip_frame(void)
{
	WMtWindow *d = g_skipDialog;
	ui_frame_hook(g_skipHookOld);
	g_skipDialog = 0;
	if (!d) return;
	g_closeAll = 1;   /* (Back is hidden; Esc closes both too) */
	options_more_command(d, ID_MORE, WMcNotify_Click);
}

void options_more_button(WMtWindow *dialog)
{
	WMtWindow *close = WMrDialog_GetItemByID(dialog, ID_BACK);
	WMtWindow *more;
	if (!close) {
		log_msg("options: no Close on Oni's Options page, no More...");
		return;
	}
	more = ui_add(dialog, close, close, 0, ~0u, "More...", ID_MORE, WIN_X(close) - WIN_W(close) - 10, WIN_Y(close),
	              WIN_W(close), WIN_H(close));
	if (!more) log_msg("options: couldn't add More...");
	if (more && mo_skip_stock() && !g_skipDialog) {
		g_skipDialog = dialog;
		g_skipHookOld = ui_frame_hook(skip_frame);
		WMrWindow_SetVisible(dialog, 0);
	}
}

int options_more_command(WMtWindow *dialog, u32 id, u32 notify)
{
	u32 message = 0;
	WMtWindow *res;

	if (id != ID_MORE) return 0;
	if (notify != WMcNotify_Click || g_dialog) return 1;
	g_original = ONcOptions_Proc;
	g_endX = WIN_X(dialog);
	g_endY = WIN_Y(dialog);
	WMrDialog_ModalBegin(WMcDialogID_Options, 0, more_proc, 0, &message);
	if (g_closeAll) {   /* Close: Oni's page goes too, back to the menu it came from */
		g_closeAll = 0;
		WMrDialog_ModalEnd(dialog, 0);
		return 1;
	}

	/* Oni's page again, showing what was applied there, where the copy ended */
	ui_set_frame(dialog, g_endX, g_endY, WIN_W(dialog), WIN_H(dialog));
	ONcOptions_SetControls(dialog);
	volume_dialog_refresh(dialog);
	if ((res = WMrDialog_GetItemByID(dialog, ID_RES))) WMrPopupMenu_SetSelection(res, (u32)current_mode());
	return 1;
}
