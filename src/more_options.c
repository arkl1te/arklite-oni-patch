/* Arklite's own options (Arklite.ini [options]): HUD Scale, HUD Centering, the pause menu's
 * background, the FPS counter, the cursor's size, skipping Oni's own Options page, the music when
 * the game pauses and the mouse sensitivity. The
 * Options dialog (options.c) shows them; this file keeps them and scales the mouse.
 *
 *   HUD Scale         50..300% (hud_scale.c).
 *   HUD Centering     0%: the rings in the corners, 100%: side by side in the middle (hud_scale.c;
 *                     Arklite's corner text moves with them); the default, 4:3, puts them where a
 *                     4:3 screen has them, at any resolution.
 *   Pause Background  the pause menu's black background opacity (0..100%, drawn by arklite.c).
 *   Show FPS          the FPS counter (mp_hud.c).
 *   Cursor Scale      the menus' mouse arrow, 50..400% around its tip (below: WMrCursor_Draw).
 *   Menu UI Scale     the menus, 100% up in steps of 25, as far as 640 x 480 fits (menu_scale.c).
 *   Skip original options page   Options in the menus opens Arklite's page at once (options.c).
 *   When Game Pauses  keep the level's music, play the main theme (the original game), silence.
 *   Sensitivity       0.001 to 99.99; 1.000 is Oni's own speed. It scales every mouse movement
 *                     Oni's input takes in (LIrActionBuffer_Add, 0x403b30, inputs 5 and 6),
 *                     whichever way it was read: DirectInput, the Windows cursor, or Daodan's raw
 *                     input (whose own [windows] mousesensitivity in daodan.ini multiplies on top).
 *                     Menus use the Windows cursor and aren't affected. */
#include "arklite.h"

/* ---- Settings ------------------------------------------------------------------------------ */

#define cHudScaleMin  MO_HUD_SCALE_MIN
#define cHudScaleMax  MO_HUD_SCALE_MAX
#define cHudScaleStep MO_HUD_SCALE_STEP
/* The HUD Scale slider counts steps (0..50), not percent: Oni's slider moves by whole pixels
 * over its travel (width - 4 - 4 px track caps - 9 px thumb, art psui_oniUI), so 250 percent
 * on a 64 px slider (47 px of travel) skipped values, 100 among them. 72 px gives 55 px of
 * travel for the 51 steps, so every step has a pixel. */
#define cHudScaleSteps ((cHudScaleMax - cHudScaleMin) / cHudScaleStep)

static int g_hudScale = 100;            /* percent */
#define cHudCenterStep 5                /* 21 steps on a 72 px slider (55 px of travel) */
#define cHudCenter43   (-1)             /* g_hudCenter: 4:3, the default (hud_scale.c) */
static int g_hudCenter = cHudCenter43;  /* percent: 0 in the corners, 100 side by side */
static int g_pauseBackground = 33;      /* percent; 33 was Arklite's fixed value */
static int g_pauseMusic = PAUSE_MUSIC_KEEP;
static int g_showFps;
static int g_cursor = 100;              /* the menu cursor's size, percent (Options > More... > Display) */
static int g_skipStock;                 /* Options opens Arklite's straight away (Options > More... > Other) */
static int g_menuScale = 100;           /* Menu UI Scale, percent: 100 up, in steps of 25 (Options > More... > Display) */
static int g_menuRedraw = 1;            /* scaled menu pictures redrawn (Options > More... > Other) */
static int g_menuSmooth = 1;            /* scaled background pictures smoothed whole (Options > More... > Other) */

/* Mouse sensitivity in thousandths: the field takes 0.001..99.99 (5 characters fit its box), the
 * slider 0.10..4.00 in steps of 0.05 (78 steps on a 110 px slider: 93 px of travel). From 10 up
 * the field shows two decimals, so the value is kept in hundredths there. */
#define cSensDefault   1000
#define cSensMin       1
#define cSensMax       99990
#define cSensSlideMin  100
#define cSensSlideStep 50
#define cSensSteps     78
static int g_sens = cSensDefault;
static float g_sensFactor = 1.0f;

static const char *const g_musicNames[] = { "keep", "theme", "silence" };

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int sens_tidy(int t)
{
	t = clamp(t, cSensMin, cSensMax);
	return t < 10000 ? t : (t + 5) / 10 * 10;
}

