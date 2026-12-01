/* Joining a host whose level0 differs, without restarting Oni.
 *
 * A joiner refused for level0 alone, with the host's pair in AE\cache\<dat hash>-<raw hash>\, reloads
 * the level (net.c) and this runs at that load's TMrLevel_Load call, while no level is loaded:
 * the installed level0 is never written; the swap lasts until Oni closes.
 *
 * The old level 0 can't be freed: the window manager, fonts and everything set up after
 * ONrLevel_LoadZero (0x505690) keep pointers into it. So it stays loaded as a ghost: its instances
 * and its file get a level number of their own, and its instance and name counts go to 0. Old
 * pointers still resolve; lookups by name or number only find the new file. What read the ghost
 * afterwards, measured with it set no-access through level load, play, reload and exit: 29 of ~42000
 * pages, UI parts, fonts, the cursor list and some textures, no animation, character or sound.
 * So menus and fonts look like the old file's until Oni restarts. Details: docs/multiplayer.md.
 *
 * What is built from level 0 and must be rebuilt, because it points into the old file: the sound
 * variant list, impact effects, texture materials and the particle classes. Old classes stay in
 * the ghost (P3rTerminate would also free data LoadZero doesn't make again).
 *
 * The ghost's .raw (pixels and samples) is a view of the whole file, and nothing reads it after the
 * swap (measured: none of its pages), so the view is let go before the new pair opens: a level0 with high-resolution retextures
 * has a .raw of 768 MB, which with the host's pair filled Oni's 2 GB (2026-11-28, test build 710bddc:
 * Oni quit opening the host's .raw, or a joiner's rollback had no memory and the GL driver crashed). A
 * read that comes anyway faults into ghost_raw_fault, which puts that 64 KB back from the file, unless
 * the new files took the place: then it reads theirs (no read was seen). */
#include "arklite.h"
#include "oni.h"

typedef struct { void *base, *alloc_base; u32 alloc_protect, size, state, protect, type; } MBI;
typedef struct { u32 code, flags; void *record, *address; u32 nparams, info[15]; } EXCEPTION_RECORD;
typedef struct { EXCEPTION_RECORD *record; void *context; } EXCEPTION_POINTERS;
__declspec(dllimport) u32    WINAPI VirtualQuery(const void *, MBI *, u32);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int    WINAPI UnmapViewOfFile(const void *);
__declspec(dllimport) int    WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) u32    WINAPI GetFileSize(HANDLE, u32 *);
__declspec(dllimport) u32    WINAPI SetFilePointer(HANDLE, int, int *, u32);
__declspec(dllimport) int    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) void   WINAPI Sleep(u32);
#define MEM_FREE   0x10000
#define MEM_MAPPED 0x40000

#define SSrStopAll                    ((void (ONI_FC *)(void))0x483710)
#define OSrVariantList_LevelUnload    ((void (ONI_FC *)(void))0x515ff0)
#define OSrVariantList_Terminate      ((void (ONI_FC *)(void))0x516060)
#define ONrImpactEffects_Terminate    ((void (ONI_FC *)(void))0x4ffc50)
#define ONrTextureMaterials_Terminate ((void (ONI_FC *)(void))0x517770)
#define ONrLevel_LoadZero             ((u16 (ONI_FC *)(void))0x505690)
#define BDrRegisterClass              0x47ec80
#define BDcRegisterCallTM             0x517514   /* in ONrTextureMaterials_Initialize */
#define BDcRegisterCallIE             0x4ffaf4   /* in ONrImpactEffects_Initialize */
#define P3gClassCount                 (*(u16 *)0x6a8666)
#define P3gClassTable                 (*(u32 *)0x6a8520)
#define P3gClassesInTable             (*(u16 *)0x6a8524)
#define TMgLoadedFiles                ((u8 **)0x570198)
#define TMgLoadedFileCount            (*(u16 *)0x57119c)
#define LEVEL0_INDEX                  1          /* file_index of level0_Final */
#define GHOST_LEVEL_FIRST             126        /* above every real level number */
#define GHOSTS_MAX                    3          /* each keeps its .dat (3 MB stock) and what Oni made from it */
#define TMcDynamicPixelsMov           0x420f47   /* mov edx, 0x200000; mov ecx, 0x100 (the run-long dynamic file) */
#define DYNAMIC_PIXELS                (16u << 20)

static char g_path[0x100];   /* the level file table's slot 0 entry points here after a swap */
static char g_dir[0x100];
static int g_ghosts, g_loading;

typedef struct { u32 lo, hi, refills; HANDLE file; u8 back[0x8000 / 8]; } GhostRaw;   /* a ghost's .raw view, let go;
                                                                                         * back: the 64 KB pieces put back */
static GhostRaw g_raw[GHOSTS_MAX];
static volatile u32 g_nraw;
static volatile long g_raw_lock;

