/* Smooth, sharp HUD pictures at any HUD scale (hud_scale.c).
 *
 * The HUD's pictures are small textures (the rings are 128 px) drawn one texel per pixel at
 * 100%. Scaled, OpenGL stretches them with GL_LINEAR, which looks blurred; GL_NEAREST looks
 * blocky. Instead, the first time a HUD texture is drawn at a scale, we read it back from GL,
 * resample it on the CPU to its size on screen with a Lanczos-3 filter (the sharpest common
 * filter that keeps edges smooth; alpha premultiplied so edges don't fringe), and upload that
 * as a texture of our own. While the HUD draws the primitive, the TXMP's GL name (+0x9c) is
 * swapped for ours, so the driver binds ours, and the sprites are put on whole pixels so the
 * copy lands one texel per pixel.
 *
 * The GL driver (0x40d540) binds a texture's name +0x9c on unit 0 unless it is the texture it
 * bound last (0x560614, compared only); we set that to a value no texture has whenever we bind
 * something, so it binds again. It re-uploads a texture whose +0xa0 byte is set, deleting the
 * name +0x9c first, so such a texture is never swapped. A copy is made again when the texture's
 * GL name, size or flags change; all are dropped when the level or the GL context changes.
 * The GL functions come from opengl32.dll, which Oni uses; glActiveTextureARB and
 * glClientActiveTextureARB from Oni's table (*0x560604 +0x568, +0x56c), used when the driver
 * multitextures (*0x560600 +0x584), as the driver does before it binds on unit 0.
 *
 * The menus (menu_scale.c, Menu UI Scale) use the same copies with the "Area" filter instead, as
 * OBS's Area scaling: each copy pixel is the average of the source texels it covers, each weighted
 * by how much of the pixel it covers. Upscaled, a pixel covers one texel or two, so the picture
 * stays sharp (200% is each texel doubled exactly) and only the seams between texels are blended
 * at the scales between. A texture can have a copy for each scale and filter at once (the HUD's
 * and the menus' are kept apart).
 *
 * "Redraw" (the menus' with Other > "Redraw scaled menu pictures"): the picture is first drawn
 * again at twice its size the way pixel art is redrawn by hand, then Area-filtered to the scale.
 * Doubled, a diagonal line of texels is a staircase of 2 x 2 blocks that touch only at their
 * corners; redrawn, each step's corner quarter takes the colour across the step, so the line steps
 * a pixel a row, as if drawn at that size. Which side of a step wins: the colour whose region (its
 * texels of the same colour, 8-connected) is smaller, so a thin line grows into the fill and the
 * background around it, and a small shape's fill into its outline; transparent texels are the
 * background, never a shape, so a hole never grows. A quarter changes only where its two
 * neighbours on its sides share that colour and one of the two other diagonal texels has the
 * texel's own (a step, not the inside of a right angle); it takes the side neighbour's colour (a
 * line striped row by row keeps its rows). Colours are compared exactly first (a dither pattern
 * keeps its own shapes), then one 4-bit step apart (a line drawn in two alternating colours, as
 * the pressed tab's green bar, is one line); in that second pass a see-through texel (a panel's
 * glass) gives way only to an opaque colour that stands out from it (a light outline, not the
 * frame's dark circuit traces), and never grows itself. Twice over (4x) above 250%. Where the
 * user's own redraws at 200% (2026-11-21: the Options tabs, the frame, popup, slider, scroll bar
 * and text field) differ from this, an edit list (g_handRedrawn) gives those pictures its pixels. */
#include "arklite.h"

__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);

#define M3gDrawState     (*(u8 ***)0x6b8cb0)   /* [4] the texture, as committed for the draw */
#define ONrLevel_GetCurrent ((u16 (ONI_FC *)(void))0x5054c0)
#define GLgFunctions (*(u8 **)0x560604)
#define GLgDriver    (*(u8 **)0x560600)
#define GLgBound     (*(u8 **)0x560614)
#define cNotBound    ((u8 *)0xffffffff)

/* TXMP */
#define TXMP_FLAGS(t)  (*(u32 *)((t) + 0x80))   /* 0x4 no U wrap, 0x8 no V wrap */
#define TXMP_WIDTH(t)  (*(u16 *)((t) + 0x84))
#define TXMP_HEIGHT(t) (*(u16 *)((t) + 0x86))
#define TXMP_GLNAME(t) (*(u32 *)((t) + 0x9c))
#define TXMP_DIRTY(t)  (*(u8 *)((t) + 0xa0))

#define GL_TEXTURE_2D         0x0de1
#define GL_TEXTURE_WIDTH      0x1000
#define GL_TEXTURE_HEIGHT     0x1001
#define GL_UNSIGNED_BYTE      0x1401
#define GL_RGBA               0x1908
#define GL_RGBA8              0x8058
#define GL_LINEAR             0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S     0x2802
#define GL_TEXTURE_WRAP_T     0x2803
#define GL_REPEAT             0x2901
#define GL_CLAMP_TO_EDGE      0x812f
#define GL_TEXTURE0           0x84c0
#define GL_NO_ERROR           0

#define cMaxSide 4096
#define cLobes   3

static struct {
	int  loaded, ok;
	void (WINAPI *BindTexture)(u32, u32);
	void (WINAPI *TexParameteri)(u32, u32, int);
	void (WINAPI *GenTextures)(int, u32 *);
	void (WINAPI *DeleteTextures)(int, const u32 *);
	void (WINAPI *TexImage2D)(u32, int, int, int, int, int, u32, u32, const void *);
	void (WINAPI *GetTexImage)(u32, int, u32, u32, void *);
	void (WINAPI *GetTexLevelParameteriv)(u32, int, u32, int *);
	u32  (WINAPI *GetError)(void);
	void (WINAPI *PixelStorei)(u32, int);
	void (WINAPI *GetIntegerv)(u32, int *);
	void *(WINAPI *GetCurrentContext)(void);
} gl;

typedef struct {
	u8   *texture;      /* compared only: it may be gone */
	u32  name, flags;   /* the texture's GL name and flags when the copy was made */
	u16  width, height;
	float scale;
	int  area;          /* SMOOTH_*: Lanczos (the HUD's), Area or Redraw (the menus') */
	u32  copy;          /* our GL name, 0 if the copy failed */
} Copy;

static Copy  g_copies[128];
static int   g_copyCount, g_nextEvict;
static void *g_context;
static int   g_level = -1;

