/* The F1 screen in multiplayer games (single player's is untouched): two sections, Multiplayer and Codex,
 * whose tabs stand under Close on the right (user, 2026-12-01).
 *
 * F1 opens Oni's pause screen (dialog 0x46, "Pause Screen", 640x480; 0x5018c0 runs it from the
 * main loop when gs+0x138 is set). In a multiplayer game it runs live (live_menu.c) and net.c
 * sets that flag itself, since the F1 action bit is kept out of the shared input. Its proc
 * (0x501990, pushed at 0x501932) is wrapped here:
 *   - msg 0x3d (init): after the stock init (Objective page, radio 101..105 checked by 0x468bb0,
 *     prev/next 106/107 and the sub area 111 with its outline 120 shown), Arklite's windows are added
 *     (see the sections below), every one right after Objective in the child list (a window after a
 *     frame is drawn under its dark fill). Multiplayer is the section shown first, on its Scoreboard.
 *   - msg 0x17 (command): the sections' and the pages' tabs, the controls of each page, Yes / No, the
 *     Mute boxes; the stock proc gets the rest (its tabs, Previous / Next, Close).
 *   - msg 0x36 (owner draw, p2 = WMtDrawItem {draw context, window, id u16, ..., rect +0x10, data
 *     +0x1c}, coordinates from the window's top left): the main area 110 (175,30 310x260) and the sub
 *     area 111 (310x60) as each page has them; a list box's rows come the same way, by its id.
 *   - msg 0x2b (paint, every frame): the stock paint (0x502ef0) colors tabs 101..105, white for the
 *     stock page and the one under the mouse (0x46b530), orange otherwise (blinking for a page with
 *     news); after it Arklite colors its own tabs the same way and shows or hides every window by
 *     section, page and vote.
 * The stock page state is the dialog's data, 0x5ed0f8 (+0 the page, 1..5; +0x10 the objectives).
 *
 * Sections (tabs 150, 151 under Close, its size, TAB_STEP apart):
 *   - Multiplayer: its pages' tabs on the left where the stock ones are, Scoreboard (140), Call Vote
 *     (141), Admin (142; disabled, gray, on a joiner's PC) and Server Info (143). The stock tabs, the
 *     stock page's Previous / Next and its sub area are hidden.
 *   - Codex: the stock pages (Objective, Items, Weapons, Move List, Help), as the stock proc has them.
 *     Coming back to it clicks the stock page's tab again for the stock proc, which shows that page's
 *     parts again.
 *   The left tabs of both are TAB_STEP (50) apart from y 15 (the user's picture of the Codex: the
 *   stock 60 was too far apart).
 *
 * A vote (net.c "Votes"), in every section and page: while one is on, or its result for a moment,
 * the sub area (the last quadrant, with its outline 120) shows it in two lines, over whatever the
 * page has there (the Help page's own buttons there, 112/113, hidden meanwhile), and Yes / No
 * (copies of the stock Previous, 130x40) stand where Previous and Next are, those hidden, while this
 * PC's player may vote. The stock page's parts come back as the stock proc last left them (g_part_want).
 * A vote called from the Call Vote page that the host refuses says why in the sub area too (g_note).
 *
 * Scoreboard: on top, the time left (in the lobby the time limit) and the score limit on one
 * row; then Player (the host marked; best score first, ties in slot order), Score, Ping (each player's
 * last round trip to the host, match only; on a joiner the host's row has its own) and a Mute box
 * (chat.c) for every other player of a network game, BOARD_ROW_H apart (user's picture, 2026-12-01:
 * 19, was 22); players who left in blue with "(left)" after the name, no ping and no Mute box (their
 * score stays on the board; not a place its PC moved from with /spectate: it's listed where it is now);
 * then the result once the match is over (no warm-up line, user 2026-12-01). When anyone watches (/spectate), "Spectators" and their names in one row at the area's bottom
 * (user, 2026-12-01): no commas, this PC's own in white, a queued spectator's place to play after its name ("(1)",
 * the number green), the row moving slowly left to right
 * (TICKER_PX_S) and coming round again; a row wider than the area gets a large space after its last
 * name (TICKER_END_W), so the list's end shows. Characters are drawn only whole inside the area.
 * This PC's player in white, the others orange.
 *
 * Call Vote (a network game): "Map:" over the list of the host's multiplayer maps (net.c "Map list for
 * votes"; a joiner gets it from the host) beside the selected map's preview (map_preview.c: the map's
 * preview.png or level.ini's [level] preview, looked for on this PC: "?" when it isn't here, "No
 * preview available" when it has none); a double click calls /callvote map for it (the map on now in
 * gray). Under them "Match" (Restart and Resync: /callvote restart, resync) and "Game Options" (Score
 * limit and Time limit, each a field and its Vote: /callvote scorelimit, timelimit).
 *
 * Admin (the hosting PC's player, or a player a dedicated server's console made an admin: net.c "Admins on a
 * dedicated server", whose Apply and Restart go to the server and its answer shows under them): Server name, MOTD, Max players,
 * Time limit, Score limit and the mutators (the Host page's Mutators popup), applied by Apply; mutators
 * that wait for a restart ask whether to restart now. Restart reloads everyone into a warm-up (asked
 * first). A field holds what fits its width (Oni's fields don't scroll): a name or MOTD longer than that
 * stays as it was unless it's edited.
 *
 * Server Info (a network game): the Join page's Status rows without the picture and the players, and
 * its Contents' mutators and mods (mp_menu.c ui_info_rows), of the game this PC is in (net.c "Server
 * info in a game"), in a list that scrolls.
 *
 * Move List (2026-11-21, user): in a network game the Diary tab is "Move List" and shows every move
 * of the character this PC's player plays now (chat.c chat_move_rows, the moves /moves knows, the
 * game's own unnamed ones too): a row per move, its input on the left and its name on the right, the
 * situation it needs as a short gray tag after the input ("P (running)"), each situation's moves
 * apart from the others by half a row (user, 2026-11-21: a heading line each took too much room);
 * the input in the chat's notation,
 * P punch, K kick, Crouch, Jump and Action each in a color of its own and the directions white
 * (MOVE_MARK_*), the joining signs in gray. Pages turn with Previous / Next (the stock buttons, the
 * Diary's own pages left alone) and the wheel; the sub area under it says what the colors mean.
 *
 * Objective: after the stock text (the level's objectives, often none on a multiplayer map:
 * *0x5ecfb0 counts them), the match's goal in one sentence, under the objectives at the area's
 * bottom, or at its top when there are none. */
#include "arklite.h"

void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);
__declspec(dllimport) u32 WINAPI GetTickCount(void);

#define ONcHelp_ProcPush        0x501932   /* push 0x501990 */
#define ONrHelp_Proc            0x501990
#define WMrDialog_CheckRadio    ((void (ONI_FC *)(WMtWindow *, u32, u32, u32))0x468bb0)   /* first, last, checked */
#define DCrDrawText             ((void (ONI_FC *)(void *, const char *, u32, short *))0x469f40)
#define DCrSetTextColor         ((void (ONI_FC *)(u32))0x46a5c0)
#define DCrSetTextAlign         ((void (ONI_FC *)(u32))0x46a5b0)
#define DCrSetFont              ((void (ONI_FC *)(const void *))0x46a570)
#define DCrFont_Ascent          ((u32 (ONI_FC *)(void))0x46a350)
#define WMrButton_IsHighlighted ((u8 (ONI_FC *)(WMtWindow *))0x46b530)   /* under the mouse */
#define ONrLevel_GetCurrent     ((u16 (ONI_FC *)(void))0x5054c0)
#define ONgHelpPage             (*(u32 *)0x5ed0f8)
#define ONgHelpObjectives       (*(void **)(0x5ed0f8 + 0x10))
#define ONgObjectiveCount       (*(short *)0x5ecfb0)
#define WMgFocus                (*(WMtWindow **)0x5e999c)
#define WIN_PARENT(w)           (*(WMtWindow **)((u8 *)(w) + 8))
#define HELP_PAGE_DIARY         4

#define WMcMessage_Destroy      0x13
#define WMcMessage_Paint        0x2b
#define WMcMessage_OwnerDraw    0x36
#define WMcMessage_GetDefaultID 0x3e
#define WMcDialogItem_Cancel    2          /* Close (WM_Dialog.h) */
enum { ID_OBJECTIVE = 101, ID_ITEMS, ID_WEAPONS, ID_DIARY, ID_HELP, ID_MAIN_PREV, ID_MAIN_NEXT,
       ID_MAIN_AREA = 110, ID_SUB_AREA, ID_SUB_PREV, ID_SUB_NEXT, ID_SUB_OUTLINE = 120, ID_VOTE_YES = 130, ID_VOTE_NO,
       ID_BOARD = 140, ID_VOTES, ID_ADMIN, ID_INFO,           /* the Multiplayer section's tabs */
       ID_SEC_MP = 150, ID_SEC_CODEX,                         /* the sections' tabs, under Close */
       ID_JOIN = 152, ID_SPECTATE,                            /* under them, at the main frame's bottom */
       ID_MAP_LIST = 160, ID_V_RESTART, ID_V_RESYNC, ID_V_SCORE, ID_V_SCORE_GO, ID_V_TIME, ID_V_TIME_GO,
       ID_A_NAME = 170, ID_A_MOTD, ID_A_PLAYERS, ID_A_TIME, ID_A_SCORE, ID_A_MUTATORS, ID_A_APPLY, ID_A_RESTART,
       ID_INFO_LIST = 180,
       ID_MUTE = 200 };
