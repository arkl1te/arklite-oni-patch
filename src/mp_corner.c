/* The pictures of a network game's top left corner (the user's mock-up of where things go, 2026-12-04;
 * mp_hud.c lays the corner out and draws its text): the box the score limit sits in, the panel the
 * mini-scoreboard sits on and the highlight of this PC's player's row.
 *
 * All of it Oni's own menu art, read from the game at run time (never shipped in the DLL); Oni's art, not
 * shapes of the mock-up's (user 2026-12-04):
 *   - the box and the panel are ps_oniUI_background, nine parts: its corners and edges at k screen
 *     pixels a texel (mp_hud.c gives k), its middle stretched; every colour grayscaled (the user's
 *     "border colors grayscaled"; its black fill stays black);
 *   - the highlight is ps_oniUI_hilite the same way, its blue a gradient from black at its left to the
 *     HUD's green with this PC's player first, to its red otherwise (user; the health ring's colours,
 *     TXMPleftRing): each texel's brightness against the art's blue (0x104080) times the gradient's
 *     colour there.
 * PSpc: tl[3][3], br[3][3] {x, y int16} texel edges [column][row], the TXMP at +72 (status_icon.c).
 *
 * Each picture is made on the CPU at its size on screen, one texel a pixel (Oni's GL scales with
 * GL_LINEAR: pixel art blurs), with a see-through texel of margin round it, in an ARGB8888 texture (the
 * highlight's gradient banded in ARGB4444's 16 steps; user: "choppy")
 * made before a network match (hud_textures_prepare, as the status icons), and made again only when its
 * size changes. Without the art (a mod's level0 without it) none of them is drawn; the text is drawn
 * all the same. */
#include "arklite.h"

void *memset(void *, int, unsigned);

#define TAG_PSpc                0x50537063
#define TMrInstance_GetDataPtr  ((u16 (ONI_FC *)(u32, const char *, void *))0x4232e0)
#define M3rTextureMap_New       ((u16 (ONI_FC *)(u32, u32, u32, u32, u32, const char *, u8 **))0x41eb00)
#define M3rDraw_State_Push      ((void (ONI_FC *)(void))0x41e1f0)
#define M3rDraw_State_Pop       ((void (ONI_FC *)(void))0x41e2b0)
#define M3rDraw_State_SetPtr    ((void (ONI_FC *)(u32, const void *))0x41e1b0)
#define M3rDraw_State_SetInt    ((void (ONI_FC *)(u32, u32))0x41e170)
#define M3rDraw_State_Commit    ((void (ONI_FC *)(void))0x41e340)
#define M3rDraw_Sprite          ((u32 (ONI_FC *)(const float *, const float *))0x41a5e0)
#define STATE_TEXTURE           4
#define STATE_APPEARANCE        0
#define STATE_INTERPOLATION     1
#define STATE_FILL              2
#define STATE_SHADE             7
#define STATE_ALPHA             9
#define PIXEL_ARGB8888          7        /* IMcPixelType_ARGB8888 */

#define TXMP_W(t)               (*(u16 *)((t) + 0x84))
#define TXMP_H(t)               (*(u16 *)((t) + 0x86))
#define TXMP_TEXELS(t)          (*(u8 **)((t) + 0x94))
#define TXMP_DIRTY(t)           (*(u8 *)((t) + 0xa0))

#define ART_BLUE_LUMA 57.0f                                   /* 0x104080's brightness */
static const float HUD_GREEN[3] = { 80, 224, 0 }, HUD_RED[3] = { 176, 0, 0 };   /* (TXMPleftRing's; its darker red, user) */

enum { T_PANEL, T_HILITE, T_BOX, T_COUNT };
static const struct { int w, h; const char *name; } g_def[T_COUNT] = {
	{ 1024, 256, "arklite_corner_panel" }, { 1024, 128, "arklite_corner_hilite" }, { 256, 256, "arklite_corner_box" },
};
static u32 g_px_panel[1024 * 256], g_px_hilite[1024 * 128], g_px_box[256 * 256];
static u32 *const g_px[T_COUNT] = { g_px_panel, g_px_hilite, g_px_box };
static u8 *g_tex[T_COUNT];
static int g_made_w[T_COUNT], g_made_h[T_COUNT], g_made_k[T_COUNT], g_made_c[T_COUNT];   /* the size (0: not yet) and colour each was made for */
static int g_prepared;

