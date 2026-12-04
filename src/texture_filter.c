/* Texture filters for custom levels: scan lines and a sweep line moving over a texture, wherever
 * the level uses it (walls, decals, furniture, its animation frames).
 *
 * Catwalk writes <level folder>\texfilters.bin: one record per filtered texture, by its TXMP
 * name. Oni's OpenGL renderer has no shaders of its own, so instead of changing how a surface is
 * drawn, every frame this file draws the texture again, on the graphics card: a GLSL pass reads a
 * copy of the texture's own pixels, puts the lines over them and writes the result into the
 * texture Oni draws with (its level 0 attached to a framebuffer object, then its mipmaps made
 * again). Oni's drawing stays as it was: lighting, fog, blending, alpha, decals, lightmaps.
 * Catwalk's views do the same (render.nim updateFilters); the shader's math and uniforms() are
 * copies of texfilter.nim's FilterGlsl and filterUniforms: keep the three the same.
 *
 * The copy of the original pixels is read back once per texture (glGetTexImage) before the first
 * pass. A texture Oni uploaded in 16 bits is made RGBA8 (the lines' soft edges would band), and Oni
 * re-uploading it (its own format again) is noticed by the format and done again. At a level's end
 * the textures of level 0, which stay loaded, get their own pixels back, so the next level (or the
 * same one again) reads them clean; the level's own are freed by Oni after.
 *
 * The clock is this PC's, running while the game's ticks do (frozen while paused), so the lines
 * move smoothly at any frame rate. Drawing only: nothing here reaches the game state.
 *
 * In memory (OniFoxed M3tTextureMap / M3tTextureMapAnimation, offsets checked against 0x40d640,
 * Oni's texture bind, and 0x40cf40, its upload):
 *   TXMP + 0x80 flags (0x20 Offscreen: never on the card), + 0x8c animation (TXAN),
 *        + 0x9c GL texture name (0 until uploaded), + 0xa0 dirty (to upload again)
 *   TXAN + 0x14 frame count, + 0x18 the frames (TXMP pointers, the first the texture itself)
 *   an instance's file index sits 4 bytes before its data: index >> 25 is the level slot (0 = level 0) */
#include "arklite.h"

__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
__declspec(dllimport) int    WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) int    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) u32    WINAPI GetFileSize(HANDLE, u32 *);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) int    WINAPI QueryPerformanceCounter(unsigned long long *);
__declspec(dllimport) int    WINAPI QueryPerformanceFrequency(unsigned long long *);
void *memset(void *, int, unsigned);

#define ONrLevel_GetCurrent     ((u16 (ONI_FC *)(void))0x5054c0)
#define ONgGameState            (*(u8 **)0x5ece7c)
#define GS_TICK                 0x144
#define TAG_TXMP                0x54584d50

#define TXMP_FLAGS(t)           (*(u32 *)((t) + 0x80))
#define TXMP_ANIM(t)            (*(u8 **)((t) + 0x8c))
#define TXMP_GL_NAME(t)         (*(u32 *)((t) + 0x9c))
#define TXMP_DIRTY(t)           (*(u8 *)((t) + 0xa0))
#define TXMP_OFFSCREEN          0x20
#define TXAN_COUNT(a)           (*(u32 *)((a) + 0x14))
#define TXAN_FRAME(a, i)        (*(u8 **)((a) + 0x18 + 4 * (i)))
#define INSTANCE_SLOT(p)        (*(u32 *)((p) - 4) >> 25)

#define TF_MAGIC   0x46545743u   /* "CWTF" */
#define TF_VERSION 1
#define TF_RECORDS 256
#define TF_TARGETS 1024

