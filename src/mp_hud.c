/* Multiplayer text on screen: the lobby's ready prompt and countdown (net.c), and the score
 * (players.c).
 *
 * Drawn right after Oni's own countdown timer, at the end of the HUD (ONiInGameUI_DisplayHUD
 * 0x4fff50 calls the timer 0x4fd500 at 0x50061f with ECX = 0x5ed010), with the same text calls
 * the timer and the console use, on the game's text context (*0x5ece70):
 *   0x42ee50 (ECX context, EDX ARGB): set the color (context +0xc)
 *   0x42e920 (ECX context, EDX string, [rect]): measure the string, rect = {left, top, right,
 *            bottom} as shorts; ret 4
 *   0x42e8c0 (ECX context, EDX style): the family's font of exactly the context's size and that
 *            style, or 0 (no fallback); EDX 3: the context's own font (+4), the one the size
 *            call (0x42ed50 -> 0x42ebd0) picked with its fallbacks and that draws.
 *   0x42eec0 (ECX font): its line height; reads the font, so never with 0
 *   0x42df00 (ECX context, EDX string, [alpha], [0], [point]): draw at point = {x, y} (shorts,
 *            y the bottom of the line); ret 0xc
 * Each line gets a black shadow down and right. The context draws each glyph as a sprite from
 * its font's cache texture (0x41a5e0, 2 corner points {x, y, z, 1/w}, called at 0x42deae); the
 * call is ours so the HUD's own text can be scaled with the HUD (hud_scale.c), and our text
 * passes through it as it is.
 *
 * The text grows with the screen's height in real font sizes, never stretched: Tahoma 14 at
 * REFERENCE_HEIGHT (1050, as on 1400x1050), round(14 * height / 1050) points elsewhere (19 at
 * 1440, 14 at 1080, 10 at 720). Oni's own Tahoma has 7, 9, 10, 12 and 14; big_font.c makes the
 * other sizes from the system's Tahoma (Windows', or Wine's) and puts them in a copy of the
 * context's family while we draw (corner_begin/corner_end). Without Tahoma the context falls back
 * to Oni's nearest smaller size. "FIGHT!" is its own size, 3 times that (at most FIGHT_MAX_POINTS),
 * and a vote's first line too, 1.35 times it (VOTE_SCALE), "Name is ready", 2 times it (READY_SCALE), and "1 minute remain...",
 * 4 times it (MINUTE_SCALE, at most FIGHT_MAX_POINTS). Margins and gaps follow
 * the screen too (mp_hud_px), and so does everything that lays out by the line height (chat.c,
 * char_menu.c, obituary.c, mp_names.c, photo.c).
 *
 * Lobby: "Press F3 to be ready" in red, or "Press F3 to be unready" in green, and under it who
 * is ready or the countdown, until the match starts ("Name is ready" in big green letters for a
 * moment when someone readies, draw_ready_said); in red under that, what keeps a joiner out
 * (the two PCs' files differ, net.c). Match (or a two-player game on one PC): the score in the
 * top right corner with the players' names (mp_names.c), best score first, this PC's player in yellow, the match's
 * time left under it when it has a time limit (red in the last 30 s; from 15 s left it grows to the middle of the screen, draw_final_seconds), the result once a limit
 * was reached ("Press fire to go back to the lobby", after net.c's END_GUARD_MS: until then the fire
 * button does nothing and the line counts down in gray), "FIGHT!" for 2 s as a match begins and
 * "SUDDEN DEATH!" (as big, as long) when its time runs out with the lead tied, "1 minute remain..." in
 * blue when a match longer than a minute has one minute left (draw_minute_left), a vote
 * on a dark panel with its first line bigger (draw_vote), the name of
 * the player this PC's player faces over their head, and "Out of sync" when a state check failed. The chat
 * (chat.c) in the lower left, in the lobby too. In the warm-up, "Press F2 to change character
 * and name." at the very top, centered, in the chat hint's plain gray. The F2 character menu
 * (char_menu.c) is drawn last, over all of it.
 *
 * The FPS counter (Options > More... > Display) is here for the same text, but not in the HUD, which is
 * skipped in cutscenes and with the UI hidden: it goes after the console display (0x430430,
 * called at 0x4fbe7c by every frame of the game display 0x4fb480), in the score's corner.
 *
 * HUD Centering (Options > More... > Display, hud_scale.c) moves the corners in too: the top right block
 * (FPS, score, time left) and the kill feed (top left) as far as their widest line lets them, so
 * at 100% each ends MARGIN / 2 short of the middle. A block's width only grows while it shows, so
 * it doesn't twitch as lines come and go. */
#include "arklite.h"

#define ONgTextContext      (*(void **)0x5ece70)
#define TSrContext_SetColor ((u16 (ONI_FC *)(void *, u32))0x42ee50)
#define TSrContext_Measure  ((u16 (ONI_FC *)(void *, const char *, short *))0x42e920)
#define TSrContext_GetFont  ((void *(ONI_FC *)(void *, u32))0x42e8c0)
#define TSrFont_LineHeight  ((u16 (ONI_FC *)(void *))0x42eec0)
#define TSrContext_SetSize  ((u16 (ONI_FC *)(void *, u32))0x42ed50)
#define CONTEXT_SIZE(ctx)   (*(u16 *)((u8 *)(ctx) + 0x10))
#define TSrContext_Draw     ((u16 (ONI_FC *)(void *, const char *, u32, u32, short *))0x42df00)
#define M3rScreen_Width     ((u16 (ONI_FC *)(void))0x41e0f0)
#define M3rScreen_Height    ((u16 (ONI_FC *)(void))0x41e130)
#define ONrLevel_GetCurrent ((u16 (ONI_FC *)(void))0x5054c0)
#define ONgGameState        (*(u8 **)0x5ece7c)
#define GS_TICK(gs)         (*(u32 *)((gs) + 0x144))

#define M3rDraw_Sprite      ((u32 (ONI_FC *)(const float *, const void *))0x41a5e0)
#define ONcText_SpriteCall  0x42deae
#define CONTEXT_FAMILY(ctx) (*(void **)(ctx))
#define REFERENCE_POINTS    14      /* at REFERENCE_HEIGHT */
#define MAX_POINTS          64
#define ONrTimer_Display    ((void (ONI_FC *)(void *))0x4fd500)
#define ONcTimer_DisplayCall 0x50061f
#define COrConsole_Display  ((void (ONI_FC *)(void))0x430430)
#define ONcConsole_DisplayCall 0x4fbe7c

__declspec(dllimport) int WINAPI QueryPerformanceCounter(unsigned long long *);
__declspec(dllimport) u32 WINAPI GetTickCount(void);
void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);
__declspec(dllimport) int WINAPI QueryPerformanceFrequency(unsigned long long *);

#define RED     0xffff4040u
#define GREEN   0xff40ff40u
#define WHITE   0xffffffffu
#define YELLOW  0xffffe040u
#define BLUE    0xff4080ffu
#define SHADOW  0xff000000u
#define HINT_GRAY 0xffa0a0a0u   /* chat.c's "Press ENTER to chat" */
#define WARMUP_HINT_Y mp_hud_px(4)   /* the F2 hint's top: above the score and "Out of sync" (24) */

