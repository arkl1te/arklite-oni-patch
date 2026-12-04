/* Tahoma sizes Oni doesn't have, made at runtime: Arklite's text (mp_hud.c) grows with the screen
 * in real font sizes, never by stretching a smaller size's pictures.
 *
 * Oni's one family, TSFFTahoma, has 7, 9, 10, 12 and 14 point, each plain (0), bold (1) and italic
 * (2). A font (TSFT, OniFoxed BFW_TextSystem.h) is:
 *   +0x6 size (u16), +0x8 style (u32), +0xc ascender, +0xe descender, +0x10 leading, +0x12
 *   leading width (i16 each), +0x14 256 glyph arrays (TSGA: 256 glyphs of 0x14 bytes: code,
 *   advance, width, height, origin x, origin y (u16/i16), offset of its bitmap in longs (u32),
 *   cell (u32, runtime)), +0x414 the count of longs, +0x418 the longs: one byte a pixel, 255 empty,
 *   0 full ink.
 * Every stock glyph is as wide as its advance and as tall as ascender + descender, origin (0,
 * ascender): a box the pen walks over. Bungie's are Windows Tahoma at 96 dpi (14 point: a 19 px em,
 * ascender 19, descender 4, 'A' 13 px), so the sizes here are made the same way: GDI draws each
 * character of Oni's code page (Oni's text is bytes; big_font_unicode) in Tahoma or Tahoma Bold, grayscale antialiased,
 * at a -(points * 96 / 72) px em. Windows has Tahoma, and Wine ships its own; when the face found
 * isn't Tahoma, nothing is made and the text keeps Oni's sizes (log line "big font").
 *
 * The sizes (mp_hud.c): the HUD text's, plain and bold; "FIGHT!"'s, bold; a vote's first line's,
 * bold; "Name is ready"'s, bold; "1 minute remain..."'s, bold; Jamming Guns' "Gun jammed!", bold; the top left corner's
 * names and scores, bold (SLOTS, one font each).
 *
 * A family picks a font by exact size and style (0x42ed50 -> GetBestFont: the size asked, then
 * smaller ones, plain if the style is missing). mp_hud.c puts a copy of the context's family
 * with the made fonts appended on the context while it draws (big_font_family) and puts the
 * original back after, so nothing else ever sees them.
 *
 * Drawing (0x42dac0, the context's string drawer): each glyph is a sprite from a cell of the
 * font's texture, found through the font's template private data (TMrTemplate_PrivateData_GetDataPtr
 * 0x4242c0 with the font private data descriptor *0x6b5444, called at 0x42dae4 and 0x42dc43, the
 * only two reads): {cell width, cell height, cells, cells a row, rows, u ratio, v ratio, the
 * texture (ARGB4444, the cache's format), the cells (0x18 bytes: glyph, last use, u0 v0 u1 v1)}.
 * A glyph without a cell (+0x10 zero) takes the first empty cell or the least recently used one
 * and is drawn into it from its bitmap (0x42cb80/0x42cc40) before the sprite. Our fonts aren't
 * template instances, so those two calls come here first and get our own private data. Every
 * glyph gets its cell and its pixels when the font is made, so nothing is drawn into the texture
 * while playing (each such draw re-uploads the texture); only a font whose glyphs don't fit 1024 x
 * 1024 leaves the rest to Oni's own path. Pixels are written as Oni's drawer writes them into a
 * cleared cell: every 4-bit channel (coverage * 15) >> 8 (0x42cc40, case 0).
 *
 * Each font has SPARE empty cells more than its own 256 glyphs need, for the characters beyond
 * ASCII text.c gives it (glyph arrays 0x80..0xfe, drawn into a cell when first used).
 *
 * The textures are Oni TXMPs (8x8, the dynamic file kept until exit, like char_menu.c's) with
 * pixels of our own memory. A rewind must never see one made, so big_font_prepare makes them all
 * before a networked match starts (char_menu.c hud_textures_prepare), keeps them out of rollback's
 * restores, and a size change later reuses them. */
#include "arklite.h"

__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

/* ---- GDI ----------------------------------------------------------------------------------- */

typedef struct {
	u32 biSize; int biWidth, biHeight; u16 biPlanes, biBitCount;
	u32 biCompression, biSizeImage; int biXPelsPerMeter, biYPelsPerMeter; u32 biClrUsed, biClrImportant;
	u32 bmiColors[1];
} BITMAPINFO;

typedef struct {
	int tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth,
	    tmWeight, tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
	u16 tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
	u8  tmItalic, tmUnderlined, tmStruckOut, tmPitchAndFamily, tmCharSet;
	u8  pad[3];
} TEXTMETRICW;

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
__declspec(dllimport) int    WINAPI GetTextMetricsW(HANDLE, TEXTMETRICW *);
__declspec(dllimport) int    WINAPI GetTextExtentPoint32W(HANDLE, const u16 *, int, SIZE *);
__declspec(dllimport) int    WINAPI GetTextFaceW(HANDLE, int, u16 *);
__declspec(dllimport) int    WINAPI GdiFlush(void);

#define FW_NORMAL           400
#define FW_BOLD             700
#define DEFAULT_CHARSET     1
#define OUT_TT_ONLY_PRECIS  7
#define ANTIALIASED_QUALITY 4
#define FF_SWISS_VARIABLE   0x22
#define TRANSPARENT         1

/* ---- Oni ----------------------------------------------------------------------------------- */

#define TMrTemplate_PrivateData_GetDataPtr ((void *(ONI_FC *)(void *, void *))0x4242c0)
#define TScPrivateData_Call1 0x42dae4
#define TScPrivateData_Call2 0x42dc43
#define M3rTextureMap_New ((u16 (ONI_FC *)(u32, u32, u32, u32, u32, const char *, u8 **))0x41eb00)
#define PIXEL_ARGB4444    0
#define TXMP_W(t)         (*(u16 *)((t) + 0x84))
#define TXMP_H(t)         (*(u16 *)((t) + 0x86))
#define TXMP_TEXELS(t)    (*(u8 **)((t) + 0x94))
#define TXMP_DIRTY(t)     (*(u8 *)((t) + 0xa0))   /* uploaded again when next drawn */

