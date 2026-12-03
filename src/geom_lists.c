/* Room for every see-through and transparent quad in view.
 *
 * Oni draws a frame's environment from Akira's list of visible quads (built at 0x44412e, capped at
 * 0x2000 = 8192, AKcMaxVisibleGQs) through M3rGeom (0x41a930, OniFoxed Motoko_Geom.c), which sorts
 * them into M3gGeomGlobals (0x6bc560): the solid ones (8192 places), the jello ones (see-through
 * walls, jelloGQs at 0x6c456c, count at 0x6c4568) and the transparent ones, which it only marks in
 * a bit vector and gathers later in the alpha BSP's order (M3iGeom_TraverseBSP 0x41abf0,
 * transparentGQs at 0x6c6570, count at 0x6c656c). Those two lists have 2048 places
 * (AKcMaxTransparentGQs) and nothing checks the count. Right behind transparentGQs lies the bit
 * vector's pointer (alphaGQBV, 0x6c8570): the 2049th transparent quad in view overwrote it with a
 * quad's number, and the next test of a bit wrote into nowhere. A host on Convolution (2026-12-02,
 * v0.7.0, warm-up tick ~600): FAULT at Oni.exe+0x24390 (btr in UUrBitVector_TestAndClearBit),
 * write 0x228c3, ECX 0x0001eb5b, called from the BSP walk; ECX is the pointer read from 0x6c8570.
 * A jello list past 2048 runs into the transparent list's count the same way.
 *
 * Both lists now live here, with the visible list's 8192 places each (every quad on them comes
 * from it), and every append goes through a function that stops at the end. Drawing only: no
 * tick reads these lists. */
#include "arklite.h"
void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

#define GQ_MAX                  8192         /* AKcMaxVisibleGQs: the visible list's places */
#define M3gNumJelloGQs          (*(u32 *)0x6c4568)
#define M3gJelloGQs             0x6c456c
#define M3gNumTransparentGQs    (*(u32 *)0x6c656c)
#define M3gTransparentGQs       0x6c6570
#define M3cJelloAppend          0x41a98c     /* 23 bytes: jelloGQs[numJelloGQs++] = edx */
#define M3cTransparentAppendNeg 0x41ac9d     /* 26 bytes: transparentGQs[numTransparentGQs++] = [esi] */
#define M3cTransparentAppendPos 0x41acd7     /* 26 bytes, the same on the walk's other side */
#define M3cJelloDraw            0x41aa48     /* mov edx, jelloGQs (envDrawGQList's list) */
#define M3cJelloRead            0x41aac8     /* mov edx, jelloGQs (the jello quads' second pass) */
#define M3cTransparentDraw      0x41ab85     /* mov edx, transparentGQs */

static u32 g_jello[GQ_MAX], g_transparent[GQ_MAX];
static int g_full_said;

static void full(const char *which)
{
	if (g_full_said) return;
	g_full_said = 1;
	log_msg("geom lists: more than %d %s quads in view: the rest aren't drawn this frame", GQ_MAX, which);
}

static void ONI_FC add_jello(u32 gq)
{
	u32 n = M3gNumJelloGQs;
	if (n >= GQ_MAX) { full("see-through"); return; }
	g_jello[n] = gq;
	M3gNumJelloGQs = n + 1;
}

static void ONI_FC add_transparent(u32 gq)
{
	u32 n = M3gNumTransparentGQs;
	if (n >= GQ_MAX) { full("transparent"); return; }
	g_transparent[n] = gq;
	M3gNumTransparentGQs = n + 1;
}

/* An append replaced by: mov ecx, <the quad>; call fn; nops. Each site is followed by code that
 * loads EAX, ECX and EDX again before reading them. */
static void append_patch(u32 at, u32 len, const u8 *load, u32 load_len, void *fn)
{
	u8 b[32];
	u32 rel = (u32)fn - (at + load_len + 5);
	memset(b, 0x90, len);
	memcpy(b, load, load_len);
	b[load_len] = 0xe8;
	memcpy(b + load_len + 1, &rel, 4);
	patch_write(at, b, len);
}

static void list_patch(u32 at, u32 list)
{
	patch_write(at + 1, &list, 4);   /* mov edx, imm32 */
}

void geom_lists_install(void)
{
	static const u8 jello[23] = { 0xa1, 0x68, 0x45, 0x6c, 0x00, 0x89, 0x14, 0x85, 0x6c, 0x45, 0x6c, 0x00,
	                              0xa1, 0x68, 0x45, 0x6c, 0x00, 0x40, 0xa3, 0x68, 0x45, 0x6c, 0x00 };
	static const u8 neg[26] = { 0x8b, 0x15, 0x6c, 0x65, 0x6c, 0x00, 0x8b, 0x0e, 0x89, 0x0c, 0x95, 0x70, 0x65,
	                            0x6c, 0x00, 0xa1, 0x6c, 0x65, 0x6c, 0x00, 0x40, 0xa3, 0x6c, 0x65, 0x6c, 0x00 };
	static const u8 pos[26] = { 0x8b, 0x0d, 0x6c, 0x65, 0x6c, 0x00, 0x8b, 0x06, 0x89, 0x04, 0x8d, 0x70, 0x65,
	                            0x6c, 0x00, 0xa1, 0x6c, 0x65, 0x6c, 0x00, 0x40, 0xa3, 0x6c, 0x65, 0x6c, 0x00 };
	static const u8 jello_list[5] = { 0xba, 0x6c, 0x45, 0x6c, 0x00 };
	static const u8 transparent_list[5] = { 0xba, 0x70, 0x65, 0x6c, 0x00 };
	static const u8 mov_ecx_edx[2] = { 0x8b, 0xca }, mov_ecx_esi[2] = { 0x8b, 0x0e };

	if (!code_matches(M3cJelloAppend, jello, sizeof jello) || !code_matches(M3cTransparentAppendNeg, neg, sizeof neg) ||
	    !code_matches(M3cTransparentAppendPos, pos, sizeof pos) || !code_matches(M3cJelloDraw, jello_list, 5) ||
	    !code_matches(M3cJelloRead, jello_list, 5) || !code_matches(M3cTransparentDraw, transparent_list, 5)) {
		log_msg("geom lists: 0x41a930's lists changed, left alone (more than 2048 see-through or transparent quads in view crash Oni)");
		return;
	}
	append_patch(M3cJelloAppend, sizeof jello, mov_ecx_edx, 2, (void *)add_jello);
	append_patch(M3cTransparentAppendNeg, sizeof neg, mov_ecx_esi, 2, (void *)add_transparent);
	append_patch(M3cTransparentAppendPos, sizeof pos, mov_ecx_esi, 2, (void *)add_transparent);
	list_patch(M3cJelloDraw, (u32)g_jello);
	list_patch(M3cJelloRead, (u32)g_jello);
	list_patch(M3cTransparentDraw, (u32)g_transparent);
	log_msg("geom lists: room for %d see-through and %d transparent quads in view (was 2048 each, unchecked)", GQ_MAX, GQ_MAX);
}