#define FPS_REFRESH_FRAMES 6
#define REFERENCE_HEIGHT 1050.0f   /* the screen height Tahoma 14 is drawn as is at */
/* in px at the reference height; mp_hud_px gives them for this screen */
#define MARGIN   mp_hud_px(24)
#define LINE_GAP mp_hud_px(4)   /* between the lines in the middle of the screen */
#define GAP2     mp_hud_px(2)
#define GAP4     mp_hud_px(4)

static int g_line_height;         /* on screen, set by corner_begin */
static float g_screen = 1.0f;     /* the screen's height / REFERENCE_HEIGHT, set by corner_begin */
static int g_points, g_fight_points, g_vote_points, g_ready_points;   /* the text's size, "FIGHT!"'s, a vote's first line's, "Name is ready"'s */
static int g_minute_points;       /* "1 minute remain..."'s */
static int g_jam_points;          /* Jamming Guns' "Gun jammed!" and its line's */
static u8 *g_shade;               /* a vote's panel: black, drawn see-through (hud_solid) */
static void *g_family_was;        /* the context's family, put back by corner_end */

/* HUD Centering: the top right block's widest line while it shows, the FPS line's, and whether
 * the score was drawn this frame (the FPS line, drawn after the HUD, then goes with it) */
static int g_right_width, g_fps_width, g_score_drawn, g_right_shift;

/* Every glyph: Oni's own text goes to HUD scale (hud_scale.c), which leaves ours as it is */
static u32 ONI_FC text_sprite(const float *pts, const void *uv)
{
	return hud_text_sprite(pts, uv);
}

#define LEFT   MP_LEFT
#define CENTER MP_CENTER
#define RIGHT  MP_RIGHT

/* The line height (Oni's 0x42eec0: its ascender) of the font the context draws with. Not the
 * plain font of the context's size (EDX 0): "FIGHT!"'s size is made in bold only (big_font.c),
 * and that lookup's 0 crashed the match's first frame. */
#define CONTEXT_FONT 3
static int font_height(void *ctx)
{
	void *font = TSrContext_GetFont(ctx, CONTEXT_FONT);
	if (!font) font = TSrContext_GetFont(ctx, 0);
	return font ? TSrFont_LineHeight(font) : mp_hud_px(19);   /* Tahoma 14's ascender */
}

/* One line of text in the context's font, at its own size; x is its left, center or right edge,
 * y the top of the line */
static void text(const char *s, int x, int y, int align, u32 color)
{
	void *ctx = ONgTextContext;
	short rect[4] = { 0 }, at[2];
	int w, height;

	if (!ctx) return;
	height = font_height(ctx);
	TSrContext_Measure(ctx, s, rect);
	w = rect[2] - rect[0];
	if (align == CENTER) x -= w / 2;
	else if (align == RIGHT) x -= w;
	for (int pass = 0; pass < 2; pass++) {   /* shadow first */
		int off = pass ? 0 : mp_hud_px(2);
		at[0] = (short)(x + off);
		at[1] = (short)(y + off + height);   /* the point is the line's bottom */
		TSrContext_SetColor(ctx, pass ? color : SHADOW);
		TSrContext_Draw(ctx, s, color >> 24, 0, at);   /* the color's alpha: chat.c fades lines */
	}
}

/* "FIGHT!" as a match begins (net.c fight_ms): the HUD's bold font at FIGHT_SCALE times the
 * text's size (a size of its own, big_font.c), centered; it fades out over its last
 * FIGHT_FADE_MS. Returns the y under it. */
#define FIGHT_SCALE      3.0f
#define FIGHT_MAX_POINTS 96     /* (a glyph's cell must fit big_font.c's 1024 x 1024 texture) */
#define FIGHT_FADE_MS    500
#define VOTE_SCALE       1.35f
#define READY_SCALE      2.0f   /* "Name is ready": between the text and "FIGHT!" (user, 2026-11-26) */
#define MINUTE_SCALE     4.0f   /* "1 minute remain..." (user, 2026-11-27: size 4) */
#define JAM_SCALE        1.30f  /* "Gun jammed!" (user, 2026-11-29: size 7 of docs/arklite-font-sizes.md, the music player's
                                 * clock: its digits are 24 px at 1440 px; Tahoma's are 0.727 of the em, 96/72 px a point:
                                 * 24.7 points, 1.30 times the text's 19, under a vote's 1.35, size 8) */

/* A big centered line at points, fading out over its last FIGHT_FADE_MS; the y under it */
static int draw_big(const char *what, int ms, int points, u32 color, int width, int y)
{
	void *ctx = ONgTextContext;
	u32 alpha = ms >= FIGHT_FADE_MS ? 255u : (u32)(ms * 255 / FIGHT_FADE_MS);
	int h;

	TSrContext_SetSize(ctx, (u32)points);
	h = font_height(ctx);
	text(what, width / 2, y, CENTER, alpha << 24 | (color & 0xffffff));
	TSrContext_SetSize(ctx, (u32)g_points);
	return y + h + LINE_GAP;
}

static int draw_fight(const char *what, int ms, int width, int y)
{
	return draw_big(what, ms, g_fight_points, WHITE, width, y);
}

/* "SUDDEN DEATH!" as the time runs out with the lead tied (players.c "Score"), as big and as long as
 * "FIGHT!": from the tick it began, so a rollback that undoes it takes it off the screen too */
#define SUDDEN_TICKS 120   /* 2 s, FIGHT_MS */
static int sudden_ms(void)
{
	u32 at = players_sudden_tick(), since;
	if (!at || !ONgGameState) return 0;
	since = GS_TICK(ONgGameState) - (at - 1);
	return since < SUDDEN_TICKS ? (int)((SUDDEN_TICKS - since) * 1000 / 60) : 0;
}

/* "1 minute remain..." (the user's wording, 2026-11-27) in blue at MINUTE_SCALE, for MINUTE_TICKS from
 * the tick the match's time left reaches one minute, with the game's unused low health beep
 * (SNDDhealth_low2.aif: no sound group or impulse in level 0 has it; health_low is the loop Oni
 * plays). Only in a match whose time limit is longer than that minute, never in a warm-up, once
 * a limit was reached, or in sudden death. Counted from the game's ticks like "SUDDEN DEATH!", so a
 * rollback that takes the tick back takes it off the screen; the beep plays once for that tick (a
 * re-run doesn't play it again), outside any tick, from this PC's own sound RNG (lockstep.c). */
#define MINUTE_LEFT_TICKS  3600   /* 60 s */
#define MINUTE_TICKS       180    /* on screen 3 s */
#define MINUTE_SOUND       "health_low2.aif"
#define MINUTE_SOUND_GROUP "health_low"   /* the group copied: one channel, volume and pitch 1 */
static int minute_ms(const NetHud *h, u32 *at)
{
	int left = players_time_left(), since;
	if (left < 0 || left > MINUTE_LEFT_TICKS || h->time_limit <= 1 || h->state != NETHUD_MATCH || h->over || h->warmup ||
	    players_sudden_tick() || !ONgGameState)
		return 0;
	since = MINUTE_LEFT_TICKS - left;
	*at = GS_TICK(ONgGameState) - (u32)since;
	return since < MINUTE_TICKS ? (MINUTE_TICKS - since) * 1000 / 60 : 0;
}