static void sens_text(char *out, int t)   /* 1.000, 0.250, 12.50 */
{
	if (t < 10000) fmt(out, "%d.%03d", t / 1000, t % 1000);
	else fmt(out, "%d.%02d", t / 1000, t % 1000 / 10);
}

static void sens_set(int t)
{
	g_sens = sens_tidy(t);
	g_sensFactor = g_sens / 1000.0f;
}

static const char *center_text(void)   /* the ini's value and the Options label */
{
	static char text[8];
	if (g_hudCenter == cHudCenter43) return "4:3";
	fmt(text, "%d%%", g_hudCenter);
	return text;
}

static void settings_load(void)
{
	char music[16];

	g_hudScale = clamp((int)GetPrivateProfileIntA("options", "hud_scale", 100, ini_path()), cHudScaleMin, cHudScaleMax);
	g_hudScale = cHudScaleMin + (g_hudScale - cHudScaleMin + cHudScaleStep / 2) / cHudScaleStep * cHudScaleStep;
	{   /* "4:3" (also when missing) or a percentage */
		char text[16];
		int v = 0, digits = 0;
		GetPrivateProfileStringA("options", "hud_center", "4:3", text, sizeof text, ini_path());
		for (const char *c = text; *c >= '0' && *c <= '9' && digits < 4; c++, digits++) v = v * 10 + (*c - '0');
		if (!digits || text[digits] == ':') g_hudCenter = cHudCenter43;
		else g_hudCenter = (clamp(v, 0, 100) + cHudCenterStep / 2) / cHudCenterStep * cHudCenterStep;
	}
	g_pauseBackground = clamp((int)GetPrivateProfileIntA("options", "pause_background", 33, ini_path()), 0, 100);
	GetPrivateProfileStringA("options", "pause_music", "keep", music, sizeof music, ini_path());
	g_pauseMusic = PAUSE_MUSIC_KEEP;
	for (int i = 0; i < 3; i++)
		if (str_ieq_n(music, g_musicNames[i], sizeof music)) g_pauseMusic = i;
	g_showFps = GetPrivateProfileIntA("options", "show_fps", 0, ini_path()) != 0;
	g_cursor = clamp((int)GetPrivateProfileIntA("options", "cursor_scale", 100, ini_path()), MO_CURSOR_MIN, MO_CURSOR_MAX);
	g_cursor = (g_cursor + MO_CURSOR_STEP / 2) / MO_CURSOR_STEP * MO_CURSOR_STEP;
	g_skipStock = GetPrivateProfileIntA("options", "skip_stock_options", 0, ini_path()) != 0;
	g_menuScale = clamp((int)GetPrivateProfileIntA("options", "menu_scale", 100, ini_path()), 100, MO_MENU_SCALE_MAX);
	g_menuScale = (g_menuScale + MO_MENU_SCALE_STEP / 2) / MO_MENU_SCALE_STEP * MO_MENU_SCALE_STEP;
	g_menuRedraw = GetPrivateProfileIntA("options", "menu_redraw", 1, ini_path()) != 0;
	g_menuSmooth = GetPrivateProfileIntA("options", "menu_smooth_pictures", 1, ini_path()) != 0;
	{
		char text[24];
		int t;
		GetPrivateProfileStringA("options", "mouse_sensitivity", "1.000", text, sizeof text, ini_path());
		sens_set(ui_parse_thousandths(text, &t) && t > 0 ? t : cSensDefault);
	}
	log_msg("options: hud_scale %d, hud_center %s, pause_background %d, pause_music %s, show_fps %d, mouse_sensitivity %d/1000, "
	        "cursor_scale %d, menu_scale %d, menu_redraw %d, menu_smooth_pictures %d", g_hudScale, center_text(), g_pauseBackground, g_musicNames[g_pauseMusic], g_showFps,
	        g_sens, g_cursor, g_menuScale, g_menuRedraw, g_menuSmooth);
}

static void settings_save_int(const char *key, int v)
{
	char value[16];
	fmt(value, "%d", v);
	WritePrivateProfileStringA("options", key, value, ini_path());
}

