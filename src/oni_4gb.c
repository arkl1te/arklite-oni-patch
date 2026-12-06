/* Oni with 4 GB for network games (user design, 2026-11-30).
 *
 * Oni.exe isn't "large address aware": Windows gives it 2 GB, and loading an 8-player match could run
 * out ("Sorry, Oni has run out of memory!", the laptop, 2026-11-30). install.bat and install.sh make
 * AE\Oni-4GB.exe, Oni.exe with that one flag set (4 GB on 64-bit Windows, and under Wine: a 32-bit exe
 * with the flag got addresses up to 0xfbff0000, without it 0x7ffeffff, wine-11.12, 2026-12-06); Oni.exe
 * itself stays the original.
 *
 * From Oni.exe (2 GB), the Join page's Play or Spectate first asks, in a "Network game" popup: "The
 * game will now switch to 4GB limit", OK or Cancel. OK: this Oni starts Oni-4GB.exe with the same
 * command line and folder, the join in ARKLITE_4GB_JOIN, and closes as Alt+F4 closes it (its window
 * gets WM_CLOSE: Oni's own way out; persist.dat and Arklite.ini are written as they change, not at
 * the end). The new Oni waits for this one to be gone (ARKLITE_4GB_WAIT, in DllMain: Oni runs one copy
 * at a time), then its main menu goes into the join the Join page would have made (custom_game.c),
 * the map fetched first when it isn't here. The game socket asks the helper to introduce it, and for
 * the relay, as any join does when the host doesn't answer at once (net.c helper_frame_join): the
 * Join page's socket, which a Play hands to the game, doesn't carry over. Cancel: the Join page, as
 * it was. No popup when this Oni has 4 GB already, or there's no Oni-4GB.exe (made only from the
 * Oni.exe Arklite was made for; install.sh made none before 2026-12-06).
 *
 * The Host page's Host asks the same (user, 2026-11-30). The dialog's settings are saved first, as
 * any Host saves them; OK: the map (its CustomLevels folder, or a numbered level) and the settings go
 * in ARKLITE_4GB_HOST, and the new Oni hosts it from its main menu as the Host page would have.
 * Cancel: the Host page, as it was. Dedicate doesn't ask (server.bat and server.sh start Oni-4GB.exe
 * themselves). */
#include "arklite.h"

__declspec(dllimport) u32    WINAPI GetModuleFileNameA(void *, char *, u32);
__declspec(dllimport) u32    WINAPI GetFileAttributesA(const char *);
__declspec(dllimport) int    WINAPI CreateProcessA(const char *, char *, void *, void *, int, u32, void *, const char *, void *, void *);
__declspec(dllimport) char * WINAPI GetCommandLineA(void);
__declspec(dllimport) u32    WINAPI GetCurrentDirectoryA(u32, char *);
__declspec(dllimport) u32    WINAPI GetCurrentProcessId(void);
__declspec(dllimport) HANDLE WINAPI OpenProcess(u32, int, u32);
__declspec(dllimport) u32    WINAPI WaitForSingleObject(HANDLE, u32);
__declspec(dllimport) int    WINAPI SetEnvironmentVariableA(const char *, const char *);
__declspec(dllimport) int    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) void   WINAPI GetSystemInfo(void *);
__declspec(dllimport) void   WINAPI ExitProcess(u32);
__declspec(dllimport) u32    WINAPI GetTickCount(void);
__declspec(dllimport) int    WINAPI PostMessageA(void *, u32, u32, long);
void *memset(void *, int, unsigned);

#define ONgGameWindow   (*(void **)0x63100c)   /* ONgPlatformData.gameWindow */
#define WM_CLOSE        0x10
#define WAIT_MS         20000                  /* the new Oni waits this long at most for the old one */
#define EXE_4GB         "Oni-4GB.exe"

/* This Oni has more than 2 GB (Windows' answer, from the exe's flag) */
int oni4gb_running(void)
{
	u32 si[9] = { 0 };   /* SYSTEM_INFO: lpMaximumApplicationAddress at +12 */
	GetSystemInfo(si);
	return si[3] > 0x80000000u;
}

/* Oni-4GB.exe beside this Oni's exe: its path in out, 1 */
static int path_4gb(char *out, u32 size)
{
	u32 n = GetModuleFileNameA(0, out, size), k = n;
	if (!n || n >= size) return 0;
	while (k && out[k - 1] != '\\' && out[k - 1] != '/') k--;
	if (k + sizeof EXE_4GB > size) return 0;
	str_cpy(out + k, size - k, EXE_4GB);
	return GetFileAttributesA(out) != 0xffffffffu;
}

