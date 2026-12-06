/* Custom Game: a main-menu entry that lists and starts custom levels, alone or over the network.
 *
 * Custom levels live in GameDataFolder\CustomLevels\<folder>\levelN_<suffix>.dat. The
 * engine's startup scan never sees that folder, so level numbers can't collide. When a
 * level is picked, its files are added to the engine's level file table under a free
 * level slot and the level is started from that slot.
 *
 * The button opens the Join page (mp_menu.c: bookmarked and found servers; the host's map starts
 * in the host's level slot), with tabs for the Host page (the maps a network game can be hosted
 * on: two or more spawns, that is Player-flagged characters, read from their files; Host opens the
 * Host settings dialog, then the level as a network host) and the Solo page (every level, with its
 * save points; Play starts it alone, no network at all).
 *
 * A map holds no game textures, only their names: placeholders the engine resolves by searching
 * every loaded file (TMrInstance_GetDataPtr). level.ini's [textures] levels= lists the game levels
 * they come from, and those levels' files are mounted in the map's slot, after its own, from the
 * player's own GameDataFolder. Of such a file only the textures stay (textures_only), so the
 * engine sees none of that level's objects, sounds or classes. */
#include "arklite.h"

__declspec(dllimport) int  WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) u32  WINAPI SetFilePointer(HANDLE, int, int *, u32);
__declspec(dllimport) int  WINAPI CloseHandle(HANDLE);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) int  WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) int  WINAPI CreateDirectoryA(const char *, void *);
void *memset(void *, int, unsigned);

/* ---- Custom level discovery ------------------------------------------------------------ */

#define MAX_CUSTOM      2048
#define MAX_LEVEL_FILES 8
#define MAX_TEXTURE_LEVELS 24
#define MAX_MOUNT_FILES (MAX_LEVEL_FILES + MAX_TEXTURE_LEVELS)
#define TAG_TXMP 0x54584d50
#define TAG_TXAN 0x5458414e
#define ITEM_CUSTOM     0x200     /* listbox item data: ITEM_CUSTOM + index; < 127 = level number */
#define ID_CUSTOM_GAME  105
#define ONrLevel_GetCurrent ((u16 (ONI_FC *)(void))0x5054c0)
#define ONgQuitting         (*(u8 *)0x630ffd)   /* set by Quit (0x4d3017), the main loop then ends */

typedef struct {
	char folder[64];
	char name[96];
	char files[MAX_LEVEL_FILES][64];
	u32  hash[MAX_LEVEL_FILES];
	int  nfiles;
	u32  source;   /* original level it was made from (level.ini source=, or the file's number) */
	int  spawns;   /* Player-flagged characters (spawn points), -1: not counted yet */
} CustomLevel;

static CustomLevel g_custom[MAX_CUSTOM];
static int  g_ncustom;
static char g_dataDir[MAX_PATH];               /* absolute, ends with '\' */
static char g_igmdFormat[256] = "IGMD\\%s";   /* the loading level's script folder (open_level_file_hook) */
static char g_mountedIgmd[256];               /* the mounted level's script folder */
static int  g_slot = -1;
static char *g_textureRefs[MAX_TEXTURE_LEVELS];   /* the mounted game files that lend their textures */
static int  g_ntextureRefs;
static char g_mountedIni[MAX_PATH];           /* level.ini of the level mounted in g_slot */
static char g_mountedDir[MAX_PATH];           /* its folder, ends with '\' */
static char g_mountedFolder[64];              /* its folder's name in CustomLevels */
static char g_mountedName[96];                /* its name (level.ini) */
static int  g_forceSlot = -1;                 /* joining: the host's slot, so both load the same level number */
/* Debug: ARKLITE_AUTOSTART=<folder> opens Custom Game and plays that folder, as if clicked.
 * ARKLITE_DEDICATED=<folder>[:port] does the same for a dedicated server (net.c, server.c). */
static char g_autostart[64];
static int  g_autostartPending;
/* ARKLITE_SAVEPOINT=<n> (with AUTOSTART): start that level at save point n, the engine's number
 * as Catwalk gives it (a copy of level 1: 0 Combat Training, 1 the Warehouse). -1: not given. */
static int  g_autostartSavePoint = -1;
static int  g_startSavePoint = -1;
/* ARKLITE_SPAWN=<object id> (with AUTOSTART): Catwalk's debug spawn point, the IsPlayer
 * character placement whose spot the player starts at in that level (players.c). 0: not given. */
static u32  g_autostartSpawn;
static char g_spawnFolder[64];                /* the autostart folder it belongs to */
static u32  g_loadingSlot;                    /* the level whose files were opened last (open_level_file_hook) */

/* persist.dat save games in memory (ONrPersist, 0x50f320): [40 levels][10 save points],
 * 0x204 bytes each (ONtContinue: name[64], flags at 0x40: bit 0 = present, bit 1 = restore_game
 * ignores it). */
#define PERSIST_SAVES  ((u8 *)0x5ed3a0)
#define PERSIST_ENTRY  0x204
#define CONTINUE_VALID          1
#define CONTINUE_IGNORE_RESTORE 2

static u8 *persist_entry(u32 level, u32 sp) { return PERSIST_SAVES + (level * 10 + sp) * PERSIST_ENTRY; }

static int persist_valid(u32 level, u32 sp)
{
	return level < 40 && sp < 10 && (persist_entry(level, sp)[0x40] & CONTINUE_VALID);
}

/* ---- A custom level's own save points ----------------------------------------------------
 *
 * The engine's save_game (0x4fd690) keeps a save point in persist.dat under the level's number.
 * Custom levels share the numbers 20-31, so one map's saves turned up in another (a level 9 copy's
 * save point 1 restored in a level 1 copy put Konoko in the wrong place), and the stock Load Game
 * listed them under level0's descriptor for that number (31: "Crossing Zone"). So a custom level's
 * saves go to AE\saves\<folder>.sav, Custom Game lists them under the level, the stock Load Game
 * leaves the custom level's number out, and a start hands the engine its continue directly
 * (start_continue_hook) instead of through persist.dat. */
#define SAVES_DIR      OWN_DIR "saves"   /* (a test build's: AE\arklite-test\saves, test_build.c) */
#define SAVES_MAGIC    0x534b5241   /* "ARKS" */
#define SAVES_VERSION  1

typedef struct {
	u32 magic, version, count, size;
	u8  sp[10][PERSIST_ENTRY];
} SaveFile;

static SaveFile g_saves;        /* the mounted level's (g_mountedFolder) */
static SaveFile g_listSaves;    /* scratch for the level list (too big for the stack) */

/* The continue to hand the engine at the next level start */
static u8   g_pendingContinue[PERSIST_ENTRY];
static u32  g_pendingSavePoint;
static int  g_pendingSet;

#define ONrPersist_SetContinue  ((void (ONI_FC *)(u32, u32, const void *))0x50f360)
#define ONrGame_ClearContinue   ((void (ONI_FC *)(void))0x4fda80)
#define ONrGame_SetContinue     ((void (ONI_FC *)(u32, const void *))0x4fdaa0)   /* save point, data */
#define TMrLevel_Exists         ((u8 (ONI_FC *)(u32))0x4217b0)
#define StartLevel_ClearCall    0x4beb84   /* ONrGame_StartLevel: the continue cleared, before persist.dat's */
#define SaveGame_SetContinueCall 0x4fd881  /* save_game: the save point into persist.dat */
#define LoadList_ExistsCall     0x4bea3c   /* the Load Game list (0x4be9d0): a descriptor's level there? */

__declspec(dllimport) int WINAPI MoveFileExA(const char *, const char *, u32);

static int saves_path(char *out, const char *folder, const char *ext)
{
	if (str_len(folder) + str_len(SAVES_DIR) + 8 > MAX_PATH) return 0;
	fmt(out, SAVES_DIR "\\%s.%s", folder, ext);
	return 1;
}

/* The folder's saves into *s (none: all empty). The number of save points in it. */
static int load_saves(const char *folder, SaveFile *s)
{
	char path[MAX_PATH];
	HANDLE f;
	u32 got = 0;
	int n = 0;

	memset(s, 0, sizeof *s);
	if (!saves_path(path, folder, "sav")) return 0;
	f = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 1, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) return 0;
	if (!ReadFile(f, s, sizeof *s, &got, 0)) got = 0;
	CloseHandle(f);
	if (got != sizeof *s || s->magic != SAVES_MAGIC || s->version != SAVES_VERSION || s->count != 10 ||
	    s->size != PERSIST_ENTRY) {
		log_msg("saves: %s isn't a save file of this version, ignored", path);
		memset(s, 0, sizeof *s);
		return 0;
	}
	for (int sp = 0; sp < 10; sp++)
		if (s->sp[sp][0x40] & CONTINUE_VALID) n++;
	return n;
}

static int write_saves(const char *folder, SaveFile *s)
{
	char tmp[MAX_PATH], path[MAX_PATH];
	HANDLE f;
	u32 put = 0;

	if (!saves_path(tmp, folder, "tmp") || !saves_path(path, folder, "sav")) return 0;
	s->magic = SAVES_MAGIC;
	s->version = SAVES_VERSION;
	s->count = 10;
	s->size = PERSIST_ENTRY;
	CreateDirectoryA(SAVES_DIR, 0);
	f = CreateFileA(tmp, 0x40000000 /* GENERIC_WRITE */, 0, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) {
		log_msg("saves: couldn't write %s", tmp);
		return 0;
	}
	if (!WriteFile(f, s, sizeof *s, &put, 0)) put = 0;
	CloseHandle(f);
	if (put != sizeof *s || !MoveFileExA(tmp, path, 3 /* MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED */)) {
		log_msg("saves: couldn't write %s", path);
		return 0;
	}
	return 1;
}