/* ---- Colours ------------------------------------------------------------------------------ */

static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float luma(const u8 *p) { return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]; }

/* 0..255 colour, 0..1 alpha, as Oni's GL takes an ARGB8888 texel: bytes R, G, B, A (red in the low byte;
 * the other way round its red came out blue, 2026-12-04) */
static u32 argb8(float r, float g, float b, float a)
{
	u32 A = (u32)(sat(a) * 255 + 0.5f);
	if (!A) return 0;
	return A << 24 | (u32)(sat(b / 255) * 255 + 0.5f) << 16 | (u32)(sat(g / 255) * 255 + 0.5f) << 8 | (u32)(sat(r / 255) * 255 + 0.5f);
}


/* ---- The art ------------------------------------------------------------------------------- */

#define ART_MAX 256
static u8 g_rgba[ART_MAX * ART_MAX * 4];   /* the art's texture as RGBA */
static u8 *g_art_t;                        /* which texture g_rgba holds */
static int g_art_w, g_art_h;

/* PartSpec name's points and its texture read into g_rgba; 0 if it isn't there or can't be read */
static const short *art(const char *name)
{
	static int logged;
	const short *ps = 0;
	u8 *t;

	if (TMrInstance_GetDataPtr(TAG_PSpc, name, &ps) || !ps || !(t = *(u8 **)((const u8 *)ps + 72))) {
		if (!(logged & 1)) log_msg("corner: no %s in the level data, drawn without it", name);
		logged |= 1;
		return 0;
	}
	if (t != g_art_t) {
		if (!status_art_rgba(t, g_rgba, ART_MAX * ART_MAX, &g_art_w, &g_art_h)) {
			if (!(logged & 2)) log_msg("corner: %s's texture can't be read, drawn without it", name);
			logged |= 2;
			g_art_t = 0;
			return 0;
		}
		g_art_t = t;
	}
	return ps;
}

static const u8 *texel(int x, int y)
{
	static const u8 none[4];
	if (x < 0 || y < 0 || x >= g_art_w || y >= g_art_h) return none;
	return g_rgba + (y * g_art_w + x) * 4;
}

/* tl/br [column][row]: point (c, r) at (c * 3 + r) * 2 shorts */
#define PX(ps, m, c, r) (ps)[(m) * 18 + ((c) * 3 + (r)) * 2]
#define PY(ps, m, c, r) (ps)[(m) * 18 + ((c) * 3 + (r)) * 2 + 1]

/* PartSpec ps (in g_rgba) as nine parts at w x h into texture `which`, k pixels a texel at its edges;
 * grad: a gradient from black at its left to that colour at its right, else gray. 0 if its parts don't fit. */
static int nine(const short *ps, int which, int w, int h, int k, const float *grad)
{
	int lw = PX(ps, 1, 0, 0) - PX(ps, 0, 0, 0), rw = PX(ps, 1, 2, 0) - PX(ps, 0, 2, 0);
	int th = PY(ps, 1, 0, 0) - PY(ps, 0, 0, 0), bh = PY(ps, 1, 0, 2) - PY(ps, 0, 0, 2);
	int mx0 = PX(ps, 0, 1, 1), mx1 = PX(ps, 1, 1, 1), my0 = PY(ps, 0, 1, 1), my1 = PY(ps, 1, 1, 1);
	int tw = g_def[which].w;
	u32 *out = g_px[which];

	if (mx1 <= mx0) mx1 = mx0 + 1;   /* a middle 0 wide: its one texel stretched (AE's level0 has them) */
	if (my1 <= my0) my1 = my0 + 1;
	if (lw < 0 || rw < 0 || th < 0 || bh < 0 || (lw + rw) * k >= w || (th + bh) * k >= h) return 0;
	memset(out, 0, (u32)(g_def[which].w * g_def[which].h) * 4);
	for (int oy = 0; oy < h; oy++) {
		int sy = oy < th * k ? PY(ps, 0, 0, 0) + oy / k
		       : oy >= h - bh * k ? PY(ps, 0, 0, 2) + (oy - (h - bh * k)) / k
		       : my0 + (oy - th * k) * (my1 - my0) / (h - (th + bh) * k);
		for (int ox = 0; ox < w; ox++) {
			int sx = ox < lw * k ? PX(ps, 0, 0, 0) + ox / k
			       : ox >= w - rw * k ? PX(ps, 0, 2, 0) + (ox - (w - rw * k)) / k
			       : mx0 + (ox - lw * k) * (mx1 - mx0) / (w - (lw + rw) * k);
			const u8 *p = texel(sx, sy);
			float l = luma(p), f = l / ART_BLUE_LUMA * (ox + 0.5f) / w, a = p[3] / 255.0f;
			out[(oy + 1) * tw + ox + 1] = grad ? argb8(grad[0] * f, grad[1] * f, grad[2] * f, a) : argb8(l, l, l, a);
		}
	}
	return 1;
}