enum { SEC_MP, SEC_CODEX };
enum { PAGE_BOARD, PAGE_VOTES, PAGE_ADMIN, PAGE_INFO, PAGES };
#define TAB_X           25         /* the left tabs (the stock Objective's place) */
#define TAB_Y           15
#define TAB_STEP        50
#define TAB_W           130
#define TAB_H           40
#define AREA_X          175        /* the main area, in the dialog */
#define AREA_Y          30
#define AREA_W          310
#define AREA_H          260
#define ROW_H           22         /* wrapped text (the Objective page's goal) */
#define BOARD_ROW_H     19         /* the Scoreboard's rows */
#define HEADER_Y        30         /* the column names, under the limits' row */
#define ROWS_Y          54         /* the first player's row, under the header */
#define COL_SCORE       195        /* right edges */
#define COL_PING        245
#define COL_MUTE        255        /* the Mute box's left */
#define MUTE_W          55
#define SPECT_HEAD_Y    208        /* "Spectators" (lower after 9 players' rows), their names a row under it */
#define TICKER_GAP_W    18         /* between two spectators' names */
#define TICKER_END_W    60         /* after the last name of a row wider than the area */
#define TICKER_PX_S     10         /* how fast the names move: px a second */
#define WHITE           0xffffffffu
#define RED             0xffff4040u
#define GREEN           0xff40ff40u
#define YELLOW          0xffffe040u   /* a slow ping (NET_PING_PASS_MS): the HUD's warnings' yellow */
#define RULE_COLOR      0xff3a5a8c /* the frames' blue, darker (the Join page's picture box) */
#define NOTE_MS         5000       /* a refused vote's reason in the sub area */
/* Join and Spectate (user, 2026-12-01): the right column, Spectate's art ending where the main frame's outline does
 * (y 307 measured on screen; a button's art ends 35 px under its top: Codex at 115 ends at 150), Join a tab above */
#define SPECTATE_Y      272
#define JOIN_Y          (SPECTATE_Y - TAB_STEP)
/* Call Vote, in the dialog (from the user's picture, 2026-12-01) */
#define VMAP_LABEL_Y    4          /* "Map:", in the area */
#define VLIST_X         175
#define VLIST_Y         56
#define VLIST_W         152
#define VLIST_H         112
#define VPIC_X          333
#define VPIC_Y          56
#define VPIC_W          152
#define VPIC_H          112
#define VLOW_LABEL_Y    149        /* "Match" and "Game Options", in the area */
#define VBUTTON_X       175        /* Restart, Resync */
#define VRESTART_Y      198
#define VRESYNC_Y       244
#define VOPT_X          318        /* Game Options (the Match column needs only its buttons' 130 px) */
#define VOPT_Y          200        /* its first row's field */
#define VOPT_STEP       28
#define VOPT_FIELD_W    34
#define VOPT_GO_W       42         /* a box button: 6 + 4n */
#define VOPT_GO_H       22
#define NO_MAP          0xffffu    /* a list row's item data: no map (a line saying why there are none) */
/* Admin, in the dialog */
#define ADM_FIELD_X     290
#define ADM_Y           32         /* the first row's field */
#define ADM_STEP        26
#define ADM_MUT_Y       162        /* Mutators */
#define ADM_MSG_Y       176        /* the message line, in the area */
#define ADM_BUTTON_Y    248        /* Apply, Restart */

static WMtDialogProc g_stock;
static WMtWindow *g_dialog;        /* this F1 screen, with Arklite's windows in it (0: the stock one) */
static int g_sec, g_page;          /* SEC_*, PAGE_* */
static WMtWindow *g_mute[NET_SLOTS];
static WMtWindow *g_vote_yes, *g_vote_no;
static u8 g_part_want[6];          /* the stock page's parts as the stock proc left them (parts_snapshot) */
static int g_have_parts;
static char g_note[160];           /* a refused vote's reason, in the sub area until g_note_until */
static u32 g_note_color, g_note_until;
static u32 g_ticker_t0;            /* the spectators' row starts at the left when F1 opens */
static void tab_shade(WMtWindow *w, u32 shade);

static int board_wanted(void)
{
	NetHud h;
	net_hud(&h);
	return h.state != NETHUD_OFF || (multiplayer_active() && multiplayer_map());
}

/* A network game (else two players on one PC: the Scoreboard only) */
static int networked(void)
{
	NetHud h;
	net_hud(&h);
	return h.state != NETHUD_OFF;
}

/* The players listed: a network game's (those who left too, in a match), or the ones on this PC. A gone
 * place without a name isn't: its PC moved to the other kind of place (net.c switch_place) and is listed there */
static int listed(const NetHud *h, int who)
{
	if (h->state == NETHUD_OFF) return players_char(who) != 0;
	if (who == h->local_player || ((h->present | h->spectators) >> who & 1)) return 1;
	return (h->gone >> who & 1) && mp_name_known(who);
}

/* Spectators: the host's /spectate, or a spectator's place (net.c "Spectators") */
static int spectator(const NetHud *h, int who) { return players_spectating(who) || (h->spectators >> who & 1); }

static void set_note(const char *text, u32 color)
{
	str_cpy(g_note, sizeof g_note, text);
	g_note_color = color;
	g_note_until = (GetTickCount() + NOTE_MS) | 1;
	log_msg("F1 screen: %s", text);
}

static int note_on(void) { return g_note_until && (int)(g_note_until - GetTickCount()) > 0; }

/* The match's goal in one sentence */
void mp_board_goal(char *out, u32 minutes, int score)
{
	char time[32];
	fmt(time, minutes == 1 ? "the minute" : "the %d minutes", minutes);
	if (score > 0 && minutes)
		fmt(out, "Score %d points to win, or have the most points when %s run out.", score, time);
	else if (score > 0)
		fmt(out, "The first player to score %d points wins.", score);
	else if (score < 0 && minutes)
		fmt(out, "Take your score down to %d to win (every suicide costs a point), or have the fewest points when %s run out.",
		    score, time);
	else if (score < 0)
		fmt(out, "The first player to take their score down to %d wins: every suicide costs a point.", score);
	else if (minutes)
		fmt(out, "Have the most points when %s run out: a kill scores a point, a suicide costs one.", time);
	else
		fmt(out, "A kill scores a point and a suicide costs one; there's no score or time limit.");
}

/* ---- Drawing in the main area --------------------------------------------------------------- */

static void *g_dc;
static int g_ascent;

static void text_at(const char *s, int x, int y, int align, u32 color, int width)
{
	char fit[128];
	short point[2];

	ui_fit(fit, sizeof fit, s, width);
	if (align == UI_RIGHT) x -= ui_text_width(fit);
	else if (align == UI_CENTER) x -= ui_text_width(fit) / 2;
	point[0] = (short)x;
	point[1] = (short)(y + g_ascent);
	DCrSetTextColor(color);
	DCrDrawText(g_dc, fit, 0, point);
}

/* s wrapped to width from x, rows of row_h; returns the lines drawn (or that would be, with draw 0) */
static int wrapped(const char *s, int x, int y, int width, int row_h, u32 color, int draw)
{
	char line[128];
	int lines = 0;

	while (*s) {
		int n = 0, cut = 0;
		while (s[n] && n < (int)sizeof line - 1) {
			line[n] = s[n];
			line[n + 1] = 0;
			if (ui_text_width(line) > width) break;
			if (s[n] == ' ') cut = n;
			n++;
		}
		if (s[n] && n < (int)sizeof line - 1 && cut) n = cut;   /* back to the last space */
		if (!n) n = 1;   /* (one character wider than the column: it goes alone) */
		line[n] = 0;
		if (draw) text_at(line, x, y + lines * row_h, UI_LEFT, color, width);
		lines++;
		s += n;
		while (*s == ' ') s++;
	}
	return lines;
}

/* s wrapped to the area's width; returns the lines drawn (or that would be, with draw 0) */
static int text_wrapped(const char *s, int y, u32 color, int draw)
{
	(void)color;
	return wrapped(s, 0, y, AREA_W, ROW_H, UI_ORANGE, draw);
}

/* The limits' row: the time left (the lobby: the time limit) on the left, the score limit on the right */
static void draw_limits(const NetHud *h)
{
	char line[64];
	int left, w;

	if (h->state == NETHUD_OFF) {
		text_at("No score or time limit on one PC.", 0, 0, UI_LEFT, UI_ORANGE, AREA_W);
		return;
	}
	if (h->state == NETHUD_LOBBY || h->state == NETHUD_STARTING || h->warmup) {
		if (!h->time_limit) str_cpy(line, sizeof line, "Time limit: none");
		else fmt(line, "Time limit: %d min", h->time_limit);
	} else if ((left = players_time_left()) < 0) {
		str_cpy(line, sizeof line, "Time left: no limit");
	} else if (players_sudden_tick() && !h->over) {   /* (players.c "Score") */
		str_cpy(line, sizeof line, "Sudden death");
	} else {
		fmt(line, "Time left: %d:%02d", (left + 59) / 60 / 60, (left + 59) / 60 % 60);
	}
	w = ui_text_width(line);
	text_at(line, 0, 0, UI_LEFT, UI_ORANGE, AREA_W / 2);
	if (!h->score_limit) str_cpy(line, sizeof line, "Score limit: none");
	else fmt(line, h->score_limit < 0 ? "Score limit: %d (by suicides)" : "Score limit: %d", h->score_limit);
	text_at(line, AREA_W, 0, UI_RIGHT, UI_ORANGE, AREA_W - (w < AREA_W / 2 ? w : AREA_W / 2) - 12);
}

/* One player's row at y: name (the host marked), the score, ping and the Mute box */
static void draw_row(const NetHud *h, int who, int y)
{
	WMtWindow *box = g_mute[who];
	u32 color = h->state != NETHUD_OFF && who == h->local_player ? WHITE : (h->gone >> who & 1) ? UI_BLUE : UI_ORANGE;
	char line[32];

	int gone = h->state != NETHUD_OFF && (h->gone >> who & 1);
	if (h->state != NETHUD_OFF && (who == 0 || gone)) {   /* the host plays player 1; a player who left says so */
		const char *tag = gone ? "(left)" : "(host)";
		char fit[64];
		int tw = ui_text_width(tag);
		ui_fit(fit, sizeof fit, mp_name(who), COL_SCORE - 60 - tw - 6);
		text_at(fit, 0, y, UI_LEFT, color, COL_SCORE - 60);
		text_at(tag, ui_text_width(fit) + 6, y, UI_LEFT, UI_BLUE, tw);
	} else {
		text_at(mp_name(who), 0, y, UI_LEFT, color, COL_SCORE - 60);
	}
	fmt(line, "%d", players_score(who));
	text_at(line, COL_SCORE, y, UI_RIGHT, color, 60);
	if (h->state == NETHUD_OFF) return;
	if (who != h->local_player && !gone && h->ping_ms[who] >= 0) fmt(line, "%d", h->ping_ms[who]);
	else str_cpy(line, sizeof line, "-");
	text_at(line, COL_PING, y, UI_RIGHT, line[0] != '-' && h->ping_ms[who] > NET_PING_PASS_MS ? YELLOW : color, 45);
	if (box && who != h->local_player && !gone) {
		ui_set_frame(box, AREA_X + COL_MUTE, AREA_Y + y, MUTE_W, BOARD_ROW_H);
		WMrCheckBox_SetCheck(box, chat_muted(who));
	}
}