#define GL_TEXTURE_2D           0x0de1
#define GL_TEXTURE0             0x84c0
#define GL_ACTIVE_TEXTURE       0x84e0
#define GL_TEXTURE_BINDING_2D   0x8069
#define GL_CURRENT_PROGRAM      0x8b8d
#define GL_FRAMEBUFFER          0x8d40
#define GL_FRAMEBUFFER_BINDING  0x8ca6
#define GL_COLOR_ATTACHMENT0    0x8ce0
#define GL_FRAMEBUFFER_COMPLETE 0x8cd5
#define GL_TEXTURE_WIDTH        0x1000
#define GL_TEXTURE_HEIGHT       0x1001
#define GL_TEXTURE_INTERNAL_FORMAT 0x1003
#define GL_TEXTURE_MIN_FILTER   0x2801
#define GL_TEXTURE_MAG_FILTER   0x2800
#define GL_TEXTURE_WRAP_S       0x2802
#define GL_TEXTURE_WRAP_T       0x2803
#define GL_NEAREST              0x2600
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_CLAMP_TO_EDGE        0x812f
#define GL_RGBA                 0x1908
#define GL_RGBA8                0x8058
#define GL_UNSIGNED_BYTE        0x1401
#define GL_QUADS                0x0007
#define GL_VERTEX_SHADER        0x8b31
#define GL_FRAGMENT_SHADER      0x8b30
#define GL_COMPILE_STATUS       0x8b81
#define GL_LINK_STATUS          0x8b82
#define GL_ENABLE_BIT           0x00002000
#define GL_VIEWPORT_BIT         0x00000800
#define GL_COLOR_BUFFER_BIT     0x00004000
#define GL_SCISSOR_BIT          0x00080000
#define GL_CLIENT_PIXEL_STORE_BIT 0x00000001
#define GL_UNPACK_ALIGNMENT     0x0cf5
#define GL_PACK_ALIGNMENT       0x0d05
#define GL_SCISSOR_TEST         0x0c11
#define GL_BLEND                0x0be2
#define GL_ALPHA_TEST           0x0bc0
#define GL_DEPTH_TEST           0x0b71
#define GL_CULL_FACE            0x0b44
#define GL_STENCIL_TEST         0x0b90
#define GL_DITHER               0x0bd0

typedef struct {     /* as in the file (texfilter.nim writeTexFilters) */
	char  name[32];  /* the TXMP's name without the tag */
	float l_spacing, l_thickness, l_feather, l_speed;   /* texture heights; speed a second, + down */
	float l_color[3], l_opacity;                        /* opacity 0: no scan lines */
	u32   l_blend;                                      /* Normal, Add, Multiply, Screen, Overlay, Difference */
	float s_thickness, s_feather, s_speed, s_interval;  /* the sweep line; interval in seconds */
	float s_color[3], s_opacity;
	u32   s_blend;
} Record;

typedef struct {
	u8  *txmp;
	int  rec;        /* its record */
	u32  name;       /* the GL texture it was last drawn into */
	u32  src;        /* our copy of its own pixels (0: not read yet) */
	int  w, h;       /* their size */
	u8   failed;     /* logged once */
} Target;

static Record *g_recs;
static u32     g_nrecs;
static Target *g_targets;
static u32     g_ntargets;
static u32     g_level;
static char    g_dir[MAX_PATH];
static int     g_found;        /* the level's textures were looked for */
static u32     g_logged[TF_RECORDS / 32];   /* records whose first drawing was logged */

/* the clock */
static unsigned long long g_freq, g_last_qpc;
static double  g_seconds, g_last_tick_at;
static u32     g_last_tick;

/* ---- OpenGL ------------------------------------------------------------------------------ */

static struct {
	int  tried, ok;
	void *ctx;      /* the context these were made in */
	u32  prog, fbo;
	int  u_src, u_size, u_lines, u_lcolor, u_lblend, u_sweep, u_scolor, u_sblend;
	void *(WINAPI *GetCurrentContext)(void);
	void (WINAPI *BindTexture)(u32, u32);
	void (WINAPI *GenTextures)(int, u32 *);
	void (WINAPI *DeleteTextures)(int, const u32 *);
	void (WINAPI *TexImage2D)(u32, int, int, int, int, int, u32, u32, const void *);
	void (WINAPI *GetTexImage)(u32, int, u32, u32, void *);
	void (WINAPI *TexParameteri)(u32, u32, int);
	void (WINAPI *GetTexParameteriv)(u32, u32, int *);
	void (WINAPI *GetTexLevelParameteriv)(u32, int, u32, int *);
	void (WINAPI *GetIntegerv)(u32, int *);
	void (WINAPI *Viewport)(int, int, int, int);
	void (WINAPI *Disable)(u32);
	void (WINAPI *ColorMask)(u8, u8, u8, u8);
	void (WINAPI *PushAttrib)(u32);
	void (WINAPI *PopAttrib)(void);
	void (WINAPI *PushClientAttrib)(u32);
	void (WINAPI *PopClientAttrib)(void);
	void (WINAPI *PixelStorei)(u32, int);
	void (WINAPI *Begin)(u32);
	void (WINAPI *End)(void);
	void (WINAPI *Vertex2f)(float, float);
	u32  (WINAPI *CreateShader)(u32);
	void (WINAPI *ShaderSource)(u32, int, const char *const *, const int *);
	void (WINAPI *CompileShader)(u32);
	void (WINAPI *GetShaderiv)(u32, u32, int *);
	void (WINAPI *GetShaderInfoLog)(u32, int, int *, char *);
	u32  (WINAPI *CreateProgram)(void);
	void (WINAPI *AttachShader)(u32, u32);
	void (WINAPI *LinkProgram)(u32);
	void (WINAPI *GetProgramiv)(u32, u32, int *);
	void (WINAPI *GetProgramInfoLog)(u32, int, int *, char *);
	void (WINAPI *UseProgram)(u32);
	int  (WINAPI *GetUniformLocation)(u32, const char *);
	void (WINAPI *Uniform1i)(int, int);
	void (WINAPI *Uniform1f)(int, float);
	void (WINAPI *Uniform2f)(int, float, float);
	void (WINAPI *Uniform4f)(int, float, float, float, float);
	void (WINAPI *ActiveTexture)(u32);
	void (WINAPI *GenFramebuffers)(int, u32 *);
	void (WINAPI *BindFramebuffer)(u32, u32);
	void (WINAPI *FramebufferTexture2D)(u32, u32, u32, u32, int);
	u32  (WINAPI *CheckFramebufferStatus)(u32);
	void (WINAPI *GenerateMipmap)(u32);
} gl;