int   pause_music_mode(void)       { return g_pauseMusic; }
u32   pause_background_alpha(void) { return (u32)(g_pauseBackground * 255 + 50) / 100; }
float hud_scale(void)              { return g_hudScale * 0.01f; }
float hud_center(void)             { return g_hudCenter == cHudCenter43 ? 0.0f : g_hudCenter * 0.01f; }
int   hud_center_43(void)          { return g_hudCenter == cHudCenter43; }
int   show_fps(void)               { return g_showFps; }

/* ---- For the Options dialog (options.c): every value here, in use at once, saved when save is set ---- */

void mo_get(int *v)
{
	v[MO_HUD_SCALE] = g_hudScale;
	v[MO_HUD_CENTER] = g_hudCenter;
	v[MO_PAUSE_BG] = g_pauseBackground;
	v[MO_SHOW_FPS] = g_showFps;
	v[MO_PAUSE_MUSIC] = g_pauseMusic;
	v[MO_SENS] = g_sens;
	v[MO_CURSOR] = g_cursor;
	v[MO_SKIP_STOCK] = g_skipStock;
	v[MO_MENU_SCALE] = g_menuScale;
	v[MO_MENU_REDRAW] = g_menuRedraw;
	v[MO_MENU_SMOOTH] = g_menuSmooth;
}

void mo_defaults(int *v)
{
	v[MO_HUD_SCALE] = 100;
	v[MO_HUD_CENTER] = cHudCenter43;
	v[MO_PAUSE_BG] = 33;
	v[MO_SHOW_FPS] = 0;
	v[MO_PAUSE_MUSIC] = PAUSE_MUSIC_KEEP;
	v[MO_SENS] = cSensDefault;
	v[MO_CURSOR] = 100;
	v[MO_SKIP_STOCK] = 0;
	v[MO_MENU_SCALE] = 100;
	v[MO_MENU_REDRAW] = 1;
	v[MO_MENU_SMOOTH] = 1;
}

void mo_set(const int *v, int save)
{
	g_hudScale = clamp(v[MO_HUD_SCALE], cHudScaleMin, cHudScaleMax);
	g_hudCenter = v[MO_HUD_CENTER] == cHudCenter43 ? cHudCenter43 : clamp(v[MO_HUD_CENTER], 0, 100);
	g_pauseBackground = clamp(v[MO_PAUSE_BG], 0, 100);
	g_showFps = v[MO_SHOW_FPS] != 0;
	g_pauseMusic = clamp(v[MO_PAUSE_MUSIC], 0, 2);
	sens_set(v[MO_SENS]);
	g_cursor = clamp(v[MO_CURSOR], MO_CURSOR_MIN, MO_CURSOR_MAX);
	g_skipStock = v[MO_SKIP_STOCK] != 0;
	g_menuScale = clamp(v[MO_MENU_SCALE], 100, MO_MENU_SCALE_MAX);
	g_menuRedraw = v[MO_MENU_REDRAW] != 0;
	g_menuSmooth = v[MO_MENU_SMOOTH] != 0;
	if (!save) return;
	settings_save_int("menu_scale", g_menuScale);
	settings_save_int("menu_redraw", g_menuRedraw);
	settings_save_int("menu_smooth_pictures", g_menuSmooth);
	settings_save_int("cursor_scale", g_cursor);
	settings_save_int("skip_stock_options", g_skipStock);
	settings_save_int("hud_scale", g_hudScale);
	if (g_hudCenter == cHudCenter43) WritePrivateProfileStringA("options", "hud_center", "4:3", ini_path());
	else settings_save_int("hud_center", g_hudCenter);
	settings_save_int("pause_background", g_pauseBackground);
	settings_save_int("show_fps", g_showFps);
	WritePrivateProfileStringA("options", "pause_music", g_musicNames[g_pauseMusic], ini_path());
	{
		char text[16];
		sens_text(text, g_sens);
		WritePrivateProfileStringA("options", "mouse_sensitivity", text, ini_path());
	}
}

int  mo_sens_tidy(int t) { return sens_tidy(t); }
void mo_sens_text(char *out, int t) { sens_text(out, t); }
const char *mo_center_text(int v)
{
	static char text[8];
	if (v == cHudCenter43) return "4:3";
	fmt(text, "%d%%", v);
	return text;
}