/* The players' column names at y: Player, Score, Ping, Chat */
static void draw_header(const NetHud *h, int y)
{
	text_at("Player", 0, y, UI_LEFT, UI_BLUE, 150);
	text_at("Score", COL_SCORE, y, UI_RIGHT, UI_BLUE, 60);
	if (h->state != NETHUD_OFF) {
		text_at("Ping", COL_PING, y, UI_RIGHT, UI_BLUE, 45);
		text_at("Chat", COL_MUTE, y, UI_LEFT, UI_BLUE, AREA_W - COL_MUTE);
	}
}

/* The match result's line under the players, at y, above bottom (nothing during a warm-up) */
static void draw_below_lists(const NetHud *h, int y, int bottom)
{
	char line[96];
	if (h->state == NETHUD_LOBBY || h->state == NETHUD_STARTING || h->warmup) return;
	if (h->state != NETHUD_OFF && h->over && y + BOARD_ROW_H <= bottom) {
		int w = players_winner(h->present);
		if (w < 0) str_cpy(line, sizeof line, "Match over: a draw!");
		else fmt(line, "Match over: %s wins!", mp_name(w));
		text_at(line, 0, y, UI_LEFT, WHITE, AREA_W);
	}
}

/* s at x, y, only its characters wholly inside the area (the spectators' moving row) */
static void text_clipped(const char *s, int x, int y, u32 color)
{
	char one[8], part[64];
	int i = 0, n = (int)str_len(s), first = -1, end = 0, at = 0, left = x;
	short point[2];

	while (i < n) {
		int j = text_next(s, i), cw;
		if (j <= i || j - i >= (int)sizeof one) break;
		memcpy(one, s + i, (u32)(j - i));
		one[j - i] = 0;
		cw = ui_text_width(one);
		if (left >= 0 && left + cw <= AREA_W) {
			if (first < 0) first = i, at = left;
			end = j;
		}
		left += cw;
		i = j;
	}
	if (first < 0 || end - first >= (int)sizeof part) return;
	memcpy(part, s + first, (u32)(end - first));
	part[end - first] = 0;
	point[0] = (short)at;
	point[1] = (short)(y + g_ascent);
	DCrSetTextColor(color);
	DCrDrawText(g_dc, part, 0, point);
}

/* The spectators' names in one row at y, moving slowly left to right (see the top). A spectator in the
 * queue to play (net.c "The queue to play") has its place after its name, "(1)" the next to play: the
 * number green, the parentheses gray (user, 2026-12-04). */
static void draw_spectators(const NetHud *h, int y)
{
	int who[NET_SLOTS], w[NET_SLOTS], nw[NET_SLOTS], place[NET_SLOTS], n = 0, total = 0, period, off;
	char num[NET_SLOTS][8];

	for (int k = 0; k < NET_SLOTS; k++) {
		if (!listed(h, k) || !spectator(h, k)) continue;
		who[n] = k;
		nw[n] = w[n] = ui_text_width(mp_name(k)[0] ? mp_name(k) : "?");
		place[n] = h->state != NETHUD_OFF ? net_queue_place(k) : 0;
		if (place[n] > 0) {
			fmt(num[n], "%d", place[n]);
			w[n] += ui_text_width(" (") + ui_text_width(num[n]) + ui_text_width(")");
		}
		total += w[n] + (n ? TICKER_GAP_W : 0);
		n++;
	}
	if (!n) return;
	period = total > AREA_W ? total + TICKER_END_W : AREA_W + TICKER_GAP_W;
	off = (int)((GetTickCount() - g_ticker_t0) / (1000 / TICKER_PX_S) % (u32)period);
	for (int x0 = off - period; x0 < AREA_W; x0 += period) {
		int x = x0;
		for (int i = 0; i < n && x < AREA_W; i++) {
			if (x + w[i] > 0) {
				text_clipped(mp_name(who[i])[0] ? mp_name(who[i]) : "?", x, y,
				             h->state != NETHUD_OFF && who[i] == h->local_player ? WHITE : UI_ORANGE);
				if (place[i] > 0) {
					int px = x + nw[i];
					text_clipped(" (", px, y, UI_GRAY);
					px += ui_text_width(" (");
					text_clipped(num[i], px, y, GREEN);
					px += ui_text_width(num[i]);
					text_clipped(")", px, y, UI_GRAY);
				}
			}
			x += w[i] + TICKER_GAP_W;
		}
	}
}

static void draw_board(void)
{
	NetHud h;
	int row = 0, nspect = 0, bottom = AREA_H;
	u32 shown = 0;

	net_hud(&h);
	draw_limits(&h);
	draw_header(&h, HEADER_Y);
	{   /* best score first, ties in slot order (as the score in the top right, mp_hud.c) */
		int order[NET_SLOTS], n;
		u32 players = 0;
		for (int who = 0; who < NET_SLOTS; who++) {
			if (!listed(&h, who)) continue;
			if (spectator(&h, who)) nspect++;
			else players |= 1u << who;
		}
		n = players_ranking(players, order);   /* players' places only: any other after them */
		for (int who = PLAYERS_MAX; who < NET_SLOTS; who++)
			if (players >> who & 1) order[n++] = who;
		for (int i = 0; i < n; i++) {
			draw_row(&h, order[i], ROWS_Y + row++ * BOARD_ROW_H);
			shown |= 1u << order[i];
		}
	}
	if (nspect) {   /* at the bottom: "Spectators", their names under it */
		int head = ROWS_Y + row * BOARD_ROW_H + 2;
		if (head < SPECT_HEAD_Y) head = SPECT_HEAD_Y;
		text_at("Spectators", 0, head, UI_LEFT, UI_BLUE, AREA_W);
		draw_spectators(&h, head + BOARD_ROW_H);
		bottom = head - 4;
	}
	for (int who = 0; who < NET_SLOTS; who++) {   /* Mute boxes only on players' rows, not this PC's */
		WMtWindow *box = g_mute[who];
		int show = h.state != NETHUD_OFF && (shown >> who & 1) && who != h.local_player && !(h.gone >> who & 1);
		if (box && (WIN_VISIBLE(box) != 0) != show) WMrWindow_SetVisible(box, show);
	}
	draw_below_lists(&h, ROWS_Y + (row > 2 ? row : 2) * BOARD_ROW_H + 14, bottom);
}

/* The vote in the sub area (310x60, from its top left): three rows that keep their places (user, 2026-12-01), "Vote
 * now:" / "Vote passed" / "Vote failed", what it's about, and the count while it's open (net_vote_rows) */
static void draw_vote(void)
{
	NetVote v;
	char row[3][256];

	if (!net_vote(&v)) return;
	net_vote_rows(&v, row[0], row[1], row[2], sizeof row[0]);
	text_at(row[0], 0, 4, UI_LEFT, v.state == NET_VOTE_OPEN ? WHITE : v.state == NET_VOTE_PASSED ? GREEN : RED, AREA_W);
	text_at(row[1], 0, 22, UI_LEFT, UI_ORANGE, AREA_W);
	if (row[2][0]) text_at(row[2], 0, 40, UI_LEFT, UI_ORANGE, AREA_W);
}

/* A refused vote's reason (or a joiner's call on its way) in the sub area, from its top left */
static void draw_note(void)
{
	wrapped(g_note, 0, 8, AREA_W, 22, g_note_color, 1);
}

/* ---- Small helpers ------------------------------------------------------------------------------ */

static void set_vis(WMtWindow *w, int on)
{
	if (w && (WIN_VISIBLE(w) != 0) != (on != 0)) WMrWindow_SetVisible(w, on != 0);
}

static void set_vis_id(WMtWindow *dialog, u32 id, int on) { set_vis(WMrDialog_GetItemByID(dialog, id), on); }

/* The dialog's top left in menu pixels (the HUD's rectangles and the map picture are drawn there) */
static void dialog_origin(int *x, int *y)
{
	*x = *y = 0;
	for (WMtWindow *w = g_dialog; w; w = WIN_PARENT(w)) *x += WIN_X(w), *y += WIN_Y(w);
}

static u8 *g_white;
static void white_rect(int x, int y, int w, int h, u32 shade)
{
	if (!g_white && !(g_white = hud_solid(0xffff, "arklite_f1_white"))) return;   /* (char_menu.c's pool in a match) */
	hud_rect_shade(g_white, x, y, w, h, shade, 0xff);
}

/* The text of an edit field changed from what was put in it? buf: its text now */
static int field_text(WMtWindow *dialog, u32 id, char *buf, u32 size)
{
	WMtWindow *e = WMrDialog_GetItemByID(dialog, id);
	buf[0] = 0;
	if (!e) return 0;
	ui_field_get_text(e, buf, size);
	return 1;
}

static int parse_int(const char *s, int *v)
{
	int neg, any = 0, n = 0;
	while (*s == ' ') s++;
	if ((neg = *s == '-')) s++;
	*v = 0;
	for (; *s >= '0' && *s <= '9' && n < 6; s++, n++, any = 1) *v = *v * 10 + (*s - '0');
	while (*s == ' ') s++;
	if (neg) *v = -*v;
	return any && !*s;
}

/* ---- Call Vote ------------------------------------------------------------------------------------ */

static const NetMapEntry *g_maps;
static int g_nmaps = -2;           /* in the list now (-1: the "getting them" line; -2: nothing yet) */
static u32 g_maps_key;

