/* The Join page's Status picture of a server's map (user, 2026-11-22).
 *
 * The map is looked for on this PC: GameDataFolder\CustomLevels\<folder>\ (where a downloaded map
 * goes), else any folder of that name, or whose level.ini names the map so, anywhere under
 * GameDataFolder (only folders holding a level*_Final.dat count). Its picture is the file level.ini's
 * [level] preview names, else preview.png, .jpg, .jpeg or .bmp in that folder. Not found: the page
 * shows a question mark; found without a picture: "No preview available"; a numbered (stock) level
 * has none.
 *
 * The search and the decoding (GDI+, as screenshot.c's writing) run on a thread, one job at a time;
 * the newest request waits for it and the ones in between are dropped. The picture is fitted into
 * the asker's box keeping its shape (the Join page's MAPPIC_W x MAPPIC_ROWS * MAPPIC_ROW_H; the F1
 * screen's Call Vote page a smaller, taller one: map_preview_box), averaged down, dithered to
 * ARGB1555 (the format the GL upload converts, char_menu.c) and kept in a few results per page. The
 * list draws it a row at a time, so it scrolls with the rows: up to MAPPIC_SLICES textures of
 * MAPPIC_ROW_H texel rows each, made once (char_menu.c's pool; before a match, map_preview_prepare)
 * and filled on the main thread. */
#include "arklite.h"

void *memset(void *d, int c, unsigned n);
void *memcpy(void *d, const void *s, unsigned n);

__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) int    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
__declspec(dllimport) HANDLE WINAPI LoadLibraryA(const char *);
__declspec(dllimport) int    WINAPI MultiByteToWideChar(u32, u32, const char *, int, u16 *, int);
#define MEM_COMMIT     0x1000
#define MEM_RESERVE    0x2000
#define MEM_RELEASE    0x8000
#define PAGE_READWRITE 0x04

#define TXMP_W(t)      (*(u16 *)((t) + 0x84))
#define TXMP_TEXELS(t) (*(u8 **)((t) + 0x94))
#define TXMP_DIRTY(t)  (*(u8 *)((t) + 0xa0))   /* uploaded again when next drawn */

typedef unsigned long long u64;
#define MAX_KEEP   8        /* results kept while the Join page (or the F1 screen) is open */
#define MAX_DEPTH  6        /* GameDataFolder's subfolders searched this deep */
#define MAX_DIRS   4000     /* ...and at most this many */

typedef struct {
	char folder[64], name[48];
	int bw, bh;                /* the box it's fitted into (map_preview_box) */
	int state;                 /* MAPPIC_* */
	int w, h;                  /* the picture's size (MAPPIC_READY) */
	u16 *px;                   /* w x h ARGB1555, VirtualAlloc'd */
} Result;

static Result g_keep[MAX_KEEP];
static int g_nkeep, g_keepNext;
static Result g_job;                   /* the thread's: asked (folder, name), then answered */
static volatile int g_busy;            /* the thread runs g_job */
static volatile int g_jobDone;         /* g_job's answer is in, not taken yet */
static char g_shownFolder[64], g_shownName[48];  /* what the slices hold now */
static int g_shownBW, g_shownBH;                 /* ...fitted into this box */
static int g_shownState = -1, g_shownW, g_shownH;
static u8 *g_slice[MAPPIC_SLICES];

/* ---- On the thread -------------------------------------------------------------------------- */

static int ieq(const char *a, const char *b)
{
	unsigned n = str_len(a);
	return n == str_len(b) && str_ieq_n(a, b, n);
}

/* a map's folder: it holds a level*_Final.dat */
static int has_level(const char *dir)
{
	WIN32_FIND_DATAA fd;
	char pattern[MAX_PATH + 32];
	HANDLE h;
	fmt(pattern, "%slevel*_Final.dat", dir);
	if ((h = FindFirstFileA(pattern, &fd)) == INVALID_HANDLE_VALUE) return 0;
	FindClose(h);
	return 1;
}

/* dir (ends with '\') is the map: named folder, or its level.ini names it name */
static int is_map(const char *dir, const char *leaf, const char *folder, const char *name)
{
	char ini[MAX_PATH + 32], got[64];
	if (!has_level(dir)) return 0;
	if (folder[0] && ieq(leaf, folder)) return 1;
	if (!name[0]) return 0;
	fmt(ini, "%slevel.ini", dir);
	GetPrivateProfileStringA("level", "name", "", got, sizeof got, ini);
	return got[0] && ieq(got, name);
}