static const char g_vs[] =
	"#version 110\n"
	"void main() { gl_Position = vec4(gl_Vertex.xy, 0.0, 1.0); }\n";

/* texfilter.nim's FilterGlsl, as it is there */
static const char g_fs[] =
	"#version 110\n"
	"uniform sampler2D u_src;\n"
	"uniform vec2 u_size;\n"
	"uniform vec4 u_lines;\n"
	"uniform vec4 u_lcolor;\n"
	"uniform float u_lblend;\n"
	"uniform vec4 u_sweep;\n"
	"uniform vec4 u_scolor;\n"
	"uniform float u_sblend;\n"
	"float cwf_cover(float d, float h, float f) {\n"
	"	if (f <= 0.0) return d <= h ? 1.0 : 0.0;\n"
	"	return 1.0 - smoothstep(h, h + f, d);\n"
	"}\n"
	"vec3 cwf_blend(vec3 b, vec3 c, float m) {\n"
	"	if (m < 0.5) return c;\n"
	"	if (m < 1.5) return min(b + c, vec3(1.0));\n"
	"	if (m < 2.5) return b * c;\n"
	"	if (m < 3.5) return vec3(1.0) - (vec3(1.0) - b) * (vec3(1.0) - c);\n"
	"	if (m < 4.5) return mix(2.0 * b * c, vec3(1.0) - 2.0 * (vec3(1.0) - b) * (vec3(1.0) - c), step(vec3(0.5), b));\n"
	"	return abs(b - c);\n"
	"}\n"
	"vec3 cwf_filter(vec3 c, float y) {\n"
	"	if (u_lcolor.a > 0.0) {\n"
	"		float d = abs(mod(y - u_lines.x + 0.5 * u_lines.y, u_lines.y) - 0.5 * u_lines.y);\n"
	"		c = mix(c, cwf_blend(c, u_lcolor.rgb, u_lblend), cwf_cover(d, u_lines.z, u_lines.w) * u_lcolor.a);\n"
	"	}\n"
	"	if (u_scolor.a > 0.0)\n"
	"		c = mix(c, cwf_blend(c, u_scolor.rgb, u_sblend), cwf_cover(abs(y - u_sweep.x), u_sweep.z, u_sweep.w) * u_scolor.a);\n"
	"	return c;\n"
	"}\n"
	"void main() {\n"
	"	vec2 uv = gl_FragCoord.xy / u_size;\n"
	"	vec4 t = texture2D(u_src, uv);\n"
	"	gl_FragColor = vec4(cwf_filter(t.rgb, uv.y), t.a);\n"
	"}\n";

static u32 shader(u32 type, const char *src)
{
	char info[512];
	int ok = 0, n = 0;
	u32 sh = gl.CreateShader(type);

	if (!sh) return 0;
	gl.ShaderSource(sh, 1, &src, 0);
	gl.CompileShader(sh);
	gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (ok) return sh;
	info[0] = 0;
	gl.GetShaderInfoLog(sh, sizeof info, &n, info);
	info[sizeof info - 1] = 0;
	log_msg("texture filter: the %s shader didn't compile: %s", type == GL_VERTEX_SHADER ? "vertex" : "fragment", info);
	return 0;
}