/* The beep as an impulse of our own (as items.c's respawn zap): a copy of MINUTE_SOUND_GROUP with
 * its one permutation's sound swapped for MINUTE_SOUND, played without a position */
#define TMrInstance_GetDataPtr ((u16 (ONI_FC *)(u32, const char *, void *))0x4232e0)
#define SSrGroup_GetByName     ((u8 *(ONI_FC *)(const char *))0x47fcf0)
#define SSrImpulse_Play        ((void (ONI_FC *)(u8 *, const float *, u32, u32, u32))0x480440)
#define TAG_SNDD               0x534e4444
#define SND_PERM_SIZE          0x38
#define SND_GROUP_SIZE         0x34
#define SND_IMPULSE_SIZE       0x8c
#define SND_PRIORITY_NORMAL    1
static void minute_sound(void)
{
	static struct { u32 elem_size, used, chunk, allocated; void *data; } perms;   /* UUtMemory_Array */
	static u8 group[SND_GROUP_SIZE], impulse[SND_IMPULSE_SIZE], perm[SND_PERM_SIZE];
	static int logged;
	u8 *base = SSrGroup_GetByName(MINUTE_SOUND_GROUP), *array, *sound = 0;

	if (!base || !(array = *(u8 **)(base + 0x30)) || !*(u32 *)(array + 4) ||
	    TMrInstance_GetDataPtr(TAG_SNDD, MINUTE_SOUND, &sound) || !sound) {
		if (!logged) log_msg("mp hud: no sound %s (or group %s), the minute warning is silent", MINUTE_SOUND, MINUTE_SOUND_GROUP);
		logged = 1;
		return;
	}
	memcpy(perm, *(u8 **)(array + 0x10), SND_PERM_SIZE);
	*(u8 **)(perm + 0x14) = sound;
	str_cpy((char *)perm + 0x18, SND_PERM_SIZE - 0x18, MINUTE_SOUND);
	perms.elem_size = SND_PERM_SIZE;
	perms.used = perms.allocated = 1;
	perms.data = perm;
	memcpy(group, base, SND_GROUP_SIZE);
	*(u16 *)(group + 0x28) = 0;   /* flags: no-repeat means nothing with one sound */
	*(u8 **)(group + 0x30) = (u8 *)&perms;
	memset(impulse, 0, sizeof impulse);
	str_cpy((char *)impulse, 32, "arklite_minute_left");
	*(u8 **)(impulse + 0x20) = group;
	*(u32 *)(impulse + 0x44) = SND_PRIORITY_NORMAL;
	/* full volume within these distances: without a position the sound is at distance 0, which a
	 * max distance of 0 makes silent (0x480710) */
	*(float *)(impulse + 0x48) = 10.0f;
	*(float *)(impulse + 0x4c) = 50.0f;
	SSrImpulse_Play(impulse, 0, 0, 0, 0);
	log_msg("mp hud: one minute left, %s played", MINUTE_SOUND);
}

static int draw_minute_left(const NetHud *h, int width, int y)
{
	static u32 sounded;   /* the tick whose beep played: once per match, not again on a rollback's re-run */
	u32 at = 0;
	int ms = minute_ms(h, &at);
	if (ms <= 0) return y;
	if (sounded != at) {
		sounded = at;
		minute_sound();
	}
	return draw_big("1 minute remain...", ms, g_minute_points, BLUE, width, y);
}

/* This screen's text size, and "FIGHT!"'s */
static void sizes(void)
{
	int height = M3rScreen_Height();

	g_screen = height > 0 ? height / REFERENCE_HEIGHT : 1.0f;
	g_points = (int)(REFERENCE_POINTS * g_screen + 0.5f);
	if (g_points < 7) g_points = 7;
	if (g_points > MAX_POINTS) g_points = MAX_POINTS;
	g_fight_points = (int)(g_points * FIGHT_SCALE + 0.5f);
	if (g_fight_points > FIGHT_MAX_POINTS) g_fight_points = FIGHT_MAX_POINTS;
	g_vote_points = (int)(g_points * VOTE_SCALE + 0.5f);
	g_ready_points = (int)(g_points * READY_SCALE + 0.5f);
	if (g_ready_points > FIGHT_MAX_POINTS) g_ready_points = FIGHT_MAX_POINTS;
	g_jam_points = (int)(g_points * JAM_SCALE + 0.5f);
	g_minute_points = (int)(g_points * MINUTE_SCALE + 0.5f);
	if (g_minute_points > FIGHT_MAX_POINTS) g_minute_points = FIGHT_MAX_POINTS;
}

/* Between corner_begin and corner_end the context has the family with this screen's sizes and
 * the text's size set; all text drawn or measured goes between them */
static u32 corner_begin(void *ctx)
{
	u32 size = CONTEXT_SIZE(ctx);

	sizes();
	text_multibyte_begin();   /* names and chat beyond ASCII (text.c) */
	g_family_was = CONTEXT_FAMILY(ctx);
	CONTEXT_FAMILY(ctx) = big_font_family(g_family_was, g_points, g_fight_points, g_vote_points, g_ready_points, g_minute_points, g_jam_points);
	TSrContext_SetSize(ctx, (u32)g_points);   /* that size, else Oni's nearest smaller one */
	g_line_height = font_height(ctx);
	return size;
}

static void corner_end(void *ctx, u32 size)
{
	CONTEXT_FAMILY(ctx) = g_family_was;
	TSrContext_SetSize(ctx, size);
	text_multibyte_end();
}

/* char_menu.c hud_textures_prepare, before a networked match: the fonts' textures and this
 * screen's fonts made now, not while rollback may rewind */
void mp_hud_prepare(void)
{
	void *ctx = ONgTextContext;

	big_font_prepare();
	if (!g_shade) g_shade = hud_solid(0x8000, "arklite_vote_shade");   /* (made now: none while rollback may rewind) */
	if (!ctx) return;
	sizes();
	big_font_family(CONTEXT_FAMILY(ctx), g_points, g_fight_points, g_vote_points, g_ready_points, g_minute_points, g_jam_points);
	big_clock_prepare(M3rScreen_Height());   /* (the finale's digits: made now, not as it starts) */
}

int mp_hud_px(int px)
{
	int v = (int)(px * g_screen + 0.5f);
	return v || !px ? v : 1;
}

/* For chat.c, char_menu.c and mp_names.c, while they draw from the HUD below */
void mp_hud_text(const char *s, int x, int y, int align, u32 color) { text(s, x, y, align, color); }
int  mp_hud_line_height(void) { return g_line_height; }

/* The same in the plain style (the HUD's context is bold): the context's style (+0x14, 0 plain)
 * and its size again, which picks the font for it (0x42ed50); both put back after */
