/* 255 characters, all of them active at once.
 *
 * Oni keeps 128 character slots, but only 64 "active" ones (full animation, physics and AI).
 * When the active table is full, activation (0x4db830) fails and the character stays inactive,
 * but AI2rUpdateAI (0x489d40) still runs its state machine: an AI that goes into combat
 * (state 5, 0x48f3e0) reads its active data through a null pointer and the game crashes
 * (0x48f761). The 32-entry shadow pool has the same problem: its allocator (0x4fdc50) returns
 * 0xffff when full and the caller (0x4e2373) writes far out of bounds.
 *
 * All of these live in the game state, one block allocated at startup (size at 0x4fc41d):
 *   +0x1260    characters[128], 0x16a0 each
 *   +0xb6260   tail: character count, active[64] (0x2838 each), active count, shadows[32]
 *              (0x804 each), three character pointer lists[128] with their counts, other fields
 * We allocate a bigger block, let the character table grow in place to 255, and move every
 * tail field to its spot in a new tail after it, with 255 active slots, 255 shadows and
 * 255-entry lists. tools/gen_char_limit.py finds the 344 instructions that address the tail
 * (and the 2 in Daodan) and writes char_limit_sites.h.
 *
 * 255, not 256: a handle is 0x8000 | salt << 8 | index with a 7-bit salt, so index 0xff with
 * salt 0x7f would be 0xffff, the "no character" handle. With 255 characters the active table
 * and the shadow pool can never be full while a character still needs a slot.
 *
 * Every site is checked before anything is written. If one doesn't match (another mod got
 * there first), nothing is patched and the stock limits stay. */
#include "arklite.h"
#include "char_limit_sites.h"

void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

#define STR_(x) #x
#define STR(x)  STR_(x)

/* ---- Fixed-size sites ------------------------------------------------------------------- */

/* mov ecx, imm32: sizes and rep stos counts */
#define ONcGameState_AllocSize     0x4fc41d   /* game state allocation, bytes */
#define ONcGameState_Clear         0x4f5386   /* whole game state clear, dwords */
#define ONcLevelReset_CharClear    0x4d883d   /* character table clear, dwords */
#define ONcLevelReset_ActiveClear  0x4d886b   /* active table clear, dwords */
/* cmp dx, 0x80 (imm16) in ONrGameState_NewCharacter's free-slot search */
#define ONcNewCharacter_Bound1     0x4dac95
#define ONcNewCharacter_Bound2     0x4dacb1
/* cmp dx, 0x40 / cmp eax, 0x20 + jcc in the active and shadow free-slot searches: the
 * immediates are sign-extended bytes, so these become jumps to the stubs below. */
#define ONcActivate_Next           0x4db86b   /* cmp dx,0x40; jb 0x4db84e */
#define ONcActivate_Found          0x4db87e   /* cmp dx,0x40; jae 0x4db871 */
#define ONcShadow_Next             0x4fdc6c   /* cmp eax,0x20; jb 0x4fdc5f */
#define ONcShadow_Found            0x4fdc77   /* cmp eax,0x20; jb 0x4fdc82 */

__attribute__((naked)) static void activate_next(void)
{
	__asm__ volatile(
		"cmpw $" STR(CL_LIMIT) ", %dx\n\t"
		"jb 1f\n\t"
		"pushl $0x4db871\n\t"   /* table full: return 1 */
		"ret\n"
		"1:\n\t"
		"pushl $0x4db84e\n\t"   /* next slot */
		"ret\n");
}

__attribute__((naked)) static void activate_found(void)
{
	__asm__ volatile(
		"cmpw $" STR(CL_LIMIT) ", %dx\n\t"
		"jb 1f\n\t"
		"pushl $0x4db871\n\t"
		"ret\n"
		"1:\n\t"
		"pushl $0x4db884\n\t"   /* use slot dx */
		"ret\n");
}

__attribute__((naked)) static void shadow_next(void)
{
	__asm__ volatile(
		"cmpl $" STR(CL_LIMIT) ", %eax\n\t"
		"jb 1f\n\t"
		"pushl $0x4fdc71\n\t"   /* pool full: return 0xffff */
		"ret\n"
		"1:\n\t"
		"pushl $0x4fdc5f\n\t"   /* next slot */
		"ret\n");
}

