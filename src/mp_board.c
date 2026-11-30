/* The F1 screen in multiplayer games: a Scoreboard tab, and the match's goal on the Objective tab.
 *
 * F1 opens Oni's pause screen (dialog 0x46, "Pause Screen", 640x480; 0x5018c0 runs it from the
 * main loop when gs+0x138 is set). In a multiplayer game it runs live (live_menu.c) and net.c
 * sets that flag itself, since the F1 action bit is kept out of the shared input. Its proc
 * (0x501990, pushed at 0x501932) is wrapped here:
 *   - msg 0x3d (init): after the stock init (Objective page, radio 101..105 checked by 0x468bb0,
 *     prev/next 106/107 and the sub area 111 with its outline 120 shown), a Scoreboard button
 *     (id 100, a copy of Objective) goes where Objective was (25,15) and the five stock tab
 *     buttons move 60 px down (Help ends at 355; the sub area's buttons start at x 165). The
 *     Scoreboard tab is the one shown first.
 *   - msg 0x17 (command): 100 shows the scoreboard; 101..105 leave it (the stock proc then shows
 *     its page and puts back the prev/next buttons and the sub area); 200 + player toggles that
 *     player's Mute box.
 *   - msg 0x36 (owner draw, p2 = {draw context, window, id u16}): main area 110 (175,30 310x260,
 *     coordinates from its top left) draws the scoreboard while it's up. On the Objective page
 *     the stock text (the level's objectives, often none on a multiplayer map: *0x5ecfb0 counts
 *     them) is drawn first, then the match's goal in one sentence, under the objectives at the
 *     area's bottom, or at its top when there are none.
 * The page state is the dialog's data, 0x5ed0f8 (+0 the page, 1..5; +0x10 the objectives).
 *
 *   - msg 0x2b (paint): the stock paint (0x502ef0) colors tabs 101..105 every frame, white for
 *     the stock page and the one under the mouse (0x46b530), orange otherwise (blinking for a
 *     page with news). After it the Scoreboard tab gets the same rule, and while the Scoreboard
 *     is up the stock page's tab (still Objective's, say) goes orange.
 *
 * Scoreboard: on top, the time left (in the lobby the time limit) and the score limit on one
 * row; then Player (the host marked; best score first, ties in slot order), Score, Ping (each player's last round trip to the host,
 * match only; on a joiner the host's row has its own) and a Mute box (chat.c) for every other
 * player of a network game; players who left in blue with "(left)" after the name, no ping and no Mute box (their
 * score stays on the board); under them, when anyone watches
 * (/spectate), a Spectator list with Ping and Chat (no score); then the result once the match is
 * over. This PC's player in white, the others orange.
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
 * A vote (net.c "Votes"): while one is on, or its result for a moment, the stock sub area (111,
 * with its outline 120; hidden on the Scoreboard otherwise) shows it in two lines, and Yes / No
 * buttons (copies of the stock Previous, 130x40) stand where Previous and Next are on the stock
 * pages, while this PC's player may vote. */
#include "arklite.h"

void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

#define ONcHelp_ProcPush        0x501932   /* push 0x501990 */
#define ONrHelp_Proc            0x501990
#define WMrDialog_CheckRadio    ((void (ONI_FC *)(WMtWindow *, u32, u32, u32))0x468bb0)   /* first, last, checked */
#define DCrDrawText             ((void (ONI_FC *)(void *, const char *, u32, short *))0x469f40)
#define DCrSetTextColor         ((void (ONI_FC *)(u32))0x46a5c0)
#define DCrSetTextAlign         ((void (ONI_FC *)(u32))0x46a5b0)
#define DCrSetFont              ((void (ONI_FC *)(const void *))0x46a570)
#define DCrFont_Ascent          ((u32 (ONI_FC *)(void))0x46a350)
#define WMrButton_IsHighlighted ((u8 (ONI_FC *)(WMtWindow *))0x46b530)   /* under the mouse */
#define ONgHelpPage             (*(u32 *)0x5ed0f8)
#define ONgHelpObjectives       (*(void **)(0x5ed0f8 + 0x10))
#define ONgObjectiveCount       (*(short *)0x5ecfb0)
#define WMrWindow_SetEnabled    ((u8 (ONI_FC *)(WMtWindow *, u32))0x475580)   /* DL: enabled */
#define HELP_PAGE_DIARY         4