static int load_gl(void)
{
	HANDLE m;

	if (gl.loaded) return gl.ok;
	gl.loaded = 1;
	if (!(m = GetModuleHandleA("opengl32.dll"))) return 0;
	gl.BindTexture = GetProcAddress(m, "glBindTexture");
	gl.TexParameteri = GetProcAddress(m, "glTexParameteri");
	gl.GenTextures = GetProcAddress(m, "glGenTextures");
	gl.DeleteTextures = GetProcAddress(m, "glDeleteTextures");
	gl.TexImage2D = GetProcAddress(m, "glTexImage2D");
	gl.GetTexImage = GetProcAddress(m, "glGetTexImage");
	gl.GetTexLevelParameteriv = GetProcAddress(m, "glGetTexLevelParameteriv");
	gl.GetError = GetProcAddress(m, "glGetError");
	gl.PixelStorei = GetProcAddress(m, "glPixelStorei");
	gl.GetIntegerv = GetProcAddress(m, "glGetIntegerv");
	gl.GetCurrentContext = GetProcAddress(m, "wglGetCurrentContext");
	gl.ok = gl.BindTexture && gl.TexParameteri && gl.GenTextures && gl.DeleteTextures && gl.TexImage2D &&
	        gl.GetTexImage && gl.GetTexLevelParameteriv && gl.GetError && gl.PixelStorei &&
	        gl.GetIntegerv && gl.GetCurrentContext;
	log_msg("hud smooth: %s", gl.ok ? "ready" : "OpenGL functions missing, HUD pictures stay as they are");
	return gl.ok;
}

/* Binds a GL name on unit 0 the way the driver does, and makes the driver bind again after */
static void bind_unit0(u32 name)
{
	u8 *table = GLgFunctions, *driver = GLgDriver;

	if (table && driver && *(u32 *)(driver + 0x584)) {
		(*(void (WINAPI **)(u32))(table + 0x568))(GL_TEXTURE0);   /* glActiveTextureARB */
		(*(void (WINAPI **)(u32))(table + 0x56c))(GL_TEXTURE0);   /* glClientActiveTextureARB */
	}
	gl.BindTexture(GL_TEXTURE_2D, name);
	GLgBound = cNotBound;
}

/* Oni sets GL_UNPACK_ROW_LENGTH and GL_UNPACK_ALIGNMENT for its 2D uploads (0x48882b, 0x489671)
 * and leaves them; ours read and write whole tightly packed rows, so the pixel store goes to
 * GL's defaults around them and back after. */
static const u32 g_pixelStore[] = {
	0x0cf2, 0x0cf3, 0x0cf4, 0x0cf5,   /* GL_UNPACK_ROW_LENGTH, _SKIP_ROWS, _SKIP_PIXELS, _ALIGNMENT */
	0x0d02, 0x0d03, 0x0d04, 0x0d05,   /* GL_PACK_... */
};
static int g_pixelStoreSaved[8];

static void pixel_store_default(void)
{
	for (int i = 0; i < 8; i++) {
		g_pixelStoreSaved[i] = (i & 3) == 3 ? 4 : 0;
		gl.GetIntegerv(g_pixelStore[i], &g_pixelStoreSaved[i]);
		gl.PixelStorei(g_pixelStore[i], (i & 3) == 3 ? 4 : 0);
	}
}

static void pixel_store_restore(void)
{
	for (int i = 0; i < 8; i++) gl.PixelStorei(g_pixelStore[i], g_pixelStoreSaved[i]);
}

/* ---- Lanczos-3 ------------------------------------------------------------------------------- */

static int floor_i(float x) { int i = (int)x; return (float)i > x ? i - 1 : i; }

/* sin(pi x) */
static float sin_pi(float x)
{
	float y, y2;

	x -= 2.0f * (float)(int)(x * 0.5f);   /* (-2, 2) */
	if (x > 1.0f) x -= 2.0f;
	else if (x < -1.0f) x += 2.0f;        /* [-1, 1] */
	if (x > 0.5f) x = 1.0f - x;
	else if (x < -0.5f) x = -1.0f - x;    /* [-0.5, 0.5] */
	y = x * 3.14159265f;
	y2 = y * y;
	return y * (1.0f - y2 / 6.0f * (1.0f - y2 / 20.0f * (1.0f - y2 / 42.0f * (1.0f - y2 / 72.0f * (1.0f - y2 / 110.0f)))));
}

static float lanczos(float t)
{
	if (t < 0.0f) t = -t;
	if (t < 1e-5f) return 1.0f;
	if (t >= (float)cLobes) return 0.0f;
	return (float)cLobes * sin_pi(t) * sin_pi(t / cLobes) / (9.8696044f * t * t);
}

static int wrap_index(int i, int n, int clamp)
{
	if (clamp) return i < 0 ? 0 : i >= n ? n - 1 : i;
	i %= n;
	return i < 0 ? i + n : i;
}

/* Source pixels one output pixel reads: all within the filter's reach of its center (Area: the
 * ones it covers, in / out of them and one more on each side at most) */
static int axis_tap_count(int in, int out, int area)
{
	float stretch = out < in ? (float)in / out : 1.0f;
	if (area) return (int)stretch + 2;
	return 2 * (int)(cLobes * stretch) + 4;
}

/* Area: output o covers source [o / scale, (o + 1) / scale); each texel weighs the length of it
 * that it covers, over the whole length */
static int axis_taps_area(int in, int out, int clamp, int *index, float *weight)
{
	float scale = (float)out / in, len = 1.0f / scale;
	int taps = axis_tap_count(in, out, 1);

	for (int o = 0; o < out; o++) {
		float x0 = o * len, x1 = x0 + len;
		int first = floor_i(x0);
		for (int k = 0; k < taps; k++) {
			float a = (float)(first + k), b = a + 1.0f, lo = a > x0 ? a : x0, hi = b < x1 ? b : x1;
			index[o * taps + k] = wrap_index(first + k, in, clamp);
			weight[o * taps + k] = hi > lo ? (hi - lo) / len : 0.0f;
		}
	}
	return taps;
}

/* For each of out outputs from in inputs: taps source indexes and weights (normalized) */
static int axis_taps(int in, int out, int clamp, int *index, float *weight)
{
	float scale = (float)out / in, stretch = scale < 1.0f ? 1.0f / scale : 1.0f;
	float support = cLobes * stretch;
	int taps = axis_tap_count(in, out, 0);

	for (int o = 0; o < out; o++) {
		float center = (o + 0.5f) / scale - 0.5f, sum = 0.0f;
		int first = floor_i(center - support) + 1;

		for (int k = 0; k < taps; k++) {
			float w = lanczos((first + k - center) / stretch);
			index[o * taps + k] = wrap_index(first + k, in, clamp);
			weight[o * taps + k] = w;
			sum += w;
		}
		if (sum != 0.0f)
			for (int k = 0; k < taps; k++) weight[o * taps + k] /= sum;
	}
	return taps;
}

static u8 to_byte(float v)
{
	v = v * 255.0f + 0.5f;
	return v <= 0.0f ? 0 : v >= 255.0f ? 255 : (u8)(int)v;
}