__attribute__((naked)) static void shadow_found(void)
{
	__asm__ volatile(
		"cmpl $" STR(CL_LIMIT) ", %eax\n\t"
		"jb 1f\n\t"
		"pushl $0x4fdc7c\n\t"
		"ret\n"
		"1:\n\t"
		"pushl $0x4fdc82\n\t"   /* use slot eax */
		"ret\n");
}

typedef struct {
	u32 addr;
	u8  n;
	u8  expected[6];
	u8  value[6];
} Edit;

static void imm32(u8 *b, u32 v) { b[0] = v; b[1] = v >> 8; b[2] = v >> 16; b[3] = v >> 24; }

static Edit mov_ecx(u32 addr, u32 old, u32 value)
{
	Edit e = { addr, 5, { 0xb9 }, { 0xb9 } };
	imm32(e.expected + 1, old);
	imm32(e.value + 1, value);
	return e;
}

static Edit cmp_dx_imm16(u32 addr, u16 old, u16 value)
{
	Edit e = { addr, 5, { 0x66, 0x81, 0xfa, old, old >> 8 }, { 0x66, 0x81, 0xfa, value, value >> 8 } };
	return e;
}

/* Replace n bytes with jmp target (+ nops) */
static Edit jump(u32 addr, const u8 *old, u8 n, void (*target)(void))
{
	Edit e = { addr, n };
	for (u8 i = 0; i < n; i++) { e.expected[i] = old[i]; e.value[i] = 0x90; }
	e.value[0] = 0xe9;
	imm32(e.value + 1, (u32)target - (addr + 5));
	return e;
}

/* ---- Tail relocation ------------------------------------------------------------------- */

static u32 relocate(u32 offset)
{
	for (unsigned i = 0; i < sizeof cl_segments / sizeof cl_segments[0]; i++)
		if (offset >= cl_segments[i][0] && offset < cl_segments[i][1])
			return cl_segments[i][2] + (offset - cl_segments[i][0]);
	return offset;
}

static int g_installed;

u32 char_limit_gs_offset(u32 offset)
{
	return g_installed ? relocate(offset) : offset;
}

static int sites_match(u32 base, const struct cl_site *s, unsigned n, const char *what)
{
	for (unsigned i = 0; i < n; i++)
		if (*(u32 *)(base + s[i].addr + s[i].off) != s[i].old) {
			log_msg("character limits: %s site 0x%x changed (%08x), skipped", what,
			        base + s[i].addr, *(u32 *)(base + s[i].addr + s[i].off));
			return 0;
		}
	return 1;
}

static void sites_patch(u32 base, const struct cl_site *s, unsigned n)
{
	for (unsigned i = 0; i < n; i++) {
		u32 v = relocate(s[i].old);
		patch_write(base + s[i].addr + s[i].off, &v, 4);
	}
}

/* ---- Shadows that no character holds ------------------------------------------------------ *
 * The body draw (ONiCharacter_Display_Body 0x4e1d70) takes a shadow slot for an active character
 * whose +0x27fc is 0xffff (0x4e2368: allocator 0x4fdc50, then it writes the slot's owner words and
 * points +0x27e8 at the slot's data), and only deactivation (0x4dc6fa, in a tick) gives it back
 * (0x4fdca0). The allocator answers 0xffff when the pool is full and the draw writes there all the
 * same: gs + pool + 0xffff * 0x804. A v0.6.0 joiner crashed so (FAULT at 0x4e23a2, write
 * 0x135933f6, 2026-11-20), 1500 ticks after joining a 5-player match in progress: with
 * char_limit.c's 255 shadows, eax was exactly the pool's relocated base + 0xffff * 0x804, so all 255
 * were taken while 6 characters were alive. Its slots had leaked (the same player crashed again 30 s
 * after joining the next match): the slot is taken in drawing, between ticks, and a game rewind can
 * put the character's +0x27fc back to 0xffff while the pool keeps the slot. Now a full pool is
 * swept first: every slot no in-use active character points at is given back, and the allocation
 * is tried again. If that still finds none, that character gets no shadow this frame (+0x27e8 0,
 * which the draw tests at 0x4e241b) instead of the write out of bounds. Drawing only: shadows
 * never reach the game state's hash. */
