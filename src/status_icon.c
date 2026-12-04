/* What a player is doing, as an animated icon over their head (network games only): typing in
 * the chat (three dots pulsing left to right), typing a chat command, a line starting with "/"
 * (lines scrolling down as on a computer screen, no characters), picking a character in the F2
 * menu (a rocking question mark), on the F1 screen or the pause menu (pie, bars and a ring
 * gauge moving at once), in the music player (P, music.c: music notes rising and swaying, user
 * request 2026-11-27), or away: this Oni's window not in front for AWAY_MS (alt-tabbed or
 * minimized; Zs rising and growing, as sleep is drawn; a player's idea, 2026-11-26). Away comes
 * before the others, and like them it sets the busy flag (players.c "Busy": the busy animation).
 *
 * Status: each PC works out its own player's (status_local) and net.c sends it (PKT_STATUS: a
 * joiner its own to the host, the host every player's to every joiner, at once on a change and
 * every half second). Only shown, never game state, so it can't desync anything. A player's
 * status is dropped STATUS_STALE_MS after the last word of it (a PC that stopped answering).
 *
 * Look: every icon is Oni's menu frame (ps_oniUI_outline, the Options frames' art) in small, at
 * 80% opacity, over black at 25%, with the picture in light gray from opaque to see-through. The
 * frame is read from the game at run time, never shipped in the DLL: the four corner parts of the
 * PartSpec put together, which is the frame at its smallest (its middle parts are 0 wide in AE's
 * level0); PSpc: tl[3][3], br[3][3] {x, y int16} texel edges [column][row], the TXMP at +72
 * (WM_PartSpecification.h). The frame's inside is found by flood fill from the middle through
 * every texel that isn't the blue band (opaque and blue); the band and the frame's other details
 * stay, the inside's fill and its circuit lines go. Both are scaled to the icon's size by area
 * (each pixel the average of the texels it covers), then:
 *   - the inside as a black mask, drawn at alpha 64 (25%),
 *   - the picture, light gray with its own alpha, only inside,
 *   - the frame, its texels opaque, drawn at alpha 204 (80%).
 * Textures are ARGB4444 TXMPs (Oni's type 0, as the frame art itself) of 128x128 texels in our
 * memory, made before a network match starts (hud_textures_prepare, as the kill feed's icons);
 * the pictures are drawn again on the CPU each frame one is on screen and uploaded (dirty flag).
 * Each layer keeps a 1-texel see-through margin, so the scaled pop-up's edges stay soft.
 *
 * An icon pops up (grows past its size and settles, POP_MS) and shrinks away (HIDE_MS). It sits
 * over the head, or over the name and what the player said when those are shown (mp_names.c),
 * with the same rules: other players only, on screen within range, no wall in between, not
 * cloaked. A muted player's typing isn't shown. */
#include "arklite.h"

void *memset(void *, int, unsigned);

__declspec(dllimport) u32 WINAPI GetTickCount(void);
__declspec(dllimport) void *WINAPI GetForegroundWindow(void);
__declspec(dllimport) u32 WINAPI GetWindowThreadProcessId(void *, u32 *);
__declspec(dllimport) u32 WINAPI GetCurrentProcessId(void);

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
#define PIXEL_ARGB4444          0

#define TXMP_FLAGS(t)           (*(u32 *)((t) + 0x80))
#define TXMP_W(t)               (*(u16 *)((t) + 0x84))
#define TXMP_H(t)               (*(u16 *)((t) + 0x86))
#define TXMP_TYPE(t)            (*(u32 *)((t) + 0x88))
#define TXMP_TEXELS(t)          (*(u8 **)((t) + 0x94))
#define TXMP_DIRTY(t)           (*(u8 *)((t) + 0xa0))
#define TXMP_TEXELS_LOADED      0x2000

#define TEX             128          /* the textures' side */
#define ICON_MAX        (TEX - 2)    /* the icon's side at most (a texel of margin each side) */
#define ICON_HEIGHT     46           /* px at the HUD's reference height (1050, mp_hud_px) */
#define ART_MAX         256          /* the frame art put together, at most */
#define BACK_ALPHA      64           /* 25% */
#define FRAME_ALPHA     204          /* 80% */
#define GRAY4           0xd          /* the pictures' light gray (4 bits a channel: 0xdddddd) */
#define POP_MS          220
#define POP_FADE_MS     90
#define HIDE_MS         140
#define STATUS_STALE_MS 2000
#define AWAY_MS         3000         /* not in front this long: away (a quick look elsewhere isn't) */

enum { L_BACK, L_FRAME, L_KIND };   /* textures: the inside's mask, the frame, then a picture per status */
#define LAYERS (L_KIND + STATUS_KINDS - 1)

static u8 *g_tex[LAYERS];
static u16 g_texels[LAYERS][TEX * TEX];
static int g_prepared;

/* ---- Statuses ------------------------------------------------------------------------------ */