#define FONT_SIZE(f)      (*(u16 *)((f) + 0x6))
#define FONT_STYLE(f)     (*(u32 *)((f) + 0x8))
#define FONT_ASCENDER(f)  (*(short *)((f) + 0xc))
#define FONT_DESCENDER(f) (*(short *)((f) + 0xe))
#define FONT_LEADING(f)   (*(short *)((f) + 0x10))
#define FONT_INSET(f)     (*(short *)((f) + 0x12))
#define FONT_ARRAYS(f)    ((u8 **)((f) + 0x14))
#define FONT_NLONGS(f)    (*(u32 *)((f) + 0x414))
#define FONT_HEAD         0x418                   /* the longs follow */
#define FAMILY_COUNT(y)   (*(u32 *)((y) + 0x14))
#define FAMILY_FONTS(y)   ((u8 **)((y) + 0x18))
#define INSTANCE_HEADER   8                       /* before every instance: its index and file */

typedef struct {
	u8   *glyph;
	u32  time;
	float u0, v0, u1, v1;
} Cell;   /* 0x18 bytes, as Oni's */

typedef struct {
	u32   cell_w, cell_h, cells, cols, rows;
	float u_ratio, v_ratio;
	u8    *texture;
	Cell  *cell;
} Private;   /* TStFont_PrivateData */

#define SLOTS     8        /* the size's plain and bold, the big size's bold ("FIGHT!"), the vote's bold, "is ready"'s bold,
                            * "1 minute remain..."'s bold, the jammed gun's bold, the corner's names' bold */
#define SPARE     256      /* empty cells for characters beyond ASCII (text.c), drawn when first used */
#define MAX_SIDE  1024     /* Arklite's upload limit (texture_clamp.c) */

typedef struct {
	int     points, style;   /* points 0: empty */
	int     failed_points, failed_style;   /* not tried again every frame */
	u8      *block;          /* header, font, longs, glyph array, cells */
	u8      *font;
	u8      *texels;
	u8      *texture;        /* the TXMP, made once */
	u8      *oni_texels;     /* ...its own 8x8 pixels, while it has no font */
	Private priv;
} Slot;

static Slot g_slot[SLOTS];
static u8  *g_family, *g_family_of;   /* our copy, and the family it copies */
static int  g_family_points[SLOTS], g_family_styles[SLOTS];
static int  g_failed;                 /* no Tahoma: Oni's sizes only */

static int round_i(float v) { return (int)(v + 0.5f); }

/* ---- The two private data reads ------------------------------------------------------------ */

static void *ONI_FC font_private(void *descriptor, void *instance)
{
	for (int i = 0; i < SLOTS; i++)
		if (g_slot[i].points && instance == g_slot[i].font) return &g_slot[i].priv;
	return TMrTemplate_PrivateData_GetDataPtr(descriptor, instance);
}

/* A font's private data (its cache texture and cells): ours, or Oni's (menu_text.c) */
void *big_font_private(void *font) { return font_private(*(void **)0x6b5444, font); }

/* ---- Making a font ------------------------------------------------------------------------- */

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

static HANDLE tahoma(int points, int style)
{
	static const u16 name[] = { 'T', 'a', 'h', 'o', 'm', 'a', 0 };
	return CreateFontW(-round_i(points * 96.0f / 72.0f), 0, 0, 0, style == 1 ? FW_BOLD : FW_NORMAL, style == 2, 0, 0,
	                   DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, FF_SWISS_VARIABLE, name);
}

/* ---- Oni's code page ------------------------------------------------------------------------ *
 * Oni's text is bytes, and what a byte >= 0x80 is depends on the game's own font (level 0's
 * TSFFTahoma), which every translation drew again (OniGalore, OBD:Text_encoding): the US and
 * European fonts are Mac OS Roman (the European one with ß, Ê, Ú, ù, ú, û, œ, ¡, ª and ¿ in some
 * of the maths places), the Russian one (Buka's) Windows-1251 with a thin space at 0x81, a box at
 * 0x98 and a plain hyphen at 0xad. Arklite draws Oni's text again in Tahoma (menu_text.c at Menu
 * UI Scale, this file's sizes, chat.c's Diary names), so it reads each byte as the font has it:
 *   - Russian: the font's 0x81 is a 1..3 px blank and 0x98 is drawn (those two, per the wiki);
 *   - else the table whose Tahoma advances fit the font's upper half best (GDI at the font's own
 *     sizes, plain): Windows-1251, Oni's Mac OS Roman or Windows-1252, for other translations;
 *   - no upper half to compare: Oni's Mac OS Roman, as Bungie's font.
 * Decided once, when level 0's family is loaded (until then a byte reads as Windows-1252). */
static const u16 g_upper_1252[128] = {
	0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
	0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178,
	0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf,
	0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
	0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf,
	0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf,
	0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef,
	0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff,
};
/* Mac OS Roman with the European font's letters (0xb6..0xbd, 0xc3, 0xc5, 0xc6), ¤ at 0xdb, no Apple */
static const u16 g_upper_mac[128] = {
	0x00c4, 0x00c5, 0x00c7, 0x00c9, 0x00d1, 0x00d6, 0x00dc, 0x00e1, 0x00e0, 0x00e2, 0x00e4, 0x00e3, 0x00e5, 0x00e7, 0x00e9, 0x00e8,
	0x00ea, 0x00eb, 0x00ed, 0x00ec, 0x00ee, 0x00ef, 0x00f1, 0x00f3, 0x00f2, 0x00f4, 0x00f6, 0x00f5, 0x00fa, 0x00f9, 0x00fb, 0x00fc,
	0x2020, 0x00b0, 0x00a2, 0x00a3, 0x00a7, 0x2022, 0x00b6, 0x00df, 0x00ae, 0x00a9, 0x2122, 0x00b4, 0x00a8, 0x2260, 0x00c6, 0x00d8,
	0x221e, 0x00b1, 0x2264, 0x2265, 0x00a5, 0x00b5, 0x00ca, 0x00da, 0x00f9, 0x00fa, 0x00fb, 0x00aa, 0x00df, 0x0153, 0x00e6, 0x00f8,
	0x00bf, 0x00a1, 0x00ac, 0x00a1, 0x0192, 0x00bf, 0x00aa, 0x00ab, 0x00bb, 0x2026, 0x00a0, 0x00c0, 0x00c3, 0x00d5, 0x0152, 0x0153,
	0x2013, 0x2014, 0x201c, 0x201d, 0x2018, 0x2019, 0x00f7, 0x25ca, 0x00ff, 0x0178, 0x2044, 0x00a4, 0x2039, 0x203a, 0xfb01, 0xfb02,
	0x2021, 0x00b7, 0x201a, 0x201e, 0x2030, 0x00c2, 0x00ca, 0x00c1, 0x00cb, 0x00c8, 0x00cd, 0x00ce, 0x00cf, 0x00cc, 0x00d3, 0x00d4,
	0x0000, 0x00d2, 0x00da, 0x00db, 0x00d9, 0x0131, 0x02c6, 0x02dc, 0x00af, 0x02d8, 0x02d9, 0x02da, 0x00b8, 0x02dd, 0x02db, 0x02c7,
};
/* Windows-1251 as the Russian font draws it: 0x81 a thin space (a space here: Tahoma may lack U+2009, and a
 * line with a glyph Tahoma lacks loses its layout, menu_text.c), 0x98 a box, 0xad a hyphen */