/* RGBA bytes sw x sh -> dw x dh, alpha premultiplied while filtering */
static int resample(const u8 *src, int sw, int sh, u8 *dst, int dw, int dh, int clampU, int clampV, int area)
{
	int tapsX = axis_tap_count(sw, dw, area), tapsY = axis_tap_count(sh, dh, area);
	int maxTaps = tapsX > tapsY ? tapsX : tapsY;
	u32 bytes = (u32)(dw + dh) * maxTaps * 8 + (u32)dw * sh * 16;
	u8 *work = VirtualAlloc(0, bytes, 0x3000, 4);
	int *ix, *iy, tx, ty;
	float *wx, *wy, *row;

	if (!work) return 0;
	ix = (int *)work;
	wx = (float *)(ix + dw * maxTaps);
	iy = (int *)(wx + dw * maxTaps);
	wy = (float *)(iy + dh * maxTaps);
	row = wy + dh * maxTaps;   /* dw x sh premultiplied RGBA */
	tx = area ? axis_taps_area(sw, dw, clampU, ix, wx) : axis_taps(sw, dw, clampU, ix, wx);
	ty = area ? axis_taps_area(sh, dh, clampV, iy, wy) : axis_taps(sh, dh, clampV, iy, wy);

	for (int y = 0; y < sh; y++) {
		const u8 *line = src + (u32)y * sw * 4;
		for (int x = 0; x < dw; x++) {
			float r = 0, g = 0, b = 0, a = 0;
			for (int k = 0; k < tx; k++) {
				const u8 *p = line + ix[x * tx + k] * 4;
				float w = wx[x * tx + k] * (p[3] * (1.0f / 255.0f));
				r += w * p[0]; g += w * p[1]; b += w * p[2];
				a += wx[x * tx + k] * p[3];
			}
			float *o = row + ((u32)y * dw + x) * 4;
			o[0] = r * (1.0f / 255.0f); o[1] = g * (1.0f / 255.0f); o[2] = b * (1.0f / 255.0f); o[3] = a * (1.0f / 255.0f);
		}
	}
	for (int y = 0; y < dh; y++) {
		for (int x = 0; x < dw; x++) {
			float r = 0, g = 0, b = 0, a = 0;
			u8 *o = dst + ((u32)y * dw + x) * 4;
			for (int k = 0; k < ty; k++) {
				const float *p = row + ((u32)iy[y * ty + k] * dw + x) * 4;
				float w = wy[y * ty + k];
				r += w * p[0]; g += w * p[1]; b += w * p[2]; a += w * p[3];
			}
			a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
			if (a <= 0.0f) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
			r = r < 0.0f ? 0.0f : r > a ? a : r;
			g = g < 0.0f ? 0.0f : g > a ? a : g;
			b = b < 0.0f ? 0.0f : b > a ? a : b;
			o[0] = to_byte(r / a); o[1] = to_byte(g / a); o[2] = to_byte(b / a); o[3] = to_byte(a);
		}
	}
	VirtualFree(work, 0, 0x8000);
	return 1;
}

/* ---- Redraw ---------------------------------------------------------------------------------- */

/* Two texels as the same colour: within tolerance on every channel (alpha too); every fully
 * transparent texel is the same as any other and as no opaque one */
static int same(u32 p, u32 q, u32 tolerance)
{
	if (!(p >> 24) || !(q >> 24)) return !(p >> 24) && !(q >> 24);
	for (int s = 0; s < 32; s += 8) {
		int d = (int)(p >> s & 0xff) - (int)(q >> s & 0xff);
		if ((u32)(d < 0 ? -d : d) > tolerance) return 0;
	}
	return 1;
}

/* Each texel's region size: how many texels it is 8-connected to through neighbours of the same
 * colour (same(), no wrap); transparent texels count as endless (the background is no shape).
 * size and stack are w * h each. */
#define REGION_ENDLESS 0xfffffff0u
static void region_sizes(const u32 *px, int w, int h, u32 tolerance, u32 *size, u32 *stack)
{
	u32 n = (u32)w * h;

	for (u32 i = 0; i < n; i++) size[i] = 0;
	for (u32 start = 0; start < n; start++) {
		u32 top = 0, count = 0;
		if (size[start]) continue;
		if (!(px[start] >> 24)) { size[start] = REGION_ENDLESS; continue; }
		size[start] = 0xffffffffu;   /* (in this region, being counted) */
		stack[top++] = start;
		while (top) {   /* every texel found goes on the stack once; counted as it comes off */
			u32 i = stack[--top];
			int x = (int)(i % (u32)w), y = (int)(i / (u32)w);
			count++;
			size[i] = 0xfffffffeu;   /* (counted) */
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++) {
					int xx = x + dx, yy = y + dy;
					u32 j;
					if ((!dx && !dy) || xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
					j = (u32)yy * w + xx;
					if (size[j] || !same(px[i], px[j], tolerance)) continue;
					size[j] = 0xffffffffu;
					stack[top++] = j;
				}
		}
		/* the region's texels are the ones marked counted: a second walk gives them the count */
		stack[top++] = start;
		size[start] = count;
		while (top) {
			u32 i = stack[--top];
			int x = (int)(i % (u32)w), y = (int)(i / (u32)w);
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++) {
					int xx = x + dx, yy = y + dy;
					u32 j;
					if ((!dx && !dy) || xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
					j = (u32)yy * w + xx;
					if (size[j] != 0xfffffffeu) continue;
					size[j] = count;
					stack[top++] = j;
				}
		}
	}
}

/* Oni's menu pictures are 4 bits a channel (steps of 17): a pattern or a striped line steps one */
#define REDRAW_NEAR 17
static int translucent(u32 p) { return (p >> 24) && (p >> 24) != 0xff; }

/* An opaque colour that stands out from a see-through texel (as seen over black, Rec. 601 luma):
 * a light outline grows into a panel's glass; a dark circuit trace drawn on it doesn't */
#define REDRAW_STANDS_OUT 48.0f
static float luma(u32 p)
{
	return (77.0f * (float)(p & 0xff) + 150.0f * (float)(p >> 8 & 0xff) + 29.0f * (float)(p >> 16 & 0xff)) / 256.0f *
	       ((float)(p >> 24) / 255.0f);
}
static int stands_out(u32 opaque, u32 glass) { return (opaque >> 24) == 0xff && luma(opaque) - luma(glass) >= REDRAW_STANDS_OUT; }

/* The user's hand redraw of two of Oni's pictures at 200% (2026-11-21), where it differs from the rule:
 * the Options tab button (both states, 128 x 64) and the dialog frame (128 x 128). Each entry: a pixel
 * of the 2x picture (x, y) and the texel it takes its colour from, as the offset from its own texel
 * (d: dx + 1 | (dy + 1) << 2). Positions and offsets only: the colours come from the game's picture.
 * Found by the picture's FNV-1a hash, so another version of it (a mod) gets the rule alone. */
