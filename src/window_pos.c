/* The game window stays where it was dragged.
 *
 * Windowed (-noswitch), Daodan (AE's binkw32.dll) makes the game window, centered on the main screen,
 * and sizes it to the resolution in DD_GLrPlatform_SetDisplayMode, when the 3D display starts (just
 * before the first menu) and at every resolution change. With windows.border on (its default) it keeps
 * the window's place: the client corner from ClientToScreen, the frame around it from
 * AdjustWindowRectEx. Off, it centers the window on the main screen. Either way it then pushes the window
 * into the main monitor's work area (SPI_GETWORKAREA) and calls SetWindowPos.
 *
 * Under Wine the window jumped back to where it was made when it was dragged while Oni loaded. The
 * window manager moves the X window, but Wine only takes the new place in when the thread looks at its
 * messages, and Oni doesn't while it loads, so ClientToScreen gave the old place. Checked with a test
 * program in a nested KWin (tmp/winpos/rig, Wine 11.12): after 4 s without messages the old place,
 * after one PeekMessage(PM_NOREMOVE) the new one. A window dragged onto another monitor was pushed back
 * onto the main one too.
 *
 * Daodan's SetWindowPos and CreateWindowExA imports come here. For the game window in windowed mode,
 * one PeekMessage(PM_NOREMOVE) first (nothing is taken from the queue), then if the window moved
 * since it was last placed, or Daodan keeps its place anyway (a caption: windows.border on), its client
 * corner stays where it is now, with the frame of the new style around it. Then the window is kept
 * inside the work area of the monitor it's on, not always the main one. Fullscreen is left alone, and so
 * is a borderless window nobody moved (Daodan centers it). Oni.exe's own SetWindowPos calls (0x407da0,
 * 0x408210) are in the functions Daodan replaces, so only Daodan's imports matter. */
#include "arklite.h"

__declspec(dllimport) void *WINAPI GetProcAddress(HANDLE, const char *);

#define M3gResolutionSwitch  (*(volatile u8 *)0x531634)   /* 0 with -noswitch: windowed */
#define ONgGameWindow        (*(void **)0x63100c)          /* ONgPlatformData.gameWindow */

#define SWP_NOMOVE    0x2
#define WS_CAPTION    0x00c00000
#define GWL_STYLE     (-16)
#define GWL_EXSTYLE   (-20)
#define PM_NOREMOVE   0
#define MONITOR_DEFAULTTONEAREST 2

typedef struct { int left, top, right, bottom; } Rect;
typedef struct { int x, y; } Point;
typedef struct { u32 size; Rect monitor, work; u32 flags; } MonitorInfo;
typedef struct { void *hwnd; u32 message, wparam; long lparam; u32 time; Point pt; u32 priv; } Msg;

typedef int   (WINAPI *SetWindowPosFn)(void *, void *, int, int, int, int, u32);
typedef void *(WINAPI *CreateWindowExAFn)(u32, const char *, const char *, u32, int, int, int, int, void *, void *, void *, void *);

static SetWindowPosFn    real_set_window_pos;
static CreateWindowExAFn real_create_window;
static struct {
	int   (WINAPI *GetWindowRect)(void *, Rect *);
	int   (WINAPI *ClientToScreen)(void *, Point *);
	long  (WINAPI *GetWindowLongA)(void *, int);
	int   (WINAPI *AdjustWindowRectEx)(Rect *, u32, int, u32);
	void *(WINAPI *MonitorFromRect)(const Rect *, u32);
	int   (WINAPI *GetMonitorInfoA)(void *, MonitorInfo *);
	int   (WINAPI *PeekMessageW)(Msg *, void *, u32, u32, u32);
} W;

static void *g_window;      /* the window Daodan made, or 0 */
static int   g_placed;      /* g_at holds where it was last made or placed */
static Point g_at;          /* that place's top left corner (the frame's) */

static void note_place(void *hwnd)
{
	Rect r;
	if (W.GetWindowRect(hwnd, &r)) g_at.x = r.left, g_at.y = r.top, g_placed = 1;
}

/* x, y moved so the cx x cy window lies in the work area of the monitor it's most on */
static void keep_on_monitor(int *x, int *y, int cx, int cy)
{
	Rect r = { *x, *y, *x + cx, *y + cy };
	MonitorInfo mi = { sizeof mi };
	if (!W.GetMonitorInfoA(W.MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi)) return;
	if (*x + cx > mi.work.right) *x = mi.work.right - cx;
	if (*y + cy > mi.work.bottom) *y = mi.work.bottom - cy;
	if (*x < mi.work.left) *x = mi.work.left;
	if (*y < mi.work.top) *y = mi.work.top;
}