static const u16 g_upper_1251[128] = {
	0x0402, 0x0020, 0x201a, 0x0453, 0x201e, 0x2026, 0x2020, 0x2021, 0x20ac, 0x2030, 0x0409, 0x2039, 0x040a, 0x040c, 0x040b, 0x040f,
	0x0452, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x25a1, 0x2122, 0x0459, 0x203a, 0x045a, 0x045c, 0x045b, 0x045f,
	0x00a0, 0x040e, 0x045e, 0x0408, 0x00a4, 0x0490, 0x00a6, 0x00a7, 0x0401, 0x00a9, 0x0404, 0x00ab, 0x00ac, 0x002d, 0x00ae, 0x0407,
	0x00b0, 0x00b1, 0x0406, 0x0456, 0x0491, 0x00b5, 0x00b6, 0x00b7, 0x0451, 0x2116, 0x0454, 0x00bb, 0x0458, 0x0405, 0x0455, 0x0457,
	0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041a, 0x041b, 0x041c, 0x041d, 0x041e, 0x041f,
	0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042a, 0x042b, 0x042c, 0x042d, 0x042e, 0x042f,
	0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043a, 0x043b, 0x043c, 0x043d, 0x043e, 0x043f,
	0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044a, 0x044b, 0x044c, 0x044d, 0x044e, 0x044f,
};
static const u16 *const g_uppers[3] = { g_upper_1251, g_upper_mac, g_upper_1252 };
static const char *const g_upper_names[3] = { "Windows-1251 (Russian)", "Mac OS Roman (Oni's)", "Windows-1252" };
static const u16 *g_upper;   /* 0 until decided */

#define TAG_TSFF               0x54534646
#define TMrInstance_GetDataPtr ((u16 (ONI_FC *)(u32, const char *, void *))0x4232e0)
#define FAMILY_COUNT(y)        (*(u32 *)((y) + 0x14))
#define FAMILY_FONTS(y)        ((u8 **)((y) + 0x18))
#define FONT_POINTS(f)         (*(u16 *)((f) + 0x6))
#define FONT_STYLE(f)          (*(u32 *)((f) + 0x8))
#define ARRAY0_ADVANCE(a, c)   (*(u16 *)((a) + (c) * 0x14 + 2))

static void code_page_decide(void)
{
	u8 *family = 0;
	u32 n;
	int russian = 0, compared = 0, best = 1;
	u32 err[3] = { 0, 0, 0 };
	HANDLE dc;

	if (TMrInstance_GetDataPtr(TAG_TSFF, "Tahoma", &family) || !family) return;   /* not loaded yet */
	n = FAMILY_COUNT(family) <= 64 ? FAMILY_COUNT(family) : 0;
	for (u32 i = 0; i < n; i++) {
		u8 *f = FAMILY_FONTS(family)[i], *a = f ? FONT_ARRAYS(f)[0] : 0;
		if (a && ARRAY0_ADVANCE(a, 0x81) >= 1 && ARRAY0_ADVANCE(a, 0x81) <= 3 && ARRAY0_ADVANCE(a, 0x98)) russian++;
	}
	if (russian) best = 0;
	else if ((dc = CreateCompatibleDC(0))) {
		for (u32 i = 0; i < n; i++) {
			u8 *f = FAMILY_FONTS(family)[i], *a = f ? FONT_ARRAYS(f)[0] : 0;
			HANDLE font, old;
			if (!a || FONT_STYLE(f) != 0 || FONT_POINTS(f) < 9 || !(font = tahoma(FONT_POINTS(f), 0))) continue;
			old = SelectObject(dc, font);
			if (is_tahoma(dc))
				for (int c = 0x80; c < 0x100; c++) {
					int oni = ARRAY0_ADVANCE(a, c);
					if (!oni || c == 0xa0 || c == 0xad || c == 0xca) continue;   /* (spaces: as wide as anyone liked) */
					compared++;
					for (int t = 0; t < 3; t++) {
						u16 wc = g_uppers[t][c - 0x80];
						SIZE size = { 0, 0 };
						if (wc && GetTextExtentPoint32W(dc, &wc, 1, &size) && size.cx > 0)
							err[t] += (u32)(oni > size.cx ? oni - size.cx : size.cx - oni);
						else
							err[t] += (u32)oni;   /* drawn by the font, nothing in the table */
					}
				}
			SelectObject(dc, old);
			DeleteObject(font);
		}
		DeleteDC(dc);
		if (compared)
			for (int t = 0; t < 3; t++)
				if (err[t] < err[best]) best = t;
	}
	g_upper = g_uppers[best];
	log_msg("text: Oni's font reads as %s (%s; advances off by %u / %u / %u px over %d glyphs: 1251 / Mac / 1252)",
	        g_upper_names[best], russian ? "the Russian font's 0x81 and 0x98" : compared ? "its advances" : "no upper half to compare",
	        err[0], err[1], err[2], compared);
}

/* A byte of Oni's text as Unicode, 0: none */
u16 big_font_unicode(int code)
{
	if (code < 32 || code == 127 || code > 0xff) return 0;
	if (code < 0x80) return (u16)code;
	if (!g_upper) code_page_decide();
	return (g_upper ? g_upper : g_upper_1252)[code - 0x80];
}

/* The slot's font gone: its texture back on its own 8x8 pixels before ours are freed */
static void release(Slot *s)
{
	if (s->texture && s->texels && TXMP_TEXELS(s->texture) == s->texels) {
		TXMP_W(s->texture) = 8;
		TXMP_H(s->texture) = 8;
		TXMP_TEXELS(s->texture) = s->oni_texels;
		TXMP_DIRTY(s->texture) = 1;
	}
	if (s->font) text_font_remove(s->font);
	if (s->block) VirtualFree(s->block, 0, 0x8000);
	if (s->texels) VirtualFree(s->texels, 0, 0x8000);
	s->block = s->font = s->texels = 0;
	s->points = 0;
	memset(&s->priv, 0, sizeof s->priv);
}