/* ---- Cursor scale ---------------------------------------------------------------------------- *
 * The menus' arrow: WMrCursor_Draw (0x468770) draws the cursor's part spec 32 x 32 around the
 * cursor ({x - 16, y - 16, 0.5, 2.0}) through DCrDraw_PartSpec's screen version (0x46a610, ECX the
 * part, EDX the parts (0x10), then &point, width, height, alpha), called at 0x4687c7. That call
 * comes here: the size times the scale, around the same middle (where the cursor is). */
#define PSrPartSpec_DrawScreen ((void (ONI_FC *)(void *, u32, float *, int, int, u32))0x46a610)
#define WMcCursor_DrawCall     0x4687c7

static void ONI_FC cursor_part(void *ps, u32 parts, float *at, int w, int h, u32 alpha)
{
	float s = g_cursor * 0.01f, p[4];
	int sw = (int)(w * s + 0.5f), sh = (int)(h * s + 0.5f);
	p[0] = at[0] + (w - sw) * 0.5f;
	p[1] = at[1] + (h - sh) * 0.5f;
	p[2] = at[2];
	p[3] = at[3];
	PSrPartSpec_DrawScreen(ps, parts, p, sw, sh, alpha);
}

int mo_skip_stock(void) { return g_skipStock; }
int menu_scale_percent(void) { return g_menuScale; }
int menu_redraw(void) { return g_menuRedraw; }
int menu_smooth_pictures(void) { return g_menuSmooth; }

/* The menus' arrow over the game (char_menu.c, music.c, fx_menu.c) at (x, y) on the screen, as the
 * menus draw theirs: inside WMrDisplay the arrow gets the Menu UI Scale's projection (and its
 * smoothed copy) on top of the cursor scale, so here it's drawn the same way, at the point of the
 * menus' pixels that the scale puts on (x, y) */
void cursor_draw(void *partspec, int x, int y)
{
	float s, cx, cy;
	int kind = menu_scale_overlay_begin(&s, &cx, &cy);
	float mx = (x - cx) / s + cx, my = (y - cy) / s + cy;
	float at[4] = { mx - 16.0f, my - 16.0f, 0.5f, 2.0f };
	cursor_part(partspec, 0x10, at, 32, 32, 255);
	menu_scale_overlay_end(kind);
}

/* ---- Mouse sensitivity --------------------------------------------------------------------- */

#define LIcActionBuffer_Add 0x403b30   /* ECX the action, EDX &{u32 input, float value} */
#define LIcMouseCode_XAxis  5
#define LIcMouseCode_YAxis  6

typedef struct { u32 input; float value; } LItDeviceInput;

static void ONI_FC scale_mouse(LItDeviceInput *in)
{
	if (in->input == LIcMouseCode_XAxis || in->input == LIcMouseCode_YAxis) in->value *= g_sensFactor;
}

/* Jumped to from 0x403b30: scale the input, then Oni's first instructions (push ebx, esi, edi;
 * mov edi, [edx]) and on at 0x403b35 */
__attribute__((naked)) static void action_add_entry(void)
{
	__asm__ volatile(
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"movl %%edx, %%ecx\n\t"
		"call %c0\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"pushl %%ebx\n\t"
		"pushl %%esi\n\t"
		"pushl %%edi\n\t"
		"movl (%%edx), %%edi\n\t"
		"pushl $0x403b35\n\t"
		"ret\n" :: "i"(scale_mouse));
}

static void mouse_install(void)
{
	static const u8 entry[] = { 0x53, 0x56, 0x57, 0x8b, 0x3a };
	u8 jmp[5] = { 0xe9 };
	u32 rel = (u32)action_add_entry - (LIcActionBuffer_Add + 5);

	if (!code_matches(LIcActionBuffer_Add, entry, sizeof entry)) {
		log_msg("mouse sensitivity: LIrActionBuffer_Add changed, left alone");
		return;
	}
	for (int i = 0; i < 4; i++) jmp[i + 1] = (u8)(rel >> (i * 8));
	patch_write(LIcActionBuffer_Add, jmp, sizeof jmp);
	log_msg("mouse sensitivity: patched");
}

void more_options_install(void)
{
	settings_load();
	mouse_install();
	if (!patch_call(WMcCursor_DrawCall, (u32)PSrPartSpec_DrawScreen, (u32)cursor_part))
		log_msg("cursor scale: WMrCursor_Draw changed, the cursor keeps its size");
}
