/* F12 (or the key Options > More... > Input gives it) saves a screenshot to AE\screenshots\Oni_<date>_<time>.png
 * (or .jpg or .bmp: Options > More... > Other > Screenshots, Arklite.ini [screenshots] format and quality),
 * then plays the game-saved sound (impulse autosave), anywhere a frame is drawn: in a level, in
 * the menus and on loading screens. A /bug report's shot is always a PNG.
 *
 * Alt with the key (F12 or a key bound to "screenshot") saves the level without the UI: the
 * frame's back buffer is read where Oni's 2D pass begins (its letterbox call, 0x4fbb95, photo.c's
 * hook), after the world, characters, particles and lens flares and before the cutscene bars, the
 * HUD, Arklite's text (score, chat, names, kill feed, FPS, music player), the console, subtitles,
 * portraits and the menus over a level. The crosshair and laser sight come earlier, so that one
 * frame leaves them out (photo.c asks screenshot_hides_ui). The frame on screen keeps its UI.
 * Where no level is drawn (menus, loading screens), the whole frame is saved as without Alt.
 * Alt is unbound in Oni. Its key-up after F12 doesn't open Windows' window menu (which freezes the
 * game) because F12's WM_SYSKEYDOWN still reaches DefWindowProc: menu_wheel.c only keeps F10 from it.
 *
 * Both of Oni's frame presents (gl_display_back_buffer 0x408340 and the Matrox variant 0x408360)
 * call SwapBuffers through the import at 0x529038; those two calls come here, which reads the
 * finished back buffer right before the swap.
 *
 * The key is polled on a thread every 10 ms, so a tap counts even while a loading screen draws a
 * frame only now and then; the next frame drawn is the one saved. Encoding and writing run on
 * another thread so the game doesn't hitch: GDI+ writes a PNG, and a BMP is written if GDI+ can't.
 * The sound plays from the next frame after the file is closed.
 *
 * Oni's own screenshot (Oni_GameState.c iScreenShot: screen_shot#####.bmp in the game folder,
 * shrunk by 2^gs_screen_shot_reduce) comes here too. It has two callers, both inlined:
 *   - the "screenshot" input (key_config.txt binds fkey13, a Mac key; any key can be bound), read
 *     in a game tick at 0x4f6234. The tick no longer saves anything: the F12 thread also polls the
 *     keys bound to "screenshot" (LIgBindingArray), so they work in the menus and on loading screens
 *     too and save a PNG like F12's, with the sound. A rollback's re-run ticks would also have
 *     repeated the tick's shot. F-keys (Print Screen, Scroll Lock and Pause are F13-F15 to Oni) and
 *     mouse buttons 3-4 count anywhere; other keys only where the game reads them (a level, no
 *     console, chat or photo mode), so typing takes no shots.
 *   - record_screen (a developer key: Oni draws every frame at a fixed step), at 0x4fb185 once a
 *     frame: every frame is saved as Oni_<date>_<time>_frame#####.png, without the sound. The game
 *     waits for the previous frame's file instead of skipping a frame.
 * Both keep gs_screen_shot_reduce (0x5ece98): the picture is box-averaged down by 2^n (n <= 8). */
#include "arklite.h"

void *memset(void *d, int c, unsigned n);
void *memcpy(void *d, const void *s, unsigned n);

typedef struct { u16 year, month, weekday, day, hour, minute, second, ms; } SYSTEMTIME;
typedef struct { int left, top, right, bottom; } RECT;

__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) void   WINAPI Sleep(u32);
__declspec(dllimport) u32    WINAPI GetTickCount(void);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) int    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) int    WINAPI CreateDirectoryA(const char *, void *);
__declspec(dllimport) void   WINAPI GetLocalTime(SYSTEMTIME *);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
__declspec(dllimport) HANDLE WINAPI LoadLibraryA(const char *);
__declspec(dllimport) u32    WINAPI GetCurrentProcessId(void);
__declspec(dllimport) short  WINAPI GetAsyncKeyState(int);
#define VK_MENU  0x12   /* Alt */
#define VK_LMENU 0xa4
#define VK_RMENU 0xa5
__declspec(dllimport) void * WINAPI GetForegroundWindow(void);
__declspec(dllimport) u32    WINAPI GetWindowThreadProcessId(void *, u32 *);
__declspec(dllimport) int    WINAPI GetClientRect(void *, RECT *);
__declspec(dllimport) void * WINAPI WindowFromDC(void *);
__declspec(dllimport) int    WINAPI DeleteFileA(const char *);

#define SSrImpulse_GetByName ((u8 *(ONI_FC *)(const char *))0x4801f0)
#define SSrImpulse_Play      ((void (ONI_FC *)(u8 *, const float *, u32, u32, u32))0x480440)

#define VK_F12 0x7b
#define SHOT_DIR "screenshots"

