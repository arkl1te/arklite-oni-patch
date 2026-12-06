/* Oni's alpha sort buffer, four times as big (2026-12-06).
 *
 * Everything see-through a frame draws (particles, after-images, Transparent quads) goes into one
 * buffer, sorted by depth and drawn at the end of the pass (0x41c660; 0x41de50 the other flush):
 * the u16 count at 0x56ea70, three arrays of 4096 (each object's depth, 0x560a70; the sort's
 * indexes, 0x564a70; its draw call and data, 0x566a70/+4) and a 640 KB pool for the objects'
 * data (0x9c000 at 0x41c5c2, *0x56ea74, made once at start-up by 0x41c5c0). Its seven adds (0x41c740
 * and the others) drop an object once the count is 4096 (cmpw $0x1000 before each; the console's
 * "sorting buffer overflowed", once a second).
 *
 * Seen (user, 2026-12-05, PowerPlant: "everything except env_lensflare01 disappears for as long
 * as Rising Fury emits its own particles"; Naomi's after-image does it too). The 2026-12-06 lab
 * session (every character, ten kinds of special move, the user's mods): the buffer at its 4096 cap
 * while Naomi (the Omega Tournament package's) made her moves and her after-image stayed, and every
 * other character at 1129 at most. Full, every see-through thing drawn after that frame's first
 * 4096 is dropped: the level's particles go; lens flares come in a pass of their own after the
 * flush, so env_lensflare01 stays.
 *
 * Now the arrays are Arklite's, SB_CAP long, every one of the 38 references to them moved there
 * (checked against Oni.exe's relocations: no other code or data names them), the seven caps
 * SB_CAP and the pool four times as big. All or nothing: any site not as expected, nothing is
 * patched. Each level's start logs the most objects held at once and those dropped. Drawing only:
 * no game state, nothing a rollback sees. ARKLITE_SORT_BUFFER=0 leaves Oni's (for comparing). */
#include "arklite.h"

void *memcpy(void *, const void *, unsigned);

#define SB_CAP          16384
#define SB_COUNT        (*(volatile u16 *)0x56ea70)
#define SB_POOL         (*(void **)0x56ea74)
#define SB_DEPTH_OLD    0x560a70
#define SB_INDEX_OLD    0x564a70
#define SB_CALL_OLD     0x566a70
#define SB_POOL_SIZE_AT 0x41c5c3     /* mov ecx, 0x9c000 (0x41c5c2) */
#define SB_POOL_SIZE    0x9c000
#define UUrMachineTime_Sixtieths 0x4263e0

static float g_depth[SB_CAP];
static u16 g_index[SB_CAP];
static u32 g_call[SB_CAP * 2];
static u32 g_most, g_dropped, g_dropped_frames;
static int g_on;

/* the dword operands naming the arrays (Oni.exe's relocations) and what they hold */
static const u32 g_refs[][2] = {
	{ 0x41c6af, SB_INDEX_OLD }, { 0x41c6db, SB_INDEX_OLD }, { 0x41c6e2, SB_CALL_OLD }, { 0x41c6e9, SB_CALL_OLD + 4 },
	{ 0x41c71f, SB_DEPTH_OLD }, { 0x41c726, SB_DEPTH_OLD },
	{ 0x41c94c, SB_DEPTH_OLD }, { 0x41c954, SB_INDEX_OLD }, { 0x41c95d, SB_CALL_OLD }, { 0x41c968, SB_CALL_OLD + 4 },
	{ 0x41cca5, SB_DEPTH_OLD }, { 0x41ccad, SB_INDEX_OLD }, { 0x41ccb6, SB_CALL_OLD }, { 0x41ccc1, SB_CALL_OLD + 4 },
	{ 0x41cf67, SB_DEPTH_OLD }, { 0x41cf6f, SB_INDEX_OLD }, { 0x41cf78, SB_CALL_OLD }, { 0x41cf83, SB_CALL_OLD + 4 },
	{ 0x41d346, SB_DEPTH_OLD }, { 0x41d34e, SB_INDEX_OLD }, { 0x41d357, SB_CALL_OLD }, { 0x41d362, SB_CALL_OLD + 4 },
	{ 0x41d6f5, SB_DEPTH_OLD }, { 0x41d6fd, SB_INDEX_OLD }, { 0x41d706, SB_CALL_OLD }, { 0x41d711, SB_CALL_OLD + 4 },
	{ 0x41dbab, SB_DEPTH_OLD }, { 0x41dbb3, SB_INDEX_OLD }, { 0x41dbbc, SB_CALL_OLD }, { 0x41dbc7, SB_CALL_OLD + 4 },
	{ 0x41dd24, SB_DEPTH_OLD }, { 0x41dd2c, SB_INDEX_OLD }, { 0x41dd35, SB_CALL_OLD }, { 0x41dd40, SB_CALL_OLD + 4 },
	{ 0x41dea7, SB_INDEX_OLD }, { 0x41ded4, SB_INDEX_OLD }, { 0x41dedb, SB_CALL_OLD + 4 }, { 0x41dee2, SB_CALL_OLD },
};
/* the seven adds: cmpw $0x1000, %cx (66 81 f9 00 10), then on the full path a call to UUrMachineTime_Sixtieths
 * (the once-a-second warning) */
