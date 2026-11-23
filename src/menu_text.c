/* Menu UI Scale's text (menu_scale.c): every glyph the menus draw at a scale is drawn from Tahoma
 * made at that size, one texel to a screen pixel, never a stretched picture of Oni's small one.
 *
 * Oni's glyphs are bitmaps (TSFFTahoma: 7, 9, 10, 12 and 14 point, plain, bold and italic), Windows
 * Tahoma at 96 dpi (big_font.c: a -(points * 96 / 72) px em). Stretched to 200% they come out as
 * blocks or blur, however they're resampled. So here GDI draws Tahoma again at the size on screen:
 * a round(em * scale) px em, grayscale antialiased from the outline (GetGlyphOutlineW, 65 levels;
 * Oni's cache keeps 16), into
 * an atlas texture of our own for each size and style, a glyph at a time as the menus first use it.
 * Windows has Tahoma and Wine ships its own; with none, the text keeps the Area copy (menu_scale.c).
 *
 * Where. Oni lays a line out in its own pixels (the line drawer 0x42dac0: ECX the context, its font
 * at +4; EDX the string; then the count, shade, alpha, bounds and draw context) and draws each
 * glyph as a sprite of its box (as wide as the glyph's advance, as tall as the font) from the box's
 * cell in the font's cache texture, clipped to the line's bounds (0x469340) and, for the windows,
 * to the draw context's (DCrDraw_Glyph 0x469670). The three calls of the line drawer (0x42da6e,
 * 0x42e00a, 0x42e174) come here first to note the font; the sprite comes to menu_scale.c, which
 * asks here before anything else. The sprite's UVs give the cell (the font's private data: cells
 * of cell_w x cell_h, u/v ratio; cell {glyph, time, u0 v0 u1 v1}), the cell its glyph, the glyph
 * its character (which of the font's glyph arrays it's in: 0 is Oni's code page, big_font_unicode,
 * 0x80 and up text.c's codes). How far the UVs were cut from the cell's gives the whole box and which sides were clipped.
 *
 * Placing. The line stays where Oni lays it and as long: its baseline on the boxes' (box top +
 * ascender), its glyphs spaced again at the size (Spacing, below: the design's places and even ink
 * gaps, not the small font's advances times the scale), all on whole pixels, so the atlas's texels
 * meet the screen's pixels one to one. A glyph outside a laid-out line centers its advance on its box. Ink beyond the box (a side bearing) is kept, but not past a side
 * Oni clipped. The sprite then goes to Oni's own primitive, with our atlas's GL name in the cache
 * texture's place (+0x9c) as hud_smooth.c swaps it; a cache texture waiting for its upload (+0xa0,
 * a glyph Oni just drew into it) first gets an empty sprite, so the driver uploads it then and not
 * into our name. */
#include "arklite.h"

__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

/* ---- GDI ----------------------------------------------------------------------------------- */

typedef struct {
	int tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth,
	    tmWeight, tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
	u16 tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
	u8  tmItalic, tmUnderlined, tmStruckOut, tmPitchAndFamily, tmCharSet;
	u8  pad[3];
} TEXTMETRICW;

typedef struct { u16 fract; short value; } FIXED;
typedef struct { FIXED eM11, eM12, eM21, eM22; } MAT2;
typedef struct { int x, y; } POINT;
typedef struct { u32 gmBlackBoxX, gmBlackBoxY; POINT gmptGlyphOrigin; short gmCellIncX, gmCellIncY; } GLYPHMETRICS;

__declspec(dllimport) HANDLE WINAPI CreateCompatibleDC(HANDLE);
__declspec(dllimport) HANDLE WINAPI SelectObject(HANDLE, HANDLE);
__declspec(dllimport) int    WINAPI DeleteObject(HANDLE);
__declspec(dllimport) HANDLE WINAPI CreateFontW(int, int, int, int, int, u32, u32, u32, u32, u32, u32, u32, u32, const u16 *);
__declspec(dllimport) int    WINAPI GetTextMetricsW(HANDLE, TEXTMETRICW *);
__declspec(dllimport) int    WINAPI GetTextFaceW(HANDLE, int, u16 *);
__declspec(dllimport) u32    WINAPI GetGlyphIndicesW(HANDLE, const u16 *, int, u16 *, u32);
__declspec(dllimport) u32    WINAPI GetGlyphOutlineW(HANDLE, u32, u32, GLYPHMETRICS *, u32, void *, const MAT2 *);
typedef struct {
	u32 biSize; int biWidth, biHeight; u16 biPlanes, biBitCount;
	u32 biCompression, biSizeImage; int biXPelsPerMeter, biYPelsPerMeter; u32 biClrUsed, biClrImportant;
	u32 bmiColors[1];
} BITMAPINFO;
__declspec(dllimport) HANDLE WINAPI CreateDIBSection(HANDLE, const BITMAPINFO *, u32, void **, HANDLE, u32);
__declspec(dllimport) u32    WINAPI SetTextColor(HANDLE, u32);
__declspec(dllimport) int    WINAPI SetBkMode(HANDLE, int);
__declspec(dllimport) int    WINAPI TextOutW(HANDLE, int, int, const u16 *, int);
__declspec(dllimport) int    WINAPI GdiFlush(void);

#define FW_NORMAL           400
#define FW_BOLD             700
#define DEFAULT_CHARSET     1
#define OUT_TT_ONLY_PRECIS  7
#define ANTIALIASED_QUALITY 4
#define FF_SWISS_VARIABLE   0x22
#define GGI_MARK_NONEXISTING_GLYPHS 1
#define GGO_GRAY8_BITMAP    6
#define GDI_ERROR           0xffffffffu

/* ---- Oni ----------------------------------------------------------------------------------- */

#define M3gDrawState      (*(u8 ***)0x6b8cb0)   /* [4] the texture, as committed for the draw */
#define GLgBound          (*(u8 **)0x560614)
#define cNotBound         ((u8 *)0xffffffff)
#define TXMP_GLNAME(t)    (*(u32 *)((t) + 0x9c))
#define TXMP_DIRTY(t)     (*(u8 *)((t) + 0xa0))

#define FONT_SIZE(f)      (*(u16 *)((f) + 0x6))
#define FONT_STYLE(f)     (*(u32 *)((f) + 0x8))
#define FONT_ASCENDER(f)  (*(short *)((f) + 0xc))
#define FONT_DESCENDER(f) (*(short *)((f) + 0xe))
#define FONT_ARRAYS(f)    ((u8 **)((f) + 0x14))
#define GLYPH_BYTES       0x14
#define GLYPH_WIDTH(g)    (*(short *)((g) + 4))
#define GLYPH_CELL(g)     (*(u8 **)((g) + 0x10))

typedef struct {
	u8   *glyph;
	u32  time;
	float u0, v0, u1, v1;
} Cell;

typedef struct {
	u32   cell_w, cell_h, cells, cols, rows;
	float u_ratio, v_ratio;
	u8    *texture;
	Cell  *cell;
} Private;

#define TSiContext_DrawTextLine 0x42dac0
typedef void (ONI_FC *LineFn)(void *, const char *, u32, u32, u32, void *, void *);
static const u32 g_lineCalls[] = { 0x42da6e, 0x42e00a, 0x42e174 };

/* ---- GL ------------------------------------------------------------------------------------ */