static u32 maps_key(const NetMapEntry *m, int n)
{
	u32 h = 0x811c9dc5u ^ (u32)n;
	for (int i = 0; i < n; i++) {
		for (const u8 *c = (const u8 *)m[i].folder; *c; c++) h = (h ^ *c) * 0x01000193u;
		for (const u8 *c = (const u8 *)m[i].name; *c; c++) h = (h ^ *c) * 0x01000193u;
		h = (h ^ 0x2f) * 0x01000193u;
	}
	return h | 1;
}

static int map_is_current(const NetMapEntry *e)
{
	const char *cur = custom_game_level_folder(ONrLevel_GetCurrent());
	u32 n = cur ? str_len(cur) : 0;
	return cur && n == str_len(e->folder) && str_ieq_n(cur, e->folder, n);
}

/* The selected map (0: none) */
static const NetMapEntry *map_selected(WMtWindow *dialog)
{
	WMtWindow *l = WMrDialog_GetItemByID(dialog, ID_MAP_LIST);
	int row = l ? (int)WMrMessage_Send(l, LBcMessage_GetSelection, 0, 0) : -1;
	u32 i = row >= 0 ? WMrMessage_Send(l, LBcMessage_GetItemData, 0, (u32)row) : NO_MAP;
	return g_maps && g_nmaps > 0 && i < (u32)g_nmaps ? &g_maps[i] : 0;
}

/* The list from the host's maps, again when they change (the selection kept, else the map on now) */
static void votes_fill(WMtWindow *dialog)
{
	WMtWindow *l = WMrDialog_GetItemByID(dialog, ID_MAP_LIST);
	const NetMapEntry *m, *was;
	int n = net_vote_maps(&m), sel = -1;
	u32 key = n < 0 ? 1 : maps_key(m, n), row;
	char keep[64];

	if (!l || (key == g_maps_key && n == g_nmaps)) {
		g_maps = m;
		return;
	}
	keep[0] = 0;
	if ((was = map_selected(dialog))) str_cpy(keep, sizeof keep, was->folder);
	g_maps = m;
	g_nmaps = n;
	g_maps_key = key;
	WMrMessage_Send(l, LBcMessage_Reset, 0, 0);
	if (n <= 0) {
		row = WMrMessage_Send(l, LBcMessage_AddString, (u32)(n < 0 ? "Getting the maps..." : "No multiplayer maps"), 0);
		WMrMessage_Send(l, LBcMessage_SetItemData, NO_MAP, row);
		return;
	}
	for (int i = 0; i < n; i++) {
		row = WMrMessage_Send(l, LBcMessage_AddString, (u32)m[i].name, 0);
		WMrMessage_Send(l, LBcMessage_SetItemData, (u32)i, row);
		if (keep[0] ? str_len(keep) == str_len(m[i].folder) && str_ieq_n(keep, m[i].folder, str_len(keep)) : sel < 0 && map_is_current(&m[i]))
			sel = (int)row;
	}
	if (sel >= 0) WMrMessage_Send(l, LBcMessage_SetSelection, 0, (u32)sel);
}

/* A vote called from this page: why not in the sub area, or on a joiner's PC that it's on its way */
static void call_vote(const char *what)
{
	NetHud h;
	const char *err = net_vote_call(what);
	net_hud(&h);
	if (err) set_note(err, RED);
	else if (h.joiner) set_note("Asked the host for the vote.", UI_ORANGE);
	else g_note_until = 0;
}

static void vote_map(WMtWindow *dialog)
{
	const NetMapEntry *e = map_selected(dialog);
	char t[80];
	if (!e) return;
	fmt(t, "map %s", e->folder);
	call_vote(t);
}

static void vote_limit(WMtWindow *dialog, int score)
{
	char t[32];
	int v;
	field_text(dialog, score ? ID_V_SCORE : ID_V_TIME, t, sizeof t);
	if (!parse_int(t, &v) || (score ? v < -NET_SCORE_LIMIT_MAX || v > NET_SCORE_LIMIT_MAX : v < 0 || v > NET_TIME_LIMIT_MAX)) {
		set_note(score ? "Score limit: -999 to 999 (0: none)." : "Time limit: 0 (none) to 999 minutes.", RED);
		return;
	}
	fmt(t, score ? "scorelimit %d" : "timelimit %d", v);
	call_vote(t);
}

/* The page's labels and the selected map's preview, in the main area */
static void draw_votes_page(void)
{
	const NetMapEntry *e = map_selected(g_dialog);
	int lw = ui_text_width("Score limit:"), dx, dy, bx, by;

	text_at("Map:", 0, VMAP_LABEL_Y, UI_LEFT, UI_BLUE, 150);
	text_at("Match", VBUTTON_X - AREA_X, VLOW_LABEL_Y, UI_LEFT, UI_BLUE, 150);
	text_at("Game Options", VOPT_X - AREA_X, VLOW_LABEL_Y, UI_LEFT, UI_BLUE, AREA_X + AREA_W - VOPT_X);
	text_at("Score limit:", VOPT_X - AREA_X, VOPT_Y - AREA_Y + 2, UI_LEFT, UI_ORANGE, lw);
	text_at("Time limit:", VOPT_X - AREA_X, VOPT_Y + VOPT_STEP - AREA_Y + 2, UI_LEFT, UI_ORANGE, lw);
	/* the preview's box (the Join page's empty picture's outline), the picture centered in it */
	dialog_origin(&dx, &dy);
	bx = dx + VPIC_X;
	by = dy + VPIC_Y;
	white_rect(bx, by, VPIC_W, 1, RULE_COLOR);
	white_rect(bx, by + VPIC_H - 1, VPIC_W, 1, RULE_COLOR);
	white_rect(bx, by, 1, VPIC_H, RULE_COLOR);
	white_rect(bx + VPIC_W - 1, by, 1, VPIC_H, RULE_COLOR);
	if (e) {
		int pw = 0, ph = 0, state = map_preview_box(e->folder, e->name, VPIC_W - 4, VPIC_H - 4, &pw, &ph);
		if (state == MAPPIC_READY) {
			for (int k = 0; k * MAPPIC_ROW_H < ph && k < MAPPIC_SLICES; k++)
				map_preview_draw(k, bx + (VPIC_W - pw) / 2, by + (VPIC_H - ph) / 2 + k * MAPPIC_ROW_H);
		} else if (state == MAPPIC_MISSING || state == MAPPIC_NONE) {
			const char *say = state == MAPPIC_MISSING ? "?" : "No preview available";
			text_at(say, VPIC_X - AREA_X + VPIC_W / 2, VPIC_Y - AREA_Y + VPIC_H / 2 - 8, UI_CENTER, UI_ORANGE, VPIC_W - 8);
		}
	}
}

/* ---- Admin ---------------------------------------------------------------------------------------- */

#define ADM_FIELDS 5               /* Server name, MOTD, Max players, Time limit, Score limit: ID_A_NAME.. */
static char g_adm_put[ADM_FIELDS][NET_MOTD_MAX];   /* each field's text when it was last put or applied */
static u32 g_adm_rules, g_adm_rules0;              /* the mutators as edited here, and as they were */
static char g_adm_msg[160];
static u32 g_adm_msg_color;

static void admin_msg(const char *text, u32 color)
{
	str_cpy(g_adm_msg, sizeof g_adm_msg, text);
	g_adm_msg_color = color;
	if (text[0]) log_msg("F1 screen: Admin: %s", text);
}

static void admin_put_all(WMtWindow *dialog)
{
	for (u32 k = 0; k < ADM_FIELDS; k++) field_text(dialog, ID_A_NAME + k, g_adm_put[k], sizeof g_adm_put[k]);
	g_adm_rules0 = g_adm_rules;
}

/* Field k's text, 1 when it's not what was put there (only edited fields change anything) */
static int admin_edited(WMtWindow *dialog, u32 k, char *buf, u32 size)
{
	char *a = buf, *b = g_adm_put[k];
	field_text(dialog, ID_A_NAME + k, buf, size);
	while (*a && *a == *b) a++, b++;
	return *a != *b;
}

static void admin_apply(WMtWindow *dialog)
{
	static const struct { int lo, hi; const char *bad; } range[3] = {
		{ 2, NET_PLAYERS_MAX, "Max players: 2 to 8." }, { 0, NET_TIME_LIMIT_MAX, "Time limit: 0 (none) to 999 minutes." },
		{ -NET_SCORE_LIMIT_MAX, NET_SCORE_LIMIT_MAX, "Score limit: -999 to 999 (0: none)." },
	};
	NetAdmin a;
	char t[NET_MOTD_MAX];
	int v[3], edited[3], restart = 0;
	const char *err;
	int remote;

	if (!(remote = net_admin_get(&a))) {
		admin_msg("Only an admin can change the server.", RED);
		return;
	}
	for (u32 k = 0; k < 3; k++) {   /* every number checked before anything changes */
		edited[k] = admin_edited(dialog, 2 + k, t, sizeof t);
		if (edited[k] && (!parse_int(t, &v[k]) || v[k] < range[k].lo || v[k] > range[k].hi)) {
			admin_msg(range[k].bad, RED);
			return;
		}
	}
	if (admin_edited(dialog, 0, t, sizeof t)) str_cpy(a.name, sizeof a.name, t);
	if (admin_edited(dialog, 1, t, sizeof t)) str_cpy(a.motd, sizeof a.motd, t);
	if (edited[0]) a.max_players = (u32)v[0];
	if (edited[1]) a.time_limit = (u32)v[1];
	if (edited[2]) a.score_limit = v[2];
	if (g_adm_rules != g_adm_rules0) a.rules = g_adm_rules;
	if ((err = net_admin_apply(&a, &restart))) {
		admin_msg(err, RED);
		return;
	}
	admin_put_all(dialog);
	if (remote == 2) {   /* (the server's answer comes in draw_admin_page) */
		admin_msg("Sent to the server.", WHITE);
		return;
	}
	if (!restart) {
		admin_msg("Applied.", WHITE);
		return;
	}
	if (mp_menu_confirm_live("Mutators", "The new mutators apply when the game restarts.", "Restart now", "Later") == 1) {
		if ((err = net_admin_restart())) admin_msg(err, RED);
		else admin_msg("Restarting.", WHITE);
	} else {
		admin_msg("The new mutators apply at the next restart or match.", UI_YELLOW);
	}
}

