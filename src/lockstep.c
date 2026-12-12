/* Lockstep core for multiplayer, step 1: record a level's input and replay it, comparing the
 * game state tick by tick. Multiplayer by input exchange only works if the same inputs give
 * the same game on every PC; this is the test for that.
 *
 *   ARKLITE_RECORD=<file>   record the next level played: its inputs and per-tick state
 *   ARKLITE_REPLAY=<file>   start the same level the same way; the recorded inputs replace
 *                           live input and every tick is compared, results in Arklite.log
 *
 * The game loop (0x4d4640) takes each frame's action records from LIrActionBuffer_Get
 * (0x403be0; Daodan's DDrActionBuffer_Get with its input patch), then runs the game update
 * (0x4fafb0, ECX count, EDX actions, [esp] &ticks run; call at 0x4d472b). The update runs
 * server time (gs+0x148) - game tick (gs+0x144) ticks, at most 6, and gives tick i the record
 * actions[i], or none past the count: 0x4fa6a0(ECX action), called at 0x4fb133. Each tick is
 * 1/60 s. A recording stores per frame the action records and, after every tick, the RNGs and
 * every character in use: a summary, and each dword of the character (0x16a0) and its active
 * data (0x2838) that changed since the last tick. A replay runs each frame's recorded ticks
 * with its recorded actions, so live input and the frame rate don't matter, and compares
 * every dword.
 *
 * Both RNG streams start at 0xfded (0x426dad), but menus and loading advance them, so the
 * recording starts from the RNG at the level's first update and the replay restores it.
 *
 * Fixes, always on, because multiplayer needs them on every PC:
 *   - The ambient sound players (0x480fa0, 0x481140, 0x4812a0) wait on the wall clock
 *     (UUrMachineTime_Sixtieths) and then pick sounds with the game RNG, as does the sound
 *     permutation pick (0x47f8d0) they use, so an ambient sound one frame earlier or later
 *     shifted the RNG for the AI. The weighted sound pick (0x480040) does the same with the
 *     local RNG inside ticks. All 10 calls now draw from Arklite's own sound RNG, and a
 *     sound started in a tick picks from a seed made from that tick (sound seeds below).
 *   - The local RNG (UUrLocalRandom, 0x426e30, seed 0x5326d8) is for effects, and drawing
 *     reseeds it (0x41e500, from the draw state setup 0x41e340, in draw code that also reads
 *     the wall clock). But the particle update (0x45c830 -> 0x45d610) runs inside the tick and
 *     uses it, and bullets are particles: a swat's knockback desynced one tick after an
 *     identical hit. Calls made inside a tick get their own stream, which only ticks advance.
 *     Esc opens the pause menu from inside a tick (utility input 0x4f6200 -> 0x4bec00 ->
 *     0x4d2c70), and a modal dialog keeps drawing the game, so every WMrDialog_ModalBegin call
 *     (8 sites) counts as outside the tick.
 *   - A character's speech line (state at +0x15f0: speaking, +0x15f4 sound handle, +0x15f8 end
 *     tick, +0x15fc priority) ended when its sound stopped playing (0x511ec0 at 0x516aba, which
 *     also moves the 3D sound) or failed to start for want of a channel (0x516b5a), both up to
 *     the sound card. Now it ends at its end tick: start tick + the sound's length in ticks
 *     (0x5125c0, from the sound data). The sound handle isn't compared.
 *   - The AI's path search (ASrPath_Generate 0x4bd8c0, OniFoxed Oni_AStar.c) adds a grid square's
 *     neighbours in one of four orders, the next one at every square it expands (dir_index, the
 *     shared search's +0x60, the search at *0x637108), and among squares of equal cost the open heap
 *     keeps that order: it picks between paths of equal length. dir_index was 0 only when Oni started
 *     and counted every square searched since, on every level, so each PC began a session from its
 *     own: an AI with two equally short ways took the other one on the other PC (Dragons' Arena,
 *     2026-12-02: a stand AI's path point 4 and 8 units off, host and joiner at 0 and 2 from the
 *     match's first tick). It goes back to 0 as every level begins (lockstep_level_begin).
 *   - Collision queries mark what they visited in a bit vector with an undo list (0x437d60:
 *     test-and-set, recording the index; 0x437d20 clears only the recorded bits; two of them,
 *     *0x5ccebc for the level octree with room for 4096 and *0x5ccec4 for quads with room for
 *     765, made at level load by 0x440f30). The bit was set before checking the room, so a query
 *     visiting more than that left bits set for good, and every later query skipped those
 *     quads: characters stopped colliding with them. The camera and the laser sight query the
 *     level too, differently on each PC, so each PC lost different walls (the network games'
 *     desyncs: a different number of wall contacts, active +0xb0, from identical state). Now
 *     a query that overflows the undo list gets the whole vector cleared at its clear (sizes
 *     noted where the vectors are made: 0x440f48, 0x440fa0, 0x440ff8). Marking itself is as
 *     before: an earlier fix that just stopped marking past the room made long queries (the
 *     beam weapon's) test the same entries over and over.
 *   - The particle update (0x45c830: ECX time in ticks, DL 1 = the tick's classes) runs twice:
 *     in the tick for the classes without flag 1 (class +4), and once per frame after the
 *     frame's ticks (0x4fb1c7, DL 0) for those with it (Bungie's decorative ones), stepping
 *     them by however many ticks that frame ran. Some of them hurt characters (their damage
 *     goes through TakeDamage outside the tick), so at different frame rates the same hit did
 *     different damage (a network game: 1 point on the host at 166 fps, 3 on the joiner at
 *     60 fps). Every tick now runs that update for its own time, inside the tick (so it draws
 *     from the tick's RNG streams); the per-frame call then finds its time reached and does
 *     nothing.
 *   - Decorative particles whose effects only look (no damage, explosion, glass, class change or
 *     impact, and none of that in what they emit or leave behind) draw from this PC's own
 *     effects stream even inside a tick: whether one exists, and how many children it emits,
 *     isn't the same on every PC (particle quality disables classes and halves decal limits,
 *     particle memory fills differently, a glow follows a body part another PC may not have
 *     animated), and each draw it made from the tick's stream moved every later draw on that
 *     PC. Matches with Quasi (v0.4.0, 2026-11-10) desynced three times right as player 1's
 *     Daodan glow started (super particles: decorative, created and started in the character
 *     update), with every character identical and only the tick's effects seed apart. See
 *     "Decorative particles" below.
 *
 * While recording or replaying, both RNGs keep their callers: each tick stores the return
 * addresses of the calls since the last tick (bit 31: outside a tick, bit 30: tick local
 * stream), so a desync in the RNG names the code that drew differently. */
#include "arklite.h"

#define ONrGameState_Update ((u32 (ONI_FC *)(u32, void *, u32 *))0x4fafb0)
#define ONcGameState_UpdateCall 0x4d472b
#define ONrGameState_Tick   ((void (ONI_FC *)(void *))0x4fa6a0)
#define ONcGameState_TickCall 0x4fb133
#define P3rUpdate           ((void (ONI_FC *)(u32, u32))0x45c830)   /* time, DL all classes */
#define P3cFrameUpdateCall  0x4fb1c7                   /* per-frame update, DL 0 */
#define ONgGameState       (*(u8 **)0x5ece7c)
#define UUrRandom           0x426e10                   /* u16 from the game LCG at 0x5326d4 */
#define UUrLocalRandom      0x426e30                   /* u16 from the effects LCG at 0x5326d8 */
#define UUgRandomSeed       (*(u32 *)0x5326d4)
#define UUgLocalRandomSeed  (*(u32 *)0x5326d8)
#define GS_SYNC_BEHIND(gs)  (*(u32 *)((gs) + 0x44))    /* ticks owed when behind */
#define GS_TICK(gs)         (*(u32 *)((gs) + 0x144))
#define GS_SERVER_TIME(gs)  (*(u32 *)((gs) + 0x148))
#define GS_CHARACTERS(gs)   ((gs) + 0x1260)
#define GS_ACTIVE_STOCK     0xb6268                    /* active characters, 0x2838 each */
#define ONrLevel_GetCurrent ((u16 (ONI_FC *)(void))0x5054c0)
/* cmp dx, imm16 in NewCharacter's free-slot search: 0x80, or 255 with char_limit.c */
#define ONgCharacterSlots   (*(u16 *)(0x4dac95 + 3))

#define CHR_SIZE     0x16a0
#define CHR_INUSE    0x8000                    /* Flags (+4) */
/* Active data: 0 none, else the slot is the low byte (the high byte holds flags, e.g. 0x8201
 * is slot 1; 0x4f1180 does the same) */
#define CHR_ACTIVE_INDEX(c) (*(u16 *)((c) + 2))
/* Drawn frames off screen (0x4e27d0, from the character draw pass 0x4e1540), 0 when on
 * screen. Auto-aim (0x4efad0, in the tick) only aims at characters with 0. The count depends on
 * the frame rate and on frames drawn behind a pause menu, so only "on screen" is compared. */
#define CHR_OFFSCREEN_FRAMES 0x163c
#define ACTIVE_SIZE  0x2838
#define IMG_SIZE     (CHR_SIZE + ACTIVE_SIZE)  /* a character and its active data */
#define IMG_DWORDS   (IMG_SIZE / 4)            /* 4022 */
#define ACTION_SIZE  0x30
#define MAX_ACTIONS  128                       /* stock buffer holds 120 */
#define MAX_CHARS    255
#define MAX_CALLS    16384                     /* RNG callers kept per tick */

#define REC_MAGIC    0x50524b41                /* "AKRP" */
#define REC_VERSION  9                         /* 9: word 11 in protocol 35's layout (arklite.h, 2026-11-29) */
#define FRAME_P2     1                         /* RecFrame.flags: player 2's record follows the actions */
#define FRAME_P2N    2                         /* network recording: player 2's record for every tick */
#define TAG_TICK     0x4b434954                /* "TICK" */
#define TAG_END      0x46444e45                /* "ENDF": end of a frame */

void *memcpy(void *, const void *, unsigned);   /* common.c */
void *memset(void *, int, unsigned);

__declspec(dllimport) int    WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) int    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) u32    WINAPI GetFileSize(HANDLE, u32 *);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI VirtualFree(void *, u32, u32);

/* File layout, little-endian:
 *   RecHeader, then the state at the level's first update (before any tick): a tick record
 *   per frame: RecFrame, actions[n_actions][0x30], player 2's record [0x30] if FRAME_P2,
 *              a tick record per tick run, TAG_END
 *   tick record: TAG_TICK, RecTick, RecChar[n_chars], then per character u32 n_changed and
 *                RecDword[n_changed], then u32 rng_callers[n_calls]
 * The dwords are of the character's image: the character (0x16a0), then its active data
 * (0x2838, zeros when not active); each one that changed since the character's last record. */
typedef struct { u32 magic, version, level, start_tick, seed, fpu_cw, tick_local_seed, reserved; } RecHeader;
typedef struct { u16 n_actions, flags; } RecFrame;
typedef struct { u32 tick, seed, n_chars, n_calls, fpu_cw, tick_local_seed, world; } RecTick;
typedef struct {
	u32 index, flags;
	int health;
	float pos[3], facing, vel[3];
} RecChar;
typedef struct { u32 index, value; } RecDword;

enum { MODE_OFF, MODE_RECORD, MODE_REPLAY };
enum { SESSION_WAIT, SESSION_RUN, SESSION_DONE };

static int g_mode, g_session;
static char g_path[MAX_PATH];
static u32 g_level, g_last_tick;
static u32 g_frames, g_ticks;
static u32 g_tick_in_frame;

/* images: the last recorded state of each character slot (record: written, replay: rebuilt) */
static u32 (*g_images)[IMG_DWORDS];
static u32 g_image_now[IMG_DWORDS];
static u8 g_ignore[IMG_DWORDS];           /* dwords that already differ at level start */

/* record */
static HANDLE g_out = INVALID_HANDLE_VALUE;
static u8 g_wbuf[0x10000];
static u32 g_wlen;
static RecDword g_changes[IMG_DWORDS];

/* replay */
static u8 *g_data;
static u32 g_size, g_pos;
static u8 g_replay_actions[MAX_ACTIONS * ACTION_SIZE];
static u32 g_rec_ticks;           /* recorded ticks in the current frame */
static u32 g_bad_ticks, g_first_bad_frame, g_first_bad_tick;
static u32 g_char_bad_ticks, g_first_char_bad_tick;   /* ticks where a character differs */
static int g_logged_diffs;        /* desyncs logged in detail, at most DIFFS_LOGGED */
#define DIFFS_LOGGED 3

/* RNG callers since the last tick, and per-tick state */
static u32 g_calls[MAX_CALLS], g_ncalls;
static int g_in_tick;
static int g_decor;   /* drawing for a decorative particle that only looks: this PC's stream (see below) */
static int g_trace;                       /* recording or replaying: keep RNG callers */
static u32 g_tick_local_seed TICK_STATE = 0xfded;   /* UUrLocalRandom inside ticks */
/* Who drew (2026-12-05). "Every character equal, only the tick's effects seed apart" is the desync that came back
 * most (the sections below), and each time naming the particle class whose draws differed took a recording
 * replayed twice with TEMP logs. Now each tick counts its draws from the tick's stream by the class whose code
 * was running (every road into a class's code goes through DECOR_CALL or the two register stubs), net.c keeps
 * the counts of the last 256 ticks, and the desync dump's tick file carries them with the classes' names:
 * tools/desync_ticks.py shows the first tick whose counts differ on two PCs. Not game state: never hashed. */
static TickDraws g_draws;
static int g_draw_cls = -1;   /* the class whose code runs, -1: none */
static u32 g_fpu_cw;                      /* at the start of this tick */

static u32 fpu_control_word(void)
{
	u16 cw;
	__asm__ volatile("fnstcw %0" : "=m"(cw));
	return cw;
}

/* Network games: the x87 control word at the session's start (0: not watching). A tick that starts
 * with another one is logged once a session: x87 precision and rounding come from it, so floats
 * would round differently from the other PCs' (a desync of a few float steps, 2026-11-13 report:
 * a hit's knockback one bit apart on two Windows PCs, cause not shown). */
static u32 g_fpu_watch, g_fpu_told;
static u32 g_sse, g_mxcsr_watch, g_mxcsr_told;   /* the same for SSE's control register (Daodan's or a driver's SSE code) */
#define MXCSR_CONTROL 0xffc0   /* rounding, flush-to-zero, denormals-are-zero, the masks; not the sticky flags (bits 0-5) */

static u32 mxcsr(void)
{
	u32 v = 0;
	if (g_sse) __asm__ volatile("stmxcsr %0" : "=m"(v));
	return v;
}

void lockstep_fpu_watch(u32 cw)
{
	if (!g_sse) {
		u32 a = 1, b, c, d;
		__asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
		g_sse = d >> 25 & 1;
	}
	g_fpu_watch = cw;
	g_mxcsr_watch = cw ? (mxcsr() & MXCSR_CONTROL) | 0x80000000u : 0;   /* (bit 31: watching) */
	g_fpu_told = g_mxcsr_told = 0;
}

/* The x87 results of this PC: sin, cos, tan, atan2, sqrt, log2 and 2^x of fixed numbers, large
 * ones included, under the control word in place now, hashed. Two PCs of a session must show the
 * same value, or the same code gives them different floats (a CPU's own x87 maths, or a
 * different control word) */
u32 lockstep_fpu_fingerprint(void)
{
	static const float in[] = { 0.1f, 0.5f, 0.7853982f, 1.0f, 1.5707964f, 2.0f, 3.1415927f, 4.712389f, 6.2831855f, 10.0f,
	                            100.0f, 1000.0f, 12345.678f, 1e6f, 3e7f, -0.3f, -2.5f, -100.0f, 0.001f, 1e-6f };
	u32 h = 0x811c9dc5u;
	for (u32 i = 0; i < sizeof in / sizeof in[0]; i++) {
		float x = in[i], r[7];
		u8 ext[10];
		__asm__ volatile("flds %1\n\tfsin\n\tfstps %0" : "=m"(r[0]) : "m"(x));
		__asm__ volatile("flds %1\n\tfcos\n\tfstps %0" : "=m"(r[1]) : "m"(x));
		__asm__ volatile("flds %1\n\tfptan\n\tfstp %%st(0)\n\tfstps %0" : "=m"(r[2]) : "m"(x));
		__asm__ volatile("flds %1\n\tfld1\n\tfpatan\n\tfstps %0" : "=m"(r[3]) : "m"(x));
		__asm__ volatile("flds %1\n\tfabs\n\tfsqrt\n\tfstps %0" : "=m"(r[4]) : "m"(x));
		__asm__ volatile("fld1\n\tflds %1\n\tfabs\n\tfyl2x\n\tfstps %0" : "=m"(r[5]) : "m"(x));
		__asm__ volatile("flds %1\n\tfsin\n\tf2xm1\n\tfstps %0" : "=m"(r[6]) : "m"(x));   /* (f2xm1 needs |x| <= 1) */
		__asm__ volatile("flds %1\n\tfsin\n\tfstpt %0" : "=m"(ext) : "m"(x));   /* all 64 bits, before rounding to a float */
		for (u32 k = 0; k < 7; k++) h = (h ^ *(u32 *)&r[k]) * 0x01000193u;
		for (u32 k = 0; k < 10; k++) h = (h ^ ext[k]) * 0x01000193u;
	}
	return h;
}

u32 lockstep_mxcsr(void) { return mxcsr(); }

/* ---- RNG ---------------------------------------------------------------------------------- */

/* Each replaces a function that only touches EAX, so they keep every other register. */
#pragma clang diagnostic ignored "-Wexcessive-regsave"   /* __builtin_return_address isn't a call */
__attribute__((no_caller_saved_registers)) static u32 game_random(void)
{
	u32 from = (u32)__builtin_return_address(0);
	if (g_ncalls < MAX_CALLS) g_calls[g_ncalls] = from | (g_in_tick ? 0 : 0x80000000u);
	g_ncalls++;
	UUgRandomSeed = UUgRandomSeed * 0x19660d + 0x3c6ef35f;
	return UUgRandomSeed >> 16;
}

__attribute__((no_caller_saved_registers)) static u32 local_random(void)
{
	if (!g_in_tick || g_decor) {   /* drawing, or a decorative particle: the original stream */
		UUgLocalRandomSeed = UUgLocalRandomSeed * 0x19660d + 0x3c6ef35f;
		return UUgLocalRandomSeed >> 16;
	}
	if (g_trace) {
		if (g_ncalls < MAX_CALLS) g_calls[g_ncalls] = (u32)__builtin_return_address(0) | 0x40000000u;
		g_ncalls++;
	}
	g_draws.total++;
	if (g_draw_cls < 0) g_draws.other++;
	else {
		u32 i = 0;
		while (i < DRAW_CLASSES && g_draws.by[i].n && g_draws.by[i].cls != (u16)g_draw_cls) i++;
		if (i == DRAW_CLASSES) g_draws.more++;
		else {
			g_draws.by[i].cls = (u16)g_draw_cls;
			if (g_draws.by[i].n < 0xffff) g_draws.by[i].n++;
		}
	}
	g_tick_local_seed = g_tick_local_seed * 0x19660d + 0x3c6ef35f;
	return g_tick_local_seed >> 16;
}

/* The sound RNG. Out of the ticks (ambient timing on the wall clock) it's one stream per PC.
 * A sound the game starts in a tick picks its sound from a seed both PCs agree on: a hash of
 * the tick, the sound's place among the tick's sound starts and the game RNG seed then (a
 * character's taunt or speech line sounded different on each PC before this). A stream can't
 * do it: the pick only runs when the PC's sound card has a free channel, a rollback's re-run
 * ticks don't play one-shot sounds, and speech lines (SS2 ambients) pick in the sound update
 * (0x480c20), when the sound card is ready.
 *   - one-shot sounds (impulses, 0x480440): the start sets the tick stream's seed
 *   - ambients (0x4821f0): the start gives its play id (*0x5eb70c + 1) a seed; the ambient's
 *     state machine (0x480c20, ECX the ambient, 5 calls) draws from it */
#define SSiImpulse_DriverRead   0x480443   /* mov al,[0x5eb757]: the impulse player's first test */
#define SSiAmbient_DriverRead   0x4821f3   /* the same in the ambient start */
#define SSiImpulse_PlayDriverRead 0x480560 /* and in the group player every one-shot sound starts in */
#define SSgDriverOn             (*(u8 *)0x5eb757)
#define SSgAmbientPlayID        (*(u32 *)0x5eb70c)   /* the last play id given */

__declspec(dllimport) u32 WINAPI GetCurrentThreadId(void);

static u32 g_sound_seed = 0xfded;
static u32 g_tick_tid;            /* the thread running the tick */
static u32 g_tick_sounds;         /* sounds started so far in this tick */
static u32 g_tick_sound_seed;
static u32 g_ambient_seed[256];   /* by play id */
static u8 *g_ambient;             /* the ambient whose state machine runs, and its thread */
static u32 g_ambient_tid;
static u8 g_impulses_muted;       /* rollback's re-run ticks (rollback_impulses) */

static int sound_in_tick(void)
{
	return g_in_tick && GetCurrentThreadId() == g_tick_tid;
}

/* live_menu.c: whether this is a tick's code (on the thread running it) */
int lockstep_in_tick(void)
{
	return sound_in_tick();
}

static u32 tick_sound_seed(void)
{
	u32 h = GS_TICK(ONgGameState) * 0x9e3779b1u ^ g_tick_sounds * 0x85ebca77u ^ UUgRandomSeed;
	h ^= h >> 16; h *= 0x7feb352du;
	h ^= h >> 15; h *= 0x846ca68bu;
	return h ^ h >> 16;
}

__attribute__((no_caller_saved_registers)) static u32 sound_random(void)
{
	u32 tid = GetCurrentThreadId(), *s = &g_sound_seed;
	if (g_ambient && g_ambient_tid == tid) s = &g_ambient_seed[*(u32 *)g_ambient & 0xff];
	else if (g_in_tick && tid == g_tick_tid) s = &g_tick_sound_seed;
	*s = *s * 0x19660d + 0x3c6ef35f;
	return *s >> 16;
}

static int g_play_hooked;          /* impulse_play decides which one-shot sounds re-run ticks play */

static u32 impulse_start(void)
{
	if (sound_in_tick()) {
		g_tick_sounds++;
		g_tick_sound_seed = tick_sound_seed();
	}
	return g_impulses_muted && !g_play_hooked ? 0 : SSgDriverOn;
}

