/* Menu UI Scale (Options > More... > Display): Oni's menus (WM: every dialog, the main menu, the
 * pause screens, a level's loading box) bigger, in steps of 25%, as far as 640 x 480 still fits
 * the screen. Oni lays the menus out in screen pixels at a fixed size, centered, so they get small
 * on big screens.
 *
 * Drawing. WMrDisplay (0x476140) draws the whole window tree, the text caret and the cursor, between
 * Motoko's 2D begin and end; it has 23 calls (the modal loop 0x468aca, the game's frames, and 19 in
 * the level loader, which redraws its progress box as it goes: ONrLevel_LevelLoadDialog_Update,
 * inlined), and net.c's joining popup calls it too: all go through menu_scale_display. (With the
 * loader's missed, the menus fell back to 100% while each level loaded.) A level's splash screen
 * (its chapter picture) is drawn outside them and gets the scale too (splash_picture). Oni's GL driver loads one projection, glOrtho over the screen in pixels
 * (0x40cd40), when the context is set up (0x405283, 0x405401) and never again: 3D is transformed
 * on the CPU and drawn in screen pixels too. So around WMrDisplay the projection gets a scale
 * about the middle of the 640 x 480 area Oni centers the menus in ((width - 640) / 2 + 320, the
 * same for the height): everything the menus draw grows from there, and nothing else does (the
 * game behind a pause menu is drawn by the modal loop's frame hook, before). Oni never uses
 * glScissor; the menus clip in their own coordinates, before drawing, so clipping scales with them.
 *
 * Pictures. Scaled, OpenGL would stretch the menus' textures with GL_LINEAR (blurred). While
 * WMrDisplay draws, Motoko's textured triangle and sprite (0x41a5c0 and 0x41a5e0, which end in
 * `mov eax,[0x560a30]; jmp [eax+0x20]` and `+0x24`, the engine's own) come here and bind the
 * texture's copy resampled with the Area filter (hud_smooth.c), as OBS's Area scaling: each pixel
 * the texels it covers, weighted by how much of it. 200% is every texel doubled; between, only
 * the seams are blended. With Other > "Redraw scaled menu pictures" (on unless turned off) the
 * copy is the picture redrawn at twice its size first (hud_smooth.c, Redraw): diagonals step a
 * pixel a row instead of in 2 x 2 blocks. Text doesn't take a copy: menu_text.c draws each glyph from Tahoma made at
 * the size on screen. Copies are dropped when Oni uploads their texture again (the font's glyph
 * cache, rewritten as text is drawn, comes back under the same GL name; see hud_smooth.c).
 *
 * The mouse. The menus read the cursor in screen pixels: WMrUpdate's event (LIrInputEvent_Get
 * 0x403eb0, called at 0x477119; mouse events are types 1-7, the point at +4) and the mouse's place
 * now (0x403f50, at 0x476124 where WM starts, and the scroll bar's and the slider's repeat timers,
 * 0x471d2b and 0x472b6a). Those points are taken back to the menus' own: (point - middle) / scale +
 * middle. Arklite's own menu code reads the cursor from WM (0x5ea4cc), so it follows.
 *
 * The scale changes only when the left button is up, so dragging the Options slider doesn't move
 * the slider under the cursor while it's dragged. */
#include "arklite.h"

__declspec(dllimport) short WINAPI GetAsyncKeyState(int);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);

#define WMgDesktop           (*(WMtWindow **)0x5e9970)
#define WMrDisplay           ((void (ONI_FC *)(void))0x476140)
#define LIrInputEvent_Get    ((u32 (ONI_FC *)(u8 *))0x403eb0)   /* ECX the event: type, x, y (shorts at +4) */
#define LIrMouse_Get         ((u32 (ONI_FC *)(u8 *))0x403f50)   /* ECX: the same, the mouse now */
#define M3gEngine            (*(u8 **)0x560a30)                 /* +0x20 triangle, +0x24 sprite */
#define M3rScreen_Width      ((u16 (ONI_FC *)(void))0x41e0f0)
#define M3rScreen_Height     ((u16 (ONI_FC *)(void))0x41e130)
#define M3rDraw_BigBitmap    ((void (ONI_FC *)(void *, void *, u32, u32, u32, u32))0x41f6e0)
#define ONcSplash_PictureCall 0x4f5314
typedef u32 (ONI_FC *PrimFn)(const float *, const void *);