typedef struct { u8 x, y, d; } HandEdit;
static const HandEdit g_tabEdits[] = {
	{247,14,10}, {246,44,2}, {248,44,1}, {245,45,9}, {247,45,2}, {173,67,6}, {174,68,4}, {131,69,6}, {133,69,6}, {145,69,6},
	{147,69,6}, {159,69,6}, {161,69,6}, {171,69,6}, {136,70,4}, {138,70,4}, {150,70,4}, {152,70,4}, {164,70,4}, {166,70,4},
	{172,70,4}, {129,71,6}, {131,71,6}, {143,71,6}, {145,71,6}, {157,71,6}, {159,71,6}, {169,71,6}, {184,71,5}, {134,72,4},
	{144,72,5}, {148,72,4}, {150,72,5}, {162,72,4}, {164,72,4}, {183,72,6}, {129,73,6}, {133,73,5}, {143,73,6}, {147,73,5},
	{157,73,6}, {161,73,5}, {167,73,6}, {128,74,5}, {132,74,4}, {142,74,5}, {146,74,4}, {148,74,5}, {156,74,5}, {160,74,4},
	{162,74,4}, {127,75,6}, {139,75,6}, {141,75,6}, {155,75,6}, {165,75,6}, {183,75,6}, {130,76,4}, {132,76,4}, {144,76,4},
	{146,76,4}, {158,76,4}, {160,76,4}, {166,76,4}, {184,76,1}, {121,77,9}, {163,77,6}, {125,78,6}, {130,78,4}, {139,78,6},
	{144,78,4}, {153,78,6}, {158,78,4}, {164,78,4}, {161,79,6}, {120,80,1}, {162,80,4}, {16,81,4}, {117,81,6}, {15,82,6},
	{118,82,4}, {18,83,4}, {115,83,6}, {17,84,6}, {116,84,4}, {118,84,4}, {113,85,6}, {114,86,4}, {116,86,1}, {6,88,1},
	{97,95,1}, {98,96,4}, {4,113,4}, {8,113,2}, {5,114,5}, {6,115,4}, {13,115,9}, {7,116,5}, {12,116,5}, {8,117,4},
	{12,117,5}, {9,118,5}, {13,118,6}, {15,118,6}, {10,119,4}, {14,119,5}, {11,120,5}, {15,120,6}, {17,120,6}, {28,120,4},
	{12,121,4}, {16,121,5}, {13,122,5}, {17,122,6}, {14,123,4},
};
static const HandEdit g_frameEdits[] = {
	{180,4,4}, {197,4,6}, {57,16,5}, {58,17,4}, {180,17,4}, {197,17,6}, {59,18,5}, {54,19,5}, {60,19,4}, {55,20,6},
	{61,20,5}, {56,21,5}, {62,21,4}, {57,22,6}, {63,22,5}, {58,23,5}, {59,24,6}, {60,25,5}, {204,74,4}, {213,74,6},
	{204,77,0}, {213,77,6}, {216,94,4}, {204,95,4}, {213,95,6}, {203,96,6}, {214,96,4}, {206,97,4}, {211,97,6}, {208,99,4},
	{209,99,4}, {222,114,2}, {245,114,6}, {230,124,2}, {232,124,1}, {235,124,6}, {229,125,9}, {231,125,2}, {230,126,4}, {237,126,6},
	{222,137,4}, {245,137,2}, {221,181,9}, {222,182,4}, {245,182,6}, {26,193,4}, {230,193,4}, {237,193,1}, {236,194,5}, {232,195,4},
	{235,195,8}, {222,205,4}, {245,205,2},
};
static const struct { u32 hash; u16 w, h; const HandEdit *edits; u32 count; } g_handRedrawn[] = {
	{ 0xf1207f9bu, 128, 64, g_tabEdits, sizeof g_tabEdits / sizeof g_tabEdits[0] },
	{ 0x2e4508bbu, 128, 128, g_frameEdits, sizeof g_frameEdits / sizeof g_frameEdits[0] },
};

/* out (2w x 2h, redrawn from px) with the hand redraw's pixels, if px is one of those pictures */
static void hand_redrawn(const u32 *px, int w, int h, int clampU, int clampV, u32 *out)
{
	u32 hash = 0x811c9dc5u;
	const u8 *b = (const u8 *)px;

	for (u32 i = 0; i < sizeof g_handRedrawn / sizeof g_handRedrawn[0]; i++) {
		if (g_handRedrawn[i].w != w || g_handRedrawn[i].h != h) continue;
		if (hash == 0x811c9dc5u)
			for (u32 j = 0; j < (u32)w * h * 4; j++) hash = (hash ^ b[j]) * 0x01000193u;
		if (hash != g_handRedrawn[i].hash) continue;
		for (u32 j = 0; j < g_handRedrawn[i].count; j++) {
			const HandEdit *e = &g_handRedrawn[i].edits[j];
			int dx = (e->d & 3) - 1, dy = (e->d >> 2) - 1;
			out[(u32)e->y * (2 * w) + e->x] = px[(u32)wrap_index(e->y / 2 + dy, h, clampV) * w + wrap_index(e->x / 2 + dx, w, clampU)];
		}
		return;
	}
}

/* px (w x h) drawn again at twice the size into out (2w x 2h); work: 3 * w * h u32s */
static void redraw_2x(const u32 *px, int w, int h, int clampU, int clampV, u32 *out, u32 *work)
{
	u32 n = (u32)w * h, *exact = work, *near = work + n, *stack = work + 2 * n;

	region_sizes(px, w, h, 0, exact, stack);
	region_sizes(px, w, h, REDRAW_NEAR, near, stack);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			u32 e = px[(u32)y * w + x];
			for (int q = 0; q < 4; q++) {
				int dx = q & 1 ? 1 : -1, dy = q & 2 ? 1 : -1;
				int vy = wrap_index(y + dy, h, clampV), hx = wrap_index(x + dx, w, clampU);
				u32 v = px[(u32)vy * w + x], s = px[(u32)y * w + hx], o = e;
				/* the other two diagonal texels: across the side neighbours' far corners */
				u32 c = px[(u32)vy * w + wrap_index(x - dx, w, clampU)];
				u32 g = px[(u32)wrap_index(y - dy, h, clampV) * w + hx];
				/* exact colours first (a pattern's own shapes), then one step apart (a striped edge) */
				for (int pass = 0; pass < 2; pass++) {
					u32 tol = pass ? REDRAW_NEAR : 0, *size = pass ? near : exact;
					if (pass && (translucent(v) || translucent(s) || (translucent(e) && !stands_out(v, e)))) continue;
					if (!same(v, e, tol) && same(v, s, tol) && (same(c, e, tol) || same(g, e, tol)) &&
					    size[(u32)vy * w + x] < size[(u32)y * w + x]) {
						o = s;   /* the side neighbour's: a striped line keeps its rows */
						break;
					}
				}
				out[(u32)(2 * y + (q >> 1)) * (2 * w) + 2 * x + (q & 1)] = o;
			}
		}
	}
}