/* The Join page's Play (mp_menu.c): ask first? (2 GB, and Oni-4GB.exe is here) */
int oni4gb_offer(void)
{
	char p[MAX_PATH];
	return !oni4gb_running() && path_4gb(p, sizeof p);
}

/* Oni-4GB.exe started, var=value in its environment (what it's to do); this Oni closes. 1 started, 0
 * not (what: for the log) */
static int start_4gb(const char *var, const char *value, const char *what)
{
	char exe[MAX_PATH], dir[MAX_PATH], cmd[MAX_PATH * 2 + 1024], pid[16];
	const char *args = GetCommandLineA();
	u32 si[17], pi[4];
	int ok;

	if (!path_4gb(exe, sizeof exe) || !GetCurrentDirectoryA(sizeof dir, dir)) return 0;
	/* the same arguments after the program's name ("quoted" or not) */
	if (*args == '"') {
		args++;
		while (*args && *args != '"') args++;
		if (*args) args++;
	} else {
		while (*args && *args != ' ' && *args != '\t') args++;
	}
	fmt(cmd, "\"%s\"%s", exe, args);
	fmt(pid, "%u", GetCurrentProcessId());
	SetEnvironmentVariableA(var, value);   /* (the new process takes this one's environment) */
	SetEnvironmentVariableA("ARKLITE_4GB_WAIT", pid);
	memset(si, 0, sizeof si);
	si[0] = sizeof si;
	ok = CreateProcessA(exe, cmd, 0, 0, 0, 0, 0, dir, si, pi);
	SetEnvironmentVariableA(var, 0);
	SetEnvironmentVariableA("ARKLITE_4GB_WAIT", 0);
	if (!ok) {
		log_msg("4 GB: %s didn't start: %s with 2 GB", exe, what);
		return 0;
	}
	CloseHandle((HANDLE)pi[0]);
	CloseHandle((HANDLE)pi[1]);
	log_msg("4 GB: %s started (process %u) to %s; this Oni closes", exe, pi[2], what);
	if (ONgGameWindow) PostMessageA(ONgGameWindow, WM_CLOSE, 0, 0);   /* (as Alt+F4: Oni's own way out) */
	else ExitProcess(0);
	return 1;
}

/* OK in the Join page's popup: Oni-4GB.exe starts with the join; this Oni closes. 1 started, 0 not
 * (the join goes on here, with 2 GB) */
int oni4gb_switch(const char *address, int spectate, const char *folder, u32 level, const u32 *l0)
{
	char join[512], what[128];

	/* spectate|level|level0 a|level0 b|folder|address (the address last: nothing after it) */
	fmt(join, "%d|%u|%08x|%08x|%s|%s", spectate ? 1 : 0, level, l0 ? l0[0] : 0, l0 ? l0[1] : 0, folder ? folder : "", address);
	fmt(what, "join %s%s", address, spectate ? " as a spectator" : "");
	return start_4gb("ARKLITE_4GB_JOIN", join, what);
}

/* OK in the Host page's popup: Oni-4GB.exe starts to host; this Oni closes. 1 started, 0 not (this Oni
 * hosts, with 2 GB) */
int oni4gb_switch_host(const char *folder, u32 level, u32 port, u32 players, u32 minutes, int score, u32 rules, const char *name)
{
	char host[512], what[128];

	/* port|players|minutes|score|mutators|level|folder|name (the name last: a '|' in it stays; a
	 * folder's name has none) */
	fmt(host, "%u|%u|%u|%d|%x|%u|%s|%s", port, players, minutes, score, rules, level, folder ? folder : "", name);
	fmt(what, "host %s", folder && folder[0] ? folder : "a numbered level");
	return start_4gb("ARKLITE_4GB_HOST", host, what);
}