void mp_hud_text_plain(const char *s, int x, int y, int align, u32 color)
{
	void *ctx = ONgTextContext;
	u32 *style = ctx ? (u32 *)((u8 *)ctx + 0x14) : 0, was;

	if (!ctx) return;
	was = *style;
	*style = 0;
	if (TSrContext_SetSize(ctx, CONTEXT_SIZE(ctx)) == 0) text(s, x, y, align, color);
	*style = was;
	TSrContext_SetSize(ctx, CONTEXT_SIZE(ctx));
}

/* chat.c: the context's style from here on (0 plain; the HUD's is bold), its font picked again
 * for its size (0x42ed50); returns the style before. A style the size has no font for is put
 * back. */
u32 mp_hud_style(u32 style)
{
	void *ctx = ONgTextContext;
	u32 *at = ctx ? (u32 *)((u8 *)ctx + 0x14) : 0, was;

	if (!ctx) return 0;
	was = *at;
	if (was == style) return was;
	*at = style;
	if (TSrContext_SetSize(ctx, CONTEXT_SIZE(ctx)) != 0) {
		*at = was;
		TSrContext_SetSize(ctx, CONTEXT_SIZE(ctx));
	}
	return was;
}

/* The width text() gives the first n characters of s (n < 0: all). Measured with a '|' after
 * them, less the '|' alone, so trailing spaces count (the caret goes after them). */
int mp_hud_text_width(const char *s, int n)
{
	void *ctx = ONgTextContext;
	char buf[256];
	short rect[4] = { 0 }, bar[4] = { 0 };
	int k = 0;

	if (!ctx) return 0;
	while (s[k] && k != n && k < (int)sizeof buf - 3) {   /* whole characters (text.c) */
		int e = text_next(s, k);
		while (k < e) buf[k] = s[k], k++;
	}
	if (!k) return 0;
	buf[k] = '|';
	buf[k + 1] = 0;
	TSrContext_Measure(ctx, buf, rect);
	TSrContext_Measure(ctx, "|", bar);
	return (rect[2] - rect[0]) - (bar[2] - bar[0]);
}

/* mp_hud_text_width in the plain style (mp_hud_text_plain's switch) */
int mp_hud_text_width_plain(const char *s, int n)
{
	void *ctx = ONgTextContext;
	u32 *style = ctx ? (u32 *)((u8 *)ctx + 0x14) : 0, was;
	int w = 0;

	if (!ctx) return 0;
	was = *style;
	*style = 0;
	if (TSrContext_SetSize(ctx, CONTEXT_SIZE(ctx)) == 0) w = mp_hud_text_width(s, n);
	*style = was;
	TSrContext_SetSize(ctx, CONTEXT_SIZE(ctx));
	return w;
}

/* The lines in the middle of the screen go one under another from height / 5: each of these
 * draws at y and returns the y under it */

static int draw_lobby(const NetHud *h, int width, int y)
{
	char line[128];
	int x = width / 2;

	if (players_spectate_wanted() && h->state != NETHUD_LOBBY)   /* spectators don't ready up (net.c ready_frame) */
		text("Watching: /join to play", x, y, CENTER, WHITE);
	else if (dev_mode())   /* F3 is a developer key there (common.c dev_mode) */
		text("Developer mode: F3 is off", x, y, CENTER, RED);
	else {
		fmt(line, h->ready ? "Press %s to be unready" : "Press %s to be ready", ak_text(AK_READY));
		text(line, x, y, CENTER, h->ready ? GREEN : RED);
	}
	y += g_line_height + GAP4;
	if (h->match_on)
		fmt(line, "A match is on: you play when it ends");
	else if (h->countdown_ms >= 0)
		fmt(line, "The match starts in %d", (h->countdown_ms + 999) / 1000);
	else if (!h->connected)
		fmt(line, h->joiner ? "Connecting to the host..." : "Waiting for players to join");
	else if (h->players < 2)
		fmt(line, "Waiting for players to join");
	else
		fmt(line, "Warm-up: %d of %d players ready (%d needed)", h->ready_count, h->players, h->needed);
	text(line, x, y, CENTER, WHITE);
	if (h->punch_me[0] && !h->connected) {   /* net.c "Hole punching" */
		y += g_line_height + GAP2;
		str_cpy(line, sizeof line, "Host outside your network? It can /punch you: your /ip");
		text(line, x, y, CENTER, WHITE);
	}
	return y + g_line_height + LINE_GAP;
}

/* What keeps a joiner out, under the lobby text */
static int draw_problem(const NetHud *h, int width, int y)
{
	int x = width / 2, joiner = h->joiner;

	if (!h->problem) return y;
	if (h->problem == NETBAD_FULL) {
		text(joiner ? "Can't join: the server is full" : "A player can't join: the server is full", x, y, CENTER, RED);
		return y + g_line_height + LINE_GAP;
	}
	if (h->problem == NETBAD_SPECTATE) {   /* the host has input delay: a spectator couldn't catch up (net.c "Spectators") */
		text(joiner ? "Can't spectate: the server has input delay (spectating needs rollback)" : "A spectator can't join: this server has input delay",
		     x, y, CENTER, RED);
		return y + g_line_height + LINE_GAP;
	}
	if (h->problem == NETBAD_SLOT) {   /* the map's level slot (net.c "Level slots"): the note says it all */
		text(h->slot_note, x, y, CENTER, str_ieq_n(h->slot_note, "Can't", 5) || str_ieq_n(h->slot_note, "A player can't", 14) ? RED : WHITE);
		return y + g_line_height + LINE_GAP;
	}
	if (h->problem == NETBAD_KICKED) {   /* the server's admin removed this PC (net.c "Dedicated server") */
		char line[96];
		fmt(line, "Can't join: %s", joiner && net_kick_note()[0] ? net_kick_note() : "the server removed this player");
		text(line, x, y, CENTER, RED);
		return y + g_line_height + LINE_GAP;
	}
	text(joiner ? "Can't join: not the same on both PCs:" : "A player can't join: not the same on both PCs:",
	     x, y, CENTER, RED);
	for (u32 bit = 1; bit <= NETBAD_LAST; bit <<= 1) {
		if (bit == NETBAD_FULL || bit == NETBAD_KICKED || bit == NETBAD_SPECTATE || bit == NETBAD_SLOT) continue;
		if (!(h->problem & bit)) continue;
		y += g_line_height + GAP2;
		text(net_problem_text(bit), x, y, CENTER, RED);
	}
	y += g_line_height + GAP2;
	{
		char line[MAX_PATH + 48];
		fmt(line, "Copy it from one PC to the other (see %s)", log_path());
		text(line, x, y, CENTER, WHITE);
	}
	return y + g_line_height + LINE_GAP;
}