static const u32 g_drawCalls[] = { 0x468aca, 0x4d2e04, 0x4d2ee6, 0x4d47f8,   /* the modal loop, the game's frames */
                                   0x505a45, 0x505a6e, 0x505b02, 0x505b95, 0x505c28, 0x505c5e, 0x505cf0, 0x505d94,
                                   0x505fb9, 0x506066, 0x5060f2, 0x506192, 0x506233, 0x506608, 0x506631, 0x506676,
                                   0x506714, 0x5067a3, 0x506869 };   /* the level loader's progress box (inlined) */
#define WMcEventCall     0x477119
static const u32 g_mouseCalls[] = { 0x476124, 0x471d2b, 0x472b6a };
#define M3cTriangleJump  0x41a5cb
#define M3cSpriteJump    0x41a5f4

#define GL_MATRIX_MODE  0x0ba0
#define GL_PROJECTION   0x1701
#define VK_LBUTTON      0x01

static struct {
	int loaded, ok;
	void (WINAPI *MatrixMode)(u32);
	void (WINAPI *PushMatrix)(void);
	void (WINAPI *PopMatrix)(void);
	void (WINAPI *Translatef)(float, float, float);
	void (WINAPI *Scalef)(float, float, float);
	void (WINAPI *GetIntegerv)(u32, int *);
} gl;

static float g_scale = 1.0f;     /* in use (the menus' last frame) */
static float g_cx, g_cy;         /* its middle, in screen pixels */
static int g_applied = 100;      /* the setting in use, percent (follows it while the button is up) */
static int g_drawing;            /* WMrDisplay is drawing at a scale */

/* The biggest scale 640 x 480 fits at, in 25% steps, 100 at least */
int menu_scale_fit(void)
{
	WMtWindow *d = WMgDesktop;
	int w = d ? WIN_W(d) : 640, h = d ? WIN_H(d) : 480, fit = 100;
	while ((fit + 25) * 640 <= w * 100 && (fit + 25) * 480 <= h * 100) fit += 25;
	return fit;
}

/* opengl32.dll's functions: Oni loads it after Arklite starts, so on the first menu frame */
static int gl_load(void)
{
	HANDLE m;
	if (gl.loaded) return gl.ok;
	gl.loaded = 1;
	if (!(m = GetModuleHandleA("opengl32.dll"))) {
		log_msg("menu scale: opengl32.dll isn't loaded, the menus keep their size");
		return 0;
	}
	gl.MatrixMode = GetProcAddress(m, "glMatrixMode");
	gl.PushMatrix = GetProcAddress(m, "glPushMatrix");
	gl.PopMatrix = GetProcAddress(m, "glPopMatrix");
	gl.Translatef = GetProcAddress(m, "glTranslatef");
	gl.Scalef = GetProcAddress(m, "glScalef");
	gl.GetIntegerv = GetProcAddress(m, "glGetIntegerv");
	gl.ok = gl.MatrixMode && gl.PushMatrix && gl.PopMatrix && gl.Translatef && gl.Scalef && gl.GetIntegerv;
	if (!gl.ok) log_msg("menu scale: opengl32 functions missing, the menus keep their size");
	return gl.ok;
}

static void scale_update(void)
{
	WMtWindow *d = WMgDesktop;
	int want = menu_scale_percent(), fit;
	if (want != g_applied && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) g_applied = want;
	fit = menu_scale_fit();
	g_scale = gl_load() ? (g_applied < fit ? g_applied : fit) * 0.01f : 1.0f;   /* (no GL: no scale, the mouse as it is) */
	if (!d) return;
	g_cx = (float)((WIN_W(d) - 640) / 2 + 320);
	g_cy = (float)((WIN_H(d) - 480) / 2 + 240);
}

/* The menus' scale on the projection, about their middle; 0 if they're drawn as they are. A
 * picture of w x h (0: the menus' 640 x 480) gets at most the 25% step it fits the screen at. */