/* save_game's persist.dat write: the custom level's save point goes to its own file instead.
 * save_game has already made it the continue in memory, so a death still restarts there. */
static void ONI_FC set_continue_hook(u32 level, u32 sp, const void *data)
{
	level &= 0xffff;
	if (g_slot < 0 || level != (u32)g_slot || !g_mountedFolder[0]) {
		ONrPersist_SetContinue(level, sp, data);
		return;
	}
	if (sp >= 10) return;
	if (net_active()) {
		log_msg("save point %d: a network game, not kept", (int)sp);
		return;
	}
	for (u32 i = 0; i < PERSIST_ENTRY; i++) g_saves.sp[sp][i] = ((const u8 *)data)[i];
	if (write_saves(g_mountedFolder, &g_saves))
		log_msg("save point %d: saved to " SAVES_DIR "\\%s.sav", (int)sp, g_mountedFolder);
}

/* ONrGame_StartLevel clears the continue, then looks in persist.dat for the save point it was
 * given. Custom Game starts with none there and hands its continue over here. */
static void ONI_FC start_continue_hook(void)
{
	ONrGame_ClearContinue();
	if (!g_pendingSet) return;
	g_pendingSet = 0;
	ONrGame_SetContinue(g_pendingSavePoint, g_pendingContinue);
}

static const u8 g_original[] = { 1, 2, 3, 4, 6, 8, 9, 10, 11, 12, 13, 14, 18, 19 };

static int is_original(u32 level)
{
	for (unsigned i = 0; i < sizeof g_original; i++)
		if (g_original[i] == level) return 1;
	return 0;
}

static int level_playable(u32 level);

/* The stock Load Game list: every level of the game's, AE's numbered ones included, as without Arklite. Not the
 * custom level's slot (no level of the game's), nor an add-on's leftover file without a level (level_playable).
 * Until 2026-12-05 only the original levels were listed here, the AE ones in Custom Game alone: a player of an AE
 * level package (level 32, unlocked by the AE Installer for this very list) reported it gone with Arklite
 * installed and back without it. Custom Game still lists them too, with their save points. */
static u8 ONI_FC load_list_exists_hook(u32 level)
{
	level &= 0xffff;
	if ((int)level == g_slot) return 0;
	if (!is_original(level) && !level_playable(level)) return 0;
	return TMrLevel_Exists(level);
}

/* Mirrors the engine's parser (0x420590): "level<N>_<suffix>.dat". The suffix hash is 0
 * for "Final", otherwise sum((toupper(c) - 0x40) * i), i = 1, 2, ... */
static int parse_level_file(const char *leaf, u32 *level, u32 *hash)
{
	const char *p, *dot = 0;
	u32 n = 0, h = 0, i = 1;

	if (!str_ieq_n(leaf, "level", 5)) return 0;
	p = leaf + 5;
	if (*p < '0' || *p > '9') return 0;
	while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0');
	if (*p++ != '_' || n > 127) return 0;
	for (const char *q = p; *q; q++)
		if (*q == '.') dot = q;
	if (!dot) return 0;
	if (dot - p == 5 && p[0] == 'F' && p[1] == 'i' && p[2] == 'n' && p[3] == 'a' && p[4] == 'l')
		h = 0;
	else
		for (; p < dot; p++, i++) h += (to_upper(*p) - 0x40) * i;
	*level = n;
	*hash = h;
	return 1;
}

/* GameDataFolder\CustomLevels, made when it's missing, maps in it or not, so players see where
 * maps go. Only inside a GameDataFolder that is there. */
static void make_custom_levels_folder(void)
{
	char path[MAX_PATH];

	if (!g_dataDir[0]) return;
	fmt(path, "%sCustomLevels", g_dataDir);
	if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
	if (CreateDirectoryA(path, 0)) log_msg("made %s", path);
	else log_msg("couldn't make %s", path);
}

static void scan_custom_levels(void)
{
	char pattern[MAX_PATH], path[MAX_PATH];
	WIN32_FIND_DATAA fd, ff;
	HANDLE hd, hf;

	g_ncustom = 0;
	make_custom_levels_folder();
	fmt(pattern, "%sCustomLevels\\*", g_dataDir);
	hd = FindFirstFileA(pattern, &fd);
	if (hd == INVALID_HANDLE_VALUE) {
		log_msg("no CustomLevels folder (%s)", pattern);
		return;
	}
	do {
		CustomLevel *cl = &g_custom[g_ncustom];

		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
		if (!str_cpy(cl->folder, sizeof cl->folder, fd.cFileName)) continue;
		cl->nfiles = 0;
		cl->source = 0;
		cl->spawns = -1;

		fmt(path, "%sCustomLevels\\%s\\level*.dat", g_dataDir, cl->folder);
		hf = FindFirstFileA(path, &ff);
		if (hf != INVALID_HANDLE_VALUE) {
			do {
				u32 level, hash;
				if (cl->nfiles == MAX_LEVEL_FILES || str_contains_i(ff.cFileName, "_tools")) continue;
				if (!parse_level_file(ff.cFileName, &level, &hash)) continue;
				if (!str_cpy(cl->files[cl->nfiles], sizeof cl->files[0], ff.cFileName)) continue;
				if (cl->nfiles == 0) cl->source = level;
				cl->hash[cl->nfiles++] = hash;
			} while (FindNextFileA(hf, &ff));
			FindClose(hf);
		}
		if (cl->nfiles == 0) {
			log_msg("CustomLevels\\%s: no level*.dat, skipped", cl->folder);
			continue;
		}

		fmt(path, "%sCustomLevels\\%s\\level.ini", g_dataDir, cl->folder);
		GetPrivateProfileStringA("level", "name", cl->folder, cl->name, sizeof cl->name, path);
		{
			char src[16];
			u32 n = 0;
			GetPrivateProfileStringA("level", "source", "", src, sizeof src, path);
			for (const char *c = src; *c >= '0' && *c <= '9'; c++) n = n * 10 + (*c - '0');
			if (n > 0 && n < 127) cl->source = n;
		}
		log_msg("found \"%s\" in CustomLevels\\%s (%d file(s))", cl->name, cl->folder, cl->nfiles);
		g_ncustom++;
	} while (g_ncustom < MAX_CUSTOM && FindNextFileA(hd, &fd));
	FindClose(hd);
}

/* ---- Mounting ---------------------------------------------------------------------------- */

static int slot_in_use(u32 s)
{
	if (TMgLevelValid[s]) return 1;
	for (u32 i = 0; i < TMgLevelFileCount; i++)
		if ((TMgLevelFiles[i].file_index >> 25) == s) return 1;
	return 0;
}

/* The slot's level files go to slot 127 (never loaded) and the level number is free again */
static void release_slot(u32 s)
{
	for (u32 i = 0; i < TMgLevelFileCount; i++)
		if ((TMgLevelFiles[i].file_index >> 25) == s) TMgLevelFiles[i].file_index = (127u << 25) | 1;
	TMgLevelValid[s] = 0;
}

static int choose_slot(void)
{
	int want = g_forceSlot, taken = 0;

	g_forceSlot = -1;
	if (want >= 20 && want <= 31 && want != g_slot) {
		if (!slot_in_use(want)) {
			if (g_slot >= 0) release_slot(g_slot);
			g_slot = want;
		} else {
			taken = 1;   /* (logged below, with the slot taken instead) */
		}
	}
	/* Below 32 (the wiki reports glitches above 31) and below 40 (persist.dat save slots). */
	if (g_slot < 0)
		for (int s = 31; s >= 20; s--)
			if (!slot_in_use(s)) { g_slot = s; break; }
	/* the host and this PC agree on another slot once it's in (net.c "Level slots") */
	if (taken) log_msg("mount: the host's slot %d is in use here, using %d", want, g_slot);
	return g_slot;
}

/* The table entry for the mount's file number f, or 0 */
static TMtLevelFileEntry *mount_entry(int f, const int *reuse, int nreuse)
{
	TMtLevelFileEntry *e;

	if (f < nreuse) return &TMgLevelFiles[reuse[f]];
	if (TMgLevelFileCount >= TMcLevelFiles_Max) {
		log_msg("mount: level file table full");
		return 0;
	}
	e = &TMgLevelFiles[TMgLevelFileCount];
	e->ref = UUrMemory_Block_New(0x100);
	if (!e->ref) return 0;
	TMgLevelFileCount++;
	return e;
}

/* What keeps the map in CustomLevels\<folder> from being mounted here ("" when nothing does), and the
 * game levels whose textures it names (level.ini [textures] levels). Nothing is changed. */
static int mount_plan(const char *folder, u32 *levels, int *nlevels, char *why, u32 why_size)
{
	char path[MAX_PATH], list[128];

	*nlevels = 0;
	if (why_size) why[0] = 0;
	fmt(path, "%sCustomLevels\\%s\\level.ini", g_dataDir, folder);
	GetPrivateProfileStringA("textures", "levels", "", list, sizeof list, path);
	for (const char *p = list; *p; ) {
		u32 n = 0;

		while (*p >= '0' && *p <= '9') n = n * 10 + (u32)(*p++ - '0');
		while (*p && (*p < '0' || *p > '9')) p++;
		if (!n || n > 126) continue;
		if (*nlevels == MAX_TEXTURE_LEVELS) {
			str_cpy(why, why_size, "it takes textures from too many of the game's levels");
			return 0;
		}
		fmt(path, "%slevel%d_Final.dat", g_dataDir, n);
		if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
			/* a quad with no texture crashes the game while loading */
			char text[160];
			fmt(text, "it needs level%d_Final.dat, which isn't in GameDataFolder", n);   /* (one popup line) */
			str_cpy(why, why_size, text);
			return 0;
		}
		levels[(*nlevels)++] = n;
	}
	return 1;
}