/* The match clock's finale, as UT's SuperDomination draws it (DrawFinale; the user's pick, 2026-11-26):
 * from FINAL_GROW_FROM seconds left to FINAL_GROW_TO the time left (the line under the score, M:SS)
 * leaves its corner for the middle of the screen, its centre and its size going straight from the
 * corner's to the middle's (digits half the screen's height, the clock at most 90% of its width),
 * no easing, never shrinking back; in red, as Forsaken's countdown digits (big_font.c; user), its
 * opacity going from full to FINAL_OPACITY as it grows, at rest until FINAL_FADE seconds are left,
 * then fading out to nothing at 0. No sound, nothing each second: only the digits change. Not in
 * sudden death (the corner says so) or a warm-up. The seconds left are the game's ticks, so it moves
 * smoothly and a rewind shows what the game has. Drawn by big_font.c's big clock (GDI Tahoma Bold at
 * sizes made for this screen); without one, the corner line stays. */
#define FINAL_GROW_FROM 15.0f
#define FINAL_GROW_TO   10.0f
#define FINAL_FADE      3.0f
#define FINAL_OPACITY   0.35f   /* grown: an LCD mostly see-through (user, 2026-11-26: 20%, 40%, then 35%) */
static int g_fin_right, g_fin_top, g_fin_frame, g_frame_no;   /* where draw_score's time line would be */