#define GL_TEXTURE_2D         0x0de1
#define GL_UNSIGNED_BYTE      0x1401
#define GL_RGBA               0x1908
#define GL_RGBA8              0x8058
#define GL_LINEAR             0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S     0x2802
#define GL_TEXTURE_WRAP_T     0x2803
#define GL_CLAMP_TO_EDGE      0x812f
#define GL_NO_ERROR           0

static struct {
	int  loaded, ok;
	void (WINAPI *GenTextures)(int, u32 *);
	void (WINAPI *DeleteTextures)(int, const u32 *);
	void (WINAPI *TexImage2D)(u32, int, int, int, int, int, u32, u32, const void *);
	void (WINAPI *TexSubImage2D)(u32, int, int, int, int, int, u32, u32, const void *);
	void (WINAPI *TexParameteri)(u32, u32, int);
	u32  (WINAPI *GetError)(void);
	void *(WINAPI *GetCurrentContext)(void);
} gl;

static int gl_load(void)
{
	HANDLE m;
	if (gl.loaded) return gl.ok;
	gl.loaded = 1;
	if (!(m = GetModuleHandleA("opengl32.dll"))) return 0;
	gl.GenTextures = GetProcAddress(m, "glGenTextures");
	gl.DeleteTextures = GetProcAddress(m, "glDeleteTextures");
	gl.TexImage2D = GetProcAddress(m, "glTexImage2D");
	gl.TexSubImage2D = GetProcAddress(m, "glTexSubImage2D");
	gl.TexParameteri = GetProcAddress(m, "glTexParameteri");
	gl.GetError = GetProcAddress(m, "glGetError");
	gl.GetCurrentContext = GetProcAddress(m, "wglGetCurrentContext");
	gl.ok = gl.GenTextures && gl.DeleteTextures && gl.TexImage2D && gl.TexSubImage2D && gl.TexParameteri && gl.GetError &&
	        gl.GetCurrentContext;
	if (!gl.ok) log_msg("menu text: OpenGL functions missing, scaled menus keep Oni's glyphs");
	return gl.ok;
}

/* ---- Faces: Tahoma at one pixel size and style, and its atlas ------------------------------ */

enum { G_NONE, G_MADE, G_FAIL };

typedef struct {
	u16  x, y, w, h;     /* ink in the atlas (w 0: none, a space) */
	short left, top;     /* the ink's top left from the pen on the baseline */
	u16  adv;            /* GDI's advance */
	u8   state;
	float dadv;          /* the design's advance at this size (unhinted) */
	float off;           /* the design's ink center minus this bitmap's (how far hinting moved it) */
	u32  edge;           /* its h rows' ink edges in the face's pool (NO_EDGES: none kept) */
} Glyph;

/* A row's ink, from the pen, in 1/64 px: l the left edge, r the right (EDGE_NONE: an empty row) */
typedef struct { short l, r; } Edge;
#define EDGE_NONE 0x7fff
#define NO_EDGES  0xffffffffu

typedef struct { u32 key; Glyph g; } Wide;

#define FACES    16
#define WIDE_MAX 512
#define DESIGN_EM 2048       /* Tahoma's units per em: its metrics at this size are the design's */

typedef struct {
	int    em, style;        /* em 0: a free slot */
	int    failed;           /* not made: asked again, answered at once */
	HANDLE font;
	HANDLE design;           /* the same at DESIGN_EM px, for the unhinted metrics */
	Edge  *edges;
	u32    edgeCount, edgeCap;
	int    ascent, descent;
	u32    tex;
	int    side, shelf_x, shelf_y, shelf_h, full;
	u32    used;             /* the menu frame it last drew in */
	Glyph  g[256];           /* glyph array 0, by byte */
	Wide   wide[WIDE_MAX];   /* text.c's codes */
	int    wides;
} Face;

static Face   g_face[FACES];
static HANDLE g_dc;
static u8    *g_rgba;
static u32    g_rgba_size;
static void  *g_context;
static u32    g_frame;
static int    g_disabled;        /* no Tahoma, or no GL */
static u8    *g_lineFont;        /* the font of the line Oni is drawing */
static int    g_active;          /* the menus are drawing at a scale */
/* At 100% (menu_scale.c draws the menus as they are): only Tahoma's plain style is drawn again.
 * Oni's own plain 10 point bitmap has one-pixel stems with 16 levels of gray, and looked broken at
 * 100% (the user, 2026-11-22, on the Join page's plain text); its bold, the menus' usual text,
 * stays Oni's. */
static int    g_plainOnly;
/* At 100% the plain style is not Tahoma at Oni's size but the version label's Tahoma (version_label.c:
 * TextOutW, FW_NORMAL, grayscale antialiasing asked for) at its size at 125%, (12 * 125 + 50) / 100 =
 * 15 px (the user, 2026-11-22). At that size Wine's Tahoma draws from its bitmap strike: crisp
 * one-bit glyphs, so each is drawn by TextOutW as the label is, not from the outline. Its lines are
 * laid out with its own advances (13% longer than Oni's 10 point ones: mp_menu.c measures with
 * them at 100%, menu_text_label_widths), from where Oni starts the line, or set back by the
 * difference for a centered or right-aligned one (the text context's format, +8). */
#define LABEL_STYLE   3     /* a face drawn the label's way */
#define LABEL_EM      15
#define TScHCenter    2
#define TScHRight     4
static u32    g_lineFormat;      /* the line Oni is drawing: its context's format */
static int    g_lineShift;       /* the line moved by this for its alignment (100%; a padded font's line) */
static float  g_s, g_cx, g_cy;

/* The line being drawn, laid out again: each glyph's pen from the line's start in Oni's pixels and
 * at the size on screen (whole pixels: Spacing below; the line ends where Oni's does) */
#define LINE_MAX 512
typedef struct { u8 *glyph; int oni; float pen; } LineGlyph;
static LineGlyph g_line[LINE_MAX];
static int       g_lineCount, g_lineNext;

static int round_i(float v) { return v < 0 ? -(int)(-v + 0.5f) : (int)(v + 0.5f); }

static int is_tahoma(HANDLE dc)
{
	static const u16 want[] = { 'T', 'a', 'h', 'o', 'm', 'a', 0 };
	u16 face[32] = { 0 };
	int i;
	if (!GetTextFaceW(dc, 32, face)) return 0;
	for (i = 0; want[i]; i++)
		if (face[i] != want[i]) return 0;
	return !face[i];
}

static void face_free(Face *f, int deleteTexture)
{
	if (f->tex && deleteTexture) gl.DeleteTextures(1, &f->tex);
	if (f->font) DeleteObject(f->font);
	if (f->design) DeleteObject(f->design);
	if (f->edges) VirtualFree(f->edges, 0, 0x8000);
	memset(f, 0, sizeof *f);
}