static int scale_begin(int *mode, int w, int h)
{
	WMtWindow *d = WMgDesktop;

	scale_update();
	if (w > 0 && h > 0 && d)
		while (g_scale > 1.0f && (w * g_scale > WIN_W(d) || h * g_scale > WIN_H(d))) g_scale -= 0.25f;
	if (g_scale <= 1.0f) {
		/* as they are, but plain text in Tahoma made at the size (menu_text.c): not for a splash */
		if (w > 0 || h > 0 || !gl.ok) return 0;
		hud_smooth_frame();   /* (as at a scale: the GL functions menu_text.c binds with, a lost context's names dropped) */
		menu_text_begin_plain(g_cx, g_cy);
		g_drawing = 2;
		return 2;
	}
	gl.GetIntegerv(GL_MATRIX_MODE, mode);
	gl.MatrixMode(GL_PROJECTION);
	gl.PushMatrix();
	gl.Translatef(g_cx, g_cy, 0.0f);
	gl.Scalef(g_scale, g_scale, 1.0f);
	gl.Translatef(-g_cx, -g_cy, 0.0f);
	gl.MatrixMode((u32)*mode);
	hud_smooth_frame();   /* (the copies: dropped with a lost context or another level) */
	menu_text_begin(g_scale, g_cx, g_cy);
	g_drawing = 1;
	return 1;
}

static void scale_end(int mode, int kind)
{
	g_drawing = 0;
	menu_text_end();
	if (kind == 2) return;   /* (100%: no projection to put back) */
	gl.MatrixMode(GL_PROJECTION);
	gl.PopMatrix();
	gl.MatrixMode((u32)mode);
}

float menu_scale_now(void) { return g_scale; }

void ONI_FC menu_scale_display(void)
{
	int mode = 0, scaled = scale_begin(&mode, 0, 0);
	WMrDisplay();
	if (scaled) scale_end(mode, scaled);
}

/* An overlay drawn like the menus over the running game (music.c, from the console display hook):
 * the menus' scale on the projection about their middle, their pictures' copies and Tahoma text at
 * the size, until menu_scale_overlay_end. *scale and the middle (*cx, *cy) put a point of the
 * menus' pixels on the screen: (p - c) * scale + c. Returns what menu_scale_overlay_end takes. */
static int g_overlayMode;
int menu_scale_overlay_begin(float *scale, float *cx, float *cy)
{
	int kind;
	if (!WMgDesktop) {   /* (no desktop to center on: the screen's middle) */
		g_cx = (float)((M3rScreen_Width() - 640) / 2 + 320);
		g_cy = (float)((M3rScreen_Height() - 480) / 2 + 240);
	}
	kind = scale_begin(&g_overlayMode, 0, 0);
	*scale = kind == 1 ? g_scale : 1.0f;
	*cx = g_cx;
	*cy = g_cy;
	return kind;
}

void menu_scale_overlay_end(int kind)
{
	if (kind) scale_end(g_overlayMode, kind);
}

/* A level's splash screen (ONrGameState_SplashScreen: the chapter's picture as the level starts,
 * and the win and lose pictures) is drawn by its own loop (0x4f5220), centered at its own size, not
 * by WMrDisplay: its picture (M3rDraw_BigBitmap 0x41f6e0, called at 0x4f5314) gets the menus' scale
 * too. Only the picture: the fade over the whole screen after it is drawn as it is. */
static void ONI_FC splash_picture(void *picture, void *point, u32 width, u32 height, u32 shade, u32 alpha)
{
	int mode = 0, scaled = scale_begin(&mode, (int)(width & 0xffff), (int)(height & 0xffff));
	smooth_picture(picture);   /* (its tiles are smoothed whole: hud_smooth.c) */
	M3rDraw_BigBitmap(picture, point, width, height, shade, alpha);
	if (scaled) scale_end(mode, scaled);
	scale_update();   /* (the menus' own scale again, for the mouse) */
}

/* WM's texture draw (0x469fc0) for each tile of a TXMB picture, from its tile loop (0x46a2dd): EBX holds
 * the picture there, EDX the tile. The tile is noted for hud_smooth.c (a background, smoothed whole),
 * then the draw goes on as it was. */