static u8 g_status[NET_SLOTS];
static u32 g_status_at[NET_SLOTS];

/* This Oni's window (or a dialog of its own) not in front for AWAY_MS; two Onis may share a PC */
static int away(void)
{
	static u32 front_at;
	u32 pid = 0, now = GetTickCount();
	void *w = GetForegroundWindow();

	if (w) GetWindowThreadProcessId(w, &pid);
	if (pid == GetCurrentProcessId() || !front_at) front_at = now;
	return now - front_at >= AWAY_MS;
}

int status_local(void)
{
	if (away()) return STATUS_AWAY;
	if (live_menu_screen()) return STATUS_STATS;
	if (char_menu_open()) return STATUS_CHARACTER;
	if (music_menu_open()) return STATUS_MUSIC;
	if (chat_typing()) return chat_typing_command() ? STATUS_COMMAND : STATUS_CHAT;
	return STATUS_NONE;
}

void status_set(int who, int status)
{
	if (who < 0 || who >= NET_SLOTS) return;
	g_status[who] = (u8)(status > STATUS_NONE && status < STATUS_KINDS ? status : STATUS_NONE);
	g_status_at[who] = GetTickCount();
}

int status_of(int who)
{
	if (who < 0 || who >= NET_SLOTS || !g_status[who] || GetTickCount() - g_status_at[who] > STATUS_STALE_MS) return STATUS_NONE;
	return g_status[who];
}

/* ---- Maths --------------------------------------------------------------------------------- */

#define PI 3.14159265f