static int final_on(const NetHud *h, int left)
{
	return left >= 0 && left <= (int)(FINAL_GROW_FROM * 60) && h->state == NETHUD_MATCH && !h->over && !h->warmup &&
	       !players_sudden_tick() && big_clock_prepare(M3rScreen_Height());
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void draw_final_seconds(const NetHud *h, int width, int height)
{
	int left = players_time_left(), t;
	char line[16];

	if (g_fin_frame != g_frame_no || !final_on(h, left)) return;   /* (no corner this frame: the O menu) */
	t = (left + 59) / 60;
	fmt(line, "%d:%02d", t / 60, t % 60);
	float secs = (float)left / 60.0f, a = clamp01((FINAL_GROW_FROM - secs) / (FINAL_GROW_FROM - FINAL_GROW_TO));
	float bright = clamp01(secs / FINAL_FADE);
	float ink0 = (float)g_line_height * big_clock_ink_per_em(), ink1 = (float)height * 0.5f;
	float w1 = big_clock_width(line, ink1);
	if (w1 > width * 0.9f) ink1 *= width * 0.9f / w1;
	float cx0 = (float)g_fin_right - big_clock_width(line, ink0) * 0.5f, cy0 = (float)(g_fin_top + g_line_height) - ink0 * 0.5f;
	float ink = ink0 + (ink1 - ink0) * a, cx = cx0 + (width * 0.5f - cx0) * a, cy = cy0 + (height * 0.5f - cy0) * a;
	/* opaque in the corner, FINAL_OPACITY once grown (the shadow gone with the growing), then the fade */
	float opacity = (1.0f - (1.0f - FINAL_OPACITY) * a) * bright;
	u32 alpha = (u32)(255.0f * opacity + 0.5f), shadow = (u32)(255.0f * opacity * (1.0f - a) + 0.5f), sh = (u32)mp_hud_px(2);
	big_clock_draw(line, cx + sh, cy + sh, ink, SHADOW & 0xffffff, shadow);
	big_clock_draw(line, cx, cy, ink, 0xff0000, alpha);   /* Forsaken's pure red (UpdateDigit) */
}

/* The players listed: a network game's still in it (one who left isn't: the F1 Scoreboard keeps their
 * score, marked "(left)"), or the ones on this PC */
static u32 players_shown(const NetHud *h)
{
	u32 mask = 0;
	if (h->state != NETHUD_OFF) return h->present;
	for (int who = 0; who < PLAYERS_MAX; who++)
		if (players_char(who)) mask |= 1u << who;
	return mask;
}

/* The score's lines in the top right, best score first (ties in slot order; 2026-11-26, a player:
 * "shouldn't the player list sort itself by score?"), anyone watching (/spectate) after them; the
 * kill feed (obituary.c) in the top left */
static void draw_score(const NetHud *h, int local, int width)
{
	char line[64];
	int x = width - MARGIN, y = MARGIN, left = players_time_left(), order[PLAYERS_MAX], n;
	u32 shown = players_shown(h);

	n = players_ranking(shown, order);
	for (int who = 0; who < PLAYERS_MAX; who++)
		if ((shown >> who & 1) && players_spectating(who)) order[n++] = who;
	for (int pass = 0; pass < 2 && !fx_menu_open(); pass++) {   /* measured, then drawn (the O menu has the corner: none) */
		if (pass) {
			g_right_shift = hud_center_shift(width, 0, MARGIN + g_right_width, MARGIN / 2);
			x = width - MARGIN + g_right_shift;
		}
		if (show_fps()) y += g_line_height + GAP2;
		for (int i = 0; i < n; i++) {
			int who = order[i];
			if (players_spectating(who)) fmt(line, local == who ? "%s (you, watching)" : "%s (watching)", mp_name(who));
			else fmt(line, local == who ? "%s (you)   %d" : "%s   %d", mp_name(who), players_score(who));
			if (pass) text(line, x, y, RIGHT, local == who ? YELLOW : WHITE);
			else { int w = mp_hud_text_width(line, -1); if (w > g_right_width) g_right_width = w; }
			y += g_line_height + GAP2;
		}
		if (left >= 0) {   /* the match's time limit (sudden death once it ran out with the lead tied) */
			int t = (left + 59) / 60;
			if (players_sudden_tick() && !h->over) str_cpy(line, sizeof line, "Sudden death");
			else fmt(line, "%d:%02d", t / 60, t % 60);
			if (pass && final_on(h, left)) {   /* the finale draws it (draw_final_seconds) */
				g_fin_right = x;
				g_fin_top = y;
				g_fin_frame = g_frame_no;
			} else if (pass) text(line, x, y, RIGHT, t <= 30 ? RED : WHITE);
			else { int w = mp_hud_text_width(line, -1); if (w > g_right_width) g_right_width = w; }
			y += g_line_height + GAP2;
		}
		if (!pass) {
			if (show_fps() && g_fps_width > g_right_width) g_right_width = g_fps_width;
			y = MARGIN;
		}
	}
	g_score_drawn = 1;
	obit_draw(MARGIN + hud_center_shift(width, 1, MARGIN + obit_width(), MARGIN / 2), MARGIN, local);
}

/* The match is over: the result until everyone pressed fire (net.c) */
static int draw_over(const NetHud *h, int width, int height)
{
	char line[96];
	int x = width / 2, y = height / 5, w = players_winner(h->present), order[PLAYERS_MAX], n;

	if (w < 0) str_cpy(line, sizeof line, "Match over: a draw!");
	else if (w == h->local_player) str_cpy(line, sizeof line, "Match over: you win!");
	else fmt(line, "Match over: %s wins!", mp_name(w));
	text(line, x, y, CENTER, w < 0 ? WHITE : w == h->local_player ? GREEN : RED);
	y += g_line_height + GAP4;
	n = players_ranking(h->present, order);
	if (n == 2) {
		fmt(line, "%s %d : %d %s", mp_name(order[0]), players_score(order[0]), players_score(order[1]), mp_name(order[1]));
		text(line, x, y, CENTER, WHITE);
		y += g_line_height + GAP4;
	} else {
		for (int i = 0; i < n; i++) {
			fmt(line, "%d. %s   %d", i + 1, mp_name(order[i]), players_score(order[i]));
			text(line, x, y, CENTER, order[i] == h->local_player ? YELLOW : WHITE);
			y += g_line_height + GAP2;
		}
		y += GAP2;
	}
	if (h->over_ready) fmt(line, "Waiting for the others (%d of %d ready, %d s)", h->over_ready_count, h->over_players,
	                       (h->over_left_ms + 999) / 1000);
	else if (h->over_guard_ms > 0) fmt(line, "Fire goes back to the lobby in %d s", (h->over_guard_ms + 999) / 1000);
	else fmt(line, "Press fire to go back to the lobby (%d s)", (h->over_left_ms + 999) / 1000);
	text(line, x, y, CENTER, h->over_ready ? GREEN : h->over_guard_ms > 0 ? HINT_GRAY : YELLOW);
	return y + g_line_height + LINE_GAP;
}

/* A vote (net.c "Votes"): what it's about, the count and the time left, how to answer; then
 * "Vote passed" or "Vote failed" for a moment. On a dark panel (VOTE_SHADE), its first line in
 * the vote's bigger size (VOTE_SCALE), so it stands apart from the lobby's lines and the chat. */
#define VOTE_SHADE 150   /* the panel's alpha */
static int draw_vote(int width, int y)
{
	void *ctx = ONgTextContext;
	NetVote v;
	char what[160], first[224], line[2][96];
	u32 first_color, color[2] = { WHITE, WHITE };
	int x = width / 2, lines = 2, big_h, w, pad = mp_hud_px(8), top;

	if (!net_vote(&v)) return y;
	net_vote_what(what, sizeof what, v.kind, v.subject, v.reason);
	if (v.state != NET_VOTE_OPEN) {   /* the result alone, no count (user, 2026-11-16) */
		if (v.state == NET_VOTE_FAILED) fmt(first, "Vote failed: %s", what);
		else if (v.kind == NET_VOTE_RESTART) str_cpy(first, sizeof first, "Vote passed: Restarting match");
		else if (v.kind == NET_VOTE_RESYNC) str_cpy(first, sizeof first, "Vote passed: Resyncing");
		else if (v.kind == NET_VOTE_MAP) fmt(first, "Vote passed: Changing map to %s", v.subject);
		else fmt(first, "Vote passed: Kicking %s", v.subject);
		first_color = v.state == NET_VOTE_PASSED ? GREEN : RED;
		lines = 0;
	} else {
		fmt(first, "Vote: %s", what);
		first_color = YELLOW;
		fmt(line[0], "Yes:%d No:%d (%ds)", v.yes, v.no, (v.ms_left + 999) / 1000);
		color[0] = WHITE;
		if (!v.may) str_cpy(line[1], sizeof line[1], "Spectators don't vote"), color[1] = HINT_GRAY;
		else if (v.mine == 1) str_cpy(line[1], sizeof line[1], "You said Yes"), color[1] = GREEN;
		else if (v.mine == 2) str_cpy(line[1], sizeof line[1], "You said No"), color[1] = RED;
		else str_cpy(line[1], sizeof line[1], "Press: Y -or- N"), color[1] = WHITE;
	}
	/* the first line's size and width, then the panel as wide as the widest line */
	TSrContext_SetSize(ctx, (u32)g_vote_points);
	big_h = font_height(ctx);
	w = mp_hud_text_width(first, -1);
	TSrContext_SetSize(ctx, (u32)g_points);
	for (int i = 0; i < lines; i++) {
		int lw = mp_hud_text_width(line[i], -1);
		if (lw > w) w = lw;
	}
	if (!g_shade) g_shade = hud_solid(0x8000, "arklite_vote_shade");
	top = y;
	y += pad;
	if (g_shade)
		hud_rect(g_shade, x - w / 2 - pad * 2, top, w + pad * 4,
		         pad + big_h + (lines ? GAP4 + lines * (g_line_height + GAP2) - GAP2 : 0) + pad + mp_hud_px(4), VOTE_SHADE);
	TSrContext_SetSize(ctx, (u32)g_vote_points);
	text(first, x, y, CENTER, first_color);
	TSrContext_SetSize(ctx, (u32)g_points);
	y += big_h;
	if (lines) y += GAP4;
	for (int i = 0; i < lines; i++) {
		text(line[i], x, y, CENTER, color[i]);
		y += g_line_height + (i + 1 < lines ? GAP2 : 0);
	}
	return y + pad + mp_hud_px(4) + LINE_GAP;
}

/* One Moveset (char_menu.c), under FIGHT!: the characters with the match's moves. As many names
 * on a line as fit in 9/10 of the screen, at most 3 lines; "..." when names are left over. */
static int draw_one_moveset(int width, int y)
{
	char list[1024], line[256];
	const char *p = list;
	unsigned n;
	int names = 0, lines = 0, max = width * 9 / 10;

	char_menu_moveset_label(list, sizeof list);
	str_cpy(line, sizeof line, "One Moveset: ");
	n = str_len(line);
	while (*p) {
		const char *e = p;
		unsigned len, at = n;
		while (*e && !(e[0] == ',' && e[1] == ' ')) e++;
		len = (unsigned)(e - p);
		if (names && n + 2 < sizeof line) line[n++] = ',', line[n++] = ' ';
		if (n + len + 5 >= sizeof line) {   /* (no room: never with the menu's names) */
			line[at] = 0;
			break;
		}
		memcpy(line + n, p, len);
		line[n + len] = 0;
		if (names && mp_hud_text_width(line, -1) > max) {   /* the name starts the next line */
			line[at] = ',';
			line[at + 1] = 0;
			if (lines == 2) {
				str_cpy(line + at, sizeof line - at, ", ...");
				break;
			}
			text(line, width / 2, y, CENTER, YELLOW);
			y += g_line_height + LINE_GAP;
			lines++;
			memcpy(line, p, len);
			line[n = len] = 0;
		} else {
			n += len;
		}
		names++;
		p = *e ? e + 2 : e;
	}
	text(line, width / 2, y, CENTER, YELLOW);
	return y + g_line_height + LINE_GAP;
}

/* Jamming Guns (mutators.c): the gun in hand of the character this screen shows is jammed. Under
 * the middle of the screen, near the crosshair, where a player looks while shooting. */
static void draw_jam(int width, int height)
{
	static const char *const times[] = { "", "once", "twice" };
	int drops, reloads;
	char line[96], d[16], r[16];

	void *ctx = ONgTextContext;
	int big_h;

	if (!mutators_jammed(net_view_character(), &drops, &reloads)) return;
	int y = height * 3 / 5;
	TSrContext_SetSize(ctx, (u32)g_jam_points);   /* (size 7, JAM_SCALE) */
	big_h = font_height(ctx);
	text("Gun jammed!", width / 2, y, CENTER, RED);
	if (drops < 3) str_cpy(d, sizeof d, times[drops]);
	else fmt(d, "%d times", drops);
	if (reloads < 3) str_cpy(r, sizeof r, times[reloads]);
	else fmt(r, "%d times", reloads);
	if (drops && reloads) fmt(line, "Reload it %s and drop it %s", r, d);
	else if (drops) fmt(line, "Drop it %s", d);
	else fmt(line, "Reload it %s", r);
	text(line, width / 2, y + big_h + GAP2, CENTER, WHITE);
	TSrContext_SetSize(ctx, (u32)g_points);
}

/* Another PC went quiet or is gone */
static void draw_connection(const NetHud *h, int width, int y)
{
	char line[96];
	int x = width / 2;

	if (h->lost) {   /* a joiner without the host: nobody else moves */
		if (net_dedicated()) str_cpy(line, sizeof line, h->lost == 2 ? "The server closed" : "Connection lost: the server stopped answering");
		else fmt(line, h->lost == 2 ? "%s left the game" : "Connection lost: %s stopped answering", mp_name(0));
		text(line, x, y, CENTER, RED);
		text("The other players stand still. Esc opens the menu to quit.", x, y + g_line_height + LINE_GAP, CENTER, WHITE);
		return;
	}
	if (h->silent_ms) {
		fmt(line, "Waiting for %s... (%d s)", h->silent_who == 0 && net_dedicated() ? "the server" : mp_name(h->silent_who),
		    (h->silent_ms + 999) / 1000);
		text(line, x, y, CENTER, YELLOW);
		y += g_line_height + LINE_GAP;
	}
	/* (players who left or stopped answering: the chat's server line says so once; no lasting
	 * line here) */
}

/* "Name is ready" (net.c ready_said, through chat.c's server line) under the lobby's or the warm-up's
 * lines for READY_SAID_MS, in green at READY_SCALE times the text's size, fading out over its last
 * FIGHT_FADE_MS; a few at once go one under the other, the newest last. Only shown, never game state. */
#define READY_SAID_MS  2500
#define READY_SAID_MAX 4
static struct { char name[MP_NAME_MAX + 1]; u32 at; u8 on; } g_ready_said[READY_SAID_MAX];

/* ms since slot i's line came, never below 0: a line can come in the millisecond the draw read the
 * clock, and Windows' tick count moves only every ~16 ms */
static u32 ready_said_age(int i, u32 now)
{
	int age = (int)(now - g_ready_said[i].at);
	return age > 0 ? (u32)age : 0;
}

void mp_hud_ready_said(const char *name, int len)
{
	u32 now = GetTickCount();
	int k = 0;
	if (len <= 0) return;
	if (len > MP_NAME_MAX) len = MP_NAME_MAX;
	for (int i = 0; i < READY_SAID_MAX; i++) {   /* a free slot, else the oldest line's */
		if (!g_ready_said[i].on) { k = i; break; }
		if (ready_said_age(i, now) > ready_said_age(k, now)) k = i;
	}
	for (int i = 0; i < len; i++) g_ready_said[k].name[i] = name[i];
	g_ready_said[k].name[len] = 0;
	g_ready_said[k].at = now;
	g_ready_said[k].on = 1;
}

static int draw_ready_said(int width, int y)
{
	void *ctx = ONgTextContext;
	u32 now = GetTickCount();
	int idx[READY_SAID_MAX], n = 0, h;

	for (int i = 0; i < READY_SAID_MAX; i++) {
		if (!g_ready_said[i].on) continue;
		if (ready_said_age(i, now) >= READY_SAID_MS) { g_ready_said[i].on = 0; continue; }
		int k = n++;   /* oldest first */
		while (k > 0 && ready_said_age(i, now) > ready_said_age(idx[k - 1], now)) { idx[k] = idx[k - 1]; k--; }
		idx[k] = i;
	}
	if (!n || !ctx) return y;
	TSrContext_SetSize(ctx, (u32)g_ready_points);
	h = font_height(ctx);
	for (int j = 0; j < n; j++) {
		char line[MP_NAME_MAX + 16];
		u32 left = READY_SAID_MS - ready_said_age(idx[j], now);
		u32 alpha = left >= FIGHT_FADE_MS ? 255u : left * 255 / FIGHT_FADE_MS;
		fmt(line, "%s is ready", g_ready_said[idx[j]].name);
		text(line, width / 2, y, CENTER, alpha << 24 | (GREEN & 0xffffff));
		y += h + LINE_GAP;
	}
	TSrContext_SetSize(ctx, (u32)g_points);
	return y;
}

static void ONI_FC timer_display(void *timer)
{
	NetHud h;
	void *ctx = ONgTextContext;
	int width, height, y;
	u32 color, size;

	hud_timer_display(timer);   /* Oni's timer, scaled with the HUD */
	if (!ctx || !ONgGameState || !ONrLevel_GetCurrent()) return;
	net_hud(&h);
	int mp = h.state != NETHUD_OFF || (multiplayer_active() && multiplayer_map());
	if (!mp && !char_menu_open()) return;

	width = M3rScreen_Width();
	height = M3rScreen_Height();
	g_frame_no++;
	color = *(u32 *)((u8 *)ctx + 0xc);   /* the timer's color, put back after */
	size = corner_begin(ctx);
	y = height / 5;
	if (!mp) {   /* F2 outside multiplayer (a map script's ark_characterscreen_enabled): the menu alone */
		char_menu_draw(width, height);
		corner_end(ctx, size);
		TSrContext_SetColor(ctx, color);
		return;
	}

	/* first, so the screen's messages (warm-up, joining, connection) go over the names */
	if (h.state != NETHUD_LOBBY && h.state != NETHUD_STARTING) mp_names_draw(width, height);
	/* kicked: "Can't join: ..." alone, no F3 or "Connecting" for a lobby it can't enter */
	if (h.state == NETHUD_LOBBY && !char_menu_open() && !(h.joiner && h.problem == NETBAD_KICKED)) y = draw_lobby(&h, width, y);
	else if (h.state == NETHUD_STARTING && h.joining) {
		char line[80];
		fmt(line, "Joining the %s: catching up (%d%%)", h.warmup ? "warm-up" : "match", h.joining_pct);
		text(line, width / 2, y, CENTER, WHITE);
		y += g_line_height + LINE_GAP;
	} else if (h.state == NETHUD_STARTING) {
		text(h.warmup ? "Starting the warm-up..." : "Starting the match...", width / 2, y, CENTER, WHITE);
		y += g_line_height + LINE_GAP;
	} else {
		draw_score(&h, h.state == NETHUD_MATCH ? h.local_player : -1, width);
		draw_final_seconds(&h, width, height);
	}
	if (h.state == NETHUD_MATCH && !h.over && sudden_ms() > 0) y = draw_fight("SUDDEN DEATH!", sudden_ms(), width, y);
	y = draw_minute_left(&h, width, y);
	if (h.state == NETHUD_MATCH && h.fight_ms > 0 && !h.over) {
		y = draw_fight("FIGHT!", h.fight_ms, width, y);
		if (h.rewound_secs > 0) {   /* after a resync (net.c "Resync"; the user's wording) */
			char line[48];
			fmt(line, "Rewound %d second%s...", h.rewound_secs, h.rewound_secs == 1 ? "" : "s");
			text(line, width / 2, y, CENTER, WHITE);
			y += g_line_height + LINE_GAP;
		}
		if (players_one_moveset()) y = draw_one_moveset(width, y);
		if (players_one_family() >= 0) {   /* One Character: who everyone plays */
			char line[80];
			fmt(line, "Everyone plays %s", char_menu_family_label(players_one_family()));
			text(line, width / 2, y, CENTER, YELLOW);
			y += g_line_height + LINE_GAP;
		}
	}
	if (h.state == NETHUD_MATCH && h.warmup && !char_menu_open()) y = draw_lobby(&h, width, y);
	if ((h.state == NETHUD_LOBBY || (h.state == NETHUD_MATCH && h.warmup && !h.over)) && !char_menu_open())
		y = draw_ready_said(width, y);
	if (h.state == NETHUD_MATCH && h.joining == 2) {   /* in sync, its player comes in a moment later */
		text("Joining the game...", width / 2, y, CENTER, WHITE);
		y += g_line_height + LINE_GAP;
	}
	if (h.state == NETHUD_MATCH && !h.over && net_watching() != -1) {   /* /spectate */
		char line[96];
		int w = net_watching();
		if (w >= 0) fmt(line, "Watching %s (click: next player, /join: play)", mp_name(w));
		else fmt(line, "Free flight (click: watch a player, /join: play)");
		text(line, width / 2, y, CENTER, WHITE);
		y += g_line_height + LINE_GAP;
	}
	if (!(h.state == NETHUD_MATCH && h.over)) y = draw_vote(width, y);   /* (at the match's end: under its result) */
	if (h.state == NETHUD_MATCH && !h.over) draw_jam(width, height);
	if (h.state == NETHUD_LOBBY || h.state == NETHUD_STARTING || h.warmup) y = draw_problem(&h, width, y);
	/* the warm-up's F2 hint at the very top, in the chat hint's style (F2 does nothing while the
	 * chat or the pause menu has the keyboard) */
	if (h.state == NETHUD_MATCH && h.warmup && !h.over && !chat_blocking() && !live_menu_open() && !char_menu_open() && !dev_mode())
	{
		char hint[96];
		fmt(hint, "Press %s to change character and name.", ak_text(AK_CHAR_MENU));
		mp_hud_text_plain(hint, width / 2, WARMUP_HINT_Y, MP_CENTER, HINT_GRAY);
	}
	chat_draw(width, height);
	if (h.desynced) {
		char line[MAX_PATH + 48];
		fmt(line, "Out of sync with another PC (see %s)", log_path());
		text(line, width / 2, mp_hud_px(24), CENTER, RED);
	} else if (h.oos) {   /* this PC is in sync with the host, another isn't (net.c g_oos_heard) */
		char line[MP_NAME_MAX + 48];
		int p = 0;
		while (!(h.oos >> p & 1)) p++;
		fmt(line, "%s is out of sync with the server", mp_name(p));
		text(line, width / 2, mp_hud_px(24), CENTER, RED);
	}
	/* a vote at the match's end (the next map, 2026-11-21) goes under the result, which takes the
	 * vote's place at the top: before, no vote showed until the warm-up */
	if (h.state == NETHUD_MATCH && h.over) draw_vote(width, draw_over(&h, width, height) + GAP4);
	else if (h.state == NETHUD_MATCH) draw_connection(&h, width, y);   /* under the warm-up's lines */
	char_menu_draw(width, height);

	corner_end(ctx, size);
	TSrContext_SetColor(ctx, color);
}

/* Counts every frame, so the first figure after turning it on is a real one. The low half of the
 * performance counter is enough over 6 frames, and float math needs no 64-bit division (-nostdlib). */
static void ONI_FC console_display(void)
{
	static unsigned long long frequency;
	static u32 frames, start;
	static int fps;
	void *ctx = ONgTextContext;

	COrConsole_Display();
	if (fx_menu_open() && ctx && ONgGameState && ONrLevel_GetCurrent()) {   /* the O key's cloak effect menu (fx_menu.c) */
		u32 color = *(u32 *)((u8 *)ctx + 0xc), size = corner_begin(ctx);
		fx_menu_draw(M3rScreen_Width(), M3rScreen_Height());
		corner_end(ctx, size);
		TSrContext_SetColor(ctx, color);
	}
	if (lagometer_on() && ctx && !photo_active()) {   /* the lag-o-meter (lagometer.c) */
		u32 color = *(u32 *)((u8 *)ctx + 0xc), size = corner_begin(ctx);
		lagometer_draw(M3rScreen_Width(), M3rScreen_Height());
		corner_end(ctx, size);
		TSrContext_SetColor(ctx, color);
	}
	if (photo_active() && ctx) {   /* its bars, grid and keys, with the HUD hidden or not */
		u32 color = *(u32 *)((u8 *)ctx + 0xc), size = corner_begin(ctx);
		photo_draw(M3rScreen_Width(), M3rScreen_Height());
		corner_end(ctx, size);
		TSrContext_SetColor(ctx, color);
	}
	if (++frames >= FPS_REFRESH_FRAMES) {
		unsigned long long now = 0;
		u32 elapsed;

		if (!frequency) QueryPerformanceFrequency(&frequency);
		QueryPerformanceCounter(&now);
		elapsed = (u32)now - start;
		if (start && elapsed) fps = (int)(frames * (float)(long long)frequency / (float)(long long)elapsed + 0.5f);
		start = (u32)now;
		frames = 0;
	}
	music_draw();   /* the music player (P), over all of it */
	if (show_fps() && fps && ctx && ONgGameState && ONrLevel_GetCurrent() && !fx_menu_open()) {
		u32 color = *(u32 *)((u8 *)ctx + 0xc);
		char line[16];
		u32 size;
		int width = M3rScreen_Width(), w, shift;

		size = corner_begin(ctx);
		fmt(line, "%d FPS", fps);
		w = mp_hud_text_width(line, -1);
		if (w > g_fps_width) g_fps_width = w;
		if (g_score_drawn) shift = g_right_shift;   /* in line with the score under it */
		else shift = hud_center_shift(width, 0, MARGIN + g_fps_width, MARGIN / 2);
		text(line, width - MARGIN + shift, MARGIN, RIGHT, WHITE);
		corner_end(ctx, size);
		TSrContext_SetColor(ctx, color);
	} else {
		g_fps_width = 0;
	}
	if (!g_score_drawn) g_right_width = 0;   /* the block is gone: measured anew when it comes back */
	g_score_drawn = 0;
}

void mp_hud_install(void)
{
	if (!patch_call(ONcText_SpriteCall, (u32)M3rDraw_Sprite, (u32)text_sprite))
		log_msg("mp hud: text sprite call changed, the HUD's own text isn't scaled");
	big_font_install();
	if (patch_call(ONcTimer_DisplayCall, (u32)ONrTimer_Display, (u32)timer_display))
		log_msg("mp hud: lobby text and score on screen");
	patch_call(ONcConsole_DisplayCall, (u32)COrConsole_Display, (u32)console_display);
}