/* One-shot sounds in rollback's re-run ticks. Every one-shot sound starts in 0x480560 (ECX the
 * sound group, 8th argument the impulse when 0x480440 calls it). Muting them all while
 * ticks re-ran lost every sound only the corrected run has: the other player's input arrives
 * a few ticks late, so their taunt, shot or hit first runs in a re-run tick (the Mercury Bow's
 * shot, the taunt heard only when the guess "still held" was right). Now each tick remembers
 * the sounds its runs started (group and impulse, in order), and a re-run plays a sound only
 * when it starts more of it than the tick's runs before did: a little late, not twice. Which
 * sounds play is never game state (the sound card decides as much), so the PCs stay in sync.
 *
 * A late input also moves sounds: the guess (the last input, held) started a move, or the next
 * part of a combo, a tick or a few earlier or later than the real input does, and so the move's
 * sound. The first run played it at one tick, the re-run started it at another, where no run had
 * played it: heard twice (2026-11-15 test build, /bug: a ninja's "double flip kick" sound twice).
 * So each sound a run plays is claimed by that run; a rollback leaves the sounds of the ticks it
 * takes back unclaimed (played_rewound), and a run that starts a sound takes an unclaimed one of
 * the same group and impulse, at its own tick or up to PLAYED_SHIFT ticks away, instead of playing
 * it again. Unclaimed ones are the guess's sounds the real inputs moved or never made: the first
 * kind is matched, the second was heard once already. */
#define PLAYED_TICKS 64
#define PLAYED_MAX   32
#define PLAYED_SHIFT 12   /* ticks a late input can move a sound (rollbacks go back 10 at most) */
typedef struct { u32 tick, n, claimed, sig[PLAYED_MAX]; } Played;   /* claimed: bit k, sig[k] is the current run's */
static Played g_played[PLAYED_TICKS];
static u32 g_play_tick;              /* the tick running */
static u32 g_played_moved;           /* sounds not played twice: an earlier run played them at a tick nearby */
/* A resync (net.c "Resync") runs seconds of ticks again, older than g_played holds: their sounds
 * were heard once already, so none plays (the last PLAYED_TICKS ticks run with this off, as a
 * rollback's do) */
static u8 g_sounds_quiet;

void lockstep_sounds_quiet(int on) { g_sounds_quiet = (u8)(on != 0); }

static void played_tick_begin(u32 tick)
{
	Played *p = &g_played[tick % PLAYED_TICKS];
	g_play_tick = tick;
	if (!g_impulses_muted || p->tick != tick) {   /* the tick's first run */
		p->tick = tick;
		p->n = 0;
		p->claimed = 0;
	}
}

/* A rollback's re-run starts at tick from: the sounds earlier runs played from there on belong to no run until one starts them again */
static void played_rewound(u32 from)
{
	for (u32 i = 0; i < PLAYED_TICKS; i++)
		if (g_played[i].tick >= from) g_played[i].claimed = 0;
}

/* An unclaimed sig in p: claimed now (1), or none (0) */
static int played_claim(Played *p, u32 sig)
{
	for (u32 k = 0; k < p->n; k++)
		if (p->sig[k] == sig && !(p->claimed >> k & 1)) {
			p->claimed |= 1u << k;
			return 1;
		}
	return 0;
}

static u32 impulse_play(u32 group, u32 impulse)
{
	Played *p = &g_played[g_play_tick % PLAYED_TICKS];
	u32 sig = group * 0x9e3779b1u ^ impulse;
	if (!SSgDriverOn) return 0;
	if (!sound_in_tick()) return !g_impulses_muted;
	if (g_sounds_quiet) return 0;
	if (played_claim(p, sig)) return 0;   /* an earlier run of the tick played it */
	for (u32 d = 1; d <= PLAYED_SHIFT; d++)   /* or of a tick nearby, the nearest first: the same sound, moved */
		for (int side = 0; side < 2; side++) {
			u32 t = side ? g_play_tick + d : g_play_tick - d;
			Played *q = &g_played[t % PLAYED_TICKS];
			if (q->tick == t && q->n && played_claim(q, sig)) {
				g_played_moved++;
				return 0;
			}
		}
	if (p->n < PLAYED_MAX) {
		p->claimed |= 1u << p->n;
		p->sig[p->n++] = sig;
	}
	return 1;
}