/* ---- Copies --------------------------------------------------------------------------------- */

static void drop(Copy *c, int deleteCopy)
{
	if (deleteCopy && c->copy) gl.DeleteTextures(1, &c->copy);
	c->copy = 0;
	c->texture = 0;
}

static void pictures_drop(void);
static void drop_all(int deleteCopies)
{
	pictures_drop();
	for (int i = 0; i < g_copyCount; i++) drop(&g_copies[i], deleteCopies);
	g_copyCount = 0;
}

/* Redraw: *src (*w x *h) drawn again at twice the size, twice over above 250% (to 4x, while
 * that fits cMaxSide), in a new block that replaces *src; *keep is the block to free after */
static int redrawn(u8 **src, int *w, int *h, float s, int clampU, int clampV, u8 **keep)
{
	int passes = s > 2.5f && *w * 4 <= cMaxSide && *h * 4 <= cMaxSide ? 2 : 1;

	*keep = 0;
	if (*w * 2 > cMaxSide || *h * 2 > cMaxSide) return 0;
	for (int p = 0; p < passes; p++) {
		u32 n = (u32)*w * *h;
		u8 *out = VirtualAlloc(0, n * 4 * 4 + n * 12, 0x3000, 4);   /* the 2x picture, then its work */
		if (!out) return 0;
		redraw_2x((const u32 *)*src, *w, *h, clampU, clampV, (u32 *)out, (u32 *)(out + n * 16));
		if (!p) hand_redrawn((const u32 *)*src, *w, *h, clampU, clampV, (u32 *)out);
		if (*keep) VirtualFree(*keep, 0, 0x8000);
		*keep = out;
		*src = out;
		*w *= 2;
		*h *= 2;
	}
	return 1;
}

/* Our resampled copy of texture for scale s (SMOOTH_*), or 0 */
static u32 make_copy(u8 *texture, float s, int area)
{
	int gw = 0, gh = 0, sw, sh, dw, dh, clampU, clampV;
	u8 *buf, *src, *dst, *redraw = 0;
	u32 copy = 0;

	dw = (int)(TXMP_WIDTH(texture) * s + 0.5f);
	dh = (int)(TXMP_HEIGHT(texture) * s + 0.5f);
	if (dw < 1 || dh < 1 || dw > cMaxSide || dh > cMaxSide) return 0;
	for (int i = 0; i < 32 && gl.GetError() != GL_NO_ERROR; i++) {}
	bind_unit0(TXMP_GLNAME(texture));
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &gw);
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &gh);
	if (gw < 1 || gh < 1 || gw > cMaxSide || gh > cMaxSide) return 0;

	buf = VirtualAlloc(0, (u32)gw * gh * 4 + (u32)dw * dh * 4, 0x3000, 4);
	if (!buf) return 0;
	src = buf;
	dst = buf + (u32)gw * gh * 4;
	sw = gw;
	sh = gh;
	pixel_store_default();
	gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, src);
	clampU = (TXMP_FLAGS(texture) & 0x4) != 0;
	clampV = (TXMP_FLAGS(texture) & 0x8) != 0;
	if (gl.GetError() == GL_NO_ERROR && (area != SMOOTH_REDRAW || redrawn(&src, &sw, &sh, s, clampU, clampV, &redraw)) &&
	    resample(src, sw, sh, dst, dw, dh, clampU, clampV, area != SMOOTH_LANCZOS)) {
		gl.GenTextures(1, &copy);
		bind_unit0(copy);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clampU ? GL_CLAMP_TO_EDGE : GL_REPEAT);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampV ? GL_CLAMP_TO_EDGE : GL_REPEAT);
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dw, dh, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
		if (gl.GetError() != GL_NO_ERROR) {
			gl.DeleteTextures(1, &copy);
			copy = 0;
		}
	}
	pixel_store_restore();
	if (redraw) VirtualFree(redraw, 0, 0x8000);
	VirtualFree(buf, 0, 0x8000);
	if (!copy) log_msg("hud smooth: no copy of a %dx%d texture at %d%%", gw, gh, (int)(s * 100.0f + 0.5f));
	return copy;
}

static u32 copy_for(u8 *texture, float s, int area)
{
	Copy *c = 0;

	for (int i = 0; i < g_copyCount; i++)   /* this texture's copy for this scale and filter */
		if (g_copies[i].texture == texture && g_copies[i].scale == s && g_copies[i].area == area) { c = &g_copies[i]; break; }
	if (c && c->name == TXMP_GLNAME(texture) && c->flags == TXMP_FLAGS(texture) &&
	    c->width == TXMP_WIDTH(texture) && c->height == TXMP_HEIGHT(texture))
		return c->copy;
	if (c) drop(c, 1);
	for (int i = 0; i < g_copyCount && !c; i++)   /* a dropped copy's place (an upload drops them) */
		if (!g_copies[i].texture) c = &g_copies[i];
	if (!c && g_copyCount < (int)(sizeof g_copies / sizeof g_copies[0])) c = &g_copies[g_copyCount++];
	if (!c) { c = &g_copies[g_nextEvict]; g_nextEvict = (g_nextEvict + 1) % g_copyCount; drop(c, 1); }
	c->texture = texture;
	c->name = TXMP_GLNAME(texture);
	c->flags = TXMP_FLAGS(texture);
	c->width = TXMP_WIDTH(texture);
	c->height = TXMP_HEIGHT(texture);
	c->scale = s;
	c->area = area;
	c->copy = make_copy(texture, s, area);   /* 0 is kept too, so a failure isn't retried every frame */
	return c->copy;
}

/* ---- Background pictures ------------------------------------------------------------------------ *
 *
 * A menu's background is a TXMB, a picture in tiles of 256 x 256 (each a TXMP), drawn by WM's texture
 * draw (0x469fc0), whose TXMB branch draws the tiles one by one (0x46a2dd); a level's splash picture the
 * same way through M3rDraw_BigBitmap. Redrawn as pixel art (above), painted art looks hard and blocky.
 * With Other > "Smooth scaled background pictures" the whole picture is put back together from its
 * tiles and scaled up at once with FidelityFX Super Resolution 1's EASU (edge adaptive spatial
 * upsampling: an edge-oriented Lanczos-like filter, clamped to the 2 x 2 texels around each pixel, so
 * outlines stay sharp and smooth without halos), and each tile's copy is cut from it, so tiles meet
 * without seams. Colours are premultiplied by alpha while filtered. EASU is ported from AMD's
 * FidelityFX FSR 1 (ffx_fsr1.h), Copyright (c) 2021 Advanced Micro Devices, Inc., MIT license:
 * src/LICENSE-fsr1.txt. */