#define DCrDraw_TextureRef   0x469fc0
#define DCcDraw_TileCall     0x46a2dd
static void picture_tile(u8 *picture, u8 *tile) { smooth_picture_tile(picture, tile); }
__attribute__((naked, used)) static void tile_draw_hook(void)
{
	__asm__ volatile(
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"pushl %%edx\n\t"
		"pushl %%ebx\n\t"
		"call %P0\n\t"
		"addl $8, %%esp\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"pushl $0x469fc0\n\t"
		"ret\n" :: "i"(picture_tile));
}

/* A point on the screen, in the menus' own pixels */
static void to_menu(u8 *ev)
{
	short *p = (short *)(ev + 4);
	float x = (p[0] - g_cx) / g_scale + g_cx, y = (p[1] - g_cy) / g_scale + g_cy;
	p[0] = (short)(x < 0 ? x - 0.5f : x + 0.5f);
	p[1] = (short)(y < 0 ? y - 0.5f : y + 0.5f);
}

static u32 ONI_FC event_get(u8 *ev)
{
	u32 r = LIrInputEvent_Get(ev);
	u32 type = *(u32 *)ev;
	if ((r & 0xff) && g_scale > 1.0f && type >= 1 && type <= 7) to_menu(ev);   /* (mouse move, buttons down and up) */
	return r;
}

static u32 ONI_FC mouse_get(u8 *out)
{
	u32 r = LIrMouse_Get(out);
	if (g_scale > 1.0f) to_menu(out);
	return r;
}

/* Motoko's textured primitives, while the menus draw scaled: their texture's Area copy */
static u32 prim(u32 slot, const float *points, const void *uvs)
{
	PrimFn fn = *(PrimFn *)(M3gEngine + slot);
	u32 saved = 0, r;
	u8 *texture;

	if (!g_drawing) return fn(points, uvs);
	if (slot == 0x24 && menu_text_draw(fn, points, (const float *)uvs, g_drawing == 2 ? 1.0f : g_scale, g_cx, g_cy)) return 0;   /* text: Tahoma at the size */
	if (g_drawing == 2) return fn(points, uvs);   /* (100%: the rest as it is) */
	texture = smooth_swap(g_scale, menu_redraw() ? SMOOTH_REDRAW : SMOOTH_AREA, &saved);
	r = fn(points, uvs);
	hud_smooth_restore(texture, saved);
	return r;
}

static u32 ONI_FC triangle(const float *points, const void *uvs) { return prim(0x20, points, uvs); }
static u32 ONI_FC sprite(const float *points, const void *uvs) { return prim(0x24, points, uvs); }

/* Popup menus (a dropdown's list, WM_Menu.c's WMrMenu_Locate 0x46e830: ECX the menu, EDX its place,
 * [fixed]) are fitted on the desktop: moved up, or split into columns, so every item is on the
 * screen. That is the whole screen in the menus' pixels; at a scale only the middle of it shows
 * (from c - c / scale to c + (size - c) / scale), and a long list (the resolutions, biggest last)
 * went past the screen's bottom. While they're placed, the desktop's rectangle (WMrWindow_GetRect
 * 0x474e60, called at 0x46e869) is the part that shows, from 0, 0 (Oni's fitting takes the top and
 * left as 0); the place goes in from there and back after. Its two calls: 0x46ffe0 and 0x470ad3
 * (WMiPopupMenu_SetMenuPosition). */
#define WMrMenu_Locate      ((void (ONI_FC *)(WMtWindow *, short *, u32))0x46e830)
#define WMrWindow_GetRect   ((u32 (ONI_FC *)(WMtWindow *, short *))0x474e60)
#define WMcMenu_DesktopRect 0x46e869
static const u32 g_locateCalls[] = { 0x46ffe0, 0x470ad3 };
static int g_shown[2];   /* while a menu is placed at a scale: the size that shows; else 0 */

static u32 ONI_FC menu_desktop_rect(WMtWindow *w, short *rect)
{
	u32 r = WMrWindow_GetRect(w, rect);
	if (g_shown[0] > 0 && g_shown[1] > 0) {
		rect[0] = rect[1] = 0;
		rect[2] = (short)g_shown[0];
		rect[3] = (short)g_shown[1];
	}
	return r;
}