static Face *face_get(int em, int style)
{
	static const u16 name[] = { 'T', 'a', 'h', 'o', 'm', 'a', 0 };
	Face *f = 0;
	TEXTMETRICW tm;
	HANDLE old;
	u8 *zero;

	for (int i = 0; i < FACES; i++)
		if (g_face[i].em == em && g_face[i].style == style) {
			g_face[i].used = g_frame;
			return g_face[i].failed ? 0 : &g_face[i];
		}
	for (int i = 0; i < FACES; i++)   /* a free slot, else the one unused longest (never one this frame draws with) */
		if (!g_face[i].em) { f = &g_face[i]; break; }
	if (!f) {
		for (int i = 0; i < FACES; i++)
			if (g_face[i].used != g_frame && (!f || g_face[i].used < f->used)) f = &g_face[i];
		if (!f) return 0;
		face_free(f, 1);
	}
	f->em = em;
	f->style = style;
	f->used = g_frame;
	f->failed = 1;
	f->font = CreateFontW(-em, 0, 0, 0, style == 1 ? FW_BOLD : FW_NORMAL, style == 2, 0, 0, DEFAULT_CHARSET,
	                      OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, FF_SWISS_VARIABLE, name);
	if (!f->font) return 0;
	old = SelectObject(g_dc, f->font);
	if (!is_tahoma(g_dc)) {
		SelectObject(g_dc, old);
		log_msg("menu text: no Tahoma here, scaled menus keep Oni's glyphs (Area copies)");
		g_disabled = 1;
		return 0;
	}
	GetTextMetricsW(g_dc, &tm);
	SelectObject(g_dc, old);
	f->design = CreateFontW(-DESIGN_EM, 0, 0, 0, style == 1 ? FW_BOLD : FW_NORMAL, style == 2, 0, 0, DEFAULT_CHARSET,
	                        OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, FF_SWISS_VARIABLE, name);
	f->ascent = tm.tmAscent;
	f->descent = tm.tmDescent;
	for (f->side = 256; f->side < 4096 && f->side * f->side < 300 * em * em; f->side <<= 1) {}
	zero = VirtualAlloc(0, (u32)(f->side * f->side * 4), 0x3000, 4);
	if (!zero) return 0;
	for (int i = 0; i < 32 && gl.GetError() != GL_NO_ERROR; i++) {}
	gl.GenTextures(1, &f->tex);
	smooth_bind(f->tex);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	smooth_store_default();
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, f->side, f->side, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero);
	smooth_store_restore();
	VirtualFree(zero, 0, 0x8000);
	if (gl.GetError() != GL_NO_ERROR) {
		log_msg("menu text: no %dx%d atlas for Tahoma %d px", f->side, f->side, em);
		gl.DeleteTextures(1, &f->tex);
		f->tex = 0;
		return 0;
	}
	f->failed = 0;
	log_msg("menu text: Tahoma %d px %s: ascent %d, descent %d, atlas %dx%d", em,
	        style == 1 ? "bold" : style == 2 ? "italic" : "plain", f->ascent, f->descent, f->side, f->side);
	return f;
}

/* GetGlyphOutlineW's gray levels (0..64) as coverage; a texel under INK_MIN is no ink */
#define INK_MIN 2

/* ---- The plain style's weight --------------------------------------------------------------
 *
 * Tahoma has Regular and Bold only. Regular at the menus' sizes has one-pixel stems: next to the
 * menus' Bold it read as a light weight, "two extremes" (the user, 2026-11-22, on the Join page at
 * 100%). So a plain glyph is made heavier as it's drawn: grown right by d px and up by d / 2 (the
 * coverage's max with itself shifted, a fraction as a weaker copy one pixel further), d the amount
 * that puts Regular's ink halfway to Bold's for the same text. Measured on the PC's own Tahoma
 * the first time a size is drawn (weight_measure): Microsoft's (Windows) and Wine's differ, 13 px
 * wants 0.48 px on Windows and 0.60 under Wine (tmp/joinui/weight/gdical.c on both, 2026-11-22).
 * Wine's values, if GDI can't measure: */
static const struct { int em; float d; } g_plainWeight[] = {
	{ 13, 0.595f }, { 16, 0.743f }, { 20, 0.830f }, { 26, 0.976f }, { 33, 1.312f }, { 39, 1.458f }, { 52, 1.838f },
};
#define PLAIN_WEIGHTS ((int)(sizeof g_plainWeight / sizeof g_plainWeight[0]))

static float plain_weight_table(int em)
{
	if (em <= g_plainWeight[0].em) return g_plainWeight[0].d * (float)em / (float)g_plainWeight[0].em;
	for (int i = 1; i < PLAIN_WEIGHTS; i++)
		if (em <= g_plainWeight[i].em) {
			float t = (float)(em - g_plainWeight[i - 1].em) / (float)(g_plainWeight[i].em - g_plainWeight[i - 1].em);
			return g_plainWeight[i - 1].d + t * (g_plainWeight[i].d - g_plainWeight[i - 1].d);
		}
	return g_plainWeight[PLAIN_WEIGHTS - 1].d * (float)em / (float)g_plainWeight[PLAIN_WEIGHTS - 1].em;
}

static int grow_px(float d) { return d > 0.0f ? (int)d + ((float)(int)d < d) : 0; }

static void embolden(const u8 *in, int ip, int w, int h, u8 *o, u8 *tmp, float d, float dv);

/* in: w x h coverage (0..64, pitch ip) -> o: (w + grow_px(d)) x (h + grow_px(dv)), pitch its width;
 * tmp: room for (w + grow_px(d)) x h */
static void embolden(const u8 *in, int ip, int w, int h, u8 *o, u8 *tmp, float d, float dv)
{
	int n = (int)d, m = (int)dv, W = w + grow_px(d), H = h + grow_px(dv), ey = grow_px(dv);
	float fr = d - (float)n, fv = dv - (float)m;

	for (int y = 0; y < h; y++)   /* right */
		for (int x = 0; x < W; x++) {
			float v = x < w ? in[y * ip + x] : 0.0f;
			for (int j = 1; j <= n; j++)
				if (x - j >= 0 && x - j < w && in[y * ip + x - j] > v) v = in[y * ip + x - j];
			if (fr > 0.0f && x - n - 1 >= 0 && x - n - 1 < w && fr * in[y * ip + x - n - 1] > v) v = fr * in[y * ip + x - n - 1];
			tmp[y * W + x] = (u8)(v + 0.5f);
		}
	for (int r = 0; r < H; r++)   /* up: output row r is source row r - ey */
		for (int x = 0; x < W; x++) {
			int y = r - ey;
			float v = y >= 0 && y < h ? tmp[y * W + x] : 0.0f;
			for (int j = 1; j <= m; j++)
				if (y + j >= 0 && y + j < h && tmp[(y + j) * W + x] > v) v = tmp[(y + j) * W + x];
			if (fv > 0.0f && y + m + 1 >= 0 && y + m + 1 < h && fv * tmp[(y + m + 1) * W + x] > v) v = fv * tmp[(y + m + 1) * W + x];
			o[r * W + x] = (u8)(v + 0.5f);
		}
}
static float coverage(u32 v) { return v >= 64 ? 1.0f : (float)v / 64.0f; }

/* Room for n more rows of edges in the face's pool (grown as glyphs come), or 0 */
static Edge *edge_room(Face *f, u32 n)
{
	if (f->edgeCount + n > f->edgeCap) {
		u32 cap = f->edgeCap ? f->edgeCap * 2 : 4096;
		Edge *e;
		while (cap < f->edgeCount + n) cap *= 2;
		if (!(e = VirtualAlloc(0, cap * sizeof(Edge), 0x3000, 4))) return 0;
		if (f->edges) {
			memcpy(e, f->edges, f->edgeCount * sizeof(Edge));
			VirtualFree(f->edges, 0, 0x8000);
		}
		f->edges = e;
		f->edgeCap = cap;
	}
	f->edgeCount += n;
	return f->edges + f->edgeCount - n;
}