static int pow2(int v) { int p = 8; while (p < v) p <<= 1; return p; }

/* Makes the slot's TXMP (once): 8x8 of Oni's, its pixels replaced by ours when a font is made */
static int texture_make(Slot *s, int index)
{
	char name[32];

	if (s->texture) return 1;
	fmt(name, "arklite_font_%d", index);
	if (M3rTextureMap_New(8, 8, PIXEL_ARGB4444, 1, 0, name, &s->texture) || !s->texture) {
		log_msg("big font: can't make texture %s", name);
		s->texture = 0;
		return 0;
	}
	rollback_keep(s->texture - 8, 8 + 0xa4);
	s->oni_texels = TXMP_TEXELS(s->texture);
	return 1;
}

/* Once: GDI's Tahoma 14 against Bungie's (advances of ASCII, ascender, descender), to the log */
static void check_14(const u8 *oni14, int style)
{
	static int done;
	HANDLE dc, font, old;
	TEXTMETRICW tm;
	const u8 *array;
	int differ = 0;

	if (done || !oni14 || !(array = FONT_ARRAYS(oni14)[0])) return;
	done = 1;
	if (!(dc = CreateCompatibleDC(0))) return;
	if ((font = tahoma(14, style))) {
		old = SelectObject(dc, font);
		GetTextMetricsW(dc, &tm);
		for (int code = 32; code < 127; code++) {
			u16 wc = (u16)code;
			SIZE size = { 0, 0 };
			GetTextExtentPoint32W(dc, &wc, 1, &size);
			differ += *(const u16 *)(array + code * 0x14 + 2) != (u16)size.cx;
		}
		log_msg("big font: Tahoma 14 %s from GDI against Oni's: %d of 95 advances differ, ascender %d/%d, descender %d/%d",
		        style == 1 ? "bold" : "plain", differ, tm.tmAscent, FONT_ASCENDER(oni14), tm.tmDescent, FONT_DESCENDER(oni14));
		SelectObject(dc, old);
		DeleteObject(font);
	}
	DeleteDC(dc);
}

/* Builds Tahoma points in style into slot s; header: an instance header to copy (one of the
 * family's) */