static long WINAPI ghost_raw_fault(EXCEPTION_POINTERS *ep)
{
	EXCEPTION_RECORD *r = ep->record;
	long done = 0;
	if (r->code != 0xc0000005u || r->nparams < 2) return 0;
	for (u32 i = 0; i < g_nraw; i++) {
		GhostRaw *g = &g_raw[i];
		u32 a = r->info[1], at, len, got = 0;
		MBI m;
		if (a < g->lo || a >= g->hi) continue;
		at = a & ~0xffffu;
		len = g->hi - at < 0x10000 ? g->hi - at : 0x10000;
		while (__sync_lock_test_and_set(&g_raw_lock, 1)) Sleep(0);
		u32 piece = (at - g->lo) >> 16;
		if (g->back[piece >> 3] & (1u << (piece & 7))) {   /* put back: by another thread's fault just now, or it's
		                                                    * someone else's fault there (rollback's write watch) */
			if (VirtualQuery((void *)a, &m, sizeof m) == sizeof m && m.state == 0x1000 /* MEM_COMMIT */ && m.protect == 4)
				done = -1;
		} else if (VirtualQuery((void *)a, &m, sizeof m) == sizeof m && m.state != MEM_FREE) {
			/* someone else's memory now (Oni's heap grew there): its fault isn't this one's */
		} else if (VirtualAlloc((void *)at, len, 0x3000, 4) == (void *)at) {
			g->back[piece >> 3] |= (u8)(1u << (piece & 7));
			SetFilePointer(g->file, (int)(at - g->lo), 0, 0);
			ReadFile(g->file, (void *)at, len, &got, 0);
			if (g->refills++ < 8)
				log_msg("level0 swap: the old level0's .raw was read at %08x after all: put back %u KB from the file", a, got >> 10);
			done = -1;
		} else if (g->refills++ < 8) {
			log_msg("level0 swap: the old level0's .raw was read at %08x after all, and its place is taken", a);
		}
		__sync_lock_release(&g_raw_lock);
		break;
	}
	return done;   /* -1: EXCEPTION_CONTINUE_EXECUTION */
}

/* f's .raw view: a pointer in its file struct (rawPtr, +0x4c in OniFoxed's layout, not relied on) to
 * a mapped view as big as level0_Final.raw beside the .dat Oni opened */
static int find_raw_view(const u8 *f, GhostRaw *g)
{
	char path[0x110];
	const char *ref = 0;
	u32 n, span;
	HANDLE h;
	for (u32 i = 0; i < TMgLevelFileCount; i++)
		if ((TMgLevelFiles[i].file_index >> 25) == 0) { ref = TMgLevelFiles[i].ref; break; }
	if (!ref || !str_cpy(path, sizeof path, ref) || (n = str_len(path)) < 4) return 0;
	str_cpy(path + n - 4, 5, ".raw");
	h = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 3 /* share read, write */, 0, 3 /* OPEN_EXISTING */, 0, 0);
	if (h == INVALID_HANDLE_VALUE) return 0;
	span = (GetFileSize(h, 0) + 0xfff) & ~0xfffu;
	for (u32 k = 0x30; k < 0x80 && span > 0x1000; k += 4) {
		u32 p = *(const u32 *)(f + k), a;
		MBI m;
		if (!p || (p & 0xffff)) continue;
		for (a = p; VirtualQuery((void *)a, &m, sizeof m) == sizeof m && (u32)m.alloc_base == p && m.type == MEM_MAPPED &&
		            m.state != MEM_FREE && m.size;
		     a = (u32)m.base + m.size) {}
		if (a - p != span) continue;
		g->lo = p;
		g->hi = p + span;
		g->refills = 0;
		g->file = h;
		return 1;
	}
	CloseHandle(h);
	return 0;
}

static u16 ONI_FC register_class(u32 tag, void *methods)
{
	return g_loading ? 0 : ((u16 (ONI_FC *)(u32, void *))BDrRegisterClass)(tag, methods);
}

char *level0_swap_ref(char *ref)
{
	if (!g_dir[0]) return ref;
	for (u32 i = 0; i < TMgLevelFileCount; i++) {
		if (TMgLevelFiles[i].ref != ref || (TMgLevelFiles[i].file_index >> 25) != 0) continue;
		fmt(g_path, "%s\\level0_Final.dat", g_dir);
		TMgLevelFiles[i].ref = g_path;
		log_msg("level0 swap: opening %s", g_path);
		return g_path;
	}
	return ref;
}

static int ghost_level0(GhostRaw *raw)
{
	u32 ghost = ((u32)(GHOST_LEVEL_FIRST - g_ghosts) << 25) | 1;

	for (u32 i = 0; i < TMgLoadedFileCount; i++) {
		u8 *f = TMgLoadedFiles[i];
		u32 *desc, n;

		if (*(u32 *)(f + 0x20) != LEVEL0_INDEX) continue;
		if (!find_raw_view(f, raw)) raw->lo = 0;
		n = TMmFile_InstanceCount(f);
		desc = TMmFile_Descriptors(f);
		for (u32 k = 0; k < n; k++, desc += 5) {
			u32 *id;
			if ((desc[4] & 2) || !desc[1]) continue;
			id = (u32 *)(desc[1] - 4);
			if (*id == LEVEL0_INDEX) *id = ghost;
		}
		*(u32 *)(f + 0x20) = ghost;
		*(u32 *)(f + 0x28) = 0;
		*(u32 *)(f + 0x34) = 0;
		return 1;
	}
	return 0;
}