static void admin_restart(void)
{
	const char *err;
	NetAdmin a;
	if (mp_menu_confirm_live("Restart", "Everyone goes back to a warm-up.", "Restart", "Cancel") != 1) return;
	if ((err = net_admin_restart())) admin_msg(err, RED);
	else admin_msg(net_admin_get(&a) == 2 ? "Sent to the server." : "Restarting.", WHITE);
}

static void draw_admin_page(void)
{
	static const char *const labels[ADM_FIELDS] = { "Server name:", "MOTD:", "Max players:", "Time limit:", "Score limit:" };
	static const char *const after[ADM_FIELDS] = { 0, 0, "2 to 8", "minutes", "points" };
	char t[32], re[CHAT_MAX];
	int n = mp_menu_mutators_count(g_adm_rules), code;

	if ((code = net_admin_reply(re, sizeof re)) >= 0)   /* an admin of a dedicated server: the server's answer */
		admin_msg(re, code == 0 ? RED : code == 2 ? UI_YELLOW : WHITE);

	for (int k = 0; k < ADM_FIELDS; k++) {
		int y = ADM_Y - AREA_Y + 2 + k * ADM_STEP;
		text_at(labels[k], 0, y, UI_LEFT, UI_ORANGE, ADM_FIELD_X - AREA_X - 6);
		if (after[k]) text_at(after[k], ADM_FIELD_X - AREA_X + 48, y, UI_LEFT, UI_ORANGE, AREA_X + AREA_W - ADM_FIELD_X - 48);
	}
	if (!n) str_cpy(t, sizeof t, "None");
	else fmt(t, "%d enabled", n);
	text_at(t, TAB_W + 10, ADM_MUT_Y - AREA_Y + 11, UI_LEFT, UI_ORANGE, AREA_W - TAB_W - 10);
	if (g_adm_msg[0]) wrapped(g_adm_msg, 0, ADM_MSG_Y, AREA_W, 18, g_adm_msg_color, 1);
}

/* ---- Server Info ---------------------------------------------------------------------------------- */

static int g_info_fresh, g_info_known;

/* Every frame while it's shown: the rows from the game's info (the list keeps its scroll) */
static void info_paint(void)
{
	NetServerInfo s;
	u32 since;
	if (!(g_info_known = net_game_info(&s, &since))) return;
	ui_info_rows(&s, since, g_info_fresh);
	g_info_fresh = 0;
}

static void draw_goal(void)
{
	NetHud h;
	char goal[192];
	int lines, y = 0;

	net_hud(&h);
	if (h.state == NETHUD_OFF) return;   /* two players on one PC: no limits */
	mp_board_goal(goal, h.time_limit, h.score_limit);
	lines = text_wrapped(goal, 0, UI_ORANGE, 0);
	if (ONgObjectiveCount && ONgHelpObjectives) y = AREA_H - lines * ROW_H;   /* under the level's own */
	text_wrapped(goal, y, UI_ORANGE, 1);
}

/* ---- The Move List (see the top) -------------------------------------------------------------- */

#define MOVE_LIST_MAX   160
#define MOVE_ROW_H      16
#define MOVE_TITLE_H    22
#define MOVE_GAP        12        /* between the input and the name */
#define MOVE_KEYS_MAX   150       /* the input column at most this wide: wider inputs push their name a line down */
#define MOVE_GRAY       0xffa0a0a0u
static MoveListRow g_move_rows_buf[MOVE_LIST_MAX];
static int g_move_order[MOVE_LIST_MAX];
static int g_move_page, g_move_pages = 1;

static int moves_shown(void) { return g_dialog && g_sec == SEC_CODEX && ONgHelpPage == HELP_PAGE_DIARY && board_wanted(); }

static u32 mark_color(int m)
{
	switch (m) {
	case MOVE_MARK_PUNCH: return 0xffff5a50u;    /* red */
	case MOVE_MARK_KICK: return 0xff4ea8ffu;     /* blue */
	case MOVE_MARK_DIR: return WHITE;
	case MOVE_MARK_CROUCH: return 0xffffd23cu;   /* yellow */
	case MOVE_MARK_JUMP: return 0xff5ee07au;     /* green */
	case MOVE_MARK_ACTION: return 0xffc88cffu;   /* violet */
	default: return MOVE_GRAY;                   /* "+", ",", "let go"'s company, "(dash)"... */
	}
}

static int is_mark(char c) { return (u8)c >= MOVE_MARK_PUNCH && (u8)c <= MOVE_MARK_PLAIN; }

/* A marked line (MOVE_MARK_* runs): its width, drawn at x, y when draw */
static int marked(const char *s, int x, int y, int draw)
{
	char piece[96];
	int w = 0, cur = MOVE_MARK_PLAIN;
	while (*s) {
		int n = 0;
		if (is_mark(*s)) { cur = (u8)*s++; continue; }
		while (s[n] && !is_mark(s[n]) && n < (int)sizeof piece - 1) piece[n] = s[n], n++;
		piece[n] = 0;
		s += n;
		if (draw) text_at(piece, x + w, y, UI_LEFT, mark_color(cur), AREA_W);
		w += ui_text_width(piece);
	}
	return w;
}

static int same(const char *a, const char *b)
{
	while (*a && *a == *b) a++, b++;
	return *a == *b;
}

/* A situation's short tag (moves_table.h's words before the ": "), a row's input then "P (running)" */
static const char *situation_tag(const char *s)
{
	static const char *const tags[][2] = {
		{ "Running", "running" }, { "Running backwards", "back running" },
		{ "Sidestepping left", "left sidestep" }, { "Sidestepping right", "right sidestep" },
		{ "Crouched", "crouched" }, { "In the air", "air" }, { "On the ground", "ground" },
		{ "Holding a rifle", "rifle" }, { "Facing an opponent, up close", "up close" },
		{ "Behind an opponent", "behind" }, { "Running into an opponent", "running into" },
		{ "Running into an opponent's back", "running into back" },
	};
	for (u32 i = 0; i < sizeof tags / sizeof *tags; i++) if (same(s, tags[i][0])) return tags[i][1];
	return s;   /* (a situation a newer table has: as it is) */
}

/* The row's input with its situation's tag, marked */
static void row_keys(char *d, int size, const MoveListRow *r)
{
	str_cpy(d, (unsigned)size, r->keys);
	{   /* "Jump, Crouch in the air": the air as a tag too, "(air)" */
		int n = (int)str_len(d);
		if (n > 11 && same(d + n - 11, " in the air")) str_cpy(d + n - 11, (unsigned)(size - n + 11), " (air)");
	}
	if (r->situation[0] && str_len(d) + str_len(r->situation) + 5 < (unsigned)size) {
		int n = (int)str_len(d);
		d[n++] = MOVE_MARK_PLAIN;
		d[n] = 0;
		str_cpy(d + n, (unsigned)(size - n), " (");
		str_cpy(d + str_len(d), (unsigned)(size - str_len(d)), situation_tag(r->situation));
		str_cpy(d + str_len(d), (unsigned)(size - str_len(d)), ")");
	}
}

/* A row's height: its input's line (and one more when the input is wider than the column), its name's
 * and note's lines in the name column */
static int move_row_height(const MoveListRow *r, int kw, int nw)
{
	char keys[160];
	int lines;
	row_keys(keys, sizeof keys, r);
	lines = (marked(keys, 0, 0, 0) > kw) + (r->name[0] ? wrapped(r->name, 0, 0, nw, MOVE_ROW_H, 0, 0) : 0) +
	        (r->note[0] ? wrapped(r->note, 0, 0, nw, MOVE_ROW_H, 0, 0) : 0);
	return (lines > 1 ? lines : 1) * MOVE_ROW_H;
}

/* The page g_move_page of this PC's player's character's moves; counts the pages (g_move_pages) */
static void draw_moves(void)
{
	char title[128], line[48];
	int n = chat_move_rows(g_move_rows_buf, MOVE_LIST_MAX, title, sizeof title), k = 0, kw = 0, nx, nw, avail, page = 0, used = 0;
	const char *sit = "";

	if (n <= 0) {
		text_wrapped(n == -1 ? "You have no character right now." : n == -2 ? "Can't tell which moves your character has." :
		             "No hand-to-hand moves.", 0, UI_ORANGE, 1);
		g_move_page = 0;
		g_move_pages = 1;
		return;
	}
	/* the moves any time first, then each situation's (moves.md's order otherwise) */
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < n; i++)
			if ((g_move_rows_buf[i].situation[0] != 0) == pass) g_move_order[k++] = i;
	for (int i = 0; i < n; i++) {
		char keys[160];
		int w;
		row_keys(keys, sizeof keys, &g_move_rows_buf[i]);
		w = marked(keys, 0, 0, 0);
		if (w > kw) kw = w;
	}
	if (kw > MOVE_KEYS_MAX) kw = MOVE_KEYS_MAX;
	nx = kw + MOVE_GAP;
	nw = AREA_W - nx;
	avail = AREA_H - MOVE_TITLE_H - MOVE_ROW_H;   /* (the page count's row at the bottom) */
	text_at(title, 0, 0, UI_LEFT, WHITE, AREA_W);
	for (int o = 0; o < n; o++) {
		MoveListRow *r = &g_move_rows_buf[g_move_order[o]];
		char keys[160];
		int gap, wide, lines, h;
		row_keys(keys, sizeof keys, r);
		gap = o && !same(r->situation, sit) ? MOVE_ROW_H / 2 : 0;   /* another situation: half a row apart */
		wide = marked(keys, 0, 0, 0) > kw;
		lines = wide + (r->name[0] ? wrapped(r->name, 0, 0, nw, MOVE_ROW_H, 0, 0) : 0) +
		        (r->note[0] ? wrapped(r->note, 0, 0, nw, MOVE_ROW_H, 0, 0) : 0);
		h = (lines > 1 ? lines : 1) * MOVE_ROW_H;
		if (o == 0 || gap) {   /* a situation's first move: its moves stay on one page when they fit on one */
			int group = 0;
			for (int q = o; q < n && same(g_move_rows_buf[g_move_order[q]].situation, r->situation); q++)
				group += move_row_height(&g_move_rows_buf[g_move_order[q]], kw, nw);
			if (used && used + gap + group > avail && group <= avail) page++, used = 0;
		}
		if (used && used + gap + h > avail) page++, used = 0;
		else used += used ? gap : 0;   /* (no gap at a page's top) */
		if (page == g_move_page) {
			int y = MOVE_TITLE_H + used, ny;
			marked(keys, 0, y, 1);
			ny = y + wide * MOVE_ROW_H;
			if (r->name[0]) ny += wrapped(r->name, nx, ny, nw, MOVE_ROW_H, UI_ORANGE, 1) * MOVE_ROW_H;
			if (r->note[0]) wrapped(r->note, nx, ny, nw, MOVE_ROW_H, MOVE_GRAY, 1);
		}
		used += h;
		sit = r->situation;
	}
	g_move_pages = page + 1;
	if (g_move_page >= g_move_pages) g_move_page = g_move_pages - 1;   /* (another character, fewer pages: the next draw) */
	if (g_move_pages > 1) {
		fmt(line, "Page %d of %d", g_move_page + 1, g_move_pages);
		text_at(line, AREA_W, AREA_H - MOVE_ROW_H, UI_RIGHT, UI_BLUE, AREA_W);
	}
}