#define WMcMessage_Destroy      0x13
#define WMcMessage_Paint        0x2b
#define WMcMessage_OwnerDraw    0x36
enum { ID_BOARD = 100, ID_OBJECTIVE, ID_ITEMS, ID_WEAPONS, ID_DIARY, ID_HELP, ID_MAIN_PREV, ID_MAIN_NEXT,
       ID_MAIN_AREA = 110, ID_SUB_AREA, ID_SUB_PREV, ID_SUB_NEXT, ID_SUB_OUTLINE = 120, ID_VOTE_YES = 130, ID_VOTE_NO,
       ID_MUTE = 200 };
#define TAB_STEP        60
#define AREA_X          175        /* the main area, in the dialog */
#define AREA_Y          30
#define AREA_W          310
#define AREA_H          260
#define ROW_H           22
#define HEADER_Y        30         /* the column names, under the limits' row */
#define ROWS_Y          54         /* the first player's row, under the header */
#define COL_SCORE       195        /* right edges */
#define COL_PING        245
#define COL_MUTE        255        /* the Mute box's left */
#define MUTE_W          55
#define WHITE           0xffffffffu

static WMtDialogProc g_stock;
static int g_board;                /* the Scoreboard tab is up */
static WMtWindow *g_mute[NET_SLOTS];
static WMtWindow *g_vote_yes, *g_vote_no;
static void tab_shade(WMtWindow *w, u32 shade);

static int board_wanted(void)
{
	NetHud h;
	net_hud(&h);
	return h.state != NETHUD_OFF || (multiplayer_active() && multiplayer_map());
}

/* The players listed: a network game's (those who left too, in a match), or the ones on this PC */
static int listed(const NetHud *h, int who)
{
	if (h->state == NETHUD_OFF) return players_char(who) != 0;
	return who == h->local_player || ((h->present | h->gone | h->spectators) >> who & 1);
}

/* In the Spectator list: the host's /spectate, or a spectator's place (net.c "Spectators") */
static int spectator(const NetHud *h, int who) { return players_spectating(who) || (h->spectators >> who & 1); }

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

/* One row of a list at y: name (the host marked), the score (players only), ping and the Mute box. The row is in the
 * area at ax, ay of the dialog (the main one, or the sub area for the spectators below: see draw_board); a spectator
 * there says "(spectator)" after the name (spect_tag) */
static void draw_row(const NetHud *h, int who, int y, int score, int ax, int ay, int spect_tag)
{
	WMtWindow *box = g_mute[who];
	u32 color = h->state != NETHUD_OFF && who == h->local_player ? WHITE : (h->gone >> who & 1) ? UI_BLUE : UI_ORANGE;
	char line[32];

	int gone = h->state != NETHUD_OFF && (h->gone >> who & 1);
	if (h->state != NETHUD_OFF && (who == 0 || gone || spect_tag)) {   /* the host plays player 1; a player who left says so */
		const char *tag = gone ? "(left)" : spect_tag ? "(spectator)" : "(host)";
		char fit[64];
		int tw = ui_text_width(tag);
		ui_fit(fit, sizeof fit, mp_name(who), COL_SCORE - 60 - tw - 6);
		text_at(fit, 0, y, UI_LEFT, color, COL_SCORE - 60);
		text_at(tag, ui_text_width(fit) + 6, y, UI_LEFT, UI_BLUE, tw);
	} else {
		text_at(mp_name(who), 0, y, UI_LEFT, color, COL_SCORE - 60);
	}
	if (score) {
		fmt(line, "%d", players_score(who));
		text_at(line, COL_SCORE, y, UI_RIGHT, color, 60);
	}
	if (h->state == NETHUD_OFF) return;
	if (who != h->local_player && !gone && h->ping_ms[who] >= 0) fmt(line, "%d", h->ping_ms[who]);
	else str_cpy(line, sizeof line, "-");
	text_at(line, COL_PING, y, UI_RIGHT, color, 45);
	if (box && who != h->local_player && !gone) {
		ui_set_frame(box, ax + COL_MUTE, ay + y, MUTE_W, 20);
		WMrCheckBox_SetCheck(box, chat_muted(who));
	}
}

