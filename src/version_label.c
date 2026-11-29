/* "Arklite v0.7.0" in the bottom-left corner of the screen, in the menus (user, 2026-11-21): the main
 * menu and every page outside a level (Options, Custom Game, Host and Join, Load Game, a level's
 * loading screen), never over a level, its pause menu included. White, plain (not bold) Tahoma.
 *
 * Drawn with OpenGL right before the swap, as a test build's label (test_build.c, the same hook in
 * screenshot.c, so F12 shots have it), but from a real font: GDI draws the line once in Tahoma at
 * the menus' size (Oni's menu text is 9 point, a 12 px em, times the scale the menus are drawn at:
 * Menu UI Scale, at most what the resolution fits, so it follows Apply), white on black
 * with grayscale antialiasing, and its coverage becomes the alpha of white pixels that
 * glDrawPixels puts on screen. No texture: Oni names its own GL textures. Every GL state touched is
 * pushed and popped. The version is the VERSION file's (ARKLITE_VERSION up to its "+commit"). */
#include "arklite.h"

__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
__declspec(dllimport) HANDLE WINAPI GetModuleHandleA(const char *);
__declspec(dllimport) void * WINAPI WindowFromDC(void *);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
typedef struct { int left, top, right, bottom; } RECT;
__declspec(dllimport) int    WINAPI GetClientRect(void *, RECT *);
void *memset(void *, int, unsigned);

typedef struct {
	u32 biSize; int biWidth, biHeight; u16 biPlanes, biBitCount;
	u32 biCompression, biSizeImage; int biXPelsPerMeter, biYPelsPerMeter; u32 biClrUsed, biClrImportant;
	u32 bmiColors[1];
} BITMAPINFO;
typedef struct { int cx, cy; } SIZE;

__declspec(dllimport) HANDLE WINAPI CreateCompatibleDC(HANDLE);
__declspec(dllimport) int    WINAPI DeleteDC(HANDLE);
__declspec(dllimport) HANDLE WINAPI CreateDIBSection(HANDLE, const BITMAPINFO *, u32, void **, HANDLE, u32);
__declspec(dllimport) HANDLE WINAPI SelectObject(HANDLE, HANDLE);
__declspec(dllimport) int    WINAPI DeleteObject(HANDLE);
__declspec(dllimport) HANDLE WINAPI CreateFontW(int, int, int, int, int, u32, u32, u32, u32, u32, u32, u32, u32, const u16 *);
__declspec(dllimport) u32    WINAPI SetTextColor(HANDLE, u32);
__declspec(dllimport) int    WINAPI SetBkMode(HANDLE, int);
__declspec(dllimport) int    WINAPI TextOutW(HANDLE, int, int, const u16 *, int);
__declspec(dllimport) int    WINAPI GetTextExtentPoint32W(HANDLE, const u16 *, int, SIZE *);
__declspec(dllimport) int    WINAPI GdiFlush(void);

#define FW_NORMAL           400
#define DEFAULT_CHARSET     1
#define OUT_TT_ONLY_PRECIS  7
#define ANTIALIASED_QUALITY 4
#define FF_SWISS_VARIABLE   0x22
#define TRANSPARENT         1

#define ONrLevel_GetCurrent ((u16 (ONI_FC *)(void))0x5054c0)

#define EM_PX     12   /* Oni's menu text: Tahoma 9 point at 96 dpi */
#define MARGIN_PX 8    /* from the screen's left and bottom edges, at 100% */

/* ---- OpenGL --------------------------------------------------------------------------------- */
#define GL_ENABLE_BIT        0x00002000
#define GL_COLOR_BUFFER_BIT  0x00004000
#define GL_CURRENT_BIT       0x00000001
#define GL_PIXEL_MODE_BIT    0x00000020
#define GL_VIEWPORT_BIT      0x00000800
#define GL_TRANSFORM_BIT     0x00001000
#define GL_CLIENT_PIXEL_STORE_BIT 0x00000001
#define GL_MODELVIEW         0x1700
#define GL_PROJECTION        0x1701
#define GL_TEXTURE_1D        0x0de0
#define GL_TEXTURE_2D        0x0de1
#define GL_DEPTH_TEST        0x0b71
#define GL_LIGHTING          0x0b50
#define GL_FOG               0x0b60
#define GL_ALPHA_TEST        0x0bc0
#define GL_SCISSOR_TEST      0x0c11
#define GL_STENCIL_TEST      0x0b90
#define GL_BLEND             0x0be2
#define GL_SRC_ALPHA         0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_ACTIVE_TEXTURE    0x84e0
#define GL_MAX_TEXTURE_UNITS 0x84e2
#define GL_TEXTURE0          0x84c0
#define GL_UNPACK_ALIGNMENT  0x0cf5
#define GL_UNPACK_ROW_LENGTH 0x0cf2
#define GL_UNPACK_SKIP_ROWS  0x0cf3
#define GL_UNPACK_SKIP_PIXELS 0x0cf4
#define GL_UNPACK_SWAP_BYTES 0x0cf0
#define GL_UNPACK_LSB_FIRST  0x0cf1
#define GL_RGBA              0x1908
#define GL_UNSIGNED_BYTE     0x1401