#define ONrShadow_New          0x4fdc50   /* the allocator: AX the slot, 0xffff when full */
#define ONcDraw_ShadowNew      0x4e2373   /* call 0x4fdc50 in the body draw (ESI the active character) */
#define ONcDraw_ShadowTaken    0x4e2378   /* mov [esi+0x27fc], ax: the draw goes on with the slot */
#define ONcDraw_ShadowSkip     0x4e23b6   /* after the slot's setup */
#define GS_ACTIVE              0x0b6268   /* stock offsets (relocated when installed) */
#define GS_SHADOWS             0x15706a
#define ACTIVE_SIZE            0x2838
#define SHADOW_SIZE            0x804
#define ACT_SHADOW             0x27fc     /* u16: its shadow slot, 0xffff none */
#define ACT_SHADOW_DATA        0x27e8     /* the slot's data (+4) for the draw */
#define GS_TICK(gs)            (*(u32 *)((gs) + 0x144))

static u32 g_sweeps, g_swept, g_shadow_misses;

/* Frees the slots no active character holds; returns how many */
static u32 shadow_sweep(u8 *gs, u32 *active_out)
{
	u32 n_active = g_installed ? CL_LIMIT : 64, n_shadows = g_installed ? CL_LIMIT : 32;
	u8 *act = gs + char_limit_gs_offset(GS_ACTIVE), *pool = gs + char_limit_gs_offset(GS_SHADOWS);
	u8 held[256];
	u32 freed = 0, active = 0;

	memset(held, 0, sizeof held);
	for (u32 i = 0; i < n_active; i++) {
		const u8 *a = act + i * ACTIVE_SIZE;
		u16 s = *(const u16 *)(a + ACT_SHADOW);
		if (!*(const u16 *)a) continue;   /* a free active slot (activation tests +0 the same way) */
		active++;
		if (s < n_shadows) held[s] = 1;
	}
	for (u32 s = 0; s < n_shadows; s++) {
		u16 *slot = (u16 *)(pool + s * SHADOW_SIZE);
		if (!slot[0] || held[s]) continue;
		slot[0] = slot[1] = 0;   /* as 0x4fdca0 frees one */
		freed++;
	}
	if (active_out) *active_out = active;
	return freed;
}

static u32 shadow_new(void)
{
	u32 slot = ((u32 (*)(void))ONrShadow_New)() & 0xffff, active;
	u8 *gs = *(u8 **)0x5ece7c;
	if (slot != 0xffff || !gs) return slot;
	u32 freed = shadow_sweep(gs, &active);
	g_swept += freed;
	if (g_sweeps++ < 8)
		log_msg("shadows: the pool of %d was full with %d characters active: %d slots no one held were given back (tick %d, %d so far)",
		        g_installed ? CL_LIMIT : 32, active, freed, GS_TICK(gs), g_swept);
	slot = ((u32 (*)(void))ONrShadow_New)() & 0xffff;
	if (slot == 0xffff && g_shadow_misses++ < 4)
		log_msg("shadows: none free for a character (%d active): it's drawn without one", active);
	return slot;
}

/* jmp from 0x4e2373 (the 5-byte call): ESI the active character, EAX ECX EDX free */
__attribute__((naked, used)) static void shadow_new_hook(void)
{
	__asm__ volatile(
		"call %P0\n\t"
		"cmpw $0xffff, %%ax\n\t"
		"je 1f\n\t"
		"pushl $" STR(ONcDraw_ShadowTaken) "\n\t"
		"ret\n"
		"1:\n\t"
		"movl $0, " STR(ACT_SHADOW_DATA) "(%%esi)\n\t"
		"pushl $" STR(ONcDraw_ShadowSkip) "\n\t"
		"ret\n" :: "i"(shadow_new));
}