/* A list's column names at y: Player (Score, Ping, Chat) or Spectator (Ping, Chat) */
static void draw_header(const NetHud *h, const char *title, int y, int score)
{
	text_at(title, 0, y, UI_LEFT, UI_BLUE, 150);
	if (score) text_at("Score", COL_SCORE, y, UI_RIGHT, UI_BLUE, 60);
	if (h->state != NETHUD_OFF) {
		text_at("Ping", COL_PING, y, UI_RIGHT, UI_BLUE, 45);
		text_at("Chat", COL_MUTE, y, UI_LEFT, UI_BLUE, AREA_W - COL_MUTE);
	}
}

/* The spectators below (user, 2026-11-30): the main area (260 high, 22 a row) holds 8 players' rows, but not a
 * Spectator list and the line under them too. When it can't hold them all, the players stay as they are and the
 * spectators go to the sub area under it (310x60, hidden on the Scoreboard otherwise): a row each (SUB_ROW_H), with
 * "(spectator)" after the name, the ping and the Mute box, while no vote is shown there (a vote takes the sub area;
 * the spectators come back after it). With 4 players and 3 spectators the main area holds them as before. */
#define SUB_ROW_H       20
static int g_spect_below;          /* draw_board: the spectators are the sub area's (vote_parts shows it) */
static int g_sub_x, g_sub_y;       /* the sub area's place in the dialog (board_init) */

/* The warm-up's or the match result's line under the lists, at y: the whole sentence, the warm-up's short one when it
 * doesn't fit, nothing when neither does; draw 0: only says whether it fits (1) */
static int draw_below_lists(const NetHud *h, int y, int draw)
{
	char line[96];
	if (h->state == NETHUD_LOBBY || h->state == NETHUD_STARTING || h->warmup) {
		fmt(line, "Warm-up: the match starts when enough players are ready (%s).", ak_text(AK_READY));
		if (y + text_wrapped(line, y, WHITE, 0) * ROW_H <= AREA_H) {
			if (draw) text_wrapped(line, y, WHITE, 1);
			return 1;
		}
		fmt(line, "Warm-up: %s when ready.", ak_text(AK_READY));
		if (y + text_wrapped(line, y, WHITE, 0) * ROW_H > AREA_H) return 0;
		if (draw) text_wrapped(line, y, WHITE, 1);
		return 1;
	}
	if (h->state != NETHUD_OFF && h->over) {
		int w = players_winner(h->present);
		if (y + ROW_H > AREA_H) return 0;
		if (!draw) return 1;
		if (w < 0) str_cpy(line, sizeof line, "Match over: a draw!");
		else fmt(line, "Match over: %s wins!", mp_name(w));
		text_at(line, 0, y, UI_LEFT, WHITE, AREA_W);
	}
	return 1;
}

static void draw_board(void)
{
	NetHud h;
	int row = 0, y, nspect = 0, below, vote_on;
	u32 shown = 0;
	NetVote v;

	net_hud(&h);
	draw_limits(&h);
	/* players, then (when anyone watches: /spectate) the spectators in a list of their own */
	draw_header(&h, "Player", HEADER_Y, 1);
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
			draw_row(&h, order[i], ROWS_Y + row++ * ROW_H, 1, AREA_X, AREA_Y, 0);
			shown |= 1u << order[i];
		}
	}
	/* the main area holds the Spectator list and the line under it? (see "The spectators below") */
	y = ROWS_Y + (row > 1 ? row : 1) * ROW_H + 10;
	if (nspect) {
		int end = y + (ROWS_Y - HEADER_Y) + nspect * ROW_H, rows = (end - ROWS_Y) / ROW_H;
		below = !draw_below_lists(&h, ROWS_Y + (rows > 2 ? rows : 2) * ROW_H + 14, 0) || end > AREA_H;
	} else {
		below = 0;
	}
	g_spect_below = below;
	vote_on = net_vote(&v);
	if (nspect && !below) {
		draw_header(&h, "Spectator", y, 0);
		y += ROWS_Y - HEADER_Y;
		for (int who = 0; who < NET_SLOTS; who++) {
			if (!listed(&h, who) || !spectator(&h, who)) continue;
			draw_row(&h, who, y, 0, AREA_X, AREA_Y, 0);
			y += ROW_H;
			shown |= 1u << who;
		}
		row = (y - ROWS_Y) / ROW_H;
	} else if (nspect && !vote_on) {   /* their rows are the sub area's (draw_spectators_below): the boxes go there now */
		int k = 0;
		for (int who = 0; who < NET_SLOTS && k * SUB_ROW_H < 60; who++) {
			WMtWindow *box = g_mute[who];
			if (!listed(&h, who) || !spectator(&h, who)) continue;
			if (box) ui_set_frame(box, g_sub_x + COL_MUTE, g_sub_y + k * SUB_ROW_H, MUTE_W, 20);
			shown |= 1u << who;
			k++;
		}
	}
	for (int who = 0; who < NET_SLOTS; who++) {   /* Mute boxes only on listed rows, not this PC's */
		WMtWindow *box = g_mute[who];
		int show = h.state != NETHUD_OFF && (shown >> who & 1) && who != h.local_player && !(h.gone >> who & 1);
		if (box && (WIN_VISIBLE(box) != 0) != show) WMrWindow_SetVisible(box, show);
	}
	draw_below_lists(&h, ROWS_Y + (row > 2 ? row : 2) * ROW_H + 14, 1);
}

