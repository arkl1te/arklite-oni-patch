/* /bug <what happened> in chat: everything that shows the moment, sent as a "bug" report (report.c):
 *   - the frame on the screen (screenshot.c, saved as <log>.bug<n>.png: what Oni drew, which a
 *     desktop capture of a fullscreen game often misses);
 *   - a note (<log>.bug<n>.txt): the player's words, the nickname, the time, the session, the tick,
 *     where the camera was and where it looked (to put a test camera there: walls missing from a
 *     view, 2026-11-19), every other player's ping and the Lag-o-meter's last 128 frames and input
 *     packets;
 *   - the session's recording so far (<log>.bug<n>.akn, net.c: playable with ARKLITE_PLAYBACK);
 *   - the log and the machine and setup dump (report.c adds them).
 * The screenshot comes with the next frame drawn and is written on a thread; the report goes when it's
 * there, or after 8 s without it. Eight a session at most.
 *
 * The moment is the chat's opening, not the send (2026-11-28, user: "by the time I finish typing the
 * bug, several seconds have passed"): Enter in a network game notes the tick, the time, the camera and
 * the Lag-o-meter, and saves the next frame to <log>.mark.png (one file, overwritten at every opening);
 * a /bug sent from that chat reports that moment and that frame, with the recording up to the send. */
#include "arklite.h"

__declspec(dllimport) u32 WINAPI GetTickCount(void);
__declspec(dllimport) int WINAPI CloseHandle(HANDLE);
__declspec(dllimport) int WINAPI CopyFileA(const char *, const char *, int);
typedef struct { u16 year, month, weekday, day, hour, minute, second, ms; } BUG_TIME;
__declspec(dllimport) void WINAPI GetLocalTime(void *);

#define ONgGameState  (*(u8 **)0x5ece7c)
#define GS_TICK(gs)   (*(u32 *)((gs) + 0x144))
#define GS_CAMERA(gs) (*(u8 **)((gs) + 0x80))   /* +0x58 position, +0x64 view (photo.c) */
#define M3gCamera     (*(u8 **)0x63112c)
#define BUG_MAX       8
#define BUG_WAIT_MS   8000

static int g_pending, g_count;
static u32 g_asked_at, g_tick;

/* bug_mark: the chat's opening (see the top) */
static int g_mark, g_mark_shot;        /* a moment noted at this chat's opening; its frame asked (1) or written (2) */
static u32 g_mark_tick;
static BUG_TIME g_mark_time;
static char g_mark_camera[160], g_mark_png[MAX_PATH], g_mark_session[40];
static char g_mark_lag[16384];
static char g_base[MAX_PATH], g_note[MAX_PATH], g_rec[MAX_PATH], g_session[40];

static void put_line(HANDLE f, const char *s)
{
	u32 w;
	WriteFile(f, s, str_len(s), &w, 0);
	WriteFile(f, "\r\n", 2, &w, 0);
}

static int round_i(float f) { return (int)(f < 0 ? f - 0.5f : f + 0.5f); }

void bug_camera_text(char *out)   /* (out: 96 bytes) */
{
	u8 *gs = ONgGameState, *cam = gs ? GS_CAMERA(gs) : 0;
	const float *p, *v;
	if (!cam) { str_cpy(out, 64, "no camera"); return; }
	p = (const float *)(cam + 0x58);
	v = (const float *)(cam + 0x64);
	fmt(out, "camera at %d %d %d, looking %d %d %d", round_i(p[0]), round_i(p[1]), round_i(p[2]),
	    round_i(v[0] * 1000), round_i(v[1] * 1000), round_i(v[2] * 1000));
	if (M3gCamera)   /* the renderer's camera: +0x38 the vertical field of view in radians (photo.c) */
		fmt(out + str_len(out), ", %d.%d degrees high", round_i(*(float *)(M3gCamera + 0x38) * 572.958f) / 10,
		    round_i(*(float *)(M3gCamera + 0x38) * 572.958f) % 10);
}

/* chat.c: the chat opens in a network game: the moment a /bug sent from it reports */
void bug_mark(void)
{
	char stem[MAX_PATH];
	u32 n;
	g_mark = 0;
	if (!ONgGameState || !net_synced() || g_pending) return;
	g_mark_tick = GS_TICK(ONgGameState);
	GetLocalTime(&g_mark_time);
	bug_camera_text(g_mark_camera);
	lagometer_note(g_mark_lag, sizeof g_mark_lag);
	str_cpy(g_mark_session, sizeof g_mark_session, net_session_id());
	str_cpy(stem, sizeof stem, log_path());
	n = str_len(stem);
	if (n > 4 && str_ieq_n(stem + n - 4, ".log", 4)) stem[n - 4] = 0;
	fmt(stem + str_len(stem), ".mark");
	fmt(g_mark_png, "%s.png", stem);
	g_mark_shot = screenshot_pending() ? 0 : 1;   /* (an F12 on its way: no frame of its own) */
	if (g_mark_shot) screenshot_request_quiet(stem);
	g_mark = 1;
}