/* The functions, the program and the framebuffer, once per context; 1 ready */
static int gl_ready(void)
{
	HANDLE m;
	void *(WINAPI *get)(const char *);
	void *ctx;
	u32 vs, fs;
	int ok = 0, n = 0;
	char info[512];

	if (!gl.GetCurrentContext) {
		if (gl.tried) return 0;
		gl.tried = 1;
		if (!(m = GetModuleHandleA("opengl32.dll")) || !(gl.GetCurrentContext = GetProcAddress(m, "wglGetCurrentContext"))) return 0;
	}
	if (!(ctx = gl.GetCurrentContext())) return 0;
	if (gl.ctx == ctx) return gl.ok;
	/* a new context (the first, or Oni made its window again): everything of the old one is gone */
	gl.ctx = ctx;
	gl.ok = 0;
	for (u32 i = 0; i < g_ntargets; i++) {
		g_targets[i].src = 0;
		g_targets[i].name = 0;
	}
	m = GetModuleHandleA("opengl32.dll");
	if (!(get = GetProcAddress(m, "wglGetProcAddress"))) return 0;
	gl.BindTexture = GetProcAddress(m, "glBindTexture");
	gl.GenTextures = GetProcAddress(m, "glGenTextures");
	gl.DeleteTextures = GetProcAddress(m, "glDeleteTextures");
	gl.TexImage2D = GetProcAddress(m, "glTexImage2D");
	gl.GetTexImage = GetProcAddress(m, "glGetTexImage");
	gl.TexParameteri = GetProcAddress(m, "glTexParameteri");
	gl.GetTexParameteriv = GetProcAddress(m, "glGetTexParameteriv");
	gl.GetTexLevelParameteriv = GetProcAddress(m, "glGetTexLevelParameteriv");
	gl.GetIntegerv = GetProcAddress(m, "glGetIntegerv");
	gl.Viewport = GetProcAddress(m, "glViewport");
	gl.Disable = GetProcAddress(m, "glDisable");
	gl.ColorMask = GetProcAddress(m, "glColorMask");
	gl.PushAttrib = GetProcAddress(m, "glPushAttrib");
	gl.PopAttrib = GetProcAddress(m, "glPopAttrib");
	gl.PushClientAttrib = GetProcAddress(m, "glPushClientAttrib");
	gl.PopClientAttrib = GetProcAddress(m, "glPopClientAttrib");
	gl.PixelStorei = GetProcAddress(m, "glPixelStorei");
	gl.Begin = GetProcAddress(m, "glBegin");
	gl.End = GetProcAddress(m, "glEnd");
	gl.Vertex2f = GetProcAddress(m, "glVertex2f");
	gl.CreateShader = get("glCreateShader");
	gl.ShaderSource = get("glShaderSource");
	gl.CompileShader = get("glCompileShader");
	gl.GetShaderiv = get("glGetShaderiv");
	gl.GetShaderInfoLog = get("glGetShaderInfoLog");
	gl.CreateProgram = get("glCreateProgram");
	gl.AttachShader = get("glAttachShader");
	gl.LinkProgram = get("glLinkProgram");
	gl.GetProgramiv = get("glGetProgramiv");
	gl.GetProgramInfoLog = get("glGetProgramInfoLog");
	gl.UseProgram = get("glUseProgram");
	gl.GetUniformLocation = get("glGetUniformLocation");
	gl.Uniform1i = get("glUniform1i");
	gl.Uniform1f = get("glUniform1f");
	gl.Uniform2f = get("glUniform2f");
	gl.Uniform4f = get("glUniform4f");
	gl.ActiveTexture = get("glActiveTexture");
	if (!(gl.GenFramebuffers = get("glGenFramebuffers"))) {   /* (ARB_framebuffer_object, else EXT) */
		gl.GenFramebuffers = get("glGenFramebuffersEXT");
		gl.BindFramebuffer = get("glBindFramebufferEXT");
		gl.FramebufferTexture2D = get("glFramebufferTexture2DEXT");
		gl.CheckFramebufferStatus = get("glCheckFramebufferStatusEXT");
		gl.GenerateMipmap = get("glGenerateMipmapEXT");
	} else {
		gl.BindFramebuffer = get("glBindFramebuffer");
		gl.FramebufferTexture2D = get("glFramebufferTexture2D");
		gl.CheckFramebufferStatus = get("glCheckFramebufferStatus");
		gl.GenerateMipmap = get("glGenerateMipmap");
	}
	if (!gl.BindTexture || !gl.GenTextures || !gl.DeleteTextures || !gl.TexImage2D || !gl.GetTexImage || !gl.TexParameteri ||
	    !gl.GetTexParameteriv || !gl.GetTexLevelParameteriv || !gl.GetIntegerv || !gl.Viewport || !gl.Disable || !gl.ColorMask ||
	    !gl.PushAttrib || !gl.PopAttrib || !gl.PushClientAttrib || !gl.PopClientAttrib || !gl.PixelStorei || !gl.Begin ||
	    !gl.End || !gl.Vertex2f || !gl.CreateShader || !gl.ShaderSource || !gl.CompileShader || !gl.GetShaderiv ||
	    !gl.GetShaderInfoLog || !gl.CreateProgram || !gl.AttachShader || !gl.LinkProgram || !gl.GetProgramiv ||
	    !gl.GetProgramInfoLog || !gl.UseProgram || !gl.GetUniformLocation || !gl.Uniform1i || !gl.Uniform1f || !gl.Uniform2f ||
	    !gl.Uniform4f || !gl.ActiveTexture || !gl.GenFramebuffers || !gl.BindFramebuffer || !gl.FramebufferTexture2D ||
	    !gl.CheckFramebufferStatus || !gl.GenerateMipmap) {
		log_msg("texture filter: no OpenGL shaders or framebuffer objects here: textures are drawn without their filters");
		return 0;
	}
	if (!(vs = shader(GL_VERTEX_SHADER, g_vs)) || !(fs = shader(GL_FRAGMENT_SHADER, g_fs)) || !(gl.prog = gl.CreateProgram()))
		return 0;
	gl.AttachShader(gl.prog, vs);
	gl.AttachShader(gl.prog, fs);
	gl.LinkProgram(gl.prog);
	gl.GetProgramiv(gl.prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		info[0] = 0;
		gl.GetProgramInfoLog(gl.prog, sizeof info, &n, info);
		info[sizeof info - 1] = 0;
		log_msg("texture filter: the program didn't link: %s", info);
		return 0;
	}
	gl.u_src = gl.GetUniformLocation(gl.prog, "u_src");
	gl.u_size = gl.GetUniformLocation(gl.prog, "u_size");
	gl.u_lines = gl.GetUniformLocation(gl.prog, "u_lines");
	gl.u_lcolor = gl.GetUniformLocation(gl.prog, "u_lcolor");
	gl.u_lblend = gl.GetUniformLocation(gl.prog, "u_lblend");
	gl.u_sweep = gl.GetUniformLocation(gl.prog, "u_sweep");
	gl.u_scolor = gl.GetUniformLocation(gl.prog, "u_scolor");
	gl.u_sblend = gl.GetUniformLocation(gl.prog, "u_sblend");
	gl.GenFramebuffers(1, &gl.fbo);
	if (!gl.fbo) return 0;
	gl.ok = 1;
	log_msg("texture filter: OpenGL shader and framebuffer ready");
	return 1;
}