static struct {
	int state;   /* 0 not looked up, 1 ready, 2 missing */
	void (WINAPI *GetIntegerv)(u32, int *);
	void (WINAPI *PushAttrib)(u32);
	void (WINAPI *PopAttrib)(void);
	void (WINAPI *PushClientAttrib)(u32);
	void (WINAPI *PopClientAttrib)(void);
	void (WINAPI *MatrixMode)(u32);
	void (WINAPI *PushMatrix)(void);
	void (WINAPI *PopMatrix)(void);
	void (WINAPI *LoadIdentity)(void);
	void (WINAPI *Ortho)(double, double, double, double, double, double);
	void (WINAPI *Viewport)(int, int, int, int);
	void (WINAPI *Disable)(u32);
	void (WINAPI *Enable)(u32);
	void (WINAPI *BlendFunc)(u32, u32);
	void (WINAPI *PixelStorei)(u32, int);
	void (WINAPI *PixelZoom)(float, float);
	void (WINAPI *RasterPos2i)(int, int);
	void (WINAPI *DrawPixels)(int, int, u32, u32, const void *);
	void (WINAPI *ActiveTexture)(u32);   /* GL 1.3 / ARB_multitexture, if there */
} gl;

static int gl_load(void)
{
	HANDLE m;
	void *(WINAPI *wgl_proc)(const char *);
	if (gl.state) return gl.state == 1;
	gl.state = 2;
	if (!(m = GetModuleHandleA("opengl32.dll"))) return 0;
#define L(f, n) if (!(*(void **)&gl.f = GetProcAddress(m, n))) return 0
	L(GetIntegerv, "glGetIntegerv"); L(PushAttrib, "glPushAttrib"); L(PopAttrib, "glPopAttrib");
	L(PushClientAttrib, "glPushClientAttrib"); L(PopClientAttrib, "glPopClientAttrib");
	L(MatrixMode, "glMatrixMode"); L(PushMatrix, "glPushMatrix"); L(PopMatrix, "glPopMatrix");
	L(LoadIdentity, "glLoadIdentity"); L(Ortho, "glOrtho"); L(Viewport, "glViewport"); L(Disable, "glDisable");
	L(Enable, "glEnable"); L(BlendFunc, "glBlendFunc"); L(PixelStorei, "glPixelStorei"); L(PixelZoom, "glPixelZoom");
	L(RasterPos2i, "glRasterPos2i"); L(DrawPixels, "glDrawPixels");
#undef L
	wgl_proc = (void *)GetProcAddress(m, "wglGetProcAddress");
	if (wgl_proc) {
		*(void **)&gl.ActiveTexture = wgl_proc("glActiveTextureARB");
		if (!gl.ActiveTexture) *(void **)&gl.ActiveTexture = wgl_proc("glActiveTexture");
	}
	gl.state = 1;
	return 1;
}

/* ---- The line, drawn by GDI ---------------------------------------------------------------- */

static u8 *g_px;            /* RGBA, bottom row first (glDrawPixels' order) */
static int g_w, g_h, g_em;  /* its size, and the em it was made at (0: none yet) */
static int g_failed;        /* GDI couldn't draw it: not tried again */