#define TXMB_WIDTH(b)   (*(u16 *)((b) + 0x08))
#define TXMB_HEIGHT(b)  (*(u16 *)((b) + 0x0a))
#define TXMB_ACROSS(b)  (*(u16 *)((b) + 0x10))
#define TXMB_DOWN(b)    (*(u16 *)((b) + 0x12))
#define TXMB_TILE(b, i) (((u8 **)((b) + 0x18))[i])
#define TILE_SIDE       256
#define TILES_MAX       64

typedef struct { u8 *tile, *picture; u16 x, y; } PictureTile;
static PictureTile g_tiles[128];
static int g_tileCount, g_tileNext;
static struct { u8 *picture; float scale; int w, h; u8 *pixels; } g_pic;   /* the last picture scaled up, RGBA */

static void pictures_drop(void)
{
	if (g_pic.pixels) VirtualFree(g_pic.pixels, 0, 0x8000);
	g_pic.pixels = 0;
	g_pic.picture = 0;
	g_tileCount = g_tileNext = 0;
}

/* A tile of a picture is being drawn (WM's tile loop, the splash): remember where it belongs */
void smooth_picture_tile(u8 *picture, u8 *tile)
{
	u32 n;
	PictureTile *t = 0;

	if (!picture || !tile) return;
	for (int i = 0; i < g_tileCount; i++)
		if (g_tiles[i].tile == tile) {
			if (g_tiles[i].picture == picture) return;
			t = &g_tiles[i];
			break;
		}
	n = (u32)TXMB_ACROSS(picture) * TXMB_DOWN(picture);
	for (u32 k = 0; k < n && k < TILES_MAX; k++) {
		if (TXMB_TILE(picture, k) != tile) continue;
		if (!t) {
			if (g_tileCount < (int)(sizeof g_tiles / sizeof g_tiles[0])) t = &g_tiles[g_tileCount++];
			else { t = &g_tiles[g_tileNext]; g_tileNext = (g_tileNext + 1) % g_tileCount; }
		}
		t->tile = tile;
		t->picture = picture;
		t->x = (u16)(k % TXMB_ACROSS(picture));
		t->y = (u16)(k / TXMB_ACROSS(picture));
		return;
	}
}

/* Every tile of a picture about to be drawn (the splash) */
void smooth_picture(u8 *picture)
{
	u32 n = picture ? (u32)TXMB_ACROSS(picture) * TXMB_DOWN(picture) : 0;
	for (u32 k = 0; k < n && k < TILES_MAX; k++) smooth_picture_tile(picture, TXMB_TILE(picture, k));
}

static int floor_f(float v) { int i = (int)v; return (float)i > v ? i - 1 : i; }
static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

/* EASU's direction and length from one of the four texels around the pixel (FsrEasuSetF) */
static void easu_set(float *dx, float *dy, float *len, float w, float lA, float lB, float lC, float lD, float lE)
{
	float dc = lD - lC, cb = lC - lB, ec = lE - lC, ca = lC - lA, lenX, lenY, dX = lD - lB, dY = lE - lA;
	lenX = dc < 0 ? -dc : dc;
	if ((cb < 0 ? -cb : cb) > lenX) lenX = cb < 0 ? -cb : cb;
	lenX = 1.0f / (lenX > 1e-8f ? lenX : 1e-8f);
	*dx += dX * w;
	lenX = clamp01((dX < 0 ? -dX : dX) * lenX);
	*len += lenX * lenX * w;
	lenY = ec < 0 ? -ec : ec;
	if ((ca < 0 ? -ca : ca) > lenY) lenY = ca < 0 ? -ca : ca;
	lenY = 1.0f / (lenY > 1e-8f ? lenY : 1e-8f);
	*dy += dY * w;
	lenY = clamp01((dY < 0 ? -dY : dY) * lenY);
	*len += lenY * lenY * w;
}

/* src (sw x sh RGBA) scaled to dst (dw x dh) with EASU, clamped at the picture's edges; 0 if out of memory */
static int easu(const u8 *src, int sw, int sh, u8 *dst, int dw, int dh)
{
	static const signed char tap[12][2] = { {0,-1}, {1,-1}, {-1,0}, {0,0}, {1,0}, {2,0}, {-1,1}, {0,1}, {1,1}, {2,1}, {0,2}, {1,2} };
	enum { B, C, E, F, G, H, I, J, K, L, N, O };
	u32 n = (u32)sw * sh;
	float *pm = VirtualAlloc(0, n * 5 * sizeof(float), 0x3000, 4), *lu, sx = (float)sw / dw, sy = (float)sh / dh;

	if (!pm) return 0;
	lu = pm + n * 4;
	for (u32 i = 0; i < n; i++) {   /* premultiplied, and EASU's luma (B / 2 + R / 2 + G) */
		float a = src[i * 4 + 3] / 255.0f;
		for (int c = 0; c < 3; c++) pm[i * 4 + c] = src[i * 4 + c] / 255.0f * a;
		pm[i * 4 + 3] = a;
		lu[i] = pm[i * 4 + 2] * 0.5f + (pm[i * 4] * 0.5f + pm[i * 4 + 1]);
	}
	for (int oy = 0; oy < dh; oy++) {
		float py = (oy + 0.5f) * sy - 0.5f, ty;
		int fy = floor_f(py);
		ty = py - fy;
		for (int ox = 0; ox < dw; ox++) {
			float px = (ox + 0.5f) * sx - 0.5f, tx, l[12], dx = 0, dy = 0, len = 0, d2, stretch, l2x, l2y, lob, clp;
			float acc[4] = { 0, 0, 0, 0 }, aw = 0, mn[4], mx[4];
			const float *t[12];
			int fx = floor_f(px);
			tx = px - fx;
			for (int k = 0; k < 12; k++) {
				int x = fx + tap[k][0], y = fy + tap[k][1];
				x = x < 0 ? 0 : x >= sw ? sw - 1 : x;
				y = y < 0 ? 0 : y >= sh ? sh - 1 : y;
				t[k] = pm + ((u32)y * sw + x) * 4;
				l[k] = lu[(u32)y * sw + x];
			}
			easu_set(&dx, &dy, &len, (1 - tx) * (1 - ty), l[B], l[E], l[F], l[G], l[J]);
			easu_set(&dx, &dy, &len, tx * (1 - ty), l[C], l[F], l[G], l[H], l[K]);
			easu_set(&dx, &dy, &len, (1 - tx) * ty, l[F], l[I], l[J], l[K], l[N]);
			easu_set(&dx, &dy, &len, tx * ty, l[G], l[J], l[K], l[L], l[O]);
			d2 = dx * dx + dy * dy;
			if (d2 < 1.0f / 32768.0f) { dx = 1.0f; d2 = 1.0f; }   /* no direction: the dir stays x */
			else { float q; __asm__("fsqrt" : "=t"(q) : "0"(d2)); dx /= q; dy /= q; }
			len *= 0.5f;
			len *= len;
			{
				float ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
				stretch = (dx * dx + dy * dy) / (ax > ay ? ax : ay);
			}
			l2x = 1.0f + (stretch - 1.0f) * len;
			l2y = 1.0f - 0.5f * len;
			lob = 0.5f + ((1.0f / 4.0f - 0.04f) - 0.5f) * len;
			clp = 1.0f / lob;
			for (int k = 0; k < 12; k++) {
				float offx = tap[k][0] - tx, offy = tap[k][1] - ty, vx, vy, dd, wA, wB, w;
				vx = (offx * dx + offy * dy) * l2x;
				vy = (offx * -dy + offy * dx) * l2y;
				dd = vx * vx + vy * vy;
				if (dd > clp) dd = clp;
				wB = 2.0f / 5.0f * dd - 1.0f;
				wA = lob * dd - 1.0f;
				wB *= wB;
				wA *= wA;
				wB = 25.0f / 16.0f * wB - (25.0f / 16.0f - 1.0f);
				w = wB * wA;
				for (int c = 0; c < 4; c++) acc[c] += t[k][c] * w;
				aw += w;
			}
			for (int c = 0; c < 4; c++) {   /* no ringing: within the 2 x 2 texels around */
				float a = t[F][c], b = t[G][c], cc = t[J][c], d = t[K][c];
				mn[c] = a < b ? a : b; mn[c] = mn[c] < cc ? mn[c] : cc; mn[c] = mn[c] < d ? mn[c] : d;
				mx[c] = a > b ? a : b; mx[c] = mx[c] > cc ? mx[c] : cc; mx[c] = mx[c] > d ? mx[c] : d;
				acc[c] = aw != 0.0f ? acc[c] / aw : t[F][c];
				acc[c] = acc[c] < mn[c] ? mn[c] : acc[c] > mx[c] ? mx[c] : acc[c];
			}
			{
				u8 *o = dst + ((u32)oy * dw + ox) * 4;
				float a = acc[3];
				for (int c = 0; c < 3; c++) o[c] = to_byte(a > 0.0f ? clamp01(acc[c] / a) : 0.0f);
				o[3] = to_byte(a);
			}
		}
	}
	VirtualFree(pm, 0, 0x8000);
	return 1;
}