/* ---- the shader's inputs (texfilter.nim filterUniforms) ----------------------------------- */

static double floor_d(double x)
{
	long double r;
	unsigned short cw, down;
	__asm__ volatile ("fnstcw %0" : "=m"(cw));
	down = (unsigned short)((cw & ~0x0c00) | 0x0400);   /* round toward -infinity */
	__asm__ volatile ("fldcw %0" : : "m"(down));
	__asm__ ("frndint" : "=t"(r) : "0"((long double)x));
	__asm__ volatile ("fldcw %0" : : "m"(cw));
	return (double)r;
}

static double fmod_pos(double a, double b) { return a - b * floor_d(a / b); }

typedef struct { float lines[4], lcolor[4], lblend, sweep[4], scolor[4], sblend; } Uniforms;

static void uniforms(const Record *r, double t, Uniforms *u)
{
	double v;
	memset(u, 0, sizeof *u);
	if (r->l_opacity > 0.0f) {
		double spacing = r->l_spacing > 1e-4f ? r->l_spacing : 1e-4;
		u->lines[0] = (float)fmod_pos((double)r->l_speed * t, spacing);
		u->lines[1] = (float)spacing;
		u->lines[2] = r->l_thickness * 0.5f;
		u->lines[3] = r->l_feather;
		u->lcolor[0] = r->l_color[0];
		u->lcolor[1] = r->l_color[1];
		u->lcolor[2] = r->l_color[2];
		u->lcolor[3] = r->l_opacity;
		u->lblend = (float)r->l_blend;
	}
	u->sweep[0] = -1e4f;
	u->sweep[2] = 1.0f;
	v = r->s_speed < 0.0f ? -(double)r->s_speed : (double)r->s_speed;
	if (r->s_opacity > 0.0f && v > 1e-6) {
		double reach = (double)r->s_thickness * 0.5 + (double)r->s_feather;
		double dur = (1.0 + 2.0 * reach) / v;
		double at = fmod_pos(t, dur + (r->s_interval > 0.0f ? (double)r->s_interval : 0.0));
		if (at < dur) {
			u->sweep[0] = (float)(r->s_speed > 0.0f ? -reach + v * at : 1.0 + reach - v * at);
			u->sweep[2] = r->s_thickness * 0.5f;
			u->sweep[3] = r->s_feather;
			u->scolor[0] = r->s_color[0];
			u->scolor[1] = r->s_color[1];
			u->scolor[2] = r->s_color[2];
			u->scolor[3] = r->s_opacity;
			u->sblend = (float)r->s_blend;
		}
	}
}