/* Under it, in the sub area (310x60): what the colors mean */
static void draw_moves_legend(void)
{
	static const struct { u8 mark; u32 sym; const char *key, *what; } keys[] = {
		{ MOVE_MARK_PUNCH, 0, "P", " punch" }, { MOVE_MARK_KICK, 0, "K", " kick" }, { MOVE_MARK_CROUCH, 0, "Crouch", "" },
		{ MOVE_MARK_JUMP, 0, "Jump", "" }, { MOVE_MARK_ACTION, 0, "Action", "" },
		{ MOVE_MARK_DIR, 0x2191, "Fwd", " forward" }, { MOVE_MARK_DIR, 0x2193, "Back", " back" },
		{ MOVE_MARK_DIR, 0x2190, "Left", " left" }, { MOVE_MARK_DIR, 0x2192, "Right", " right" },
	};
	char line[2][160];
	int n[2] = { 0, 0 };
	for (u32 i = 0; i < sizeof keys / sizeof *keys; i++) {
		int l = keys[i].sym != 0;
		char *d = line[l];
		char two[2];
		int c;
		if (n[l]) d[n[l]++] = MOVE_MARK_PLAIN, d[n[l]++] = ' ', d[n[l]++] = ' ', d[n[l]++] = ' ';
		d[n[l]++] = (char)keys[i].mark;
		if (keys[i].sym && (c = text_put(two, keys[i].sym)) > 0) for (int j = 0; j < c; j++) d[n[l]++] = two[j];
		else for (const char *t = keys[i].key; *t; t++) d[n[l]++] = *t;
		d[n[l]++] = MOVE_MARK_PLAIN;
		for (const char *t = keys[i].what; *t; t++) d[n[l]++] = *t;
	}
	line[0][n[0]] = 0;
	line[1][n[1]] = 0;
	marked(line[0], 0, 3, 1);
	marked(line[1], 0, 21, 1);
	marked("a+b: together   a, b: one after the other", 0, 39, 1);   /* (gray, as the signs in the rows) */
}

/* Previous / Next: enabled as the pages allow (every paint) */
static void moves_parts(WMtWindow *dialog)
{
	WMtWindow *prev = WMrDialog_GetItemByID(dialog, ID_MAIN_PREV), *next = WMrDialog_GetItemByID(dialog, ID_MAIN_NEXT);
	if (prev) WMrWindow_SetEnabled(prev, g_move_page > 0);
	if (next) WMrWindow_SetEnabled(next, g_move_page + 1 < g_move_pages);
}

/* ---- The dialog ----------------------------------------------------------------------------- */

static const u32 g_part_ids[6] = { ID_MAIN_PREV, ID_MAIN_NEXT, ID_SUB_AREA, ID_SUB_OUTLINE, ID_SUB_PREV, ID_SUB_NEXT };
static const u32 g_page_ids[PAGES][9] = {
	{ 0 },
	{ ID_MAP_LIST, ID_V_RESTART, ID_V_RESYNC, ID_V_SCORE, ID_V_SCORE_GO, ID_V_TIME, ID_V_TIME_GO, 0 },
	{ ID_A_NAME, ID_A_MOTD, ID_A_PLAYERS, ID_A_TIME, ID_A_SCORE, ID_A_MUTATORS, ID_A_APPLY, ID_A_RESTART, 0 },
	{ ID_INFO_LIST, 0 },
};
static int g_tab_off[PAGES];       /* a Multiplayer tab that can't be used here (gray, disabled) */
static int g_join_state = -1;      /* Join and Spectate as last enabled: 1 this PC's player watches (Join usable), 0 plays */

/* Every paint: Join usable while this PC's player watches, Spectate while it plays */
static void join_paint(WMtWindow *dialog)
{
	WMtWindow *join = WMrDialog_GetItemByID(dialog, ID_JOIN), *spect = WMrDialog_GetItemByID(dialog, ID_SPECTATE);
	NetHud h;
	int watching;
	if (!join || !spect) return;
	net_hud(&h);
	watching = spectator(&h, h.local_player) || players_spectate_wanted();
	if (watching == g_join_state) return;
	g_join_state = watching;
	WMrWindow_SetEnabled(join, watching);
	WMrWindow_SetEnabled(spect, !watching);
}

/* The stock page's parts as the stock proc left them (after its init and every command it had) */
static void parts_snapshot(WMtWindow *dialog)
{
	for (u32 i = 0; i < 6; i++) {
		WMtWindow *w = WMrDialog_GetItemByID(dialog, g_part_ids[i]);
		g_part_want[i] = w && WIN_VISIBLE(w);
	}
	g_have_parts = 1;
}

/* ...put back before the stock proc gets a command, so it sees its own page */
static void parts_restore(WMtWindow *dialog)
{
	if (!g_have_parts) return;
	for (u32 i = 0; i < 6; i++) set_vis_id(dialog, g_part_ids[i], g_part_want[i]);
}

/* Every paint: the stock page's parts (Codex) or none (Multiplayer), the sub area for a vote or a note, and
 * Yes / No where Previous and Next are while this PC's player may vote */
static void parts_apply(WMtWindow *dialog)
{
	NetVote v;
	int vote = net_vote(&v), note = !vote && note_on(), buttons = vote && v.state == NET_VOTE_OPEN && v.may;

	for (u32 i = 0; i < 6; i++) {
		u32 id = g_part_ids[i];
		int on = g_sec == SEC_CODEX && g_part_want[i];
		if (vote || note) {
			if (id == ID_SUB_AREA || id == ID_SUB_OUTLINE) on = 1;
			else if (id == ID_SUB_PREV || id == ID_SUB_NEXT) on = 0;
		}
		if (buttons && (id == ID_MAIN_PREV || id == ID_MAIN_NEXT)) on = 0;
		set_vis_id(dialog, id, on);
	}
	set_vis(g_vote_yes, buttons);
	set_vis(g_vote_no, buttons);
	if (buttons) {   /* this PC's answer in white */
		tab_shade(g_vote_yes, v.mine == 1 || WMrButton_IsHighlighted(g_vote_yes) ? WHITE : UI_ORANGE);
		tab_shade(g_vote_no, v.mine == 2 || WMrButton_IsHighlighted(g_vote_no) ? WHITE : UI_ORANGE);
	}
}

/* Every paint: the tabs and each page's windows shown or hidden by section and page */
static void pages_apply(WMtWindow *dialog)
{
	int mp = g_sec == SEC_MP;
	for (int p = 0; p < PAGES; p++)
		for (u32 i = 0; g_page_ids[p][i]; i++) set_vis_id(dialog, g_page_ids[p][i], mp && g_page == p);
	for (u32 id = ID_OBJECTIVE; id <= ID_HELP; id++) set_vis_id(dialog, id, !mp);
	for (u32 p = 0; p < PAGES; p++) set_vis_id(dialog, ID_BOARD + p, mp);
	if (!mp || g_page != PAGE_BOARD)
		for (int who = 0; who < NET_SLOTS; who++) set_vis(g_mute[who], 0);
	if (WMgFocus && WIN_PARENT(WMgFocus) == dialog && !WIN_VISIBLE(WMgFocus)) {   /* (a hidden page's field keeps no keys) */
		WMtWindow *tab = WMrDialog_GetItemByID(dialog, mp ? ID_BOARD + (u32)g_page : ID_SEC_CODEX);
		if (tab) WMrWindow_SetFocus(tab);
	}
}

/* A tab's text color, as the stock paint sets it (font info +8) */
static void tab_shade(WMtWindow *w, u32 shade)
{
	u32 info[4];
	if (!w || ((u32 *)WIN_FONTINFO(w))[2] == shade) return;
	memcpy(info, WIN_FONTINFO(w), sizeof info);
	info[2] = shade;
	WMrWindow_SetFontInfo(w, info);
}

/* After the stock paint: Arklite's tabs white when theirs is up or under the mouse, gray when they can't be used */
static void tabs_paint(WMtWindow *dialog)
{
	WMtWindow *w;
	for (u32 s = 0; s < 2; s++)
		if ((w = WMrDialog_GetItemByID(dialog, ID_SEC_MP + s)))
			tab_shade(w, (u32)g_sec == s || WMrButton_IsHighlighted(w) ? WHITE : UI_ORANGE);
	for (u32 p = 0; p < PAGES; p++)
		if ((w = WMrDialog_GetItemByID(dialog, ID_BOARD + p)))
			tab_shade(w, g_tab_off[p] ? UI_GRAY : (u32)g_page == p || WMrButton_IsHighlighted(w) ? WHITE : UI_ORANGE);
}