/* g_pic: picture scaled by s, put together from its tiles; 0 when a tile isn't uploaded yet (try again later) */
static int picture_ready(u8 *picture, float s)
{
	int w = TXMB_WIDTH(picture), h = TXMB_HEIGHT(picture), across = TXMB_ACROSS(picture), down = TXMB_DOWN(picture);
	int dw = (int)(w * s + 0.5f), dh = (int)(h * s + 0.5f), ok = 1;
	u8 *src, *tile, *out;

	if (g_pic.pixels && g_pic.picture == picture && g_pic.scale == s) return 1;
	if (w < 1 || h < 1 || across < 1 || down < 1 || across * down > TILES_MAX || dw > cMaxSide * 2 || dh > cMaxSide * 2) return 0;
	for (int k = 0; k < across * down; k++) {
		u8 *t = TXMB_TILE(picture, k);
		if (!t || !TXMP_GLNAME(t) || TXMP_DIRTY(t)) return 0;
	}
	src = VirtualAlloc(0, (u32)w * h * 4 + TILE_SIDE * TILE_SIDE * 4, 0x3000, 4);
	if (!src) return 0;
	tile = src + (u32)w * h * 4;
	for (int i = 0; i < 32 && gl.GetError() != GL_NO_ERROR; i++) {}
	pixel_store_default();
	for (int k = 0; k < across * down && ok; k++) {
		int gw = 0, gh = 0, x0 = k % across * TILE_SIDE, y0 = k / across * TILE_SIDE;
		bind_unit0(TXMP_GLNAME(TXMB_TILE(picture, k)));
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &gw);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &gh);
		if (gw < 1 || gh < 1 || gw > TILE_SIDE || gh > TILE_SIDE) { ok = 0; break; }
		gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, tile);
		if (gl.GetError() != GL_NO_ERROR) { ok = 0; break; }
		for (int y = 0; y < gh && y0 + y < h; y++)
			for (int x = 0; x < gw && x0 + x < w; x++)
				((u32 *)src)[(u32)(y0 + y) * w + x0 + x] = ((u32 *)tile)[(u32)y * gw + x];
	}
	pixel_store_restore();
	out = ok ? VirtualAlloc(0, (u32)dw * dh * 4, 0x3000, 4) : 0;
	if (out && !easu(src, w, h, out, dw, dh)) { VirtualFree(out, 0, 0x8000); out = 0; }
	VirtualFree(src, 0, 0x8000);
	if (!out) {
		if (ok) log_msg("hud smooth: picture %dx%d not scaled to %d%% (memory)", w, h, (int)(s * 100.0f + 0.5f));
		return 0;
	}
	if (g_pic.pixels) VirtualFree(g_pic.pixels, 0, 0x8000);
	g_pic.pixels = out;
	g_pic.picture = picture;
	g_pic.scale = s;
	g_pic.w = dw;
	g_pic.h = dh;
	return 1;
}

/* The copy of a picture's tile at scale s, cut from the picture scaled up whole; 0 if it can't be made now */
static u32 picture_copy_for(u8 *texture, float s)
{
	PictureTile *t = 0;
	Copy *c = 0;
	int dw = (int)(TXMP_WIDTH(texture) * s + 0.5f), dh = (int)(TXMP_HEIGHT(texture) * s + 0.5f), x0, y0, clampU, clampV;
	u8 *buf;
	u32 copy = 0;

	for (int i = 0; i < g_tileCount && !t; i++)
		if (g_tiles[i].tile == texture) t = &g_tiles[i];
	if (!t) return 0;
	for (int i = 0; i < g_copyCount; i++)
		if (g_copies[i].texture == texture && g_copies[i].scale == s && g_copies[i].area == SMOOTH_PICTURE) { c = &g_copies[i]; break; }
	if (c && c->name == TXMP_GLNAME(texture) && c->flags == TXMP_FLAGS(texture) &&
	    c->width == TXMP_WIDTH(texture) && c->height == TXMP_HEIGHT(texture))
		return c->copy;
	if (dw < 1 || dh < 1 || dw > cMaxSide || dh > cMaxSide || !picture_ready(t->picture, s)) return 0;
	buf = VirtualAlloc(0, (u32)dw * dh * 4, 0x3000, 4);
	if (!buf) return 0;
	x0 = (int)(t->x * TILE_SIDE * s + 0.5f);
	y0 = (int)(t->y * TILE_SIDE * s + 0.5f);
	for (int y = 0; y < dh; y++) {   /* (a tile's texels past the picture: its edge, as clamping gives) */
		int sy = y0 + y >= g_pic.h ? g_pic.h - 1 : y0 + y;
		for (int x = 0; x < dw; x++) {
			int sx = x0 + x >= g_pic.w ? g_pic.w - 1 : x0 + x;
			((u32 *)buf)[(u32)y * dw + x] = ((u32 *)g_pic.pixels)[(u32)sy * g_pic.w + sx];
		}
	}
	clampU = (TXMP_FLAGS(texture) & 0x4) != 0;
	clampV = (TXMP_FLAGS(texture) & 0x8) != 0;
	for (int i = 0; i < 32 && gl.GetError() != GL_NO_ERROR; i++) {}
	pixel_store_default();
	gl.GenTextures(1, &copy);
	bind_unit0(copy);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clampU ? GL_CLAMP_TO_EDGE : GL_REPEAT);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampV ? GL_CLAMP_TO_EDGE : GL_REPEAT);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dw, dh, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
	if (gl.GetError() != GL_NO_ERROR) { gl.DeleteTextures(1, &copy); copy = 0; }
	pixel_store_restore();
	VirtualFree(buf, 0, 0x8000);
	if (!copy) return 0;
	if (c) drop(c, 1);
	for (int i = 0; i < g_copyCount && !c; i++)
		if (!g_copies[i].texture) c = &g_copies[i];
	if (!c && g_copyCount < (int)(sizeof g_copies / sizeof g_copies[0])) c = &g_copies[g_copyCount++];
	if (!c) { c = &g_copies[g_nextEvict]; g_nextEvict = (g_nextEvict + 1) % g_copyCount; drop(c, 1); }
	c->texture = texture;
	c->name = TXMP_GLNAME(texture);
	c->flags = TXMP_FLAGS(texture);
	c->width = TXMP_WIDTH(texture);
	c->height = TXMP_HEIGHT(texture);
	c->scale = s;
	c->area = SMOOTH_PICTURE;
	c->copy = copy;
	return copy;
}