/* Draws c into the face's atlas. GetGlyphOutlineW's 65-level gray bitmap of the outline, not
 * TextOut: Wine's Tahoma carries bitmap strikes for 8 to 16 px (EBDT), which TextOut draws instead,
 * thin and aliased; the gray bitmap is always drawn from the outline (and real Tahoma has none). */
/* The weight for a plain em (above): the text's ink in Regular and in Bold at that size, then the d
 * whose emboldened Regular has the ink halfway (a bisection, as gdical.c). -1 when GDI can't. */
static const char g_weightText[] = "Server Ping Players Version Ready: Play joins it. Daodan for All Fast Screamer Package 53000 0 B";

static float weight_ink(HANDLE font, float d, u8 *buf, u32 size)
{
	static const MAT2 identity = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	HANDLE old = SelectObject(g_dc, font);
	float sum = 0.0f;
	for (const char *c = g_weightText; *c; c++) {
		GLYPHMETRICS gm;
		u32 need;
		if (*c == ' ') continue;
		memset(&gm, 0, sizeof gm);
		need = GetGlyphOutlineW(g_dc, (u8)*c, GGO_GRAY8_BITMAP, &gm, 0, 0, &identity);
		if (need == GDI_ERROR || !need) continue;
		int w = (int)gm.gmBlackBoxX, h = (int)gm.gmBlackBoxY, pitch = (w + 3) & ~3, W = w + grow_px(d), H = h + grow_px(d * 0.5f);
		u8 *gray = buf, *tmp = buf + need, *out = tmp + (u32)(W * h);
		if (w <= 0 || h <= 0 || need + (u32)(W * h) + (u32)(W * H) > size ||
		    GetGlyphOutlineW(g_dc, (u8)*c, GGO_GRAY8_BITMAP, &gm, need, gray, &identity) == GDI_ERROR) {
			sum = -1.0f;
			break;
		}
		if (d > 0.0f) embolden(gray, pitch, w, h, out, tmp, d, d * 0.5f);
		else out = gray, W = pitch;
		for (int y = 0; y < (d > 0.0f ? H : h); y++)
			for (int x = 0; x < (d > 0.0f ? W : w); x++) {
				u32 v = out[y * W + x];
				sum += v >= 64 ? 1.0f : (float)v / 64.0f;
			}
	}
	SelectObject(g_dc, old);
	return sum;
}

static float weight_measure(int em)
{
	static const u16 name[] = { 'T', 'a', 'h', 'o', 'm', 'a', 0 };
	HANDLE reg, bold;
	u8 *buf;
	u32 size = 1u << 20;
	float r, b, lo = 0.0f, hi = (float)em * 0.2f, d = -1.0f;

	if (!g_dc || !(buf = VirtualAlloc(0, size, 0x3000, 4))) return -1.0f;
	reg = CreateFontW(-em, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, FF_SWISS_VARIABLE, name);
	bold = CreateFontW(-em, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, FF_SWISS_VARIABLE, name);
	if (reg && bold && (r = weight_ink(reg, 0.0f, buf, size)) > 0.0f && (b = weight_ink(bold, 0.0f, buf, size)) > r) {
		for (int i = 0; i < 20; i++) {
			float m = (lo + hi) * 0.5f, ink = weight_ink(reg, m, buf, size);
			if (ink < 0.0f) { lo = hi = -1.0f; break; }
			if (ink < (r + b) * 0.5f) lo = m;
			else hi = m;
		}
		if (lo >= 0.0f) d = (lo + hi) * 0.5f;
		if (d >= 0.0f) log_msg("menu text: plain weight at %d px: %d/1000 px (ink: Regular %d, Bold %d)", em, round_i(d * 1000.0f), round_i(r), round_i(b));
	}
	if (reg) DeleteObject(reg);
	if (bold) DeleteObject(bold);
	VirtualFree(buf, 0, 0x8000);
	return d;
}

static float plain_weight(int em)
{
	static struct { int em; float d; } cache[24];
	static int n;
	float d;
	for (int i = 0; i < n; i++)
		if (cache[i].em == em) return cache[i].d;
	if ((d = weight_measure(em)) < 0.0f) {
		d = plain_weight_table(em);
		log_msg("menu text: plain weight at %d px not measured, Wine's: %d/1000 px", em, round_i(d * 1000.0f));
	}
	if (n < 24) cache[n].em = em, cache[n++].d = d;
	return d;
}

/* A glyph drawn as version_label.c draws its line: TextOutW, white on black into a 32-bit DIB, the
 * coverage the brightest channel; then cut to its ink. Out: its size, its place from the pen and the
 * baseline, and its coverage (0..64, as GetGlyphOutlineW's) in g_labelInk, w x h. 0: no ink or no GDI. */
static u8 g_labelInk[64 * 64];

static int label_glyph(Face *f, u16 wc, int adv, int *ow, int *oh, int *ol, int *ot)
{
	BITMAPINFO bmi;
	HANDLE bitmap, old;
	u8 *bits = 0;
	int pad = f->em, bw = adv + 2 * f->em, bh = f->ascent + f->descent + 2, x0 = bw, y0 = bh, x1 = -1, y1 = -1, ok = 0;

	if (bw <= 0 || bw > 256 || bh <= 0 || bh > 128) return 0;
	memset(&bmi, 0, sizeof bmi);
	bmi.biSize = 40;
	bmi.biWidth = bw;
	bmi.biHeight = -bh;   /* top-down */
	bmi.biPlanes = 1;
	bmi.biBitCount = 32;
	if (!(bitmap = CreateDIBSection(g_dc, &bmi, 0, (void **)&bits, 0, 0)) || !bits) {
		if (bitmap) DeleteObject(bitmap);
		return 0;
	}
	old = SelectObject(g_dc, bitmap);   /* (the face's font is selected: glyph_make) */
	memset(bits, 0, (u32)(bw * bh * 4));
	SetTextColor(g_dc, 0xffffff);
	SetBkMode(g_dc, 1 /* TRANSPARENT */);
	GdiFlush();
	TextOutW(g_dc, pad, 1, &wc, 1);   /* the baseline at row 1 + ascent */
	GdiFlush();
	for (int y = 0; y < bh; y++)
		for (int x = 0; x < bw; x++) {
			const u8 *p = bits + (y * bw + x) * 4;
			if (p[0] | p[1] | p[2]) {
				if (x < x0) x0 = x;
				if (x > x1) x1 = x;
				if (y < y0) y0 = y;
				if (y > y1) y1 = y;
			}
		}
	if (x1 >= x0 && (x1 - x0 + 1) * (y1 - y0 + 1) <= (int)sizeof g_labelInk) {
		*ow = x1 - x0 + 1;
		*oh = y1 - y0 + 1;
		*ol = x0 - pad;
		*ot = y0 - 1 - f->ascent;
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++) {
				const u8 *p = bits + (y * bw + x) * 4;
				u32 c = p[0] > p[1] ? p[0] : p[1];
				if (p[2] > c) c = p[2];
				g_labelInk[(y - y0) * *ow + (x - x0)] = (u8)((c * 64 + 127) / 255);
			}
		ok = 1;
	}
	SelectObject(g_dc, old);
	DeleteObject(bitmap);
	return ok;
}