static void show_page(WMtWindow *dialog, int page)
{
	if (page < 0 || page >= PAGES || g_tab_off[page]) {
		WMrDialog_CheckRadio(dialog, ID_BOARD, ID_INFO, ID_BOARD + (u32)g_page);   /* (a click toggled it) */
		return;
	}
	g_page = page;
	WMrDialog_CheckRadio(dialog, ID_BOARD, ID_INFO, ID_BOARD + (u32)page);
	if (page == PAGE_INFO) g_info_fresh = 1, g_info_known = 0;
	if (page == PAGE_ADMIN) admin_msg("", WHITE);
	pages_apply(dialog);
	parts_apply(dialog);
}

static void show_section(WMtWindow *dialog, int sec)
{
	g_sec = sec;
	WMrDialog_CheckRadio(dialog, ID_SEC_MP, ID_SEC_CODEX, sec == SEC_MP ? ID_SEC_MP : ID_SEC_CODEX);
	pages_apply(dialog);
	if (sec == SEC_CODEX) {   /* the stock page's tab clicked again for the stock proc: it shows that page's parts */
		u32 page = ONgHelpPage >= 1 && ONgHelpPage <= 5 ? ONgHelpPage : 1, id = ID_OBJECTIVE + page - 1;
		WMtWindow *tab = WMrDialog_GetItemByID(dialog, id);
		parts_restore(dialog);
		g_stock(dialog, WMcMessage_Command, id | WMcNotify_Click << 16, (u32)tab);
		WMrDialog_CheckRadio(dialog, ID_OBJECTIVE, ID_HELP, id);
		parts_snapshot(dialog);
	} else {
		WMrDialog_CheckRadio(dialog, ID_BOARD, ID_INFO, ID_BOARD + (u32)g_page);
	}
	parts_apply(dialog);
}

static void mute_init(WMtWindow *dialog, WMtWindow *objective)
{
	for (int who = 0; who < NET_SLOTS; who++) {
		g_mute[who] = ui_add(dialog, objective, objective, WMcClass_CheckBox, 0x10000, "Mute", ID_MUTE + who,
		                     AREA_X + COL_MUTE, AREA_Y + ROWS_Y, MUTE_W, BOARD_ROW_H);
		if (g_mute[who]) WMrWindow_SetVisible(g_mute[who], 0);
	}
}

static void votes_init(WMtWindow *dialog, WMtWindow *objective, WMtWindow *prev, WMtWindow *font)
{
	NetHud h;
	char t[16];
	int lw = ui_text_width("Score limit:"), tw = ui_text_width("Time limit:"), fx, gx;

	net_hud(&h);
	if (tw > lw) lw = tw;
	fx = VOPT_X + lw + 6;
	gx = fx + VOPT_FIELD_W + 4;
	ui_add(dialog, objective, font, WMcClass_ListBox, LBcStyle_Strings | LBcStyle_OwnerDraw | LBcStyle_ScrollBar, "", ID_MAP_LIST,
	       VLIST_X, VLIST_Y, VLIST_W, VLIST_H);
	ui_add(dialog, objective, prev, 0, ~0u, "Restart", ID_V_RESTART, VBUTTON_X, VRESTART_Y, TAB_W, TAB_H);
	ui_add(dialog, objective, prev, 0, ~0u, "Resync", ID_V_RESYNC, VBUTTON_X, VRESYNC_Y, TAB_W, TAB_H);
	fmt(t, "%d", h.score_limit);
	ui_field_integer(dialog, objective, font, ID_V_SCORE, fx, VOPT_Y, VOPT_FIELD_W, 4, t, -NET_SCORE_LIMIT_MAX, NET_SCORE_LIMIT_MAX);
	ui_box_button(dialog, objective, prev, "Vote", ID_V_SCORE_GO, gx, VOPT_Y - 1, VOPT_GO_W, VOPT_GO_H);
	fmt(t, "%u", h.time_limit);
	ui_field_integer(dialog, objective, font, ID_V_TIME, fx, VOPT_Y + VOPT_STEP, VOPT_FIELD_W, 3, t, 0, NET_TIME_LIMIT_MAX);
	ui_box_button(dialog, objective, prev, "Vote", ID_V_TIME_GO, gx, VOPT_Y + VOPT_STEP - 1, VOPT_GO_W, VOPT_GO_H);
	if (gx + VOPT_GO_W > AREA_X + AREA_W) log_msg("F1 screen: Game Options' Vote buttons end at %d, past the area's %d", gx + VOPT_GO_W, AREA_X + AREA_W);
	g_maps = 0;
	g_nmaps = -2;
	g_maps_key = 0;
}

/* The Admin page's fields from the server's settings: as the screen opens, and when the host makes this PC's player an admin */
static void admin_fill(WMtWindow *dialog, const NetAdmin *a)
{
	char t[3][16];
	const char *v[ADM_FIELDS] = { a->name, a->motd, t[0], t[1], t[2] };
	WMtWindow *e;

	fmt(t[0], "%u", a->max_players);
	fmt(t[1], "%u", a->time_limit);
	fmt(t[2], "%d", a->score_limit);
	for (u32 k = 0; k < ADM_FIELDS; k++)
		if ((e = WMrDialog_GetItemByID(dialog, ID_A_NAME + k))) ui_field_set_text(e, v[k]);
	g_adm_rules = a->rules;
	admin_put_all(dialog);
	admin_msg("", WHITE);
}

/* Built in every network game: the host can make this PC's player an admin while the screen is up (admin_paint) */
static void admin_init(WMtWindow *dialog, WMtWindow *objective, WMtWindow *prev, WMtWindow *font, const NetAdmin *a)
{
	int w = AREA_X + AREA_W - ADM_FIELD_X;

	ui_field_text(dialog, objective, font, ID_A_NAME, ADM_FIELD_X, ADM_Y, w, NET_SERVER_NAME_MAX - 1, "");
	ui_field_text(dialog, objective, font, ID_A_MOTD, ADM_FIELD_X, ADM_Y + ADM_STEP, w, NET_MOTD_MAX - 1, "");
	ui_field_integer(dialog, objective, font, ID_A_PLAYERS, ADM_FIELD_X, ADM_Y + 2 * ADM_STEP, 40, 1, "", 2, NET_PLAYERS_MAX);
	ui_field_integer(dialog, objective, font, ID_A_TIME, ADM_FIELD_X, ADM_Y + 3 * ADM_STEP, 40, 3, "", 0, NET_TIME_LIMIT_MAX);
	ui_field_integer(dialog, objective, font, ID_A_SCORE, ADM_FIELD_X, ADM_Y + 4 * ADM_STEP, 40, 4, "", -NET_SCORE_LIMIT_MAX,
	                 NET_SCORE_LIMIT_MAX);
	ui_add(dialog, objective, prev, 0, ~0u, "Mutators", ID_A_MUTATORS, AREA_X, ADM_MUT_Y, TAB_W, TAB_H);
	ui_add(dialog, objective, prev, 0, ~0u, "Apply", ID_A_APPLY, AREA_X, ADM_BUTTON_Y, TAB_W, TAB_H);
	ui_add(dialog, objective, prev, 0, ~0u, "Restart", ID_A_RESTART, AREA_X + AREA_W - TAB_W, ADM_BUTTON_Y, TAB_W, TAB_H);
	admin_fill(dialog, a);
}

/* Every paint: the Admin tab follows this PC's admin rights, given or taken while the screen is up */
static void admin_paint(WMtWindow *dialog)
{
	WMtWindow *tab = WMrDialog_GetItemByID(dialog, ID_ADMIN);
	NetAdmin a;
	int admin = net_admin_get(&a) != 0;

	if (!tab || admin == !g_tab_off[PAGE_ADMIN]) return;
	log_msg("F1 screen: the Admin tab %s (this PC's player %s an admin)", admin ? "on" : "off", admin ? "is now" : "is no longer");
	g_tab_off[PAGE_ADMIN] = !admin;
	WMrWindow_SetEnabled(tab, admin);
	if (admin) admin_fill(dialog, &a);
	else if (g_page == PAGE_ADMIN) show_page(dialog, PAGE_BOARD);
}

