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
 * its character (which of the font's glyph arrays it's in: 0 is Windows-1252, 0x80 and up text.c's
 * codes). How far the UVs were cut from the cell's gives the whole box and which sides were clipped.
 *
 * Placing. The layout stays Oni's: each glyph sits where Oni's box lands on screen, its baseline on
 * the box's (box top + ascender), its advance centered on the box's width (GDI's advance at a size
 * is not exactly the scale times the small one's), both on whole pixels, so the atlas's texels meet
 * the screen's pixels one to one. Ink beyond the box (a side bearing) is kept, but not past a side
 * Oni clipped. The sprite then goes to Oni's own primitive, with our atlas's GL name in the cache
 * texture's place (+0x9c) as hud_smooth.c swaps it; a cache texture waiting for its upload (+0xa0,
 * a glyph Oni just drew into it) first gets an empty sprite, so the driver uploads it then and not
 * into our name. */
#include "arklite.h"

__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
void *memset(void *, int, unsigned);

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
} Glyph;

typedef struct { u32 key; Glyph g; } Wide;

#define FACES    16
#define WIDE_MAX 512

typedef struct {
	int    em, style;        /* em 0: a free slot */
	int    failed;           /* not made: asked again, answered at once */
	HANDLE font;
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
static float  g_s, g_cx, g_cy;

/* The line being drawn, laid out again: each glyph's pen from the line's start in Oni's pixels and
 * at the size on screen (Tahoma's advances, times g_lineK so the line ends where Oni's does) */
#define LINE_MAX 512
typedef struct { u8 *glyph; int oni; float pen; } LineGlyph;
static LineGlyph g_line[LINE_MAX];
static int       g_lineCount, g_lineNext;
static float     g_lineK;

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

/* Draws c into the face's atlas. GetGlyphOutlineW's 65-level gray bitmap of the outline, not
 * TextOut: Wine's Tahoma carries bitmap strikes for 8 to 16 px (EBDT), which TextOut draws instead,
 * thin and aliased; the gray bitmap is always drawn from the outline (and real Tahoma has none). */
static void glyph_make(Face *f, Glyph *g, u32 c, int checkFace)
{
	static const MAT2 identity = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	u16 wc = (u16)c, index = 0;
	GLYPHMETRICS gm;
	HANDLE old;
	u32 need, pitch;
	int w, h;

	g->state = G_FAIL;
	if (!c || c > 0xffff) return;
	old = SelectObject(g_dc, f->font);
	if (checkFace && (GetGlyphIndicesW(g_dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) == 0xffffffffu || index == 0xffff))
		goto done;   /* not in Tahoma: Oni's glyph (its Area copy) */
	memset(&gm, 0, sizeof gm);
	need = GetGlyphOutlineW(g_dc, wc, GGO_GRAY8_BITMAP, &gm, 0, 0, &identity);
	if (need == GDI_ERROR || gm.gmCellIncX < 0) goto done;
	g->adv = (u16)gm.gmCellIncX;
	if (!need) {   /* no ink (a space) */
		g->w = g->h = 0;
		g->state = G_MADE;
		goto done;
	}
	w = (int)gm.gmBlackBoxX;
	h = (int)gm.gmBlackBoxY;
	pitch = ((u32)w + 3) & ~3u;
	if (w <= 0 || h <= 0 || pitch * (u32)h > need) goto done;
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
	if (g_rgba_size < need + (u32)(w * h * 4)) {
		if (g_rgba) VirtualFree(g_rgba, 0, 0x8000);
		g_rgba_size = need + (u32)(w * h * 4) < 262144 ? 262144 : need + (u32)(w * h * 4);
		g_rgba = VirtualAlloc(0, g_rgba_size, 0x3000, 4);
		if (!g_rgba) { g_rgba_size = 0; goto done; }
	}
	u8 *gray = g_rgba + (u32)(w * h * 4);
	if (GetGlyphOutlineW(g_dc, wc, GGO_GRAY8_BITMAP, &gm, need, gray, &identity) == GDI_ERROR) goto done;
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
	g->left = (short)gm.gmptGlyphOrigin.x;
	g->top = (short)-gm.gmptGlyphOrigin.y;   /* (its y is up from the baseline) */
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
	if (g->state == G_NONE) glyph_make(f, g, c, key >= 256);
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
	if (style < 0 || style > 2) return 0;
	em = round_i((float)round_i(FONT_SIZE(font) * 96.0f / 72.0f) * s);
	if (em < 4 || em > 400 || !(f = face_get(em, style)) || !(g = glyph_get(f, key, c))) return 0;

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
		pen = round_i((bx - (float)g_line[j].oni - cx) * s + cx + g_line[j].pen);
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
	if (g_disabled) return;
	if (!gl_load()) { g_disabled = 1; return; }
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

/* The line's layout at the size on screen (the drawer's walk: 0x42dbd4..0x42dee7) */
static void line_layout(u8 *font, const u8 *str, u32 n)
{
	Face *f;
	int style = (int)FONT_STYLE(font), em, oni = 0;
	float pen = 0.0f;

	g_lineCount = g_lineNext = 0;
	if (style < 0 || style > 2) return;
	em = round_i((float)round_i(FONT_SIZE(font) * 96.0f / 72.0f) * g_s);
	if (em < 4 || em > 400 || !(f = face_get(em, style))) return;
	for (u32 i = 0; i < n && g_lineCount < LINE_MAX; i++) {
		u32 hi = str[0], lo = str[1], key, c;
		u8 *array, *glyph;
		Glyph *g;
		if (!(hi & 0x80) || hi == 0xff) { lo = hi; hi = 0; }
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
		g_line[g_lineCount].pen = pen;
		g_lineCount++;
		oni += *(u16 *)(glyph + 2);
		pen += (float)g->adv;
	}
	if (pen <= 0.0f || oni <= 0) { g_lineCount = 0; return; }
	g_lineK = (float)oni * g_s / pen;
	for (int i = 0; i < g_lineCount; i++) g_line[i].pen *= g_lineK;
}

static void ONI_FC line(void *context, const char *s, u32 n, u32 shade, u32 alpha, void *bounds, void *dc)
{
	u8 *before = g_lineFont;
	g_lineFont = *(u8 **)((u8 *)context + 4);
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