/* ---- On screen ----------------------------------------------------------------------------- */

void corner_prepare(void)
{
	if (g_prepared) return;
	for (int i = 0; i < T_COUNT; i++) {
		u8 *t = 0;
		if (M3rTextureMap_New(8, 8, PIXEL_ARGB8888, 1, 0, g_def[i].name, &t) || !t) {
			log_msg("corner: can't make texture %s, the corner is text only", g_def[i].name);
			return;
		}
		TXMP_W(t) = (u16)g_def[i].w;
		TXMP_H(t) = (u16)g_def[i].h;
		TXMP_TEXELS(t) = (u8 *)g_px[i];
		TXMP_DIRTY(t) = 1;
		rollback_keep(t - 8, 8 + 0xa4);
		g_tex[i] = t;
	}
	g_prepared = 1;
}

/* Texture which's w x h picture (and its margin) at x, y */
static void sprite(int which, int x, int y, int w, int h)
{
	float u = (float)(w + 2) / g_def[which].w, v = (float)(h + 2) / g_def[which].h;
	float uv[8] = { 0, 0, u, 0, 0, v, u, v };
	float pts[8] = { (float)(x - 1), (float)(y - 1), 0.5f, 2.0f, (float)(x + w + 1), (float)(y + h + 1), 0.5f, 2.0f };

	M3rDraw_State_Push();
	M3rDraw_State_SetPtr(STATE_TEXTURE, g_tex[which]);
	M3rDraw_State_SetInt(STATE_APPEARANCE, 3);
	M3rDraw_State_SetInt(STATE_INTERPOLATION, 0);
	M3rDraw_State_SetInt(STATE_SHADE, 0xffffffffu);
	M3rDraw_State_SetInt(STATE_ALPHA, 255);
	M3rDraw_State_SetInt(STATE_FILL, 2);
	M3rDraw_State_Commit();
	M3rDraw_Sprite(pts, uv);
	M3rDraw_State_Pop();
}

/* which made at w x h (k: its edges' pixels a texel; c: the highlight's colour, 1 green, 2 red) unless it
 * is already; 0 if it can't be */
static int ready(int which, int w, int h, int k, int c)
{
	if (!g_prepared || w <= 0 || h <= 0 || w + 2 > g_def[which].w || h + 2 > g_def[which].h) return 0;
	if (g_made_w[which] == w && g_made_h[which] == h && g_made_k[which] == k && g_made_c[which] == c) return g_made_w[which] > 0;
	g_made_w[which] = w;
	g_made_h[which] = h;
	g_made_k[which] = k;
	g_made_c[which] = c;
	const short *ps = art(which == T_HILITE ? "ps_oniUI_hilite" : "ps_oniUI_background");
	if (!ps || !nine(ps, which, w, h, k, c == 1 ? HUD_GREEN : c == 2 ? HUD_RED : 0)) {
		g_made_w[which] = -1;   /* (not again for this size) */
		return 0;
	}
	TXMP_DIRTY(g_tex[which]) = 1;
	return 1;
}

int corner_widest(void) { return g_def[T_PANEL].w - 2; }

void corner_panel(int x, int y, int w, int h, int k)   { if (ready(T_PANEL, w, h, k, 0)) sprite(T_PANEL, x, y, w, h); }
void corner_hilite(int x, int y, int w, int h, int k, int first) { if (ready(T_HILITE, w, h, k, first ? 1 : 2)) sprite(T_HILITE, x, y, w, h); }
void corner_box(int x, int y, int w, int h, int k)     { if (ready(T_BOX, w, h, k, 0)) sprite(T_BOX, x, y, w, h); }
int corner_box_widest(void) { return g_def[T_BOX].w - 2; }