/* dir: a map's folder (ends with '\\'), as custom_game_folder_dir gives it. 1 when it can be mounted
 * here; else why says what's missing (the Host page shows it) */
int custom_game_map_problem(const char *dir, char *why, u32 why_size)
{
	u32 levels[MAX_TEXTURE_LEVELS], n = str_len(dir), from;
	char folder[64];
	int nlevels;

	if (why_size) why[0] = 0;
	if (n < 2) return 1;
	for (from = n - 1; from > 0 && dir[from - 1] != '\\'; from--) ;
	if (n - 1 - from >= sizeof folder) return 1;
	for (u32 i = from; i < n - 1; i++) folder[i - from] = dir[i];
	folder[n - 1 - from] = 0;
	return mount_plan(folder, levels, &nlevels, why, why_size);
}

/* All or nothing: everything that can stop a mount is checked before the slot's files change. A
 * mount that stopped halfway (2026-12-05: Versus naming level 31, which only one install had) left
 * the map before's files in the slot behind the new ones, and the next load of the slot opened
 * them all and crashed (0x44047e). */
static int mount_custom_level(const CustomLevel *cl)
{
	int reuse[MAX_MOUNT_FILES], nreuse = 0, mounted, nlevels, needed;
	u32 levels[MAX_TEXTURE_LEVELS];
	char path[MAX_PATH], why[200];
	u32 s;

	if (!mount_plan(cl->folder, levels, &nlevels, why, sizeof why)) {
		log_msg("mount: CustomLevels\\%s can't be mounted (level.ini's [textures]): %s", cl->folder, why);
		return 0;
	}
	for (int f = 0; f < cl->nfiles; f++) {
		fmt(path, "%sCustomLevels\\%s\\%s", g_dataDir, cl->folder, cl->files[f]);
		if (str_len(path) >= 0xff) {
			log_msg("mount: path too long: %s", path);
			return 0;
		}
	}
	s = choose_slot();
	if ((int)s < 0) {
		log_msg("mount: no free level slot");
		return 0;
	}

	/* Entries left by a previous mount in this slot are reused; the ones still missing are made
	 * now, parked on slot 127 (never loaded) until they're filled in below. */
	for (u32 i = 0; i < TMgLevelFileCount && nreuse < MAX_MOUNT_FILES; i++)
		if ((TMgLevelFiles[i].file_index >> 25) == s) reuse[nreuse++] = i;
	needed = cl->nfiles + nlevels;
	while (nreuse < needed) {
		TMtLevelFileEntry *e = mount_entry(nreuse, reuse, nreuse);
		if (!e) return 0;   /* (the entries made so far stay parked) */
		e->ref[0] = 0;
		e->file_index = (127u << 25) | 1;
		reuse[nreuse++] = (int)(e - TMgLevelFiles);
	}

	for (int f = 0; f < cl->nfiles; f++) {
		TMtLevelFileEntry *e = &TMgLevelFiles[reuse[f]];

		fmt(path, "%sCustomLevels\\%s\\%s", g_dataDir, cl->folder, cl->files[f]);
		str_cpy(e->ref, 0x100, path);
		e->file_index = (((cl->hash[f] & 0xffffff) | (s << 24)) << 1) | 1;
		log_msg("mount: slot %d <- %s (index 0x%08x)", s, path, e->file_index);
	}
	mounted = cl->nfiles;

	/* The game levels whose textures the map names. Each gets an index of its own: a file's
	 * index says which file an instance is in, and these would all have the same suffix hash. */
	g_ntextureRefs = 0;
	for (int t = 0; t < nlevels; t++) {
		TMtLevelFileEntry *e = &TMgLevelFiles[reuse[mounted]];
		u32 n = levels[t];

		fmt(path, "%slevel%d_Final.dat", g_dataDir, n);
		str_cpy(e->ref, 0x100, path);
		e->file_index = ((((0xa70000u + n) & 0xffffff) | (s << 24)) << 1) | 1;
		g_textureRefs[g_ntextureRefs++] = e->ref;
		mounted++;
		log_msg("mount: slot %d <- textures of %s (index 0x%08x)", s, path, e->file_index);
	}

	/* Leftover entries from a bigger previous level: park them on slot 127, never loaded. */
	for (int f = mounted; f < nreuse; f++)
		TMgLevelFiles[reuse[f]].file_index = (127u << 25) | 1;

	TMgLevelValid[s] = 1;
	fmt(g_mountedIni, "%sCustomLevels\\%s\\level.ini", g_dataDir, cl->folder);
	fmt(g_mountedDir, "%sCustomLevels\\%s\\", g_dataDir, cl->folder);
	str_cpy(g_mountedFolder, sizeof g_mountedFolder, cl->folder);
	str_cpy(g_mountedName, sizeof g_mountedName, cl->name);
	{
		int n = load_saves(cl->folder, &g_saves);
		if (n) log_msg("mount: %d save point(s) in " SAVES_DIR "\\%s.sav", n, cl->folder);
	}

	fmt(path, "%sCustomLevels\\%s\\IGMD", g_dataDir, cl->folder);
	if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
		fmt(g_mountedIgmd, "CustomLevels\\%s\\IGMD\\%%s", cl->folder);
	else
		str_cpy(g_mountedIgmd, sizeof g_mountedIgmd, "IGMD\\%s");
	log_msg("mount: scripts from %s", g_mountedIgmd);
	return 1;
}

/* A game level lending its textures: everything else in it goes before the engine resolves
 * anything. An instance with no data is skipped everywhere (TMiGame_InstanceFile_PrepareForMemory,
 * the callbacks, the tag loops), and with no name it can't be looked up. */
static void textures_only(char *ref, void *file)
{
	u32 n = TMmFile_InstanceCount(file), names = TMmFile_NameCount(file), kept = 0, named = 0;
	u32 *desc = TMmFile_Descriptors(file), *name = TMmFile_Names(file);

	for (u32 k = 0; k < n; k++) {
		u32 *d = desc + k * 5, tag = TMmTemplate_Tag(d[0]);
		if (tag != TAG_TXMP && tag != TAG_TXAN) d[1] = 0;
		else if (d[1]) kept++;
	}
	for (u32 k = 0; k < names; k++)
		if (desc[name[k * 2] * 5 + 1]) {
			name[named * 2] = name[k * 2];
			name[named * 2 + 1] = name[k * 2 + 1];
			named++;
		}
	TMmFile_NameCount(file) = named;
	log_msg("open: %s: %u textures of %u instances, %u by name", ref, kept, n, named);
}

/* The engine opens a level's files (TMrLevel_Load) before its scripts (0x50fe50, from the
 * level load 0x5059d0), so the level being opened decides where its scripts come from. Any
 * other level, however it was started (Load Game, New Game, the pause menu), gets IGMD again;
 * the custom level's folder would have no scripts for it, or a custom copy's (level 1's
 * EnvWarehouse: without the stock script, Konoko stays in Combat Training).
 *
 * A mounted file was built for another level number, so its instance headers carry that
 * number's file index. Rewrite them to the slot's index before the engine resolves them. */
static u16 ONI_FC open_level_file_hook(char *ref, void **out)
{
	u16 error;

	ref = level0_swap_ref(ref);
	{	/* the loading popup's file line and bar (net.c "What the loading popup says") */
		u32 slot = 0, n = 0;
		for (u32 i = 0; i < TMgLevelFileCount; i++)
			if (TMgLevelFiles[i].ref == ref) { slot = TMgLevelFiles[i].file_index >> 25; break; }
		if (slot)
			for (u32 i = 0; i < TMgLevelFileCount; i++)
				if ((TMgLevelFiles[i].file_index >> 25) == slot) n++;
		net_load_file(ref, n);
	}
	error = TMrLevel_OpenFile(ref, out);

	if (g_slot < 0) return error;
	for (u32 i = 0; i < TMgLevelFileCount; i++) {
		u32 slot = TMgLevelFiles[i].file_index >> 25;
		if (TMgLevelFiles[i].ref != ref || slot == 0) continue;
		g_loadingSlot = slot;
		if (slot != (u32)g_slot) {
			str_cpy(g_igmdFormat, sizeof g_igmdFormat, "IGMD\\%s");
			break;
		}
		str_cpy(g_igmdFormat, sizeof g_igmdFormat, g_mountedIgmd);
		if (error || !*out) break;

		for (int t = 0; t < g_ntextureRefs; t++)
			if (g_textureRefs[t] == ref) textures_only(ref, *out);

		u32 index = TMgLevelFiles[i].file_index, n = TMmFile_InstanceCount(*out), fixed = 0;
		u32 *desc = TMmFile_Descriptors(*out);
		for (u32 k = 0; k < n; k++, desc += 5) {
			if ((desc[4] & 2) || !desc[1]) continue;
			u32 *level_id = (u32 *)(desc[1] - 4);
			if ((*level_id & 1) && *level_id != index) { *level_id = index; fixed++; }
		}
		log_msg("open: %s: %u instances, %u level ids set to 0x%08x", ref, n, fixed, index);
		break;
	}
	return error;
}

const char *custom_game_level_ini(u32 level)
{
	return g_slot >= 0 && level == (u32)g_slot && g_mountedIni[0] ? g_mountedIni : 0;
}