static int make_font(Slot *s, int index, int points, int style, const u8 *header)
{
	HANDLE dc = 0, font = 0, bitmap = 0, old_font = 0, old_bitmap = 0;
	TEXTMETRICW tm;
	u8 adv[256] = { 0 };
	u8 *bits = 0;
	int ok = 0, asc, desc, ch, cw = 1, dib_w, n = 0, side_w = 0, side_h = 0, cols = 0, rows = 0;
	u32 longs = 0;

	release(s);
	if (!texture_make(s, index)) return 0;
	dc = CreateCompatibleDC(0);
	font = dc ? tahoma(points, style) : 0;
	if (!font) { log_msg("big font: GDI can't make Tahoma %d", points); goto done; }
	old_font = SelectObject(dc, font);
	if (!is_tahoma(dc)) { log_msg("big font: no Tahoma here, the text keeps Oni's sizes"); g_failed = 1; goto done; }
	GetTextMetricsW(dc, &tm);
	asc = tm.tmAscent;
	desc = tm.tmDescent;
	ch = asc + desc;
	for (int code = 0; code < 256; code++) {
		u16 wc = big_font_unicode(code);
		SIZE size = { 0, 0 };
		if (!wc || !GetTextExtentPoint32W(dc, &wc, 1, &size) || size.cx <= 0) continue;
		adv[code] = (u8)(size.cx < 255 ? size.cx : 255);
		if (adv[code] > cw) cw = adv[code];
		longs += ((u32)adv[code] * (u32)ch + 3) / 4;
		n++;
	}
	if (!n || ch <= 0 || ch > MAX_SIDE || cw > MAX_SIDE) goto done;

	/* the texture: the smallest of 256, 512, 1024 wide that holds every glyph and SPARE more, else
	 * 1024 x 1024 */
	for (side_w = 256; side_w <= MAX_SIDE; side_w <<= 1) {
		cols = side_w / cw;
		if (!cols) continue;
		rows = (n + SPARE + cols - 1) / cols;
		side_h = pow2(rows * ch);
		if (side_h <= side_w) break;
	}
	if (side_w > MAX_SIDE) {
		side_w = side_h = MAX_SIDE;
		cols = side_w / cw;
		rows = side_h / ch;
	}

	/* one block: instance header, font and its longs, the glyph array, the cells */
	u32 font_bytes = INSTANCE_HEADER + FONT_HEAD + longs * 4, array_at = (font_bytes + 15) & ~15u;
	u32 cells_at = array_at + 256 * 0x14, total = cells_at + (u32)(cols * rows) * sizeof(Cell);
	s->block = VirtualAlloc(0, total, 0x3000, 4);
	s->texels = VirtualAlloc(0, (u32)(side_w * side_h * 2), 0x3000, 4);
	if (!s->block || !s->texels) { log_msg("big font: no memory for Tahoma %d", points); goto done; }
	memcpy(s->block, header, INSTANCE_HEADER);
	s->font = s->block + INSTANCE_HEADER;
	FONT_SIZE(s->font) = (u16)points;
	FONT_STYLE(s->font) = (u32)style;
	FONT_ASCENDER(s->font) = (short)asc;
	FONT_DESCENDER(s->font) = (short)desc;
	FONT_LEADING(s->font) = (short)round_i(points * 3 / 14.0f);   /* 14 point: 3 and 4 */
	FONT_INSET(s->font) = (short)round_i(points * 4 / 14.0f);
	FONT_ARRAYS(s->font)[0] = s->block + array_at;
	FONT_NLONGS(s->font) = longs;
	s->priv.cell_w = (u32)cw;
	s->priv.cell_h = (u32)ch;
	s->priv.cols = (u32)cols;
	s->priv.rows = (u32)rows;
	s->priv.cells = (u32)(cols * rows);
	s->priv.u_ratio = 1.0f / (float)side_w;
	s->priv.v_ratio = 1.0f / (float)side_h;
	s->priv.texture = s->texture;
	s->priv.cell = (Cell *)(s->block + cells_at);

	/* a DIB to draw each character in: white on black, top-down */
	BITMAPINFO bmi = { 0 };
	dib_w = cw + 8;
	bmi.biSize = 40;
	bmi.biWidth = dib_w;
	bmi.biHeight = -ch;
	bmi.biPlanes = 1;
	bmi.biBitCount = 32;
	bitmap = CreateDIBSection(dc, &bmi, 0, (void **)&bits, 0, 0);
	if (!bitmap || !bits) { log_msg("big font: GDI can't make a bitmap"); goto done; }
	old_bitmap = SelectObject(dc, bitmap);
	SetTextColor(dc, 0xffffff);
	SetBkMode(dc, TRANSPARENT);

	/* glyphs in the order they get cells: ASCII, then the rest */
	u8 *array = FONT_ARRAYS(s->font)[0], *data = s->font + FONT_HEAD;
	u32 offset = 0;
	int next_cell = 0;
	for (int pass = 0; pass < 2; pass++)
		for (int code = 0; code < 256; code++) {
			u8 *g = array + code * 0x14;
			u16 wc = big_font_unicode(code);
			int w = adv[code];

			if ((code >= 32 && code < 127) != !pass) continue;
			*(u16 *)(g + 0) = (u16)code;
			if (!w) continue;   /* nothing to draw: advance 0, no cell, never drawn by our text */
			*(u16 *)(g + 2) = (u16)w;
			*(short *)(g + 4) = (short)w;
			*(short *)(g + 6) = (short)ch;
			*(short *)(g + 8) = 0;
			*(short *)(g + 10) = (short)asc;
			*(u32 *)(g + 12) = offset;
			memset(bits, 0, (u32)(dib_w * ch * 4));
			GdiFlush();
			TextOutW(dc, 0, 0, &wc, 1);
			GdiFlush();
			u8 *px = data + offset * 4;
			for (int y = 0; y < ch; y++)
				for (int x = 0; x < w; x++) {
					const u8 *p = bits + (y * dib_w + x) * 4;
					u8 c = p[0] > p[1] ? p[0] : p[1];
					if (p[2] > c) c = p[2];
					px[y * w + x] = (u8)(255 - c);
				}
			offset += ((u32)w * (u32)ch + 3) / 4;
			if (next_cell < (int)s->priv.cells) {   /* its cell, drawn as 0x42cc40 would */
				Cell *cell = &s->priv.cell[next_cell];
				int cx = cw * (next_cell % cols), cy = ch * (next_cell / cols);
				for (int y = 0; y < ch; y++)
					for (int x = 0; x < w; x++) {
						u32 v = ((255u - px[y * w + x]) * 15u) >> 8;
						((u16 *)s->texels)[(cy + y) * side_w + cx + x] = (u16)(v << 12 | v << 8 | v << 4 | v);
					}
				cell->glyph = g;
				cell->time = 0;
				cell->u0 = (float)cx * s->priv.u_ratio;
				cell->v0 = (float)cy * s->priv.v_ratio;
				cell->u1 = (float)(cx + w) * s->priv.u_ratio;
				cell->v1 = (float)(cy + ch) * s->priv.v_ratio;
				*(u32 *)(g + 16) = (u32)cell;
				next_cell++;
			}
		}
	TXMP_W(s->texture) = (u16)side_w;
	TXMP_H(s->texture) = (u16)side_h;
	TXMP_TEXELS(s->texture) = s->texels;
	TXMP_DIRTY(s->texture) = 1;
	s->points = points;
	s->style = style;
	ok = 1;
	text_font_add(s->font);   /* names and chat beyond ASCII: their glyphs (text.c) */
	log_msg("big font: Tahoma %d %s made: ascender %d, descender %d, %d glyphs, %d cells of %dx%d in %dx%d",
	        points, style == 1 ? "bold" : style == 2 ? "italic" : "plain", asc, desc, n, cols * rows, cw, ch, side_w, side_h);
done:
	if (old_bitmap) SelectObject(dc, old_bitmap);
	if (bitmap) DeleteObject(bitmap);
	if (old_font) SelectObject(dc, old_font);
	if (font) DeleteObject(font);
	if (dc) DeleteDC(dc);
	if (!ok) {
		release(s);   /* the texture still had its own pixels: they're set last, on success */
		s->failed_points = points;
		s->failed_style = style;
	}
	return ok;
}

/* ---- The big clock (mp_hud.c draw_final_seconds) ------------------------------------------- *
 * The match clock's last seconds grow to half the screen's height (UT's SuperDomination finale) in
 * Forsaken's countdown digits (user, 2026-11-27: "find how Forsaken draws them ... and copy it"). Its
 * engine (ForsakenX screenpolys.c UpdateDigit/CreateDigit) draws each digit as seven sprites, frames
 * 0-6 of offsets/num2.off: one horizontal bar (19x5 units) and one vertical bar (5x19) of the texture
 * page SPLAT, reused with flips, a middle bar (19x6) and, for the colon, two 6x6 squares; a lit
 * segment tinted pure red, an unlit one not drawn. The bars are bevelled at 45 degrees: the top and
 * bottom ones and the side ones wide on the digit's outside, the middle one pointed at both ends. Their
 * texels are a soft edge, a bright border band and a darker inside (CLOCK_PROFILE, measured across the
 * bar). The geometry and that profile are drawn here by signed distance (no Forsaken texels are
 * shipped); the layout is theirs too: a digit 23x46 units, the next one 32 units on, a colon taking 16.
 * Drawn on the CPU at CLOCK_LODS sizes made for this screen's height, each half the one before, into
 * textures of their own (up to 1024 x 1024, as many as a size needs). A size between two is drawn from
 * the next bigger one, scaled down by at most half; at rest in the middle the clock is the biggest
 * size as it was made. Texels are white, the coverage in alpha, and the draw's colour tints them.
 * The TXMPs are made before a networked match (big_font_prepare), their pixels for a screen
 * height then too (mp_hud_prepare) or, when the height changed, at the next draw;
 * a rewind never puts them back (rollback_keep). */