static void mp_init(WMtWindow *dialog)
{
	static const char *const tabs[PAGES] = { "Scoreboard", "Call Vote", "Admin", "Server Info" };
	WMtWindow *objective = WMrDialog_GetItemByID(dialog, ID_OBJECTIVE), *prev = WMrDialog_GetItemByID(dialog, ID_MAIN_PREV);
	WMtWindow *close = WMrDialog_GetItemByID(dialog, WMcDialogItem_Cancel), *font, *w;
	int cx = 485, cy = TAB_Y, cw = TAB_W, ch = TAB_H, net = networked(), admin;
	NetAdmin a;

	if (!objective || WIN_Y(objective) != TAB_Y || !prev) {
		log_msg("F1 screen: the Objective or Previous button isn't where it was: the stock screen");
		return;
	}
	g_dialog = dialog;
	/* the stock tabs TAB_STEP apart; the Multiplayer section's in the same places */
	for (u32 k = 0; k < 5; k++)
		if ((w = WMrDialog_GetItemByID(dialog, ID_OBJECTIVE + k))) ui_set_frame(w, WIN_X(w), TAB_Y + (int)k * TAB_STEP, WIN_W(w), WIN_H(w));
	for (u32 p = 0; p < PAGES; p++) ui_add(dialog, objective, objective, 0, ~0u, tabs[p], ID_BOARD + p, TAB_X, TAB_Y + (int)p * TAB_STEP, TAB_W, TAB_H);
	admin = net_admin_get(&a);
	g_tab_off[PAGE_BOARD] = 0;
	g_tab_off[PAGE_VOTES] = g_tab_off[PAGE_INFO] = !net;
	g_tab_off[PAGE_ADMIN] = !admin;
	for (u32 p = 0; p < PAGES; p++)
		if (g_tab_off[p] && (w = WMrDialog_GetItemByID(dialog, ID_BOARD + p))) WMrWindow_SetEnabled(w, 0);
	/* the sections under Close, its size */
	if (close) cx = WIN_X(close), cy = WIN_Y(close), cw = WIN_W(close), ch = WIN_H(close);
	log_msg("F1 screen: Close %s at %d,%d %dx%d; the sections under it", close ? "found" : "not found, as if", cx, cy, cw, ch);
	ui_add(dialog, objective, objective, 0, ~0u, "Multiplayer", ID_SEC_MP, cx, cy + TAB_STEP, cw, ch);
	ui_add(dialog, objective, objective, 0, ~0u, "Codex", ID_SEC_CODEX, cx, cy + 2 * TAB_STEP, cw, ch);
	if (net) {   /* /join and /spectate, in both sections; the one that can't be used gray (join_paint) */
		ui_add(dialog, objective, prev, 0, ~0u, "Join", ID_JOIN, cx, JOIN_Y, cw, ch);
		ui_add(dialog, objective, prev, 0, ~0u, "Spectate", ID_SPECTATE, cx, SPECTATE_Y, cw, ch);
		g_join_state = -1;
	}
	if ((w = WMrDialog_GetItemByID(dialog, ID_DIARY))) WMrWindow_SetTitle(w, "Move List", 0x100);   /* (see the top) */
	g_move_page = 0;
	/* Yes and No where Previous and Next are, the same size */
	g_vote_yes = ui_add(dialog, objective, prev, 0, ~0u, "Yes", ID_VOTE_YES, 165, 420, 130, 40);
	g_vote_no = ui_add(dialog, objective, prev, 0, ~0u, "No", ID_VOTE_NO, 365, 420, 130, 40);
	set_vis(g_vote_yes, 0);
	set_vis(g_vote_no, 0);
	mute_init(dialog, objective);
	if (net) {   /* the pages' windows: their fonts from a label's (a button's flags would give a list a box) */
		font = ui_label(dialog, objective, objective, "", AREA_X, AREA_Y, 10, 20, UI_LEFT);
		if (font) WMrWindow_SetVisible(font, 0);
		ui_small_buttons_end();
		ui_fields_begin(dialog, WMrMessage_Send(dialog, WMcMessage_GetDefaultID, 0, 0));
		if (font) votes_init(dialog, objective, prev, font);
		if (font) admin_init(dialog, objective, prev, font, &a);
		ui_info_list(dialog, objective, objective, ID_INFO_LIST, AREA_X, AREA_Y, AREA_W, AREA_H);
		net_vote_maps_refresh();
		map_preview_forget();
	}
	parts_snapshot(dialog);
	g_ticker_t0 = GetTickCount();
	g_note_until = 0;
	g_page = PAGE_BOARD;
	show_section(dialog, SEC_MP);
}

/* The owner draw's context set up for text_at, in area's font */
static void draw_begin(u32 p2)
{
	WMtWindow *area = *(WMtWindow *const *)(p2 + 4);
	g_dc = *(void *const *)p2;
	DCrSetFont(WIN_FONTINFO(area));
	DCrSetTextAlign(1);
	g_ascent = (int)(DCrFont_Ascent() & 0xffff);
	text_multibyte_begin();   /* names beyond ASCII (text.c), the legend's arrows */
}

static void end_screen(void)
{
	if (g_dialog) {
		ui_fields_end();
		ui_small_buttons_end();
		ui_info_list_end();
	}
	g_dialog = 0;
	g_have_parts = 0;
	memset(g_mute, 0, sizeof g_mute);
	g_vote_yes = g_vote_no = 0;
}

static u8 ONI_FC help_proc(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	u32 id = p1 & 0xffff, code = p1 >> 16, draw_id = p2 ? *(const u16 *)(p2 + 8) : 0;
	u8 r;

	if (msg == WMcMessage_InitDialog) {
		end_screen();
		r = g_stock(dialog, msg, p1, p2);
		if (board_wanted()) mp_init(dialog);
		return r;
	}
	if (msg == WMcMessage_Destroy) {
		end_screen();
		return g_stock(dialog, msg, p1, p2);
	}
	if (!g_dialog || dialog != g_dialog) return g_stock(dialog, msg, p1, p2);

	if (msg == WMcMessage_Command) {
		if (id == ID_MAP_LIST) {   /* a double click calls the vote */
			if (code == WMcNotify_DoubleClick) vote_map(dialog);
			return 1;
		}
		if ((id >= ID_BOARD && id <= ID_INFO) || (id >= ID_SEC_MP && id <= ID_SPECTATE) || id == ID_VOTE_YES || id == ID_VOTE_NO ||
		    (id >= ID_V_RESTART && id <= ID_V_TIME_GO) || (id >= ID_A_NAME && id <= ID_A_RESTART) || id == ID_INFO_LIST ||
		    (id >= ID_MUTE && id < ID_MUTE + NET_SLOTS)) {
			if (code != WMcNotify_Click) return 1;   /* (the fields' keys, a list's selection) */
			if (id >= ID_BOARD && id <= ID_INFO) show_page(dialog, (int)(id - ID_BOARD));
			else if (id == ID_SEC_MP || id == ID_SEC_CODEX) show_section(dialog, id == ID_SEC_MP ? SEC_MP : SEC_CODEX);
			else if (id == ID_JOIN || id == ID_SPECTATE) {
				log_msg("F1 screen: %s", id == ID_JOIN ? "Join" : "Spectate");
				chat_spectate(id == ID_SPECTATE);
			}
			else if (id == ID_VOTE_YES || id == ID_VOTE_NO) {
				const char *err = net_vote_cast(id == ID_VOTE_YES);
				if (err) log_msg("F1 screen: %s", err);
			} else if (id >= ID_MUTE) chat_set_muted((int)(id - ID_MUTE), !chat_muted((int)(id - ID_MUTE)));
			else if (id == ID_V_RESTART) call_vote("restart");
			else if (id == ID_V_RESYNC) call_vote("resync");
			else if (id == ID_V_SCORE_GO || id == ID_V_TIME_GO) vote_limit(dialog, id == ID_V_SCORE_GO);
			else if (id == ID_A_MUTATORS) {
				u32 rules = g_adm_rules;
				if (mp_menu_mutators(&rules) && rules != g_adm_rules) {
					g_adm_rules = rules;
					admin_msg("Apply to keep the new mutators.", UI_ORANGE);
				}
			} else if (id == ID_A_APPLY) admin_apply(dialog);
			else if (id == ID_A_RESTART) admin_restart();
			return 1;
		}
		if (code == WMcNotify_Click && (id == ID_MAIN_PREV || id == ID_MAIN_NEXT) && moves_shown()) {   /* the Move List's pages */
			if (id == ID_MAIN_PREV && g_move_page > 0) g_move_page--;
			if (id == ID_MAIN_NEXT && g_move_page + 1 < g_move_pages) g_move_page++;
			moves_parts(dialog);
			return 1;
		}
		if (code == WMcNotify_Click && id == ID_DIARY) g_move_page = 0;
		/* the stock proc's own (its tabs, Previous / Next, Close): it sees its page's parts as it left them */
		if (g_sec == SEC_CODEX) parts_restore(dialog);
		r = g_stock(dialog, msg, p1, p2);
		if (g_dialog == dialog && g_sec == SEC_CODEX) parts_snapshot(dialog);
		return r;
	}
	if (msg == WMcMessage_Paint) {
		r = g_stock(dialog, msg, p1, p2);
		if (g_dialog != dialog) return r;
		if (g_sec == SEC_MP && g_page == PAGE_VOTES) votes_fill(dialog);
		if (g_sec == SEC_MP && g_page == PAGE_INFO) info_paint();
		admin_paint(dialog);
		tabs_paint(dialog);
		join_paint(dialog);
		pages_apply(dialog);
		parts_apply(dialog);
		ui_fields_frame();   /* Enter belongs to the field being edited */
		if (moves_shown()) moves_parts(dialog);
		return r;
	}
	if (msg != WMcMessage_OwnerDraw || !p2) return g_stock(dialog, msg, p1, p2);
	if (draw_id == ID_MAP_LIST) {   /* the map on now in gray */
		u32 i = *(const u32 *)(p2 + 0x1c);
		int gray = i >= (u32)(g_nmaps > 0 ? g_nmaps : 0) || !g_maps || map_is_current(&g_maps[i]);
		return (u8)ui_list_draw_row(p2, gray ? UI_GRAY : UI_ORANGE);
	}
	if (draw_id == ID_INFO_LIST) return (u8)ui_info_draw_row(p2);
	if (draw_id == ID_SUB_AREA) {   /* a vote, a note, the Move List's legend, or the stock page's text */
		NetVote v;
		int vote = net_vote(&v);
		if (vote || note_on() || moves_shown()) {
			draw_begin(p2);
			if (vote) draw_vote();
			else if (note_on()) draw_note();
			else draw_moves_legend();
			text_multibyte_end();
			return 1;
		}
		return g_sec == SEC_MP ? 1 : g_stock(dialog, msg, p1, p2);
	}
	if (draw_id == ID_MAIN_AREA) {
		if (g_sec == SEC_CODEX && ONgHelpPage != HELP_PAGE_DIARY) {   /* the stock page (Objective: and the match's goal) */
			r = g_stock(dialog, msg, p1, p2);
			if (ONgHelpPage != 1) return r;
		} else {
			r = 1;
		}
		draw_begin(p2);
		if (g_sec == SEC_CODEX) {
			if (ONgHelpPage == HELP_PAGE_DIARY) draw_moves();
			else draw_goal();
		} else if (g_page == PAGE_BOARD) draw_board();
		else if (g_page == PAGE_VOTES) draw_votes_page();
		else if (g_page == PAGE_ADMIN) draw_admin_page();
		else if (!g_info_known) text_at("Asking the server...", 0, 0, UI_LEFT, UI_ORANGE, AREA_W);
		text_multibyte_end();
		return r;
	}
	return g_stock(dialog, msg, p1, p2);
}

void mp_board_install(void)
{
	g_stock = (WMtDialogProc)ONrHelp_Proc;
	if (patch_push_imm32(ONcHelp_ProcPush, ONrHelp_Proc, (u32)help_proc))
		log_msg("F1 screen: Multiplayer and Codex in multiplayer games");
}