/* The label face's advances for ' '..'~' (mp_menu.c's measuring at 100%); 0 without GDI or Tahoma */
int menu_text_label_widths(u8 *out)
{
	static const u16 name[] = { 'T', 'a', 'h', 'o', 'm', 'a', 0 };
	static const MAT2 identity = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	HANDLE dc = g_dc ? g_dc : CreateCompatibleDC(0), font, old;
	int ok = 1;

	if (!dc || g_disabled) return 0;
	if (!g_dc) g_dc = dc;
	font = CreateFontW(-LABEL_EM, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY,
	                   FF_SWISS_VARIABLE, name);
	if (!font) return 0;
	old = SelectObject(dc, font);
	if (!is_tahoma(dc)) ok = 0;
	for (int c = 32; c < 127 && ok; c++) {
		GLYPHMETRICS gm;
		memset(&gm, 0, sizeof gm);
		if (GetGlyphOutlineW(dc, (u32)c, 0 /* GGO_METRICS */, &gm, 0, 0, &identity) == GDI_ERROR || gm.gmCellIncX <= 0 ||
		    gm.gmCellIncX > 255)
			ok = 0;
		else
			out[c - 32] = (u8)gm.gmCellIncX;
	}
	SelectObject(dc, old);
	DeleteObject(font);
	return ok;
}

int menu_text_label_on(void) { return !g_disabled; }

static void glyph_make(Face *f, Glyph *g, u32 c, int checkFace)
{
	static const MAT2 identity = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	u16 wc = (u16)c, index = 0;
	GLYPHMETRICS gm;
	HANDLE old;
	u32 need, pitch;
	int w, h, design = 0;
	float dl = 0.0f, dr = 0.0f;

	g->state = G_FAIL;
	g->edge = NO_EDGES;
	if (!c || c > 0xffff) return;
	old = SelectObject(g_dc, f->font);
	if (checkFace && (GetGlyphIndicesW(g_dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) == 0xffffffffu || index == 0xffff))
		goto done;   /* not in Tahoma: Oni's glyph (its Area copy) */
	memset(&gm, 0, sizeof gm);
	need = GetGlyphOutlineW(g_dc, wc, GGO_GRAY8_BITMAP, &gm, 0, 0, &identity);
	if (need == GDI_ERROR || gm.gmCellIncX < 0) goto done;
	g->adv = (u16)gm.gmCellIncX;
	g->dadv = (float)g->adv;
	g->off = 0.0f;
	if (f->design) {   /* the design's advance and ink, scaled down from DESIGN_EM px */
		GLYPHMETRICS dm;
		float k = (float)f->em / DESIGN_EM;
		memset(&dm, 0, sizeof dm);
		SelectObject(g_dc, f->design);
		if (GetGlyphOutlineW(g_dc, wc, 0 /* GGO_METRICS */, &dm, 0, 0, &identity) != GDI_ERROR && dm.gmCellIncX > 0) {
			g->dadv = dm.gmCellIncX * k;
			dl = dm.gmptGlyphOrigin.x * k;
			dr = (dm.gmptGlyphOrigin.x + (int)dm.gmBlackBoxX) * k;
			design = 1;
		}
		SelectObject(g_dc, f->font);
	}
	if (!need) {   /* no ink (a space) */
		g->w = g->h = 0;
		g->state = G_MADE;
		goto done;
	}
	w = (int)gm.gmBlackBoxX;
	h = (int)gm.gmBlackBoxY;
	pitch = ((u32)w + 3) & ~3u;
	if (w <= 0 || h <= 0 || pitch * (u32)h > need) goto done;
	int bl = gm.gmptGlyphOrigin.x, bt = -gm.gmptGlyphOrigin.y;   /* the bitmap's place: left of the pen, top from the baseline */
	if (f->style == LABEL_STYLE && !label_glyph(f, wc, g->adv, &w, &h, &bl, &bt)) goto done;
	float wd = f->style == 0 ? plain_weight(f->em) : 0.0f;   /* the plain style's weight (above) */
	int gw = w, gh = h;                                      /* GDI's bitmap */
	w += grow_px(wd);
	h += grow_px(wd * 0.5f);
	if (f->shelf_x + w > f->side) {   /* the next shelf (a texel of space around each glyph) */
		f->shelf_x = 0;
		f->shelf_y += f->shelf_h + 1;
		f->shelf_h = 0;
	}
	if (f->shelf_y + h > f->side || w > f->side) {
		if (!f->full) log_msg("menu text: Tahoma %d px's atlas is full", f->em);
		f->full = 1;
		goto done;
	}
	if (f->style == LABEL_STYLE) need = (u32)(gw * gh);   /* (label_glyph's coverage, copied in below) */
	u32 room = (u32)(w * h * 4) + need + (u32)(w * gh) + (u32)(w * h);   /* RGBA, GDI's, the weight's two passes */
	if (g_rgba_size < room) {
		if (g_rgba) VirtualFree(g_rgba, 0, 0x8000);
		g_rgba_size = room < 262144 ? 262144 : room;
		g_rgba = VirtualAlloc(0, g_rgba_size, 0x3000, 4);
		if (!g_rgba) { g_rgba_size = 0; goto done; }
	}
	u8 *gray = g_rgba + (u32)(w * h * 4);
	if (f->style == LABEL_STYLE) {
		for (u32 i = 0; i < need; i++) gray[i] = g_labelInk[i];
		pitch = (u32)gw;
	} else if (GetGlyphOutlineW(g_dc, wc, GGO_GRAY8_BITMAP, &gm, need, gray, &identity) == GDI_ERROR) goto done;
	if (wd > 0.0f) {   /* heavier, then read as the glyph's bitmap from here on */
		u8 *tmp = gray + need, *heavy = tmp + (u32)(w * gh);
		embolden(gray, (int)pitch, gw, gh, heavy, tmp, wd, wd * 0.5f);
		gray = heavy;
		pitch = (u32)w;
	}
	for (int y = 0; y < h; y++)   /* coverage (0..64) in every channel, as Oni's glyph texels */
		for (int x = 0; x < w; x++) {
			u32 v = gray[(u32)y * pitch + x];
			u8 *o = g_rgba + (y * w + x) * 4;
			o[0] = o[1] = o[2] = o[3] = (u8)(v >= 64 ? 255 : (v * 255 + 32) / 64);
		}
	g->x = (u16)f->shelf_x;
	g->y = (u16)f->shelf_y;
	g->w = (u16)w;
	g->h = (u16)h;
	g->left = (short)bl;
	g->top = (short)(bt - (h - gh));   /* (the weight grew it up) */

	/* The ink's edges, to a fraction of a pixel by the edge pixel's coverage: each row's (for the gaps
	 * between glyphs) and the whole bitmap's (to set it where the design's ink is) */
	{
		float colL = 1e9f, colR = -1e9f;
		Edge *e = edge_room(f, (u32)h);
		if (e) g->edge = f->edgeCount - (u32)h;
		for (int y = 0; y < h; y++) {
			int x0 = -1, x1 = -1;
			for (int x = 0; x < w; x++)
				if (gray[(u32)y * pitch + x] >= INK_MIN) { if (x0 < 0) x0 = x; x1 = x; }
			if (x0 < 0) { if (e) e[y].l = e[y].r = EDGE_NONE; continue; }
			float l = g->left + x0 + 1.0f - coverage(gray[(u32)y * pitch + x0]);
			float r = g->left + x1 + coverage(gray[(u32)y * pitch + x1]);
			if (e) { e[y].l = (short)round_i(l * 64.0f); e[y].r = (short)round_i(r * 64.0f); }
		}
		for (int x = 0; x < w; x++) {   /* the bitmap's: its outer columns, by their darkest texel */
			u32 m = 0;
			for (int y = 0; y < h; y++)
				if (gray[(u32)y * pitch + x] > m) m = gray[(u32)y * pitch + x];
			if (m < INK_MIN) continue;
			if (colL > 1e8f) colL = g->left + x + 1.0f - coverage(m);
			colR = g->left + x + coverage(m);
		}
		if (design && colR > colL) g->off = (dl + dr) * 0.5f - (colL + colR) * 0.5f;
	}
	for (int i = 0; i < 32 && gl.GetError() != GL_NO_ERROR; i++) {}
	smooth_bind(f->tex);
	smooth_store_default();
	gl.TexSubImage2D(GL_TEXTURE_2D, 0, g->x, g->y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, g_rgba);
	smooth_store_restore();
	if (gl.GetError() != GL_NO_ERROR) goto done;
	f->shelf_x += w + 1;
	if (h > f->shelf_h) f->shelf_h = h;
	g->state = G_MADE;
done:
	SelectObject(g_dc, old);
}