#define M3rDraw_State_Push      ((void (ONI_FC *)(void))0x41e1f0)
#define M3rDraw_State_Pop       ((void (ONI_FC *)(void))0x41e2b0)
#define M3rDraw_State_SetPtr    ((void (ONI_FC *)(u32, const void *))0x41e1b0)
#define M3rDraw_State_SetInt    ((void (ONI_FC *)(u32, u32))0x41e170)
#define M3rDraw_State_Commit    ((void (ONI_FC *)(void))0x41e340)
#define M3rDraw_Sprite          ((u32 (ONI_FC *)(const float *, const float *))0x41a5e0)
#define CLOCK_CHARS     11
#define CLOCK_LODS      6
#define CLOCK_TEXTURES  16
#define CLOCK_MIN_INK   12        /* px: no smaller size is made */
#define CLOCK_MARGIN    2         /* texels of margin above and below the digits */
#define DIGIT_INK_EM    0.727f    /* Tahoma's digits are this much of its em: the corner clock's digit height */
/* (music.c's LCD lays its digits out with these same numbers, copied there: change both together) */
#define FS_DIGIT_H      46.0f     /* Forsaken's num2 digit: 46 units tall (y -22..24 about its point) */
#define FS_DIGIT_W      23.0f     /* ...23 wide (x -11..12) */
#define FS_ADVANCE      32.0f     /* one digit's point to the next's */
#define FS_COLON_ADV    16.0f     /* a colon puts the digits 48 apart */
#define FS_COLON_W      6.0f      /* its squares' width */

static const char g_clock_chars[CLOCK_CHARS + 1] = "0123456789:";
/* the lit segments of "0".."9", bit 0 top (a), then b top right, c bottom right, d bottom, e bottom
 * left, f top left, g middle */