/* ---- the level's file and textures -------------------------------------------------------- */

static void drop(void)
{
	if (gl.ok && gl.GetCurrentContext && gl.GetCurrentContext() == gl.ctx)
		for (u32 i = 0; i < g_ntargets; i++)
			if (g_targets[i].src) gl.DeleteTextures(1, &g_targets[i].src);
	if (g_recs) VirtualFree(g_recs, 0, 0x8000 /* MEM_RELEASE */);
	if (g_targets) VirtualFree(g_targets, 0, 0x8000);
	g_recs = 0;
	g_targets = 0;
	g_nrecs = g_ntargets = 0;
	g_found = 0;
	memset(g_logged, 0, sizeof g_logged);
}

static void load(u32 level)
{
	const char *dir = custom_game_level_dir(level);
	char path[MAX_PATH];
	u32 size, got = 0, head[3];
	HANDLE f;

	drop();
	g_level = level;
	str_cpy(g_dir, sizeof g_dir, dir ? dir : "");
	if (!dir) return;
	fmt(path, "%stexfilters.bin", dir);
	f = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 1, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) return;
	size = GetFileSize(f, 0);
	if (size < sizeof head || !ReadFile(f, head, sizeof head, &got, 0) || got != sizeof head ||
	    head[0] != TF_MAGIC || head[1] != TF_VERSION || head[2] > TF_RECORDS ||
	    head[2] > (size - sizeof head) / sizeof(Record)) {
		log_msg("texture filter: %s isn't a version %d file, ignored", path, TF_VERSION);
		CloseHandle(f);
		return;
	}
	if (head[2] && (g_recs = VirtualAlloc(0, head[2] * sizeof(Record), 0x3000, 4))) {
		if (!ReadFile(f, g_recs, head[2] * sizeof(Record), &got, 0) || got != head[2] * sizeof(Record)) {
			log_msg("texture filter: can't read %s", path);
			VirtualFree(g_recs, 0, 0x8000);
			g_recs = 0;
		} else {
			g_nrecs = head[2];
			for (u32 i = 0; i < g_nrecs; i++) g_recs[i].name[31] = 0;
		}
	}
	CloseHandle(f);
	log_msg("texture filter: %d filtered texture(s) in texfilters.bin", g_nrecs);
}

static int same_name(const char *a, const char *b)
{
	u32 n = str_len(a);
	return n == str_len(b) && str_ieq_n(a, b, n);
}

static void add_target(u8 *t, int rec)
{
	if (!t || (TXMP_FLAGS(t) & TXMP_OFFSCREEN)) return;
	for (u32 i = 0; i < g_ntargets; i++)
		if (g_targets[i].txmp == t) return;
	if (g_ntargets >= TF_TARGETS) return;
	memset(&g_targets[g_ntargets], 0, sizeof(Target));
	g_targets[g_ntargets].txmp = t;
	g_targets[g_ntargets].rec = rec;
	g_ntargets++;
}

/* Every TXMP named in the file (the level's own, level 0's and the game levels' it borrows from:
 * all that are loaded), with their animation frames */