/* Oni.exe: the two `call [SwapBuffers]` (ff 15 38 90 52 00) */
#define ONcSwapBuffersImport 0x529038
static const u32 g_sites[] = { 0x40834c, 0x40838f };

/* Oni's own screenshot. Both callers inline iScreenShot as the same 53 bytes, from loading the
 * reduce amount to disposing of the file ref:
 *   mov edi,[gs_screen_shot_reduce]; push 99999; push &number; mov edx,".bmp"; mov ecx,"screen_shot";
 *   call BFrFileRef_MakeUnique; mov esi,eax; test esi,esi; je end; mov edx,edi; mov ecx,esi;
 *   call iWriteScreenToFile; mov ecx,esi; call BFrFileRef_Dispose; end:
 * The input's becomes `jmp end` (the key thread takes the key), record_screen's `call record_frame;
 * jmp end`. What follows reloads eax, ecx and edx and doesn't read esi or edi (their values differ on
 * the path that skips the block). */
#define ONcShotBlockLen    0x35
#define ONcShotInputSite   0x4f6234   /* ONiGameState_ProcessInput: buttonWentDown & screenshot */
#define ONcShotRecordSite  0x4fb185   /* ONrGameState_Update: if (local.recordScreen) */
#define ONgScreenShotReduce (*(volatile int *)0x5ece98)   /* gs_screen_shot_reduce */
#define SHOT_REDUCE_MAX    8          /* 1/256: the box sum stays in 32 bits */

/* The local input's bindings (BFW_LocalInput.c): 100 of { input, action }, input 0 when unused */
typedef struct { u32 input; const void *action; } LItBinding;
#define LIgBindingArray    ((volatile LItBinding *)0x55fa20)
#define LIcMaxBindings     100
#define LIgScreenShotAction ((const void *)0x52e028)   /* the "screenshot" action's description */
#define LIgVKTranslation   ((const u8 *)0x5293b8)      /* a VK_ code's Oni key code, 0 for none */
#define LIgMode            (*(volatile int *)0x55fd44)   /* LIrMode_Get 0x403f60 returns it */
#define LIcMode_Game       1
#define LIcKeyCode_F1      0x81
#define LIcKeyCode_F15     0x8f       /* F13-F15 are also printscreen, scrolllock and pause */
#define LIcMouseCode_Button4 4        /* mousebutton1-4 are inputs 1-4 */
#define BOUND_KEYS_MAX     8
static int g_game_keys;           /* the tick's own shot is off: the key thread reads the screenshot keys */

typedef int (WINAPI *SwapBuffersFn)(void *);

/* opengl32 */
#define GL_UNSIGNED_BYTE   0x1401
#define GL_RGB             0x1907
#define GL_BACK            0x0405
#define GL_READ_BUFFER     0x0c02
#define GL_PACK_ALIGNMENT  0x0d05
#define GL_PACK_ROW_LENGTH 0x0d02
#define GL_PACK_SKIP_ROWS  0x0d03
#define GL_PACK_SKIP_PIXELS 0x0d04
static void (WINAPI *gl_ReadPixels)(int, int, int, int, u32, u32, void *);
static void (WINAPI *gl_ReadBuffer)(u32);
static void (WINAPI *gl_PixelStorei)(u32, int);
static void (WINAPI *gl_GetIntegerv)(u32, int *);
static u32  (WINAPI *gl_GetError)(void);
static void *(WINAPI *wgl_GetCurrentDC)(void);

static volatile int g_request;   /* F12 went down: save the next frame */
static volatile int g_request_reduce;   /* ...shrunk by 2^this (the screenshot key's: gs_screen_shot_reduce) */
static volatile int g_request_key;      /* ...for the screenshot key (the log says so) */
static volatile int g_request_clean;    /* ...without the UI (Alt held) */
static int g_clean, g_clean_reduce, g_clean_key;   /* this frame is a clean shot's: read before its 2D pass */
static volatile int g_record;    /* record_screen: save the next frame drawn as the recording's next */
static volatile int g_busy;      /* a shot is being written (one at a time) */
static volatile int g_done;      /* written: play the sound */
static char g_to[MAX_PATH];      /* screenshot_request_to: the next shot's name (without .png), "" for the usual */
static char g_to_written[MAX_PATH];   /* that shot, written (screenshot_written) */
static volatile int g_to_quiet;  /* screenshot_request_quiet: that shot plays no sound and logs nothing */
static volatile int g_to_ready;
static int g_gl_state;           /* 0 not looked up, 1 ok, 2 missing */

/* record_screen's recording: frames since it began (0: none going), the files' common start */
static u32 g_rec_frames;
static char g_rec_stem[MAX_PATH];
static volatile u32 g_rec_saved, g_rec_failed;

/* camera: bug_camera_text at capture; record: a recording's frame, saved as path (no extension) */
typedef struct { u8 *pixels; int w, h, stride, reduce, key, record, clean, format, quality; char camera[96], path[MAX_PATH]; } Shot;
static Shot g_shot;