static int WINAPI set_window_pos(void *hwnd, void *after, int x, int y, int cx, int cy, u32 flags)
{
	int ok;
	if (hwnd && (hwnd == g_window || hwnd == ONgGameWindow) && !M3gResolutionSwitch && !(flags & SWP_NOMOVE)) {
		Msg m;
		Rect now, frame = { 0, 0, 0, 0 };
		Point corner = { 0, 0 };
		u32 style = (u32)W.GetWindowLongA(hwnd, GWL_STYLE);

		W.PeekMessageW(&m, 0, 0, 0, PM_NOREMOVE);   /* Wine takes in where the window manager put it */
		if (W.GetWindowRect(hwnd, &now) && W.ClientToScreen(hwnd, &corner) &&
		    W.AdjustWindowRectEx(&frame, style, 0, (u32)W.GetWindowLongA(hwnd, GWL_EXSTYLE))) {
			int moved = g_placed && (now.left != g_at.x || now.top != g_at.y);
			if (moved || (style & WS_CAPTION) == WS_CAPTION) {
				int was_x = x, was_y = y;
				x = corner.x + frame.left;   /* (the frame's left and top are negative) */
				y = corner.y + frame.top;
				keep_on_monitor(&x, &y, cx, cy);
				if (x != was_x || y != was_y)
					log_msg("window: kept at %d,%d (%s; Daodan's place %d,%d)", x, y, moved ? "moved by the player" : "its place", was_x, was_y);
			}
		}
		ok = real_set_window_pos(hwnd, after, x, y, cx, cy, flags);
		note_place(hwnd);
		return ok;
	}
	return real_set_window_pos(hwnd, after, x, y, cx, cy, flags);
}

static void *WINAPI create_window(u32 ex, const char *cls, const char *name, u32 style, int x, int y, int w, int h,
                                  void *parent, void *menu, void *instance, void *param)
{
	void *hwnd = real_create_window(ex, cls, name, style, x, y, w, h, parent, menu, instance, param);
	if (hwnd && !parent && !g_window) {   /* Daodan makes one window: the game's */
		g_window = hwnd;
		note_place(hwnd);
	}
	return hwnd;
}

static int ieq(const char *a, const char *b)
{
	while (*a && to_upper(*a) == to_upper(*b)) a++, b++;
	return to_upper(*a) == to_upper(*b);
}

/* The import slot of user32's name in the module at base, or 0 */
static void **user32_import(u8 *base, const char *name)
{
	u8 *nt;
	u32 rva;
	if (!base || base[0] != 'M' || base[1] != 'Z') return 0;
	nt = base + *(u32 *)(base + 0x3c);
	if (*(u32 *)nt != 0x4550 || !(rva = *(u32 *)(nt + 0x80))) return 0;   /* PE32: the import directory */
	for (u32 *d = (u32 *)(base + rva); d[3]; d += 5) {   /* OriginalFirstThunk, .., .., Name, FirstThunk */
		u32 *names = (u32 *)(base + (d[0] ? d[0] : d[4])), *iat = (u32 *)(base + d[4]);
		if (!ieq((const char *)(base + d[3]), "user32.dll")) continue;
		for (int i = 0; names[i]; i++)
			if (!(names[i] & 0x80000000u) && ieq((const char *)(base + names[i] + 2), name)) return (void **)&iat[i];
	}
	return 0;
}

void window_pos_install(void)
{
	HANDLE user32 = GetModuleHandleA("user32.dll");
	u8 *daodan = (u8 *)GetModuleHandleA("binkw32.dll");
	void **pos_slot = user32_import(daodan, "SetWindowPos"), **create_slot = user32_import(daodan, "CreateWindowExA");
	void *hook;

	if (!user32 || !pos_slot || !create_slot) {
		log_msg("window: Daodan's window code isn't as expected: the window goes where Daodan puts it");
		return;
	}
	W.GetWindowRect = GetProcAddress(user32, "GetWindowRect");
	W.ClientToScreen = GetProcAddress(user32, "ClientToScreen");
	W.GetWindowLongA = GetProcAddress(user32, "GetWindowLongA");
	W.AdjustWindowRectEx = GetProcAddress(user32, "AdjustWindowRectEx");
	W.MonitorFromRect = GetProcAddress(user32, "MonitorFromRect");
	W.GetMonitorInfoA = GetProcAddress(user32, "GetMonitorInfoA");
	W.PeekMessageW = GetProcAddress(user32, "PeekMessageW");
	if (!W.GetWindowRect || !W.ClientToScreen || !W.GetWindowLongA || !W.AdjustWindowRectEx || !W.MonitorFromRect ||
	    !W.GetMonitorInfoA || !W.PeekMessageW) {
		log_msg("window: user32 lacks a function: the window goes where Daodan puts it");
		return;
	}
	real_set_window_pos = (SetWindowPosFn)*pos_slot;
	real_create_window = (CreateWindowExAFn)*create_slot;
	hook = (void *)set_window_pos;
	patch_write((u32)pos_slot, &hook, 4);
	hook = (void *)create_window;
	patch_write((u32)create_slot, &hook, 4);
	log_msg("window: windowed, the game window stays where it's dragged (Daodan's SetWindowPos, CreateWindowExA)");
}