/* In place of 0x480560's mov al,[0x5eb757]: ECX, EDX kept */
__attribute__((naked)) static void impulse_play_stub(void)
{
	__asm__ volatile(
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"pushl 0x2c(%%esp)\n\t"   /* the impulse (8th argument, past our and the caller's returns) */
		"pushl %%ecx\n\t"         /* the sound group */
		"call %c0\n\t"
		"addl $8, %%esp\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"ret\n" :: "i"(impulse_play));
}

static u32 ambient_start(void)
{
	u32 id = SSgAmbientPlayID + 1, seed;
	if (id == 0xffffffffu) id = 0;   /* as 0x4821f0 counts */
	if (sound_in_tick()) {
		g_tick_sounds++;
		seed = tick_sound_seed();
	} else {
		seed = g_sound_seed = g_sound_seed * 0x19660d + 0x3c6ef35f;
	}
	g_ambient_seed[id & 0xff] = seed;
	return SSgDriverOn;
}

/* rollback.c: the table started an ambient again and got back the play a restore took
 * ("Ambient plays a restore takes"): a sound start of the tick all the same, so the tick's later
 * sounds pick as on a PC whose run started it anew */
void lockstep_ambient_kept(void)
{
	if (sound_in_tick()) g_tick_sounds++;
}

/* In place of the 5-byte mov al,[0x5eb757]: AL as it would read, every other register kept */
#define DRIVER_READ_STUB(name, fn) \
	__attribute__((naked)) static void name(void) \
	{ \
		__asm__ volatile( \
			"pushl %%ecx\n\t" \
			"pushl %%edx\n\t" \
			"call %c0\n\t" \
			"popl %%edx\n\t" \
			"popl %%ecx\n\t" \
			"ret\n" :: "i"(fn)); \
	}

DRIVER_READ_STUB(impulse_start_stub, impulse_start)
DRIVER_READ_STUB(ambient_start_stub, ambient_start)

/* What the 5 calls went to before (0x480c20, or volume.c's wrapper of it, installed first) */
static u32 (ONI_FC *g_ambient_next)(u8 *, u32);

static u32 ONI_FC ambient_update(u8 *ambient, u32 edx)
{
	u8 *was = g_ambient;
	u32 was_tid = g_ambient_tid, r;
	g_ambient_tid = GetCurrentThreadId();
	g_ambient = ambient;
	r = g_ambient_next(ambient, edx);
	g_ambient = was;
	g_ambient_tid = was_tid;
	return r;
}

/* net.c, at a network session's end: one-shot sounds a run didn't play again since the last call (impulse_play) */
u32 lockstep_sounds_moved(void)
{
	u32 n = g_played_moved;
	g_played_moved = 0;
	return n;
}

/* 1: impulse_play decides per sound, nothing more to patch */
int lockstep_impulses_mute(int muted)
{
	if (muted && !g_impulses_muted) played_rewound(GS_TICK(ONgGameState));   /* (the game was just put back to that tick) */
	g_impulses_muted = (u8)muted;
	return g_play_hooked;
}

static void sound_seeds_install(void)
{
	static const u8 read[5] = { 0xa0, 0x57, 0xb7, 0x5e, 0x00 };
	static const u32 updates[] = { 0x480c04, 0x481dfb, 0x48237d, 0x48379d, 0x483dc7 };
	const u32 n = sizeof updates / sizeof updates[0];
	u8 b[5] = { 0xe8 };
	u32 rel;

	u32 next = 0;

	/* volume.c wraps the same 5 calls (one wrapper for all); chain to whatever they call */
	for (u32 i = 0; i < n; i++) {
		const u8 *p = (const u8 *)updates[i];
		u32 to = updates[i] + 5 + *(u32 *)(p + 1);
		if (p[0] != 0xe8 || (next && to != next)) {
			log_msg("sound seeds: 0x%x changed, skipped (sounds pick differently on each PC)", updates[i]);
			return;
		}
		next = to;
	}
	g_ambient_next = (u32 (ONI_FC *)(u8 *, u32))next;
	if (!code_matches(SSiImpulse_DriverRead, read, 5) || !code_matches(SSiAmbient_DriverRead, read, 5)) {
		log_msg("sound seeds: 0x%x/0x%x changed, skipped (sounds pick differently on each PC)",
		        SSiImpulse_DriverRead, SSiAmbient_DriverRead);
		return;
	}
	rel = (u32)impulse_start_stub - (SSiImpulse_DriverRead + 5);
	memcpy(b + 1, &rel, 4);
	patch_write(SSiImpulse_DriverRead, b, 5);
	rel = (u32)ambient_start_stub - (SSiAmbient_DriverRead + 5);
	memcpy(b + 1, &rel, 4);
	patch_write(SSiAmbient_DriverRead, b, 5);
	for (u32 i = 0; i < n; i++) patch_call(updates[i], next, (u32)ambient_update);
	log_msg("sound seeds: sounds started in a tick pick the same on every PC");
	if (code_matches(SSiImpulse_PlayDriverRead, read, 5)) {
		rel = (u32)impulse_play_stub - (SSiImpulse_PlayDriverRead + 5);
		memcpy(b + 1, &rel, 4);
		patch_write(SSiImpulse_PlayDriverRead, b, 5);
		g_play_hooked = 1;
		log_msg("sound seeds: rollback's re-run ticks play the one-shot sounds their first run didn't");
	}
}

static void sound_rng_install(void)
{
	static const u32 sites[][2] = {
		{ 0x47f997, UUrRandom }, { 0x47f9be, UUrRandom },   /* 0x47f8d0: sound permutation pick */
		{ 0x48009d, UUrLocalRandom },                       /* 0x480040: weighted sound pick */
		{ 0x480fb1, UUrRandom },                            /* 0x480fa0: ambient sound start */
		{ 0x4811a9, UUrRandom }, { 0x4811de, UUrRandom },   /* 0x481140: ambient detail */
		{ 0x48124b, UUrRandom },
		{ 0x4815a8, UUrRandom }, { 0x4815dd, UUrRandom },   /* 0x4812a0: ambient update */
		{ 0x48164a, UUrRandom },
	};
	const u32 n = sizeof sites / sizeof sites[0];
	for (u32 i = 0; i < n; i++) {
		const u8 *p = (const u8 *)sites[i][0];
		if (p[0] != 0xe8 || sites[i][0] + 5 + *(u32 *)(p + 1) != sites[i][1]) {
			log_msg("sound RNG: 0x%x changed, skipped (sounds keep using the game RNGs)", sites[i][0]);
			return;
		}
	}
	for (u32 i = 0; i < n; i++) patch_call(sites[i][0], sites[i][1], (u32)sound_random);
	log_msg("sound RNG: %d sound calls moved off the game RNGs", n);
}

static int jump_to(u32 addr, const u8 *expected, void *target)
{
	u8 jmp[5] = { 0xe9 };
	u32 rel = (u32)target - (addr + 5);

	if (!code_matches(addr, expected, 5)) return 0;
	memcpy(jmp + 1, &rel, 4);
	patch_write(addr, jmp, sizeof jmp);
	return 1;
}

/* A modal dialog opened from a tick (the pause menu) draws the game until it closes */
static u16 ONI_FC modal_begin(u32 id, WMtWindow *parent, WMtDialogProc proc, u32 param, u32 *result)
{
	int in_tick = g_in_tick;
	u16 r;

	g_in_tick = 0;
	r = live_menu_modal(id, parent, proc, param, result, in_tick);
	g_in_tick = in_tick;
	return r;
}

/* ---- Collision visited bits ------------------------------------------------------------- */

#define ONcVisited_TestSet  0x437d60
#define ONcVisited_Clear    0x437d20
#define ONrVisited_New      ((u32 *(ONI_FC *)(u32, u32))0x437ce0)   /* room, bits */

/* The vectors made at level load (*0x5ccebc, *0x5ccec4, *0x5ccec0), their sizes in bits, and
 * whether a query overflowed the undo list since the last clear */
static struct { u32 *v; u32 bits; int overflowed; } g_visited[8];

static u32 *ONI_FC visited_new(u32 room, u32 bits)
{
	static u32 next;
	u32 *v = ONrVisited_New(room, bits);
	int k;

	if (!v) return v;
	for (k = 0; k < 8 && g_visited[k].v != v; k++) {}
	if (k == 8) k = next++ % 8;   /* each level load makes new ones: reuse the oldest slots */
	g_visited[k].v = v;
	g_visited[k].bits = bits;
	g_visited[k].overflowed = 0;
	return v;
}

/* ECX: { u8 *bits; int room; int count; u32 undo[room]; }, EDX: the index; 1 if already
 * visited. As Oni's, plus a note when the undo list is full. */
static u32 ONI_FC visited_test_set(u32 *v, u32 i)
{
	u8 *bits = (u8 *)v[0], m = (u8)(1u << (i & 7));
	if (bits[i >> 3] & m) return 1;
	bits[i >> 3] |= m;
	if ((int)v[2] < (int)v[1]) {
		v[3 + v[2]] = i;
		v[2]++;
	} else {
		for (int k = 0; k < 8; k++)
			if (g_visited[k].v == v) g_visited[k].overflowed = 1;
	}
	return 0;
}

/* The original keeps EDX (its callers may still use the index), so keep it here too */
__attribute__((naked)) static void visited_entry(void)
{
	__asm__ volatile(
		"pushl %%edx\n\t"
		"call %c0\n\t"
		"popl %%edx\n\t"
		"ret\n" :: "i"(visited_test_set));
}

/* Undo the recorded bits, as Oni does; after an overflow, clear the whole vector */
static void ONI_FC visited_clear(u32 *v)
{
	u8 *bits = (u8 *)v[0];
	for (int k = 0; k < 8; k++)
		if (g_visited[k].v == v && g_visited[k].overflowed) {
			memset(bits, 0, (g_visited[k].bits + 7) / 8);
			g_visited[k].overflowed = 0;
			v[2] = 0;
			return;
		}
	for (u32 n = 0; n < v[2]; n++) {
		u32 i = v[3 + n];
		bits[i >> 3] &= (u8)~(1u << (i & 7));
	}
	v[2] = 0;
}

/* Every tick starts with the three vectors empty. Oni leaves a query's marks set and clears them
 * at the start of the next query, from the undo list; a set bit the list doesn't hold is never
 * cleared and hides its quad from every later query. Rollback made such bits: the vectors are
 * written inside ticks and between them (the camera's and drawing's queries, each PC its own), and
 * a restore puts back only the words ticks alone change, so the bits and their undo list could
 * come back from different moments. The joiner of the bot test of 2026-11-08 gathered 4 to 39
 * of them over a session (the host none), its queries lost walls, and its player 2 went through
 * a wall the host's stopped at: 4 wall contacts (active +0xb0) on the host, 0 on the joiner, with
 * the same inputs and seeds. Wiped at the tick body's start (also the re-runs and the rollback
 * check's), every PC starts each tick's queries from the same empty vectors: what the next query's
 * own clear would leave, so the game plays as before. */
static void visited_wipe(void)
{
	u32 *vs[3] = { *(u32 **)0x5ccebc, *(u32 **)0x5ccec0, *(u32 **)0x5ccec4 };
	for (int i = 0; i < 3; i++) {
		u32 *v = vs[i];
		if (!v) continue;
		for (int k = 0; k < 8; k++)
			if (g_visited[k].v == v) {
				memset((u8 *)v[0], 0, (g_visited[k].bits + 7) / 8);
				g_visited[k].overflowed = 0;
				v[2] = 0;
			}
	}
}

static void visited_install(void)
{
	static const u8 test_entry[] = { 0x56, 0x8b, 0xf1, 0x8b, 0x0e };    /* push esi; mov esi,ecx; mov ecx,[esi] */
	static const u8 clear_entry[] = { 0x56, 0x8b, 0xf1, 0x57, 0x33 };   /* push esi; mov esi,ecx; push edi; xor.. */
	static const u32 new_sites[] = { 0x440f48, 0x440fa0, 0x440ff8 };

	for (u32 k = 0; k < 3; k++) {
		const u8 *q = (const u8 *)new_sites[k];
		if (q[0] != 0xe8 || new_sites[k] + 5 + *(u32 *)(q + 1) != (u32)ONrVisited_New ||
		    !code_matches(ONcVisited_TestSet, test_entry, 5) || !code_matches(ONcVisited_Clear, clear_entry, 5)) {
			log_msg("collision: visited marks code changed, skipped");
			return;
		}
	}
	for (u32 k = 0; k < 3; k++) patch_call(new_sites[k], (u32)ONrVisited_New, (u32)visited_new);
	jump_to(ONcVisited_TestSet, test_entry, visited_entry);
	jump_to(ONcVisited_Clear, clear_entry, visited_clear);
	log_msg("collision: visited marks are always undone, and wiped at every tick's start (walls no longer go missing)");
}

/* ---- Two-sided quads ------------------------------------------------------------------- *
 * Collision makes a second, flipped contact for a two-sided quad, one with any of the flags
 * 0x2a0 (AKcGQ_Flag_2Sided: Transparent 0x80, DrawBothSides 0x200 and Jello 0x20). But Jello is
 * the camera's own mark: each frame it sets 0x20 on the quads between it and the character it
 * follows (to draw them see-through) and the next camera update clears them again (0x41aab0,
 * from 0x4d5ca0, which also runs after every tick). So the walls near the character each PC's
 * camera follows were two-sided on that PC only: in a network game one player's wall contacts
 * (active +0xb0) came out different on the two PCs from identical state, 5 on one and 10 on
 * the other, and the player ended up a little elsewhere (the out-of-syncs where only one
 * player's position was off, by a few float steps up to 0.4 units). The four tests (wall
 * contacts for characters 0x4ebf81, for objects 0x43b9ef, and the other two collision paths
 * 0x443c3b, 0x49ed15) leave Jello out. The camera's clear takes it only off quads a frame drew:
 * see the next section. Found with two bot-played instances (net.c's tick-by-tick dump and a
 * temporary log of each move step's contacts before Oni's filter 0x43a9a0). */
static void two_sided_install(void)
{
	static const struct { u32 at; u8 len; u8 code[3]; } sites[] = {
		{ 0x4ebf81, 3, { 0xf7, 0x42, 0x30 } },   /* test [edx+0x30], 0x2a0 */
		{ 0x43b9ef, 2, { 0xf7, 0xc7 } },         /* test edi, 0x2a0 */
		{ 0x443c3b, 3, { 0xf7, 0x47, 0x30 } },   /* test [edi+0x30], 0x2a0 */
		{ 0x49ed15, 3, { 0xf7, 0x40, 0x30 } },   /* test [eax+0x30], 0x2a0 */
	};
	const u32 n = sizeof sites / sizeof sites[0];
	for (u32 i = 0; i < n; i++)
		if (!code_matches(sites[i].at, sites[i].code, sites[i].len) || *(const u32 *)(sites[i].at + sites[i].len) != 0x2a0) {
			log_msg("collision: two-sided test at 0x%x changed, skipped (the camera's see-through walls stay two-sided)", sites[i].at);
			return;
		}
	for (u32 i = 0; i < n; i++) patch_byte(sites[i].at + sites[i].len, 0xa0, 0x80);
	log_msg("collision: walls the camera shows see-through aren't two-sided (same walls on every PC)");
}

/* ---- The camera's see-through marks in network games ---------------------------------- *
 * "Level data never keeps Jello" above wasn't so. The camera update (0x4d5ca0, OniFoxed
 * CArUpdate_Internal) first clears the marks the last drawn frame drew (M3rGeom_Clear_Jello:
 * only quads that frame drew as see-through) and then marks the quads between it and its
 * character again (CAiTrackJello, while cm_jello's byte 0x54d64c is on). It runs after every
 * tick (0x4fb141) as well as once a frame (0x4fb170), so the marks of a tick no frame drew
 * after stayed on, and the next tick's game read them: whenever a PC runs more than one tick a
 * frame (a slow frame, a joiner catching up, a recording played fast). The game reads Jello in
 * more places than the four tests above: a character's ground test (OniFoxed
 * FindGroundCollision: a two-sided quad behind the character's feet is floor only while
 * marked), objects' collision (skips marked quads), weapon auto-aim's line of sight and AI
 * movement. Seen 2026-11-29 (710bddc, Condemned): the host's recording of a match whose two PCs
 * agreed on all 300 hashes came apart at tick 10500 when played fast (on Wine and on Windows):
 * one tick after a player's respawn, his ground test found floor quad 0x2bdd on the players' PCs
 * and at the game's speed, none when played fast (he fell); with every mark cleared before each
 * tick it played to the end, 300 hashes equal. Three of the night's 20 Condemned recordings came
 * apart that way; with this, none of the night's 46 recordings does.
 * In network games (and their playback) no tick sees a mark: every mark comes off before each of
 * Oni's updates (lockstep_jello_clear: once a frame from update_hook, and in net.c run_update,
 * since a joiner catching up and a playback run several updates a frame, each ending with the
 * frame's camera call), and the camera's per-tick call runs with the marking off (net.c
 * camera_update, lockstep_jello_tick). Clearing once a frame wasn't enough: in a hidden test of
 * four players (2026-11-29) each joiner's ticks saw marks while it caught up with the warm-up,
 * 307 to 706 of them. The frame's own call still marks, after the ticks, for the drawing: the
 * see-through walls look as they did. Single player is as stock. */
#define CAgJello                (*(volatile u8 *)0x54d64c)   /* cm_jello (0x4d5b30); CAiTrackJello reads it at 0x4d6b5f */
static int g_jello_ok;

static void jello_install(void)
{
	static const u8 set[] = { 0x88, 0x0d, 0x4c, 0xd6, 0x54, 0x00 }, read[] = { 0xa0, 0x4c, 0xd6, 0x54, 0x00 };
	if (!code_matches(0x4d5b3c, set, sizeof set) || !code_matches(0x4d6b5f, read, sizeof read)) {
		log_msg("camera marks: cm_jello's byte isn't at 0x54d64c, left alone (in network games ticks can see each PC's see-through walls)");
		return;
	}
	g_jello_ok = 1;
	log_msg("camera marks: in network games no tick sees the walls a PC's camera shows see-through");
}

/* Every quad's Jello mark off: the level's quads (environment [[gs+0x150]+0x40] +0xc, count +0x14,
 * 0x38-byte entries from +0x18, flags +0x30) */
void lockstep_jello_clear(void)
{
	u8 *gs = ONgGameState, *level, *env, *quads;
	if (!g_jello_ok || !gs || !(level = *(u8 **)(gs + 0x150)) || !(env = *(u8 **)(level + 0x40)) || !(quads = *(u8 **)(env + 0xc)))
		return;
	for (u32 i = 0, n = *(u32 *)(quads + 0x14); i < n; i++) *(u32 *)(quads + 0x18 + i * 0x38 + 0x30) &= ~0x20u;
}

/* net.c camera_update, around the camera's per-tick call in a network game: on 1 turns the marking off
 * and returns what it was (0x100 if left alone), on 0 puts back what was */
u32 lockstep_jello_tick(int on, u32 was)
{
	if (!g_jello_ok) return 0x100;
	if (on) {
		was = CAgJello;
		CAgJello = 0;
		return was;
	}
	if (was != 0x100) CAgJello = (u8)was;
	return 0;
}

/* ---- Collision query log ---------------------------------------------------------------- *
 * While recording, every level collision query made in a tick (0x441cb0: ECX the level's
 * collision, EDX the sphere (x, y, z, radius), [the move], [quad flags to skip], [most
 * results]; ret 0xc; results: count *0x6a906c (u16), 0x48 bytes each from 0x6a9080, the quad
 * at +0x28 and the contact point at +0x1c) goes to <recording>.col with its input, its result
 * and the visited marks left over in the three vectors (set bits the undo list doesn't hold,
 * which would hide quads from it). tools/col_diff.py compares two PCs' logs and prints the
 * first query that differs. A character's wall contacts (active +0xb0) come from these
 * queries in its environment callback (call at 0x4ebddf).
 *
 * Its contacts then go through the physics move step 0x43a710 (ECX the physics context, EDX the
 * move): the environment callback (context's callbacks +0x148, +4) and the object callback
 * (+8) fill 0x28-byte contacts (+0 kind: 0 level, 1 object; +8 the plane; +0x18 the point;
 * +0x24 the squared distance), 0x43a9a0 drops some (unless context +0x128 has 0x100), the
 * sort at 0x43a80b (qsort 0x51e8b1) orders them by distance, and unless context +0x128 has
 * 0x800 the first contact whose push (0x433da0) is at least 1/1024 moves the character and makes
 * the physics query again. For a character's context (callbacks 0x5ec918) each sort also goes
 * to the log: the context's 0x150 bytes, the move and the sorted contacts. Records start with
 * a tag: COL_TAG_QUERY or COL_TAG_STEP. */
#define AKrCollision_Sphere     ((u8 (ONI_FC *)(void *, const float *, const float *, u32, u32))0x441cb0)
#define AKgResultCount          (*(u16 *)0x6a906c)
#define AKgResults              ((const u8 *)0x6a9080)
#define COL_MAX_RESULTS         32
#define COL_TAG_QUERY           0x59525551   /* 'QURY' */
#define COL_TAG_STEP            0x50455453   /* 'STEP' */
#define PHcStep_SortCall        0x43a80b
#define UUrQsort                0x51e8b1
#define PHgContexts             (*(u8 **)0x5cb520)   /* u32 count, then contexts from +8 */
#define PH_CONTEXT_SIZE         0x150
#define PH_CONTACT_SIZE         0x28
#define ONcCharacterCallbacks   0x5ec918

typedef struct { u32 tick; u16 site; u16 count; float sphere[4], move[3]; u32 mask, max, stray[3]; } ColQuery;
typedef struct { u32 quad; float point[3]; } ColResult;
typedef struct { u32 tick, context, count; float move[3]; u8 data[PH_CONTEXT_SIZE]; } ColStep;

static HANDLE g_col_out = INVALID_HANDLE_VALUE;
static u8 g_col_buf[0x10000];
static u32 g_col_len, g_col_queries, g_col_stray_queries, g_col_stray_max;
static const u32 g_col_sites[] = { 0x43b8d0, 0x44f2e7, 0x4661ab, 0x466351, 0x49ec55, 0x4d6d75, 0x4e2524, 0x4ebddf, 0x4ec240 };

static void col_flush(void)
{
	u32 written;
	if (g_col_out != INVALID_HANDLE_VALUE && g_col_len) WriteFile(g_col_out, g_col_buf, g_col_len, &written, 0);
	g_col_len = 0;
}

static void col_write(const void *p, u32 n)
{
	if (g_col_len + n > sizeof g_col_buf) col_flush();
	memcpy(g_col_buf + g_col_len, p, n);
	g_col_len += n;
}

/* Set bits in a visited vector that its undo list doesn't hold (after an overflow there are
 * some, but the next clear wipes the vector whole, so they don't count) */
static u32 visited_stray(u32 *v)
{
	u32 set = 0, bits = 0;
	if (!v) return 0;
	for (int k = 0; k < 8; k++)
		if (g_visited[k].v == v) {
			if (g_visited[k].overflowed) return 0;
			bits = g_visited[k].bits;
		}
	for (u32 i = 0; i < (bits + 7) / 8; i++)
		for (u8 b = ((u8 *)v[0])[i]; b; b &= b - 1) set++;
	return set > v[2] ? set - v[2] : 0;
}

static u8 ONI_FC col_query(void *collision, const float *sphere, const float *move, u32 mask, u32 max)
{
	u32 from = (u32)__builtin_return_address(0) - 5;
	int logging = g_in_tick && g_session == SESSION_RUN && g_col_out != INVALID_HANDLE_VALUE;
	ColQuery q;

	if (logging) {
		q.stray[0] = visited_stray(*(u32 **)0x5ccebc);
		q.stray[1] = visited_stray(*(u32 **)0x5ccec0);
		q.stray[2] = visited_stray(*(u32 **)0x5ccec4);
	}
	u8 hit = AKrCollision_Sphere(collision, sphere, move, mask, max);
	if (!logging) return hit;

	q.tick = GS_TICK(ONgGameState);
	q.site = 0xffff;
	for (u16 k = 0; k < sizeof g_col_sites / sizeof g_col_sites[0]; k++)
		if (g_col_sites[k] == from) q.site = k;
	q.count = hit ? AKgResultCount : 0;
	memcpy(q.sphere, sphere, sizeof q.sphere);
	memcpy(q.move, move, sizeof q.move);
	q.mask = mask;
	q.max = max & 0xffff;
	u32 tag = COL_TAG_QUERY;
	col_write(&tag, 4);
	col_write(&q, sizeof q);
	for (u32 i = 0; i < q.count && i < COL_MAX_RESULTS; i++) {
		ColResult r;
		r.quad = *(const u32 *)(AKgResults + i * 0x48 + 0x28);
		memcpy(r.point, AKgResults + i * 0x48 + 0x1c, sizeof r.point);
		col_write(&r, sizeof r);
	}
	g_col_queries++;
	u32 stray = q.stray[0] + q.stray[1] + q.stray[2];
	if (stray) {
		g_col_stray_queries++;
		if (stray > g_col_stray_max) g_col_stray_max = stray;
	}
	return hit;
}

/* After the move step's sort (0x43a80b), for a character's context */
static void __cdecl col_step(const u8 *context, const float *move, const u8 *contacts, u32 count)
{
	ColStep s;
	u8 *all = PHgContexts;
	u32 tag = COL_TAG_STEP;

	if (!g_in_tick || g_session != SESSION_RUN || g_col_out == INVALID_HANDLE_VALUE) return;
	if (*(const u32 *)(context + 0x148) != ONcCharacterCallbacks) return;
	s.tick = GS_TICK(ONgGameState);
	s.context = all && context >= all + 8 ? (u32)(context - (all + 8)) / PH_CONTEXT_SIZE : 0xffffffffu;
	s.count = count & 0xffff;
	memcpy(s.move, move, sizeof s.move);
	memcpy(s.data, context, PH_CONTEXT_SIZE);
	col_write(&tag, 4);
	col_write(&s, sizeof s);
	col_write(contacts, (s.count < COL_MAX_RESULTS ? s.count : COL_MAX_RESULTS) * PH_CONTACT_SIZE);
}

/* In place of the cdecl call qsort(contacts, count, 0x28, compare): EDI the context, EBP the move */
__attribute__((naked)) static void step_sort(void)
{
	__asm__ volatile(
		"pushl 16(%%esp)\n\t"
		"pushl 16(%%esp)\n\t"
		"pushl 16(%%esp)\n\t"
		"pushl 16(%%esp)\n\t"
		"movl $%c0, %%eax\n\t"
		"call *%%eax\n\t"
		"addl $16, %%esp\n\t"
		"pushl 8(%%esp)\n\t"   /* count */
		"pushl 8(%%esp)\n\t"   /* contacts */
		"pushl %%ebp\n\t"
		"pushl %%edi\n\t"
		"call %c1\n\t"
		"addl $16, %%esp\n\t"
		"ret\n" :: "i"(UUrQsort), "i"(col_step));   /* EAX is free: qsort returns nothing */
}

static void col_log_begin(void)
{
	char path[MAX_PATH];
	u32 n = 0;

	while (g_path[n]) n++;
	str_cpy(path, sizeof path, g_path);
	if (n > 4 && str_ieq_n(g_path + n - 4, ".akr", 4)) path[n - 4] = 0;
	if (n + 4 < sizeof path) {
		u32 m = 0;
		while (path[m]) m++;
		str_cpy(path + m, sizeof path - m, ".col");
	}
	g_col_len = g_col_queries = g_col_stray_queries = g_col_stray_max = 0;
	g_col_out = CreateFileA(path, 0x40000000, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
	if (g_col_out == INVALID_HANDLE_VALUE) log_msg("lockstep: can't create %s", path);
	else log_msg("lockstep: collision queries to %s", path);
}

static void col_log_end(void)
{
	if (g_col_out == INVALID_HANDLE_VALUE) return;
	col_flush();
	CloseHandle(g_col_out);
	g_col_out = INVALID_HANDLE_VALUE;
	log_msg("lockstep: %d collision queries in ticks logged; %d of them started with leftover visited marks (most %d)",
	        g_col_queries, g_col_stray_queries, g_col_stray_max);
}

static void col_install(void)
{
	const u32 n = sizeof g_col_sites / sizeof g_col_sites[0];
	for (u32 i = 0; i < n; i++) {
		const u8 *p = (const u8 *)g_col_sites[i];
		if (p[0] != 0xe8 || g_col_sites[i] + 5 + *(u32 *)(p + 1) != (u32)AKrCollision_Sphere) {
			log_msg("collision: query call 0x%x changed, queries not logged", g_col_sites[i]);
			return;
		}
	}
	for (u32 i = 0; i < n; i++) patch_call(g_col_sites[i], (u32)AKrCollision_Sphere, (u32)col_query);
	if (!patch_call(PHcStep_SortCall, UUrQsort, (u32)step_sort))
		log_msg("collision: move step sort 0x%x changed, move steps not logged", PHcStep_SortCall);
}

/* ---- Decorative particles -------------------------------------------------------------- *
 * Bungie's particle classes with flag 1 (definition +4) are decorative: "not necessary for
 * gameplay". Whether one exists isn't the same on every PC: a class whose quality level is above
 * this PC's particle quality can't be made at all (P3rLevelBegin sets class +0x40 bit 0x40),
 * lower quality halves or quarters the decal limits, particle memory runs out differently, and
 * the character code checks its glows still exist before sending them events (Oni_Character.c:
 * self_ref against the reference it kept). What such a particle draws from the effects RNG
 * inside a tick goes to this PC's own stream, so the tick's stream (in the state hash) only
 * moves for what every PC runs. Not for every decorative class: some hurt characters
 * (env_fire4_p01, pistol_shot, w9_scr_f01...), and their random values (damage bell curves,
 * where they fly) must be the same everywhere. A class draws from this PC's stream when it is
 * decorative and none of its actions is ChangeClass (16), DamageChar (26), DamageBlast (27),
 * Explode (28), DamageEnvironment (29), GlassCharge (30), SuperballTrigger (77) or ImpactEffect
 * (60), and every class it can make (its emitters' classes, +0x300, 0x1bc each, class at +0x40;
 * CollisionEffect (55) and CreateDecal (58) classes, action +4) passes too. Stock level0: 627
 * of 733 decorative classes, the Daodan glows (super*, murosuper*) among them.
 *
 * Nor a class whose particles a gameplay particle's emitter watches (decor_watch_scan, at each
 * network level's start): an emitter with the Distance rate (3, +0x54) emits again once its last
 * particle is far enough, and while it has none (its data's last_particle) it emits at
 * once, every 1/6000 s, which splits its parent's update into those steps (P3iCheckEmitter,
 * P3iEmitParticle: a creation that fails leaves last_particle as it was); an emitter linked to
 * another's last emission (link type 2-9, +0x50) hands that particle to its own. So whether that
 * particle exists, and where it went, moves the parent. 2026-11-20 (v0.6.0, three players): the
 * Super Ball Gun's ball trails w5_sbg_f03 (decorative, off at Low) from a Distance emitter; on a
 * joiner at Low the trail was refused, the ball ran in 1/6000 s steps, bounced a tick off and hit
 * a player at tick 773 on the host and 774 on that PC, for 18 and 16 points: DESYNC at tick 780.
 * A watched class counts as gameplay (it exists on every PC and draws from the tick's stream),
 * and so does every class that makes one. Only watchers that are gameplay themselves count: a
 * class that only looks may watch what it likes.
 *
 * Where the particle code draws for a class, it runs inside one of these, wrapped at every call
 * (Oni.exe; the class decides, and a nested call for another class decides again):
 *   0x455e40 P3rCreateParticle (ECX class, EDX time), 13 calls
 *   0x456030 P3rCreateEffect (ECX spec: +0 the class, EDX data), 10 calls
 *   0x45b2c0 P3rSendEvent (ECX class, EDX particle, event, time), 21 calls
 *   0x45b170 P3iPerformActionList (ECX class, EDX particle, event, list, t, dt, collision): every
 *            event's actions, a particle's death list (0x456ce0) included, 17 calls
 *   0x45d610 P3iEmitParticle (ECX parent class, EDX parent, emitter, index, time): decided by
 *            the emitted class, whose draws (chance, burst, place, speed) come first, 2 calls
 *   0x45cc70 P3iUpdateParticleClass (ECX class, EDX time), the update loop's 2 calls
 *   0x45f7f0 P3iStartFadeOut (ECX class, EDX particle): a fade's time drawn (P3iCalculateValue), or the
 *            particle killed; P3rUpdate's own 2 calls for a class with a particle limit (flag2 0x800000, the
 *            limit at definition +0x200, halved at Medium and quartered at Low): its oldest particles over
 *            the limit start fading, a fade run out ends one. See "Particle limits" below.
 * and the texture frame draws Oni's own code makes right after making a particle (class flag
 * 0x40000), with the class or its definition in a register: 0x453a98 (ECX definition), 0x4cd76c
 * (EDX definition), 0x5184a4 (ECX definition), 0x50a30e (ESI class). */
#define P3cClasses            0x65c520
#define P3cClassSize          0x98
#define P3cMaxClasses         0x800
#define P3gClassCount         (*(u16 *)0x6a8666)
#define P3_DEF(c)             (*(u8 **)((c) + 0x48))
#define P3_DEF_DECORATIVE(d)  (*(u32 *)((d) + 4) & 1)
#define P3_DEF_FLAGS2(d)      (*(u32 *)((d) + 8))
#define P3_NUM_ACTIONS(d)     (*(u16 *)((d) + 0x12))
#define P3_NUM_EMITTERS(d)    (*(u16 *)((d) + 0x14))
#define P3_ACTIONS(d)         (*(u8 **)((d) + 0x2fc))
#define P3_EMITTERS(d)        (*(u8 **)((d) + 0x300))
#define P3cActionSize         0x1a8
#define P3cEmitterSize        0x1bc
#define P3cActionDisabled     0x100
#define P3rCreateParticle_    0x455e40
#define P3rCreateEffect_      0x456030
#define P3rSendEvent_         0x45b2c0
#define P3iPerformActionList_ 0x45b170
#define P3iEmitParticle_      0x45d610
#define P3iUpdateParticleClass_ 0x45cc70
#define P3iStartFadeOut_      0x45f7f0

static const u32 g_create_calls[] = { 0x4538cd, 0x453f6b, 0x4542bf, 0x45479a, 0x454e05, 0x455208, 0x4557a5,
	0x456088, 0x45e24f, 0x465044, 0x4cd635, 0x50a0b2, 0x518377 };
static const u32 g_effect_calls[] = { 0x453d17, 0x453f33, 0x454285, 0x454762, 0x454dae, 0x455769, 0x465a9d,
	0x4e9772, 0x4fe7ad, 0x509771 };
static const u32 g_event_calls[] = { 0x453918, 0x453fc1, 0x454312, 0x4547e1, 0x454e4c, 0x455258, 0x4557ee,
	0x4cd546, 0x4cd80a, 0x4cd817, 0x4df853, 0x4dfa6e, 0x4dfae4, 0x4e85ec, 0x4eaf24, 0x50a380, 0x50a6b2, 0x50aa4b,
	0x50aba0, 0x518546, 0x51a0eb };
static const u32 g_actions_calls[] = { 0x456ba0, 0x456cfa, 0x45ac86, 0x45b2f7, 0x45d29f, 0x45d312, 0x45d447,
	0x45e909, 0x462840, 0x465398, 0x465502, 0x4663b2, 0x4663d2, 0x467532, 0x46778c, 0x467f4e, 0x46800b };
static const u32 g_emit_calls[] = { 0x45d3a5, 0x464f69 };
static const u32 g_update_calls[] = { 0x45ca5f, 0x45cc48 };
/* Particle limits (2026-11-22, test build a8e213c: three desyncs on PowerPlant, StalwartXL and Versus, every
 * character equal, the tick's effects seed apart; never on Condemned). P3rUpdate's loop over the decorative
 * classes (flag 1: the per-frame update, run in the tick here, "Per-frame particles") ends each class with its
 * limit: the oldest particles over it start fading out (0x45cbe3) and a fade run out ends one (0x45cbc4),
 * both through 0x45f7f0, which draws the fade's time from the local RNG. Inline in P3rUpdate, those draws
 * had no class decided and went to the tick's stream, also for a class that only looks: but how many of its
 * particles are alive is this PC's (their lifetimes come from this PC's stream, which drawing advances too),
 * so how many draws the tick made was too. Found by replaying s10k's recording of L31-cf7dfed0 on their exact
 * level0 (from the user's level0 cache) with a TEMP log of every tick-local draw and its Oni.exe callers:
 * the replay without frames and the one drawing parted at tick 17262, two draws of 0x45f7f0 from
 * 0x45cbe3 on one only. Now the class decides, as everywhere else. */
static const u32 g_fade_calls[] = { 0x45cbc4, 0x45cbe3 };

/* per class index: the definition it was worked out for, and 1 looks only, 2 not, 3 working on it */
static u8 *g_decor_def[P3cMaxClasses];
static u8 g_decor_kind[P3cMaxClasses];
static u32 g_decor_classes, g_decor_looks;
static int g_decor_uncounted;              /* decor_watch_scan works classes out: not "used" */
static int g_decor_level_counts;           /* the counts started over at this network level's start */
/* per class index: the definition a gameplay particle's emitter watches it for (see the top) */
static u8 *g_watch_def[P3cMaxClasses];
#define P3_EMITTER_LINK(e)    (*(const u32 *)((e) + 0x50))
#define P3_EMITTER_RATE(e)    (*(const u32 *)((e) + 0x54))
#define P3cEmitterRate_Distance 3
#define P3cEmitterLink_LastEmission 2      /* 2..9: emitter (link - 2)'s last particle */
#define P3cEmitterLink_LastEmissionEnd 10

static int decor_looks_only(const u8 *cls, int depth);

/* the index of a particle class pointer, or -1 */
static int decor_class_index(const u8 *cls)
{
	if (!cls || (u32)cls < P3cClasses || (u32)cls >= P3cClasses + P3cMaxClasses * P3cClassSize ||
	    ((u32)cls - P3cClasses) % P3cClassSize || !P3_DEF(cls))
		return -1;
	return (int)(((u32)cls - P3cClasses) / P3cClassSize);
}

static int decor_makes_ok(const u8 *cls, int depth)
{
	return !cls || decor_looks_only(cls, depth + 1);
}

/* 1: a decorative class whose particles only look, and so does everything they make */
static int decor_looks_only(const u8 *cls, int depth)
{
	u32 i;
	u8 *d;
	int ok;

	if (!cls || (u32)cls < P3cClasses || (u32)cls >= P3cClasses + P3cMaxClasses * P3cClassSize ||
	    ((u32)cls - P3cClasses) % P3cClassSize || !(d = P3_DEF(cls)))
		return 0;
	i = ((u32)cls - P3cClasses) / P3cClassSize;
	if (g_watch_def[i] == d) return 0;   /* a gameplay particle's emitter watches it */
	if (g_decor_def[i] == d && g_decor_kind[i] != 3) return g_decor_kind[i] == 1;
	if (g_decor_def[i] == d) return 0;   /* makes itself again higher up: counted as not only looking */
	if (depth > 16 || !P3_DEF_DECORATIVE(d)) {
		g_decor_def[i] = d;
		g_decor_kind[i] = 2;
		return 0;
	}
	g_decor_def[i] = d;
	g_decor_kind[i] = 3;
	ok = 1;
	for (u32 k = 0; ok && P3_ACTIONS(d) && k < P3_NUM_ACTIONS(d); k++) {
		const u8 *a = P3_ACTIONS(d) + k * P3cActionSize;
		u32 type = *(const u32 *)a;
		if (type & P3cActionDisabled) continue;
		switch (type) {
		case 16: case 26: case 27: case 28: case 29: case 30: case 60: case 77:
			ok = 0;
			break;
		case 55: case 58:   /* CollisionEffect, CreateDecal: the class they make */
			ok = decor_makes_ok(*(u8 *const *)(a + 4), depth);
			break;
		}
	}
	for (u32 k = 0; ok && P3_EMITTERS(d) && k < P3_NUM_EMITTERS(d); k++)
		ok = decor_makes_ok(*(u8 *const *)(P3_EMITTERS(d) + k * P3cEmitterSize + 0x40), depth);
	g_decor_kind[i] = ok ? 1 : 2;
	if (!g_decor_uncounted) {
		g_decor_classes++;
		g_decor_looks += ok;
	}
	return ok;
}

/* The classes a gameplay particle's emitter watches (see the top): every class's emitters, until
 * no new one turns up (a class turned gameplay can watch others in turn). Then every class is
 * worked out again as it's used, and the level's counts start over. Returns how many classes
 * that would have only looked count as gameplay now; names: the first few. */
static u32 decor_watch_scan(char *names, u32 size)
{
	u32 n = P3gClassCount < P3cMaxClasses ? P3gClassCount : P3cMaxClasses, turned = 0, k = 0;
	int changed = 1;

	memset(g_watch_def, 0, sizeof g_watch_def);
	if (size) names[0] = 0;
	g_decor_uncounted = 1;
	for (int pass = 0; changed && pass < 16; pass++) {
		changed = 0;
		memset(g_decor_def, 0, sizeof g_decor_def);
		for (u32 i = 0; i < n; i++) {
			const u8 *cls = (const u8 *)P3cClasses + i * P3cClassSize, *d = P3_DEF(cls), *em;
			u32 ne;
			if (!d || !(em = P3_EMITTERS(d)) || !(ne = P3_NUM_EMITTERS(d)) || decor_looks_only(cls, 0)) continue;
			for (u32 e = 0; e < ne; e++) {
				const u8 *x = em + e * P3cEmitterSize, *child = 0;
				u32 link = P3_EMITTER_LINK(x);
				int j;
				if (P3_EMITTER_RATE(x) == P3cEmitterRate_Distance) child = *(u8 *const *)(x + 0x40);
				for (int twice = 0; twice < 2; twice++, child = 0) {
					if (twice && link >= P3cEmitterLink_LastEmission && link < P3cEmitterLink_LastEmissionEnd &&
					    link - P3cEmitterLink_LastEmission < ne)
						child = *(u8 *const *)(em + (link - P3cEmitterLink_LastEmission) * P3cEmitterSize + 0x40);
					if ((j = decor_class_index(child)) < 0 || g_watch_def[j] == P3_DEF(child)) continue;
					if (decor_looks_only(child, 0)) {
						turned++;
						if (turned <= 3 && k + 70 < size) {
							fmt(names + k, "%s%.60s", k ? ", " : "", (const char *)child);
							while (names[k]) k++;
						}
					}
					g_watch_def[j] = P3_DEF(child);
					changed = 1;
				}
			}
		}
	}
	memset(g_decor_def, 0, sizeof g_decor_def);
	g_decor_uncounted = 0;
	g_decor_classes = g_decor_looks = 0;
	g_decor_level_counts = 1;
	return turned;
}

/* The wrappers: the class decides while the call runs, then the caller's choice again */
#define DECOR_CALL(cls, call) do { \
	int was_ = g_decor, wcls_ = g_draw_cls; \
	g_decor = decor_looks_only((cls), 0); \
	g_draw_cls = decor_class_index(cls);   /* ("Who drew") */ \
	call; \
	g_decor = was_; \
	g_draw_cls = wcls_; \
} while (0)

static u32 g_quality_mask;   /* network games: definition flags2 bits this PC's quality turns off (see "Particle quality") */

/* Particle references past 1024 classes (found 2026-12-05 in the lab on a custom map, v0.7.0 and the tree alike: two
 * PCs' effects seeds apart from tick 811, every character equal). A particle's reference (header +0x2c, what
 * emitters, links and attractors keep of it) packs: bit 31 valid, bits 24-30 its memory block, bits 14-23 its place
 * in the block / 64, bits 4-13 its class number, bits 0-3 a count of the slot's uses. Ten bits of class: 1024
 * classes, but the class table holds 2048 (0x65c520): level0 holds as many as its AE packages bring (1024 in that
 * lab, 928 and 1045 on two installs on 2026-12-12), and a level's own classes come after them. Making a particle ORs
 * the class number in (P3rNewParticleStorage; P3rFindFreeParticle, the reuse of a freed slot, clears bits 4-13 first;
 * both inside P3rCreateParticle, 0x455e40), so a class past 1023 sets bit 14: the place's lowest bit. A slot at an
 * even place then names the slot after it, and keeps doing so for every particle made in it later, of any class: the
 * reference never matches the particle, so every link to it reads as broken. A Distance emitter (the dust a moving
 * body raises, h2h_dust_e01: one more h2h_dust_p01 once the last is 1 unit away, 0x45d0f2's test of the reference)
 * whose last particle sits in such a slot stops emitting. Which slots a level's own class (rain, here: 623 drops)
 * went through is each PC's: its particles only look, so their lives come from this PC's stream and what it draws.
 * The same dust, emitted in different ticks on two PCs, drew differently from the tick's stream.
 * Every particle made gets its place written back into its reference: the slot's address is known. A reference to
 * a particle of a class past 1023 still names the class 1024 below it (Oni has no room for more), but what follows
 * one reads the particle's own class (particle_table.c ref_class_install). weapon_check.c names such classes at
 * every level load. */
#define P3gMemoryBlocks       ((u8 **)0x659b0c)   /* P3gMemory.block[]: a reference's block (bits 24-30) */

static u32 g_ref_made, g_ref_high, g_ref_fixed;   /* this level's particles: all, of classes past 1023, references put right */

/* Particle memory (hotspot test 2026-12-05, PowerPlant: every particle of the map went away while Rising Fury's and
 * Devil Spin's trails were made, and came back after). Oni keeps all particles in at most 100 blocks of 50000 bytes
 * (P3gMemory at 0x659b00: +0 blocks made, +0xc the blocks; P3rNewParticleStorage's limit test at 0x455d3e). Once
 * they're all made and a size class has no freed slot, P3rNewParticle (0x455c2d) gives a particle that isn't
 * decorative the slot of that size class's oldest decorative one (its list's head at 0x659ca4 + 16 * size class),
 * and a decorative one isn't made. Counted here, per level, to show how often. */
#define P3gMemoryNumBlocks    (*(volatile u16 *)0x659b00)
#define P3cMemoryMaxBlocks    100
#define P3gDecorativeHead(sc) (*(u8 *volatile *)(0x659ca4 + (sc) * 16))
#define P3_CLASS_SIZE_CLASS(c) (*(const u16 *)((c) + 0x7e))
static u32 g_pmem_peak, g_pmem_full_tick, g_pmem_lost, g_pmem_took;
static int g_pmem_full_seen;

static void particle_ref_fix(u8 *p)
{
	u32 ref, at, right;
	u8 *base;

	if (!p) return;
	ref = *(u32 *)(p + 0x2c);
	base = P3gMemoryBlocks[(ref >> 24) & 0x7f];
	if (!(ref & 0x80000000u) || !base || p < base || (at = (u32)(p - base)) >= 0x10000 || (at & 0x3f)) return;
	right = (ref & ~(0x3ffu << 14)) | ((at >> 6) << 14);
	if (right != ref) g_ref_fixed++;
	*(u32 *)(p + 0x2c) = right;
}

static u8 *ONI_FC decor_create_particle(u8 *cls, u32 time)
{
	u8 *r;
	/* what Oni's own test at P3rCreateParticle's top did for this PC's quality, now only for classes
	 * whose particles only look (Oni's quality is High in network games: "Particle quality" below) */
	if (g_quality_mask && decor_looks_only(cls, 0) && (P3_DEF_FLAGS2(P3_DEF(cls)) & g_quality_mask)) return 0;
	u32 blocks = P3gMemoryNumBlocks, sc = cls ? P3_CLASS_SIZE_CLASS(cls) : 4;
	u8 *oldest = blocks >= P3cMemoryMaxBlocks && sc < 4 ? P3gDecorativeHead(sc) : 0;
	DECOR_CALL(cls, r = ((u8 *(ONI_FC *)(u8 *, u32))P3rCreateParticle_)(cls, time));
	if (r) {
		g_ref_made++;
		if (decor_class_index(cls) >= 1024) g_ref_high++;
	}
	if ((blocks = P3gMemoryNumBlocks) > g_pmem_peak) {
		if (blocks / 10 > g_pmem_peak / 10 && blocks < P3cMemoryMaxBlocks)
			log_msg("particles: Oni's particle memory has %u of %u blocks (tick %u)", blocks, P3cMemoryMaxBlocks,
			        ONgGameState ? GS_TICK(ONgGameState) : 0);
		g_pmem_peak = blocks;
	}
	if (blocks >= P3cMemoryMaxBlocks) {   /* ("Particle memory") */
		if (!g_pmem_full_seen++) {
			g_pmem_full_tick = ONgGameState ? GS_TICK(ONgGameState) : 0;
			log_msg("particles: Oni's particle memory is full (%u blocks of 50000 bytes) at tick %u, making %.32s",
			        blocks, g_pmem_full_tick, cls ? (const char *)cls : "?");
		}
		if (!r) g_pmem_lost++;
		else if (oldest && r == oldest) g_pmem_took++;
	}
	particle_ref_fix(r);
	return r;
}

static u8 *ONI_FC decor_create_effect(u8 **spec, void *data)
{
	u8 *r;
	DECOR_CALL(spec ? spec[0] : 0, r = ((u8 *(ONI_FC *)(u8 **, void *))P3rCreateEffect_)(spec, data));
	return r;
}

static u32 ONI_FC decor_send_event(u8 *cls, u8 *particle, u32 event, u32 time)
{
	u32 r;
	DECOR_CALL(cls, r = ((u32 (ONI_FC *)(u8 *, u8 *, u32, u32))P3rSendEvent_)(cls, particle, event, time));
	return r;
}

static u32 ONI_FC decor_actions(u8 *cls, u8 *particle, u32 event, u32 list, u32 t, u32 dt, u32 collision)
{
	u32 r;
	DECOR_CALL(cls, r = ((u32 (ONI_FC *)(u8 *, u8 *, u32, u32, u32, u32, u32))P3iPerformActionList_)(
		cls, particle, event, list, t, dt, collision));
	return r;
}

static u32 ONI_FC decor_emit(u8 *cls, u8 *particle, u8 *emitter, u32 index, u32 time)
{
	u32 r;
	u8 *child = emitter ? *(u8 **)(emitter + 0x40) : 0;
	DECOR_CALL(child ? child : cls, r = ((u32 (ONI_FC *)(u8 *, u8 *, u8 *, u32, u32))P3iEmitParticle_)(
		cls, particle, emitter, index, time));
	return r;
}

static void ONI_FC decor_update_class(u8 *cls, u32 time)
{
	DECOR_CALL(cls, ((void (ONI_FC *)(u8 *, u32))P3iUpdateParticleClass_)(cls, time));
}

static u32 ONI_FC decor_fade(u8 *cls, u8 *particle)   /* (its result in AL: true when the particle was killed) */
{
	u32 r;
	DECOR_CALL(cls, r = ((u32 (ONI_FC *)(u8 *, u8 *))P3iStartFadeOut_)(cls, particle));
	return r;
}

/* For Arklite's own calls (items.c, mutators.c): the same choice */
u8 *ONI_FC lockstep_p3_create_particle(u8 *cls, u32 time) { return decor_create_particle(cls, time); }
u8 *ONI_FC lockstep_p3_create_effect(void *spec, void *data) { return decor_create_effect((u8 **)spec, data); }
u8 ONI_FC lockstep_p3_send_event(u8 *cls, u8 *particle, u32 event, float time)
{
	union { float f; u32 u; } t = { time };
	return (u8)decor_send_event(cls, particle, event, t.u);
}

/* The texture frame draws after a particle is made: the class or its definition in a register */
__attribute__((no_caller_saved_registers, used)) u32 lockstep_local_random_def(const u8 *def)
{
	int was = g_decor, wcls = g_draw_cls, looks = 0;
	g_draw_cls = -1;
	for (u32 i = 0; i < P3cMaxClasses; i++)   /* the class whose definition it is */
		if (g_decor_def[i] == def) { looks = g_decor_kind[i] == 1; g_draw_cls = (int)i; break; }
	g_decor = looks;
	u32 r = local_random();
	g_decor = was;
	g_draw_cls = wcls;
	return r;
}

__attribute__((no_caller_saved_registers, used)) u32 lockstep_local_random_class(const u8 *cls)
{
	int was = g_decor, wcls = g_draw_cls;
	g_decor = decor_looks_only(cls, 0);
	g_draw_cls = decor_class_index(cls);
	u32 r = local_random();
	g_decor = was;
	g_draw_cls = wcls;
	return r;
}

__attribute__((naked)) static void decor_random_ecx_def(void)
{
	__asm__ volatile("pushl %ecx\n\tcall _lockstep_local_random_def\n\taddl $4, %esp\n\tret");
}

__attribute__((naked)) static void decor_random_edx_def(void)
{
	__asm__ volatile("pushl %edx\n\tcall _lockstep_local_random_def\n\taddl $4, %esp\n\tret");
}

__attribute__((naked)) static void decor_random_esi_class(void)
{
	__asm__ volatile("pushl %esi\n\tcall _lockstep_local_random_class\n\taddl $4, %esp\n\tret");
}

static u32 decor_patch(const u32 *sites, u32 n, u32 target, void *with)
{
	u32 done = 0;
	for (u32 i = 0; i < n; i++) {
		const u8 *p = (const u8 *)sites[i];
		if (p[0] != 0xe8 || sites[i] + 5 + *(const u32 *)(p + 1) != target) return 0;   /* checked before any patch */
	}
	for (u32 i = 0; i < n; i++) done += patch_call(sites[i], target, (u32)with);
	return done;
}

static void quality_install(void);

static void decor_install(void)
{
#define N(a) (sizeof a / sizeof a[0])
	static const u32 def_ecx[] = { 0x453a98, 0x5184a4 }, def_edx[] = { 0x4cd76c }, cls_esi[] = { 0x50a30e };
	u32 want = N(g_create_calls) + N(g_effect_calls) + N(g_event_calls) + N(g_actions_calls) + N(g_emit_calls) +
	           N(g_update_calls) + N(g_fade_calls) + 4, got = 0;
	const u32 *all[] = { g_create_calls, g_effect_calls, g_event_calls, g_actions_calls, g_emit_calls, g_update_calls,
	                     g_fade_calls, def_ecx, def_edx, cls_esi };
	const u32 counts[] = { N(g_create_calls), N(g_effect_calls), N(g_event_calls), N(g_actions_calls), N(g_emit_calls),
	                       N(g_update_calls), N(g_fade_calls), N(def_ecx), N(def_edx), N(cls_esi) };
	const u32 targets[] = { P3rCreateParticle_, P3rCreateEffect_, P3rSendEvent_, P3iPerformActionList_, P3iEmitParticle_,
	                        P3iUpdateParticleClass_, P3iStartFadeOut_, UUrLocalRandom, UUrLocalRandom, UUrLocalRandom };
	char v[8];
	if (GetEnvironmentVariableA("ARKLITE_DECOR_FIX", v, sizeof v) && v[0] == '0') {
		log_msg("decorative particles: left as Oni draws them (ARKLITE_DECOR_FIX=0)");
		return;
	}
	void *const with[] = { (void *)decor_create_particle, (void *)decor_create_effect, (void *)decor_send_event,
	                       (void *)decor_actions, (void *)decor_emit, (void *)decor_update_class, (void *)decor_fade,
	                       (void *)decor_random_ecx_def, (void *)decor_random_edx_def, (void *)decor_random_esi_class };
	for (u32 k = 0; k < N(all); k++) {   /* all or nothing: half of them would split a class's draws */
		for (u32 i = 0; i < counts[k]; i++) {
			const u8 *p = (const u8 *)all[k][i];
			if (p[0] != 0xe8 || all[k][i] + 5 + *(const u32 *)(p + 1) != targets[k]) {
				log_msg("decorative particles: call 0x%x changed, left as they were (they draw from the tick's stream)", all[k][i]);
				return;
			}
		}
	}
	for (u32 k = 0; k < N(all); k++) got += decor_patch(all[k], counts[k], targets[k], with[k]);
	log_msg("decorative particles: those that only look draw from this PC's effects stream (%u of %u calls)", got, want);
	if (got == want) quality_install();   /* it refuses classes in decor_create_particle */
#undef N
}

/* ---- Particle quality in network games ------------------------------------------------- *
 * Particle quality (persist.dat, Options) turns classes off at the level's start: P3rLevelBegin
 * (0x457e50) asks the quality callback (*0x6a85c4, Oni's 0x508ec0: 0 High, 1 Medium, 2 Low into
 * P3gQuality 0x6a8704) and sets the Disabled flag (class +0x40, 0x40) on every class whose
 * definition flags2 has MediumDetailDisable (0x40, at Medium and Low) or LowDetailDisable (0x20,
 * at Low), decorative or not; P3rCreateParticle then makes nothing of them. P3gQuality also halves
 * (Medium) or quarters (Low) every decal class's limit (0x45caea). So a class with those bits that
 * isn't decorative, or is decorative but hurts, existed on one PC and not on another, and drew from
 * the tick's effects stream where it existed. 2026-11-14 public matches (v0.5.0): dozens of
 * sessions desynced at tick 120, the first hash check after 2 s, with every character equal and
 * only the effects seed apart, always the same PCs; a hidden host at High and a joiner at Low on
 * Condemned did the same, the host's update of such a class drawing 6 numbers a tick from tick 119
 * that the joiner's never made (PENDING.md had it as "Condemned desyncs at tick 120 in the rig").
 *
 * In a network game every PC now runs the particle system at High: the level begins with Oni's
 * quality High (the callback is swapped for P3rLevelBegin's call), so no class is disabled and the
 * decal limits are whole everywhere. This PC's own quality still applies to classes whose
 * particles only look (decor_looks_only: they draw from this PC's stream, so whether they exist
 * changes no number of the game): decor_create_particle refuses them as Oni did. A quality changed
 * in Options during the network game (0x50f115's jump to 0x508ef0, which runs P3rChangeDetail and
 * kills the particles of every class it turns off, on this PC alone) only changes that refusal.
 *
 * The other classes this PC's quality turns off (14-17 in stock level0's multiplayer levels: weapon
 * effects such as w1_tap_f02a, w6_vdg_p06, w3_phr_p02, w8_mbo_p11) run on every PC, and this PC
 * doesn't draw them (user, 2026-12-03: "allow to play regardless of quality chosen"). Drawing
 * changes nothing the game reads: P3rDisplay (0x460660) draws each active class through
 * P3iDisplayParticleClass (0x460520, OniFoxed BFW_Particle3.c; called at 0x460769 and, for lens
 * flares, 0x4606f1), whose sprite, geometry and vector paths only read the particles (the lens
 * flares' frame counter they write is read by drawing alone; P3iCalculateValue writes its output
 * and draws from the local RNG out of a tick, this PC's own), and a dedicated server never draws at
 * all. Those classes are skipped there. Contrails are the exception: P3rDisplayClass_Contrail
 * (0x461d20) breaks dead links (an emitter's last_particle, a particle's user_ref) and sends
 * BrokenLink while it draws. A hidden contrail class still runs it, at 0x460641 and for contrail
 * emitters at 0x4607d6, and only its draw call (0x46281a, M3rContrail_Draw 0x41a8e0) does
 * nothing. Decal limits, whole in the game on every PC, are applied to drawing the same way ("Decals at this
 * PC's quality" below). */
#define P3gQuality            (*(u32 *)0x6a8704)
#define P3gQualityCallback    (*(void **)0x6a85c4)
#define P3rLevelBegin         ((u32 (*)(void))0x457e50)
#define P3cLevelBeginCall     0x505e9b
#define ONiParticleQuality    0x508ec0   /* the callback: ECX the quality's address */
#define ONrParticleQuality_Changed 0x508ef0   /* Options: reads the new quality, jumps to P3rChangeDetail */
#define ONcParticleQuality_ChangedJmp 0x50f115
#define P3cFlag2_DetailDisable 0x60

static void *g_quality_cb;       /* Oni's callback, while P3rLevelBegin runs */
static u32 g_quality_pc;         /* this PC's quality (0 High, 1 Medium, 2 Low) */
static int g_quality_same;       /* this level began with every PC's particles at High */
static int g_undrawn_said;       /* this level logged the first class it left undrawn */
static int g_decals_said;        /* this level logged its first decals left undrawn */
static int draw_is_contrail(const u8 *d);
static int draw_hits(const u8 *d);

static u32 quality_mask(u32 q) { return q == 2 ? 0x60 : q == 1 ? 0x40 : 0; }

static void ONI_FC quality_high(u32 *q)
{
	*q = 0;
	if (g_quality_cb) ((void (ONI_FC *)(u32 *))g_quality_cb)(q);
	g_quality_pc = *q;
	*q = 0;
}

static const char *const g_quality_names[] = { "High", "Medium", "Low" };

static u32 particle_level_begin(void)
{
	u32 r;
	if (!net_active()) {
		g_quality_same = 0;
		g_quality_mask = 0;
		g_decor_level_counts = 0;
		return P3rLevelBegin();
	}
	g_quality_cb = P3gQualityCallback;
	P3gQualityCallback = (void *)quality_high;
	r = P3rLevelBegin();
	P3gQualityCallback = g_quality_cb;
	g_quality_same = 1;
	g_undrawn_said = 0;
	g_decals_said = 0;
	g_quality_mask = quality_mask(g_quality_pc);
	{
		char watched[256];
		u32 w = decor_watch_scan(watched, sizeof watched);
		if (w) log_msg("decorative particles: %u classes that only look are watched by a gameplay particle's emitter, so count as gameplay (%s%s)",
		               w, watched, w > 3 ? ", ..." : "");
	}
	/* the classes this PC's quality turns off although they can matter to the game: they run, undrawn, but those
	 * that hit something themselves are drawn (draw_hits) */
	u32 n = 0, looks = 0, hits = 0;
	char names[1024], hit_names[256];
	int k = 0, kh = 0;
	names[0] = hit_names[0] = 0;
	for (u32 i = 0; i < P3gClassCount && i < P3cMaxClasses; i++) {
		u8 *cls = (u8 *)P3cClasses + i * P3cClassSize, *d = P3_DEF(cls);
		if (!d || !(P3_DEF_FLAGS2(d) & g_quality_mask)) continue;
		if (decor_looks_only(cls, 0)) { looks++; continue; }
		char w[96];
		if (draw_hits(d)) {
			hits++;
			fmt(w, "%s%.60s", kh ? ", " : "", (const char *)cls);
			for (const char *c = w; *c && kh < (int)sizeof hit_names - 1; c++) hit_names[kh++] = *c;
			hit_names[kh] = 0;
			continue;
		}
		n++;
		fmt(w, "%s%.60s%s", k ? ", " : "", (const char *)cls, draw_is_contrail(d) ? " (contrail)" : "");
		for (const char *c = w; *c && k < (int)sizeof names - 1; c++) names[k++] = *c;
		names[k] = 0;
	}
	log_msg("particles: network game, this PC's quality %s: %u classes that only look aren't made; %u that can matter run "
	        "on every PC and aren't drawn here%s%s", g_quality_names[g_quality_pc > 2 ? 0 : g_quality_pc], looks, n,
	        n ? ": " : "", names);
	if (hits) log_msg("particles: %u more it turns off hit something, so this PC draws them: %s", hits, hit_names);
	return r;
}

static void particle_quality_changed(void)
{
	if (!g_quality_same || !net_active()) {
		g_quality_same = 0;
		g_quality_mask = 0;
		((void (*)(void))ONrParticleQuality_Changed)();
		return;
	}
	u32 q = 0;
	((void (ONI_FC *)(u32 *))ONiParticleQuality)(&q);
	g_quality_pc = q;
	g_quality_mask = quality_mask(q);
	log_msg("particles: quality %s in a network game: classes that only look aren't made from now on, the others run "
	        "on every PC and this PC draws them as the quality says", g_quality_names[q > 2 ? 0 : q]);
}

/* ---- Drawing at this PC's quality (see "Particle quality in network games") ---- */
#define P3iDisplayParticleClass_ 0x460520
#define P3rDisplayClass_Contrail_ 0x461d20
#define M3rContrail_Draw_        0x41a8e0
#define P3cDisplayCall           0x460769   /* P3rDisplay's first pass */
#define P3cDisplayLensCall       0x4606f1   /* its lens flare pass */
#define P3cContrailEmitterCall   0x4607d6   /* its contrail emitters, after the pass */
#define P3cContrailClassCall     0x460641   /* P3iDisplayParticleClass's contrails */
#define P3cContrailDrawCall      0x46281a   /* P3rDisplayClass_Contrail's one draw */
static int g_contrail_undrawn;              /* a hidden contrail class runs: its draw call does nothing */

/* P3iDisplayParticleClass's order: geometry (flags 0x100), vector (flags2 0x8000000), then the sprite
 * mode (flags bits 5-7), 5 and 6 contrails */
static int draw_is_contrail(const u8 *d)
{
	u32 f = *(const u32 *)(d + 4), mode = (f >> 5) & 7;
	return !(f & 0x100) && !(P3_DEF_FLAGS2(d) & 0x8000000) && (mode == 5 || mode == 6);
}

/* A class whose own actions hit something (DamageChar 26, DamageBlast 27, Explode 28, DamageEnvironment 29,
 * GlassCharge 30, SuperballTrigger 77; an action's type is its first word, 0x100 when it's turned off): this PC's
 * quality would have kept it from existing at all, so it could never hit there; in a network game it exists and
 * hits, so it is drawn, whatever the quality. Stock level0 has one: w5_sbg_f05, the Super Ball Gun's small balls
 * (DamageChar, off at Medium and Low; checked 2026-12-03 with OniSplit's XML of all 1011 classes). */
static int draw_hits(const u8 *d)
{
	for (u32 k = 0; P3_ACTIONS(d) && k < P3_NUM_ACTIONS(d); k++) {
		u32 type = *(const u32 *)(P3_ACTIONS(d) + k * P3cActionSize);
		if (type == 26 || type == 27 || type == 28 || type == 29 || type == 30 || type == 77) return 1;
	}
	return 0;
}

static int draw_hidden(const u8 *cls)
{
	const u8 *d = P3_DEF(cls);
	return g_quality_same && g_quality_mask && d && (P3_DEF_FLAGS2(d) & g_quality_mask) && net_active() && !draw_hits(d);
}

static void ONI_FC display_class(u8 *cls, u32 tick, u32 draw_ticks, u32 lens, u32 *contrail_emitters)
{
	void (ONI_FC *display)(u8 *, u32, u32, u32, u32 *) = (void (ONI_FC *)(u8 *, u32, u32, u32, u32 *))P3iDisplayParticleClass_;
	if (!draw_hidden(cls)) {
		display(cls, tick, draw_ticks, lens, contrail_emitters);
		return;
	}
	if (!g_undrawn_said) {
		g_undrawn_said = 1;
		log_msg("particles: %.60s has particles and isn't drawn here (this PC's quality %s)", (const char *)cls,
		        g_quality_names[g_quality_pc > 2 ? 0 : g_quality_pc]);
	}
	if (!draw_is_contrail(P3_DEF(cls))) return;
	g_contrail_undrawn++;
	display(cls, tick, draw_ticks, lens, contrail_emitters);
	g_contrail_undrawn--;
}

/* A contrail emitter (emitter 1) draws from each of its particles to the last one its emitter number n emitted,
 * the emitter whose link type (+0x50) is LastEmission (2) + n; its class is that emitter's (+0x40). Where this PC's
 * quality would have turned that class off, the emitter would have made none of them and drawn nothing: so when
 * either class is hidden, its segments aren't drawn. */
static int contrail_link_hidden(const u8 *cls)
{
	const u8 *d = P3_DEF(cls);
	if (!d) return 0;
	for (u32 n = 0; n < P3_NUM_EMITTERS(d); n++) {
		const u8 *e = P3_EMITTERS(d) + n * P3cEmitterSize;
		if (*(const u32 *)(e + 0x50) == 2 + n) {
			const u8 *link = *(u8 *const *)(e + 0x40);
			return link && draw_hidden(link);
		}
	}
	return 0;
}

static void ONI_FC display_contrail(u8 *cls, u32 tick, u32 draw_ticks, u32 mode, u32 emitter)
{
	int hidden = draw_hidden(cls) || (emitter && contrail_link_hidden(cls));
	g_contrail_undrawn += hidden;
	((void (ONI_FC *)(u8 *, u32, u32, u32, u32))P3rDisplayClass_Contrail_)(cls, tick, draw_ticks, mode, emitter);
	g_contrail_undrawn -= hidden;
}

/* In place of P3rDisplayClass_Contrail's call to M3rContrail_Draw (ECX, EDX and 3 arguments on the
 * stack, its error in EAX): Oni's call, or nothing for a hidden class */
__attribute__((naked)) static void contrail_draw_stub(void)
{
	__asm__ volatile(
		"cmpl $0, %c0\n\t"
		"jne 1f\n\t"
		"movl $%c1, %%eax\n\t"
		"jmp *%%eax\n"
		"1:\n\t"
		"xorl %%eax, %%eax\n\t"
		"ret $12\n" :: "i"(&g_contrail_undrawn), "i"(M3rContrail_Draw_));
}

/* Decals at this PC's quality. Oni's update of a decorative decal class (P3rUpdate's decorative pass, 0x45cac8:
 * flags2 0x800000, not DeferredRemoval, class +0x40 bit 0x2000) fades the oldest particles over its limit
 * (definition +0x200, max_decals; P3gQuality halves it at Medium and quarters it at Low, and a limit that comes
 * out 0 is no limit), counting from the class's head (+0x90, then each particle's +0x34). In a network game that
 * limit is whole on every PC (Oni's quality is High), so here the decals those particles carry (decal data at
 * particle +0x44 + the class's offset +0x66, when its definition flags have 0x20000; the decal header is its
 * first word) are only left undrawn: P3iDisplayDecals (0x453760) draws each through M3rDecal_Draw (0x41a8d0,
 * ECX the header, EDX the alpha) at 0x4537eb. The list is made as the frame's decals begin (0x4fb9fd, the
 * static ones' P3rDisplayStaticDecals 0x453750; the dynamic ones follow at 0x4fba02). */
#define P3rDisplayStaticDecals_  0x453750
#define M3rDecal_Draw_           0x41a8d0
#define P3cDecalsCall            0x4fb9fd
#define P3cDecalDrawCall         0x4537eb
#define DECALS_HIDDEN_MAX        4096
static u32 g_decal_hidden[DECALS_HIDDEN_MAX], g_decal_hidden_n;

static void decals_hidden_build(void)
{
	u32 shift = g_quality_pc == 2 ? 2 : g_quality_pc == 1 ? 1 : 0, total = 0;
	g_decal_hidden_n = 0;
	if (!shift || !g_quality_same || !net_active()) return;
	for (u32 i = 0; i < P3gClassCount && i < P3cMaxClasses; i++) {
		u8 *cls = (u8 *)P3cClasses + i * P3cClassSize, *d = P3_DEF(cls);
		if (!d || !(*(u32 *)(d + 4) & 1) || !(P3_DEF_FLAGS2(d) & 0x800000) || (*(u32 *)(cls + 0x40) & 0x2000)) continue;
		if (!(*(u32 *)(d + 4) & 0x20000)) continue;   /* no decal data */
		u32 limit = (u32)(*(u16 *)(d + 0x200) >> shift), n = *(u32 *)(cls + 0x78);
		if (!limit || n < limit) continue;
		u32 over = (u16)(n - limit), off = *(u16 *)(cls + 0x66);
		u8 *p = *(u8 **)(cls + 0x90);
		for (u32 k = 0; p && k < over; k++, p = *(u8 **)(p + 0x34)) {
			u32 header = *(u32 *)(p + 0x44 + off);
			if (header && g_decal_hidden_n < DECALS_HIDDEN_MAX) g_decal_hidden[g_decal_hidden_n++] = header;
			total++;
		}
	}
	for (u32 i = 1; i < g_decal_hidden_n; i++) {   /* sorted, for the search in decal_draw */
		u32 v = g_decal_hidden[i], j = i;
		for (; j && g_decal_hidden[j - 1] > v; j--) g_decal_hidden[j] = g_decal_hidden[j - 1];
		g_decal_hidden[j] = v;
	}
	if (g_decal_hidden_n && !g_decals_said) {
		g_decals_said = 1;
		log_msg("particles: %u decals over this PC's limits (quality %s) aren't drawn here", total,
		        g_quality_names[g_quality_pc > 2 ? 0 : g_quality_pc]);
	}
}

static void decals_frame(void)
{
	decals_hidden_build();
	((void (*)(void))P3rDisplayStaticDecals_)();
}

static u32 ONI_FC decal_draw(u32 header, u32 alpha)
{
	u32 lo = 0, hi = g_decal_hidden_n;
	while (lo < hi) {
		u32 mid = (lo + hi) / 2;
		if (g_decal_hidden[mid] == header) return 0;
		if (g_decal_hidden[mid] < header) lo = mid + 1; else hi = mid;
	}
	return ((u32 (ONI_FC *)(u32, u32))M3rDecal_Draw_)(header, alpha);
}

static int draw_install(void)
{
	const u32 sites[] = { P3cDisplayCall, P3cDisplayLensCall, P3cContrailEmitterCall, P3cContrailClassCall, P3cContrailDrawCall,
	                      P3cDecalsCall, P3cDecalDrawCall };
	const u32 targets[] = { P3iDisplayParticleClass_, P3iDisplayParticleClass_, P3rDisplayClass_Contrail_,
	                        P3rDisplayClass_Contrail_, M3rContrail_Draw_, P3rDisplayStaticDecals_, M3rDecal_Draw_ };
	for (u32 i = 0; i < 7; i++) {
		const u8 *p = (const u8 *)sites[i];
		if (p[0] != 0xe8 || sites[i] + 5 + *(const u32 *)(p + 1) != targets[i]) {
			log_msg("particles: 0x%x changed, every PC draws the classes that can matter at High", sites[i]);
			return 0;
		}
	}
	/* P3cContrailClassCall stays Oni's: it runs inside display_class, which decided already */
	patch_call(P3cDisplayCall, P3iDisplayParticleClass_, (u32)display_class);
	patch_call(P3cDisplayLensCall, P3iDisplayParticleClass_, (u32)display_class);
	patch_call(P3cContrailEmitterCall, P3rDisplayClass_Contrail_, (u32)display_contrail);
	patch_call(P3cContrailDrawCall, M3rContrail_Draw_, (u32)contrail_draw_stub);
	patch_call(P3cDecalsCall, P3rDisplayStaticDecals_, (u32)decals_frame);
	patch_call(P3cDecalDrawCall, M3rDecal_Draw_, (u32)decal_draw);
	return 1;
}

static void quality_install(void)
{
	const u8 *p = (const u8 *)P3cLevelBeginCall, *j = (const u8 *)ONcParticleQuality_ChangedJmp;
	static const u8 cb[] = { 0xa1, 0xc4, 0x85, 0x6a, 0x00 };   /* P3rLevelBegin: mov eax,[0x6a85c4] */
	if (p[0] != 0xe8 || P3cLevelBeginCall + 5 + *(const u32 *)(p + 1) != (u32)P3rLevelBegin || j[0] != 0xe9 ||
	    ONcParticleQuality_ChangedJmp + 5 + *(const u32 *)(j + 1) != ONrParticleQuality_Changed ||
	    !code_matches((u32)P3rLevelBegin, cb, sizeof cb)) {
		log_msg("particles: 0x%x changed, each PC's particle quality decides its classes (network games can desync)", P3cLevelBeginCall);
		return;
	}
	u8 jmp[5] = { 0xe9 };
	*(u32 *)(jmp + 1) = (u32)particle_quality_changed - (ONcParticleQuality_ChangedJmp + 5);
	patch_call(P3cLevelBeginCall, (u32)P3rLevelBegin, (u32)particle_level_begin);
	patch_write(ONcParticleQuality_ChangedJmp, jmp, sizeof jmp);
	int drawn = draw_install();
	log_msg("particles: network games: every PC runs the classes that can matter; this PC's quality leaves out the classes "
	        "that only look%s", drawn ? " and doesn't draw the others it turns off" : "");
}

/* ---- Broken glass in network games ------------------------------------------------------ *
 * A breakable pane breaks in ONrParticle3_EmitGlassPieces (0x508f10, Oni_Particle3.c, from
 * P3iDamageQuad 0x462d60: the DamageBlast, GlassCharge and DamageEnvironment actions): it sets the
 * quad's BrokenGlass flag (gqGeneral +0x30, 0x40000), then emits its shards, drawing 3 to 5
 * numbers a shard from the tick's effects stream (45 shards, 540 draws, for the pane of Versus).
 * An already broken quad returns at once. The flag is level data: the environment's quads are in
 * the level file Oni maps (MapViewOfFile, 0x402485), which no rollback snapshot holds on any PC
 * (both PCs' snapshots cover ~47 MB of Oni's heap). So when a rollback ran a tick that broke a
 * pane again, the pane was already broken, the re-run emitted nothing, and that PC's effects seed
 * fell 540 draws behind the other's for good. 2026-11-15 test build (2193e77): DESYNC at tick
 * 47160 of a warm-up on Versus, every character equal, only the effects seed apart from tick
 * 47116 (the joiner's ninja firing); a playback of the host's recording made the 540 draws at
 * that tick (ONrParticle3_EmitGlassPieces, its first glass of the session), the host's live game
 * none: a rollback's first run had broken the pane there already.
 *
 * Now each pane broken in a network game's tick goes into a list kept as tick state (.tstate:
 * snapshotted and put back with the game), and every pane this PC broke into a second list that no
 * rewind touches. After each restore (rollback.c), a pane of the second list has the flag exactly
 * when the restored first list has it: a rewind to before its break mends it, and the re-run breaks
 * it again with its shards. Each level's start empties both lists (the load itself makes every pane
 * whole again: a warm-up's 24 broken quads were all whole at the match's start, hidden test).
 *
 * The number of shards also came from each PC's graphics quality (ONgGlassDetailLevel 0x5564b0,
 * set to min(2, quality) by ONrParticle3_LevelBegin 0x508dd0): cells of 22, 20 or 15 units and
 * 2.5, 3.5 or 5 shards a cell. Two PCs with different qualities drew different counts for one
 * pane. In network games it's 2 on every PC (the most shards: Oni's default). */
#define ONrParticle3_LevelBegin     0x508dd0
#define ONcParticle3_LevelBeginCall 0x505f42   /* in the level load, after P3rLevelBegin (0x505e9b) */
#define ONcGlass_FlagSet            0x508f47   /* in 0x508f10: or eax, 0x40000 (ESI the quad), then mov [esi+0x30], eax */
#define ONgGlassDetailLevel         (*(u32 *)0x5564b0)
#define ONcGlass_MaxDetail          2
#define AKcGQ_BrokenGlass           0x40000
#define GQ_FLAGS(q)                 (*(u32 *)((q) + 0x30))
#define GLASS_MAX                   512

static u32 g_glass_n TICK_STATE;            /* panes broken in this level's ticks, as of this tick */
static u32 g_glass_q[GLASS_MAX] TICK_STATE; /* their quads (gqGeneral entries) */
static u32 g_glass_seen[GLASS_MAX], g_glass_seen_n;   /* every pane this PC broke in this level, rewound ones too */
static u32 g_glass_arr;                     /* the quad array (AKtGQGeneralArray) both lists point into */
static u32 g_glass_breaks, g_glass_mended, g_glass_full;   /* this level's: breaks (re-runs' too), mends */
static int g_glass_on;

/* The environment's quad array (gs +0x150 the level, +0x40 its environment, +0xc gqGeneralArray), 0 if none */
static u32 glass_array(void)
{
	u8 *gs = ONgGameState, *level, *env;
	if (!gs || !(level = *(u8 **)(gs + 0x150)) || !(env = *(u8 **)(level + 0x40))) return 0;
	return *(u32 *)(env + 0xc);
}

static int glass_in(const u32 *list, u32 n, u32 q)
{
	for (u32 i = 0; i < n; i++)
		if (list[i] == q) return 1;
	return 0;
}

/* Oni just set a quad's BrokenGlass flag (it was clear): note it while a network game runs */
__attribute__((used)) static void __cdecl glass_broke(u32 quad)
{
	u32 arr;
	if (!net_active() || !(arr = glass_array())) return;
	if (arr != g_glass_arr) {   /* (a level whose start glass_level_begin didn't see: the lists start here) */
		g_glass_arr = arr;
		g_glass_n = g_glass_seen_n = 0;
	}
	if (g_glass_n >= GLASS_MAX || (!glass_in(g_glass_seen, g_glass_seen_n, quad) && g_glass_seen_n >= GLASS_MAX)) {
		if (!g_glass_full++) log_msg("glass: more than %d panes broke in this level: later ones aren't mended by rewinds", GLASS_MAX);
		return;
	}
	g_glass_q[g_glass_n++] = quad;
	if (!glass_in(g_glass_seen, g_glass_seen_n, quad)) g_glass_seen[g_glass_seen_n++] = quad;
	g_glass_breaks++;
}

/* In place of 0x508f47's or eax, 0x40000: every register but the flags kept (the next cmp sets them) */
__attribute__((naked)) static void glass_flag_stub(void)
{
	__asm__ volatile(
		"orl $0x40000, %%eax\n\t"
		"pushl %%eax\n\t"
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"pushl %%esi\n\t"   /* the quad */
		"call %c0\n\t"
		"addl $4, %%esp\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"popl %%eax\n\t"
		"ret\n" :: "i"(glass_broke));
}

/* rollback.c, after every restore: each pane this PC broke is broken exactly when the restored game has it so */
void lockstep_glass_rewound(void)
{
	u32 kept = 0;
	if (!g_glass_on || !g_glass_seen_n || glass_array() != g_glass_arr) return;
	for (u32 i = 0; i < g_glass_seen_n; i++) {
		u32 q = g_glass_seen[i];
		if (glass_in(g_glass_q, g_glass_n, q)) {
			GQ_FLAGS(q) |= AKcGQ_BrokenGlass;   /* (the rewind test's last restore goes forward again) */
			g_glass_seen[kept++] = q;
		} else if (GQ_FLAGS(q) & AKcGQ_BrokenGlass) {
			GQ_FLAGS(q) &= ~AKcGQ_BrokenGlass;
			g_glass_mended++;
		}
	}
	g_glass_seen_n = kept;
}

static void ai_rules(int on);   /* ("AIs in network games", below) */
static void phys_check_level(void);   /* ("Physics contexts in network games", below) */
static void corpses_level_begin(void);   /* ("Corpses in multiplayer games", below) */

/* In place of the level load's call to ONrParticle3_LevelBegin */
static u32 glass_level_begin(void)
{
	u32 r = ((u32 (*)(void))ONrParticle3_LevelBegin)();
	if (g_glass_breaks)
		log_msg("glass: the last network level: %u pane(s) broken, %u breaks counting rollbacks' re-runs, %u mended by rollbacks",
		        g_glass_seen_n, g_glass_breaks, g_glass_mended);
	g_glass_n = g_glass_seen_n = g_glass_breaks = g_glass_mended = g_glass_full = 0;
	g_glass_arr = glass_array();
	if (net_active()) ONgGlassDetailLevel = ONcGlass_MaxDetail;   /* the same shards on every PC, whatever its graphics quality */
	ai_rules(net_active());   /* (before any frame of the level is drawn: "AIs in network games") */
	phys_check_level();       /* ("Physics contexts in network games") */
	corpses_level_begin();    /* ("Corpses in multiplayer games") */
	return r;
}

static void glass_install(void)
{
	/* mov eax,[esi+0x30]; test eax,0x40000; jne +0x89b; or eax,0x40000; cmp ebp,ebx; mov [esi+0x30],eax */
	static const u8 site[] = { 0x8b, 0x46, 0x30, 0xa9, 0x00, 0x00, 0x04, 0x00, 0x0f, 0x85, 0x9b, 0x08, 0x00, 0x00,
	                           0x0d, 0x00, 0x00, 0x04, 0x00, 0x3b, 0xeb, 0x89, 0x46, 0x30 };
	/* ONrParticle3_LevelBegin: call ONrPersist_GetGraphicsQuality; cmp eax,2 */
	static const u8 begin[] = { 0xe8, 0xfb, 0x62, 0x00, 0x00, 0x83, 0xf8, 0x02 };
	const u8 *c = (const u8 *)ONcParticle3_LevelBeginCall;
	if (!code_matches(ONcGlass_FlagSet - 14, site, sizeof site) || !code_matches(ONrParticle3_LevelBegin, begin, sizeof begin) ||
	    c[0] != 0xe8 || ONcParticle3_LevelBeginCall + 5 + *(const u32 *)(c + 1) != ONrParticle3_LevelBegin) {
		log_msg("glass: 0x%x changed: a rollback over a pane's break leaves it broken (network games can desync); "
		        "corpses keep Oni's ring", ONcGlass_FlagSet);
		return;
	}
	u8 call[5] = { 0xe8 };
	*(u32 *)(call + 1) = (u32)glass_flag_stub - (ONcGlass_FlagSet + 5);
	patch_write(ONcGlass_FlagSet, call, sizeof call);
	patch_call(ONcParticle3_LevelBeginCall, ONrParticle3_LevelBegin, (u32)glass_level_begin);
	g_glass_on = 1;
	log_msg("glass: in network games a rollback mends the panes it takes back, and every PC breaks a pane into as many shards");
}

/* ---- AIs in network games ---------------------------------------------------------------- *
 * Oni wakes and puts to sleep its AI characters by what this PC draws. The draw pass (Oni_Character.c
 * ONiGameState_FindVisibleCharacters) makes every character it's about to draw active
 * (ONrForceActiveCharacter: an active slot, physics, the AI running) and zeroes its inactive timer
 * (+0x1640); the tick (ONrGameState_UpdateCharacters, 0x4dccf0) adds 1 to it and makes an AI
 * inactive after 90 ticks. Each PC draws from its own camera, so in a network game each PC woke and
 * slept a different set of AIs. 2026-11-21, test build a8e213c, a Catwalk map with 40 non-combatant
 * AIs round a ring (FightRing), two Onis on one PC, then three players: DESYNC at tick 660, every
 * player equal, only the game RNG apart from tick 659; at the desync the joiner had 3 AIs active
 * (fallen to the floor, an active slot in chr+0x0) that the host had standing inactive where they
 * were placed. The 3-player session desynced at tick 6060 the same way (17 AIs). Hidden test
 * (tmp/nat map-sync, FightRing, host and joiner idle): a8e213c desynced while the joiner caught up
 * (tick 60); with this, in sync for 60 s, and in sync with every AI killed by script 10 s in.
 *
 * In network games (and their playback) every PC now runs Oni's own debug rules: every present
 * character is made active by the tick and never made inactive (chr_all_active,
 * ONgCharactersAllActive), and drawing never activates one (chr_disable_visactive). Set from the
 * level's load (glass_level_begin, before any frame of it is drawn: a character the draw woke on
 * one PC only would take a different active slot there) and every frame (a level script may set
 * chr_all_active); put back as they were when networking stops. Single player is as stock.
 * Players were never deactivated and are always made active at their creation.
 *
 * Dead AIs' corpses: see "Dead AIs in network games" below. */
#define ONgCharactersAllActive  (*(volatile u8 *)0x5ecbac)   /* chr_all_active (registered at 0x4d89ff) */
#define ONgDisableVisActive     (*(volatile u8 *)0x5ecbad)   /* chr_disable_visactive (0x4d89de) */
static int g_ai_on;
static u8 g_ai_was[2];

static void ai_rules(int on)
{
	if (on) {
		if (!g_ai_on) {
			g_ai_was[0] = ONgCharactersAllActive;
			g_ai_was[1] = ONgDisableVisActive;
			g_ai_on = 1;
			log_msg("AIs: network rules on: every character active, none woken by drawing");
		}
		ONgCharactersAllActive = 1;
		ONgDisableVisActive = 1;
	} else if (g_ai_on) {
		ONgCharactersAllActive = g_ai_was[0];
		ONgDisableVisActive = g_ai_was[1];
		g_ai_on = 0;
		log_msg("AIs: network rules off (single player as stock)");
	}
}

/* ---- Dead AIs in network games ------------------------------------------------------------ *
 * A dead AI at Dead_3 (lying still) whose class has no death delay left becomes a corpse and its
 * character is deleted (0x4ef340, 0x4dc480; OniFoxed ONrCharacter_Die_4_Gone_Hook) on the first
 * tick its body isn't drawn or is drawn at the lowest detail: the tick's character update
 * (0x4dccf0) reads active +0x221c (curBody, 6 not drawn, 0 super low) at 0x4dcee8, and the draw pass
 * sets it from this PC's camera. 2026-11-25, test build 4ecf545, two Onis on one PC on a map with
 * 40 AIs: a warm-up in sync for 109 minutes desynced at tick 391620 with one dead thug_air on the
 * joiner that the host had deleted (every other value equal), and each later session the same way
 * within a minute (5 desyncs, a different dead AI each time). The killed AIs of the 2026-11-21 test
 * had a death delay, which deletes them on every PC alike, so it didn't show then.
 * In network games (and their playback: g_ai_on) the check reads "not drawn" on every PC: a dead AI
 * turns into its corpse as soon as it lies still, as stock Oni does whenever the player isn't looking
 * (the corpse keeps the body's pose). A pending death delay still wins (0x4dcefb's test of the
 * timer). Single player is as stock. */
__attribute__((naked)) static void corpse_detail_stub(void)
{
	__asm__ volatile(
		"cmpl $0, %c0\n\t"
		"jne 1f\n\t"
		"movl 0x221c(%%edi), %%edi\n\t"   /* Oni's: this PC's body detail */
		"ret\n"
		"1:\n\t"
		"movl $6, %%edi\n\t"              /* TRcBody_NotDrawn */
		"ret\n" :: "i"(&g_ai_on));
}

static void corpse_install(void)
{
	/* cmp edi,ebp; je +0x13; mov edi,[edi+0x221c]; cmp edi,6 */
	static const u8 site[] = { 0x3b, 0xfd, 0x74, 0x13, 0x8b, 0xbf, 0x1c, 0x22, 0x00, 0x00, 0x83, 0xff, 0x06 };
	u8 code[6] = { 0xe8, 0, 0, 0, 0, 0x90 };   /* call corpse_detail_stub; nop */
	if (!code_matches(0x4dcee4, site, sizeof site)) {
		log_msg("dead AIs: 0x4dcee4 changed, skipped (corpses still follow each PC's camera)");
		return;
	}
	*(u32 *)(code + 1) = (u32)corpse_detail_stub - (0x4dcee8 + 5);
	patch_write(0x4dcee8, code, sizeof code);
	log_msg("dead AIs: in network games a dead AI becomes its corpse when it lies still, on every PC alike");
}

/* ---- Corpses in multiplayer games -------------------------------------------------------- *
 * A body that stays in the level is a corpse in the level's ring (ONgLevel +0x2f8, the level's CRSA
 * instance; OniFoxed ONtCorpseArray): +0xc static_corpses (placed in the level), +0x10 next,
 * +0x14 max_corpses, 0x44c-byte entries from +0x18 (+0xa0 the class: 0 draws nothing). Every PC
 * writes it in the tick: a dead AI lying still (0x4ef340 from the character update 0x4dccf0), a
 * death delay's end (the same code inlined in 0x4ebb60), a player's respawn or leave (players.c),
 * trigvolume_corpse (0x4dcbd0) and corpse_reset (0x4d9d50). The draw pass (0x4e1540) draws each
 * entry with a class, the level's start (0x4d87b0) finds the placed ones' nodes. Every one of them
 * reads the ring through ONgLevel +0x2f8. Every level has 20 entries (retail: 0-17 placed, the
 * four Arklite maps none), so up to 20 bodies lay about a match. The ring is level data, which no
 * rollback snapshot holds ("Broken glass in network games"): a re-run tick made its corpse again in
 * the next entry (one body, two entries), and a corpse of a death the real input took back stayed.
 *
 * Now every level's load (after Oni's corpse setup) swaps the level's ring for a copy held as tick
 * state, entry for entry (rewound with the game; Oni's own code does the rest), and both makers
 * note the tick each entry was made (their store of next, 0x4ef439 and 0x4ebd5b, calls
 * corpse_stub_*). In a multiplayer game (multiplayer_active: a network game, its playback, or a
 * player 2), the end of every tick takes away each corpse made CORPSE_SECONDS ago, and every one
 * but the newest CORPSE_KEEP, whatever the number of players. Placed corpses are the level's own
 * and stay. Single player keeps every corpse, as stock. */
#define ONgLevelInstance     (*(u8 **)0x5ece80)
#define LEVEL_CORPSES        0x2f8   /* ONtLevel corpseArray */
#define CRSA_STATIC          0xc
#define CRSA_NEXT            0x10
#define CRSA_MAX             0x14
#define CRSA_ENTRIES         0x18
#define CORPSE_SIZE          0x44c
#define CORPSE_CLASS(e)      (*(u32 *)((e) + 0xa0))
#define CORPSE_KEEP          6                   /* corpses kept besides the placed ones */
#define CORPSE_SECONDS       25                  /* each one's time */
#define CORPSE_ROOM          24                  /* entries in the copy (every level known has 20) */
#define CORPSE_STAMPS        64
#define ONcCorpse_MakeNext   0x4ef433            /* in 0x4ef340: mov eax,[edx+0x2f8]; mov [eax+0x10],ebx */
#define ONcCorpse_DieNext    0x4ebd55            /* in 0x4ebb60: mov eax,[edx+0x2f8]; mov [eax+0x10],ebp */

static struct {
	u8 head[8];                                        /* the instance's header, before the pointer Oni keeps */
	u8 ring[CRSA_ENTRIES + CORPSE_ROOM * CORPSE_SIZE];
} g_corpses TICK_STATE __attribute__((aligned(16)));
static u32 g_corpse_made[CORPSE_STAMPS] TICK_STATE;   /* each entry: the tick + 1 it was made in, 0: not seen made */
static u8 *g_level_corpses;   /* the level's own ring that the copy replaces */
static int g_corpse_stamps_on;

static u8 *corpse_ring(void)
{
	u8 *level = ONgLevelInstance;
	return level ? *(u8 **)(level + LEVEL_CORPSES) : 0;
}

/* A maker is about to store next: the entry at next is the one it just made */
__attribute__((used)) static void __cdecl corpse_made(u8 *ring)
{
	u32 slot = *(u32 *)(ring + CRSA_NEXT);
	if (slot < CORPSE_STAMPS && ONgGameState) g_corpse_made[slot] = GS_TICK(ONgGameState) + 1;
}

/* In place of the 9 bytes at 0x4ef433 / 0x4ebd55 (the ring into EAX, the new next into [EAX+0x10]) */
__attribute__((naked)) static void corpse_stub_make(void)
{
	__asm__ volatile(
		"movl 0x2f8(%%edx), %%eax\n\t"
		"pushl %%eax\n\t" "pushl %%ecx\n\t" "pushl %%edx\n\t"
		"pushl %%eax\n\t" "call %c0\n\t" "addl $4, %%esp\n\t"
		"popl %%edx\n\t" "popl %%ecx\n\t" "popl %%eax\n\t"
		"movl %%ebx, 0x10(%%eax)\n\t"   /* 0x4ef340's new next */
		"ret\n" :: "i"(corpse_made));
}

__attribute__((naked)) static void corpse_stub_die(void)
{
	__asm__ volatile(
		"movl 0x2f8(%%edx), %%eax\n\t"
		"pushl %%eax\n\t" "pushl %%ecx\n\t" "pushl %%edx\n\t"
		"pushl %%eax\n\t" "call %c0\n\t" "addl $4, %%esp\n\t"
		"popl %%edx\n\t" "popl %%ecx\n\t" "popl %%eax\n\t"
		"movl %%ebp, 0x10(%%eax)\n\t"   /* 0x4ebb60's new next */
		"ret\n" :: "i"(corpse_made));
}

static void corpses_install(void)
{
	static const u8 make[] = { 0x8b, 0x82, 0xf8, 0x02, 0x00, 0x00, 0x89, 0x58, 0x10 };
	static const u8 die[] = { 0x8b, 0x82, 0xf8, 0x02, 0x00, 0x00, 0x89, 0x68, 0x10 };
	u8 code[9] = { 0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90 };
	if (!code_matches(ONcCorpse_MakeNext, make, sizeof make) || !code_matches(ONcCorpse_DieNext, die, sizeof die)) {
		log_msg("corpses: 0x%x or 0x%x changed: in multiplayer games corpses don't go after %d s (the newest %d still stay)",
		        ONcCorpse_MakeNext, ONcCorpse_DieNext, CORPSE_SECONDS, CORPSE_KEEP);
		return;
	}
	*(u32 *)(code + 1) = (u32)corpse_stub_make - (ONcCorpse_MakeNext + 5);
	patch_write(ONcCorpse_MakeNext, code, sizeof code);
	*(u32 *)(code + 1) = (u32)corpse_stub_die - (ONcCorpse_DieNext + 5);
	patch_write(ONcCorpse_DieNext, code, sizeof code);
	g_corpse_stamps_on = 1;
	log_msg("corpses: in multiplayer games the newest %d stay, each for %d s, rewound with the game", CORPSE_KEEP, CORPSE_SECONDS);
}

/* At every level's load, after Oni's corpse setup (0x4d87b0 runs in 0x4f5350, before the glass hook) */
static void corpses_level_begin(void)
{
	u8 *level = ONgLevelInstance, *ring;
	u32 placed, max;

	if (!level) return;
	ring = *(u8 **)(level + LEVEL_CORPSES);
	if (ring == g_corpses.ring) ring = g_level_corpses;   /* (the level stayed loaded with the copy in) */
	*(u8 **)(level + LEVEL_CORPSES) = ring;
	memset(g_corpse_made, 0, sizeof g_corpse_made);
	if (!ring) return;
	placed = *(u32 *)(ring + CRSA_STATIC);
	max = *(u32 *)(ring + CRSA_MAX);
	if (placed > max || max > CORPSE_ROOM || *(u32 *)(ring + CRSA_NEXT) >= (max > placed ? max : placed + 1)) {
		log_msg("corpses: the level's ring (%u placed, %u entries, next %u) doesn't fit the copy: Oni's own ring, which "
		        "rollbacks don't put back", placed, max, *(u32 *)(ring + CRSA_NEXT));
		return;
	}
	memset(&g_corpses, 0, sizeof g_corpses);
	memcpy(g_corpses.head, ring - sizeof g_corpses.head, sizeof g_corpses.head);
	memcpy(g_corpses.ring, ring, CRSA_ENTRIES + max * CORPSE_SIZE);
	g_level_corpses = ring;
	*(u8 **)(level + LEVEL_CORPSES) = g_corpses.ring;
}

/* The end of every tick: in a multiplayer game, only the newest CORPSE_KEEP corpses younger than CORPSE_SECONDS stay */
static void corpses_tick(void)
{
	u8 *ring = corpse_ring();
	u32 placed, max, next, n, now, kept = 0;

	if (!ring || !ONgGameState || !multiplayer_active()) return;
	placed = *(u32 *)(ring + CRSA_STATIC);
	max = *(u32 *)(ring + CRSA_MAX);
	next = *(u32 *)(ring + CRSA_NEXT);
	if (placed >= max || next < placed || next >= max) return;
	n = max - placed;
	now = GS_TICK(ONgGameState) + 1;
	for (u32 k = 1; k <= n; k++) {   /* newest first: the entry before next, then back round the ring */
		u32 slot = placed + (next - placed + n - k) % n, made;
		u8 *e = ring + CRSA_ENTRIES + slot * CORPSE_SIZE;
		if (!CORPSE_CLASS(e)) continue;
		made = slot < CORPSE_STAMPS ? g_corpse_made[slot] : 0;
		if (kept < CORPSE_KEEP && !(made && now - made >= CORPSE_SECONDS * 60u)) {
			kept++;
			continue;
		}
		CORPSE_CLASS(e) = 0;   /* (as trigvolume_corpse takes one away) */
	}
}

/* ---- The path search's neighbour order (see the fixes above) ------------------------------- */

#define ASgAstar_Path         (*(u8 **)0x637108)
#define ASc_DirIndex          0x60
static int g_astar_ok;

static void astar_install(void)
{
	/* mov ax,[esi+0x60]; inc eax; and eax,0x80000003 (dir_index = (dir_index + 1) % 4) */
	static const u8 next[] = { 0x66, 0x8b, 0x46, 0x60, 0x40, 0x25, 0x03, 0x00, 0x00, 0x80 };
	static const u8 load[] = { 0x8b, 0x0d, 0x08, 0x71, 0x63, 0x00 };   /* mov ecx,[0x637108] before the search */
	g_astar_ok = code_matches(0x4bdeaf, next, sizeof next) && code_matches(0x4a9e65, load, sizeof load);
	if (!g_astar_ok)
		log_msg("path search: 0x4bdeaf changed, its neighbour order left alone (AIs with two equally short ways may go apart)");
}

/* players.c, as every level begins: the search's neighbour order starts over, the same on every PC */
void lockstep_level_begin(void)
{
	u8 *a;
	if (!g_astar_ok || !(a = ASgAstar_Path)) return;
	*(u16 *)(a + ASc_DirIndex) = 0;
}

/* ---- A staggered character's stun outside a stagger animation ---------------------------- *
 * Oni's stun handling (Oni.exe 0x4f727d-0x4f73b5, in the action update 0x4f6ad0; OniFoxed
 * Oni_GameState.c HandleStun) asks, for a character with staggerStun (active +0x1c9a), for the
 * stagger animation it plays (Stagger 0xc6 / Stagger_Behind 0xd5, active +0x1b00); when it plays
 * neither, Bungie's `animation` is never set and the stun is kept or dropped by whatever it holds.
 * In the build it is EDI, loaded at 0x4f72ba from [esp+0x50], a stack slot whose low half the
 * function filled with active +0x1b02 (0x4f6df4) and whose high half is whatever an earlier call
 * left there: each PC's own. With +0x1b02 at 0 (a staggered character thrown: 2026-11-26, test
 * build 4ecf545, PowerPlant, tick 5312) one PC kept the stun (the host, 0x042a0000 here) and one
 * dropped it, which cleared the thrown character's BeingThrown flag in the same update; the game
 * hashes parted at the next check (5340). Replaying the session with the slot's high half 0
 * gives that PC's hash, 695e08a2, and with it kept the host's. The 2026-11-20 desync (v0.6.0,
 * StalwartXL, tick 16500: a thrown character's stun and flag cleared on one joiner) was the same:
 * that joiner's recording replays to its own hashes with the high half 0, to the server's without.
 * In network games (and their playback: g_ai_on) the call below gives EDI a fixed non-zero value
 * there: the stun holds, as it did on most PCs (the host's, and wherever +0x1b02 isn't 0, as Oni
 * always did). A block stun's (blockStun +0x1c96) or a dizzy stun's lookup still sets EDI first.
 * Single player is as stock. */
__attribute__((naked)) static void stun_animation_stub(void)
{
	__asm__ volatile(
		"cmpl $0, %c0\n\t"
		"jne 1f\n\t"
		"movl 0x54(%%esp), %%edi\n\t"   /* Oni's: the slot (0x50 from the caller's esp) */
		"jmp 2f\n"
		"1:\n\t"
		"movl $1, %%edi\n"               /* never read as a pointer: only tested for 0 (0x4f73a4) */
		"2:\n\t"
		"cmpw %%bx, 0x1c96(%%ebp)\n\t"  /* the instruction the call replaces (EBX is 0 here) */
		"ret" :: "i"(&g_ai_on));
}

static void stun_animation_install(void)
{
	/* cmp [ebp+0x1c96],bx (blockStun) ... mov edi,[esp+0x50] (0x4f72ba, where blockStun is 0) */
	static const u8 cmp[] = { 0x66, 0x39, 0x9d, 0x96, 0x1c, 0x00, 0x00 }, load[] = { 0x8b, 0x7c, 0x24, 0x50 };
	u8 call[7] = { 0xe8, 0, 0, 0, 0, 0x90, 0x90 }, nops[4] = { 0x90, 0x90, 0x90, 0x90 };
	if (!code_matches(0x4f727d, cmp, sizeof cmp) || !code_matches(0x4f72ba, load, sizeof load)) {
		log_msg("stagger stun: 0x4f727d changed, skipped (a staggered character's stun outside a stagger animation follows each PC's stack)");
		return;
	}
	*(u32 *)(call + 1) = (u32)stun_animation_stub - (0x4f727d + 5);
	patch_write(0x4f727d, call, sizeof call);   /* EDI set before the block-stun test, as Oni reads it */
	patch_write(0x4f72ba, nops, sizeof nops);
	log_msg("stagger stun: in network games a staggered character outside a stagger animation keeps the stun on every PC alike");
}

/* Logged once a level: how many classes were worked out so far (in a network game: since the
 * level began, decor_watch_scan), and how many only look */
void lockstep_decor_level_log(void)
{
	if (g_decor_classes) log_msg("decorative particles: %u classes used %s, %u of them only look", g_decor_classes,
	                              g_decor_level_counts ? "in this level" : "so far", g_decor_looks);
	/* ("Particle references past 1024 classes"; re-run ticks count again) */
	if (g_ref_high || g_ref_fixed)
		log_msg("particles: %u particles made in this level, %u of classes past the 1024 a reference can name; %u references put right",
		        g_ref_made, g_ref_high, g_ref_fixed);
	g_ref_made = g_ref_high = g_ref_fixed = 0;
	if (g_pmem_full_seen)
		log_msg("particles: Oni's particle memory was full (%u of %u blocks of 50000 bytes) from tick %u: %u particles not made, "
		        "%u made in a decorative particle's place", g_pmem_peak, P3cMemoryMaxBlocks, g_pmem_full_tick, g_pmem_lost, g_pmem_took);
	else if (g_pmem_peak)
		log_msg("particles: Oni's particle memory: at most %u of %u blocks of 50000 bytes", g_pmem_peak, P3cMemoryMaxBlocks);
	g_pmem_peak = g_pmem_full_tick = g_pmem_lost = g_pmem_took = 0;
	g_pmem_full_seen = 0;
	sort_buffer_level_log();
}

static void local_rng_install(void)
{
	static const u8 entry[] = { 0xa1, 0xd8, 0x26, 0x53, 0x00 };   /* mov eax, [0x5326d8] */
	static const u32 modal_sites[] = { 0x4d289f, 0x4d2cae, 0x4d2ddb, 0x4d2e4b, 0x4d2f2d, 0x4d2f74, 0x501939, 0x504cc5 };
	const u32 n = sizeof modal_sites / sizeof modal_sites[0];

	for (u32 i = 0; i < n; i++) {
		const u8 *p = (const u8 *)modal_sites[i];
		if (p[0] != 0xe8 || modal_sites[i] + 5 + *(u32 *)(p + 1) != (u32)WMrDialog_ModalBegin) {
			log_msg("local RNG: dialog call 0x%x changed, skipped", modal_sites[i]);
			return;
		}
	}
	if (!jump_to(UUrLocalRandom, entry, local_random)) {
		log_msg("local RNG: 0x%x changed, skipped", UUrLocalRandom);
		return;
	}
	for (u32 i = 0; i < n; i++) patch_call(modal_sites[i], (u32)WMrDialog_ModalBegin, (u32)modal_begin);
	log_msg("local RNG: ticks have their own stream, drawing and dialogs keep the original");
}

/* ---- Per-frame particles ---------------------------------------------------------------- */

static int g_frame_particles;   /* the tick hook runs the per-frame particle update */

static void frame_particles_install(void)
{
	/* mov eax,[0x5ece7c]; xor dl,dl; mov ecx,[eax+0x144]; call 0x45c830 */
	static const u8 site[] = { 0xa1, 0x7c, 0xce, 0x5e, 0x00, 0x32, 0xd2, 0x8b, 0x88, 0x44, 0x01, 0x00, 0x00, 0xe8 };
	const u32 at = P3cFrameUpdateCall - 13;

	if (!code_matches(at, site, sizeof site) || P3cFrameUpdateCall + 5 + *(u32 *)(P3cFrameUpdateCall + 1) != (u32)P3rUpdate) {
		log_msg("particles: 0x%x changed, decorative particles still step per frame", P3cFrameUpdateCall);
		return;
	}
	g_frame_particles = 1;
	log_msg("particles: decorative particles step once per tick, not per frame");
}

/* ---- Speech ----------------------------------------------------------------------------- */

#define SSrPlayID_Update       ((u8 (ONI_FC *)(u32, void *, u32, u32))0x511ec0)   /* 0: stopped */
#define ONcSpeech_UpdateCall   0x516aba
#define ONcSpeech_PlayFailedJne 0x516b61   /* jne +7 after cmp [ebp+0x15f4], -1 */
#define CHR_SPEECH_SOUND       0x15f4

static u8 ONI_FC speech_sound_update(u32 id, void *pos, u32 a, u32 b)
{
	SSrPlayID_Update(id, pos, a, b);   /* keep the 3D position */
	return 1;                          /* the line ends at its end tick */
}

static void speech_install(void)
{
	static const u8 jne[] = { 0x75, 0x07 }, jmp[] = { 0xeb, 0x07 };
	const u8 *p = (const u8 *)ONcSpeech_UpdateCall;

	if (p[0] != 0xe8 || ONcSpeech_UpdateCall + 5 + *(u32 *)(p + 1) != (u32)SSrPlayID_Update ||
	    !code_matches(ONcSpeech_PlayFailedJne, jne, 2)) {
		log_msg("speech: 0x%x changed, skipped (lines end when their sound stops)", ONcSpeech_UpdateCall);
		return;
	}
	patch_call(ONcSpeech_UpdateCall, (u32)SSrPlayID_Update, (u32)speech_sound_update);
	patch_write(ONcSpeech_PlayFailedJne, jmp, 2);
	log_msg("speech: lines end after their length in ticks, not when the sound stops");
}

/* ---- SS2's extra unlock ------------------------------------------------------------------ *
 * A channel starting a compressed sound (0x484b70) opens an ACM stream for it; when
 * acmFormatSuggest, acmStreamOpen or acmStreamSize fails it calls LeaveCriticalSection on SS2's
 * lock (*0x63f394, at 0x484cbb) and returns 0, though it never entered it: its callers
 * (0x47ff50, 0x480560, through 0x47f8d0) hold the lock and leave it themselves. The first leave
 * frees the lock early; if the sound thread (0x4864e0, which holds the lock while it mixes)
 * takes it then, the caller's own leave frees it under the mixer, and the main thread can close
 * a channel's stream while the sound thread converts with it: the Linux host's crashes in
 * acmStreamConvert (0x48500c, a call to 0, 0x273 or 0xd006c), every time on the sound thread.
 * The extra leave now goes to channel_open_failed, which logs the sound's format instead. */
#define SSiChannel_FailLeave   0x484cba   /* push eax; call [LeaveCriticalSection] */

static void channel_open_failed(const u8 *channel)
{
	static volatile u32 n;
	const u8 *sound = *(const u8 * const *)(channel + 0x24);
	if (n++ >= 8) return;
	log_msg("sound: a channel couldn't open an ACM stream for format %d (%d channels, %d Hz, block %d); the sound doesn't play, SS2's lock is kept",
	        *(const u16 *)(sound + 4), *(const u16 *)(sound + 6), *(const u32 *)(sound + 8), *(const u16 *)(sound + 0x10));
}

/* called as LeaveCriticalSection(lock) (stdcall), EBP the channel */
__attribute__((naked)) static void channel_open_failed_stub(void)
{
	__asm__ volatile(
		"pushl %%ebp\n\t"
		"call %c0\n\t"
		"addl $4, %%esp\n\t"
		"ret $4\n" :: "i"(channel_open_failed));
}

static void *const g_channel_open_failed = (void *)channel_open_failed_stub;

static void channel_unlock_install(void)
{
	static const u8 site[] = { 0x50, 0xff, 0x15, 0xec, 0x90, 0x52, 0x00 };
	void *const *to = &g_channel_open_failed;
	if (!code_matches(SSiChannel_FailLeave, site, sizeof site)) {
		log_msg("sound: 0x%x changed, a failed ACM open still frees SS2's lock", SSiChannel_FailLeave);
		return;
	}
	patch_write(SSiChannel_FailLeave + 3, &to, 4);
	log_msg("sound: a failed ACM open no longer frees SS2's lock under the sound thread");
}

static int rng_trace_install(void)
{
	static const u8 entry[] = { 0xa1, 0xd4, 0x26, 0x53, 0x00 };   /* mov eax, [0x5326d4] */
	return jump_to(UUrRandom, entry, game_random);
}

/* ---- State capture ---------------------------------------------------------------------- */

static u8 *character(u32 index)
{
	return GS_CHARACTERS(ONgGameState) + index * CHR_SIZE;
}

static const char *char_name(u32 index)
{
	return (const char *)character(index) + 0x14;
}

/* The character's image now: the character, then its active data or zeros */
static void image_of(u32 index, u32 *img)
{
	u8 *chr = character(index);
	u16 a = CHR_ACTIVE_INDEX(chr);

	memcpy(img, chr, CHR_SIZE);
	if (a && (a & 0xff) < ONgCharacterSlots)
		memcpy((u8 *)img + CHR_SIZE, ONgGameState + char_limit_gs_offset(GS_ACTIVE_STOCK) + (a & 0xff) * ACTIVE_SIZE, ACTIVE_SIZE);
	else
		memset((u8 *)img + CHR_SIZE, 0, ACTIVE_SIZE);
	img[CHR_OFFSCREEN_FRAMES / 4] = img[CHR_OFFSCREEN_FRAMES / 4] != 0;
}

/* What character collision reads besides the characters (format 8): the level's quad flags
 * (environment [[gs+0x150]+0x40], quads at +0xc: an instance array, count +0x14, 0x38-byte
 * entries from +0x18 with the flags at +0x30) and the dead-body collision ring
 * ([0x5ece80]+0x2f8: +0xc/+0x10/+0x14 indexes, 0x44c-byte entries from +0x18 with a box of 6
 * floats at +0x434; 0x4ebb60 fills one when a character dies) */
static u32 world_hash(void)
{
	u8 *gs = ONgGameState, *level, *env, *quads, *ring;
	u32 h = 0x811c9dc5u;

	level = gs ? *(u8 **)(gs + 0x150) : 0;
	env = level ? *(u8 **)(level + 0x40) : 0;
	quads = env ? *(u8 **)(env + 0xc) : 0;
	if (quads) {
		u32 n = *(u32 *)(quads + 0x14);
		/* without 0x20, which the camera sets on quads in its way (cleared by 0x41aab0) */
		for (u32 i = 0; i < n; i++) h = (h ^ (*(u32 *)(quads + 0x18 + i * 0x38 + 0x30) & ~0x20u)) * 0x01000193u;
	}
	ring = *(u8 **)0x5ece80 ? *(u8 **)(*(u8 **)0x5ece80 + 0x2f8) : 0;
	if (ring) {
		u32 n = *(u32 *)(ring + 0x14);
		h = (h ^ *(u32 *)(ring + 0x10)) * 0x01000193u;
		for (u32 i = 0; i < n && i < 256; i++)
			for (u32 k = 0; k < 6; k++)
				h = (h ^ *(u32 *)(ring + 0x18 + i * 0x44c + 0x434 + k * 4)) * 0x01000193u;
	}
	return h;
}

static u32 capture(RecTick *t, RecChar *c)
{
	u8 *chr = GS_CHARACTERS(ONgGameState);
	u32 slots = ONgCharacterSlots, n = 0;

	if (slots > MAX_CHARS) slots = MAX_CHARS;
	for (u32 i = 0; i < slots; i++, chr += CHR_SIZE) {
		u32 flags = *(u32 *)(chr + 4);
		if (!(flags & CHR_INUSE)) continue;
		c[n].index = i;
		c[n].flags = flags;
		c[n].health = *(int *)(chr + 0x38);
		memcpy(c[n].pos, chr + 0x148, 12);
		c[n].facing = *(float *)(chr + 0x16c);
		memcpy(c[n].vel, chr + 0x1c4, 12);
		n++;
	}
	t->tick = GS_TICK(ONgGameState);
	t->seed = UUgRandomSeed;
	t->n_chars = n;
	t->n_calls = g_ncalls < MAX_CALLS ? g_ncalls : MAX_CALLS;
	t->fpu_cw = g_fpu_cw;
	t->tick_local_seed = g_tick_local_seed;
	t->world = world_hash();
	return n;
}

static int alloc_images(void)
{
	if (!g_images) g_images = VirtualAlloc(0, MAX_CHARS * IMG_SIZE, 0x3000, 4);
	else memset(g_images, 0, MAX_CHARS * IMG_SIZE);
	return g_images != 0;
}

/* ---- Record ----------------------------------------------------------------------------- */

static void out_flush(void)
{
	u32 written;
	if (g_out != INVALID_HANDLE_VALUE && g_wlen) WriteFile(g_out, g_wbuf, g_wlen, &written, 0);
	g_wlen = 0;
}

static void out_write(const void *p, u32 n)
{
	if (g_wlen + n > sizeof g_wbuf) out_flush();
	if (n > sizeof g_wbuf) {
		u32 written;
		WriteFile(g_out, p, n, &written, 0);
		return;
	}
	memcpy(g_wbuf + g_wlen, p, n);
	g_wlen += n;
}

static void out_u32(u32 v) { out_write(&v, 4); }

static void record_tick(void)
{
	static RecChar chars[MAX_CHARS];
	RecTick t;
	u32 n = capture(&t, chars);

	out_u32(TAG_TICK);
	out_write(&t, sizeof t);
	out_write(chars, n * sizeof(RecChar));
	for (u32 i = 0; i < n; i++) {
		u32 *prev = g_images[chars[i].index], m = 0;
		image_of(chars[i].index, g_image_now);
		for (u32 k = 0; k < IMG_DWORDS; k++)
			if (g_image_now[k] != prev[k]) {
				g_changes[m].index = k;
				g_changes[m++].value = prev[k] = g_image_now[k];
			}
		out_u32(m);
		out_write(g_changes, m * sizeof(RecDword));
	}
	out_write(g_calls, t.n_calls * 4);
	g_ncalls = 0;
}

/* ---- Replay ----------------------------------------------------------------------------- */

static int load_replay(void)
{
	HANDLE f = CreateFileA(g_path, 0x80000000 /* GENERIC_READ */, 1, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	u32 got = 0;

	if (f == INVALID_HANDLE_VALUE) {
		log_msg("lockstep: can't open replay %s", g_path);
		return 0;
	}
	g_size = GetFileSize(f, 0);
	g_data = g_size ? VirtualAlloc(0, g_size, 0x3000 /* MEM_COMMIT|MEM_RESERVE */, 4 /* PAGE_READWRITE */) : 0;
	if (g_data) ReadFile(f, g_data, g_size, &got, 0);
	CloseHandle(f);
	if (!g_data || got != g_size || g_size < sizeof(RecHeader)) {
		log_msg("lockstep: can't read replay %s (%d bytes)", g_path, g_size);
		return 0;
	}
	RecHeader *h = (RecHeader *)g_data;
	if (h->magic != REC_MAGIC || h->version != REC_VERSION) {
		log_msg("lockstep: %s is not a version %d Arklite recording; record it again", g_path, REC_VERSION);
		return 0;
	}
	g_pos = sizeof *h;
	return 1;
}

static void *take_at(u32 *pos, u32 n)
{
	void *p;
	if (*pos + n > g_size) return 0;
	p = g_data + *pos;
	*pos += n;
	return p;
}

static void *take(u32 n) { return take_at(&g_pos, n); }

static u32 peek_tag(u32 pos)
{
	return pos + 4 <= g_size ? *(u32 *)(g_data + pos) : 0;
}

/* Skip one tick record at *pos without using it; 0 if the file ends inside it */
static int skip_tick(u32 *pos)
{
	RecTick *t;
	if (!take_at(pos, 4) || !(t = take_at(pos, sizeof *t)) || !take_at(pos, t->n_chars * sizeof(RecChar)))
		return 0;
	for (u32 i = 0; i < t->n_chars; i++) {
		u32 *m = take_at(pos, 4);
		if (!m || !take_at(pos, *m * sizeof(RecDword))) return 0;
	}
	return take_at(pos, t->n_calls * 4) != 0;
}

/* Ticks in the frame at g_pos (after its actions), or -1 if the file ends inside it */
static int count_ticks(void)
{
	u32 pos = g_pos;
	int n = 0;
	while (peek_tag(pos) == TAG_TICK) {
		if (!skip_tick(&pos)) return -1;
		n++;
	}
	return peek_tag(pos) == TAG_END ? n : -1;
}

/* Read one tick record, applying its changes to the recorded images */
typedef struct { const RecTick *t; const RecChar *c; const u32 *calls; } RecRead;

static int read_tick(RecRead *r)
{
	if (peek_tag(g_pos) != TAG_TICK) return 0;
	take(4);
	if (!(r->t = take(sizeof(RecTick))) || !(r->c = take(r->t->n_chars * sizeof(RecChar)))) return 0;
	for (u32 i = 0; i < r->t->n_chars; i++) {
		u32 *m = take(4);
		RecDword *d = m ? take(*m * sizeof(RecDword)) : 0;
		u32 *img = g_images[r->c[i].index];
		if (!d && (!m || *m)) return 0;
		for (u32 k = 0; k < *m; k++)
			if (d[k].index < IMG_DWORDS) img[d[k].index] = d[k].value;
	}
	return (r->calls = take(r->t->n_calls * 4)) != 0 || r->t->n_calls == 0;
}

static void log_char(const char *what, const RecChar *c)
{
	log_msg("    %s #%d %s: flags %08x health %d", what, c->index, char_name(c->index), c->flags, c->health);
}

/* Dwords of a character that differ from its recorded image (ignored ones left out) */
static u32 image_diffs(u32 index, int log)
{
	u32 *rec = g_images[index], n = 0;

	image_of(index, g_image_now);
	for (u32 k = 0; k < IMG_DWORDS; k++) {
		if (g_image_now[k] == rec[k] || g_ignore[k]) continue;
		if (log && n < 16) {
			u32 off = k * 4;
			const char *where = off < CHR_SIZE ? "character" : "active data";
			union { u32 u; float f; } a = { rec[k] }, b = { g_image_now[k] };
			if (off >= CHR_SIZE) off -= CHR_SIZE;
			if (a.f > -1e6f && a.f < 1e6f && b.f > -1e6f && b.f < 1e6f)
				log_msg("      %s +0x%04x: recorded %08x, now %08x (as floats x1000: %d, %d)",
				        where, off, a.u, b.u, (int)(a.f * 1000), (int)(b.f * 1000));
			else
				log_msg("      %s +0x%04x: recorded %08x, now %08x", where, off, a.u, b.u);
		}
		n++;
	}
	if (log && n > 16) log_msg("      ... and %d more dwords", n - 16);
	return n;
}

/* The RNG callers of this tick, from the first one that differs */
static void log_callers(const RecRead *r, const RecTick *t)
{
	u32 k = 0, nr = r->t->n_calls, nn = t->n_calls;
	while (k < nr && k < nn && r->calls[k] == g_calls[k]) k++;
	log_msg("  RNG calls since the last tick: recorded %d, now %d; same for the first %d. From there:", nr, nn, k);
	for (u32 i = k; i < k + 8 && (i < nr || i < nn); i++) {
		u32 a = i < nr ? r->calls[i] : 0, b = i < nn ? g_calls[i] : 0;
		log_msg("    %d: recorded %s%06x, now %s%06x", i,
		        a >> 31 ? "outside tick " : a >> 30 ? "local " : "", a & 0x3fffffff,
		        b >> 31 ? "outside tick " : b >> 30 ? "local " : "", b & 0x3fffffff);
	}
}

/* Compare a recorded tick with the game now: 0 identical, 1 only the RNGs/tick, 2 characters */
static int compare_state(const RecRead *r, const RecTick *t, const RecChar *now, int log)
{
	const RecTick *rt = r->t;
	const RecChar *rc = r->c;
	u32 n = t->n_chars, i = 0, j = 0, shown = 0;
	int chars_differ = rt->n_chars != n;
	int other_differ = rt->tick != t->tick || rt->seed != t->seed || rt->fpu_cw != t->fpu_cw ||
	                   rt->tick_local_seed != t->tick_local_seed || rt->world != t->world;

	if (log) {
		if (rt->tick != t->tick) log_msg("  game tick: recorded %d, now %d", rt->tick, t->tick);
		if (rt->fpu_cw != t->fpu_cw) log_msg("  FPU control word: recorded %04x, now %04x", rt->fpu_cw, t->fpu_cw);
		if (rt->seed != t->seed) log_msg("  RNG: recorded %08x, now %08x", rt->seed, t->seed);
		if (rt->tick_local_seed != t->tick_local_seed)
			log_msg("  tick local RNG: recorded %08x, now %08x", rt->tick_local_seed, t->tick_local_seed);
		if (rt->seed != t->seed || rt->tick_local_seed != t->tick_local_seed) log_callers(r, t);
		if (rt->world != t->world) log_msg("  collision world (quad flags, dead bodies): recorded %08x, now %08x", rt->world, t->world);
		if (chars_differ) log_msg("  characters: recorded %d, now %d", rt->n_chars, n);
	}
	while (i < rt->n_chars || j < n) {
		if (j >= n || (i < rt->n_chars && rc[i].index < now[j].index)) {
			chars_differ = 1;
			if (log && shown++ < 12) log_char("recorded only", &rc[i]);
			i++;
		} else if (i >= rt->n_chars || now[j].index < rc[i].index) {
			chars_differ = 1;
			if (log && shown++ < 12) log_char("now only", &now[j]);
			j++;
		} else {
			if (image_diffs(now[j].index, 0)) {
				chars_differ = 1;
				if (log && shown++ < 12) {
					log_msg("    #%d %s:", now[j].index, char_name(now[j].index));
					image_diffs(now[j].index, 1);
				}
			}
			i++, j++;
		}
	}
	return chars_differ ? 2 : other_differ ? 1 : 0;
}

static void replay_check_tick(void)
{
	static RecChar now[MAX_CHARS];
	RecTick t;
	RecRead r;
	int d;

	capture(&t, now);
	if (!read_tick(&r)) {
		log_msg("lockstep: frame %d ran more ticks than recorded", g_frames);
		g_ncalls = 0;
		return;
	}
	if ((d = compare_state(&r, &t, now, 0))) {
		if (!g_bad_ticks++) {
			g_first_bad_frame = g_frames;
			g_first_bad_tick = g_ticks;
		}
		if (d == 2 && !g_char_bad_ticks++) g_first_char_bad_tick = g_ticks;
		if (g_logged_diffs < DIFFS_LOGGED) {
			g_logged_diffs++;
			log_msg("lockstep: DESYNC at frame %d, tick %d (game tick %d)", g_frames, g_ticks, t.tick);
			compare_state(&r, &t, now, 1);
		}
	}
	g_ncalls = 0;
}

/* Dwords that differ before any tick aren't game state, such as pointers into memory
 * allocated elsewhere: leave them out of every comparison. */
static void replay_check_start(const RecRead *r, const RecTick *t, const RecChar *now)
{
	u32 n = 0;

	memset(g_ignore, 0, sizeof g_ignore);
	g_ignore[CHR_SPEECH_SOUND / 4] = 1;   /* a sound system handle */
	for (u32 i = 0; i < t->n_chars; i++) {
		image_of(now[i].index, g_image_now);
		for (u32 k = 0; k < IMG_DWORDS; k++)
			if (g_image_now[k] != g_images[now[i].index][k] && !g_ignore[k]) {
				g_ignore[k] = 1;
				if (n++ < 20)
					log_msg("lockstep: ignoring %s +0x%04x (differs at level start)",
					        k * 4 < CHR_SIZE ? "character" : "active data", k * 4 < CHR_SIZE ? k * 4 : k * 4 - CHR_SIZE);
			}
	}
	if (!compare_state(r, t, now, 0)) {
		log_msg("lockstep: level start state matches the recording (%d dwords ignored)", n);
	} else {
		log_msg("lockstep: level start state DIFFERS from the recording (before any tick, so not caused by the replay):");
		compare_state(r, t, now, 1);
	}
}

/* ---- Sessions --------------------------------------------------------------------------- */

static void session_end(const char *why)
{
	if (g_session != SESSION_RUN) return;
	g_session = SESSION_DONE;
	if (g_mode == MODE_RECORD) {
		out_flush();
		CloseHandle(g_out);
		g_out = INVALID_HANDLE_VALUE;
		col_log_end();
		log_msg("lockstep: recorded level %d, %d frames, %d ticks (%d s) to %s (%s)",
		        g_level, g_frames, g_ticks, g_ticks / 60, g_path, why);
	} else if (!g_bad_ticks) {
		log_msg("lockstep: replay of level %d MATCHED: %d frames, %d ticks (%d s), every tick identical (%s)",
		        g_level, g_frames, g_ticks, g_ticks / 60, why);
	} else {
		log_msg("lockstep: replay of level %d DESYNCED: %d of %d ticks differ, first at frame %d tick %d (%s)",
		        g_level, g_bad_ticks, g_ticks, g_first_bad_frame, g_first_bad_tick, why);
		if (g_char_bad_ticks)
			log_msg("lockstep: characters differ in %d ticks, first at tick %d", g_char_bad_ticks, g_first_char_bad_tick);
		else
			log_msg("lockstep: characters never differed, only the RNGs");
	}
	if (g_data) VirtualFree(g_data, 0, 0x8000 /* MEM_RELEASE */);
	g_data = 0;
}

static void session_begin(u32 level)
{
	u8 *gs = ONgGameState;
	RecHeader h = { REC_MAGIC, REC_VERSION, level, GS_TICK(gs), UUgRandomSeed, fpu_control_word(), g_tick_local_seed,
	                players_spawn_seed() };

	g_level = level;
	g_frames = g_ticks = 0;
	g_session = SESSION_DONE;   /* until it has started */
	if (!alloc_images()) {
		log_msg("lockstep: out of memory");
		return;
	}
	g_ncalls = 0;
	g_fpu_cw = h.fpu_cw;
	if (g_mode == MODE_RECORD) {
		g_out = CreateFileA(g_path, 0x40000000, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
		if (g_out == INVALID_HANDLE_VALUE) {
			log_msg("lockstep: can't create %s", g_path);
			return;
		}
		out_write(&h, sizeof h);
		col_log_begin();
		record_tick();
		log_msg("lockstep: recording level %d from tick %d, RNG %08x, FPU %04x", level, h.start_tick, h.seed, h.fpu_cw);
	} else {
		static RecChar now[MAX_CHARS];
		RecTick t;
		RecRead r;
		if (!load_replay()) return;
		RecHeader *rh = (RecHeader *)g_data;
		if (rh->level != level) {
			log_msg("lockstep: replay is of level %d, this is level %d; not replaying", rh->level, level);
			return;
		}
		if (rh->fpu_cw != h.fpu_cw)
			log_msg("lockstep: FPU control word %04x, recorded with %04x (floats may round differently)", h.fpu_cw, rh->fpu_cw);
		if (rh->start_tick != h.start_tick)
			log_msg("lockstep: level starts at tick %d, recorded at %d", h.start_tick, rh->start_tick);
		UUgRandomSeed = rh->seed;
		g_tick_local_seed = rh->tick_local_seed;
		log_msg("lockstep: replaying %s on level %d, RNG %08x", g_path, level, rh->seed);
		capture(&t, now);
		if (!read_tick(&r)) {
			log_msg("lockstep: replay file is empty");
			return;
		}
		replay_check_start(&r, &t, now);
		g_ncalls = 0;
	}
	g_session = SESSION_RUN;
}

/* ---- Physics contexts in network games -------------------------------------------------- *
 * 2026-11-21, test build a8e213c (crash report 2-crash-231222-9): a joiner crashed in a tick at
 * 0x441ceb, in Oni's sphere-against-environment collision (0x441cb0) called by a character's physics
 * callback (0x4ebd70: the findEnvCollisions that ONrCharacter_EnablePhysics stores at 0x4dc425) for a
 * physics context in use, with the character's callbacks, but no sphere tree (+0 = 0). Oni never
 * makes that state: PHrPhysicsContext_Add (0x43adf0) clears a context and EnablePhysics sets its tree
 * right after; PHrPhysicsContext_Remove (0x43aef0) fills it with 0xff and clears In Use. A context's
 * 0x150 bytes can lie across two pages, and a rollback that puts one of them back without the other
 * makes it; that PC's drawing had been waking AIs between ticks ("AIs in network games"). Not shown.
 *
 * So in network games, at the start of every tick run (first runs and re-runs), every character's
 * physics context is checked against its character both ways, and every character's active slot
 * against the end of the tick just before (only when this tick follows it: not after a rollback):
 * a change there was made outside the game's ticks. Reads only. The first PHYS_LOGGED of each
 * kind in a level go to the log with the character's last change; counts when the next network
 * level loads and at exit. */
#define PH_FLAGS        0x128     /* u32, PHcFlags_Physics_InUse 2 (0x43ae15) */
#define PH_INUSE        2
#define PH_CALLBACKS    0x148     /* the PHtPhysicsCallbacks (character: ONcCharacterCallbacks) */
#define PH_OWNER        0x14c     /* callbackData: the character */
#define AC_PHYSICS      0x4       /* the active character's context (0x4dc383) */
#define AC_TREE         0x8       /* its sphere tree, the context's +0 (0x4dc3a0) */
#define GS_ACTIVE_COUNT 0x157068  /* u16: active slots in use (0x4dc4b4) */
#define GS_CHAR_COUNT   0xb6260   /* u16: characters made this level, in use or not (numCharacters) */
#define PHYS_LOGGED     8

enum { PC_NONE, PC_WOKE_TICK, PC_SLEPT_TICK, PC_WOKE_OUT, PC_SLEPT_OUT, PC_MOVED_OUT };
static const char *const g_pc_how[] = { "none seen", "woken in tick", "put to sleep in tick", "woken between ticks",
                                        "put to sleep between ticks", "given another active slot between ticks" };
static u16 g_pc_start[MAX_CHARS], g_pc_end[MAX_CHARS];   /* active words at the start and end of the last tick run */
static struct { u32 tick; u8 how; } g_pc_last[MAX_CHARS];
static u32 g_pc_tick;          /* the tick running (GS_TICK at its start) */
static u32 g_pc_end_tick;      /* the tick the last tick run was (its end is in g_pc_end) */
static int g_pc_have_end;
static u32 g_pc_done;          /* this level: the highest tick ended + 1; a tick below it is a re-run */
static u32 g_pc_out[3], g_pc_bad, g_pc_bad_ticks, g_pc_out_logged, g_pc_bad_logged;

/* The character slots to look at: up to the level's character count */
static u32 pc_slots(void)
{
	u32 n = *(u16 *)(ONgGameState + char_limit_gs_offset(GS_CHAR_COUNT)), slots = ONgCharacterSlots;
	if (n > slots) n = slots;
	return n > MAX_CHARS ? MAX_CHARS : n;
}

static u16 pc_active_word(u32 i)
{
	u8 *c = character(i);
	return (*(u32 *)(c + 4) & CHR_INUSE) ? CHR_ACTIVE_INDEX(c) : 0;
}

static u8 *pc_active_data(u16 a)
{
	u8 *gs = ONgGameState;
	u32 n = *(u16 *)(gs + char_limit_gs_offset(GS_ACTIVE_COUNT));
	if (!a || (a & 0xff) >= n || (a & 0xff) >= MAX_CHARS) return 0;
	return gs + char_limit_gs_offset(GS_ACTIVE_STOCK) + (a & 0xff) * ACTIVE_SIZE;
}

static void pc_bad(int *bad, u32 tick, u32 ctx_i, const u8 *ctx, const char *what, int chr)
{
	if (!*bad) g_pc_bad_ticks++;
	*bad = 1;
	g_pc_bad++;
	if (g_pc_bad_logged >= PHYS_LOGGED) return;
	if (++g_pc_bad_logged == PHYS_LOGGED) log_msg("physics check: the last bad context logged this level (counts when it ends)");
	char split[48] = "";
	u32 a0 = (u32)ctx >> 12, a1 = ((u32)ctx + PH_CONTEXT_SIZE - 1) >> 12;
	if (ctx && a0 != a1) fmt(split, ", its bytes cross a page at +0x%x", 0x1000 - ((u32)ctx & 0xfff));
	if (chr >= 0)
		log_msg("physics check: tick %u (%s): context %u at %08x (tree %08x, flags %08x%s): %s; character %d \"%.32s\", active %04x, "
		        "last change %s at tick %u", tick, tick < g_pc_done ? "a re-run" : "first run", ctx_i, (u32)ctx,
		        ctx ? *(u32 *)ctx : 0, ctx ? *(u32 *)(ctx + PH_FLAGS) : 0, split, what, chr, char_name((u32)chr),
		        CHR_ACTIVE_INDEX(character((u32)chr)), g_pc_how[g_pc_last[chr].how], g_pc_last[chr].tick);
	else
		log_msg("physics check: tick %u (%s): context %u at %08x (tree %08x, flags %08x, owner %08x%s): %s", tick,
		        tick < g_pc_done ? "a re-run" : "first run", ctx_i, (u32)ctx, *(u32 *)ctx, *(u32 *)(ctx + PH_FLAGS),
		        *(u32 *)(ctx + PH_OWNER), split, what);
}

/* tick_body, before the tick */
static void phys_check_begin(void)
{
	u8 *gs = ONgGameState, *arr = PHgContexts;
	if (!gs || !net_active()) return;
	u32 tick = g_pc_tick = GS_TICK(gs), slots = pc_slots();
	int follows = g_pc_have_end && tick == g_pc_end_tick + 1, bad = 0;
	for (u32 i = 0; i < slots; i++) {
		u16 a = pc_active_word(i);
		g_pc_start[i] = a;
		if (!follows || a == g_pc_end[i]) continue;
		int how = !g_pc_end[i] ? PC_WOKE_OUT : !a ? PC_SLEPT_OUT : PC_MOVED_OUT;
		g_pc_out[how - PC_WOKE_OUT]++;
		g_pc_last[i].tick = tick;
		g_pc_last[i].how = (u8)how;
		if (g_pc_out_logged < PHYS_LOGGED) {
			if (++g_pc_out_logged == PHYS_LOGGED) log_msg("physics check: the last change between ticks logged this level (counts when it ends)");
			log_msg("physics check: character %u \"%.32s\" %s %u and %u (active %04x, was %04x)", i, char_name(i), g_pc_how[how],
			        g_pc_end_tick, tick, a, g_pc_end[i]);
		}
	}
	if (!arr) return;
	u32 n = *(u32 *)arr, max = *(u32 *)(arr + 4);
	u8 *first = arr + 8, *chars = GS_CHARACTERS(gs);
	if (n > max) n = max;
	for (u32 k = 0; k < n; k++) {   /* every character context in use: its character's own, with its tree */
		u8 *ctx = first + k * PH_CONTEXT_SIZE, *chr = *(u8 **)(ctx + PH_OWNER);
		if (!(*(u32 *)(ctx + PH_FLAGS) & PH_INUSE) || *(u32 *)(ctx + PH_CALLBACKS) != ONcCharacterCallbacks) continue;
		if (chr < chars || chr >= chars + slots * CHR_SIZE || (u32)(chr - chars) % CHR_SIZE) {
			pc_bad(&bad, tick, k, ctx, "a character's context whose owner isn't a character", -1);
			continue;
		}
		int ci = (int)((u32)(chr - chars) / CHR_SIZE);
		u8 *ac = pc_active_data(pc_active_word((u32)ci));
		if (!*(u32 *)ctx) pc_bad(&bad, tick, k, ctx, "in use with no sphere tree", ci);
		else if (!ac) pc_bad(&bad, tick, k, ctx, "its character isn't active", ci);
		else if (*(u8 **)(ac + AC_PHYSICS) != ctx) pc_bad(&bad, tick, k, ctx, "its character's physics is another context", ci);
		else if (*(u8 **)ctx != ac + AC_TREE) pc_bad(&bad, tick, k, ctx, "its sphere tree isn't its character's", ci);
	}
	for (u32 i = 0; i < slots; i++) {   /* every active character's context: in use, and its own */
		u8 *ac = pc_active_data(g_pc_start[i]), *ctx = ac ? *(u8 **)(ac + AC_PHYSICS) : 0;
		if (!ctx) continue;
		u32 off = (u32)(ctx - first);
		if (ctx < first || off % PH_CONTEXT_SIZE || off / PH_CONTEXT_SIZE >= max)
			pc_bad(&bad, tick, 0xffffffffu, 0, "its character's context isn't one of Oni's", (int)i);
		else if (!(*(u32 *)(ctx + PH_FLAGS) & PH_INUSE) || *(u32 *)(ctx + PH_CALLBACKS) != ONcCharacterCallbacks ||
		         *(u8 **)(ctx + PH_OWNER) != character(i))
			pc_bad(&bad, tick, off / PH_CONTEXT_SIZE, ctx, "its character's context is free or another's", (int)i);
	}
}

/* tick_body, after the tick */
static void phys_check_end(void)
{
	u8 *gs = ONgGameState;
	if (!gs || !net_active()) return;
	u32 tick = g_pc_tick, slots = pc_slots();
	for (u32 i = 0; i < slots; i++) {
		u16 a = pc_active_word(i);
		if (a != g_pc_start[i] && (!a || !g_pc_start[i])) {
			g_pc_last[i].tick = tick;
			g_pc_last[i].how = a ? PC_WOKE_TICK : PC_SLEPT_TICK;
		}
		g_pc_end[i] = a;
	}
	g_pc_end_tick = tick;
	g_pc_have_end = 1;
	if (tick >= g_pc_done) g_pc_done = tick + 1;
}

/* The level's counts (at the next level's load and at exit), then a fresh start */
static void phys_check_level(void)
{
	if (g_pc_done)
		log_msg("physics check: the last network level, to tick %u: %u character(s) woken, %u put to sleep, %u given another slot "
		        "between ticks; %u bad context(s) in %u tick run(s)", g_pc_done - 1, g_pc_out[0], g_pc_out[1], g_pc_out[2], g_pc_bad,
		        g_pc_bad_ticks);
	memset(g_pc_out, 0, sizeof g_pc_out);
	memset(g_pc_last, 0, sizeof g_pc_last);
	memset(g_pc_start, 0, sizeof g_pc_start);
	memset(g_pc_end, 0, sizeof g_pc_end);
	g_pc_have_end = 0;
	g_pc_done = g_pc_bad = g_pc_bad_ticks = g_pc_out_logged = g_pc_bad_logged = 0;
}

/* ---- Hooks ------------------------------------------------------------------------------ */

/* One tick of the game, with its input record (rollback.c may run it twice) */
static void tick_body(void *action)
{
	/* Konoko's aim (net.c "Aim held back while unarmed"): here, after the tick's snapshot (rollback_test_tick) */
	memset(&g_draws, 0, sizeof g_draws);   /* ("Who drew": a re-run of the tick counts from 0 again) */
	phys_check_begin();            /* (before anything of the tick: "Physics contexts in network games") */
	if (action && ONgGameState) net_aim_tick(0, *(u8 **)(ONgGameState + 0xac), action);
	visited_wipe();                /* the same empty visited marks on every PC (see visited_wipe) */
	players_tick_record(action);   /* Konoko's F2 choice */
	g_tick_tid = GetCurrentThreadId();
	g_tick_sounds = 0;
	g_tick_sound_seed = tick_sound_seed();
	played_tick_begin(GS_TICK(ONgGameState));
	ONrGameState_Tick(action);
	mutators_tick();   /* bombs going off: the scorch, the body (mutators.c) */
	corpses_tick();    /* ("Corpses in multiplayer games") */
	mods_tick();
	if (g_frame_particles) P3rUpdate(GS_TICK(ONgGameState) + 1, 0);   /* as the tick's own (0x4fa9bd) */
	phys_check_end();
}

static void ONI_FC tick_hook(void *action)
{
	rollback_tick_begin();
	g_fpu_cw = fpu_control_word();
	if (g_fpu_watch && g_fpu_cw != g_fpu_watch && !g_fpu_told) {
		g_fpu_told = 1;
		log_msg("net: the x87 control word is %04x at tick %u, %04x at the session's start: this PC's floats may now "
		        "round differently from the other PCs'", g_fpu_cw, GS_TICK(ONgGameState), g_fpu_watch);
	}
	if (g_mxcsr_watch && !g_mxcsr_told && ((mxcsr() & MXCSR_CONTROL) | 0x80000000u) != g_mxcsr_watch) {
		g_mxcsr_told = 1;
		log_msg("net: SSE's control register (MXCSR) is %08x at tick %u, %08x at the session's start: SSE code (Daodan's, a "
		        "driver's) may now round differently from the other PCs'", mxcsr(), GS_TICK(ONgGameState), g_mxcsr_watch & 0xffff);
	}
	g_in_tick = 1;
	if (!rollback_test_tick(action, tick_body)) tick_body(action);
	rollback_tick_end();
	g_in_tick = 0;
	net_tick_done();
	if (g_session != SESSION_RUN) return;
	if (g_mode == MODE_RECORD) record_tick();
	else replay_check_tick();
	g_ticks++;
	g_tick_in_frame++;
}

int lockstep_recording(void) { return g_mode != MODE_OFF; }

static u32 ONI_FC update_hook(u32 count, void *actions, u32 *ticks_run)
{
	u8 *gs = ONgGameState;
	u32 level = ONrLevel_GetCurrent(), err, ran = 0;

	const u32 *p2;

	rollback_frame();
	sysinfo_frame();   /* the machine and setup dump when due (sysinfo.c) */
	bug_frame();       /* a /bug report waiting for its screenshot (bug.c) */
	char_menu_tag(count, actions);   /* this PC's F2 choice, in every record (a replay uses its own) */
	if (photo_update(count, actions, ticks_run, &err)) return err;   /* single player only */
	ai_rules(net_active());   /* "AIs in network games" */
	if (net_active()) {
		lockstep_jello_clear();   /* ("The camera's see-through marks in network games") */
		return net_update(count, actions, ticks_run);
	}
	if (g_mode != MODE_OFF) {
		if (g_session == SESSION_RUN && (level != g_level || GS_TICK(gs) < g_last_tick))
			session_end(level != g_level ? "level left" : "level restarted");
		if (g_session == SESSION_WAIT && level) session_begin(level);
	}
	if (g_mode == MODE_OFF || g_session != SESSION_RUN) {
		players_begin_frame();   /* player 2's gamepad */
		return ONrGameState_Update(count, actions, ticks_run);
	}

	count &= 0xffff;
	if (count > MAX_ACTIONS) count = MAX_ACTIONS;
	if (g_mode == MODE_RECORD) {
		/* before the update, which edits the records */
		p2 = players_begin_frame();
		RecFrame f = { (u16)count, p2 ? FRAME_P2 : 0 };
		out_write(&f, sizeof f);
		if (count) out_write(actions, count * ACTION_SIZE);
		if (p2) out_write(p2, ACTION_SIZE);
	} else {
		RecFrame *f = take(sizeof *f);
		void *a = f ? take(f->n_actions * ACTION_SIZE) : 0;
		p2 = f && (f->flags & FRAME_P2) ? take(ACTION_SIZE) : 0;
		int n = (f && (a || !f->n_actions) && (p2 || !(f->flags & FRAME_P2))) ? count_ticks() : -1;
		if (n < 0) {
			session_end("end of recording");
			players_begin_frame();
			return ONrGameState_Update(count, actions, ticks_run);
		}
		players_replay_frame(p2);   /* the recorded gamepad, not the live one */
		count = f->n_actions;
		memcpy(g_replay_actions, a, count * ACTION_SIZE);
		actions = g_replay_actions;
		g_rec_ticks = n;
		/* run the recorded number of ticks, whatever the clock says */
		GS_SERVER_TIME(gs) = GS_TICK(gs) + g_rec_ticks;
		GS_SYNC_BEHIND(gs) = 0;
	}

	g_tick_in_frame = 0;
	err = ONrGameState_Update(count, actions, &ran);
	if (ticks_run) *ticks_run = ran;
	g_last_tick = GS_TICK(gs);

	if (g_session == SESSION_RUN && g_mode == MODE_RECORD) {
		out_u32(TAG_END);
	} else if (g_session == SESSION_RUN) {
		if (g_tick_in_frame != g_rec_ticks && g_logged_diffs < DIFFS_LOGGED) {
			g_logged_diffs++;
			log_msg("lockstep: DESYNC at frame %d: ran %d ticks, recorded %d", g_frames, g_tick_in_frame, g_rec_ticks);
			if (!g_bad_ticks++) {
				g_first_bad_frame = g_frames;
				g_first_bad_tick = g_ticks;
			}
		}
		/* ticks recorded but not run: apply them, so the images stay in step */
		RecRead r;
		while (peek_tag(g_pos) == TAG_TICK && read_tick(&r)) {}
		take(4);   /* TAG_END */
	}
	g_frames++;
	return err;
}

/* ---- Oni's frame state in frames with no tick -------------------------------------------- *
 * Every frame Oni's main loop sets five draw states and commits them before the frame's clear
 * (0x4d4783..0x4d47e5: 0x41e170 sets 3 and 4, depth test and write, 0xc and 0xd from 0x55600d and
 * 0x55600c, 0x12 from 0x5ed304; 0x41e340 commits; then 0x41ab00, the clear at 0x405882 with
 * colour and depth). A set only marks its state dirty when the stored value changes (the dirty
 * bits at 0x6b8cb4), and the draw engine's update applies only dirty states (depth only with
 * 0x18, the clear's enable with bit 0xc). 2D drawing at a frame's end (HUD, menus, text) turns
 * GL's depth writes off and leaves the stored values back at "on", so the main loop's set changes
 * nothing and the commit leaves GL as it was: depth writes off, and glClear doesn't clear depth
 * while they're off. That frame drew over the previous frame's depth: wherever the camera had
 * moved, surfaces failed the depth test and the clear colour (black) showed in jagged patches,
 * floors went black, walls and parts of characters came and went. In a frame that ran a tick
 * something marks those states dirty on the way, so stock Oni, where every frame runs a tick,
 * never showed it. A network game has frames with no tick (a joiner waiting for late inputs):
 * the Windows laptop with a 300 ms ping (2026-11-15) had them in bursts after the pause menu
 * closed, 180 of 2400 frame clears with depth writes off, every one in a frame with no tick
 * (a temporary wrapper on Oni's glClear and a log of gl_depth_mode_set 0x40ce20's callers).
 * So the main loop's commit always applies its five states: they're marked dirty first. */
#define ONcMainLoop_StateCommitCall  0x4d47e5   /* call M3rGeom_State_Commit */
#define M3rGeom_State_Commit_FN      0x41e340
#define ONgGeomStateDirty            0x6b8cb4
#define MAIN_LOOP_STATES             ((1u << 3) | (1u << 4) | (1u << 0xc) | (1u << 0xd) | (1u << 0x12))

__attribute__((naked, used)) static void main_loop_state_commit(void)
{
	__asm__ volatile(
		"orl %0, 0x6b8cb4\n\t"
		"pushl %1\n\t"   /* on to M3rGeom_State_Commit, which returns to the main loop */
		"ret\n" :: "i"(MAIN_LOOP_STATES), "i"(M3rGeom_State_Commit_FN));
}

static void frame_state_install(void)
{
	if (patch_call(ONcMainLoop_StateCommitCall, M3rGeom_State_Commit_FN, (u32)main_loop_state_commit))
		log_msg("frame state: the main loop's draw states reach GL every frame (no depth left from the last frame without a tick)");
	else
		log_msg("frame state: the main loop's state commit at 0x%x changed, skipped", ONcMainLoop_StateCommitCall);
}

void lockstep_install(void)
{
	u8 *u = (u8 *)ONcGameState_UpdateCall, *t = (u8 *)ONcGameState_TickCall;
	int tick_ok = t[0] == 0xe8 && ONcGameState_TickCall + 5 + *(u32 *)(t + 1) == (u32)ONrGameState_Tick;
	int update_ok = u[0] == 0xe8 && ONcGameState_UpdateCall + 5 + *(u32 *)(u + 1) == (u32)ONrGameState_Update;

	sound_rng_install();
	sound_seeds_install();
	speech_install();
	channel_unlock_install();
	visited_install();
	two_sided_install();
	jello_install();
	frame_state_install();
	col_install();
	glass_install();
	corpse_install();
	corpses_install();
	stun_animation_install();
	astar_install();
	/* the tick hook tells the local RNG when a tick is running, so it's always in */
	if (tick_ok) {
		patch_call(ONcGameState_TickCall, (u32)ONrGameState_Tick, (u32)tick_hook);
		local_rng_install();
		decor_install();
		frame_particles_install();
	} else {
		log_msg("local RNG: game tick call changed, skipped");
	}

	/* the update hook makes player 2's record every frame, so it's always in too */
	if (update_ok) patch_call(ONcGameState_UpdateCall, (u32)ONrGameState_Update, (u32)update_hook);
	else log_msg("lockstep: game update call changed, no player 2 and no record/replay");

	if (net_active()) {
		if (!tick_ok || !update_ok) log_msg("net: game loop changed, the game can't run networked");
		return;   /* no record/replay in a networked game */
	}
	if (GetEnvironmentVariableA("ARKLITE_RECORD", g_path, sizeof g_path)) g_mode = MODE_RECORD;
	else if (GetEnvironmentVariableA("ARKLITE_REPLAY", g_path, sizeof g_path)) g_mode = MODE_REPLAY;
	if (g_mode == MODE_OFF) return;
	if (!tick_ok || !update_ok) {
		log_msg("lockstep: game loop changed, %s disabled", g_mode == MODE_RECORD ? "recording" : "replay");
		g_mode = MODE_OFF;
		return;
	}
	if (!rng_trace_install()) log_msg("lockstep: UUrRandom changed, RNG callers not traced");
	g_trace = 1;
	log_msg("lockstep: %s %s; starts with the next level", g_mode == MODE_RECORD ? "recording to" : "replaying", g_path);
}

/* ---- Network recording (net.c) ------------------------------------------------------- *
 * Each PC records the networked game in the same format, so tools/akr_diff.py can compare the
 * two tick by tick. Frames carry FRAME_P2N: player 2's record for each of the frame's ticks.
 * Started right before the first tick, once the seeds are in place. */

int lockstep_net_record_begin(u32 level, const char *path)
{
	if (g_session == SESSION_RUN) return 1;
	if (!g_trace) {
		if (!rng_trace_install()) log_msg("lockstep: UUrRandom changed, RNG callers not traced");
		g_trace = 1;
	}
	str_cpy(g_path, sizeof g_path, path);
	g_mode = MODE_RECORD;
	session_begin(level);
	return g_session == SESSION_RUN;
}

void lockstep_net_record_frame(u32 n, const u32 (*p1)[12], const u32 (*p2)[12])
{
	RecFrame f = { (u16)n, FRAME_P2N };
	if (g_session != SESSION_RUN || g_mode != MODE_RECORD) return;
	out_write(&f, sizeof f);
	out_write(p1, n * ACTION_SIZE);
	out_write(p2, n * ACTION_SIZE);
	g_tick_in_frame = 0;
}

void lockstep_net_record_frame_end(void)
{
	if (g_session != SESSION_RUN || g_mode != MODE_RECORD) return;
	out_u32(TAG_END);
	g_frames++;
}

void lockstep_net_record_end(const char *why)
{
	if (g_mode == MODE_RECORD) session_end(why);
}

void lockstep_get_seeds(u32 *game, u32 *tick_local)
{
	*game = UUgRandomSeed;
	*tick_local = g_tick_local_seed;
}

void lockstep_get_draws(TickDraws *out) { *out = g_draws; }

const char *lockstep_particle_class_name(u32 index)
{
	return index < P3gClassCount && index < P3cMaxClasses ? (const char *)(P3cClasses + index * P3cClassSize) : 0;
}

/* The level loads before the replay starts (session_begin, its first update), and its spawns
 * are picked then: from the recording's header (reserved: the spawn seed; 0 in recordings made
 * before it, the pick they were made with) */
int lockstep_replay_spawn_seed(u32 *seed)
{
	RecHeader h;
	u32 got = 0;
	HANDLE f;

	if (g_mode != MODE_REPLAY || g_session != SESSION_WAIT) return 0;
	f = CreateFileA(g_path, 0x80000000 /* GENERIC_READ */, 1, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) return 0;
	ReadFile(f, &h, sizeof h, &got, 0);
	CloseHandle(f);
	if (got != sizeof h || h.magic != REC_MAGIC || h.version != REC_VERSION) return 0;
	*seed = h.reserved;
	return 1;
}

void lockstep_set_seeds(u32 game, u32 tick_local)
{
	UUgRandomSeed = game;
	g_tick_local_seed = tick_local;
}

void lockstep_exit(void)
{
	phys_check_level();
	session_end("game closed");
}