static const u32 g_caps[7] = { 0x41c907, 0x41cc62, 0x41cf22, 0x41d301, 0x41d6b0, 0x41db66, 0x41dce3 };
static const u32 g_full_calls[7] = { 0x41c910, 0x41cc6b, 0x41cf2b, 0x41d30a, 0x41d6b9, 0x41db6f, 0x41dcec };

static u32 new_address(u32 old)
{
	if (old >= SB_CALL_OLD) return (u32)g_call + (old - SB_CALL_OLD);
	if (old >= SB_INDEX_OLD) return (u32)g_index + (old - SB_INDEX_OLD);
	return (u32)g_depth + (old - SB_DEPTH_OLD);
}

/* in place of the full path's first call: one more object dropped (then Oni's own warning, once a second) */
static u32 sort_full(void)
{
	g_dropped++;
	return ((u32 (*)(void))UUrMachineTime_Sixtieths)();
}

/* The flushes (0x41c660 from 0x41a3e1; 0x41de50 from 0x41308a, 0x4fbb00 after the particles' first pass, 0x4fbb76
 * after the lens flares'): the count just before it goes back to 0 */
static void flushing(void)
{
	static u32 dropped_seen;
	u32 n = SB_COUNT;
	if (n > g_most) g_most = n;
	if (g_dropped != dropped_seen) { g_dropped_frames++; dropped_seen = g_dropped; }
}
static u32 flush_sorted(void) { flushing(); return ((u32 (*)(void))0x41c660)(); }
static u32 flush_alpha(void) { flushing(); return ((u32 (*)(void))0x41de50)(); }

/* lockstep.c, each level's start: the level before's */
void sort_buffer_level_log(void)
{
	if (!g_on || (!g_most && !g_dropped)) return;
	if (g_dropped)
		log_msg("particles: the see-through sort buffer was full %u times: %u objects not drawn (at most %u of %u at once)",
		        g_dropped_frames, g_dropped, g_most, SB_CAP);
	else
		log_msg("particles: the see-through sort buffer held at most %u of %u objects at once", g_most, SB_CAP);
	g_most = g_dropped = g_dropped_frames = 0;
}

void sort_buffer_install(void)
{
	static const u8 cap_code[5] = { 0x66, 0x81, 0xf9, 0x00, 0x10 };
	static const u8 pool_size[4] = { 0x00, 0xc0, 0x09, 0x00 };
	u32 n = sizeof g_refs / sizeof g_refs[0];
	u8 b[5];

	{
		char v[4];
		if (GetEnvironmentVariableA("ARKLITE_SORT_BUFFER", v, sizeof v) == 1 && v[0] == '0') {
			log_msg("sort buffer: Oni's own, 4096 objects (ARKLITE_SORT_BUFFER=0)");
			return;
		}
	}
	if (SB_POOL) { log_msg("sort buffer: Oni's pool exists already, left as it is (4096 objects)"); return; }
	if (!code_matches(SB_POOL_SIZE_AT, pool_size, 4)) { log_msg("sort buffer: unexpected code at 0x%x, left as it is", SB_POOL_SIZE_AT); return; }
	for (u32 i = 0; i < n; i++)
		if (!code_matches(g_refs[i][0], (const u8 *)&g_refs[i][1], 4)) {
			log_msg("sort buffer: unexpected code at 0x%x, left as it is (4096 objects)", g_refs[i][0]);
			return;
		}
	for (u32 i = 0; i < 7; i++) {
		u32 rel = UUrMachineTime_Sixtieths - (g_full_calls[i] + 5);
		b[0] = 0xe8;
		memcpy(b + 1, &rel, 4);
		if (!code_matches(g_caps[i], cap_code, 5) || !code_matches(g_full_calls[i], b, 5)) {
			log_msg("sort buffer: unexpected code at 0x%x, left as it is (4096 objects)", g_caps[i]);
			return;
		}
	}
	for (u32 i = 0; i < n; i++) {
		u32 a = new_address(g_refs[i][1]);
		patch_write(g_refs[i][0], (const u8 *)&a, 4);
	}
	for (u32 i = 0; i < 7; i++) {
		u16 cap = SB_CAP;
		u32 rel = (u32)sort_full - (g_full_calls[i] + 5);
		patch_write(g_caps[i] + 3, (const u8 *)&cap, 2);
		b[0] = 0xe8;
		memcpy(b + 1, &rel, 4);
		patch_write(g_full_calls[i], b, 5);
	}
	{   /* (counts only: a call another hook took is left to it) */
		int c = patch_call(0x41a3e1, 0x41c660, (u32)flush_sorted) + patch_call(0x41308a, 0x41de50, (u32)flush_alpha) +
		        patch_call(0x4fbb00, 0x41de50, (u32)flush_alpha) + patch_call(0x4fbb76, 0x41de50, (u32)flush_alpha);
		if (c != 4) log_msg("sort buffer: %d of the 4 flush calls counted", c);
	}
	{
		u32 size = SB_POOL_SIZE * (SB_CAP / 4096);
		patch_write(SB_POOL_SIZE_AT, (const u8 *)&size, 4);
	}
	g_on = 1;
	log_msg("sort buffer: see-through objects a frame can draw: %u (Oni: 4096), their pool %u KB", SB_CAP, SB_POOL_SIZE * (SB_CAP / 4096) / 1024);
}