static void find_textures(void)
{
	u32 n = TMrInstance_GetTagCount(TAG_TXMP), frames = 0, named;

	g_found = 1;
	if (!g_nrecs) return;
	if (!g_targets && !(g_targets = VirtualAlloc(0, TF_TARGETS * sizeof(Target), 0x3000, 4))) return;
	for (u32 k = 0; k < n; k++) {
		u8 *p = 0, *anim;
		const char *name;
		if (TMrInstance_GetDataPtr_ByNumber(TAG_TXMP, k, (void **)&p) || !p || !(name = TMrInstance_GetInstanceName(p))) continue;
		for (u32 r = 0; r < g_nrecs; r++) {
			if (!same_name(name, g_recs[r].name)) continue;
			named = g_ntargets;
			add_target(p, (int)r);
			if (g_ntargets == named) break;
			anim = TXMP_ANIM(p);
			if (anim)
				for (u32 i = 1; i < TXAN_COUNT(anim) && i < 4096; i++) {
					u32 before = g_ntargets;
					add_target(TXAN_FRAME(anim, i), (int)r);
					frames += g_ntargets - before;
				}
			break;
		}
	}
	log_msg("texture filter: %d texture(s) to draw (%d animation frames among them)", g_ntargets, frames);
	for (u32 r = 0; r < g_nrecs; r++) {
		int seen = 0;
		for (u32 i = 0; i < g_ntargets && !seen; i++) seen = g_targets[i].rec == (int)r;
		if (!seen) log_msg("texture filter: no texture %s in the level", g_recs[r].name);
	}
}

/* ---- drawing ------------------------------------------------------------------------------ */

static int is_mipmapped(int min_filter) { return min_filter >= GL_NEAREST_MIPMAP_NEAREST && min_filter <= GL_LINEAR_MIPMAP_LINEAR; }

/* Our copy of the texture's own pixels, read back as Oni uploaded them; 0 if it can't be */
static int read_source(Target *t, int w, int h)
{
	void *pixels;

	if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
	if (!(pixels = VirtualAlloc(0, (u32)(w * h * 4), 0x3000, 4))) return 0;
	gl.PushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
	gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
	gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	gl.GenTextures(1, &t->src);
	if (t->src) {
		gl.BindTexture(GL_TEXTURE_2D, t->src);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		t->w = w;
		t->h = h;
	}
	gl.PopClientAttrib();
	VirtualFree(pixels, 0, 0x8000);
	return t->src != 0;
}

/* One texture: its own pixels with the filter at t seconds (plain: without it) into Oni's texture */
static void draw_target(Target *t, double seconds, int plain)
{
	const Record *r = &g_recs[t->rec];
	u32 name = TXMP_GL_NAME(t->txmp);
	int w = 0, h = 0, format = 0, min_filter = 0;
	Uniforms u;

	if (!name || TXMP_DIRTY(t->txmp)) return;   /* not on the card (yet, or again) */
	gl.BindTexture(GL_TEXTURE_2D, name);
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
	gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
	gl.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &min_filter);
	if (w <= 0 || h <= 0) return;
	if (!t->src) {
		if (plain) return;   /* never drawn: it has its own pixels */
		if (!read_source(t, w, h)) {
			if (!t->failed) log_msg("texture filter: can't read %s's pixels (%dx%d)", r->name, w, h);
			t->failed = 1;
			return;
		}
		gl.BindTexture(GL_TEXTURE_2D, name);
		if (!(g_logged[t->rec >> 5] & (1u << (t->rec & 31)))) {   /* (once per texture, not per frame of it) */
			g_logged[t->rec >> 5] |= 1u << (t->rec & 31);
			log_msg("texture filter: %s (%dx%d, format 0x%x%s) drawn with its filter", r->name, w, h, format,
			        is_mipmapped(min_filter) ? ", mipmaps" : "");
		}
	}
	if (format != GL_RGBA8) {   /* (first time, or Oni uploaded it again in its own format) */
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
	}
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, name, 0);
	if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		if (!t->failed) log_msg("texture filter: can't draw into %s (%dx%d, format 0x%x)", r->name, w, h, format);
		t->failed = 1;
		gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		return;
	}
	if (plain) memset(&u, 0, sizeof u);
	else uniforms(r, seconds, &u);
	gl.Viewport(0, 0, w, h);
	gl.BindTexture(GL_TEXTURE_2D, t->src);
	gl.Uniform2f(gl.u_size, (float)w, (float)h);
	gl.Uniform4f(gl.u_lines, u.lines[0], u.lines[1], u.lines[2], u.lines[3]);
	gl.Uniform4f(gl.u_lcolor, u.lcolor[0], u.lcolor[1], u.lcolor[2], u.lcolor[3]);
	gl.Uniform1f(gl.u_lblend, u.lblend);
	gl.Uniform4f(gl.u_sweep, u.sweep[0], u.sweep[1], u.sweep[2], u.sweep[3]);
	gl.Uniform4f(gl.u_scolor, u.scolor[0], u.scolor[1], u.scolor[2], u.scolor[3]);
	gl.Uniform1f(gl.u_sblend, u.sblend);
	gl.Begin(GL_QUADS);
	gl.Vertex2f(-1, -1);
	gl.Vertex2f(1, -1);
	gl.Vertex2f(1, 1);
	gl.Vertex2f(-1, 1);
	gl.End();
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	gl.BindTexture(GL_TEXTURE_2D, name);
	if (is_mipmapped(min_filter)) gl.GenerateMipmap(GL_TEXTURE_2D);
	t->name = name;
}