/* DllMain: started by oni4gb_switch, the old Oni goes first (Oni runs one copy at a time) */
void oni4gb_wait_parent(void)
{
	char v[16];
	u32 pid = 0, t0;
	HANDLE h;

	if (GetEnvironmentVariableA("ARKLITE_4GB_WAIT", v, sizeof v) - 1 >= sizeof v - 1) return;
	SetEnvironmentVariableA("ARKLITE_4GB_WAIT", 0);
	for (const char *c = v; *c >= '0' && *c <= '9'; c++) pid = pid * 10 + (u32)(*c - '0');
	if (!pid || !(h = OpenProcess(0x00100000 /* SYNCHRONIZE */, 0, pid))) return;   /* (gone already) */
	t0 = GetTickCount();
	u32 r = WaitForSingleObject(h, WAIT_MS);
	CloseHandle(h);
	log_msg("4 GB: Oni.exe (process %u) %s after %u ms; this Oni has %s", pid, r == 0 ? "closed" : "still runs",
	        GetTickCount() - t0, oni4gb_running() ? "4 GB" : "2 GB");
}

/* custom_game.c, at the first main menu: the join oni4gb_switch carried over (taken once). 1 if any */
int oni4gb_take_join(char *address, u32 asize, int *spectate, char *folder, u32 fsize, u32 *level, u32 *l0, int *have_l0)
{
	char v[512], *f[6];
	int n = 1;

	if (GetEnvironmentVariableA("ARKLITE_4GB_JOIN", v, sizeof v) - 1 >= sizeof v - 1) return 0;
	SetEnvironmentVariableA("ARKLITE_4GB_JOIN", 0);
	f[0] = v;
	for (char *c = v; *c && n < 6; c++)
		if (*c == '|') { *c = 0; f[n++] = c + 1; }
	if (n < 6 || !f[5][0]) {
		log_msg("4 GB: the join carried over isn't readable: the Join page instead");
		return 0;
	}
	*spectate = f[0][0] == '1';
	*level = 0;
	for (const char *c = f[1]; *c >= '0' && *c <= '9'; c++) *level = *level * 10 + (u32)(*c - '0');
	for (int k = 0; k < 2; k++) {
		u32 x = 0;
		for (const char *c = f[2 + k]; *c; c++)
			x = x << 4 | (u32)(*c >= 'a' ? *c - 'a' + 10 : *c >= 'A' ? *c - 'A' + 10 : *c - '0');
		l0[k] = x;
	}
	*have_l0 = l0[0] || l0[1];
	str_cpy(folder, fsize, f[4]);
	str_cpy(address, asize, f[5]);
	log_msg("4 GB: joining %s%s as Oni.exe asked (map %s, level %u)", address, *spectate ? " as a spectator" : "",
	        folder[0] ? folder : "-", *level);
	return 1;
}

/* A number of the carried text (decimal; '-' first: negative) */
static u32 field_dec(const char *c, int *neg)
{
	u32 x = 0;
	if (neg) *neg = *c == '-';
	if (*c == '-') c++;
	for (; *c >= '0' && *c <= '9'; c++) x = x * 10 + (u32)(*c - '0');
	return x;
}

/* custom_game.c, at the first main menu: the host oni4gb_switch_host carried over (taken once). 1 if any */
int oni4gb_take_host(char *folder, u32 fsize, u32 *level, u32 *port, u32 *players, u32 *minutes, int *score, u32 *rules,
                     char *name, u32 nsize)
{
	char v[512], *f[8];
	int n = 1, neg;

	if (GetEnvironmentVariableA("ARKLITE_4GB_HOST", v, sizeof v) - 1 >= sizeof v - 1) return 0;
	SetEnvironmentVariableA("ARKLITE_4GB_HOST", 0);
	f[0] = v;
	for (char *c = v; *c && n < 8; c++)
		if (*c == '|') { *c = 0; f[n++] = c + 1; }
	if (n < 8 || (!f[6][0] && !field_dec(f[5], 0))) {   /* (no map: neither a folder nor a level) */
		log_msg("4 GB: the host carried over isn't readable: the Host page instead");
		return 0;
	}
	*port = field_dec(f[0], 0);
	*players = field_dec(f[1], 0);
	*minutes = field_dec(f[2], 0);
	*score = (int)field_dec(f[3], &neg);
	if (neg) *score = -*score;
	*rules = 0;
	for (const char *c = f[4]; *c; c++)
		*rules = *rules << 4 | (u32)(*c >= 'a' ? *c - 'a' + 10 : *c >= 'A' ? *c - 'A' + 10 : *c - '0');
	*level = field_dec(f[5], 0);
	str_cpy(folder, fsize, f[6]);
	str_cpy(name, nsize, f[7]);
	log_msg("4 GB: hosting %s as Oni.exe asked (level %u, port %u)", folder[0] ? folder : "a numbered level", *level, *port);
	return 1;
}