static int focused(void)
{
	u32 pid = 0;
	void *w = GetForegroundWindow();
	if (w) GetWindowThreadProcessId(w, &pid);
	return pid == GetCurrentProcessId();
}

/* The keys bound to "screenshot", as VK_ codes; anywhere[i]: it counts in the menus and while
 * typing too (an F-key, mouse button 3 or 4) */
static int bound_keys(u8 *vk, u8 *anywhere)
{
	static const u8 mouse_vk[] = { 0, 0x01, 0x02, 0x04, 0x05 };   /* VK_LBUTTON, RBUTTON, MBUTTON, XBUTTON1 */
	int n = 0;
	for (int i = 0; i < LIcMaxBindings; i++) {
		u32 input = LIgBindingArray[i].input;
		if (!input || LIgBindingArray[i].action != LIgScreenShotAction) continue;
		if (input <= LIcMouseCode_Button4) {
			if (n < BOUND_KEYS_MAX) { vk[n] = mouse_vk[input]; anywhere[n++] = input >= 3; }
			continue;
		}
		for (int v = 1; v < 256; v++)   /* every VK_ code Oni reads as that key */
			if (LIgVKTranslation[v] == input && n < BOUND_KEYS_MAX) {
				vk[n] = (u8)v;
				anywhere[n++] = input >= LIcKeyCode_F1 && input <= LIcKeyCode_F15;
			}
	}
	return n;
}

/* Oni key code key is an F-key bound to "screenshot", so it takes shots in the menus too
 * (menu_wheel.c keeps it from a list's type-ahead, as F12) */
int screenshot_key(u32 key)
{
	if (!g_game_keys || key < LIcKeyCode_F1 || key > LIcKeyCode_F15) return 0;
	for (int i = 0; i < LIcMaxBindings; i++)
		if (LIgBindingArray[i].input == key && LIgBindingArray[i].action == LIgScreenShotAction) return 1;
	return 0;
}

static void request(int reduce, int key, int clean)
{
	g_request_reduce = reduce;
	g_request_key = key;
	g_request_clean = clean;
	g_request = 1;
}

static int is_alt(u32 vk) { return vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU; }