static const u8 g_seg_on[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
static struct { u8 *tex, *texels; int w, h; } g_ctex[CLOCK_TEXTURES];
typedef struct { int tex, x, y, cell_w, adv, lead; float u0, v0, u1, v1; } ClockGlyph;
static struct { int ink, cell_h, first_tex; ClockGlyph g[CLOCK_CHARS]; } g_clod[CLOCK_LODS];
static int g_clods, g_clock_for, g_clock_failed_for, g_clock_textures;

/* The TXMPs (before a networked match) */
static void clock_textures(void)
{
	for (int i = g_clock_textures; i < CLOCK_TEXTURES; i++) {
		char name[32];
		fmt(name, "arklite_clock_%d", i);
		if (M3rTextureMap_New(8, 8, PIXEL_ARGB4444, 1, 0, name, &g_ctex[i].tex) || !g_ctex[i].tex) {
			log_msg("big clock: can't make texture %s", name);
			g_ctex[i].tex = 0;
			return;
		}
		rollback_keep(g_ctex[i].tex - 8, 8 + 0xa4);
		g_clock_textures = i + 1;
	}
}

static float clock_abs(float v) { return v < 0 ? -v : v; }
static float clock_min(float a, float b) { return a < b ? a : b; }
#define R2 0.70710678f

/* Forsaken's bar across its thickness, from its edge (0) to its middle (19), as its texels' brightness
 * (splat.png, ForsakenX's 2048 copy of SPLAT, the num2 bar's middle column): the border band peaks a
 * quarter of the way in, the inside is darker */
static const u8 g_fs_profile[20] = { 87, 98, 108, 116, 121, 123, 122, 119, 114, 108, 103, 98, 93, 90, 86, 83, 80, 78, 77, 76 };

/* A bar's coverage at depth (units in from its nearest edge, below 0 outside) for a bar thick units
 * thick, unit px a unit: the profile (1 at the border band), cut off a pixel outside the edge */
static float fs_bar(float depth, float thick, float unit)
{
	float f = depth / (thick * 0.5f) * 20.0f - 0.5f, edge = 0.5f + depth * unit, v;
	int k;
	if (edge <= 0) return 0;
	if (edge > 1) edge = 1;
	if (f < 0) f = 0;
	if (f > 19) f = 19;
	k = (int)f;
	v = k >= 19 ? g_fs_profile[19] : g_fs_profile[k] + (g_fs_profile[k + 1] - g_fs_profile[k]) * (f - (float)k);
	return v / 123.0f * edge;
}

/* Depth (units, below 0 outside) of (x, y) in a bar of the box x0..x1, y0..y1 (units, y down): wide side
 * at the top (side 0), bottom (1), left (2) or right (3), the other bevelled at 45 degrees; side 4: the
 * middle bar, pointed at both ends; 5: a square */
static float fs_depth(float x, float y, float x0, float y0, float x1, float y1, int side)
{
	float d = clock_min(clock_min(x - x0, x1 - x), clock_min(y - y0, y1 - y));
	float t, a;
	switch (side) {
	case 0: case 1:   /* the narrow side's ends come in by the thickness */
		a = side == 0 ? y - y0 : y1 - y;
		d = clock_min(d, clock_min(x - (x0 + a), (x1 - a) - x) * R2);
		break;
	case 2: case 3:
		a = side == 2 ? x - x0 : x1 - x;
		d = clock_min(d, clock_min(y - (y0 + a), (y1 - a) - y) * R2);
		break;
	case 4:
		t = (y1 - y0) * 0.5f;
		a = clock_abs(y - (y0 + t));
		d = clock_min(clock_min(y - y0, y1 - y), clock_min(x - (x0 + a), (x1 - a) - x) * R2);
		break;
	}
	return d;
}

/* A character's coverage at (x, y) of its box (x from its left edge, y from the digit's top, ink px
 * tall; a digit's box is FS_DIGIT_W wide in units of ink / FS_DIGIT_H, the colon's FS_COLON_W): 1 at a
 * lit bar's border band, 0 where nothing is drawn (an unlit segment is nothing, as in Forsaken) */
static float clock_cover(int c, float x, float y, float ink)
{
	/* num2's frames about the digit's point (units, y down): {x0, y0, x1, y1, wide side}; a flipped
	 * frame's offset is its far corner (ForsakenX screenpolys.c's flips), so these are the boxes drawn */
	static const signed char seg[7][5] = {
		{ -9, -22, 10, -17, 0 },   /* a: top, frame 0 */
		{  7, -19, 12,   0, 3 },   /* b: top right, frame 1 */
		{  7,   2, 12,  21, 3 },   /* c: bottom right, frame 2 (y flip) */
		{ -9,  19, 10,  24, 1 },   /* d: bottom, frame 3 (y flip) */
		{ -11,  2, -6,  21, 2 },   /* e: bottom left, frame 4 (both flips) */
		{ -11, -19, -6,  0, 2 },   /* f: top left, frame 5 (x flip) */
		{ -9,  -2, 10,   4, 4 },   /* g: middle, frame 6 (19x6) */
	};
	float unit = ink / FS_DIGIT_H, best = 0;
	float ux = x / unit, uy = y / unit - 22.0f;   /* units about the digit's point */
	if (c == 10) {   /* frame 7: two 6x6 squares at (-2,-13) and (-2,8) */
		ux -= 2.0f;
		for (int k = 0; k < 2; k++) {
			float y0 = k ? 8.0f : -13.0f;
			float v = fs_bar(fs_depth(ux, uy, -2, y0, 4, y0 + 6, 5), 6.0f, unit);
			if (v > best) best = v;
		}
		return best;
	}
	ux -= 11.0f;
	for (int k = 0; k < 7; k++) {
		const signed char *b = seg[k];
		float thick = clock_min((float)(b[2] - b[0]), (float)(b[3] - b[1])), v;
		if (!(g_seg_on[c] >> k & 1)) continue;
		v = fs_bar(fs_depth(ux, uy, b[0], b[1], b[2], b[3], b[4]), thick, unit);
		if (v > best) best = v;
	}
	return best;
}

/* music.c's LCD: the same digits (c 0-9, 10 the colon) */
float big_clock_cover(int c, float x, float y, float ink) { return c >= 0 && c <= 10 ? clock_cover(c, x, y, ink) : 0; }

/* The characters for a clock whose digits are ink px tall at most, every size; 0 if it can't */
static int clock_make(int ink)
{
	int tex = 0, made = 0;

	if (ink > 1024 - 2 * CLOCK_MARGIN) ink = 1024 - 2 * CLOCK_MARGIN;   /* (a cell must fit a texture) */
	g_clods = 0;
	for (int k = 0; k < CLOCK_LODS && tex < g_clock_textures; k++) {
		int h = ink >> k, cell_h = h + 2 * CLOCK_MARGIN, lead = 2, adv[CLOCK_CHARS], box[CLOCK_CHARS];
		if (h < CLOCK_MIN_INK) break;
		for (int c = 0; c < CLOCK_CHARS; c++) {   /* Forsaken's layout: a character's box centred in its advance */
			adv[c] = (int)(h * (c == 10 ? FS_COLON_ADV : FS_ADVANCE) / FS_DIGIT_H + 0.5f);
			box[c] = (int)(h * (c == 10 ? FS_COLON_W : FS_DIGIT_W) / FS_DIGIT_H + 0.5f);
		}

		/* placed in textures: rows left to right, a new texture when one is full */
		int x = 0, y = 0, row_h = 0, first = tex, w_used[CLOCK_TEXTURES] = { 0 }, h_used[CLOCK_TEXTURES] = { 0 };
		for (int c = 0; c < CLOCK_CHARS; c++) {
			ClockGlyph *g = &g_clod[k].g[c];
			int cw = adv[c] + 2 * lead;
			if (x + cw > MAX_SIDE) { x = 0; y += row_h; row_h = 0; }
			if (y + cell_h > MAX_SIDE) {
				if (++tex >= g_clock_textures) break;
				x = y = row_h = 0;
			}
			g->tex = tex; g->x = x; g->y = y; g->cell_w = cw; g->adv = adv[c]; g->lead = lead;
			if (x + cw > w_used[tex]) w_used[tex] = x + cw;
			if (y + cell_h > h_used[tex]) h_used[tex] = y + cell_h;
			x += cw;
			if (cell_h > row_h) row_h = cell_h;
		}
		if (tex >= g_clock_textures) break;   /* (no room: the bigger sizes are drawn smaller) */
		for (int t = first; t <= tex; t++) {   /* each texture's pixels at its new size */
			int tw = pow2(w_used[t]), th = pow2(h_used[t]);
			u8 *px = VirtualAlloc(0, (u32)(tw * th * 2), 0x3000, 4), *was = g_ctex[t].texels;
			if (!px) { g_clods = 0; return 0; }
			TXMP_W(g_ctex[t].tex) = (u16)tw;
			TXMP_H(g_ctex[t].tex) = (u16)th;
			TXMP_TEXELS(g_ctex[t].tex) = px;
			TXMP_DIRTY(g_ctex[t].tex) = 1;
			g_ctex[t].texels = px;
			g_ctex[t].w = tw;
			g_ctex[t].h = th;
			if (was) VirtualFree(was, 0, 0x8000);
		}
		for (int c = 0; c < CLOCK_CHARS; c++) {
			ClockGlyph *g = &g_clod[k].g[c];
			u16 *px = (u16 *)g_ctex[g->tex].texels;
			int tw = g_ctex[g->tex].w, th = g_ctex[g->tex].h;
			float box_x = (float)lead + (float)(adv[c] - box[c]) * 0.5f;   /* the box's left in the cell */
			for (int yy = 0; yy < cell_h; yy++) {
				float dy = (float)yy + 0.5f - CLOCK_MARGIN;
				for (int xx = 0; xx < g->cell_w; xx++) {
					float a = clock_cover(c, (float)xx + 0.5f - box_x, dy, (float)h);
					u32 v = (u32)(a * 15.0f + 0.5f);
					px[(g->y + yy) * tw + g->x + xx] = (u16)(v << 12 | 0xfff);
				}
			}
			g->u0 = (float)g->x / tw;
			g->v0 = (float)g->y / th;
			g->u1 = (float)(g->x + g->cell_w) / tw;
			g->v1 = (float)(g->y + cell_h) / th;
		}
		g_clod[k].ink = h;
		g_clod[k].cell_h = cell_h;
		g_clod[k].first_tex = first;
		g_clods = k + 1;
		made += tex - first + 1;
		tex++;
	}
	if (g_clods) log_msg("big clock: Forsaken digits %d px tall at %d sizes (down to %d px) in %d textures", g_clod[0].ink, g_clods,
	                     g_clod[g_clods - 1].ink, made);
	return g_clods > 0;
}

/* mp_hud.c: the characters for this screen height (the clock's digits half of it at most) */
int big_clock_prepare(int screen_h)
{
	if (screen_h <= 0) return 0;
	if (screen_h == g_clock_for && g_clods) return 1;
	if (screen_h == g_clock_failed_for) return 0;
	if (!g_clock_textures || !clock_make(screen_h / 2)) {
		g_clock_failed_for = screen_h;
		return 0;
	}
	g_clock_for = screen_h;
	return 1;
}

/* The corner clock's digits' height over the HUD font's em (Oni's line height is the em: its ascender):
 * the finale starts at the size of the line it takes over */
float big_clock_ink_per_em(void) { return DIGIT_INK_EM; }

/* The size drawn from for digits ink px tall: the smallest made that's at least as tall */
static int clock_lod(float ink)
{
	int k = 0;
	while (k + 1 < g_clods && (float)g_clod[k + 1].ink >= ink) k++;
	return k;
}

/* s's width (only the clock's characters count) with digits ink px tall; 0 when there's no clock */
float big_clock_width(const char *s, float ink)
{
	int k;
	float w = 0;
	if (!g_clods || ink <= 0) return 0;
	k = clock_lod(ink);
	for (; *s; s++)
		for (int c = 0; c < CLOCK_CHARS; c++)
			if (*s == g_clock_chars[c]) w += g_clod[k].g[c].adv;
	return w * ink / (float)g_clod[k].ink;
}

/* s centred on (cx, cy), its digits ink px tall, in rgb (0xRRGGBB) at alpha (0..255) */
void big_clock_draw(const char *s, float cx, float cy, float ink, u32 rgb, u32 alpha)
{
	int k;
	float scale, x;
	if (!g_clods || ink <= 0 || !alpha) return;
	k = clock_lod(ink);
	scale = ink / (float)g_clod[k].ink;
	x = cx - big_clock_width(s, ink) * 0.5f;
	for (; *s; s++)
		for (int c = 0; c < CLOCK_CHARS; c++) {
			const ClockGlyph *g = &g_clod[k].g[c];
			if (*s != g_clock_chars[c]) continue;
			float x0 = x - g->lead * scale, y0 = cy - g_clod[k].cell_h * scale * 0.5f;
			float pts[8] = { x0, y0, 0.5f, 2.0f, x0 + g->cell_w * scale, y0 + g_clod[k].cell_h * scale, 0.5f, 2.0f };
			float uv[8] = { g->u0, g->v0, g->u1, g->v0, g->u0, g->v1, g->u1, g->v1 };
			M3rDraw_State_Push();
			M3rDraw_State_SetPtr(4, g_ctex[g->tex].tex);   /* texture */
			M3rDraw_State_SetInt(0, 3);                    /* appearance: texture, unlit */
			M3rDraw_State_SetInt(1, 0);                    /* interpolation: none */
			M3rDraw_State_SetInt(7, 0xff000000u | rgb);    /* constant colour */
			M3rDraw_State_SetInt(9, alpha);
			M3rDraw_State_SetInt(2, 2);                    /* fill: solid */
			M3rDraw_State_Commit();
			M3rDraw_Sprite(pts, uv);
			M3rDraw_State_Pop();
			x += g->adv * scale;
		}
}

/* ---- The family ---------------------------------------------------------------------------- */

static u8 *family_font(u8 *family, int points, int style)
{
	for (u32 i = 0; i < FAMILY_COUNT(family); i++) {
		u8 *f = FAMILY_FONTS(family)[i];
		if (f && FONT_SIZE(f) == points && (int)FONT_STYLE(f) == style) return f;
	}
	return 0;
}

void *big_font_family(void *family_in, int points, int big_points, int vote_points, int ready_points, int minute_points,
                      int jam_points, int corner_points)
{
	u8 *family = family_in, *header = 0;
	int want_points[SLOTS] = { points, points, big_points, vote_points, ready_points, minute_points, jam_points, corner_points };
	int want_style[SLOTS] = { 0, 1, 1, 1, 1, 1, 1, 1 };
	int changed = 0, ours = 0;

	if (!family || g_failed || FAMILY_COUNT(family) == 0 || FAMILY_COUNT(family) > 256) return family;
	for (u32 i = 0; i < FAMILY_COUNT(family) && !header; i++)
		if (FAMILY_FONTS(family)[i]) header = FAMILY_FONTS(family)[i] - INSTANCE_HEADER;
	if (!header) return family;
	for (int i = 0; i < SLOTS; i++) {
		Slot *s = &g_slot[i];
		int p = want_points[i];
		if (p <= 0 || family_font(family, p, want_style[i])) {   /* Oni has it */
			want_points[i] = 0;
			continue;
		}
		if (s->points != p || s->style != want_style[i]) {
			if (s->failed_points == p && s->failed_style == want_style[i]) {
				want_points[i] = 0;
				continue;
			}
			check_14(family_font(family, 14, want_style[i]), want_style[i]);
			if (!make_font(s, i, p, want_style[i], header)) {
				want_points[i] = 0;
				if (g_failed) return family;
			}
			changed = 1;
		}
		ours += want_points[i] != 0;
	}
	if (!ours) return family;
	for (int i = 0; i < SLOTS; i++)
		if (g_family_points[i] != want_points[i] || g_family_styles[i] != want_style[i]) changed = 1;
	if (g_family && g_family_of == family && !changed) return g_family;

	/* the copy: the family's instance header and fields, its fonts, then ours */
	u32 count = FAMILY_COUNT(family), size = INSTANCE_HEADER + 0x18 + (count + SLOTS) * 4;
	if (g_family) VirtualFree(g_family - INSTANCE_HEADER, 0, 0x8000);
	g_family = 0;
	u8 *block = VirtualAlloc(0, size, 0x3000, 4);
	if (!block) return family;
	memcpy(block, family - INSTANCE_HEADER, INSTANCE_HEADER + 0x18 + count * 4);
	g_family = block + INSTANCE_HEADER;
	g_family_of = family;
	for (int i = 0; i < SLOTS; i++) {
		g_family_points[i] = want_points[i];
		g_family_styles[i] = want_style[i];
		if (want_points[i] && g_slot[i].points == want_points[i]) FAMILY_FONTS(g_family)[count++] = g_slot[i].font;
	}
	FAMILY_COUNT(g_family) = count;
	return g_family;
}

/* Before a networked match: every texture made now, so none is made while rollback may rewind */
void big_font_prepare(void)
{
	for (int i = 0; i < SLOTS; i++) texture_make(&g_slot[i], i);
	clock_textures();
}

void big_font_install(void)
{
	if (patch_call(TScPrivateData_Call1, 0x4242c0, (u32)font_private) &&
	    patch_call(TScPrivateData_Call2, 0x4242c0, (u32)font_private))
		log_msg("big font: Tahoma sizes Oni lacks can be made");
	else
		g_failed = 1;
}