/* ---- Uploads ---------------------------------------------------------------------------------- */

/* Oni writes into some textures as it goes (the font's glyph cache, as text is drawn) and uploads
 * them again: deleted and made anew, which often gives the same GL name back, so a copy can't tell
 * by the name. Oni's glTexImage2D and glTexSubImage2D (its table *0x560604, +0x4b4 and +0x4cc, as
 * its loader 0x40a72a and 0x40a7c6 stores them) come here first: after the upload, the copies of
 * the texture bound (the one uploaded) are dropped and made again when next drawn. Our own uploads
 * go to opengl32 straight. The table is checked every frame, in case Oni (or Daodan) fills it again. */
#define cTableTexImage2D    0x4b4
#define cTableTexSubImage2D 0x4cc
#define GL_TEXTURE_BINDING_2D 0x8069

typedef void (WINAPI *TexImageFn)(u32, int, int, int, int, int, u32, u32, const void *);
static TexImageFn g_oniTexImage2D, g_oniTexSubImage2D;

static void forget_bound(u32 target)
{
	int bound = 0;
	if (target != GL_TEXTURE_2D || !g_copyCount) return;
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
	for (int i = 0; i < g_copyCount; i++)
		if (g_copies[i].texture && g_copies[i].name == (u32)bound) drop(&g_copies[i], 1);
}

static void WINAPI tex_image_2d(u32 target, int level, int internal, int w, int h, int border, u32 format, u32 type,
                                const void *pixels)
{
	g_oniTexImage2D(target, level, internal, w, h, border, format, type, pixels);
	forget_bound(target);
}

static void WINAPI tex_sub_image_2d(u32 target, int level, int x, int y, int w, int h, u32 format, u32 type,
                                    const void *pixels)
{
	g_oniTexSubImage2D(target, level, x, y, w, h, format, type, pixels);
	forget_bound(target);
}

static void hook_slot(u32 offset, TexImageFn *original, TexImageFn ours)
{
	TexImageFn *slot = (TexImageFn *)(GLgFunctions + offset);
	if (*slot == ours || !*slot) return;
	*original = *slot;
	*slot = ours;
}

static void hook_uploads(void)
{
	if (!GLgFunctions) return;
	hook_slot(cTableTexImage2D, &g_oniTexImage2D, tex_image_2d);
	hook_slot(cTableTexSubImage2D, &g_oniTexSubImage2D, tex_sub_image_2d);
}

/* ---- For hud_scale.c, menu_scale.c and menu_text.c -------------------------------------------- */

/* menu_text.c's uploads: bound on unit 0 as the driver binds, GL's pixel store around them */
void smooth_bind(u32 name) { if (load_gl()) bind_unit0(name); }
int  smooth_gl_ready(void) { return load_gl(); }   /* (menu_text.c binds through smooth_bind) */
void smooth_store_default(void) { pixel_store_default(); }
void smooth_store_restore(void) { pixel_store_restore(); }

/* status_icon.c: an uploaded texture's level 0 as RGBA bytes (at most max_texels); 0 if it can't */
int smooth_read_rgba(u8 *texture, u8 *rgba, int max_texels, int *w, int *h)
{
	int gw = 0, gh = 0, ok;

	if (!load_gl() || !TXMP_GLNAME(texture) || TXMP_DIRTY(texture)) return 0;
	for (int i = 0; i < 32 && gl.GetError() != GL_NO_ERROR; i++) {}
	bind_unit0(TXMP_GLNAME(texture));
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &gw);
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &gh);
	if (gw < 1 || gh < 1 || gw * gh > max_texels) return 0;
	pixel_store_default();
	gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	ok = gl.GetError() == GL_NO_ERROR;
	pixel_store_restore();
	*w = gw;
	*h = gh;
	return ok;
}

void hud_smooth_frame(void)
{
	void *context;
	int level;

	if (!load_gl()) return;
	hook_uploads();
	context = gl.GetCurrentContext();
	level = ONrLevel_GetCurrent();
	if (context != g_context) drop_all(0);   /* its names went with the old context */
	else if (level != g_level) drop_all(1);
	g_context = context;
	g_level = level;
}

u8 *hud_smooth_swap(float s, u32 *saved) { return smooth_swap(s, SMOOTH_LANCZOS, saved); }

/* The menus' (menu_scale.c): Area or Redraw, a background picture's tiles smoothed whole */
u8 *smooth_swap(float s, int area, u32 *saved)
{
	u8 *texture = M3gDrawState ? M3gDrawState[4] : 0;
	u32 copy;

	if (!texture || !gl.ok || !g_context || !TXMP_GLNAME(texture) || TXMP_DIRTY(texture)) return 0;
	copy = area != SMOOTH_LANCZOS && menu_smooth_pictures() ? picture_copy_for(texture, s) : 0;   /* a background's tile */
	if (!copy && !(copy = copy_for(texture, s, area))) return 0;
	*saved = TXMP_GLNAME(texture);
	TXMP_GLNAME(texture) = copy;
	GLgBound = cNotBound;
	return texture;
}

void hud_smooth_restore(u8 *texture, u32 saved)
{
	if (!texture) return;
	TXMP_GLNAME(texture) = saved;
	GLgBound = cNotBound;
}