/* Every target (plain: only level 0's, back to their own pixels), Oni's GL state put back after */
static u32 draw_all(double seconds, int plain)
{
	int active = 0, bound = 0, prog = 0, fbo = 0;
	u32 drawn = 0;

	gl.GetIntegerv(GL_ACTIVE_TEXTURE, &active);
	gl.ActiveTexture(GL_TEXTURE0);
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
	gl.GetIntegerv(GL_CURRENT_PROGRAM, &prog);
	gl.GetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
	gl.PushAttrib(GL_ENABLE_BIT | GL_VIEWPORT_BIT | GL_COLOR_BUFFER_BIT | GL_SCISSOR_BIT);
	gl.Disable(GL_SCISSOR_TEST);
	gl.Disable(GL_BLEND);
	gl.Disable(GL_ALPHA_TEST);
	gl.Disable(GL_DEPTH_TEST);
	gl.Disable(GL_STENCIL_TEST);
	gl.Disable(GL_CULL_FACE);
	gl.Disable(GL_DITHER);
	gl.ColorMask(1, 1, 1, 1);
	gl.BindFramebuffer(GL_FRAMEBUFFER, gl.fbo);
	gl.UseProgram(gl.prog);
	gl.Uniform1i(gl.u_src, 0);
	for (u32 i = 0; i < g_ntargets; i++) {
		Target *t = &g_targets[i];
		if (plain && (INSTANCE_SLOT(t->txmp) != 0 || !t->src)) continue;
		draw_target(t, seconds, plain);
		drawn++;
	}
	gl.UseProgram((u32)prog);
	gl.BindFramebuffer(GL_FRAMEBUFFER, (u32)fbo);
	gl.PopAttrib();
	gl.BindTexture(GL_TEXTURE_2D, (u32)bound);   /* what Oni's cache (0x560614) says is bound */
	gl.ActiveTexture((u32)active);
	return drawn;
}

/* The clock: this PC's seconds, counted while the game's ticks come (stopped while paused) */
static double clock_now(void)
{
	unsigned long long q;
	double now, dt;
	u32 tick = ONgGameState ? *(u32 *)(ONgGameState + GS_TICK) : 0;

	if (!g_freq) QueryPerformanceFrequency(&g_freq);
	QueryPerformanceCounter(&q);
	if (!g_freq) return (double)tick / 60.0;
	now = (double)q / (double)g_freq;
	dt = g_last_qpc ? (double)(q - g_last_qpc) / (double)g_freq : 0.0;
	g_last_qpc = q;
	if (tick != g_last_tick) {
		g_last_tick = tick;
		g_last_tick_at = now;
	}
	if (now - g_last_tick_at < 0.1 && dt < 0.25) g_seconds += dt;
	return g_seconds;
}

static int same_dir(const char *dir)
{
	const char *a = dir ? dir : "", *b = g_dir;
	while (*a && *a == *b) a++, b++;
	return *a == *b;
}

/* The level is going away (P3rLevelEnd, before Oni frees its textures): level 0's filtered
 * textures get their own pixels back */
void texture_filter_level_end(void)
{
	if (g_ntargets && gl_ready()) {
		u32 n = draw_all(0.0, 1);
		if (n) log_msg("texture filter: %d texture(s) of level 0 have their own pixels again", n);
	}
	drop();
	g_level = 0;
	g_dir[0] = 0;
}

/* Every frame, after the update (vertex_light_frame) */
void texture_filter_frame(void)
{
	u32 level = ONgGameState ? ONrLevel_GetCurrent() : 0;
	double seconds;

	if (!level) {
		if (g_recs) drop();
		g_level = 0;
		return;
	}
	if (level != g_level || !same_dir(custom_game_level_dir(level))) load(level);
	seconds = clock_now();
	if (!g_nrecs) return;
	if (!g_found) find_textures();
	if (!g_ntargets || !gl_ready()) return;
	draw_all(seconds, 0);
}