static void ONI_FC menu_locate(WMtWindow *menu, short *at, u32 fixed)
{
	WMtWindow *d = WMgDesktop;
	float l, t, r, b;
	int x0, y0;

	if (!d || !at || g_scale <= 1.0f) {
		WMrMenu_Locate(menu, at, fixed);
		return;
	}
	l = g_cx - g_cx / g_scale;
	t = g_cy - g_cy / g_scale;
	r = g_cx + (WIN_W(d) - g_cx) / g_scale;
	b = g_cy + (WIN_H(d) - g_cy) / g_scale;
	x0 = (int)l + ((float)(int)l < l);   /* (whole pixels inside it) */
	y0 = (int)t + ((float)(int)t < t);
	g_shown[0] = (int)r - x0;
	g_shown[1] = (int)b - y0;
	at[0] = (short)(at[0] - x0);
	at[1] = (short)(at[1] - y0);
	WMrMenu_Locate(menu, at, fixed);
	g_shown[0] = g_shown[1] = 0;
	at[0] = (short)(at[0] + x0);
	at[1] = (short)(at[1] + y0);
	WMrWindow_SetLocation(menu, at[0], at[1]);
}

/* `mov eax,[0x560a30]; jmp [eax+slot]` (8 bytes) becomes `jmp fn` */
static int patch_engine_jump(u32 at, u8 slot, void *fn)
{
	u8 expected[8] = { 0xa1, 0x30, 0x0a, 0x56, 0x00, 0xff, 0x60, slot };
	u8 jmp[8] = { 0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90 };
	u32 rel = (u32)fn - (at + 5);
	if (!code_matches(at, expected, sizeof expected)) return 0;
	for (int i = 0; i < 4; i++) jmp[1 + i] = (u8)(rel >> (8 * i));
	patch_write(at, jmp, sizeof jmp);
	return 1;
}

void menu_scale_install(void)
{
	int draws = 0, mice = 0;

	/* the mouse first: with the drawing scaled and the mouse not, clicks would miss */
	if (!patch_call(WMcEventCall, (u32)LIrInputEvent_Get, (u32)event_get)) {
		log_msg("menu scale: WMrUpdate's event call changed, the menus keep their size");
		return;
	}
	for (u32 i = 0; i < sizeof g_mouseCalls / sizeof g_mouseCalls[0]; i++)
		mice += patch_call(g_mouseCalls[i], (u32)LIrMouse_Get, (u32)mouse_get);
	for (u32 i = 0; i < sizeof g_drawCalls / sizeof g_drawCalls[0]; i++)
		draws += patch_call(g_drawCalls[i], (u32)WMrDisplay, (u32)menu_scale_display);
	if (!patch_call(DCcDraw_TileCall, DCrDraw_TextureRef, (u32)tile_draw_hook))
		log_msg("menu scale: WM's picture tile call changed, background pictures get the menus' redraw");
	if (!patch_call(ONcSplash_PictureCall, (u32)M3rDraw_BigBitmap, (u32)splash_picture))
		log_msg("menu scale: the splash screen's picture call changed, splash pictures keep their size");
	if (patch_call(WMcMenu_DesktopRect, (u32)WMrWindow_GetRect, (u32)menu_desktop_rect)) {
		int placed = 0;
		for (u32 i = 0; i < sizeof g_locateCalls / sizeof g_locateCalls[0]; i++)
			placed += patch_call(g_locateCalls[i], (u32)WMrMenu_Locate, (u32)menu_locate);
		if (placed != (int)(sizeof g_locateCalls / sizeof g_locateCalls[0]))
			log_msg("menu scale: %d of %u popup menu placements patched", placed, (u32)(sizeof g_locateCalls / sizeof g_locateCalls[0]));
	} else
		log_msg("menu scale: the popup menus' desktop call changed, a long dropdown can pass the screen's edge");
	if (!patch_engine_jump(M3cTriangleJump, 0x20, triangle) || !patch_engine_jump(M3cSpriteJump, 0x24, sprite))
		log_msg("menu scale: Motoko's primitives changed, scaled menus stay blurred (GL_LINEAR)");
	log_msg("menu scale: patched (%d of %u menu draws, %d of %u mouse reads, the event; setting %d%%)", draws,
	        (u32)(sizeof g_drawCalls / sizeof g_drawCalls[0]), mice, (u32)(sizeof g_mouseCalls / sizeof g_mouseCalls[0]),
	        menu_scale_percent());
}