static float fsqrt(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
static float fsin(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static float fcos(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
static float fatan2(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static int ifloor(float x) { int i = (int)x; return (float)i > x ? i - 1 : i; }
static float frac(float x) { return x - (float)ifloor(x); }
static float fabs_(float x) { return x < 0 ? -x : x; }
static float fmin_(float a, float b) { return a < b ? a : b; }
static float fmax_(float a, float b) { return a > b ? a : b; }
static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float hypot_(float x, float y) { return fsqrt(x * x + y * y); }
static float cov(float d) { return sat(0.5f - d); }   /* signed distance (px, below 0 inside) to coverage */
/* sin of a full turn every period ms, from now (whole ms, so it never runs out of precision) */
static float wave(u32 now, u32 period, float shift) { return fsin(2 * PI * (float)(now % period) / (float)period + shift); }

static u32 hash32(u32 k)
{
	k *= 0x9e3779b1u;
	k ^= k >> 15;
	k *= 0x85ebca77u;
	k ^= k >> 13;
	return k;
}

static float sd_box(float px, float py, float x0, float y0, float x1, float y1)
{
	float dx = fabs_(px - (x0 + x1) * 0.5f) - (x1 - x0) * 0.5f, dy = fabs_(py - (y0 + y1) * 0.5f) - (y1 - y0) * 0.5f;
	return hypot_(fmax_(dx, 0), fmax_(dy, 0)) + fmin_(fmax_(dx, dy), 0);
}

static float sd_seg(float px, float py, float ax, float ay, float bx, float by, float r)
{
	float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
	float h = sat((wx * vx + wy * vy) / (vx * vx + vy * vy));
	return hypot_(wx - vx * h, wy - vy * h) - r;
}

/* ---- The frame ----------------------------------------------------------------------------- */

static int g_w, g_h;                      /* the icon's size the layers are made for (0: none) */
static float g_inside[ICON_MAX * ICON_MAX];   /* the inside's coverage of each pixel */
static float g_area[4];                   /* the pictures' rectangle: x0, y0, x1, y1 */
static u8 g_art[ART_MAX * ART_MAX * 4];   /* the frame art put together, RGBA */
static u8 g_in[ART_MAX * ART_MAX];        /* its inside */
static u32 g_stack[ART_MAX * ART_MAX];
static int g_aw, g_ah;

/* Texel (x, y) of a TXMP as RGBA, from its pixels in memory */
static int texel_rgba(u8 *t, int x, int y, u8 *o)
{
	const u8 *d = TXMP_TEXELS(t);
	u32 w = TXMP_W(t), p;
	switch (TXMP_TYPE(t)) {
	case 0:
		p = ((const u16 *)d)[y * w + x];
		o[0] = (u8)((p >> 8 & 15) * 17); o[1] = (u8)((p >> 4 & 15) * 17); o[2] = (u8)((p & 15) * 17); o[3] = (u8)((p >> 12 & 15) * 17);
		return 1;
	case 1: case 2:
		p = ((const u16 *)d)[y * w + x];
		o[0] = (u8)((p >> 10 & 31) * 255 / 31); o[1] = (u8)((p >> 5 & 31) * 255 / 31); o[2] = (u8)((p & 31) * 255 / 31);
		o[3] = TXMP_TYPE(t) == 2 || (p & 0x8000) ? 255 : 0;
		return 1;
	case 7:
		p = ((const u32 *)d)[y * w + x];
		o[0] = (u8)p; o[1] = (u8)(p >> 8); o[2] = (u8)(p >> 16); o[3] = (u8)(p >> 24);
		return 1;
	case 8:
		p = ((const u32 *)d)[y * w + x];
		o[0] = (u8)(p >> 16); o[1] = (u8)(p >> 8); o[2] = (u8)p; o[3] = 255;
		return 1;
	}
	return 0;
}

/* mp_corner.c: texture t's texels as RGBA, row by row (from its pixels in memory, else back from GL);
 * 0 if it can't be read or has more than max_texels */
int status_art_rgba(u8 *t, u8 *rgba, int max_texels, int *w, int *h)
{
	int tw = TXMP_W(t), th = TXMP_H(t), gw = 0, gh = 0;
	u32 type = TXMP_TYPE(t);

	if (tw <= 0 || th <= 0 || tw * th > max_texels) return 0;
	if ((TXMP_FLAGS(t) & TXMP_TEXELS_LOADED) && TXMP_TEXELS(t) && (type <= 2 || type == 7 || type == 8)) {
		for (int y = 0; y < th; y++)
			for (int x = 0; x < tw; x++) texel_rgba(t, x, y, rgba + (y * tw + x) * 4);
	} else if (!smooth_read_rgba(t, rgba, max_texels, &gw, &gh) || gw != tw || gh != th) {
		return 0;
	}
	*w = tw;
	*h = th;
	return 1;
}

/* The four corner parts of ps_oniUI_outline put together into g_art (g_aw x g_ah) */
static int art_load(void)
{
	static u8 rgba[512 * 512 * 4];
	const short *ps = 0;
	u8 *t;
	int tw, th, gl = 0;

	if (TMrInstance_GetDataPtr(TAG_PSpc, "ps_oniUI_outline", &ps) || !ps || !(t = *(u8 **)((const u8 *)ps + 72))) {
		log_msg("status icons: no ps_oniUI_outline, no icons");
		return 0;
	}
	tw = TXMP_W(t);
	th = TXMP_H(t);
	/* tl/br [column][row]: point (c, r) at (c * 3 + r) * 2 shorts */
	#define PX(m, c, r) ps[(m) * 18 + ((c) * 3 + (r)) * 2]
	#define PY(m, c, r) ps[(m) * 18 + ((c) * 3 + (r)) * 2 + 1]
	int lw = PX(1, 0, 0) - PX(0, 0, 0), rw = PX(1, 2, 0) - PX(0, 2, 0);
	int top = PY(1, 0, 0) - PY(0, 0, 0), bot = PY(1, 0, 2) - PY(0, 0, 2);
	g_aw = lw + rw;
	g_ah = top + bot;
	if (lw <= 0 || rw <= 0 || top <= 0 || bot <= 0 || g_aw > ART_MAX || g_ah > ART_MAX || tw > 512 || th > 512) {
		log_msg("status icons: the frame art is %dx%d (corners %d+%d by %d+%d), not used", g_aw, g_ah, lw, rw, top, bot);
		return 0;
	}
	u32 type = TXMP_TYPE(t);
	int in_memory = (TXMP_FLAGS(t) & TXMP_TEXELS_LOADED) && TXMP_TEXELS(t) && (type <= 2 || type == 7 || type == 8);
	if (!in_memory) {   /* the GL texture instead */
		int gw = 0, gh = 0;
		if (!smooth_read_rgba(t, rgba, sizeof rgba / 4, &gw, &gh) || gw != tw || gh != th) {
			log_msg("status icons: the frame's texture (type %u) can't be read, no icons", TXMP_TYPE(t));
			return 0;
		}
		gl = 1;
	}
	for (int c = 0; c < 3; c += 2)
		for (int r = 0; r < 3; r += 2) {
			int x0 = PX(0, c, r), y0 = PY(0, c, r), x1 = PX(1, c, r), y1 = PY(1, c, r);
			int ox = c ? lw : 0, oy = r ? top : 0;
			if (x0 < 0 || y0 < 0 || x1 > tw || y1 > th || x1 - x0 != (c ? rw : lw) || y1 - y0 != (r ? bot : top)) {
				log_msg("status icons: the frame's corner %d,%d is outside its texture, no icons", c, r);
				return 0;
			}
			for (int y = y0; y < y1; y++)
				for (int x = x0; x < x1; x++) {
					u8 *o = g_art + ((oy + y - y0) * g_aw + ox + x - x0) * 4;
					if (gl) for (int k = 0; k < 4; k++) o[k] = rgba[(y * tw + x) * 4 + k];
					else texel_rgba(t, x, y, o);
				}
		}
	#undef PX
	#undef PY
	log_msg("status icons: frame %dx%d from %s", g_aw, g_ah, gl ? "the GL texture" : "the texture's pixels");
	return 1;
}

static int band(const u8 *p) { return p[3] >= 0xc0 && p[2] >= 0x80; }   /* the blue lines */

/* g_in: what the flood from the middle reaches, through everything but the band */
static int art_inside(void)
{
	int n = 0;
	memset(g_in, 0, sizeof g_in);
	g_stack[n++] = (u32)(g_ah / 2 * g_aw + g_aw / 2);
	g_in[g_ah / 2 * g_aw + g_aw / 2] = 1;
	if (band(g_art + (g_ah / 2 * g_aw + g_aw / 2) * 4)) return 0;
	while (n) {
		u32 i = g_stack[--n];
		int x = (int)(i % (u32)g_aw), y = (int)(i / (u32)g_aw);
		if (!x || !y || x == g_aw - 1 || y == g_ah - 1) return 0;   /* it got out: no closed band */
		static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
		for (int k = 0; k < 4; k++) {
			int j = (y + dy[k]) * g_aw + x + dx[k];
			if (!g_in[j] && !band(g_art + j * 4)) {
				g_in[j] = 1;
				g_stack[n++] = (u32)j;
			}
		}
	}
	return 1;
}

static u16 argb4(float r, float g, float b, float a)   /* 0..255 colour, 0..1 alpha */
{
	int A = (int)(sat(a) * 15 + 0.5f);
	if (!A) return 0;
	return (u16)(A << 12 | (int)(r / 17 + 0.5f) << 8 | (int)(g / 17 + 0.5f) << 4 | (int)(b / 17 + 0.5f));
}

/* The frame's and the inside's layers at w x h, by area: each pixel the average of the texels it
 * covers (the frame's colours weighted by their alpha) */
static void layers_make(int w, int h)
{
	float sx = (float)g_aw / w, sy = (float)g_ah / h;
	u16 *fr = g_texels[L_FRAME], *bk = g_texels[L_BACK];
	int ax0 = w, ay0 = h, ax1 = 0, ay1 = 0;

	memset(fr, 0, sizeof g_texels[0]);
	memset(bk, 0, sizeof g_texels[0]);
	for (int oy = 0; oy < h; oy++)
		for (int ox = 0; ox < w; ox++) {
			float a0 = ox * sx, a1 = (ox + 1) * sx, b0 = oy * sy, b1 = (oy + 1) * sy;
			float acc[4] = { 0, 0, 0, 0 }, in = 0;
			for (int y = ifloor(b0); y < b1 && y < g_ah; y++) {
				float wy = (fmin_(b1, y + 1) - fmax_(b0, (float)y)) / sy;
				for (int x = ifloor(a0); x < a1 && x < g_aw; x++) {
					float wgt = wy * (fmin_(a1, x + 1) - fmax_(a0, (float)x)) / sx;
					const u8 *p = g_art + (y * g_aw + x) * 4;
					if (g_in[y * g_aw + x]) {
						in += wgt;
					} else {
						float a = fmin_(1.0f, p[3] / 240.0f) * wgt;   /* the art's lines are 0xf0: opaque */
						acc[0] += p[0] * a; acc[1] += p[1] * a; acc[2] += p[2] * a; acc[3] += a;
					}
				}
			}
			int i = (oy + 1) * TEX + ox + 1;
			if (acc[3] > 1e-4f) fr[i] = argb4(acc[0] / acc[3], acc[1] / acc[3], acc[2] / acc[3], acc[3]);
			bk[i] = argb4(0, 0, 0, in);
			g_inside[oy * w + ox] = sat(in);
			if (in > 0.999f) {
				if (ox < ax0) ax0 = ox;
				if (oy < ay0) ay0 = oy;
				if (ox + 1 > ax1) ax1 = ox + 1;
				if (oy + 1 > ay1) ay1 = oy + 1;
			}
		}
	if (ax1 <= ax0 || ay1 <= ay0) { ax0 = 0; ay0 = 0; ax1 = w; ay1 = h; }
	float m = h * 0.09f;
	g_area[0] = ax0 + m; g_area[1] = ay0 + m; g_area[2] = ax1 - m; g_area[3] = ay1 - m;
	TXMP_DIRTY(g_tex[L_FRAME]) = 1;
	TXMP_DIRTY(g_tex[L_BACK]) = 1;
}

/* The layers for an icon h pixels tall; 0 if there's no frame */
static int frame_ready(int h)
{
	static int art_state;   /* 0 not read yet, 1 read, -1 failed */
	int w;

	if (!g_prepared) return 0;
	if (!art_state) {
		art_state = art_load() ? 1 : -1;
		if (art_state > 0 && !art_inside()) {
			log_msg("status icons: the frame's band isn't closed, the inside is a rectangle");
			memset(g_in, 0, sizeof g_in);
			for (int y = g_ah * 14 / 100; y < g_ah * 92 / 100; y++)
				for (int x = g_aw * 8 / 100; x < g_aw * 92 / 100; x++) g_in[y * g_aw + x] = !band(g_art + (y * g_aw + x) * 4);
		}
	}
	if (art_state < 0) return 0;
	if (h > ICON_MAX) h = ICON_MAX;
	w = (h * g_aw + g_ah / 2) / g_ah;
	if (w > ICON_MAX) { w = ICON_MAX; h = (w * g_ah + g_aw / 2) / g_aw; }
	if (h < 8 || w < 8) return 0;
	if (w != g_w || h != g_h) {
		layers_make(w, h);
		g_w = w;
		g_h = h;
	}
	return 1;
}

/* ---- The pictures -------------------------------------------------------------------------- */

static float g_cov[ICON_MAX * ICON_MAX];   /* the picture being drawn: its alpha per pixel */

/* Each pixel of the rectangle (clipped to the icon) whose centre is (px, py) */
#define EACH_PIXEL(x0, y0, x1, y1) \
	for (int _y = ifloor(y0) < 0 ? 0 : ifloor(y0); _y < g_h && _y <= (int)(y1); _y++) \
		for (int _x = ifloor(x0) < 0 ? 0 : ifloor(x0); _x < g_w && _x <= (int)(x1); _x++) \
			for (float px = _x + 0.5f, py = _y + 0.5f, *out = &g_cov[_y * g_w + _x]; out; out = 0)

static void put(float *out, float v) { if (v > *out) *out = v; }

static void paint_box(float x0, float y0, float x1, float y1, float level)
{
	EACH_PIXEL(x0 - 1, y0 - 1, x1 + 1, y1 + 1) put(out, cov(sd_box(px, py, x0, y0, x1, y1)) * level);
}

static void paint_circle(float cx, float cy, float r, float level)
{
	EACH_PIXEL(cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1) put(out, cov(hypot_(px - cx, py - cy) - r) * level);
}

/* Typing in the chat: three dots, each pulsing in turn, left to right */
static void draw_chat(u32 now, const float *a)
{
	float cx = (a[0] + a[2]) * 0.5f, cy = (a[1] + a[3]) * 0.5f, r = (a[2] - a[0]) * 0.085f;
	for (int i = 0; i < 3; i++) {
		float ph = frac((float)(now % 1200) / 1200.0f - i * 0.16f);
		float p = ph < 0.6f ? fsin(PI * ph / 0.6f) : 0;
		p *= p;
		paint_circle(cx + (i - 1) * r * 3.3f, cy - r * 0.35f * p, r * (0.8f + 0.3f * p), 0.3f + 0.7f * p);
	}
}

/* Typing a command: rows of dashes, as lines of a computer screen, each written in turn at the
 * top and moving down */
#define ROW_MS 380
static void draw_command(u32 now, const float *a)
{
	float w = a[2] - a[0], h = a[3] - a[1], step = h / 5.5f, th = fmax_(1.0f, step * 0.36f);
	u32 n = now / ROW_MS;
	float f = (float)(now % ROW_MS) / ROW_MS;

	for (int j = 0; j < 8; j++) {
		u32 k = n - (u32)j, hv = hash32(k + 7);
		float y = a[1] + (j + f) * step + step * 0.5f;
		if (y - th > a[3] || y + th < a[1] || hv % 7 == 0) continue;   /* (some rows are empty) */
		float indent = (float)((hv >> 3) % 4) * w * 0.1f, x = a[0] + indent;
		float level = 0.55f + 0.45f * (float)((hv >> 7) % 3) / 2;
		float typed = j == 0 ? a[0] + indent + f * w * 1.5f : a[2];
		int nseg = 1 + (int)((hv >> 5) % 3);
		for (int s = 0; s < nseg && x < a[2]; s++) {
			float len = w * (0.12f + (float)(hash32(k * 5 + (u32)s) % 100) / 100.0f * 0.38f);
			float xe = fmin_(fmin_(x + len, a[2]), typed);
			if (xe - x >= th) paint_box(x, y - th * 0.5f, xe, y + th * 0.5f, level);
			x += len + w * 0.07f;
		}
	}
	/* the rows fade in at the top and out at the bottom */
	EACH_PIXEL(a[0] - 1, a[1] - 1, a[2] + 1, a[3] + 1) {
		(void)px;
		*out *= sat((py - a[1]) / (h * 0.18f)) * sat((a[3] - py) / (h * 0.18f));
	}
}

/* Picking a character: a question mark rocking on its dot */
static void draw_question(u32 now, const float *a)
{
	float cx = (a[0] + a[2]) * 0.5f, cy = (a[1] + a[3]) * 0.5f, s = (a[3] - a[1]) * 0.95f;
	float ang = 14 * PI / 180 * wave(now, 1700, 0), c = fcos(-ang), sn = fsin(-ang);
	float pvx = cx, pvy = cy + s * 0.38f;              /* the dot */
	float R = s * 0.2f, T = s * 0.115f, hy = -s * 0.2f;  /* the hook: radius, stroke, centre */
	float a0 = -200 * PI / 180, a1 = 45 * PI / 180;     /* from the left, over the top, to the lower right */
	float e0x = R * fcos(a0), e0y = hy + R * fsin(a0), e1x = R * fcos(a1), e1y = hy + R * fsin(a1);

	EACH_PIXEL(cx - s * 0.6f, cy - s * 0.6f, cx + s * 0.6f, cy + s * 0.6f) {
		float qx = (px - pvx) * c - (py - pvy) * sn, qy = (px - pvx) * sn + (py - pvy) * c + s * 0.38f;
		float an = fatan2(qy - hy, qx), d;
		if ((an >= a0 && an <= a1) || (an - 2 * PI >= a0 && an - 2 * PI <= a1)) d = fabs_(hypot_(qx, qy - hy) - R) - T * 0.5f;
		else d = fmin_(hypot_(qx - e0x, qy - e0y), hypot_(qx - e1x, qy - e1y)) - T * 0.5f;
		d = fmin_(d, sd_seg(qx, qy, e1x, e1y, 0, s * 0.1f, T * 0.5f));
		d = fmin_(d, sd_seg(qx, qy, 0, s * 0.1f, 0, s * 0.2f, T * 0.5f));
		d = fmin_(d, hypot_(qx, qy - s * 0.38f) - T * 0.62f);
		put(out, cov(d));
	}
}

/* The F1 screen or the menu: a pie, bars, rows and a ring gauge, all moving */
static void draw_stats(u32 now, const float *a)
{
	float w = a[2] - a[0], h = a[3] - a[1], g = w * 0.1f, cw = (w - g) * 0.5f, ch = (h - g) * 0.5f;

	/* top left: a pie of three slices, turning */
	float cx = a[0] + cw * 0.5f, cy = a[1] + ch * 0.5f, r = fmin_(cw, ch) * 0.5f;
	float f1 = 0.42f + 0.1f * wave(now, 3100, 0), f2 = 0.3f + 0.08f * wave(now, 2300, 1.0f);
	float rot = 2 * PI * (float)(now % 9000) / 9000.0f;
	EACH_PIXEL(cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1) {
		float c = cov(hypot_(px - cx, py - cy) - r);
		if (c <= 0) continue;
		float an = frac((fatan2(py - cy, px - cx) + PI / 2 - rot) / (2 * PI));
		put(out, c * (an < f1 ? 1.0f : an < f1 + f2 ? 0.6f : 0.3f));
	}
	/* top right: four bars */
	float bx = a[0] + cw + g, by = a[1] + ch, bw = cw / 4;
	for (int i = 0; i < 4; i++) {
		float bh = ch * (0.3f + 0.65f * (0.5f + 0.5f * wave(now, 1300 + 370 * (u32)i, i * 1.7f)));
		paint_box(bx + i * bw + bw * 0.15f, by - bh, bx + (i + 1) * bw - bw * 0.15f, by, 1.0f);
	}
	/* bottom left: three rows */
	float ry = a[1] + ch + g, rh = ch / 3;
	for (int i = 0; i < 3; i++) {
		float len = cw * (0.25f + 0.7f * (0.5f + 0.5f * wave(now, 1700 + 500 * (u32)i, i * 2.3f)));
		paint_box(a[0], ry + i * rh + rh * 0.18f, a[0] + len, ry + (i + 1) * rh - rh * 0.18f, 0.8f);
	}
	/* bottom right: a ring gauge filling and emptying */
	cx = a[0] + cw + g + cw * 0.5f;
	cy = a[1] + ch + g + ch * 0.5f;
	float tk = r * 0.34f, fill = 0.55f + 0.35f * wave(now, 2700, 0);
	EACH_PIXEL(cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1) {
		float c = cov(fabs_(hypot_(px - cx, py - cy) - (r - tk * 0.5f)) - tk * 0.5f);
		if (c <= 0) continue;
		put(out, c * (frac((fatan2(py - cy, px - cx) + PI / 2) / (2 * PI)) < fill ? 1.0f : 0.25f));
	}
}

/* Away: three Zs rising from the lower left to the upper right, each growing as it goes and fading
 * in at the bottom and out at the top, one after another */
static void draw_away(u32 now, const float *a)
{
	float w = a[2] - a[0], h = a[3] - a[1];
	for (int i = 0; i < 3; i++) {
		float p = frac((float)(now % 2400) / 2400.0f + i / 3.0f);   /* 0 born .. 1 gone */
		float zs = h * (0.15f + 0.19f * p);                       /* the Z's height */
		float cx = a[0] + w * (0.2f + 0.6f * p), cy = a[3] - h * (0.2f + 0.6f * p);   /* along the diagonal, apart */
		float level = sat(p / 0.15f) * sat((1 - p) / 0.3f);
		float hw = zs * 0.36f, hh = zs * 0.5f, t = fmax_(1.0f, zs * 0.13f) * 0.5f;
		EACH_PIXEL(cx - hw - t - 1, cy - hh - t - 1, cx + hw + t + 1, cy + hh + t + 1) {
			float d = sd_seg(px, py, cx - hw, cy - hh, cx + hw, cy - hh, t);
			d = fmin_(d, sd_seg(px, py, cx + hw, cy - hh, cx - hw, cy + hh, t));
			d = fmin_(d, sd_seg(px, py, cx - hw, cy + hh, cx + hw, cy + hh, t));
			put(out, cov(d) * level);
		}
	}
}

/* The music player (P, music.c): music notes rising and swaying, an eighth note, a beamed pair, an
 * eighth note, each growing as it rises, fading in at the bottom and out at the top, one after another */
static float note_head(float px, float py, float cx, float cy, float rx, float ry)   /* a tilted oval */
{
	const float c = 0.9129f, s = -0.4078f;   /* cos and sin of -0.42 rad */
	float qx = (px - cx) * c + (py - cy) * s, qy = -(px - cx) * s + (py - cy) * c;
	return (hypot_(qx / rx, qy / ry) - 1) * fmin_(rx, ry);
}

static float note_dist(float px, float py, float x, float y, float s, int beamed, float ang)
{
	float c = fcos(ang), sn = fsin(ang), t = 0.055f * s, d;
	float qx = (px - x) * c + (py - y) * sn, qy = -(px - x) * sn + (py - y) * c;   /* the note turned by its sway */
	d = note_head(qx, qy, 0, 0, 0.17f * s, 0.12f * s);
	d = fmin_(d, sd_seg(qx, qy, 0.145f * s, -0.03f * s, 0.145f * s, -0.78f * s, t));   /* stem */
	if (beamed) {
		d = fmin_(d, note_head(qx, qy, 0.46f * s, -0.1f * s, 0.17f * s, 0.12f * s));
		d = fmin_(d, sd_seg(qx, qy, 0.605f * s, -0.13f * s, 0.605f * s, -0.88f * s, t));
		d = fmin_(d, sd_seg(qx, qy, 0.145f * s, -0.74f * s, 0.605f * s, -0.84f * s, 0.075f * s));   /* beam */
	} else {
		d = fmin_(d, sd_seg(qx, qy, 0.145f * s, -0.76f * s, 0.33f * s, -0.56f * s, t));   /* flag */
		d = fmin_(d, sd_seg(qx, qy, 0.33f * s, -0.56f * s, 0.31f * s, -0.4f * s, t));
	}
	return d;
}

static void draw_music(u32 now, const float *a)
{
	float w = a[2] - a[0], h = a[3] - a[1];
	for (int i = 0; i < 3; i++) {
		float p = frac((float)(now % 3000) / 3000.0f + i / 3.0f);   /* 0 born .. 1 gone */
		float s = h * (0.37f + 0.08f * p);                          /* the note's height */
		float x = a[0] + w * (0.16f + 0.3f * i) + w * 0.07f * fsin(2 * PI * (p * 1.3f + i * 0.37f)) - 0.2f * s;
		float y = a[1] + h * (1.05f - 0.75f * p) - 0.1f * s;        /* the (first) head's middle */
		float ang = 0.22f * fsin(2 * PI * (p * 1.6f + i * 0.5f));
		float level = sat(p / 0.18f) * sat((1 - p) / 0.3f);
		EACH_PIXEL(x - 0.5f * s, y - 1.1f * s, x + 1.1f * s, y + 0.5f * s)
			put(out, cov(note_dist(px, py, x, y, s, i == 1, ang)) * level);
	}
}

/* Status kind's picture as it is now, in its texture (once a frame) */
static void picture(int kind, u32 now, u32 frame)
{
	static u32 drawn[STATUS_KINDS];
	u16 *tx = g_texels[L_KIND + kind - 1];

	if (drawn[kind] == frame + 1) return;
	drawn[kind] = frame + 1;
	memset(g_cov, 0, sizeof g_cov);
	switch (kind) {
	case STATUS_CHAT:      draw_chat(now, g_area); break;
	case STATUS_COMMAND:   draw_command(now, g_area); break;
	case STATUS_CHARACTER: draw_question(now, g_area); break;
	case STATUS_STATS:     draw_stats(now, g_area); break;
	case STATUS_AWAY:      draw_away(now, g_area); break;
	case STATUS_MUSIC:     draw_music(now, g_area); break;
	}
	for (int y = 0; y < g_h; y++)
		for (int x = 0; x < g_w; x++) {
			int A = (int)(sat(g_cov[y * g_w + x] * g_inside[y * g_w + x]) * 15 + 0.5f);
			tx[(y + 1) * TEX + x + 1] = (u16)(A ? A << 12 | GRAY4 << 8 | GRAY4 << 4 | GRAY4 : 0);
		}
	TXMP_DIRTY(g_tex[L_KIND + kind - 1]) = 1;
}

/* ---- On screen ----------------------------------------------------------------------------- */

static struct { u8 kind, hiding; u32 since; } g_vis[NET_SLOTS];
static u32 g_frame;

void status_icons_prepare(void)
{
	static const char *const names[LAYERS] = { "arklite_status_back", "arklite_status_frame", "arklite_status_chat",
	                                            "arklite_status_command", "arklite_status_character", "arklite_status_stats",
	                                            "arklite_status_away", "arklite_status_music" };
	if (g_prepared) return;
	for (int i = 0; i < LAYERS; i++) {
		u8 *t = 0;
		if (M3rTextureMap_New(8, 8, PIXEL_ARGB4444, 1, 0, names[i], &t) || !t) {
			log_msg("status icons: can't make texture %s, no icons", names[i]);
			return;
		}
		TXMP_W(t) = TXMP_H(t) = TEX;
		TXMP_TEXELS(t) = (u8 *)g_texels[i];
		TXMP_DIRTY(t) = 1;
		rollback_keep(t - 8, 8 + 0xa4);
		g_tex[i] = t;
	}
	g_prepared = 1;
}

/* mp_names.c, each frame before it draws: every player's icon comes and goes */
void status_icons_frame(void)
{
	u32 now = GetTickCount();
	g_frame++;
	for (int who = 0; who < NET_SLOTS; who++) {
		int s = status_of(who);
		if ((s == STATUS_CHAT || s == STATUS_COMMAND) && chat_muted(who)) s = STATUS_NONE;
		if (s) {
			if (!g_vis[who].kind || g_vis[who].hiding) {   /* (one shrinking away pops up again) */
				g_vis[who].since = now;
				g_vis[who].hiding = 0;
			}
			g_vis[who].kind = (u8)s;
		} else if (g_vis[who].kind && !g_vis[who].hiding) {
			g_vis[who].hiding = 1;
			g_vis[who].since = now;
		} else if (g_vis[who].hiding && now - g_vis[who].since >= HIDE_MS) {
			g_vis[who].kind = 0;
			g_vis[who].hiding = 0;
		}
	}
}

int status_icon_shown(int who)
{
	return who >= 0 && who < NET_SLOTS && g_vis[who].kind && frame_ready(mp_hud_px(ICON_HEIGHT));
}

static void layer(u8 *t, float x0, float y0, float x1, float y1, u32 alpha)
{
	float u = (float)(g_w + 2) / TEX, v = (float)(g_h + 2) / TEX;
	float uv[8] = { 0, 0, u, 0, 0, v, u, v };
	float pts[8] = { x0, y0, 0.5f, 2.0f, x1, y1, 0.5f, 2.0f };

	if (!alpha) return;
	M3rDraw_State_Push();
	M3rDraw_State_SetPtr(STATE_TEXTURE, t);
	M3rDraw_State_SetInt(STATE_APPEARANCE, 3);
	M3rDraw_State_SetInt(STATE_INTERPOLATION, 0);
	M3rDraw_State_SetInt(STATE_SHADE, 0xffffffffu);
	M3rDraw_State_SetInt(STATE_ALPHA, alpha);
	M3rDraw_State_SetInt(STATE_FILL, 2);
	M3rDraw_State_Commit();
	M3rDraw_Sprite(pts, uv);
	M3rDraw_State_Pop();
}

/* who's icon, centred on x, its bottom at bottom; returns its top (bottom if none) */
int status_icon_draw(int who, int x, int bottom)
{
	u32 now = GetTickCount(), age;
	float s, a;

	if (!status_icon_shown(who)) return bottom;
	age = now - g_vis[who].since;
	if (g_vis[who].hiding) {   /* shrinks and fades */
		float p = sat((float)age / HIDE_MS);
		s = 1 - 0.35f * p;
		a = 1 - p;
	} else if (age < POP_MS) {   /* grows past its size and settles (ease out back) */
		float p = (float)age / POP_MS - 1;
		s = 1 + 2.70158f * p * p * p + 1.70158f * p * p;
		a = sat((float)age / POP_FADE_MS);
	} else {
		s = 1;
		a = 1;
	}
	if (s <= 0.02f || a <= 0) return bottom;
	picture(g_vis[who].kind, now, g_frame);

	/* the texture's size with its margin; at full size, on whole pixels (one texel a pixel) */
	int qw = g_w + 2, qh = g_h + 2;
	float cx = (float)(x - qw / 2) + qw * 0.5f;
	float x0 = cx - qw * s * 0.5f, x1 = cx + qw * s * 0.5f, y1 = (float)bottom, y0 = y1 - qh * s;
	if (s == 1) { x0 = (float)(x - qw / 2); x1 = x0 + qw; y0 = (float)(bottom - qh); }
	layer(g_tex[L_BACK], x0, y0, x1, y1, (u32)(BACK_ALPHA * a + 0.5f));
	layer(g_tex[L_KIND + g_vis[who].kind - 1], x0, y0, x1, y1, (u32)(255 * a + 0.5f));
	layer(g_tex[L_FRAME], x0, y0, x1, y1, (u32)(FRAME_ALPHA * a + 0.5f));
	return (int)y0;
}