/* The spectators' rows in the sub area (from its top left), when they're below (draw_board) and no vote is shown */
static void draw_spectators_below(void)
{
	NetHud h;
	int k = 0;
	net_hud(&h);
	for (int who = 0; who < NET_SLOTS && k * SUB_ROW_H < 60; who++) {
		if (!listed(&h, who) || !spectator(&h, who)) continue;
		draw_row(&h, who, k++ * SUB_ROW_H, 0, g_sub_x, g_sub_y, 1);
	}
}

/* The vote in the sub area (310x60, from its top left) */
static void draw_vote(void)
{
	NetVote v;
	char what[160], line[224];

	if (!net_vote(&v)) return;
	net_vote_what(what, sizeof what, v.kind, v.subject, v.reason);
	if (v.state == NET_VOTE_OPEN) fmt(line, "Vote: %s", what);
	else fmt(line, v.state == NET_VOTE_PASSED ? "Vote passed: %s" : "Vote failed: %s", what);
	text_at(line, 0, 8, UI_LEFT, v.state == NET_VOTE_OPEN ? WHITE : v.state == NET_VOTE_PASSED ? 0xff40ff40u : 0xffff4040u, AREA_W);
	if (v.state == NET_VOTE_OPEN)
		fmt(line, "Yes %d   No %d   of %d   %d s%s", v.yes, v.no, v.voters, (v.ms_left + 999) / 1000,
		    !v.may ? "   (spectators don't vote)" : v.mine == 1 ? "   You: Yes" : v.mine == 2 ? "   You: No" : "");
	else
		fmt(line, "Yes %d   No %d   of %d player%s", v.yes, v.no, v.voters, v.voters == 1 ? "" : "s");
	text_at(line, 0, 32, UI_LEFT, UI_ORANGE, AREA_W);
}