static void shadow_guard_install(void)
{
	static const u8 call_old[] = { 0xe8, 0xd8, 0xb8, 0x01, 0x00 };   /* call 0x4fdc50 */
	u8 b[5] = { 0xe9 };
	u32 rel = (u32)shadow_new_hook - (ONcDraw_ShadowNew + 5);
	if (!code_matches(ONcDraw_ShadowNew, call_old, sizeof call_old)) {
		log_msg("shadows: 0x%x changed, a full shadow pool isn't swept", ONcDraw_ShadowNew);
		return;
	}
	memcpy(b + 1, &rel, 4);
	patch_write(ONcDraw_ShadowNew, b, 5);
}

/* A new level: the game state's clear empties the pool */
void char_limit_level_begin(void) { g_sweeps = g_shadow_misses = g_swept = 0; }

static void limits_install(void);

void char_limit_install(void)
{
	limits_install();
	shadow_guard_install();
}

static void limits_install(void)
{
	static const u8 activate_next_old[]  = { 0x66, 0x83, 0xfa, 0x40, 0x72, 0xdd };
	static const u8 activate_found_old[] = { 0x66, 0x83, 0xfa, 0x40, 0x73, 0xed };
	static const u8 shadow_next_old[]    = { 0x83, 0xf8, 0x20, 0x72, 0xee };
	static const u8 shadow_found_old[]   = { 0x83, 0xf8, 0x20, 0x72, 0x06 };
	const unsigned n_oni = sizeof cl_oni_sites / sizeof cl_oni_sites[0];
	const unsigned n_daodan = sizeof cl_daodan_sites / sizeof cl_daodan_sites[0];
	u32 daodan = (u32)GetModuleHandleA("binkw32.dll");

	Edit edits[] = {
		mov_ecx(ONcGameState_AllocSize, CL_OLD_SIZE, CL_NEW_SIZE),
		mov_ecx(ONcGameState_Clear, CL_OLD_SIZE / 4, CL_NEW_SIZE / 4),
		mov_ecx(ONcLevelReset_CharClear, 128 * 0x16a0 / 4, CL_CHAR_DWORDS),
		mov_ecx(ONcLevelReset_ActiveClear, 64 * 0x2838 / 4, CL_ACTIVE_DWORDS),
		cmp_dx_imm16(ONcNewCharacter_Bound1, 0x80, CL_LIMIT),
		cmp_dx_imm16(ONcNewCharacter_Bound2, 0x80, CL_LIMIT),
		jump(ONcActivate_Next, activate_next_old, sizeof activate_next_old, activate_next),
		jump(ONcActivate_Found, activate_found_old, sizeof activate_found_old, activate_found),
		jump(ONcShadow_Next, shadow_next_old, sizeof shadow_next_old, shadow_next),
		jump(ONcShadow_Found, shadow_found_old, sizeof shadow_found_old, shadow_found),
	};
	const unsigned n_edits = sizeof edits / sizeof edits[0];

	for (unsigned i = 0; i < n_edits; i++)
		if (!code_matches(edits[i].addr, edits[i].expected, edits[i].n)) {
			log_msg("character limits: 0x%x changed, skipped (stock limits kept)", edits[i].addr);
			return;
		}
	if (!sites_match(0, cl_oni_sites, n_oni, "Oni.exe")) return;
	/* Daodan's character-name lookup (DDrGetCharacterIndexFromName) reads list 3 directly */
	if (daodan && !sites_match(daodan, cl_daodan_sites, n_daodan, "Daodan")) return;

	for (unsigned i = 0; i < n_edits; i++)
		patch_write(edits[i].addr, edits[i].value, edits[i].n);
	sites_patch(0, cl_oni_sites, n_oni);
	if (daodan) sites_patch(daodan, cl_daodan_sites, n_daodan);
	g_installed = 1;
	log_msg("character limits: %d characters, all active (game state 0x%x bytes, %d + %d sites)",
	        CL_LIMIT, CL_NEW_SIZE, n_oni, daodan ? n_daodan : 0);
}