/* chat.c: returns what the chat says */
const char *bug_report(const char *text)
{
	char line[600], name[64];
	BUG_TIME t;
	HANDLE f;
	if (g_pending) return "Still sending the last /bug: try again in a few seconds.";
	if (!str_ieq_n(g_session, net_session_id(), sizeof g_session)) {
		str_cpy(g_session, sizeof g_session, net_session_id());
		g_count = 0;
	}
	if (g_count >= BUG_MAX) return "That's enough /bug reports for this game, thank you: the next game takes more.";
	g_count++;
	str_cpy(g_base, sizeof g_base, log_path());
	{
		u32 n = str_len(g_base);
		if (n > 4 && str_ieq_n(g_base + n - 4, ".log", 4)) g_base[n - 4] = 0;
		n = str_len(g_base);
		fmt(g_base + n, ".bug%d", g_count);
	}
	fmt(g_note, "%s.txt", g_base);
	fmt(g_rec, "%s.akn", g_base);
	{   /* the chat's opening, when it was in this session: its moment (bug_mark) */
		int marked = g_mark && str_ieq_n(g_mark_session, net_session_id(), sizeof g_mark_session);
		g_tick = marked ? g_mark_tick : ONgGameState ? GS_TICK(ONgGameState) : 0;
		if (marked) t = g_mark_time;
		else GetLocalTime(&t);
		if (!marked) g_mark_shot = 0;
		g_mark = marked;
	}
	GetPrivateProfileStringA("multiplayer", "name", "", name, sizeof name, ini_path());
	f = CreateFileA(g_note, 0x40000000, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
	if (f != INVALID_HANDLE_VALUE) {
		fmt(line, "bug: %s", text && text[0] ? text : "(no words)");
		put_line(f, line);
		fmt(line, "player: %s", name[0] ? name : "(no name)");
		put_line(f, line);
		fmt(line, "time: %04u-%02u-%02u %02u:%02u:%02u", t.year, t.month, t.day, t.hour, t.minute, t.second);
		put_line(f, line);
		fmt(line, "session: %s, slot %d, tick %u%s, Arklite %s", net_session_id(), net_local_slot(), g_tick,
		    g_mark ? " (when the chat opened)" : "", ARKLITE_VERSION);
		put_line(f, line);
		if (g_mark) put_line(f, g_mark_camera);
		else {
			bug_camera_text(line);
			put_line(f, line);
		}
		net_ping_text(line, sizeof line);
		put_line(f, "ping:");
		put_line(f, line);
		{
			static char lag[16384];
			if (g_mark) put_line(f, g_mark_lag);
			else {
				lagometer_note(lag, sizeof lag);
				put_line(f, lag);
			}
		}
		CloseHandle(f);
	}
	if (!net_rec_snapshot(g_rec)) g_rec[0] = 0;
	if (!g_mark || !g_mark_shot) screenshot_request_to(g_base);   /* (else the opening's frame: bug_frame) */
	g_pending = 1;
	g_asked_at = GetTickCount();
	log_msg("bug: /bug %d: \"%s\" at tick %u: %s", g_count, text, g_tick, g_note);
	return report_on() ? "Thank you: the screen, the recording and your words go to the developer."
	                   : "Thank you: saved in the logs folder (reports are off in Arklite.ini).";
}

/* every level frame (lockstep.c): the report goes once the screenshot is written */
void bug_frame(void)
{
	char shot[MAX_PATH];
	if (!g_pending) {   /* the chat opening's frame, once written */
		if (g_mark_shot == 1 && screenshot_written(shot, sizeof shot)) g_mark_shot = shot[0] ? 2 : 0;
		return;
	}
	if (g_mark && g_mark_shot) {   /* the opening's frame, under the report's name */
		if (g_mark_shot == 1) {
			if (!screenshot_written(shot, sizeof shot)) {
				if (GetTickCount() - g_asked_at < BUG_WAIT_MS) return;
				shot[0] = 0;
			}
			g_mark_shot = shot[0] ? 2 : 0;
		}
		shot[0] = 0;
		if (g_mark_shot == 2) {
			fmt(shot, "%s.png", g_base);
			if (!CopyFileA(g_mark_png, shot, 0)) shot[0] = 0;
		}
		g_mark = g_mark_shot = 0;
	} else if (!screenshot_written(shot, sizeof shot)) {
		if (GetTickCount() - g_asked_at < BUG_WAIT_MS) return;
		shot[0] = 0;
	}
	g_pending = 0;
	report_bug(g_session, net_local_slot(), g_tick, g_note, shot, g_rec);
}