static void make(int em)
{
	static const char prefix[] = "Arklite v";
	static const u16 tahoma[] = { 'T', 'a', 'h', 'o', 'm', 'a', 0 };
	u16 text[48];
	int n = 0;
	HANDLE dc = 0, font = 0, old_font = 0, bitmap = 0, old_bitmap = 0;
	u8 *bits = 0;
	SIZE size;

	for (const char *c = prefix; *c; c++) text[n++] = (u8)*c;
	for (const char *c = ARKLITE_VERSION; *c && *c != '+' && n < 47; c++) text[n++] = (u8)*c;   /* (0.7.0, not +commit) */
	text[n] = 0;

	if (g_px) VirtualFree(g_px, 0, 0x8000);
	g_px = 0;
	g_w = g_h = 0;
	g_em = em;
	if (!(dc = CreateCompatibleDC(0))) goto fail;
	font = CreateFontW(-em, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY,
	                   FF_SWISS_VARIABLE, tahoma);
	if (!font) goto fail;
	old_font = SelectObject(dc, font);
	if (!GetTextExtentPoint32W(dc, text, n, &size) || size.cx <= 0 || size.cy <= 0) goto fail;

	BITMAPINFO bmi = { 0 };
	bmi.biSize = 40;
	bmi.biWidth = size.cx + 2;   /* (an italic-free face, but a pixel each side for antialiased ink) */
	bmi.biHeight = -size.cy;     /* top-down */
	bmi.biPlanes = 1;
	bmi.biBitCount = 32;
	bitmap = CreateDIBSection(dc, &bmi, 0, (void **)&bits, 0, 0);
	if (!bitmap || !bits) goto fail;
	old_bitmap = SelectObject(dc, bitmap);
	memset(bits, 0, (u32)(bmi.biWidth * size.cy * 4));
	SetTextColor(dc, 0xffffff);
	SetBkMode(dc, TRANSPARENT);
	GdiFlush();
	TextOutW(dc, 1, 0, text, n);
	GdiFlush();

	g_w = bmi.biWidth;
	g_h = size.cy;
	if (!(g_px = VirtualAlloc(0, (u32)(g_w * g_h * 4), 0x3000, 4))) goto fail;
	for (int y = 0; y < g_h; y++)
		for (int x = 0; x < g_w; x++) {
			const u8 *p = bits + (y * g_w + x) * 4;
			u8 c = p[0] > p[1] ? p[0] : p[1], *q = g_px + ((g_h - 1 - y) * g_w + x) * 4;
			if (p[2] > c) c = p[2];
			q[0] = q[1] = q[2] = 0xff;   /* white, the ink's coverage as alpha */
			q[3] = c;
		}
	goto done;
fail:
	if (!g_failed++) log_msg("version label: GDI couldn't draw Tahoma at %d px: no label", em);
	if (g_px) VirtualFree(g_px, 0, 0x8000);
	g_px = 0;
done:
	if (old_bitmap) SelectObject(dc, old_bitmap);
	if (bitmap) DeleteObject(bitmap);
	if (old_font) SelectObject(dc, old_font);
	if (font) DeleteObject(font);
	if (dc) DeleteDC(dc);
}

/* ---- Drawing ------------------------------------------------------------------------------- */

static void draw(int w, int h, int x, int y)
{
	int units = 1, active = 0;

	gl.PushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_PIXEL_MODE_BIT | GL_VIEWPORT_BIT | GL_TRANSFORM_BIT);
	gl.PushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
	if (gl.ActiveTexture) {   /* every unit's texturing off (GL_ENABLE_BIT saved them all) */
		gl.GetIntegerv(GL_ACTIVE_TEXTURE, &active);
		gl.GetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
		if (units < 1 || units > 8) units = 1;
		for (int u = 0; u < units; u++) {
			gl.ActiveTexture(GL_TEXTURE0 + u);
			gl.Disable(GL_TEXTURE_1D);
			gl.Disable(GL_TEXTURE_2D);
		}
		gl.ActiveTexture(GL_TEXTURE0);
	} else {
		gl.Disable(GL_TEXTURE_1D);
		gl.Disable(GL_TEXTURE_2D);
	}
	gl.Disable(GL_DEPTH_TEST); gl.Disable(GL_LIGHTING); gl.Disable(GL_FOG); gl.Disable(GL_ALPHA_TEST);
	gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_STENCIL_TEST);
	gl.Enable(GL_BLEND);
	gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	gl.PixelZoom(1, 1);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
	gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	gl.PixelStorei(GL_UNPACK_SKIP_ROWS, 0);
	gl.PixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
	gl.PixelStorei(GL_UNPACK_SWAP_BYTES, 0);
	gl.PixelStorei(GL_UNPACK_LSB_FIRST, 0);
	gl.Viewport(0, 0, w, h);
	gl.MatrixMode(GL_PROJECTION); gl.PushMatrix(); gl.LoadIdentity(); gl.Ortho(0, w, 0, h, -1, 1);   /* y up: the image's bottom left */
	gl.MatrixMode(GL_MODELVIEW); gl.PushMatrix(); gl.LoadIdentity();

	gl.RasterPos2i(x, y);
	gl.DrawPixels(g_w, g_h, GL_RGBA, GL_UNSIGNED_BYTE, g_px);

	gl.MatrixMode(GL_MODELVIEW); gl.PopMatrix();
	gl.MatrixMode(GL_PROJECTION); gl.PopMatrix();
	if (gl.ActiveTexture) gl.ActiveTexture((u32)active);
	gl.PopClientAttrib();
	gl.PopAttrib();   /* (the matrix mode with GL_TRANSFORM_BIT, the raster position with GL_CURRENT_BIT) */
}

void version_label_present(void *dc)
{
	void *win;
	RECT r;
	int scale, em;

	if (ONrLevel_GetCurrent()) return;   /* a level (its pause menu too): no label */
	if (g_failed || !(win = WindowFromDC(dc)) || !GetClientRect(win, &r) || r.right <= 0 || r.bottom <= 0 || !gl_load()) return;
	scale = (int)(menu_scale_now() * 100.0f + 0.5f);   /* the menus' own: the setting, at most what this resolution fits */
	if (scale < 100) scale = 100;
	em = (EM_PX * scale + 50) / 100;
	if (em != g_em) make(em);
	if (!g_px) return;
	draw(r.right, r.bottom, (MARGIN_PX * scale + 50) / 100, (MARGIN_PX * scale + 50) / 100);
}