const char *custom_game_level_dir(u32 level)
{
	return custom_game_level_ini(level) ? g_mountedDir : 0;
}

const char *custom_game_level_folder(u32 level)
{
	return custom_game_level_ini(level) ? g_mountedFolder : 0;
}

u32 custom_game_debug_spawn(void)
{
	const char *folder = custom_game_level_folder(g_loadingSlot);   /* not current yet while spawning */
	if (!g_autostartSpawn || !folder || net_active()) return 0;
	return str_ieq_n(folder, g_spawnFolder, sizeof g_spawnFolder) ? g_autostartSpawn : 0;
}

const char *custom_game_level_name(u32 level)
{
	return custom_game_level_ini(level) ? g_mountedName : 0;
}

static int find_folder(const char *folder)
{
	for (int i = 0; i < g_ncustom; i++)
		if (str_ieq_n(g_custom[i].folder, folder, sizeof g_custom[i].folder)) return i;
	return -1;
}

int custom_game_has_folder(const char *folder)
{
	scan_custom_levels();
	return find_folder(folder) >= 0;
}

int custom_game_folder_dir(const char *folder, char *out, u32 size)
{
	int i;
	scan_custom_levels();
	if ((i = find_folder(folder)) < 0 || str_len(g_dataDir) + str_len(g_custom[i].folder) + 16 > size) return 0;
	fmt(out, "%sCustomLevels\\%s\\", g_dataDir, g_custom[i].folder);
	return 1;
}

/* CustomLevels\<folder>\, there or not yet (net.c downloads a host's map into it) */
int custom_game_folder_path(const char *folder, char *out, u32 size)
{
	if (str_len(g_dataDir) + str_len(folder) + 16 > size) return 0;
	fmt(out, "%sCustomLevels\\%s\\", g_dataDir, folder);
	return 1;
}

/* CustomLevels\<folder> mounted in the custom level's slot, before the engine opens it: the
 * mounted folder again when its files changed on disk (net.c downloaded the host's version), or
 * the host's other map when the host turned out to be on that one */
int custom_game_mount_folder(u32 level, const char *folder)
{
	char want[64];
	int i;

	if (!custom_game_level_ini(level)) return 0;
	str_cpy(want, sizeof want, folder);   /* (folder may be g_mountedFolder, which the mount writes) */
	scan_custom_levels();
	if ((i = find_folder(want)) >= 0) {
		u32 n = str_len(want);
		int changed = str_len(g_mountedFolder) == n && str_ieq_n(g_mountedFolder, want, n);   /* (a remount: new files) */
		if (!mount_custom_level(&g_custom[i])) return 0;
		music_scripts_folder(want, changed);
		return 1;
	}
	log_msg("remount: CustomLevels\\%s has no level files", want);
	return 0;
}

int custom_game_remount(u32 level)
{
	return custom_game_mount_folder(level, g_mountedFolder);
}

/* Level slots (net.c "Level slots"): bit s (20..31) set when a custom map can be mounted in level s
 * here: nothing is there, or this PC's own custom map is (it moves) */
u32 custom_game_free_slots(void)
{
	u32 mask = 0;
	for (u32 s = 20; s <= 31; s++)
		if (!slot_in_use(s) || ((int)s == g_slot && g_mountedFolder[0])) mask |= 1u << s;
	return mask;
}

/* The mounted custom map in level slot `level` instead (before the engine loads it there): 1 done
 * or already there, 0 not possible (no custom map mounted, or that slot is taken here) */
int custom_game_move_slot(u32 level)
{
	char folder[64];
	int i, from = g_slot;

	if (g_slot < 0 || !g_mountedFolder[0]) return 0;
	if ((int)level == g_slot) return 1;
	if (level < 20 || level > 31 || slot_in_use(level)) return 0;
	str_cpy(folder, sizeof folder, g_mountedFolder);
	scan_custom_levels();
	if ((i = find_folder(folder)) < 0) return 0;
	release_slot((u32)g_slot);
	g_slot = (int)level;
	if (!mount_custom_level(&g_custom[i])) {
		g_mountedIni[0] = g_mountedFolder[0] = 0;
		log_msg("mount: moving CustomLevels\\%s from slot %d to %d failed", folder, from, (int)level);
		return 0;
	}
	log_msg("mount: CustomLevels\\%s moved from slot %d to %d", folder, from, (int)level);
	return 1;
}

/* ---- Player spawns ------------------------------------------------------------------------ */

/* Player-flagged CHAR objects in a level file, without loading it. The objects of each type are
 * in a BINA instance named "CJBO<type>" (BINACJBOCharacter for CHAR), whose data in the .dat is
 * {size, offset in the .raw}. There: "OBJC" tag, size, version, then one object after another
 * ({u32 size; tag "CHAR" (stored "RAHC"); id; flags; position; rotation; CHAR's flags with bit 0
 * IsPlayer ...}) until a size of 0. */
static int read_at(HANDLE f, u32 offset, void *buf, u32 n)
{
	u32 got;
	return SetFilePointer(f, (int)offset, 0, 0) == offset && ReadFile(f, buf, n, &got, 0) && got == n;
}

static int count_spawns_file(const char *dat)
{
	HANDLE f = CreateFileA(dat, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	u32 head[16], bina[2] = { 0, 0 }, ninst, data_at, names_at, names_size;
	u8 *buf = 0;
	char raw[MAX_PATH];
	int found = 0, spawns = 0;

	if (f == INVALID_HANDLE_VALUE) return 0;
	if (!read_at(f, 0, head, sizeof head)) goto done;
	ninst = head[5];
	data_at = head[8];
	names_at = head[10];
	names_size = head[11];
	if (ninst > 0x100000 || names_size > 0x4000000) goto done;
	buf = VirtualAlloc(0, ninst * 20 + names_size + 1, 0x3000, 4);
	if (!buf || !read_at(f, 0x40, buf, ninst * 20) || !read_at(f, names_at, buf + ninst * 20, names_size)) goto done;
	buf[ninst * 20 + names_size] = 0;
	for (u32 i = 0; i < ninst && !found; i++) {
		const u32 *d = (const u32 *)(buf + i * 20);   /* tag, data offset, name offset, size, flags */
		if (d[0] != 0x42494e41 /* BINA */ || (d[4] & 1) || d[2] >= names_size) continue;
		const char *name = (const char *)buf + ninst * 20 + d[2];
		if (str_len(name) == 17 && str_ieq_n(name, "BINACJBOCharacter", 17))
			found = read_at(f, data_at + d[1], bina, sizeof bina);
	}
done:
	if (buf) VirtualFree(buf, 0, 0x8000 /* MEM_RELEASE */);
	CloseHandle(f);
	if (!found || bina[0] < 12 || bina[0] > 0x1000000) return 0;

	/* levelN_X.dat -> levelN_X.raw */
	if (!str_cpy(raw, sizeof raw, dat) || str_len(raw) < 4) return 0;
	str_cpy(raw + str_len(raw) - 3, 4, "raw");
	f = CreateFileA(raw, 0x80000000, 3, 0, 3, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) return 0;
	buf = VirtualAlloc(0, bina[0], 0x3000, 4);
	if (buf && read_at(f, bina[1], buf, bina[0])) {
		for (u32 at = 12; at + 0x2c <= bina[0];) {
			u32 size = *(u32 *)(buf + at);
			if (!size) break;
			if (*(u32 *)(buf + at + 4) == 0x43484152 /* CHAR */ && (*(u32 *)(buf + at + 0x28) & 1)) spawns++;
			at += 4 + size;
		}
	}
	if (buf) VirtualFree(buf, 0, 0x8000);
	CloseHandle(f);
	return spawns;
}

static int custom_spawns(CustomLevel *cl)
{
	char path[MAX_PATH];

	if (cl->spawns >= 0) return cl->spawns;
	cl->spawns = 0;
	for (int f = 0; f < cl->nfiles; f++) {
		fmt(path, "%sCustomLevels\\%s\\%s", g_dataDir, cl->folder, cl->files[f]);
		if (str_len(path) > 4 && str_ieq_n(path + str_len(path) - 4, ".dat", 4)) cl->spawns += count_spawns_file(path);
	}
	log_msg("CustomLevels\\%s: %d player spawn(s)", cl->folder, cl->spawns);
	return cl->spawns;
}

/* /callvote map (net.c): the CustomLevels map `what` names: its folder's name or its level.ini name
 * whole (any case), else the one map whose folder or name starts with it. 1: found (folder, name
 * and spawns filled), 0: none, -1: more than one starts with it (name: the first, name2 the second,
 * for the answer) */
int custom_game_find_map(const char *what, char *folder, u32 fsize, char *name, u32 nsize, char *name2, u32 n2size,
                         int *spawns)
{
	u32 n = str_len(what);
	int pick = -1, other = -1, count = 0;

	scan_custom_levels();
	if (!n) return 0;
	for (int pass = 0; pass < 2 && pick < 0; pass++)   /* the folder whole, then the name whole */
		for (int i = 0; i < g_ncustom && pick < 0; i++) {
			const char *s = pass ? g_custom[i].name : g_custom[i].folder;
			if (str_len(s) == n && str_ieq_n(s, what, n)) pick = i;
		}
	if (pick < 0)
		for (int i = 0; i < g_ncustom; i++)
			if (str_ieq_n(g_custom[i].folder, what, n) || str_ieq_n(g_custom[i].name, what, n)) {
				if (count++) { if (other < 0) other = i; }
				else pick = i;
			}
	if (pick < 0) return 0;
	str_cpy(folder, fsize, g_custom[pick].folder);
	str_cpy(name, nsize, g_custom[pick].name);
	if (count > 1) {
		str_cpy(name2, n2size, g_custom[other].name);
		return -1;
	}
	*spawns = custom_spawns(&g_custom[pick]);
	return 1;
}

/* ---- The host's multiplayer maps (the F1 screen's Call Vote page, net.c "Map list for votes") ---- *
 * Every CustomLevels map with 2 or more player spawn points, as custom_game_find_map would take it
 * for /callvote map (its folder, its level.ini name), sorted by name. Counting spawns reads each
 * map's files, too slow for a frame in a match, so a thread of its own does it, with its own copy
 * of the folder scan (g_custom is the main thread's), and the main thread takes the list when it's
 * done. Looked for again on request once the last look is MPMAPS_STALE_MS old. */
#define MPMAPS_STALE_MS 10000
static NetMapEntry g_mpWork[NET_VOTE_MAPS_MAX], g_mpMaps[NET_VOTE_MAPS_MAX];
static int g_mpWorkN, g_mpN = -1;
static volatile int g_mpBusy, g_mpDone;
static u32 g_mpSerial, g_mpAt;

__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) u32 WINAPI GetTickCount(void);