int level0_swaps(void) { return g_ghosts; }

int level0_swap(const char *dir)
{
	GhostRaw raw = { 0 };
	u16 error;

	if (g_ghosts >= GHOSTS_MAX) {
		log_msg("level0 swap: already swapped %d times, restart Oni", g_ghosts);
		return 0;
	}
	SSrStopAll();
	OSrVariantList_LevelUnload();
	OSrVariantList_Terminate();
	ONrImpactEffects_Terminate();
	ONrTextureMaterials_Terminate();
	P3gClassCount = 0;
	P3gClassTable = 0;
	P3gClassesInTable = 0;
	if (!ghost_level0(&raw)) {
		log_msg("level0 swap: level 0 isn't loaded");   /* nothing to go on with: Oni can't recover */
		return 0;
	}
	g_ghosts++;
	str_cpy(g_dir, sizeof g_dir, dir);
	respawn_fx_level0_changed();
	char_menu_level0_changed();
	/* The old .raw goes before the new pair is opened: the host's .raw needs its room. With both, the new
	 * one's MapViewOfFile failed, Oni's fallback (BFrFile_MapClassic 0x401620) asked the heap for the whole
	 * file and Oni quit (0x424a95, exit 1) in the middle of the swap (2026-11-28, the first of a joiner's
	 * three tries: 768 MB own .raw, 512 MB the host's) */
	if (!raw.lo) {
		log_msg("level0 swap: the old level0's .raw view wasn't found: it stays in Oni's memory");
	} else if (g_nraw >= GHOSTS_MAX) {
		CloseHandle(raw.file);
	} else {   /* (the handler before the view goes: a read in between finds it) */
		static int handler;
		g_raw[g_nraw] = raw;
		g_nraw++;
		if (!handler) handler = AddVectoredExceptionHandler(1, (void *)ghost_raw_fault) != 0;
		if (!handler)
			log_msg("level0 swap: no fault handler: the old level0's .raw stays in Oni's memory");
		else if (UnmapViewOfFile((void *)raw.lo))
			log_msg("level0 swap: the old level0's .raw (%u MB at %08x) let go of", (raw.hi - raw.lo) >> 20, raw.lo);
		else
			log_msg("level0 swap: the old level0's .raw (%u MB at %08x) couldn't be let go of", (raw.hi - raw.lo) >> 20, raw.lo);
	}
	g_loading = 1;
	error = ONrLevel_LoadZero();
	g_loading = 0;
	if (error)
		log_msg("level0 swap: from %s: error %u", dir, error);
	else
		log_msg("level0 swap: from %s: loaded", dir);
	return !error;
}

void level0_swap_install(void)
{
	/* The dynamic instance file that lasts the whole run (0x4209e0 makes it: 256 instances, 2 MB of
	 * pixels, at 0x420f47 mov edx, 0x200000, which Daodan makes 4 MB): every level 0 load puts its text system's font
	 * textures there and nothing frees them, so the second swap ran out ("Unable to allocate the
	 * pixels", Motoko_Texture.c 197, then "Unable to create texture map", BFW_TextSystem.c 690)
	 * and every texture and font drew white. 16 MB holds the original load and GHOSTS_MAX swaps.
	 * Patched before Oni starts (Arklite loads with Daodan, ahead of 0x4209e0). */
	const u8 *c = (const u8 *)TMcDynamicPixelsMov;
	static const u8 ecx_256[] = { 0xb9, 0x00, 0x01, 0x00, 0x00 };   /* mov ecx, 0x100 after it */
	if (c[0] == 0xba && code_matches(TMcDynamicPixelsMov + 5, ecx_256, sizeof ecx_256)) {
		u32 was = *(const u32 *)(c + 1), size = DYNAMIC_PIXELS;   /* (Daodan makes it 4 MB) */
		if (was < size) {
			patch_write(TMcDynamicPixelsMov + 1, &size, 4);
			log_msg("level0 swap: the run's dynamic textures get %u MB of pixels (was %u KB)", size >> 20, was >> 10);
		}
	} else {
		log_msg("level0 swap: 0x%x isn't the dynamic file's size (%02x %02x %02x %02x %02x): a second level0 swap may draw white",
		        TMcDynamicPixelsMov, c[0], c[1], c[2], c[3], c[4]);
	}
	patch_call(BDcRegisterCallTM, BDrRegisterClass, (u32)register_class);
	patch_call(BDcRegisterCallIE, BDrRegisterClass, (u32)register_class);
}