/* The glyph of key (the array's index << 8 | the byte), character c */
static Glyph *glyph_get(Face *f, u32 key, u32 c)
{
	Glyph *g = 0;

	if (key < 256) g = &f->g[key];
	else {
		for (int i = 0; i < f->wides; i++)
			if (f->wide[i].key == key) { g = &f->wide[i].g; break; }
		if (!g) {
			if (f->wides >= WIDE_MAX) return 0;
			f->wide[f->wides].key = key;
			g = &f->wide[f->wides++].g;
			memset(g, 0, sizeof *g);
		}
	}
	if (g->state == G_NONE) glyph_make(f, g, c, key >= 0x80);   /* (beyond ASCII: Oni's own glyph where Tahoma has none) */
	return g->state == G_MADE ? g : 0;
}

/* Which character Oni's glyph is: its array and place in it */
static u32 glyph_char(u8 *font, u8 *glyph, u32 *key)
{
	for (int hi = 0; hi < 0xff; hi = hi ? hi + 1 : 0x80) {   /* 0, then 0x80..0xfe (0xff is the caret) */
		u8 *a = FONT_ARRAYS(font)[hi];
		u32 at, lo;
		char b[3];
		int n = 0;
		u32 c;
		if (!a || glyph < a || glyph >= a + 256 * GLYPH_BYTES) continue;
		at = (u32)(glyph - a);
		if (at % GLYPH_BYTES) return 0;
		lo = at / GLYPH_BYTES;
		*key = (u32)hi << 8 | lo;
		if (!hi) return big_font_unicode((int)lo);
		b[0] = (char)hi;
		b[1] = (char)lo;
		b[2] = 0;
		c = text_get(b, &n);
		return n == 2 ? c : 0;
	}
	return 0;
}

/* ---- Drawing ------------------------------------------------------------------------------- */

static Cell *cell_at(Private *priv, float uc, float vc)
{
	float cw = (float)priv->cell_w * priv->u_ratio, ch = (float)priv->cell_h * priv->v_ratio;
	int col = (int)(uc / cw), row = (int)(vc / ch);
	u32 index = (u32)row * priv->cols + (u32)col;

#define CELL_HAS(c) ((c)->glyph && (c)->u0 <= uc && uc <= (c)->u1 && (c)->v0 <= vc && vc <= (c)->v1)
	if (col >= 0 && row >= 0 && (u32)col < priv->cols && index < priv->cells && CELL_HAS(&priv->cell[index]))
		return &priv->cell[index];
	for (u32 i = 0; i < priv->cells; i++)
		if (CELL_HAS(&priv->cell[i])) return &priv->cell[i];
	return 0;
#undef CELL_HAS
}

/* A glyph sprite of the menus at scale s about (cx, cy): drawn from our Tahoma (1), or left to
 * the caller (0: not a glyph, or not one we can draw) */
int menu_text_draw(MenuPrimFn sprite, const float *pts, const float *uv, float s, float cx, float cy)
{
	u8 *font = g_lineFont, *texture = M3gDrawState ? M3gDrawState[4] : 0, *glyph;
	Private *priv;
	Cell *cell;
	Face *f;
	Glyph *g;
	u32 key = 0, c, saved;
	int style, em, bw, bh, pen, base;
	float u0 = uv[0], v0 = uv[1], u1 = uv[6], v1 = uv[7], cu, cv, bx, by, side, eps = 1e-6f;
	float qx0, qy0, qx1, qy1, tu0, tv0, tu1, tv1, e;

	if (g_disabled || !font || !texture || !g_dc || !gl.ok) return 0;
	priv = big_font_private(font);
	if (!priv || priv->texture != texture || !priv->cell || !priv->cell_w || !priv->cell_h || !priv->cols ||
	    priv->u_ratio <= 0.0f || priv->v_ratio <= 0.0f)
		return 0;
	if (!(cell = cell_at(priv, (u0 + u1) * 0.5f, (v0 + v1) * 0.5f)) || !(glyph = cell->glyph) ||
	    GLYPH_CELL(glyph) != (u8 *)cell)
		return 0;
	if (!(c = glyph_char(font, glyph, &key))) return 0;
	style = (int)FONT_STYLE(font);
	if (style < 0 || style > 2 || (g_plainOnly && style != 0)) return 0;
	if (g_plainOnly) {   /* 100%: the label's face (above) */
		if (!(f = face_get(LABEL_EM, LABEL_STYLE)) || !(g = glyph_get(f, key, c))) return 0;
	} else {
		em = round_i((float)round_i(FONT_SIZE(font) * 96.0f / 72.0f) * s);
		if (em < 4 || em > 400 || !(f = face_get(em, style)) || !(g = glyph_get(f, key, c))) return 0;
	}

	/* Oni's whole box, in the menus' pixels, from how far the UVs were cut */
	bw = GLYPH_WIDTH(glyph);
	bh = FONT_ASCENDER(font) + FONT_DESCENDER(font);
	cu = cell->u1 - cell->u0;
	cv = cell->v1 - cell->v0;
	if (bw <= 0 || bh <= 0 || cu <= 0.0f || cv <= 0.0f) return 0;
	bx = (float)round_i(pts[0] - (u0 - cell->u0) / cu * (float)bw);
	by = (float)round_i(pts[1] - (v0 - cell->v0) / cv * (float)bh);

	/* on screen: the pen and the baseline on whole pixels. The pen from the line's layout (the glyph's
	 * next place in it); a glyph not in it centers its advance on the box */
	int j = g_lineNext;
	while (j < g_lineCount && g_line[j].glyph != glyph) j++;
	if (j < g_lineCount) {
		g_lineNext = j + 1;
		pen = round_i((bx - (float)g_line[j].oni - cx) * s + cx + g_line[j].pen) + g_lineShift;
	} else
		pen = round_i((bx - cx) * s + cx + ((float)bw * s - (float)g->adv) * 0.5f);
	base = round_i((by + (float)FONT_ASCENDER(font) - cy) * s + cy);
	if (!g->w) return 1;   /* a space */
	side = (float)f->side;
	qx0 = (float)(pen + g->left);
	qy0 = (float)(base + g->top);
	qx1 = qx0 + g->w;
	qy1 = qy0 + g->h;
	tu0 = g->x / side;
	tv0 = g->y / side;
	tu1 = (g->x + g->w) / side;
	tv1 = (g->y + g->h) / side;

	/* where Oni clipped the box, the same edge */
	if (u0 > cell->u0 + eps && qx0 < (e = (pts[0] - cx) * s + cx)) { tu0 += (e - qx0) / side; qx0 = e; }
	if (u1 < cell->u1 - eps && qx1 > (e = (pts[4] - cx) * s + cx)) { tu1 -= (qx1 - e) / side; qx1 = e; }
	if (v0 > cell->v0 + eps && qy0 < (e = (pts[1] - cy) * s + cy)) { tv0 += (e - qy0) / side; qy0 = e; }
	if (v1 < cell->v1 - eps && qy1 > (e = (pts[5] - cy) * s + cy)) { tv1 -= (qy1 - e) / side; qy1 = e; }
	if (qx1 <= qx0 || qy1 <= qy0) return 1;

	float p[8] = { (qx0 - cx) / s + cx, (qy0 - cy) / s + cy, pts[2], pts[3], (qx1 - cx) / s + cx, (qy1 - cy) / s + cy, pts[6], pts[7] };
	float t[8] = { tu0, tv0, tu1, tv0, tu0, tv1, tu1, tv1 };

	if (TXMP_DIRTY(texture)) {   /* the driver's upload first, into the texture's own name */
		float none[8] = { pts[0], pts[1], pts[2], pts[3], pts[0], pts[1], pts[6], pts[7] };
		sprite(none, uv);
		if (TXMP_DIRTY(texture)) return 0;
	}
	saved = TXMP_GLNAME(texture);
	TXMP_GLNAME(texture) = f->tex;
	GLgBound = cNotBound;
	sprite(p, t);
	TXMP_GLNAME(texture) = saved;
	GLgBound = cNotBound;
	return 1;
}