static int name_before_ci(const char *a, const char *b)
{
	for (; *a && to_upper(*a) == to_upper(*b); a++, b++) {}
	return to_upper(*a) < to_upper(*b);
}

static u32 WINAPI mp_maps_thread(void *arg)
{
	char pattern[MAX_PATH], path[MAX_PATH], name[96];
	WIN32_FIND_DATAA fd, ff;
	HANDLE hd, hf;
	(void)arg;

	g_mpWorkN = 0;
	fmt(pattern, "%sCustomLevels\\*", g_dataDir);
	hd = g_dataDir[0] ? FindFirstFileA(pattern, &fd) : INVALID_HANDLE_VALUE;
	if (hd != INVALID_HANDLE_VALUE) {
		do {
			NetMapEntry *e = &g_mpWork[g_mpWorkN];
			int files = 0, spawns = 0;
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
			if (!str_cpy(e->folder, sizeof e->folder, fd.cFileName)) continue;   /* (scan_custom_levels skips it too) */
			fmt(path, "%sCustomLevels\\%s\\level*.dat", g_dataDir, e->folder);
			if ((hf = FindFirstFileA(path, &ff)) != INVALID_HANDLE_VALUE) {   /* custom_spawns' files: scan_custom_levels' */
				do {
					u32 level, hash;
					char dat[MAX_PATH];
					if (files == MAX_LEVEL_FILES || str_contains_i(ff.cFileName, "_tools")) continue;
					if (!parse_level_file(ff.cFileName, &level, &hash)) continue;
					if (str_len(ff.cFileName) >= sizeof g_custom[0].files[0]) continue;
					files++;
					fmt(dat, "%sCustomLevels\\%s\\%s", g_dataDir, e->folder, ff.cFileName);
					if (str_len(dat) > 4 && str_ieq_n(dat + str_len(dat) - 4, ".dat", 4)) spawns += count_spawns_file(dat);
				} while (FindNextFileA(hf, &ff));
				FindClose(hf);
			}
			if (!files || spawns < 2) continue;
			fmt(path, "%sCustomLevels\\%s\\level.ini", g_dataDir, e->folder);
			GetPrivateProfileStringA("level", "name", e->folder, name, sizeof name, path);
			str_cpy(e->name, sizeof e->name, name);
			e->spawns = (u32)spawns;
			g_mpWorkN++;
		} while (g_mpWorkN < NET_VOTE_MAPS_MAX && FindNextFileA(hd, &fd));
		FindClose(hd);
	}
	for (int i = 1; i < g_mpWorkN; i++)   /* by name */
		for (int j = i; j > 0 && name_before_ci(g_mpWork[j].name, g_mpWork[j - 1].name); j--) {
			NetMapEntry t = g_mpWork[j];
			g_mpWork[j] = g_mpWork[j - 1];
			g_mpWork[j - 1] = t;
		}
	__atomic_store_n(&g_mpDone, 1, __ATOMIC_SEQ_CST);
	__atomic_store_n(&g_mpBusy, 0, __ATOMIC_SEQ_CST);
	return 0;
}

int custom_game_mp_maps(const NetMapEntry **maps, u32 *serial, int refresh)
{
	u32 now = GetTickCount();

	if (__atomic_load_n(&g_mpDone, __ATOMIC_SEQ_CST)) {
		g_mpDone = 0;
		int same = g_mpN == g_mpWorkN;
		for (int i = 0; same && i < g_mpWorkN; i++)
			same = g_mpMaps[i].spawns == g_mpWork[i].spawns && str_len(g_mpMaps[i].folder) == str_len(g_mpWork[i].folder) &&
			       str_ieq_n(g_mpMaps[i].folder, g_mpWork[i].folder, sizeof g_mpWork[i].folder) &&
			       str_len(g_mpMaps[i].name) == str_len(g_mpWork[i].name) && str_ieq_n(g_mpMaps[i].name, g_mpWork[i].name, sizeof g_mpWork[i].name);
		if (!same) {
			for (int i = 0; i < g_mpWorkN; i++) g_mpMaps[i] = g_mpWork[i];
			g_mpN = g_mpWorkN;
			g_mpSerial++;
			log_msg("multiplayer maps: %d in CustomLevels (2 or more player spawns)", g_mpN);
		}
		g_mpAt = now | 1;
	}
	if (!g_mpBusy && (!g_mpAt || (refresh && now - g_mpAt >= MPMAPS_STALE_MS))) {
		HANDLE t;
		g_mpBusy = 1;
		if ((t = CreateThread(0, 0x20000, mp_maps_thread, 0, 0, 0))) CloseHandle(t);
		else {
			g_mpBusy = 0;
			g_mpAt = now | 1;
			if (g_mpN < 0) g_mpN = 0;
			log_msg("multiplayer maps: no thread to look for them");
		}
	}
	*maps = g_mpMaps;
	*serial = g_mpSerial;
	return g_mpN;
}

/* A numbered level installed the classic way: its files in the engine's table */
static int level_spawns(u32 level)
{
	int n = 0;
	for (u32 i = 0; i < TMgLevelFileCount; i++) {
		const char *ref = TMgLevelFiles[i].ref;
		u32 len = ref ? str_len(ref) : 0;
		if ((TMgLevelFiles[i].file_index >> 25) == level && len > 4 && str_ieq_n(ref + len - 4, ".dat", 4))
			n += count_spawns_file(ref);
	}
	return n;
}

/* A .dat holds an instance of the tag: its template table (after the instance and name
 * descriptors) lists every tag with a count */