/* The vote's parts shown or not, every frame (paint) */
static void vote_parts(WMtWindow *dialog)
{
	NetVote v;
	int vote = g_board && net_vote(&v), show = vote || (g_board && g_spect_below), buttons = vote && v.state == NET_VOTE_OPEN && v.may;
	WMtWindow *w;

	if (g_board) {   /* (on the stock pages the stock proc has the sub area) */
		static const u32 ids[] = { ID_SUB_AREA, ID_SUB_OUTLINE };
		for (u32 i = 0; i < 2; i++)
			if ((w = WMrDialog_GetItemByID(dialog, ids[i])) && (WIN_VISIBLE(w) != 0) != show) WMrWindow_SetVisible(w, show);
	}
	if (g_vote_yes && (WIN_VISIBLE(g_vote_yes) != 0) != buttons) WMrWindow_SetVisible(g_vote_yes, buttons);
	if (g_vote_no && (WIN_VISIBLE(g_vote_no) != 0) != buttons) WMrWindow_SetVisible(g_vote_no, buttons);
	if (buttons) {   /* this PC's answer in white */
		tab_shade(g_vote_yes, v.mine == 1 || WMrButton_IsHighlighted(g_vote_yes) ? WHITE : UI_ORANGE);
		tab_shade(g_vote_no, v.mine == 2 || WMrButton_IsHighlighted(g_vote_no) ? WHITE : UI_ORANGE);
	}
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

static int moves_shown(void) { return !g_board && ONgHelpPage == HELP_PAGE_DIARY && board_wanted(); }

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

/* The stock pages' Previous/Next buttons and sub area; the stock proc shows them again with its page */
static void hide_stock_page_parts(WMtWindow *dialog)
{
	static const u32 ids[] = { ID_MAIN_PREV, ID_MAIN_NEXT, ID_SUB_AREA, ID_SUB_OUTLINE, ID_SUB_PREV, ID_SUB_NEXT };
	for (u32 i = 0; i < sizeof ids / sizeof *ids; i++) {
		WMtWindow *w = WMrDialog_GetItemByID(dialog, ids[i]);
		if (w) WMrWindow_SetVisible(w, 0);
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

/* After the stock paint: the Scoreboard tab white while it's up or under the mouse, and the
 * stock page's tab orange while the Scoreboard hides that page */
static void board_tab_colors(WMtWindow *dialog)
{
	WMtWindow *board = WMrDialog_GetItemByID(dialog, ID_BOARD), *page;
	if (!board) return;
	tab_shade(board, g_board || WMrButton_IsHighlighted(board) ? WHITE : UI_ORANGE);
	if (g_board && ONgHelpPage >= 1 && ONgHelpPage <= 5 && (page = WMrDialog_GetItemByID(dialog, ID_BOARD + ONgHelpPage)) &&
	    !WMrButton_IsHighlighted(page))
		tab_shade(page, UI_ORANGE);
}

static void board_show(WMtWindow *dialog)
{
	g_board = 1;
	WMrDialog_CheckRadio(dialog, ID_BOARD, ID_HELP, ID_BOARD);
	hide_stock_page_parts(dialog);
}

static void board_init(WMtWindow *dialog)
{
	WMtWindow *objective = WMrDialog_GetItemByID(dialog, ID_OBJECTIVE), *w;

	if (!objective || WIN_Y(objective) != 15) {
		log_msg("F1 screen: the Objective button isn't where it was, no Scoreboard tab");
		return;
	}
	for (u32 id = ID_OBJECTIVE; id <= ID_HELP; id++)
		if ((w = WMrDialog_GetItemByID(dialog, id))) ui_set_frame(w, WIN_X(w), WIN_Y(w) + TAB_STEP, WIN_W(w), WIN_H(w));
	/* after Objective, which comes before the frames in the child list (a window after a frame is
	 * drawn under its dark fill) */
	ui_add(dialog, objective, objective, 0, ~0u, "Scoreboard", ID_BOARD, 25, 15, 130, 40);
	if ((w = WMrDialog_GetItemByID(dialog, ID_DIARY))) WMrWindow_SetTitle(w, "Move List", 0x100);   /* (see the top) */
	g_move_page = 0;
	if ((w = WMrDialog_GetItemByID(dialog, ID_MAIN_PREV))) {   /* where Previous and Next are, the same size */
		g_vote_yes = ui_add(dialog, objective, w, 0, ~0u, "Yes", ID_VOTE_YES, 165, 420, 130, 40);
		g_vote_no = ui_add(dialog, objective, w, 0, ~0u, "No", ID_VOTE_NO, 365, 420, 130, 40);
		if (g_vote_yes) WMrWindow_SetVisible(g_vote_yes, 0);
		if (g_vote_no) WMrWindow_SetVisible(g_vote_no, 0);
	}
	if ((w = WMrDialog_GetItemByID(dialog, ID_SUB_AREA))) g_sub_x = WIN_X(w), g_sub_y = WIN_Y(w);
	else g_sub_x = AREA_X, g_sub_y = AREA_Y + AREA_H;
	for (int who = 0; who < NET_SLOTS; who++) {
		g_mute[who] = ui_add(dialog, objective, objective, WMcClass_CheckBox, 0x10000, "Mute", ID_MUTE + who,
		                     AREA_X + COL_MUTE, AREA_Y + ROWS_Y, MUTE_W, 20);
		if (g_mute[who]) WMrWindow_SetVisible(g_mute[who], 0);
	}
	board_show(dialog);
}

static void mute_hide(void)
{
	for (int who = 0; who < NET_SLOTS; who++)
		if (g_mute[who]) WMrWindow_SetVisible(g_mute[who], 0);
}

static u8 ONI_FC help_proc(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	u32 id = p1 & 0xffff, code = p1 >> 16;
	u8 r;

	if (msg == WMcMessage_InitDialog) {
		g_board = 0;
		memset(g_mute, 0, sizeof g_mute);
		g_vote_yes = g_vote_no = 0;
		r = g_stock(dialog, msg, p1, p2);
		if (board_wanted()) board_init(dialog);
		return r;
	}
	if (msg == WMcMessage_Destroy) {
		g_board = 0;
		memset(g_mute, 0, sizeof g_mute);
		g_vote_yes = g_vote_no = 0;
		return g_stock(dialog, msg, p1, p2);
	}
	if (msg == WMcMessage_Command && code == WMcNotify_Click) {
		if ((id == ID_MAIN_PREV || id == ID_MAIN_NEXT) && moves_shown()) {   /* the Move List's pages, not the Diary's */
			if (id == ID_MAIN_PREV && g_move_page > 0) g_move_page--;
			if (id == ID_MAIN_NEXT && g_move_page + 1 < g_move_pages) g_move_page++;
			moves_parts(dialog);
			return 1;
		}
		if (id == ID_DIARY && board_wanted()) g_move_page = 0;
		if (id == ID_BOARD) {
			board_show(dialog);
			return 1;
		}
		if (id == ID_VOTE_YES || id == ID_VOTE_NO) {
			const char *err = net_vote_cast(id == ID_VOTE_YES);
			if (err) log_msg("F1 screen: %s", err);
			return 1;
		}
		if (id >= ID_MUTE && id < ID_MUTE + NET_SLOTS) {
			chat_set_muted((int)(id - ID_MUTE), !chat_muted((int)(id - ID_MUTE)));
			return 1;
		}
		if (id >= ID_OBJECTIVE && id <= ID_HELP && g_board) {
			g_board = 0;
			mute_hide();
			r = g_stock(dialog, msg, p1, p2);
			WMrDialog_CheckRadio(dialog, ID_BOARD, ID_HELP, id);
			return r;
		}
	}
	if (msg == WMcMessage_Paint) {
		r = g_stock(dialog, msg, p1, p2);
		if (board_wanted()) board_tab_colors(dialog), vote_parts(dialog);
		if (moves_shown()) moves_parts(dialog);
		return r;
	}
	if (msg == WMcMessage_OwnerDraw && p2 && *(const u16 *)(p2 + 8) == ID_SUB_AREA && g_board && board_wanted()) {
		WMtWindow *area = *(WMtWindow *const *)(p2 + 4);
		g_dc = *(void *const *)p2;
		DCrSetFont(WIN_FONTINFO(area));
		DCrSetTextAlign(1);
		g_ascent = (int)(DCrFont_Ascent() & 0xffff);
		text_multibyte_begin();
		{
			NetVote v;
			if (net_vote(&v)) draw_vote();
			else if (g_spect_below) draw_spectators_below();
		}
		text_multibyte_end();
		return 1;
	}
	if (msg == WMcMessage_OwnerDraw && p2 && *(const u16 *)(p2 + 8) == ID_SUB_AREA && moves_shown()) {
		WMtWindow *area = *(WMtWindow *const *)(p2 + 4);
		g_dc = *(void *const *)p2;
		DCrSetFont(WIN_FONTINFO(area));
		DCrSetTextAlign(1);
		g_ascent = (int)(DCrFont_Ascent() & 0xffff);
		text_multibyte_begin();   /* (the arrows) */
		draw_moves_legend();
		text_multibyte_end();
		return 1;
	}
	if (msg == WMcMessage_OwnerDraw && p2 && *(const u16 *)(p2 + 8) == ID_MAIN_AREA && board_wanted()) {
		WMtWindow *area = *(WMtWindow *const *)(p2 + 4);
		if (g_board || ONgHelpPage == HELP_PAGE_DIARY) {   /* (the Move List in the Diary's place) */
			r = 1;
		} else {
			r = g_stock(dialog, msg, p1, p2);
			if (ONgHelpPage != 1) return r;
		}
		g_dc = *(void *const *)p2;
		DCrSetFont(WIN_FONTINFO(area));
		DCrSetTextAlign(1);
		g_ascent = (int)(DCrFont_Ascent() & 0xffff);
		text_multibyte_begin();   /* names beyond ASCII (text.c) */
		if (g_board) draw_board();
		else if (ONgHelpPage == HELP_PAGE_DIARY) draw_moves();
		else draw_goal();
		text_multibyte_end();
		return r;
	}
	return g_stock(dialog, msg, p1, p2);
}

void mp_board_install(void)
{
	g_stock = (WMtDialogProc)ONrHelp_Proc;
	if (patch_push_imm32(ONcHelp_ProcPush, ONrHelp_Proc, (u32)help_proc))
		log_msg("F1 screen: Scoreboard tab and the match's goal in multiplayer games");
}