/* Every menu frame drawn at scale s about (cx, cy), around WMrDisplay (menu_scale.c) */
void menu_text_end(void) { g_active = 0; }

void menu_text_begin(float s, float cx, float cy)
{
	void *context;

	g_active = 0;
	g_plainOnly = 0;
	if (g_disabled) return;
	if (!gl_load()) { g_disabled = 1; return; }
	if (!smooth_gl_ready()) return;   /* (its atlases are bound through hud_smooth.c; at 100% nothing else loaded that) */
	if (!g_dc && !(g_dc = CreateCompatibleDC(0))) { g_disabled = 1; return; }
	g_frame++;
	context = gl.GetCurrentContext();
	if (context != g_context)   /* the atlases' names went with the old context */
		for (int i = 0; i < FACES; i++) face_free(&g_face[i], 0);
	g_context = context;
	g_s = s;
	g_cx = cx;
	g_cy = cy;
	g_active = 1;
}

void menu_text_begin_plain(float cx, float cy)
{
	menu_text_begin(1.0f, cx, cy);
	g_plainOnly = g_active;
}

/* ---- Spacing ------------------------------------------------------------------------------
 *
 * A line Oni lays out is as long as its own advances, times the scale (Oni's small glyphs were
 * hinted wide: Tahoma's at the size come out a few percent shorter). Spread by stretching Tahoma's
 * advances and rounding each pen, its gaps came out a pixel off here and there (the user's 200%
 * Options, 2026-11-21): hinting at the size already moves each glyph up to half a pixel from where
 * the design has it (the stems snap: n's ink sits 0.44 px right of the design's, r's right side
 * 0.9 px in) and rounds its advance, and the stretch's rounding adds its own.
 *
 * So the gaps are chosen, a whole pixel each (the glyphs stay sharp, a texel to a pixel), for two
 * things at once: the design's place for every glyph (its unhinted advances, read at DESIGN_EM px,
 * the line's extra length shared out evenly between the glyphs, each bitmap set with its ink's
 * center on the design's) and an even look (the narrowest ink gap of each pair, cap height to
 * baseline, near the same width on every pair); with the line's length kept to Oni's. The weights
 * were fitted to the user's hand-spaced picture of that page (rearranged-in-aseprite.png), checked
 * in game: 126 of its 168 letter pairs come out the same, 43 of the 55 it moved (the stretch: 0). */
#define SPACING_GAP     1.8f    /* the even look's ink gap at 26 px (scaled with the size) */
#define SPACING_EVEN    0.75f   /* its weight against the design's place */
#define SPACING_LENGTH  1.0f    /* the weight of keeping Oni's length */
#define DP_PAIRS        160
#define DP_SPAN         2048
static u8    g_dpChoice[DP_PAIRS][DP_SPAN];
static float g_dpA[DP_SPAN], g_dpB[DP_SPAN];
static Glyph *g_lineG[LINE_MAX];

/* The narrowest ink gap between a and b with b's pen dist px after a's: over the rows from y0 to
 * y1 (up from the baseline: negative), else over any rows both have ink in, else their boxes' */
static float ink_gap(Face *f, Glyph *a, Glyph *b, int dist, int y0, int y1)
{
	int zone = 0x7fffffff, any = 0x7fffffff, ra = -0x7fffffff, lb = 0x7fffffff;
	Edge *ea = f->edges + a->edge, *eb = f->edges + b->edge;

	for (int r = 0; r < a->h; r++)
		if (ea[r].r != EDGE_NONE && ea[r].r > ra) ra = ea[r].r;
	for (int r = 0; r < b->h; r++)
		if (eb[r].l != EDGE_NONE && eb[r].l < lb) lb = eb[r].l;
	for (int y = a->top > b->top ? a->top : b->top; y < a->top + a->h && y < b->top + b->h; y++) {
		Edge *p = ea + (y - a->top), *q = eb + (y - b->top);
		int d;
		if (p->r == EDGE_NONE || q->l == EDGE_NONE) continue;
		d = q->l - p->r;
		if (d < any) any = d;
		if (y >= y0 && y <= y1 && d < zone) zone = d;
	}
	return (float)dist + (float)(zone != 0x7fffffff ? zone : any != 0x7fffffff ? any : lb - ra) / 64.0f;
}