static int file_has_tag(const char *dat, u32 tag)
{
	HANDLE f = CreateFileA(dat, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	u32 head[16], t[4 * 128], ntemp, at;
	int found = 0;

	if (f == INVALID_HANDLE_VALUE) return 0;
	if (read_at(f, 0, head, sizeof head) && head[5] <= 0x100000 && head[6] <= 0x100000) {
		ntemp = head[7];
		at = 0x40 + head[5] * 20 + head[6] * 8;
		if (ntemp > 128) found = 1;   /* (more kinds than any level has: not a leftover, whatever it is) */
		else if (read_at(f, at, t, ntemp * 16))
			for (u32 k = 0; k < ntemp && !found; k++) found = t[k * 4 + 2] == tag && t[k * 4 + 3];
	}
	CloseHandle(f);
	return found;
}

/* A numbered level can be started: one of its files has the level (ONLV). An AE add-on for a
 * level that isn't installed leaves a file with only its own pieces (Omega Tournament's extra
 * music: one texture in level 31), and starting that crashed Oni (2026-11-21). */
static int level_playable(u32 level)
{
	for (u32 i = 0; i < TMgLevelFileCount; i++) {
		const char *ref = TMgLevelFiles[i].ref;
		u32 len = ref ? str_len(ref) : 0;
		if ((TMgLevelFiles[i].file_index >> 25) == level && len > 4 && str_ieq_n(ref + len - 4, ".dat", 4) &&
		    file_has_tag(ref, 0x4f4e4c56 /* ONLV */))
			return 1;
	}
	return 0;
}

/* ---- Host and Solo: the level list (the Load Game dialog 0x97) ------------------------------- */

#define SEL_HOST        0x10000   /* with the list's item data: the level is to be hosted */
#define SEL_JOIN        0x20000   /* the host's level, joined */
#define SEL_TAB         0x80000   /* no level: another page's tab (| CG_PAGE_*) */
/* A custom level's rows: ITEM_CUSTOM + index (< 0x1000), a numbered level's its number (< 127),
 * and in bits 12-15 where it starts: 0 its beginning, otherwise save point (n - 1) */
#define SEL_INDEX(d)    ((d) & 0xfff)
#define SEL_SP(d)       (((d) >> 12) & 0xf)
#define SEL_AT_SP(sp)   (((u32)(sp) + 1) << 12)
#define MAX_ROWS        (MAX_CUSTOM * 2 + 127)
#define ROW_TEXT_W      345       /* the list's 375 px less its scroll bar and margins */
enum { ID_PLAY = 1, ID_BACK = 2, ID_LIST = 100 };

static WMtWindow *g_lb;
static int  g_page;                 /* CG_PAGE_HOST or CG_PAGE_SOLO */
static char g_rowName[MAX_ROWS][96];
static u8   g_rowBlue[MAX_ROWS];    /* a map a network game can be hosted on (2+ spawns): its row is blue */
static int  g_nrows;

static void add_row(const char *name, u32 data, int blue)
{
	char fit[128];
	u32 index;

	if (g_nrows >= MAX_ROWS) return;
	/* As in the Load Game list (0x46e7e0): SetItemData takes p1 = data, p2 = index. */
	ui_fit(fit, sizeof fit, name, ROW_TEXT_W);
	index = WMrMessage_Send(g_lb, LBcMessage_AddString, (u32)fit, 0);
	WMrMessage_Send(g_lb, LBcMessage_SetItemData, data, index);
	str_cpy(g_rowName[g_nrows], sizeof g_rowName[0], name);
	g_rowBlue[g_nrows] = (u8)(blue != 0);
	g_nrows++;
}

/* A level's save points under its row, as the stock Load Game lists a level's (0x4be9d0): the
 * continue's name, from 1 (0 is the level's beginning, its own row) or from `first` */
static void add_save_rows(u32 data, int first, const u8 *(*entry)(u32 key, int sp), u32 key)
{
	char label[96];

	for (int sp = first; sp < 10; sp++) {
		const u8 *c = entry(key, sp);
		char name[64];
		const char *n = name;
		if (!c || !(c[0x40] & CONTINUE_VALID)) continue;
		for (int i = 0; i < 63; i++) name[i] = (char)c[i];
		name[63] = 0;
		while (*n == ' ') n++;
		if (*n) fmt(label, "    %s", n);
		else fmt(label, "    Save Point %d", sp);
		add_row(label, data + SEL_AT_SP(sp), 0);   /* (a save point: not hostable) */
	}
}

static const u8 *list_save_entry(u32 unused, int sp) { (void)unused; return g_listSaves.sp[sp]; }
static const u8 *persist_save_entry(u32 level, int sp) { return level < 40 ? persist_entry(level, (u32)sp) : 0; }

static int selected_row(void)
{
	int row = g_lb ? (int)WMrMessage_Send(g_lb, LBcMessage_GetSelection, 0, 0) : -1;
	return row >= 0 && row < g_nrows ? row : -1;
}

static u32 row_data(int row)
{
	return WMrMessage_Send(g_lb, LBcMessage_GetItemData, 0, (u32)row) & 0xffff;
}

/* Map i of the Host dialog's Map dropdown (the Host page's rows, all hostable): its folder, what a
 * joiner downloads (the Host dialog says how much); 0: an original level */
static int host_map_dir(int i, char *out, u32 size)
{
	u32 data;

	if (i < 0 || i >= g_nrows) return 0;
	data = SEL_INDEX(row_data(i));
	if (data < ITEM_CUSTOM || data - ITEM_CUSTOM >= (u32)g_ncustom || size < MAX_PATH) return 0;
	fmt(out, "%sCustomLevels\\%s\\", g_dataDir, g_custom[data - ITEM_CUSTOM].folder);
	return 1;
}

/* The page tabs on top; under them the stock frame and list moved down, Play (Solo) or Host (Host)
 * and Back where the stock Load Game has its buttons. Host lists only the maps a network game can
 * be hosted on (no save points: a network game starts at the level's beginning); Solo every level
 * with its save points. */
static void fill_level_list(WMtWindow *dialog, int page)
{
	WMtWindow *play = WMrDialog_GetItemByID(dialog, ID_PLAY);
	WMtWindow *back = WMrDialog_GetItemByID(dialog, ID_BACK);
	WMtWindow *outline = 0;
	u8 listed[127] = { 0 };
	char label[192];   /* (a name, 96, and its folder, 64) */
	int host = page == CG_PAGE_HOST;

	g_lb = WMrDialog_GetItemByID(dialog, ID_LIST);
	g_page = page;
	g_nrows = 0;
	for (WMtWindow *w = WIN_FIRSTCHILD(dialog); w; w = WIN_NEXT(w))
		if (WIN_X(w) == 120 && WIN_Y(w) == 10) outline = w;
	if (!g_lb || !play || !back) {
		log_msg("custom game: the Load Game dialog's list or buttons are missing");
		g_lb = 0;
		return;
	}

	/* New windows go right after the list in the drawing order, before the outline frame,
	 * whose translucent fill would dim them. Buttons stay 130x40 (stock Load at 120, Cancel at 410). */
	ui_page_tabs(dialog, g_lb, back, page);
	if (outline) ui_set_frame(outline, 120, 52, 420, 362);
	ui_list_set_frame(g_lb, 140, 72, 375, 324);
	WIN_STYLE(g_lb) |= LBcStyle_OwnerDraw;   /* rows drawn by custom_game_proc */
	ui_set_text(play, host ? "Host" : "Play");
	ui_set_text(back, "Back");

	scan_custom_levels();
	/* ARKLITE_JOIN with ARKLITE_AUTOSTART naming a map this PC doesn't have: the host's map from the
	 * host first, as Join's Play gets it (net_join_fetch_host_map; user, 2026-11-27), then started */
	if (g_autostart[0] && find_folder(g_autostart) < 0) {
		char got[64];
		if (net_join_fetch_host_map(got, sizeof got)) {
			scan_custom_levels();
			if (find_folder(got) >= 0) {
				log_msg("autostart: CustomLevels\\%s came from the host", got);
				str_cpy(g_autostart, sizeof g_autostart, got);
			} else {
				log_msg("autostart: the host's map %s came without a level*.dat", got);
			}
		}
	}
	for (int i = 0; i < g_ncustom; i++) {
		int multi = custom_spawns(&g_custom[i]) >= 2;
		if (host && !multi) continue;
		/* Two maps of one name (a copied folder, an old download) say which folder each is */
		int twin = 0;
		for (int j = 0; j < g_ncustom && !twin; j++)
			twin = j != i && str_ieq_n(g_custom[j].name, g_custom[i].name, sizeof g_custom[i].name);
		if (twin) fmt(label, "%s (%s)", g_custom[i].name, g_custom[i].folder);
		else str_cpy(label, sizeof label, g_custom[i].name);
		add_row(label, ITEM_CUSTOM + i, multi);
		if (host) continue;

		/* Under it, where else it can start: a copy of level 1 its Combat Training (save point 0;
		 * the level's row is the Warehouse, save point 1), then its own save points, as the stock
		 * Load Game lists a level's. */
		if (g_custom[i].source == 1) add_row("    Combat Training", ITEM_CUSTOM + i + SEL_AT_SP(0), 0);
		if (load_saves(g_custom[i].folder, &g_listSaves))
			add_save_rows(ITEM_CUSTOM + i, g_custom[i].source == 1 ? 2 : 1, list_save_entry, 0);
	}

	/* Non-original levels installed the classic way (numbered files in GameDataFolder). */
	u16 nld = TMrInstance_GetTagCount(TMcTag_ONLD);
	for (u32 k = 0; k < nld; k++) {
		u8 *onld;
		if (TMrInstance_GetDataPtr_ByNumber(TMcTag_ONLD, k, (void **)&onld) != 0) break;
		u32 level = *(u16 *)onld;
		if (level >= 127 || listed[level] || !TMgLevelValid[level] || is_original(level) || (int)level == g_slot) continue;
		listed[level] = 1;
		if (!level_playable(level)) {
			log_msg("level list: level %d (%s) has no level in its files (an add-on without its level?): not listed", level,
			        (char *)(onld + 4));
			continue;
		}
		int multi = level_spawns(level) >= 2;
		if (host && !multi) continue;
		fmt(label, "%s (level %d)", (char *)(onld + 4), level);
		add_row(label, level, multi);
		if (!host) add_save_rows(level, 1, persist_save_entry, level);   /* its saves: persist.dat, the engine's */
	}
	for (u32 level = 1; level < 127; level++) {
		if (listed[level] || !TMgLevelValid[level] || is_original(level) || (int)level == g_slot) continue;
		if (!level_playable(level)) {
			log_msg("level list: level %d has no level in its files (an add-on without its level?): not listed", level);
			continue;
		}
		int multi = level_spawns(level) >= 2;
		if (host && !multi) continue;
		fmt(label, "Level %d", level);
		add_row(label, level, multi);
		if (!host) add_save_rows(level, 1, persist_save_entry, level);
	}

	if (g_nrows == 0) add_row(host ? "(no multiplayer maps found: they need 2 player spawns)" : "(no custom levels found)", 0, 0);
	WMrWindow_SetFocus(g_lb);

	if (g_autostart[0]) {
		int found = 0;
		for (int i = 0; i < g_ncustom && !found; i++)
			if (str_ieq_n(g_custom[i].folder, g_autostart, sizeof g_autostart)) {
				if (g_autostartSavePoint >= 0)
					log_msg("autostart: %s (save point %d)", g_custom[i].folder, g_autostartSavePoint);
				else
					log_msg("autostart: %s", g_custom[i].folder);
				g_startSavePoint = g_autostartSavePoint;
				WMrDialog_ModalEnd(dialog, ITEM_CUSTOM + i);
				found = 1;
			}
		if (!found) {
			log_msg("autostart: no level in CustomLevels\\%s", g_autostart);
			if (net_dedicated_host()) server_print("There's no map in CustomLevels\\%s. Pick one in Custom Game, or close Oni and give the folder's name.", g_autostart);
		}
		g_autostart[0] = 0;
	}
}

static u8 ONI_FC custom_game_proc(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	u32 id = p1 & 0xffff, code = p1 >> 16;

	if (msg == WMcMessage_InitDialog) {
		fill_level_list(dialog, g_page);
		return 1;
	}
	if (msg == LBcMessage_DrawRow && id == ID_LIST && p2) {   /* multiplayer maps in blue, as before the tabs */
		u32 row = *(u32 *)(p2 + 0xc);
		return ui_list_draw_row(p2, row < (u32)g_nrows && g_rowBlue[row] ? UI_BLUE : UI_ORANGE);
	}
	if (msg != WMcMessage_Command) return 0;

	if (code == WMcNotify_Click) {
		int page = ui_page_tab(dialog, id, g_page);
		if (page >= 0) {
			WMrDialog_ModalEnd(dialog, SEL_TAB | (u32)page);
			return 1;
		}
	}
	if ((id == ID_PLAY && code == WMcNotify_Click) || (id == ID_LIST && code == WMcNotify_DoubleClick)) {
		int row = selected_row();
		u32 data = row >= 0 ? row_data(row) : 0xffff;
		log_msg("custom game: %s item data 0x%x", g_page == CG_PAGE_HOST ? "host" : "play", data);
		if (data == 0 || data == 0xffff) return 1;
		if (g_page != CG_PAGE_HOST) {
			WMrDialog_ModalEnd(dialog, data);
		} else {
			/* the Host dialog (no tabs there): its Map dropdown holds this page's maps, this one
			 * shown first; Cancel comes back here */
			static const char *names[MAX_ROWS];
			int chosen;
			for (int r = 0; r < g_nrows; r++) names[r] = g_rowName[r];
			chosen = mp_menu_host(names, g_nrows, row, host_map_dir);
			if (chosen >= 0 && (chosen & MPMENU_HOST_4GB)) {   /* OK in the 4GB popup (oni_4gb.c) */
				u32 index;
				chosen &= ~MPMENU_HOST_4GB;
				index = SEL_INDEX(row_data(chosen));
				if (mp_menu_host_4gb(index >= ITEM_CUSTOM ? g_custom[index - ITEM_CUSTOM].folder : "",
				                     index >= ITEM_CUSTOM ? 0 : index)) {
					WMrDialog_ModalEnd(dialog, 0);   /* (Back: the main menu, where Oni closes) */
					return 1;
				}
			}
			if (chosen >= 0) WMrDialog_ModalEnd(dialog, row_data(chosen) | SEL_HOST);
		}
	} else if (id == ID_BACK && code == WMcNotify_Click) {
		WMrDialog_ModalEnd(dialog, 0);
	}
	return 1;
}

/* The Host or Solo page: the item data of the level to start (| SEL_HOST), SEL_TAB | page for
 * another page, 0 for Back */
static u32 run_level_list(int page)
{
	u32 selection = 0;

	g_page = page;
	WMrDialog_ModalBegin(WMcDialogID_LoadGame, 0, custom_game_proc, 0, &selection);
	g_lb = 0;
	return selection;
}

/* ---- Main menu ------------------------------------------------------------------------------- */

static void add_custom_game_button(WMtWindow *dialog)
{
	WMtWindow *load = WMrDialog_GetItemByID(dialog, 101);
	WMtWindow *first = WMrDialog_GetItemByID(dialog, 100);
	WMtWindow *button;
	int y0, old_step, new_step, new_y0;

	if (WMrDialog_GetItemByID(dialog, ID_CUSTOM_GAME)) return;
	if (!load || !first) {
		log_msg("main menu: New Game/Load Game buttons not found");
		return;
	}

	/* Squeeze the button rows (60px apart in the stock menu) to make room for one more row
	 * right below Load Game. Buttons sharing a row (Options/Resume) stay together. */
	y0 = WIN_Y(first);
	old_step = WIN_Y(load) - y0;
	if (old_step <= 0) old_step = 60;
	new_step = old_step * 5 / 6;
	new_y0 = y0 - (old_step - new_step) / 2;
	for (u32 id = 100; id <= 104; id++) {
		WMtWindow *w = WMrDialog_GetItemByID(dialog, id);
		if (!w) continue;
		int row = (WIN_Y(w) - y0 + old_step / 2) / old_step;
		if (row >= 2) row++;
		WMrWindow_SetLocation(w, WIN_X(w), new_y0 + row * new_step);
	}

	button = WMrWindow_New(WIN_CLASS(load), "Custom Game", WIN_FLAGS(load), WIN_STYLE(load), ID_CUSTOM_GAME,
	                       WIN_X(load), new_y0 + 2 * new_step, WIN_W(load), WIN_H(load), dialog, 0);
	if (!button) {
		log_msg("main menu: WMrWindow_New failed");
		return;
	}
	WMrWindow_SetFontInfo(button, WIN_FONTINFO(load));
	win_insert_after(button, load);
	log_msg("main menu: added Custom Game button (class %d flags 0x%x style 0x%x)",
	        WIN_CLASS(load), WIN_FLAGS(load), WIN_STYLE(load));
}

/* The continue a start at save point sp hands the engine (start_continue_hook): the level's own
 * saved game, else the original level's (the player must have reached it there), else one that
 * restore_game ignores. The level's script reads the number as save_point; with no continue it
 * would read 0. Returns the save point the level starts at (0 = its beginning). */
static u32 prepare_save_point(const CustomLevel *cl, u32 sp)
{
	const u8 *from = 0;

	g_pendingSet = 0;
	if (sp == 0 || sp >= 10) return 0;
	if (cl->source == 1 && sp == 1) {
		/* Level 1's save point 0 is Combat Training; 1 is the Warehouse, its beginning after
		 * training. Its script places Konoko itself, so the continue is the one persist.dat
		 * starts with: present, and ignored by restore_game (0x4fd8b0). */
		memset(g_pendingContinue, 0, sizeof g_pendingContinue);
		str_cpy((char *)g_pendingContinue, 64, "Syndicate Warehouse");
		*(u32 *)(g_pendingContinue + 0x40) = CONTINUE_VALID | CONTINUE_IGNORE_RESTORE;
		g_pendingSavePoint = 1;
		g_pendingSet = 1;
		log_msg("save point 1: the Warehouse, after Combat Training");
		return 1;
	}
	if (g_saves.sp[sp][0x40] & CONTINUE_VALID) {
		from = g_saves.sp[sp];
		log_msg("save point %d: this level's saved game", (int)sp);
	} else if (is_original(cl->source) && persist_valid(cl->source, sp)) {
		from = persist_entry(cl->source, sp);
		log_msg("save point %d: level %d's saved game", (int)sp, (int)cl->source);
	} else {
		/* No saved game for it: the save point still, with a continue restore_game ignores, as
		 * level 1's Warehouse has. The script reads save_point and sets the level up itself
		 * (Catwalk's Play at a save point not reached yet; until 2026-12-06 this started at 0,
		 * and the map's own beginning then saved save point 1). */
		memset(g_pendingContinue, 0, sizeof g_pendingContinue);
		fmt((char *)g_pendingContinue, "Save Point %d", (int)sp);
		*(u32 *)(g_pendingContinue + 0x40) = CONTINUE_VALID | CONTINUE_IGNORE_RESTORE;
		g_pendingSavePoint = sp;
		g_pendingSet = 1;
		log_msg("save point %d: no saved game here or in level %d; the level's script sets it up",
		        (int)sp, (int)cl->source);
		return sp;
	}
	for (u32 i = 0; i < PERSIST_ENTRY; i++) g_pendingContinue[i] = from[i];
	g_pendingSavePoint = sp;
	g_pendingSet = 1;
	return sp;
}

static void start_selection(WMtWindow *main_menu, u32 selection)
{
	u32 level, sp = 0, data = selection & 0xffff;

	g_pendingSet = 0;
	if (SEL_INDEX(data) >= ITEM_CUSTOM) {
		u32 index = SEL_INDEX(data) - ITEM_CUSTOM, at = SEL_SP(data);
		int want;
		if (index >= (u32)g_ncustom) return;
		const CustomLevel *cl = &g_custom[index];
		if (!mount_custom_level(cl)) {
			/* (the Host page asks custom_game_map_problem first; whatever else stops a mount ends
			 * here: no network game goes on over the level that was running) */
			g_startSavePoint = -1;
			if (selection & (SEL_HOST | SEL_JOIN)) net_menu_local();
			mp_menu_confirm("Custom Game", "This map can't be loaded here (see Arklite's log).", "OK", 0);
			return;
		}
		level = g_slot;
		if (g_startSavePoint >= 0) want = g_startSavePoint;   /* ARKLITE_SAVEPOINT */
		else if (at) want = (int)at - 1;                       /* a save point's row */
		/* The level's row: its beginning. A copy of level 1 alone starts in the Warehouse;
		 * a network game at 0, the joiners' start. */
		else want = cl->source == 1 && !(selection & (SEL_HOST | SEL_JOIN)) && !net_active() ? 1 : 0;
		g_startSavePoint = -1;
		sp = prepare_save_point(cl, (u32)want);
	} else {
		/* A numbered level: the engine finds the save point in persist.dat itself (its number in
		 * ONrGame_StartLevel's high byte, as the stock Load Game passes it) */
		level = SEL_INDEX(data);
		if (SEL_SP(data) && !(selection & (SEL_HOST | SEL_JOIN))) sp = SEL_SP(data) - 1;
		if (sp && !persist_valid(level, sp)) {
			log_msg("save point %d: level %d has no saved game there; starting from the beginning", (int)sp, (int)level);
			sp = 0;
		}
	}
	log_msg("starting level %d at save point %d", level, (int)sp);

	/* Same sequence the main menu uses for New Game / Load Game. The save point goes through
	 * the continue (start_continue_hook), not ONrGame_StartLevel's persist.dat lookup. */
	ONiMainMenu_FadeOut();
	WMrDialog_ModalEnd(main_menu, 0);
	ONiMainMenu_Leave1();
	ONiMainMenu_Leave2();
	ONrGame_StartLevel(SEL_INDEX(data) >= ITEM_CUSTOM ? level : level | (sp << 8));
	g_pendingSet = 0;
}

/* Custom Game: the Join page first, the Host and Solo pages by their tabs, until a level is
 * picked or Back. Returns the item data of the level to start (0: none), with net.c set to play
 * alone, host or join */
static int g_rejoinPending;   /* custom_game_rejoin: click Custom Game (its Join page) */
/* Oni.exe's Play carried over to Oni-4GB.exe (oni_4gb.c): Custom Game clicked at the first main menu
 * goes into that join, not the Join page */
static struct { int pending, spectate, have_l0; char address[256], folder[64]; u32 level, l0[2]; } g_carried;
/* Oni.exe's Host carried over the same way: Custom Game hosts that map with those settings */
static struct { int pending, score; char folder[64], name[NET_SERVER_NAME_MAX]; u32 level, port, players, minutes, rules; } g_carriedHost;

void custom_game_rejoin(void)
{
	g_rejoinPending = 1;
}

static u32 custom_game_menu(void)
{
	char folder[64];
	u32 level, selection;
	int page = CG_PAGE_JOIN;

	if (g_autostart[0]) {   /* the test path: networking as the environment says */
		selection = run_level_list(CG_PAGE_SOLO);
		if (!(selection & SEL_TAB)) return selection;
		page = (int)(selection & 0xf);   /* (its folder wasn't there, and a tab was clicked) */
	}

	if (g_carriedHost.pending) {   /* the Host page's Host, as Oni.exe had it */
		int i = -1;
		g_carriedHost.pending = 0;
		if (g_carriedHost.folder[0]) {
			scan_custom_levels();
			i = find_folder(g_carriedHost.folder);
		}
		if (i >= 0 || (!g_carriedHost.folder[0] && g_carriedHost.level && g_carriedHost.level < ITEM_CUSTOM)) {
			net_menu_host(g_carriedHost.port, g_carriedHost.name, g_carriedHost.players, g_carriedHost.minutes,
			              g_carriedHost.score, g_carriedHost.rules);
			return (i >= 0 ? (u32)(ITEM_CUSTOM + i) : g_carriedHost.level) | SEL_HOST;
		}
		log_msg("4 GB: no map %s here: the Host page instead", g_carriedHost.folder[0] ? g_carriedHost.folder : "-");
		page = CG_PAGE_HOST;
	}

	for (int carried = g_carried.pending;; carried = 0) {
		g_carried.pending = 0;
		if (page != CG_PAGE_JOIN) {
			selection = run_level_list(page);
			if (selection & SEL_TAB) {
				page = (int)(selection & 0xf);
				continue;
			}
			if (!selection) return 0;   /* Back */
			if (!(selection & SEL_HOST)) net_menu_local();
			return selection;
		}
		int r;
		if (carried) {   /* the Join page's Play, as Oni.exe had it */
			str_cpy(folder, sizeof folder, g_carried.folder);
			level = g_carried.level;
			net_menu_join_as(g_carried.address, g_carried.spectate);
			if (g_carried.have_l0) net_join_level0(g_carried.l0);
			r = 1;
		} else {
			r = mp_menu_join(folder, sizeof folder, &level);
		}
		if (r >= MPMENU_TAB) {
			page = r - MPMENU_TAB;
			continue;
		}
		if (!r) return 0;   /* Back */
		if (!folder[0]) return level | SEL_JOIN;   /* a numbered level: both have it in the same slot */
		scan_custom_levels();
		int i = find_folder(folder);
		if (i < 0) {   /* the host's map isn't here: from the host first */
			const char *why;
			if (net_map_fetch(folder, sizeof folder, level)) {   /* (folder: the host's map now) */
				scan_custom_levels();
				i = find_folder(folder);
				why = "it came without a level*.dat";
			} else {
				why = net_map_fetch_error();
			}
			if (i < 0) {
				mp_menu_join_failed(folder, why);
				continue;   /* the Join page again, saying why */
			}
		}
		g_forceSlot = (int)level;
		return (ITEM_CUSTOM + i) | SEL_JOIN;
	}
}

static u8 ONI_FC main_menu_proc(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	WMtDialogProc original = (WMtDialogProc)ONcMainMenu_Proc;

	if (g_autostartPending && msg != WMcMessage_InitDialog && msg != WMcMessage_Command &&
	    WMrDialog_GetItemByID(dialog, ID_CUSTOM_GAME)) {
		g_autostartPending = 0;
		return main_menu_proc(dialog, WMcMessage_Command, ID_CUSTOM_GAME | (WMcNotify_Click << 16), 0);
	}

	if ((g_rejoinPending || g_carried.pending || g_carriedHost.pending) && msg != WMcMessage_InitDialog && msg != WMcMessage_Command &&
	    WMrDialog_GetItemByID(dialog, ID_CUSTOM_GAME)) {   /* (net.c "Joining stops when the host goes"; oni_4gb.c) */
		g_rejoinPending = 0;
		return main_menu_proc(dialog, WMcMessage_Command, ID_CUSTOM_GAME | (WMcNotify_Click << 16), 0);
	}

	if (msg == WMcMessage_Command && (p1 & 0xffff) == ID_CUSTOM_GAME) {
		if ((p1 >> 16) == WMcNotify_Click) {
			void *saved = ONiUI_GetContext();
			void *ui = ONiUI_FindContext(ONcUIContextName);
			if (ui) ONiUI_SetContext(ui);
			u32 selection = custom_game_menu();
			ONiUI_SetContext(saved);
			if (selection) start_selection(dialog, selection);
		}
		return 1;
	}

	u8 handled = original(dialog, msg, p1, p2);
	/* Esc in a level opens this dialog too (the pause menu), so opening it isn't leaving. Quit
	 * ends the program, and the goodbye at exit fails (Winsock is gone): tell the other PC now */
	if (ONgQuitting) net_main_menu();
	if (msg == WMcMessage_InitDialog) {
		if (!ONrLevel_GetCurrent()) net_main_menu();   /* the title screen: out of any match */
		add_custom_game_button(dialog);
	}
	return handled;
}

/* ---- Install ------------------------------------------------------------------------------- */

void custom_game_install(void)
{
	if (!GetFullPathNameA("GameDataFolder\\", sizeof g_dataDir, g_dataDir, 0)) g_dataDir[0] = 0;
	log_msg("custom game: data folder %s", g_dataDir);
	make_custom_levels_folder();
	if (GetEnvironmentVariableA("ARKLITE_AUTOSTART", g_autostart, sizeof g_autostart) - 1 < sizeof g_autostart - 1)
		g_autostartPending = 1;
	else if (GetEnvironmentVariableA("ARKLITE_DEDICATED", g_autostart, sizeof g_autostart) - 1 < sizeof g_autostart - 1) {
		/* a dedicated server (net.c): its map, without the port after a colon */
		for (char *c = g_autostart; *c; c++)
			if (*c == ':') *c = 0;
		g_autostartPending = 1;
	} else
		g_autostart[0] = 0;
	{
		char sp[8];
		if (GetEnvironmentVariableA("ARKLITE_SAVEPOINT", sp, sizeof sp) - 1 < sizeof sp - 1 &&
		    sp[0] >= '0' && sp[0] <= '9')
			g_autostartSavePoint = sp[0] - '0';
	}
	if (g_autostartPending && GetEnvironmentVariableA("ARKLITE_AUTOSTART", 0, 0)) {   /* not a dedicated server */
		char id[16];
		u32 n = 0;
		if (GetEnvironmentVariableA("ARKLITE_SPAWN", id, sizeof id) - 1 < sizeof id - 1)
			for (const char *c = id; *c >= '0' && *c <= '9'; c++) n = n * 10 + (u32)(*c - '0');
		if (n) {
			g_autostartSpawn = n;
			str_cpy(g_spawnFolder, sizeof g_spawnFolder, g_autostart);
			log_msg("autostart: debug spawn point %u", n);
		}
	}

	g_carried.pending = oni4gb_take_join(g_carried.address, sizeof g_carried.address, &g_carried.spectate, g_carried.folder,
	                                     sizeof g_carried.folder, &g_carried.level, g_carried.l0, &g_carried.have_l0);
	g_carriedHost.pending = oni4gb_take_host(g_carriedHost.folder, sizeof g_carriedHost.folder, &g_carriedHost.level,
	                                         &g_carriedHost.port, &g_carriedHost.players, &g_carriedHost.minutes,
	                                         &g_carriedHost.score, &g_carriedHost.rules, g_carriedHost.name,
	                                         sizeof g_carriedHost.name);
	patch_push_imm32(ONcMainMenu_ProcPushAddr, ONcMainMenu_Proc, (u32)main_menu_proc);
	mp_menu_install();
	patch_push_imm32(SLcIGMDPushAddr1, SLcIGMDFormat, (u32)g_igmdFormat);
	patch_push_imm32(SLcIGMDPushAddr2, SLcIGMDFormat, (u32)g_igmdFormat);
	patch_call(TMcLevel_OpenFileCallAddr, (u32)TMrLevel_OpenFile, (u32)open_level_file_hook);
	patch_call(StartLevel_ClearCall, (u32)ONrGame_ClearContinue, (u32)start_continue_hook);
	patch_call(SaveGame_SetContinueCall, (u32)ONrPersist_SetContinue, (u32)set_continue_hook);
	patch_call(LoadList_ExistsCall, (u32)TMrLevel_Exists, (u32)load_list_exists_hook);
	log_msg("custom game: patches applied");
}