static u32 WINAPI key_thread(void *unused)
{
	u8 vk[BOUND_KEYS_MAX], anywhere[BOUND_KEYS_MAX], was[256];
	int n = 0, was_f12 = 0;
	memset(was, 0, sizeof was);
	for (u32 polls = 0;; polls++) {
		int fg = focused(), f12, game, shot = 0, alt;
		if (polls % 25 == 0 && g_game_keys) n = bound_keys(vk, anywhere);   /* `bind` in the console: within 250 ms */
		f12 = fg && !options_capturing() && ak_vk(AK_SCREENSHOT) && (GetAsyncKeyState((int)ak_vk(AK_SCREENSHOT)) & 0x8000) != 0;
		alt = fg && (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
		/* where Oni itself reads the keys (and chat.c doesn't take them) */
		game = LIgMode == LIcMode_Game && !chat_blocking() && !photo_active();
		for (int i = 0; i < n; i++) {
			int down = fg && !options_capturing() && (GetAsyncKeyState(vk[i]) & 0x8000) != 0;
			if (down && !was[vk[i]] && (anywhere[i] || game)) shot = 1 + (alt && !is_alt(vk[i]));
			was[vk[i]] = (u8)down;
		}
		if (f12 && !was_f12) request(0, 0, alt && !is_alt(ak_vk(AK_SCREENSHOT)));   /* (F12 bound to "screenshot" too: one shot, F12's) */
		else if (shot) request(ONgScreenShotReduce, 1, shot == 2);
		was_f12 = f12;
		Sleep(10);
	}
	return 0;
}

/* ---- Writing ------------------------------------------------------------------------------ */

typedef struct { u32 version; void *debug_cb; int no_bg_thread, no_codecs; } GdiplusStartupInput;
typedef struct { u32 d1; u16 d2, d3; u8 d4[8]; } GUID;
static const GUID g_png_clsid = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
static const GUID g_jpeg_clsid = { 0x557cf401, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
static const GUID g_quality_guid = { 0x1d5be4b5, 0xfa4a, 0x452d, { 0x9c, 0xdd, 0x5d, 0xb3, 0x51, 0x05, 0xe7, 0xeb } };   /* EncoderQuality */
typedef struct { GUID guid; u32 count, type; void *value; } EncoderParameter;   /* type 4: ULONG */
typedef struct { u32 count; EncoderParameter p[1]; } EncoderParameters;
#define PixelFormat24bppRGB 0x21808   /* B, G, R bytes */

static int (WINAPI *gdip_Startup)(u32 *, const GdiplusStartupInput *, void *);
static int (WINAPI *gdip_CreateBitmapFromScan0)(int, int, int, int, u8 *, void **);
static int (WINAPI *gdip_SaveImageToFile)(void *, const u16 *, const GUID *, const void *);
static int (WINAPI *gdip_DisposeImage)(void *);

static int gdiplus_ready(void)
{
	static int state;   /* 0 not tried, 1 ok, 2 unavailable */
	if (!state) {
		HANDLE dll = LoadLibraryA("gdiplus.dll");
		GdiplusStartupInput in = { 1, 0, 0, 0 };
		u32 token;
		state = 2;
		if (dll) {
			gdip_Startup = GetProcAddress(dll, "GdiplusStartup");
			gdip_CreateBitmapFromScan0 = GetProcAddress(dll, "GdipCreateBitmapFromScan0");
			gdip_SaveImageToFile = GetProcAddress(dll, "GdipSaveImageToFile");
			gdip_DisposeImage = GetProcAddress(dll, "GdipDisposeImage");
			if (gdip_Startup && gdip_CreateBitmapFromScan0 && gdip_SaveImageToFile && gdip_DisposeImage &&
			    gdip_Startup(&token, &in, 0) == 0)
				state = 1;
		}
		if (state != 1) log_msg("screenshot: GDI+ unavailable, saving .bmp");
	}
	return state == 1;
}

/* A PNG, or a JPEG at quality 1..10 (GDI+'s 10..100) */
static int save_gdip(const Shot *s, const char *path, int jpeg, int quality)
{
	u16 wide[MAX_PATH];
	void *bitmap = 0;
	int status;
	u32 i = 0, q = (u32)(quality < 1 ? 1 : quality > 10 ? 10 : quality) * 10;
	EncoderParameters params = { 1, { { g_quality_guid, 1, 4, &q } } };
	for (; path[i] && i < MAX_PATH - 1; i++) wide[i] = (u8)path[i];   /* our own ASCII name */
	wide[i] = 0;
	if (gdip_CreateBitmapFromScan0(s->w, s->h, s->stride, PixelFormat24bppRGB, s->pixels, &bitmap) || !bitmap)
		return 0;
	status = gdip_SaveImageToFile(bitmap, wide, jpeg ? &g_jpeg_clsid : &g_png_clsid, jpeg ? &params : 0);
	gdip_DisposeImage(bitmap);
	if (status) log_msg("screenshot: GDI+ %s save failed (status %d)", jpeg ? "JPEG" : "PNG", status);
	return status == 0;
}

/* ---- Format (Options > More... > Other > Screenshots; Arklite.ini [screenshots] format, quality) ----- */

static int g_format = SHOT_PNG, g_quality = 9, g_formatLoaded;
static const char *const g_formatNames[] = { "jpeg", "png", "bmp" };
static const char *const g_formatExt[] = { ".jpg", ".png", ".bmp" };

static void format_load(void)
{
	char v[16];
	if (g_formatLoaded) return;
	g_formatLoaded = 1;
	GetPrivateProfileStringA("screenshots", "format", "png", v, sizeof v, ini_path());
	for (int i = 0; i < 3; i++) if (str_ieq_n(v, g_formatNames[i], sizeof v)) g_format = i;
	if (str_ieq_n(v, "jpg", sizeof v)) g_format = SHOT_JPEG;
	g_quality = (int)GetPrivateProfileIntA("screenshots", "quality", 9, ini_path());
	if (g_quality < 1 || g_quality > 10) g_quality = 9;
}

void screenshot_format_get(int *format, int *quality)
{
	format_load();
	*format = g_format;
	*quality = g_quality;
}

void screenshot_format_set(int format, int quality, int save)
{
	char v[16];
	format_load();
	g_format = format >= SHOT_JPEG && format <= SHOT_BMP ? format : SHOT_PNG;
	g_quality = quality < 1 ? 1 : quality > 10 ? 10 : quality;
	if (!save) return;
	WritePrivateProfileStringA("screenshots", "format", g_formatNames[g_format], ini_path());
	fmt(v, "%d", g_quality);
	WritePrivateProfileStringA("screenshots", "quality", v, ini_path());
}

static void put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static int save_bmp(const Shot *s, const char *path)
{
	u8 head[54];
	u32 size = (u32)(s->stride * s->h), written;
	HANDLE f;
	int ok;
	memset(head, 0, sizeof head);
	head[0] = 'B'; head[1] = 'M';
	put32(head + 2, 54 + size);
	put32(head + 10, 54);
	put32(head + 14, 40);
	put32(head + 18, (u32)s->w);
	put32(head + 22, (u32)-s->h);   /* top-down, like the rows in s->pixels */
	head[26] = 1; head[28] = 24;
	put32(head + 34, size);
	f = CreateFileA(path, 0x40000000 /* GENERIC_WRITE */, 0, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) return 0;
	ok = WriteFile(f, head, sizeof head, &written, 0) && WriteFile(f, s->pixels, size, &written, 0) && written == size;
	CloseHandle(f);
	return ok;
}

/* AE\screenshots\Oni_2026-11-08_14-03-27.png, then _2, _3... for more in the same second */
static void shot_name(char *path, const char *ext)
{
	SYSTEMTIME t;
	char stem[MAX_PATH];
	GetLocalTime(&t);
	fmt(stem, SHOT_DIR "\\Oni_%04d-%02d-%02d_%02d-%02d-%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
	fmt(path, "%s%s", stem, ext);
	for (int n = 2; GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && n < 100; n++)
		fmt(path, "%s_%d%s", stem, n, ext);
}

/* gs_screen_shot_reduce, as iWriteScreenToFile's IMrImage_Scale (box): each 2^n x 2^n block
 * averaged, a w % 2^n strip on the right and h % 2^n at the bottom left out. In place: a block's
 * pixel is written where none still to be read lies. */
static void shot_reduce(Shot *s)
{
	int n = s->reduce, f, nw, nh, ns;
	u32 area;
	while (n > 0 && ((s->w >> n) < 1 || (s->h >> n) < 1)) n--;
	if (n <= 0) return;
	f = 1 << n;
	nw = s->w >> n;
	nh = s->h >> n;
	ns = (nw * 3 + 3) & ~3;
	area = (u32)(f * f);
	for (int y = 0; y < nh; y++) {
		u8 *out = s->pixels + y * ns;
		for (int x = 0; x < nw; x++) {
			u32 sum[3] = { 0, 0, 0 };
			for (int j = 0; j < f; j++) {
				const u8 *p = s->pixels + (y * f + j) * s->stride + x * f * 3;
				for (int i = 0; i < f; i++, p += 3) { sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2]; }
			}
			for (int c = 0; c < 3; c++) out[x * 3 + c] = (u8)((sum[c] + area / 2) / area);
		}
	}
	s->w = nw;
	s->h = nh;
	s->stride = ns;
}

static u32 WINAPI write_thread(void *unused)
{
	Shot *s = &g_shot;
	char path[MAX_PATH], full[MAX_PATH];
	int ok, w0 = s->w, h0 = s->h;

	/* GL rows come bottom-up as R, G, B; both files want top-down B, G, R */
	for (int y = 0; y < s->h / 2; y++) {
		u8 *a = s->pixels + y * s->stride, *b = s->pixels + (s->h - 1 - y) * s->stride;
		for (int i = 0; i < s->stride; i++) { u8 t = a[i]; a[i] = b[i]; b[i] = t; }
	}
	for (int y = 0; y < s->h; y++) {
		u8 *p = s->pixels + y * s->stride;
		for (int x = 0; x < s->w; x++, p += 3) { u8 t = p[0]; p[0] = p[2]; p[2] = t; }
	}
	shot_reduce(s);

	CreateDirectoryA(SHOT_DIR, 0);
	if (s->record) {   /* a recording's frame: no sound, a line in the log only if it fails */
		fmt(path, "%s%s", s->path, g_formatExt[s->format]);
		ok = s->format == SHOT_BMP ? save_bmp(s, path) : gdiplus_ready() && save_gdip(s, path, s->format == SHOT_JPEG, s->quality);
		if (!ok && s->format != SHOT_BMP) {
			DeleteFileA(path);
			fmt(path, "%s.bmp", s->path);
			ok = save_bmp(s, path);
		}
		if (ok) g_rec_saved++;
		else if (g_rec_failed++ < 3) log_msg("screenshot: couldn't write %s", path);
		VirtualFree(s->pixels, 0, 0x8000 /* MEM_RELEASE */);
		s->pixels = 0;
		g_busy = 0;
		return 0;
	}
	char to[MAX_PATH];
	int quiet = g_to_quiet;   /* (bug.c's chat-opening frame: no sound, no log line) */
	str_cpy(to, sizeof to, g_to);
	g_to[0] = 0;
	g_to_quiet = 0;
	int format = to[0] ? SHOT_PNG : s->format;   /* (a /bug report's shot: always a PNG) */
	if (to[0]) fmt(path, "%s.png", to);
	else shot_name(path, g_formatExt[format]);
	if (format == SHOT_BMP) ok = save_bmp(s, path);
	else if (gdiplus_ready()) {
		ok = save_gdip(s, path, format == SHOT_JPEG, s->quality);
		if (!ok) DeleteFileA(path);
	} else ok = 0;
	if (!ok && format != SHOT_BMP) {
		if (to[0]) fmt(path, "%s.bmp", to);
		else shot_name(path, ".bmp");
		ok = save_bmp(s, path);
	}
	if (!GetFullPathNameA(path, sizeof full, full, 0)) str_cpy(full, sizeof full, path);
	if (quiet && ok) ;
	else if (ok && s->w != w0) log_msg("screenshot: %dx%d (%dx%d, gs_screen_shot_reduce %d)%s saved to %s%s (%s)", s->w, s->h,
	                              w0, h0, s->reduce, s->clean ? " without the UI" : "", full, s->key ? " by the screenshot key" : "", s->camera);
	else if (ok) log_msg("screenshot: %dx%d%s saved to %s%s (%s)", s->w, s->h, s->clean ? " without the UI" : "", full,
	                     s->key ? " by the screenshot key" : "", s->camera);
	else log_msg("screenshot: couldn't write %s", full);

	VirtualFree(s->pixels, 0, 0x8000 /* MEM_RELEASE */);
	s->pixels = 0;
	if (ok && !quiet) g_done = 1;
	if (to[0]) {   /* screenshot_request_to's: its file, for screenshot_written */
		str_cpy(g_to_written, sizeof g_to_written, ok ? path : "");
		g_to_ready = 1;
	}
	g_busy = 0;
	return 0;
}

/* ---- Capture ------------------------------------------------------------------------------ */

static int gl_ready(void)
{
	if (!g_gl_state) {
		HANDLE gl = GetModuleHandleA("opengl32.dll");
		g_gl_state = 2;
		if (gl) {
			gl_ReadPixels = GetProcAddress(gl, "glReadPixels");
			gl_ReadBuffer = GetProcAddress(gl, "glReadBuffer");
			gl_PixelStorei = GetProcAddress(gl, "glPixelStorei");
			gl_GetIntegerv = GetProcAddress(gl, "glGetIntegerv");
			gl_GetError = GetProcAddress(gl, "glGetError");
			wgl_GetCurrentDC = GetProcAddress(gl, "wglGetCurrentDC");   /* (a clean shot's, mid-frame; may be missing) */
			if (gl_ReadPixels && gl_ReadBuffer && gl_PixelStorei && gl_GetIntegerv && gl_GetError) g_gl_state = 1;
		}
		if (g_gl_state != 1) log_msg("screenshot: opengl32 functions missing, F12 does nothing");
	}
	return g_gl_state == 1;
}

/* reduce: 2^n smaller; key: the screenshot key's; record: path is the recording's next frame;
 * clean: read before the 2D pass (the log says so) */
static void capture(void *dc, int reduce, int key, int record, int clean)
{
	static const u32 pack[] = { GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS };
	int saved[4], read_buffer = GL_BACK, w, h, stride;
	RECT r;
	void *win = WindowFromDC(dc);
	u8 *pixels;

	if (!win || !GetClientRect(win, &r)) { log_msg("screenshot: no window for the frame"); return; }
	w = r.right - r.left;
	h = r.bottom - r.top;
	if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return;
	stride = (w * 3 + 3) & ~3;
	pixels = VirtualAlloc(0, (u32)(stride * h), 0x3000 /* MEM_COMMIT | MEM_RESERVE */, 4 /* PAGE_READWRITE */);
	if (!pixels) { log_msg("screenshot: out of memory for %dx%d", w, h); return; }

	while (gl_GetError()) {}   /* someone else's error mustn't look like ours */
	for (int i = 0; i < 4; i++) gl_GetIntegerv(pack[i], &saved[i]);
	gl_GetIntegerv(GL_READ_BUFFER, &read_buffer);
	gl_PixelStorei(GL_PACK_ALIGNMENT, 4);
	gl_PixelStorei(GL_PACK_ROW_LENGTH, 0);
	gl_PixelStorei(GL_PACK_SKIP_ROWS, 0);
	gl_PixelStorei(GL_PACK_SKIP_PIXELS, 0);
	gl_ReadBuffer(GL_BACK);
	gl_ReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels);
	u32 err = gl_GetError();
	gl_ReadBuffer((u32)read_buffer);
	for (int i = 0; i < 4; i++) gl_PixelStorei(pack[i], saved[i]);
	if (err) {
		log_msg("screenshot: glReadPixels failed (0x%x)", err);
		VirtualFree(pixels, 0, 0x8000);
		return;
	}

	g_shot.pixels = pixels;
	bug_camera_text(g_shot.camera);   /* (where a shot was taken from, to compare with the level's geometry) */
	g_shot.w = w;
	g_shot.h = h;
	g_shot.stride = stride;
	g_shot.reduce = reduce < 0 ? 0 : reduce > SHOT_REDUCE_MAX ? SHOT_REDUCE_MAX : reduce;
	g_shot.key = key;
	g_shot.record = record;
	g_shot.clean = clean;
	format_load();
	g_shot.format = g_format;
	g_shot.quality = g_quality;
	g_busy = 1;
	if (!CreateThread(0, 0, write_thread, 0, 0, 0)) {
		log_msg("screenshot: couldn't start the writer");
		VirtualFree(pixels, 0, 0x8000);
		g_shot.pixels = 0;
		g_busy = 0;
	}
}

/* A recording's frames and a shot asked for during one mustn't be skipped: wait for the file
 * before (10 s at most, should GDI+ ever hang) */
static int writer_idle(void)
{
	for (u32 start = GetTickCount(); g_busy; Sleep(1))
		if (GetTickCount() - start > 10000) { log_msg("screenshot: the writer takes over 10 s, a frame skipped"); return 0; }
	return 1;
}

/* record_screen turned on: the frames' names, Oni_<date>_<time>_frame00001.png on */
static void record_begin(void)
{
	SYSTEMTIME t;
	char base[MAX_PATH], probe[MAX_PATH], full[MAX_PATH];
	GetLocalTime(&t);
	fmt(base, SHOT_DIR "\\Oni_%04d-%02d-%02d_%02d-%02d-%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
	str_cpy(g_rec_stem, sizeof g_rec_stem, base);
	format_load();
	for (int n = 2; n < 100; n++) {   /* another recording begun in the same second */
		int free = 1;
		for (int f = 0; f < 3 && free; f++) {
			fmt(probe, "%s_frame00001%s", g_rec_stem, g_formatExt[f]);
			free = GetFileAttributesA(probe) == INVALID_FILE_ATTRIBUTES;
		}
		if (free) break;
		fmt(g_rec_stem, "%s_%d", base, n);
	}
	g_rec_saved = g_rec_failed = 0;
	fmt(probe, "%s_frame#####%s", g_rec_stem, g_formatExt[g_format]);
	if (!GetFullPathNameA(probe, sizeof full, full, 0)) str_cpy(full, sizeof full, probe);
	log_msg("screenshot: record_screen on: every frame to %s (gs_screen_shot_reduce %d)", full, ONgScreenShotReduce);
}

static void record_end(void)
{
	writer_idle();   /* the last frame counted */
	log_msg("screenshot: record_screen off: %u frames saved%s", g_rec_saved, g_rec_failed ? ", some couldn't be written" : "");
	g_rec_frames = 0;
}

/* ONrGameState_Update, once a frame while local.recordScreen is on: the frame drawn next */
static void record_frame(void) { g_record = 1; }

/* Both presents come through swap_buffers (flare_depth.c counts frames there) */
static int g_hooked;
int  screenshot_hooked(void) { return g_hooked; }

/* Stands in for SwapBuffers at both present calls: same stdcall signature */
static int WINAPI swap_buffers(void *dc)
{
	flare_depth_present();
	test_build_present(dc);   /* a test build's label: in every frame shown, so in screenshots too */
	version_label_present(dc);   /* "Arklite v0.7.0" in the menus (version_label.c) */
	if (g_done) {   /* the game-saved sound, as chat's mp_sound plays it */
		static int warned;
		u8 *sound = SSrImpulse_GetByName("autosave");
		g_done = 0;
		if (sound) SSrImpulse_Play(sound, 0, 0, 0, 0);
		else if (!warned++) log_msg("screenshot: impulse autosave not found, no sound");
	}
	/* a clean shot's frame drew no level (a menu, a loading screen): this whole frame, as F12's */
	int record = g_record;
	if (g_clean) {
		g_clean = 0;
		if (gl_ready() && (!record || writer_idle()) && !g_busy) capture(dc, g_clean_reduce, g_clean_key, 0, 0);
	}
	/* photo mode's key hints and grid were drawn before F12 came: the next frame, which leaves
	 * them out (photo.c sees screenshot_pending). A clean shot reads the next frame before them. */
	int take = 0, overlay = photo_overlay_take();
	if (g_request && (!overlay || g_request_clean)) {
		g_request = 0;
		take = 1;
	}
	if (take && g_request_clean) {   /* the next frame, read at screenshot_clean_point */
		g_clean = 1;
		g_clean_reduce = g_request_reduce;
		g_clean_key = g_request_key;
		take = 0;
	}
	if (take && gl_ready() && (!record || writer_idle()) && !g_busy)   /* (one at a time: F12 during a write does nothing) */
		capture(dc, g_request_reduce, g_request_key, 0, 0);
	if (record) {
		g_record = 0;
		if (!g_rec_frames) record_begin();
		g_rec_frames++;
		if (gl_ready() && writer_idle()) {
			fmt(g_shot.path, "%s_frame%05u", g_rec_stem, g_rec_frames);
			capture(dc, ONgScreenShotReduce, 0, 1, 0);
		}
	} else if (g_rec_frames) record_end();
	{
		int r = (*(SwapBuffersFn *)ONcSwapBuffersImport)(dc);
		bench_present();
		return r;
	}
}

/* photo.c's Screenshot button, and whether a frame is about to be saved (it leaves its hints and
 * grid out) */
void screenshot_request(void) { request(0, 0, 0); }

/* photo.c: the crosshair and laser sight are left out of this frame (a clean shot's) */
int screenshot_hides_ui(void) { return g_clean; }

/* photo.c's letterbox hook, where the game display's 2D pass begins: a clean shot's frame is read
 * here, without the bars and everything drawn after them */
void screenshot_clean_point(void)
{
	void *dc;
	if (!g_clean) return;
	if (!gl_ready() || !wgl_GetCurrentDC || !(dc = wgl_GetCurrentDC())) return;   /* (read at the swap instead) */
	g_clean = 0;
	if (g_record) writer_idle();
	if (!g_busy) capture(dc, g_clean_reduce, g_clean_key, 0, 1);
}

/* the next frame drawn, saved as stem.png (stem.bmp without GDI+) */
void screenshot_request_to(const char *stem)
{
	str_cpy(g_to, sizeof g_to, stem);
	g_to_ready = 0;
	g_to_quiet = 0;
	request(0, 0, 0);
}

/* ...without the sound and the log line (bug.c: the frame at every chat opening) */
void screenshot_request_quiet(const char *stem)
{
	screenshot_request_to(stem);
	g_to_quiet = 1;
}

/* that shot is written: 1 once, with its path in out ("" if it couldn't be written) */
int screenshot_written(char *out, u32 size)
{
	if (!g_to_ready) return 0;
	g_to_ready = 0;
	str_cpy(out, size, g_to_written);
	return 1;
}
int  screenshot_pending(void) { return g_request; }

/* The inlined iScreenShot at site (ONcShotBlockLen bytes), its three calls' targets included */
static int shot_block_matches(u32 site)
{
	u8 b[ONcShotBlockLen] = {
		0x8b, 0x3d, 0x98, 0xce, 0x5e, 0x00,   /* mov edi,[gs_screen_shot_reduce] */
		0x68, 0x9f, 0x86, 0x01, 0x00,         /* push 99999 */
		0x68, 0xa0, 0xce, 0x5e, 0x00,         /* push &number */
		0xba, 0x8c, 0x3d, 0x55, 0x00,         /* mov edx,".bmp" */
		0xb9, 0x80, 0x3d, 0x55, 0x00,         /* mov ecx,"screen_shot" */
		0xe8, 0, 0, 0, 0,                     /* +0x1a call BFrFileRef_MakeUnique */
		0x8b, 0xf0, 0x85, 0xf6, 0x74, 0x10, 0x8b, 0xd7, 0x8b, 0xce,
		0xe8, 0, 0, 0, 0,                     /* +0x29 call iWriteScreenToFile */
		0x8b, 0xce,
		0xe8, 0, 0, 0, 0,                     /* +0x30 call BFrFileRef_Dispose */
	};
	static const struct { u32 at, target; } calls[] = { { 0x1a, 0x401870 }, { 0x29, 0x4f6930 }, { 0x30, 0x401ef0 } };
	for (u32 i = 0; i < sizeof calls / sizeof calls[0]; i++) {
		u32 rel = calls[i].target - (site + calls[i].at + 5);
		memcpy(b + calls[i].at + 1, &rel, 4);
	}
	return code_matches(site, b, sizeof b);
}

void screenshot_install(void)
{
	static const u8 expected[6] = { 0xff, 0x15, 0x38, 0x90, 0x52, 0x00 };
	for (u32 i = 0; i < sizeof g_sites / sizeof g_sites[0]; i++)
		if (!code_matches(g_sites[i], expected, sizeof expected)) {
			log_msg("screenshot: SwapBuffers call at 0x%x isn't the expected one, F12 off", g_sites[i]);
			return;
		}
	for (u32 i = 0; i < sizeof g_sites / sizeof g_sites[0]; i++) {
		u8 call[6] = { 0xe8, 0, 0, 0, 0, 0x90 };
		u32 rel = (u32)swap_buffers - (g_sites[i] + 5);
		memcpy(call + 1, &rel, 4);
		patch_write(g_sites[i], call, sizeof call);
	}
	g_hooked = 1;

	/* Oni's own screenshot: the input's block skipped (the key thread takes the key), record_screen's
	 * a call to record_frame */
	int input_ok = shot_block_matches(ONcShotInputSite), record_ok = shot_block_matches(ONcShotRecordSite);
	if (input_ok) {
		static const u8 skip[2] = { 0xeb, ONcShotBlockLen - 2 };
		patch_write(ONcShotInputSite, skip, sizeof skip);
		g_game_keys = 1;
	} else log_msg("screenshot: Oni's screenshot input at 0x%x isn't the expected code, left as it is", ONcShotInputSite);
	if (record_ok) {
		u8 call[7] = { 0xe8, 0, 0, 0, 0, 0xeb, ONcShotBlockLen - 7 };
		u32 rel = (u32)record_frame - (ONcShotRecordSite + 5);
		memcpy(call + 1, &rel, 4);
		patch_write(ONcShotRecordSite, call, sizeof call);
	} else log_msg("screenshot: Oni's record_screen at 0x%x isn't the expected code, left as it is", ONcShotRecordSite);

	if (!CreateThread(0, 0, key_thread, 0, 0, 0)) {
		log_msg("screenshot: couldn't start the F12 watcher");
		g_game_keys = 0;   /* (nothing reads the screenshot key now) */
		return;
	}
	log_msg("screenshot: patched (F12%s%s)", input_ok ? ", the screenshot key" : "", record_ok ? ", record_screen" : "");
}