/* Each glyph's pen from the line's start, whole pixels, for a line width px long on screen */
static void line_space(Face *f, int n, float width)
{
	int em = f->em, lo = -round_i(2.0f * em / 26.0f), hi = round_i(3.0f * em / 26.0f), range, pens = 0;
	int y0 = -round_i(20.0f * em / 26.0f);
	float design = 0.0f, track, target, cost[16];

	if (lo > -2) lo = -2;
	if (hi < 3) hi = 3;
	if (hi - lo + 1 > 16) hi = lo + 15;
	range = hi - lo;
	for (int i = 0; i < n; i++) { design += g_lineG[i]->dadv; pens += g_lineG[i]->adv; }
	track = n > 1 ? (width - design) / (float)(n - 1) : 0.0f;
	target = width - (float)pens;

	/* the design's places: x_i = its design pen + i * track + its bitmap's offset */
	float x = 0.0f, prev = 0.0f;
	int dp = n - 1 <= DP_PAIRS && (n - 1) * range + 1 <= DP_SPAN && f->edges;

	for (int i = 0; i < n; i++) {
		float here = x + (float)i * track + g_lineG[i]->off;
		g_line[i].pen = i ? here - prev : 0.0f;   /* for now: the design's distance from the last */
		prev = here;
		x += g_lineG[i]->dadv;
	}
	if (!dp) {   /* too long to weigh: the design's places, rounded */
		float at = 0.0f;
		for (int i = 0; i < n; i++) { at += g_line[i].pen; g_line[i].pen = (float)round_i(at); }
		return;
	}

	/* the gaps: the least cost over the line, by the running sum of the extras (index s - i*lo) */
	g_dpA[0] = 0.0f;
	for (int i = 0; i < n - 1; i++) {
		Glyph *a = g_lineG[i], *b = g_lineG[i + 1];
		float want = g_line[i + 1].pen - (float)a->adv, gap = 0.0f, even = SPACING_GAP * (float)em / 26.0f;
		int ink = a->w && b->w && a->edge != NO_EDGES && b->edge != NO_EDGES;
		if (ink) gap = ink_gap(f, a, b, a->adv, y0, 0);
		for (int e = lo; e <= hi; e++) {
			float c = ((float)e - want) * ((float)e - want);
			if (ink) c += SPACING_EVEN * (gap + (float)e - even) * (gap + (float)e - even);
			cost[e - lo] = c;
		}
		for (int s = 0; s <= (i + 1) * range; s++) g_dpB[s] = 3.0e38f;
		for (int s = 0; s <= i * range; s++) {
			if (g_dpA[s] >= 3.0e38f) continue;
			for (int k = 0; k <= range; k++) {
				float c = g_dpA[s] + cost[k];
				if (c < g_dpB[s + k]) { g_dpB[s + k] = c; g_dpChoice[i][s + k] = (u8)k; }
			}
		}
		for (int s = 0; s <= (i + 1) * range; s++) g_dpA[s] = g_dpB[s];
	}
	int best = 0;
	float bestCost = 3.0e38f;
	for (int s = 0; s <= (n - 1) * range; s++) {
		float sum = (float)(s + (n - 1) * lo), c;
		if (g_dpA[s] >= 3.0e38f) continue;
		c = g_dpA[s] + SPACING_LENGTH * (sum - target) * (sum - target);
		if (c < bestCost) { bestCost = c; best = s; }
	}
	for (int i = n - 2; i >= 0; i--) {   /* back from the end: each pair's extra */
		int k = g_dpChoice[i][best];
		g_line[i + 1].pen = (float)(lo + k);
		best -= k;
	}
	g_line[0].pen = 0.0f;
	for (int i = 1, at = 0; i < n; i++) {
		at += g_lineG[i - 1]->adv + (int)g_line[i].pen;
		g_line[i].pen = (float)at;
	}
}

/* The line's layout at the size on screen (the drawer's walk: 0x42dbd4..0x42dee7) */
static void line_layout(u8 *font, const u8 *str, u32 n)
{
	Face *f;
	int style = (int)FONT_STYLE(font), em, oni = 0;
	float pad = 0.0f;
	int pairs = *(const u8 *)0x42dbe2 != 0xeb;   /* the drawer reads two-byte characters (not Daodan's nomultibyte: text.c) */

	g_lineCount = g_lineNext = 0;
	g_lineShift = 0;
	if (style < 0 || style > 2) return;
	if (g_plainOnly) {   /* 100%: plain lines only, in the label's face */
		if (style != 0 || !(f = face_get(LABEL_EM, LABEL_STYLE))) return;
	} else {
		em = round_i((float)round_i(FONT_SIZE(font) * 96.0f / 72.0f) * g_s);
		if (em < 4 || em > 400 || !(f = face_get(em, style))) return;
	}
	for (u32 i = 0; i < n && g_lineCount < LINE_MAX; i++) {
		u32 hi = str[0], lo = str[1], key, c;
		u8 *array, *glyph;
		Glyph *g;
		if (!pairs || !(hi & 0x80) || hi == 0xff) { lo = hi; hi = 0; }
		if (!(array = FONT_ARRAYS(font)[hi])) continue;   /* Oni stays on the same byte too */
		glyph = array + lo * GLYPH_BYTES;
		str += hi ? 2 : 1;
		c = glyph_char(font, glyph, &key);
		g = c ? glyph_get(f, key, c) : 0;
		if (!g) {   /* one we can't draw: no layout for the line */
			g_lineCount = 0;
			return;
		}
		g_line[g_lineCount].glyph = glyph;
		g_line[g_lineCount].oni = oni;
		g_lineG[g_lineCount] = g;
		g_lineCount++;
		oni += *(u16 *)(glyph + 2);
		if (key >= 0x80 && key < 0x100 && *(u16 *)(glyph + 2) > g->dadv / g_s) pad += *(u16 *)(glyph + 2) - g->dadv / g_s;
	}
	if (oni <= 0 || !g_lineCount) { g_lineCount = 0; return; }
	if (g_plainOnly) {   /* the face's own advances, the line set back for its alignment */
		int at = 0, inkL = 1 << 20, inkR = -(1 << 20);
		for (int i = 0; i < g_lineCount; i++) {
			const Glyph *g = g_lineG[i];
			g_line[i].pen = (float)at;
			if (g->w) {
				if (at + g->left < inkL) inkL = at + g->left;
				if (at + g->left + g->w > inkR) inkR = at + g->left + g->w;
			}
			at += g->adv;
		}
		/* centered: the ink's middle where Oni has its line's middle (its start + half its length) */
		if ((g_lineFormat & TScHCenter) && inkR > inkL) g_lineShift = round_i((float)oni * 0.5f - (float)(inkL + inkR) * 0.5f + 0.001f);
		else if (g_lineFormat & TScHRight) g_lineShift = oni - at;
		return;
	}
	/* A font padded beyond ASCII (the Russian one: its Cyrillic a few px wider than Tahoma's at its
	 * size, т 10 px against 7): the line as long as without the padding, set back for its alignment
	 * as at 100%, not spread to Oni's length (letter-spaced). ASCII, and fonts drawn as Tahoma, keep
	 * Oni's length. */
	if (pad >= 1.0f) {
		if (g_lineFormat & TScHCenter) g_lineShift = round_i(pad * g_s * 0.5f);
		else if (g_lineFormat & TScHRight) g_lineShift = round_i(pad * g_s);
	} else
		pad = 0.0f;
	line_space(f, g_lineCount, ((float)oni - pad) * g_s);
}

static void ONI_FC line(void *context, const char *s, u32 n, u32 shade, u32 alpha, void *bounds, void *dc)
{
	u8 *before = g_lineFont;
	g_lineFont = *(u8 **)((u8 *)context + 4);
	g_lineFormat = *(u16 *)((u8 *)context + 8);   /* (TSrContext_SetFormat 0x42ee30 writes it there) */
	g_lineCount = g_lineNext = 0;
	if (g_active && g_lineFont && s) line_layout(g_lineFont, (const u8 *)s, n & 0xffff);
	((LineFn)TSiContext_DrawTextLine)(context, s, n, shade, alpha, bounds, dc);
	g_lineFont = before;
	g_lineCount = g_lineNext = 0;
}

void menu_text_install(void)
{
	int n = 0;
	for (u32 i = 0; i < sizeof g_lineCalls / sizeof g_lineCalls[0]; i++)
		n += patch_call(g_lineCalls[i], TSiContext_DrawTextLine, (u32)line);
	if (n != (int)(sizeof g_lineCalls / sizeof g_lineCalls[0])) {
		log_msg("menu text: Oni's line drawer calls changed (%d of 3), scaled menus keep Oni's glyphs", n);
		g_disabled = 1;
		return;
	}
	log_msg("menu text: patched (3 line drawer calls)");
}