/* Under root (ends with '\'), breadth first: the map's folder into out */
static int find_map(const char *root, const char *folder, const char *name, char *out)
{
	static char queue[MAX_DIRS][MAX_PATH];
	static u8 depth[MAX_DIRS];
	int head = 0, tail = 0;

	if (!str_cpy(queue[tail], MAX_PATH, root)) return 0;
	depth[tail++] = 0;
	while (head < tail) {
		WIN32_FIND_DATAA fd;
		char pattern[MAX_PATH + 4];
		HANDLE h;
		int d = depth[head];
		const char *dir = queue[head++];
		fmt(pattern, "%s*", dir);
		if ((h = FindFirstFileA(pattern, &fd)) == INVALID_HANDLE_VALUE) continue;
		do {
			char sub[MAX_PATH + 4];
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
			if (str_len(dir) + str_len(fd.cFileName) + 2 >= MAX_PATH) continue;
			fmt(sub, "%s%s\\", dir, fd.cFileName);
			if (is_map(sub, fd.cFileName, folder, name)) {
				FindClose(h);
				return str_cpy(out, MAX_PATH, sub);
			}
			if (d + 1 < MAX_DEPTH && tail < MAX_DIRS) {
				str_cpy(queue[tail], MAX_PATH, sub);
				depth[tail++] = (u8)(d + 1);
			}
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
	return 0;
}

typedef struct { u32 version; void *debug_cb; int no_bg_thread, no_codecs; } GdiplusStartupInput;
typedef struct { u32 w, h; int stride; int format; u8 *scan0; u32 reserved; } BitmapData;
typedef struct { int x, y, w, h; } GpRect;
#define PixelFormat32bppARGB 0x26200a   /* B, G, R, A bytes */
static int (WINAPI *gdip_Startup)(u32 *, const GdiplusStartupInput *, void *);
static int (WINAPI *gdip_FromFile)(const u16 *, void **);
static int (WINAPI *gdip_Width)(void *, u32 *);
static int (WINAPI *gdip_Height)(void *, u32 *);
static int (WINAPI *gdip_Lock)(void *, const GpRect *, u32, int, BitmapData *);
static int (WINAPI *gdip_Unlock)(void *, BitmapData *);
static int (WINAPI *gdip_Dispose)(void *);

static int gdip_ready(void)
{
	static int state;   /* 0 not tried, 1 ok, 2 unavailable */
	if (!state) {
		HANDLE dll = LoadLibraryA("gdiplus.dll");
		GdiplusStartupInput in = { 1, 0, 0, 0 };
		u32 token;
		state = 2;
		if (dll) {
			gdip_Startup = GetProcAddress(dll, "GdiplusStartup");
			gdip_FromFile = GetProcAddress(dll, "GdipCreateBitmapFromFile");
			gdip_Width = GetProcAddress(dll, "GdipGetImageWidth");
			gdip_Height = GetProcAddress(dll, "GdipGetImageHeight");
			gdip_Lock = GetProcAddress(dll, "GdipBitmapLockBits");
			gdip_Unlock = GetProcAddress(dll, "GdipBitmapUnlockBits");
			gdip_Dispose = GetProcAddress(dll, "GdipDisposeImage");
			if (gdip_Startup && gdip_FromFile && gdip_Width && gdip_Height && gdip_Lock && gdip_Unlock && gdip_Dispose &&
			    gdip_Startup(&token, &in, 0) == 0)
				state = 1;
		}
	}
	return state == 1;
}

/* path's picture fitted into r's box (its shape kept), averaged down, over black, dithered to ARGB1555 */
static int decode(const char *path, Result *r)
{
	static const u8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	u16 wide[MAX_PATH + 32];
	void *img = 0;
	u32 sw = 0, sh = 0;
	BitmapData bd;
	GpRect all;
	int tw, th, ok = 0;

	if (!gdip_ready() || !MultiByteToWideChar(0 /* CP_ACP */, 0, path, -1, wide, MAX_PATH + 32)) return 0;
	if (gdip_FromFile(wide, &img) || !img) return 0;
	if (gdip_Width(img, &sw) || gdip_Height(img, &sh) || !sw || !sh || sw > 16384 || sh > 16384) goto done;
	/* fitted: as wide as the box unless that makes it too tall */
	if ((u64)sw * (u32)r->bh >= (u64)sh * (u32)r->bw) tw = r->bw, th = (int)((u64)sh * (u32)r->bw / sw);
	else th = r->bh, tw = (int)((u64)sw * (u32)r->bh / sh);
	if (tw < 1) tw = 1;
	if (th < 1) th = 1;
	all.x = all.y = 0, all.w = (int)sw, all.h = (int)sh;
	if (gdip_Lock(img, &all, 1 /* ImageLockModeRead */, PixelFormat32bppARGB, &bd)) goto done;
	if ((r->px = VirtualAlloc(0, (u32)(tw * th * 2), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))) {
		for (int y = 0; y < th; y++) {
			u32 y0 = (u32)((u64)y * sh / (u32)th), y1 = (u32)((u64)(y + 1) * sh / (u32)th);
			if (y1 <= y0) y1 = y0 + 1;
			for (int x = 0; x < tw; x++) {
				u32 x0 = (u32)((u64)x * sw / (u32)tw), x1 = (u32)((u64)(x + 1) * sw / (u32)tw), n = 0;
				u32 sum[3] = { 0, 0, 0 };
				if (x1 <= x0) x1 = x0 + 1;
				for (u32 yy = y0; yy < y1; yy++) {
					const u8 *s = bd.scan0 + (int)yy * bd.stride + x0 * 4;
					for (u32 xx = x0; xx < x1; xx++, s += 4, n++)
						for (int c = 0; c < 3; c++) sum[c] += (u32)s[c] * s[3] / 255;   /* over black */
				}
				{
					u32 d = bayer[y & 3][x & 3], v[3];
					for (int c = 0; c < 3; c++) {   /* 8 bits to 5, the dither spreading the 8 steps between */
						u32 e = (sum[c] / n) * 31 * 16 + d * 255;
						v[c] = e / (255 * 16);
						if (v[c] > 31) v[c] = 31;
					}
					r->px[y * tw + x] = (u16)(0x8000 | v[2] << 10 | v[1] << 5 | v[0]);   /* (B, G, R bytes) */
				}
			}
		}
		r->w = tw;
		r->h = th;
		ok = 1;
	}
	gdip_Unlock(img, &bd);
done:
	gdip_Dispose(img);
	return ok;
}

static u32 WINAPI job_thread(void *arg)
{
	Result *r = &g_job;
	char data[MAX_PATH], dir[MAX_PATH], pic[MAX_PATH + 64], file[64];
	static const char *const names[] = { "preview.png", "preview.jpg", "preview.jpeg", "preview.bmp" };
	(void)arg;

	r->state = MAPPIC_MISSING;
	r->px = 0;
	if (!GetFullPathNameA("GameDataFolder\\", sizeof data, data, 0)) goto out;
	fmt(dir, "%sCustomLevels\\%s\\", data, r->folder);
	if (!(r->folder[0] && str_len(dir) < MAX_PATH - 1 && has_level(dir)) && !find_map(data, r->folder, r->name, dir)) goto out;
	r->state = MAPPIC_NONE;
	fmt(pic, "%slevel.ini", dir);
	GetPrivateProfileStringA("level", "preview", "", file, sizeof file, pic);
	if (file[0] && !str_contains_i(file, "..")) {
		fmt(pic, "%s%s", dir, file);
		if (decode(pic, r)) r->state = MAPPIC_READY;
	}
	for (u32 i = 0; r->state != MAPPIC_READY && i < sizeof names / sizeof *names; i++) {
		fmt(pic, "%s%s", dir, names[i]);
		if (GetFileAttributesA(pic) != INVALID_FILE_ATTRIBUTES && decode(pic, r)) r->state = MAPPIC_READY;
	}
	log_msg("map preview: \"%s\" (%s): %s%s", r->name, r->folder[0] ? r->folder : "-",
	        r->state == MAPPIC_READY ? "picture in " : "no picture in ", dir);
out:
	if (r->state == MAPPIC_MISSING) log_msg("map preview: \"%s\" (%s) isn't on this PC", r->name, r->folder);
	__atomic_store_n(&g_jobDone, 1, __ATOMIC_SEQ_CST);
	__atomic_store_n(&g_busy, 0, __ATOMIC_SEQ_CST);
	return 0;
}

/* ---- On the main thread --------------------------------------------------------------------- */

static void job_start(const char *folder, const char *name, int bw, int bh)
{
	HANDLE t;
	str_cpy(g_job.folder, sizeof g_job.folder, folder);
	str_cpy(g_job.name, sizeof g_job.name, name);
	g_job.bw = bw;
	g_job.bh = bh;
	g_job.state = MAPPIC_LOOKING;
	g_busy = 1;
	if (!(t = CreateThread(0, 0x20000, job_thread, 0, 0, 0))) {
		g_busy = 0;
		g_job.state = MAPPIC_MISSING;
		g_jobDone = 1;
		return;
	}
	CloseHandle(t);
}

static int is_shown(const char *folder, const char *name, int bw, int bh)
{
	return ieq(folder, g_shownFolder) && ieq(name, g_shownName) && bw == g_shownBW && bh == g_shownBH;
}

static Result *kept(const char *folder, const char *name, int bw, int bh)
{
	for (int i = 0; i < g_nkeep; i++)
		if (ieq(g_keep[i].folder, folder) && ieq(g_keep[i].name, name) && g_keep[i].bw == bw && g_keep[i].bh == bh) return &g_keep[i];
	return 0;
}

/* the thread's answer into the kept results (the oldest goes) */
static void job_take(void)
{
	Result *r;
	if (!__atomic_load_n(&g_jobDone, __ATOMIC_SEQ_CST)) return;
	g_jobDone = 0;
	if (g_nkeep < MAX_KEEP) r = &g_keep[g_nkeep++];
	else {
		r = &g_keep[g_keepNext];
		g_keepNext = (g_keepNext + 1) % MAX_KEEP;
		if (r->px) VirtualFree(r->px, 0, MEM_RELEASE);
		if (is_shown(r->folder, r->name, r->bw, r->bh)) g_shownState = -1;
	}
	*r = g_job;
	g_job.px = 0;
}

/* the slices given r's picture */
static void show(const Result *r)
{
	int slices = (r->h + MAPPIC_ROW_H - 1) / MAPPIC_ROW_H;
	str_cpy(g_shownFolder, sizeof g_shownFolder, r->folder);
	str_cpy(g_shownName, sizeof g_shownName, r->name);
	g_shownBW = r->bw;
	g_shownBH = r->bh;
	g_shownState = r->state;
	if (r->state != MAPPIC_READY) return;
	if (slices > MAPPIC_SLICES) slices = MAPPIC_SLICES;
	for (int s = 0; s < slices; s++) {
		char name[32];
		if (!g_slice[s]) {   /* (made before a match by map_preview_prepare: during one they'd be unsafe) */
			fmt(name, "arklite_mappic_%d", s);
			if (!(g_slice[s] = hud_texture(MAPPIC_W, MAPPIC_ROW_H, name))) {
				g_shownState = MAPPIC_NONE;
				return;
			}
		}
	}
	for (int s = 0; s < slices; s++) {
		u16 *t = (u16 *)TXMP_TEXELS(g_slice[s]);
		int pitch = TXMP_W(g_slice[s]);
		for (int y = 0; y < MAPPIC_ROW_H; y++) {
			int sy = s * MAPPIC_ROW_H + y;
			if (sy < r->h) memcpy(t + y * pitch, r->px + sy * r->w, (u32)r->w * 2);
		}
		TXMP_DIRTY(g_slice[s]) = 1;
	}
	g_shownW = r->w;
	g_shownH = r->h;
}

int map_preview_box(const char *folder, const char *name, int bw, int bh, int *w, int *h)
{
	Result *r;

	if (bw > MAPPIC_W) bw = MAPPIC_W;
	if (bh > MAPPIC_SLICES * MAPPIC_ROW_H) bh = MAPPIC_SLICES * MAPPIC_ROW_H;
	if (bw < 1) bw = 1;
	if (bh < 1) bh = 1;
	if (!folder[0] && !name[0]) return MAPPIC_MISSING;
	if (!folder[0]) return MAPPIC_NONE;   /* a numbered level: Oni's own */
	job_take();
	if (g_shownState >= 0 && is_shown(folder, name, bw, bh)) {
		*w = g_shownW, *h = g_shownH;
		return g_shownState;
	}
	if ((r = kept(folder, name, bw, bh))) {
		show(r);
		*w = g_shownW, *h = g_shownH;
		return g_shownState;
	}
	/* the thread: this one now, or once it's done with the one before (asked every frame while shown,
	 * so only the newest is ever started) */
	if (!g_busy && !g_jobDone) job_start(folder, name, bw, bh);
	return MAPPIC_LOOKING;
}

int map_preview(const char *folder, const char *name, int *w, int *h)
{
	return map_preview_box(folder, name, MAPPIC_W, MAPPIC_ROWS * MAPPIC_ROW_H, w, h);
}

void map_preview_draw(int slice, int x, int y)
{
	int rows = g_shownH - slice * MAPPIC_ROW_H;
	if (g_shownState != MAPPIC_READY || slice < 0 || slice >= MAPPIC_SLICES || !g_slice[slice] || rows <= 0) return;
	hud_rect_shade(g_slice[slice], x, y, g_shownW, rows < MAPPIC_ROW_H ? rows : MAPPIC_ROW_H, 0xffffffffu, 0xff);
}

void map_preview_forget(void)
{
	job_take();
	for (int i = 0; i < g_nkeep; i++)
		if (g_keep[i].px) VirtualFree(g_keep[i].px, 0, MEM_RELEASE);
	g_nkeep = g_keepNext = 0;
	g_shownState = -1;
}

/* hud_textures_prepare, before rollback starts: every slice made now (a texture made during a match
 * could take the slot of one a rewind forgets, char_menu.c "Textures"), so the F1 screen's Call Vote
 * page can show a picture in a match */
void map_preview_prepare(void)
{
	for (int s = 0; s < MAPPIC_SLICES; s++) {
		char name[32];
		if (g_slice[s]) continue;
		fmt(name, "arklite_mappic_%d", s);
		g_slice[s] = hud_texture(MAPPIC_W, MAPPIC_ROW_H, name);
	}
}
