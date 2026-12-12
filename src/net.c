/* Multiplayer step 3: two or more PCs over UDP (up to NET_PLAYERS_MAX players), deterministic
 * lockstep with input delay, or rollback (delay 0, the default).
 *
 *   ARKLITE_HOST=[port]       host: Konoko (player 1) is this PC's player (port 27777 by default)
 *   ARKLITE_JOIN=host[:port]  join: this PC plays player 2, 3, ... (the next Player-flagged characters)
 *
 * The host is the hub: each joiner talks only to the host (one address to reach, as for any
 * listen server), and the host passes every player's input on to every other PC. Links: on the
 * host, link s is the joiner playing player s; on a joiner, link 0 is the host.
 *
 * Every PC plays the same map (ARKLITE_AUTOSTART=<folder>, or Custom Game). A level starts in the
 * lobby, where each PC plays alone until someone's there to play with (a joiner plays player 2,
 * the others stand). Each joiner says HELLO (phase 0) every 200 ms; the host answers LOBBY: which
 * player that joiner is (in the order they came; one leaving moves the later ones up), how many
 * players there are, how many are ready, the countdown. The host takes up to Max players (the
 * Host dialog, NET_PLAYERS_MAX at most), and no more than the map has Player-flagged characters;
 * anyone past that hears NETBAD_FULL.
 *
 * The warm-up: WARM_WAIT_MS after a second player came, the host sends each joiner LOBBY with
 * "go" and warm (the player count and the joiner's player) and every PC reloads the level
 * (ONrGame_StartLevel 0x4beb40, what Load Game does from the pause menu) with that many players
 * (players_set_count), so they all start from the same state, as a match does: a warm-up is a
 * synced session like a match (S_WAIT, then S_RUN with g_warm), without limits, whose score the
 * match wipes. There F3 toggles "ready" (ready_frame, shown by mp_hud.c), HELLO has phase 2.
 * When at least two players are there and 51% of them are ready, the host counts down 7 s
 * (stopped if that stops being true); at 0, "go" without warm reloads every PC into the match.
 *
 * Joining a game in progress (rollback only, on a map with a spawn point for the new player):
 * nobody reloads. With rollback the host doesn't wait in its lobby for a second player: it starts
 * a warm-up alone at once (solo_session), so every player after it joins a running session.
 *   1. The host keeps the session's history (every player's final input of every tick, and its
 *      state hash every HASH_EVERY ticks). Someone new gets a place (Link.joining 1) and LOBBY
 *      with catchup: the seeds and player count the session's level loaded with, and the RNGs of
 *      its first tick.
 *   2. The joiner loads the level the same way (S_CATCHUP), fetches the history (PKT_HIST_REQ /
 *      PKT_HIST) and runs its ticks, muted and as fast as it can, checking the hashes.
 *   3. Within LIVE_GAP of the host's history it says so (HELLO phase 3, live_from): the host adds
 *      its player to the session (add_players: absent, no character, inputs made by the host as
 *      nothing pressed; every PC learns the new player count from PKT_INPUT) and sends it
 *      everyone's inputs from live_from as to any joiner (Link.joining 2). Its PC runs on with
 *      rollback, in sync, while its own inputs only tell the host how far it is (spect_gen).
 *   4. Once its inputs arrive in time, ours reach it and every other PC knows its player
 *      (Link.knows), the host takes its inputs from the next tick it hasn't made (joining_frame)
 *      and its own record says from that tick that the player has a character
 *      (PLAYERS_PRESENT_FLAG): players.c spawns it at that tick on every PC.
 * A player who leaves loses its character the same way (mark_gone: g_off_from), so its place can
 * go to someone new. If the replay comes out differently (catchup_check), the joiner says so and
 * waits in its lobby as before, and the old way lets it in (below).
 *
 * Spectators (the Join page's Spectate, a joiner's /spectate; protocol 24): places PLS..NPL-1, past
 * the players' (NET_WATCHERS_MAX of them, a full server takes them too). A spectator's PC is never
 * one of the session's players (its place is past g_nplayers): it has no input stream, so nobody's
 * stall rule (remote_min), the host's time sync (ahead) or a rollback ever waits on it; the host
 * sends it everyone's inputs as to any joiner, and its acknowledgement of its own place says how
 * far it runs (spect_gen: send_inputs' time sync for it). It catches up like a joiner (joining 1,
 * then 2 for good: joining_frame never takes it in). "go" doesn't reload it with the players (START
 * never waits for it): it goes back to its lobby (waiting) and catches up once the session runs.
 * /spectate and a spectator's /join move the PC (move_frame, from the next update): HELLO phase 0
 * with watch first, then back to its lobby without a goodbye; the host gives it a new link in the
 * other range (switch_place), the old player's place leaving as a leaver's does (gone at once: no
 * one waits for the reload; its name emptied, so F1 doesn't list the PC there too), and it catches
 * up there. With no place free it keeps its own, a player leaving and catching up in it again. Each move has a number (HELLO.move): the host does or
 * refuses it once and ignores older HELLOs (UDP reorders), and LOBBY.move_done tells the PC it's settled.
 * A player who finds no player's place free gets a spectator's (the server filled up during its
 * map or level0 download; /join puts it in "The queue to play"). Rollback only (a host with input delay refuses
 * spectators: NETBAD_SPECTATE, and a full one players: NETBAD_FULL). Not as host-made
 * players in the session: their streams would share MAX_SEND with the real players' (send_inputs).
 * A spectator behind the host runs through the inputs it has, up to 6 ticks a frame; one past what the
 * host still sends (SPECT_BEHIND_MAX) catches up again (rolling_frame).
 *
 * The old way, without rollback or after a failed replay, or after a match's end: someone who
 * comes waits in its own lobby (Link.waiting: the host knows it, but it's not in this session and
 * its slot is past g_nplayers). During a warm-up the host reloads everyone WARM_WAIT_MS later to
 * let it in (unless a countdown runs: the match takes it in); a match takes it in at its end. Every
 * "go" moves the players up into slots 1.. (host_go), and has a new session number, so a late
 * repeat is ignored.
 *
 * After the reload each PC stops the clock (server time = game tick, so no tick runs): the
 * joiners send HELLO (phase 1); once every one of them has (or after LOST_MS, without the ones
 * still loading: they're gone, see below), the host sends each START with its RNG seeds (game RNG
 * 0x5326d4 and lockstep.c's tick-local stream), which every PC puts in place right before the
 * first tick. HELLO and START also carry a hash of the level-start state, the start tick, the x87
 * control word and the game files; a difference is logged. The score (players.c) starts at 0
 * with the match.
 *
 * Every PC must run the same game: every HELLO and START carries a Compat record (hashes of
 * Arklite's source (build.sh: a local build and GitHub's of the same source match), Daodan, its
 * gameplay settings, level0, and every file in the map's folder, and whether player 2 is on).
 * The host keeps a joiner whose record differs out of the lobby and tells it why in LOBBY
 * (refused); both PCs say on screen what differs. A packet of another protocol (another
 * Arklite) gets the same. The host's LOBBY also carries its gameplay settings from Arklite.ini
 * (respawn_delay, item_respawn) and the match's limits ([host] time_limit, score_limit, from the
 * Host dialog), which the joiners use. A match ends at a limit (players.c); see "The match's end"
 * for the way back to the lobby (S_OVER, PKT_END).
 *
 * Ticks are numbered from the session's start. Each frame, for every tick the clock wants
 * (server time - game tick, what Daodan's DDrActionBuffer_Get computes before it hands over the
 * frame's record), this PC makes its input for tick (ticks run + delay): the frame's record for
 * the first, the same buttons without aim for the rest (what a tick with no record does). Daodan
 * only returns a record when a tick is due and keeps merging input until then, so a record that
 * can't go out yet is merged into the next one. Every PKT_INPUT carries, per player, the inputs
 * from the receiver's acknowledged tick on (MAX_SEND in all), so a lost packet is resent by the
 * next. A tick runs once every player's input for it is here (with rollback: is here or
 * guessed): the update gets Konoko's records as its action records (tick i, record i) and the
 * others' through players_net_frame.
 *
 * Records are cleaned the same way on every PC: action bits 0-2 (escape, console, pausescreen;
 * 0x4faec0 opens the pause menu from bit 0 inside the tick, which would open it on every PC)
 * are cleared. Word 11 carries this PC's F2 character choice (char_menu.c, read by players.c).
 * Esc still opens the menu through utility input, which reads this PC's keys. The
 * invert-look setting (0x5ec70f) is per PC, so it's applied to this PC's aim before sending and
 * is off while the ticks run.
 *
 * Desync check: every 60 ticks each PC hashes the game state (both RNG streams and, for every
 * character in use, its flags, health, position, facing and velocity: no pointers, which differ
 * between PCs) and sends it with its inputs; the host compares with every joiner's, each joiner
 * with the host's. Flag 0x4000 isn't hashed: the draw pass (0x4e1540) sets it on the characters
 * this PC drew. A different hash logs DESYNC with this PC's character summary for that tick and
 * writes every character's full image for that tick (Arklite-desync-host.bin / -join.bin, -join3
 * for player 3 and so on; tools/desync_diff.py compares two), without the fields each PC's
 * drawing writes (flag 0x4000, +0x163c frames off screen, +0x1660 distance to the camera, active
 * +0x221c..+0x2225 detail level).
 *
 * Each PC sees its own player: on a joiner the camera (gs+0x80, mode +0 == 1 follows the
 * character at +0x54; updated by 0x4d5ca0, called at 0x4fb141 per tick and 0x4fb170 per frame)
 * and the sound listener (0x4e33e0/0x4e3460 position, 0x4e3640 facing, called with gs+0xac at
 * 0x4fb1f4, 0x4fb1fb, 0x4fb20f) follow the joiner's player, and the whole game display (0x4fb480:
 * HUD, laser sight, crosshair) draws with that player in the player slot.
 *
 * Testing on one PC: Oni refuses a second instance (FindWindowA at 0x50f687, je at 0x50f68f),
 * so with networking on that check is skipped. The first joiner's log is Arklite-join.log; give
 * any more joiners on the same PC their own with ARKLITE_LOG=Arklite-join3.log and so on.
 *
 * Players who leave: a joiner that says goodbye, or sends nothing for 10 s during the match, is
 * gone (mark_gone). From the first tick the host has none of its inputs for, the host makes them
 * up as "nothing pressed" and sends them on like anyone's (fill_gone), so every PC still runs
 * the same ticks, and the host's record takes that player's character out of the game from its
 * next input (players.c); the rest play on. If the host goes, a joiner plays on
 * alone with everyone else standing. Arklite.ini [net]: port (27777), delay (0: rollback; the
 * host's is used on every PC), host=1 or join=<ip>[:port] when the environment doesn't say, and
 * record (1: with input delay and two players, each PC records the game, every tick, to
 * Arklite-net-host.akr / -join.akr, lockstep.c's format; tools/akr_diff.py compares the two and
 * names the first tick and field that differ). */
#include "arklite.h"

typedef unsigned long long u64;

#define ONgGameState            (*(u8 **)0x5ece7c)
#define GS_CAMERA(gs)           (*(u8 **)((gs) + 0x80))
#define GS_PLAYER(gs)           (*(u8 **)((gs) + 0xac))
#define GS_SYNC_BEHIND(gs)      (*(u32 *)((gs) + 0x44))
#define GS_TICK(gs)             (*(u32 *)((gs) + 0x144))
#define GS_SERVER_TIME(gs)      (*(u32 *)((gs) + 0x148))
#define GS_CHARACTERS(gs)       ((gs) + 0x1260)
#define ONgInvertLook           (*(u8 *)0x5ec70f)
#define ONgCharacterSlots       (*(u16 *)(0x4dac95 + 3))
#define ONrLevel_GetCurrent     ((u16 (ONI_FC *)(void))0x5054c0)
#define ONrGameState_Update     ((u32 (ONI_FC *)(u32, void *, u32 *))0x4fafb0)

#define CAM_TARGET(c)           (*(u8 **)((c) + 0x54))
#define ONrCamera_Update        ((void (ONI_FC *)(u32, u32, u32))0x4d5ca0)
#define ONrCamera_EnterFollow   ((void (ONI_FC *)(void))0x4d73d0)   /* what cm_reset does */
#define ONrListener_Position    ((void (ONI_FC *)(u8 *, void *))0x4e3460)
#define ONrListener_PositionAlt ((void (ONI_FC *)(u8 *, void *))0x4e33e0)
#define ONrListener_Facing      ((void (ONI_FC *)(u8 *, void *))0x4e3640)
#define ONcSingleInstanceJe     0x50f68f
#define ONrCharacter_GetActive  ((u8 *(ONI_FC *)(u8 *))0x4f1180)

#define CHR_SIZE        0x16a0
#define CHR_INUSE       0x8000
#define CHR_DRAWN       0x4000   /* flags: drawn this frame (draw pass 0x4e1540), per PC */
#define ACTIVE_SIZE     0x2838
#define GS_ACTIVE_STOCK 0xb6268
#define IMG_SIZE        (CHR_SIZE + ACTIVE_SIZE)
#define IMG_CHARS       64        /* characters kept per state hash for the desync dump */

#define DEFAULT_PORT    NET_DEFAULT_PORT
#define PROTO           41   /* 26: input packets carry a check sum ("Damaged input packets"); 27: and the resync ("Resync");
                                 28: and a sequence number with the receiver's counts ("Lost input packets");
                                 29: their inputs as changes ("Inputs as changes"); 30: packed ("Compact input packets");
                                 31: the Short Grabs mutator (NET_MUT_SHORT_GRABS); 32: One Moveset, the Female
                                 Scientist's moves on multiplayer maps, and the server info's version (PktInfo);
                                 33: the queue to play (PktStatus.queue, "The queue to play"); 34: the One Character
                                 mutator again, beside One Moveset (NET_MUT_ONE_CHARACTER); 35: places for 8 players
                                 (NET_PLAYER_SLOTS 9: two bytes of players a tick in PKT_HIST) and word 11's new layout
                                 (arklite.h), roadmap step 1 B; 36: the host's map list for the F1 screen's Call Vote
                                 page (PKT_VMAPS, "Map list for votes"); 38: the host's deadline for late inputs
                                 (WIRE_OWN, "A slow player pays");
                                 39: LOBBY says the host's mods' scripts (mods), which a joiner downloads ("Mods' scripts download");
                                 40: admins a dedicated server's console names (CHAT_ADMIN, "Admins on a dedicated server");
                                 41: the host says its own connection hiccuped (CHAT_NET, "The host's own connection") */
#define MAGIC           0x544e4b41   /* "AKNT" */
#define RING            512          /* input slots, by tick */
#define MAX_SEND        24           /* inputs per packet */
#define STALL_LOG_MS    30000        /* how often waits for the peer's inputs are logged */
#define HASH_EVERY      60
#define HASH_SLOTS      8
#define MAX_CHARS       255
#define LOST_MS         10000
#define HELLO_MS        200
#define NAME_MS         1000         /* the player's name goes out this often (and at once on a change) */
#define RESEND_MS       30
/* A spectator's link, both ways, at most every this many ms (0: as every other link): it plays no input, so nobody
 * waits on what it confirms, and its screen showed no difference. Fewer packets on a thin line (2026-12-04, user: "for connections that may have 2Mb/s it could amount for a lot"). The lab, 90 s
 * matches, a spectator at 80 ms (tmp/ping spect*.sh): the host's upload to it 21.5 -> 5.5 KB/s with 3 players, 27 ->
 * 8.8 with 8; its own 6.1 -> 0.7; as smooth as every frame (frames that ran 2+ ticks: 8-16 of ~5100 against 8-13;
 * 8 players 22 against 50). Every 100 ms both ways: 2.8 KB/s but 123 such frames, choppy */
#define SPECT_ACK_MS    100          /* a spectator's PC to the host: what it has */
#define SPECT_FEED_MS   50           /* the host to a spectator's PC: the players' inputs */
#define CHAT_RESEND_MS  250          /* a chat message nobody acknowledged goes again this often */
#define CHAT_GIVE_UP_MS 10000        /* ...for this long */
#define CHAT_QUEUE      16
#define COUNTDOWN_MS    7000
#define WARM_WAIT_MS    1500         /* a new player: this long for anyone coming along, then the reload */
#define RELOAD_EVERY_MS 60000        /* ...but one PC gets the warm-up reloaded for it once in this long (a PC that keeps
                                       failing to catch up, or a hostile one, would otherwise restart everyone's game) */
#define HIST_BYTES      (64u << 20)  /* the session's inputs kept for players joining it and the recording: 64 MB, 155344
                                       ticks, about 43 minutes (HIST_TICK: 432 bytes a tick with 9 players' places; it was
                                       97 minutes with 4) */
#define HIST_TICK       (PLS * 12)   /* u32 per tick: every player's input (spectators have none) */
#define HIST_REQ_TICKS  600          /* a joiner asks for this many ticks at once... */
#define HIST_REQ_PKTS   64           /* ...which the host sends in at most this many packets */
#define HIST_PKT_BYTES  1300         /* inputs in one PKT_HIST */
#define HIST_PKT_TICKS  300          /* ticks in one PKT_HIST (so at most 6 state hashes) */
#define HIST_RETRY_MS   200          /* asked again from the first tick not here */
#define CATCHUP_US      25000        /* a catching-up frame runs ticks this long, then draws */
#define LIVE_GAP        60           /* caught up: within this many ticks of the host's inputs */
#define SPECT_BEHIND    12           /* a spectator this many ticks behind the host runs through them (rolling_frame) */
#define SPECT_BEHIND_MAX (RING - 64) /* ...and past this catches up again: the host sends RING - 8 back at most */
#define JOIN_GAP        20           /* comes in: its inputs and its acknowledgements this near the host's ticks */
#define JOIN_STEADY     30           /* ...for this many of the host's ticks in a row, after this many live ticks of its own */
#define JOIN_QUIET_MS   150          /* ...and nothing from it for longer than this (a PC that hitched isn't near) */
#define PROBLEM_MS      2000         /* a refusal stays on screen this long after the last one */
#define FIXING_MS       30000        /* host: a joiner refused for level0 or the map alone fixes it itself (cache swap,
                                       download, a reload each); the refusal shows only when it lasts longer */
#define VK_F3           0x72
#define VK_LBUTTON      0x01
#define VK_RBUTTON      0x02
#define VK_F1           0x70
#define END_MS          30000        /* after a match ends: back to the lobby when everyone pressed fire, or after this */
#define END_GUARD_MS    8000         /* ...but fire counts only after this: players still mashing punch see the score first */
#define END_SEND_MS     200
/* (gs+0x138, the main loop's F1 request, is never set in a network game: live_menu_help_request) */
#define ACTION_HELP     4            /* record word 0: "pausescreen", F1 */
#define ACTION_FIRE_LO  0x60000000u  /* punch, kick */
#define ACTION_FIRE_HI  0x1c0u       /* fire1-3 */

void *memcpy(void *, const void *, unsigned);
void *memset(void *, int, unsigned);

/* ---- Winsock ------------------------------------------------------------------------------ */

typedef struct { u16 family, port; u32 addr; u8 zero[8]; } SOCKADDR_IN;
typedef struct { char *name; char **aliases; short type, length; char **addrs; } HOSTENT;

__declspec(dllimport) int  WINAPI WSAStartup(u16, void *);
__declspec(dllimport) int  WINAPI WSAGetLastError(void);
__declspec(dllimport) u32  WINAPI socket(int, int, int);
__declspec(dllimport) int  WINAPI bind(u32, const void *, int);
__declspec(dllimport) int  WINAPI sendto(u32, const void *, int, int, const void *, int);
__declspec(dllimport) int  WINAPI recvfrom(u32, void *, int, int, void *, int *);
__declspec(dllimport) int  WINAPI ioctlsocket(u32, u32, u32 *);
__declspec(dllimport) int  WINAPI closesocket(u32);
__declspec(dllimport) u32  WINAPI inet_addr(const char *);
__declspec(dllimport) u16  WINAPI htons(u16);
__declspec(dllimport) u16  WINAPI ntohs(u16);
__declspec(dllimport) HOSTENT * WINAPI gethostbyname(const char *);
__declspec(dllimport) u32  WINAPI GetTickCount(void);
__declspec(dllimport) int  WINAPI QueryPerformanceCounter(unsigned long long *);
__declspec(dllimport) int  WINAPI QueryPerformanceFrequency(unsigned long long *);
__declspec(dllimport) int  WINAPI CloseHandle(HANDLE);
__declspec(dllimport) int  WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) u32  WINAPI GetPrivateProfileSectionA(const char *, char *, u32, const char *);
__declspec(dllimport) void * WINAPI VirtualAlloc(void *, u32, u32, u32);
__declspec(dllimport) short WINAPI GetAsyncKeyState(int);
__declspec(dllimport) void * WINAPI GetForegroundWindow(void);
__declspec(dllimport) u32  WINAPI GetWindowThreadProcessId(void *, u32 *);
__declspec(dllimport) u32  WINAPI GetCurrentProcessId(void);
__declspec(dllimport) int  WINAPI VirtualFree(void *, u32, u32);
__declspec(dllimport) int  WINAPI CreateDirectoryA(const char *, void *);
__declspec(dllimport) int  WINAPI MoveFileExA(const char *, const char *, u32);
__declspec(dllimport) int  WINAPI CreateHardLinkA(const char *, const char *, void *);
__declspec(dllimport) int  WINAPI CopyFileA(const char *, const char *, int);
__declspec(dllimport) u32  WINAPI GetLastError(void);
__declspec(dllimport) u32  WINAPI GetFileSize(HANDLE, u32 *);
__declspec(dllimport) int  WINAPI SetEndOfFile(HANDLE);
__declspec(dllimport) int  WINAPI RemoveDirectoryA(const char *);
__declspec(dllimport) int  WINAPI DeleteFileA(const char *);
__declspec(dllimport) u32  WINAPI SetFilePointer(HANDLE, int, int *, u32);
__declspec(dllimport) void WINAPI Sleep(u32);
__declspec(dllimport) int  WINAPI PeekMessageW(void *, void *, u32, u32, u32);
__declspec(dllimport) int  WINAPI TranslateMessage(const void *);
__declspec(dllimport) int  WINAPI DispatchMessageW(const void *);
__declspec(dllimport) void WINAPI PostQuitMessage(int);
__declspec(dllimport) int  WINAPI setsockopt(u32, int, int, const void *, int);
__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) HANDLE WINAPI LoadLibraryA(const char *);
__declspec(dllimport) void * WINAPI GetProcAddress(HANDLE, const char *);
__declspec(dllimport) u32  WINAPI GetCurrentThreadId(void);
#ifndef ARKLITE_SRC_HASH
#define ARKLITE_SRC_HASH 0   /* build.sh: a hash of the source, the same for every build of it */
#endif
#ifndef ARKLITE_GAME_HASH
#define ARKLITE_GAME_HASH 0   /* build.sh: of the game code alone (every file but its CLIENT_FILES) */
#endif
#ifndef ARKLITE_CLIENT_HASH
#define ARKLITE_CLIENT_HASH 0   /* build.sh: of its CLIENT_FILES (drawing, HUD, menus, chat, sound, reports...) */
#endif

#define INVALID_SOCKET  0xffffffffu
#define FIONBIO         0x8004667e

/* ---- Packets ------------------------------------------------------------------------------ */

enum { PKT_HELLO = 1, PKT_START, PKT_INPUT, PKT_BYE, PKT_LOBBY, PKT_NAME,
       PKT_MAP_LIST_REQ, PKT_MAP_LIST, PKT_MAP_REQ, PKT_MAP_DATA, PKT_INFO_REQ, PKT_INFO,
       PKT_CHAT, PKT_CHAT_ACK, PKT_END, PKT_NAMES, PKT_HIST_REQ, PKT_HIST, PKT_COOKIE,
       PKT_L0_REQ, PKT_L0_DATA, PKT_VOTE, PKT_STATUS, PKT_VMAPS_REQ, PKT_VMAPS, PKT_MUSIC };

#define NPL             NET_SLOTS
#define PLS             NET_PLAYER_SLOTS   /* the players' places 0..PLS-1; PLS..NPL-1: spectators' (see "Spectators") */
_Static_assert(PLS - 1 <= 8, "word 11 has 8 bits of who's in (players 1..PLS-1)");
_Static_assert(PLS <= 16, "the history and recordings keep the players a tick in a u16");
_Static_assert(NPL <= 32, "every mask of places is a u32");

/* key (protocol 19): the receiver's address proves the packet is from the PC playing there. The
 * host gives each address its cookie (cookie_of: a keyed hash of IP and port, with a secret made
 * at random when it opens its port); a PC can only learn the cookie of an address where it reads
 * packets. Every packet from a joiner or a map download carries it, and every packet the host sends
 * one carries it back, so a stranger who writes someone else's address on its packets (UDP lets
 * anyone do that) can't take a place, speak for a player or answer for the host. See "Strangers". */
typedef struct { u32 magic; u16 proto; u8 type, pad; u32 key; } PktHead;
#define NFILES 4
/* What every PC must have the same of (see g_file_names) */
typedef struct {
	char version[16];
	u32 files[NFILES];
	u32 dll;               /* Arklite's game code (ARKLITE_GAME_HASH), not the DLL's bytes: builds that differ
	                          only in client-side files (build.sh CLIENT_FILES) play together */
	u32 map;               /* the level's files: the custom level's whole folder */
	u32 players;           /* [players] p2 isn't 0 */
	u32 mods;
} Compat;
typedef struct {
	PktHead h;
	u32 level, start_tick, state_hash, fpu_cw, delay;
	Compat c;
	u32 phase;             /* 0: in the lobby, 1: waiting for the match to start, 2: in the warm-up, 3: joining it */
	u32 ready;             /* the joiner pressed F3 */
	u32 live_from;         /* phase 3: caught up, everyone's inputs from this tick on, please (0: still catching up) */
	u32 catchup_failed;    /* phase 0: the replay came out differently: let this PC in the old way */
	u32 watch;             /* this PC's player wants to watch: a spectator's place (protocol 24, see "Spectators") */
	u32 move;              /* its /spectate and /join count: each one is a move the host does (or refuses) once */
	u32 free_slots;        /* bit s (20..31): this PC can put a custom map in level s (protocol 25, "Level slots") */
} PktHello;
typedef struct {
	PktHead h;
	u32 level, players, ready, countdown_ms;   /* countdown_ms 0xffffffff: none */
	u32 go;                /* the match starts: reload the level */
	u32 joiner_ready;      /* what the host knows of this joiner's ready flag */
	u32 seed, local_seed;  /* with go: both RNG streams, set on every PC before the reload */
	u32 refused;           /* NETBAD_*: the joiner can't play here, and why (then nothing else counts) */
	u32 respawn_ticks, item_ticks;   /* the host's Arklite.ini, used on every PC */
	u32 map_offer;         /* with refused NETBAD_MAP: the host sends its map's files on request */
	u32 time_limit;        /* the match's limits, from the host's Host dialog: minutes (0: none) */
	int score_limit;       /* 0: none; below 0: reached going down (suicides) */
	u32 slot;              /* the player this joiner is: 1..players-1 */
	u32 capacity;          /* the most players this server takes on this map */
	u32 level0[2];         /* with refused NETBAD_LEVEL0: the host's hashes (level0_swap.c) */
	u32 session;           /* with go: this reload's number; a repeat of one already taken is ignored */
	u32 warm;              /* with go: the session is a warm-up */
	u32 in_match;          /* a match is on: this joiner plays when it ends */
	/* catchup: this joiner joins the session in progress (see "Joining a game in progress"): it
	 * loads the level as every PC did (load_players, seed/local_seed), runs from run_seed with the
	 * session's inputs (PKT_HIST) and comes in once it caught up. session, warm and slot as for go. */
	u32 catchup, load_players, run_seed, run_local_seed, start_tick, start_hash;
	u32 dedicated;         /* the host is a dedicated server (protocol 20): its player never plays (players.c) */
	u32 char_rules;        /* the host's mutators, NET_CHARS_* and NET_MUT_* (protocol 21; char_menu.c, mp_rules.c) */
	char note[64];         /* with refused NETBAD_KICKED: why, and for how long */
	u32 spectators;        /* the spectators' places taken (protocol 24; /spectate asks only when one is free) */
	u32 places;            /* the players' places taken (a spectator's /join asks only when one is free) */
	u32 mods;              /* with refused NETBAD_MODS: the host's global scripts' hash (protocol 39) */
	u32 move_done;         /* the receiver's last move (PktHello.move) the host did or refused */
	u32 next_level;        /* the level slot every PC reloads into next (protocol 25, "Level slots"; 0: this one) */
} PktLobby;
typedef struct {
	PktHead h;
	u32 level, start_tick, state_hash, fpu_cw, seed, local_seed, delay;
	Compat c;
	u32 players;           /* in the match: players 0..players-1 */
	u32 gone;              /* of them, those who never came (they stand) */
} PktStart;
/* Inputs. A joiner sends its own player's to the host; the host sends each joiner everyone
 * else's (its own and the other joiners' as they came in), so every PC gets every player's input
 * for every tick. Each stream is one player's inputs for ticks first..first+count-1 (0x30 bytes
 * each, sent as their changes after the Stream: "Inputs as changes"). */
typedef struct { u32 first; u16 slot, count; } Stream;   /* then count records, each as rec_put writes it */
typedef struct {
	PktHead h;
	u32 ack[NPL];          /* the sender has player p's inputs for ticks < ack[p] */
	u32 hash_tick, hash;   /* our latest state hash (hash_tick 0: none yet) */
	int adv;               /* our ticks run minus the inputs we have of the receiver's player (time sync) */
	u32 stamp;             /* GetTickCount when sent */
	u32 echo, held;        /* the receiver's latest stamp, and how many ms ago it arrived (ping) */
	u32 gone, left;        /* host: the players who stopped answering / left; their inputs come from the host */
	u16 ping[NPL];         /* host: each joiner's last round trip in ms (0xffff: not known) */
	u32 nplayers;          /* host: the session's players (more come in during it) */
	u32 base[NPL];         /* host: a player added during the session has inputs from this tick (before: none pressed) */
	u32 absent;            /* host: players nobody plays (yet): no character, the host makes their inputs */
	u32 nstreams;
	u32 oos;               /* host: the players out of sync with it this session ("Every PC is told of a desync") */
	u32 rs_gen;            /* the sender's resyncs this session: its hash is of that timeline ("Resync") */
	u32 rs_tick, rs_secs;  /* host: its last resync's checkpoint tick, and how many seconds it went back */
	u32 rs_floor;          /* host: checkpoints before this tick are kept for the next resync (0: none) */
	u32 seq;               /* the sender's PKT_INPUTs to this receiver, counted from 1 ("Lost input packets", protocol 28) */
	u32 rx_got, rx_lost;   /* the sender's count of the receiver's PKT_INPUTs this level: came, lost on the way */
	u32 own_conf;          /* joiner: the host's decisions of its own player's inputs ("A slow player pays") it has below this:
	                          the host sends it the rest (protocol 38) */
	u32 sum;               /* input_wire_sum: the packet's bytes after the header, this field left out ("Damaged input packets"; on
	                          the wire in WireIn: "Compact input packets") */
} PktInput;
typedef struct {
	PktHead h;
	char name[MP_NAME_MAX];   /* a joiner's player's (mp_names.c); only shown, not game state */
} PktName;
typedef struct {
	PktHead h;
	char name[NPL][MP_NAME_MAX];   /* host: every player's ("" none) */
	u32 id[NPL];                   /* host: every player's number (/players, /callvote kick; 0 none) */
} PktNames;
/* What each player is doing (status_icon.c STATUS_*: chat, command, F2, F1 or menu), only shown as
 * an icon over their head, never game state. A joiner fills its own place, the host every place;
 * sent at once on a change and every STATUS_MS. A new type, not a new protocol: every PC in a game
 * runs the same Arklite.dll (NETBAD_DLL). */
typedef struct {
	PktHead h;
	u8 status[NPL];
	u8 queue[NPL];         /* host: each spectator's place in the queue to play, from 1 (0: not in it; "The queue to play") */
	u8 queue_want;         /* joiner: its spectator wants a player's place (it's in the queue) */
	u8 queue_open;         /* host: a player's place can be taken now (the queue's first asks only then) */
	u8 pad[2];
} PktStatus;
/* host: the names its scripts play as music (music.c "The host's music names"), "name\0name\0...";
 * a few times to each PC that comes in, only shown in the music player, never game state. A new type,
 * not a new protocol: a PC without it ignores it (as PKT_STATUS). */
#define MUSIC_MS        2000         /* the names go to a new PC this often, MUSIC_ROUNDS times */
#define MUSIC_ROUNDS    4
typedef struct {
	PktHead h;
	u16 len, pad;          /* the bytes of names */
	char names[1100];      /* (whole names: a packet stays under a link's MTU) */
} PktMusic;
/* Chat (chat.c): only shown, never game state. Each link (host and one joiner) numbers its
 * messages in a stream (random per link); the receiver shows them in order and acknowledges the
 * last one it showed, and the sender sends every unacknowledged one again every CHAT_RESEND_MS. A
 * stream the receiver hasn't heard before starts at whatever number comes first (a new joiner, or
 * the other PC restarted). The host shows a joiner's message and passes it on to the other
 * joiners, saying whose it is (from). A whisper (chat.c's /w) names its one reader (to): the host
 * passes it on only to that joiner (protocol 17). */
typedef struct {
	PktHead h;
	u32 stream, seq;
	u32 from;              /* the player who wrote it, CHAT_SERVER: the host's line about who entered or left */
	u32 to;                /* the one player who reads it (a whisper), CHAT_ALL: everyone */
	char text[CHAT_MAX];
} PktChat;
#define CHAT_SERVER     0x100
#define CHAT_ALL        0xffffffffu
#define CHAT_VOTE       0xfffffffeu   /* to: a joiner's /callvote call or answer, for the host alone ("Votes") */
#define CHAT_ADMIN      0xfffffffdu   /* to: an admin's request, or the host's answer to its admin ("Admins on a dedicated server") */
#define CHAT_NET        0xfffffffcu   /* to: the host's word that its own connection hiccuped ("The host's own connection") */
/* A vote, as the host has it (see "Votes"): sent to every player's PC every VOTE_SEND_MS while it's
 * on, and for a moment after its end, so a lost one is never missed for long. A joiner's calls and
 * answers go the other way on the chat's stream (CHAT_VOTE), which is resent until acknowledged. */
typedef struct {
	PktHead h;
	u32 id, state, kind;   /* NET_VOTE_*; id: new for each vote */
	u32 acted;             /* a passed map vote: the host is changing the map now */
	u32 yes, no, voters, ms_left;
	u32 mine, may;         /* the receiver's player's answer (1 yes, 2 no), and whether it may vote */
	char caller[MP_NAME_MAX], subject[64], reason[64];
	char folder[64];       /* map: the CustomLevels folder */
} PktVote;
typedef struct {
	PktHead h;
	u32 stream, seq;       /* the sender's stream: every message up to seq was shown */
} PktChatAck;
/* The Join list asks every server it shows (mp_menu.c). The host answers whatever protocol the
 * question has, with its own in the head, so a joiner on another Arklite sees why it can't join */
typedef struct {
	PktHead h;
	u32 token, sent;       /* echoed back: which list entry asked, and when (the ping) */
} PktInfoReq;
/* From protocol 32 on, every answer starts with the head, token, sent and version, at those places in
 * every protocol to come (PktInfoOther): a Join list reads the version of an Arklite it can't join */
typedef struct {
	PktHead h;
	u32 token, sent;
	char version[16];      /* the host's Arklite (helper_version: "0.7.0") */
	u32 level, players, max_players, spectators, max_spectators;   /* the spectators' places taken, and how many there are */
	u32 in_match;          /* the match is on: a joiner waits in its lobby until the next one */
	u32 server_id;         /* random per hosting: the same server reached at two addresses */
	char name[NET_SERVER_NAME_MAX];   /* the server's, Host dialog */
	char folder[64];       /* the map's folder in CustomLevels, "" for a numbered level */
	char map[48];          /* the map's name */
	/* what a player downloads to join (protocol 21, the Join page's Current mods and Total download) */
	u32 l0[2];             /* the host's level0 pair (hash_file) */
	u32 l0_bytes;          /* a new player's level0 download (net_join_level0_bytes), or NET_INFO_MEASURING / _UNKNOWN */
	u32 map_hash, map_bytes, map_ok;   /* a custom map's folder (hash_map), its bytes; map_ok 0: it can't be sent */
	u32 nmods;             /* the host's installed AE mods (all of them; the first NET_INFO_MODS below) */
	u32 mods[NET_INFO_MODS][2];   /* package number, its package's bytes on disk */
	/* the Join page's Contents and Players (added to protocol 25: an answer as long as the question,
	 * so a build of 25 without them still asks and is answered the short way, INFO_SHORT) */
	u32 rules;             /* g_char_rules: the mutators */
	u32 nnames, watching;  /* the names below, a bit per spectator's */
	char names[NPL][MP_NAME_MAX];   /* the players in the level, then the spectators */
	/* the Join page's Status (added to protocol 25 the same way: INFO_CONTENTS for a build from before) */
	char admin[MP_NAME_MAX];   /* the hosting PC's player name ([multiplayer] name) */
	u32 type;              /* NET_TYPE_*: deathmatch, the only one so far */
	u32 uptime_s;          /* since it began hosting */
	int score_limit;       /* 0: none; below 0: reached going down */
	u32 time_limit;        /* minutes, 0: none */
	int time_left_s;       /* the match's time left, -1: no match on or no time limit */
	u32 dedicated;
	int scores[NPL];       /* each name's score (a spectator's: 0) */
	int pings[NPL];        /* each name's round trip to the host in ms, -1: not known (the hosting player's own) */
} PktInfo;
_Static_assert(sizeof(PktInfo) <= 1400, "the server info goes in one UDP packet (NPL grew to 12 in protocol 35)");
typedef struct { PktHead h; u32 token, sent; char version[16]; } PktInfoOther;   /* the answer to another protocol's question */
#define INFO_VERSION_PROTO 32   /* the first protocol whose answers carry the version */
#define INFO_SHORT ((u32)(u32)&((PktInfo *)0)->rules)   /* protocol 25's answer before Contents and Players */
#define INFO_CONTENTS ((u32)(u32)&((PktInfo *)0)->admin)   /* ...and before Status */

/* The host's multiplayer maps for the F1 screen's Call Vote page (protocol 36, see "Map list for votes"): a
 * joiner asks for them from first on, the host answers with up to VMAPS_PAGE of them */
#define VMAPS_PAGE      8
#define VMAPS_LOOKING   0xffffffffu  /* total: the host is still looking for its maps */
typedef struct { PktHead h; u32 first, serial; } PktVMapsReq;
typedef struct { PktHead h; u32 serial, total, first, count; NetMapEntry e[VMAPS_PAGE]; } PktVMaps;
_Static_assert(sizeof(PktVMaps) <= 1400, "a page of the map list goes in one UDP packet");

/* Joining a session in progress: the session's inputs from its first tick. The joiner asks for
 * ticks from..from+count-1; the host answers with as many PKT_HIST as they take (up to what it has).
 * A PKT_HIST holds nhash {tick, state hash} pairs (the host's, for checking the replay), then
 * ticks first..first+count-1: per tick a byte with a bit per player whose input differs from the
 * tick before (the first tick: from nothing pressed), and for each such player a u16 with a bit per
 * changed word and those words. */
typedef struct {
	PktHead h;
	u32 session, from, count;
} PktHistReq;
typedef struct {
	PktHead h;
	u32 session, first, count;
	u32 avail;             /* the host has the inputs of ticks < avail */
	u32 nplayers;          /* its players now */
	u32 nhash, bytes;      /* then nhash x {tick, hash}, then bytes of inputs */
} PktHist;

/* After a match: each joiner says whether its player pressed fire; the host says how many did,
 * how long is left, and finally "go": every PC reloads the level into the lobby */
typedef struct {
	PktHead h;
	u32 level;
	u32 ready;             /* the sender's player pressed fire */
	u32 players, ready_count, left_ms;   /* host: what it knows */
	u32 next_level;        /* host: the level slot the way back to the lobby reloads into (0: this one; "Level slots") */
} PktEnd;

/* ---- State -------------------------------------------------------------------------------- */

enum { NET_OFF, NET_HOST, NET_JOIN };
enum { S_IDLE, S_LOBBY, S_WAIT, S_RUN, S_LOST, S_OVER, S_CATCHUP };

/* The other PCs this one talks to. On the host, link s is the joiner playing player s (1..); on
 * a joiner, link 0 is the host. */
typedef struct {
	SOCKADDR_IN addr;
	int used;
	u32 last_recv, last_send;
	u32 sent_sig;          /* what the last PKT_INPUT carried (sig_for): a new input sends again */
	int ready;             /* host, lobby: the joiner pressed F3 */
	int end_ready;         /* host, after the match: the joiner's player pressed fire */
	int arrived;           /* host, S_WAIT: the joiner reloaded for the match */
	int waiting;           /* host: came during a warm-up or match, plays from the next reload */
	int rejoin;            /* host: a gone player, back in its lobby: plays from the next reload */
	int joining;           /* host: joins the session in progress: 1 catching up, 2 in sync (gets inputs), not in yet */
	int no_catchup;        /* host: its replay came out differently: it waits for the next reload */
	int reload_held;       /* host: it wants in again within RELOAD_EVERY_MS: said once that it waits */
	u32 spect_gen;         /* host, joining 2: it sent its own inputs up to here (none count before it's in) */
	u32 live_from;         /* host, joining 2: its first live tick */
	u32 near_since;        /* host, joining 2: our tick from which it has kept near (joining_frame; 0: it isn't) */
	int held_logged;       /* host, joining 2: "hitched, comes in once it keeps up" said */
	u32 knows;             /* host: the players whose inputs it acknowledged from their first tick (g_base) */
	char name[MP_NAME_MAX];   /* host: the joiner's player's */
	u32 vote_id;           /* host: the vote its player answered ("Votes"), and how: 1 yes, 2 no */
	int vote_ans;
	int entered;           /* host: "Name entered the game" was said (its first PKT_NAME) */
	u32 move_seen;         /* host: the newest move number its HELLOs had (an older HELLO, reordered, doesn't count) */
	u32 move_done;         /* host: the move it did or refused last (LOBBY.move_done: its PC knows it's settled) */
	u32 free_slots;        /* host: its HELLO's (protocol 25, "Level slots") */
	u32 sent_hi[NPL];      /* send_inputs: player p's inputs it sent up to here (each new one goes once at once) */
	u32 ack[NPL];          /* it has player p's inputs for ticks < ack[p] */
	u32 own_ack;           /* host: it has the host's decisions of its own player's inputs below this (PktInput.own_conf) */
	u32 own_sent;          /* host: its own player's decided ticks sent it at least once below this */
	u32 own_lost;          /* host: times its decisions fell out of the ring before it had them (logged once) */
	u32 real_hi;           /* host: its own player's inputs came up to here, the host's decisions not counted (its time sync) */
	u32 over_at;           /* host: since when its round trip is over the max latency (0: it isn't) */
	int adv, adv_known;    /* time sync: its ticks past its inputs of our player, as it sent */
	u32 stamp, stamp_at;   /* its newest PktInput stamp, and when it came */
	u32 out_seq;           /* the PKT_INPUTs sent it (PktInput.seq; never reset: its PC follows any jump) */
	u32 in_hi, in_win;     /* its newest PktInput.seq, and which of the 32 before it came (bit n: in_hi - n) */
	u32 in_got, in_lost;   /* its PKT_INPUTs this level: came, lost on the way (gaps in seq; a late one fills its gap) */
	u32 their_got, their_lost;   /* ours to it this level, as its PC counts them (PktInput.rx_got/rx_lost) */
	u32 log_got, log_lost, log_tgot, log_tlost;   /* those four at the last 30 s log line */
	int ping;              /* ms, the last round trip (-1: not known) */
	u32 ping_sum, ping_n, ping_max;   /* round trips since the last 30 s log line */
	u32 last_lobby, last_end;
	u32 last_names, names_at;   /* host: g_names_serial last sent, and when */
	u32 music_count, music_rounds, music_at;   /* host: send_music's names it was sent: how many, rounds of them, when */
	u8 status_sent[NPL];        /* host: the statuses last sent it (send_status), and when */
	u8 queue_sent[NPL];         /* host: the queue it was last sent (send_status) */
	u8 open_sent;               /* host: and whether a player's place could be taken (place_open) */
	u32 queued;                 /* host: a spectator in the queue to play: its ticket, the lowest first (0: not in it) */
	u32 status_at;
	struct { u32 tick, hash, gen; } theirs[HASH_SLOTS];   /* (gen: the resyncs it had made, "Resync") */
	u32 checked[HASH_SLOTS];          /* the tick each slot was last compared at */
	struct { u32 seq, at, from, to; char text[CHAT_MAX]; } chat_out[CHAT_QUEUE];
	u32 chat_out_n, chat_seq, chat_stream, chat_sent_at, chat_in_stream, chat_in_seq;
	u8 admin;                   /* host: the console made it an admin (until it leaves): its F1 Admin page changes the server */
	u8 adm_off;                 /* host: that ended as it went (mark_gone): its PC hears "off" once it's back (admin_frame) */
	u8 adm_pend;                /* host: its admin's name (1) and MOTD (2) came, for its next "apply" */
	char adm_name[NET_SERVER_NAME_MAX], adm_motd[NET_MOTD_MAX];
} Link;

static int g_mode, g_state;
static u32 g_sock = INVALID_SOCKET;
static Link g_link[NPL];
static u16 g_port = DEFAULT_PORT;
static u32 g_delay = 4;
static u32 g_aim_delay;   /* ticks the aim waits while unarmed ("Aim held back while unarmed"); 0: off */
static void aim_reset(void);
static void aim_rewound(u32 from);
static int g_record = 1;               /* [net] record: Arklite-net-host.akr / -join.akr */

static u32 g_level, g_last_tick;
/* Level slots (protocol 25, 2026-11-21): Custom Game mounts a map in a free level slot, 31 down to 20
 * (custom_game.c choose_slot), and every PC of a game must load it as the same level number: it's
 * in every packet's level, and the host turns away a joiner on another. A joiner loads in the
 * host's slot, but an AE level may hold it there (Omega Tournament installs level 31): it then
 * loads in another, and its HELLO says which slots it has free (custom_game_free_slots). The host
 * answers a HELLO on another level with LOBBY refused NETBAD_SLOT:
 *   - its own slot is free there: the joiner moves its map to it (custom_game_move_slot), reloads;
 *   - else it picks one free on itself, that joiner and every PC in its game (the joiner's own
 *     first), and the next reload of every PC goes there (g_move_to, LOBBY/END next_level): at
 *     once in the lobby or the warm-up (at most every SLOT_MOVE_MS), after the match during one;
 *   - none free on all: the joiner can't join, and both screens say why.
 * Only for custom maps: a numbered level (an AE map) has its number on every PC. */
static u32 g_move_to;                  /* the level slot the next reload goes to (0: this one) */
static u32 g_slot_moved_at;            /* host: when it last moved everyone at once */
static char g_slot_note[96];           /* what the HUD says about it (NETBAD_SLOT) */
#define SLOT_MOVE_MS 30000
static int slot_free_here(u32 level) { return level >= 20 && level <= 31 && (custom_game_free_slots() >> level & 1); }
static char g_session[40];             /* the session's ID on every PC (level, starting seeds): problem reports */
static char g_dump_img[MAX_PATH], g_dump_ticks[MAX_PATH];   /* the desync dumps written, for report.c */
static u32 g_ticks;                    /* ticks run this session */
static u32 g_gen;                      /* our inputs are made for ticks < g_gen */
static u32 g_own_delay;                /* joiner: ticks its inputs are made ahead of the ticks it runs ("A slow player pays") */
static u32 g_own_delay_low_at;         /* ...since when less is wanted (0: it isn't) */
static u8  g_own_delay_fast;           /* ...a spike is over: it shrinks a tick every LAG_FAST_STEP_MS (see "Spikes") */
static u32 g_own_delay_said, g_own_delay_said_at, g_own_delay_logged, g_own_delay_log_at;
#define PING_SECS       16           /* joiner: seconds of round trips kept: the last 4 for the delay, all for the usual one */
static u16 g_ping_hi[PING_SECS];       /* joiner: its longest round trip to the host in each of the last PING_SECS seconds */
static u8  g_ping_seen[PING_SECS];     /* ...and whether that second had one (a LAN's round trip can be 0 ms) */
static u32 g_ping_hi_sec;              /* ...the newest one's second (GetTickCount / 1000) */
/* Spikes (2026-12-06, the user's definitions): a round trip past the pass mark and at least twice the usual one (the
 * shortest of the last PING_SECS seconds' longest) starts a high ping. Over within SPIKE_MS, it was a spike: its round
 * trips raise the delay at once as any do, but stay out of g_ping_hi, so once the round trip is back (SPIKE_BACK_MS) the
 * delay comes down in about a second rather than after the 4 s window, LAG_DOWN_MS and LAG_STEP_MS a tick (~13 s from
 * 500 ms; the user's laptop on Wi-Fi: three 466 ms spikes in two minutes, each ~13 s of lag). Longer, it's lag: as
 * before. UNSTABLE_N spikes in UNSTABLE_MS: "Your connection is unstable". A lone spike says nothing (over in ~1 s). */
#define SPIKE_MS        3000
#define SPIKE_BACK_MS   500
#define LAG_FAST_STEP_MS 33          /* ...a tick of delay less this often after a spike (two frames at 60 fps: a frame without
                                        an input at most every other one) */
#define UNSTABLE_N      3
#define UNSTABLE_MS     120000       /* ...and said at most this often */
static u8  g_spike;                    /* joiner: 0 no high ping, 1 one SPIKE_MS long at most so far, 2 longer: lag */
static u32 g_spike_from, g_spike_last, g_spike_low_at;   /* ...its first and last high round trip; the last normal one */
static int g_spike_peak, g_spike_usual;                  /* ...its longest; the usual round trip when it began */
static u32 g_spike_at[UNSTABLE_N], g_spike_i, g_unstable_said_at;   /* the last spikes' ends (| 1); the warning's time */
/* The host's own connection (2026-12-09, user: "Tell the host."; "Master server" for one remote PC). A host whose own
 * link stalls makes every joiner wait (nothing comes from it to run on), and the host itself never waits, so it didn't
 * know; worse, each joiner's round trip jumped with it, so each was told its own connection was unstable. The host
 * follows each remote PC's round trip with the joiner's spike rule (players and spectators: any link is a witness):
 *   - Remote PCs at two addresses or more (hl_ip: PCs behind one router hiccup together, so they're one witness;
 *     2026-12-10): every one of them jumping within HL_TOGETHER_MS of the others is the host's connection; not every
 *     one, theirs.
 *   - All at one address (one remote PC, or a house's): it can't tell whose it was, so the master server is the other
 *     witness (helper.c "Probes"): the host's probes to it late by three quarters of the jump or more (HL_PROBE_MIN_MS
 *     at least; asked at the jump's end, when both are known whole) mean the host's connection; on time, theirs; no master server (or no usual round trip to it yet): not
 *     known, nothing said. Half the jump wasn't enough (2026-12-10 W5A, the master server on AWS): the joiners' planned
 *     900 ms jump made the laptop host's probes 438 ms late, likely its Wi-Fi dozing while nothing came in; the
 *     planned host jumps' probes came back 1.11-1.58 times as late as the jump, the joiners' at most 0.51. Asked
 *     while the jump grew, the dozing Wi-Fi's 400-500 ms passed three quarters of the jump so far (its 519 of the 850
 *     it came to; the next W5A, 2026-12-10): a host's stall makes its probes later as its round trips grow, another
 *     PC's doesn't, so the jump's end tells them apart.
 * The host is told as a joiner is of its own spikes ("Your connection is unstable: the players wait for you
 * (Wi-Fi?)", at the UNSTABLE_N-th in UNSTABLE_MS, or at once for a jump of SPIKE_MS or more), and every remote PC
 * hears it (CHAT_NET, protocol 41): a joiner's spike that the host's word covers (from HL_NOTE_BEFORE_MS before it)
 * is the host's, not counted toward its own "Your connection is unstable", and "Your ping is high" isn't said for it
 * (its controls still lag: the host still decides the inputs that come late). A spike's end waits HL_NOTE_WAIT_MS for
 * that word, which comes one way after the host sees the jump. */
#define HL_TOGETHER_MS   1000
#define HL_PROBE_MIN_MS  100
#define HL_NOTE_BEFORE_MS 2000
#define HL_NOTE_WAIT_MS  2500         /* (the host's word on one address comes at its jump's end: "Probes") */
#define HL_QUIET_MS      8000         /* joiner: "Your ping is high" not said this long after the host's word (the 4 s the
                                        delay reads, the SPIKE_MS a jump turns to lag in, a second) */
typedef struct {
	u16 hi[PING_SECS];                 /* this remote PC's longest round trip in each of the last seconds (as g_ping_hi) */
	u8  seen[PING_SECS];
	u32 sec;
	u8  spike, told;                   /* a jump going on (the joiner's rule); told: put down to the host or said whose */
	u32 from, last, low_at;            /* ...its first and last high round trip, the last normal one */
	int peak, usual;
} HLink;
static HLink g_hl[NPL];                /* host: each remote PC's link (see "The host's own connection") */
static u32 g_hl_at[UNSTABLE_N], g_hl_i, g_hl_said_at;   /* host: its own hiccups (| 1), the warning's time */
static u32 g_host_note_at;             /* joiner: when the host last said its own connection hiccuped (| 1) */
static u32 g_hspike_at[UNSTABLE_N], g_hspike_i, g_hspike_said_at;   /* joiner: the host's hiccups it saw, the line's time */
static u8  g_pend;                     /* joiner: a spike over, waiting HL_NOTE_WAIT_MS for the host's word */
static u32 g_pend_from, g_pend_at, g_pend_len, g_pend_tick;
static int g_pend_peak, g_pend_usual;
static u32 g_stall_at;                 /* GetTickCount when this PC last came back from a stall (STALL_MS), 0 none */
static u32 g_recv_prev;                /* the receive before this frame's: what it reads came after it ("The host's own connection") */
#define STALL_MS        250          /* this long without receiving: this PC's game stopped (a hitch, a load) */
static int g_ping_hi_last = -1;        /* ...the last longest one known (kept while no packets come: a level load) */
static u32 g_stall_frames, g_stall_ticks, g_last_stall_log;   /* frames held back by others' inputs */
/* Time sync (rollback): each PC sends how far its ticks are past the inputs it has of the
 * receiver's player (adv). With the same latency both ways, (ours - theirs) / 2 is how many
 * ticks this PC runs ahead of the other in real time; the PC ahead leaves out one tick in every
 * SYNC_EVERY until it isn't. A joiner keeps in time with the host; the host leaves out ticks only
 * while it's ahead of every joiner. Never faster: the old catch-up ran one extra tick every
 * frame, frames with no tick due included, which at high frame rates ran the game about 3x as
 * fast. */
#define SYNC_EVERY      8
static u32 g_sync_skip_at, g_sync_skipped;
static u32 g_sync_extra_at, g_sync_extra;   /* joiner: a tick more a frame while behind the host ("A slow player pays") */
/* Rollback (delay 0, the default): this PC's input runs at once, the others' are predicted, and
 * a wrong guess puts the game back (rollback.c) and runs the ticks again */
#define ROLLING         (g_delay == 0)
#define RB_AHEAD        (ROLLBACK_KEPT_TICKS - 2)   /* ticks run past the last real input of any player, at most */
/* A slow player pays (2026-12-04, roadmap step 1 H; a player's note: "if someone has a really bad pc or internet he
 * should be the one suffering the majority of the consequences"). An input reaches the other players a joiner's one
 * way to the host plus the other's one way later (every input goes through the host), and a PC runs at most RB_AHEAD
 * ticks past the inputs it has: past that it waits. Every PC used to wait for the slowest one's inputs, the host
 * included. Now:
 *   - The host's deadline (protocol 38). A joiner's input of tick t not on the host by the time it runs tick t +
 *     late_deadline is decided there (late_decide): the guess every PC runs for a missing input (rb_fill_frames: the
 *     last tick's buttons held, no aim, no emote), nothing pressed once LATE_RELEASE ticks in a row were decided. It
 *     goes to every PC as the player's input, and the one that comes late is dropped. The deadline is as late as lets
 *     every other joiner have it in time: RB_AHEAD less a frame less the longest one way of the others (counted at
 *     most at the pass mark, NET_PING_PASS_MS: a slower one waits for its own part). So the host and the others never
 *     wait for a late input; the slow PC's own game is put right instead.
 *   - The slow PC gets the host's decisions of its own player's ticks (own_decided; the host's ack of its player
 *     says up to where the decisions it sent are all of them). One that differs from what it ran sends its game back
 *     (a rollback from the ring, or beyond the ring from a checkpoint: own_deep), and until the host's word comes its
 *     own inputs aren't final: its state hashes, its history and the match's end wait for it (own_final).
 *   - Its own delay. A joiner whose round trip is too long makes its own inputs delay_wanted ticks ahead of the ticks
 *     it runs (g_own_delay): its controls lag, and its inputs reach the host before the deadline, so the host seldom
 *     decides them. The time sync (ahead) sees a PC whose inputs come early as ahead and leaves out its ticks until it
 *     runs half the delay behind the host. With its one way L ticks and the deadline D, an input made d ticks ahead
 *     reaches the host at t - d/2 + L + a frame: d = 2 (L + LATE_SLOP - D). Alone with the host (D 9), a joiner needs
 *     none up to a 233 ms round trip; with others near the pass mark, less. A spectator never makes anyone wait, and the
 *     host never delays (its own players' round trip is 0). */
#define LATE_SLOP       2            /* ticks: a frame an input waits on the host, and a tick of jitter */
#define LATE_RELEASE    30           /* a joiner's inputs decided this many ticks in a row (0.5 s): nothing pressed after */
#define LATE_RUNS_MAX   8            /* send_inputs: streams of a joiner's decided ticks sent it in one packet, at most (with
                                        8 others' 2 each: input_unpack's 2 * NPL) */
#define OWN_DEEP_MS     200          /* a slow PC put right from a checkpoint at most this often (the decisions of a few
                                        frames go back together) */
#define LAG_DELAY_MAX   30           /* ticks (500 ms): past it the others wait again */
#define LAG_DOWN_MS     3000         /* the delay shrinks once it's wanted lower this long, */
#define LAG_STEP_MS     250          /* ...a tick at a time */
#define LAG_SAY_MS      20000        /* the player told at most this often, */
#define LAG_SAY_MIN     3            /* ...of a delay this long (50 ms) or this much longer than the last one said */
#define NO_TICK         0xffffffffu
/* The host's "Max latency allowed" (Arklite.ini [host] max_latency, ms; 0, the default: off). A player whose round trip
 * to the host stays over it MAX_LATENCY_MS is kicked for a minute: a host that wants no slow players at all. Everyone
 * can play otherwise; a slow player pays for its own ping anyway (above). Spectators never count. */
#define MAX_LATENCY_MS  10000
#define MAX_LATENCY_MIN 50
static u32 g_max_latency;              /* host: ms, 0 off (read at each level's start) */
static u32 g_dec_at[NPL][RING];        /* host: t + 1 where player p's tick t was decided ("A slow player pays") */
static u8  g_dec_cmp[NPL][RING];       /* host: ...and its own input of that tick came later and was compared */
static u32 g_dec_streak[NPL];          /* host: p's ticks decided in a row */
static u32 g_dec_n[NPL], g_dec_diff[NPL];   /* host: p's ticks decided in the last 30 s, and of them, its own came and differed */
static u32 g_dec_level, g_dec_level_diff;   /* host: this level's */
static u32 g_own_conf;                 /* joiner: its own inputs of ticks < this are final (the host's word, its corrections run) */
static u32 g_own_conf_in;              /* joiner: the host's latest word (taken in the frame after its decisions are run) */
static u32 g_own_bad = NO_TICK;        /* joiner: the first tick of its own the host decided otherwise, not run again yet */
static u32 g_own_dec[RING];            /* joiner: t + 1 where the host decided its tick t (make_input keeps it) */
static u32 g_own_fixed, g_own_rb, g_own_deep, g_own_deep_ticks, g_own_deep_us, g_own_lost;   /* joiner: the last 30 s's */
static u32 g_own_level_fixed, g_own_level_deep;   /* joiner: this level's */
static u32 g_own_deep_at;              /* joiner: when it was last put right from a checkpoint */
static int g_ck_rerun;                 /* own_deep's re-run: checkpoints taken as it passes them (ck_frame) */
#define ONgSoundOn      (*(u8 *)0x5eb757)           /* SS2 "a sound driver is there": every sound call checks it */
static u32 g_verified;                 /* ticks < this ran with every player's real inputs */
static int g_rb_started;               /* the engine is on for this match */
static int g_rb_off;                   /* it had no memory this session: not tried again every frame (2026-11-28) */
static u8  g_sound_on;                 /* ONgSoundOn as the game had it */
static u32 g_rollbacks, g_resim_ticks, g_rb_failed, g_rb_deepest, g_rb_frames;
/* ("What a rollback changed on screen") */
enum { SEEN_DEATH_LATE, SEEN_DEATH_BACK, SEEN_SHOTS_LATE, SEEN_SHOTS_BACK, SEEN_JAM_LATE, SEEN_JAM_BACK, SEEN_JUMP, SEEN_KINDS };
static const char *const g_seen_name[SEEN_KINDS] = { "deaths late", "deaths taken back", "shots at once", "shots taken back",
                                                    "jams late", "jams taken back", "jumps" };
static u32 g_seen[SEEN_KINDS], g_seen_30[SEEN_KINDS], g_seen_lines;
#define SEEN_JUMP_UNITS  8.0f   /* units: a player put this far from where the first run had them */
#define SEEN_SHOTS_MAX   12     /* rounds: more is a reload or a pickup, not shots */
#define SEEN_LINES_MAX   300
typedef struct { u8 *c, *w; int health, ammo, jammed; float pos[3]; } Seen;

/* "deaths late 2, shots at once 5, ...": the kinds counted in c, or "" */
static void seen_text(const u32 *c, char *out, u32 size)
{
	out[0] = 0;
	for (int k = 0; k < SEEN_KINDS; k++)
		if (c[k] && str_len(out) + 40 < size) fmt(out + str_len(out), "%s%s %u", out[0] ? ", " : "", g_seen_name[k], c[k]);
}

static u32 g_rb_us_sum, g_rb_us_max, g_rb_restore_us_max, g_rb_timed;   /* rollback cost since the last 30 s log line */
/* Since the last 30 s log line (the netcode's measurements): the frames that waited, by the player whose
 * input held them; the rollbacks by the player whose input was guessed wrong, and what differed first
 * (0 buttons: words 0-1, 1 aim and look: 7-10, 2 other analogs: 2-6, 3 word 11: F2, emote, who's in);
 * and a rollback's time putting memory back, and running the ticks again */
static u32 g_wait_by[NPL], g_rb_by[NPL][4], g_rb_restore_us_sum, g_rb_rerun_us_sum, g_rb_rerun_ticks;

/* The performance counter's low half: differences over short spans only; us() turns them into
 * microseconds (32-bit math: -nostdlib has no 64-bit division) */
static u32 counter(void)
{
	unsigned long long now = 0;
	QueryPerformanceCounter(&now);
	return (u32)now;
}

static u32 us(u32 counts)
{
	static u32 per_us;
	if (!per_us) {
		unsigned long long f = 0;
		QueryPerformanceFrequency(&f);
		per_us = (f >> 32) ? 0xffffffffu / 1000000u : (u32)f / 1000000u;
		if (!per_us) per_us = 1;
	}
	return counts / per_us;
}

/* Every player's inputs, by tick: this PC's own made here (g_gen), the others' as they came */
static u32 g_in[NPL][RING][12];
static u32 g_in_at[NPL][RING];         /* tick + 1 of the input in the slot, 0: none */
static u32 g_have[NPL];                /* others' inputs are here for ticks < g_have[p] */
static u32 g_pred[NPL][RING][12];      /* rollback: the input each other player's tick last ran with */
static u32 g_pending[12], g_last_local[12];
static int g_has_pending;

/* The match: players 0..g_nplayers-1, this PC's is g_slot (the host's 0) */
static u32 g_nplayers = 2;
static int g_slot;
static u32 g_gone, g_left;             /* players who stopped answering / said goodbye: they stand */
static u32 g_wait_since;               /* host, S_WAIT: when the reload for the match came */

/* Joining a session in progress (see "Joining a game in progress") */
static u32 g_absent;                   /* players nobody plays (yet): no character, inputs made by the host */
static u32 g_base[NPL];                /* a player added during the session: its inputs start at this tick */
static u32 g_on_from[NPL], g_off_from[NPL];   /* host: player p has a character in ticks on_from..off_from-1 */
static u32 g_load_players;             /* the players the session's level loaded with */
static int g_catchup;                  /* joiner: the session being loaded is joined in progress */
static int g_joining;                  /* joiner: 1 catching up (S_CATCHUP), 2 in sync, not in the game yet */
static int g_watch_want;               /* joiner: this PC's player wants a spectator's place (HELLO.watch; "Spectators") */
static u32 g_lobby_spectators;         /* joiner: the spectators' places taken, as the host's LOBBY said */
static u32 g_lobby_places, g_lobby_capacity;   /* joiner: the players' places taken, and how many there are */
static int g_move_asked;               /* joiner: /spectate or /join asked the host for the other kind of place */
static int g_move_pending;             /* joiner: the move's ask goes out and the reload starts at the next update */
static int g_hello_lobby;              /* joiner: send_hello says phase 0 (the move's ask, before its reload) */
static u32 g_move_seq;                 /* joiner: its moves so far (HELLO.move), from a random start each Oni */
static u32 g_spect_names;              /* joiner: the spectators' places the host's PKT_NAMES names (bits PLS..) */
static int g_queue_want;               /* joiner: its spectator is in the queue to play (/join on a full roster) */
static int g_queue_pos, g_queue_len;   /* joiner: its place in the queue (0: not known yet), and the queue's length */
static u8 g_queue_all[NPL];            /* joiner: every spectator's place in the queue, as the host last sent it (0: not in it) */
static int g_queue_open;               /* joiner: the host says a player's place can be taken now */
static u32 g_queue_tried;              /* joiner: when the queue's first last asked for a player's place */
static u32 g_queue_ticket;             /* host: the queue's tickets so far */
static u32 g_live_from;                /* joiner, joining 2: the tick it went over to the host's live inputs */
static u32 g_cu_start_tick, g_cu_start_hash;   /* joiner: the host's level start */
static u32 g_cu_failed;                /* joiner: the session whose replay came out differently */
static u8  g_cu_sound;                 /* joiner: ONgSoundOn before catching up (muted meanwhile) */
static u32 g_cu_began;                 /* joiner: when catching up began */
static u32 *g_hist;                    /* every player's input of every tick of the session, [tick][NPL][12] */
static u32 *g_hist_hash;               /* the host's state hash of every HASH_EVERY-th tick, 0: not known */
static u8  *g_hist_got;                /* joiner: the ticks that came */
static u32 g_hist_n;                   /* the ticks kept (joiner: here without a gap) */
static u32 g_hist_cap, g_hist_committed;
static int g_hist_ok;                  /* host: the history covers the whole session */
static int g_hist_cut;                 /* it stopped (hist_append): ticks < g_hist_n are kept, for the recording */
static u32 g_hist_avail, g_hist_nplayers;   /* joiner: the host's, as its last PKT_HIST said */
static u32 g_hist_req_at, g_hist_req_to;    /* joiner: the last request, and the tick it asked up to */

static u32 g_seed, g_local_seed;       /* the host's, put in place before the first tick */
static u32 g_start_hash, g_start_tick, g_start_fpu;
static u32 g_last_hello;
static int g_lost_left;                /* joiner S_LOST: the host said goodbye, not silence */
static u32 g_frames[NPL][NET_UPDATE_MAX][12];   /* each player's records for the update's ticks; [0] the update's own */

typedef struct { u32 index, flags; int health; float pos[3], facing, vel[3]; } CharSum;
static struct { u32 tick, hash, n, seeds[2]; CharSum chars[MAX_CHARS]; } g_mine[HASH_SLOTS];
static u32 g_published[HASH_SLOTS];      /* rollback: the tick each slot's hash went out for (verified) */
static u32 g_last_hash_tick, g_last_hash;
static u32 g_checks, g_bad_checks, g_first_bad;
/* host: the players it told everyone are out of sync with it, this session (bit per place). The
 * hashes are compared between the host and each joiner only, so a desync showed on those two PCs
 * alone: 2026-11-20 (v0.6.0), a dedicated server's third player came apart from it and the other
 * player, in sync with the server, saw no sign of it for the 3 minutes the match went on. */
static u32 g_oos_said;
/* joiner: the host's g_oos_said, this PC left out. Every PC is told of a desync (2026-11-22, test build a8e213c,
 * session L31-8724dcb9): only the host and the joiner whose hash differed showed "Out of sync"; the other two
 * players, in sync with the host, had a chat line that scrolled away, played on and asked afterwards. Now
 * their screens say which player and the server came apart (mp_hud.c), as long as the match lasts. */
static u32 g_oos_heard;
/* Resync (/callvote resync, see "Resync" by the votes): every PC goes back to a checkpoint whose
 * state hash every PC had alike, and runs the ticks since again with the inputs everyone had */
#define CKPT_EVERY      120          /* a checkpoint every 2 s of ticks (every other state hash) */
#define CKH_N           16           /* the host's hash results at checkpoint ticks kept (g_ckh) */
#define RS_CLEAR_TICKS  1800         /* 30 s in sync past a resync: the next one may use the newest checkpoint again */
#define RS_LOUD_TICKS   60           /* a resync's re-run: the last second's one-shot sounds as a rollback's, older ones silent */
static u32 g_rs_gen;                   /* resyncs this session (every PC; the host's decides): hashes compare within one */
static u32 g_oos_now;                  /* a state hash differed since the last resync (this PC's own comparisons) */
static u32 g_ck_last;                  /* the last checkpoint tick taken or passed */
static u32 g_ck_zero;                  /* joiner: tick 0's checkpoint tried this level ("A slow player pays") */
static u32 g_ck_kept, g_ck_missed;     /* checkpoints this level: kept, and not (out of the ring by the time final, no room) */
static struct { u32 tick, ok, bad; } g_ckh[CKH_N];   /* host: links whose hash at a checkpoint tick matched / differed */
static u32 g_rs_tick, g_rs_secs;       /* host: the last resync's checkpoint tick and seconds back (PktInput) */
static u32 g_rs_floor;                 /* the next resync goes back before this tick (0: any checkpoint); the host's, sent */
static u32 g_rs_clear_at;              /* host: a hash in sync at this tick or later lifts g_rs_floor */
static u32 g_rs_want, g_rs_want_gen, g_rs_want_tick, g_rs_want_secs;   /* a resync to make at the next frame */
static u32 g_rewound_secs;             /* the HUD's "Rewound N seconds..." under "FIGHT!" (0: none) */
/* Per hash slot, the full image of each character in use (character, then active data), for
 * the dump written at the first desync: Arklite-desync-host.bin / -join.bin */
typedef struct { u32 index, pad; u8 img[IMG_SIZE]; } CharImage;
static CharImage (*g_images)[IMG_CHARS];
static u32 g_nimages[HASH_SLOTS];
static u8 *g_cam_set;                  /* the character the joiner's camera was pointed at */
static u8 g_cam_held;                  /* this PC's camera is standing for players_killcam */
static u32 g_npackets_sent, g_npackets_recv, g_ninputs_recv, g_last_status, g_send_errors;
static u32 g_bad_input_packets;   /* "Damaged input packets": this session's */

/* The lobby */
static int g_match_pending;            /* the level was reloaded for the match: start synced */
static int g_warm;                     /* this synced session (or the one being reloaded) is a warm-up */
static int g_rec_warm;                 /* the session being recorded is a warm-up (g_warm may be the next one's by its end) */
static u32 g_rec_mseed[2];             /* the seeds its level loaded with (g_match_seed may be the next one's by its end) */
#define JOURNAL_MAX (60u * 60u * 120u)   /* frames kept for the recording: two hours at 60 a second */
static u8 *g_journal;                 /* per rolling frame: ticks run, rollback depth, flags (1 waited) */
static u32 g_journal_n;
static int g_playback;                 /* ARKLITE_PLAYBACK: a recording plays, no network (see "Playback") */
static int g_pb_started, g_pb_said;    /* playback: its settings in place; its end logged (pb_end) */
static u32 g_pb_from = 0xffffffffu;    /* playback: the tick it plays at the game's speed from, shown (ARKLITE_PLAYBACK_REALTIME) */
static u32 g_pb_t0;                     /* playback: GetTickCount at its first tick (pb_end) */
/* bench.c: -1 no playback, 0 before ARKLITE_PLAYBACK_REALTIME's tick, 1 at the game's speed, 2 ended */
int net_playback_phase(void)
{
	if (!g_playback) return -1;
	if (g_pb_said) return 2;
	return g_pb_from != 0xffffffffu && (u32)g_ticks >= g_pb_from;
}
static u32 pb_num(const char **s, int hex);
static void pb_start(void);
static void pb_fill(void);
static void pb_end(const char *how);
static int pb_load(const char *path);
static u32 g_fight_at;                 /* GetTickCount when this PC's match began (begin_run), 0: none */
#define FIGHT_MS 2000                  /* how long "FIGHT!" is on screen (mp_hud.c) */
static int g_lobby_match;              /* joiner: a match is on at the host, without this PC */
static int g_quiet_end;                /* every PC is reloading: no goodbye */
static u32 g_go_session, g_go_taken;   /* host: the last reload's number; joiner: the last one it followed */
static u32 g_last_join;                /* host: when a player last came */
static int g_ready, g_f3_down;         /* this PC's player pressed F3 */
static u32 g_countdown_end;            /* host: GetTickCount at 0, 0: no countdown */
static u32 g_lobby_players = 1, g_lobby_ready, g_lobby_countdown = 0xffffffffu, g_lobby_rx;   /* joiner: the host's view */
static int g_host_heard;               /* joiner: a LOBBY arrived in this lobby */
static u32 g_last_name, g_name_sent;   /* joiner: when our name last went out, and mp_name_serial() then */
static u32 g_names_serial = 1, g_names_local;   /* host: changes with any player's name */
static u32 g_match_seed, g_match_local_seed;   /* the RNGs the match's level loads with */
static u32 g_problem, g_problem_at;    /* NETBAD_* last seen (refused / refusing), and when */
static int g_problem_hidden;           /* g_problem is being fixed by itself: logged, not on screen */
static u32 g_fixing_since, g_fixing_last;   /* host: refusals the joiner may fix itself, first and last */
/* The match's limits: the host's from Arklite.ini [host] (the Host dialog), the joiner's from LOBBY */
static u32 g_time_limit = 10;          /* minutes, 0: none */
static int g_score_limit = 20;         /* 0: none */
static int g_next_time = -1;           /* host: the next match's (limits_next), -1: no change */
static int g_next_score, g_next_score_on;
static u32 g_next_rules;                /* host: the mutators the F1 screen's Admin page set for the next session ("The admin's settings") */
static int g_next_rules_on;
/* The Host dialog's character checkboxes (NET_CHARS_*): every PC applies the host's, from LOBBY,
 * before any level of a session loads, so a choice of a character left out is the map's class on
 * every PC alike (players.c, char_menu_class_allowed) */
static u32 g_char_rules = NET_CHARS_ALL;
/* host: the message of the day (Arklite.ini [host] motd, the Host page), a server line to each
 * player who enters, after "Name entered the game"; "": none. The host sees it too, once per
 * hosting: a dedicated server's console when it starts (and in status), a listen host in its
 * chat when its first session starts (motd_show). */
static char g_motd[NET_MOTD_MAX];
static int g_motd_shown;
static void clean_text(char *s, u32 size);

static void motd_load(void)
{
	ini_text("host", "motd", "", g_motd, sizeof g_motd);
	clean_text(g_motd, sizeof g_motd);
	g_motd_shown = 0;
}

static void motd_show(void)
{
	char t[CHAT_MAX];
	if (g_mode != NET_HOST || !g_motd[0] || g_motd_shown) return;
	g_motd_shown = 1;
	if (server_running()) {
		server_print("Message of the day (each player gets it on entering): %s", g_motd);
		return;
	}
	fmt(t, "Server MOTD: %s", g_motd);
	chat_server(t);
}
static int g_peer_ping[NPL];           /* joiner: each player's round trip to the host, as the host said */
/* After the match (S_OVER) */
static u32 g_over_at;
static u8 *g_look_who;                 /* whose camera turns after the match; 0: start again from the character */
static int g_end_ready, g_fire_down, g_over_lost;
static u32 g_end_players, g_end_ready_count, g_end_left_ms, g_end_rx;   /* joiner: the host's view */

/* A level reload that waits for the live dialogs to close (reload_level) */
static u32 g_reload;                   /* level + 1, 0: none */
static const char *g_load_step;        /* why net.c loads the level next: the loading popup's first line (level_load) */
static int g_reload_seeds;             /* load it with g_match_seed / g_match_local_seed */
static char g_next_folder[64];         /* the next level load mounts this CustomLevels folder first (a voted map) */
/* host, after a map change: its lobby waits for the players who were there (CHANGE_WAIT_MS at most),
 * so the warm-up starts with all of them instead of alone, with each catching up and one more reload */
#define CHANGE_WAIT_MS  20000
static u32 g_change_players, g_change_until;
static int vote_frame(u32 now);
static void vote_received(const u8 *buf, u32 n);
static void vmaps_serve(int l, const PktVMapsReq *q);
static void vmaps_received(const PktVMaps *p);
static void vmaps_reset(void);
static void ginfo_received(const u8 *buf, u32 n);
static int info_parse(const u8 *buf, u32 n, const SOCKADDR_IN *from, NetServerInfo *out);
static void rules_take(void);
static void vote_message(int l, const char *text);
static void admin_message(int l, const char *text);
static void admin_received(const char *text);
static void admin_frame(void);
static void admin_reset(void);
static int g_adm_dirty;   /* host: the settings changed: every admin gets them (admin_frame) */
static void vote_keys(void);
static void vote_reset(void);

/* The server, as the Host dialog (or Arklite.ini [host]) has it */
static char g_server_name[NET_SERVER_NAME_MAX] = "New Oni multiplayer game";
static u32 g_max_players = NET_PLAYERS_MAX;
static u32 g_server_id;
static int g_startup_mode;             /* set by the environment or Arklite.ini [net], not the menu */
/* Dedicated server (server.c; "Dedicated server" below): the host's player always watches and
 * isn't one of the players; joiners learn it from LOBBY */
static int g_dedicated;                /* host: this is a dedicated server */
static u32 g_host_since;               /* host: when it began hosting (the Join page's Server Uptime) */
static int g_ded_host;                 /* joiner: the host said it's one */
static const char *g_lobby_note;       /* the next send_lobby_addr's note (a kick's) */
static char g_kick_note[64];           /* joiner: the server removed this PC: why ("" no) */
/* host: addresses its admin removed (kick: for some minutes, ban: until the server closes) */
#define BANS 16
static struct { u32 addr, until; int on; char note[64], name[MP_NAME_MAX]; } g_ban[BANS];   /* until: GetTickCount, 0: no end */

/* Votes and player numbers (see "Votes"): the host's table of internet addresses and their
 * numbers, kept for as long as it hosts; a listen host's own player is 1 */
#define PIDS 64
static struct { u32 addr, id; } g_pid[PIDS];
static u32 g_npid, g_pid_next = 1, g_pid_host;
static u32 g_slot_pid[NPL];            /* joiner: each player's number, as the host's NAMES said */

static void pid_start(void)
{
	memset(g_pid, 0, sizeof g_pid);
	memset(g_slot_pid, 0, sizeof g_slot_pid);
	g_npid = 0;
	g_pid_next = 1;
	g_pid_host = g_dedicated ? 0 : g_pid_next++;   /* a dedicated server's own player isn't one of the players */
}

/* host: the number of the players at that address; make: a new one gets the next */
static u32 pid_of(u32 addr, int make)
{
	for (u32 i = 0; i < g_npid; i++)
		if (g_pid[i].addr == addr) return g_pid[i].id;
	if (!make || g_npid == PIDS) return 0;
	g_pid[g_npid].addr = addr;
	g_pid[g_npid].id = g_pid_next++;
	g_names_serial++;   /* the joiners' /players */
	return g_pid[g_npid++].id;
}

static const char *ban_note(u32 addr)
{
	u32 now = GetTickCount();
	for (int i = 0; i < BANS; i++) {
		if (!g_ban[i].on || g_ban[i].addr != addr) continue;
		if (g_ban[i].until && (int)(now - g_ban[i].until) >= 0) {
			g_ban[i].on = 0;
			continue;
		}
		return g_ban[i].note;
	}
	return 0;
}

const char *net_kick_note(void) { return g_kick_note; }
u32 net_server_port(void) { return g_port; }   /* server.c's Linux console listens on it (TCP) */
static int g_hashed, g_join_installed;

/* ---- Players and links ---------------------------------------------------------------------- */

static int gone(int p) { return (g_gone >> p & 1) != 0; }
static int absent(int p) { return (g_absent >> p & 1) != 0; }

/* Player p's inputs come over the network (or, on the host, are made up for one who's gone) */
static int remote(int p) { return p >= 0 && p < (int)g_nplayers && p != g_slot; }

/* What this PC has of player p's inputs: ticks < have_of(p) */
static u32 have_of(int p) { return p == g_slot ? g_gen : g_have[p]; }
/* how far player p's own inputs came (the time sync): on the host a joiner's real ones, not the host's decisions of them
 * ("A slow player pays"), or a PC that fell behind would look in step and never catch up */
static int late_player(int p);
static u32 sync_have(int p) { return g_mode == NET_HOST && late_player(p) && g_link[p].real_hi ? g_link[p].real_hi : g_have[p]; }

/* The other players' inputs are all here for ticks < remote_min() */
static u32 remote_min(void)
{
	u32 m = 0xffffffffu;
	for (int p = 0; p < (int)g_nplayers; p++)
		if (remote(p) && g_have[p] < m) m = g_have[p];
	return m == 0xffffffffu ? g_gen : m;
}

/* A link to a PC still in this lobby or match (one catching up gets no inputs yet) */
static int live(int l)
{
	return l >= 0 && l < NPL && g_link[l].used &&
	       !(g_state != S_LOBBY && g_mode == NET_HOST && (gone(l) || g_link[l].waiting || g_link[l].joining == 1));
}

/* host: the IP a PC is at, for what goes by address (kicks and bans, votes' player numbers,
 * reloads): a relayed player's own, as the helper saw it (helper.c "Strict NATs"), never the
 * helper's that every relayed player shares (a kick would shut them all out) */
static u32 ip_of(const SOCKADDR_IN *a)
{
	u32 real = g_mode == NET_HOST ? helper_relay_peer(a->addr, a->port, 0) : 0;
	return real ? real : a->addr;
}

static int link_of(const SOCKADDR_IN *a)
{
	for (int l = 0; l < NPL; l++)
		if (g_link[l].used && g_link[l].addr.addr == a->addr && g_link[l].addr.port == a->port) return l;
	return -1;
}

/* A spectator's place (the Join page's Spectate, or a joiner's /spectate): never one of the
 * session's players (see "Spectators") */
static int spect_place(int l) { return l >= PLS && l < NPL; }

/* ---- A slow player pays (see LATE_SLOP) ---- */

/* A round trip's one way in ticks, rounded up, counted at most at the pass mark (not known: at the pass mark) */
static u32 late_lag(int ms)
{
	if (ms < 0 || ms > NET_PING_PASS_MS) ms = NET_PING_PASS_MS;
	return ((u32)ms * 60 + 1999) / 2000;
}

/* The host's deadline for a joiner's input, in ticks past its tick, with the others' longest one way lag ticks */
static u32 late_deadline(u32 lag)
{
	return RB_AHEAD - 1 > lag + 2 ? RB_AHEAD - 1 - lag : 2;
}

/* joiner: a new host: nothing known of the way there yet */
static void own_delay_reset(void)
{
	memset(g_ping_hi, 0, sizeof g_ping_hi);
	memset(g_ping_seen, 0, sizeof g_ping_seen);
	memset(g_spike_at, 0, sizeof g_spike_at);
	g_ping_hi_sec = 0;
	g_ping_hi_last = -1;
	g_own_delay = g_own_delay_low_at = g_own_delay_said = g_own_delay_said_at = g_own_delay_logged = g_own_delay_log_at = 0;
	g_own_delay_fast = g_spike = 0;
	g_spike_from = g_spike_last = g_spike_low_at = g_spike_i = g_unstable_said_at = 0;
	g_spike_peak = g_spike_usual = 0;
	memset(g_hspike_at, 0, sizeof g_hspike_at);
	g_host_note_at = g_hspike_i = g_hspike_said_at = 0;
	g_pend = 0;
}

/* joiner: a round trip into its second's longest */
static void ping_second(u32 rtt, u32 now)
{
	u32 sec = now / 1000;
	if (sec != g_ping_hi_sec) {
		for (u32 s = 1; s <= PING_SECS && s <= sec - g_ping_hi_sec; s++) {
			g_ping_hi[(g_ping_hi_sec + s) % PING_SECS] = 0;
			g_ping_seen[(g_ping_hi_sec + s) % PING_SECS] = 0;
		}
		g_ping_hi_sec = sec;
	}
	if (rtt > 0xffff) rtt = 0xffff;
	if (rtt > g_ping_hi[sec % PING_SECS]) g_ping_hi[sec % PING_SECS] = (u16)rtt;
	g_ping_seen[sec % PING_SECS] = 1;
}

/* joiner: its usual round trip (see "Spikes"), -1 not known yet (4 seconds with one at least) */
static int ping_usual(u32 now)
{
	u32 age = now / 1000 - g_ping_hi_sec, n = 0;
	int best = -1;
	if (!g_ping_hi_sec || age >= PING_SECS) return -1;
	for (u32 s = 0; s < PING_SECS - age; s++) {
		u32 i = (g_ping_hi_sec - s) % PING_SECS;
		if (!g_ping_seen[i]) continue;
		n++;
		if (best < 0 || g_ping_hi[i] < best) best = g_ping_hi[i];
	}
	return n >= 4 ? best : -1;
}

/* joiner: a round trip to the host, measured */
static void spike_frame(u32 now);
static void ping_hi_note(u32 rtt, u32 now)
{
	int usual;
	spike_frame(now);   /* (also between games: a spike in the lobby ends there) */
	usual = g_spike ? g_spike_usual : ping_usual(now);
	if (usual >= 0 && rtt > NET_PING_PASS_MS && rtt >= 2 * (u32)usual) {
		if (!g_spike) {
			g_spike = 1;
			g_spike_from = now;
			g_spike_peak = 0;
			g_spike_usual = usual;
		}
		g_spike_last = now;
		if (g_spike == 1) {   /* (kept out of g_ping_hi: see "Spikes") */
			if ((int)rtt > g_spike_peak) g_spike_peak = (int)rtt;
			return;
		}
	} else {
		g_spike_low_at = now;
	}
	ping_second(rtt, now);
}

/* joiner: the host said its own connection hiccuped at or after a jump that began at from ("The host's own connection") */
static int host_note_covers(u32 from)
{
	return g_host_note_at && (int)(g_host_note_at - (from - HL_NOTE_BEFORE_MS)) >= 0;
}

/* joiner: a spike that's over, put down to the host's connection (its word came) or, after HL_NOTE_WAIT_MS (or at
 * once, force), to this PC's own */
static void spike_settle(u32 now, int force)
{
	char t[CHAT_MAX];
	u32 n = 0;
	int host = host_note_covers(g_pend_from);
	if (!host && !force && now - g_pend_at < HL_NOTE_WAIT_MS) return;
	g_pend = 0;
	if (host) {
		g_hspike_at[g_hspike_i++ % UNSTABLE_N] = now | 1;
		for (int i = 0; i < UNSTABLE_N; i++)
			if (g_hspike_at[i] && (int)(now - g_hspike_at[i]) < UNSTABLE_MS) n++;
		log_msg("net: ping spike: round trip up to %d ms for %u ms (usual %d ms): the host's own connection, the host "
		        "says, not this PC's; %u of the host's in the last %d s (tick %d)", g_pend_peak, g_pend_len, g_pend_usual, n,
		        UNSTABLE_MS / 1000, g_pend_tick);
		if (n >= UNSTABLE_N && (!g_hspike_said_at || (int)(now - g_hspike_said_at) >= UNSTABLE_MS)) {
			chat_warning("The host's connection is unstable: everyone waits for it");
			g_hspike_said_at = now | 1;
		}
		return;
	}
	g_spike_at[g_spike_i++ % UNSTABLE_N] = now | 1;
	for (int i = 0; i < UNSTABLE_N; i++)
		if (g_spike_at[i] && (int)(now - g_spike_at[i]) < UNSTABLE_MS) n++;   /* (signed: | 1 can be a ms ahead of now) */
	log_msg("net: ping spike: round trip up to %d ms for %u ms (usual %d ms); the delay comes back down at once; %u "
	        "spike(s) in the last %d s (tick %d)", g_pend_peak, g_pend_len, g_pend_usual, n, UNSTABLE_MS / 1000, g_pend_tick);
	if (n >= UNSTABLE_N && !spect_place(g_slot) && (!g_unstable_said_at || (int)(now - g_unstable_said_at) >= UNSTABLE_MS)) {
		fmt(t, "Your connection is unstable: your ping jumps to %d ms (Wi-Fi?)", g_pend_peak);
		chat_warning(t);
		g_unstable_said_at = now | 1;
	}
}

/* joiner, each frame of a game: a high ping's end, or its turn from a spike to lag (see "Spikes") */
static void spike_frame(u32 now)
{
	if (g_pend) spike_settle(now, 0);
	if (g_spike == 1 && now - g_spike_from > SPIKE_MS) {
		g_spike = 2;
		ping_second((u32)g_spike_peak, now);   /* (lag: the delay keeps it as before) */
		log_msg("net: round trip over %d ms (usual %d ms) for more than %d s: high ping, not a spike (tick %d)",
		        g_spike_usual * 2 > NET_PING_PASS_MS ? g_spike_usual * 2 : NET_PING_PASS_MS, g_spike_usual, SPIKE_MS / 1000, g_ticks);
	}
	if (g_spike == 2 && now - g_spike_from >= PING_SECS * 1000u) {
		g_spike = 0;   /* (a ping that stays high is the usual one now) */
		return;
	}
	if (!g_spike || (int)(g_spike_low_at - g_spike_last) <= 0 || now - g_spike_last < SPIKE_BACK_MS) return;
	if (g_spike == 1) {
		g_own_delay_fast = 1;
		if (g_pend) spike_settle(now, 1);
		g_pend = 1;
		g_pend_from = g_spike_from;
		g_pend_at = now;
		g_pend_len = g_spike_last - g_spike_from;
		g_pend_tick = g_ticks;
		g_pend_peak = g_spike_peak;
		g_pend_usual = g_spike_usual;
		spike_settle(now, 0);   /* (at once when the host's word is already here) */
	} else {
		log_msg("net: the high ping is over (tick %d)", g_ticks);
	}
	g_spike = 0;
}

/* joiner: its longest round trip to the host over the last 4 seconds (jitter counts: a late input makes the others
 * wait as a slow one does); with no packet in that time, the last one known; -1 none */
static int ping_hi(u32 now)
{
	u32 age = now / 1000 - g_ping_hi_sec;
	if (!g_ping_hi_sec || age >= 4) return g_ping_hi_last;
	g_ping_hi_last = 0;
	for (u32 s = 0; s < 4 - age; s++)
		if (g_ping_hi[(g_ping_hi_sec - s) % PING_SECS] > g_ping_hi_last) g_ping_hi_last = g_ping_hi[(g_ping_hi_sec - s) % PING_SECS];
	return g_ping_hi_last;
}

/* joiner: the ticks its inputs should be made ahead, for them to reach the host before its deadline (LATE_SLOP);
 * unknown: the other joiners counted whose round trip isn't known yet (counted at the pass mark) */
static u32 delay_wanted(u32 now, int *own_ms, int *other_ms, int *unknown)
{
	int own = ping_hi(now), other = -1, ticks;
	u32 lag = 0;
	if (g_spike == 1 && g_spike_peak > own) own = g_spike_peak;   /* (a spike's round trips: see "Spikes") */
	*own_ms = own;
	*other_ms = -1;
	*unknown = 0;
	if (g_mode != NET_JOIN || !ROLLING || spect_place(g_slot) || own < 0) return 0;
	for (int q = 1; q < (int)g_nplayers; q++)   /* (the host's own players: no round trip; as late_decide counts them) */
		if (q != g_slot && !gone(q) && !absent(q)) {
			if (g_peer_ping[q] < 0) (*unknown)++;
			if (g_peer_ping[q] > other) other = g_peer_ping[q];
			if (late_lag(g_peer_ping[q]) > lag) lag = late_lag(g_peer_ping[q]);
		}
	*other_ms = other;
	ticks = ((own * 60 + 999) / 1000) + 2 * LATE_SLOP - 2 * (int)late_deadline(lag);
	return ticks <= 0 ? 0 : ticks > LAG_DELAY_MAX ? LAG_DELAY_MAX : (u32)ticks;
}

/* joiner, each frame of a game: the delay follows what's wanted, at once when more, slowly when less (a tick less
 * leaves a frame without an input: its keys go in the next); the player is told when it starts, grows or ends */
static void own_delay_frame(u32 now)
{
	int own, other, unknown;
	u32 want;
	char t[CHAT_MAX];
	spike_frame(now);
	want = delay_wanted(now, &own, &other, &unknown);
	if (spect_place(g_slot)) g_own_delay = 0;   /* (at once: a spectator's inputs tell the host how far it runs) */
	if (want > g_own_delay) {
		g_own_delay = want;
		g_own_delay_low_at = 0;
		g_own_delay_fast = 0;
	} else if ((want ? want + 1 : 0) < g_own_delay) {   /* (a tick to spare: a ping on a tick's edge didn't flip it) */
		u32 wait = g_own_delay_fast ? LAG_FAST_STEP_MS : LAG_DOWN_MS, step = g_own_delay_fast ? LAG_FAST_STEP_MS : LAG_STEP_MS;
		if (!g_own_delay_low_at) {
			g_own_delay_low_at = now;
		} else if (now - g_own_delay_low_at >= wait) {
			g_own_delay--;
			g_own_delay_low_at = now - (wait - step);
		}
	} else {
		g_own_delay_low_at = 0;
		g_own_delay_fast = 0;
	}
	if (g_own_delay != g_own_delay_logged && (now - g_own_delay_log_at >= 2000 || !g_own_delay || !g_own_delay_logged)) {
		char oth[48] = "";
		if (other >= 0) fmt(oth, ", the other joiners' up to %d ms", other);   /* (none, or none heard yet: "-1 ms" was logged) */
		log_msg("net: this PC's inputs are made %d ticks ahead (%d ms): its round trip to the host is up to %d ms%s (tick %d)",
		        g_own_delay, g_own_delay * 1000 / 60, own, oth, g_ticks);
		g_own_delay_logged = g_own_delay;
		g_own_delay_log_at = now;
	}
	/* (said only past the pass mark, as F1's yellow: under it the delay is the others' part, as at a match's start, the
	 * other joiners' pings not known yet and counted at the pass mark: "Your ping (104 ms) is high"; 2026-12-04 lab) */
	/* (nor while the host's word covers it: its own connection, not this PC's ping; "The host's own connection") */
	/* (nor while a spike's delay comes back down, g_own_delay_fast: it said "Your ping (315 ms) is high: your controls lag
	 * 483 ms" of a 669 ms spike's delay that was 133 ms a second later, 2026-12-06 f97bbe1; what stays is said once down.
	 * Nor while another joiner's round trip isn't known yet, unknown: counted at the pass mark, the delay is mostly theirs;
	 * at a session's start and after a catch-up it said "Your ping (171 ms) is high: your controls lag 116 ms", and 0 ticks
	 * were wanted 4 s later, once the host had said it) */
	if (own > NET_PING_PASS_MS && g_spike != 1 && !g_own_delay_fast && !unknown && g_own_delay >= LAG_SAY_MIN &&
	    g_own_delay >= g_own_delay_said + LAG_SAY_MIN &&
	    (!g_own_delay_said_at || now - g_own_delay_said_at >= LAG_SAY_MS) &&
	    !(g_host_note_at && now - g_host_note_at < HL_QUIET_MS) && !(g_spike && host_note_covers(g_spike_from))) {
		fmt(t, "Your ping (%d ms) is high: your controls lag %d ms so others don't wait", own, g_own_delay * 1000 / 60);
		chat_warning(t);
		g_own_delay_said = g_own_delay;
		g_own_delay_said_at = now;
	} else if (g_own_delay_said && now - g_own_delay_said_at >= LAG_SAY_MS &&
	           (!g_own_delay || (own >= 0 && own <= NET_PING_PASS_MS && g_own_delay <= want + 1))) {
		/* (back under the pass mark, the delay down to the others' part: with other joiners that part stays 1-5 ticks
		 * and never reaches 0, so "fine again" never came after a spike; 2026-12-05 4-player match, 0.8.0) */
		chat_warning("Your ping is fine again: your controls don't lag any more");
		g_own_delay_said = 0;
		g_own_delay_said_at = now;
	}
}

/* ---- The host's own connection (see g_hl) ---- */

static void chat_queue(int l, u32 from, u32 to, const char *text);
static int chat_link(int l);
#define HL_PROBE_EARLY_MS 200        /* one address: probes sent this much before its late round trip's went count too */

/* host: a remote PC's round trip into its second's longest (as ping_second) */
static void hl_second(HLink *h, u32 rtt, u32 now)
{
	u32 sec = now / 1000;
	if (sec != h->sec) {
		for (u32 s = 1; s <= PING_SECS && s <= sec - h->sec; s++) {
			h->hi[(h->sec + s) % PING_SECS] = 0;
			h->seen[(h->sec + s) % PING_SECS] = 0;
		}
		h->sec = sec;
	}
	if (rtt > 0xffff) rtt = 0xffff;
	if (rtt > h->hi[sec % PING_SECS]) h->hi[sec % PING_SECS] = (u16)rtt;
	h->seen[sec % PING_SECS] = 1;
}

/* host: a remote PC's usual round trip (as ping_usual), -1 not known yet */
static int hl_usual(const HLink *h, u32 now)
{
	u32 age = now / 1000 - h->sec, n = 0;
	int best = -1;
	if (!h->sec || age >= PING_SECS) return -1;
	for (u32 s = 0; s < PING_SECS - age; s++) {
		u32 i = (h->sec - s) % PING_SECS;
		if (!h->seen[i]) continue;
		n++;
		if (best < 0 || h->hi[i] < best) best = h->hi[i];
	}
	return n >= 4 ? best : -1;
}

/* host: a round trip to remote PC l, measured (the joiner's spike rule, ping_hi_note) */
static void hl_note(int l, u32 rtt, u32 now)
{
	HLink *h = &g_hl[l];
	int usual = h->spike ? h->usual : hl_usual(h, now);
	if (usual >= 0 && rtt > NET_PING_PASS_MS && rtt >= 2 * (u32)usual) {
		if (!h->spike) {
			h->spike = 1;
			h->told = 0;
			h->from = now;
			h->peak = 0;
			h->usual = usual;
		}
		h->last = now;
		if ((int)rtt > h->peak) h->peak = (int)rtt;
		return;   /* (kept out of the usual one) */
	}
	h->low_at = now;
	hl_second(h, rtt, now);
}

/* host: its own connection hiccuped: every remote PC hears it, the host is told past UNSTABLE_N (or a long one) */
static void hl_event(u32 now, int peak, const char *why)
{
	u32 n = 0;
	g_hl_at[g_hl_i++ % UNSTABLE_N] = now | 1;
	for (int i = 0; i < UNSTABLE_N; i++)
		if (g_hl_at[i] && (int)(now - g_hl_at[i]) < UNSTABLE_MS) n++;
	log_msg("net: this PC's own connection hiccuped (%s): the joiners waited for it; %u in the last %d s (tick %d)", why, n,
	        UNSTABLE_MS / 1000, g_ticks);
	for (int l = 1; l < NPL; l++)
		if (live(l) && chat_link(l)) chat_queue(l, CHAT_SERVER, CHAT_NET, "host");
	if ((n >= UNSTABLE_N || peak >= SPIKE_MS) && (!g_hl_said_at || (int)(now - g_hl_said_at) >= UNSTABLE_MS)) {
		chat_warning("Your connection is unstable: the players wait for you (Wi-Fi?)");
		g_hl_said_at = now | 1;
	}
}

/* host, remote PCs at one address: l's jump was the host's connection if the probes to the master server were late too */
static int hl_probed(int l, u32 now, int *late_out)
{
	HLink *h = &g_hl[l];
	int late = helper_probe_late(h->from - (u32)h->peak - HL_PROBE_EARLY_MS, h->last, now), need = (h->peak - h->usual) * 3 / 4;
	char why[256];
	*late_out = late;
	if (need < HL_PROBE_MIN_MS) need = HL_PROBE_MIN_MS;
	if (late < need) return 0;
	h->told = 1;
	fmt(why, "%s's round trip jumped to %d ms (usual %d ms), and the probes to the master server came back %d ms late "
	    "(usual %d ms)", mp_name(l), h->peak, h->usual, late, helper_probe_usual(now));
	hl_event(now, h->peak, why);
	return 1;
}

/* host: remote PC l's address as a witness: PCs behind one address (one house's router, the same PC) hiccup together,
 * so they're one witness, never two (2026-12-10 laptop run W4: the two hidden joiners on one PC's Wi-Fi jumped
 * together and the host took it as its own connection) */
static u32 hl_ip(int l)
{
	return ip_of(&g_link[l].addr);
}

/* host: how many different addresses the remote PCs with this mask's bits are at */
static int hl_ips(u32 mask)
{
	int n = 0;
	for (int l = 1; l < NPL; l++) {
		int seen = 0;
		if (!(mask >> l & 1)) continue;
		for (int k = 1; k < l && !seen; k++) seen = (mask >> k & 1) && hl_ip(k) == hl_ip(l);
		n += !seen;
	}
	return n;
}

/* host, each frame of a game: each remote PC's jumps, and whose connection they were */
static void hl_frame(u32 now)
{
	int n = 0, spiking = 0, told = 0, peak = 0, ips, late;
	u32 lo = 0, hi = 0, all = 0, known = 0;
	char why[256];
	if (g_mode != NET_HOST) {
		helper_probe_frame(now, 0);
		return;
	}
	for (int l = 1; l < NPL; l++)
		if (live(l)) all |= 1u << l;
		else g_hl[l].spike = 0;
	ips = hl_ips(all);
	helper_probe_frame(now, ips == 1);   /* (one address: the master server is the second witness) */
	for (int l = 1; l < NPL; l++) {
		HLink *h = &g_hl[l];
		if (!live(l)) continue;
		if (h->spike && now - h->from >= PING_SECS * 1000u) {
			h->spike = 0;   /* (a round trip that stays high is the usual one now) */
		} else if (h->spike && (int)(h->low_at - h->last) > 0 && now - h->last >= SPIKE_BACK_MS) {
			if (h->told) {
			} else if (ips > 1) {
				log_msg("net: %s's round trip jumped to %d ms for %u ms (usual %d ms), not every remote PC's did: %s's "
				        "connection (tick %d)", mp_name(l), h->peak, h->last - h->from, h->usual, mp_name(l), g_ticks);
			} else if (hl_probed(l, now, &late)) {
				for (int k = 1; k < NPL; k++)   /* (one hiccup: the others behind that address jumped with it) */
					if (live(k) && g_hl[k].spike) g_hl[k].told = 1;
			} else {
				if (late < 0)
					log_msg("net: %s's round trip jumped to %d ms for %u ms (usual %d ms); no probes to the master server "
					        "to tell whose connection it was (tick %d)", mp_name(l), h->peak, h->last - h->from, h->usual, g_ticks);
				else
					log_msg("net: %s's round trip jumped to %d ms for %u ms (usual %d ms), the probes to the master server "
					        "were on time (%d ms late at most): %s's connection (tick %d)", mp_name(l), h->peak, h->last - h->from,
					        h->usual, late, mp_name(l), g_ticks);
			}
			h->spike = 0;
		}
		if (!h->spike && hl_usual(h, now) < 0) continue;   /* (no usual round trip yet: no witness) */
		n++;
		known |= 1u << l;
		if (!h->spike) continue;
		spiking++;
		told |= h->told;
		if (!lo || (int)(h->from - lo) < 0) lo = h->from;
		if (!hi || (int)(h->from - hi) > 0) hi = h->from;
		if (h->peak > peak) peak = h->peak;
	}
	if (n >= 2 && hl_ips(known) >= 2 && spiking == n && !told && hi - lo <= HL_TOGETHER_MS) {
		for (int l = 1; l < NPL; l++)
			if (live(l) && g_hl[l].spike) g_hl[l].told = 1;
		fmt(why, "the round trips of all %d remote PCs, at %d addresses, jumped together, up to %d ms", n, hl_ips(known), peak);
		hl_event(now, peak, why);
	}
}

/* host: joiners in the lobby (links 1.. are kept together), spectators not counted */
static u32 joiners(void)
{
	u32 n = 0;
	for (int l = 1; l < PLS; l++) n += g_link[l].used != 0;
	return n;
}

/* host: the spectators there (each PC that watches, wherever it is) */
static u32 spectators_here(void)
{
	u32 n = 0;
	for (int l = PLS; l < NPL; l++) n += g_link[l].used != 0;
	return n;
}

static u32 bits(u32 v)
{
	u32 n = 0;
	for (; v; v &= v - 1) n++;
	return n;
}

/* The players this PC's game has: the lobby's or the match's, without the gone ones */
static u32 present_mask(void)
{
	u32 n;
	if (g_state == S_LOBBY) n = g_mode == NET_HOST ? 1 + joiners() : g_host_heard ? g_lobby_players : 0;
	else n = g_nplayers;
	if (n > PLS) n = PLS;
	return ((1u << n) - 1) & ~(g_state == S_LOBBY ? 0 : g_gone | g_absent);
}

/* The most players this server takes on this level: Max players, and the map's spawn points */
static u32 capacity(void)
{
	int spawns = players_spawn_points();
	u32 n = g_max_players, ded = g_dedicated && g_mode == NET_HOST;
	if (spawns >= 2 && (u32)spawns < n) n = (u32)spawns;
	n += ded;   /* a dedicated server's own place (its player watches); the last player uses Konoko's placement */
	return n < 2 + ded ? 2 + ded : n > PLS ? PLS : n;
}

/* The character this PC's player drives: a joiner's lobby has only player 2 (each PC plays
 * alone there); the match's is the joiner's own */
static int local_char(void)
{
	if (g_mode != NET_JOIN) return 0;
	return g_state == S_LOBBY || g_state == S_IDLE ? 1 : g_slot;
}

static void link_reset(Link *k)
{
	SOCKADDR_IN a = k->addr;
	int used = k->used;
	memset(k, 0, sizeof *k);
	k->addr = a;
	k->used = used;
	k->ping = -1;
	if (k >= g_link && k < g_link + NPL) memset(&g_hl[k - g_link], 0, sizeof g_hl[0]);   /* ("The host's own connection") */
	k->chat_stream = (GetTickCount() * 0x9e3779b1u ^ (u32)(unsigned long)k ^ counter()) | 1;
}

/* host: a joiner comes into the lobby in the first free place: a player's, or a spectator's */
static int add_link(const SOCKADDR_IN *a, int watch)
{
	for (int l = watch ? PLS : 1; l < (watch ? NPL : PLS); l++) {
		if (g_link[l].used) continue;
		memset(&g_link[l], 0, sizeof g_link[l]);
		g_link[l].addr = *a;
		g_link[l].used = 1;
		link_reset(&g_link[l]);
		g_link[l].last_recv = g_last_join = GetTickCount();
		g_names_serial++;
		pid_of(ip_of(a), 1);
		return l;
	}
	return -1;
}

static void remove_link(int l);
static void server_line(const char *name, const char *what);

/* host, lobby: joiner l said goodbye or stopped answering */
static void lobby_leave(int l)
{
	char name[MP_NAME_MAX];
	int said = g_link[l].entered;
	str_cpy(name, sizeof name, mp_name(l));   /* remove_link moves the names up */
	log_msg("net: %s (player %d) left the lobby", name, l + 1);
	remove_link(l);
	if (said) server_line(name, "left the game");
}

static void names_push(void)
{
	for (int l = 1; l < NPL; l++) mp_name_set(l, g_link[l].used ? g_link[l].name : "");
}

/* host: a joiner went. In the lobby the ones after it move up, so the lobby's players stay
 * 0..n-1 (the spectators' places PLS.. among themselves); during a session a link is its player,
 * so the place stays empty (host_go closes the gaps at the next reload) */
static void remove_link(int l)
{
	if (g_state == S_LOBBY || g_state == S_IDLE) {
		int end = spect_place(l) ? NPL : PLS;
		for (; l + 1 < end; l++) g_link[l] = g_link[l + 1];
		memset(&g_link[end - 1], 0, sizeof g_link[0]);
	} else {
		memset(&g_link[l], 0, sizeof g_link[l]);
	}
	g_names_serial++;
	names_push();
}

/* host: the links moved up into 1.., in order (the next session numbers its players so), and
 * the spectators into PLS.. */
static void compact_links(void)
{
	for (int range = 0; range < 2; range++) {
		int to = range ? PLS : 1;
		for (int l = to; l < (range ? NPL : PLS); l++) {
			if (!g_link[l].used) continue;
			if (l != to) {
				g_link[to] = g_link[l];
				memset(&g_link[l], 0, sizeof g_link[l]);
			}
			to++;
		}
	}
	g_names_serial++;
	names_push();
}

/* What both PCs must have the same of besides Oni.exe: Daodan patches Oni's code and has
 * gameplay settings, and level0 holds the characters and animations */
static const char *const g_file_names[NFILES] = {
	"binkw32.dll (Daodan)", "daodan.ini [gameplay] and [devmode]",
	"GameDataFolder\\level0_Final.dat", "GameDataFolder\\level0_Final.raw",
};
static u32 g_files[NFILES];
static u32 g_mods_hash;             /* the global scripts in use: this PC's own, or a host's ("Mods' scripts download") */
static u32 g_mods_own;              /* GameDataFolder\IGMD\global's */
static u32 hash_tree(const char *dir, const char *rel, int depth);
static u32 g_dll_hash, g_map_hash;

static u32 hash_words(u32 h, const u8 *p, u32 n)
{
	u32 i = 0;
	for (; i + 4 <= n; i += 4) h = (h ^ *(const u32 *)(p + i)) * 0x01000193u;
	for (; i < n; i++) h = (h ^ p[i]) * 0x01000193u;
	return h;
}

static u32 hash_file(const char *path)
{
	static u8 *buf;
	/* shared for writing too: another Oni on this PC has these files open */
	HANDLE f = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	u32 h = 0x811c9dc5u, got;

	if (f == INVALID_HANDLE_VALUE) return 0;
	if (!buf) buf = VirtualAlloc(0, 1 << 20, 0x3000, 4);
	while (buf && ReadFile(f, buf, 1 << 20, &got, 0) && got) h = hash_words(h, buf, got);
	CloseHandle(f);
	return h;
}

static void hash_files(void)
{
	static char section[8192];
	char ini[MAX_PATH];
	u32 n;

	g_files[0] = hash_file("binkw32.dll");
	if (!GetFullPathNameA("daodan.ini", sizeof ini, ini, 0)) str_cpy(ini, sizeof ini, "daodan.ini");
	g_files[1] = 0x811c9dc5u;
	n = GetPrivateProfileSectionA("gameplay", section, sizeof section, ini);
	g_files[1] = hash_words(g_files[1], (const u8 *)section, n);
	n = GetPrivateProfileSectionA("devmode", section, sizeof section, ini);
	g_files[1] = hash_words(g_files[1] ^ 1, (const u8 *)section, n);
	g_files[2] = hash_file("GameDataFolder\\level0_Final.dat");
	g_files[3] = hash_file("GameDataFolder\\level0_Final.raw");
	g_mods_hash = g_mods_own = hash_tree("GameDataFolder\\IGMD\\global\\", "", 0);
	g_dll_hash = ARKLITE_GAME_HASH;
	log_msg("net: Arklite source %08x (game code %08x, client side %08x), Daodan %08x, its settings %08x, level0 %08x %08x, "
	        "mods' scripts %08x", (u32)ARKLITE_SRC_HASH, g_dll_hash, (u32)ARKLITE_CLIENT_HASH, g_files[0], g_files[1], g_files[2],
	        g_files[3], g_mods_hash);
}

/* Every file below dir (which ends with '\\'), in whatever order the file system lists them
 * (Windows sorts, Wine on Linux doesn't): each file's hash, of its path below dir in upper case
 * and then its bytes, is added up */
static u32 hash_tree(const char *dir, const char *rel, int depth)
{
	WIN32_FIND_DATAA fd;
	char path[1024], sub[1024];
	u32 sum = 0;
	HANDLE f;

	if (depth > 8 || str_len(dir) + str_len(rel) + 2 >= MAX_PATH) return 0;
	fmt(path, "%s%s*", dir, rel);
	f = FindFirstFileA(path, &fd);
	if (f == INVALID_HANDLE_VALUE) return 0;
	do {
		if (fd.cFileName[0] == '.' && (!fd.cFileName[1] || (fd.cFileName[1] == '.' && !fd.cFileName[2]))) continue;
		fmt(sub, "%s%s", rel, fd.cFileName);
		if (str_len(dir) + str_len(sub) + 2 >= MAX_PATH) continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			fmt(path, "%s\\", sub);
			sum += hash_tree(dir, path, depth + 1);
			continue;
		}
		u32 h = 0x811c9dc5u;
		for (const char *s = sub; *s; s++) h = (h ^ (u8)to_upper(*s)) * 0x01000193u;
		fmt(path, "%s%s", dir, sub);
		sum += hash_words(h ^ hash_file(path), (const u8 *)&fd.nFileSizeLow, 4);
	} while (FindNextFileA(f, &fd));
	FindClose(f);
	return sum;
}

/* The files the level is made of: a custom level's whole folder (its .dat/.raw/.sep, level.ini
 * with the item respawn times, IGMD scripts), or an original level's files */
static u32 hash_map(u32 level)
{
	static const char *const ext[] = { "dat", "raw", "sep" };
	const char *dir = custom_game_level_dir(level);
	char path[64];
	u32 h = 0x811c9dc5u;

	if (dir) return hash_tree(dir, "", 0);
	for (u32 i = 0; i < 3; i++) {
		fmt(path, "GameDataFolder\\level%d_Final.%s", level, ext[i]);
		h = (h ^ hash_file(path)) * 0x01000193u;
	}
	return h;
}

static void compat_mine(Compat *c)
{
	memset(c, 0, sizeof *c);
	str_cpy(c->version, sizeof c->version, ARKLITE_VERSION);
	memcpy(c->files, g_files, sizeof c->files);
	c->dll = g_dll_hash;
	c->map = g_map_hash;
	c->players = players_enabled() != 0;
	c->mods = g_mods_hash;
}

/* NETBAD_*: what differs between the peer's game and this PC's */
static u32 compat_problems(const Compat *c)
{
	u32 bad = 0;
	if (c->dll != g_dll_hash) bad |= NETBAD_DLL;
	if (c->files[0] != g_files[0]) bad |= NETBAD_DAODAN;
	if (c->files[1] != g_files[1]) bad |= NETBAD_DAODAN_INI;
	if (c->files[2] != g_files[2] || c->files[3] != g_files[3]) bad |= NETBAD_LEVEL0;
	if (c->map != g_map_hash) bad |= NETBAD_MAP;
	if (!c->players || !players_enabled()) bad |= NETBAD_PLAYERS;
	if (c->mods != g_mods_hash) bad |= NETBAD_MODS;
	return bad;
}

const char *net_problem_text(u32 bit)
{
	switch (bit) {
	case NETBAD_FULL:       return "the server is full";
	case NETBAD_PROTO:      return "Arklite's version";
	case NETBAD_DLL:        return "Arklite's game code (not the same release or commit)";
	case NETBAD_DAODAN:     return "Daodan (binkw32.dll)";
	case NETBAD_DAODAN_INI: return "daodan.ini [gameplay] or [devmode]";
	case NETBAD_LEVEL0:     return "GameDataFolder\\level0_Final.dat or .raw";
	case NETBAD_MAP:        return "the map's files (its CustomLevels folder)";
	case NETBAD_PLAYERS:    return "Arklite.ini [players] p2 (0 turns multiplayer off)";
	case NETBAD_KICKED:     return "the server removed this player";
	case NETBAD_SPECTATE:   return "spectating needs rollback on the host ([net] delay=0)";
	case NETBAD_SLOT:       return "the map's level slot (an AE level takes it)";
	case NETBAD_MODS:       return "the mods' scripts (GameDataFolder\\IGMD\\global)";
	}
	return "?";
}

static const char *mode_name(void) { return g_mode == NET_HOST ? "host" : "join"; }

int net_active(void) { return g_mode != NET_OFF; }

/* The characters players may pick changed (whose: for the log): the F2 menu shows them again */
static void set_char_rules(u32 rules, const char *whose)
{
	if (rules == g_char_rules) return;
	g_char_rules = rules;
	g_adm_dirty = 1;   /* (the admins' "now" mutators) */
	log_msg("net: %s mutators %04x: Mutant Muro %s, Shinatama and Hasegawa %s, Mini Striker %s, Daodan %s, No Weapons %s, "
	        "Fast Screamer %s, Fast Plasma %s, Fast Ball %s, Bombs For Days %s, Jamming Guns %s, One Moveset %s, Short Grabs %s, "
	        "One Character %s", whose, rules,
	        rules & NET_CHARS_MUTANT_MURO ? "on" : "off", rules & NET_CHARS_SHINATAMA ? "on" : "off",
	        rules & NET_CHARS_MINI_STRIKER ? "on" : "off", rules & NET_MUT_DAODAN ? "on" : "off",
	        rules & NET_MUT_NO_WEAPONS ? "on" : "off", rules & NET_MUT_FAST_SCREAMER ? "on" : "off",
	        rules & NET_MUT_FAST_PLASMA ? "on" : "off", rules & NET_MUT_FAST_BALL ? "on" : "off",
	        rules & NET_MUT_BOMBS ? "on" : "off", rules & NET_MUT_JAMMING ? "on" : "off", rules & NET_MUT_ONE_MOVESET ? net_mutators_cancelled(rules) & NET_MUT_ONE_MOVESET ? "cancelled" : "on" : "off",
	        rules & NET_MUT_SHORT_GRABS ? "on" : "off", rules & NET_MUT_ONE_CHARACTER ? "on" : "off");
	for (int i = 0; i < 16; i++)
		if (rules & NET_MUT_MOD(i)) log_msg("net: %s mutators: %s on", whose, mods_mutator_name(i));
	char_menu_rules_changed();
}

/* report.c: the session's ID ("none" outside one) and this PC's player slot (-1 off the network) */
const char *net_session_id(void) { return g_session[0] ? g_session : "none"; }
int net_local_slot(void) { return g_mode == NET_OFF ? -1 : g_mode == NET_HOST ? 0 : g_slot; }

int net_synced(void)
{
	return g_mode != NET_OFF && (g_state == S_WAIT || g_state == S_RUN || g_state == S_LOST || g_state == S_OVER ||
	                             g_state == S_CATCHUP);
}

/* ---- State hash --------------------------------------------------------------------------- */

static u32 fnv(u32 h, const void *p, u32 n)
{
	const u8 *b = p;
	while (n--) h = (h ^ *b++) * 0x01000193u;
	return h;
}

static u32 fpu_control_word(void)
{
	u16 cw;
	__asm__ volatile("fnstcw %0" : "=m"(cw));
	return cw;
}

/* seeds: 0 for the level-start check, which happens before the host's seeds are in place
 * (drawing may draw from the game RNG between the level load and the first update) */
static u32 summarize_with(CharSum *c, u32 *count, int seeds_too)
{
	u8 *chr = GS_CHARACTERS(ONgGameState);
	u32 slots = ONgCharacterSlots, n = 0, seeds[2];
	u32 h = 0x811c9dc5u;

	if (slots > MAX_CHARS) slots = MAX_CHARS;
	lockstep_get_seeds(&seeds[0], &seeds[1]);
	if (seeds_too) h = fnv(h, seeds, sizeof seeds);
	for (u32 i = 0; i < slots; i++, chr += CHR_SIZE) {
		u32 flags = *(u32 *)(chr + 4);
		if (!(flags & CHR_INUSE)) continue;
		CharSum *s = &c[n++];
		s->index = i;
		s->flags = flags & ~CHR_DRAWN;
		s->health = *(int *)(chr + 0x38);
		memcpy(s->pos, chr + 0x148, 12);
		s->facing = *(float *)(chr + 0x16c);
		memcpy(s->vel, chr + 0x1c4, 12);
		h = fnv(h, s, sizeof *s);
	}
	*count = n;
	return h;
}

static u32 summarize(CharSum *c, u32 *count) { return summarize_with(c, count, 1); }

/* The character's state, without what each PC's own drawing writes into it */
static void image_of(u32 index, u8 *img)
{
	u8 *chr = GS_CHARACTERS(ONgGameState) + index * CHR_SIZE;
	u16 a = *(u16 *)(chr + 2);

	memcpy(img, chr, CHR_SIZE);
	if (a && (a & 0xff) < ONgCharacterSlots)   /* the high byte holds flags (0x8201: slot 1) */
		memcpy(img + CHR_SIZE, ONgGameState + char_limit_gs_offset(GS_ACTIVE_STOCK) + (a & 0xff) * ACTIVE_SIZE, ACTIVE_SIZE);
	else
		memset(img + CHR_SIZE, 0, ACTIVE_SIZE);
	*(u32 *)(img + 4) &= ~CHR_DRAWN;
	*(u32 *)(img + 0x163c) = *(u32 *)(img + 0x163c) != 0;   /* frames off screen */
	*(u32 *)(img + 0x1660) = 0;                             /* distance to the camera */
	memset(img + CHR_SIZE + 0x221c, 0, 10);                 /* detail level the drawing chose */
	*(u32 *)(img + 0x166c) = 0;                             /* HUD hit arrows, faded for the viewer only */
}

/* rollback.c: character index's state as compared between PCs (image_of), 0 if not in use */
int net_char_image(u32 index, u8 *img)
{
	u8 *gs = ONgGameState;
	if (!gs || index >= ONgCharacterSlots || index >= MAX_CHARS) return 0;
	if (!(*(u32 *)(GS_CHARACTERS(gs) + index * CHR_SIZE + 4) & CHR_INUSE)) return 0;
	image_of(index, img);
	return 1;
}

static void capture_images(u32 slot)
{
	u8 *chr = GS_CHARACTERS(ONgGameState);
	u32 slots = ONgCharacterSlots, n = 0;

	if (!g_images) return;
	if (slots > MAX_CHARS) slots = MAX_CHARS;
	for (u32 i = 0; i < slots && n < IMG_CHARS; i++, chr += CHR_SIZE) {
		if (!(*(u32 *)(chr + 4) & CHR_INUSE)) continue;
		g_images[slot][n].index = i;
		image_of(i, g_images[slot][n].img);
		n++;
	}
	g_nimages[slot] = n;
}

static void dump_images(u32 slot, u32 tick)
{
	char name[40], path[MAX_PATH];
	u32 head[4] = { 0x53444b41 /* "AKDS" */, 1, tick, g_nimages[slot] }, w;
	HANDLE f;

	if (!g_images) return;
	if (g_mode == NET_HOST) str_cpy(name, sizeof name, "Arklite-desync-host.bin");
	else if (g_slot <= 1) str_cpy(name, sizeof name, "Arklite-desync-join.bin");
	else fmt(name, "Arklite-desync-join%d.bin", g_slot + 1);   /* (more joiners on one PC) */
	f = log_file_create(name, path);
	if (f == INVALID_HANDLE_VALUE) {
		log_msg("net: can't write %s", path);
		return;
	}
	WriteFile(f, head, sizeof head, &w, 0);
	WriteFile(f, g_images[slot], g_nimages[slot] * sizeof(CharImage), &w, 0);
	CloseHandle(f);
	log_msg("net: wrote %s (%d characters at tick %d): send it with the other PC's", path, g_nimages[slot], tick);
	str_cpy(g_dump_img, sizeof g_dump_img, path);
}

/* The last TRING ticks one by one, for the desync dump's second file (Arklite-desyncticks-host.bin
 * / -join.bin; tools/desync_ticks.py compares two and names the first tick and field that
 * differ): after each tick, the inputs it ran with, both RNG seeds, Konoko's input state
 * (gs+0xb8) and each character in use (up to TRING_CHARS, as image_of). A rollback runs a tick
 * again and its entry is overwritten, so a verified tick's entry is its run with the real inputs.
 * The hash every HASH_EVERY ticks only says that the PCs came apart in those ticks; this says
 * where. From 2026-12-05 (file version 2) each tick also has its draws from the tick's stream by particle class
 * (lockstep.c "Who drew"), and the file ends with the names of the classes those ticks name: "AKCN", then a
 * class number and 64 bytes of name each, to the file's end. */
#define TRING        256
#define TRING_CHARS  4
typedef struct {
	u32 tick, seeds[2], nplayers, guessed, nchars;
	u32 input[PLS][12];   /* (the players' places: tools/desync_ticks.py's layout) */
	u32 gs_input[12];
	CharImage chars[TRING_CHARS];
	TickDraws draws;      /* (version 2) */
} TickRec;
static TickRec *g_tring;

static void tring_capture(u32 ticks)
{
	TickRec *r;
	u8 *chr = GS_CHARACTERS(ONgGameState);
	u32 slots = ONgCharacterSlots, t = ticks - 1, s = t % RING;

	if (!g_tring || !ticks) return;
	r = &g_tring[ticks % TRING];
	r->tick = ticks;
	lockstep_get_seeds(&r->seeds[0], &r->seeds[1]);
	r->nplayers = g_nplayers;
	r->guessed = 0;
	for (int p = 0; p < PLS; p++) {
		if (p >= (int)g_nplayers) memset(r->input[p], 0, 0x30);
		else if (!remote(p) || t < g_have[p]) memcpy(r->input[p], g_in[p][s], 0x30);
		else {
			memcpy(r->input[p], g_pred[p][s], 0x30);
			r->guessed |= 1u << p;
		}
	}
	memcpy(r->gs_input, ONgGameState + 0xb8, 0x30);
	lockstep_get_draws(&r->draws);
	r->nchars = 0;
	if (slots > MAX_CHARS) slots = MAX_CHARS;
	for (u32 i = 0; i < slots && r->nchars < TRING_CHARS; i++, chr += CHR_SIZE) {
		if (!(*(u32 *)(chr + 4) & CHR_INUSE)) continue;
		r->chars[r->nchars].index = i;
		image_of(i, r->chars[r->nchars].img);
		r->nchars++;
	}
}

static void tring_dump(u32 tick)
{
	char name[48], path[MAX_PATH];
	u32 head[8] = { 0x54444b41 /* "AKDT" */, 2, tick, 0, PLS, TRING_CHARS, IMG_SIZE, sizeof(TickRec) }, w, n = 0;   /* (PLS: a record's inputs; NPL until 0.6.0) */
	HANDLE f;

	if (!g_tring) return;
	for (u32 k = 0; k < TRING; k++)
		if (g_tring[k].tick && g_tring[k].tick <= tick && g_tring[k].tick + TRING > tick) n++;
	head[3] = n;
	if (g_mode == NET_HOST) str_cpy(name, sizeof name, "Arklite-desyncticks-host.bin");
	else if (g_slot <= 1) str_cpy(name, sizeof name, "Arklite-desyncticks-join.bin");
	else fmt(name, "Arklite-desyncticks-join%d.bin", g_slot + 1);
	f = log_file_create(name, path);
	if (f == INVALID_HANDLE_VALUE) {
		log_msg("net: can't write %s", path);
		return;
	}
	WriteFile(f, head, sizeof head, &w, 0);
	for (u32 t = tick + 1 - (tick < TRING ? tick : TRING); t <= tick; t++)   /* oldest first */
		if (t && g_tring[t % TRING].tick == t) WriteFile(f, &g_tring[t % TRING], sizeof(TickRec), &w, 0);
	{   /* the names of the classes those ticks' draws name */
		static u8 seen[0x10000 / 8];   /* (static: 8 KB, and the build has no stack probes) */
		u32 magic = 0x4e434b41;   /* "AKCN" */
		memset(seen, 0, sizeof seen);
		WriteFile(f, &magic, 4, &w, 0);
		for (u32 t = tick + 1 - (tick < TRING ? tick : TRING); t <= tick; t++) {
			const TickRec *r = &g_tring[t % TRING];
			if (!t || r->tick != t) continue;
			for (u32 i = 0; i < DRAW_CLASSES; i++) {
				struct { u32 index; char name[64]; } e;
				u32 c = r->draws.by[i].cls;
				const char *nm;
				if (!r->draws.by[i].n || (seen[c >> 3] >> (c & 7) & 1)) continue;
				seen[c >> 3] |= (u8)(1 << (c & 7));
				memset(&e, 0, sizeof e);
				e.index = c;
				nm = lockstep_particle_class_name(c);
				for (u32 k = 0; nm && k < sizeof e.name - 1 && nm[k]; k++) e.name[k] = nm[k];
				WriteFile(f, &e, sizeof e, &w, 0);
			}
		}
	}
	CloseHandle(f);
	log_msg("net: wrote %s (%d ticks up to %d, one by one): send it with the other PC's", path, n, tick);
	str_cpy(g_dump_ticks, sizeof g_dump_ticks, path);
}

static void log_summary(u32 slot)
{
	for (u32 i = 0; i < g_mine[slot].n; i++) {
		const CharSum *c = &g_mine[slot].chars[i];
		log_msg("net:   #%d %s flags %08x health %d pos %08x %08x %08x facing %08x vel %08x %08x %08x",
		        c->index, (const char *)GS_CHARACTERS(ONgGameState) + c->index * CHR_SIZE + 0x14,
		        c->flags, c->health, *(u32 *)&c->pos[0], *(u32 *)&c->pos[1], *(u32 *)&c->pos[2],
		        *(u32 *)&c->facing, *(u32 *)&c->vel[0], *(u32 *)&c->vel[1], *(u32 *)&c->vel[2]);
	}
}

/* Compares hash slot `slot` with the one link l's PC sent for the same tick */
static void compare_hash(int l, u32 slot)
{
	Link *k = &g_link[l];
	u32 tick = g_mine[slot].tick;
	if (!tick || k->theirs[slot].tick != tick || k->checked[slot] == tick) return;
	if (ROLLING && g_published[slot] != tick) return;   /* not run with every player's real inputs yet */
	if (k->theirs[slot].gen != g_rs_gen) return;   /* of a timeline a resync took back, or one this PC hasn't left yet */
	k->checked[slot] = tick;
	g_checks++;
	if (g_mode == NET_HOST && !(tick % CKPT_EVERY) && l < 32) {   /* (a resync's checkpoints: "Resync") */
		int i = -1;
		for (int j = 0; j < CKH_N && i < 0; j++)   /* this tick's, */
			if (g_ckh[j].tick == tick) i = j;
		for (int j = 0; j < CKH_N && i < 0; j++)   /* else a free one, */
			if (!g_ckh[j].tick) i = j;
		if (i < 0)                                  /* else the oldest not kept for the next resync */
			for (int j = 0; j < CKH_N; j++)
				if (g_ckh[j].tick >= g_rs_floor && (i < 0 || g_ckh[j].tick < g_ckh[i].tick)) i = j;
		if (i >= 0) {
			if (g_ckh[i].tick != tick) g_ckh[i].tick = tick, g_ckh[i].ok = g_ckh[i].bad = 0;
			if (k->theirs[slot].hash == g_mine[slot].hash) g_ckh[i].ok |= 1u << l;
			else g_ckh[i].bad |= 1u << l;
		}
	}
	if (k->theirs[slot].hash == g_mine[slot].hash && g_mode == NET_HOST && g_rs_floor && tick >= g_rs_clear_at && !g_oos_now) {
		log_msg("net: in sync 30 s past the last resync (tick %d): a resync may use the newest checkpoint again", tick);
		g_rs_floor = 0;
	}
	if (k->theirs[slot].hash != g_mine[slot].hash) {
		int first = !g_oos_now;
		g_oos_now = 1;
		if (!g_bad_checks++ || first) {   /* (the first desync of the session, and the first after each resync) */
			g_first_bad = tick;
			log_msg("net: DESYNC at tick %d: state hash %08x here, %08x on %s's PC (player %d); this PC's characters:",
			        tick, g_mine[slot].hash, k->theirs[slot].hash, g_mode == NET_HOST ? mp_name(l) : "the host",
			        g_mode == NET_HOST ? l + 1 : 1);
			log_msg("net:   RNG seeds here %08x/%08x (the hash covers them; if every character matches, these differ)",
			        g_mine[slot].seeds[0], g_mine[slot].seeds[1]);
			log_summary(slot);
			g_dump_img[0] = g_dump_ticks[0] = 0;
			dump_images(slot, tick);
			tring_dump(tick);
			report_net(REPORT_DESYNC, g_session, net_local_slot(), tick, g_dump_img, g_dump_ticks, rollback_check_path());
		}
		if (g_mode == NET_HOST && l < 32 && !(g_oos_said >> l & 1)) {   /* every player hears of it */
			g_oos_said |= 1u << l;
			server_line(mp_name(l), "and the server are out of sync");
		}
	}
}

static void compare_all(u32 slot)
{
	for (int l = 0; l < NPL; l++)
		if (live(l)) compare_hash(l, slot);
}

/* ---- The session's history (joining a game in progress) ------------------------------------ *
 * The host keeps every player's input of every tick of the session once it's final (every
 * player's real one is here: ticks < remote_min, and its own), and the state hash of every
 * HASH_EVERY-th tick once that tick ran with them. A joiner coming in later loads the level, gets
 * all of it (PKT_HIST_REQ / PKT_HIST) and runs the ticks again with it, checking each hash. The
 * memory is reserved once (HIST_BYTES) and committed as it fills; it's Arklite's own, so rollback
 * never puts it back. */

static void head(PktHead *h, u8 type);

static int hist_alloc(void)
{
	if (g_hist) return 1;
	g_hist_cap = HIST_BYTES / (HIST_TICK * 4);
	g_hist = VirtualAlloc(0, HIST_BYTES, 0x2000 /* MEM_RESERVE */, 4);
	g_hist_hash = VirtualAlloc(0, (g_hist_cap / HASH_EVERY + 1) * 4, 0x3000, 4);
	g_hist_got = VirtualAlloc(0, g_hist_cap, 0x3000, 4);
	if (!g_hist || !g_hist_hash || !g_hist_got) {
		log_msg("net: no memory for the session's inputs: players can join only at the next reload");
		if (g_hist) VirtualFree(g_hist, 0, 0x8000 /* MEM_RELEASE */);
		g_hist = 0;
		return 0;
	}
	g_hist_committed = 0;
	return 1;
}

/* Room for ticks < n */
static int hist_room(u32 n)
{
	u32 need;
	if (!g_hist || n > g_hist_cap) return 0;
	need = n * HIST_TICK * 4;
	if (need <= g_hist_committed) return 1;
	need = (need + (1u << 20) - 1) & ~((1u << 20) - 1);
	if (need > HIST_BYTES) need = HIST_BYTES;
	if (!VirtualAlloc(g_hist, need, 0x1000 /* MEM_COMMIT */, 4)) return 0;
	g_hist_committed = need;
	return 1;
}

static void hist_reset(void)
{
	g_hist_ok = hist_alloc();
	g_hist_cut = 0;
	g_hist_n = g_hist_avail = g_hist_req_at = g_hist_req_to = 0;
	g_hist_nplayers = 0;
	if (!g_hist_ok) return;
	memset(g_hist_hash, 0, (g_hist_cap / HASH_EVERY + 1) * 4);
	memset(g_hist_got, 0, g_hist_cap);
}

static void hist_hash_put(u32 tick, u32 hash)
{
	if (g_hist_ok && tick < g_hist_cap) g_hist_hash[tick / HASH_EVERY] = hash;
}

/* Ticks < this ran with this PC's own final inputs: a joiner's until the host's word on them ("A slow player pays") */
static u32 own_final(void)
{
	return g_mode == NET_JOIN && ROLLING && !spect_place(g_slot) ? g_own_conf : NO_TICK;
}

/* the ticks whose inputs are all final now (the host's history for joiners; every PC's recording) */
static void hist_append(void)
{
	u32 upto = remote_min();
	if (!g_hist_ok || g_state != S_RUN) return;
	if (g_gen < upto) upto = g_gen;
	if (own_final() < upto) upto = own_final();
	while (g_hist_n < upto) {
		u32 t = g_hist_n, *row;
		if (t + RING - 8 < g_gen || !hist_room(t + 1)) {
			log_msg("net: the session's inputs from tick %d couldn't be kept: from now on players join at the next reload "
			        "(the recording keeps the ticks before it)", t);
			g_hist_ok = 0;
			g_hist_cut = 1;
			return;
		}
		row = g_hist + t * HIST_TICK;
		for (int p = 0; p < PLS; p++)
			if (p < (int)g_nplayers) memcpy(row + p * 12, g_in[p][t % RING], 0x30);
			else memset(row + p * 12, 0, 0x30);
		g_hist_n++;
	}
}

/* host: ticks first.. into out (room bytes, at most max ticks); returns the bytes, *count the ticks */
static u32 hist_encode(u32 first, u32 max, u8 *out, u32 room, u32 *count)
{
	static const u32 zero[HIST_TICK];
	u32 used = 0, n = 0;
	for (; n < max && first + n < g_hist_n; n++) {
		const u32 *row = g_hist + (first + n) * HIST_TICK, *prev = n ? row - HIST_TICK : zero;
		u8 one[2 + PLS * (2 + 0x30)];
		u32 k = 2;
		u16 changed = 0;   /* (two bytes: PLS places, hist_decode's and rec_write's way) */
		for (int p = 0; p < PLS; p++) {
			u16 words = 0;
			for (int w = 0; w < 12; w++)
				if (row[p * 12 + w] != prev[p * 12 + w]) words |= (u16)(1 << w);
			if (!words) continue;
			changed |= (u16)(1 << p);
			memcpy(one + k, &words, 2);
			k += 2;
			for (int w = 0; w < 12; w++)
				if (words >> w & 1) {
					memcpy(one + k, &row[p * 12 + w], 4);
					k += 4;
				}
		}
		memcpy(one, &changed, 2);
		if (used + k > room) break;
		memcpy(out + used, one, k);
		used += k;
	}
	*count = n;
	return used;
}

/* joiner: what hist_encode made; 0 if it doesn't read right */
static int hist_decode(u32 first, u32 count, const u8 *in, u32 bytes)
{
	u32 row[HIST_TICK], i = 0;
	memset(row, 0, sizeof row);
	for (u32 n = 0; n < count; n++) {
		u32 t = first + n;
		u16 players;
		if (i + 2 > bytes) return 0;
		memcpy(&players, in + i, 2);
		i += 2;
		if (players >> PLS) return 0;   /* a player past the players' places */
		for (int p = 0; p < PLS; p++) {
			u16 words;
			if (!(players >> p & 1)) continue;
			if (i + 2 > bytes) return 0;
			memcpy(&words, in + i, 2);
			i += 2;
			for (int w = 0; w < 12; w++)
				if (words >> w & 1) {
					if (i + 4 > bytes) return 0;
					memcpy(&row[p * 12 + w], in + i, 4);
					i += 4;
				}
		}
		if (!hist_room(t + 1)) return 0;
		if (!g_hist_got[t]) {
			memcpy(g_hist + t * HIST_TICK, row, sizeof row);
			g_hist_got[t] = 1;
		}
	}
	while (g_hist_n < g_hist_cap && g_hist_got[g_hist_n]) g_hist_n++;
	return 1;
}

static void send_link(int l, const void *p, u32 n);

/* host: a joining PC asked for ticks from.. */
static void hist_serve(int l, const PktHistReq *q)
{
	static u8 buf[sizeof(PktHist) + 6 * 8 + HIST_PKT_BYTES];
	PktHist *p = (PktHist *)buf;
	u32 from = q->from, end;

	if (!g_hist_ok || q->session != g_go_session || !g_link[l].joining || from > g_hist_n) return;
	end = from + (q->count < HIST_REQ_TICKS ? q->count : HIST_REQ_TICKS);
	if (end > g_hist_n) end = g_hist_n;
	for (u32 k = 0; k < HIST_REQ_PKTS; k++) {
		u32 *hashes = (u32 *)(p + 1), nh = 0, count = 0, max = end > from ? end - from : 0;
		u8 *data = (u8 *)(hashes + 12);
		if (!max && k) break;   /* (one packet in any case: it says how far the host is) */
		if (max > HIST_PKT_TICKS) max = HIST_PKT_TICKS;
		memset(p, 0, sizeof *p);
		head(&p->h, PKT_HIST);
		p->bytes = hist_encode(from, max, data, HIST_PKT_BYTES, &count);
		for (u32 t = (from + HASH_EVERY - 1) / HASH_EVERY * HASH_EVERY; t <= from + count && nh < 6; t += HASH_EVERY)
			if (t && g_hist_hash[t / HASH_EVERY]) {
				hashes[nh * 2] = t;
				hashes[nh * 2 + 1] = g_hist_hash[t / HASH_EVERY];
				nh++;
			}
		for (u32 i = 0; i < p->bytes; i++) ((u8 *)(hashes + nh * 2))[i] = data[i];   /* up against the hashes */
		p->session = g_go_session;
		p->first = from;
		p->count = count;
		p->avail = g_hist_n;
		p->nplayers = g_nplayers;
		p->nhash = nh;
		send_link(l, buf, sizeof *p + nh * 8 + p->bytes);
		if (!count) break;
		from += count;
	}
}

/* joiner: the host's answer */
static void hist_received(const PktHist *p, u32 n)
{
	const u32 *hashes = (const u32 *)(p + 1);

	if (g_state != S_CATCHUP || p->session != g_go_taken || !g_hist_ok) return;
	if (p->nhash > 6 || p->bytes > HIST_PKT_BYTES || sizeof *p + p->nhash * 8 + p->bytes > n) return;
	/* the host is there: while catching up these are all it sends. Without this a catch-up had 10 s
	 * (LOST_MS) in all, and one that needed more went back to its lobby every time (2026-11-28, test
	 * build 710bddc: a spectator tried 10 times to catch up with a match 24000 ticks long, about 13 s
	 * of replay on its PC, and came in only when the match ended) */
	g_link[0].last_recv = GetTickCount();
	for (u32 i = 0; i < p->nhash; i++)
		if (hashes[i * 2] < g_hist_cap) g_hist_hash[hashes[i * 2] / HASH_EVERY] = hashes[i * 2 + 1];
	if (p->count && p->first < g_hist_cap && !hist_decode(p->first, p->count, (const u8 *)(hashes + p->nhash * 2), p->bytes))
		log_msg("net: a packet of the session's inputs (ticks %d-%d) didn't read right", p->first, p->first + p->count - 1);
	if (p->avail > g_hist_avail) g_hist_avail = p->avail;
	if (p->nplayers <= PLS) g_hist_nplayers = p->nplayers;
}

/* joiner: the next ticks, two requests in flight; again from the first missing one after a pause */
static void hist_request(u32 now)
{
	PktHistReq q;
	int again = now - g_hist_req_at >= HIST_RETRY_MS;
	u32 from;

	if (!again && g_hist_n + HIST_REQ_TICKS / 2 < g_hist_req_to) return;
	from = again ? g_hist_n : g_hist_req_to;
	if (!again && g_hist_avail && from >= g_hist_avail) return;   /* the host has no more yet */
	memset(&q, 0, sizeof q);
	head(&q.h, PKT_HIST_REQ);
	q.session = g_go_taken;
	q.from = from;
	q.count = HIST_REQ_TICKS;
	send_link(0, &q, sizeof q);
	g_hist_req_to = from + HIST_REQ_TICKS;
	g_hist_req_at = now;
}

static int g_cu_abort;                 /* joiner: the replay came out differently (found inside a tick) */

/* joiner, catching up: this tick's state against the host's */
static void catchup_check(u32 slot)
{
	u32 tick = g_mine[slot].tick, want = tick < g_hist_cap ? g_hist_hash[tick / HASH_EVERY] : 0;
	if (!want) return;
	g_checks++;
	if (want == g_mine[slot].hash || g_cu_abort) return;
	g_bad_checks++;
	log_msg("net: DESYNC while catching up: at tick %d the state hash is %08x here, %08x on the host; this PC's characters:",
	        tick, g_mine[slot].hash, want);
	log_msg("net:   RNG seeds here %08x/%08x", g_mine[slot].seeds[0], g_mine[slot].seeds[1]);
	log_summary(slot);
	g_dump_img[0] = g_dump_ticks[0] = 0;
	dump_images(slot, tick);
	tring_dump(tick);
	report_net(REPORT_DESYNC, g_session, net_local_slot(), tick, g_dump_img, g_dump_ticks, rollback_check_path());
	g_cu_abort = 1;
}

/* lockstep.c's tick hook, after every tick */
void net_tick_done(void)
{
	if (g_state != S_RUN && g_state != S_LOST && g_state != S_CATCHUP) return;
	g_ticks++;
	tring_capture(g_ticks);
	if (g_ticks % HASH_EVERY) return;
	u32 slot = (g_ticks / HASH_EVERY) % HASH_SLOTS;
	g_mine[slot].hash = summarize(g_mine[slot].chars, &g_mine[slot].n);
	lockstep_get_seeds(&g_mine[slot].seeds[0], &g_mine[slot].seeds[1]);
	capture_images(slot);
	g_mine[slot].tick = g_ticks;
	if (g_state == S_CATCHUP) {   /* the host's inputs: the hash the host had */
		catchup_check(slot);
		return;
	}
	if (ROLLING && (g_ticks > remote_min() || g_ticks > own_final())) return;   /* a guess: published once verified (publish_verified) */
	g_published[slot] = g_ticks;
	g_last_hash_tick = g_ticks;
	g_last_hash = g_mine[slot].hash;
	hist_hash_put(g_ticks, g_last_hash);
	compare_all(slot);
}

/* Rollback: the hashes of ticks that turned out to have been run with the right inputs */
static void publish_verified(void)
{
	for (u32 slot = 0; slot < HASH_SLOTS; slot++) {
		u32 tick = g_mine[slot].tick;
		if (!tick || g_published[slot] == tick || tick > g_verified || tick > own_final()) continue;
		g_published[slot] = tick;
		hist_hash_put(tick, g_mine[slot].hash);
		if (tick > g_last_hash_tick) {
			g_last_hash_tick = tick;
			g_last_hash = g_mine[slot].hash;
		}
		compare_all(slot);
	}
}

/* ---- Strangers ---------------------------------------------------------------------------- *
 * With the host's port forwarded, anyone on the internet can send packets to it, and UDP lets a
 * sender write any address as its own. So (protocol 19):
 *   - The host gives each address a cookie (cookie_of: SipHash-2-4 of the IP and port, keyed by
 *     128 random bits made when the port opens). A HELLO or map download request without the
 *     address's cookie in its head (key) gets only PKT_COOKIE back, a head with it, no bigger than
 *     the request (so a forged address can't turn the host into a flood of someone else). The PC
 *     really there puts it in the head of everything it sends after that. Only packets with the
 *     sender's cookie count at all: a place in the lobby, inputs, chat, goodbye, map files.
 *   - Everything the host sends a joiner carries that cookie too, and the joiner takes only packets
 *     from the host's address with it (a new cookie only while none came right for KEY_KEEP_MS:
 *     the host restarted), so nobody but the host can speak for the host.
 *   - The Join list's question (PKT_INFO_REQ) is padded to the size of the answer, for the same
 *     reason; an older Arklite's short question gets a short answer, which says "another version".
 *   - Each player's input is cleaned before it runs (strip): no NaN, infinity or absurd aim.
 * Everything else is ignored and counted; the log says how much every STRANGER_LOG_MS. */
#define KEY_KEEP_MS     2000
#define STRANGER_LOG_MS 30000

static u32 g_secret[4];                /* host: the cookies' key, made when the port opens */
static u32 g_key;                      /* joiner: the host's cookie for this PC's address, 0: none yet */
static u32 g_key_ok_at;                /* joiner: when a packet carrying it last came */
static int g_dl_rekeyed;               /* joiner, downloading: a cookie came, ask again at once */
static u32 g_strangers, g_strangers_at;

/* ---- Hole punching ------------------------------------------------------------------------ *
 * A host behind a NAT it can't open (the provider's shared address, CGNAT) can't be reached until
 * it sends to the joiner first, and the joiner's NAT the same the other way. So both knock: the
 * joiner's HELLO (or the Join list's PKT_INFO_REQ) goes to the host's internet address and port,
 * which the host learned from STUN (stun.c) and gave the joiner; the host types the joiner's
 * address, shown on the joiner's Join list or in its chat, after /punch, and sends it PKT_COOKIE
 * every PUNCH_EVERY_MS for PUNCH_MS (it becomes a link, or time's up). Each NAT then takes the
 * other's packets for answers. The joiner's key handshake runs as for anyone ("Strangers").
 * The Join list's socket (g_qsock) asked the server from its own NAT mapping: Play hands that very
 * socket to the game (g_adopt, net_open) so the hole punched for it stays the game's. */
#define PUNCH_MAX       8
#define PUNCH_MS        120000
#define PUNCH_EVERY_MS  200
#define HINT_AFTER_MS   4000         /* joiner: the host silent this long, the chat says how /punch helps */
#define HINT_HELPED_MS  12000        /* ...this long when the helper said it told the host (helper.c) */
#define INTRO_PUNCH_MS  15000        /* host: knocking toward a player the helper introduced */
#define INTRO_AFTER_MS  300          /* joiner: the host silent this long, the helper is asked to introduce it... */
#define INTRO_EVERY_MS  2000         /* ...and again this often while it stays silent */
/* host: port guessing toward a player behind a strict NAT (helper.c "Strict NATs"; the same numbers) */
#define SPRAY_MAX       4
#define SPRAY_MS        8000         /* each introduction that asks for it: this long... */
#define SPRAY_WIDTH     256          /* ...cookies to this many ports each way from the one the helper saw... */
#define SPRAY_PER_S     500          /* ...this many a second (40 bytes each with the headers) */
#define SPRAY_CAP_MS    12000        /* at most this long toward one IP... */
#define SPRAY_CAP_EVERY 60000        /* ...in this long */
static u32 g_qsock = INVALID_SOCKET;   /* the Join list's (see "Server info for the Join list") */
static u32 g_adopt = INVALID_SOCKET;   /* the Join list's socket, kept for the game's (Play) */
static struct { SOCKADDR_IN a; u32 until, last; int quiet; } g_punch[PUNCH_MAX];
static u32 g_intro_at;                 /* joiner: the last introduction asked for */
static int g_helper_knows;             /* joiner: the helper said it knows the host (1) or not (-1); 0 no answer */
static u32 g_opened_at;                /* when g_sock opened */
static char g_hint_addr[32];           /* joiner: its address when the chat last gave the /punch hint */
static struct { u32 addr, first, until, at, i; u16 port; } g_spray[SPRAY_MAX];   /* host: until 0: off */
static int g_punch_said;               /* host: the /punch line was in the chat (helper off) */

static u64 rotl64(u64 x, int b) { return x << b | x >> (64 - b); }

/* SipHash-2-4 of one 8-byte message (only adds, xors and rotations: no 64-bit library calls) */
static u64 siphash8(const u32 *key, u64 m)
{
	u64 k0 = (u64)key[1] << 32 | key[0], k1 = (u64)key[3] << 32 | key[2];
	u64 v0 = k0 ^ 0x736f6d6570736575ull, v1 = k1 ^ 0x646f72616e646f6dull;
	u64 v2 = k0 ^ 0x6c7967656e657261ull, v3 = k1 ^ 0x7465646279746573ull;
	u64 b = (u64)8 << 56;
#define SIPROUND do { v0 += v1; v1 = rotl64(v1, 13); v1 ^= v0; v0 = rotl64(v0, 32); v2 += v3; v3 = rotl64(v3, 16); \
	v3 ^= v2; v0 += v3; v3 = rotl64(v3, 21); v3 ^= v0; v2 += v1; v1 = rotl64(v1, 17); v1 ^= v2; v2 = rotl64(v2, 32); } while (0)
	v3 ^= m; SIPROUND; SIPROUND; v0 ^= m;
	v3 ^= b; SIPROUND; SIPROUND; v0 ^= b;
	v2 ^= 0xff; SIPROUND; SIPROUND; SIPROUND; SIPROUND;
#undef SIPROUND
	return v0 ^ v1 ^ v2 ^ v3;
}

static u32 cookie_of(const SOCKADDR_IN *a)
{
	u32 c = (u32)siphash8(g_secret, (u64)a->addr << 16 | a->port);
	return c ? c : 1;
}

/* host: a new secret (Windows' RtlGenRandom; the clock, ids and stack as a fallback) */
static void make_secret(void)
{
	typedef unsigned char (WINAPI *GenRandom)(void *, u32);
	HANDLE adv = LoadLibraryA("advapi32.dll");
	GenRandom gen = adv ? (GenRandom)GetProcAddress(adv, "SystemFunction036") : 0;
	u32 local = 0;
	if (!gen || !gen(g_secret, sizeof g_secret)) {
		log_msg("net: no random numbers from Windows: the cookies' key comes from the clock");
		g_secret[0] ^= GetTickCount();
		g_secret[1] ^= GetCurrentProcessId() << 16 ^ GetCurrentThreadId();
		g_secret[2] ^= (u32)(unsigned long)&local;
	}
	g_secret[3] ^= counter();
}

/* Every packet this PC sends carries the key for the receiver: the host's cookie of that address,
 * a joiner's the one the host gave it */
static void put_key(const void *p, const SOCKADDR_IN *to)
{
	((PktHead *)p)->key = g_mode == NET_HOST ? cookie_of(to) : g_key;
}

static void stranger(const SOCKADDR_IN *from, const char *why)
{
	u32 now = GetTickCount();
	g_strangers++;
	if (g_strangers_at && now - g_strangers_at < STRANGER_LOG_MS) return;
	const u8 *ip = (const u8 *)&from->addr;
	log_msg("net: ignored %d packet%s from outside the game (the last from %d.%d.%d.%d:%d: %s)", g_strangers,
	        g_strangers == 1 ? "" : "s", ip[0], ip[1], ip[2], ip[3], ntohs(from->port), why);
	g_strangers = 0;
	g_strangers_at = now ? now : 1;
}

/* host: the cookie for that address, to a request that came without it */
static void send_cookie(const SOCKADDR_IN *to)
{
	PktHead h;
	memset(&h, 0, sizeof h);
	h.magic = MAGIC;
	h.proto = PROTO;
	h.type = PKT_COOKIE;
	put_key(&h, to);
	sendto(g_sock, &h, sizeof h, 0, to, sizeof *to);
}

/* joiner: the host's PKT_COOKIE. 1: it's this PC's key now */
static int joiner_cookie(u32 key)
{
	u32 now = GetTickCount();
	if (!key || key == g_key) return 0;
	if (g_key && now - g_key_ok_at < KEY_KEEP_MS) return 0;   /* the host speaks with the key it has: not the host's */
	log_msg(g_key ? "net: the host gave this PC a new key (it restarted?)" : "net: the host answered and gave this PC its key");
	g_key = key;
	g_key_ok_at = now;
	g_last_hello = 0;   /* say HELLO again at once, with it */
	return 1;
}

/* joiner: a packet from the host's address carries this PC's key (1), or isn't the host's (0) */
static int host_keyed(const PktHead *h)
{
	if (!g_key || h->key != g_key) return 0;
	g_key_ok_at = GetTickCount();
	return 1;
}

/* host: spray cookies at the ports around addr:port (the helper's introduction of a player behind
 * a strict NAT while this host's is open): one lands on the port that player's packets to this
 * host come from, which opens this host's NAT for them (helper.c "Strict NATs") */
static void spray_add(u32 addr, u16 port, u32 now)
{
	int k = -1;
	for (int i = 0; i < SPRAY_MAX && k < 0; i++)
		if (g_spray[i].addr == addr) k = i;
	if (k >= 0 && g_spray[k].first && (int)(now - g_spray[k].first) < SPRAY_CAP_EVERY) {   /* that IP again: within its cap */
		u32 until = now + SPRAY_MS;
		if ((int)(until - (g_spray[k].first + SPRAY_CAP_MS)) > 0) until = g_spray[k].first + SPRAY_CAP_MS;
		if (g_spray[k].until && (int)(until - g_spray[k].until) > 0) g_spray[k].until = until | 1;
		else if (!g_spray[k].until && (int)(until - now) > 0) g_spray[k].until = until | 1, g_spray[k].at = 0;
		return;
	}
	if (k < 0)
		for (int i = 0; i < SPRAY_MAX; i++)
			if (k < 0 || !g_spray[i].until || (g_spray[k].until && (int)(g_spray[i].first - g_spray[k].first) < 0)) k = i;
	if (!g_spray[k].until || g_spray[k].addr != addr) {
		const u8 *ip = (const u8 *)&addr;
		log_msg("net: a player at %d.%d.%d.%d:%d is behind a strict NAT: guessing its port (%d each way)", ip[0], ip[1], ip[2], ip[3],
		        ntohs(port), SPRAY_WIDTH);
	}
	g_spray[k].addr = addr;
	g_spray[k].port = port;
	g_spray[k].first = now | 1;
	g_spray[k].until = (now + SPRAY_MS) | 1;
	g_spray[k].at = g_spray[k].i = 0;
}

/* host: a packet from addr came in: a spray toward that IP did its work */
static void spray_heard(u32 addr)
{
	for (int i = 0; i < SPRAY_MAX; i++)
		if (g_spray[i].until && g_spray[i].addr == addr) {
			const u8 *ip = (const u8 *)&addr;
			log_msg("net: the player at %d.%d.%d.%d got through (port guessing)", ip[0], ip[1], ip[2], ip[3]);
			g_spray[i].until = 0;
		}
}

static void spray_frame(u32 now)
{
	for (int k = 0; k < SPRAY_MAX; k++) {
		u32 n;
		if (!g_spray[k].until) continue;
		if ((int)(now - g_spray[k].until) >= 0) {
			g_spray[k].until = 0;
			continue;
		}
		n = !g_spray[k].at ? 8 : (int)(now - g_spray[k].at) > 0 ? (now - g_spray[k].at) * SPRAY_PER_S / 1000 : 0;
		if (n > 64) n = 64;
		if (n) g_spray[k].at = now | 1;
		while (n--) {
			int off = (int)(g_spray[k].i + 1) / 2 * (g_spray[k].i & 1 ? 1 : -1), port = (int)ntohs(g_spray[k].port) + off;
			SOCKADDR_IN a;
			g_spray[k].i = g_spray[k].i >= 2 * SPRAY_WIDTH ? 0 : g_spray[k].i + 1;
			if (port < 1024 || port > 65535) continue;
			memset(&a, 0, sizeof a);
			a.family = 2;
			a.addr = g_spray[k].addr;
			a.port = htons((u16)port);
			send_cookie(&a);   /* (with that address's key: its HELLO comes back with it) */
		}
	}
}

/* host: knock toward the addresses /punch named, until each is a player here or time's up */
static void punch_frame(u32 now)
{
	if (g_mode != NET_HOST || g_sock == INVALID_SOCKET) return;
	spray_frame(now);
	for (int i = 0; i < PUNCH_MAX; i++) {
		const u8 *ip = (const u8 *)&g_punch[i].a.addr;
		if (!g_punch[i].until) continue;
		if (link_of(&g_punch[i].a) >= 0) {
			log_msg("net: punched through to %d.%d.%d.%d:%d: it's in", ip[0], ip[1], ip[2], ip[3], ntohs(g_punch[i].a.port));
			g_punch[i].until = 0;
		} else if ((int)(now - g_punch[i].until) >= 0) {
			if (!g_punch[i].quiet)
				log_msg("net: /punch %d.%d.%d.%d:%d: no player came from there", ip[0], ip[1], ip[2], ip[3], ntohs(g_punch[i].a.port));
			g_punch[i].until = 0;
		} else if (now - g_punch[i].last >= PUNCH_EVERY_MS) {
			send_cookie(&g_punch[i].a);   /* (no bigger than any packet it lets in) */
			g_punch[i].last = now;
		}
	}
}

/* knock toward a for ms (an address already knocked at keeps the longer time); quiet: no log when
 * nobody comes (the helper's introductions: most are players only looking at the Join list) */
static void punch_add(const SOCKADDR_IN *a, u32 ms, int quiet)
{
	u32 slot = 0, now = GetTickCount(), until = now + ms;
	if (!until) until = 1;
	for (u32 i = 0; i < PUNCH_MAX; i++) {   /* that address again, or a free place, or the oldest */
		if (g_punch[i].until && g_punch[i].a.addr == a->addr && g_punch[i].a.port == a->port) {
			if ((int)(g_punch[i].until - until) > 0) return;
			slot = i;
			break;
		}
		if (!g_punch[i].until || g_punch[i].until < g_punch[slot].until) slot = i;
	}
	g_punch[slot].a = *a;
	g_punch[slot].until = until;
	g_punch[slot].last = 0;
	g_punch[slot].quiet = quiet;
}

const char *net_punch(const char *address)
{
	static char msg[CHAT_MAX];
	char host[32];
	u32 n = 0, port = 0;
	SOCKADDR_IN a;

	if (g_mode != NET_HOST || g_sock == INVALID_SOCKET) return "Only the host punches. Give the host your address (/ip).";
	while (address[n] && address[n] != ':' && address[n] != ' ' && n + 1 < sizeof host) host[n] = address[n], n++;
	host[n] = 0;
	if (address[n] == ':')
		for (const char *c = address + n + 1; *c >= '0' && *c <= '9'; c++) port = port * 10 + (*c - '0');
	memset(&a, 0, sizeof a);
	a.family = 2;
	a.addr = n ? inet_addr(host) : 0xffffffffu;
	if (a.addr == 0xffffffffu || !a.addr || !port || port > 65535) return "Usage: /punch 1.2.3.4:5678 (the address and port the player sees with /ip)";
	a.port = htons((u16)port);
	punch_add(&a, PUNCH_MS, 0);
	log_msg("net: /punch %s:%d: knocking for %d s", host, port, PUNCH_MS / 1000);
	fmt(msg, "Knocking toward that address for %d s: the player can join now.", PUNCH_MS / 1000);   /* (not repeated: streams) */
	return msg;
}

int net_my_address(char *out) { return stun_text(g_sock != INVALID_SOCKET ? g_sock : g_qsock, out); }

/* Text another PC sent (a name, a chat line): no control characters, and only whole characters
 * beyond ASCII (text.c: a broken one could make Oni's text drawing read past the end) */
static void clean_text(char *s, u32 size)
{
	if (!size) return;
	s[size - 1] = 0;
	for (u32 i = 0; i < size && s[i]; i++)
		if ((u8)s[i] < 0x20 || s[i] == 0x7f) s[i] = ' ';
	text_clean(s, size, s);
}

/* ---- Sending and receiving ---------------------------------------------------------------- */

static void head(PktHead *h, u8 type)
{
	h->magic = MAGIC;
	h->proto = PROTO;
	h->type = type;
	h->pad = 0;
	h->key = 0;   /* (put in by the send) */
}

static void send_addr(const void *p, u32 n, const SOCKADDR_IN *to)
{
	SOCKADDR_IN via = *to;
	/* A player's place its PC left for another (switch_place) keeps no address until the next reload, and the
	 * lobby packets still went there: 10047 on Windows (10022 on Wine) five times, the log's whole budget of send
	 * errors (v0.7.0, 2026-11-30, a /spectate in a warm-up) */
	if (!to->addr && !to->port) return;
	put_key(p, to);
	if (g_mode == NET_JOIN) helper_route_out(g_sock, &via.addr, &via.port);   /* the host by a guessed port or the relay (helper.c) */
	if (sendto(g_sock, p, n, 0, &via, sizeof via) < 0) {
		if (WSAGetLastError() == 10093) return;   /* WSANOTINITIALISED: the process is exiting */
		if (g_send_errors++ < 5) log_msg("net: send failed (error %d)", WSAGetLastError());
	} else {
		g_npackets_sent++;
	}
}

static void send_link(int l, const void *p, u32 n)
{
	if (l < 0 || l >= NPL || !g_link[l].used) return;
	send_addr(p, n, &g_link[l].addr);
	g_link[l].last_send = GetTickCount();
}

/* joiner: to the host */
static void send_to_host(const void *p, u32 n) { send_link(0, p, n); }

/* helper.c's port guessing: a 12-byte knock from that socket (a host takes it for a stranger's; it
 * only opens this PC's NAT toward that port) */
void net_knock(u32 sock, u32 addr, u16 port)
{
	PktHead h;
	SOCKADDR_IN to;
	memset(&h, 0, sizeof h);
	head(&h, PKT_COOKIE);
	memset(&to, 0, sizeof to);
	to.family = 2;
	to.addr = addr;
	to.port = port;
	sendto(sock, &h, sizeof h, 0, &to, sizeof to);
}

static void mark_gone(int p, int left, const char *why, int said);

/* host: helper.c's relay port addr:port carries another player now. A link still at that address
 * is the old player's, silent at least as long as the helper keeps an idle relay: it mustn't be
 * taken for the new one (link_of), who comes in as anyone new */
void net_relay_reused(u32 addr, u16 port)
{
	SOCKADDR_IN a;
	int l;
	if (g_mode != NET_HOST) return;
	memset(&a, 0, sizeof a);
	a.family = 2;
	a.addr = addr;
	a.port = port;
	if ((l = link_of(&a)) < 1) return;
	log_msg("net: %s (player %d) was at a relay port that carries another player now: that one is someone new", mp_name(l), l + 1);
	if (g_state == S_LOBBY || g_state == S_IDLE) {
		lobby_leave(l);
		return;
	}
	if (spect_place(l)) {   /* a spectator's place: free (as switch_place leaves one) */
		memset(&g_link[l], 0, sizeof g_link[l]);
		g_names_serial++;
		names_push();
		return;
	}
	if (l < (int)g_nplayers) mark_gone(l, 0, "was lost (its relay port went to another player)", 0);
	memset(&g_link[l].addr, 0, sizeof g_link[l].addr);   /* its place stays a leaver's until free_place gives it away */
	g_link[l].waiting = g_link[l].rejoin = g_link[l].joining = 0;
}

static void send_hello(void)
{
	PktHello p;
	memset(&p, 0, sizeof p);
	head(&p.h, PKT_HELLO);
	p.level = g_level;
	p.start_tick = g_start_tick;
	p.state_hash = g_start_hash;
	p.fpu_cw = g_start_fpu;
	p.delay = g_delay;
	compat_mine(&p.c);
	p.phase = g_state == S_LOBBY || g_hello_lobby ? 0 : g_state == S_CATCHUP || (g_joining == 2 && !g_ninputs_recv) ? 3 :
	          g_state == S_RUN && g_warm ? 2 : 1;
	p.ready = g_ready;
	if (p.phase == 3 && g_joining == 2) p.live_from = g_live_from;
	if (!p.phase && g_cu_failed && g_cu_failed == g_go_taken) p.catchup_failed = 1;
	p.watch = g_watch_want;
	if (!g_move_seq) g_move_seq = GetTickCount() * 0x9e3779b1u | 1;   /* (a restarted PC's moves don't look old) */
	p.move = g_move_seq;
	p.free_slots = custom_game_free_slots();
	send_to_host(&p, sizeof p);
	g_last_hello = GetTickCount();
}

static void send_start(int l)
{
	PktStart p;
	memset(&p, 0, sizeof p);
	head(&p.h, PKT_START);
	p.level = g_level;
	p.start_tick = g_start_tick;
	p.state_hash = g_start_hash;
	p.fpu_cw = g_start_fpu;
	p.seed = g_seed;
	p.local_seed = g_local_seed;
	p.delay = g_delay;
	compat_mine(&p.c);
	p.players = g_nplayers;
	p.gone = g_gone;
	send_link(l, &p, sizeof p);
}

/* The players there are, in this session or waiting for the next (not those still joining it) */
static u32 lobby_players(void)
{
	u32 n = 1;
	for (int l = 1; l < PLS; l++) n += g_link[l].used && !gone(l) && !g_link[l].joining;
	return n;
}

/* Player p (the host 0, a link 1..) watches (/spectate): only in a running session, where links
 * are their slots (players.c's tick state, the same on every PC); a link waiting to come in
 * doesn't have the slot yet */
static int watches(int p)
{
	if (spect_place(p)) return 1;   /* a spectator's place: never plays */
	if (p == 0 && g_dedicated && g_mode == NET_HOST) return 1;   /* the dedicated server's own: never plays */
	if (g_state == S_LOBBY || p >= (int)g_nplayers) return 0;
	if (p > 0 && (g_link[p].waiting || g_link[p].rejoin)) return 0;
	return players_spectating(p);
}

/* Who takes part in the ready-up: lobby_players without the spectators (they don't play, so
 * they can't be ready and don't count against the 51%). lobby_players still sizes the match:
 * a spectator keeps its place, and its records park it again in the match's first tick. */
static u32 ready_players(void)
{
	u32 n = !watches(0);
	for (int l = 1; l < PLS; l++) n += g_link[l].used && !gone(l) && !g_link[l].joining && !watches(l);
	return n;
}

static u32 lobby_ready(void)
{
	u32 n = g_ready != 0 && !watches(0);
	for (int l = 1; l < PLS; l++) n += g_link[l].used && !gone(l) && !g_link[l].joining && g_link[l].ready && !watches(l);
	return n;
}

/* The players' places taken: everyone there, joining or waiting included (not the spectators) */
static u32 places_taken(void)
{
	u32 n = 1;
	for (int l = 1; l < PLS; l++) n += g_link[l].used && !gone(l);
	return n;
}

static int map_can_serve(void);

/* refused: NETBAD_*, the joiner at `to` can't play here; slot: the place it has (else 0) */
static void send_lobby_addr(const SOCKADDR_IN *to, int slot, int go, u32 refused)
{
	PktLobby p;
	u32 now = GetTickCount();
	memset(&p, 0, sizeof p);
	head(&p.h, PKT_LOBBY);
	p.level = g_level;
	p.players = ready_players();   /* (the joiner's "n of m players ready") */
	p.ready = lobby_ready();
	p.countdown_ms = g_countdown_end ? (g_countdown_end - now < COUNTDOWN_MS + 1000 ? g_countdown_end - now : 0) : 0xffffffffu;
	p.go = go;
	p.joiner_ready = slot > 0 && g_link[slot].ready;
	p.seed = g_match_seed;
	p.local_seed = g_match_local_seed;
	p.refused = refused;
	p.map_offer = (refused & NETBAD_MAP) && map_can_serve();
	p.respawn_ticks = players_respawn_ticks();
	p.item_ticks = items_default_ticks();
	p.time_limit = g_time_limit;
	p.score_limit = g_score_limit;
	p.slot = (u32)slot;
	p.capacity = capacity();
	p.level0[0] = g_files[2];
	p.level0[1] = g_files[3];
	p.mods = g_mods_hash;
	p.session = g_go_session;
	p.warm = g_warm;
	p.in_match = g_state != S_LOBBY && !g_warm;
	p.dedicated = g_dedicated;
	p.char_rules = g_char_rules;
	p.spectators = spectators_here();
	p.places = places_taken();
	p.move_done = slot > 0 ? g_link[slot].move_done : 0;
	p.next_level = g_move_to;
	if ((refused & NETBAD_KICKED) && g_lobby_note) str_cpy(p.note, sizeof p.note, g_lobby_note);
	if (go) p.players = g_nplayers;
	if (!go && !refused && slot > 0 && g_link[slot].joining && g_state == S_RUN) {   /* in now, as the session goes on */
		p.catchup = 1;
		p.in_match = 0;
		p.load_players = g_load_players;
		p.run_seed = g_seed;
		p.run_local_seed = g_local_seed;
		p.start_tick = g_start_tick;
		p.start_hash = g_start_hash;
	}
	send_addr(&p, sizeof p, to);
	if (slot > 0) g_link[slot].last_lobby = now;
}

/* Not to a removed player's leftover place (gone, kept until the session ends): its PC would read
 * the lobby as "let in" between the refusals its HELLOs get, and its "Can't join" line flashed */
static void send_lobby(int l, int go)
{
	if (gone(l) && ban_note(ip_of(&g_link[l].addr))) return;
	send_lobby_addr(&g_link[l].addr, l, go, 0);
}

static void send_lobby_all(int go)
{
	for (int l = 1; l < NPL; l++)
		if (g_link[l].used) send_lobby(l, go);
}

/* Damaged input packets (2026-11-22, test build a8e213c, session L31-8724dcb9: DESYNC at tick 16500).
 * The host took one tick's input of a joiner as 48 bytes no PC had made (random words, the float
 * words strip() refuses zeroed: they went through on_input), ran it and passed it on to the other
 * joiners; the joiner itself ran its real input, and from that tick on only it differed. All four
 * recordings: every other input of the 18240 ticks the same. A packet's header (magic, protocol,
 * key) was right; the joiner's ring held its real input for that tick (its recording), and
 * send_inputs copies from there, so the bytes were damaged between the two games (where can't be
 * told from the logs; the UDP check sum didn't stop it). An input taken once is never taken again
 * (on_input keeps the first of each tick), so one damaged packet was enough. So every PKT_INPUT carries a sum of all its
 * bytes but the header's; one that doesn't add up is dropped whole (the next packet resends everything not
 * acknowledged) and counted: `net: a damaged input packet from ...` (the first 8 a session) and
 * the count at the level's end. */
/* Compact input packets (protocol 30, roadmap step 1 C part 2, 2026-11-23). PktInput stays the in-memory form; on
 * the wire it was the whole struct, 172 bytes before any input: once the inputs went as changes it was two thirds of
 * the host's upload (docs "Roadmap step 1 C"). Now a fixed part (WireIn), then the loss counts in every 8th packet,
 * then ack[] up to the last place that has one, then, from the host only, its own fields (who left, who's absent,
 * the resync's, base[] and ping[] up to the last place in use): joiners' packets never carried anything the host
 * reads there. input_unpack makes the full PktInput again, with what isn't sent as the sender had it (zeros; ping
 * 0xffff, "not known"), so on_input reads the same values as before. The sum (input_wire_sum) covers every byte
 * after the PktHead but its own. */
#define WIRE_HOST  1   /* the host's fields follow */
#define WIRE_LOSS  2   /* rx_got, rx_lost follow */
#define WIRE_OWN   4   /* own_conf follows (a joiner's, protocol 38) */
typedef struct {
	PktHead h;
	u8 flags, nack, nstreams, nplaces;
	u32 sum;
	u32 hash_tick, hash, stamp, echo, held, seq, rs_gen;
	int adv;
} WireIn;
#define WIRE_HOST_U32S 8   /* gone, left, nplayers, absent, oos, rs_tick, rs_secs, rs_floor */
#define WIRE_MAX   (sizeof(WireIn) + 8 + NPL * 4 + 4 + WIRE_HOST_U32S * 4 + NPL * 6)

static u32 input_wire_sum(const u8 *b, u32 size)
{
	u32 at = (u32)__builtin_offsetof(WireIn, sum), h = 0x811c9dc5u;
	/* (not the header: send_addr writes the receiver's key into it after this; magic, protocol and
	 * key are checked on their own) */
	h = fnv(h, b + sizeof(PktHead), at - sizeof(PktHead));
	return fnv(h, b + at + 4, size - at - 4);
}

static u8 *put32(u8 *o, u32 v) { memcpy(o, &v, 4); return o + 4; }
static const u8 *get32(const u8 *i, u32 *v) { memcpy(v, i, 4); return i + 4; }

/* p's header packed into out (WIRE_MAX at most); returns the end */
static u8 *input_pack(const PktInput *p, int loss, u8 *out)
{
	WireIn w;
	u32 nack = 0, nplaces = 0;
	u8 *o = out + sizeof w;
	int host = g_mode == NET_HOST;
	for (u32 q = 0; q < NPL; q++) if (p->ack[q]) nack = q + 1;
	for (u32 q = 0; q < NPL; q++) if (p->base[q] || p->ping[q] != 0xffff) nplaces = q + 1;
	memset(&w, 0, sizeof w);
	w.h = p->h;
	w.flags = (u8)((host ? WIRE_HOST : WIRE_OWN) | (loss ? WIRE_LOSS : 0));
	w.nack = (u8)nack;
	w.nstreams = (u8)p->nstreams;
	w.nplaces = (u8)(host ? nplaces : 0);
	w.hash_tick = p->hash_tick, w.hash = p->hash, w.stamp = p->stamp, w.echo = p->echo, w.held = p->held;
	w.seq = p->seq, w.rs_gen = p->rs_gen, w.adv = p->adv;
	if (loss) o = put32(put32(o, p->rx_got), p->rx_lost);
	for (u32 q = 0; q < nack; q++) o = put32(o, p->ack[q]);
	if (!host) o = put32(o, p->own_conf);
	if (host) {
		const u32 f[WIRE_HOST_U32S] = { p->gone, p->left, p->nplayers, p->absent, p->oos, p->rs_tick, p->rs_secs, p->rs_floor };
		for (int i = 0; i < WIRE_HOST_U32S; i++) o = put32(o, f[i]);
		for (u32 q = 0; q < nplaces; q++) o = put32(o, p->base[q]);
		for (u32 q = 0; q < nplaces; q++, o += 2) memcpy(o, &p->ping[q], 2);
	}
	memcpy(out, &w, sizeof w);
	return o;
}

/* The full PktInput from a packet's bytes; *data: where its streams start. 0: too short or doesn't fit. *loss: it
 * carried rx_got/rx_lost */
static int input_unpack(const u8 *b, u32 size, PktInput *p, const u8 **data, int *loss)
{
	WireIn w;
	const u8 *i = b + sizeof w, *end = b + size;
	if (size < sizeof w) return 0;
	memcpy(&w, b, sizeof w);
	if (w.nack > NPL || w.nplaces > NPL || w.nstreams > 2 * NPL) return 0;   /* (send_inputs: two streams a player at most) */
	if (i + ((w.flags & WIRE_LOSS) ? 8 : 0) + w.nack * 4 + ((w.flags & WIRE_OWN) ? 4 : 0) +
	    ((w.flags & WIRE_HOST) ? WIRE_HOST_U32S * 4 + w.nplaces * 6 : 0) > end) return 0;
	memset(p, 0, sizeof *p);
	for (int q = 0; q < NPL; q++) p->ping[q] = 0xffff;
	p->h = w.h;
	p->hash_tick = w.hash_tick, p->hash = w.hash, p->stamp = w.stamp, p->echo = w.echo, p->held = w.held;
	p->seq = w.seq, p->rs_gen = w.rs_gen, p->adv = w.adv, p->sum = w.sum, p->nstreams = w.nstreams;
	*loss = (w.flags & WIRE_LOSS) != 0;
	if (*loss) i = get32(get32(i, &p->rx_got), &p->rx_lost);
	for (u32 q = 0; q < w.nack; q++) i = get32(i, &p->ack[q]);
	if (w.flags & WIRE_OWN) i = get32(i, &p->own_conf);
	if (w.flags & WIRE_HOST) {
		u32 *f[WIRE_HOST_U32S] = { &p->gone, &p->left, &p->nplayers, &p->absent, &p->oos, &p->rs_tick, &p->rs_secs, &p->rs_floor };
		for (int k = 0; k < WIRE_HOST_U32S; k++) i = get32(i, f[k]);
		for (u32 q = 0; q < w.nplaces; q++) i = get32(i, &p->base[q]);
		for (u32 q = 0; q < w.nplaces; q++, i += 2) memcpy(&p->ping[q], i, 2);
	}
	*data = i;
	return 1;
}

/* What a PKT_INPUT to link l carries: if it changes, a new one goes at once */
static u32 sig_for(int l)
{
	u32 s = g_last_hash_tick * 31u;
	for (int p = 0; p < (int)g_nplayers; p++)
		if (p != l) s = s * 0x01000193u + have_of(p);
	/* a spectator's PC has no input of its own in the session: its acknowledgements still go as it runs (at most
	 * every SPECT_ACK_MS: the host's next packet starts from old ones till then) */
	if (g_mode == NET_JOIN && spect_place(g_slot)) s = s * 0x01000193u + g_gen;
	return s;
}

/* Inputs as changes (protocol 29, roadmap step 1 C, 2026-11-23). The 2/3/4-player lab (docs "Roadmap step 1 A"):
 * PKT_INPUT was 99.7% of the traffic, and the host's upload grew 13x from 2 to 4 players (334 KB/s), mostly 48-byte
 * records sent again in every packet until acknowledged. A tick's record is mostly the one before it (recorded
 * matches: 0.2-0.3 of its 12 words change a tick), so a stream's records go as changes: a 16-bit mask of the words
 * that differ from the record before it in the same stream of the same packet (the first: from all zeros), then
 * those words. Nothing refers to another packet, so a lost or reordered packet can't make two PCs read a record
 * differently: the receiver gets exactly the 48 bytes the sender has. A 5-record stream: 240 bytes before, ~15 on
 * average after (54 at the 99th percentile). */
#define REC_MAX_BYTES   (2 + 0x30)   /* a record changed in every word */
#define PKT_INPUT_MAX   1400         /* send_inputs stops adding records here (one IP packet, no fragments) */

static int rec_same(const u32 *a, const u32 *b)
{
	for (int w = 0; w < 12; w++)
		if (a[w] != b[w]) return 0;
	return 1;
}

static u8 *rec_put(u8 *out, const u32 *rec, const u32 *prev)
{
	u8 *m = out;
	u16 mask = 0;
	out += 2;
	for (int w = 0; w < 12; w++)
		if (rec[w] != (prev ? prev[w] : 0)) {
			mask |= (u16)(1u << w);
			memcpy(out, &rec[w], 4);
			out += 4;
		}
	memcpy(m, &mask, 2);
	return out;
}

/* rec: the record before (zeros for a stream's first), made the next one; 0 if the bytes run out or don't fit */
static const u8 *rec_get(const u8 *data, const u8 *end, u32 *rec)
{
	u16 mask;
	if (data + 2 > end) return 0;
	memcpy(&mask, data, 2);
	data += 2;
	if (mask >> 12) return 0;
	for (int w = 0; w < 12; w++)
		if (mask >> w & 1) {
			if (data + 4 > end) return 0;
			memcpy(&rec[w], data, 4);
			data += 4;
		}
	return data;
}

/* Every input link l's PC hasn't acknowledged (at most MAX_SEND in all, shared between the
 * players): a joiner's own, or on the host every player's but the joiner's */
/* host: joiner l's decided ticks in from..to as streams at out (runs: streams so far, at most max); returns the first
 * decided tick that didn't go (to: all of them) */
static u32 late_runs(int l, u32 from, u32 to, u32 max, PktInput *p, u8 **out, const u8 *end, u32 *runs)
{
	for (u32 t = from; t < to; ) {
		Stream *st = (Stream *)*out;
		const u32 *prev = 0;
		u32 e = t, j;
		if (g_dec_at[l][t % RING] != t + 1) { t++; continue; }
		while (e < to && g_dec_at[l][e % RING] == e + 1) e++;
		if (*runs >= max || *out + sizeof *st + REC_MAX_BYTES > end) return t;
		st->first = t;
		st->slot = (u16)l;
		*out += sizeof *st;
		for (j = 0; t + j < e && j < MAX_SEND && *out + REC_MAX_BYTES <= end; j++) {
			const u32 *rec = g_in[l][(t + j) % RING];
			*out = rec_put(*out, rec, prev);
			prev = rec;
		}
		st->count = (u16)j;
		p->nstreams++;
		(*runs)++;
		t += j;   /* (the run's rest, if MAX_SEND cut it, is the next stream) */
	}
	return to;
}

static void send_inputs(int l)
{
	static u8 buf[WIRE_MAX + 2 * NPL * sizeof(Stream) + MAX_SEND * REC_MAX_BYTES];   /* (two streams a player at most) */
	static u8 sbuf[2 * NPL * sizeof(Stream) + MAX_SEND * REC_MAX_BYTES];   /* the streams, before the header ("Compact input packets") */
	static PktInput pk;
	PktInput *p = &pk;
	Link *k = &g_link[l];
	u8 *out = sbuf, *const send_end = sbuf + (PKT_INPUT_MAX - WIRE_MAX);   /* (the streams' room: the packet less the largest header) */
	int send[NPL], nsend = 0;
	u32 per;

	memset(p, 0, sizeof *p);
	head(&p->h, PKT_INPUT);
	/* (a spectator's PC: its own place's is how far it runs, the host's time sync for it) */
	for (int q = 0; q < NPL; q++) p->ack[q] = q < (int)g_nplayers || (g_mode == NET_JOIN && q == g_slot) ? have_of(q) : 0;
	p->hash_tick = g_last_hash_tick;
	p->hash = g_last_hash;
	p->adv = (int)g_ticks - (int)sync_have(l);
	p->stamp = GetTickCount();
	p->echo = k->stamp;
	p->held = k->stamp ? p->stamp - k->stamp_at : 0;
	p->gone = g_gone;
	p->left = g_left;
	for (int q = 0; q < NPL; q++) p->ping[q] = q && g_link[q].used && g_link[q].ping >= 0 ? (u16)g_link[q].ping : 0xffff;
	p->nplayers = g_nplayers;
	memcpy(p->base, g_base, sizeof p->base);
	p->absent = g_absent;
	if (g_mode == NET_HOST) p->oos = g_oos_said;
	p->rs_gen = g_rs_gen;
	if (g_mode == NET_HOST) p->rs_tick = g_rs_tick, p->rs_secs = g_rs_secs, p->rs_floor = g_rs_floor;
	if (g_mode == NET_HOST && ((absent(l) && k->joining) || spect_place(l))) {   /* its own inputs don't count (yet): what came of them */
		p->ack[l] = k->spect_gen;
		p->adv = (int)g_ticks - (int)k->spect_gen;
	}
	if (g_mode == NET_JOIN) p->own_conf = g_own_conf_in;
	/* "A slow player pays": the host's decisions of its own player's ticks, first (its game is put right by them), as
	 * runs of decided ticks: the ones not sent yet, then from the oldest it hasn't acknowledged (a lost packet's). Each
	 * went only from the oldest until 2026-12-04's lab (900 ms with jitter: many short runs, a round trip per few):
	 * they reached it seconds late. Its own player's acknowledgement stops at the first one not sent in this packet */
	if (g_mode == NET_HOST && late_player(l)) {
		u32 to = g_have[l], from = k->own_ack, mid, cap, runs = 0;
		if (from + RING - 8 < to) {   /* (the ring moved on: what it missed can't go any more; the hashes show it if it differed) */
			if (!k->own_lost++) log_msg("net: %s (player %d) is missing the host's decisions of its inputs from tick %d, more "
			                            "than the ring holds: its game may come apart", mp_name(l), l + 1, from);
			from = to - (RING - 8);
		}
		mid = k->own_sent > from && k->own_sent < to ? k->own_sent : from;
		cap = late_runs(l, mid, to, LATE_RUNS_MAX / 2, p, &out, send_end, &runs);   /* the new ones */
		k->own_sent = cap;
		if (mid > from) {
			u32 old = late_runs(l, from, mid, LATE_RUNS_MAX, p, &out, send_end, &runs);   /* the oldest */
			if (old < mid) cap = old;
		}
		p->ack[l] = cap;
	}

	for (int q = 0; q < (int)g_nplayers; q++) {
		if (g_mode == NET_JOIN ? q != g_slot : q == l) continue;
		if (k->ack[q] < have_of(q)) send[nsend++] = q;
	}
	/* Each player's share of MAX_SEND. More unacknowledged than fits (a round trip longer than the
	 * share: 8 ticks, 133 ms, for each of a 4-player game's 3 others): the inputs not sent yet (and
	 * the last two again, for a lost packet) and, with the rest of the share, the oldest ones the
	 * receiver doesn't have (a lost packet's), as two streams. The share used to be the oldest alone,
	 * so a stream crossed at most a share per round trip, less than 60 ticks a second once the trip
	 * was longer: everyone waited, more with each player who came (the 2026-11-14 games). The
	 * receiver takes ticks in any order (on_input). */
	per = nsend ? MAX_SEND / nsend : 0;
	/* (a spectator's PC fed every SPECT_FEED_MS: each player's ticks of that long and the last ones again must fit, or
	 * it falls behind: 2026-12-04 lab, every 100 ms in 3-player games, 5 new ticks a packet, back to its lobby 4 times
	 * in 90 s; 8 players' 3 each would at 50 ms. Each player's stream as long as a stream goes, the packet's bytes the
	 * limit: the records go as changes, a few bytes each) */
	if (g_mode == NET_HOST && spect_place(l) && SPECT_FEED_MS != 0) per = MAX_SEND;
	for (int i = 0; i < nsend; i++) {
		int q = send[i];
		u32 from = k->ack[q], to = have_of(q), n, part[2][2], parts = 1;
		if (from + RING - 8 < to) from = to - (RING - 8);   /* far behind: the ring moved on */
		n = to - from;
		part[0][0] = from;
		part[0][1] = n;
		if (n > per) {
			u32 hi = k->sent_hi[q], nf;
			if (hi > to || hi < from) hi = from;
			nf = hi > from + 2 ? hi - 2 : from;
			if (to - nf > per - 1) nf = to - (per - 1);   /* (at least one of the oldest) */
			part[0][1] = per - (to - nf);
			if (part[0][1] > nf - from) part[0][1] = nf - from;
			part[1][0] = nf;
			part[1][1] = to - nf;
			parts = 2;
		}
		k->sent_hi[q] = to;
		for (u32 r = 0; r < parts; r++) {
			Stream *st = (Stream *)out;
			const u32 *prev = 0;
			u32 j;
			if (!part[r][1]) continue;
			if (out + sizeof *st + REC_MAX_BYTES > send_end) {   /* (full: none of this part's went) */
				if (k->sent_hi[q] > part[r][0]) k->sent_hi[q] = part[r][0];
				break;
			}
			st->first = part[r][0];
			st->slot = (u16)q;
			out += sizeof *st;
			for (j = 0; j < part[r][1] && out + REC_MAX_BYTES <= send_end; j++) {   /* "Inputs as changes" */
				const u32 *rec = g_in[q][(part[r][0] + j) % RING];
				out = rec_put(out, rec, prev);
				prev = rec;
			}
			st->count = (u16)j;
			p->nstreams++;
			if (j < part[r][1]) {   /* (full: the rest goes in the next packet, the newest ones as new) */
				if (k->sent_hi[q] > part[r][0] + j) k->sent_hi[q] = part[r][0] + j;
				break;
			}
		}
	}
	p->seq = ++k->out_seq;
	p->rx_got = k->in_got;
	p->rx_lost = k->in_lost;
	{   /* "Compact input packets": the header, the streams after it, the sum over both */
		u8 *e = input_pack(p, !(k->out_seq & 7), buf);
		u32 n = (u32)(out - sbuf), size = (u32)(e - buf) + n, sum;
		memcpy(e, sbuf, n);
		sum = input_wire_sum(buf, size);
		memcpy(buf + __builtin_offsetof(WireIn, sum), &sum, 4);
		send_link(l, buf, size);
	}
	k->sent_sig = sig_for(l);
}

/* Inputs to every PC that needs them: new ones at once, the rest every RESEND_MS */
static void send_inputs_due(u32 now)
{
	for (int l = 0; l < NPL; l++) {
		u32 every = g_mode == NET_JOIN && spect_place(g_slot) ? SPECT_ACK_MS : g_mode == NET_HOST && spect_place(l) ? SPECT_FEED_MS : 0;
		if (!live(l) || (every && now - g_link[l].last_send < every)) continue;
		if (g_link[l].sent_sig != sig_for(l) || now - g_link[l].last_send >= RESEND_MS) send_inputs(l);
	}
}

/* Names: a joiner sends its own to the host, the host every player's to every joiner */
static void send_names(u32 now)
{
	if (g_mode == NET_JOIN) {
		PktName p;
		if (!g_link[0].used || (g_name_sent == mp_name_serial() && now - g_last_name < NAME_MS)) return;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_NAME);
		str_cpy(p.name, sizeof p.name, mp_name_local());
		send_to_host(&p, sizeof p);
		g_last_name = now;
		g_name_sent = mp_name_serial();
		return;
	}
	if (g_names_local != mp_name_serial()) {
		g_names_local = mp_name_serial();
		g_names_serial++;
	}
	for (int l = 1; l < NPL; l++) {
		Link *k = &g_link[l];
		PktNames p;
		if (!live(l) || (k->last_names == g_names_serial && now - k->names_at < NAME_MS)) continue;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_NAMES);
		str_cpy(p.name[0], MP_NAME_MAX, mp_name_local());
		for (int q = 1; q < NPL; q++)
			if (g_link[q].used) str_cpy(p.name[q], MP_NAME_MAX, g_link[q].name);
		for (int q = 0; q < NPL; q++) p.id[q] = net_player_id(q);
		send_link(l, &p, sizeof p);
		k->last_names = g_names_serial;
		k->names_at = now;
	}
}

/* ---- The queue to play ------------------------------------------------------------------- *
 * A spectator's /join with every player's place taken, or with others waiting already, puts it in
 * the queue (protocol 33): its PC says so in its PKT_STATUS (queue_want), the host gives it the
 * next ticket (Link.queued) and every PKT_STATUS tells each spectator its place in the queue. The
 * first one asks for a player's place itself once one is free (queue_frame: /join's move); the
 * host lets no one else have one meanwhile, a spectator's /join (switch_place) or someone new
 * (host_hello: a spectator's place for them instead). /spectate leaves the queue; so does leaving
 * the server. */

/* host: spectator l's place in the queue, from 1 (0: not in it) */
static int queue_pos(int l)
{
	int n = 1;
	if (l < PLS || l >= NPL || !g_link[l].used || !g_link[l].queued) return 0;
	for (int q = PLS; q < NPL; q++) n += g_link[q].used && g_link[q].queued && g_link[q].queued < g_link[l].queued;
	return n;
}

/* host: the spectators in the queue */
static int queue_len(void)
{
	int n = 0;
	for (int q = PLS; q < NPL; q++) n += g_link[q].used && g_link[q].queued;
	return n;
}

/* host: a player's place can be taken now, as switch_place would give it (free_place's test, nothing taken):
 * in the lobby a free one, in a running session one never used or a gone player's; none between them */
static int place_open(void)
{
	u32 cap = capacity();
	if (places_taken() >= cap) return 0;
	if (g_state == S_LOBBY || g_state == S_IDLE) return 1;
	if (g_state != S_RUN) return 0;
	for (int l = 1; l < (int)cap; l++)
		if (!g_link[l].used || (gone(l) && !g_link[l].rejoin)) return 1;
	return 0;
}

/* Place who's place in the queue to play, from 1 (the next to play), 0 if it isn't in it: the F1
 * screen's Spectators row (mp_board.c), on every PC (a joiner has the host's word of it, PKT_STATUS) */
int net_queue_place(int who)
{
	if (who < 0 || who >= NPL || g_mode == NET_OFF) return 0;
	if (g_mode == NET_HOST) return queue_pos(who);
	return g_queue_all[who];
}

/* host: what link l's PKT_STATUS says: its spectator wants a player's place, or no longer */
static void queue_set(int l, int want)
{
	if (!spect_place(l) || !g_link[l].used || (want != 0) == (g_link[l].queued != 0)) return;
	if (want) {
		g_queue_ticket = g_queue_ticket + 1 ? g_queue_ticket + 1 : 1;   /* (never 0: "not in it") */
		g_link[l].queued = g_queue_ticket;
	} else {
		g_link[l].queued = 0;
	}
	log_msg("net: %s (place %d) %s the queue to play (%d in it)", mp_name(l), l + 1, want ? "is in" : "left", queue_len());
}

/* joiner: the host's PKT_STATUS: the queue as it stands */
static void queue_heard(const u8 *queue, int open)
{
	memcpy(g_queue_all, queue, NPL);
	g_queue_open = open;
	int pos = g_slot >= 0 && g_slot < NPL ? queue[g_slot] : 0, len = 0;
	for (int q = 0; q < NPL; q++) len = queue[q] > len ? queue[q] : len;
	g_queue_len = len;
	if (!g_queue_want || !spect_place(g_slot)) {
		g_queue_pos = 0;
		return;
	}
	if (pos && pos != g_queue_pos) {
		char t[CHAT_MAX];
		fmt(t, "In the queue to play: %d of %d. /spectate leaves it.", pos, len);
		chat_server(t);
		log_msg("net: in the queue to play: %d of %d", pos, len);
	}
	g_queue_pos = pos;
}

/* Statuses (status_icon.c): a joiner sends its own player's to the host, the host every player's
 * to every joiner; at once on a change, else every STATUS_MS (a lost one is put right then). With
 * them the queue to play (above) */
#define STATUS_MS 500
/* host: its scripts' music names to every PC (PKT_MUSIC) */
static void send_music(u32 now)
{
	u32 total = (u32)music_names_count();
	if (g_mode != NET_HOST || !total) return;
	for (int l = 1; l < NPL; l++) {
		Link *k = &g_link[l];
		if (!live(l)) continue;
		if (k->music_count != total) {   /* (new to it, or the host read more: a CustomLevels folder mounted) */
			k->music_count = total;
			k->music_rounds = 0;
			k->music_at = now - MUSIC_MS;
		}
		if (k->music_rounds >= MUSIC_ROUNDS || now - k->music_at < MUSIC_MS) continue;
		for (int from = 0; from < (int)total;) {
			PktMusic p;
			int before = from;
			head(&p.h, PKT_MUSIC);
			p.pad = 0;
			p.len = (u16)music_names_pack(&from, p.names, sizeof p.names);
			if (from == before) break;
			send_link(l, &p, (u32)__builtin_offsetof(PktMusic, names) + p.len);
		}
		k->music_rounds++;
		k->music_at = now;
	}
}

static void send_status(u32 now)
{
	static int sent = -1;
	static u32 sent_at;
	PktStatus p;
	u8 all[NPL], queue[NPL];

	if (g_mode == NET_JOIN) {
		int s = status_local() | (g_queue_want ? 0x100 : 0);
		if (!g_link[0].used || g_slot < 0 || g_slot >= NPL || (s == sent && now - sent_at < STATUS_MS)) return;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_STATUS);
		p.status[g_slot] = (u8)s;
		p.queue_want = g_queue_want != 0;
		send_to_host(&p, sizeof p);
		sent = s;
		sent_at = now;
		return;
	}
	all[0] = (u8)(g_dedicated ? STATUS_NONE : status_local());
	for (int q = 1; q < NPL; q++) all[q] = (u8)(g_link[q].used ? status_of(q) : STATUS_NONE);
	for (int q = 0; q < NPL; q++) queue[q] = (u8)queue_pos(q);
	u8 open = (u8)place_open();
	for (int l = 1; l < NPL; l++) {
		Link *k = &g_link[l];
		int same = open == k->open_sent;
		for (int q = 0; q < NPL; q++) same &= all[q] == k->status_sent[q] && queue[q] == k->queue_sent[q];
		if (!live(l) || (same && now - k->status_at < STATUS_MS)) continue;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_STATUS);
		memcpy(p.status, all, NPL);
		memcpy(p.queue, queue, NPL);
		p.queue_open = open;
		send_link(l, &p, sizeof p);
		memcpy(k->status_sent, all, NPL);
		memcpy(k->queue_sent, queue, NPL);
		k->open_sent = open;
		k->status_at = now;
	}
}

/* ---- Chat ---------------------------------------------------------------------------------- */

static void chat_send_queued(int l)
{
	Link *k = &g_link[l];
	PktChat p;
	u32 now = GetTickCount(), keep = 0;

	for (u32 i = 0; i < k->chat_out_n; i++)
		if (now - k->chat_out[i].at < CHAT_GIVE_UP_MS) k->chat_out[keep++] = k->chat_out[i];
	k->chat_out_n = keep;
	for (u32 i = 0; i < k->chat_out_n; i++) {
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_CHAT);
		p.stream = k->chat_stream;
		p.seq = k->chat_out[i].seq;
		p.from = k->chat_out[i].from;
		p.to = k->chat_out[i].to;
		str_cpy(p.text, sizeof p.text, k->chat_out[i].text);
		send_link(l, &p, sizeof p);
	}
	k->chat_sent_at = now;
}

static void chat_queue(int l, u32 from, u32 to, const char *text)
{
	Link *k = &g_link[l];
	if (k->chat_out_n == CHAT_QUEUE) {   /* the oldest is lost */
		memcpy(k->chat_out, k->chat_out + 1, sizeof k->chat_out[0] * (CHAT_QUEUE - 1));
		k->chat_out_n--;
	}
	k->chat_out[k->chat_out_n].seq = ++k->chat_seq;
	k->chat_out[k->chat_out_n].at = GetTickCount();
	k->chat_out[k->chat_out_n].from = from;
	k->chat_out[k->chat_out_n].to = to;
	str_cpy(k->chat_out[k->chat_out_n].text, CHAT_MAX, text);
	k->chat_out_n++;
	chat_send_queued(l);
}

/* Someone to talk to: a joiner in the lobby (host), the host answered (joiner), or a match */
static int chat_link(int l)
{
	if (!live(l)) return 0;
	if (g_state == S_RUN || g_state == S_WAIT || g_state == S_OVER || g_state == S_CATCHUP) return 1;
	return g_mode == NET_HOST ? g_state == S_LOBBY : g_host_heard;
}

int net_chat_send(const char *text)
{
	int sent = 0;
	if (g_mode == NET_OFF) return 0;
	for (int l = 0; l < NPL; l++)
		if (chat_link(l)) {
			chat_queue(l, (u32)g_slot, CHAT_ALL, text);
			sent = 1;
		}
	return sent;
}

/* A whisper: the host sends it straight to that joiner, a joiner to the host, who reads it if it's
 * for the host or passes it on to that joiner */
int net_chat_whisper(int to, const char *text)
{
	int l = g_mode == NET_HOST ? to : 0;
	if (g_mode == NET_OFF || to < 0 || to >= NPL || to == g_slot || l < 0 || l >= NPL || !chat_link(l)) return 0;
	if (g_mode == NET_HOST && gone(l)) return 0;
	chat_queue(l, (u32)g_slot, (u32)to, text);
	return 1;
}

static void chat_received(int l, const PktChat *p)
{
	Link *k = &g_link[l];
	PktChatAck a;
	char text[CHAT_MAX];

	if (p->stream != k->chat_in_stream) {
		k->chat_in_stream = p->stream;
		k->chat_in_seq = p->seq - 1;
	}
	if (p->seq == k->chat_in_seq + 1) {
		int who = g_mode == NET_HOST ? l : (int)p->from;
		memcpy(text, p->text, sizeof text);
		text[sizeof text - 1] = 0;
		clean_text(text, sizeof text);
		k->chat_in_seq = p->seq;
		if (p->to == CHAT_ADMIN) {
			if (g_mode == NET_HOST) admin_message(l, text);
			else if (p->from == CHAT_SERVER) admin_received(text);
		} else if (p->to == CHAT_VOTE) {
			if (g_mode == NET_HOST) vote_message(l, text);
		} else if (p->to == CHAT_NET) {   /* the host's own connection hiccuped ("The host's own connection") */
			if (g_mode == NET_JOIN && p->from == CHAT_SERVER) {
				g_host_note_at = GetTickCount() | 1;
				log_msg("net: the host says its own connection hiccuped (tick %d)", g_ticks);
			}
		} else if (g_mode == NET_JOIN && p->from == CHAT_SERVER) {
			chat_server(text);
		} else if (p->to != CHAT_ALL) {   /* a whisper: this PC's player's, or (host) a joiner's to pass on */
			if (who < 0 || who >= NPL || who == g_slot) {
			} else if ((int)p->to == g_slot) {
				chat_whisper_receive(who, text);
			} else if (g_mode == NET_HOST && p->to < NPL && (int)p->to != l && chat_link((int)p->to) && !gone((int)p->to)) {
				chat_queue((int)p->to, (u32)who, p->to, text);
			}
		} else if (who >= 0 && who < NPL && who != g_slot) {
			chat_receive(who, text);
			if (g_mode == NET_HOST)   /* to the other joiners */
				for (int o = 1; o < NPL; o++)
					if (o != l && chat_link(o)) chat_queue(o, (u32)who, CHAT_ALL, text);
		}
	}
	memset(&a, 0, sizeof a);
	head(&a.h, PKT_CHAT_ACK);
	a.stream = k->chat_in_stream;
	a.seq = k->chat_in_seq;
	send_link(l, &a, sizeof a);
}

/* "Name entered the game" / "Name left the game": the host's own screen, and every joiner's
 * (but the one leaving). A joiner says it of the host itself when the host goes. */
static void server_line(const char *name, const char *what)
{
	char t[CHAT_MAX];
	fmt(t, "%s %s", name, what);
	chat_server(t);
	if (g_mode != NET_HOST) return;
	for (int o = 1; o < NPL; o++)
		if (chat_link(o) && !gone(o)) chat_queue(o, CHAT_SERVER, CHAT_ALL, t);
}

/* "Name is ready": a player pressed F3 (or typed /ready) in the lobby or a warm-up, said to everyone
 * so it doesn't go unnoticed (user, 2026-11-26). Becoming not ready again isn't said. */
static void ready_said(int who)
{
	if (g_mode == NET_HOST) server_line(mp_name(who), "is ready");
}

/* This PC's player's new name (mp_names.c): the host says so to everyone; a joiner's new name
 * reaches the host in its next PKT_NAME, and the host says it then. Out of a network game only
 * this screen hears it. */
void net_name_changed(const char *before, const char *after)
{
	char what[CHAT_MAX];
	if (g_mode == NET_JOIN && g_link[0].used) return;
	fmt(what, "is now known as %s", after);
	server_line(before, what);
}

static void chat_acked(int l, const PktChatAck *a)
{
	Link *k = &g_link[l];
	u32 keep = 0;
	if (a->stream != k->chat_stream) return;
	for (u32 i = 0; i < k->chat_out_n; i++)
		if ((int)(k->chat_out[i].seq - a->seq) > 0) k->chat_out[keep++] = k->chat_out[i];
	k->chat_out_n = keep;
}

static void chat_resend_due(u32 now)
{
	for (int l = 0; l < NPL; l++)
		if (g_link[l].chat_out_n && now - g_link[l].chat_sent_at >= CHAT_RESEND_MS) {
			if (live(l)) chat_send_queued(l);
			else g_link[l].chat_out_n = 0;
		}
}

static void send_bye_to(int l)
{
	PktHead h;
	head(&h, PKT_BYE);
	for (int i = 0; i < 3; i++) send_link(l, &h, sizeof h);   /* UDP: one may be lost, and there's no next time */
}

/* host: addresses that asked for map or level0 data lately, players or not yet ("Joining stops when the
 * host goes"): they hear the goodbye too */
#define VISITORS        8
#define VISITOR_KEEP_MS 60000
static struct { SOCKADDR_IN a; u32 at; } g_visitor[VISITORS];

static void visitor_seen(const SOCKADDR_IN *a)
{
	u32 now = GetTickCount() | 1;
	int k = 0;
	for (int i = 0; i < VISITORS; i++) {
		if (g_visitor[i].at && g_visitor[i].a.addr == a->addr && g_visitor[i].a.port == a->port) {
			g_visitor[i].at = now;
			return;
		}
		if (!g_visitor[i].at || (g_visitor[k].at && (int)(g_visitor[i].at - g_visitor[k].at) < 0)) k = i;
	}
	g_visitor[k].a = *a;
	g_visitor[k].at = now;
}

/* host: goodbye to the visitors that aren't players (those get send_bye_to); forgets them */
static void visitors_bye(void)
{
	u32 now = GetTickCount(), n = 0;
	PktHead h;
	for (int i = 0; i < VISITORS; i++) {
		int l;
		if (!g_visitor[i].at) continue;
		/* (signed: at is the time | 1, so in the same even millisecond it's 1 ahead of now; 2026-11-21 lab test: unsigned,
		 * that read as 49 days old and the goodbye went nowhere about one time in three) */
		if (g_mode == NET_HOST && g_sock != INVALID_SOCKET && (int)(now - g_visitor[i].at) < VISITOR_KEEP_MS &&
		    ((l = link_of(&g_visitor[i].a)) < 0 || !live(l))) {
			head(&h, PKT_BYE);
			for (int k = 0; k < 3; k++) send_addr(&h, sizeof h, &g_visitor[i].a);
			n++;
		}
		g_visitor[i].at = 0;
	}
	if (n) log_msg("net: goodbye to %u PC(s) downloading from this host", n);
}

static void send_bye(void)
{
	int n = 0;
	for (int l = 0; l < NPL; l++)
		if (live(l)) send_bye_to(l), n++;
	if (n) log_msg("net: goodbye to %d %s", n, g_mode == NET_HOST ? "player(s)" : "host");
	visitors_bye();
}

/* Logs what differs on the peer; returns it (NETBAD_*) */
static u32 check_files(const char *who, const Compat *c)
{
	u32 bad = compat_problems(c);
	char v[17];

	for (u32 i = 0; i < NFILES; i++)
		if (c->files[i] != g_files[i])
			log_msg("net: %s differs on the %s (%08x there, %08x here): the games will come apart; use the same AE install on every PC",
			        g_file_names[i], who, c->files[i], g_files[i]);
	memcpy(v, c->version, 16);
	v[16] = 0;
	if (!str_ieq_n(v, ARKLITE_VERSION, 17))
		log_msg("net: the %s runs Arklite %s, this PC %s", who, v, ARKLITE_VERSION);
	if (bad & NETBAD_DLL)
		log_msg("net: Arklite's game code differs on the %s (%08x there, %08x here): use the same Arklite release or commit on "
		        "every PC (builds may differ in client-side files only)", who, c->dll, g_dll_hash);
	if (bad & NETBAD_MAP)
		log_msg("net: the map's files differ on the %s (%08x there, %08x here): copy the map's CustomLevels folder from one PC to the other",
		        who, c->map, g_map_hash);
	if (bad & NETBAD_PLAYERS)
		log_msg("net: player 2 is off on %s (Arklite.ini [players] p2=0)", players_enabled() ? who : "this PC");
	if (bad & NETBAD_MODS)
		log_msg("net: the mods' scripts (GameDataFolder\\IGMD\\global) differ on the %s (%08x there, %08x here): install the same mods on every PC",
		        who, c->mods, g_mods_hash);
	return bad;
}

static u32 check_start(const char *who, u32 start_tick, u32 state_hash, u32 fpu_cw, const Compat *c)
{
	u32 bad = check_files(who, c);
	if (start_tick != g_start_tick)
		log_msg("net: the level started at tick %d on the %s, %d here (start both the same way)", start_tick, who, g_start_tick);
	if (fpu_cw != g_start_fpu)
		log_msg("net: x87 control word %04x on the %s, %04x here (floats may round differently)", fpu_cw, who, g_start_fpu);
	if (state_hash != g_start_hash)
		log_msg("net: the level-start state differs from the %s's (%08x here, %08x there): not the same map, or started differently", who, g_start_hash, state_hash);
	else
		log_msg("net: level-start state matches the %s's (%08x)", who, state_hash);
	return bad;
}

/* The peer's game isn't this one, or the server is full (NETBAD_*): keep it out, and say why in
 * the log (once while it keeps trying) and on screen (net_hud) */
static void refuse(const char *who, u32 bad, const Compat *c)
{
	u32 now = GetTickCount();

	if (bad != g_problem || !g_problem_at || now - g_problem_at > LOST_MS) {
		if (bad == NETBAD_FULL)
			log_msg("net: %s", g_mode == NET_HOST ? "a player can't join: the server is full" : "the server is full");
		else if (bad == NETBAD_KICKED)
			log_msg("net: %s", g_mode == NET_HOST ? "a removed player was turned away" : g_kick_note[0] ? g_kick_note : "the server removed this PC");
		else if (bad == NETBAD_SPECTATE)
			log_msg("net: %s", g_mode == NET_HOST ? "a spectator was turned away: spectating needs rollback ([net] delay=0)" : "the server has input delay: spectating needs rollback");
		else if (bad == NETBAD_SLOT)
			log_msg("net: %s", g_slot_note);
		else
			log_msg("net: the %s's game isn't the same as this PC's, so they can't play together:", who);
		if (c) check_files(who, c);
		for (u32 bit = 1; bit <= NETBAD_LAST; bit <<= 1)
			if ((bad & bit) && bit != NETBAD_FULL && bit != NETBAD_KICKED && bit != NETBAD_SPECTATE && bit != NETBAD_SLOT) log_msg("net:   differs: %s", net_problem_text(bit));
	}
	g_problem = bad;
	g_problem_at = now ? now : 1;
	g_problem_hidden = 0;
}

static void start_match(void);

static void strip(u32 *rec)
{
	rec[0] &= ~7u;   /* escape, console, pausescreen: per PC */
	/* words 2-10 are floats (analogs 0-8; word 11 is Arklite's, see char_menu.c): a NaN, an infinity
	 * or an aim of 16384 units (256 radians) and more in one tick isn't anyone's mouse, and the game
	 * would carry it in every character it touches: nothing pressed there instead */
	for (int w = 2; w <= 10; w++)
		if ((rec[w] >> 23 & 0xff) >= 127 + 14) rec[w] = 0;
}

/* host: player p's PC stopped answering or left. From the first tick the host has no input of
 * p's for, p's inputs are "nothing pressed", made up by the host (fill_gone) and sent to the
 * other joiners like everyone's, so every PC runs p's player the same way, and from the next
 * input the host makes, its record says p has no character any more (players.c takes it out of
 * the game on every PC at that tick). */
static void mark_gone(int p, int left, const char *why, int said)
{
	if (gone(p)) return;
	g_gone |= 1u << p;
	if (left) g_left |= 1u << p;
	g_link[p].chat_out_n = 0;
	if (g_link[p].admin) g_link[p].adm_off = 1;   /* (back in, the console names it again; its PC is told, admin_frame) */
	g_link[p].admin = 0;
	if (g_off_from[p] > g_gen) g_off_from[p] = g_gen;
	log_msg("net: %s (player %d) %s; their player stands still from tick %d and is out of the game from tick %d", mp_name(p),
	        p + 1, why, g_have[p], g_gen);
	if (said) server_line(mp_name(p), "left the game");
}

/* host: the inputs of the gone and absent players, past the frame's ticks */
static void fill_gone(void)
{
	u32 to = g_ticks + g_delay + 12;
	for (int p = 1; p < (int)g_nplayers; p++) {
		if (!gone(p) && !absent(p)) continue;
		while (g_have[p] < to) {
			u32 t = g_have[p], slot = t % RING;
			memset(g_in[p][slot], 0, 0x30);
			g_in_at[p][slot] = t + 1;
			g_have[p]++;
		}
	}
}

/* host, "A slow player pays": a joiner's input the host decides (and plays) */
static int late_player(int p)
{
	return p >= 1 && p < (int)g_nplayers && p < PLS && g_link[p].used && !g_link[p].joining && !g_link[p].waiting && !gone(p) &&
	       !absent(p);
}

/* host, each running frame before its ticks (n of them): every joiner's inputs up to its deadline are here or decided */
static void late_decide(u32 n)
{
	for (int p = 1; p < (int)g_nplayers && p < PLS; p++) {
		u32 lag = 0, to = g_ticks + n, d;
		if (!late_player(p)) continue;
		for (int q = 1; q < (int)g_nplayers && q < PLS; q++)
			if (q != p && late_player(q) && late_lag(g_link[q].ping) > lag) lag = late_lag(g_link[q].ping);
		d = late_deadline(lag);
		if (to <= d) continue;
		to -= d;   /* (its ticks < to) */
		while (g_have[p] < to) {
			u32 t = g_have[p], slot = t % RING, *r = g_in[p][slot];
			if (g_in_at[p][slot] == t + 1) {   /* (came after a missing one) */
				g_have[p]++;
				g_dec_streak[p] = 0;
				continue;
			}
			/* the guess every PC ran (rb_fill_frames) */
			if (t) memcpy(r, g_in[p][(t - 1) % RING], 0x30);
			else memset(r, 0, 0x30);
			r[7] = r[8] = r[9] = r[10] = 0;
			r[11] &= ~PLAYERS_EMOTE_MASK;
			if (++g_dec_streak[p] > LATE_RELEASE) memset(r, 0, 11 * 4);   /* (a lost link or a frozen PC: it stands) */
			g_in_at[p][slot] = t + 1;
			g_dec_at[p][slot] = t + 1;
			g_dec_cmp[p][slot] = 0;
			g_have[p]++;
			g_dec_n[p]++;
			g_dec_level++;
		}
	}
}

/* Players p (from g_nplayers to n-1) are added to the session: their inputs exist from base[p]
 * (before it nothing pressed, as this PC ran them), and nobody plays them until the host's record
 * says so */
static void add_players(u32 n, const u32 *base)
{
	for (u32 q = g_nplayers; q < n; q++) {
		u32 b = base && base[q] <= g_ticks + RING ? base[q] : g_ticks;
		memset(g_in[q], 0, sizeof g_in[q]);
		memset(g_in_at[q], 0, sizeof g_in_at[q]);
		memset(g_pred[q], 0, sizeof g_pred[q]);
		g_base[q] = b;
		g_have[q] = b;
		for (int l = 0; l < NPL; l++) g_link[l].ack[q] = b;
		if ((int)q != g_slot) g_absent |= 1u << q;
		g_on_from[q] = g_off_from[q] = 0xffffffffu;
		log_msg("net: player %d added to the session at tick %d (inputs from tick %d)", q + 1, g_ticks, b);
	}
	g_nplayers = n;
}

/* Lost input packets (protocol 28, roadmap step 1 D, 2026-11-23). A lost PKT_INPUT was invisible: the next one
 * resends every input not acknowledged, so a loss only showed as a late input. Each PKT_INPUT now carries the
 * sender's count of them to that receiver (seq, per link and direction), and the receiver counts the gaps:
 * in_lost. A packet that comes after a later one fills its gap again (reordered, not lost); one more than 32
 * behind, or a duplicate past that window, can't be told apart and counts as come. A jump of more than 1000 either
 * way starts the count again without a loss (the other PC is new on this link, or a long silence). A damaged
 * packet (dropped before this) counts as lost. Each PKT_INPUT also carries what its sender counted of the
 * receiver's packets (rx_got, rx_lost), so each PC knows its loss both ways: in the 30 s log line and at the
 * level's end (loss_text), and in the lag-o-meter's red bars (lagometer_link). On the host each joiner is one link; a joiner
 * gets every player's inputs through the host, so its one link is the host's. Returns the packets newly lost. */
static u32 seq_note(Link *k, u32 seq)
{
	u32 d;
	if (!seq) return 0;
	if (!k->in_hi || seq - k->in_hi + 1000 > 2000) {   /* (seq within 1000 of in_hi either way, or not) */
		k->in_hi = seq;
		k->in_win = 1;
		k->in_got++;
		return 0;
	}
	if ((int)(seq - k->in_hi) > 0) {
		d = seq - k->in_hi;
		k->in_win = d >= 32 ? 1 : k->in_win << d | 1;
		k->in_hi = seq;
		k->in_got++;
		k->in_lost += d - 1;
		return d - 1;
	}
	d = k->in_hi - seq;
	if (d < 32) {
		if (k->in_win >> d & 1) return 0;   /* a duplicate */
		k->in_win |= 1u << d;
	}
	k->in_got++;   /* late: it was counted lost */
	if (k->in_lost) k->in_lost--;
	return 0;
}

/* "Lost input packets": each link's PKT_INPUTs lost each way, since the last call (since: 1) or the level's start
 * (0). The other PC's counts start again at its own level start, which can come after ours: then all of them. */
static void loss_text(char *out, u32 size, int since)
{
	out[0] = 0;
	for (int l = 0; l < NPL; l++) {
		Link *k = &g_link[l];
		char one[112];
		u32 g = k->in_got, n = k->in_lost, tg = k->their_got, tl = k->their_lost;
		if (!live(l) || (!g && !n && !tg && !tl)) continue;
		if (since) {
			g = g >= k->log_got ? g - k->log_got : g;
			n = n >= k->log_lost ? n - k->log_lost : 0;   /* (a late packet takes a loss back) */
			tg = tg >= k->log_tgot ? tg - k->log_tgot : tg;
			tl = tl >= k->log_tlost ? tl - k->log_tlost : tl;
			k->log_got = k->in_got;
			k->log_lost = k->in_lost;
			k->log_tgot = k->their_got;
			k->log_tlost = k->their_lost;
		}
		fmt(one, "%splayer %d: %u of %u from it, %u of %u to it", out[0] ? "; " : "", g_mode == NET_HOST ? l + 1 : 1,
		    n, g + n, tl, tg + tl);
		if (str_len(out) + str_len(one) < size) str_cpy(out + str_len(out), size - str_len(out), one);
	}
}

/* A PKT_INPUT came: 0 if it's damaged (dropped). Counted as come in any state ("Lost input packets": one that
 * comes while this PC isn't running the match yet, or any more, isn't taken, but it isn't lost either) */
static int input_arrived(int l, const u8 *b, u32 size, PktInput *p, const u8 **data)
{
	Link *k = &g_link[l];
	u32 lost;
	int loss;
	if (!input_unpack(b, size, p, data, &loss)) return 0;   /* ("Compact input packets") */
	if (input_wire_sum(b, size) != p->sum) {   /* "Damaged input packets" */
		if (g_bad_input_packets++ < 8)
			log_msg("net: a damaged input packet from %s (player %d, %u bytes, its sum %08x, its bytes' %08x): dropped, the next one "
			        "resends its inputs", g_mode == NET_HOST ? mp_name(l) : "the host", l + 1, size, p->sum, input_wire_sum(b, size));
		return 0;
	}
	lost = seq_note(k, p->seq);
	if (loss) {   /* (in every 8th packet) */
		k->their_got = p->rx_got;
		k->their_lost = p->rx_lost;
	}
	if (g_rb_started) lagometer_link(lost);
	return 1;
}

/* joiner, "A slow player pays": the host decided its player's ticks first.. (its late inputs): they're its inputs now. One
 * it ran otherwise sends its game back (rolling_frame: g_own_bad); one not made yet stays as the host has it (make_input) */
static void own_decided(u32 first, u32 count, u32 (*recs)[12])
{
	for (u32 j = 0; j < count; j++) {
		u32 t = first + j, slot = t % RING;
		if (t < g_own_conf || t >= g_ticks + RING - 8) continue;
		if (t + RING - 8 < g_gen) {
			if (!g_own_lost++)
				log_msg("net: the host's decision of this PC's input of tick %d came after the ring moved on (now %d): this game "
				        "may come apart", t, g_ticks);
			continue;
		}
		strip(recs[j]);
		if (g_own_dec[slot] == t + 1) continue;   /* (had it: a packet sent again) */
		g_own_dec[slot] = t + 1;
		if (t >= g_gen) {   /* (not made yet: a PC that stood still) */
			memcpy(g_in[g_slot][slot], recs[j], 0x30);
			continue;
		}
		if (rec_same(g_in[g_slot][slot], recs[j])) continue;
		memcpy(g_in[g_slot][slot], recs[j], 0x30);
		g_own_fixed++;
		g_own_level_fixed++;
		if (t < g_ticks && t < g_own_bad) g_own_bad = t;
	}
}

static void on_input(int l, const u8 *b, u32 size)
{
	static PktInput pk;
	const PktInput *p = &pk;
	Link *k = &g_link[l];
	const u8 *data, *end = b + size;
	u32 now = GetTickCount();

	if (!input_arrived(l, b, size, &pk, &data)) return;
	for (int q = 0; q < NPL && q < (int)g_nplayers; q++) {
		if (p->ack[q] > k->ack[q] && p->ack[q] <= have_of(q)) k->ack[q] = p->ack[q];
		if (g_mode == NET_HOST && p->ack[q] >= g_base[q]) k->knows |= 1u << q;
	}
	/* a spectator's PC, or a joining one before it's in: how far it runs (its own place's
	 * acknowledgement; send_inputs). (Its stream's oldest part alone moved too slowly once
	 * send_inputs split the share: a joiner that hitched could stay out.) */
	if (g_mode == NET_HOST && (spect_place(l) || (absent(l) && k->joining == 2)) && p->ack[l] > k->spect_gen &&
	    p->ack[l] <= g_ticks + RING)
		k->spect_gen = p->ack[l];
	k->adv = p->adv > RING ? RING : p->adv < -RING ? -RING : p->adv;
	k->adv_known = 1;
	if ((int)(p->stamp - k->stamp) > 0 || !k->stamp) {
		k->stamp = p->stamp;
		k->stamp_at = now;
	}
	if (p->echo) {
		u32 rtt = now - p->echo - p->held;
		if (rtt < 10000) {
			k->ping = (int)rtt;
			k->ping_sum += rtt;
			k->ping_n++;
			if (rtt > k->ping_max) k->ping_max = rtt;
			/* (one sent before this PC's game stopped counts the stop as ping: a 3 s hitch's 3078 ms made the controls
			 * lag 500 ms for 13 s after, its chat saying the ping was high; 2026-12-04 lab, FRZ3, WF4) */
			if (g_mode == NET_JOIN && l == 0 && (!g_stall_at || (int)(p->echo - g_stall_at) >= 0)) ping_hi_note(rtt, now);
			/* (the host's witness: the round trip up to the receive before this one, which it came after: a long frame of the
			 * host's own, under STALL_MS (a rollback's re-run ticks on a slow PC), isn't its connection; 2026-12-10 W5) */
			if (g_mode == NET_HOST && l > 0 && (!g_stall_at || (int)(p->echo - g_stall_at) >= 0))
				hl_note(l, g_recv_prev && (int)(g_recv_prev - p->echo - p->held) > 0 ? g_recv_prev - p->echo - p->held : 0, now);
		}
	}
	if (g_mode == NET_JOIN) {
		u32 news, all;
		if (p->nplayers > g_nplayers && p->nplayers <= PLS) add_players(p->nplayers, p->base);
		all = ((1u << g_nplayers) - 1) & ~(1u << g_slot);
		news = p->gone & ~g_gone & all;
		for (int q = 0; q < NPL; q++) {
			g_peer_ping[q] = p->ping[q] == 0xffff ? -1 : p->ping[q];
			if (news >> q & 1) log_msg("net: the host says %s (player %d) %s; their player is out of the game", mp_name(q), q + 1,
			                           p->left >> q & 1 ? "left" : "stopped answering");
		}
		g_gone = p->gone & all;   /* (one who comes back joins again: no longer gone) */
		g_oos_heard = p->oos & ~(1u << g_slot);
		g_left = p->left & g_gone;
		g_absent = p->absent & all;
	}
	for (u32 i = 0; i < p->nstreams; i++) {
		const Stream *st = (const Stream *)data;
		static u32 recs[MAX_SEND][12];
		int q;
		if (data + sizeof *st > end) return;
		data += sizeof *st;
		if (st->count > MAX_SEND || st->slot >= NPL) return;
		for (u32 j = 0; j < st->count; j++) {   /* "Inputs as changes" */
			if (j) memcpy(recs[j], recs[j - 1], 0x30);
			else memset(recs[0], 0, 0x30);
			if (!(data = rec_get(data, end, recs[j]))) return;
		}
		q = st->slot;
		/* joining: its own inputs before it's in only tell how far it is */
		if (g_mode == NET_HOST && q == l && absent(q) && k->joining == 2 && st->first <= k->spect_gen &&
		    st->first + st->count > k->spect_gen)
			k->spect_gen = st->first + st->count;
		/* the host takes only the joiner's own player from it, and none of a gone or absent one's */
		if (g_mode == NET_JOIN && q == g_slot && ROLLING && !spect_place(g_slot)) {   /* the host's decisions ("A slow player pays") */
			own_decided(st->first, st->count, recs);
			continue;
		}
		if (remote(q) && (g_mode == NET_JOIN || (q == l && !gone(q) && !absent(q)))) {
			u32 had = g_have[q];
			for (u32 j = 0; j < st->count; j++) {
				u32 t = st->first + j, slot = t % RING;
				if (t < g_have[q] && g_mode == NET_HOST && g_dec_at[q][slot] == t + 1 && !g_dec_cmp[q][slot] &&
				    t + RING - 8 >= g_have[q]) {   /* came after the host decided it: was it the same? (the log's) */
					u32 r[12];
					memcpy(r, recs[j], 0x30);
					strip(r);
					g_dec_cmp[q][slot] = 1;
					if (!rec_same(r, g_in[q][slot])) g_dec_diff[q]++, g_dec_level_diff++;
				}
				if (g_mode == NET_HOST && t + 1 > k->real_hi && t < g_ticks + RING) k->real_hi = t + 1;   /* (its time sync) */
				if (t < g_have[q] || t >= g_ticks + RING - 8) continue;
				memcpy(g_in[q][slot], recs[j], 0x30);
				strip(g_in[q][slot]);
				g_in_at[q][slot] = t + 1;
			}
			while (g_in_at[q][g_have[q] % RING] == g_have[q] + 1) g_have[q]++;
			if (g_mode == NET_HOST && g_have[q] != had) g_dec_streak[q] = 0;
			{   /* (one sample a player: its newest stream, the last of its two) */
				const Stream *nx = (const Stream *)data;
				int more = (const u8 *)(nx + 1) <= end && nx->slot == st->slot;
				if (st->count && g_rb_started && !more) lagometer_packet(q, (int)g_ticks - (int)(st->first + st->count - 1));
			}
		}
	}
	/* "A slow player pays": the host's word on this PC's own player (its decisions below it came, in this packet or
	 * before), and how far this PC has it (the host sends its decisions from there) */
	if (g_mode == NET_JOIN && l == 0 && p->ack[g_slot] > g_own_conf_in) g_own_conf_in = p->ack[g_slot];
	if (g_mode == NET_HOST && p->own_conf > k->own_ack && p->own_conf <= g_have[l]) k->own_ack = p->own_conf;
	if (g_mode == NET_JOIN && l == 0) g_rs_floor = p->rs_floor;   /* (which checkpoints to keep: the host's say) */
	if (g_mode == NET_JOIN && l == 0 && p->rs_gen > g_rs_gen && !g_rs_want) {   /* the host resynced ("Resync") */
		g_rs_want = 1;
		g_rs_want_gen = p->rs_gen;
		g_rs_want_tick = p->rs_tick;
		g_rs_want_secs = p->rs_secs;
	}
	if (p->hash_tick && !(p->hash_tick % HASH_EVERY)) {
		u32 slot = (p->hash_tick / HASH_EVERY) % HASH_SLOTS;
		if (k->theirs[slot].tick != p->hash_tick || k->theirs[slot].gen != p->rs_gen) {
			k->theirs[slot].tick = p->hash_tick;
			k->theirs[slot].hash = p->hash;
			k->theirs[slot].gen = p->rs_gen;
			compare_hash(l, slot);
		}
	}
}

/* ---- Map download ------------------------------------------------------------------------- *
 * A joiner whose map's files differ from the host's (only NETBAD_MAP, on a custom level) gets
 * them from the host. The host's LOBBY refusal says it can send them (map_offer); the joiner
 * reloads the level (ONrGame_StartLevel), and its level load (0x5059d0) shows Oni's loading
 * popup (dialog 0x9b "Progress", window *0x5ed2f4: "Loading..." label, progress bar 100 at
 * 30,65 290x15, in a 350x150 box) and then opens the level's files (TMrLevel_Load 0x4217d0,
 * called at 0x505a7c with ECX the level). Arklite's call there first downloads the files:
 *   1. MAP_LIST_REQ / MAP_LIST: the host's list of the folder's files (path below the folder,
 *      size, hash of the bytes), MAP_LIST_PAGE at a time.
 *   2. The files missing here or with another size or hash are fetched in MAP_CHUNK pieces:
 *      MAP_REQ asks for up to MAP_REQ_MAX pieces, the host answers each with MAP_DATA. The joiner
 *      keeps `win` pieces asked for at once, asks again for one not here after DL_RTO_MS, halves
 *      the window when that happens and widens it while pieces keep coming.
 *   3. Each file goes to GameDataFolder\CustomLevels.download\<folder>\ and is checked against
 *      the host's hash; when all are here, the files they replace and the files the host doesn't
 *      have are moved to GameDataFolder\CustomLevels.backup\<folder>\ (outside CustomLevels, so
 *      Custom Game doesn't list them), the new ones into the folder, and the level is mounted
 *      again (its .dat names may have changed) before the engine opens it.
 * Under the progress bar two lines say "Downloading (left/total)", left = files still to
 * download, total = the files the map has, and "1.2MB of 3.4MB (1.23 MB/s)" for the file
 * coming in (B, KB or MB by that file's size; the speed's unit by the speed); the bar shows that
 * file. Esc cancels. A cancelled or failed download isn't tried again for that level until Oni
 * restarts: the lobby says the map differs, as before. Windows messages are handled meanwhile,
 * so the window doesn't hang. The host serves files only from the level it's on.
 * A joiner without the map's folder at all downloads it the same way from the menu, before the
 * level starts (net_map_fetch, from Join's Play), into CustomLevels\<folder>\.
 * MAP_LIST names the host's folder. Every custom map is level 31 here, so a host on another map
 * than the one asked about (restarted on it, or another Oni at its address) would have its files
 * put in the wrong folder: they're taken only for the folder asked about, and the joiner gets
 * the host's map in its own folder instead (map_fetch_into) and mounts that one. */
#define MAP_PATH        112
#define L0_SET          0x10000u     /* MAP_LIST_REQ / MAP_REQ "level" for the host's level0 pair (see "level0 download") */
#define L0_SIG          0x10001u     /* ...for the pair's block lists (see "level0 sync") */
#define L0_BASES        0x10002u     /* ...for the pairs the host can make a level0 patch from (see "level0 patches") */
#define MODS_SET        0x10003u     /* ...for the host's global scripts (see "Mods' scripts download") */
#define L0_PATCH        0x10010u     /* ...+ one's index in that list: the patches from it */
#define L0P_ASK_MS      3000         /* a joiner's wait for the L0_BASES list (an older host never answers) */
#define L0P_WAIT_MS     120000       /* ...and for the host to make the patches */
#define MAP_LIST_PAGE   11           /* (with the folder name the list stays under the 1500-byte MTU) */
#define L0P_BASES       MAP_LIST_PAGE  /* bases listed at most: one page */
#define MAP_MAX_FILES   512
#define MAP_CHUNK       1400
#define MAP_REQ_MAX     32           /* pieces per request */
#define DL_SLOTS        1024         /* request times, by piece */
#define DL_WINDOW_MIN   16
#define DL_WINDOW_MAX   768
#define DL_RTO_MS       400
#define DL_DRAW_MS      33
#define VK_ESCAPE       0x1b

typedef struct { char path[MAP_PATH]; u32 size, hash; } MapFile;
typedef struct { PktHead h; u32 level, first; } PktMapListReq;
/* folder: the host's map folder in CustomLevels ("" for level0's lists): the joiner takes the
 * files only for the folder it asked about (see map_download_to) */
typedef struct { PktHead h; u32 level, map, total, first, count; char folder[64]; MapFile f[MAP_LIST_PAGE]; } PktMapList;
typedef struct { PktHead h; u32 level, file, chunk, count; } PktMapReq;
typedef struct { PktHead h; u32 level, file, chunk, size; } PktMapData;   /* size bytes follow */

#define ONgLoadingDialog        (*(WMtWindow **)0x5ed2f4)
#define LDcMessage_Progress     0x2e         /* the dialog passes it to the bar: p1 = percent */
#define M3rFrame_Begin          ((void (ONI_FC *)(u32))0x41ab00)
#define WMrDisplay              ((void (*)(void))0x476140)
#define M3rFrame_End            ((void (*)(void))0x41ad00)
#define TMrLevel_Load           ((u16 (ONI_FC *)(u32, u32))0x4217d0)
#define ONcLevelLoad_TMCall     0x505a7c

/* Every file below dir, walked as hash_tree does: its path below dir, size and hash. 0 when there
 * are too many or a path is too long to send */
static int list_tree(const char *dir, const char *rel, int depth, MapFile *out, u32 *n)
{
	WIN32_FIND_DATAA fd;
	char path[1024], sub[1024];
	HANDLE f;
	int ok = 1;

	if (depth > 8 || str_len(dir) + str_len(rel) + 2 >= MAX_PATH) return 0;
	fmt(path, "%s%s*", dir, rel);
	f = FindFirstFileA(path, &fd);
	if (f == INVALID_HANDLE_VALUE) return 1;
	do {
		if (fd.cFileName[0] == '.' && (!fd.cFileName[1] || (fd.cFileName[1] == '.' && !fd.cFileName[2]))) continue;
		fmt(sub, "%s%s", rel, fd.cFileName);
		if (str_len(dir) + str_len(sub) + 2 >= MAX_PATH) { ok = 0; continue; }
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			fmt(path, "%s\\", sub);
			ok &= list_tree(dir, path, depth + 1, out, n);
			continue;
		}
		if (*n == MAP_MAX_FILES || str_len(sub) >= MAP_PATH) { ok = 0; continue; }
		MapFile *m = &out[(*n)++];
		str_cpy(m->path, MAP_PATH, sub);
		m->size = fd.nFileSizeLow;
		fmt(path, "%s%s", dir, sub);
		m->hash = hash_file(path);
	} while (FindNextFileA(f, &fd));
	FindClose(f);
	return ok;
}

static void send_to(const void *p, u32 n, const SOCKADDR_IN *to)
{
	SOCKADDR_IN via = *to;
	put_key(p, to);
	if (g_mode == NET_JOIN) helper_route_out(g_sock, &via.addr, &via.port);   /* (see send_addr) */
	if (sendto(g_sock, p, n, 0, &via, sizeof via) >= 0) g_npackets_sent++;   /* a full buffer: asked again */
}

/* -- The host's side -- */

static MapFile *g_serve;
static u32 g_nserve, g_serve_level, g_serve_map;
static int g_serve_ok;
static HANDLE g_serve_file = INVALID_HANDLE_VALUE;
static u32 g_serve_index;

/* The level's files can be sent (a custom level, listed once per level and version) */
static int map_can_serve(void)
{
	const char *dir = custom_game_level_dir(g_level);

	if (!dir) return 0;
	if (!g_serve) g_serve = VirtualAlloc(0, MAP_MAX_FILES * sizeof(MapFile), 0x3000, 4);
	if (!g_serve) return 0;
	if (g_serve_level != g_level || g_serve_map != g_map_hash) {
		if (g_serve_file != INVALID_HANDLE_VALUE) CloseHandle(g_serve_file);
		g_serve_file = INVALID_HANDLE_VALUE;
		g_nserve = 0;
		g_serve_ok = list_tree(dir, "", 0, g_serve, &g_nserve);
		g_serve_level = g_level;
		g_serve_map = g_map_hash;
		log_msg("net: map download: %d files in %s%s", g_nserve, dir,
		        g_serve_ok ? "" : " (too many files or a path too long: joiners can't download it)");
	}
	return g_serve_ok;
}

/* The pieces q asks for of a file of size bytes open in f, each in a MAP_DATA (level as asked) */
static void send_chunks(HANDLE f, u32 size, const PktMapReq *q, const SOCKADDR_IN *to)
{
	static u8 data[MAP_REQ_MAX * MAP_CHUNK], out[sizeof(PktMapData) + MAP_CHUNK];
	PktMapData *p = (PktMapData *)out;
	u32 off, len, got = 0;

	if (q->chunk >= (size + MAP_CHUNK - 1) / MAP_CHUNK) return;
	off = q->chunk * MAP_CHUNK;
	len = q->count * MAP_CHUNK;
	if (len > size - off) len = size - off;
	SetFilePointer(f, (int)off, 0, 0 /* FILE_BEGIN */);
	if (!ReadFile(f, data, len, &got, 0)) return;
	for (u32 k = 0; k * MAP_CHUNK < got; k++) {
		u32 n = got - k * MAP_CHUNK;
		if (n > MAP_CHUNK) n = MAP_CHUNK;
		head(&p->h, PKT_MAP_DATA);
		p->level = q->level;
		p->file = q->file;
		p->chunk = q->chunk + k;
		p->size = n;
		memcpy(out + sizeof *p, data + k * MAP_CHUNK, n);
		send_to(out, sizeof *p + n, to);
	}
}

/* ---- level0 download ------------------------------------------------------------------------ *
 * level0 is one big file pair every PC must have the same of (an AE install whose XML patches
 * didn't run has another, see docs "Fresh Linux install refused by the host"). A joiner refused
 * for level0 alone uses the host's pair from AE\cache\<dat hash>-<raw hash>\ (level0_swap.c); when
 * it isn't there, it gets it from the host the way a map comes (map_download_to, the "level"
 * L0_SET in the requests): the host lists its two files (the pair it runs: GameDataFolder's, or
 * the cache copy it switched to itself) with the hashes it compares, and sends them in pieces;
 * the joiner reloads the level, downloads them in the loading popup into the cache folder (about
 * 172 MB once, then kept), and the same load swaps level 0 to them. */
static char g_l0_active[64];           /* the cache folder of the level0 this PC switched to ("": GameDataFolder's) */
static HANDLE g_l0_file = INVALID_HANDLE_VALUE;
static u32 g_l0_file_index = 0xffffffffu;

static void l0_serve(const u8 *buf, u32 n, const SOCKADDR_IN *to)
{
	static const char *const names[2] = { "level0_Final.dat", "level0_Final.raw" };
	static MapFile files[2];
	static char dir[64];
	const PktHead *h = (const PktHead *)buf;
	char path[160];

	if (!files[0].size || !str_ieq_n(dir, g_l0_active[0] ? g_l0_active : "GameDataFolder", sizeof dir)) {
		str_cpy(dir, sizeof dir, g_l0_active[0] ? g_l0_active : "GameDataFolder");
		if (g_l0_file != INVALID_HANDLE_VALUE) CloseHandle(g_l0_file);
		g_l0_file = INVALID_HANDLE_VALUE;
		g_l0_file_index = 0xffffffffu;
		for (int i = 0; i < 2; i++) {
			WIN32_FIND_DATAA fd;
			HANDLE f;
			fmt(path, "%s\\%s", dir, names[i]);
			str_cpy(files[i].path, MAP_PATH, names[i]);
			files[i].hash = g_files[2 + i];   /* what the handshake compares */
			files[i].size = 0;
			if ((f = FindFirstFileA(path, &fd)) != INVALID_HANDLE_VALUE) {
				files[i].size = fd.nFileSizeLow;
				FindClose(f);
			}
		}
	}
	if (!files[0].size || !files[1].size) return;
	if (h->type == PKT_MAP_LIST_REQ && n >= sizeof(PktMapListReq)) {
		const PktMapListReq *q = (const PktMapListReq *)buf;
		static u32 last_log;
		PktMapList p;
		if (!q->first && GetTickCount() - last_log > LOST_MS) {
			const u8 *ip = (const u8 *)&to->addr;
			log_msg("net: %d.%d.%d.%d:%d is downloading this PC's level0 (%s)", ip[0], ip[1], ip[2], ip[3], ntohs(to->port), dir);
			last_log = GetTickCount();
		}
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_MAP_LIST);
		p.level = L0_SET;
		p.total = 2;
		p.first = q->first;
		for (u32 i = q->first; i < 2 && p.count < MAP_LIST_PAGE; i++) p.f[p.count++] = files[i];
		send_to(&p, sizeof p, to);
	} else if (h->type == PKT_MAP_REQ && n >= sizeof(PktMapReq)) {
		const PktMapReq *q = (const PktMapReq *)buf;
		if (q->file >= 2 || !q->count || q->count > MAP_REQ_MAX) return;
		if (g_l0_file == INVALID_HANDLE_VALUE || g_l0_file_index != q->file) {
			if (g_l0_file != INVALID_HANDLE_VALUE) CloseHandle(g_l0_file);
			fmt(path, "%s\\%s", dir, names[q->file]);
			g_l0_file = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
			g_l0_file_index = q->file;
			if (g_l0_file == INVALID_HANDLE_VALUE) log_msg("net: level0 download: can't open %s", path);
		}
		if (g_l0_file != INVALID_HANDLE_VALUE) send_chunks(g_l0_file, files[q->file].size, q, to);
	}
}

/* ---- level0 sync: only the differences ---------------------------------------------------- *
 * Two level0 versions share most of their bytes (a mod adds or changes some instances; the .raw's
 * textures and sounds mostly stay, though at other offsets). So the joiner gets the host's pair
 * the zsync way: the host lists, for each file, a weak rolling checksum and a strong one of each
 * ZS block (L0_SIG: two "files" in memory, block lists, sent like a map's files); the joiner rolls
 * over its own level0 files (GameDataFolder's and every version in AE\\cache) looking for those
 * blocks at any offset, copies the ones it has, and asks for the rest as byte ranges (PKT_L0_REQ,
 * up to ZS_PAIRS ranges of at most MAP_CHUNK bytes; PKT_L0_DATA each). The whole files' hashes are
 * checked at the end; anything going wrong falls back to the full download (L0_SET).
 * Measured 2026-11-08 on a modded level0 (12.1 + 185.5 MB) against the stock one: 128-byte blocks
 * leave 4.1 MB of the .dat to download (its offsets into the .raw change everywhere, so bigger
 * blocks rarely match), 1 KB blocks 28.7 MB of the .raw, the lists 2.2 MB: about 35 MB, not 197. */
#define ZS_MAGIC        0x535a4b41u  /* "AKZS" */
#define ZS_PAIRS        32
typedef struct { u32 magic, block, size, nblocks; } ZsHead;   /* then nblocks x {weak, strong} */
typedef struct { u32 off; u16 len, pad; } ZsRange;
typedef struct { PktHead h; u32 file, count; ZsRange r[ZS_PAIRS]; } PktL0Req;
typedef struct { PktHead h; u32 file, off, size; } PktL0Data;   /* size bytes follow */
static const u32 g_zs_block[2] = { 128, 1024 };   /* .dat, .raw */
static const char *const g_l0_names[2] = { "level0_Final.dat", "level0_Final.raw" };

/* rsync's weak checksum of n bytes: (a & 0xffff) | b << 16, rolled one byte on by zs_roll */
static void zs_weak(const u8 *p, u32 n, u32 *a, u32 *b)
{
	u32 x = 0, y = 0;
	for (u32 i = 0; i < n; i++) { x += p[i]; y += x; }
	*a = x;
	*b = y;
}

static u32 zs_strong(const u8 *p, u32 n)
{
	u32 h = 0x811c9dc5u;
	for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 0x01000193u;
	return h ? h : 1;
}

/* the host's block lists, made on a thread of their own (197 MB read and hashed) */
static struct {
	volatile int state;                /* 0 none, 1 making, 2 ready, -1 failed */
	char dir[64];                      /* of the pair they're for */
	u8 *list[2];
	u32 size[2], hash[2];
} g_zs;

/* The block list of the file at path, read through buf (1 MB); its size in *size and, when hash
 * isn't 0, the file's hash_file in *hash. 0 when it can't be read */
static u8 *zs_list_file(const char *path, u32 block, u8 *buf, u32 *size, u32 *hash)
{
	u32 got, total, k = 0, h = 0x811c9dc5u;
	HANDLE f = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	ZsHead *z;

	if (f == INVALID_HANDLE_VALUE) return 0;
	total = GetFileSize(f, 0);
	*size = sizeof(ZsHead) + (total + block - 1) / block * 8;
	if (!(z = VirtualAlloc(0, *size, 0x3000, 4))) { CloseHandle(f); return 0; }
	z->magic = ZS_MAGIC;
	z->block = block;
	z->size = total;
	z->nblocks = (total + block - 1) / block;
	u32 *e = (u32 *)(z + 1);
	while (ReadFile(f, buf, 1 << 20, &got, 0) && got) {   /* (1 MB holds whole blocks) */
		if (hash) h = hash_words(h, buf, got);           /* (hash_file reads 1 MB at a time too) */
		for (u32 off = 0; off < got && k < z->nblocks; off += block, k++) {
			u32 n = got - off < block ? got - off : block, a, b;
			zs_weak(buf + off, n, &a, &b);
			e[2 * k] = (a & 0xffff) | b << 16;
			e[2 * k + 1] = zs_strong(buf + off, n);
		}
	}
	CloseHandle(f);
	if (k != z->nblocks) { VirtualFree(z, 0, 0x8000); return 0; }
	if (hash) *hash = h;
	return (u8 *)z;
}

static u32 WINAPI zs_make(void *unused)
{
	u8 *buf = VirtualAlloc(0, 1 << 20, 0x3000, 4);
	int ok = buf != 0;
	for (int i = 0; i < 2 && ok; i++) {
		char path[160];
		fmt(path, "%s\\%s", g_zs.dir, g_l0_names[i]);
		if (!(g_zs.list[i] = zs_list_file(path, g_zs_block[i], buf, &g_zs.size[i], 0))) { ok = 0; break; }
		g_zs.hash[i] = hash_words(0x811c9dc5u, g_zs.list[i], g_zs.size[i]);   /* = hash_file of it */
	}
	if (buf) VirtualFree(buf, 0, 0x8000);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	g_zs.state = ok ? 2 : -1;
	return 0;
}

/* 1: the block lists of the pair in dir are ready; else they're being made (asked again) */
static int zs_ready(const char *dir)
{
	if (g_zs.state == 1) return 0;
	if (g_zs.state != 0 && str_ieq_n(g_zs.dir, dir, sizeof g_zs.dir)) return g_zs.state == 2;
	for (int i = 0; i < 2; i++)
		if (g_zs.list[i]) VirtualFree(g_zs.list[i], 0, 0x8000), g_zs.list[i] = 0;
	str_cpy(g_zs.dir, sizeof g_zs.dir, dir);
	g_zs.state = 1;
	if (!CreateThread(0, 0, zs_make, 0, 0, 0)) g_zs.state = -1;
	else log_msg("net: level0 sync: making the block lists of %s for a joiner", dir);
	return 0;
}

/* L0_SIG: the two block lists, as files */
static void zs_serve(const u8 *buf, u32 n, const SOCKADDR_IN *to, const char *dir)
{
	const PktHead *h = (const PktHead *)buf;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	if (!zs_ready(dir)) return;   /* the joiner asks again (it waits up to LOST_MS) */
	if (h->type == PKT_MAP_LIST_REQ && n >= sizeof(PktMapListReq)) {
		const PktMapListReq *q = (const PktMapListReq *)buf;
		PktMapList p;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_MAP_LIST);
		p.level = L0_SIG;
		p.total = 2;
		p.first = q->first;
		for (u32 i = q->first; i < 2 && p.count < MAP_LIST_PAGE; i++, p.count++) {
			fmt(p.f[p.count].path, "%s.zs", g_l0_names[i]);
			p.f[p.count].size = g_zs.size[i];
			p.f[p.count].hash = g_zs.hash[i];
		}
		send_to(&p, sizeof p, to);
	} else if (h->type == PKT_MAP_REQ && n >= sizeof(PktMapReq)) {
		static u8 out[sizeof(PktMapData) + MAP_CHUNK];
		const PktMapReq *q = (const PktMapReq *)buf;
		PktMapData *p = (PktMapData *)out;
		if (q->file >= 2 || !q->count || q->count > MAP_REQ_MAX) return;
		for (u32 c = q->chunk; c < q->chunk + q->count && c * MAP_CHUNK < g_zs.size[q->file]; c++) {
			u32 left = g_zs.size[q->file] - c * MAP_CHUNK;
			head(&p->h, PKT_MAP_DATA);
			p->level = L0_SIG;
			p->file = q->file;
			p->chunk = c;
			p->size = left < MAP_CHUNK ? left : MAP_CHUNK;
			memcpy(out + sizeof *p, g_zs.list[q->file] + c * MAP_CHUNK, p->size);
			send_to(out, sizeof *p + p->size, to);
		}
	}
}

/* PKT_L0_REQ: byte ranges of the pair this PC runs */
static void zs_serve_ranges(const PktL0Req *q, const SOCKADDR_IN *to)
{
	static u8 out[sizeof(PktL0Data) + MAP_CHUNK];
	PktL0Data *p = (PktL0Data *)out;
	char path[160];
	const char *dir = g_l0_active[0] ? g_l0_active : "GameDataFolder";
	u32 size, got;

	if (q->file >= 2 || q->count > ZS_PAIRS) return;
	if (g_l0_file == INVALID_HANDLE_VALUE || g_l0_file_index != q->file) {
		if (g_l0_file != INVALID_HANDLE_VALUE) CloseHandle(g_l0_file);
		fmt(path, "%s\\%s", dir, g_l0_names[q->file]);
		g_l0_file = CreateFileA(path, 0x80000000, 3, 0, 3, 0x80, 0);
		g_l0_file_index = q->file;
	}
	if (g_l0_file == INVALID_HANDLE_VALUE) return;
	size = GetFileSize(g_l0_file, 0);
	for (u32 i = 0; i < q->count; i++) {
		const ZsRange *r = &q->r[i];
		if (!r->len || r->len > MAP_CHUNK || r->off >= size || r->len > size - r->off) continue;
		SetFilePointer(g_l0_file, (int)r->off, 0, 0);
		if (!ReadFile(g_l0_file, out + sizeof *p, r->len, &got, 0) || got != r->len) continue;
		head(&p->h, PKT_L0_DATA);
		p->file = q->file;
		p->off = r->off;
		p->size = r->len;
		send_to(out, sizeof *p + r->len, to);
	}
}

/* ---- Mods' scripts download ----------------------------------------------------------------- *
 * The global scripts (GameDataFolder\IGMD\global, TECHNICAL.md "Mods: global scripts") run in the
 * game's tick, so every PC needs the same ones, as with level0 and the map; and as with those, a
 * joiner that has others gets the host's (2026-12-05: a server with Soda Cans installed turned
 * every player without it away, and the map download behind that refusal never started). The
 * host's LOBBY refusal carries its scripts' hash (mods); the joiner reloads the level, and that
 * load (level_load) uses AE\cache\scripts-<hash>\ when it holds exactly those files, or first
 * downloads them there the way a map comes (map_download_to, the "level" MODS_SET: every file
 * of the host's folder). Oni and mods.c then read the scripts from that folder (mods_global_dir)
 * while this PC plays on that host; hosting or playing alone is on this PC's own again, which
 * were never touched. A host without global scripts has the hash 0: an empty folder. The models
 * and textures a mod's script names are in the host's level0, which came before. */
static char g_mods_dir[40];            /* the cache folder of the scripts this PC switched to ("": its own); ends with '\\' */
static u32 g_mods_want, g_mods_tried, g_mods_tried_set, g_mods_pending, g_mods_fetch;

/* The folder the scripts in use are in (ends with '\\') */
static const char *mods_dir_now(void) { return g_mods_dir[0] ? g_mods_dir : "GameDataFolder\\IGMD\\global\\"; }

static void mods_serve(const u8 *buf, u32 n, const SOCKADDR_IN *to)
{
	static MapFile *files;
	static u32 nfiles, listed_for, index = 0xffffffffu;
	static int listed, ok;
	static HANDLE file = INVALID_HANDLE_VALUE;
	const PktHead *h = (const PktHead *)buf;
	char path[1024];

	if (!g_hashed) return;
	if (!files) files = VirtualAlloc(0, MAP_MAX_FILES * sizeof(MapFile), 0x3000, 4);
	if (!files) return;
	if (!listed || listed_for != g_mods_hash) {
		if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
		file = INVALID_HANDLE_VALUE;
		index = 0xffffffffu;
		nfiles = 0;
		ok = list_tree(mods_dir_now(), "", 0, files, &nfiles);
		listed = 1;
		listed_for = g_mods_hash;
		log_msg("net: mods' scripts download: %d files in %s%s", nfiles, mods_dir_now(),
		        ok ? "" : " (too many files or a path too long: joiners can't download them)");
	}
	if (!ok) return;
	if (h->type == PKT_MAP_LIST_REQ && n >= sizeof(PktMapListReq)) {
		const PktMapListReq *q = (const PktMapListReq *)buf;
		static u32 last_log;
		PktMapList p;
		if (!q->first && GetTickCount() - last_log > LOST_MS) {
			const u8 *ip = (const u8 *)&to->addr;
			log_msg("net: %d.%d.%d.%d:%d is downloading this PC's mods' scripts", ip[0], ip[1], ip[2], ip[3], ntohs(to->port));
			last_log = GetTickCount();
		}
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_MAP_LIST);
		p.level = MODS_SET;
		p.map = g_mods_hash;
		p.total = nfiles;
		p.first = q->first;
		for (u32 i = q->first; i < nfiles && p.count < MAP_LIST_PAGE; i++) p.f[p.count++] = files[i];
		send_to(&p, sizeof p, to);
	} else if (h->type == PKT_MAP_REQ && n >= sizeof(PktMapReq)) {
		const PktMapReq *q = (const PktMapReq *)buf;
		if (q->file >= nfiles || !q->count || q->count > MAP_REQ_MAX) return;
		if (file == INVALID_HANDLE_VALUE || index != q->file) {
			if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
			fmt(path, "%s%s", mods_dir_now(), files[q->file].path);
			file = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
			index = q->file;
			if (file == INVALID_HANDLE_VALUE) log_msg("net: mods' scripts download: can't open %s", path);
		}
		if (file == INVALID_HANDLE_VALUE) return;
		send_chunks(file, files[q->file].size, q, to);
	}
}

static void l0p_serve(const u8 *buf, u32 n, const SOCKADDR_IN *to, u32 level);   /* ("level0 patches") */

static void map_serve(const u8 *buf, u32 n, const SOCKADDR_IN *to)
{
	const PktHead *h = (const PktHead *)buf;
	char path[1024];

	if (n >= sizeof *h + 4 && *(const u32 *)(buf + sizeof *h) == L0_SET) {   /* (both requests start with the level) */
		l0_serve(buf, n, to);
		return;
	}
	if (n >= sizeof *h + 4 && *(const u32 *)(buf + sizeof *h) == L0_SIG) {
		zs_serve(buf, n, to, g_l0_active[0] ? g_l0_active : "GameDataFolder");
		return;
	}
	if (n >= sizeof *h + 4 && (*(const u32 *)(buf + sizeof *h) == L0_BASES ||
	                           *(const u32 *)(buf + sizeof *h) - L0_PATCH < L0P_BASES)) {   /* (level0 patches) */
		l0p_serve(buf, n, to, *(const u32 *)(buf + sizeof *h));
		return;
	}
	if (n >= sizeof *h + 4 && *(const u32 *)(buf + sizeof *h) == MODS_SET) {   /* ("Mods' scripts download") */
		mods_serve(buf, n, to);
		return;
	}
	if (!map_can_serve()) return;
	if (h->type == PKT_MAP_LIST_REQ && n >= sizeof(PktMapListReq)) {
		const PktMapListReq *q = (const PktMapListReq *)buf;
		static u32 last_log;
		PktMapList p;
		if (q->level != g_level) return;
		if (!q->first && GetTickCount() - last_log > LOST_MS) {
			const u8 *ip = (const u8 *)&to->addr;
			log_msg("net: %d.%d.%d.%d:%d is downloading the map", ip[0], ip[1], ip[2], ip[3], ntohs(to->port));
			last_log = GetTickCount();
		}
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_MAP_LIST);
		p.level = g_level;
		p.map = g_map_hash;
		str_cpy(p.folder, sizeof p.folder, custom_game_level_folder(g_level));
		p.total = g_nserve;
		p.first = q->first;
		for (u32 i = q->first; i < g_nserve && p.count < MAP_LIST_PAGE; i++) p.f[p.count++] = g_serve[i];
		send_to(&p, sizeof p, to);
	} else if (h->type == PKT_MAP_REQ && n >= sizeof(PktMapReq)) {
		const PktMapReq *q = (const PktMapReq *)buf;
		if (q->level != g_level || q->file >= g_nserve || !q->count || q->count > MAP_REQ_MAX) return;
		const MapFile *m = &g_serve[q->file];
		if (q->chunk >= (m->size + MAP_CHUNK - 1) / MAP_CHUNK) return;
		if (g_serve_file == INVALID_HANDLE_VALUE || g_serve_index != q->file) {
			if (g_serve_file != INVALID_HANDLE_VALUE) CloseHandle(g_serve_file);
			fmt(path, "%s%s", custom_game_level_dir(g_level), m->path);
			g_serve_file = CreateFileA(path, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
			g_serve_index = q->file;
			if (g_serve_file == INVALID_HANDLE_VALUE) log_msg("net: map download: can't open %s", path);
		}
		if (g_serve_file == INVALID_HANDLE_VALUE) return;
		send_chunks(g_serve_file, m->size, q, to);
	}
}

/* -- The joiner's side -- */

static u32 g_dl_level;                 /* the level whose load downloads the host's files first */
static u32 g_dl_declined;              /* its download failed or was cancelled: not again */
static WMtWindow *g_dl_lines[2];       /* the two lines under the loading popup's bar */
static WMtWindow *g_dl_lines_of;       /* the popup they were made in (0: none made since the last one closed) */
static u32 g_dl_lines_made;            /* pairs made so far (a new pair may sit where an old one was) */
static u32 g_req_chunk[DL_SLOTS], g_req_time[DL_SLOTS];   /* piece + 1 asked for last, and when */

static void session_end(const char *why);
static u32 run_update(u32 n, u32 *ticks_run);

/* Every reload of the level net.c starts (the match, back to the lobby, the map download). It
 * runs from net_update, which a live dialog's frame calls too (live_menu.c live_frame): a load
 * there set the draw hook back to the plain display, so the dialog's loop went on drawing a game
 * nothing updated, a frozen picture until the process was killed (the Windows joiner, pause menu
 * open as the match ended without the host). With a live dialog up the dialogs are ended first
 * and the level loads on the next main-loop frame (net_update, before anything else); the
 * match's seeds are set just before the load, since the frames between draw from the RNGs. */
static void reload_level(u32 level, int seeds)
{
	rollback_gap_close();   /* (a level load reads files into Oni's heap: nothing may be protected) */
	if (live_menu_open()) {
		if (!g_reload) log_msg("net: closing the pause menu to reload level %d", level);
		g_reload = level + 1;
		g_reload_seeds = seeds;
		live_menu_close();
		return;
	}
	g_reload = 0;
	/* "Level slots": a reload of this level goes to the slot agreed, the custom map moved there first */
	if (g_move_to && level == g_level && g_move_to != level) {
		if (custom_game_move_slot(g_move_to)) {
			log_msg("net: reloading in level slot %d instead of %d (\"Level slots\")", g_move_to, level);
			if (g_dl_level == level) g_dl_level = g_move_to;
			level = g_move_to;
		} else {
			log_msg("net: can't move the map to level slot %d here: reloading level %d", g_move_to, level);
		}
		g_move_to = 0;
	}
	if (seeds) {
		lockstep_set_seeds(g_match_seed, g_match_local_seed);
		players_set_spawn_seed(g_match_seed);   /* every PC starts the players at the same points */
	}
	volume_keep_music(1);   /* the music heard goes on through the reload (volume.c) */
	ONrGame_StartLevel(level);
	volume_keep_music(0);
}

/* From the host's LOBBY refusal: reload the level, which downloads first (level_load) */
static int map_download_start(void)
{
	u32 level = g_level;

	if (g_dl_declined == level || !custom_game_level_dir(level)) return 0;
	log_msg("net: the host's map differs from this PC's: reloading level %d to download it", level);
	g_dl_level = level;
	session_end("downloading the host's map");
	g_load_step = "Loading the host's map";
	reload_level(level, 0);
	return 1;
}

/* From the host's LOBBY refusal for level0 alone: when AE\cache has the host's pair, reload the
 * level, and its load swaps level 0 first (level0_swap.c). Tried once per host pair. */
static u32 g_l0_want[2], g_l0_tried[2], g_l0_pending, g_l0_fetch;
static u32 g_l0_installed[2];          /* GameDataFolder's pair, while this PC runs a host's (g_l0_active) */
static int g_l0_restart_said;
/* Swaps per Oni session: each keeps the old level 0 loaded (~172 MB of address space). A second
 * one used to draw everything white: the run-long dynamic file's pixel memory ran out under the
 * new level 0's fonts (level0_swap.c now enlarges it). After the last, Oni stays on that pair
 * until it restarts. */
#define L0_SWAPS_MAX    3   /* level0_swap.c's GHOSTS_MAX */
static char g_l0_dir[64];

/* A swap may happen: one to a host's level0 only while one is left after it for the way back, so
 * this PC can always return to its own level0 (single player, hosting) without restarting Oni
 * (2026-11-16: up to then the third swap could be a host's, and Oni stayed on it) */
static int l0_swap_room(int back) { return level0_swaps() < L0_SWAPS_MAX - (back ? 0 : 1); }

/* This PC's own level0, back after a host's: not GameDataFolder's files again (the first level 0
 * stays loaded as a ghost with them open, and a second load of the same path drew every texture
 * white), but the same pair under cache\\<its hashes>\\, hard links to the installed files (a copy
 * where links don't work), which nothing ever writes to. 1: g_l0_dir names it */
static int l0_own_dir(void)
{
	static const char *const names[2] = { "level0_Final.dat", "level0_Final.raw" };
	char from[128], to[128];

	fmt(g_l0_dir, "cache\\%08x-%08x", g_l0_installed[0], g_l0_installed[1]);
	CreateDirectoryA("cache", 0);
	CreateDirectoryA(g_l0_dir, 0);
	for (int i = 0; i < 2; i++) {
		fmt(from, "GameDataFolder\\%s", names[i]);
		fmt(to, "%s\\%s", g_l0_dir, names[i]);
		if (hash_file(to) == g_l0_installed[i]) continue;
		DeleteFileA(to);
		if (!CreateHardLinkA(to, from, 0) && !CopyFileA(from, to, 0)) {
			log_msg("net: can't put this PC's own level0 in %s (error %d)", g_l0_dir, GetLastError());
			return 0;
		}
		if (hash_file(to) != g_l0_installed[i]) {
			log_msg("net: %s isn't this PC's own level0", to);
			return 0;
		}
	}
	return 1;
}

/* The host's level0 (want) for the next load: 2 back to this PC's own, 1 the host's pair is whole
 * in its cache folder (both: g_l0_dir and g_l0_want set, g_l0_pending is the caller's), 0 not here
 * (downloaded in the reload, g_l0_fetch), -1 not possible */
static int level0_swap_ready(const u32 *want)
{
	char path[128];

	fmt(g_l0_dir, "cache\\%08x-%08x", want[0], want[1]);
	g_l0_want[0] = want[0];
	g_l0_want[1] = want[1];
	if (g_l0_active[0] && want[0] == g_l0_installed[0] && want[1] == g_l0_installed[1])
		return l0_own_dir() ? 2 : -1;   /* this PC runs another host's level0, and this host has the installed one */
	fmt(path, "%s\\level0_Final.dat", g_l0_dir);
	if (hash_file(path) != want[0]) return 0;
	fmt(path, "%s\\level0_Final.raw", g_l0_dir);
	return hash_file(path) == want[1] ? 1 : 0;
}

static int level0_swap_start(const u32 *want)
{
	u32 level = g_level;
	int r;

	if (g_l0_tried[0] == want[0] && g_l0_tried[1] == want[1]) return 0;
	g_l0_tried[0] = want[0];
	g_l0_tried[1] = want[1];
	fmt(g_l0_dir, "cache\\%08x-%08x", want[0], want[1]);
	r = level0_swap_ready(want);
	if (!l0_swap_room(r == 2)) {
		log_msg("net: this host's level0 (%08x %08x) isn't the one this Oni switched to: restart Oni to join it", want[0], want[1]);
		return 0;
	}
	if (r < 0) return 0;
	if (r == 2) {
		log_msg("net: the host has this PC's own level0: reloading level %d with it", level);
		g_l0_pending = 1;
		session_end("switching back to this PC's level0");
		g_load_step = "Switching back to your own level0";
		reload_level(level, 0);
		return 1;
	}
	if (r == 1) {
		log_msg("net: the host's level0 is in %s: reloading level %d with it", g_l0_dir, level);
		g_l0_pending = 1;
		session_end("switching to the host's level0");
		g_load_step = "Switching to the host's level0";
		reload_level(level, 0);
		return 1;
	}
	/* not here (or not whole): from the host, in the reload's loading popup (see "level0 download") */
	log_msg("net: the host's level0 (%08x %08x) isn't in %s: reloading level %d to download it", want[0], want[1], g_l0_dir, level);
	g_l0_fetch = 1;
	session_end("downloading the host's level0");
	g_load_step = "Getting the host's level0";
	reload_level(level, 0);
	return 1;
}

static int map_download_to(u32 level, const char *dir, const char *folder);
static const char *g_dl_why;

/* From the host's LOBBY refusal for the mods' scripts ("Mods' scripts download"): reload the
 * level, whose load switches to the host's (downloading them first when they aren't in AE\cache).
 * Tried once per host's scripts, until this PC leaves from the menu. */
static int mods_swap_start(u32 want)
{
	u32 level = g_level;
	char dir[40];

	if (g_mods_tried_set && g_mods_tried == want) return 0;
	g_mods_tried_set = 1;
	g_mods_tried = want;
	if (!mods_global_dir_ok()) {
		log_msg("net: the host's mods' scripts (%08x) can't be used by this Oni (see \"mods:\" above)", want);
		return 0;
	}
	g_mods_want = want;
	fmt(dir, "cache\\scripts-%08x\\", want);
	if (want == g_mods_own) {
		log_msg("net: the host has this PC's own mods' scripts: reloading level %d with them", level);
		g_mods_pending = 1;
	} else if ((want || GetFileAttributesA(dir) != INVALID_FILE_ATTRIBUTES) && hash_tree(dir, "", 0) == want) {
		log_msg("net: the host's mods' scripts are in %s: reloading level %d with them", dir, level);
		g_mods_pending = 1;
	} else {
		log_msg("net: the host's mods' scripts (%08x) aren't in %s: reloading level %d to download them", want, dir, level);
		g_mods_fetch = 1;
	}
	session_end("switching to the host's mods' scripts");
	g_load_step = "Getting the host's mods";
	reload_level(level, 0);
	return 1;
}

/* level_load's part: the scripts the next level runs. Before Oni opens the level's files: its
 * scripts load after them, and mods.c reads the folder when the level begins. */
static void mods_swap_load(void)
{
	char dir[40], abs[MAX_PATH], folder[40];

	if (g_mods_fetch) {
		g_mods_fetch = 0;
		fmt(dir, "cache\\scripts-%08x\\", g_mods_want);
		fmt(folder, "scripts-%08x", g_mods_want);
		CreateDirectoryA("cache", 0);
		CreateDirectoryA(dir, 0);   /* (a host without scripts: the empty folder is all of it) */
		if (GetFullPathNameA(dir, sizeof abs, abs, 0) && map_download_to(MODS_SET, abs, folder) && hash_tree(dir, "", 0) == g_mods_want)
			g_mods_pending = 1;
		else
			log_msg("net: no mods' scripts from the host (%s): this PC can't join it", g_dl_why ? g_dl_why : "?");
	}
	if (!g_mods_pending && g_mods_dir[0] && g_mode != NET_JOIN) {
		/* a host's scripts are only for playing on that host */
		g_mods_want = g_mods_own;
		g_mods_pending = 1;
		log_msg("net: not joining any more: back to this PC's own mods' scripts");
	}
	if (!g_mods_pending) return;
	g_mods_pending = 0;
	if (g_mods_want == g_mods_own) {
		g_mods_dir[0] = 0;
		g_mods_tried_set = 0;   /* a host with other scripts may be switched to again */
		mods_global_dir(0);
		g_mods_hash = g_mods_own;
		log_msg("net: on this PC's own mods' scripts %08x", g_mods_hash);
	} else {
		fmt(g_mods_dir, "cache\\scripts-%08x\\", g_mods_want);
		mods_global_dir(g_mods_dir);
		g_mods_hash = g_mods_want;
		log_msg("net: now on the host's mods' scripts %08x (from %s) while playing there", g_mods_hash, g_mods_dir);
	}
}

/* Join's Play: the Join list says which level0 the host runs (l0). When this PC has it whole in
 * its cache (or it's this PC's own again), the first load opens it at once, as the reload for the
 * host's refusal would have: one level load fewer for every Windows AE joiner of a Linux host
 * (2026-11-13). Not here: the host's refusal downloads it in a reload, as before; and a list
 * that was wrong only costs that reload, the handshake compares the files as always. */
void net_join_level0(const u32 *l0)
{
	int r;

	if (g_mode != NET_JOIN || (!l0[0] && !l0[1])) return;
	if (l0[0] == g_files[2] && l0[1] == g_files[3]) return;   /* on it already */
	r = level0_swap_ready(l0);
	if (r <= 0 || !l0_swap_room(r == 2)) return;   /* (the refusal says why) */
	g_l0_tried[0] = l0[0];
	g_l0_tried[1] = l0[1];
	g_l0_pending = 1;
	if (r == 2) log_msg("net: the host has this PC's own level0: the level loads with it");
	else log_msg("net: the host's level0 is in %s: the level loads with it", g_l0_dir);
}

/* A path below the map's folder that stays in it */
static int safe_path(const char *s)
{
	if (!s[0] || s[0] == '\\') return 0;
	for (const char *c = s; *c; c++)
		if (*c == ':' || *c == '/' || (u8)*c < 0x20 || (c[0] == '.' && c[1] == '.')) return 0;
	return 1;
}

/* The folders of path (up to its last '\') */
static void make_dirs(char *path)
{
	for (char *c = path + 3; *c; c++) {
		if (*c != '\\') continue;
		*c = 0;
		CreateDirectoryA(path, 0);
		*c = '\\';
	}
}

static int move_file(const char *from, const char *to)
{
	char dir[1024];
	str_cpy(dir, sizeof dir, to);
	make_dirs(dir);
	if (MoveFileExA(from, to, 3 /* MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED */)) return 1;
	log_msg("net: map download: can't move %s to %s", from, to);
	return 0;
}

static int find_file(const MapFile *list, u32 n, const char *path)
{
	for (u32 i = 0; i < n; i++)
		if (str_ieq_n(list[i].path, path, MAP_PATH)) return (int)i;
	return -1;
}

/* One packet from the host, or 0 */
/* ---- Joining stops when the host goes ---------------------------------------------------- *
 * 2026-11-21 (test build a8e213c): a joiner was downloading the host's level0 through the relay when the
 * host left its own server to join another. The host's goodbye went only to its players (a downloading
 * joiner isn't one yet), so the joiner waited: 10 s for the level0 sync, 10 s for a whole level0, a
 * reload with its own level0, then 15 s of the lobby under the loading popup, 51 s in all, and then sat
 * in a lobby whose host was gone. Now:
 *   - the host also says goodbye to every address that asked it for map or level0 data in the last
 *     VISITOR_KEEP_MS (visitors_bye);
 *   - a joiner takes the host's goodbye (in the downloads too, dl_receive) or LOST_MS without a word
 *     from it while the loading popup is up (a level load's own time not counted) as the host gone
 *     (g_join_gone): the downloads stop at once (dl_cancelled), this PC leaves the network game, and a
 *     notice says "The host shut down the server." or "The host stopped answering." with OK, which
 *     opens Custom Game's Join page (custom_game_rejoin: the pause menu clicks Custom Game itself);
 *   - joining that doesn't move on for COVER_WAIT_MS while the host still talks shows the notice with
 *     Cancel, which leaves the same way; it closes itself when joining moves on. A host that never
 *     answered in this join keeps the old way: the popup ends, the lobby screen says what to do (/punch).
 * The notice runs after a frame's update (live_menu.c), never from the drawing. The downloads run in
 * the level load's own loop (no notice there): Esc cancels them, as before. */
enum { GONE_NONE, GONE_BYE, GONE_SILENT, GONE_MEMORY };
static int g_join_gone;                /* joiner: the host left (GONE_BYE) or went silent while joining; or no memory to roll back */
static u32 g_join_heard_at;            /* joiner: the host's last word in this join (0: none yet) */
static u32 g_join_silent_ms;           /* joiner: frames' time since it, a level load's not counted (join_watch) */
static int g_join_notice;              /* the notice asked for or up */
static const char *g_join_shown;       /* a join given up: the game isn't drawn under the notice */

static void join_heard(void)
{
	g_join_heard_at = GetTickCount() | 1;
	g_join_silent_ms = 0;
}

static const char *gone_why(int why)
{
	return why == GONE_BYE ? "the host shut down the server" : why == GONE_MEMORY ? "this PC is out of memory" : "the host stopped answering";
}

static void join_gone(int why, const char *where)
{
	if (g_join_gone || g_mode != NET_JOIN) return;
	g_join_gone = why;
	log_msg("net: joining: %s (%s)", gone_why(why), where);
}

static u32 dl_receive(u8 *buf, u32 size)
{
	SOCKADDR_IN from;
	int len, n;

	for (;;) {
		len = sizeof from;
		n = recvfrom(g_sock, buf, size, 0, &from, &len);
		if (n < 0) {
			if (WSAGetLastError() == 10054) continue;
			return 0;
		}
		if (stun_packet(buf, (u32)n, &from) || helper_packet(g_sock, buf, (u32)n, &from)) continue;
		const PktHead *h = (const PktHead *)buf;
		helper_route_in(g_sock, &from.addr, &from.port, (u32)n >= sizeof *h && h->magic == MAGIC && h->type == PKT_COOKIE);
		if ((u32)n < sizeof *h || h->magic != MAGIC || h->proto != PROTO ||
		    from.addr != g_link[0].addr.addr || from.port != g_link[0].addr.port) {
			stranger(&from, "not the host");
			continue;
		}
		g_npackets_recv++;
		if (h->type == PKT_COOKIE) {   /* the first request had no key: ask again with it */
			if (joiner_cookie(h->key)) g_dl_rekeyed = 1;
			continue;
		}
		if (!host_keyed(h)) {
			stranger(&from, "the host's address without this PC's key");
			continue;
		}
		join_heard();
		if (h->type == PKT_BYE) {   /* the host closed its server ("Joining stops when the host goes") */
			join_gone(GONE_BYE, "downloading");
			continue;
		}
		return (u32)n;
	}
}

static int g_dl_quit;                  /* WM_QUIT came while downloading: posted again after */

/* Windows messages, and Esc (only while this Oni window has the focus) */
static int dl_cancelled(void)
{
	struct { void *hwnd; u32 msg, wp, lp, time, x, y; } m;
	u32 pid = 0;
	void *w;

	if (g_join_gone) return 1;   /* the host is gone: no download goes on ("Joining stops when the host goes") */
	while (PeekMessageW(&m, 0, 0, 0, 1 /* PM_REMOVE */)) {   /* W, as Oni's own loop now (text.c) */
		if (m.msg == 0x12 /* WM_QUIT */) {
			g_dl_quit = (int)m.wp | 0x10000;
			return 1;
		}
		TranslateMessage(&m);
		DispatchMessageW(&m);
	}
	if (!(GetAsyncKeyState(VK_ESCAPE) & 0x8000)) return 0;
	w = GetForegroundWindow();
	if (w) GetWindowThreadProcessId(w, &pid);
	return pid == GetCurrentProcessId();
}

/* The two lines under the bar: copies of the "Loading..." label (the popup's first child with
 * id 0 that isn't its full-size outline), the bar's width */
static void dl_lines_create(void)
{
	WMtWindow *d = ONgLoadingDialog, *label = 0, *bar;

	if (d && g_dl_lines_of == d && g_dl_lines[0]) {   /* already in this popup (the join's lines, see level_load) */
		for (int i = 0; i < 2; i++)
			if (g_dl_lines[i]) WMrWindow_SetVisible(g_dl_lines[i], 1);
		return;
	}
	g_dl_lines[0] = g_dl_lines[1] = 0;
	g_dl_lines_of = d;
	if (!d || !(bar = WMrDialog_GetItemByID(d, 100))) return;
	for (WMtWindow *w = WIN_FIRSTCHILD(d); w; w = WIN_NEXT(w))
		if (WIN_ID(w) == 0 && WIN_W(w) < WIN_W(d)) { label = w; break; }
	if (!label) return;
	for (int i = 0; i < 2; i++) {
		WMtWindow *w = WMrWindow_New(WIN_CLASS(label), "", WIN_FLAGS(label), WIN_STYLE(label), 0, WIN_X(bar),
		                             WIN_Y(bar) + WIN_H(bar) + 8 + i * 22, WIN_W(bar), 20, d, 0);
		if (!w) return;
		WMrWindow_SetFontInfo(w, WIN_FONTINFO(label));
		win_insert_after(w, label);   /* before the outline, which would dim it */
		g_dl_lines[i] = w;
	}
	g_dl_lines_made++;
}

/* The popup grows (never shrinks) to fit the lines' text: a line too long for it wrapped over the
 * next one. The box, its full-size outline, the bar and the lines widen together and the box
 * stays centered; only past the screen's width is a line cut ("..."). */
#define DL_PARENT(w)            (*(WMtWindow **)((u8 *)(w) + 8))
static void dl_fit(const char *a, const char *b)
{
	WMtWindow *d = ONgLoadingDialog, *bar, *parent;
	int need, grow, max_w;

	if (!d || !g_dl_lines[0]) return;
	need = ui_text_width(a) > ui_text_width(b) ? ui_text_width(a) : ui_text_width(b);
	need += 6;   /* (a little room: the font's last glyph overhangs its advance) */
	if (need <= WIN_W(g_dl_lines[0])) return;
	parent = DL_PARENT(d);
	max_w = parent ? WIN_W(parent) - 20 : 620;
	grow = need - WIN_W(g_dl_lines[0]);
	if (WIN_W(d) + grow > max_w) grow = max_w - WIN_W(d);
	if (grow <= 0) return;
	for (WMtWindow *w = WIN_FIRSTCHILD(d); w; w = WIN_NEXT(w))   /* the outline (the box's own size) */
		if (WIN_W(w) == WIN_W(d)) ui_set_frame(w, WIN_X(w), WIN_Y(w), WIN_W(w) + grow, WIN_H(w));
	if ((bar = WMrDialog_GetItemByID(d, 100))) ui_set_frame(bar, WIN_X(bar), WIN_Y(bar), WIN_W(bar) + grow, WIN_H(bar));
	for (int i = 0; i < 2; i++)
		if (g_dl_lines[i]) ui_set_frame(g_dl_lines[i], WIN_X(g_dl_lines[i]), WIN_Y(g_dl_lines[i]), WIN_W(g_dl_lines[i]) + grow, WIN_H(g_dl_lines[i]));
	ui_set_frame(d, WIN_X(d) - grow / 2, WIN_Y(d), WIN_W(d) + grow, WIN_H(d));
}

/* The lines' text and the bar, drawn by the next frame */
static void dl_set(const char *a, const char *b, u32 percent)
{
	WMtWindow *d = ONgLoadingDialog;

	char fit[160];
	dl_fit(a, b);
	if (g_dl_lines[0]) ui_fit(fit, sizeof fit, a, WIN_W(g_dl_lines[0])), WMrWindow_SetTitle(g_dl_lines[0], fit, 0x100);
	if (g_dl_lines[1]) ui_fit(fit, sizeof fit, b, WIN_W(g_dl_lines[1])), WMrWindow_SetTitle(g_dl_lines[1], fit, 0x100);
	if (d) WMrMessage_Send(d, LDcMessage_Progress, percent, 0);
}

static void dl_draw(const char *a, const char *b, u32 percent)
{
	dl_set(a, b, percent);
	M3rFrame_Begin(0);
	menu_scale_display();   /* (WMrDisplay at the Menu UI Scale) */
	M3rFrame_End();
}

static void dl_lines_hide(void)
{
	for (int i = 0; i < 2; i++)
		if (g_dl_lines[i]) WMrWindow_SetVisible(g_dl_lines[i], 0);
	dl_draw("", "", 10);   /* where the load's bar was */
}

/* "12.3MB": the unit by basis (the file's size) */
static void size_text(char *out, u32 bytes, u32 basis)
{
	if (basis >= 1u << 20) fmt(out, "%u.%uMB", bytes >> 20, (bytes & 0xfffff) * 10 >> 20);
	else if (basis >= 1024) fmt(out, "%u.%uKB", bytes >> 10, (bytes & 0x3ff) * 10 >> 10);
	else fmt(out, "%uB", bytes);
}

static void speed_text(char *out, u32 bps)
{
	if (bps >= 1u << 20) fmt(out, "%u.%02u MB/s", bps >> 20, (bps & 0xfffff) * 100 >> 20);
	else if (bps >= 1024) fmt(out, "%u.%02u KB/s", bps >> 10, (bps & 0x3ff) * 100 >> 10);
	else fmt(out, "%u B/s", bps);
}

static const char *g_dl_why;            /* why the last download stopped */
static char g_dl_host_folder[64];       /* ...when it was that the host is on another map: that map's folder */

/* A folder name in CustomLevels the host gave: one name, nothing that leads out of CustomLevels */
static int folder_name_ok(const char *folder)
{
	if (!safe_path(folder) || str_len(folder) >= 64) return 0;
	for (const char *c = folder; *c; c++)
		if (*c == '\\') return 0;
	return 1;
}

/* Downloads the host's version of level's folder into dir (absolute, ends with '\\'; it may not
 * exist yet); 1 when it's in place */
static int map_download_to(u32 level, const char *dir, const char *folder)
{
	static u8 buf[2048];
	char stage[MAX_PATH], backup[MAX_PATH], path[1024], to[1024], a[128], b[128], s1[32], s2[32], s3[32];
	MapFile *theirs, *mine;
	u8 *need, *moved, *got = 0;
	u32 ntheirs = 0, nmine = 0, total = 0xffffffffu, their_map = 0, nneed = 0, nextra = 0, need_bytes = 0, biggest = 0;
	u32 now, last_heard, last_req = 0, last_draw = 0, bytes_all = 0, began;
	HANDLE out = INVALID_HANDLE_VALUE;
	int patch = level - L0_PATCH < L0P_BASES;   /* (a level0 patch: the host may take seconds to make it) */
	const char *why = 0, *what = level == L0_SET ? "level0" : level == L0_SIG ? "level0 block list" : level == MODS_SET ? "mods' scripts" :
	                             patch ? "level0 patch" : "map";
	int ok = 0, cur = -1;

	if (!g_link[0].used) return 0;
	g_dl_host_folder[0] = 0;
	theirs = VirtualAlloc(0, 2 * MAP_MAX_FILES * (sizeof(MapFile) + 1), 0x3000, 4);
	if (!theirs) return 0;
	mine = theirs + MAP_MAX_FILES;
	need = (u8 *)(mine + MAP_MAX_FILES);
	moved = need + MAP_MAX_FILES;
	/* (level0 never comes near GameDataFolder: it's downloaded and kept in AE\\cache) */
	fmt(path, level >= L0_SET ? "cache\\.download\\%s\\" : "GameDataFolder\\CustomLevels.download\\%s\\", folder);
	if (!GetFullPathNameA(path, sizeof stage, stage, 0)) str_cpy(stage, sizeof stage, path);
	fmt(path, level >= L0_SET ? "cache\\.old\\%s\\" : "GameDataFolder\\CustomLevels.backup\\%s\\", folder);
	if (!GetFullPathNameA(path, sizeof backup, backup, 0)) str_cpy(backup, sizeof backup, path);
	dl_lines_create();
	log_msg("net: %s download: asking the host for its list of %s's files", what, folder);

	/* 1. the host's list */
	last_heard = GetTickCount();
	while (total == 0xffffffffu || ntheirs < total) {
		u32 n;
		now = GetTickCount();
		if (dl_cancelled()) { why = "cancelled"; goto done; }
		if (now - last_heard > (patch ? L0P_WAIT_MS : LOST_MS)) { why = "the host stopped answering"; join_gone(GONE_SILENT, "its file list"); goto done; }
		if (!last_req || now - last_req >= DL_RTO_MS) {
			PktMapListReq q;
			head(&q.h, PKT_MAP_LIST_REQ);
			q.level = level;
			q.first = ntheirs;
			send_to_host(&q, sizeof q);
			last_req = now ? now : 1;
		}
		while ((n = dl_receive(buf, sizeof buf))) {
			const PktMapList *p = (const PktMapList *)buf;
			if (p->h.type != PKT_MAP_LIST || n < sizeof *p || p->level != level || p->first != ntheirs ||
			    p->count > MAP_LIST_PAGE || p->total > MAP_MAX_FILES || p->first + p->count > p->total) continue;
			/* Every custom map is the same level number, so the list says whose files they are: a host
			 * that's on another map now (it restarted on one, or another Oni answers at its address)
			 * would otherwise put that map into this one's folder, and Custom Game would list two maps
			 * of one name (the Windows joiner, 2026-11-12: PowerPlant in CustomLevels\Condemned) */
			if (level < L0_SET && !str_ieq_n(p->folder, folder, sizeof p->folder)) {
				char theirs_name[64];
				str_cpy(theirs_name, sizeof theirs_name, p->folder);
				if (folder_name_ok(theirs_name)) str_cpy(g_dl_host_folder, sizeof g_dl_host_folder, theirs_name);
				log_msg("net: map download: the host is on its map \"%s\" now, not %s: nothing goes into %s", theirs_name, folder, dir);
				why = "the host is on another map now";
				goto done;
			}
			total = p->total;
			their_map = p->map;
			for (u32 i = 0; i < p->count; i++) {
				theirs[ntheirs] = p->f[i];
				theirs[ntheirs].path[MAP_PATH - 1] = 0;
				if (!safe_path(theirs[ntheirs].path)) { why = "the host sent a path outside the map's folder"; goto done; }
				ntheirs++;
			}
			last_heard = now;
			last_req = 0;   /* the next page at once */
		}
		if (g_dl_rekeyed) {   /* the request that came back with the key: again, with it */
			g_dl_rekeyed = 0;
			last_req = 0;
			continue;
		}
		if (now - last_draw >= DL_DRAW_MS) {
			dl_draw(patch ? "The host is making a small patch of its level0 for you..." : "Connecting to the host...", "", 10);
			last_draw = now;
		} else Sleep(1);
	}
	if (patch && !ntheirs) { why = "the host has no patch from that level0"; goto done; }

	/* 2. what differs: files to fetch, and files the host doesn't have */
	if (!list_tree(dir, "", 0, mine, &nmine)) log_msg("net: %s download: couldn't list every file in %s", what, dir);
	for (u32 i = 0; i < ntheirs; i++) {
		int k = find_file(mine, nmine, theirs[i].path);
		need[i] = k < 0 || mine[k].size != theirs[i].size || mine[k].hash != theirs[i].hash;
		if (!need[i]) continue;
		nneed++;
		need_bytes += theirs[i].size;
		if (theirs[i].size > biggest) biggest = theirs[i].size;
	}
	for (u32 i = 0; i < nmine; i++) nextra += find_file(theirs, ntheirs, mine[i].path) < 0;
	log_msg("net: %s download: the host has %d files; %d to download (%u bytes), %d here that it doesn't have", what,
	        ntheirs, nneed, need_bytes, nextra);
	got = VirtualAlloc(0, biggest / MAP_CHUNK / 8 + 1, 0x3000, 4);
	if (!got) { why = "out of memory"; goto done; }

	/* 3. each file, into the download folder */
	began = GetTickCount();
	for (u32 i = 0, left = nneed; i < ntheirs; i++) {
		const MapFile *m = &theirs[i];
		u32 chunks = (m->size + MAP_CHUNK - 1) / MAP_CHUNK, lo = 0, win = 64, grown_at = 0, last_loss = 0, done_bytes = 0;
		if (!need[i]) continue;
		fmt(path, "%s%s", stage, m->path);
		make_dirs(path);
		out = CreateFileA(path, 0x40000000 /* GENERIC_WRITE */, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
		if (out == INVALID_HANDLE_VALUE) { why = "can't write to GameDataFolder\\CustomLevels.download"; goto done; }
		cur = (int)i;
		memset(got, 0, chunks / 8 + 1);
		memset(g_req_chunk, 0, sizeof g_req_chunk);
		last_heard = last_draw = 0;
		last_heard = GetTickCount();
		while (lo < chunks) {
			u32 n, end, run = 0, run_start = 0;
			int lost = 0, heard = 0;
			now = GetTickCount();
			if (dl_cancelled()) { why = "cancelled"; goto done; }
			if (now - last_heard > LOST_MS) { why = "the host stopped answering"; join_gone(GONE_SILENT, "its files"); goto done; }
			while ((n = dl_receive(buf, sizeof buf))) {
				const PktMapData *p = (const PktMapData *)buf;
				u32 w;
				if (p->h.type != PKT_MAP_DATA || n < sizeof *p || p->level != level || p->file != i || p->chunk >= chunks ||
				    (got[p->chunk >> 3] & (1 << (p->chunk & 7)))) continue;
				if (p->size != (p->chunk + 1 < chunks ? MAP_CHUNK : m->size - p->chunk * MAP_CHUNK) || n < sizeof *p + p->size) continue;
				SetFilePointer(out, (int)(p->chunk * MAP_CHUNK), 0, 0 /* FILE_BEGIN */);
				if (!WriteFile(out, buf + sizeof *p, p->size, &w, 0) || w != p->size) { why = "can't write the file (disk full?)"; goto done; }
				got[p->chunk >> 3] |= 1 << (p->chunk & 7);
				done_bytes += p->size;
				bytes_all += p->size;
				heard = 1;
			}
			if (heard) last_heard = now;
			if (g_dl_rekeyed) {   /* (only if the host restarted meanwhile) every piece asked for again */
				g_dl_rekeyed = 0;
				memset(g_req_chunk, 0, sizeof g_req_chunk);
			}
			while (lo < chunks && (got[lo >> 3] & (1 << (lo & 7)))) lo++;
			if (lo - grown_at >= win) {
				win = win + 32 > DL_WINDOW_MAX ? DL_WINDOW_MAX : win + 32;
				grown_at = lo;
			}
			/* ask for the pieces in the window not asked for yet, or not here DL_RTO_MS later */
			end = lo + win < chunks ? lo + win : chunks;
			for (u32 c = lo; c < end; c++) {
				u32 slot = c % DL_SLOTS;
				int due = !(got[c >> 3] & (1 << (c & 7))) &&
				          (g_req_chunk[slot] != c + 1 || now - g_req_time[slot] >= DL_RTO_MS);
				if (due) {
					if (g_req_chunk[slot] == c + 1) lost = 1;
					if (!run) run_start = c;
					run++;
					g_req_chunk[slot] = c + 1;
					g_req_time[slot] = now;
				}
				if (run && (!due || run == MAP_REQ_MAX || c + 1 == end)) {
					PktMapReq q;
					head(&q.h, PKT_MAP_REQ);
					q.level = level;
					q.file = i;
					q.chunk = run_start;
					q.count = run;
					send_to_host(&q, sizeof q);
					run = 0;
				}
			}
			if (lost && now - last_loss >= DL_RTO_MS) {
				win = win / 2 < DL_WINDOW_MIN ? DL_WINDOW_MIN : win / 2;
				grown_at = lo;
				last_loss = now;
			}
			if (now - last_draw >= DL_DRAW_MS) {
				u32 ms = now - began ? now - began : 1;
				size_text(s1, done_bytes, m->size);
				size_text(s2, m->size, m->size);
				speed_text(s3, bytes_all / ms * 1000 + bytes_all % ms * 1000 / ms);
				fmt(a, "Downloading (%d/%d)", left, ntheirs);
				fmt(b, "%s of %s (%s)", s1, s2, s3);
				dl_draw(a, b, done_bytes / (m->size / 100 + 1) > 100 ? 100 : done_bytes / (m->size / 100 + 1));
				last_draw = now;
			} else if (!heard) {
				Sleep(1);
			}
		}
		CloseHandle(out);
		out = INVALID_HANDLE_VALUE;
		if (hash_file(path) != m->hash) { why = "a file arrived damaged"; goto done; }
		log_msg("net: %s download: got %s (%u bytes)", what, m->path, m->size);
		left--;
	}
	cur = -1;

	/* 4. the old files out of the folder (to the backup), the new ones in */
	for (u32 i = 0; i < nmine; i++) {
		int k = find_file(theirs, ntheirs, mine[i].path);
		moved[i] = 0;
		if (k >= 0 && !need[k]) continue;
		fmt(path, "%s%s", dir, mine[i].path);
		fmt(to, "%s%s", backup, mine[i].path);
		if (!move_file(path, to)) {   /* put back what moved, and leave the map as it was */
			for (u32 j = 0; j < i; j++) {
				if (!moved[j]) continue;
				fmt(path, "%s%s", backup, mine[j].path);
				fmt(to, "%s%s", dir, mine[j].path);
				move_file(path, to);
			}
			why = "the map's files are in use";
			goto done;
		}
		moved[i] = 1;
	}
	for (u32 i = 0; i < ntheirs; i++) {
		if (!need[i]) continue;
		fmt(path, "%s%s", stage, theirs[i].path);
		fmt(to, "%s%s", dir, theirs[i].path);
		if (!move_file(path, to)) {
			log_msg("net: %s download: the map's folder is half updated; its old files are in %s", what, backup);
			why = "can't move the downloaded files into the map's folder";
			goto done;
		}
	}
	{
		char tail[32] = "";
		if (level < L0_SET) fmt(tail, "; the host's map is %08x", their_map);
		RemoveDirectoryA(stage);   /* (only when it's empty: a map's subfolders stay) */
		log_msg("net: %s download: done, %u bytes in %u ms%s%s%s", what, bytes_all, GetTickCount() - began,
		        nmine ? "; old files in " : "", nmine ? backup : "", tail);
	}
	ok = 1;

done:
	if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
	g_dl_why = why ? why : "?";
	if (!ok) {
		log_msg("net: %s download stopped: %s; this PC keeps its own version", what, g_dl_why);
		for (u32 i = 0; i < ntheirs && cur >= 0; i++) {   /* the downloaded files, left in the download folder */
			if (!need[i]) continue;
			fmt(path, "%s%s", stage, theirs[i].path);
			DeleteFileA(path);
			if ((int)i == cur) break;
		}
	}
	dl_lines_hide();
	if (got) VirtualFree(got, 0, 0x8000 /* MEM_RELEASE */);
	VirtualFree(theirs, 0, 0x8000);
	if (g_dl_quit) {
		PostQuitMessage(g_dl_quit & 0xffff);
		g_dl_quit = 0;
	}
	return ok;
}

/* The host's map into CustomLevels\<folder> (made when it isn't there). When the host turns out
 * to be on another map, that map's folder instead (only the files that differ, nothing when this
 * PC has it already), and folder is then that one's name. A folder this made stays only with a
 * map in it. */
static int map_fetch_into(u32 level, char *folder, u32 size)
{
	char dir[MAX_PATH];

	for (int pass = 0; pass < 2; pass++) {
		if (!custom_game_folder_path(folder, dir, sizeof dir)) { g_dl_why = "the map's folder path is too long"; return 0; }
		if (map_download_to(level, dir, folder)) return 1;
		RemoveDirectoryA(dir);   /* (only an empty one: one made here that nothing came into) */
		if (pass || !g_dl_host_folder[0]) return 0;
		log_msg("net: the host is on %s now, not %s: getting that map instead", g_dl_host_folder, folder);
		str_cpy(folder, size, g_dl_host_folder);
	}
	return 0;
}

/* The mounted level's folder, replaced by the host's version, mounted again; or the host's other
 * map, when it's on another one now, mounted in its place */
static int map_download(u32 level)
{
	const char *folder = custom_game_level_folder(level);
	char want[64];

	if (!custom_game_level_dir(level) || !folder) return 0;
	str_cpy(want, sizeof want, folder);
	if (!map_fetch_into(level, want, sizeof want)) return 0;
	if (!custom_game_mount_folder(level, want)) log_msg("net: map download: couldn't mount the new files");
	g_map_hash = hash_map(level);
	log_msg("net: map download: the map's files are now %08x", g_map_hash);
	g_problem = 0;
	return 1;
}

/* ---- level0 sync, the joiner's side (see "level0 sync") ------------------------------------ */
#define ZS_SCAN         (4u << 20)   /* bytes of a source file read at once */
#define ZS_PIECES_MAX   (256u << 10) /* ranges asked for, at most (more: the full download is as good) */

typedef struct { u32 off, len; } ZsPiece;

/* The list's weak sums in a hash table for zs_scan (the short last block is always downloaded);
 * have[] all 0. 0 when there's no memory (what was made is freed with zs_table_free) */
static int zs_table(const ZsHead *z, const u32 *e, int **headt, int **next, u8 **have, u32 *mask)
{
	u32 m;

	for (m = 1; m < z->nblocks && m < (1u << 20); m <<= 1) {}
	*mask = --m;
	*headt = VirtualAlloc(0, (m + 1) * 4, 0x3000, 4);
	*next = VirtualAlloc(0, z->nblocks * 4, 0x3000, 4);
	*have = VirtualAlloc(0, z->nblocks, 0x3000, 4);
	if (!*headt || !*next || !*have) return 0;
	memset(*headt, 0xff, (m + 1) * 4);
	for (u32 k = 0; k < z->nblocks; k++) {
		if ((k + 1) * z->block > z->size) { (*next)[k] = -1; continue; }
		(*next)[k] = (*headt)[e[2 * k] & m];
		(*headt)[e[2 * k] & m] = (int)k;
	}
	return 1;
}

static void zs_table_free(int **headt, int **next, u8 **have)
{
	if (*have) VirtualFree(*have, 0, 0x8000);
	if (*next) VirtualFree(*next, 0, 0x8000);
	if (*headt) VirtualFree(*headt, 0, 0x8000);
	*have = 0;
	*next = 0;
	*headt = 0;
}

/* The blocks not in have[] as the ranges the joiner asks for (consecutive blocks joined up to
 * MAP_CHUNK bytes), their bytes in *need. 0 when there would be more than ZS_PIECES_MAX: the
 * full download it is */
static int zs_pieces(const ZsHead *z, const u8 *have, ZsPiece *piece, u32 *npiece, u32 *need)
{
	*npiece = *need = 0;
	for (u32 k = 0; k < z->nblocks; k++) {
		if (have[k]) continue;
		u32 off = k * z->block, end = off + z->block > z->size ? z->size : off + z->block, n = *npiece;
		if (n && piece[n - 1].off + piece[n - 1].len == off && piece[n - 1].len + (end - off) <= MAP_CHUNK)
			piece[n - 1].len += end - off;
		else if (n < ZS_PIECES_MAX) {
			piece[n].off = off;
			piece[n].len = end - off;
			(*npiece)++;
		} else return 0;
		*need += end - off;
	}
	return 1;
}

/* Rolls over one of this PC's files, copying every block of the host's list it has (any offset)
 * into out (INVALID_HANDLE_VALUE: only marks them); have[] marks them. -1: cancelled (asked
 * every ZS_SCAN bytes) */
static int zs_scan(const char *path, const ZsHead *z, const u32 *e, int *headt, int *next, u32 mask,
                   u8 *have, u32 *nhave, HANDLE out, u8 *buf, int (*cancelled)(void))
{
	u32 B = z->block, avail = 0, p = 0, a = 0, b = 0, got, done = 0, last_pump = 0;
	int valid = 0;
	HANDLE f = CreateFileA(path, 0x80000000, 3, 0, 3, 0x80, 0);

	if (f == INVALID_HANDLE_VALUE) return 0;
	for (;;) {
		/* the bytes not looked at yet to the front, then more of the file after them */
		if (p) {
			memcpy(buf, buf + p, avail - p);   /* (forward copy: the regions may overlap, dst < src) */
			avail -= p;
			p = 0;
		}
		if (!ReadFile(f, buf + avail, ZS_SCAN + B - avail, &got, 0)) got = 0;
		avail += got;
		done += got;
		if (avail < B) break;
		if (done - last_pump >= ZS_SCAN) {
			last_pump = done;
			if (cancelled()) { CloseHandle(f); return -1; }
		}
		while (p + B <= avail) {
			int matched = 0;
			if (!valid) { zs_weak(buf + p, B, &a, &b); valid = 1; }
			u32 w = (a & 0xffff) | b << 16, strong = 0;
			/* blocks found leave their chain, so a long run of one content (zeros) isn't walked again */
			for (int *link = (int *)&headt[w & mask], k; (k = *link) >= 0;) {
				if (have[k]) { *link = next[k]; continue; }
				if (e[2 * k] != w || (strong ? strong : (strong = zs_strong(buf + p, B))) != e[2 * k + 1]) { link = &next[k]; continue; }
				u32 wr;
				if (out != INVALID_HANDLE_VALUE) {
					SetFilePointer(out, (int)(k * B), 0, 0);
					WriteFile(out, buf + p, B, &wr, 0);
				}
				have[k] = 1;
				(*nhave)++;
				matched = 1;
				*link = next[k];
			}
			if (*nhave == z->nblocks) break;
			if (matched) {   /* the next block likely follows on */
				p += B;
				valid = 0;
				continue;
			}
			if (p + B == avail) break;   /* the next byte isn't read yet */
			{
				u32 o = buf[p], n = buf[p + B];
				a += n - o;
				b += a - B * o;
			}
			p++;
		}
		if (*nhave == z->nblocks || !got) break;
	}
	CloseHandle(f);
	return 0;
}

/* The host's pair by its differences into dir (cache\<dat>-<raw>, relative), 1 when it's there.
 * 0: try the full download; -1: cancelled */
static int level0_sync(const char *dir)
{
	static u8 rbuf[2048];
	char folder[48], sigdir[MAX_PATH], rel[96], stage[MAX_PATH], path[MAX_PATH], to[MAX_PATH], a[128], b2[128], s1[32], s2[32], s3[32];
	u8 *list = 0, *have = 0, *buf = 0, *pgot = 0;
	int *headt = 0, *next = 0, result = 0;
	ZsPiece *piece = 0;
	HANDLE out = INVALID_HANDLE_VALUE;
	u32 began = GetTickCount(), fetched = 0, to_fetch_all = 0, full = 0;

	fmt(folder, "level0-%08x-%08x", g_l0_want[0], g_l0_want[1]);
	fmt(rel, "cache\\.sig\\%s\\", folder);
	if (!GetFullPathNameA(rel, sizeof sigdir, sigdir, 0)) return 0;
	{   /* 1. the block lists, like a map's files */
		char sigfolder[64];
		fmt(sigfolder, "%s-lists", folder);
		if (!map_download_to(L0_SIG, sigdir, sigfolder)) return g_dl_why && str_ieq_n(g_dl_why, "cancelled", 10) ? -1 : 0;
	}
	fmt(rel, "cache\\.download\\%s\\", folder);
	if (!GetFullPathNameA(rel, sizeof stage, stage, 0)) return 0;
	buf = VirtualAlloc(0, ZS_SCAN + 4096, 0x3000, 4);
	piece = VirtualAlloc(0, ZS_PIECES_MAX * sizeof *piece, 0x3000, 4);
	if (!buf || !piece) goto done;
	dl_lines_create();

	for (int fi = 0; fi < 2; fi++) {
		HANDLE lf;
		u32 lsize, got, nhave = 0, mask, npiece = 0, need_bytes = 0;
		const ZsHead *z;
		const u32 *e;

		/* the list */
		fmt(path, "%s%s.zs", sigdir, g_l0_names[fi]);
		lf = CreateFileA(path, 0x80000000, 3, 0, 3, 0x80, 0);
		if (lf == INVALID_HANDLE_VALUE) goto done;
		lsize = GetFileSize(lf, 0);
		list = VirtualAlloc(0, lsize + 4, 0x3000, 4);
		if (!list || !ReadFile(lf, list, lsize, &got, 0) || got != lsize) { CloseHandle(lf); goto done; }
		CloseHandle(lf);
		z = (const ZsHead *)list;
		e = (const u32 *)(z + 1);
		if (lsize < sizeof *z || z->magic != ZS_MAGIC || z->block != g_zs_block[fi] || !z->size ||
		    z->nblocks != (z->size + z->block - 1) / z->block || lsize != sizeof *z + z->nblocks * 8) {
			log_msg("net: level0 sync: the host's block list of %s is damaged", g_l0_names[fi]);
			goto done;
		}
		/* its weak sums in a hash table */
		if (!zs_table(z, e, &headt, &next, &have, &mask)) goto done;

		/* 2. what this PC has: its own file, then every version in the cache */
		fmt(path, "%s%s", stage, g_l0_names[fi]);
		make_dirs(path);
		out = CreateFileA(path, 0xc0000000 /* GENERIC_READ | GENERIC_WRITE */, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
		if (out == INVALID_HANDLE_VALUE) goto done;
		dl_draw("Looking for the host's level0 in your files...", "", 10);
		fmt(path, "GameDataFolder\\%s", g_l0_names[fi]);
		if (zs_scan(path, z, e, headt, next, mask, have, &nhave, out, buf, dl_cancelled) < 0) { result = -1; goto done; }
		{
			WIN32_FIND_DATAA fd;
			HANDLE fh = FindFirstFileA("cache\\*", &fd);
			if (fh != INVALID_HANDLE_VALUE) {
				do {
					if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.' || nhave == z->nblocks) continue;
					fmt(path, "cache\\%s", fd.cFileName);
					if (str_ieq_n(path, dir, sizeof path)) continue;
					fmt(path, "cache\\%s\\%s", fd.cFileName, g_l0_names[fi]);
					if (zs_scan(path, z, e, headt, next, mask, have, &nhave, out, buf, dl_cancelled) < 0) { FindClose(fh); result = -1; goto done; }
				} while (FindNextFileA(fh, &fd));
				FindClose(fh);
			}
		}
		/* 3. the rest from the host, as ranges of at most MAP_CHUNK bytes */
		if (!zs_pieces(z, have, piece, &npiece, &need_bytes)) {
			log_msg("net: level0 sync: too much of %s differs, the full download it is", g_l0_names[fi]);
			goto done;
		}
		log_msg("net: level0 sync: %s: %u of %u blocks of %u bytes found in this PC's files; %u bytes to download in %u pieces",
		        g_l0_names[fi], nhave, z->nblocks, z->block, need_bytes, npiece);
		to_fetch_all += need_bytes;
		full += z->size;
		pgot = VirtualAlloc(0, npiece + 1, 0x3000, 4);
		if (!pgot) goto done;
		{
			u32 lo = 0, win = 64, grown_at = 0, last_loss = 0, last_draw = 0, last_heard = GetTickCount(), done_bytes = 0, left = npiece;
			u32 *asked = VirtualAlloc(0, (npiece + 1) * 4, 0x3000, 4);
			if (!asked) goto done;
			while (left) {
				u32 now = GetTickCount(), n;
				int heard = 0, lost = 0;
				if (dl_cancelled()) { VirtualFree(asked, 0, 0x8000); result = -1; goto done; }
				if (now - last_heard > LOST_MS) {
					VirtualFree(asked, 0, 0x8000);
					log_msg("net: level0 sync: the host stopped answering");
					join_gone(GONE_SILENT, "the level0 sync");
					goto done;
				}
				while ((n = dl_receive(rbuf, sizeof rbuf))) {
					const PktL0Data *d = (const PktL0Data *)rbuf;
					u32 lo2 = 0, hi = npiece, w;
					if (d->h.type != PKT_L0_DATA || n < sizeof *d || d->file != (u32)fi || n < sizeof *d + d->size) continue;
					while (lo2 < hi) { u32 m = (lo2 + hi) / 2; if (piece[m].off < d->off) lo2 = m + 1; else hi = m; }
					if (lo2 >= npiece || piece[lo2].off != d->off || piece[lo2].len != d->size || pgot[lo2]) continue;
					SetFilePointer(out, (int)d->off, 0, 0);
					if (!WriteFile(out, rbuf + sizeof *d, d->size, &w, 0) || w != d->size) { VirtualFree(asked, 0, 0x8000); goto done; }
					pgot[lo2] = 1;
					left--;
					done_bytes += d->size;
					fetched += d->size;
					heard = 1;
				}
				if (heard) last_heard = now;
				if (g_dl_rekeyed) { g_dl_rekeyed = 0; memset(asked, 0, (npiece + 1) * 4); }
				while (lo < npiece && pgot[lo]) lo++;
				if (lo - grown_at >= win) { win = win + 32 > DL_WINDOW_MAX ? DL_WINDOW_MAX : win + 32; grown_at = lo; }
				{
					PktL0Req q;
					u32 end = lo + win < npiece ? lo + win : npiece;
					memset(&q, 0, sizeof q);
					for (u32 c = lo; c < end; c++) {
						if (pgot[c] || (asked[c] && now - asked[c] < DL_RTO_MS)) continue;
						if (asked[c]) lost = 1;
						asked[c] = now ? now : 1;
						q.r[q.count].off = piece[c].off;
						q.r[q.count].len = (u16)piece[c].len;
						if (++q.count == ZS_PAIRS) {
							head(&q.h, PKT_L0_REQ);
							q.file = (u32)fi;
							send_to_host(&q, sizeof q);
							q.count = 0;
						}
					}
					if (q.count) {
						head(&q.h, PKT_L0_REQ);
						q.file = (u32)fi;
						send_to_host(&q, sizeof q);
					}
				}
				if (lost && now - last_loss >= DL_RTO_MS) { win = win / 2 < DL_WINDOW_MIN ? DL_WINDOW_MIN : win / 2; grown_at = lo; last_loss = now; }
				if (now - last_draw >= DL_DRAW_MS) {
					u32 ms = now - began ? now - began : 1;
					size_text(s1, done_bytes, need_bytes);
					size_text(s2, need_bytes, need_bytes);
					speed_text(s3, fetched / ms * 1000 + fetched % ms * 1000 / ms);
					fmt(a, "Downloading the host's level0 (%d/2): only what differs", fi + 1);
					fmt(b2, "%s of %s (%s)", s1, s2, s3);
					dl_draw(a, b2, need_bytes ? done_bytes / (need_bytes / 100 + 1) : 100);
					last_draw = now;
				} else if (!heard) Sleep(1);
			}
			VirtualFree(asked, 0, 0x8000);
		}
		/* 4. the file as the host has it, or nothing */
		SetFilePointer(out, (int)z->size, 0, 0);
		SetEndOfFile(out);
		CloseHandle(out);
		out = INVALID_HANDLE_VALUE;
		fmt(path, "%s%s", stage, g_l0_names[fi]);
		if (hash_file(path) != g_l0_want[fi]) {
			log_msg("net: level0 sync: the rebuilt %s isn't the host's; the full download it is", g_l0_names[fi]);
			goto done;
		}
		VirtualFree(pgot, 0, 0x8000); pgot = 0;
		zs_table_free(&headt, &next, &have);
		VirtualFree(list, 0, 0x8000); list = 0;
	}
	/* 5. into the cache folder */
	for (int fi = 0; fi < 2; fi++) {
		fmt(path, "%s%s", stage, g_l0_names[fi]);
		fmt(rel, "%s\\%s", dir, g_l0_names[fi]);
		if (!GetFullPathNameA(rel, sizeof to, to, 0) || !move_file(path, to)) goto done;
	}
	RemoveDirectoryA(stage);
	for (int fi = 0; fi < 2; fi++) {   /* the block lists did their job */
		fmt(path, "%s%s.zs", sigdir, g_l0_names[fi]);
		DeleteFileA(path);
	}
	RemoveDirectoryA(sigdir);
	log_msg("net: level0 sync: done in %u ms: %u bytes downloaded (the whole pair is %u)", GetTickCount() - began, to_fetch_all, full);
	result = 1;

done:
	if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
	if (pgot) VirtualFree(pgot, 0, 0x8000);
	zs_table_free(&headt, &next, &have);
	if (list) VirtualFree(list, 0, 0x8000);
	if (buf) VirtualFree(buf, 0, 0x8000);
	if (piece) VirtualFree(piece, 0, 0x8000);
	if (result <= 0) {   /* what was rebuilt goes */
		for (int fi = 0; fi < 2; fi++) {
			fmt(path, "%s%s", stage, g_l0_names[fi]);
			DeleteFileA(path);
		}
		RemoveDirectoryA(stage);
	}
	dl_lines_hide();
	return result;
}

/* The stock AE level0 pairs ("A new player's download", "level0 patches") */
static const u32 g_l0_stock[][2] = {
	{ 0xf40ec301u, 0x6091538bu },   /* AE core, XML patches in (Linux, 2026-11-01) */
	{ 0xe19686a1u, 0xae11addfu },   /* AE core without its XML patches (an install whose XmlTools didn't run) */
};

/* ---- level0 patches: the host's pair from one this PC has (level0_patch.c) --------------------- *
 * Before the sync, a joiner asks the host which level0 pairs it can make a patch from (L0_BASES:
 * stock AE pairs first, then its GameDataFolder pair and its cache's, each as "<dat>-<raw>"
 * hashes), takes the first one it has itself, and downloads the patches from that pair to the
 * host's (L0_PATCH + its index: "level0_Final.dat.zp" and ".raw.zp", as a map's files). The host
 * makes them on a thread the first time (a few seconds; the joiner waits up to L0P_WAIT_MS) and
 * keeps them in AE\cache\.patch\<its pair>-<base>\. The joiner rebuilds the host's files from its
 * own (level0_patch.c l0p_apply, checked against the host's hashes) into the cache folder the sync
 * and the full download use. Anything that doesn't work out: the sync, then the full download, as
 * before. Measured with the same settings (zstd CLI): a 197.6 MB modded pair from a stock one is
 * 8.2 MB of patches where the sync sent 35 MB. A host without patches (older Arklite) doesn't
 * answer L0_BASES: the joiner goes on after L0P_ASK_MS. */

static struct {
	char target[20], tdir[64];          /* the pair being sent ("%08x-%08x") and its folder */
	u32 thash[2];
	char name[L0P_BASES][20], dir[L0P_BASES][64];   /* the bases: cache folder names, where their files are */
	u32 bhash[L0P_BASES][2], n;
	volatile int state[L0P_BASES];      /* 0 not made, 1 making, 2 ready, -1 can't be */
	MapFile file[L0P_BASES][2];
	volatile int busy;                  /* a thread is making one */
	int had_van;                        /* the list was made with vanilla's pair known */
	HANDLE f;                           /* the patch file being sent */
	int f_base, f_file;
} g_l0p = { .f = INVALID_HANDLE_VALUE, .f_base = -1 };

static int pair_name_parse(const char *s, u32 *h)
{
	u32 v[2] = { 0, 0 };
	for (int k = 0; k < 2; k++) {
		for (int i = 0; i < 8; i++) {
			char c = *s++;
			u32 d = c >= '0' && c <= '9' ? (u32)(c - '0') : c >= 'a' && c <= 'f' ? (u32)(c - 'a' + 10) : 16;
			if (d > 15) return 0;
			v[k] = v[k] << 4 | d;
		}
		if (k == 0 && *s++ != '-') return 0;
	}
	if (*s) return 0;
	h[0] = v[0];
	h[1] = v[1];
	return 1;
}

static u32 file_size_of(const char *path)
{
	WIN32_FIND_DATAA fd;
	HANDLE f = FindFirstFileA(path, &fd);
	if (f == INVALID_HANDLE_VALUE) return 0xffffffffu;
	FindClose(f);
	return fd.nFileSizeLow;
}

/* Both files of a pair in dir */
static int pair_here(const char *dir)
{
	char path[MAX_PATH];
	for (int i = 0; i < 2; i++) {
		fmt(path, "%s\\%s", dir, g_l0_names[i]);
		if (file_size_of(path) == 0xffffffffu) return 0;
	}
	return 1;
}

/* AEInstaller\vanilla's level0 pair: every AE install keeps it (the AE Installer makes the game's
 * files from it), so it's the base a host offers first. Its hashes, worked out once on a thread from
 * Arklite's start and kept in Arklite.ini [net] vanilla_level0 with the files' sizes and times
 * (2026-11-16: ca88ebe7 c95d2e7c in three AE installs; a 197.6 MB mod's patch from it 7.45 MB, from a
 * stock AE pair 7.36 MB) */
#define VANILLA_DIR "AEInstaller\\vanilla"
static struct { volatile int state; u32 h[2]; char key[64]; } g_van;   /* state: 0 not asked, 1 hashing, 2 known, -1 none */

static int van_key(char *key)
{
	u32 v[6];
	for (int fi = 0; fi < 2; fi++) {
		WIN32_FIND_DATAA fd;
		char path[64];
		HANDLE f;
		fmt(path, VANILLA_DIR "\\%s", g_l0_names[fi]);
		if ((f = FindFirstFileA(path, &fd)) == INVALID_HANDLE_VALUE) return 0;
		FindClose(f);
		v[3 * fi] = fd.nFileSizeLow;
		v[3 * fi + 1] = fd.ftLastWriteTime[0];
		v[3 * fi + 2] = fd.ftLastWriteTime[1];
	}
	fmt(key, "%08x%08x%08x-%08x%08x%08x", v[0], v[1], v[2], v[3], v[4], v[5]);
	return 1;
}

static u32 WINAPI van_thread(void *unused)
{
	u8 *buf = VirtualAlloc(0, 1 << 20, 0x3000, 4);
	u32 h[2] = { 0x811c9dc5u, 0x811c9dc5u }, got, t0 = GetTickCount();
	int ok = buf != 0;
	char path[64], line[96];
	for (int fi = 0; fi < 2 && ok; fi++) {   /* (hash_file's way, with a buffer of its own: this is another thread) */
		HANDLE f;
		fmt(path, VANILLA_DIR "\\%s", g_l0_names[fi]);
		f = CreateFileA(path, 0x80000000, 3, 0, 3, 0x80, 0);
		if (f == INVALID_HANDLE_VALUE) { ok = 0; break; }
		while (ReadFile(f, buf, 1 << 20, &got, 0) && got) h[fi] = hash_words(h[fi], buf, got);
		CloseHandle(f);
	}
	if (buf) VirtualFree(buf, 0, 0x8000);
	if (ok) {
		g_van.h[0] = h[0];
		g_van.h[1] = h[1];
		fmt(line, "%s %08x %08x", g_van.key, h[0], h[1]);
		WritePrivateProfileStringA("net", "vanilla_level0", line, ini_path());
		log_msg("net: " VANILLA_DIR "'s level0 is %08x %08x (%u ms): level0 patches can be made from it", h[0], h[1], GetTickCount() - t0);
	}
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	g_van.state = ok ? 2 : -1;
	return 0;
}

/* AEInstaller\vanilla's pair hashes: 1 when known (from Arklite.ini, or the thread this starts) */
static int vanilla_pair(u32 *h)
{
	char saved[160];
	u32 n;
	if (g_van.state == 2) {
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		h[0] = g_van.h[0];
		h[1] = g_van.h[1];
		return 1;
	}
	if (g_van.state) return 0;
	if (!van_key(g_van.key)) { g_van.state = -1; return 0; }
	GetPrivateProfileStringA("net", "vanilla_level0", "", saved, sizeof saved, ini_path());
	n = str_len(g_van.key);
	if (str_ieq_n(saved, g_van.key, n) && saved[n] == ' ' && str_len(saved) == n + 18 && saved[n + 9] == ' ') {
		saved[n + 9] = '-';
		if (pair_name_parse(saved + n + 1, g_van.h)) {
			g_van.state = 2;
			h[0] = g_van.h[0];
			h[1] = g_van.h[1];
			return 1;
		}
	}
	g_van.state = 1;
	if (!CreateThread(0, 0, van_thread, 0, 0, 0)) g_van.state = -1;
	return 0;
}

/* This PC's GameDataFolder pair (what it runs when it hasn't switched to a host's) */
static void installed_pair(u32 *h)
{
	h[0] = g_l0_active[0] ? g_l0_installed[0] : g_files[2];
	h[1] = g_l0_active[0] ? g_l0_installed[1] : g_files[3];
}

/* The folder of the pair named so on this PC (GameDataFolder or the cache), 1 when it's here */
static int pair_dir(const char *name, char *dir, u32 size)
{
	u32 h[2], mine[2];
	if (!pair_name_parse(name, h)) return 0;
	fmt(dir, "cache\\%s", name);
	if (pair_here(dir)) return 1;
	installed_pair(mine);
	if (h[0] == mine[0] && h[1] == mine[1] && (mine[0] || mine[1])) {
		str_cpy(dir, size, "GameDataFolder");
		return 1;
	}
	if (vanilla_pair(mine) && h[0] == mine[0] && h[1] == mine[1] && pair_here(VANILLA_DIR)) {
		str_cpy(dir, size, VANILLA_DIR);
		return 1;
	}
	return 0;
}

static void l0p_add(const char *name, const char *dir)
{
	u32 h[2];
	if (g_l0p.n >= L0P_BASES || !pair_name_parse(name, h) || str_ieq_n(name, g_l0p.target, sizeof g_l0p.target)) return;
	for (u32 i = 0; i < g_l0p.n; i++)
		if (str_ieq_n(g_l0p.name[i], name, sizeof g_l0p.name[i])) return;
	str_cpy(g_l0p.name[g_l0p.n], sizeof g_l0p.name[0], name);
	str_cpy(g_l0p.dir[g_l0p.n], sizeof g_l0p.dir[0], dir);
	g_l0p.bhash[g_l0p.n][0] = h[0];
	g_l0p.bhash[g_l0p.n][1] = h[1];
	g_l0p.state[g_l0p.n] = 0;
	g_l0p.n++;
}

/* The host's bases for the pair it runs now (made again when that changed); 0 while a thread works */
static int l0p_bases(void)
{
	char name[20], dir[64];
	u32 mine[2];
	fmt(name, "%08x-%08x", g_files[2], g_files[3]);
	if (g_l0p.n && str_ieq_n(name, g_l0p.target, sizeof name) && (g_l0p.had_van || g_van.state != 2)) return 1;
	if (g_l0p.busy) return 0;
	g_l0p.had_van = g_van.state == 2;
	if (g_l0p.f != INVALID_HANDLE_VALUE) CloseHandle(g_l0p.f);
	g_l0p.f = INVALID_HANDLE_VALUE;
	g_l0p.f_base = -1;
	g_l0p.n = 0;
	str_cpy(g_l0p.target, sizeof g_l0p.target, name);
	str_cpy(g_l0p.tdir, sizeof g_l0p.tdir, g_l0_active[0] ? g_l0_active : "GameDataFolder");
	g_l0p.thash[0] = g_files[2];
	g_l0p.thash[1] = g_files[3];
	installed_pair(mine);
	if (vanilla_pair(mine) && pair_here(VANILLA_DIR)) {   /* every AE install has it */
		fmt(name, "%08x-%08x", mine[0], mine[1]);
		l0p_add(name, VANILLA_DIR);
	}
	installed_pair(mine);
	for (u32 i = 0; i < sizeof g_l0_stock / sizeof g_l0_stock[0]; i++) {   /* then stock AE: most joiners have one */
		fmt(name, "%08x-%08x", g_l0_stock[i][0], g_l0_stock[i][1]);
		if (pair_dir(name, dir, sizeof dir)) l0p_add(name, dir);
	}
	fmt(name, "%08x-%08x", mine[0], mine[1]);
	if (!g_l0_active[0] ? 0 : pair_here("GameDataFolder")) l0p_add(name, "GameDataFolder");
	{
		WIN32_FIND_DATAA fd;
		HANDLE fh = FindFirstFileA("cache\\*", &fd);
		if (fh != INVALID_HANDLE_VALUE) {
			do {
				if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || str_len(fd.cFileName) != 17) continue;
				fmt(dir, "cache\\%s", fd.cFileName);
				if (pair_here(dir)) l0p_add(fd.cFileName, dir);
			} while (FindNextFileA(fh, &fd));
			FindClose(fh);
		}
	}
	log_msg("net: level0 patches: %u level0 pair(s) here to make one from for %s", g_l0p.n, g_l0p.target);
	return 1;
}

/* One patch made at a time (the Host page's measure and a joiner's request): memory, and the same files */
static volatile long g_l0p_making;
static void l0p_lock(void) { while (__sync_lock_test_and_set(&g_l0p_making, 1)) Sleep(50); }
static void l0p_unlock(void) { __sync_lock_release(&g_l0p_making); }

/* The thread: base k's two patches, made or found from before */
static u32 WINAPI l0p_thread(void *arg)
{
	int k = (int)(u32)arg, ok = 1;
	char dir[MAX_PATH], out[MAX_PATH], base[MAX_PATH], target[MAX_PATH];
	const char *why = "?";
	u32 t0 = GetTickCount(), made = 0;
	fmt(dir, "cache\\.patch\\%s-%s\\", g_l0p.target, g_l0p.name[k]);
	l0p_lock();
	for (int i = 0; i < 2 && ok; i++) {
		u32 bsize, tsize;
		fmt(out, "%s%s.zp", dir, g_l0_names[i]);
		make_dirs(out);
		fmt(base, "%s\\%s", g_l0p.dir[k], g_l0_names[i]);
		fmt(target, "%s\\%s", g_l0p.tdir, g_l0_names[i]);
		bsize = file_size_of(base);
		tsize = file_size_of(target);
		if (bsize == 0xffffffffu || tsize == 0xffffffffu) { ok = 0; why = "a level0 file is missing"; break; }
		if (!l0p_check(out, bsize, g_l0p.bhash[k][i], tsize, g_l0p.thash[i])) {
			ok = l0p_make(base, g_l0p.bhash[k][i], target, g_l0p.thash[i], out, &why);
			made = 1;
		}
		if (ok) {
			str_cpy(g_l0p.file[k][i].path, MAP_PATH, g_l0_names[i]);
			str_cpy(g_l0p.file[k][i].path + str_len(g_l0_names[i]), MAP_PATH - str_len(g_l0_names[i]), ".zp");
			g_l0p.file[k][i].size = file_size_of(out);
			g_l0p.file[k][i].hash = hash_file(out);
		}
	}
	l0p_unlock();
	if (ok) log_msg("net: level0 patches from %s ready%s: %u + %u bytes (%u ms)", g_l0p.name[k], made ? "" : " (made before)",
	                g_l0p.file[k][0].size, g_l0p.file[k][1].size, GetTickCount() - t0);
	else log_msg("net: level0 patches from %s can't be made: %s", g_l0p.name[k], why);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	g_l0p.state[k] = ok ? 2 : -1;
	g_l0p.busy = 0;
	return 0;
}

/* L0_BASES and L0_PATCH + k requests */
static void l0p_serve(const u8 *buf, u32 n, const SOCKADDR_IN *to, u32 level)
{
	const PktHead *h = (const PktHead *)buf;
	PktMapList p;
	u32 k = level - L0_PATCH;
	if (!g_files[2] && !g_files[3]) return;
	if (!l0p_bases()) return;   /* (a thread works: the joiner asks again) */
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	if (level == L0_BASES) {
		if (h->type != PKT_MAP_LIST_REQ || n < sizeof(PktMapListReq)) return;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_MAP_LIST);
		p.level = L0_BASES;
		p.total = p.count = g_l0p.n;
		for (u32 i = 0; i < g_l0p.n; i++) str_cpy(p.f[i].path, MAP_PATH, g_l0p.name[i]);
		send_to(&p, sizeof p, to);
		return;
	}
	if (k < g_l0p.n && g_l0p.state[k] == 0 && !g_l0p.busy) {
		g_l0p.busy = 1;
		g_l0p.state[k] = 1;
		log_msg("net: level0 patches: making the ones from %s for a joiner", g_l0p.name[k]);
		if (!CreateThread(0, 0, l0p_thread, (void *)k, 0, 0)) g_l0p.state[k] = -1, g_l0p.busy = 0;
	}
	if (k < g_l0p.n && (g_l0p.state[k] == 1 || (g_l0p.state[k] == 0 && g_l0p.busy))) return;   /* (the joiner waits) */
	if (h->type == PKT_MAP_LIST_REQ && n >= sizeof(PktMapListReq)) {
		const PktMapListReq *q = (const PktMapListReq *)buf;
		memset(&p, 0, sizeof p);
		head(&p.h, PKT_MAP_LIST);
		p.level = level;
		p.first = q->first;
		if (k < g_l0p.n && g_l0p.state[k] == 2) {   /* (otherwise no files: there's no patch from that pair) */
			p.total = 2;
			for (u32 i = q->first; i < 2; i++) p.f[p.count++] = g_l0p.file[k][i];
		}
		send_to(&p, sizeof p, to);
	} else if (h->type == PKT_MAP_REQ && n >= sizeof(PktMapReq) && k < g_l0p.n && g_l0p.state[k] == 2) {
		const PktMapReq *q = (const PktMapReq *)buf;
		char path[MAX_PATH];
		if (q->file >= 2 || !q->count || q->count > MAP_REQ_MAX) return;
		if (g_l0p.f == INVALID_HANDLE_VALUE || g_l0p.f_base != (int)k || g_l0p.f_file != (int)q->file) {
			if (g_l0p.f != INVALID_HANDLE_VALUE) CloseHandle(g_l0p.f);
			fmt(path, "cache\\.patch\\%s-%s\\%s", g_l0p.target, g_l0p.name[k], g_l0p.file[k][q->file].path);
			g_l0p.f = CreateFileA(path, 0x80000000, 3, 0, 3, 0x80, 0);
			g_l0p.f_base = (int)k;
			g_l0p.f_file = (int)q->file;
		}
		if (g_l0p.f != INVALID_HANDLE_VALUE) send_chunks(g_l0p.f, g_l0p.file[k][q->file].size, q, to);
	}
}

/* -- The joiner's side -- */

static const char *g_l0p_what;   /* (l0p_progress's line) */

static int l0p_progress(u32 piece, u32 pieces)
{
	char b[64];
	fmt(b, "piece %u of %u", piece, pieces);
	dl_draw(g_l0p_what, b, pieces ? piece * 100 / pieces : 100);
	return dl_cancelled();
}

/* The host's pair into dir from a patch: 1, 0 (the sync's turn) or -1 (cancelled) */
static int level0_patch(const char *dir)
{
	static u8 rbuf[2048];
	MapFile bases[L0P_BASES];
	char folder[48], rel[96], pdir[MAX_PATH], stage[MAX_PATH], bdir[64], path[MAX_PATH], patch[MAX_PATH], to[MAX_PATH], line[96];
	u32 nb = 0, got_list = 0, last_req = 0, t0 = GetTickCount(), k, bh[2];
	int result = 0;

	/* 1. what the host can make a patch from */
	dl_lines_create();
	while (!got_list && GetTickCount() - t0 < L0P_ASK_MS) {
		u32 now = GetTickCount(), n;
		if (dl_cancelled()) { dl_lines_hide(); return -1; }
		if (!last_req || now - last_req >= DL_RTO_MS || g_dl_rekeyed) {
			PktMapListReq q;
			memset(&q, 0, sizeof q);
			head(&q.h, PKT_MAP_LIST_REQ);
			q.level = L0_BASES;
			send_to_host(&q, sizeof q);
			last_req = now ? now : 1;
			g_dl_rekeyed = 0;
		}
		while ((n = dl_receive(rbuf, sizeof rbuf))) {
			const PktMapList *p = (const PktMapList *)rbuf;
			if (p->h.type != PKT_MAP_LIST || n < sizeof *p || p->level != L0_BASES || p->count > L0P_BASES) continue;
			for (u32 i = 0; i < p->count; i++) {
				bases[i] = p->f[i];
				bases[i].path[MAP_PATH - 1] = 0;
			}
			nb = p->count;
			got_list = 1;
		}
		dl_draw("Asking the host for a small patch of its level0...", "", 10);
		Sleep(1);
	}
	dl_lines_hide();
	if (!got_list) {
		log_msg("net: level0 patch: the host doesn't make patches (no answer in %u ms)", L0P_ASK_MS);
		return 0;
	}
	/* 2. the first of them this PC has */
	for (k = 0; k < nb && !pair_dir(bases[k].path, bdir, sizeof bdir); k++)
		;
	if (k == nb) {
		log_msg("net: level0 patch: none of the host's %u level0 pair(s) to patch from is here", nb);
		return 0;
	}
	pair_name_parse(bases[k].path, bh);
	log_msg("net: level0 patch: from %s (%s)", bases[k].path, bdir);
	/* 3. the patches, as a map's files */
	fmt(folder, "level0-%08x-%08x", g_l0_want[0], g_l0_want[1]);
	fmt(rel, "cache\\.patch-in\\%s\\", folder);
	if (!GetFullPathNameA(rel, sizeof pdir, pdir, 0)) return 0;
	{
		char pfolder[64];
		fmt(pfolder, "%s-from-%s", folder, bases[k].path);
		if (!map_download_to(L0_PATCH + k, pdir, pfolder)) return g_dl_why && str_ieq_n(g_dl_why, "cancelled", 10) ? -1 : 0;
	}
	/* 4. the host's files out of this PC's and the patches */
	fmt(rel, "cache\\.download\\%s\\", folder);
	if (!GetFullPathNameA(rel, sizeof stage, stage, 0)) goto done;
	dl_lines_create();
	for (int fi = 0; fi < 2; fi++) {
		const char *why;
		char base[MAX_PATH];
		int r;
		u32 a = GetTickCount();
		fmt(patch, "%s%s.zp", pdir, g_l0_names[fi]);
		fmt(base, "%s\\%s", bdir, g_l0_names[fi]);
		fmt(path, "%s%s", stage, g_l0_names[fi]);
		make_dirs(path);
		fmt(line, "Making the host's level0 from yours (%d/2)", fi + 1);
		g_l0p_what = line;
		r = l0p_apply(patch, base, bh[fi], path, l0p_progress, &why);
		if (r < 0) { result = -1; goto done; }
		if (!r) { log_msg("net: level0 patch: %s couldn't be made: %s", g_l0_names[fi], why); goto done; }
		if (hash_file(path) != g_l0_want[fi]) { log_msg("net: level0 patch: the %s it made isn't the host's", g_l0_names[fi]); goto done; }
		log_msg("net: level0 patch: %s made from %u bytes of patch in %u ms", g_l0_names[fi], file_size_of(patch), GetTickCount() - a);
	}
	/* 5. into the cache folder */
	for (int fi = 0; fi < 2; fi++) {
		fmt(path, "%s%s", stage, g_l0_names[fi]);
		fmt(rel, "%s\\%s", dir, g_l0_names[fi]);
		if (!GetFullPathNameA(rel, sizeof to, to, 0) || !move_file(path, to)) goto done;
	}
	RemoveDirectoryA(stage);
	log_msg("net: level0 patch: done in %u ms", GetTickCount() - t0);
	result = 1;

done:
	for (int fi = 0; fi < 2; fi++) {   /* the patches did their job (or failed it) */
		fmt(patch, "%s%s.zp", pdir, g_l0_names[fi]);
		DeleteFileA(patch);
		if (result != 1) {
			fmt(path, "%s%s", stage, g_l0_names[fi]);
			DeleteFileA(path);
		}
	}
	RemoveDirectoryA(pdir);
	if (result != 1) RemoveDirectoryA(stage);
	dl_lines_hide();
	return result;
}

/* ---- A new player's download (the Host Game screen) ----------------------------------------- *
 * What a player with no mods (AE's stock level0, no custom maps, nothing in AE\cache) downloads the
 * first time they join this PC's game, in bytes of the files (packet headers not counted):
 *   - a custom level: its whole folder, what map_can_serve lists (Join's Play fetches it first,
 *     see "Map download"); an original level: nothing (it can't be sent);
 *   - level0: nothing when this PC's pair is a stock AE one (g_l0_stock); otherwise what level0
 *     sync would send, measured the joiner's way on a thread: this PC's block lists (sent first),
 *     rolled over the joiner's stock level0, plus the ranges a joiner would ask for. Where a file
 *     has more than ZS_PIECES_MAX ranges the joiner gives up and downloads the whole pair after
 *     what it already fetched, and so does this count. The stock level0 is a stock pair in
 *     AE\cache when there is one, else AEInstaller\vanilla (the level0 every AE install keeps),
 *     which counts a little more: on 2026-11-09 a 197.6 MB mod measured 39.9 MB against vanilla
 *     where the real sync from a stock AE level0 had sent 35.0 MB; on a 499 MB mod the two bases
 *     were within 1% (zsim: 11.58 vs 11.53 MB of the .dat, 328.4 vs 325.9 MB of the .raw).
 * The level0 part takes seconds (both pairs read), so it's kept in Arklite.ini [host] join_level0
 * as "<GameDataFolder pair's sizes and times>|<base folder> <bytes>". */

static struct {
	volatile int state;                 /* 0 none, 1 measuring, 2 done, -1 failed */
	char key[160];                      /* the pair the state is for and the base (jc_key) */
	char base[64];                      /* the stock level0 measured against */
	u32 bytes, lists, full, hash[2];
	int stock, reported, have_hash;
} g_jc;

static int jc_never(void) { return 0; }
#define JC_PATCH_BASE "patch from AEInstaller\\vanilla"   /* (g_jc.base: measured as level0 patches, not the sync) */

static u32 WINAPI jc_measure(void *unused)
{
	u8 *buf = VirtualAlloc(0, ZS_SCAN + 4096, 0x3000, 4), *list[2] = { 0, 0 }, *have = 0;
	ZsPiece *piece = VirtualAlloc(0, ZS_PIECES_MAX * sizeof *piece, 0x3000, 4);
	int *headt = 0, *next = 0, ok = buf && piece;
	u32 lsize[2], total = 0, full = 0;
	char path[MAX_PATH];

	for (int fi = 0; fi < 2 && ok; fi++) {
		fmt(path, "GameDataFolder\\%s", g_l0_names[fi]);
		ok = (list[fi] = zs_list_file(path, g_zs_block[fi], buf, &lsize[fi], &g_jc.hash[fi])) != 0;
	}
	g_jc.stock = 0;
	for (u32 i = 0; ok && i < sizeof g_l0_stock / sizeof g_l0_stock[0]; i++)
		if (g_jc.hash[0] == g_l0_stock[i][0] && g_jc.hash[1] == g_l0_stock[i][1]) g_jc.stock = 1;
	if (ok && !g_jc.stock && str_ieq_n(g_jc.base, JC_PATCH_BASE, sizeof JC_PATCH_BASE)) {
		/* the patches a joiner gets from vanilla (see "level0 patches"), made now and kept for them */
		char dir[96], out[MAX_PATH], target[64], base[64];
		const char *why = "?";
		g_jc.lists = 0;
		g_jc.full = full = ((const ZsHead *)list[0])->size + ((const ZsHead *)list[1])->size;
		fmt(dir, "cache\\.patch\\%08x-%08x-%08x-%08x\\", g_jc.hash[0], g_jc.hash[1], g_van.h[0], g_van.h[1]);
		l0p_lock();
		for (int fi = 0; fi < 2 && ok; fi++) {
			fmt(out, "%s%s.zp", dir, g_l0_names[fi]);
			make_dirs(out);
			fmt(target, "GameDataFolder\\%s", g_l0_names[fi]);
			fmt(base, VANILLA_DIR "\\%s", g_l0_names[fi]);
			if (!l0p_check(out, file_size_of(base), g_van.h[fi], ((const ZsHead *)list[fi])->size, g_jc.hash[fi]) &&
			    !l0p_make(base, g_van.h[fi], target, g_jc.hash[fi], out, &why)) {
				log_msg("net: a new player's download: no level0 patch from vanilla (%s)", why);
				ok = 0;
				break;
			}
			total += file_size_of(out);
		}
		l0p_unlock();
	} else if (ok && !g_jc.stock) {
		g_jc.lists = total = lsize[0] + lsize[1];
		g_jc.full = full = ((const ZsHead *)list[0])->size + ((const ZsHead *)list[1])->size;
		for (int fi = 0; fi < 2 && ok; fi++) {
			const ZsHead *z = (const ZsHead *)list[fi];
			const u32 *e = (const u32 *)(z + 1);
			u32 mask, nhave = 0, npiece, need;
			if (!(ok = zs_table(z, e, &headt, &next, &have, &mask))) break;
			fmt(path, "%s\\%s", g_jc.base, g_l0_names[fi]);
			zs_scan(path, z, e, headt, next, mask, have, &nhave, INVALID_HANDLE_VALUE, buf, jc_never);
			if (!zs_pieces(z, have, piece, &npiece, &need)) {
				total += full;   /* the whole pair after what was fetched */
				break;
			}
			total += need;
			zs_table_free(&headt, &next, &have);
		}
	}
	zs_table_free(&headt, &next, &have);
	for (int fi = 0; fi < 2; fi++)
		if (list[fi]) VirtualFree(list[fi], 0, 0x8000);
	if (piece) VirtualFree(piece, 0, 0x8000);
	if (buf) VirtualFree(buf, 0, 0x8000);
	g_jc.bytes = total;
	g_jc.have_hash = ok;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	g_jc.state = ok ? 2 : -1;
	return 0;
}

/* GameDataFolder's pair by sizes and times and the base it's measured against (a stock pair in
 * the cache, else AEInstaller\\vanilla), as the Arklite.ini entry names them; 0 if one is missing */
static int jc_key(char *key, char *base)
{
	u32 v[6], vh[2];
	str_cpy(base, 64, "AEInstaller\\vanilla");
	if (vanilla_pair(vh)) str_cpy(base, 64, JC_PATCH_BASE);   /* (a joiner with AE's vanilla files gets a patch) */
	for (u32 i = 0; !vanilla_pair(vh) && i < sizeof g_l0_stock / sizeof g_l0_stock[0]; i++) {
		char dat[96], raw[96];
		fmt(dat, "cache\\%08x-%08x\\%s", g_l0_stock[i][0], g_l0_stock[i][1], g_l0_names[0]);
		fmt(raw, "cache\\%08x-%08x\\%s", g_l0_stock[i][0], g_l0_stock[i][1], g_l0_names[1]);
		if (GetFileAttributesA(dat) != INVALID_FILE_ATTRIBUTES && GetFileAttributesA(raw) != INVALID_FILE_ATTRIBUTES) {
			fmt(base, "cache\\%08x-%08x", g_l0_stock[i][0], g_l0_stock[i][1]);
			break;
		}
	}
	for (int fi = 0; fi < 2; fi++) {
		WIN32_FIND_DATAA fd;
		char path[64];
		HANDLE f;
		fmt(path, "GameDataFolder\\%s", g_l0_names[fi]);
		if ((f = FindFirstFileA(path, &fd)) == INVALID_HANDLE_VALUE) return 0;
		FindClose(f);
		v[3 * fi] = fd.nFileSizeLow;
		v[3 * fi + 1] = fd.ftLastWriteTime[0];
		v[3 * fi + 2] = fd.ftLastWriteTime[1];
	}
	fmt(key, "%08x%08x%08x-%08x%08x%08x|%s", v[0], v[1], v[2], v[3], v[4], v[5], base);
	return 1;
}

/* The level0 part of a new player's download (see above): 1 and *bytes, 0 while it's measured
 * (asked again every frame), -1 when it can't be */
int net_join_level0_bytes(u32 *bytes)
{
	char key[sizeof g_jc.key], base[sizeof g_jc.base], saved[sizeof g_jc.key + 48];
	u32 n;

	if (g_jc.state == 1) return 0;
	if (!jc_key(key, base)) return -1;
	if (g_jc.state != 0 && str_ieq_n(g_jc.key, key, sizeof key)) {
		if (g_jc.state < 0) return -1;
		if (!g_jc.reported) {   /* just measured: logged and kept from this thread */
			g_jc.reported = 1;
			if (g_jc.stock) log_msg("net: a new player's download: level0 %08x %08x is a stock AE one, nothing to download",
			                        g_jc.hash[0], g_jc.hash[1]);
			else log_msg("net: a new player's download: level0 %08x %08x, measured %s %s: %u bytes "
			             "(block lists %u; the whole pair is %u)", g_jc.hash[0], g_jc.hash[1],
			             str_ieq_n(g_jc.base, JC_PATCH_BASE, sizeof JC_PATCH_BASE) ? "as a" : "against", g_jc.base, g_jc.bytes,
			             g_jc.lists, g_jc.full);
			fmt(saved, "%s %u %08x %08x", key, g_jc.bytes, g_jc.hash[0], g_jc.hash[1]);
			WritePrivateProfileStringA("host", "join_level0", saved, ini_path());
		}
		*bytes = g_jc.bytes;
		return 1;
	}
	str_cpy(g_jc.key, sizeof g_jc.key, key);
	GetPrivateProfileStringA("host", "join_level0", "", saved, sizeof saved, ini_path());
	n = str_len(key);
	if (str_ieq_n(saved, key, n) && saved[n] == ' ' && saved[n + 1] >= '0' && saved[n + 1] <= '9') {
		const char *s = saved + n + 1;
		g_jc.bytes = 0;
		for (; *s >= '0' && *s <= '9'; s++) g_jc.bytes = g_jc.bytes * 10 + (u32)(*s - '0');
		/* the pair's hashes after it (an older Arklite saved none: measured again) */
		g_jc.have_hash = 1;
		for (int fi = 0; fi < 2; fi++) {
			u32 h = 0, d = 0;
			if (*s == ' ') s++;
			for (; d < 8 && ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f')); s++, d++) h = h << 4 | (u32)(*s <= '9' ? *s - '0' : *s - 'a' + 10);
			if (d != 8) g_jc.have_hash = 0;
			g_jc.hash[fi] = h;
		}
		if (g_jc.have_hash) {
			g_jc.reported = 1;
			g_jc.state = 2;
			*bytes = g_jc.bytes;
			return 1;
		}
	}
	str_cpy(g_jc.base, sizeof g_jc.base, base);
	g_jc.reported = 0;
	g_jc.state = 1;
	if (!CreateThread(0, 0, jc_measure, 0, 0, 0)) {
		g_jc.state = -1;
		return -1;
	}
	log_msg("net: a new player's download: measuring level0 %s %s", str_ieq_n(base, JC_PATCH_BASE, sizeof JC_PATCH_BASE) ? "as a" : "against", base);
	return 0;
}

/* The map part: a custom level's folder (dir ends with '\\'), 0 for an original level. 0 returned
 * when joiners can't download it (too many files, or a path too long) */
int net_join_map_bytes(const char *dir, u32 *bytes)
{
	static MapFile *files;
	u32 n = 0;
	int ok;

	*bytes = 0;
	if (!dir) return 1;   /* an original level: nothing to send */
	if (!files) files = VirtualAlloc(0, MAP_MAX_FILES * sizeof(MapFile), 0x3000, 4);
	if (!files) return 0;
	ok = list_tree(dir, "", 0, files, &n);
	for (u32 i = 0; i < n; i++) *bytes = *bytes + files[i].size < *bytes ? 0xffffffffu : *bytes + files[i].size;
	return ok;
}

/* ---- What this PC downloads to join a server (the Join page) ---- *
 * From the server's info answer (PKT_INFO, protocol 21):
 *   - level0: nothing when the host's pair is this PC's installed one (measured as the Host page
 *     does, kept in [host] join_level0 with the hashes) or is already in AE\cache\<its hashes>;
 *     else the host's own measure of a new player's download (against stock AE level0), an
 *     estimate: the real sync starts from this PC's level0 and cache, which may hold more of it;
 *   - the map: nothing for an original level or when CustomLevels\<folder> hashes the same as
 *     the host's (hash_map's way); else the host's folder's bytes. */
#define MAP_HASH_CACHE 16
static struct { char folder[64]; u32 hash; int have; } g_mh[MAP_HASH_CACHE];
static u32 g_nmh;

void net_join_download_forget(void) { g_nmh = 0; }

static int folder_hash(const char *folder, u32 *hash)
{
	char dir[MAX_PATH];
	u32 i;

	for (i = 0; i < g_nmh && i < MAP_HASH_CACHE; i++)
		if (str_len(g_mh[i].folder) == str_len(folder) && str_ieq_n(g_mh[i].folder, folder, sizeof g_mh[i].folder)) {
			*hash = g_mh[i].hash;
			return g_mh[i].have;
		}
	i = g_nmh++ % MAP_HASH_CACHE;
	str_cpy(g_mh[i].folder, sizeof g_mh[i].folder, folder);
	g_mh[i].have = custom_game_folder_dir(folder, dir, sizeof dir);
	g_mh[i].hash = g_mh[i].have ? hash_tree(dir, "", 0) : 0;
	*hash = g_mh[i].hash;
	return g_mh[i].have;
}

int net_join_download(const NetServerInfo *s, u32 *bytes)
{
	u32 own, total = 0, h;
	int r, estimate = 0;
	char dat[96], raw[96];

	*bytes = 0;
	if (!s->has_download) return NETDL_UNKNOWN;
	if (s->folder[0]) {
		if (!s->map_ok) return NETDL_IMPOSSIBLE;
		if (!folder_hash(s->folder, &h) || h != s->map_hash) total = s->map_bytes;
	}
	r = net_join_level0_bytes(&own);   /* this PC's own pair's hashes come with it */
	if (r == 0) return NETDL_MEASURING;
	if (!(r > 0 && g_jc.have_hash && g_jc.hash[0] == s->l0[0] && g_jc.hash[1] == s->l0[1])) {
		fmt(dat, "cache\\%08x-%08x\\%s", s->l0[0], s->l0[1], g_l0_names[0]);
		fmt(raw, "cache\\%08x-%08x\\%s", s->l0[0], s->l0[1], g_l0_names[1]);
		if (GetFileAttributesA(dat) == INVALID_FILE_ATTRIBUTES || GetFileAttributesA(raw) == INVALID_FILE_ATTRIBUTES) {
			if (s->l0_bytes == NET_INFO_MEASURING) return NETDL_MEASURING;
			if (s->l0_bytes == NET_INFO_UNKNOWN) return NETDL_UNKNOWN;
			total = total + s->l0_bytes < total ? 0xffffffffu : total + s->l0_bytes;
			estimate = s->l0_bytes != 0;
		}
	}
	*bytes = total;
	return estimate ? NETDL_ABOUT : NETDL_EXACT;
}

/* The level load's TMrLevel_Load call: the host's files first when they're wanted */
/* ---- What the loading popup says while a network game loads ----------------------------------- *
 * A joiner loads the level up to three times before it plays (the Join list's load, again with the
 * host's level0, again for the warm-up or the match), each in Oni's loading popup: a 350x150 box,
 * its bar at 10% for the whole file reading (the long part: ONrLevel_Load moves it only between
 * its steps, 0x5059d0), on a black screen. On the Windows joiner (2560x1440) that read as a black
 * screen with no progress until the game came on (user's report, 2026-11-13). Now the popup's two
 * lines under the bar (the map download's, dl_lines_create) say which step it is ("Switching to the
 * host's level0") and which file is being read ("level14_Final.dat (3 of 13)"), and the bar moves
 * from 10% to 20% file by file (custom_game.c's open hook calls net_load_file). Windows messages
 * are handled at each of those frames, so Windows doesn't take the window for hung. Only for loads
 * net.c starts and a joiner's first one; the game's own loads are as Oni shows them. */
static const char *g_load_a;           /* this load's first line; 0: not shown */
static char g_load_map[64];
static u32 g_load_files;               /* files opened so far in this load */
static int g_load_count_on, g_load_quit;
static WMtWindow *g_cover_dialog;      /* the popup the joiner's cover made between loads (see below) */
static u32 g_cover_loads;              /* level loads so far (the cover's steps) */
static int g_cover_pending;            /* Join's Play or ARKLITE_JOIN: the cover starts with the next level load */
static void cover_begin(void);

static void load_pump(void)
{
	struct { void *hwnd; u32 msg, wp, lp, time, x, y; } m;

	if (g_load_quit) return;
	while (PeekMessageW(&m, 0, 0, 0, 1 /* PM_REMOVE */)) {
		if (m.msg == 0x12 /* WM_QUIT */) {   /* for Oni's own loop, after the load */
			PostQuitMessage((int)m.wp);
			g_load_quit = 1;
			return;
		}
		TranslateMessage(&m);
		DispatchMessageW(&m);
	}
}

static void load_show(const char *b, u32 percent)
{
	if (!g_load_a || !ONgLoadingDialog) return;
	dl_lines_create();   /* (the same two lines again: a download hides them when it's done) */
	if (!g_dl_lines[0]) return;
	load_pump();
	dl_draw(g_load_a, b, percent);
}

void net_load_file(const char *ref, u32 count)
{
	const char *name = ref;
	char b[96];

	if (!g_load_count_on || !g_load_a) return;
	for (const char *p = ref; *p; p++)
		if (*p == '\\' || *p == '/') name = p + 1;
	g_load_files++;
	if (count < g_load_files) count = g_load_files;
	fmt(b, "%s (%u of %u)", name, g_load_files, count);
	load_show(b, 10 + 10 * (g_load_files - 1) / count);
}

static u16 ONI_FC level_load(u32 level, u32 edx)
{
	u32 l = g_dl_level;
	u16 r;

	if (g_next_folder[0]) {   /* a voted map (see "Votes"), in the custom level's slot before its files open */
		char f[64];
		const char *now_on = custom_game_level_folder(level & 0xff);
		str_cpy(f, sizeof f, g_next_folder);
		g_next_folder[0] = 0;
		if (now_on && !(str_len(now_on) == str_len(f) && str_ieq_n(now_on, f, str_len(f)))) {
			if (custom_game_mount_folder(level & 0xff, f)) log_msg("net: the map is now CustomLevels\\%s", f);
			else log_msg("net: couldn't put CustomLevels\\%s in place: the map stays %s", f, now_on);
		}
	}
	g_load_a = 0;
	g_load_files = 0;
	g_load_count_on = g_load_quit = 0;
	g_cover_loads++;
	if (g_cover_pending && g_mode == NET_JOIN) cover_begin();
	g_cover_pending = 0;
	/* a new popup (ONrLevel_Load's, 0x505a0b); or the one a joiner's cover kept up between its
	 * loads, which ONrLevel_Load uses as it is (0x505a09), its lines already in it */
	if (!g_cover_dialog || ONgLoadingDialog != g_cover_dialog) g_dl_lines_of = 0;
	if (ONgLoadingDialog && (g_load_step || g_mode == NET_JOIN)) {
		const char *name = custom_game_level_name(level & 0xff);
		g_load_a = g_load_step ? g_load_step : "Joining the game";
		if (name) str_cpy(g_load_map, sizeof g_load_map, name);
		else fmt(g_load_map, "Level %u", level & 0xff);
		load_show(g_load_map, 10);
	}
	g_load_step = 0;

	if (g_l0_fetch) {
		char rel[80], dir[MAX_PATH], folder[40], path[128];
		g_l0_fetch = 0;
		fmt(rel, "%s\\", g_l0_dir);
		fmt(folder, "level0-%08x-%08x", g_l0_want[0], g_l0_want[1]);
		int synced = level0_patch(g_l0_dir);   /* a patch from a level0 this PC has; else only the differences; else the whole pair */
		if (!synced) synced = level0_sync(g_l0_dir);
		if (synced > 0 || (synced == 0 && GetFullPathNameA(rel, sizeof dir, dir, 0) && map_download_to(L0_SET, dir, folder))) {
			fmt(path, "%s\\level0_Final.dat", g_l0_dir);
			u32 d = hash_file(path);
			fmt(path, "%s\\level0_Final.raw", g_l0_dir);
			if (d == g_l0_want[0] && hash_file(path) == g_l0_want[1]) g_l0_pending = 1;
			else log_msg("net: the downloaded level0 in %s isn't the host's: not switching to it", g_l0_dir);
		} else {
			log_msg("net: no level0 from the host (%s): this PC can't join it", g_dl_why ? g_dl_why : "?");
		}
	}
	if (!g_l0_pending && g_l0_active[0] && g_mode != NET_JOIN && !g_l0_restart_said) {
		/* a host's level0 is only for playing on that host: hosting, or playing alone, is on this
		 * PC's own again (the installed files were never touched) */
		g_l0_want[0] = g_l0_installed[0];
		g_l0_want[1] = g_l0_installed[1];
		if (level0_swaps() >= L0_SWAPS_MAX) {
			g_l0_restart_said = 1;
			log_msg("net: not joining any more, but this Oni already switched level0 once: it stays on the host's until Oni restarts");
		} else if (l0_own_dir()) {
			g_l0_pending = 1;
			log_msg("net: not joining any more: back to this PC's own level0 (%s)", g_l0_dir);
		} else {
			g_l0_installed[0] = g_l0_installed[1] = 0;   /* (not tried again) */
			g_l0_active[0] = 0;
			log_msg("net: staying on the host's level0 until Oni restarts");
		}
	}
	if (g_l0_pending) {
		int back = g_l0_active[0] && g_l0_want[0] == g_l0_installed[0] && g_l0_want[1] == g_l0_installed[1];
		g_l0_pending = 0;
		if (!g_l0_active[0]) {
			g_l0_installed[0] = g_files[2];
			g_l0_installed[1] = g_files[3];
		}
		load_show(back ? "Opening your own level0" : "Opening the host's level0", 10);
		if (level0_swap(g_l0_dir)) {
			g_files[2] = g_l0_want[0];
			g_files[3] = g_l0_want[1];
			if (back) {
				g_l0_active[0] = 0;
				g_l0_tried[0] = g_l0_tried[1] = 0;   /* a host with another level0 may be switched to again */
				log_msg("net: on this PC's own level0 %08x %08x again", g_files[2], g_files[3]);
			} else {
				str_cpy(g_l0_active, sizeof g_l0_active, g_l0_dir);   /* as a host, this is the pair it sends */
				log_msg("net: now on the host's level0 %08x %08x (from %s) while playing there", g_files[2], g_files[3], g_l0_dir);
			}
		}
	}
	mods_swap_load();
	if (l && (level & 0xff) == l) {
		g_dl_level = 0;
		if (!map_download(l)) g_dl_declined = l;
	}
	load_show(g_load_map, 10);
	g_load_count_on = 1;
	r = TMrLevel_Load(level, edx);
	g_load_count_on = 0;
	if (g_load_a && g_dl_lines[1] && ONgLoadingDialog)   /* shown at ONrLevel_Load's next step (20%) */
		WMrWindow_SetTitle(g_dl_lines[1], "Setting up the level", 0x100);
	g_load_a = 0;
	g_dl_lines_of = 0;   /* (the popup closes when ONrLevel_Load is done) */
	g_cover_dialog = 0;  /* (the cover's too: ONrLevel_Load deletes whichever it showed, 0x50687d) */
	return r;
}

static void begin_run(void);
static int net_open(void);

/* A joiner without the host's map at all (Join's Play, custom_game.c): it's downloaded from the
 * main menu, before the level starts, into GameDataFolder\CustomLevels\<folder>\, in Oni's
 * loading popup made the way the level load makes it (0x505a0b..0x505a39: the UI context saved
 * in *0x5ed2f0, psui_oniUI current, dialog 0x9b with proc 0x5068e0) and closed the way the level
 * load closes it (0x50687d: delete, context back), so the level load opens its own as usual.
 * A failure leaves no level to load, which Oni can't handle (TMrLevel_Load only logs "This level
 * is not valid" and nothing runs), so this one can't happen inside the level load. */
#define ONgLoadingContext       (*(void **)0x5ed2f0)
#define ONcLoadingDialogID      0x9b
#define ONrLoadingDialog_Proc   0x5068e0
#define ONcUIContextOni         "psui_oniUI"
#define WMrDialog_Create        ((u16 (ONI_FC *)(u32, WMtWindow *, u32, u32, WMtWindow **))0x468830)
#define WMrWindow_Delete        ((void (ONI_FC *)(WMtWindow *))0x474950)

int net_map_fetch(char *folder, u32 size, u32 level)
{
	void *ui;
	int ok;

	g_dl_why = "can't reach the host";
	if (!folder_name_ok(folder)) {
		log_msg("net: the host's map folder \"%s\" isn't a folder name, not downloading it", folder);
		g_dl_why = "the host's map folder has a bad name";
		return 0;
	}
	if (g_mode != NET_JOIN || (g_sock == INVALID_SOCKET && !net_open())) return 0;
	log_msg("net: this PC doesn't have the host's map %s (level %d): downloading it", folder, level);

	if (!ONgLoadingDialog) {
		ONgLoadingContext = ONiUI_GetContext();
		if ((ui = ONiUI_FindContext(ONcUIContextOni))) ONiUI_SetContext(ui);
		WMrDialog_Create(ONcLoadingDialogID, 0, ONrLoadingDialog_Proc, 0xffffffffu, &ONgLoadingDialog);
	}
	ok = map_fetch_into(level, folder, size);   /* (a half-made folder isn't a map: what arrived stays in CustomLevels.download) */
	if (!ok && g_join_gone == GONE_BYE) g_dl_why = "the host shut down the server";
	g_dl_lines_of = 0;
	if (ONgLoadingDialog) {
		WMrWindow_Delete(ONgLoadingDialog);
		ONgLoadingDialog = 0;
		ONiUI_SetContext(ONgLoadingContext);
	}
	return ok;
}

const char *net_map_fetch_error(void)
{
	return g_dl_why ? g_dl_why : "?";
}

/* ---- One loading popup while joining ------------------------------------------------------- *
 * A joiner loads the level two or three times before it plays: the Join list's load, a reload
 * with the host's level0 when its own differs (every Windows AE joiner of a Linux host: AE's XML
 * patches), and the reload for the session it joins (the warm-up or the match, then catching up).
 * Between them the lobby ran for a moment: a few frames of the level ("Press F3 to be ready /
 * Connecting to the host...") and the level script's music, started again by every load. The
 * user's recording from the Windows PC (2026-11-13, 60 fps): Play at 4.65 s, the level at 5.02,
 * a popup, the level at 5.47, a popup, the catch-up at 5.80, in the game at 6.7; music started
 * three times (script_debug.txt). Under Wine the same, shorter.
 *
 * Now from Play (or ARKLITE_JOIN) until this PC is in the game, the screen is one loading popup:
 * between loads the game's display (0x4fb480, net.c display) draws nothing and Oni's own loading
 * popup stays up, made the way ONrLevel_Load makes it (net_map_fetch's recipe); ONrLevel_Load
 * uses a popup that's there instead of making one (0x505a09) and deletes it at its end, so the
 * next frame makes another. Its lines say the step and the catch-up's percent. Every channel is
 * silent meanwhile (volume_hush): the loads start the music and the level's sounds as always,
 * heard once it's over. Drawing isn't game state (a dedicated server draws nothing at all), and
 * the frames and ticks run as before. It ends:
 *   - in the game (S_RUN, not joining), or the session over (S_LOST, S_OVER);
 *   - in the host's lobby, COVER_LOBBY_MS after its first word with no reload or catch-up coming;
 *   - a refusal on the lobby screen (not one being fixed by a reload: g_problem_hidden);
 *   - the pause menu (Esc: the way out stays), leaving the network game or the level;
 *   - COVER_WAIT_MS on one step with nothing happening (no word from the host, say) but the
 *     catch-up, whose percent moves; the lobby screen then says what it always said. */
#define COVER_LOBBY_MS 1000
#define COVER_WAIT_MS  15000
static int g_cover;
static u32 g_cover_began, g_cover_step_at, g_cover_heard_at, g_cover_seen_loads, g_cover_first_load;
static int g_cover_state;

/* How far a joiner's catch-up is, 0..100 */
static int joining_pct(void)
{
	int pct = !g_hist_avail ? 0 : g_hist_avail < 40000000u ? (int)(g_ticks * 100 / g_hist_avail) :
	          (int)(g_ticks / (g_hist_avail / 100));   /* (no 64-bit division: -nostdlib) */
	return pct > 100 ? 100 : pct;
}

static void cover_begin(void)
{
	if (g_cover) return;
	g_cover = 1;
	g_cover_began = g_cover_step_at = GetTickCount();
	g_cover_heard_at = 0;
	g_cover_state = -1;
	g_cover_seen_loads = g_cover_loads;
	g_cover_first_load = g_cover_loads - 1;   /* (from level_load, which counted this one) */
	volume_hush(1);
}

static void cover_dialog_close(void)
{
	if (g_cover_dialog && ONgLoadingDialog == g_cover_dialog) {   /* between loads: closed as ONrLevel_Load closes it */
		WMrWindow_Delete(g_cover_dialog);
		ONgLoadingDialog = 0;
		ONiUI_SetContext(ONgLoadingContext);
		g_dl_lines[0] = g_dl_lines[1] = 0;
		g_dl_lines_of = 0;
	}
	g_cover_dialog = 0;
}

static void cover_end(const char *why)
{
	if (!g_cover) return;
	g_cover = 0;
	cover_dialog_close();
	volume_hush(0);
	log_msg("net: joining: one loading popup for %u ms over %u level loads, until %s", GetTickCount() - g_cover_began,
	        g_cover_loads - g_cover_first_load, why);
}

static const char *cover_done(u32 now)
{
	if (g_mode != NET_JOIN) return "this PC stopped joining";
	if (g_playback && (g_pb_said || (u32)g_ticks >= g_pb_from)) return "the recording plays at the game's speed";   /* (shown) */
	if (live_menu_open()) return "the pause menu opened";
	if (g_state == S_RUN && !g_joining) return "it was in the game";
	if (g_state == S_RUN && spect_place(g_slot)) return "it was watching";
	if (g_state == S_LOST || g_state == S_OVER) return "the session ended";
	if (g_problem && !g_problem_hidden) return "a refusal to show";
	if (g_state == S_LOBBY && g_cover_heard_at && now - g_cover_heard_at >= COVER_LOBBY_MS) return "it was in the host's lobby";
	/* the host never answered in this join: the lobby screen's lines (/punch) say what to do; once it has, the
	 * joining notice offers Cancel instead ("Joining stops when the host goes") */
	if (!g_join_heard_at && g_state != S_CATCHUP && now - g_cover_step_at >= COVER_WAIT_MS) return "nothing happened for a while";
	return 0;
}

/* The popup up (made as ONrLevel_Load makes it, when there's none) with this step's lines: 1 when it
 * is the cover's, ready to be drawn */
static int cover_popup(void)
{
	u32 pct = 100;
	const char *a, *b = g_load_map;
	char line[64];

	if (!ONgLoadingDialog) {
		void *ui;
		ONgLoadingContext = ONiUI_GetContext();
		if ((ui = ONiUI_FindContext(ONcUIContextOni))) ONiUI_SetContext(ui);
		WMrDialog_Create(ONcLoadingDialogID, 0, ONrLoadingDialog_Proc, 0xffffffffu, &ONgLoadingDialog);
		if (!ONgLoadingDialog) {
			ONiUI_SetContext(ONgLoadingContext);
			cover_end("no loading popup could be made");
			return 0;
		}
		g_cover_dialog = ONgLoadingDialog;
	}
	if (ONgLoadingDialog != g_cover_dialog) return 0;   /* (someone else's popup: drawn as it is, over the game) */
	dl_lines_create();
	if (g_state == S_CATCHUP || (g_state == S_RUN && g_joining == 2)) {
		a = g_warm ? "Joining the warm-up" : "Joining the match";
		if (g_state == S_CATCHUP) {
			pct = (u32)joining_pct();
			fmt(line, "Catching up with the host (%u%%)", pct);
			b = line;
		} else {
			b = "Coming into the game";
		}
	} else if (g_state == S_WAIT) {
		a = g_warm ? "Starting the warm-up" : "Starting the match";
		b = "Waiting for the other players";
	} else if (g_state == S_LOBBY && !g_host_heard) {
		a = "Connecting to the host...";
	} else {
		a = "Joining the game";
	}
	{	/* only when it changes: the popup is Oni's memory, and rollback runs from "Coming into the game" on */
		static u32 set_in;
		static char set[200];
		char now_set[200];
		int same = 1;
		fmt(now_set, "%s|%s|%u", a, b, pct);
		for (int i = 0; same && (set[i] || now_set[i]); i++) same = set[i] == now_set[i];
		if (set_in != g_dl_lines_made || !same) {
			dl_set(a, b, pct);
			set_in = g_dl_lines_made;
			str_cpy(set, sizeof set, now_set);
		}
	}
	return 1;
}

/* The game display's frame (net.c display) while joining: 1 when it's the popup's, the game not
 * drawn; the main loop's UI draw (0x476140) then draws the popup */
static int cover_frame(void)
{
	u32 now = GetTickCount();
	const char *why;

	if (g_join_shown) return 1;   /* a join given up: nothing under the notice (not the level left, nor the popup: it showed through) */
	if (!g_cover) return 0;
	if (g_cover_state != (int)g_state || g_cover_seen_loads != g_cover_loads) {   /* a new step */
		g_cover_state = (int)g_state;
		g_cover_seen_loads = g_cover_loads;
		g_cover_step_at = now;
		g_cover_heard_at = 0;
	}
	if (g_state == S_LOBBY && g_host_heard && !g_cover_heard_at) g_cover_heard_at = now | 1;
	if ((why = cover_done(now))) {
		cover_end(why);
		return 0;
	}
	return cover_popup();
}

/* joiner, each frame: the host's silence while the loading popup is up ("Joining stops when the host goes"),
 * counted in running frames only: a level load (no frames, the host's packets wait in the socket) isn't
 * silence. 2026-11-21 lab test: by the clock, a level load of over 10 s after the host's last word was
 * taken for a host gone in the middle of a join that went on fine. */
static void join_watch(u32 now)
{
	static u32 last;
	u32 d = last ? now - last : 0;
	last = now;
	if (!g_join_heard_at) return;
	if (d < 1000) g_join_silent_ms += d;   /* (a longer gap is a load or a stall of this PC's own) */
	if (g_mode == NET_JOIN && g_cover && g_join_silent_ms > LOST_MS) join_gone(GONE_SILENT, "joining");
}

static void net_leave(void);

static void join_leave(const char *why, const char *shown)
{
	if (g_mode != NET_JOIN) return;
	log_msg("net: joining given up: %s", why);
	cover_end(why);
	net_leave();
	if (shown) g_join_shown = shown;   /* (the notice says it, on black: cover_frame) */
}

/* What the notice says (mp_menu_notice asks each frame): 0 nothing (it closes) */
static int join_notice_state(const char **text, const char **button)
{
	if (g_join_gone) {   /* this PC leaves at once: the loading stops */
		*text = g_join_gone == GONE_BYE ? "The host shut down the server." :
		        g_join_gone == GONE_MEMORY ? "Oni ran out of memory. Restart Oni and join again." : "The host stopped answering.";
		join_leave(gone_why(g_join_gone), *text);
		*button = "OK";
		return 1;
	}
	if (g_mode != NET_JOIN || !g_cover || !g_join_heard_at || g_state == S_CATCHUP || GetTickCount() - g_cover_step_at < COVER_WAIT_MS)
		return 0;
	*text = g_state == S_WAIT ? "Still waiting for the other players to load." : "Joining doesn't move on.";
	*button = "Cancel";
	return 1;
}

void net_join_trouble_frame(void)
{
	if (g_join_notice || g_state == S_IDLE) return;
	if ((g_join_gone && g_mode == NET_JOIN) ||
	    (g_mode == NET_JOIN && g_cover && g_join_heard_at && g_state != S_CATCHUP && GetTickCount() - g_cover_step_at >= COVER_WAIT_MS)) {
		g_join_notice = 1;
		live_menu_notice_request();
	}
}

void net_join_notice_run(void)
{
	const char *t, *b;
	if (!join_notice_state(&t, &b)) {
		g_join_notice = 0;
		return;
	}
	log_msg("net: joining notice: \"%s\" (%s)", t, b);
	if (mp_menu_notice(join_notice_state)) {   /* OK or Cancel: the Join page */
		log_msg("net: joining notice: %s pressed: the Join page", g_join_gone ? "OK" : "Cancel");
		join_leave("Cancel on the joining notice", 0);
		custom_game_rejoin();
		live_menu_request();
	} else {
		log_msg("net: joining notice: closed, joining moved on");
	}
	if (g_join_shown) {   /* the popup that said why goes with it */
		g_join_shown = 0;
		cover_dialog_close();
	}
	g_join_notice = 0;
}

void net_join_notice_skip(void) { g_join_notice = 0; }

/* The level's start (0x4f4d40, which ONrLevel_Load calls at 0x5068be just after closing its popup)
 * draws one frame black, the fade it then lifts (0x4f515e: 0x4f5220 with alpha 1). Between a
 * joiner's loads that was a black flash between two popups (Windows recording, 2026-11-13: 2
 * frames; the probe: one black frame at every load's end): under the cover, the popup instead. */
#define ONcLevelStart_FadeCall  0x4f515e
#define ONrFade_Frame           0x4f5220   /* (ecx: splash or 0, float alpha), ret 4 */
static void ONI_FC level_fade_frame(void *splash, u32 edx, float alpha)
{
	if (g_cover && g_mode == NET_JOIN && cover_popup()) {
		M3rFrame_Begin(0);
		menu_scale_display();   /* (WMrDisplay at the Menu UI Scale) */
		M3rFrame_End();
		return;
	}
	((void (ONI_FC *)(void *, u32, float))ONrFade_Frame)(splash, edx, alpha);
}

/* What the Join list and the server list show of this game: the players (a dedicated server's own
 * isn't one), the most it takes, and how many of them watch */
static void info_counts(u32 *players, u32 *max, u32 *spect)
{
	u32 mine = g_dedicated ? ~1u : ~0u;
	*players = g_state == S_IDLE ? !g_dedicated : bits(present_mask() & mine);
	*max = capacity() - (g_dedicated != 0);
	*spect = spectators_here();   /* the spectators' places (the Join page's Spectate checks them against NET_WATCHERS_MAX) */
}

/* host: this game's info, as PKT_INFO answers it (the token and time left to the asker) */
static void info_fill(PktInfo *p)
{
	const char *folder = custom_game_level_folder(g_level), *map = custom_game_level_name(g_level);
	memset(p, 0, sizeof *p);
	head(&p->h, PKT_INFO);
	helper_version(p->version, sizeof p->version);
	p->level = g_level;
	info_counts(&p->players, &p->max_players, &p->spectators);
	p->max_spectators = NET_WATCHERS_MAX;
	p->in_match = g_state != S_LOBBY && !g_warm;
	p->server_id = g_server_id;
	str_cpy(p->name, sizeof p->name, g_server_name);
	if (folder) str_cpy(p->folder, sizeof p->folder, folder);
	if (map) str_cpy(p->map, sizeof p->map, map);
	else fmt(p->map, "Level %d", g_level);
	{
		u32 b;
		int r = net_join_level0_bytes(&b);   /* measured once, on a thread (the Host page's line) */
		p->l0_bytes = r > 0 ? b : r == 0 ? NET_INFO_MEASURING : NET_INFO_UNKNOWN;
	}
	p->l0[0] = g_files[2];
	p->l0[1] = g_files[3];
	p->map_ok = 1;
	if (folder) {
		p->map_ok = map_can_serve() != 0;
		p->map_hash = g_map_hash;
		for (u32 i = 0; i < g_nserve; i++) p->map_bytes = p->map_bytes + g_serve[i].size < p->map_bytes ? 0xffffffffu : p->map_bytes + g_serve[i].size;
	}
	p->nmods = ui_installed_mods(p->mods, NET_INFO_MODS);
	p->rules = g_char_rules;
	{
		u32 mine = g_dedicated ? ~1u : ~0u, present = g_state == S_IDLE ? !g_dedicated : present_mask() & mine;
		int playing = g_state != S_IDLE && g_state != S_LOBBY;
		for (int l = 0; l < NPL && p->nnames < NPL; l++) {
			int watching = spect_place(l);
			if (watching ? !g_link[l].used : !(present >> l & 1)) continue;
			str_cpy(p->names[p->nnames], MP_NAME_MAX, mp_name(l));
			if (watching) p->watching |= 1u << p->nnames;
			p->scores[p->nnames] = playing && !watching ? players_score(l) : 0;
			p->pings[p->nnames] = l && g_link[l].used ? g_link[l].ping : -1;
			p->nnames++;
		}
		/* Status */
		str_cpy(p->admin, sizeof p->admin, mp_name_local());
		p->type = NET_TYPE_DEATHMATCH;
		p->uptime_s = (GetTickCount() - g_host_since) / 1000;
		p->score_limit = g_score_limit;
		p->time_limit = g_time_limit;
		p->time_left_s = -1;
		if (playing && !g_warm && g_time_limit) {
			int t = players_time_left();   /* ticks, 60 a second */
			if (t >= 0) p->time_left_s = (t + 59) / 60;
		}
		p->dedicated = g_dedicated != 0;
	}
}

static void answer_info(const u8 *buf, u32 n, const SOCKADDR_IN *to)
{
	const PktInfoReq *q = (const PktInfoReq *)buf;
	PktInfo p;

	if (q->h.proto < 19) {   /* an Arklite before 0.4's (8-byte head): its token and time back, as short */
		u32 r[5];
		memset(r, 0, sizeof r);
		r[0] = MAGIC;
		r[1] = PROTO | PKT_INFO << 16;
		memcpy(&r[2], buf + 8, 8);
		sendto(g_sock, r, sizeof r, 0, to, sizeof *to);
		return;
	}
	if (q->h.proto != PROTO) {   /* another Arklite's: its token and time back, and this one's version */
		PktInfoOther a;
		memset(&a, 0, sizeof a);
		head(&a.h, PKT_INFO);
		memcpy(&a.token, buf + 12, n >= 20 ? 8 : n - 12);   /* (n >= 16: the caller's check) */
		helper_version(a.version, sizeof a.version);
		/* no longer than the question (see "Strangers") */
		sendto(g_sock, &a, n < sizeof a ? n : sizeof a, 0, to, sizeof *to);
		return;
	}
	info_fill(&p);
	p.token = q->token;
	p.sent = q->sent;
	/* no longer than the question (see "Strangers"): a build of 25 before Contents or Status asks the short way */
	send_addr(&p, n >= sizeof p ? sizeof p : n >= INFO_CONTENTS ? INFO_CONTENTS : INFO_SHORT, to);
}

/* host: what the server list shows of this game (helper.c's BEAT), as PKT_INFO says it */
static void helper_frame_host(u32 now)
{
	NetServerInfo g;
	const char *folder = custom_game_level_folder(g_level), *map = custom_game_level_name(g_level);
	u32 addr;
	u16 port;
	int news, spray;

	while (helper_take_intro(&addr, &port, &spray)) {   /* a player wants in: knock toward it (see "Hole punching") */
		SOCKADDR_IN a;
		if (spray) spray_add(addr, port, now);   /* behind a strict NAT: guess its port too (helper.c "Strict NATs") */
		memset(&a, 0, sizeof a);
		a.family = 2;
		a.addr = addr;
		a.port = port;
		if (link_of(&a) >= 0) continue;
		{   /* the log says it once per address (players browsing ask again every few seconds) */
			static u32 said[8], nsaid;
			u32 k, key = a.addr ^ (u32)a.port << 16 ^ a.port;
			for (k = 0; k < nsaid && k < 8 && said[k] != key; k++) {}
			if (k == nsaid || k == 8) {
				const u8 *ip = (const u8 *)&a.addr;
				said[nsaid++ % 8] = key;
				log_msg("helper: a player at %d.%d.%d.%d:%d is looking at this game: knocking toward it", ip[0], ip[1], ip[2], ip[3], ntohs(a.port));
			}
		}
		punch_add(&a, INTRO_PUNCH_MS, 1);
	}
	if ((news = helper_take_news()) >= 0)
		chat_server(news == 1 ? "Your game is on the server list: players outside your network find it in Join." :
		            news == 3 ? "Your game isn't on the server list ([host] listed=0), but players can still reach it by address." :
		            news == 0 ? "The server list is full: players outside your network need /punch (see /help)." :
		                        "The server list doesn't answer: players outside your network need /punch (see /help).");
	if (!helper_beat_due(g_sock, now)) return;
	memset(&g, 0, sizeof g);
	g.level = g_level;
	info_counts(&g.players, &g.max_players, &g.spectators);
	g.max_spectators = NET_WATCHERS_MAX;
	g.in_match = g_state != S_LOBBY && !g_warm;
	g.server_id = g_server_id;
	str_cpy(g.name, sizeof g.name, g_server_name);
	if (folder) str_cpy(g.folder, sizeof g.folder, folder);
	if (map) str_cpy(g.map, sizeof g.map, map);
	else fmt(g.map, "Level %d", g_level);
	helper_beat(g_sock, &g);
}

/* joiner: the host hasn't answered: the helper tells it this PC's address (it knocks back), and
 * says where the host really is (a CGNAT host's port isn't the one it hosts on) */
static void helper_frame_join(u32 now)
{
	u32 asked, addr;
	u16 asked_port, port;
	int known;

	while (helper_intro_ack(g_sock, &asked, &asked_port, &known, &addr, &port)) {
		if (asked != g_link[0].addr.addr || asked_port != g_link[0].addr.port) continue;
		if (g_helper_knows != (known ? 1 : -1))
			log_msg(known ? "net: the helper knows the host and told it this PC's address" : "net: the helper doesn't know that host");
		g_helper_knows = known ? 1 : -1;
		if (known && !g_key && (addr != g_link[0].addr.addr || port != g_link[0].addr.port)) {
			const u8 *ip = (const u8 *)&addr;
			log_msg("net: the host is at %d.%d.%d.%d:%d on the internet (the helper says)", ip[0], ip[1], ip[2], ip[3], ntohs(port));
			g_link[0].addr.addr = addr;
			g_link[0].addr.port = port;
			g_intro_at = 0;   /* introduce to that address too */
		}
	}
	/* the helper knows the host, which hasn't answered: guess its port or go through the relay (helper.c "Strict NATs") */
	if (!g_key && g_helper_knows > 0) helper_reach(g_sock, g_link[0].addr.addr, g_link[0].addr.port, now);
	if (g_key || now - g_opened_at < INTRO_AFTER_MS || (g_intro_at && now - g_intro_at < INTRO_EVERY_MS)) return;
	g_intro_at = now ? now : 1;
	helper_intro(g_sock, g_link[0].addr.addr, g_link[0].addr.port);
}

/* ---- The match's end ------------------------------------------------------------------------ *
 * players.c marks the tick that reached the score or time limit (tick state, so a rollback that
 * changes the score changes it too). Once that tick ran with every player's real inputs
 * (rollback: g_verified past it; with input delay every tick does; with the host lost there's
 * nothing to wait for) the match is over: S_OVER, the game stands (the clock stops, as in
 * S_WAIT) and mp_hud.c shows the result. Each PC's player presses fire (the left mouse button:
 * the clock is stopped, so no action records come) and the joiners say so in PKT_END. When every
 * player still here did, or END_MS after its own end, the host sends "go" for a warm-up (host_go,
 * with whoever waited for the match's end), and F3 there starts the next match. Without any joiner
 * left it goes back to its lobby. A joiner that never hears "go" goes back to its lobby on its own
 * 5 s later. Inputs keep going out meanwhile, so a PC a few ticks behind can still finish the
 * match's last ticks.
 *
 * While the game stands the mouse turns the camera as it turns the player in a tick, but only the
 * camera: the follow camera (gs+0x80 mode 1, its character at +0x54) sits behind the character's
 * look direction (active +0x21b0, from 0x4d8540: normalize(sin yaw, sin pitch, cos yaw), yaw the
 * facing +0x170 - +0x174 plus the aim's +0x21bc, pitch +0x21c0) and eases there every tick
 * (0x4d5ca0 with 1, 0, 0, as at 0x4fb141). over_look keeps its own yaw and pitch, turns them by the
 * aim in the frame's action records (+0x24 left/right, +0x28 up/down, 0x30 bytes each) as
 * 0x4f7b90 does (1/64 radian a unit, times half the weapon's +0x7c aim speed while one is held;
 * pitch within +-pi/2), puts them in the look direction and pitch for the camera's ticks, one per
 * 1/60 s, and puts the character's back. The records come from stock Oni's input thread on its
 * own, from Daodan's input (0x403be0 replaced) once its clock moved past the tick, with the mouse
 * moves it took in between, so this works the same with either. */

static int focused(void)
{
	u32 pid = 0;
	void *w = GetForegroundWindow();
	if (w) GetWindowThreadProcessId(w, &pid);
	return pid == GetCurrentProcessId();
}

static int fire_down(void)
{
	return focused() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
}

/* host: the players still here after the match, and how many of them pressed fire */
static u32 end_players(void) { return bits(present_mask() & (g_dedicated ? ~1u : ~0u)); }

static u32 end_ready_count(void)
{
	u32 n = g_end_ready != 0 && !g_dedicated;   /* a dedicated server's own doesn't play */
	for (int l = 1; l < PLS; l++) n += live(l) && g_link[l].end_ready;   /* (a spectator's fire doesn't count) */
	return n;
}

static void send_end(int l)
{
	PktEnd p;
	u32 now = GetTickCount();
	memset(&p, 0, sizeof p);
	head(&p.h, PKT_END);
	p.level = g_level;
	p.ready = g_end_ready;
	p.players = end_players();
	p.ready_count = end_ready_count();
	p.left_ms = now - g_over_at < END_MS ? END_MS - (now - g_over_at) : 0;
	p.next_level = g_move_to;
	send_link(l, &p, sizeof p);
	g_link[l].last_end = now;
}

static void send_end_all(void)
{
	for (int l = 0; l < NPL; l++)
		if (live(l)) send_end(l);
}

static void back_to_lobby(const char *why)
{
	u32 level = g_level;
	log_msg("net: back to the lobby (%s): reloading level %d", why, level);
	g_over_lost = 1;   /* no goodbye: the other PCs go back too */
	g_match_pending = 0;
	/* (its reason, for the level's end line and the recording's "ended:": "match over" was said of a warm-up the host
	 * went on with after this PC lost it, 2026-12-06 f97bbe1) */
	session_end(why);
	/* Out of the session: if the host lets this PC in again, it's into the same session number
	 * (a warm-up goes on), which must not read as a repeat. A failed catch-up keeps it: HELLO
	 * says catchup_failed for that session. */
	if (g_mode == NET_JOIN && g_go_taken != g_cu_failed) g_go_taken = 0;
	g_load_step = "Back to the lobby";
	reload_level(level, 0);
}

static void end_received(int l, const PktEnd *p)
{
	if (p->level != g_level) return;
	if (g_mode == NET_HOST) {
		/* Only on the end screen: a joiner sends END until the next start reaches it, and one that came after the reload
		 * for the warm-up logged "pressed fire" again (2026-12-06 a0f93a6; begin_run cleared it, so only the line) */
		if (g_state != S_OVER) return;
		if (g_link[l].end_ready != (int)p->ready && p->ready) log_msg("net: %s (player %d) pressed fire", mp_name(l), l + 1);
		g_link[l].end_ready = p->ready;
		return;
	}
	if (p->next_level != g_move_to && (!p->next_level || slot_free_here(p->next_level))) {
		if (p->next_level) log_msg("net: back in the lobby, every PC's map is in level slot %d (\"Level slots\")", p->next_level);
		g_move_to = p->next_level;
	}
	g_end_players = p->players;
	g_end_ready_count = p->ready_count;
	g_end_left_ms = p->left_ms;
	g_end_rx = GetTickCount();
}

/* The tick that ended the match ran with real inputs on this PC */
static int over_confirmed(void)
{
	u32 t = players_over_tick();
	if (!t) return 0;
	if (g_state == S_LOST || !ROLLING) return 1;
	return t - g_start_tick <= g_verified && t - g_start_tick <= own_final();
}

static void enter_over(u32 now)
{
	u32 mask = present_mask() | (1u << g_slot);
	int w = players_winner(mask), order[NPL], n = players_ranking(mask, order);
	char line[160] = "";

	g_over_lost = g_state == S_LOST;
	g_state = S_OVER;
	g_over_at = now;
	for (int l = 0; l < NPL; l++) {
		g_link[l].last_end = 0;
		g_link[l].end_ready = 0;
	}
	g_end_ready = 0;
	g_fire_down = fire_down();   /* fire held as the match ended doesn't count */
	g_end_players = bits(mask);
	g_end_ready_count = 0;
	g_end_left_ms = END_MS;
	g_end_rx = now;
	g_look_who = 0;
	items_stop_firing();   /* no more ticks: a trigger held now would loop its sound until the reload */
	mp_sound("objective_new");
	for (int i = 0; i < n; i++) {
		char one[48];
		fmt(one, "%s%s %d", i ? ", " : "", mp_name(order[i]), players_score(order[i]));
		if (str_len(line) + str_len(one) < sizeof line) fmt(line + str_len(line), "%s", one);
	}
	log_msg("net: the match is over after %d ticks: %s; %s", g_ticks, line,
	        w < 0 ? "a draw" : w == g_slot ? "this PC's player won" : "another player won");
	if (g_dedicated && g_mode == NET_HOST)
		server_print("The match is over: %s. %s%s", line[0] ? line : "nobody played", w < 0 ? "A draw" : "Winner: ", w < 0 ? "" : mp_name(w));
}

#define REC_AIM_LR(r)           (*(const float *)((r) + 0x24))
#define REC_AIM_UD(r)           (*(const float *)((r) + 0x28))
#define CHR_FACING(c)           (*(float *)((c) + 0x170))
#define CHR_FACING_TURN(c)      (*(float *)((c) + 0x174))
#define CHR_WEAPON(c)           (*(u8 **)((c) + 0x194))
#define WEAPON_AIM_SPEED(w)     (*(float *)(*(u8 **)((w) + 4) + 0x7c))   /* the weapon's class, +0x7c */
#define ACT_LOOK(a)             ((float *)((a) + 0x21b0))
#define ACT_AIM_YAW(a)          (*(float *)((a) + 0x21bc))
#define ACT_AIM_PITCH(a)        (*(float *)((a) + 0x21c0))
#define AIM_RAD                 0.015625f
#define HALF_PI                 1.5707964f
#define TWO_PI                  6.2831855f

static float g_look_yaw, g_look_pitch;
static u32 g_look_at, g_look_acc;      /* GetTickCount of the last frame; ms x 60 not yet a tick */

static float fsqrt(float x)
{
	float r;
	__asm__("fsqrt" : "=t"(r) : "0"(x));
	return r;
}

static void fsincos(float a, float *s, float *c)
{
	long double sv, cv;
	__asm__("fsincos" : "=t"(cv), "=u"(sv) : "0"((long double)a));
	*s = (float)sv;
	*c = (float)cv;
}

static void over_look(u32 count, const u8 *actions, u32 now)
{
	u8 *gs = ONgGameState, *cam = gs ? GS_CAMERA(gs) : 0, *who, *act;
	float lr = 0, ud = 0, sy, cy, sp, cp, l, look[3], pitch;
	u32 n;

	if (!cam || *(u32 *)cam != 1 || !(who = CAM_TARGET(cam)) || !(act = ONrCharacter_GetActive(who))) return;
	/* a new stand starts from where the character looks now (it kept the last stand's direction
	 * for the same character, so the camera swung there: the next match's end, a playback) */
	if (who != g_look_who || now - g_look_at > 250) {
		g_look_who = who;
		g_look_yaw = CHR_FACING(who) - CHR_FACING_TURN(who) + ACT_AIM_YAW(act);
		g_look_pitch = ACT_AIM_PITCH(act);
		g_look_at = now;
		g_look_acc = 0;
	}

	if (actions && !live_menu_open() && !char_menu_open() && !music_menu_open())
		for (u32 i = 0; i < (count & 0xffff); i++) {
			lr += REC_AIM_LR(actions + i * 0x30);
			ud += REC_AIM_UD(actions + i * 0x30);
		}
	if (CHR_WEAPON(who)) {
		float k = WEAPON_AIM_SPEED(CHR_WEAPON(who)) * 0.5f;
		lr *= k;
		ud *= k;
	}
	if (ONgInvertLook) ud = -ud;
	g_look_yaw -= lr * AIM_RAD;
	while (g_look_yaw < 0) g_look_yaw += TWO_PI;
	while (g_look_yaw >= TWO_PI) g_look_yaw -= TWO_PI;
	g_look_pitch += ud * AIM_RAD;
	if (g_look_pitch < -HALF_PI) g_look_pitch = -HALF_PI;
	if (g_look_pitch > HALF_PI) g_look_pitch = HALF_PI;

	g_look_acc += (now - g_look_at) * 60;
	g_look_at = now;
	n = g_look_acc / 1000;
	g_look_acc -= n * 1000;
	if (n > 6) n = 6;   /* as many as a frame runs */
	if (!n) return;

	fsincos(g_look_yaw, &sy, &cy);
	fsincos(g_look_pitch, &sp, &cp);
	l = fsqrt(sy * sy + sp * sp + cy * cy);
	memcpy(look, ACT_LOOK(act), sizeof look);
	pitch = ACT_AIM_PITCH(act);
	ACT_LOOK(act)[0] = sy / l;
	ACT_LOOK(act)[1] = sp / l;
	ACT_LOOK(act)[2] = cy / l;
	ACT_AIM_PITCH(act) = g_look_pitch;
	while (n--) ONrCamera_Update(1, 0, 0);
	memcpy(ACT_LOOK(act), look, sizeof look);
	ACT_AIM_PITCH(act) = pitch;
}

static void ONI_FC camera_update(u32 ticks, u32 edx, u32 arg);

/* S_WAIT, from the reload until every PC is in: no ticks, so the camera never ran for the new
 * level and the host (whose camera nothing else moves) saw black until it moved. It runs as at
 * the match's end; a joiner's is pointed at its own player first (camera_update, no tick). */
static void wait_camera(u32 count, const void *actions, u32 now)
{
	camera_update(0, 0, 0);
	over_look(count, (const u8 *)actions, now);
}

static void host_check_silence(u32 now);
static void host_go(int warm);

static u32 over_frame(u32 count, const u8 *actions, u32 now, u32 *ticks_run)
{
	static int help_down;
	int down = fire_down(), help = focused() && oni_action_down(ONI_ACTION_PAUSESCREEN);

	/* F1 (the keys bound to pausescreen) from the key itself: the records skip frames while the clock stands (and are stripped) */
	if (help && !help_down && !live_menu_open() && !chat_blocking()) live_menu_help_request();
	help_down = help;
	/* (fire held when the guard ends doesn't count: it must go down again) */
	if (down && !g_fire_down && !g_end_ready && now - g_over_at >= END_GUARD_MS && !live_menu_open() && !char_menu_open() &&
	    !music_menu_open() && !chat_blocking()) {
		g_end_ready = 1;
		log_msg("net: fire pressed: ready to go back to the lobby");
		send_end_all();
	}
	g_fire_down = down;
	for (int l = 0; l < NPL; l++) {
		if (!live(l)) continue;
		if (now - g_link[l].last_end >= END_SEND_MS) send_end(l);
		if (now - g_link[l].last_send >= 100) send_inputs(l);   /* the others may still need our last ones */
	}
	if (g_mode == NET_HOST) {
		host_check_silence(now);
		if (((g_end_ready || g_dedicated) && end_ready_count() >= end_players()) || now - g_over_at >= END_MS) {
			log_msg("net: the match's end is over: %s", now - g_over_at >= END_MS ? "time's up" : "everyone pressed fire");
			host_go(1);
			if (ticks_run) *ticks_run = 0;
			return 0;
		}
	} else if (now - g_over_at >= END_MS + 5000) {
		back_to_lobby(g_over_lost ? "the host left after the match" : "nothing from the host");
		if (ticks_run) *ticks_run = 0;
		return 0;
	}
	players_net_frame(0, 0);
	u32 err = run_update(0, ticks_run);   /* the game stands */
	over_look(count, actions, now);       /* but the camera turns */
	return err;
}

static void host_begin(void);

/* host: player l can join the session in progress (see "Joining a game in progress") */
static int catchup_possible(int l)
{
	if (g_mode != NET_HOST || g_state != S_RUN || !ROLLING || !g_hist_ok || l <= 0 || l >= NPL || g_link[l].no_catchup) return 0;
	return spect_place(l) || (l < (int)capacity() && players_can_join(l));   /* (a spectator needs no spawn point) */
}

/* host: player l starts catching up: it hears so in LOBBY (catchup), loads the level and asks for
 * the session's inputs. Its player has no character and nothing pressed until it's in. */
static void start_joining(int l)
{
	Link *k = &g_link[l];
	k->joining = 1;
	k->waiting = k->rejoin = 0;
	k->ready = 0;
	k->spect_gen = 0;
	if (l < (int)g_nplayers) {   /* its place is in the session already (it was gone, or no one's) */
		g_gone &= ~(1u << l);
		g_left &= ~(1u << l);
		g_absent |= 1u << l;
	}
	log_msg("net: %s (player %d) joins the %s in progress: catching up from its tick 0 (the session is at tick %d)",
	        mp_name(l), l + 1, g_warm ? "warm-up" : "match", g_ticks);
}

/* host: a place for a PC that wants in: a free one the map has a spawn point for, or during a
 * session one whose player is gone; -1: full */
static int free_place(const SOCKADDR_IN *from)
{
	u32 cap = capacity();
	int l;
	if (places_taken() >= cap) return -1;
	for (l = 1; l < (int)cap; l++)
		if (!g_link[l].used) break;
	if (l >= (int)cap && g_state == S_RUN) {
		for (l = 1; l < (int)cap; l++)
			if (g_link[l].used && gone(l) && !g_link[l].rejoin) break;
		if (l >= (int)cap) return -1;
		log_msg("net: %s's place (player %d, gone) goes to a new player", mp_name(l), l + 1);
		g_link[l].used = 0;
		g_gone &= ~(1u << l);   /* no one plays it until the new player is in */
		g_left &= ~(1u << l);
		g_absent |= 1u << l;
	}
	if (l >= (int)cap) return -1;
	memset(&g_link[l], 0, sizeof g_link[l]);
	g_link[l].addr = *from;
	g_link[l].used = 1;
	link_reset(&g_link[l]);
	g_link[l].last_recv = g_last_join = GetTickCount();
	g_names_serial++;
	names_push();
	pid_of(ip_of(from), 1);
	return l;
}

/* host: joining player l caught up to tick from: it gets everyone's inputs from there, and its
 * player is added to the session (no one plays it yet: absent) */
static void joining_live(int l, u32 from)
{
	Link *k = &g_link[l];
	if (k->joining != 1 || !from || from > g_hist_n) return;
	if (!spect_place(l)) {   /* a spectator never joins the session's players: everyone's inputs, nothing of its own */
		if ((u32)l >= g_nplayers) add_players((u32)l + 1, 0);
		g_absent |= 1u << l;
	}
	k->joining = 2;
	for (int q = 0; q < NPL; q++) k->ack[q] = q < (int)g_nplayers && from < have_of(q) ? from : have_of(q);
	memset(k->sent_hi, 0, sizeof k->sent_hi);
	memset(k->theirs, 0, sizeof k->theirs);
	memset(k->checked, 0, sizeof k->checked);
	k->adv = k->adv_known = 0;
	k->stamp = k->stamp_at = 0;
	k->sent_sig = 0;
	k->spect_gen = k->live_from = from;
	k->own_ack = k->own_sent = k->real_hi = from;
	k->near_since = 0;
	k->held_logged = 0;
	/* Its input packets count from here, as its PC's own count started with its level's load ("Lost input packets"; in_hi
	 * stays): a player who came back into a session went on from its first time in it, and its PC logged "10 of 13990 to
	 * it" in 30 s (2026-12-06 f97bbe1, after the freeze: 10375 of them from before it left) */
	k->in_got = k->in_lost = k->their_got = k->their_lost = 0;
	k->log_got = k->log_lost = k->log_tgot = k->log_tlost = 0;
	log_msg("net: %s (player %d) caught up to tick %d (the session is at %d): in sync, coming in", mp_name(l), l + 1, from,
	        g_ticks);
}

/* host: the joining players that are in sync come in. Each needs: inputs from its PC near this
 * PC's ticks, ours reaching it, and every other PC knowing its player (they ran its absent ticks
 * as nothing pressed). It comes in at the first tick whose input isn't made yet: its own inputs
 * count from there, and the host's record says it has a character from there.
 * Near means steadily: JOIN_STEADY live ticks of its own first, then JOIN_STEADY of ours in a row
 * with its inputs within JOIN_GAP and packets coming. Its first live frame does slow one-time
 * work (rollback's start; the Windows joiner of 2026-11-06 went quiet ~1.4 s there): taken in
 * at its first input, everyone's game stood still waiting for it (the host 64 frames). Now a
 * PC that hitches only comes in later. */
static void joining_frame(void)
{
	u32 now = GetTickCount();
	for (int l = 1; l < NPL && l < (int)g_nplayers; l++) {
		Link *k = &g_link[l];
		int known = 1;
		if (!k->used || k->joining != 2 || !k->adv_known) continue;
		/* (near: a round trip later for ours to be acknowledged, half one for its inputs; 2026-12-04 lab: a joiner with a
		 * 330 ms round trip never came in, JOIN_GAP's 333 ms less the frames an input waits on each PC) */
		u32 trip = k->ping > 0 ? ((u32)k->ping * 60 + 999) / 1000 : 0;
		if (k->spect_gen < k->live_from + JOIN_STEADY || k->spect_gen + JOIN_GAP + trip / 2 < g_ticks ||
		    k->ack[0] + JOIN_GAP + trip < g_gen || (int)(now - k->last_recv) > JOIN_QUIET_MS) {
			if (k->near_since && !k->held_logged++)
				log_msg("net: %s (player %d) fell behind at tick %d (its inputs up to %d, %d ms since its last packet): it "
				        "comes in once it keeps up", mp_name(l), l + 1, g_ticks, k->spect_gen, (int)(now - k->last_recv));
			k->near_since = 0;
			continue;
		}
		if (!k->near_since) k->near_since = g_ticks ? g_ticks : 1;
		if (g_ticks < k->near_since + JOIN_STEADY) continue;
		for (int o = 1; o < NPL; o++)
			if (o != l && live(o) && !g_link[o].joining && o < (int)g_nplayers && !(g_link[o].knows >> l & 1)) known = 0;
		if (!known) continue;
		fill_gone();
		u32 t = g_have[l];
		if (t < g_gen) t = g_gen;
		while (g_have[l] < k->spect_gen || g_have[l] < t) {   /* nothing pressed up to where it comes in */
			u32 slot = g_have[l] % RING;
			memset(g_in[l][slot], 0, 0x30);
			g_in_at[l][slot] = g_have[l] + 1;
			g_have[l]++;
		}
		t = g_have[l];
		g_absent &= ~(1u << l);
		g_on_from[l] = t;
		g_off_from[l] = 0xffffffffu;
		k->joining = 0;
		k->ready = 0;
		int n = bits(present_mask());
		log_msg("net: %s (player %d) comes into the game at tick %d (now %d), with %d player%s", mp_name(l), l + 1, t, g_ticks,
		        n, n == 1 ? "" : "s");
	}
}

/* host: the replay of player l's PC came out differently: it comes in the old way, at the next
 * reload (a warm-up starts again for it; a match takes it at its end) */
static void catchup_failed(int l)
{
	Link *k = &g_link[l];
	if (k->no_catchup) return;
	log_msg("net: %s (player %d) couldn't catch up (its replay came out differently): it comes in at the next reload",
	        mp_name(l), l + 1);
	k->no_catchup = 1;
	k->joining = 0;
	k->waiting = 1;
	g_absent |= l < (int)g_nplayers ? 1u << l : 0;
	g_last_join = GetTickCount();
}

/* host: the PC at link l, back in its lobby, wants the other kind of place: a spectator's (/spectate)
 * or a player's (a spectator's /join). It gets a new link there, as someone new would, and its old
 * place goes: a player's as when one leaves (mark_gone: its character is out from the next tick
 * the host makes, and someone new may take the place). With no place free it keeps its own (its
 * PC sees that in the LOBBY's slot and says so). Returns the link it has now. */
static int switch_place(int l, int watch, const SOCKADDR_IN *from)
{
	char name[MP_NAME_MAX];
	int n, session = g_state != S_LOBBY && g_state != S_IDLE;

	if (watch) n = spectators_here() >= NET_WATCHERS_MAX || !ROLLING ? -1 : add_link(from, 1);   /* (they catch up: rollback only) */
	else if (g_link[l].queued ? queue_pos(l) != 1 : queue_len() != 0) {   /* others are first in the queue to play */
		log_msg("net: %s (player %d) asked for a player's place: others are before it in the queue", mp_name(l), l + 1);
		return l;
	} else n = !session ? (places_taken() >= capacity() ? -1 : add_link(from, 0)) : free_place(from);
	if (n < 0) {
		log_msg("net: %s (player %d) asked for a %s's place: none is free, it keeps its own", mp_name(l), l + 1,
		        watch ? "spectator" : "player");
		return l;
	}
	str_cpy(name, sizeof name, g_link[l].name);
	str_cpy(g_link[n].name, MP_NAME_MAX, name);
	g_link[n].entered = 1;   /* (no "entered the game": the line below says it) */
	if (session && !spect_place(l) && l < (int)g_nplayers && !gone(l)) mark_gone(l, 1, "watches now (a spectator's place)", 0);
	log_msg("net: %s moves from place %d to place %d (%s)", name, l + 1, n + 1, watch ? "a spectator's" : "a player's");
	if (session && gone(l)) {   /* a player's place: a leaver's until the next reload or someone new (free_place) */
		memset(&g_link[l].addr, 0, sizeof g_link[l].addr);   /* (its PC is at n now: link_of must find that) */
		/* no name: its PC is listed at n, so F1 shows no "(left)" row for it (each /spectate and /join
		 * left one more of the same player, 2026-12-01: mp_board.c listed) */
		g_link[l].name[0] = 0;
		mp_name_set(l, "");
		g_link[l].waiting = g_link[l].rejoin = g_link[l].joining = 0;
	} else if (session) {
		memset(&g_link[l], 0, sizeof g_link[l]);   /* a spectator's place: free */
		g_names_serial++;
		names_push();
	} else {
		remove_link(l);   /* (in the lobby the ones after it move up: n is in the other range, it stays) */
	}
	g_names_serial++;
	names_push();   /* (its name at its new place, on every screen) */
	server_line(name, watch ? "is spectating" : "joins as a player");
	return n;
}

/* "Level slots": a slot mask's levels, "31 30 20" ("none" for 0) */
static const char *slots_text(u32 mask, char *out)
{
	char *o = out;
	for (u32 s = 31; s >= 20; s--)
		if (mask >> s & 1) {
			fmt(o, o == out ? "%u" : " %u", s);
			o += str_len(o);
		}
	if (o == out) str_cpy(out, 8, "none");
	return out;
}

/* host: a HELLO from a PC on another level than this one (see "Level slots") */
static void slot_hello(int l, const PktHello *p, const SOCKADDR_IN *from)
{
	static u32 said_level, said_to, said_at;
	u32 now = GetTickCount(), all, target = 0;
	int place = l > 0 ? l : 0, say = said_level != p->level || said_to != g_move_to || now - said_at > LOST_MS;
	char a[48], b[48];

	if (g_state == S_IDLE) return;   /* reloading: its level isn't g_level yet (the next HELLO is answered) */
	if (say) said_level = p->level, said_at = now;
	if (!custom_game_level_dir(g_level)) {   /* a numbered level: the same number on every PC, nothing moves */
		if (say) log_msg("net: a joiner is on level %d, this is level %d (not a custom map: it can't move)", p->level, g_level);
		said_to = g_move_to;
		send_lobby_addr(from, place, 0, NETBAD_SLOT);
		return;
	}
	if (p->free_slots >> g_level & 1) {   /* it can come to this slot: it moves (joiner_slot) */
		if (say) log_msg("net: a joiner is on level %d: it moves its map to this one, %d", p->level, g_level);
		said_to = g_move_to;
		send_lobby_addr(from, place, 0, NETBAD_SLOT);
		return;
	}
	if (g_move_to && (p->free_slots >> g_move_to & 1)) {
		target = g_move_to;
	} else {
		all = custom_game_free_slots() & p->free_slots;
		for (int k = 1; k < NPL; k++)
			if (g_link[k].used && k != l) all &= g_link[k].free_slots;   /* (every PC of this game moves too) */
		if (p->level <= 31 && (all >> p->level & 1)) target = p->level;   /* the joiner's own: one reload fewer */
		for (u32 s = 31; s >= 20 && !target; s--)
			if (all >> s & 1) target = s;
	}
	if (!target) {
		if (say) log_msg("net: a joiner is on level %d: level %d is taken there (free there: %s), and no slot is free on every PC "
		                 "(here: %s)", p->level, g_level, slots_text(p->free_slots, a), slots_text(custom_game_free_slots(), b));
		said_to = g_move_to;
		str_cpy(g_slot_note, sizeof g_slot_note, "A player can't join: no level slot free on every PC");
		refuse("joiner", NETBAD_SLOT, 0);
		send_lobby_addr(from, place, 0, NETBAD_SLOT);
		return;
	}
	if (g_move_to != target) {
		g_move_to = target;
		log_msg("net: a joiner has level slot %d taken (an AE level?): every PC's map moves to slot %d at the next reload", g_level,
		        target);
	}
	said_to = g_move_to;
	send_lobby_addr(from, place, 0, NETBAD_SLOT);   /* (next_level: target) */
	/* at once where a reload costs nothing: the lobby, or the warm-up (its countdown to the match aside) */
	if ((g_state == S_LOBBY || (g_state == S_RUN && g_warm && !g_countdown_end)) && !g_match_pending && !g_reload &&
	    (!g_slot_moved_at || now - g_slot_moved_at >= SLOT_MOVE_MS)) {
		g_slot_moved_at = now | 1;
		log_msg("net: everyone reloads with the map in level slot %d", target);
		if (g_dedicated) server_print("Moving the map to level slot %u for a joiner.", target);
		host_go(1);
	} else if (g_state != S_LOBBY && !g_warm) {
		str_cpy(g_slot_note, sizeof g_slot_note, "A player joins after this match (level slot taken there)");
		refuse("joiner", NETBAD_SLOT, 0);
	}
}

/* The host: from a joiner (link l, -1 for an address it doesn't know yet) */
static void host_hello(int l, const PktHello *p, const SOCKADDR_IN *from)
{
	u32 bad;

	if (l > 0) g_link[l].free_slots = p->free_slots;
	if (p->level != g_level) {
		slot_hello(l, p, from);
		return;
	}
	if (l >= 0) g_link[l].last_recv = GetTickCount();
	/* removed by the server's admin: it hears why, nothing else. By IP address (a new port is a
	 * restart away), but only for someone new or the removed link itself: players already in the
	 * game behind the same address (one router, CGNAT, this PC) stay */
	if ((l < 0 || gone(l)) && ban_note(ip_of(from))) {
		g_lobby_note = ban_note(ip_of(from));
		send_lobby_addr(from, 0, 0, NETBAD_KICKED);
		g_lobby_note = 0;
		if (l > 0 && (g_state == S_LOBBY || g_link[l].waiting || g_link[l].joining)) remove_link(l);
		return;
	}
	if (l > 0 && !p->phase && p->catchup_failed && g_link[l].joining) catchup_failed(l);
	if (l > 0 && g_link[l].move_seen && (int)(p->move - g_link[l].move_seen) < 0) return;   /* an older HELLO than one already read (UDP reorders) */
	if (l > 0) g_link[l].move_seen = p->move;
	/* /spectate, or a spectator's /join: each move once (one refused stays refused, a HELLO still on its way included) */
	if (l > 0 && !p->phase && (p->watch != 0) != spect_place(l) && p->move != g_link[l].move_done && !compat_problems(&p->c)) {
		int n = switch_place(l, p->watch != 0, from);
		g_link[l].move_done = p->move;
		g_link[n].move_seen = g_link[n].move_done = p->move;
		if (n != l) {
			l = n;
			if (g_state != S_LOBBY) {
				if (catchup_possible(l)) start_joining(l);
				else g_link[l].waiting = 1;
			}
			send_lobby(l, 0);
			return;
		}
		/* no place free: its PC is going back to its lobby all the same; a player in the session
		 * leaves it as its PC goes (no one waits for its reload) and catches up in its place (below) */
		if (g_state != S_LOBBY && g_state != S_IDLE && !spect_place(l) && l < (int)g_nplayers && !gone(l) && !g_link[l].joining &&
		    !g_link[l].waiting)
			mark_gone(l, 0, "went back to its lobby (no spectator's place free)", 0);
	}
	if (g_state == S_LOBBY || (!p->phase && (l < 0 || g_link[l].waiting || g_link[l].joining == 1))) {
		if (p->phase) return;   /* it reloaded already; it says phase 0 again soon or waits */
		bad = compat_problems(&p->c);
		if (bad) {   /* not the same game: it stays out of the lobby, and hears why */
			u32 now = GetTickCount();
			refuse("joiner", bad, &p->c);
			if (!(bad & ~(NETBAD_LEVEL0 | NETBAD_MAP | NETBAD_MODS))) {   /* things the joiner may fix by itself */
				if (!g_fixing_since || now - g_fixing_last > FIXING_MS) g_fixing_since = now;
				g_fixing_last = now;
				g_problem_hidden = now - g_fixing_since < FIXING_MS;
			}
			send_lobby_addr(from, l > 0 ? l : 0, 0, bad);
			if (l > 0) remove_link(l);
			return;
		}
		if (l < 0) {
			const u8 *ip = (const u8 *)&from->addr;
			if (p->watch && !ROLLING) {   /* a spectator catches up with the session: rollback only */
				refuse("spectator", NETBAD_SPECTATE, 0);
				send_lobby_addr(from, 0, 0, NETBAD_SPECTATE);
				return;
			}
			int as_spect = 0;
			if (p->watch) l = spectators_here() >= NET_WATCHERS_MAX ? -1 : add_link(from, 1);   /* the Join page's Spectate */
			else if (queue_len()) l = -1;   /* spectators wait for a player's place: they come first ("The queue to play") */
			else l = g_state == S_LOBBY ? (places_taken() >= capacity() ? -1 : add_link(from, 0)) : free_place(from);
			/* no player's place: a spectator's then, when there's one (the server filled up while it
			 * downloaded the map or level0; 2026-11-28: a 59 s download turned away). /join puts it
			 * in the queue to play */
			if (l < 0 && !p->watch && ROLLING && spectators_here() < NET_WATCHERS_MAX) {
				l = add_link(from, 1);
				as_spect = l >= 0;
			}
			if (l < 0) {
				refuse("joiner", NETBAD_FULL, 0);
				send_lobby_addr(from, 0, 0, NETBAD_FULL);
				return;
			}
			if (spect_place(l))
				log_msg("net: %d.%d.%d.%d:%d joined as a spectator (place %d, %d of %d)%s", ip[0], ip[1], ip[2], ip[3],
				        ntohs(from->port), l + 1, spectators_here(), NET_WATCHERS_MAX, as_spect ? ": no player's place was free" : "");
			else
				log_msg("net: %d.%d.%d.%d:%d joined the lobby as player %d (%d of %d)", ip[0], ip[1], ip[2], ip[3],
				        ntohs(from->port), l + 1, places_taken(), capacity());
			g_link[l].move_seen = g_link[l].move_done = p->move;   /* (a new PC: its moves before don't count) */
			g_link[l].free_slots = p->free_slots;
			check_files("joiner", &p->c);
			g_problem = 0;
			if (g_state != S_LOBBY) {
				if (catchup_possible(l)) start_joining(l);
				else g_link[l].waiting = 1;
			}
		}
		/* a spectator that went back to its lobby for a new session ("go"): it catches up once it runs */
		if (spect_place(l) && g_link[l].waiting && catchup_possible(l)) start_joining(l);
		if (g_link[l].ready != (int)p->ready && !spect_place(l)) {
			log_msg("net: %s (player %d) is %s", mp_name(l), l + 1, p->ready ? "ready" : "not ready");
			if (p->ready) ready_said(l);
		}
		g_link[l].ready = spect_place(l) ? 0 : p->ready;
		send_lobby(l, 0);
		return;
	}
	if (l < 1) return;
	if (!p->phase && (gone(l) || (g_state == S_RUN && g_warm) || g_link[l].joining == 2)) {   /* it's back in its lobby */
		if (!gone(l) && !g_link[l].joining) mark_gone(l, 0, "went back to its lobby", 0);
		if (catchup_possible(l)) {   /* it joins the session again, as it goes on */
			g_link[l].entered = 0;   /* "entered the game" again with its name */
			start_joining(l);
			send_lobby(l, 0);
			return;
		}
		if (spect_place(l)) {   /* a spectator catches up once it can (host_hello's lobby branch) */
			g_link[l].waiting = 1;
			g_link[l].joining = 0;
			return;
		}
		if (!g_link[l].rejoin) g_last_join = GetTickCount();   /* the next reload takes it */
		g_link[l].rejoin = 1;
		g_link[l].joining = 0;
		return;
	}
	if (gone(l) || !p->phase) return;   /* S_WAIT sends "go" again by itself */
	if (p->phase == 3) {   /* joining: still catching up, or caught up to live_from */
		if (g_link[l].joining == 1 && p->live_from) joining_live(l, p->live_from);
		return;
	}
	if (g_link[l].joining) return;
	if (p->phase == 2) {   /* its warm-up: the ready flag */
		if (g_state != S_RUN || !g_warm) return;
		if (g_link[l].ready != (int)p->ready) {
			log_msg("net: %s (player %d) is %s", mp_name(l), l + 1, p->ready ? "ready" : "not ready");
			if (p->ready) ready_said(l);
		}
		g_link[l].ready = p->ready;
		return;
	}
	if (g_state == S_WAIT) {
		bad = compat_problems(&p->c);
		if (bad) {   /* changed since the lobby: no START, it doesn't play */
			refuse("joiner", bad, &p->c);
			return;
		}
		if (!g_link[l].arrived) {
			const u8 *ip = (const u8 *)&from->addr;
			g_link[l].arrived = 1;
			log_msg("net: %d.%d.%d.%d:%d (player %d) is in (input delay %d ticks there)", ip[0], ip[1], ip[2], ip[3],
			        ntohs(from->port), l + 1, p->delay);
			check_start("joiner", p->start_tick, p->state_hash, p->fpu_cw, &p->c);
		}
		for (int k = 1; k < (int)g_nplayers; k++)
			if (!gone(k) && !g_link[k].arrived) return;   /* the others are still loading */
		host_begin();
		return;
	}
	send_start(l);   /* again for every HELLO: the first START may be lost */
}

/* joiner: the host's LOBBY is on another level than this PC (see "Level slots") */
static void joiner_slot(const PktLobby *p)
{
	u32 to = p->level;

	if (!custom_game_level_dir(g_level)) {   /* a numbered level: nothing moves */
		fmt(g_slot_note, "Can't join: the host is on level %u, you on %u", p->level, g_level);
		refuse("host", NETBAD_SLOT, 0);
		return;
	}
	if (!slot_free_here(to)) to = p->next_level;   /* the host moves everyone (to this one, or one free here) */
	if (to == g_level) {   /* the host comes to this PC's slot: wait for it */
		if (p->in_match) fmt(g_slot_note, "Level slot %u is taken here: you join after this match", p->level);
		else str_cpy(g_slot_note, sizeof g_slot_note, "The host moves the map to your level slot...");
		refuse("host", NETBAD_SLOT, 0);
		g_problem_hidden = !p->in_match;   /* (a moment, logged only) */
		return;
	}
	if (!slot_free_here(to)) {
		str_cpy(g_slot_note, sizeof g_slot_note, "Can't join: no level slot free on every PC");
		refuse("host", NETBAD_SLOT, 0);
		return;
	}
	if (p->in_match && to != p->level) {   /* the host moves after its match: this PC's reload then goes there */
		fmt(g_slot_note, "Level slot %u is taken here: you join after this match", p->level);
		refuse("host", NETBAD_SLOT, 0);
		return;
	}
	log_msg("net: the host's map is in level slot %u, this PC's in %u: moving it to %u (\"Level slots\")", p->level, g_level, to);
	g_problem = 0;
	g_move_to = to;
	g_quiet_end = 1;   /* (no goodbye: it comes back as it is) */
	session_end("the map moves to another level slot");
	g_quiet_end = 0;
	g_match_pending = 0;
	g_cover_pending = 1;   /* one loading popup until it's in */
	g_load_step = "Moving the map to the host's level slot";
	reload_level(g_level, 0);
}

static void joiner_lobby(const PktLobby *p)
{
	int go = p->go && p->session != g_go_taken;   /* a repeat of a reload already done means nothing */

	g_link[0].last_recv = GetTickCount();
	if (p->refused & NETBAD_KICKED) {   /* the server's admin removed this PC (see "Dedicated server") */
		memcpy(g_kick_note, p->note, sizeof g_kick_note);
		g_kick_note[sizeof g_kick_note - 1] = 0;
		clean_text(g_kick_note, sizeof g_kick_note);
		if (!g_kick_note[0]) str_cpy(g_kick_note, sizeof g_kick_note, "The server removed you.");
		if (g_state != S_LOBBY && g_state != S_IDLE) {
			log_msg("net: removed by the server: %s", g_kick_note);
			chat_server(g_kick_note);
			back_to_lobby("removed by the server");
			return;
		}
		refuse("host", NETBAD_KICKED, 0);
		return;
	}
	if (!p->refused && (p->dedicated != 0) != g_ded_host) {   /* before any level of its sessions loads (players.c) */
		g_ded_host = p->dedicated != 0;
		players_set_dedicated(g_ded_host);
		log_msg("net: the host %s a dedicated server", g_ded_host ? "is" : "isn't");
	}
	if (!p->refused) set_char_rules(p->char_rules & NET_MUTATORS_ALL, "the host's");
	if (g_state == S_WAIT) return;
	if (p->level != g_level) {   /* "Level slots" */
		if ((p->refused & NETBAD_SLOT) || !p->refused) joiner_slot(p);
		return;
	}
	if (p->refused & NETBAD_SLOT) return;   /* (an old answer: this PC is on the host's level now) */
	if (g_state != S_LOBBY && !go) {   /* in a synced session only the ready state and "go" count */
		if (g_warm && !p->refused) {
			g_host_heard = 1;
			g_lobby_players = p->players;
			g_lobby_ready = p->ready;
			g_lobby_countdown = p->countdown_ms;
			g_lobby_rx = g_link[0].last_recv;
		}
		return;
	}
	if (p->refused) {   /* the host keeps this PC out: nothing else in it counts */
		refuse("host", p->refused, 0);
		/* only the map differs and the host can send it: reload, downloading it first */
		/* level0 first: the map's refusal comes again after that reload. While a fix is under way
		 * the refusal is only logged: the reload checks again. */
		/* then the mods' scripts (the map's refusal comes once more after that reload too) */
		if (p->refused & NETBAD_LEVEL0) g_problem_hidden = level0_swap_start(p->level0);
		else if (p->refused & NETBAD_MODS) g_problem_hidden = mods_swap_start(p->mods);
		else if (p->refused == NETBAD_MAP && p->map_offer) g_problem_hidden = map_download_start();
		return;
	}
	if (!g_host_heard) log_msg("net: in the host's lobby as player %d", p->slot + 1);
	else if ((int)p->slot != g_slot) log_msg("net: now player %d in the host's lobby", p->slot + 1);
	g_host_heard = 1;
	g_problem = 0;
	if (p->slot >= 1 && p->slot < NPL) g_slot = (int)p->slot;
	g_lobby_spectators = p->spectators;
	g_lobby_places = p->places;
	g_lobby_capacity = p->capacity;
	/* the place the host gave decides; while a move is asked, only once the host did or refused it
	 * (a LOBBY sent before the HELLO came still has the old place) */
	if (!g_move_asked || p->move_done == g_move_seq) {
		if (g_move_asked && spect_place(g_slot) != g_watch_want) {
			if (!g_queue_want)   /* (in the queue it asks again: queue_frame) */
				chat_server(g_watch_want ? "No spectator's place was free: you play on." : "No player's place was free: you keep watching.");
			log_msg("net: the host had no %s's place free", g_watch_want ? "spectator" : "player");
		}
		if (!g_move_asked && !g_watch_want && spect_place(g_slot)) {   /* (host_hello: a full server's spectator's place) */
			chat_server("The server is full: you're watching. /join puts you in the queue to play.");
			log_msg("net: the server is full: a spectator's place instead");
		}
		g_move_asked = 0;
		g_watch_want = spect_place(g_slot);
		if (!g_watch_want && g_queue_want) {   /* a player's place at last: out of the queue */
			g_queue_want = g_queue_pos = 0;
			log_msg("net: out of the queue to play: a player's place");
		}
		players_spectate_want(g_watch_want);   /* (a spectator's PC: no F3, the watcher's view) */
	}
	/* the host's gameplay settings: for the warm-up, and the match's level reload */
	players_set_respawn_ticks(p->respawn_ticks);
	items_set_default_ticks(p->item_ticks);
	g_time_limit = p->time_limit;
	g_score_limit = p->score_limit;
	g_lobby_players = p->players;
	g_lobby_ready = p->ready;
	g_lobby_countdown = p->countdown_ms;
	g_lobby_rx = g_link[0].last_recv;
	g_lobby_match = p->in_match != 0;
	if (go && g_move_asked && spect_place(g_slot) != g_watch_want) return;   /* a move is asked: not into the old place's session */
	if (go && spect_place(g_slot)) {   /* a new session: a spectator catches up with it from its lobby once it runs */
		g_quiet_end = 1;   /* (no goodbye: the host keeps its place) */
		if (g_state != S_LOBBY) back_to_lobby("the host starts a new session: watching it from its lobby");
		g_quiet_end = 0;
		return;
	}
	if (go) {
		if (p->players < 2 || p->players > PLS || (int)p->slot >= (int)p->players || p->slot < 1) {
			log_msg("net: the host's match has %d players, this PC as player %d: not playable here", p->players, p->slot + 1);
			return;
		}
		g_nplayers = p->players;
		g_match_seed = p->seed;
		g_match_local_seed = p->local_seed;
		g_go_taken = p->session;
		g_warm = p->warm != 0;
		g_catchup = 0;
		/* the host's reload goes to another level slot ("Level slots"): this PC's too */
		g_move_to = p->next_level && p->next_level != g_level && slot_free_here(p->next_level) ? p->next_level : 0;
		if (p->next_level && p->next_level != g_level && !g_move_to)
			log_msg("net: the host moves the map to level slot %u, which is taken here", p->next_level);
		start_match();
	} else if (p->catchup && g_state == S_LOBBY && p->session != g_go_taken && p->session != g_cu_failed &&
	           !(g_move_asked && spect_place((int)p->slot) != g_watch_want)) {   /* (not into the place a move leaves) */
		/* the session goes on without a reload: load it as everyone did, and catch up */
		if (p->load_players < 1 || p->load_players > PLS || p->slot < 1 || p->slot >= NPL) {
			log_msg("net: the host's session loaded with %d players, this PC as player %d: not playable here", p->load_players,
			        p->slot + 1);
			return;
		}
		g_nplayers = p->load_players;
		g_match_seed = p->seed;
		g_match_local_seed = p->local_seed;
		g_seed = p->run_seed;
		g_local_seed = p->run_local_seed;
		g_cu_start_tick = p->start_tick;
		g_cu_start_hash = p->start_hash;
		g_go_taken = p->session;
		g_warm = p->warm != 0;
		g_delay = 0;   /* (the host joins players in only with rollback) */
		g_catchup = 1;
		g_lobby_match = 0;
		log_msg("net: joining the host's %s in progress as player %d", g_warm ? "warm-up" : "match", g_slot + 1);
		start_match();
	}
}

static void joiner_start(const PktStart *p)
{
	u32 bad;
	g_link[0].last_recv = GetTickCount();
	if (g_state != S_WAIT) return;
	if (p->level != g_level) {
		log_msg("net: the host is on level %d, this is level %d", p->level, g_level);
		return;
	}
	bad = compat_problems(&p->c);
	if (bad) {   /* changed since the lobby: the match doesn't begin */
		refuse("host", bad, &p->c);
		return;
	}
	if (p->players != g_nplayers) {
		log_msg("net: the host's match has %d players, this PC loaded it for %d: not starting", p->players, g_nplayers);
		return;
	}
	check_start("host", p->start_tick, p->state_hash, p->fpu_cw, &p->c);
	g_seed = p->seed;
	g_local_seed = p->local_seed;
	g_gone = p->gone & ~(1u << g_slot);
	if (p->delay <= 30) g_delay = p->delay;   /* the host's, on every PC (0: rollback) */
	begin_run();
}

static void receive(void)
{
	static u8 buf[2048];
	static u32 last;
	SOCKADDR_IN from;
	int len, n, l;
	u32 t = GetTickCount();

	if (last && t - last > STALL_MS) g_stall_at = t ? t : 1;
	g_recv_prev = last;
	last = t;

	for (;;) {
		len = sizeof from;
		n = recvfrom(g_sock, buf, sizeof buf, 0, &from, &len);
		if (n < 0) {
			if (WSAGetLastError() == 10054) continue;   /* WSAECONNRESET: an earlier send bounced */
			return;
		}
		if (stun_packet(buf, (u32)n, &from)) continue;   /* this PC's internet address (stun.c) */
		if (helper_packet(g_sock, buf, (u32)n, &from)) continue;   /* the server list and introductions (helper.c) */
		const PktHead *h = (const PktHead *)buf;
		if (g_mode == NET_JOIN)   /* the host by a guessed port or the relay: its own address from here on (helper.c) */
			helper_route_in(g_sock, &from.addr, &from.port, (u32)n >= sizeof *h && h->magic == MAGIC && h->type == PKT_COOKIE);
		if ((u32)n < 8 || h->magic != MAGIC) {
			stranger(&from, "not Arklite's");
			continue;
		}
		g_npackets_recv++;
		if (g_mode == NET_HOST) spray_heard(from.addr);
		if (h->type == PKT_INFO_REQ && g_mode == NET_HOST) {   /* the Join list: anyone may ask */
			if (h->proto == PROTO ? (u32)n >= INFO_SHORT : (u32)n >= 16) answer_info(buf, (u32)n, &from);
			continue;
		}
		l = link_of(&from);
		if (g_mode == NET_JOIN && l != 0) {   /* only the host talks to a joiner */
			stranger(&from, "not the host");
			continue;
		}
		if (g_state == S_IDLE) continue;   /* not in a level yet: the others will resend */
		if (h->proto != PROTO) {   /* another Arklite: its packets can't be read */
			if (g_mode == NET_HOST && l < 0 && h->type != PKT_HELLO) {
				stranger(&from, "another protocol");
				continue;
			}
			if (!(g_problem & NETBAD_PROTO) || GetTickCount() - g_problem_at > LOST_MS)
				log_msg("net: packet of protocol %d from the %s, this is %d: use the same Arklite.dll on every PC", h->proto,
				        g_mode == NET_HOST ? "joiner" : "host", PROTO);
			refuse(g_mode == NET_HOST ? "joiner" : "host", NETBAD_PROTO, 0);
			continue;
		}
		if ((u32)n < sizeof *h) {
			stranger(&from, "too short");
			continue;
		}
		if (g_mode == NET_HOST && h->key != cookie_of(&from)) {   /* see "Strangers" */
			/* a would-be joiner's request, or a player's packet whose key went wrong (its PC took a
			 * forged PKT_COOKIE): the right one back, no bigger than what came */
			if (((h->type == PKT_HELLO || h->type == PKT_MAP_LIST_REQ || h->type == PKT_MAP_REQ || h->type == PKT_L0_REQ) &&
			     (u32)n >= sizeof *h + 8) ||
			    l >= 0)
				send_cookie(&from);
			else
				stranger(&from, h->key ? "wrong key" : "no key");
			continue;
		}
		if (g_mode == NET_JOIN) {
			if (h->type == PKT_COOKIE) {
				join_heard();
				joiner_cookie(h->key);
				continue;
			}
			if (!host_keyed(h)) {
				stranger(&from, "the host's address without this PC's key");
				continue;
			}
			join_heard();
		}
		if (g_mode == NET_HOST && h->type == PKT_L0_REQ && (u32)n >= sizeof(PktL0Req)) {   /* see "level0 sync" */
			visitor_seen(&from);
			zs_serve_ranges((const PktL0Req *)buf, &from);
			continue;
		}
		if (g_mode == NET_HOST && (h->type == PKT_MAP_LIST_REQ || h->type == PKT_MAP_REQ)) {
			visitor_seen(&from);
			map_serve(buf, n, &from);
			continue;
		}
		if (h->type == PKT_HELLO && g_mode == NET_HOST && (u32)n >= sizeof(PktHello)) {
			host_hello(l, (const PktHello *)buf, &from);
			continue;
		}
		if (l < 0) {   /* everything else only from a PC in this lobby or match */
			stranger(&from, "not in the game");
			continue;
		}
		if (g_mode == NET_HOST && g_state != S_LOBBY && gone(l)) continue;
		if (h->type == PKT_HIST_REQ && g_mode == NET_HOST && (u32)n >= sizeof(PktHistReq)) {
			hist_serve(l, (const PktHistReq *)buf);
		} else if (h->type == PKT_HIST && g_mode == NET_JOIN && (u32)n >= sizeof(PktHist)) {
			hist_received((const PktHist *)buf, (u32)n);
		} else if (h->type == PKT_LOBBY && g_mode == NET_JOIN && (u32)n >= sizeof(PktLobby)) {
			joiner_lobby((const PktLobby *)buf);
		} else if (h->type == PKT_START && g_mode == NET_JOIN && (u32)n >= sizeof(PktStart)) {
			joiner_start((const PktStart *)buf);
		} else if (h->type == PKT_VOTE && g_mode == NET_JOIN && (u32)n >= sizeof(PktVote)) {
			vote_received(buf, (u32)n);
		} else if (h->type == PKT_VMAPS_REQ && g_mode == NET_HOST && (u32)n >= sizeof(PktVMapsReq)) {
			vmaps_serve(l, (const PktVMapsReq *)buf);
		} else if (h->type == PKT_VMAPS && g_mode == NET_JOIN && (u32)n >= sizeof(PktVMaps)) {
			vmaps_received((const PktVMaps *)buf);
		} else if (h->type == PKT_INFO && g_mode == NET_JOIN) {   /* the F1 screen's Server Info ("Server info in a game") */
			ginfo_received(buf, (u32)n);
		} else if (h->type == PKT_END && (u32)n >= sizeof(PktEnd)) {
			end_received(l, (const PktEnd *)buf);
		} else if (h->type == PKT_INPUT && (g_state == S_RUN || g_state == S_OVER)) {
			g_link[l].last_recv = GetTickCount();
			if (!g_ninputs_recv++) {
				log_msg("net: first input from %s", g_mode == NET_HOST ? "a joiner" : "the host");
				/* joiner: the host runs the session from here; what this PC sent before may have waited in the host's socket
				 * while its level loaded, so those round trips aren't the connection (as a stall of this PC's: g_stall_at).
				 * A slow host's load came out as an 899 ms round trip at a warm-up's tick 0: inputs made 30 ticks ahead,
				 * the controls 500 ms late for 11 s (2026-12-06, a0f93a6) */
				if (g_mode == NET_JOIN) g_stall_at = g_link[l].last_recv ? g_link[l].last_recv : 1;
			}
			on_input(l, (const u8 *)buf, (u32)n);
		} else if (h->type == PKT_INPUT) {
			static PktInput pk;
			const u8 *d;
			input_arrived(l, (const u8 *)buf, (u32)n, &pk, &d);   /* (not taken in this state, but not lost: "Lost input packets") */
		} else if (h->type == PKT_NAME && g_mode == NET_HOST && (u32)n >= sizeof(PktName)) {
			const PktName *p = (const PktName *)buf;
			char name[MP_NAME_MAX];
			memcpy(name, p->name, sizeof name);
			name[sizeof name - 1] = 0;
			clean_text(name, sizeof name);
			if (!str_ieq_n(name, g_link[l].name, MP_NAME_MAX) || str_len(name) != str_len(g_link[l].name)) {
				if (g_link[l].entered && *g_link[l].name && *name) {   /* a new name (F2 or /name) */
					char what[CHAT_MAX];
					fmt(what, "is now known as %s", name);
					server_line(g_link[l].name, what);
				}
				str_cpy(g_link[l].name, MP_NAME_MAX, name);
				mp_name_set(l, name);
				g_names_serial++;
			}
			if (!g_link[l].entered) {   /* its name comes right after it joined */
				g_link[l].entered = 1;
				server_line(mp_name(l), "entered the game");
				if (g_motd[0] && chat_link(l)) {   /* the message of the day, to that player alone */
					char t[CHAT_MAX];
					log_msg("net: message of the day to player %d", l + 1);
					fmt(t, "Server MOTD: %s", g_motd);
					chat_queue(l, CHAT_SERVER, CHAT_ALL, t);   /* (a server line goes to l's queue only) */
				}
			}
		} else if (h->type == PKT_NAMES && g_mode == NET_JOIN && (u32)n >= sizeof(PktNames)) {
			const PktNames *p = (const PktNames *)buf;
			for (int q = 0; q < NPL; q++) g_slot_pid[q] = p->id[q];
			g_spect_names = 0;
			for (int q = 0; q < NPL; q++) {
				char name[MP_NAME_MAX];
				if (q == g_slot) continue;
				memcpy(name, p->name[q], sizeof name);
				name[sizeof name - 1] = 0;
				clean_text(name, sizeof name);
				mp_name_set(q, name);
				if (spect_place(q) && name[0]) g_spect_names |= 1u << q;
			}
		} else if (h->type == PKT_MUSIC && g_mode == NET_JOIN && (u32)n >= __builtin_offsetof(PktMusic, names)) {
			const PktMusic *p = (const PktMusic *)buf;
			u32 len = p->len, room = (u32)n - (u32)__builtin_offsetof(PktMusic, names);
			int before = music_host_names_count();
			music_host_names(p->names, len < room ? len : room);
			if (music_host_names_count() != before)
				log_msg("net: the host's scripts name %d more tracks as music (the music player lists them while playing there)",
				        music_host_names_count() - before);
		} else if (h->type == PKT_STATUS && (u32)n >= sizeof(PktStatus)) {
			const PktStatus *p = (const PktStatus *)buf;
			if (g_mode == NET_HOST) {
				status_set(l, p->status[l]);   /* its own place only */
				queue_set(l, p->queue_want);
			} else {
				for (int q = 0; q < NPL; q++)
					if (q != g_slot) status_set(q, p->status[q]);
				queue_heard(p->queue, p->queue_open);
			}
		} else if ((h->type == PKT_CHAT && (u32)n >= sizeof(PktChat)) || (h->type == PKT_CHAT_ACK && (u32)n >= sizeof(PktChatAck))) {
			if (h->type == PKT_CHAT) chat_received(l, (const PktChat *)buf);
			else chat_acked(l, (const PktChatAck *)buf);
		} else if (h->type == PKT_BYE && g_mode == NET_HOST) {
			if (g_state == S_LOBBY || g_link[l].waiting || g_link[l].joining || spect_place(l)) {
				lobby_leave(l);
			} else {
				mark_gone(l, 1, g_state == S_OVER ? "left after the match" : "left", 1);
			}
		} else if (h->type == PKT_BYE && g_mode == NET_JOIN && g_cover) {   /* still joining: "Joining stops when the host goes" */
			join_gone(GONE_BYE, "joining");
		} else if (h->type == PKT_BYE && g_state == S_RUN) {
			log_msg("net: the host left; the other players stand still");
			if (g_ded_host) chat_server("The server closed.");
			else server_line(mp_name(0), "left the game");
			g_lost_left = 1;
			g_state = S_LOST;
		} else if (h->type == PKT_BYE && g_state == S_OVER && !g_over_lost) {
			log_msg("net: the host left after the match");
			if (g_ded_host) chat_server("The server closed.");
			else server_line(mp_name(0), "left the game");
			g_over_lost = 1;
		} else if (h->type == PKT_BYE && g_state == S_LOBBY && g_host_heard) {
			log_msg("net: the host left the lobby");
			if (g_ded_host) chat_server("The server closed.");
			else server_line(mp_name(0), "left the game");
			g_host_heard = 0;
		}
	}
}

/* ---- Session ------------------------------------------------------------------------------ */

static void catchup_begin(void);

/* What every PC of a session must have the same of for its floats to come out the same; compare
 * the PCs' lines when they desync by a few float steps (see "Problem reports of 2026-11-13") */
static void log_floats(void)
{
	char mods[700];
	log_msg("net: floats: x87 results %08x under control word %04x, MXCSR %04x (the same on every PC of a session, or floats come "
	        "out differently)", lockstep_fpu_fingerprint(), fpu_control_word(), lockstep_mxcsr() & 0xffc0);
	if (modules_changed(mods, sizeof mods)) log_msg("net: modules in Oni: %s", mods);
}

static void session_begin(u32 level)
{
	if (g_mode == NET_HOST) {   /* ("Max latency allowed") */
		u32 m = GetPrivateProfileIntA("host", "max_latency", 0, ini_path());
		g_max_latency = !m ? 0 : m < MAX_LATENCY_MIN ? MAX_LATENCY_MIN : m;
		if (g_max_latency) log_msg("net: max latency allowed: %u ms (a player over it for %d s is kicked for a minute)",
		                           g_max_latency, MAX_LATENCY_MS / 1000);
	}
	CharSum *c = g_mine[0].chars;
	u32 n;

	g_level = level;
	if (g_move_to == level) g_move_to = 0;   /* ("Level slots": there) */
	g_state = g_match_pending ? S_WAIT : S_LOBBY;
	g_look_who = 0;   /* S_WAIT's camera starts again from the character */
	{
		u32 map = hash_map(level);
		if (map != g_map_hash) log_msg("net: level %d's files: %08x", level, map);
		g_map_hash = map;
	}
	g_ticks = 0;
	g_stall_frames = g_stall_ticks = 0;
	g_sync_skip_at = g_sync_skipped = 0;
	g_sync_extra_at = g_sync_extra = 0;
	g_has_pending = 0;
	memset(g_in, 0, sizeof g_in);
	memset(g_in_at, 0, sizeof g_in_at);
	memset(g_have, 0, sizeof g_have);
	memset(g_last_local, 0, sizeof g_last_local);
	memset(g_mine, 0, sizeof g_mine);
	if (g_tring)
		for (u32 k = 0; k < TRING; k++) g_tring[k].tick = 0;
	memset(g_peer_ping, 0xff, sizeof g_peer_ping);
	g_last_hash_tick = g_last_hash = 0;
	g_checks = g_bad_checks = g_first_bad = 0;
	g_oos_said = g_oos_heard = 0;
	g_rs_gen = g_oos_now = g_ck_last = g_ck_zero = 0;
	g_rs_tick = g_rs_secs = g_rs_floor = g_rs_clear_at = 0;
	g_rs_want = g_rewound_secs = 0;
	memset(g_ckh, 0, sizeof g_ckh);
	rollback_checkpoints_drop();
	memset(g_published, 0, sizeof g_published);
	memset(g_pred, 0, sizeof g_pred);
	g_absent = 0;
	memset(g_base, 0, sizeof g_base);
	for (int p = 0; p < NPL; p++) {
		g_on_from[p] = p < (int)g_nplayers ? 0 : 0xffffffffu;
		g_off_from[p] = 0xffffffffu;
	}
	g_joining = 0;
	g_cu_abort = 0;
	g_verified = 0;
	memset(g_dec_at, 0, sizeof g_dec_at);   /* ("A slow player pays") */
	memset(g_dec_cmp, 0, sizeof g_dec_cmp);
	memset(g_dec_streak, 0, sizeof g_dec_streak);
	memset(g_dec_n, 0, sizeof g_dec_n);
	memset(g_dec_diff, 0, sizeof g_dec_diff);
	memset(g_own_dec, 0, sizeof g_own_dec);
	g_dec_level = g_dec_level_diff = 0;
	g_own_conf = g_own_conf_in = 0;
	g_own_bad = NO_TICK;
	g_own_fixed = g_own_rb = g_own_deep = g_own_deep_ticks = g_own_deep_us = g_own_lost = 0;
	g_own_level_fixed = g_own_level_deep = g_own_deep_at = 0;
	g_ck_rerun = 0;
	g_ck_kept = g_ck_missed = 0;
	aim_reset();
	g_rb_started = g_rb_off = 0;
	g_rollbacks = g_resim_ticks = g_rb_failed = g_rb_deepest = g_rb_frames = 0;
	memset(g_seen, 0, sizeof g_seen);
	memset(g_seen_30, 0, sizeof g_seen_30);
	g_seen_lines = 0;
	g_npackets_sent = g_npackets_recv = g_ninputs_recv = g_send_errors = 0;
	g_bad_input_packets = 0;
	g_last_status = g_wait_since = GetTickCount();
	g_gen = g_delay;   /* ticks 0..delay-1: no input from any PC */
	g_start_tick = GS_TICK(ONgGameState);
	g_start_fpu = fpu_control_word();
	lockstep_fpu_watch(g_start_fpu);
	g_start_hash = summarize_with(c, &n, 0);
	if (!g_match_pending) {   /* F3 pressed before a reload into a warm-up still counts */
		g_ready = 0;
		g_warm = 0;
	}
	g_lobby_match = 0;
	g_countdown_end = 0;
	g_lobby_players = 1;
	g_lobby_ready = 0;
	g_lobby_countdown = 0xffffffffu;
	g_host_heard = 0;
	for (int l = 0; l < NPL; l++) {   /* each link starts this level from nothing */
		Link *k = &g_link[l];
		memset(k->ack, 0, sizeof k->ack);
		memset(k->sent_hi, 0, sizeof k->sent_hi);
		memset(k->theirs, 0, sizeof k->theirs);
		memset(k->checked, 0, sizeof k->checked);
		k->adv = k->adv_known = 0;
		k->stamp = k->stamp_at = k->ping_sum = k->ping_n = k->ping_max = 0;
		k->in_got = k->in_lost = k->their_got = k->their_lost = 0;   /* ("Lost input packets": this level's; in_hi stays) */
		k->log_got = k->log_lost = k->log_tgot = k->log_tlost = 0;
		k->ping = -1;
		k->sent_sig = 0;
		k->arrived = k->ready = k->end_ready = 0;
		k->knows = 0;
		k->own_ack = k->own_sent = k->own_lost = k->real_hi = k->over_at = 0;
	}
	if (g_state == S_LOBBY) g_catchup = 0;
	if (g_state == S_LOBBY) {
		g_gone = g_left = 0;
		if (g_mode == NET_HOST) {   /* the joiners come in again, in the order they say hello */
			for (int l = 1; l < NPL; l++) memset(&g_link[l], 0, sizeof g_link[l]);
			names_push();
			g_slot = 0;
		}
		log_msg("net: level %d loaded: lobby (F3: ready)%s", level, g_mode == NET_HOST ? ", waiting for players to join" : "");
	} else {
		log_msg("net: level %d reloaded for the %s (tick %d, state %08x, %d characters, %d player%s, this PC's is player %d); %s",
		        level, g_warm ? "warm-up" : "match", g_start_tick, g_start_hash, n, g_nplayers, g_nplayers == 1 ? "" : "s", g_slot + 1,
		        g_mode == NET_HOST ? "waiting for the joiners" : g_catchup ? "catching up with the host" : "joining the host");
		if (g_catchup && g_mode == NET_JOIN) catchup_begin();
	}
}

static void begin_run(void)
{
	g_state = S_RUN;
	g_match_pending = 0;
	g_load_players = g_nplayers;
	if (ROLLING) hist_reset();   /* the host serves it to joiners; every PC records it (rec_write) */
	else g_hist_ok = g_hist_cut = 0;
	if (!g_warm) g_ready = 0;
	g_gen = g_delay;   /* ticks 0..delay-1: no input from any PC */
	for (int l = 0; l < NPL; l++) {
		g_link[l].last_recv = GetTickCount();
		g_link[l].end_ready = 0;
		g_link[l].ping = -1;
	}
	players_reset_scores();
	motd_show();   /* a listen host's own look at it (a dedicated server's is at its start) */
	if (g_warm) {
		players_set_limits(0, 0, 0);
	} else {
		players_set_limits(1, g_time_limit * 3600, g_score_limit);
		mp_sound("objective_new");
		g_fight_at = GetTickCount() | 1;
	}
	fmt(g_session, "L%d-%08x%08x", g_level, g_seed, g_local_seed);
	g_rec_warm = g_warm;
	g_rec_mseed[0] = g_match_seed;
	g_rec_mseed[1] = g_match_local_seed;
	g_live_from = 0;   /* (set again only by a catch-up)*/
	g_journal_n = 0;
	log_msg("net: %s on (%s, player %d of %d), RNG %08x/%08x, input delay %d ticks; limits: %d min, %d points",
	        g_warm ? "warm-up" : "game", mode_name(), g_slot + 1, g_nplayers, g_seed, g_local_seed, g_delay, g_time_limit, g_score_limit);
	log_floats();
}

/* ---- Joining a game in progress: the joiner ------------------------------------------------- *
 * The level just loaded as on every PC at the session's start. S_CATCHUP: the session's inputs
 * come from the host (hist_request), and each frame runs as many of their ticks as CATCHUP_US
 * allows, silently (ONgSoundOn off: which sounds play is never game state), then draws. Every
 * HASH_EVERY ticks the state is checked against the host's hash; a difference ends it (the host
 * then lets this PC in at the next reload, as before). Within LIVE_GAP of the host's last final
 * tick, catchup_live: from here on the inputs come as in any session (PKT_INPUT, rollback on),
 * from the tick reached; HELLO phase 3 says which. This PC is in sync but not in the game yet
 * (joining 2): its player has no character, so its inputs change nothing, until the host's record
 * says otherwise (joining_frame on the host). */

static void catchup_begin(void)
{
	u32 now = GetTickCount();

	if (g_start_tick != g_cu_start_tick || g_start_hash != g_cu_start_hash)
		log_msg("net: the level started differently here (tick %d, state %08x) than on the host (tick %d, state %08x): the "
		        "replay will come apart", g_start_tick, g_start_hash, g_cu_start_tick, g_cu_start_hash);
	else
		log_msg("net: level-start state matches the host's (%08x)", g_start_hash);
	g_state = S_CATCHUP;
	g_match_pending = 0;
	g_catchup = 0;
	g_joining = 1;
	g_rec_warm = g_warm;          /* (the recording's header: catching up skips begin_run) */
	g_journal_n = 0;
	g_rec_mseed[0] = g_match_seed;
	g_rec_mseed[1] = g_match_local_seed;
	g_load_players = g_nplayers;
	g_ready = 0;
	g_cu_abort = 0;
	g_cu_began = now;
	hist_reset();
	if (!g_hist_ok) {
		back_to_lobby("no memory to catch up with");
		return;
	}
	if (g_playback) pb_fill();   /* the recording as the session's history */
	for (int l = 0; l < NPL; l++) {
		g_link[l].last_recv = now;
		g_link[l].ping = -1;
	}
	players_reset_scores();
	if (g_warm) players_set_limits(0, 0, 0);
	else players_set_limits(1, g_time_limit * 3600, g_score_limit);
	g_cu_sound = ONgSoundOn;
	ONgSoundOn = 0;
	/* here, not in the first live frame (rolling_frame): that frame's time is time the others may
	 * wait for this PC (on Windows the roster and its textures are part of a ~1.4 s first frame) */
	hud_textures_prepare();
	fmt(g_session, "L%d-%08x%08x", g_level, g_seed, g_local_seed);
	log_msg("net: catching up with the host's %s (player %d), RNG %08x/%08x", g_warm ? "warm-up" : "match", g_slot + 1, g_seed,
	        g_local_seed);
	log_floats();
}

/* Caught up: the session's live inputs from tick g_ticks on */
static void catchup_live(u32 now)
{
	u32 n = g_hist_nplayers > (u32)g_slot + 1 || spect_place(g_slot) ? g_hist_nplayers : (u32)g_slot + 1;

	ONgSoundOn = g_cu_sound;
	g_state = S_RUN;
	g_joining = 2;
	g_live_from = g_ticks;
	g_nplayers = n > PLS ? PLS : n;
	for (int p = 0; p < NPL; p++) {
		memset(g_in[p], 0, sizeof g_in[p]);
		memset(g_in_at[p], 0, sizeof g_in_at[p]);
		memset(g_pred[p], 0, sizeof g_pred[p]);
		if (g_ticks && p < PLS)   /* the last input: what the guesses repeat until the live ones come */
			memcpy(g_in[p][(g_ticks - 1) % RING], g_hist + (g_ticks - 1) * HIST_TICK + p * 12, 0x30);
		g_have[p] = g_ticks;
		for (int l = 0; l < NPL; l++) g_link[l].ack[p] = g_ticks;
	}
	g_absent = 0;
	g_gen = g_verified = g_ticks;
	g_own_conf = g_own_conf_in = g_ticks;   /* ("A slow player pays": its inputs before count as made) */
	g_own_bad = NO_TICK;
	memset(g_own_dec, 0, sizeof g_own_dec);
	g_has_pending = 0;
	memset(g_last_local, 0, sizeof g_last_local);
	g_ninputs_recv = 0;
	g_link[0].last_recv = g_last_status = now;
	g_link[0].adv = g_link[0].adv_known = 0;
	g_rb_started = g_rb_off = 0;   /* rollback starts at the next tick */
	log_msg("net: caught up to tick %d in %d s (the host had %d): in sync, waiting to come into the game", g_ticks,
	        (now - g_cu_began) / 1000, g_hist_avail);
	send_hello();
}

static u32 g_pb_realtime_n;

static void fly_record(const u32 *rec);

static u32 catchup_frame(u32 count, void *actions, u32 *ticks_run, u32 now)
{
	u32 t0 = counter(), total = 0, err = 0, ran;

	if (!g_playback && (count & 0xffff) && actions) fly_record((const u32 *)actions);   /* (the free flight's keys) */

	if (!g_playback) {
		if ((int)(now - g_link[0].last_recv) > LOST_MS) {
			back_to_lobby("nothing from the host while catching up");
			if (ticks_run) *ticks_run = 0;
			return 0;
		}
		if (now - g_last_hello >= HELLO_MS) send_hello();
		hist_request(now);
	}
	{
		static int read;
		if (!read) {   /* ARKLITE_PLAYBACK_REALTIME[=<tick>]: at the game's speed (from that tick on, fast before it) */
			char v[16];
			const char *c = v;
			read = 1;
			if (GetEnvironmentVariableA("ARKLITE_PLAYBACK_REALTIME", v, sizeof v)) g_pb_from = pb_num(&c, 0);
		}
		g_pb_realtime_n = g_playback && (u32)g_ticks >= g_pb_from ? (count & 0xffff) : 0xffffffffu;
	}
	while (g_ticks < g_hist_n && us(counter() - t0) < CATCHUP_US && g_pb_realtime_n) {
		u32 n = g_hist_n - g_ticks, before = g_ticks;
		if (n > 6) n = 6;
		if (g_pb_realtime_n == 0xffffffffu && (u32)g_ticks < g_pb_from && n > g_pb_from - (u32)g_ticks)
			n = g_pb_from - (u32)g_ticks;   /* (fast up to the tick, then at the game's speed) */
		if (n > g_pb_realtime_n) n = g_pb_realtime_n;
		g_pb_realtime_n = g_pb_realtime_n == 0xffffffffu ? g_pb_realtime_n : g_pb_realtime_n - n;
		memset(g_frames, 0, sizeof g_frames);
		for (u32 k = 0; k < n; k++)
			for (int p = 0; p < PLS; p++) memcpy(g_frames[p][k], g_hist + (g_ticks + k) * HIST_TICK + p * 12, 0x30);
		if (!g_ticks) {
			lockstep_set_seeds(g_seed, g_local_seed);
			if (g_playback && !g_pb_t0) g_pb_t0 = GetTickCount();
		}
		players_net_frame(g_frames, n);
		err = run_update(n, &ran);
		total += ran;
		if (g_playback && g_pb_t0 && (u32)g_ticks / 2000 != before / 2000)   /* (spans to compare builds or maps by) */
			log_msg("playback: tick %u at %u ms", g_ticks, GetTickCount() - g_pb_t0);
		if (g_ticks == before || g_cu_abort) break;
	}
	if (g_playback && (g_cu_abort || g_ticks >= g_hist_n)) {   /* came apart, or played to the end: the game stands */
		pb_end(g_cu_abort ? "came apart" : "played to the end");
		players_net_frame(0, 0);
		err = run_update(0, ticks_run);
		if (ticks_run) *ticks_run = 0;
		return err;
	}
	if (g_cu_abort) {   /* the replay came out differently: in the old way, at the next reload */
		g_cu_failed = g_go_taken;
		g_state = S_LOBBY;   /* (so HELLO says phase 0, with catchup_failed) */
		for (int i = 0; i < 3; i++) send_hello();
		g_state = S_CATCHUP;
		g_quiet_end = 1;   /* no goodbye: the host keeps this PC's place for the reload */
		back_to_lobby("the replay came out differently from the host's game");
		g_quiet_end = 0;
		if (ticks_run) *ticks_run = 0;
		return 0;
	}
	if (!total) {   /* waiting for the host's inputs: the game stands */
		players_net_frame(0, 0);
		err = run_update(0, ticks_run);
		/* A playback at the game's speed between two of its ticks stands for nothing: the screen
		 * draws more often than 60 times a second. The stand's camera turn (over_look) there
		 * turned the camera to its own old direction in every frame without a tick, and the
		 * next tick turned it back: at 181 frames a second two frames in three, "the camera
		 * seems to rotate like crazy between frames" (user, 2026-11-23, a playback on Windows;
		 * 6 degrees and back, caught writing the camera with the page made read-only) */
		if (!g_playback) wait_camera(count, actions, now);
		total = 0;
	}
	if (ticks_run) *ticks_run = total;
	if (now - g_last_status >= 5000) {
		log_msg("net: catching up: tick %d, %d of the host's %d here", g_ticks, g_hist_n, g_hist_avail);
		g_last_status = now;
	}
	if (g_ticks == g_hist_n && g_hist_avail && g_hist_n + LIVE_GAP >= g_hist_avail) catchup_live(now);
	return err;
}

/* host: every joiner of the match is in (or gone): the match starts on every PC */
static void host_begin(void)
{
	lockstep_get_seeds(&g_seed, &g_local_seed);
	begin_run();
	fill_gone();
	for (int l = 1; l < (int)g_nplayers; l++)
		if (!gone(l)) send_start(l);
}

/* ---- Match recordings ------------------------------------------------------------------------ *
 * Every PC writes each network session it played (warm-up or match, 30 s or more) to
 * <log>.<session>.akn when it ends, and sends it with its log and its machine and setup dump
 * (report.c, reason "match"): every player's final input of every tick (the session's history,
 * which every PC keeps now, see hist_append) and this PC's state hash of every HASH_EVERY-th tick,
 * so ARKLITE_PLAYBACK plays the session again on another PC and says where it comes apart.
 *
 * File (little-endian): "AKRN", version 1, the header's length, the header (text, "key: value"
 * lines: versions, session, level and map, this PC's Compat record, seeds, mode, slot, players and
 * names, rules and limits), the ticks, the players a tick holds (PLS), the encoded ticks' length
 * and bytes (hist_encode's way: per tick the players whose input changed since the tick before, a bit
 * each in (players a tick + 7) / 8 bytes, then each one's 16-bit mask of the words that changed and
 * those words), the hashes' count and {tick, hash} pairs (0: not known); version 2 adds the frame
 * journal: the count of this PC's rolling frames and 3 bytes each (ticks run, the rollback's depth, 1
 * when it waited for inputs): the frame structure visual bugs live in (the frames without a tick of
 * 2026-11-15). Version 3 (roadmap step 1 B, 2026-11-29): 9 players a tick (two bytes of them), word 11
 * in protocol 35's layout (arklite.h); versions 1-2 hold 5 a tick (one byte), their word 11 is read
 * in the old layout (rec_word11_old). */
#define REC_MAGIC     0x4e524b41u   /* "AKRN" */
#define REC_VERSION   3   /* 2: the frame journal after the hashes; 3: 9 players, word 11's new layout */
#define REC_MASK_BYTES(npl) (((npl) + 7) / 8)

/* Word 11 of a version 1-2 recording (protocol 34 and before) in today's layout: the 10-bit tag 0x7fa00000 (mask
 * 0x7fe00000), who's in at bits 16-19 with its flag at bit 20; class, spectate and emote (bits 0-15) and busy (31)
 * stayed where they were. An untagged word was ignored then and still is (only busy kept). */
static u32 rec_word11_old(u32 w)
{
	u32 out = w & PLAYERS_BUSY_FLAG;
	if ((w & 0x7fe00000u) != 0x7fa00000u) return out;
	out |= PLAYERS_CHOICE_TAG | (w & 0xffffu);
	if (w & 0x00100000u) out |= PLAYERS_PRESENT_FLAG | ((w >> 16 & 0xfu) << PLAYERS_PRESENT_SHIFT);
	return out;
}
#define REC_MIN_TICKS (30 * 60)

static void rec_line(char *text, u32 size, const char *line)
{
	u32 n = str_len(text);
	if (n + str_len(line) + 3 < size) { str_cpy(text + n, size - n, line); n = str_len(text); text[n] = '\r'; text[n + 1] = '\n'; text[n + 2] = 0; }
}

static void rec_write_to(const char *given, const char *why, int send);

static void rec_write(const char *why) { rec_write_to(0, why, 1); }

/* bug.c: this session's recording so far (the session goes on), 0 if there is none */
int net_rec_snapshot(const char *path)
{
	if ((!g_hist_ok && !g_hist_cut) || !g_hist || !g_hist_n || !g_session[0] || (g_state != S_RUN && g_state != S_LOST && g_state != S_OVER))
		return 0;
	rec_write_to(path, "a /bug report (the session went on)", 0);
	return 1;
}

static void rec_write_to(const char *given, const char *why, int send)
{
	char path[MAX_PATH], line[256], name[MAX_PATH];
	static char text[8192];
	Compat c;
	u32 ticks = g_hist_n, cap, used = 0, w, nh, hdr[3], tail[3], top = 0;
	u8 *enc;
	HANDLE f;

	/* (a history that filled up (g_hist_cut) still has its first ticks: a session over 43 minutes kept no recording and
	 * sent no match report, 2026-12-06: the host's of a 65-minute warm-up) */
	if ((!g_hist_ok && !g_hist_cut) || !g_hist || (!given && ticks < REC_MIN_TICKS) || !g_session[0]) return;
	str_cpy(name, sizeof name, log_path());
	{
		u32 n = str_len(name);
		if (n > 4 && str_ieq_n(name + n - 4, ".log", 4)) name[n - 4] = 0;
	}
	if (given) str_cpy(path, sizeof path, given);
	else fmt(path, "%s.%s.akn", name, g_session);
	cap = ticks * (REC_MASK_BYTES(PLS) + PLS * (2 + 0x30)) + 64;
	enc = VirtualAlloc(0, cap, 0x3000, 4);
	if (!enc) { log_msg("net: no memory to write this session's recording"); return; }
	if (g_mode == NET_JOIN && g_live_from && g_slot > 0 && g_slot < PLS) {
		/* a session this PC caught up with: its own input before its player came into the game (never,
		 * if it only watched) the host never took (its history has none there), and the game didn't use
		 * it either: out, so every PC's recording is the same. (A session it was in from the start: its
		 * player is there from the level's load, every input counts.) */
		u32 in = players_came_in_tick(g_slot);
		for (u32 t = 0; t < ticks && t < in; t++) memset(g_hist + t * HIST_TICK + g_slot * 12, 0, 0x30);
	}
	{   /* the ticks */
		static const u32 zero[HIST_TICK];
		for (u32 t = 0; t < ticks; t++) {
			const u32 *row = g_hist + t * HIST_TICK, *prev = t ? row - HIST_TICK : zero;
			u32 k = used + REC_MASK_BYTES(PLS);
			memset(enc + used, 0, REC_MASK_BYTES(PLS));
			for (int p = 0; p < PLS; p++) {
				u16 words = 0;
				for (int x = 0; x < 12; x++)
					if (row[p * 12 + x] != prev[p * 12 + x]) words |= (u16)(1 << x);
				if (!words) continue;
				if ((u32)p >= top) top = (u32)p + 1;   /* (a player who had input: named below) */
				enc[used + p / 8] |= (u8)(1 << (p & 7));
				memcpy(enc + k, &words, 2);
				k += 2;
				for (int x = 0; x < 12; x++)
					if (words >> x & 1) { memcpy(enc + k, &row[p * 12 + x], 4); k += 4; }
			}
			used = k;
		}
	}
	text[0] = 0;
	compat_mine(&c);
	fmt(line, "arklite: %s, source %08x", ARKLITE_VERSION, (u32)ARKLITE_SRC_HASH); rec_line(text, sizeof text, line);
	fmt(line, "session: %s (%s)", g_session, g_rec_warm ? "warm-up" : "match"); rec_line(text, sizeof text, line);
	if (g_hist_cut) fmt(line, "ended: %s; its inputs from tick %u couldn't be kept", why, ticks);
	else fmt(line, "ended: %s", why);
	rec_line(text, sizeof text, line);
	fmt(line, "level: %d, map %s (%s), files %08x", g_level, custom_game_level_name(g_level), custom_game_level_folder(g_level), g_map_hash);
	rec_line(text, sizeof text, line);
	fmt(line, "compat: version %s, files %08x %08x %08x %08x, source %08x, map %08x, players %u, mods %08x", c.version, c.files[0],
	    c.files[1], c.files[2], c.files[3], c.dll, c.map, c.players, c.mods);
	rec_line(text, sizeof text, line);
	fmt(line, "seeds: %08x %08x", g_seed, g_local_seed); rec_line(text, sizeof text, line);
	fmt(line, "mode: %s, slot %d, players %u, ticks %u, live from %u", g_mode == NET_HOST ? "host" : "join", g_slot, g_nplayers, ticks, g_live_from);
	rec_line(text, sizeof text, line);
	fmt(line, "rules: %08x, limits %u min %d points, respawn %u ticks, items %u ticks", g_char_rules, g_time_limit, g_score_limit,
	    players_respawn_ticks(), items_default_ticks());
	rec_line(text, sizeof text, line);
	fmt(line, "load: players %u, match seeds %08x %08x, start tick %u, start state %08x, dedicated host %d", g_load_players,
	    g_rec_mseed[0], g_rec_mseed[1], g_start_tick, g_start_hash, g_mode == NET_HOST ? g_dedicated != 0 : g_ded_host != 0);
	rec_line(text, sizeof text, line);
	/* every player who had input, the ones who left included: the host's recording of a warm-up named only its own
	 * player after the joiner who played in it had left (its players went back to 1), 2026-12-06 f97bbe1 */
	if (top < g_nplayers) top = g_nplayers;
	for (int p = 0; p < (int)top && p < PLS; p++) { fmt(line, "player %d: %s", p + 1, mp_name(p)); rec_line(text, sizeof text, line); }
	nh = ticks / HASH_EVERY + 1;
	f = CreateFileA(path, 0x40000000, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
	if (f == INVALID_HANDLE_VALUE) { VirtualFree(enc, 0, 0x8000); return; }
	hdr[0] = REC_MAGIC; hdr[1] = REC_VERSION; hdr[2] = str_len(text);
	WriteFile(f, hdr, sizeof hdr, &w, 0);
	WriteFile(f, text, hdr[2], &w, 0);
	tail[0] = ticks; tail[1] = PLS; tail[2] = used;
	WriteFile(f, tail, sizeof tail, &w, 0);
	WriteFile(f, enc, used, &w, 0);
	WriteFile(f, &nh, 4, &w, 0);
	for (u32 i = 0; i < nh; i++) {
		u32 pair[2] = { i * HASH_EVERY, g_hist_hash[i] };
		WriteFile(f, pair, sizeof pair, &w, 0);
	}
	{   /* the frame journal: this PC's rolling frames of the session, 3 bytes each (ticks run, rollback depth, 1 waited) */
		u32 nf = g_journal ? g_journal_n : 0;
		WriteFile(f, &nf, 4, &w, 0);
		if (nf) WriteFile(f, g_journal, nf * 3, &w, 0);
	}
	CloseHandle(f);
	VirtualFree(enc, 0, 0x8000);
	log_msg("net: this session's recording: %s, %u ticks, %u KB of inputs", path, ticks, (used + 1023) / 1024);
	if (send) report_net(REPORT_MATCH, g_session, g_slot, ticks, path, 0, 0);
}

/* ---- Playback ------------------------------------------------------------------------------ *
 * ARKLITE_PLAYBACK=<recording.akn> (with ARKLITE_AUTOSTART=<its map>, tools/akn.py prints both)
 * plays a recorded session again on this PC, the way a joiner catches up with a session in
 * progress: the level loads in the lobby, the recording's settings go in as the host's would
 * (rules, limits, respawn and item times, the players the level loaded with, both RNG seed pairs,
 * the level-start state, this PC's slot as the recording's), the level reloads for it, and the
 * catch-up runs every recorded tick with every player's recorded input, comparing the state hash
 * every HASH_EVERY ticks with the recording's (catchup_check: a differing one is logged with the
 * characters, the images and the tick ring, as a joiner's would be). No network at all: no socket,
 * no helper, no reports. As fast as it can, or at the game's speed with ARKLITE_PLAYBACK_REALTIME
 * (=<tick>: fast up to that tick, at the game's speed from there); the loading popup covers the
 * fast part, the game shows from there and at the end, where it stands, or Oni closes with
 * ARKLITE_PLAYBACK_QUIT. */
static struct {
	u32 level, players, load_players, warm, rules, respawn, items, limit_min, dedicated, ticks, nh, start_tick, start_state;
	u32 seed[2], mseed[2];
	u32 l0[2];                 /* the level0 the recording PC ran (its compat line: the host's after a swap) */
	int slot, score;
	u32 *rows, *hash;
} g_pb;

/* the number at s (after spaces or commas; decimal, or hex with hex != 0), s moved past it */
static u32 pb_num(const char **s, int hex)
{
	u32 v = 0;
	const char *c = *s;
	while (*c == ' ' || *c == ',') c++;   /* (only separators: a letter isn't skipped, "match" isn't hex) */
	for (;;) {
		u32 d = *c >= '0' && *c <= '9' ? (u32)(*c - '0') : hex && *c >= 'a' && *c <= 'f' ? (u32)(*c - 'a' + 10) :
		        hex && *c >= 'A' && *c <= 'F' ? (u32)(*c - 'A' + 10) : 99;
		if (d == 99) break;
		v = v * (hex ? 16 : 10) + d;
		c++;
	}
	*s = c;
	return v;
}

/* in the header line starting with line ("mode: "), the place right after key ("players "); 0 if none */
static const char *pb_at(const char *text, const char *line, const char *key)
{
	u32 ln = str_len(line), kn = str_len(key);
	for (const char *l = text; *l; ) {
		if (str_ieq_n(l, line, ln)) {
			for (const char *c = l; *c && *c != '\n'; c++)
				if (str_ieq_n(c, key, kn)) return c + kn;
			return 0;
		}
		while (*l && *l != '\n') l++;
		if (*l) l++;
	}
	return 0;
}

/* the number at pb_at(text, line, key): decimal, or hex; 0 if not there */
static u32 pb_field(const char *text, const char *line, const char *key, int hex)
{
	const char *v = pb_at(text, line, key);
	return v ? pb_num(&v, hex) : 0;
}

static int pb_load(const char *path)
{
	HANDLE f = CreateFileA(path, 0x80000000, 1, 0, 3, 0x80, 0);
	u32 size, got = 0, pos, ticks, npl, enc_len, k = 0, version;
	u8 *data;
	char *text;
	const char *v;
	if (f == INVALID_HANDLE_VALUE) { log_msg("playback: can't open %s", path); return 0; }
	size = GetFileSize(f, 0);
	data = VirtualAlloc(0, size + 16, 0x3000, 4);
	if (!data) { CloseHandle(f); return 0; }
	ReadFile(f, data, size, &got, 0);
	CloseHandle(f);
	if (got < 24 || *(u32 *)data != REC_MAGIC || *(u32 *)(data + 4) < 1 || *(u32 *)(data + 4) > REC_VERSION) { log_msg("playback: %s isn't a recording", path); return 0; }
	version = *(u32 *)(data + 4);
	pos = 12 + *(u32 *)(data + 8);
	text = VirtualAlloc(0, pos, 0x3000, 4);
	memcpy(text, data + 12, pos - 12);
	text[pos - 12] = 0;
	ticks = *(u32 *)(data + pos); npl = *(u32 *)(data + pos + 4); enc_len = *(u32 *)(data + pos + 8);
	pos += 12;
	if (npl < 1 || npl > PLS || pos + enc_len + 4 > got) { log_msg("playback: %s holds %u players a tick, this Arklite %d at most", path, npl, PLS); return 0; }
	if (npl < PLS) log_msg("playback: %s is a version %u recording of %u players a tick: the places past them stay empty", path, version, npl);
	g_pb.ticks = ticks;
	g_pb.rows = VirtualAlloc(0, ticks * HIST_TICK * 4 + 16, 0x3000, 4);
	if (!g_pb.rows) return 0;
	{   /* the ticks: as rec_write encoded them */
		const u8 *enc = data + pos;
		u32 prev[HIST_TICK];
		memset(prev, 0, sizeof prev);
		for (u32 t = 0; t < ticks && k < enc_len; t++) {
			const u8 *mask = enc + k;
			k += REC_MASK_BYTES(npl);
			for (u32 p = 0; p < npl; p++) {
				u16 words;
				if (!(mask[p / 8] >> (p & 7) & 1)) continue;
				memcpy(&words, enc + k, 2);
				k += 2;
				for (int x = 0; x < 12; x++)
					if (words >> x & 1) {
						memcpy(&prev[p * 12 + x], enc + k, 4);
						if (x == 11 && version < 3) prev[p * 12 + 11] = rec_word11_old(prev[p * 12 + 11]);
						k += 4;
					}
			}
			memcpy(g_pb.rows + t * HIST_TICK, prev, sizeof prev);
		}
	}
	pos += enc_len;
	g_pb.nh = *(u32 *)(data + pos);
	pos += 4;
	g_pb.hash = VirtualAlloc(0, g_pb.nh * 4 + 16, 0x3000, 4);
	for (u32 i = 0; i < g_pb.nh && pos + 8 <= got; i++, pos += 8) g_pb.hash[i] = *(u32 *)(data + pos + 4);
	g_pb.level = pb_field(text, "level: ", "level: ", 0);
	if ((v = pb_at(text, "seeds: ", "seeds: "))) { g_pb.seed[0] = pb_num(&v, 1); g_pb.seed[1] = pb_num(&v, 1); }
	g_pb.slot = (int)pb_field(text, "mode: ", "slot ", 0);
	g_pb.players = pb_field(text, "mode: ", "players ", 0);
	g_pb.rules = pb_field(text, "rules: ", "rules: ", 1);
	g_pb.limit_min = pb_field(text, "rules: ", "limits ", 0);
	if ((v = pb_at(text, "rules: ", " min "))) {
		int neg = *v == '-';
		u32 sc;
		if (neg) v++;
		sc = pb_num(&v, 0);
		g_pb.score = neg ? -(int)sc : (int)sc;
	}
	g_pb.respawn = pb_field(text, "rules: ", "respawn ", 0);
	g_pb.items = pb_field(text, "rules: ", "items ", 0);
	g_pb.load_players = pb_field(text, "load: ", "players ", 0);
	if ((v = pb_at(text, "load: ", "match seeds "))) { g_pb.mseed[0] = pb_num(&v, 1); g_pb.mseed[1] = pb_num(&v, 1); }
	g_pb.start_tick = pb_field(text, "load: ", "start tick ", 0);
	g_pb.start_state = pb_field(text, "load: ", "start state ", 1);
	g_pb.dedicated = pb_field(text, "load: ", "dedicated host ", 0);
	g_pb.warm = str_contains_i(text, "(warm-up)") != 0;
	if ((v = pb_at(text, "compat: ", "files "))) {   /* Daodan, its settings, level0's .dat and .raw */
		pb_num(&v, 1);
		pb_num(&v, 1);
		g_pb.l0[0] = pb_num(&v, 1);
		g_pb.l0[1] = pb_num(&v, 1);
	}
	log_msg("playback: %s: level %u, %u ticks, %u hashes, player %d of %u, %s", path, g_pb.level, ticks, g_pb.nh, g_pb.slot + 1,
	        g_pb.players, g_pb.warm ? "warm-up" : "match");
	VirtualFree(data, 0, 0x8000);
	return g_pb.level && g_pb.load_players >= 1 && g_pb.load_players <= PLS;
}

/* Before the first load (this PC's files hashed): the recording's level0. This PC's own plays as it
 * is; a host's pair whole in AE\cache\ (joining that host put it there) opens with the first load,
 * as Join's Play opens it (net_join_level0). Not there: the recording plays on this PC's own, which
 * comes apart if the game reads anything different in it (a Windows PC's stock pair hashes
 * differently and plays the same). */
static void pb_level0(void)
{
	if (!g_pb.l0[0] && !g_pb.l0[1]) return;   /* (no compat line) */
	if (g_pb.l0[0] == g_files[2] && g_pb.l0[1] == g_files[3]) {
		log_msg("playback: the recording's level0 is this PC's own (%08x %08x)", g_files[2], g_files[3]);
		return;
	}
	if (level0_swap_ready(g_pb.l0) == 1 && l0_swap_room(0)) {
		g_l0_tried[0] = g_pb.l0[0];
		g_l0_tried[1] = g_pb.l0[1];
		g_l0_pending = 1;
		log_msg("playback: the recording's level0 is in %s: the level loads with it", g_l0_dir);
		return;
	}
	log_msg("playback: the recording's level0 (%08x %08x) isn't in cache\\%08x-%08x\\: it plays on this PC's own (%08x %08x)",
	        g_pb.l0[0], g_pb.l0[1], g_pb.l0[0], g_pb.l0[1], g_files[2], g_files[3]);
}

/* the lobby's first frame: the recording's settings in place as the host's, and the reload for it */
static void pb_start(void)
{
	g_pb_started = 1;
	set_char_rules(g_pb.rules & NET_MUTATORS_ALL, "the recording's");
	g_ded_host = g_pb.dedicated != 0;
	players_set_dedicated(g_ded_host);
	players_set_respawn_ticks(g_pb.respawn);
	items_set_default_ticks(g_pb.items);
	g_time_limit = g_pb.limit_min;
	g_score_limit = g_pb.score;
	g_slot = g_pb.slot;
	g_nplayers = g_pb.load_players;
	g_match_seed = g_pb.mseed[0];
	g_match_local_seed = g_pb.mseed[1];
	g_seed = g_pb.seed[0];
	g_local_seed = g_pb.seed[1];
	g_cu_start_tick = g_pb.start_tick;
	g_cu_start_hash = g_pb.start_state;
	g_go_taken = 1;
	g_warm = g_pb.warm;
	g_delay = 0;
	g_catchup = 1;
	g_lobby_match = 0;
	log_msg("playback: the recording's settings in place: reloading level %u for it", g_pb.level);
	start_match();
}

/* catchup_begin: the recording as the session's history */
static void pb_fill(void)
{
	u32 n = g_pb.ticks < g_hist_cap ? g_pb.ticks : g_hist_cap;
	if (!hist_room(n)) { log_msg("playback: no memory for %u ticks", n); return; }
	memcpy(g_hist, g_pb.rows, n * HIST_TICK * 4);
	g_hist_n = g_hist_avail = n;
	for (u32 i = 0; i < g_pb.nh && i < g_hist_cap / HASH_EVERY + 1; i++) g_hist_hash[i] = g_pb.hash[i];
	g_hist_nplayers = g_pb.players;
}

/* catchup_frame, playback: at the end or where it came apart, once */
static void pb_end(const char *how)
{
	if (g_pb_said) return;
	g_pb_said = 1;
	{
		char cam[96];
		bug_camera_text(cam);
		log_msg("playback: %s at tick %u of %u: %u hashes compared, %u differed; %s", how, g_ticks, g_pb.ticks, g_checks, g_bad_checks, cam);
	}
	{   /* how long the ticks took (as fast as it can, frames drawn between included), and their parts */
		char ph[640];
		if (g_pb_t0) log_msg("playback: %u ticks in %u ms", g_ticks, GetTickCount() - g_pb_t0);
		rollback_phase_text(ph, sizeof ph);
		if (ph[0]) log_msg("playback: a tick's parts: %s", ph);
	}
	{
		char v[4];
		if (GetEnvironmentVariableA("ARKLITE_PLAYBACK_QUIT", v, sizeof v)) *(u8 *)0x630ffd = 1;   /* Oni's quit flag */
	}
}

static void stall_window_reset(void);

static void session_end(const char *why)
{
	if (g_state == S_IDLE) return;
	if (!g_quiet_end && (g_state == S_RUN || g_state == S_CATCHUP || (g_state == S_OVER && !g_over_lost))) send_bye();
	if (g_state == S_CATCHUP) {
		ONgSoundOn = g_cu_sound;
		log_msg("net: stopped catching up (%s) at tick %d of %d", why, g_ticks, g_hist_avail);
	}
	if (g_state == S_RUN || g_state == S_LOST || g_state == S_OVER) rec_write(why);   /* (match recordings, above) */
	g_joining = 0;
	players_set_limits(0, 0, 0);
	players_set_count(2);   /* a lobby: each PC plays alone (start_match sets the match's) */
	lockstep_net_record_end(why);
	if (g_rb_started) {
		rollback_net_end();
		rollback_impulses(1);
		ONgSoundOn = g_sound_on;
		u32 checks, checks_bad;
		rollback_check_stats(&checks, &checks_bad);
		log_msg("net: rollback: %d rollbacks re-ran %d ticks (deepest %d), %d couldn't go back far enough; %d checked by "
		        "running them twice, %d of those came out differently%s; %u one-shot sounds not played twice (a late input "
		        "moved them)", g_rollbacks, g_resim_ticks, g_rb_deepest, g_rb_failed, checks, checks_bad,
		        checks_bad ? " (see Arklite-rollbackcheck in logs)" : "", lockstep_sounds_moved());
		{
			char seen[300];
			seen_text(g_seen, seen, sizeof seen);
			log_msg("net: rollback: what it changed on screen this level: %s", seen[0] ? seen : "nothing");
		}
		g_rb_started = 0;
	}
	if (g_state == S_RUN || g_state == S_LOST || g_state == S_OVER) {
		char lost[800];
		log_msg("net: level %d ended (%s) after %d ticks (%d s); state hashes: %d compared, %d differed%s; %u damaged input "
		        "packet(s) dropped", g_level, why, g_ticks, g_ticks / 60, g_checks, g_bad_checks,
		        g_bad_checks ? ", see DESYNC above" : "", g_bad_input_packets);
		loss_text(lost, sizeof lost, 0);
		if (lost[0]) log_msg("net: input packets lost this level: %s", lost);
		if (g_dec_level)   /* ("A slow player pays") */
			log_msg("net: the host decided %u late inputs this level (%u of them came later and differed)", g_dec_level,
			        g_dec_level_diff);
		if (g_own_level_fixed)
			log_msg("net: the host decided %u of this PC's inputs otherwise this level (%u times put right from a checkpoint)",
			        g_own_level_fixed, g_own_level_deep);
		if (g_ck_kept || g_ck_missed)
			log_msg("net: checkpoints this level: %u kept, %u not (their tick out of the ring by the time it was final, or no room)",
			        g_ck_kept, g_ck_missed);
	}
	else if (g_state == S_WAIT)
		log_msg("net: level %d ended (%s) before the match started", g_level, why);
	stall_window_reset();   /* (the next level's first 30 s lines are its own) */
	lockstep_fpu_watch(0);
	g_state = S_IDLE;
}

/* A silent player in a match (2026-11-29, the user's rule): while they're silent every game stands (rollback runs at most
 * 10 ticks past their last input), so in a game of LOST_MANY_PLAYERS or more (the players in it: the gone and absent left
 * out, and a dedicated server's own watcher) the host drops them after LOST_MANY_MS, in a smaller one after LOST_MS as
 * before. Either way everyone is told who ("Waiting for <name>...", then "<name> stopped answering"). A silent host
 * still gets LOST_MS from its joiners: without it the game can't go on anyway, and it may come back. */
#define LOST_MANY_PLAYERS 5
#define LOST_MANY_MS      4000

static u32 players_playing(void)
{
	u32 n = bits(present_mask());
	return g_dedicated && g_mode == NET_HOST && n ? n - 1 : n;
}

static int silent_limit_ms(void) { return players_playing() >= LOST_MANY_PLAYERS ? LOST_MANY_MS : LOST_MS; }

/* host: a joiner of the match that's been silent for silent_limit_ms is gone (one still coming in: LOST_MS) */
static const char *kick_link(int l, u32 minutes, const char *reason, int voted);
static void host_check_silence(u32 now)
{
	int limit = silent_limit_ms();
	for (int l = NPL - 1; l >= 1; l--)
		if (g_link[l].used && (g_link[l].waiting || g_link[l].joining || spect_place(l)) && (int)(now - g_link[l].last_recv) > LOST_MS)
			lobby_leave(l);
	for (int l = 1; l < (int)g_nplayers; l++)
		if (g_link[l].used && !gone(l) && (int)(now - g_link[l].last_recv) > limit) {
			if (limit != LOST_MS) {
				u32 n = players_playing();
				log_msg("net: %s (player %d) silent for %d s in a game of %u player%s", mp_name(l), l + 1, limit / 1000, n, n == 1 ? "" : "s");
			}
			mark_gone(l, 0, "stopped answering", 1);
			report_net(REPORT_DROP, g_session, net_local_slot(), g_ticks, 0, 0, 0);
		}
	/* "Max latency allowed" */
	for (int l = 1; l < (int)g_nplayers && l < PLS && g_max_latency; l++) {
		Link *k = &g_link[l];
		char why[48];
		if (!late_player(l) || k->ping < 0 || (u32)k->ping <= g_max_latency) {
			k->over_at = 0;
			continue;
		}
		if (!k->over_at) {
			k->over_at = now | 1;
			continue;
		}
		if (now - k->over_at < MAX_LATENCY_MS) continue;
		k->over_at = 0;
		log_msg("net: %s (player %d): round trip %d ms, over the max latency (%u ms) for %d s", mp_name(l), l + 1, k->ping,
		        g_max_latency, MAX_LATENCY_MS / 1000);
		fmt(why, "ping over %u ms (the host's max latency)", g_max_latency);
		kick_link(l, 1, why, 0);
	}
	/* a PC so far behind that the host no longer has the inputs it needs (the host doesn't wait for it: "A slow player
	 * pays"; it stood still most of the ring's 8 s) can't come back in step: out, as one that stopped answering */
	for (int l = 1; l < (int)g_nplayers && l < PLS; l++) {
		if (!late_player(l)) continue;
		for (int q = 0; q < (int)g_nplayers; q++)
			if (q != l && have_of(q) > g_link[l].ack[q] + RING - 32) {
				log_msg("net: %s (player %d) has player %d's inputs up to tick %d, the host up to %d: too far behind", mp_name(l),
				        l + 1, q + 1, g_link[l].ack[q], have_of(q));
				mark_gone(l, 0, "fell too far behind", 1);
				/* (2026-12-05: a PC that crashed or froze goes this way before the silence limit, and the host sent
				 * nothing: if that player never starts Oni again, no report of the crash's session existed) */
				report_net(REPORT_DROP, g_session, net_local_slot(), g_ticks, 0, 0, 0);
				break;
			}
	}
}

/* ---- Input -------------------------------------------------------------------------------- */

static void fly_input(const u32 *r);

/* This frame's record, cleaned, waits for the next input made */
static void clean_record(u32 *r, const u32 *rec)
{
	memcpy(r, rec, 12 * 4);
	strip(r);
	if (ONgInvertLook) r[10] ^= 0x80000000u;   /* this PC's setting, applied before sending */
}

/* A catching-up frame takes no record (no input of its own yet): the free flight's keys and mouse come
 * from it all the same. They used to stay as the last running frame left them: 2026-11-28 (test build
 * 710bddc) a spectator sent back to catch up again flew sideways through the whole catch-up, off the
 * map, with the key it held when the game stopped. */
static void fly_record(const u32 *rec)
{
	u32 r[12];
	clean_record(r, rec);
	fly_input(r);
}

static void take_record(const u32 *rec)
{
	u32 r[12];
	float a, b;

	clean_record(r, rec);
	fly_input(r);   /* a watcher's free flight (only read while flying) */
	if (!g_has_pending) {
		memcpy(g_pending, r, sizeof r);
		g_has_pending = 1;
		return;
	}
	for (int i = 0; i < 7; i++) g_pending[i] |= r[i];   /* buttons: a tap isn't lost */
	if (r[7] || r[8]) { g_pending[7] = r[7]; g_pending[8] = r[8]; }
	memcpy(&a, &g_pending[9], 4); memcpy(&b, &r[9], 4); a += b; memcpy(&g_pending[9], &a, 4);
	memcpy(&a, &g_pending[10], 4); memcpy(&b, &r[10], 4); a += b; memcpy(&g_pending[10], &a, 4);
	for (int i = 11; i < 12; i++) g_pending[i] = r[i];
}

static int me_watching(void);   /* "Watching", below */

/* PLAYERS_BUSY_FLAG while this PC has the chat, F2, F1 or the pause menu open, or its Oni isn't in front (players.c "Busy") */
static u32 busy_word(void)
{
	return !g_dedicated && status_local() != STATUS_NONE ? PLAYERS_BUSY_FLAG : 0;
}

static void make_input(void)
{
	u32 decided[12], *in = g_in[g_slot][g_gen % RING];
	/* (the host decided this tick before this PC made it, "A slow player pays": its record stays; this PC's own goes on
	 * as the input its next ones repeat) */
	if (g_mode == NET_JOIN && g_own_dec[g_gen % RING] == g_gen + 1) in = decided;

	if (live_menu_open() || char_menu_open() || fx_menu_open() || music_menu_open() || g_dedicated) {
		memset(in, 0, 0x30);                 /* a menu is up (or a dedicated server's): our player stands */
		g_has_pending = 0;
	} else if (g_has_pending) {
		memcpy(in, g_pending, 0x30);
		g_has_pending = 0;
	} else {
		memcpy(in, g_last_local, 0x30);      /* the buttons stay held, no aim */
		in[7] = in[8] = in[9] = in[10] = 0;
	}
	/* a watcher's keys and mouse move only its own camera (free flight reads them in take_record,
	 * clicks come from the mouse itself): the others get none of them, so their guess of this
	 * record (the last one, buttons held, no mouse) is always right and a watcher never makes
	 * them roll back */
	if (me_watching()) memset(in, 0, 11 * 4);
	/* the F2 choice, a chat emote, whether this PC's player watches and whether it's busy (players.c) */
	in[11] = char_menu_record_word() | players_emote_take() | players_spectate_word() | busy_word();
	if (g_mode == NET_HOST) {             /* and who has a character (players.c, "Joining and leaving") */
		u32 present = 1;
		for (int p = 1; p < PLS; p++)   /* (players 1..8: the bits word 11 has; spectators never have a character) */
			if (g_on_from[p] <= g_gen && g_gen < g_off_from[p]) present |= 1u << p;
		in[11] |= PLAYERS_PRESENT_FLAG | (present >> 1) << PLAYERS_PRESENT_SHIFT;   /* (player 0 is always there) */
	}
	memcpy(g_last_local, in, 0x30);
	g_in_at[g_slot][g_gen % RING] = g_gen + 1;
	g_gen++;
}

/* ---- The game update ---------------------------------------------------------------------- */

static u32 run_update(u32 n, u32 *ticks_run)
{
	u8 *gs = ONgGameState;
	u8 invert = ONgInvertLook;
	u32 ran = 0, err;

	GS_SERVER_TIME(gs) = GS_TICK(gs) + n;
	GS_SYNC_BEHIND(gs) = 0;
	ONgInvertLook = 0;
	lockstep_jello_clear();   /* (the update before in this frame ended with the camera's marks: lockstep.c) */
	err = ONrGameState_Update(n, g_frames[0], &ran);
	ONgInvertLook = invert;
	if (ticks_run) *ticks_run = ran;
	g_last_tick = GS_TICK(gs);
	return err;
}

/* ---- The lobby ------------------------------------------------------------------------- */

/* F3, pressed while this Oni window has the focus (two Onis may share a PC) */
static int f3_pressed(void)
{
	u32 pid = 0;
	int down = (GetAsyncKeyState((int)ak_vk(AK_READY)) & 0x8000) != 0 && !dev_mode(), pressed;   /* (developer mode: F3 is cutscene2) */
	void *w = GetForegroundWindow();

	if (w) GetWindowThreadProcessId(w, &pid);
	if (pid != GetCurrentProcessId()) down = 0;
	pressed = down && !g_f3_down;
	g_f3_down = down;
	return pressed && !live_menu_open() && !chat_blocking();
}

/* ---- Limits for the next match ----
 * host: the score and time limits a vote (or the dedicated server's console) sets. A match's limits
 * are game state, and a PC that joins it late replays it from its start with the limits it last
 * heard (LOBBY), so they never change while a match is on or loading: they wait in g_next_* for
 * start_match, whose "go" carries them to every PC. In the lobby or a warm-up (no limits) they
 * take at once, so the F1 screens show them. */
static int limits_take(void)
{
	int changed = 0;
	if (g_next_time >= 0) changed |= g_time_limit != (u32)g_next_time, g_time_limit = (u32)g_next_time, g_next_time = -1;
	if (g_next_score_on) changed |= g_score_limit != g_next_score, g_score_limit = g_next_score, g_next_score_on = 0;
	if (changed) log_msg("net: limits now %u min, %d points", g_time_limit, g_score_limit);
	return changed;
}

static void limits_next(int minutes, int score, int have_minutes, int have_score)
{
	if (have_minutes) g_next_time = minutes;
	if (have_score) g_next_score = score, g_next_score_on = 1;
	if (g_match_pending || !(g_state == S_IDLE || g_state == S_LOBBY || (g_warm && g_state == S_RUN))) {
		log_msg("net: limits from the next match: %d min, %d points", g_next_time >= 0 ? g_next_time : (int)g_time_limit,
		        g_next_score_on ? g_next_score : g_score_limit);
		return;
	}
	if (limits_take() && g_mode == NET_HOST && g_state != S_IDLE) send_lobby_all(0);   /* the joiners' screens say them */
}

/* The limits the next match will have: the waiting ones, else the current */
static int next_time_limit(void) { return g_next_time >= 0 ? g_next_time : (int)g_time_limit; }
static int next_score_limit(void) { return g_next_score_on ? g_next_score : g_score_limit; }

/* Reload the level for the match: every PC does it, the host when its countdown ends, the
 * joiners when "go" arrives. The next frame begins a synced session (S_WAIT, then the START
 * handshake). The level loads with as many players as the match has (players_set_count), and
 * loading draws from the game RNG (a character's idle timer +0x1e4 comes from it at creation,
 * 0x4dc130), and the lobby ran each PC's RNG its own way, so every PC loads with the seeds the
 * host put in "go". */
static void start_match(void)
{
	u32 level = g_level;

	if (g_mode == NET_HOST) {
		g_nplayers = lobby_players();
		g_slot = 0;
		lockstep_get_seeds(&g_match_seed, &g_match_local_seed);
		g_match_seed ^= GetTickCount() * 0x9e3779b1u;   /* the spawn points too: new each match */
		g_go_session = g_go_session ? g_go_session + 1 : (GetTickCount() | 1);
		limits_take();   /* (a vote's, before "go" carries them) */
		rules_take();    /* (the Admin page's mutators, the same way) */
		for (int i = 0; i < 3; i++) send_lobby_all(1);   /* and again for each HELLO that still says lobby */
	}
	log_msg("net: the %s starts: reloading level %d for %d player%s, this PC's is player %d (RNG %08x/%08x)",
	        g_warm ? "warm-up" : "match", level, g_nplayers, g_nplayers == 1 ? "" : "s", g_slot + 1, g_match_seed, g_match_local_seed);
	if (g_dedicated && g_mode == NET_HOST)   /* ("1 players" on the server's console, 2026-12-06 f97bbe1) */
		server_print(g_warm ? "Warm-up (%d player%s)." : "The match starts (%d player%s).", g_nplayers - 1, g_nplayers == 2 ? "" : "s");
	g_match_pending = 1;
	g_quiet_end = 1;
	session_end(g_warm ? "warm-up starting" : "match starting");
	g_quiet_end = 0;
	players_set_count(g_nplayers);
	g_load_step = !g_warm ? "Starting the match" : g_mode == NET_JOIN ? "Joining the warm-up" : "Starting the warm-up";
	reload_level(level, 1);
}

/* host: everyone reloads into a warm-up (warm) or the match. The gone players go, the waiting
 * come in, and players are numbered 1.. again */
/* A session the host can play alone, so the players who come join it as it goes on: with
 * rollback (joining needs its history) on a map with spawn points for them */
static int solo_session(void) { return ROLLING && players_spawn_points() >= 2; }

static void host_go(int warm)
{
	for (int l = NPL - 1; l >= 1; l--)
		if (g_link[l].used && gone(l) && !g_link[l].rejoin) remove_link(l);
	for (int l = 1; l < NPL; l++) g_link[l].waiting = g_link[l].rejoin = g_link[l].joining = g_link[l].no_catchup = 0;
	compact_links();
	/* the spectators don't reload with the players (no one waits for them): "go" sends them back to
	 * their lobby, and they catch up once the new session runs (host_hello) */
	for (int l = PLS; l < NPL; l++) g_link[l].waiting = g_link[l].used != 0;
	g_gone = g_left = g_absent = 0;
	if (!joiners() && !(warm && solo_session())) {
		back_to_lobby("no player left");
		return;
	}
	g_warm = warm;
	start_match();
}

/* A joiner the running session doesn't have wants in */
/* host: when a warm-up last reloaded to let a PC at each IP address in (by address, not by link:
 * one that leaves and comes back is a new link). See RELOAD_EVERY_MS. */
#define RELOAD_IPS 8
static struct { u32 addr, at; } g_reload_ip[RELOAD_IPS];

static u32 *reload_ip_at(u32 addr, int make)
{
	int oldest = 0;
	for (int i = 0; i < RELOAD_IPS; i++) {
		if (g_reload_ip[i].at && g_reload_ip[i].addr == addr) return &g_reload_ip[i].at;
		if (g_reload_ip[i].at < g_reload_ip[oldest].at) oldest = i;
	}
	if (!make) return 0;
	g_reload_ip[oldest].addr = addr;
	return &g_reload_ip[oldest].at;
}

static int newcomers(void)
{
	u32 now = GetTickCount();
	for (int l = 1; l < PLS; l++) {   /* (a spectator catches up instead: no reload for it) */
		Link *k = &g_link[l];
		u32 *at;
		if (!k->used || !(k->waiting || k->rejoin)) continue;
		if ((at = reload_ip_at(ip_of(&k->addr), 0)) && now - *at < RELOAD_EVERY_MS) {
			if (!k->reload_held++)
				log_msg("net: %s (player %d) wants in again %d s after the last reload for its address: it waits for the next one",
				        mp_name(l), l + 1, (now - *at) / 1000);
			continue;
		}
		return 1;
	}
	return 0;
}

/* The lobby's and the warm-up's frame: F3, HELLO or LOBBY, and on the host what starts next.
 * 1: the level is being reloaded */
static int g_ready_ask;   /* chat.c's /ready (1) or /unready (2), for the next ready_frame */
static int g_ded_played;  /* host, dedicated: someone played in (or came to) this warm-up since it last started empty */

/* Enough players to ready up (NET_READY_MIN_PLAYERS; user, 2026-12-04): with fewer, F3 and /ready do
 * nothing, the HUD says "The match will begin when more players join." instead of the F3 line, and a
 * player who was ready is unready again. 1 enough, 0 not, -1 not known: a joiner that hasn't heard the
 * host's count since this level began (it starts at 1: g_lobby_players) neither readies nor unreadies. */
static int ready_allowed(void)
{
	if (g_mode == NET_HOST) return ready_players() >= NET_READY_MIN_PLAYERS;
	if (!g_host_heard) return -1;
	return g_lobby_players >= NET_READY_MIN_PLAYERS;
}

/* /ready, /unready: what F3 does, typed (F3 is a developer key in Oni's developer mode, which only a
 * test build allows in network games; user, 2026-11-16). 0: asked, else why not. */
const char *net_ready_command(int on)
{
	if (g_mode == NET_OFF || g_state == S_IDLE) return "Only in a network game.";
	if (g_state == S_RUN && !g_warm) return "The match is on: readying is for the lobby and the warm-up.";
	if (g_state != S_LOBBY && g_state != S_RUN) return "Not now: the game is starting.";
	if (players_spectate_wanted() && g_state != S_LOBBY) return "Spectators don't ready up (/join plays).";
	if (on && ready_allowed() != 1) return "The match will begin when more players join.";
	if ((on != 0) == (g_ready != 0)) return on ? "You're ready already." : "You're not ready.";
	g_ready_ask = on ? 1 : 2;
	return 0;
}

static int ready_frame(u32 now)
{
	int f3 = f3_pressed();

	if (g_ready_ask) {   /* /ready, /unready */
		if ((g_ready_ask == 1) != (g_ready != 0)) f3 = 1;
		g_ready_ask = 0;
	}

	/* a spectator doesn't play: no F3, and /spectate takes a "ready" back (in a session: the lobby
	 * before one has no ready-up that counts, and mp_hud.c shows the F3 line there as ever) */
	if (players_spectate_wanted() && g_state != S_LOBBY) {
		f3 = 0;
		if (g_ready) {
			g_ready = 0;
			log_msg("net: not ready (spectating)");
			if (g_mode == NET_JOIN) send_hello();
			else send_lobby_all(0);
		}
	}
	/* too few players: no F3, and a "ready" taken back (ready_allowed) */
	{
		int allowed = ready_allowed();
		if (allowed != 1) f3 = 0;
		if (!allowed && g_ready) {
			g_ready = 0;
			log_msg("net: not ready (fewer than %d players)", NET_READY_MIN_PLAYERS);
			if (g_mode == NET_JOIN) send_hello();
			else send_lobby_all(0);
		}
	}
	if (f3) {
		g_ready = !g_ready;
		log_msg("net: %s", g_ready ? "ready" : "not ready");
		if (g_mode == NET_JOIN) send_hello();
		else send_lobby_all(0);
		if (g_ready && !g_dedicated) ready_said(0);
	}
	if (g_mode == NET_JOIN) {
		char a[32], t[CHAT_MAX];
		if (now - g_last_hello >= HELLO_MS) send_hello();
		/* the host never answered: maybe it's behind a NAT that only opens with /punch */
		int reaching = helper_reach_state(g_sock, g_link[0].addr.addr, g_link[0].addr.port, now);
		reaching = reaching == REACH_DIRECT || reaching == REACH_GUESS || reaching == REACH_RELAY;   /* (still trying: no hint yet) */
		if (g_state == S_LOBBY && !g_host_heard && !g_key && !g_problem && !reaching &&
		    now - g_opened_at >= (g_helper_knows > 0 ? HINT_HELPED_MS : HINT_AFTER_MS) && stun_text(g_sock, a) &&
		    !str_ieq_n(a, g_hint_addr, sizeof g_hint_addr)) {
			str_cpy(g_hint_addr, sizeof g_hint_addr, a);
			str_cpy(t, sizeof t, "The host doesn't answer. If it's outside your network, it can let you in with /punch and your /ip");
			chat_server(t);
		}
		if (g_state == S_LOBBY && g_host_heard && (int)(now - g_link[0].last_recv) > LOST_MS) {
			log_msg("net: nothing from the host for %d s", LOST_MS / 1000);
			if (g_ded_host) chat_server("The server stopped answering.");
			else server_line(mp_name(0), "left the game");
			g_host_heard = 0;
		}
		return 0;
	}
	if (g_state == S_LOBBY)
		for (int l = NPL - 1; l >= 1; l--)
			if (g_link[l].used && (int)(now - g_link[l].last_recv) > LOST_MS) lobby_leave(l);
	/* a dedicated server's warm-up its last player left starts again at once, empty: the next player
	 * then catches up from its start, not through all the time it ran with nobody in it (2026-11-21,
	 * v0.6.0: a joiner caught up 176830 ticks, 194 s behind the loading popup, of a warm-up that ran
	 * 49 minutes, 45 of them empty; its inputs fill up after ~97 minutes, and joins then wait for a
	 * reload). Once each time it empties, not while it stays empty */
	if (g_dedicated && g_state == S_RUN && g_warm) {
		int in = 0;
		for (int l = 1; l < PLS; l++)
			if (g_link[l].used && (!gone(l) || g_link[l].joining || g_link[l].waiting || g_link[l].rejoin)) in = 1;
		if (in) {
			g_ded_played = 1;
		} else if (g_ded_played) {
			g_ded_played = 0;
			log_msg("net: everyone left the warm-up (tick %d): it starts again, so the next player catches up from its start", g_ticks);
			server_print("Everyone left: the warm-up starts again.");
			host_go(1);
			return 1;
		}
	}
	u32 players = ready_players(), ready = lobby_ready();
	int enough = g_state != S_LOBBY && players >= NET_READY_MIN_PLAYERS && ready * 100 >= players * 51;
	if (enough && !g_countdown_end) {
		g_countdown_end = now + COUNTDOWN_MS;
		if (!g_countdown_end) g_countdown_end = 1;
		log_msg("net: %d of %d players ready: the match starts in %d s", ready, players, COUNTDOWN_MS / 1000);
		send_lobby_all(0);
	} else if (!enough && g_countdown_end) {
		g_countdown_end = 0;
		log_msg("net: countdown stopped (%d of %d players ready)", ready, players);
		send_lobby_all(0);
	}
	if (g_countdown_end && (int)(now - g_countdown_end) >= 0) {
		host_go(0);
		return 1;
	}
	if (g_change_until && (g_state != S_LOBBY || lobby_players() >= g_change_players || (int)(now - g_change_until) >= 0)) {
		if (g_state == S_LOBBY)
			log_msg("net: %d of the %d player%s %s back after the map change", lobby_players(), g_change_players,
			        g_change_players == 1 ? "" : "s", lobby_players() == 1 ? "is" : "are");
		g_change_until = 0;
	}
	if ((g_state == S_LOBBY ? (solo_session() ? lobby_players() >= 1 : players >= 2) : newcomers()) && !g_countdown_end &&
	    now - g_last_join >= WARM_WAIT_MS && !g_change_until) {
		log_msg("net: %d player%s: the warm-up %s%s", players, players == 1 ? "" : "s",
		        g_state == S_LOBBY ? "starts" : "starts again for the new player",
		        g_state == S_LOBBY && solo_session() ? " (players who come join it as it goes on)" : "");
		if (g_state != S_LOBBY)
			for (int l = 1; l < PLS; l++)
				if (g_link[l].used && (g_link[l].waiting || g_link[l].rejoin)) {
					*reload_ip_at(ip_of(&g_link[l].addr), 1) = now ? now : 1;
					g_link[l].reload_held = 0;
				}
		host_go(1);
		return 1;
	}
	for (int l = 1; l < NPL; l++)
		if (g_link[l].used && now - g_link[l].last_lobby >= HELLO_MS) send_lobby(l, 0);
	return 0;
}

static u32 lobby_frame(u32 count, void *actions, u32 *ticks_run, u32 now)
{
	u8 *gs = ONgGameState;
	u32 err, n, wanted;

	if (!g_playback && (count & 0xffff) && actions) fly_record((const u32 *)actions);   /* (no key held over from a game) */

	if (g_playback && !g_pb_started) {   /* the recording's settings, and the reload for it */
		pb_start();
		if (ticks_run) *ticks_run = 0;
		return 0;
	}
	if (ready_frame(now) || g_state != S_LOBBY) {   /* or "go" came in receive(): the level is being reloaded */
		if (ticks_run) *ticks_run = 0;
		return 0;
	}

	/* alone: this PC's player plays, the others stand (a joiner's is player 2 here) */
	if (g_mode == NET_HOST) {
		players_net_frame(0, 0);
		if ((count & 0xffff) && actions) ((u32 *)actions)[11] |= players_emote_take() | busy_word();   /* Konoko's first record */
		err = ONrGameState_Update(count, actions, ticks_run);
	} else {
		wanted = GS_SERVER_TIME(gs) - GS_TICK(gs);
		n = wanted > 6 ? 6 : wanted;
		memset(g_frames, 0, sizeof g_frames);
		for (u32 k = 0; k < n; k++) {
			u32 *f = g_frames[1][k];
			if (k == 0 && (count & 0xffff) && actions) {
				memcpy(f, actions, 0x30);
				strip(f);
				memcpy(g_last_local, f, 0x30);
			} else {
				memcpy(f, g_last_local, 0x30);   /* the buttons stay held, no aim */
				f[7] = f[8] = f[9] = f[10] = 0;
			}
			if (live_menu_open() || char_menu_open() || fx_menu_open() || music_menu_open()) memset(f, 0, 0x30);
			f[11] = char_menu_record_word() | (k == 0 ? players_emote_take() : 0) | busy_word();
		}
		GS_SYNC_BEHIND(gs) = 0;
		players_net_frame(g_frames, n);
		err = ONrGameState_Update(0, actions, ticks_run);   /* Konoko: no record */
	}
	g_last_tick = GS_TICK(gs);
	return err;
}

/* What mp_hud.c shows */
void net_hud(NetHud *h)
{
	u32 now = GetTickCount();

	memset(h, 0, sizeof *h);
	for (int p = 0; p < NPL; p++) h->ping_ms[p] = -1;
	h->state = g_mode == NET_OFF ? NETHUD_OFF : g_state == S_LOBBY ? NETHUD_LOBBY :
	           g_state == S_WAIT || g_state == S_CATCHUP ? NETHUD_STARTING :
	           g_state == S_RUN || g_state == S_LOST || g_state == S_OVER ? NETHUD_MATCH : NETHUD_OFF;
	if (g_mode == NET_JOIN && (g_state == S_CATCHUP || (g_state == S_RUN && g_joining == 2 && !spect_place(g_slot)))) {
		h->joining = g_state == S_CATCHUP ? 1 : 2;
		h->joining_pct = joining_pct();
	}
	h->local_player = g_mode == NET_JOIN ? g_slot : 0;
	h->local_char = local_char();
	h->joiner = g_mode == NET_JOIN;
	h->ready = g_ready;
	h->warmup = g_warm && (g_state == S_WAIT || g_state == S_RUN || g_state == S_CATCHUP);
	h->match_on = g_state == S_LOBBY && g_lobby_match;
	h->countdown_ms = -1;
	if (g_mode == NET_OFF) return;
	h->present = present_mask() | (1u << h->local_player);
	if (g_ded_host) h->present &= ~1u;   /* the dedicated server's own player isn't one */
	/* the host never answered: this PC's address for its /punch (see "Hole punching") */
	if (g_mode == NET_JOIN && g_state == S_LOBBY && !g_host_heard && !g_problem && now - g_opened_at >= HINT_AFTER_MS)
		stun_text(g_sock, h->punch_me);
	if (g_mode == NET_HOST) {
		h->connected = 1;
		h->players_known = 1;
		h->players = ready_players();
		h->ready_count = lobby_ready();
		if (g_countdown_end) h->countdown_ms = (int)(g_countdown_end - now) > 0 ? (int)(g_countdown_end - now) : 0;
		for (int l = 1; l < NPL; l++)
			if (g_link[l].used) h->ping_ms[l] = g_link[l].ping;
	} else {
		h->connected = g_host_heard || g_state != S_LOBBY;
		h->players_known = g_host_heard;
		h->players = g_lobby_players;
		h->ready_count = g_lobby_ready;
		if (g_lobby_countdown != 0xffffffffu) {
			int left = (int)g_lobby_countdown - (int)(now - g_lobby_rx);
			h->countdown_ms = left > 0 ? left : 0;
		}
		for (int p = 1; p < NPL; p++) h->ping_ms[p] = g_peer_ping[p];
		h->ping_ms[0] = g_link[0].ping;   /* the host's row: this PC's own round trip to it */
		h->ping_ms[g_slot] = -1;
	}
	h->needed = (h->players * 51 + 99) / 100;
	if (h->needed < 2) h->needed = 2;
	if (g_problem && !g_problem_hidden && g_problem_at && (int)(now - g_problem_at) < PROBLEM_MS) h->problem = g_problem;
	if (h->problem == NETBAD_SLOT) str_cpy(h->slot_note, sizeof h->slot_note, g_slot_note);
	h->desynced = (g_state == S_RUN || g_state == S_LOST) && g_oos_now;   /* (a resync clears it: "Resync") */
	if (g_mode == NET_JOIN && (g_state == S_RUN || g_state == S_LOST)) h->oos = g_oos_heard;
	if (g_state != S_LOBBY) {
		h->gone = g_gone;
		h->left = g_left;
	}
	if (g_mode == NET_HOST) {
		for (int l = PLS; l < NPL; l++) h->spectators |= g_link[l].used ? 1u << l : 0;
	} else {
		h->spectators = g_spect_names | (spect_place(g_slot) ? 1u << g_slot : 0);
	}
	if (g_state == S_RUN) {
		for (int l = 0; l < NPL; l++) {
			int quiet = (int)(now - g_link[l].last_recv);
			if (live(l) && (g_mode == NET_JOIN || (l < (int)g_nplayers && !g_link[l].joining)) && quiet > 1500 &&
			    quiet > h->silent_ms) {
				h->silent_ms = quiet;
				h->silent_who = l;
			}
		}
	}
	if (g_state == S_LOST) h->lost = g_lost_left ? 2 : 1;
	/* signed: g_fight_at is set | 1, so in the very millisecond it was set it reads 1 ms ahead (2026-11-26) */
	if (g_fight_at && g_state == S_RUN && (!g_warm || g_rewound_secs) && (int)(now - g_fight_at) < FIGHT_MS) {
		int since = (int)(now - g_fight_at);
		h->fight_ms = FIGHT_MS - (since > 0 ? since : 0);
		h->rewound_secs = (int)g_rewound_secs;
	} else {
		g_fight_at = 0;
		g_rewound_secs = 0;
	}
	h->time_limit = g_time_limit;
	h->score_limit = g_score_limit;
	if (g_state != S_RUN && g_state != S_OVER)
		for (int p = 0; p < NPL; p++) h->ping_ms[p] = -1;
	if (g_state == S_OVER) {
		h->over = 1;
		h->over_ready = g_end_ready;
		if (g_mode == NET_HOST) {
			h->over_players = end_players();
			h->over_ready_count = end_ready_count();
			h->over_left_ms = now - g_over_at < END_MS ? (int)(END_MS - (now - g_over_at)) : 0;
		} else {
			h->over_players = g_end_players;
			h->over_ready_count = g_end_ready_count;
			h->over_left_ms = (int)g_end_left_ms - (int)(now - g_end_rx);
			if (h->over_left_ms < 0) h->over_left_ms = 0;
		}
		/* every PC's own (g_over_at: when it saw the match end) */
		h->over_guard_ms = now - g_over_at < END_GUARD_MS ? (int)(END_GUARD_MS - (now - g_over_at)) : 0;
	}
}

/* ---- Rollback ------------------------------------------------------------------------------ */

static int same_input(const u32 *a, const u32 *b)
{
	for (int i = 0; i < 12; i++)
		if (a[i] != b[i] && (!g_aim_delay || (i != 9 && i != 10))) return 0;   /* (aim: aim_wrong) */
	return 1;
}

/* The inputs of ticks g_ticks.. g_ticks+n-1 into the frame records: ours, and each other
 * player's real one or, past what's here of it, a guess: its last real input with its buttons
 * held and no stick or mouse movement (as make_input repeats ours). The input each other player's
 * tick runs with goes to g_pred. */
static void rb_fill_frames(u32 n)
{
	static u32 guess[NPL][12];
	for (int p = 0; p < (int)g_nplayers; p++) {
		if (!remote(p)) continue;
		if (g_have[p]) memcpy(guess[p], g_in[p][(g_have[p] - 1) % RING], sizeof guess[p]);
		else memset(guess[p], 0, sizeof guess[p]);
		guess[p][7] = guess[p][8] = guess[p][9] = guess[p][10] = 0;
		guess[p][11] &= ~PLAYERS_EMOTE_MASK;   /* an emote is one tick's */
	}
	memset(g_frames, 0, sizeof g_frames);
	for (u32 k = 0; k < n; k++) {
		u32 t = g_ticks + k, slot = t % RING;
		for (int p = 0; p < (int)g_nplayers; p++) {
			/* (a resync's re-run goes further back than the ring holds: the session's history) */
			const u32 *in = g_hist_ok && t < g_hist_n && p < PLS ? g_hist + t * HIST_TICK + p * 12 :
			                !remote(p) || t < g_have[p] ? g_in[p][slot] : guess[p];
			if (remote(p)) memcpy(g_pred[p][slot], in, 0x30);
			memcpy(g_frames[p][k], in, 0x30);
		}
	}
}

/* Oni's update runs at most 6 ticks (0x4fb08f cmp edi, 6; 0x4fb096 mov ebx, 6), so a rollback's re-run of
 * 7-12 ticks took two updates, each protecting and opening Oni's memory again (0.5 ms on Windows, 1.2 ms
 * under Wine). While one re-runs the cap is NET_UPDATE_MAX; the frame's own updates keep Oni's 6. */
#define ONcUpdateCapCmp   0x4fb08f
#define ONcUpdateCapMov   0x4fb096
static u32 g_update_cap_ok = 2, g_update_max = 6;   /* 2: not checked yet */

static void update_cap(u32 n)
{
	static const u8 cmp6[3] = { 0x83, 0xff, 0x06 }, mov6[5] = { 0xbb, 0x06, 0x00, 0x00, 0x00 };
	if (g_update_cap_ok == 2) {
		g_update_cap_ok = code_matches(ONcUpdateCapCmp, cmp6, 3) && code_matches(ONcUpdateCapMov, mov6, 5);
		if (!g_update_cap_ok) log_msg("net: Oni's update cap (0x%x) isn't as expected: a rollback re-runs 6 ticks an update", ONcUpdateCapCmp);
	}
	if (!g_update_cap_ok || n == g_update_max) return;
	u8 cmp[3] = { 0x83, 0xff, (u8)n }, mov[5] = { 0xbb, (u8)n, 0, 0, 0 };
	patch_write(ONcUpdateCapCmp, cmp, 3);
	patch_write(ONcUpdateCapMov, mov, 5);
	g_update_max = n;
}

static int g_rerun;   /* 1: a rollback's re-run is running, 2: a rollback check's (heap_check.c's journal says which) */
int net_rerun(void) { return g_rerun; }

/* Run the ticks again from g_ticks (just put back) up to to, silently */
static void ck_frame(void);
static void rb_resimulate(u32 to)
{
	int was = g_rerun;
	if (!was) g_rerun = 1;
	rollback_impulses(0);   /* one-shot sounds play only if the first run didn't play them; ambients start again */
	if (to - g_ticks > 6) update_cap(NET_UPDATE_MAX);   /* all of it in one update: one protection, one camera and particle step */
	while (g_ticks < to) {
		u32 n = to - g_ticks, before = g_ticks;
		if (n > g_update_max) n = g_update_max;
		rb_fill_frames(n);
		players_net_frame(g_frames, n);
		run_update(n, 0);
		if (g_ticks == before) break;   /* the update ran nothing: don't spin */
		if (g_ck_rerun) ck_frame();   /* (own_deep's: the ticks just run are in the ring) */
	}
	update_cap(6);
	rollback_impulses(1);
	g_rerun = was;
}

/* rollback.c's check of a rollback: the same ticks put back and run once more with the same
 * inputs, the two runs compared (anything that differs is state a rollback leaves behind) */
#define RB_CHECK_FIRST 40   /* every rollback of a match's first 40 */
#define RB_CHECK_EVERY 16   /* then one in 16, */
#define RB_CHECK_MS    1000 /* at most one a second: a check runs the rollback's ticks once more, a frame's spike, and with
                             * 4 players' rollbacks in most frames one in 16 was two such frames a second */
static u32 g_rb_check_at;

static void rb_check(u32 t, u32 to, int player)
{
	char what[120];
	if (g_ticks != to || !rollback_check_begin()) return;
	if (!rollback_restore_tick(t)) return;
	aim_rewound(t);
	g_ticks = t;
	g_rerun = 2;
	rb_resimulate(to);
	g_rerun = 0;
	if (g_ticks != to) return;   /* the update ran fewer ticks: nothing to compare */
	fmt(what, "rollback %d, player %d's input at tick %d guessed wrong, ticks %d-%d run again", g_rollbacks,
	    player + 1, t, t, to - 1);
	rollback_check_end(what);
}

/* Time sync: how many ticks this PC runs ahead of the others in real time (a joiner: of the
 * host; the host: of the joiner furthest ahead), 0 when not known */
static int ahead(void)
{
	int best = 0x7fffffff, any = 0;
	for (int l = 0; l < NPL; l++) {
		Link *k = &g_link[l];
		if (!live(l) || !k->adv_known || (g_mode == NET_HOST && (l >= (int)g_nplayers || gone(l) || k->joining))) continue;
		int a = ((int)g_ticks - (int)sync_have(l) - k->adv) / 2;
		if (a < best) best = a;
		any = 1;
	}
	return any ? best : 0;
}

static const char *others(void) { return g_mode == NET_HOST ? "joiners" : "others"; }

/* The 30 s log line's ping part: each link's average and worst */
/* Each other player's ping, "<name> 92 ms" ("<name> -" not known), one entry each (the Lag-o-meter packs them into
 * lines that fit the screen: 8 players' long names don't fit one); returns how many */
int net_ping_entries(char out[][NET_PING_ENTRY], int max)
{
	int n = 0;
	for (int q = 0; q < (int)g_nplayers && q < NPL && n < max; q++) {
		int ms;
		if (q == g_slot || !remote(q) || gone(q)) continue;   /* (a gone place has no PC: its last ping is old) */
		ms = g_mode == NET_HOST ? (g_link[q].used ? g_link[q].ping : -1) : q == 0 ? g_link[0].ping : g_peer_ping[q];
		if (ms < 0) fmt(out[n++], "%s -", mp_name(q));
		else fmt(out[n++], "%s %d ms", mp_name(q), ms);
	}
	return n;
}

void net_ping_text(char *out, u32 size)
{
	char e[NPL][NET_PING_ENTRY];
	int n = net_ping_entries(e, NPL);
	out[0] = 0;
	for (int i = 0; i < n; i++) {
		u32 l = str_len(out);
		if (l + (l ? 3 : 0) + str_len(e[i]) + 1 > size) break;
		if (l) str_cpy(out + l, size - l, "   "), l += 3;
		str_cpy(out + l, size - l, e[i]);
	}
	if (!out[0]) str_cpy(out, size, "no other players");
}

static void ping_log(char *out, u32 size)
{
	out[0] = 0;
	for (int l = 0; l < NPL; l++) {
		Link *k = &g_link[l];
		char one[64];
		if (!live(l)) continue;
		fmt(one, "%splayer %d %d ms (max %d)", out[0] ? ", " : "", g_mode == NET_HOST ? l + 1 : 1,
		    k->ping_n ? (int)(k->ping_sum / k->ping_n) : -1, k->ping_max);
		if (str_len(out) + str_len(one) < size) fmt(out + str_len(out), "%s", one);
		k->ping_sum = k->ping_n = k->ping_max = 0;
	}
}

static u32 g_lag_depth;   /* this frame's rollback depth, for the lag-o-meter */

/* ---- Aim held back while unarmed ---------------------------------------------------------- *
 * 82-83% of the rollbacks of real matches (2026-11-15) came from another player's mouse: the guess
 * of a late input has no aim, so every tick someone turns is a wrong guess; 95% of those ticks were
 * turns with no gun in hand (looking around, melee, running). With g_aim_delay = D, a player
 * without a gun in hand turns by the mouse of D ticks before: each tick applies the aim words
 * (9, 10: the tick's mouse movement) of every record not applied yet, up to its own record with a
 * gun in hand, up to D ticks back without; none is lost (a gun drawn applies the waiting ones at
 * once). Each record notes the tick that applied its aim and the aim it used (g_aim_used), so a
 * late input whose aim no tick used yet costs no rollback, and one that a tick used with a guess
 * rolls back to that tick, not to its own. Every PC applies the same rule to the same inputs, the
 * catch-up road and playback too. */
static u32 g_aim_upto[NPL] TICK_STATE;       /* each slot's first record whose aim no tick applied yet */
static struct { u32 rec, at, aim[2]; } g_aim_used[NPL][RING];   /* rec: the record it's about (the ring wraps); at: the tick that applied it + 1, 0 none */
static u32 g_aim_given[NPL][RING][2];        /* the aim words each tick's record had when it ran */
static u32 g_aim_saved;                      /* late aim that differed from the guess and no tick had used: no rollback */
static u32 g_aim_noted[NPL][RING];           /* record + 1, once counted in g_aim_saved */

static void aim_reset(void)
{
	memset(g_aim_upto, 0, sizeof g_aim_upto);
	memset(g_aim_used, 0, sizeof g_aim_used);
	memset(g_aim_given, 0, sizeof g_aim_given);
	memset(g_aim_noted, 0, sizeof g_aim_noted);
}

/* Record k's aim as known now: the session's history (every input verified, the catch-up's too), else
 * the input if it's here, else what its tick was given (a guess) */
static void aim_of(int s, u32 k, u32 *a)
{
	const u32 *r = g_hist && s < PLS && k < g_hist_n ? g_hist + k * HIST_TICK + s * 12 + 9 :
	               k < have_of(s) ? &g_in[s][k % RING][9] : g_aim_given[s][k % RING];
	a[0] = r[0];
	a[1] = r[1];
}

/* In the tick (players.c for slots 1-5, lockstep.c for Konoko's): rec is slot s's record for the
 * tick running (g_ticks), chr its character; its aim words become the aim this tick applies */
void net_aim_tick(int s, const u8 *chr, u32 *rec)
{
	u32 t = g_ticks, to, k;
	float lr = 0.0f, ud = 0.0f;
	if (!g_aim_delay || s < 0 || s >= NPL || (g_state != S_RUN && g_state != S_CATCHUP && g_state != S_LOST)) return;
	g_aim_given[s][t % RING][0] = rec[9];
	g_aim_given[s][t % RING][1] = rec[10];
	to = (chr && *(const u32 *)(chr + 0x194)) ? t + 1 : t + 1 > g_aim_delay ? t + 1 - g_aim_delay : 0;
	if (g_aim_upto[s] + RING / 2 < to) g_aim_upto[s] = to - RING / 2;   /* (never more than the ring holds) */
	for (k = g_aim_upto[s]; k < to; k++) {
		u32 a[2];
		float x, y;
		aim_of(s, k, a);
		memcpy(&x, &a[0], 4);
		memcpy(&y, &a[1], 4);
		lr += x;
		ud += y;
		g_aim_used[s][k % RING].rec = k;
		g_aim_used[s][k % RING].at = t + 1;
		g_aim_used[s][k % RING].aim[0] = a[0];
		g_aim_used[s][k % RING].aim[1] = a[1];
	}
	if (to > g_aim_upto[s]) g_aim_upto[s] = to;
	memcpy(&rec[9], &lr, 4);
	memcpy(&rec[10], &ud, 4);
}

/* After a rewind to tick from: the aim the ticks from there on applied isn't applied any more */
static void aim_rewound(u32 from)
{
	if (!g_aim_delay) return;
	for (int s = 0; s < NPL; s++)
		for (u32 k = 0; k < RING; k++)
			if (g_aim_used[s][k].at > from) g_aim_used[s][k].at = 0;
}

/* The first tick whose run used player p's aim wrongly, among records lo..hi-1 (0xffffffff: none) */
static u32 aim_wrong(int p, u32 lo, u32 hi)
{
	u32 first = 0xffffffffu;
	for (u32 k = lo; k < hi; k++) {
		const u32 *in = &g_in[p][k % RING][9];
		if (in[0] == g_aim_given[p][k % RING][0] && in[1] == g_aim_given[p][k % RING][1]) continue;
		if (!g_aim_used[p][k % RING].at || g_aim_used[p][k % RING].rec != k) {   /* no tick used it yet: nothing to undo */
			if (g_aim_noted[p][k % RING] != k + 1) g_aim_noted[p][k % RING] = k + 1, g_aim_saved++;
			continue;
		}
		if (g_aim_used[p][k % RING].aim[0] == in[0] && g_aim_used[p][k % RING].aim[1] == in[1]) continue;
		if (g_aim_used[p][k % RING].at - 1 < first) first = g_aim_used[p][k % RING].at - 1;
	}
	return first;
}

/* Frame times in network play, the drag players see (camera turns made it show, 2026-11-15): each
 * rolling frame's distance from the last, in 1 ms steps, with whether that frame held a rollback and
 * how long the rollback took; one line every 30 s. A gap over a second (a menu, a load) isn't a frame. */
#define FR_STEPS 101
static u32 g_fr_last, g_fr_hist[FR_STEPS], g_fr_n, g_fr_max_us, g_fr_sum_ms, g_fr_rb_ms;
static u32 g_fr_slow[3], g_fr_slow_rb[3], g_fr_slow_rb_us[3];   /* over 20, 33, 50 ms: all, with a rollback, its time */
static u32 g_fr_rb_us;   /* the rollback in the frame running now (0: none) */

static void frame_note(u32 dt_us)
{
	static const u32 limit[3] = { 20000, 33000, 50000 };
	if (dt_us > 1000000) return;
	g_fr_n++;
	g_fr_hist[dt_us / 1000 < FR_STEPS - 1 ? dt_us / 1000 : FR_STEPS - 1]++;
	if (dt_us > g_fr_max_us) g_fr_max_us = dt_us;
	g_fr_sum_ms += dt_us / 1000;
	g_fr_rb_ms += g_fr_rb_us / 1000;
	for (int k = 0; k < 3; k++)
		if (dt_us > limit[k]) {
			g_fr_slow[k]++;
			if (g_fr_rb_us) g_fr_slow_rb[k]++, g_fr_slow_rb_us[k] += g_fr_rb_us;
		}
}

/* The 30 s line: median and 99th percentile, the slowest, the slow frames and the rollbacks in them */
static void frame_log(void)
{
	u32 med = 0, p99 = 0, seen = 0;
	if (!g_fr_n) return;
	for (u32 i = 0; i < FR_STEPS; i++) {
		seen += g_fr_hist[i];
		if (!med && seen * 2 >= g_fr_n) med = i ? i : 1;
		if (!p99 && seen * 100 >= g_fr_n * 99) p99 = i ? i : 1;
	}
	log_msg("net: frames in the last %d s: %u, median %u ms, 99%% under %u ms, slowest %u ms; over 20 ms %u (%u with a rollback, "
	        "%u us each), over 33 ms %u (%u, %u us), over 50 ms %u (%u, %u us); rollbacks took %u%% of the time",
	        STALL_LOG_MS / 1000, g_fr_n, med, p99, g_fr_max_us / 1000, g_fr_slow[0], g_fr_slow_rb[0],
	        g_fr_slow_rb[0] ? g_fr_slow_rb_us[0] / g_fr_slow_rb[0] : 0, g_fr_slow[1], g_fr_slow_rb[1],
	        g_fr_slow_rb[1] ? g_fr_slow_rb_us[1] / g_fr_slow_rb[1] : 0, g_fr_slow[2], g_fr_slow_rb[2],
	        g_fr_slow_rb[2] ? g_fr_slow_rb_us[2] / g_fr_slow_rb[2] : 0, g_fr_sum_ms ? g_fr_rb_ms * 100 / g_fr_sum_ms : 0);
	memset(g_fr_hist, 0, sizeof g_fr_hist);
	memset(g_fr_slow, 0, sizeof g_fr_slow);
	memset(g_fr_slow_rb, 0, sizeof g_fr_slow_rb);
	memset(g_fr_slow_rb_us, 0, sizeof g_fr_slow_rb_us);
	g_fr_n = g_fr_max_us = g_fr_sum_ms = g_fr_rb_ms = 0;
}

/* A level's end (session_end) starts the 30 s lines over. What the window held since its last lines belongs to
 * the level that ended (its end lines give the totals); it came out as the next level's first "last 30 s",
 * before that level's "rollback on" even (2026-12-06, f97bbe1: "player 3: ... 62 rollbacks", "a tick's parts:
 * ... over 328 ticks", "frames in the last 30 s: 373" from the match that had just ended). Each link's packet
 * counts start over with the level (session_begin). */
static void stall_window_reset(void)
{
	char ph[640];
	rollback_phase_text(ph, sizeof ph);   /* (its sums start over) */
	memset(g_fr_hist, 0, sizeof g_fr_hist);
	memset(g_fr_slow, 0, sizeof g_fr_slow);
	memset(g_fr_slow_rb, 0, sizeof g_fr_slow_rb);
	memset(g_fr_slow_rb_us, 0, sizeof g_fr_slow_rb_us);
	g_fr_n = g_fr_max_us = g_fr_sum_ms = g_fr_rb_ms = 0;
	memset(g_wait_by, 0, sizeof g_wait_by);
	memset(g_rb_by, 0, sizeof g_rb_by);
	g_rb_restore_us_sum = g_rb_rerun_us_sum = g_rb_rerun_ticks = 0;
	g_rb_us_sum = g_rb_us_max = g_rb_restore_us_max = g_rb_timed = 0;
	g_stall_frames = g_stall_ticks = 0;
	g_aim_saved = 0;
	memset(g_seen_30, 0, sizeof g_seen_30);
	g_last_stall_log = GetTickCount();
}
static int g_lag_waited;  /* this frame waited for inputs */

/* ---- Resync -------------------------------------------------------------------------------- *
 * /callvote resync (2026-11-22): instead of a restart, every PC goes back to the newest checkpoint
 * whose state hash every PC in the game had alike and runs the ticks since again, so the match goes
 * on with its score. A snapshot never leaves its PC, so nothing but the tick crosses the network:
 * each PC restores its own copy (rollback.c "Checkpoints"), and which PC went wrong doesn't matter.
 *   - Checkpoints: every CKPT_EVERY-th tick once it's final (every player's real input ran, so no
 *     rollback goes before it), ROLLBACK_CHECKPOINTS of them: 12 s back.
 *   - The host keeps, for each checkpoint tick, the links whose hash there matched its own and those
 *     whose didn't (g_ckh, from compare_hash). A checkpoint is good when every PC in the game matched.
 *   - The vote passes: the host makes the resync at its next frame and its PktInput says it to
 *     everyone (rs_gen, rs_tick, rs_secs); each joiner makes it when the packet comes. The re-run
 *     takes the inputs from the session's history (further back than the input ring) and plays no
 *     one-shot sound older than RS_LOUD_TICKS (heard once already). "FIGHT!" again, and under it
 *     "Rewound N seconds..." (user's wording).
 *   - rs_gen counts the resyncs: a hash is compared only with one of the same count, so hashes of
 *     the timeline taken back never meet the new one's.
 *   - Each resync after another goes back further (g_rs_floor: before the last one's checkpoint),
 *     as a desync that comes back started earlier than its hash showed; 30 s in sync past a resync
 *     lift that. Nothing is automatic: with no checkpoint left the vote is refused and says so, and
 *     the players call /callvote restart themselves (user, 2026-11-22).
 * What it can't mend: state outside the snapshots (the level's files) and a PC whose own maths
 * differ (another CPU's x87 results): the desync comes back, and after the last checkpoint so does
 * the refusal. */

/* ck_frame's checkpoints this level (g_ck_kept, g_ck_missed) */
static int ck_count(int kept)
{
	if (kept) g_ck_kept++;
	else g_ck_missed++;
	return kept;
}

/* every PC, after rolling_frame's rollback: checkpoints of the ticks that became final. None while
 * any PC is out of sync: a vote takes up to 33 s, the checkpoints reach 12 s back, and new ones
 * would push out the last ones in sync (those after the desync can't be any resync's anyway). Nor
 * in place of one before g_rs_floor: that's the next resync's, if the desync comes back.
 * Final: every other player's real input ran (g_verified) and, on a joiner, its own inputs too
 * (own_final: the host may still decide them otherwise, "A slow player pays"). Until 2026-12-06 a
 * joiner's checkpoints waited only for the others': the laptop (nobody at it: busy, a watch
 * animation) kept tick 2's start while the host still had to decide its inputs of ticks 0-1; the
 * host's word came, a rollback put the game right, the checkpoint stayed as it was, and the next
 * restore from it (the host deciding tick 3 otherwise) brought the busy animation back: DESYNC at
 * tick 60, 3 runs of 3 (PowerPlant lab, laptop joining; the runs with Oni.exe restored tick 0's). */
static void ck_frame(void)
{
	u32 c = (g_ck_last / CKPT_EVERY + 1) * CKPT_EVERY, fin = g_verified < own_final() ? g_verified : own_final();
	int frozen = g_oos_now || g_oos_said || (g_mode == NET_JOIN && g_oos_heard);
	/* and some near the level's start: the host may decide a joiner's first inputs otherwise ("A slow player pays"), and
	 * a PC put right goes back to a checkpoint (own_deep). Tick 0's start, final with no input before it (2026-12-04 lab,
	 * TWO3: tick 0 decided otherwise, the earliest checkpoint tick 1: "no checkpoint reaches back there"), then the
	 * newest final tick still in the ring */
	if (g_mode == NET_JOIN && !g_ck_zero && g_ticks >= 1) {
		g_ck_zero = 1;
		if (!frozen) ck_count(rollback_checkpoint_take(0, g_rs_floor));   /* (0 if out of the ring already: a hitch at the start) */
	}
	if (g_mode == NET_JOIN && !g_ck_last && fin >= 1 && g_ticks >= 2) {
		u32 e = fin < g_ticks - 1 ? fin : g_ticks - 1;
		if (!frozen && rollback_checkpoint_take(e, g_rs_floor)) {
			g_ck_last = e;
			g_ck_kept++;
		} else if (g_ticks > RB_AHEAD + 2) {   /* (none in the ring: as the others, at the next) */
			g_ck_last = 1;
			g_ck_missed += !frozen;
		}
		return;
	}
	while (c <= fin && c < g_ticks) {   /* (c < g_ticks: tick c began, its snapshot was taken) */
		if (!frozen) ck_count(rollback_checkpoint_take(c, g_rs_floor));   /* (0 if out of the ring already: a hitch over 12 ticks) */
		g_ck_last = c;
		c += CKPT_EVERY;
	}
}

/* host: the PCs a resync must have in sync, a bit per link */
static u32 rs_needed(void)
{
	u32 need = 0;
	for (int l = 1; l < NPL && l < 32; l++)
		if (live(l)) need |= 1u << l;
	return need;
}

/* host: the newest good checkpoint before g_rs_floor, 0: none */
static u32 rs_target(void)
{
	u32 need = rs_needed(), best = 0;
	for (u32 i = 0; i < CKH_N; i++) {
		u32 t = g_ckh[i].tick;
		if (!t || t <= best || g_ckh[i].bad || (g_ckh[i].ok & need) != need || t >= g_ticks) continue;
		if (g_rs_floor && t >= g_rs_floor) continue;
		if (!rollback_checkpoint_has(t)) continue;
		best = t;
	}
	return best;
}

/* host: why /callvote resync can't be, 0: it can (the user's wording, 2026-11-22) */
static const char *rs_refusal(void)
{
	static char t[CHAT_MAX];
	if (g_mode != NET_HOST || g_state != S_RUN) return "Not now: no match or warm-up is on.";
	if (!g_oos_now || g_rs_want) return "Not out of sync.";   /* (g_rs_want: the resync is on its way, next frame) */
	if (rs_target()) return 0;
	fmt(t, "%s checkpoints available.%s You must /callvote restart.", g_rs_floor ? "No more" : "No",
	    report_net_sent(REPORT_DESYNC, g_session) ? " Bug report sent." : "");
	return t;
}

/* host: the passed vote's resync, made at the next frame (rs_rewind) */
static void rs_start(void)
{
	u32 t = rs_target();
	g_rs_tick = t;
	g_rs_secs = (g_ticks - t + 30) / 60;
	if (!g_rs_secs) g_rs_secs = 1;
	g_rs_floor = t;
	g_rs_clear_at = g_ticks + RS_CLEAR_TICKS;
	g_rs_want = 1;
	g_rs_want_gen = g_rs_gen + 1;
	g_rs_want_tick = t;
	g_rs_want_secs = g_rs_secs;
	log_msg("net: the vote resyncs the %s: every PC back to checkpoint tick %d (%d s), the session at tick %d",
	        g_warm ? "warm-up" : "match", t, g_rs_secs, g_ticks);
	if (g_dedicated) server_print("Resync: back %u seconds (voted).", g_rs_secs);
}

/* every PC: the state hashes after a resync to tick t: the re-run's own count, the others' again */
static void rs_hashes_reset(u32 t)
{
	for (u32 s = 0; s < HASH_SLOTS; s++) {
		if (g_mine[s].tick > t) g_mine[s].tick = 0;
		if (g_published[s] > t) g_published[s] = 0;
	}
	for (int l = 0; l < NPL; l++) {
		memset(g_link[l].checked, 0, sizeof g_link[l].checked);
		for (u32 s = 0; s < HASH_SLOTS; s++)
			if (g_link[l].theirs[s].gen != g_rs_gen) g_link[l].theirs[s].tick = 0;
	}
	if (g_last_hash_tick > t) g_last_hash_tick = g_last_hash = 0;
	for (u32 i = 0; i < CKH_N; i++)
		if (g_ckh[i].tick > t) g_ckh[i].tick = 0;
	g_oos_now = 0;
	g_oos_said = g_oos_heard = 0;
	g_ck_last = t;
}

/* every PC: the resync g_rs_want asks for: back to its checkpoint, the ticks up to now again */
static void rs_rewind(u32 now)
{
	u32 t = g_rs_want_tick, to = g_ticks, c0 = counter(), restore_us;
	g_rs_want = 0;
	g_rs_gen = g_rs_want_gen;   /* (this PC's hashes are of the new timeline from here, made or not) */
	if (!t || t >= to) {
		log_msg("net: resync %d to tick %d: this PC is at tick %d, nothing to take back", g_rs_gen, t, to);
		rs_hashes_reset(to);
		return;
	}
	if (!(g_hist_ok && t <= g_hist_n) && to - t + 8 > RING) {
		log_msg("net: resync %d to tick %d: this PC hasn't the inputs since (history %s, %d ticks): it stays as it is",
		        g_rs_gen, t, g_hist_ok ? "kept" : "lost", g_hist_n);
		rs_hashes_reset(to);
		return;
	}
	if (!rollback_checkpoint_restore(t)) {
		log_msg("net: resync %d to tick %d: this PC has no checkpoint there: it stays as it is", g_rs_gen, t);
		rs_hashes_reset(to);
		return;
	}
	restore_us = us(counter() - c0);
	rollback_gap_hold(1);
	aim_rewound(t);
	g_ticks = t;
	rs_hashes_reset(t);
	if (to > t + RS_LOUD_TICKS) {
		lockstep_sounds_quiet(1);
		rb_resimulate(to - RS_LOUD_TICKS);
		lockstep_sounds_quiet(0);
	}
	rb_resimulate(to);
	rollback_gap_hold(0);
	log_msg("net: resync %d: back to checkpoint tick %d from tick %d (%d s), %d ticks run again; %u ms (restore %u ms)%s",
	        g_rs_gen, t, to, g_rs_want_secs, g_ticks - t, us(counter() - c0) / 1000, restore_us / 1000,
	        g_ticks == to ? "" : ", fewer ticks ran than asked");
	g_rewound_secs = g_rs_want_secs ? g_rs_want_secs : (to - t + 30) / 60;
	g_fight_at = now | 1;
}

/* joiner, "A slow player pays": the host decided an input of this PC's own player otherwise, past the ring's reach: back
 * to the newest checkpoint before it and every tick since again (as a resync's re-run: the one-shot sounds of all but
 * the last second silent), the checkpoints the re-run passes taken again */
static void own_deep(u32 now)
{
	u32 t = g_own_bad, to = g_ticks, c = rollback_checkpoint_newest(t), c0 = counter(), took;
	g_own_deep_at = now;
	g_own_bad = NO_TICK;
	/* (the re-run reads every player's input of ticks c.. from the ring, this PC's made up to g_gen: past RING they're
	 * gone. 2026-12-04 lab, 900 ms with jitter: a re-run of 512 ticks read inputs written over, a desync) */
	if (c != NO_TICK && c < to && g_gen - c > RING - 16 && !(g_hist_ok && g_hist_n >= to)) c = NO_TICK;
	if (c == NO_TICK || c >= to || !rollback_checkpoint_restore(c)) {
		if (!g_own_lost++)
			log_msg("net: the host decided this PC's input of tick %d otherwise and no checkpoint reaches back there (now %d): "
			        "this game will come apart", t, to);
		return;
	}
	rollback_gap_hold(1);
	aim_rewound(c);
	g_ticks = c;
	g_ck_last = c;   /* (the later ones were dropped with the timeline: taken again on the way) */
	g_ck_rerun = 1;
	if (to > c + RS_LOUD_TICKS) {
		lockstep_sounds_quiet(1);
		rb_resimulate(to - RS_LOUD_TICKS);
		lockstep_sounds_quiet(0);
	}
	rb_resimulate(to);
	g_ck_rerun = 0;
	rollback_gap_hold(0);
	took = us(counter() - c0);
	g_own_deep++;
	g_own_level_deep++;
	g_own_deep_ticks += g_ticks - c;
	if (took > g_own_deep_us) g_own_deep_us = took;
	g_lag_depth = to - c;
	if (g_own_level_deep <= 8)
		log_msg("net: the host decided this PC's input of tick %d otherwise (it came late): back to checkpoint tick %d from "
		        "tick %d, %d ticks run again in %u ms%s", t, c, to, g_ticks - c, took / 1000, g_ticks == to ? "" : ", fewer ran than asked");
}

/* ---- What a rollback changed on screen ------------------------------------------------------ *
 * A rollback runs ticks again with the inputs that came late: what the players saw in the first run
 * can change. Each rollback compares every player at its last tick before and after (2026-11-28, user:
 * moments that pass too fast to /bug): a death that came late or was taken back, shots that came out
 * at once or were taken back (the gun in hand's rounds), a jam that came late or was taken back
 * (Jamming Guns), a jump past SEEN_JUMP_UNITS units. A line for each rollback that changed one (SEEN_LINES_MAX
 * a level), their counts every 30 s and at the level's end. */
static void seen_take(Seen *s)
{
	for (int p = 0; p < PLS; p++) {
		u8 *c = p < (int)g_nplayers ? players_char(p) : 0;
		int drops, reloads;
		memset(&s[p], 0, sizeof s[p]);
		if (!c) continue;
		s[p].c = c;
		s[p].health = *(int *)(c + 0x38);
		memcpy(s[p].pos, c + 0x148, 12);
		s[p].w = CHR_WEAPON(c);
		s[p].ammo = s[p].w ? *(u16 *)(s[p].w + 0x56) : 0;
		s[p].jammed = mutators_jammed(c, &drops, &reloads);
	}
}

static void seen_count(int kind, char *line, u32 size, const char *what)
{
	g_seen[kind]++;
	g_seen_30[kind]++;
	if (str_len(line) + str_len(what) + 3 < size) fmt(line + str_len(line), "%s%s", line[0] ? "; " : "", what);
}

static void seen_compare(const Seen *a, const Seen *b, u32 from, u32 to, int bad_player)
{
	char line[600] = "", one[120], who[40];
	int me = net_local_slot();
	for (int p = 0; p < PLS; p++) {
		if (!a[p].c || a[p].c != b[p].c) continue;
		if (p == me) str_cpy(who, sizeof who, "this PC's player");
		else fmt(who, "player %d", p + 1);
		if ((a[p].health > 0) != (b[p].health > 0)) {
			fmt(one, "%s's death %s", who, b[p].health > 0 ? "taken back" : "came late");
			seen_count(b[p].health > 0 ? SEEN_DEATH_BACK : SEEN_DEATH_LATE, line, sizeof line, one);
		}
		if (a[p].w && a[p].w == b[p].w && a[p].ammo != b[p].ammo) {
			int d = a[p].ammo - b[p].ammo;   /* >0: the re-run fired more */
			if (d > 0 && d <= SEEN_SHOTS_MAX) {
				fmt(one, "%s's shots: %d at once (rounds %d -> %d)", who, d, a[p].ammo, b[p].ammo);
				seen_count(SEEN_SHOTS_LATE, line, sizeof line, one);
			} else if (d < 0 && -d <= SEEN_SHOTS_MAX) {
				fmt(one, "%s's shots: %d taken back (rounds %d -> %d)", who, -d, a[p].ammo, b[p].ammo);
				seen_count(SEEN_SHOTS_BACK, line, sizeof line, one);
			}
		}
		if (a[p].w && a[p].w == b[p].w && a[p].jammed != b[p].jammed) {
			fmt(one, "%s's jam %s", who, b[p].jammed ? "came late" : "taken back");
			seen_count(b[p].jammed ? SEEN_JAM_LATE : SEEN_JAM_BACK, line, sizeof line, one);
		}
		{
			float dx = a[p].pos[0] - b[p].pos[0], dy = a[p].pos[1] - b[p].pos[1], dz = a[p].pos[2] - b[p].pos[2];
			float d2 = dx * dx + dy * dy + dz * dz;
			if (d2 > SEEN_JUMP_UNITS * SEEN_JUMP_UNITS) {
				fmt(one, "%s jumped %d units", who, (int)(fsqrt(d2) + 0.5f));
				seen_count(SEEN_JUMP, line, sizeof line, one);
			}
		}
	}
	if (line[0] && g_seen_lines++ < SEEN_LINES_MAX)
		log_msg("net: a rollback changed on screen (ticks %d-%d run again, player %d's input): %s", from, to - 1,
		        bad_player + 1, line);
}

static u32 rolling_frame(u32 count, void *actions, u32 *ticks_run, u32 wanted, u32 now)
{
	/* the inputs that came in: were the guesses right? From the first wrong one on, again */
	u32 bad = 0xffffffffu;
	int bad_player = 0, bad_kind = 3;
	{   /* the frame that just ended (frame_note), then this one's */
		u32 c = counter();
		if (g_fr_last) frame_note(us(c - g_fr_last));
		g_fr_last = c;
		g_fr_rb_us = 0;
	}
	if (g_rs_want) rs_rewind(now);   /* a resync ("Resync") */
	/* This frame's own input first, sent before the rollback below (2026-11-23, roadmap step 1 C part 2): its
	 * restore and re-run took 1-5 ms (more on slow PCs) between the inputs coming in and this PC's going out, and the
	 * host sent each joiner two packets a frame (the inputs it passed on at once after receive(), then its own after
	 * the rollback): now one, with both. Nothing here depends on the rollback: the clock, the inputs that came, and
	 * g_ticks, which the re-run brings back to where it was; make_input reads only this PC's menus and bookkeeping. */
	/* this frame's ticks: as many as the clock asks, one fewer now and then while ahead of the
	 * others (time sync), and never further past the last real input of any player than the
	 * snapshots reach */
	u32 n = wanted, avail = remote_min();
	/* A spectator behind the host (a stall of its PC or its connection: no one waits for it, and the clock
	 * gives each frame only its own ticks) runs through the inputs it has, up to 6 ticks a frame, until it's
	 * back in step. Only one past what the host still sends (its RING, less what's on the way) catches up
	 * again from the session's history, quietly (no one waits for it anyway). It used to stay as far behind
	 * as each stall left it, and half the ring (256 ticks, 4 s) sent it back: 2026-11-28 (test build
	 * 710bddc), a spectator whose round trip to the host rose to 4.7 s now and then replayed the match
	 * from its start every 15 s or so (9 s each, two level loads) and gave up. */
	if (g_mode == NET_JOIN && spect_place(g_slot) && g_link[0].adv_known) {
		static int behind;   /* (logged once a time it falls behind) */
		if (g_link[0].adv > SPECT_BEHIND_MAX) {
			log_msg("net: this spectator is %d ticks behind the host: catching up again", g_link[0].adv);
			behind = 0;
			g_quiet_end = 1;
			back_to_lobby("a spectator far behind: catching up again");
			g_quiet_end = 0;
			if (ticks_run) *ticks_run = 0;
			return 0;
		}
		if (g_link[0].adv > SPECT_BEHIND && g_ticks + 1 < avail) {
			if (!behind) log_msg("net: this spectator is %d ticks behind the host: running through them", g_link[0].adv);
			behind = 1;
			n = avail - g_ticks;   /* (6 at most, below) */
		} else if (behind && g_link[0].adv <= SPECT_BEHIND / 2) {
			log_msg("net: this spectator is back in step with the host (tick %d)", g_ticks);
			behind = 0;
		}
	}
	if (g_joining == 2 && g_ticks + 2 < avail) n = avail - g_ticks;   /* just caught up: through the inputs that came */
	if (n > 6) n = 6;
	if (n && ahead() >= 2 && (int)(g_ticks - g_sync_skip_at) >= SYNC_EVERY) {
		n--;
		g_sync_skip_at = g_ticks;
		g_sync_skipped++;
	} else if (g_mode == NET_JOIN && !spect_place(g_slot) && n && n < 6 && ahead() <= -3 && (int)(g_ticks - g_sync_extra_at) >= 2) {
		/* behind the host (a hitch here: the host no longer waits for this PC, "A slow player pays", and a frame runs 6 ticks
		 * at most): a tick more, every other tick, until back in step. Only in frames that run a tick anyway: never the old
		 * catch-up's extra tick in every frame, which ran the game ~3x as fast at high frame rates */
		n++;
		g_sync_extra_at = g_ticks;
		g_sync_extra++;
	}
	if (g_mode == NET_HOST) {   /* the deadline: no joiner's late input holds the host ("A slow player pays") */
		late_decide(n);
		avail = remote_min();
	}
	if (g_ticks + n > avail + RB_AHEAD) {
		u32 can = avail + RB_AHEAD > g_ticks ? avail + RB_AHEAD - g_ticks : 0;
		g_lag_waited = 1;
		g_stall_frames++;
		g_stall_ticks += n - can;
		n = can;
		for (int p = 0; p < (int)g_nplayers; p++)   /* whose input held it (remote_min's) */
			if (remote(p) && g_have[p] == avail) {
				g_wait_by[p]++;
				break;
			}
	}
	if ((count & 0xffff) && actions) take_record((const u32 *)actions);
	own_delay_frame(now);
	hl_frame(now);   /* ("The host's own connection") */
	while (g_gen < g_ticks + n + g_own_delay) make_input();   /* ("A slow player pays") */
	if (g_mode == NET_HOST) joining_frame();
	hist_append();   /* every PC: the host's history for joiners, everyone's recording */
	send_inputs_due(now);
	for (int p = 0; p < (int)g_nplayers; p++) {
		if (!remote(p)) continue;
		u32 upto = g_have[p] < g_ticks ? g_have[p] : g_ticks;
		for (u32 t = g_verified; t < upto && t < bad; t++)
			if (!same_input(g_pred[p][t % RING], g_in[p][t % RING])) {
				const u32 *a = g_pred[p][t % RING], *b = g_in[p][t % RING];
				bad = t;
				bad_player = p;
				bad_kind = a[0] != b[0] || a[1] != b[1] ? 0 : a[7] != b[7] || a[8] != b[8] || a[9] != b[9] || a[10] != b[10] ? 1 :
				           a[11] != b[11] ? 3 : 2;
				break;
			}
		if (g_aim_delay) {   /* aim: back to the tick that used it wrongly, if any did */
			u32 w = aim_wrong(p, g_verified, upto);
			if (w < bad) {
				bad = w;
				bad_player = p;
				bad_kind = 1;
			}
		}
	}
	/* the host decided this PC's own inputs otherwise ("A slow player pays"): from the ring as for a wrong guess, else from
	 * a checkpoint (own_deep, which runs every input it has: the guesses' rollback with it), at most every OWN_DEEP_MS */
	if (g_mode == NET_JOIN && g_own_bad != NO_TICK) {
		if (g_own_bad >= g_ticks) {
			g_own_bad = NO_TICK;   /* (not run yet: nothing to put right) */
		} else if (rollback_tick_kept(g_own_bad)) {
			if (g_own_bad < bad) {
				bad = g_own_bad;
				bad_player = g_slot;
				bad_kind = 0;
			}
			g_own_bad = NO_TICK;
			g_own_rb++;
		} else if (now - g_own_deep_at >= OWN_DEEP_MS) {
			own_deep(now);
			bad = 0xffffffffu;
		}
	}
	if (bad != 0xffffffffu) {
		u32 t = bad, to = g_ticks, t0 = counter();
		Seen seen_a[PLS], seen_b[PLS];   /* ("What a rollback changed on screen") */
		seen_take(seen_a);
		if (rollback_restore_tick(t)) {
			/* a checkpoint after t holds the timeline this rollback takes back: never to be restored (ck_frame keeps final
			 * ticks only, so there should be none; 2026-12-06 there was, see ck_frame) */
			static u32 dropped_logs;
			u32 dropped = rollback_checkpoints_drop_after(t);
			if (dropped && dropped_logs++ < 8)
				log_msg("net: the rollback to tick %d went back before %u checkpoint(s): dropped (the timeline taken back)", t, dropped);
			rollback_gap_hold(1);   /* the re-run's protection stays on for this frame's own ticks */
			u32 t1 = us(counter() - t0);
			aim_rewound(t);
			g_ticks = t;
			rb_resimulate(to);
			t0 = us(counter() - t0);
			seen_take(seen_b);
			seen_compare(seen_a, seen_b, t, to, bad_player);
			g_fr_rb_us = t0;
			g_rb_us_sum += t0;
			g_rb_timed++;
			g_rb_restore_us_sum += t1;
			g_rb_rerun_us_sum += t0 - t1;
			g_rb_rerun_ticks += to - t;
			if (bad_player >= 0 && bad_player < NPL) g_rb_by[bad_player][bad_kind]++;
			if (t0 > g_rb_us_max) g_rb_us_max = t0;
			if (t1 > g_rb_restore_us_max) g_rb_restore_us_max = t1;
			g_rollbacks++;
			g_resim_ticks += to - t;
			g_lag_depth = to - t;
			if (to - t > g_rb_deepest) g_rb_deepest = to - t;
			if (g_rollbacks <= RB_CHECK_FIRST || (g_rollbacks % RB_CHECK_EVERY == 0 && now - g_rb_check_at >= RB_CHECK_MS)) {
				u32 c0 = counter();
				g_rb_check_at = now;
				rb_check(t, to, bad_player);
				g_fr_rb_us += us(counter() - c0);   /* (the check's run is the frame's too) */
			}
			rollback_gap_hold(0);   /* (the frame's own update opens it at its end) */
		} else if (!g_rb_failed++) {
			log_msg("net: rollback: tick %d isn't kept any more (now %d): this game will come apart", t, g_ticks);
		}
	}
	{
		u32 m = remote_min();
		g_verified = m < g_ticks ? m : g_ticks;
	}
	/* this PC's own inputs: final up to the host's word, less one still to be put right */
	if (g_mode == NET_JOIN) g_own_conf = g_own_bad < g_own_conf_in ? g_own_bad : g_own_conf_in;
	publish_verified();
	ck_frame();

	if (now - g_last_stall_log >= STALL_LOG_MS) {
		char pings[200], lost[800];
		ping_log(pings, sizeof pings);
		loss_text(lost, sizeof lost, 1);
		if (lost[0]) log_msg("net: input packets lost in the last %d s: %s", STALL_LOG_MS / 1000, lost);
		if (g_stall_frames)
			log_msg("net: in the last %d s, %d frames waited for the %s' inputs (%d ticks in all)",
			        STALL_LOG_MS / 1000, g_stall_frames, others(), g_stall_ticks);
		if (g_own_delay) log_msg("net: this PC's inputs are made %d ticks ahead (%d ms; \"A slow player pays\")", g_own_delay, g_own_delay * 1000 / 60);
		{   /* ("A slow player pays": the host's deadline) */
			char line[300] = "";
			for (int p = 1; p < (int)g_nplayers && p < PLS; p++) {
				char one[80];
				if (!g_dec_n[p]) continue;
				fmt(one, "%splayer %d: %u (%u came later and differed)", line[0] ? "; " : "", p + 1, g_dec_n[p], g_dec_diff[p]);
				if (str_len(line) + str_len(one) < sizeof line) str_cpy(line + str_len(line), sizeof line - str_len(line), one);
			}
			if (line[0]) log_msg("net: in the last %d s the host decided late inputs: %s", STALL_LOG_MS / 1000, line);
			memset(g_dec_n, 0, sizeof g_dec_n);
			memset(g_dec_diff, 0, sizeof g_dec_diff);
			if (g_own_fixed || g_own_lost)
				log_msg("net: in the last %d s the host decided %u of this PC's inputs otherwise (they came late): %u put right "
				        "from the ring, %u from a checkpoint (%u ticks run again, the longest %u ms)%s", STALL_LOG_MS / 1000,
				        g_own_fixed, g_own_rb, g_own_deep, g_own_deep_ticks, g_own_deep_us / 1000,
				        g_own_lost ? "; some couldn't be" : "");
			g_own_fixed = g_own_rb = g_own_deep = g_own_deep_ticks = g_own_deep_us = 0;
		}
		{   /* ("What a rollback changed on screen") */
			char seen[300];
			seen_text(g_seen_30, seen, sizeof seen);
			if (seen[0]) log_msg("net: in the last %d s, rollbacks changed on screen: %s", STALL_LOG_MS / 1000, seen);
			memset(g_seen_30, 0, sizeof g_seen_30);
		}
		if (g_rb_started)
			log_msg("net: rollback so far: %d rollbacks, %d ticks run again (deepest %d), %d pages kept per tick, "
			        "%d ambient sounds stopped; time sync left out %d ticks, added %d, now %d ahead of the %s; ping %s; "
			        "a rollback took %d.%d ms on average, at most %d.%d ms (putting back at most %d.%d ms)",
			        g_rollbacks, g_resim_ticks, g_rb_deepest, rollback_known_pages(), rollback_ambients_stopped(),
			        g_sync_skipped, g_sync_extra, ahead(), others(), pings[0] ? pings : "-",
			        g_rb_timed ? g_rb_us_sum / g_rb_timed / 1000 : 0, g_rb_timed ? g_rb_us_sum / g_rb_timed / 100 % 10 : 0,
			        g_rb_us_max / 1000, g_rb_us_max / 100 % 10, g_rb_restore_us_max / 1000, g_rb_restore_us_max / 100 % 10);
		{   /* by player: waits, rollbacks (buttons/aim/analog/word 11), and a rollback's two parts */
			char line[400] = "";
			for (int p = 0; p < (int)g_nplayers && p < NPL; p++) {
				char one[96];
				u32 r = g_rb_by[p][0] + g_rb_by[p][1] + g_rb_by[p][2] + g_rb_by[p][3];
				if (!remote(p) || (!g_wait_by[p] && !r)) continue;
				fmt(one, "%splayer %d: waited %u frames, %u rollbacks (%u buttons, %u aim, %u analog, %u word 11)",
				    line[0] ? "; " : "", p + 1, g_wait_by[p], r, g_rb_by[p][0], g_rb_by[p][1], g_rb_by[p][2], g_rb_by[p][3]);
				if (str_len(line) + str_len(one) < sizeof line) str_cpy(line + str_len(line), sizeof line - str_len(line), one);
			}
			if (line[0] || g_rb_timed)
				log_msg("net: in the last %d s by player: %s; a rollback put back %u us and ran %u ticks again at %u us a tick, on average",
				        STALL_LOG_MS / 1000, line[0] ? line : "-", g_rb_timed ? g_rb_restore_us_sum / g_rb_timed : 0,
				        g_rb_timed ? g_rb_rerun_ticks / g_rb_timed : 0, g_rb_rerun_ticks ? g_rb_rerun_us_sum / g_rb_rerun_ticks : 0);
			if (g_aim_delay) log_msg("net: in the last %d s: %u late aims cost no rollback (held back %u ticks while unarmed)",
			                         STALL_LOG_MS / 1000, g_aim_saved, g_aim_delay);
			g_aim_saved = 0;
			{   /* every tick's parts (rollback.c), first runs and re-runs alike */
				char ph[640];
				rollback_phase_text(ph, sizeof ph);
				if (ph[0]) log_msg("net: a tick's parts: %s", ph);
			}
			frame_log();
			memset(g_wait_by, 0, sizeof g_wait_by);
			memset(g_rb_by, 0, sizeof g_rb_by);
			g_rb_restore_us_sum = g_rb_rerun_us_sum = g_rb_rerun_ticks = 0;
		}
		g_rb_us_sum = g_rb_us_max = g_rb_restore_us_max = g_rb_timed = 0;
		g_stall_frames = g_stall_ticks = 0;
		g_last_stall_log = now;
	}
	if (n) {
		g_last_status = now;
	} else if (now - g_last_status >= 1000) {
		char line[160] = "";
		for (int p = 0; p < (int)g_nplayers; p++) {
			char one[40];
			if (!remote(p)) continue;
			fmt(one, "%splayer %d's up to %d", line[0] ? ", " : "", p + 1, g_have[p]);
			if (str_len(line) + str_len(one) < sizeof line) fmt(line + str_len(line), "%s", one);
		}
		log_msg("net: waiting at tick %d: inputs %s; packets sent %d, received %d", g_ticks, line, g_npackets_sent,
		        g_npackets_recv);
		g_last_status = now;
	}

	rb_fill_frames(n);
	u32 first_t0 = 0, tex_us = 0;
	if (n && !g_rb_started && !g_rb_off) {   /* the match's first tick (or a joining PC's first live one) */
		first_t0 = counter();
		if (!g_ticks) lockstep_set_seeds(g_seed, g_local_seed);
		g_sound_on = ONgSoundOn;
		hud_textures_prepare();   /* a rewind mustn't see them made */
		tex_us = us(counter() - first_t0);
		g_rb_started = rollback_net_begin();
		g_rb_off = !g_rb_started;
		log_msg("net: rollback %s: no input delay, the %s' inputs guessed and corrected up to %d ticks back%s",
		        g_rb_started ? "on" : "FAILED", others(), RB_AHEAD, g_record ? " (the old .akr recording is off with rollback; the session is recorded to .akn)" : "");
		/* Without it the guesses stand and this PC's game comes apart from the others' (a desync a
		 * second later in the 2026-11-28 log): a joiner leaves, a host says so */
		/* (2026-12-05: nothing told the developer; a hidden test with 120 and 40 MB left sent no report) */
		if (g_rb_off) report_net(REPORT_MEMORY, g_session, net_local_slot(), g_ticks, 0, 0, 0);
		if (g_rb_off && g_mode == NET_JOIN) join_gone(GONE_MEMORY, "rollback");
		else if (g_rb_off) chat_server("This PC ran out of memory and can't keep the game in sync. Restart Oni.");
	}
	players_net_frame(g_frames, n);
	u32 err = run_update(n, ticks_run);
	{   /* the lag-o-meter's frame: ticks run, how far past every player's known input, the rollback, the wait */
		u32 known = remote_min();
		lagometer_frame(n, g_ticks > known ? g_ticks - known : 0, g_lag_depth, g_lag_waited || (wanted && !n));
		if (!g_journal) g_journal = VirtualAlloc(0, JOURNAL_MAX * 3, 0x3000, 4);
		if (g_journal && g_journal_n < JOURNAL_MAX) {   /* the recording's frame journal (rec_write) */
			u8 *j = g_journal + g_journal_n++ * 3;
			j[0] = (u8)(n > 255 ? 255 : n);
			j[1] = (u8)(g_lag_depth > 255 ? 255 : g_lag_depth);
			j[2] = (u8)((g_lag_waited || (wanted && !n)) ? 1 : 0);
		}
		g_lag_depth = 0;
		g_lag_waited = 0;
	}
	if (first_t0)
		log_msg("net: rollback's first frame took %d ms (%d ticks; the HUD's textures %d ms)", us(counter() - first_t0) / 1000, n,
		        tex_us / 1000);
	return err;
}

static int move_frame(void);   /* ("Spectators": /spectate and /join's reload) */
static void queue_frame(u32 now);   /* ("The queue to play") */
static const char *move_ask(int on);

static u32 net_update_frame(u32 count, void *actions, u32 *ticks_run);

/* lockstep.c's update hook, in place of the update, while networking is on. A protection a rollback's
 * re-run kept for this frame's own ticks (rollback_gap_hold) never lasts past it: drawing and the rest of
 * the frame write Oni's memory from system calls (OpenGL under Wine), which fail on a protected page */
u32 net_update(u32 count, void *actions, u32 *ticks_run)
{
	u32 r = net_update_frame(count, actions, ticks_run);
	rollback_gap_hold(0);
	rollback_gap_close();
	return r;
}

static u32 net_update_frame(u32 count, void *actions, u32 *ticks_run)
{
	u8 *gs = ONgGameState;
	u32 level = ONrLevel_GetCurrent(), now = GetTickCount();

	if (!g_playback && g_sock == INVALID_SOCKET && !net_open()) {
		g_mode = NET_OFF;   /* from now on lockstep.c runs the update itself */
		players_net_frame(0, 0);
		return ONrGameState_Update(count, actions, ticks_run);
	}
	if (!g_playback) {   /* (playback: no network at all) */
		stun_frame(g_sock, now);
		helper_frame(g_sock, now);
		if (g_mode == NET_HOST) helper_frame_host(now);
		else helper_frame_join(now);
		punch_frame(now);
		join_watch(now);
	}
	if (g_reload) {   /* the session has ended: the game stands until the dialogs are gone */
		if (!live_menu_open()) {
			reload_level(g_reload - 1, g_reload_seeds);
			if (ticks_run) *ticks_run = 0;
			return 0;   /* as after any reload: the next frame begins the session */
		}
		live_menu_close();
		players_net_frame(0, 0);
		return run_update(0, ticks_run);
	}
	if (g_state != S_IDLE && (level != g_level || GS_TICK(gs) < g_last_tick))
		session_end(level != g_level ? "level left" : "level restarted");
	if (g_state == S_IDLE && level && gs) session_begin(level);
	if (g_state == S_IDLE) {
		players_net_frame(0, 0);
		return ONrGameState_Update(count, actions, ticks_run);
	}
	if (g_mode == NET_HOST) {   /* what the router said to upnp.c's request, in the host's chat */
		const char *m = upnp_take_message();
		char a[32], t[CHAT_MAX];
		if (m) chat_server(m);
		/* No address on screen unless asked (/ip): players stream their games. With the helper its
		 * own line says how players get in; without it, how /punch helps. */
		if (stun_take_change(g_sock) && stun_text(g_sock, a) && !helper_on() && !g_punch_said) {   /* see "Hole punching" */
			g_punch_said = 1;
			str_cpy(t, sizeof t, "Players outside your network may need /punch to get in (see /help)");
			chat_server(t);
		}
	}

	/* Esc: action bit 0 opens the pause menu inside the tick (0x4faec0), but it's kept out of the
	 * shared input (strip), so this PC opens its own menu when its record has Esc down */
	if ((count & 0xffff) && actions) {
		static int esc_down, help_down;
		int esc = (*(const u32 *)actions & 1) != 0, help = (*(const u32 *)actions & ACTION_HELP) != 0;
		if (esc && !esc_down && !live_menu_open() && !chat_blocking()) live_menu_request();   /* Esc closed the chat */
		esc_down = esc;
		/* F1 the same way: the tick's own request (0x4faf36) needs the bit, which is per PC */
		if (help && !help_down && !live_menu_open() && !char_menu_open() && !music_menu_open() && !chat_blocking())
			live_menu_help_request();   /* (not gs+0x138: a rewind would bring it back, live_menu.c) */
		help_down = help;
	}

	receive();
	now = GetTickCount();   /* after receive(), which stamps last_recv: now - last_recv mustn't wrap */
	/* (the host passes the inputs that just came on in rolling_frame's send, before its rollback: one packet a
	 * joiner a frame with its own; this used to be a send of its own here, 2026-11-23) */
	vote_keys();
	vote_frame(now);   /* (a passed map vote reloads the level: S_IDLE below) */
	send_names(now);
	send_music(now);
	send_status(now);
	queue_frame(now);
	chat_resend_due(now);
	admin_frame();
	u32 wanted = GS_SERVER_TIME(gs) - GS_TICK(gs);
	if (wanted > 6) wanted = 6;

	if (g_state == S_IDLE || move_frame()) {   /* "go" arrived, or /spectate or /join: the level is being reloaded */
		if (ticks_run) *ticks_run = 0;
		return 0;
	}
	if (g_state == S_LOBBY) return lobby_frame(count, actions, ticks_run, now);
	if (g_state == S_CATCHUP) return catchup_frame(count, actions, ticks_run, now);
	if (g_joining == 2) {   /* in sync: until the host's inputs come, it says from where; then until it's in */
		if (!g_ninputs_recv && now - g_last_hello >= HELLO_MS) send_hello();
		if (players_char(g_slot)) {
			g_joining = 0;
			log_msg("net: in the game as player %d (tick %d)", g_slot + 1, g_ticks);
		}
	}

	if (g_state == S_WAIT) {
		if (g_mode == NET_JOIN && now - g_last_hello >= HELLO_MS) send_hello();
		if (g_mode == NET_JOIN && now - g_wait_since >= 3 * LOST_MS) {   /* the host gave up on this PC */
			back_to_lobby("nothing from the host");
			if (ticks_run) *ticks_run = 0;
			return 0;
		}
		if (g_mode == NET_HOST)   /* until each is in: whatever state "go" missed it in, it sends no phase 1 */
			for (int l = 1; l < (int)g_nplayers; l++)
				if (g_link[l].used && !gone(l) && !g_link[l].arrived && now - g_link[l].last_lobby >= HELLO_MS) send_lobby(l, 1);
		if (g_mode == NET_HOST && g_nplayers == 1) {   /* alone: no one to wait for */
			host_begin();
		} else if (g_mode == NET_HOST && now - g_wait_since >= LOST_MS) {   /* the ones still loading don't play */
			int any = 0;
			for (int l = 1; l < (int)g_nplayers; l++) {
				if (!g_link[l].arrived) {
					mark_gone(l, 0, "didn't load the match in time", 0);   /* still in the lobby */
					/* (2026-12-05: a PC that crashed as the warm-up ended went this way, and the host sent nothing) */
					report_net(REPORT_DROP, g_session, net_local_slot(), g_ticks, 0, 0, 0);
				}
				any |= !gone(l);
			}
			if (!any) {
				back_to_lobby("no joiner came to the match");
				if (ticks_run) *ticks_run = 0;
				return 0;
			}
			host_begin();
		} else if (now - g_last_status >= 5000) {
			log_msg("net: still waiting for the %s (packets sent %d, received %d)", g_mode == NET_HOST ? "joiners" : "host",
			        g_npackets_sent, g_npackets_recv);
			g_last_status = now;
		}
		if (g_state == S_WAIT) {
			players_net_frame(0, 0);
			u32 err = run_update(0, ticks_run);   /* the clock stands until the game starts */
			wait_camera(count, actions, now);
			return err;
		}
	}

	if (g_mode == NET_HOST && (g_state == S_RUN || g_state == S_OVER)) host_check_silence(now);
	if (g_state == S_RUN && g_warm && (ready_frame(now) || g_state != S_RUN)) {
		if (ticks_run) *ticks_run = 0;
		return 0;
	}
	if (g_mode == NET_HOST) fill_gone();
	if (g_mode == NET_JOIN && g_state == S_RUN && (int)(now - g_link[0].last_recv) > LOST_MS) {
		log_msg("net: nothing from the host for %d s; the other players stand still (packets sent %d, received %d, inputs received %d)",
		        LOST_MS / 1000, g_npackets_sent, g_npackets_recv, g_ninputs_recv);
		if (g_ded_host) chat_server("The server stopped answering.");
		else server_line(mp_name(0), "left the game");
		g_lost_left = 0;
		g_state = S_LOST;
		report_net(REPORT_DROP, g_session, net_local_slot(), g_ticks, 0, 0, 0);
	}

	if (g_state == S_LOST && g_warm) {   /* nothing to finish: find the host again from the lobby */
		back_to_lobby("the host is gone");
		if (ticks_run) *ticks_run = 0;
		return 0;
	}
	if ((g_state == S_RUN || g_state == S_LOST) && over_confirmed()) enter_over(now);
	if (g_state == S_OVER) return over_frame(count, (const u8 *)actions, now, ticks_run);

	if (g_state == S_RUN && ROLLING) return rolling_frame(count, actions, ticks_run, wanted, now);

	/* The ticks this frame runs, then this PC's inputs up to the delay past them: an input made
	 * now is always used g_delay ticks later. Making them ahead by wall-clock time instead let
	 * the queue grow (up to delay + 6 ticks) whenever the others' inputs came late, and it never
	 * shrank back. A frame that makes no input merges its record into the next one. */
	u32 remote_avail = g_state == S_LOST ? 6 : remote_min() - g_ticks;
	u32 n = wanted;
	if (n > remote_avail) {
		g_stall_frames++;
		g_stall_ticks += n - remote_avail;
		n = remote_avail;
	}
	if (n > 6) n = 6;
	if ((count & 0xffff) && actions) take_record((const u32 *)actions);
	while (g_gen < g_ticks + g_delay + n) make_input();
	if (g_mode == NET_HOST) fill_gone();
	if (n > g_gen - g_ticks) n = g_gen - g_ticks;
	if (g_state == S_RUN) send_inputs_due(now);
	if (now - g_last_stall_log >= STALL_LOG_MS) {
		if (g_stall_frames)
			log_msg("net: in the last %d s, %d frames waited for the %s' inputs (%d ticks late in all)",
			        STALL_LOG_MS / 1000, g_stall_frames, others(), g_stall_ticks);
		g_stall_frames = g_stall_ticks = 0;
		g_last_stall_log = now;
	}
	if (n || g_state != S_RUN) {
		g_last_status = now;
	} else if (now - g_last_status >= 1000) {   /* stuck waiting: say on what */
		log_msg("net: waiting at tick %d: our inputs up to %d, the %s' up to %d; packets sent %d, received %d",
		        g_ticks, g_gen, others(), remote_min(), g_npackets_sent, g_npackets_recv);
		g_last_status = now;
	}

	memset(g_frames, 0, sizeof g_frames);
	for (u32 k = 0; k < n; k++) {
		u32 slot = (g_ticks + k) % RING;
		for (int p = 0; p < (int)g_nplayers; p++)
			if (p == g_slot || g_state != S_LOST) memcpy(g_frames[p][k], g_in[p][slot], 0x30);
	}
	if (n && !g_ticks) {
		lockstep_set_seeds(g_seed, g_local_seed);
		if (g_record && g_nplayers == 2) {
			const char *path = g_mode == NET_HOST ? OWN_DIR "Arklite-net-host.akr" : OWN_DIR "Arklite-net-join.akr";
			if (lockstep_net_record_begin(g_level, path)) log_msg("net: recording this game to %s", path);
		} else if (g_record) {
			log_msg("net: not recording this game: recordings hold two players, this match has %d", g_nplayers);
		}
	}
	players_net_frame(g_frames, n);
	lockstep_net_record_frame(n, g_frames[0], g_frames[1]);
	u32 err = run_update(n, ticks_run);
	lockstep_net_record_frame_end();
	return err;
}

/* ---- Each PC's own view ------------------------------------------------------------------- */

/* ---- Watching (/spectate; players.c "Spectating") ------------------------------------------ *
 * A watcher starts in free flight: Arklite flies the camera itself (Oni's manual camera mode 3, so
 * no camera mode moves it, and the camera's view set with 0x4d6070 as every mode does) from this
 * PC's own input (take_record: movement keys, mouse look, jump up, crouch down, walk slow), and the
 * listener is the camera. Left click watches the next player, right click the one before, and
 * past the last (or first) one it's free flight again: a watched player is shown as a joiner's
 * own is (view_character: camera, listener, HUD, laser sight, crosshair); the camera cuts to them.
 * Only this PC's view: nothing here is game state. */
static int g_watch = -1;     /* the player this PC watches, -1: free flight */
static int g_watch_step;     /* a click asked for the next (1) or previous (-1) player */
static int g_was_watching;

static int me_watching(void)
{
	if (g_mode == NET_JOIN && spect_place(g_slot) && ONgGameState && g_state != S_LOBBY) return 1;   /* a spectator's place */
	return g_mode != NET_OFF && ONgGameState && players_spectating(g_mode == NET_JOIN ? g_slot : 0);
}

/* Who can be watched: a player with a character (alive or waiting to respawn) who isn't watching */
static int watchable(int who)
{
	int me = g_mode == NET_JOIN ? g_slot : 0;
	return who >= 0 && who < NPL && who != me && !players_spectating(who) && players_char(who);
}

static int g_watch_was;   /* watching last time watched() looked: a new watch starts in free flight */

static u8 *watched(void)
{
	int step = g_watch_step;

	g_watch_step = 0;
	if (!me_watching()) {
		g_watch_was = 0;
		return 0;
	}
	if (!g_watch_was) g_watch = -1;
	g_watch_was = 1;
	if (g_watch >= 0 && !watchable(g_watch)) g_watch = -1;   /* they left or watch too: free flight */
	if (step) {   /* free flight (-1) and the players in turn */
		int at = g_watch;
		for (int k = 0; k <= NPL; k++) {
			at += step;
			if (at >= NPL) at = -1;
			if (at < -1) at = NPL - 1;
			if (at == -1 || watchable(at)) break;
		}
		g_watch = at;
	}
	return g_watch >= 0 ? players_char(g_watch) : 0;
}

static int flying(void) { return me_watching() && (g_watch < 0 || !watchable(g_watch)); }

int net_watching(void) { return !me_watching() ? -1 : flying() ? -2 : g_watch; }

/* Free flight: this PC's input since the camera last moved (take_record) */
#define CAM_MODE(c)             (*(u32 *)(c))
#define CAM_FOLLOW              1
#define CAM_MANUAL              3
#define CAM_LOC(c)              ((float *)((c) + 0x58))
#define CAM_VIEW(c)             ((float *)((c) + 0x64))
#define CAM_UP(c)               ((float *)((c) + 0x70))
#define ONrCamera_EnterManual   ((void (ONI_FC *)(void))0x4d7560)
#define ONrCamera_Activate      ((void (ONI_FC *)(u8 *))0x4d6070)   /* ECX the camera: its view goes to the renderer */
/* Quake 3's spectator (bg_pmove.c PM_FlyMove + PM_Friction + PM_Accelerate + PM_SlideMove), in
 * Oni units: its 400 units/s speed and 100 stop speed scaled by an Oni body against a Quake one
 * (about 0.4), flight acceleration 8, spectator friction 5 */
#define FLY_SPEED               160.0f
#define FLY_STOP_SPEED          40.0f
#define FLY_ACCEL               8.0f
#define FLY_FRICTION            5.0f
#define FLY_RADIUS              3.0f       /* the camera's sphere against the level */
#define FLY_LOOK                (1.0f / 128.0f)   /* radians a mouse unit (see fly_frame) */
/* the look's smoothing (fly_frame): a 1€ filter (Casiez, Roussel, Vogel 2012), its cutoff
 * FLY_LOOK_HZ when the mouse barely moves, FLY_LOOK_BETA Hz more for each radian/s it turns, that
 * speed itself smoothed at FLY_LOOK_SPEED_HZ */
#define FLY_LOOK_HZ             3.0f
#define FLY_LOOK_BETA           4.0f
#define FLY_LOOK_SPEED_HZ       5.0f
#define FLY_PI                  3.14159265f
#define FLY_SKIP                0x48800    /* quad flags a character's collision skips (call at 0x4ebddf) */
#define FLY_BUMPS               4
#define GS_COLLISION(gs)        (*(u8 **)(*(u8 **)((gs) + 0x150) + 0x40))
/* Level sphere sweep (lockstep.c "Collision query log"): ECX the level's collision, EDX the sphere
 * (x, y, z, radius), [the move], [quad flags to skip], [most results]; ret 0xc; al: hit. Results:
 * count *0x6a906c (u16), 0x48 bytes each from 0x6a9080: +0x0c the quad's plane (normal x, y, z
 * and d, facing out), +0x1c the contact point */
#define AKrCollision_Sphere     ((u8 (ONI_FC *)(void *, const float *, const float *, u32, u32))0x441cb0)
#define AKgResultCount          (*(u16 *)0x6a906c)
#define AKgResults              ((const u8 *)0x6a9080)
/* record buttons (bits of words 0-1): forward 21, backward 22, stepleft 25, stepright 26,
 * jump 27, crouch 28, walk 32 */
#define FLY_HELD(b, bit)        ((b) >> (bit) & 1)

__declspec(dllimport) int WINAPI QueryPerformanceCounter(u64 *);
__declspec(dllimport) int WINAPI QueryPerformanceFrequency(u64 *);

static float g_fly_yaw, g_fly_pitch, g_fly_dx, g_fly_dy, g_fly_vel[3];
static float g_fly_to_yaw, g_fly_to_pitch;   /* where the mouse has turned to (the view glides there) */
static float g_fly_turn;                     /* how fast it turns, radians/s (smoothed) */
static u64 g_fly_buttons, g_fly_last, g_fly_freq;
static int g_fly_on;          /* the camera is ours (manual mode) */

static float fsin(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static float fcos(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
static float fatan2(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void fly_input(const u32 *r)
{
	float a, b;
	memcpy(&a, &r[9], 4);
	memcpy(&b, &r[10], 4);
	g_fly_dx += a;
	g_fly_dy += b;
	g_fly_buttons = (u64)r[0] | (u64)r[1] << 32;
}

static void fly_view(u8 *cam)
{
	float cp = fcos(g_fly_pitch), sp = fsin(g_fly_pitch), sy = fsin(g_fly_yaw), cy = fcos(g_fly_yaw);
	float *v = CAM_VIEW(cam), *u = CAM_UP(cam);
	v[0] = cp * sy; v[1] = sp; v[2] = cp * cy;
	u[0] = -sp * sy; u[1] = cp; u[2] = -sp * cy;
}

/* A hit's push-out direction: from its contact point to the sphere's center (the sphere's own
 * normal there, right for edges and corners too), or the quad's plane when the center is on the
 * point. Returns the distance, or -1 for a quad seen from behind: as in Quake, a surface only
 * blocks from its front (the side the level is played on), so a camera that starts inside a
 * wall (Oni's follow camera goes into walls and shows through them) flies out of it. */
static float fly_normal(const u8 *hit, const float *c, float *n)
{
	const float *pl = (const float *)(hit + 0x0c), *pt = (const float *)(hit + 0x1c);
	float d[3] = { c[0] - pt[0], c[1] - pt[1], c[2] - pt[2] }, len = fsqrt(dot3(d, d));

	if (dot3(pl, c) + pl[3] < -0.01f) return -1;
	if (len > 0.01f && dot3(d, pl) > 0) {
		for (int k = 0; k < 3; k++) n[k] = d[k] / len;
		return len;
	}
	for (int k = 0; k < 3; k++) n[k] = pl[k];
	return dot3(pl, c) + pl[3];
}

/* Out of anything the sphere at c touches */
static void fly_unstick(u8 *coll, float *c)
{
	static const float none[3] = { 0, 0, 0 };
	float sphere[4] = { c[0], c[1], c[2], FLY_RADIUS }, n[3], d;
	u32 count;

	if (!AKrCollision_Sphere(coll, sphere, none, FLY_SKIP, 0xff)) return;
	count = AKgResultCount;
	for (u32 i = 0; i < count && i < 0xff; i++) {
		d = fly_normal(AKgResults + i * 0x48, c, n);
		if (d >= 0 && d < FLY_RADIUS)
			for (int k = 0; k < 3; k++) c[k] += n[k] * (FLY_RADIUS + 0.01f - d);
	}
}

/* PM_SlideMove: move by vel * dt; on a hit, clip the move and the velocity along what it hit
 * (Quake's overclip, so it slides off) and try again, up to FLY_BUMPS times */
static void fly_slide(u8 *coll, float *c, float *vel, float dt)
{
	float move[3] = { vel[0] * dt, vel[1] * dt, vel[2] * dt };

	if (!coll) {
		for (int k = 0; k < 3; k++) c[k] += move[k];
		return;
	}
	fly_unstick(coll, c);
	for (int bump = 0; bump < FLY_BUMPS; bump++) {
		float sphere[4] = { c[0], c[1], c[2], FLY_RADIUS };
		u32 n;
		int clipped = 0;
		if (dot3(move, move) < 1e-8f) return;
		if (!AKrCollision_Sphere(coll, sphere, move, FLY_SKIP, 0xff)) {
			for (int k = 0; k < 3; k++) c[k] += move[k];
			return;
		}
		n = AKgResultCount;
		for (u32 i = 0; i < n && i < 0xff; i++) {
			float pl[3], into, vinto;
			if (fly_normal(AKgResults + i * 0x48, c, pl) < 0) continue;   /* from behind: no block */
			into = dot3(move, pl);
			vinto = dot3(vel, pl);
			if (into < 0) {
				for (int k = 0; k < 3; k++) move[k] -= pl[k] * into * 1.001f;
				clipped = 1;
			}
			if (vinto < 0)
				for (int k = 0; k < 3; k++) vel[k] -= pl[k] * vinto * 1.001f;
		}
		if (!clipped) {   /* nothing it goes into (only back faces, or ones it moves away from) */
			for (int k = 0; k < 3; k++) c[k] += move[k];
			return;
		}
	}
}

/* photo.c's camera: walls stop and slide it as they do a watcher's */
void net_fly_move(float *pos, float *vel, float dt)
{
	fly_slide(ONgGameState && *(u8 **)(ONgGameState + 0x150) ? GS_COLLISION(ONgGameState) : 0, pos, vel, dt);
}

/* Once a frame while flying: turn and move the camera, then hand its view to the renderer */
static void fly_frame(u8 *cam)
{
	u64 now;
	float dt, take, wish[3], wishspeed, speed, *v, *l;
	int ok = focused() && !live_menu_open() && !char_menu_open() && !music_menu_open() && !chat_blocking();
	u64 b = ok ? g_fly_buttons : 0;

	if (!g_fly_freq) QueryPerformanceFrequency(&g_fly_freq);
	QueryPerformanceCounter(&now);
	if (!g_fly_on) {   /* from where the camera is, looking where it looks */
		v = CAM_VIEW(cam);
		g_fly_yaw = fatan2(v[0], v[2]);
		g_fly_pitch = fatan2(v[1], fsqrt(v[0] * v[0] + v[2] * v[2]));
		g_fly_to_yaw = g_fly_yaw;
		g_fly_to_pitch = g_fly_pitch;
		g_fly_turn = 0;
		ONrCamera_EnterManual();
		g_fly_on = 1;
		g_fly_last = now;
		g_fly_dx = g_fly_dy = 0;
		g_fly_vel[0] = g_fly_vel[1] = g_fly_vel[2] = 0;
		log_msg("net: watching in free flight (look %d/1000 radian a mouse unit)", (int)(FLY_LOOK * 1000 + 0.5f));
	}
	dt = (float)(long long)(now - g_fly_last) / (float)(long long)g_fly_freq;
	g_fly_last = now;
	if (dt > 0.1f) dt = 0.1f;
	if (dt < 0) dt = 0;

	/* look (signs checked in game: the record's up/down is positive for the mouse going up; Invert
	 * Look already applied by take_record). 1/128 radian a unit: aiming a pistol (Oni.exe 0x4f7be1:
	 * mouse * 1/64 (0x52b3b4) * the weapon's MouseSensitivity * 0.5, w1_tap's 1; other guns are
	 * slower, bare hands 1/64); it was 1/60, too fast to watch with (user, 2026-11-12).
	 * The mouse comes in whole counts (Oni: a count is 1/4 unit, 0x403414; Wine hands over whole
	 * pixels), so a count is 0.11 degree at sensitivity 1, 3-4 pixels on a 1440 px high screen.
	 * Each count used to be spread over 1/60 s: a slow look went in visible steps (user,
	 * 2026-12-01). Now the view glides to where the mouse has turned to, slowly while the mouse
	 * turns slowly (a count over about 1/20 s, so the steps run into each other) and quickly while
	 * it turns fast (about 1/150 s at 5 radians/s), so a quick turn doesn't drag behind. */
	{
		float dyaw = ok ? -g_fly_dx * FLY_LOOK : 0, dpitch = ok ? g_fly_dy * FLY_LOOK : 0;
		g_fly_dx = g_fly_dy = 0;
		g_fly_to_yaw += dyaw;
		g_fly_to_pitch += dpitch;
		if (g_fly_to_pitch > 1.55f) g_fly_to_pitch = 1.55f;
		if (g_fly_to_pitch < -1.55f) g_fly_to_pitch = -1.55f;
		if (dt > 0) {
			float speed = fsqrt(dyaw * dyaw + dpitch * dpitch) / dt, hz;
			take = dt / (dt + 1.0f / (2 * FLY_PI * FLY_LOOK_SPEED_HZ));
			g_fly_turn += (speed - g_fly_turn) * take;
			hz = FLY_LOOK_HZ + FLY_LOOK_BETA * g_fly_turn;
			take = dt / (dt + 1.0f / (2 * FLY_PI * hz));
			g_fly_yaw += (g_fly_to_yaw - g_fly_yaw) * take;
			g_fly_pitch += (g_fly_to_pitch - g_fly_pitch) * take;
		}
		/* (both turned back by a whole turn together: the angles stay small, and precise) */
		if (g_fly_to_yaw > FLY_PI) g_fly_to_yaw -= 2 * FLY_PI, g_fly_yaw -= 2 * FLY_PI;
		if (g_fly_to_yaw < -FLY_PI) g_fly_to_yaw += 2 * FLY_PI, g_fly_yaw += 2 * FLY_PI;
	}
	fly_view(cam);
	v = CAM_VIEW(cam);
	l = CAM_LOC(cam);

	/* PM_Friction (spectator) */
	speed = fsqrt(dot3(g_fly_vel, g_fly_vel));
	if (speed < 0.1f) {
		g_fly_vel[0] = g_fly_vel[1] = g_fly_vel[2] = 0;
	} else {
		float control = speed < FLY_STOP_SPEED ? FLY_STOP_SPEED : speed, ns = speed - control * FLY_FRICTION * dt;
		if (ns < 0) ns = 0;
		for (int k = 0; k < 3; k++) g_fly_vel[k] *= ns / speed;
	}
	/* PM_FlyMove's wish: forward along the view, sideways level, jump/crouch straight up/down */
	{
		float fwd = (float)FLY_HELD(b, 21) - (float)FLY_HELD(b, 22), side = (float)FLY_HELD(b, 26) - (float)FLY_HELD(b, 25),
		      up = (float)FLY_HELD(b, 27) - (float)FLY_HELD(b, 28);
		float rx = -v[2], rz = v[0], n = fsqrt(rx * rx + rz * rz);   /* right of the view (Oni: right of +z is -x) */
		if (n > 0.0001f) rx /= n, rz /= n;
		wish[0] = v[0] * fwd + rx * side;
		wish[1] = v[1] * fwd + up;
		wish[2] = v[2] * fwd + rz * side;
		wishspeed = fsqrt(dot3(wish, wish));
		if (wishspeed > 0.0001f) {
			float add, acc;
			for (int k = 0; k < 3; k++) wish[k] /= wishspeed;
			wishspeed = FLY_SPEED * (FLY_HELD(b, 32) ? 0.5f : 1.0f);   /* (as pm_cmdscale: a diagonal is no faster) */
			/* PM_Accelerate */
			add = wishspeed - dot3(g_fly_vel, wish);
			acc = FLY_ACCEL * dt * wishspeed;
			if (add > 0) {
				if (acc > add) acc = add;
				for (int k = 0; k < 3; k++) g_fly_vel[k] += acc * wish[k];
			}
		}
	}
	fly_slide(ONgGameState && *(u8 **)(ONgGameState + 0x150) ? GS_COLLISION(ONgGameState) : 0, l, g_fly_vel, dt);
	ONrCamera_Activate(cam);
}

static void watch_keys(void)
{
	static int ldown, rdown;
	int ok = me_watching() && focused() && !live_menu_open() && !char_menu_open() && !music_menu_open() && !chat_blocking();
	int l = ok && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0, r = ok && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	if (l && !ldown) g_watch_step = 1;
	else if (r && !rdown) g_watch_step = -1;
	ldown = l;
	rdown = r;
}

/* The character this PC shows: the player it watches, else a joiner's own player */
static u8 *view_character(u8 *konoko)
{
	u8 *mine;
	if (g_mode == NET_OFF || !ONgGameState || konoko != GS_PLAYER(ONgGameState)) return konoko;
	if ((mine = watched())) return mine;
	if (g_mode != NET_JOIN) return konoko;
	mine = players_char(local_char());
	return mine ? mine : konoko;
}

/* The character draw pass's visibility test (0x4e27d0, ECX the character; called at 0x4e16a4):
 * a watching host's parked Konoko is never drawn, on any PC, nor the player photo mode's "Hide
 * player" hides */
#define ONrCharacter_OnScreen   ((u8 (ONI_FC *)(u8 *))0x4e27d0)
#define ONcDraw_OnScreenCall    0x4e16a4
static u8 ONI_FC character_on_screen(u8 *c) { return players_hidden(c) || photo_hides(c) ? 0 : ONrCharacter_OnScreen(c); }

static void ONI_FC camera_update(u32 ticks, u32 edx, u32 arg)
{
	u8 *gs = ONgGameState, *cam = gs ? GS_CAMERA(gs) : 0;
	if (!ticks) rollback_update_end();   /* the frame's call, after the tick loop: no protection kept past it */
	/* A rollback's re-run: the camera already went through those ticks in their first run (no restore puts it
	 * back: its page is never restored), so it moves no more here. It eased once more for every re-run tick,
	 * a jerk forward on every rollback (8 steps at once for an 8-tick one), and a watcher's click could be
	 * taken by a re-run's update */
	if (g_rerun) return;
	if (photo_owns_camera()) return;   /* photo.c moves it itself (single player only) */
	watch_keys();
	if (cam && flying()) {
		view_character(GS_PLAYER(gs));   /* (takes a click) */
		if (flying()) {
			if (!ticks) fly_frame(cam);   /* the frame's call (0x4fb170), not each tick's */
			return;
		}
	}
	if (cam && g_fly_on) {   /* out of free flight: Oni's follow camera again, a cut */
		g_fly_on = 0;
		if (CAM_MODE(cam) == CAM_MANUAL) ONrCamera_EnterFollow();
		if (CAM_TARGET(cam) != GS_PLAYER(gs)) g_cam_set = CAM_TARGET(cam);
	}
	if (gs && players_killcam(view_character(GS_PLAYER(gs)))) { g_cam_held = 1; return; }
	if (cam && *(u32 *)cam == 1) {
		u8 *konoko = GS_PLAYER(gs), *view = view_character(konoko);
		u8 *target = CAM_TARGET(cam);
		int watching = me_watching();
		if (view && view != target && (target == konoko || (target && target == g_cam_set)) &&
		    (view != konoko || watching || g_was_watching)) {
			CAM_TARGET(cam) = g_cam_set = view;
			/* watching someone else, or back to playing: a cut, not a glide across the map */
			if (watching || g_was_watching) ONrCamera_EnterFollow();
		}
		g_was_watching = watching;
		/* back from the kill camera: a cut to the new spawn, not a glide across the map */
		if (g_cam_held && CAM_TARGET(cam)) ONrCamera_EnterFollow();
	}
	g_cam_held = 0;
	if (ticks && g_mode != NET_OFF) {   /* a tick's call: no see-through marks for the ticks to read (lockstep.c) */
		u32 was = lockstep_jello_tick(1, 0);
		ONrCamera_Update(ticks, edx, arg);
		lockstep_jello_tick(0, was);
		return;
	}
	ONrCamera_Update(ticks, edx, arg);
}

/* The game display (0x4fb480: the draw hook while a level is loaded, and the main loop's call
 * at 0x4d47f3) runs once a frame outside the ticks and draws for "the player" in gs+0xac: the
 * draw pass (0x4e1540) draws only the player's laser sight (0x4e1900, called with gs+0xac at
 * 0x4e1836) and leaves its end in 0x5ecb58..0x5ecb64, the crosshair there (0x4f1fa0 from
 * 0x4fbaa0) uses the player's weapon, and the HUD (0x4fff50) the player's health and weapon.
 * On the joiner the display runs with player 2 in the player slot (gs+0xac, and its active
 * data in gs+0xb0 as SetPlayer 0x4fc8f0 sets it); Konoko goes back right after. Its first 8
 * bytes (sub esp,0x6c; mov eax,[0x5ece7c]) become a jump here and run in display_rest. */
#define ONcDisplay              0x4fb480
#define ONrHUD_Tick             ((void (*)(void))0x504780)

static u8 *g_swapped_p1;   /* Konoko while player 2 is in the player slot (display, HUD tick) */

u8 *net_swapped_konoko(void) { return g_swapped_p1; }
#define ONcTick_HUDCall         0x4fa9e4

/* The HUD's health ring and hypo bar animate toward values that 0x504780 takes, every tick, from
 * the character in gs+0xac (via 0x4fc8a0; into the trackers at 0x630fc0..), and it fades that
 * character's hit arrows (+0x166c, 4 bytes set by TakeDamage, read only by the HUD at
 * 0x500ddc). Neither is game state that matters, so on the joiner it runs with player 2 in the
 * player slot, like the display. */
static void hud_tick(void)
{
	u8 *gs = ONgGameState, *p1 = gs ? GS_PLAYER(gs) : 0, *view = view_character(p1);
	u32 b0;

	if (!view || view == p1) {
		ONrHUD_Tick();
		return;
	}
	b0 = *(u32 *)(gs + 0xb0);
	g_swapped_p1 = p1;
	GS_PLAYER(gs) = view;
	*(u8 **)(gs + 0xb0) = ONrCharacter_GetActive(view);
	ONrHUD_Tick();
	GS_PLAYER(gs) = p1;
	*(u32 *)(gs + 0xb0) = b0;
	g_swapped_p1 = 0;
}

__attribute__((naked)) static void display_rest(void)
{
	__asm__ volatile(
		"subl $0x6c, %%esp\n\t"
		"movl 0x5ece7c, %%eax\n\t"
		"pushl $0x4fb488\n\t"
		"ret\n" ::);
}

static void display(void)
{
	u8 *gs = ONgGameState, *p1 = gs ? GS_PLAYER(gs) : 0, *view = view_character(p1);
	u32 b0;

	if (cover_frame()) return;   /* a joiner between its loads: the loading popup, not the game */
	if (!view || view == p1) {
		display_rest();
		return;
	}
	b0 = *(u32 *)(gs + 0xb0);
	g_swapped_p1 = p1;
	GS_PLAYER(gs) = view;
	*(u8 **)(gs + 0xb0) = ONrCharacter_GetActive(view);
	display_rest();
	GS_PLAYER(gs) = p1;
	*(u32 *)(gs + 0xb0) = b0;
	g_swapped_p1 = 0;
}

/* ---- Sounds for "the player" ---------------------------------------------------------- *
 * Oni plays some sounds unpositioned (0x4fdac0: sound #id from the table at 0x631140) and only
 * for the player in gs+0xac, and keeps looping ones (0x4fdae0) for the player's low health,
 * overhealing and +0x1ba; all decided inside ticks, where gs+0xac is Konoko on every PC, so the
 * joiner heard the host's and never its own. On the joiner these spots look at player 2:
 *   0x51ca39  item pickup (sound 0xa), ItemAdd 0x51ca30: the player lookup there only decides
 *             the sound and the "new item" hint (0x50f560/0x50f580/0x5050a0, display only)
 *   0x4ddea9  "can't" sound 6 when reloading fails (character update 0x4ddba0), lookup + cmp
 *   0x4f755b  sound 6 in 0x4f6ad0: mov edx,[gs]; cmp esi,[edx+0xac] (12 bytes), only the sound
 *   0x4faa09  the tick's health sounds block: mov edi,[esi+0xac]; edi isn't used after it
 * And the hypo sound (4, at 0x4edb9c in item use 0x4eda40) played for every character that used
 * one: in a network game only this PC's own player's (and the AIs', as stock). */
#define ONrPlayer_Get           0x4fc8a0
#define ONrUISound_Play         0x4fdac0

static u8 *ONI_FC this_pc_player(void)
{
	u8 *gs = ONgGameState;
	return gs ? view_character(GS_PLAYER(gs)) : 0;
}

/* mp_hud.c: the character this PC's screen shows (its player, or the one it watches) */
u8 *net_view_character(void) { return this_pc_player(); }

/* in place of 0x4fc8a0 (which only touches EAX) */
__attribute__((naked)) static void get_player_here(void)
{
	__asm__ volatile(
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"call %c0\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"ret\n" :: "i"(this_pc_player));
}

/* in place of mov edx,[0x5ece7c]; cmp esi,[edx+0xac]: flags from cmp esi, this PC's player */
__attribute__((naked)) static void cmp_esi_player_here(void)
{
	__asm__ volatile(
		"pushl %%eax\n\t"
		"pushl %%ecx\n\t"
		"call %c0\n\t"
		"popl %%ecx\n\t"
		"movl 0x5ece7c, %%edx\n\t"
		"cmpl %%eax, %%esi\n\t"
		"popl %%eax\n\t"
		"ret\n" :: "i"(this_pc_player));
}

static u8 *ONI_FC health_sounds_player(u8 *konoko) { return view_character(konoko); }

/* in place of mov edi,[esi+0xac] */
__attribute__((naked)) static void load_edi_player_here(void)
{
	__asm__ volatile(
		"movl 0xac(%%esi), %%edi\n\t"
		"pushl %%eax\n\t"
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"movl %%edi, %%ecx\n\t"
		"call %c0\n\t"
		"movl %%eax, %%edi\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"popl %%eax\n\t"
		"ret\n" :: "i"(health_sounds_player));
}

#define CHR_TYPE(c)             (*(u32 *)((c) + 0x1e8))   /* 0 player */

static u32 ONI_FC hypo_sound_wanted(u8 *c)
{
	return !c || CHR_TYPE(c) != 0 || c == this_pc_player();
}

/* in place of call 0x4fdac0 with the character in EBP (ECX sound, EDX 0) */
__attribute__((naked)) static void hypo_sound(void)
{
	__asm__ volatile(
		"pushl %%ecx\n\t"
		"pushl %%edx\n\t"
		"movl %%ebp, %%ecx\n\t"
		"call %c0\n\t"
		"popl %%edx\n\t"
		"popl %%ecx\n\t"
		"testl %%eax, %%eax\n\t"
		"jz 1f\n\t"
		"pushl $0x4fdac0\n\t"
		"ret\n"
		"1:\n\t"
		"ret\n" :: "i"(hypo_sound_wanted));
}

/* The joiner's spots (pass-through while hosting or off) */
static void sounds_join_install(void)
{
	static const u8 cmp_bytes[12] = { 0x8b, 0x15, 0x7c, 0xce, 0x5e, 0x00, 0x3b, 0xb2, 0xac, 0x00, 0x00, 0x00 };
	static const u8 edi_bytes[6] = { 0x8b, 0xbe, 0xac, 0x00, 0x00, 0x00 };
	u8 b[12];
	u32 rel;
	int ok = 1;

	ok &= patch_call(0x51ca39, ONrPlayer_Get, (u32)get_player_here);
	ok &= patch_call(0x4ddea9, ONrPlayer_Get, (u32)get_player_here);
	if (code_matches(0x4f755b, cmp_bytes, sizeof cmp_bytes)) {
		memset(b, 0x90, sizeof b);
		b[0] = 0xe8;
		rel = (u32)cmp_esi_player_here - (0x4f755b + 5);
		memcpy(b + 1, &rel, 4);
		patch_write(0x4f755b, b, sizeof b);
	} else ok = 0;
	if (code_matches(0x4faa09, edi_bytes, sizeof edi_bytes)) {
		b[0] = 0xe8;
		rel = (u32)load_edi_player_here - (0x4faa09 + 5);
		memcpy(b + 1, &rel, 4);
		b[5] = 0x90;
		patch_write(0x4faa09, b, 6);
	} else ok = 0;
	log_msg(ok ? "net: pickup, overheal and error sounds follow this PC's player"
	           : "net: some player sounds couldn't be moved to this PC's player (game code changed)");
}

static void sounds_install(void)
{
	if (patch_call(0x4edb9c, ONrUISound_Play, (u32)hypo_sound)) log_msg("net: hypo sounds only for this PC's player");
}

/* free flight: the listener is the camera (position, and its view made level for the facing) */
static int fly_listener(void *out, int facing)
{
	u8 *cam = ONgGameState ? GS_CAMERA(ONgGameState) : 0;
	float *o = out, *v;
	if (!cam || !g_fly_on || !flying()) return 0;
	if (!facing) {
		memcpy(o, CAM_LOC(cam), 12);
		return 1;
	}
	v = CAM_VIEW(cam);
	float n = fsqrt(v[0] * v[0] + v[2] * v[2]);
	o[0] = n > 0.0001f ? v[0] / n : 0;
	o[1] = 0;
	o[2] = n > 0.0001f ? v[2] / n : 1;
	return 1;
}

static void ONI_FC listener_position(u8 *chr, void *out) { if (!fly_listener(out, 0)) ONrListener_Position(view_character(chr), out); }
static void ONI_FC listener_position_alt(u8 *chr, void *out) { if (!fly_listener(out, 0)) ONrListener_PositionAlt(view_character(chr), out); }
static void ONI_FC listener_facing(u8 *chr, void *out) { if (!fly_listener(out, 1)) ONrListener_Facing(view_character(chr), out); }

static void view_install(void)
{
	static int done;
	if (done) return;
	done = 1;
	if (patch_call(0x4fb1f4, (u32)ONrListener_PositionAlt, (u32)listener_position_alt) &&
	    patch_call(0x4fb1fb, (u32)ONrListener_Position, (u32)listener_position) &&
	    patch_call(0x4fb20f, (u32)ONrListener_Facing, (u32)listener_facing))
		log_msg("net: sound is heard from this PC's player");
	{
		static const u8 entry[8] = { 0x83, 0xec, 0x6c, 0xa1, 0x7c, 0xce, 0x5e, 0x00 };
		u8 b[8] = { 0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90 };
		u32 rel = (u32)display - (ONcDisplay + 5);
		if (code_matches(ONcDisplay, entry, sizeof entry)) {
			memcpy(b + 1, &rel, 4);
			patch_write(ONcDisplay, b, sizeof b);
			log_msg("net: the HUD, laser sight and crosshair show this PC's player");
			if (!patch_call(ONcTick_HUDCall, (u32)ONrHUD_Tick, (u32)hud_tick))
				log_msg("net: HUD tick call 0x%x changed, the health ring follows Konoko", ONcTick_HUDCall);
		} else {
			log_msg("net: game display 0x%x changed, the HUD and crosshair show Konoko", ONcDisplay);
		}
	}
}

/* ---- Dedicated server ----------------------------------------------------------------------- *
 * A host that doesn't play (the Host dialog's Dedicate, or ARKLITE_DEDICATED=<map folder>[:port]):
 * server.c gives it a console, skips drawing, hides the game window and turns the sound off.
 *   - Its player (Konoko, slot 0) always watches (players_spectate_want, so every record says so and
 *     players.c parks her on every PC) and is never one of the players: not in the ready-up
 *     (watches), the match's end (end_players), the server list's counts (info_counts) or the
 *     joiners' lists (LOBBY dedicated -> net_hud). Its records carry nothing else (make_input).
 *   - It keeps slot 0 (NPL is NET_PLAYERS_MAX + 1 for it), so it still takes NET_PLAYERS_MAX players;
 *     capacity() adds its place, and players.c makes the player past the map's placements from Konoko's (players_set_dedicated, which every PC must
 *     know before a session's level loads: LOBBY carries it, protocol 20).
 *   - The admin's commands (server.c) come here: say (a server line, CHAT_SERVER, to everyone),
 *     players, kick (out, then refused with NETBAD_KICKED and a note for some minutes; by IP
 *     address), ban (the same until the server closes), start (the match now), warmup, limits,
 *     name, max players, quit (goodbye to everyone, then Oni's own quit flag). */

static void lobby_goodbye(void);

#define ONgExitRequested (*(u8 *)0x630ffd)   /* the main loop ends (what Quit sets) */

static void dedicated_begin(void)
{
	g_dedicated = 1;
	pid_start();   /* (its own player has no number) */
	players_spectate_want(1);
	players_set_dedicated(1);
	server_start();
	motd_show();
}

int net_dedicated_host(void) { return g_dedicated && g_mode == NET_HOST; }
int net_dedicated(void) { return net_dedicated_host() || (g_mode == NET_JOIN && g_ded_host); }

static const char *state_text(void)
{
	return g_state == S_LOBBY ? "waiting" : g_state == S_WAIT ? "starting" : g_state == S_OVER ? "match over" :
	       g_state == S_RUN || g_state == S_LOST ? (g_warm ? "warm-up" : "match") : "loading";
}

int net_server_players(NetPlayerRow *rows, int max)
{
	int n = 0;
	for (int l = 1; l < NPL && n < max; l++) {
		NetPlayerRow *r = &rows[n];
		u16 port = g_link[l].addr.port;
		u32 real = helper_relay_peer(g_link[l].addr.addr, g_link[l].addr.port, &port);   /* a relayed player: its own */
		const u8 *ip = (const u8 *)(real ? &real : &g_link[l].addr.addr);
		if (!g_link[l].used || (gone(l) && !g_link[l].name[0])) continue;   /* (a place its PC moved from: switch_place) */
		memset(r, 0, sizeof *r);
		r->used = 1;
		r->slot = l;
		r->gone = gone(l);
		r->joining = g_link[l].joining || g_link[l].waiting || g_link[l].rejoin;
		if (spect_place(l)) r->joining = g_link[l].joining == 1 || g_link[l].waiting;   /* (a spectator stays "joining 2": in sync) */
		r->watching = !r->gone && !r->joining && watches(l);
		r->playing = !r->gone && !r->joining && !r->watching;
		r->ping = g_link[l].ping;
		r->admin = g_link[l].admin;
		r->score = players_score(l);
		str_cpy(r->name, sizeof r->name, mp_name(l)[0] ? mp_name(l) : "(no name yet)");
		fmt(r->addr, "%d.%d.%d.%d:%d%s", ip[0], ip[1], ip[2], ip[3], ntohs(port), real ? " relay" : "");
		n++;
	}
	return n;
}

int net_server_say(const char *text)
{
	char t[CHAT_MAX + 16];
	int any = 0;
	fmt(t, "Server: %s", text);
	t[CHAT_MAX - 1] = 0;
	clean_text(t, CHAT_MAX);
	chat_server(t);   /* the console has it through chat.c */
	if (g_mode != NET_HOST) return 0;
	for (int o = 1; o < NPL; o++)
		if (chat_link(o) && !gone(o)) {
			chat_queue(o, CHAT_SERVER, CHAT_ALL, t);
			any = 1;
		}
	return any;
}

int net_server_find(const char *who)
{
	int found = -1, count = 0, n = str_len(who);
	if (n == 1 && who[0] >= '2' && who[0] <= '0' + NPL) {   /* a player number, as the console lists them */
		int l = who[0] - '1';
		return g_link[l].used ? l : -1;
	}
	for (int l = 1; l < NPL; l++) {   /* the whole name, else a name that starts with it */
		if (!g_link[l].used) continue;
		if (str_len(mp_name(l)) == (unsigned)n && str_ieq_n(mp_name(l), who, n)) return l;
		if (n && str_ieq_n(mp_name(l), who, n)) found = l, count++;
	}
	return count > 1 ? -2 : found;
}

/* voted: a passed /callvote kick (see "Votes"), else the admin's kick or ban */
static const char *kick_link(int l, u32 minutes, const char *reason, int voted)
{
	static char out[160];
	char name[MP_NAME_MAX], note[64];
	int b = 0, i;
	u32 now = GetTickCount();

	if (g_mode != NET_HOST || l < 1 || l >= NPL || !g_link[l].used) return "No such player.";
	str_cpy(name, sizeof name, mp_name(l));
	if (minutes) fmt(note, "%s for %d min%s%s", voted ? "Voted out" : "Kicked", minutes, reason && reason[0] ? ": " : ".",
	                 reason ? reason : "");
	else fmt(note, "Banned from this server%s%s", reason && reason[0] ? ": " : ".", reason ? reason : "");
	note[sizeof note - 1] = 0;
	for (i = 0; i < BANS; i++) {   /* the same address again, else a free entry, else the oldest kick */
		if (g_ban[i].on && g_ban[i].addr == ip_of(&g_link[l].addr)) break;
		if (!g_ban[i].on) b = i;
	}
	if (i < BANS) b = i;
	g_ban[b].on = 1;
	g_ban[b].addr = ip_of(&g_link[l].addr);   /* (a relayed player's own IP: the others behind the relay stay) */
	g_ban[b].until = minutes ? (now + minutes * 60000u) | 1 : 0;
	str_cpy(g_ban[b].note, sizeof g_ban[b].note, note);
	str_cpy(g_ban[b].name, sizeof g_ban[b].name, name);
	/* it hears why at once (a lost packet: again with every HELLO it sends) */
	g_lobby_note = note;
	for (i = 0; i < 3; i++) send_lobby_addr(&g_link[l].addr, l, 0, NETBAD_KICKED);
	g_lobby_note = 0;
	if (g_state == S_LOBBY || g_state == S_IDLE || g_link[l].waiting || g_link[l].joining) remove_link(l);
	else mark_gone(l, 1, voted ? "was voted out" : minutes ? "was kicked" : "was banned", 0);
	server_line(name, voted ? "was voted out" : minutes ? "was kicked" : "was banned");
	log_msg("net: %s (player %d) removed: %s", name, l + 1, note);
	fmt(out, "%s: %s", name, note);
	return out;
}

const char *net_server_kick(int l, u32 minutes, const char *reason) { return kick_link(l, minutes, reason, 0); }

/* The removed players still out, in g_ban order: what 'bans' numbers 1, 2, ... */
static int bans_active(int *idx)
{
	int n = 0;
	for (int i = 0; i < BANS; i++)
		if (g_ban[i].on && ban_note(g_ban[i].addr)) idx[n++] = i;
	return n;
}

/* "unban [who]": who is the number 'bans' gives, the name the player had, its address, or all;
 * nothing when only one is out. Its PC, still asking to join, comes in at its next HELLO. */
const char *net_server_unban(const char *who)
{
	static char out[160];
	int idx[BANS], n = bans_active(idx), pick = -1, count = 0;
	u32 len = str_len(who);

	if (!n) return "Nobody is kicked or banned.";
	if (!len) {
		if (n > 1) return "More than one is out: unban <number from 'bans', name, address or all>.";
		pick = 0;
	} else if (str_ieq_n(who, "all", 4)) {
		for (int k = 0; k < n; k++) g_ban[idx[k]].on = 0;
		log_msg("net: unbanned everyone (%d)", n);
		fmt(out, "%d player%s can come back.", n, n == 1 ? "" : "s");
		return out;
	} else if (len <= 2 && who[0] >= '1' && who[0] <= '9' && (len == 1 || (who[1] >= '0' && who[1] <= '9'))) {
		int k = len == 1 ? who[0] - '1' : (who[0] - '0') * 10 + who[1] - '1';
		if (k >= n) return "No such number: 'bans' lists them.";
		pick = k;
	} else {
		for (int k = 0; k < n && pick < 0; k++) {   /* the address, else the whole name, else a name it starts */
			const u8 *ip = (const u8 *)&g_ban[idx[k]].addr;
			char a[20];
			fmt(a, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
			if (str_len(a) == len && str_ieq_n(a, who, len)) pick = k;
			else if (str_len(g_ban[idx[k]].name) == len && str_ieq_n(g_ban[idx[k]].name, who, len)) pick = k;
		}
		if (pick < 0)
			for (int k = 0; k < n; k++)
				if (str_ieq_n(g_ban[idx[k]].name, who, len)) pick = k, count++;
		if (count > 1) return "More than one removed name starts with that: give more of it, or the number from 'bans'.";
		if (pick < 0) return "Nobody removed matches that ('bans' lists them).";
	}
	{
		int i = idx[pick];
		const u8 *ip = (const u8 *)&g_ban[i].addr;
		g_ban[i].on = 0;
		fmt(out, "%s (%d.%d.%d.%d) can come back.", g_ban[i].name[0] ? g_ban[i].name : "The player", ip[0], ip[1], ip[2], ip[3]);
		log_msg("net: unbanned %s", out);
	}
	return out;
}

const char *net_server_bans(char *out, u32 size)
{
	int idx[BANS], n = bans_active(idx);
	u32 now = GetTickCount(), used = 0;
	out[0] = 0;
	for (int k = 0; k < n; k++) {
		int i = idx[k];
		const u8 *ip = (const u8 *)&g_ban[i].addr;
		char one[200], left[32];
		if (g_ban[i].until) fmt(left, "%d min left", (int)(g_ban[i].until - now) / 60000 + 1);
		else str_cpy(left, sizeof left, "until the server closes");
		fmt(one, "%s%d. %s, %d.%d.%d.%d (%s): %s", used ? "\n" : "", k + 1, g_ban[i].name[0] ? g_ban[i].name : "?",
		    ip[0], ip[1], ip[2], ip[3], left, g_ban[i].note);
		if (used + str_len(one) + 1 >= size) break;
		str_cpy(out + used, size - used, one);
		used += str_len(one);
	}
	return out[0] ? out : "Nobody is kicked or banned.";
}

const char *net_server_start(void)
{
	if (g_mode != NET_HOST) return "Not hosting.";
	if (g_state != S_RUN || !g_warm) return "Only from the warm-up.";
	if (!ready_players()) return "Nobody is playing.";
	server_print("Starting the match.");
	host_go(0);
	return 0;
}

const char *net_server_warmup(void)
{
	if (g_mode != NET_HOST) return "Not hosting.";
	if (g_state == S_RUN && g_warm) return "The warm-up is on already.";
	if (g_state != S_RUN && g_state != S_OVER && g_state != S_LOST) return "Not now: no match is on.";
	server_print("Back to a warm-up.");
	host_go(1);
	return 0;
}

const char *net_server_status(char *out, u32 size)
{
	const char *map = custom_game_level_name(g_level), *folder = custom_game_level_folder(g_level);
	char limits[64], tl[24];
	u32 players, max, spect;
	int left = g_state == S_RUN && !g_warm ? players_time_left() : -1;

	info_counts(&players, &max, &spect);
	fmt(limits, "time limit %d min, score limit %d", g_time_limit, g_score_limit);
	if (left >= 0 && players_sudden_tick()) str_cpy(tl, sizeof tl, ", sudden death");
	else if (left >= 0) fmt(tl, ", %d:%02d left", left / 3600, left / 60 % 60);
	else tl[0] = 0;
	fmt(out, "\"%s\" on UDP port %d: %s (%s), %s%s; %d of %d players, %d watching; %s",
	    g_server_name, g_port, map ? map : "no map", folder ? folder : "-", state_text(), tl, players, max, spect, limits);
	if (g_motd[0] && str_len(out) + 12 + str_len(g_motd) < size) {
		str_cpy(out + str_len(out), size - str_len(out), "; MOTD: ");
		str_cpy(out + str_len(out), size - str_len(out), g_motd);
	}
	out[size - 1] = 0;
	return out;
}

void net_server_set_limits(int minutes, int score, int have_minutes, int have_score)
{
	char v[16];
	if (have_minutes) {
		fmt(v, "%d", minutes);
		WritePrivateProfileStringA("host", "time_limit", v, ini_path());
	}
	if (have_score) {
		fmt(v, "%d", score);
		WritePrivateProfileStringA("host", "score_limit", v, ini_path());
	}
	limits_next(minutes, score, have_minutes, have_score);   /* (from the next match: "Limits for the next match") */
	g_adm_dirty = 1;
}

void net_server_set_name(const char *name)
{
	str_cpy(g_server_name, sizeof g_server_name, name);
	ini_text_write("host", "name", g_server_name);
	g_adm_dirty = 1;
}

void net_server_set_max_players(u32 n)
{
	char v[16];
	g_max_players = n;
	fmt(v, "%d", n);
	WritePrivateProfileStringA("host", "max_players", v, ini_path());
	g_adm_dirty = 1;
}

void net_server_quit(void)
{
	log_msg("net: the dedicated server closes");
	lobby_goodbye();
	session_end("the server closed");
	ONgExitRequested = 1;
}

/* ---- Votes (protocol 23) ------------------------------------------------------------------ *
 * /callvote map <name>, /callvote kick <player> [reason], /callvote restart, resync, and scorelimit <points> and
 * timelimit <minutes> (2026-12-01: from the next match, "Limits for the next match"; the host's Arklite.ini
 * keeps its own) (chat.c), answered with Y / N, /vote yes / no or
 * the F1 Scoreboard's buttons (mp_board.c). The host runs every vote: a joiner's call and answers
 * reach it as chat messages to CHAT_VOTE (the chat resends them until they're acknowledged, so
 * each arrives once, in order); a call it refuses gets a server line back, to that player alone.
 * The state goes to every joiner in a PKT_VOTE every VOTE_SEND_MS, with that joiner's own answer.
 * Every PC says the start and the result in the chat and plays the sounds itself, from the state
 * it sees (vote_note), all three a console's own sounds (OniFoxed OT_Console.c; level0's SNDDs in
 * retail and AE): console_already_used as a vote starts (two loud buzzes no match plays: the
 * objective_prompt chime used up to 0.6.0 was easy to miss, 2026-11-16), console_activate (access
 * granted) when it passes, console_locked (a beep and a voice: "access denied") when it fails. Up to
 * 2026-11-19 the start played console_locked and a pass objective_complete, so a vote that passed
 * at once said "access denied". Votes are never game state: nothing goes into the inputs.
 *
 * Who votes (vote_eligible): the players in the game; not spectators, a dedicated server's own
 * player or a PC still joining. A call counts as its caller's Yes, and an answer can be changed
 * while the vote is on. It ends after VOTE_MS, or once every player answered; it passes when more
 * than half of the players answered Yes (yes * 2 > players, those still playing at the end; Quake
 * 3's rule). Up to 2026-11-19 half was enough, so with 2 players the caller's Yes alone passed it.
 * Its command follows VOTE_ACT_MS later.
 *
 * Player numbers (/players, /callvote kick <number>): pid_of gives each internet address the next
 * number when its first player comes (add_link, free_place), from 1, kept for as long as this PC
 * hosts; a listen host's own player is 1. Players at one address (one PC, one router, CGNAT) share
 * the number, so a kick by a number that means more than one of them asks for the name.
 *
 * A map change (map_change; also the dedicated server's console `map`) needs no new hosting: the
 * host's level reloads into its lobby with the map's folder put in the custom level's slot first
 * (level_load, g_next_folder), and the warm-up starts at once, alone, as after any hosting. Each
 * joiner hears it (PktVote.acted, three times) and reloads with g_dl_level set, and the folder put
 * in place first when it has one: the load asks the host for the map's file list, downloads the
 * files that differ (none when it has the same map) and mounts it, as for a host that went to
 * another map (2026-11-12). The host's lobby waits for the players who were there (CHANGE_WAIT_MS
 * at most) and starts the warm-up with all of them; one later joins it in progress. A joiner that missed every
 * word does the same VOTE_LATE_MS after the command was due; one that didn't is refused at the
 * lobby for the map, and that refusal starts the same download (map_download_start). */

#define VOTE_MS         (NET_VOTE_SECONDS * 1000)
#define VOTE_ACT_MS     3000
#define VOTE_SHOW_MS    4000         /* the result stays on screen this long (after the command) */
#define VOTE_SEND_MS    250
#define VOTE_LATE_MS    2000
#define VOTE_KICK_MIN   5
#define VOTE_ANSWER_SOUND "compass"  /* a short blip as someone answers (level0's SNDD, retail and AE) */

static struct {
	u32 id, state, kind;
	u32 ends, act_at, shown_to, last_send;
	int caller, acted;
	u32 final[3];              /* yes, no and players when it ended (the result shows them, not later counts) */
	u32 host_id;               /* the host's player's answer is for this vote... */
	int host_ans;              /* ...1 yes, 2 no */
	char caller_name[MP_NAME_MAX], subject[64], reason[64], folder[64];
	SOCKADDR_IN target;        /* kick: the player's PC */
} g_vote;
/* joiner: the host's vote as its last PKT_VOTE said, and this PC's answer on its way */
static PktVote g_vrx;
static u32 g_vrx_at, g_vrx_acted, g_vrx_cast_id;
static int g_vrx_cast;
/* every PC: the vote whose start and result the chat has said, and when the result came */
static u32 g_vn_id, g_vn_state, g_vn_result_at;
static int g_vn_y, g_vn_n;     /* Y and N were down */

static void vote_reset(void)
{
	u32 id = g_vote.id;
	memset(&g_vote, 0, sizeof g_vote);
	g_vote.id = id;            /* (the next one is still new to every PC) */
	memset(&g_vrx, 0, sizeof g_vrx);
	g_vrx_at = g_vrx_acted = g_vrx_cast_id = 0;
	g_vrx_cast = 0;
	g_vn_id = g_vn_state = g_vn_result_at = 0;
	g_next_folder[0] = 0;
	g_change_until = 0;
	vmaps_reset();
}

u32 net_player_id(int slot)
{
	if (slot < 0 || slot >= NPL) return 0;
	if (g_mode == NET_HOST) return slot == 0 ? g_pid_host : g_link[slot].used ? pid_of(ip_of(&g_link[slot].addr), 0) : 0;
	return g_mode == NET_JOIN ? g_slot_pid[slot] : 0;
}

/* host: player p may vote: one of the players in the game (the lobby's or the session's) */
static int vote_eligible(int p)
{
	if (g_mode != NET_HOST || p < 0 || p >= NPL || watches(p)) return 0;   /* spectators; a dedicated server's own */
	if (p == 0) return !players_spectate_wanted();
	if (!g_link[p].used || gone(p)) return 0;
	return g_state == S_LOBBY || !(g_link[p].waiting || g_link[p].rejoin || g_link[p].joining);
}

static int vote_answer(int p)
{
	if (p == 0) return g_vote.host_id == g_vote.id ? g_vote.host_ans : 0;
	return p > 0 && p < NPL && g_link[p].used && g_link[p].vote_id == g_vote.id ? g_link[p].vote_ans : 0;
}

static void vote_count(u32 *yes, u32 *no, u32 *voters)
{
	*yes = *no = *voters = 0;
	for (int p = 0; p < NPL; p++) {
		int a;
		if (!vote_eligible(p)) continue;
		(*voters)++;
		a = vote_answer(p);
		*yes += a == 1;
		*no += a == 2;
	}
}

/* A limit vote's number (its subject) */
static int vote_number(const char *s)
{
	int v = 0, neg = *s == '-';
	for (s += neg; *s >= '0' && *s <= '9'; s++) v = v * 10 + (*s - '0');
	return neg ? -v : v;
}

/* /callvote scorelimit and timelimit's number: lo..hi, nothing after it but spaces; 0: not one */
static int vote_parse_number(const char *s, int lo, int hi, int *v)
{
	int n = 0, neg = *s == '-';
	if (neg) s++;
	if (*s < '0' || *s > '9') return 0;
	*v = 0;
	while (*s >= '0' && *s <= '9' && n++ < 4) *v = *v * 10 + (*s++ - '0');
	if (neg) *v = -*v;
	while (*s == ' ') s++;
	return !*s && *v >= lo && *v <= hi;
}

/* "change the map to X" / "kick X (reason)" / "restart from a warm-up" (the scoreboard and the HUD too) */
static void vote_what(char *out, u32 size, u32 kind, const char *subject, const char *reason)
{
	char t[200];
	int v = vote_number(subject);
	if (kind == NET_VOTE_SCORE && !v) str_cpy(t, sizeof t, "remove the score limit, from the next match");
	else if (kind == NET_VOTE_SCORE) fmt(t, v < 0 ? "set the score limit to %d (by suicides), from the next match" : "set the score limit to %d, from the next match", v);
	else if (kind == NET_VOTE_TIME && !v) str_cpy(t, sizeof t, "remove the time limit, from the next match");
	else if (kind == NET_VOTE_TIME) fmt(t, v == 1 ? "set the time limit to %d minute, from the next match" : "set the time limit to %d minutes, from the next match", v);
	else if (kind == NET_VOTE_MAP) fmt(t, "change the map to %s", subject);
	else if (kind == NET_VOTE_RESTART) str_cpy(t, sizeof t, "restart from a warm-up (everyone reloads, in sync)");
	else if (kind == NET_VOTE_RESYNC) str_cpy(t, sizeof t, "resync (everyone goes back to the last checkpoint in sync)");
	else if (reason[0]) fmt(t, "kick %s (%s)", subject, reason);
	else fmt(t, "kick %s", subject);
	str_cpy(out, size, t);
}

/* Every PC: the vote's start and result in the chat, with their sounds, once each */
static void vote_note(u32 id, u32 state, u32 kind, const char *caller, const char *subject, const char *reason)
{
	char what[160], t[CHAT_MAX + 200];

	if (!id || state == NET_VOTE_NONE || state > NET_VOTE_FAILED) return;
	if (id != g_vn_id) {
		g_vn_id = id;
		g_vn_state = NET_VOTE_NONE;
		g_vn_result_at = 0;
	}
	if (state == g_vn_state) return;
	if (state != NET_VOTE_OPEN && g_vn_state != NET_VOTE_OPEN) {   /* the result of a vote never seen: not news here */
		g_vn_state = state;
		return;
	}
	vote_what(what, sizeof what, kind, subject, reason);
	if (state == NET_VOTE_OPEN) {
		fmt(t, "%s called a vote: %s. %s: yes, %s: no", caller, what, ak_text(AK_VOTE_YES), ak_text(AK_VOTE_NO));
		mp_sound("console_already_used");
	} else {
		fmt(t, state == NET_VOTE_PASSED ? "Vote passed: %s" : "Vote failed: %s", what);
		mp_sound(state == NET_VOTE_PASSED ? "console_activate" : "console_locked");
		g_vn_result_at = GetTickCount() | 1;
	}
	t[CHAT_MAX - 1] = 0;
	chat_server(t);
	g_vn_state = state;
}

static void vote_send(int l, u32 now)
{
	PktVote p;
	memset(&p, 0, sizeof p);
	head(&p.h, PKT_VOTE);
	p.id = g_vote.id;
	p.state = g_vote.state;
	p.kind = g_vote.kind;
	p.acted = g_vote.acted;
	vote_count(&p.yes, &p.no, &p.voters);
	if (g_vote.state != NET_VOTE_OPEN) p.yes = g_vote.final[0], p.no = g_vote.final[1], p.voters = g_vote.final[2];
	if (g_vote.state == NET_VOTE_OPEN) p.ms_left = (int)(g_vote.ends - now) > 0 ? g_vote.ends - now : 0;
	else if (g_vote.state == NET_VOTE_PASSED && !g_vote.acted) p.ms_left = (int)(g_vote.act_at - now) > 0 ? g_vote.act_at - now : 0;
	p.mine = (u32)vote_answer(l);
	p.may = (u32)vote_eligible(l);
	str_cpy(p.caller, sizeof p.caller, g_vote.caller_name);
	str_cpy(p.subject, sizeof p.subject, g_vote.subject);
	str_cpy(p.reason, sizeof p.reason, g_vote.reason);
	str_cpy(p.folder, sizeof p.folder, g_vote.folder);
	send_link(l, &p, sizeof p);
}

static void vote_send_all(void)
{
	u32 now = GetTickCount();
	for (int l = 1; l < NPL; l++)
		if (g_link[l].used && !gone(l)) vote_send(l, now);
	g_vote.last_send = now;
}

/* host: what's wrong with changing to the map `what` names; 0: folder and name filled */
static const char *vote_check_map(const char *what, char *folder, char *name)
{
	static char why[CHAT_MAX];
	char t[512], other[96], full[96];
	const char *cur = custom_game_level_folder(g_level);
	int spawns = 0, r;

	if (!*what) return "Usage: /callvote map <the map's folder or name>";
	if (!cur) return "Map votes need the game to be on a CustomLevels map.";
	r = custom_game_find_map(what, folder, 64, full, sizeof full, other, sizeof other, &spawns);
	str_cpy(name, 64, full);
	if (!r) fmt(t, "The server has no map called %s.", what);
	else if (r < 0) fmt(t, "More than one map fits %s (%s, %s): type more of it.", what, full, other);
	else if (spawns < 2) fmt(t, "%s isn't a multiplayer map (%d player spawn point%s).", full, spawns, spawns == 1 ? "" : "s");
	else if (str_len(cur) == str_len(folder) && str_ieq_n(cur, folder, str_len(folder))) fmt(t, "%s is the map already.", full);
	else if ((u32)spawns + (g_dedicated != 0) < places_taken())   /* (a dedicated server's own uses Konoko's placement) */
		fmt(t, "%s has room for %d players; %d are here.", full, spawns, places_taken() - (g_dedicated != 0));
	else return 0;
	str_cpy(why, sizeof why, t);
	return why;
}

/* host: a player present to be named (the host's own, a joiner not gone) */
static int vote_present(int p)
{
	if (p == 0) return !g_dedicated;
	return p > 0 && p < NPL && g_link[p].used && !gone(p);
}

/* host: whom "/callvote kick <args>" means: a number from /players, else the longest present player's
 * name the text starts with, else the one name that starts with its first word; *reason: the rest */
static const char *vote_check_kick(int caller, const char *args, int *target, const char **reason)
{
	static char why[CHAT_MAX];
	int best = -1, best_len = 0, found = -1, count = 0, e = 0, digits = 1;
	u32 id = 0;

	if (!*args) return "Usage: /callvote kick <player's name, or number from /players> [reason]";
	while (args[e] && args[e] != ' ') {
		digits &= args[e] >= '0' && args[e] <= '9';
		if (digits) id = id * 10 + (u32)(args[e] - '0');
		e++;
	}
	if (digits && e <= 4) {   /* a number: the players at that address */
		*reason = skip_space(args + e);
		if (id && id == g_pid_host) return "The host can't be kicked.";
		for (int l = 1; l < NPL; l++)
			if (vote_present(l) && id && pid_of(ip_of(&g_link[l].addr), 0) == id) found = l, count++;
		if (!count) fmt(why, "Nobody here has the number %d (/players lists them).", id);
		else if (count > 1) fmt(why, "Number %d is %d players at one internet address: /callvote kick <name> instead.", id, count);
		if (count != 1) return why;
		*target = found;
	} else {
		for (int p = 0; p < NPL; p++) {
			const char *nm = mp_name(p);
			int k = (int)str_len(nm);
			if (!vote_present(p) || !k) continue;
			if (k > best_len && str_ieq_n(args, nm, (u32)k) && (args[k] == ' ' || !args[k])) best = p, best_len = k;
		}
		if (best >= 0) {
			*target = best;
			*reason = skip_space(args + best_len);
		} else {
			for (int p = 0; p < NPL; p++)
				if (vote_present(p) && mp_name(p)[0] && str_ieq_n(mp_name(p), args, (u32)e)) found = p, count++;
			if (count > 1) return "More than one player's name starts with that: type more of it, or the number from /players.";
			if (!count) return "No player here has that name (/players lists them).";
			*target = found;
			*reason = skip_space(args + e);
		}
	}
	if (*target == 0) return "The host can't be kicked.";
	if (*target == caller) return "You can't vote to kick yourself.";
	return 0;
}

/* host: /callvote restart (and its command): a match or a warm-up running, or a match's end */
static int restart_possible(void) { return g_mode == NET_HOST && (g_state == S_RUN || g_state == S_OVER || g_state == S_LOST); }

/* A vote's three rows on every screen, the F1 screen's and the HUD's (user, 2026-12-01): "Vote now:", "Vote passed" or
 * "Vote failed"; what it's about (open: with what it is now, "Score limit to 7 (now 20)"; passed: what changed); the
 * count while it's open ("Yes:2 No:0"), "" once it ended */
void net_vote_rows(const NetVote *v, char *row1, char *row2, char *row3, u32 size)
{
	int n = vote_number(v->subject), open = v->state == NET_VOTE_OPEN, passed = v->state == NET_VOTE_PASSED;
	char was[128], val[48];   /* (was: " (now " and a level.ini name of up to 95 bytes) */

	str_cpy(row1, size, open ? "Vote now:" : passed ? "Vote passed" : "Vote failed");
	row3[0] = 0;
	if (open) fmt(row3, "Yes:%d No:%d", v->yes, v->no);
	was[0] = 0;
	if (v->kind == NET_VOTE_SCORE || v->kind == NET_VOTE_TIME) {
		int time = v->kind == NET_VOTE_TIME, now = time ? (int)g_time_limit : g_score_limit;
		const char *what = time ? "Time limit" : "Score limit";
		if (!n) str_cpy(val, sizeof val, "none");
		else fmt(val, time ? "%d min" : "%d", n);
		if (open) {
			if (!now) fmt(was, " (now none)");
			else fmt(was, time ? " (now %d min)" : " (now %d)", now);
		}
		if (passed && !n) fmt(row2, "%s removed", what);
		else if (passed) fmt(row2, "%s changed to %s", what, val);
		else fmt(row2, "%s to %s%s", what, val, was);
	} else if (v->kind == NET_VOTE_MAP) {
		const char *cur = custom_game_level_name(g_level);
		if (open && cur) fmt(was, " (now %s)", cur);
		if (passed) fmt(row2, "Map changed to %s", v->subject);
		else fmt(row2, "Map to %s%s", v->subject, was);
	} else if (v->kind == NET_VOTE_RESTART) {
		str_cpy(row2, size, passed ? "Restarting match" : "Restart match");
	} else if (v->kind == NET_VOTE_RESYNC) {
		str_cpy(row2, size, passed ? "Resyncing" : "Resync");
	} else if (passed) {
		fmt(row2, "%s kicked", v->subject);
	} else if (v->reason[0]) {
		fmt(row2, "Kick %s (%s)", v->subject, v->reason);
	} else {
		fmt(row2, "Kick %s", v->subject);
	}
	row2[size - 1] = 0;
}

/* host: player p calls a vote ("map <name>" / "kick <player> [reason]" / "restart" / "resync" / "scorelimit <points>" /
 * "timelimit <minutes>"); 0, or why not */
static const char *vote_call(int p, const char *text)
{
	char kind[16], folder[64], name[64], what[160];
	const char *args = skip_space(text), *err, *reason = "";
	u32 n = 0, k;
	int target = -1;

	while (args[n] && args[n] != ' ' && n < sizeof kind - 1) kind[n] = args[n], n++;
	kind[n] = 0;
	while (args[n] && args[n] != ' ') n++;
	args = skip_space(args + n);
	if (g_vote.state == NET_VOTE_OPEN) return "A vote is on already: answer it with Y or N.";
	if (g_vote.state == NET_VOTE_PASSED && !g_vote.acted) return "The last vote passed: its command comes first.";
	if (!vote_eligible(p)) return "Only players can call a vote, not spectators.";
	if (str_len(kind) == 3 && str_ieq_n(kind, "map", 3)) {
		if ((err = vote_check_map(args, folder, name))) return err;
		k = NET_VOTE_MAP;
	} else if (str_len(kind) == 4 && str_ieq_n(kind, "kick", 4)) {
		if ((err = vote_check_kick(p, args, &target, &reason))) return err;
		k = NET_VOTE_KICK;
		str_cpy(name, sizeof name, mp_name(target));
		folder[0] = 0;
	} else if (str_len(kind) == 7 && str_ieq_n(kind, "restart", 7)) {
		if (!restart_possible()) return "Not now: no match or warm-up is on.";
		k = NET_VOTE_RESTART;
		name[0] = folder[0] = 0;
	} else if (str_len(kind) == 6 && str_ieq_n(kind, "resync", 6)) {
		if ((err = rs_refusal())) return err;
		k = NET_VOTE_RESYNC;
		name[0] = folder[0] = 0;
	} else if (str_len(kind) == 10 && str_ieq_n(kind, "scorelimit", 10)) {   /* (the Host dialog's range) */
		int v;
		if (!vote_parse_number(args, -NET_SCORE_LIMIT_MAX, NET_SCORE_LIMIT_MAX, &v))
			return "Usage: /callvote scorelimit <points, -999 to 999; 0: none; below 0: by suicides>";
		if (v == next_score_limit()) return v ? "That's the score limit already." : "There's no score limit already.";
		k = NET_VOTE_SCORE;
		fmt(name, "%d", v);
		folder[0] = 0;
	} else if (str_len(kind) == 9 && str_ieq_n(kind, "timelimit", 9)) {
		int v;
		if (!vote_parse_number(args, 0, NET_TIME_LIMIT_MAX, &v)) return "Usage: /callvote timelimit <minutes, 0 to 999; 0: none>";
		if (v == next_time_limit()) return v ? "That's the time limit already." : "There's no time limit already.";
		k = NET_VOTE_TIME;
		fmt(name, "%d", v);
		folder[0] = 0;
	} else {
		return "Usage: /callvote map <map>, kick <player> [reason], restart, resync, scorelimit <points> or timelimit <minutes>";
	}
	g_vote.id = g_vote.id ? g_vote.id + 1 : (GetTickCount() * 2654435761u ^ g_server_id) | 1;
	if (!g_vote.id) g_vote.id = 1;
	g_vote.state = NET_VOTE_OPEN;
	g_vote.kind = k;
	g_vote.ends = GetTickCount() + VOTE_MS;
	g_vote.acted = 0;
	g_vote.caller = p;
	str_cpy(g_vote.caller_name, sizeof g_vote.caller_name, mp_name(p));
	str_cpy(g_vote.subject, sizeof g_vote.subject, name);
	str_cpy(g_vote.reason, sizeof g_vote.reason, reason);
	clean_text(g_vote.reason, sizeof g_vote.reason);
	str_cpy(g_vote.folder, sizeof g_vote.folder, folder);
	memset(&g_vote.target, 0, sizeof g_vote.target);
	if (target > 0) g_vote.target = g_link[target].addr;
	if (p == 0) g_vote.host_id = g_vote.id, g_vote.host_ans = 1;   /* the caller's Yes */
	else g_link[p].vote_id = g_vote.id, g_link[p].vote_ans = 1;
	vote_what(what, sizeof what, k, g_vote.subject, g_vote.reason);
	log_msg("net: %s (player %d) called a vote: %s", g_vote.caller_name, p + 1, what);
	vote_note(g_vote.id, g_vote.state, g_vote.kind, g_vote.caller_name, g_vote.subject, g_vote.reason);
	vote_send_all();
	return 0;
}

/* host: player p answers vote id */
static const char *vote_cast(int p, u32 id, int yes)
{
	if (g_vote.state != NET_VOTE_OPEN || id != g_vote.id) return "No vote is on.";
	if (!vote_eligible(p)) return "Only players vote, not spectators.";
	if (p == 0) g_vote.host_id = id, g_vote.host_ans = yes ? 1 : 2;
	else g_link[p].vote_id = id, g_link[p].vote_ans = yes ? 1 : 2;
	log_msg("net: %s (player %d) voted %s", mp_name(p), p + 1, yes ? "yes" : "no");
	g_vote.last_send = 0;   /* the new count at once */
	return 0;
}

/* host: a joiner's chat message to CHAT_VOTE: "call <what>", "yes <id>" or "no <id>" */
static void vote_message(int l, const char *text)
{
	const char *err = "?";
	u32 id = 0;
	int yes = str_ieq_n(text, "yes ", 4);

	if (str_ieq_n(text, "call ", 5)) {
		err = vote_call(l, text + 5);
	} else if (yes || str_ieq_n(text, "no ", 3)) {
		for (const char *s = skip_space(text + (yes ? 4 : 3)); *s >= '0' && *s <= '9'; s++) id = id * 10 + (u32)(*s - '0');
		err = vote_cast(l, id, yes);
	}
	if (err && chat_link(l)) chat_queue(l, CHAT_SERVER, CHAT_ALL, err);   /* to that player alone */
}

/* host: the voted map in place of this one, without hosting again (see above) */
static void map_change(const char *folder, const char *name)
{
	if (!custom_game_level_dir(g_level)) return;
	log_msg("net: the map changes to %s (CustomLevels\\%s): reloading level %d into the lobby", name, folder, g_level);
	if (g_dedicated) server_print("Changing the map to %s.", name);
	str_cpy(g_vote.folder, sizeof g_vote.folder, folder);
	g_vote.acted = 1;
	for (int i = 0; i < 3; i++) vote_send_all();   /* every joiner reloads too (each gets the map if it must) */
	str_cpy(g_next_folder, sizeof g_next_folder, folder);
	g_change_players = places_taken();   /* (the server's own place included, as lobby_players counts it) */
	g_change_until = (GetTickCount() + CHANGE_WAIT_MS) | 1;
	g_quiet_end = 1;   /* no goodbye: nobody leaves */
	session_end("the map changes");
	g_quiet_end = 0;
	g_match_pending = 0;
	g_countdown_end = 0;
	g_load_step = "Changing the map";
	reload_level(g_level, 0);
}

/* host: a passed vote's command */
static void vote_act(void)
{
	if (g_vote.kind == NET_VOTE_MAP) {
		map_change(g_vote.folder, g_vote.subject);
		return;
	}
	if (g_vote.kind == NET_VOTE_RESTART) {   /* every PC reloads into a new warm-up: new seeds, the level-start state compared */
		g_vote.acted = 1;
		vote_send_all();
		if (!restart_possible()) {
			log_msg("net: the voted restart can't happen now: no match or warm-up is on");
			return;
		}
		log_msg("net: the vote restarts the %s: everyone reloads into a warm-up", g_warm ? "warm-up" : "match");
		if (g_dedicated) server_print("Restarting from a warm-up (voted).");
		host_go(1);
		return;
	}
	if (g_vote.kind == NET_VOTE_RESYNC) {   /* every PC back to the last checkpoint in sync ("Resync") */
		const char *err;
		g_vote.acted = 1;
		vote_send_all();
		if ((err = rs_refusal())) {   /* (things changed in the vote's 30 s): said to everyone */
			log_msg("net: the voted resync can't happen now: %s", err);
			chat_server(err);
			for (int o = 1; o < NPL; o++)
				if (chat_link(o) && !gone(o)) chat_queue(o, CHAT_SERVER, CHAT_ALL, err);
			return;
		}
		rs_start();
		return;
	}
	if (g_vote.kind == NET_VOTE_SCORE || g_vote.kind == NET_VOTE_TIME) {   /* from the next match */
		int v = vote_number(g_vote.subject), time = g_vote.kind == NET_VOTE_TIME;
		g_vote.acted = 1;
		vote_send_all();
		log_msg("net: the vote sets the %s limit to %d", time ? "time" : "score", v);
		if (g_dedicated) server_print(time ? "Time limit: %d minutes, from the next match (voted)." : "Score limit: %d, from the next match (voted).", v);
		limits_next(v, v, time, !time);
		return;
	}
	g_vote.acted = 1;
	{
		int l = link_of(&g_vote.target);
		if (l > 0 && !gone(l)) kick_link(l, VOTE_KICK_MIN, g_vote.reason, 1);
		else log_msg("net: %s left before the vote's kick", g_vote.subject);
	}
	vote_send_all();
}

/* joiner: the host changes the map: this PC reloads too, getting the map from the host (not when
 * it's on that map already: it came after the change) */
static void joiner_change_map(const char *folder)
{
	char f[64];
	const char *cur = custom_game_level_folder(g_level);

	str_cpy(f, sizeof f, folder);
	if (cur && str_len(cur) == str_len(f) && str_ieq_n(cur, f, str_len(f))) return;
	if (!folder_name_ok(f) || !custom_game_level_dir(g_level)) {
		log_msg("net: the host changes the map to \"%s\": not a folder name, or this PC isn't on a custom map", f);
		return;
	}
	log_msg("net: the host changes the map to CustomLevels\\%s: reloading level %d, getting the map from the host", f, g_level);
	if (custom_game_has_folder(f)) str_cpy(g_next_folder, sizeof g_next_folder, f);   /* the host's version decides */
	g_dl_level = g_level;
	g_dl_declined = 0;
	g_over_lost = 1;
	g_quiet_end = 1;
	session_end("the host changes the map");
	g_quiet_end = 0;
	g_match_pending = 0;
	g_go_taken = g_cu_failed = 0;   /* the host's new session numbers aren't repeats */
	g_cover_pending = 1;            /* one loading popup until this PC is in the warm-up */
	g_load_step = "Changing the map";
	reload_level(g_level, 0);
}

static void vote_received(const u8 *buf, u32 n)
{
	PktVote v;

	memcpy(&v, buf, sizeof v);
	v.caller[sizeof v.caller - 1] = v.subject[sizeof v.subject - 1] = v.reason[sizeof v.reason - 1] = 0;
	v.folder[sizeof v.folder - 1] = 0;
	clean_text(v.caller, sizeof v.caller);
	clean_text(v.subject, sizeof v.subject);
	clean_text(v.reason, sizeof v.reason);
	if (!v.id || v.state > NET_VOTE_FAILED || v.ms_left > 2 * VOTE_MS) return;
	g_vrx = v;
	g_vrx_at = GetTickCount();
	vote_note(v.id, v.state, v.kind, v.caller, v.subject, v.reason);
	if (v.kind == NET_VOTE_MAP && v.state == NET_VOTE_PASSED && v.acted && g_vrx_acted != v.id) {
		g_vrx_acted = v.id;
		joiner_change_map(v.folder);
	}
}

/* Every frame: the host's vote ends and its command; a joiner whose host went quiet changes
 * the map itself. 1: the level is being reloaded. */
static int vote_frame(u32 now)
{
	u32 yes, no, voters;

	/* Every PC: a player answered (a Yes or a No more than the last state said): a short blip, not for the
	 * caller's own Yes, which came with the vote (user, 2026-11-16) */
	{
		static u32 heard_id;
		static int heard_yes, heard_no;
		NetVote v;
		if (net_vote(&v) && v.state == NET_VOTE_OPEN && g_vn_id) {
			if (heard_id != g_vn_id) heard_id = g_vn_id;
			else if (v.yes > heard_yes || v.no > heard_no) mp_sound(VOTE_ANSWER_SOUND);
			heard_yes = v.yes;
			heard_no = v.no;
		}
	}

	if (g_mode == NET_JOIN) {
		if (g_vrx.id && g_vrx.kind == NET_VOTE_MAP && g_vrx.state == NET_VOTE_PASSED && g_vrx_acted != g_vrx.id &&
		    g_vn_id == g_vrx.id && (int)(now - g_vrx_at) > (int)g_vrx.ms_left + VOTE_LATE_MS) {
			log_msg("net: no word from the host since its map vote passed: changing the map here too");
			g_vrx_acted = g_vrx.id;
			joiner_change_map(g_vrx.folder);
			return 1;
		}
		return 0;
	}
	if (g_mode != NET_HOST || !g_vote.id) return 0;
	if (g_vote.state == NET_VOTE_OPEN) {
		vote_count(&yes, &no, &voters);
		if ((int)(now - g_vote.ends) >= 0 || yes + no >= voters) {
			int pass = voters && yes * 2 > voters, toss = yes == no && voters > 2;
			char what[160];
			/* a tie: a coin, said nowhere; never with 2 players, who need a majority: both (user, 2026-12-01) */
			if (toss) pass = ((GetTickCount() * 2654435761u) ^ g_vote.id) >> 16 & 1;
			g_vote.final[0] = yes, g_vote.final[1] = no, g_vote.final[2] = voters;
			g_vote.state = pass ? NET_VOTE_PASSED : NET_VOTE_FAILED;
			g_vote.act_at = now + VOTE_ACT_MS;
			g_vote.shown_to = now + (pass ? VOTE_ACT_MS : 0) + VOTE_SHOW_MS;
			g_vote.last_send = 0;
			vote_what(what, sizeof what, g_vote.kind, g_vote.subject, g_vote.reason);
			log_msg("net: the vote to %s %s: %d yes, %d no, %d player%s%s", what, pass ? "passed" : "failed", yes, no, voters,
			        voters == 1 ? "" : "s", toss ? " (a tie: the coin said so)" : "");
			vote_note(g_vote.id, g_vote.state, g_vote.kind, g_vote.caller_name, g_vote.subject, g_vote.reason);
		}
	}
	if (g_vote.state == NET_VOTE_PASSED && !g_vote.acted && (int)(now - g_vote.act_at) >= 0) {
		vote_act();
		return g_state == S_IDLE;
	}
	if ((g_vote.state == NET_VOTE_OPEN || (int)(now - g_vote.shown_to) < 0) && now - g_vote.last_send >= VOTE_SEND_MS)
		vote_send_all();
	return 0;
}

/* Y and N answer the vote, while this window has the keyboard and nothing else takes the keys */
static void vote_keys(void)
{
	int ctrl = dev_mode_ctrl();   /* (developer mode: Ctrl+Shift/Alt+Y and +N are its keys) */
	int y = !ctrl && (GetAsyncKeyState((int)ak_vk(AK_VOTE_YES)) & 0x8000) != 0, n = !ctrl && (GetAsyncKeyState((int)ak_vk(AK_VOTE_NO)) & 0x8000) != 0;
	int yes = y && !g_vn_y, no = n && !g_vn_n;
	NetVote v;

	g_vn_y = y;
	g_vn_n = n;
	if (!(yes || no) || (yes && no)) return;
	if (!focused() || chat_blocking() || live_menu_open() || char_menu_open() || fx_menu_open() || music_menu_open() || mp_name_editing() ||
	    server_running()) return;
	if (!net_vote(&v) || v.state != NET_VOTE_OPEN || !v.may || v.mine == (yes ? 1 : 2)) return;
	net_vote_cast(yes);
}

int net_vote(NetVote *v)
{
	u32 now = GetTickCount(), yes, no, voters;

	memset(v, 0, sizeof *v);
	if (g_mode == NET_HOST) {
		if (!g_vote.id || g_vote.state == NET_VOTE_NONE) return 0;
		if (g_vote.state != NET_VOTE_OPEN && (int)(now - g_vote.shown_to) >= 0) return 0;
		vote_count(&yes, &no, &voters);
		if (g_vote.state != NET_VOTE_OPEN) yes = g_vote.final[0], no = g_vote.final[1], voters = g_vote.final[2];
		v->yes = (int)yes, v->no = (int)no, v->voters = (int)voters;
		v->state = (int)g_vote.state;
		v->kind = (int)g_vote.kind;
		if (g_vote.state == NET_VOTE_OPEN) v->ms_left = (int)(g_vote.ends - now) > 0 ? (int)(g_vote.ends - now) : 0;
		else if (!g_vote.acted) v->ms_left = (int)(g_vote.act_at - now) > 0 ? (int)(g_vote.act_at - now) : 0;
		v->mine = vote_answer(0);
		v->may = vote_eligible(0);
		str_cpy(v->caller, sizeof v->caller, g_vote.caller_name);
		str_cpy(v->subject, sizeof v->subject, g_vote.subject);
		str_cpy(v->reason, sizeof v->reason, g_vote.reason);
		return 1;
	}
	if (g_mode != NET_JOIN || !g_vrx.id) return 0;
	{
		int age = (int)(now - g_vrx_at), left = (int)g_vrx.ms_left - age;
		if (g_vrx.state == NET_VOTE_OPEN) {
			if (left < -VOTE_LATE_MS) return 0;   /* the host went quiet */
		} else if (g_vn_id != g_vrx.id || g_vn_state != g_vrx.state || !g_vn_result_at ||
		           (int)(now - g_vn_result_at) >= (g_vrx.state == NET_VOTE_PASSED ? VOTE_ACT_MS : 0) + VOTE_SHOW_MS) {
			return 0;
		}
		v->ms_left = left > 0 ? left : 0;
	}
	v->state = (int)g_vrx.state;
	v->kind = (int)g_vrx.kind;
	v->yes = (int)g_vrx.yes, v->no = (int)g_vrx.no, v->voters = (int)g_vrx.voters;
	v->mine = g_vrx_cast_id == g_vrx.id && g_vrx_cast ? g_vrx_cast : (int)g_vrx.mine;
	v->may = g_vrx.may != 0;
	str_cpy(v->caller, sizeof v->caller, g_vrx.caller);
	str_cpy(v->subject, sizeof v->subject, g_vrx.subject);
	str_cpy(v->reason, sizeof v->reason, g_vrx.reason);
	return 1;
}

const char *net_vote_call(const char *args)
{
	char t[CHAT_MAX];

	if (g_mode == NET_OFF || !ONgGameState) return "Votes are for network games.";
	if (g_mode == NET_HOST) return vote_call(0, args);
	if (!chat_link(0)) return "The host isn't answering: no vote now.";
	if (g_vrx.state == NET_VOTE_OPEN && net_vote(&(NetVote){ 0 })) return "A vote is on already: answer it with Y or N.";
	if (players_spectate_wanted()) return "Only players can call a vote, not spectators.";
	fmt(t, "call ");
	str_cpy(t + 5, sizeof t - 5, args);
	chat_queue(0, (u32)g_slot, CHAT_VOTE, t);   /* the host says it to everyone, or why not to this PC */
	return 0;
}

const char *net_vote_cast(int yes)
{
	char t[32];
	NetVote v;

	if (g_mode == NET_HOST) return vote_cast(0, g_vote.id, yes);
	if (g_mode != NET_JOIN || !net_vote(&v) || v.state != NET_VOTE_OPEN) return "No vote is on.";
	if (!v.may) return "Only players vote, not spectators.";
	if (!chat_link(0)) return "The host isn't answering.";
	fmt(t, "%s %u", yes ? "yes" : "no", g_vrx.id);
	chat_queue(0, (u32)g_slot, CHAT_VOTE, t);
	g_vrx_cast_id = g_vrx.id;
	g_vrx_cast = yes ? 1 : 2;
	return 0;
}

/* ---- Map list for votes (protocol 36) ------------------------------------------------------ *
 * The F1 screen's Call Vote page lists the host's multiplayer maps (custom_game_mp_maps: the CustomLevels
 * maps with 2 or more player spawns, looked for on a thread), and a double click calls /callvote map for one.
 * The host reads its own list. A joiner asks the host for it a page at a time (PKT_VMAPS_REQ: the first one
 * it lacks, again every VMAPS_ASK_MS until it comes) and the host answers each with up to VMAPS_PAGE of them
 * (PKT_VMAPS; total VMAPS_LOOKING while it's still looking). Every F1 screen asks for the first page again
 * (net_vote_maps_refresh): a list whose serial changed is fetched again from the top, else it stays. */
#define VMAPS_ASK_MS 250
static NetMapEntry g_vm[NET_VOTE_MAPS_MAX];
static u32 g_vm_total = VMAPS_LOOKING, g_vm_have, g_vm_serial, g_vm_asked;
static int g_vm_check;                 /* the F1 screen opened: is the list still the host's? */
/* joiner: the game's info for the F1 screen's Server Info page (see "Server info in a game") */
static NetServerInfo g_ginfo;
static u32 g_ginfo_at, g_ginfo_asked;

static void vmaps_reset(void)
{
	g_vm_total = VMAPS_LOOKING;
	g_vm_have = g_vm_serial = g_vm_asked = 0;
	g_vm_check = 0;
	g_ginfo_at = g_ginfo_asked = 0;
}

/* host: a joiner's question */
static void vmaps_serve(int l, const PktVMapsReq *q)
{
	const NetMapEntry *maps;
	PktVMaps p;
	u32 serial;
	int n = custom_game_mp_maps(&maps, &serial, q->first == 0);   /* (from the top: looked for again when it's old) */

	memset(&p, 0, sizeof p);
	head(&p.h, PKT_VMAPS);
	p.serial = serial;
	p.first = q->first;
	p.total = n < 0 ? VMAPS_LOOKING : (u32)n;
	for (u32 i = q->first; n >= 0 && i < (u32)n && p.count < VMAPS_PAGE; i++) p.e[p.count++] = maps[i];
	send_link(l, &p, sizeof p);
}

/* joiner: the host's answer */
static void vmaps_received(const PktVMaps *p)
{
	if (p->total == VMAPS_LOOKING) return;   /* (asked again) */
	if (p->total > NET_VOTE_MAPS_MAX || p->count > VMAPS_PAGE || p->first > p->total || p->count > p->total - p->first) return;
	if (g_vm_check && p->first == 0) {   /* a new F1 screen: the list again only if it changed */
		g_vm_check = 0;
		if (p->serial == g_vm_serial && p->total == g_vm_total && g_vm_have >= g_vm_total) return;
		g_vm_serial = p->serial;
		g_vm_total = p->total;
		g_vm_have = 0;
	} else if (p->serial != g_vm_serial || p->total != g_vm_total) {   /* another list: from the top */
		g_vm_serial = p->serial;
		g_vm_total = p->total;
		g_vm_have = 0;
		if (p->first) {
			g_vm_asked = 0;
			return;
		}
	}
	if (p->first != g_vm_have) return;
	for (u32 i = 0; i < p->count && g_vm_have < g_vm_total; i++) {
		NetMapEntry *e = &g_vm[g_vm_have++];
		*e = p->e[i];
		e->folder[sizeof e->folder - 1] = e->name[sizeof e->name - 1] = 0;
		for (char *c = e->folder; *c; c++)   /* (the folder goes back to the host as it is: /callvote map <folder>) */
			if ((u8)*c < 0x20) *c = '?';
		clean_text(e->name, sizeof e->name);
	}
	if (g_vm_have >= g_vm_total) log_msg("net: the host's map list for votes: %u maps", g_vm_total);
	g_vm_asked = 0;   /* the next page at once */
}

int net_vote_maps(const NetMapEntry **maps)
{
	u32 now = GetTickCount(), want;
	int complete;

	if (g_mode == NET_HOST) {
		u32 serial;
		return custom_game_mp_maps(maps, &serial, 0);
	}
	*maps = g_vm;
	if (g_mode != NET_JOIN) return 0;
	complete = g_vm_total != VMAPS_LOOKING && g_vm_have >= g_vm_total;
	want = !complete ? g_vm_have : g_vm_check ? 0 : 0xffffffffu;
	if (want != 0xffffffffu && g_state != S_IDLE && (!g_vm_asked || now - g_vm_asked >= VMAPS_ASK_MS)) {
		PktVMapsReq q;
		memset(&q, 0, sizeof q);
		head(&q.h, PKT_VMAPS_REQ);
		q.first = want;
		q.serial = g_vm_serial;
		send_to_host(&q, sizeof q);
		g_vm_asked = now | 1;
	}
	return complete ? (int)g_vm_total : -1;
}

void net_vote_maps_refresh(void)
{
	const NetMapEntry *maps;
	u32 serial;
	if (g_mode == NET_HOST) custom_game_mp_maps(&maps, &serial, 1);
	else if (g_mode == NET_JOIN) g_vm_check = 1, g_vm_asked = 0;
}

/* ---- Server info in a game --------------------------------------------------------------------- *
 * The F1 screen's Server Info page says of the game what the Join page's Status and Contents say of a
 * server (mp_menu.c). The host makes the answer itself (info_fill). A joiner asks the host on the game's
 * own socket, every GINFO_ASK_MS while the page is up: PKT_INFO_REQ, padded to the answer's size as the
 * Join list's question is ("Strangers"), and takes the answer like any packet of the host's. */
#define GINFO_ASK_MS 1000

static void ginfo_received(const u8 *buf, u32 n)
{
	NetServerInfo s;
	if (!info_parse(buf, n, &g_link[0].addr, &s) || !s.same_version) return;
	g_ginfo = s;
	g_ginfo_at = GetTickCount() | 1;
}

int net_game_info(NetServerInfo *out, u32 *since_ms)
{
	u32 now = GetTickCount();

	*since_ms = 0;
	if (g_mode == NET_HOST) {
		static PktInfo p;
		SOCKADDR_IN self;
		info_fill(&p);
		memset(&self, 0, sizeof self);
		return info_parse((const u8 *)&p, sizeof p, &self, out) && out->same_version;
	}
	if (g_mode != NET_JOIN) return 0;
	if (g_state != S_IDLE && (!g_ginfo_asked || now - g_ginfo_asked >= GINFO_ASK_MS)) {
		union { PktInfoReq q; u8 pad[sizeof(PktInfo)]; } u;   /* as big as the answer (see "Strangers") */
		memset(&u, 0, sizeof u);
		head(&u.q.h, PKT_INFO_REQ);
		u.q.token = 0x4631;   /* ("F1") */
		u.q.sent = now;
		send_to_host(&u, sizeof u);
		g_ginfo_asked = now | 1;
	}
	if (!g_ginfo_at) return 0;
	*out = g_ginfo;
	*since_ms = now - g_ginfo_at;
	return 1;
}

/* ---- The admin's settings ---------------------------------------------------------------------- *
 * The F1 screen's Admin page (the hosting PC's player only) changes what the Host page set, with the game
 * going on: the server's name and message of the day at once (the MOTD reaches the players who enter from
 * then on), Max players at once (the players in stay), the limits from the next match as a vote's do
 * ("Limits for the next match"), and the mutators. The mutators are game state on every PC (each LOBBY
 * carries them, and a joiner takes them from every LOBBY it gets), so while a warm-up or a match is on, or
 * loading, they wait in g_next_rules for the next start_match, whose "go" carries them to every PC: a
 * restart (Restart, the Admin page's or a voted one) or the next match. In the lobby they take at once.
 * Each is saved in Arklite.ini [host] as the Host page saves it; the changes to limits and mutators are said
 * in the chat. */
static void rules_take(void)
{
	if (!g_next_rules_on) return;
	g_next_rules_on = 0;
	set_char_rules(g_next_rules, "the admin's");
}

static int rules_wait(void) { return g_match_pending || !(g_state == S_IDLE || g_state == S_LOBBY); }

static int same_text(const char *a, const char *b)
{
	while (*a && *a == *b) a++, b++;
	return *a == *b;
}

/* The settings as the admin page shows them (host) */
static void admin_values(NetAdmin *a)
{
	memset(a, 0, sizeof *a);
	str_cpy(a->name, sizeof a->name, g_server_name);
	str_cpy(a->motd, sizeof a->motd, g_motd);
	a->max_players = g_max_players;
	a->time_limit = (u32)next_time_limit();
	a->score_limit = next_score_limit();
	a->rules = g_next_rules_on ? g_next_rules : g_char_rules;
	a->rules_now = g_char_rules;
}

/* ---- Admins on a dedicated server (protocol 40) -------------------------------------------- *
 * A dedicated server has no player of its own to change it from the F1 screen (2026-12-05, 0.8.0: a
 * player joining their own dedicated server from a second Oni found the Admin page off, and "admin"
 * typed in the console went to everyone as chat). Its console names admins: "admin <player>" (Link.admin,
 * until the player leaves or "unadmin"). An admin's Admin page works as the hosting player's, through the
 * host: the chat's stream to CHAT_ADMIN, resent until acknowledged, carries it both ways.
 *   host -> admin:  "name <text>", "motd <text>", then "on <max> <time> <score> <rules> <rules now>" (the
 *                   settings, again whenever they change); "off" (no longer an admin); "re <code> <text>",
 *                   the answer to a request (0 refused: why, 1 applied, 2 applied, the mutators wait for a
 *                   restart, 3 restarting)
 *   admin -> host:  "name <text>", "motd <text>" (taken by the next apply), "apply <mask> <max> <time> <score>
 *                   <rules>" (mask: 1 max players, 2 time, 4 score, 8 mutators: only those change), "restart"
 * The host checks Link.admin at every request: a player the console didn't name changes nothing. */
static int g_adm_me;                      /* joiner: the host made this PC's player an admin */
static NetAdmin g_adm_rx;                 /* joiner: the settings, as the host's last "on" said */
static char g_adm_rx_name[NET_SERVER_NAME_MAX], g_adm_rx_motd[NET_MOTD_MAX];
static int g_adm_re = -1;                 /* joiner: the host's last answer not read yet (net_admin_reply), -1 none */
static char g_adm_re_text[CHAT_MAX];

static void admin_reset(void)
{
	g_adm_me = 0;
	g_adm_re = -1;
}

/* host: an admin's PC gets the settings */
static void admin_state_send(int l)
{
	NetAdmin a;
	char t[CHAT_MAX];
	if (!chat_link(l)) return;
	admin_values(&a);
	fmt(t, "name %s", a.name);
	chat_queue(l, CHAT_SERVER, CHAT_ADMIN, t);
	fmt(t, "motd %s", a.motd);
	chat_queue(l, CHAT_SERVER, CHAT_ADMIN, t);
	fmt(t, "on %u %u %d %u %u", a.max_players, a.time_limit, a.score_limit, a.rules, a.rules_now);
	chat_queue(l, CHAT_SERVER, CHAT_ADMIN, t);
}

/* host, each frame: an admin whose grant ended as it went (mark_gone: it stopped answering or went back to its lobby)
 * and that came back on the same link hears "off" once it's in again, so its F1 Admin page goes (2026-12-06, f97bbe1:
 * a dedicated server's admin whose PC stood still 10 s, went back to its lobby and caught up again kept the page 34
 * minutes, and its next Apply was refused); and when the settings changed (the console, an admin, the next match's
 * limits), every admin gets them */
static void admin_frame(void)
{
	if (g_mode != NET_HOST) return;
	for (int l = 1; l < NPL; l++)
		if (g_link[l].used && g_link[l].adm_off && !g_link[l].admin && chat_link(l)) {
			g_link[l].adm_off = 0;
			chat_queue(l, CHAT_SERVER, CHAT_ADMIN, "off");
			chat_queue(l, CHAT_SERVER, CHAT_ALL, "You're no longer an admin on this server: you were gone.");
			log_msg("net: %s (player %d) is back: told they're no longer an admin", mp_name(l), l + 1);
		}
	if (!g_adm_dirty) return;
	g_adm_dirty = 0;
	for (int l = 1; l < NPL; l++)
		if (g_link[l].used && g_link[l].admin) admin_state_send(l);
}

static void admin_answer(int l, int code, const char *text)
{
	char t[CHAT_MAX];
	fmt(t, "re %d %s", code, text);
	if (chat_link(l)) chat_queue(l, CHAT_SERVER, CHAT_ADMIN, t);
}

static int admin_number(const char **s, int *v)
{
	const char *p = skip_space(*s);
	int neg = *p == '-', n = 0, digits = 0;
	if (neg) p++;
	for (; *p >= '0' && *p <= '9' && digits < 10; p++, digits++) n = n * 10 + (*p - '0');
	*v = neg ? -n : n;
	*s = p;
	return digits > 0;
}

static const char *admin_apply_as(const NetAdmin *a, int *restart_needed, const char *who);
static const char *admin_restart_as(const char *who);

/* host: an admin's request (see above) */
static void admin_message(int l, const char *text)
{
	Link *k = &g_link[l];
	if (!k->admin) {
		log_msg("net: %s (player %d) asked the server for \"%.20s\" but isn't an admin", mp_name(l), l + 1, text);
		admin_answer(l, 0, "Only the server's admins can change it.");
		if (chat_link(l)) chat_queue(l, CHAT_SERVER, CHAT_ADMIN, "off");
		return;
	}
	if (str_ieq_n(text, "name ", 5)) {
		str_cpy(k->adm_name, sizeof k->adm_name, text + 5);
		k->adm_pend |= 1;
	} else if (str_ieq_n(text, "motd ", 5) || same_text(text, "motd")) {
		str_cpy(k->adm_motd, sizeof k->adm_motd, text[4] ? text + 5 : "");
		k->adm_pend |= 2;
	} else if (str_ieq_n(text, "apply ", 6)) {
		NetAdmin a;
		const char *s = text + 6, *err;
		int mask, v[4], restart = 0;
		if (!admin_number(&s, &mask) || !admin_number(&s, &v[0]) || !admin_number(&s, &v[1]) || !admin_number(&s, &v[2]) ||
		    !admin_number(&s, &v[3])) {
			admin_answer(l, 0, "The server didn't understand that.");
			k->adm_pend = 0;
			return;
		}
		admin_values(&a);   /* (only what the admin changed changes: the rest as the server has it now) */
		if (k->adm_pend & 1) str_cpy(a.name, sizeof a.name, k->adm_name);
		if (k->adm_pend & 2) str_cpy(a.motd, sizeof a.motd, k->adm_motd);
		k->adm_pend = 0;
		if (mask & 1) a.max_players = (u32)v[0];
		if (mask & 2) a.time_limit = (u32)v[1];
		if (mask & 4) a.score_limit = v[2];
		if (mask & 8) a.rules = (u32)v[3];
		log_msg("net: %s (player %d, an admin) changes the server", mp_name(l), l + 1);
		if ((err = admin_apply_as(&a, &restart, mp_name(l)))) admin_answer(l, 0, err);
		else admin_answer(l, restart ? 2 : 1, restart ? "The new mutators apply at the next restart or match." : "Applied.");
		g_adm_dirty = 1;
	} else if (same_text(text, "restart")) {
		char who[MP_NAME_MAX];
		const char *err;
		str_cpy(who, sizeof who, mp_name(l));   /* (the reload below names the players again) */
		log_msg("net: %s (player %d, an admin) restarts the game", who, l + 1);
		if (restart_possible()) admin_answer(l, 3, "Restarting.");   /* (before the reload: no chat while it loads) */
		if ((err = admin_restart_as(who))) {
			log_msg("net: not restarted: %s", err);
			admin_answer(l, 0, err);
		}
	} else {
		admin_answer(l, 0, "The server didn't understand that.");
	}
}

/* joiner: the host's word to its admin (see above) */
static void admin_received(const char *text)
{
	const char *s;
	int v[5];
	if (str_ieq_n(text, "name ", 5)) {
		str_cpy(g_adm_rx_name, sizeof g_adm_rx_name, text + 5);
	} else if (str_ieq_n(text, "motd ", 5) || same_text(text, "motd")) {
		str_cpy(g_adm_rx_motd, sizeof g_adm_rx_motd, text[4] ? text + 5 : "");
	} else if (str_ieq_n(text, "on ", 3)) {
		s = text + 3;
		for (int i = 0; i < 5; i++)
			if (!admin_number(&s, &v[i])) return;
		if (!g_adm_me) {
			log_msg("net: the host made this PC's player an admin (the F1 screen's Admin page)");
			g_adm_re = -1;   /* (an answer of an earlier grant isn't this one's: 2026-12-06, the new page showed a refusal) */
		}
		memset(&g_adm_rx, 0, sizeof g_adm_rx);
		str_cpy(g_adm_rx.name, sizeof g_adm_rx.name, g_adm_rx_name);
		str_cpy(g_adm_rx.motd, sizeof g_adm_rx.motd, g_adm_rx_motd);
		g_adm_rx.max_players = (u32)v[0];
		g_adm_rx.time_limit = (u32)v[1];
		g_adm_rx.score_limit = v[2];
		g_adm_rx.rules = (u32)v[3];
		g_adm_rx.rules_now = (u32)v[4];
		g_adm_me = 1;
	} else if (same_text(text, "off")) {
		if (g_adm_me) log_msg("net: this PC's player is no longer an admin");
		g_adm_me = 0;
		g_adm_re = -1;   /* (the Admin page goes: an answer it didn't show goes with it) */
	} else if (str_ieq_n(text, "re ", 3) && text[3] >= '0' && text[3] <= '3') {
		g_adm_re = text[3] - '0';
		str_cpy(g_adm_re_text, sizeof g_adm_re_text, skip_space(text + 4));
		log_msg("net: the server's answer to this PC's admin: %s", g_adm_re_text);
	}
}

int net_admin_get(NetAdmin *a)
{
	memset(a, 0, sizeof *a);
	if (g_mode == NET_JOIN && g_adm_me && chat_link(0)) {
		*a = g_adm_rx;
		return 2;
	}
	if (g_mode != NET_HOST || g_dedicated) return 0;
	admin_values(a);
	return 1;
}

int net_admin_reply(char *text, u32 size)
{
	int code = g_adm_re;
	if (code < 0) return -1;
	str_cpy(text, size, g_adm_re_text);
	g_adm_re = -1;
	return code;
}

/* joiner: an admin's Apply, to the host (only what differs from the host's settings) */
static const char *admin_send_apply(const NetAdmin *a)
{
	char t[CHAT_MAX];
	u32 mask = 0;
	if (!chat_link(0)) return "The server isn't answering.";
	if (!same_text(a->name, g_adm_rx.name)) {
		fmt(t, "name %s", a->name);
		chat_queue(0, (u32)g_slot, CHAT_ADMIN, t);
	}
	if (!same_text(a->motd, g_adm_rx.motd)) {
		fmt(t, "motd %s", a->motd);
		chat_queue(0, (u32)g_slot, CHAT_ADMIN, t);
	}
	mask |= (a->max_players != g_adm_rx.max_players) * 1u | (a->time_limit != g_adm_rx.time_limit) * 2u |
	        (a->score_limit != g_adm_rx.score_limit) * 4u | (a->rules != g_adm_rx.rules) * 8u;
	fmt(t, "apply %u %u %u %d %u", mask, a->max_players, a->time_limit, a->score_limit, a->rules);
	chat_queue(0, (u32)g_slot, CHAT_ADMIN, t);
	log_msg("net: this PC's admin sends the server's settings (changed: %s%s%s%s%s%s)", same_text(a->name, g_adm_rx.name) ? "" : "name ",
	        same_text(a->motd, g_adm_rx.motd) ? "" : "MOTD ", mask & 1 ? "max players " : "", mask & 2 ? "time limit " : "",
	        mask & 4 ? "score limit " : "", mask & 8 ? "mutators" : "");
	return 0;
}

static const char *admin_apply_as(const NetAdmin *a, int *restart_needed, const char *who)
{
	NetAdmin was;
	char what[CHAT_MAX];

	*restart_needed = 0;
	admin_values(&was);
	if (a->max_players < 2 || a->max_players > NET_PLAYERS_MAX) return "Max players: 2 to 8.";
	if (a->time_limit > NET_TIME_LIMIT_MAX) return "Time limit: 0 (none) to 999 minutes.";
	if (a->score_limit < -NET_SCORE_LIMIT_MAX || a->score_limit > NET_SCORE_LIMIT_MAX) return "Score limit: -999 to 999 (0: none).";
	{
		char name[NET_SERVER_NAME_MAX];
		str_cpy(name, sizeof name, skip_space(a->name)[0] ? a->name : "New Oni multiplayer game");   /* (the Host page's way) */
		if (!same_text(name, g_server_name)) {
			net_server_set_name(name);
			log_msg("net: the admin named the server \"%s\"", g_server_name);
		}
	}
	{
		char motd[NET_MOTD_MAX];
		str_cpy(motd, sizeof motd, skip_space(a->motd));
		clean_text(motd, sizeof motd);
		if (!same_text(motd, g_motd)) {
			str_cpy(g_motd, sizeof g_motd, motd);
			ini_text_write("host", "motd", g_motd);
			log_msg("net: the admin set the message of the day: %s", g_motd[0] ? g_motd : "(none)");
		}
	}
	if (a->max_players != g_max_players) {
		net_server_set_max_players(a->max_players);
		log_msg("net: the admin set Max players to %u", g_max_players);
	}
	if ((int)a->time_limit != next_time_limit() || a->score_limit != next_score_limit()) {
		int t = (int)a->time_limit != next_time_limit(), sc = a->score_limit != next_score_limit(), later;
		net_server_set_limits((int)a->time_limit, a->score_limit, t, sc);
		later = g_next_time >= 0 || g_next_score_on;
		if (t && sc) fmt(what, "set the time limit to %u min and the score limit to %d%s", a->time_limit, a->score_limit,
		                 later ? " (from the next match)" : "");
		else if (t) fmt(what, "set the time limit to %u min%s", a->time_limit, later ? " (from the next match)" : "");
		else fmt(what, "set the score limit to %d%s", a->score_limit, later ? " (from the next match)" : "");
		server_line(who, what);
	}
	if ((a->rules & NET_MUTATORS_ALL) != was.rules) {
		u32 rules = a->rules & NET_MUTATORS_ALL;
		net_host_char_rules_save(rules);
		if (rules_wait()) {
			g_next_rules = rules;
			g_next_rules_on = rules != g_char_rules;
			log_msg("net: the admin's mutators %04x wait for the next restart or match", rules);
		} else {
			g_next_rules_on = 0;
			set_char_rules(rules, "the admin's");
			if (g_state != S_IDLE) send_lobby_all(0);   /* the joiners' F2 menus follow */
		}
		server_line(who, g_next_rules_on ? "changed the mutators (from the next restart or match)" : "changed the mutators");
	}
	*restart_needed = g_next_rules_on && restart_possible();
	g_adm_dirty = 1;
	return 0;
}

const char *net_admin_apply(const NetAdmin *a, int *restart_needed)
{
	NetAdmin was;
	*restart_needed = 0;
	switch (net_admin_get(&was)) {
	case 1: return admin_apply_as(a, restart_needed, mp_name_local());
	case 2: return admin_send_apply(a);
	default: return "Only the server's admins can change it.";
	}
}

static const char *admin_restart_as(const char *who)
{
	if (!restart_possible()) return "Not now: no match or warm-up is on.";
	if (g_vote.state == NET_VOTE_OPEN || (g_vote.state == NET_VOTE_PASSED && !g_vote.acted)) {
		g_vote.state = NET_VOTE_NONE;   /* (as the console's map change does) */
		log_msg("net: the open vote is called off: the admin restarts");
	}
	log_msg("net: the admin restarts the %s: everyone reloads into a warm-up", g_warm ? "warm-up" : "match");
	server_line(who, "restarted the game from a warm-up");   /* (the console prints chat lines) */
	host_go(1);
	return 0;
}

const char *net_admin_restart(void)
{
	NetAdmin a;
	switch (net_admin_get(&a)) {
	case 1: return admin_restart_as(mp_name_local());
	case 2:
		if (!chat_link(0)) return "The server isn't answering.";
		chat_queue(0, (u32)g_slot, CHAT_ADMIN, "restart");
		log_msg("net: this PC's admin asks the server to restart");
		return 0;
	default: return "Only the server's admins can restart.";
	}
}

/* The dedicated server's console: admin <player> / unadmin <player> */
const char *net_server_admin(int l, int on)
{
	static char out[96];
	if (g_mode != NET_HOST || l < 1 || l >= NPL || !g_link[l].used || gone(l)) return "No such player.";
	if (!on) {
		if (!g_link[l].admin) {
			fmt(out, "%s isn't an admin.", mp_name(l));
			return out;
		}
		g_link[l].admin = 0;
		log_msg("net: the console: %s (player %d) is no longer an admin", mp_name(l), l + 1);
		if (chat_link(l)) {
			chat_queue(l, CHAT_SERVER, CHAT_ADMIN, "off");
			chat_queue(l, CHAT_SERVER, CHAT_ALL, "You're no longer an admin on this server.");
		}
		fmt(out, "%s is no longer an admin.", mp_name(l));
		return out;
	}
	if (g_link[l].admin) {
		fmt(out, "%s is an admin already.", mp_name(l));
		return out;
	}
	g_link[l].admin = 1;
	g_link[l].adm_off = 0;   /* (its "on" below says it all) */
	g_link[l].adm_pend = 0;
	log_msg("net: the console: %s (player %d) is an admin", mp_name(l), l + 1);
	admin_state_send(l);
	if (chat_link(l)) chat_queue(l, CHAT_SERVER, CHAT_ALL, "You're an admin on this server: F1, Admin changes it.");
	fmt(out, "%s is an admin now (F1, Admin), until they leave.", mp_name(l));
	return out;
}

/* The dedicated server's console: map <name>, at once (an open vote is called off) */
const char *net_server_map(const char *what)
{
	char folder[64], name[64], t[CHAT_MAX];
	const char *err;

	if (g_mode != NET_HOST) return "Not hosting.";
	if ((err = vote_check_map(what, folder, name))) return err;
	if (g_vote.state == NET_VOTE_OPEN || (g_vote.state == NET_VOTE_PASSED && !g_vote.acted)) {
		g_vote.state = NET_VOTE_NONE;
		log_msg("net: the open vote is called off: the console changes the map");
	}
	fmt(t, "Changing the map to %s.", name);
	t[CHAT_MAX - 1] = 0;
	net_server_say(t);
	g_vote.kind = NET_VOTE_MAP;
	if (!g_vote.id) g_vote.id = (GetTickCount() * 2654435761u ^ g_server_id) | 1;
	else g_vote.id++;
	g_vote.state = NET_VOTE_PASSED;   /* (what joiners read the change from: a vote they never saw open, so no line) */
	g_vote.shown_to = GetTickCount();
	str_cpy(g_vote.subject, sizeof g_vote.subject, name);
	g_vote.reason[0] = 0;
	g_vote.caller_name[0] = 0;
	map_change(folder, name);
	return 0;
}

/* ---- Install ------------------------------------------------------------------------------ */

static int resolve(const char *spec, SOCKADDR_IN *out)
{
	char host[256];
	u32 port = DEFAULT_PORT, i = 0;

	while (spec[i] && spec[i] != ':' && i + 1 < sizeof host) { host[i] = spec[i]; i++; }
	host[i] = 0;
	if (spec[i] == ':') {
		port = 0;
		for (const char *s = spec + i + 1; *s >= '0' && *s <= '9'; s++) port = port * 10 + (*s - '0');
	}
	memset(out, 0, sizeof *out);
	out->family = 2;   /* AF_INET */
	out->port = htons((u16)port);
	out->addr = inet_addr(host);
	if (out->addr == 0xffffffffu) {
		HOSTENT *he = gethostbyname(host);
		if (!he || !he->addrs || !he->addrs[0]) return 0;
		memcpy(&out->addr, he->addrs[0], 4);
	}
	return 1;
}

static char g_join[300];

/* The socket, at the first game frame: Winsock shouldn't start inside DllMain */
static int net_open(void)
{
	u8 wsa[400];
	SOCKADDR_IN local;
	u32 on = 1;

	if (WSAStartup(0x0202, wsa)) {
		log_msg("net: Winsock didn't start, networking off");
		return 0;
	}
	if (g_mode == NET_JOIN && g_adopt != INVALID_SOCKET) {   /* see "Hole punching" */
		g_sock = g_adopt;
		g_adopt = INVALID_SOCKET;
		log_msg("net: the game goes on with the Join list's socket (its way through the NATs, if punched, stays open)");
	} else {
		g_sock = socket(2 /* AF_INET */, 2 /* SOCK_DGRAM */, 17 /* IPPROTO_UDP */);
		if (g_sock == INVALID_SOCKET) {
			log_msg("net: no UDP socket (error %d), networking off", WSAGetLastError());
			return 0;
		}
		stun_reset(g_sock);
		memset(&local, 0, sizeof local);
		local.family = 2;
		local.port = g_mode == NET_HOST ? htons(g_port) : 0;   /* the joiner: any free port */
		if (bind(g_sock, &local, sizeof local)) {
			log_msg("net: can't use UDP port %d (error %d; another host running?), networking off", g_port, WSAGetLastError());
			closesocket(g_sock);
			g_sock = INVALID_SOCKET;
			return 0;
		}
	}
	ioctlsocket(g_sock, FIONBIO, &on);
	g_key = 0;   /* joiner: the host gives this address its key (see "Strangers") */
	g_opened_at = GetTickCount();
	g_hint_addr[0] = 0;
	g_punch_said = 0;
	g_intro_at = 0;
	g_helper_knows = 0;
	if (g_mode == NET_HOST) make_secret();
	{   /* room for a map download's bursts (Windows' default is 64 KB) */
		int rcv = 4 << 20, snd = 1 << 20;
		setsockopt(g_sock, 0xffff /* SOL_SOCKET */, 0x1002 /* SO_RCVBUF */, &rcv, 4);
		setsockopt(g_sock, 0xffff, 0x1001 /* SO_SNDBUF */, &snd, 4);
	}
	if (!g_images)
		g_images = VirtualAlloc(0, HASH_SLOTS * IMG_CHARS * sizeof(CharImage), 0x3000 /* MEM_COMMIT | MEM_RESERVE */, 4);
	if (!g_tring) g_tring = VirtualAlloc(0, TRING * sizeof(TickRec), 0x3000, 4);
	if (g_mode == NET_JOIN) {
		memset(&g_link[0], 0, sizeof g_link[0]);
		g_slot = 1;   /* until the host's lobby says which player this PC is */
		if (!resolve(g_join, &g_link[0].addr)) {
			log_msg("net: can't find host %s, networking off", g_join);
			closesocket(g_sock);
			g_sock = INVALID_SOCKET;
			return 0;
		}
		g_link[0].used = 1;
		link_reset(&g_link[0]);
		own_delay_reset();
		admin_reset();
		const u8 *ip = (const u8 *)&g_link[0].addr.addr;
		log_msg("net: joining %d.%d.%d.%d:%d", ip[0], ip[1], ip[2], ip[3], ntohs(g_link[0].addr.port));
	} else {
		g_slot = 0;
		memset(g_hl, 0, sizeof g_hl);
		memset(g_hl_at, 0, sizeof g_hl_at);
		g_hl_i = g_hl_said_at = 0;
		log_msg("net: hosting on UDP port %d", g_port);
		upnp_start(g_port);   /* players on the internet: the router forwards the port here (upnp.c) */
	}
	return 1;
}

/* What the first networked level needs, once: the game files' hashes and the hypo sound */
static void net_prepare(void)
{
	if (g_hashed) return;
	g_hashed = 1;
	hash_files();
	sounds_install();
}

/* Every level load net.c sees: a joiner's map download, a host's map change (a vote's) */
static void load_install(void)
{
	static int done;
	if (done) return;
	done = 1;
	if (patch_call(ONcLevelLoad_TMCall, (u32)TMrLevel_Load, (u32)level_load))
		log_msg("net: a map that differs from the host's is downloaded while the level loads; a voted map is put in place");
}

/* The joiner's view, sounds and map download. Every patch only changes anything while this PC
 * is joining (view_character, g_dl_level), so hosting or playing alone later is as before. */
static void join_install(void)
{
	if (g_join_installed) return;
	g_join_installed = 1;
	view_install();
	load_install();
	if (!patch_call(ONcLevelStart_FadeCall, ONrFade_Frame, (u32)level_fade_frame))
		log_msg("net: the level start's black frame at 0x%x isn't the expected call: a joiner may see it flash", ONcLevelStart_FadeCall);
	sounds_join_install();
}

/* Leaving a lobby: the others hear it at once instead of after LOST_MS of silence (a match's
 * goodbye is session_end's) */
static void lobby_goodbye(void)
{
	if (g_state == S_LOBBY && g_sock != INVALID_SOCKET) send_bye();
	else visitors_bye();   /* (downloading joiners, whatever this PC's state: "Joining stops when the host goes") */
}

/* Out of the network game this PC was in (the main menu's Custom Game picks the next mode) */
static void net_leave(void)
{
	g_cover_pending = 0;
	g_l0_pending = g_l0_fetch = 0;   /* (a switch Join's Play set up for a load that never came) */
	g_mods_pending = g_mods_fetch = 0;
	if (!g_mods_dir[0]) g_mods_tried_set = 0;   /* (a download that failed: the next join tries again) */
	cover_end("this PC left from the menu");
	lobby_goodbye();
	session_end("left from the menu");
	upnp_stop();
	helper_probe_frame(0, 0);
	if (g_sock != INVALID_SOCKET) helper_closed(g_sock), closesocket(g_sock);
	g_sock = INVALID_SOCKET;
	if (g_adopt != INVALID_SOCKET) closesocket(g_adopt);
	g_adopt = INVALID_SOCKET;
	memset(g_punch, 0, sizeof g_punch);
	memset(g_link, 0, sizeof g_link);
	names_push();
	g_match_pending = 0;
	g_problem = 0;
	/* A new connection follows the host's sessions from nothing: joining the same host again, its
	 * warm-up still has the session number this PC followed before, and the host's LOBBY telling
	 * this PC to catch up with it was taken for a late repeat and ignored (the rejoin never got in) */
	g_go_taken = g_cu_failed = 0;
	players_spectate_want(0);   /* a new game starts playing */
	vote_reset();
	memset(g_slot_pid, 0, sizeof g_slot_pid);
	g_ded_host = 0;
	g_kick_note[0] = 0;
	players_set_dedicated(g_dedicated && g_mode == NET_HOST);   /* (a dedicated server never leaves: quit closes Oni) */
	music_host_names_clear();
	g_mode = NET_OFF;
}

void net_menu_local(void)
{
	if (g_mode == NET_OFF) return;
	if (g_startup_mode) {
		log_msg("net: Play: %s stays on (set by %s)", mode_name(), "ARKLITE_HOST/ARKLITE_JOIN or Arklite.ini [net]");
		return;
	}
	net_leave();
	log_msg("net: off, playing alone");
}

u32 net_char_rules(void) { return g_mode == NET_OFF ? NET_CHARS_ALL : g_char_rules & NET_CHARS_ALL; }

u32 net_protocol(void) { return PROTO; }
int net_mutator(u32 bit) { return g_mode != NET_OFF && (g_char_rules & bit) && !(net_mutators_cancelled(g_char_rules) & bit); }

/* Both may be on (the Mutators popup and the Join page's Contents strike the cancelled one through) */
u32 net_mutators_cancelled(u32 rules)
{
	return rules & NET_MUT_ONE_CHARACTER ? rules & NET_MUT_ONE_MOVESET : 0;
}
int net_mutator_daodan(void) { return net_mutator(NET_MUT_DAODAN); }

static u32 mod_mutators_saved(void)
{
	u32 rules = 0;
	for (int i = 0; i < mods_mutator_count() && i < 16; i++) {
		char key[48];
		fmt(key, "mod_%s", mods_mutator_id(i));
		if (GetPrivateProfileIntA("host", key, 0, ini_path())) rules |= NET_MUT_MOD(i);
	}
	return rules;
}

static void mod_mutators_save(u32 rules)
{
	for (int i = 0; i < mods_mutator_count() && i < 16; i++) {
		char key[48];
		fmt(key, "mod_%s", mods_mutator_id(i));
		WritePrivateProfileStringA("host", key, rules & NET_MUT_MOD(i) ? "1" : "0", ini_path());
	}
}

u32 net_host_char_rules_saved(void)
{
	return (GetPrivateProfileIntA("host", "mutant_muro", 0, ini_path()) ? NET_CHARS_MUTANT_MURO : 0) |
	       (GetPrivateProfileIntA("host", "shinatama_hasegawa", 0, ini_path()) ? NET_CHARS_SHINATAMA : 0) |
	       (GetPrivateProfileIntA("host", "mini_striker", 0, ini_path()) ? NET_CHARS_MINI_STRIKER : 0) |
	       (GetPrivateProfileIntA("host", "daodan", 0, ini_path()) ? NET_MUT_DAODAN : 0) |
	       (GetPrivateProfileIntA("host", "no_weapons", 0, ini_path()) ? NET_MUT_NO_WEAPONS : 0) |
	       (GetPrivateProfileIntA("host", "fast_screamer", 0, ini_path()) ? NET_MUT_FAST_SCREAMER : 0) |
	       (GetPrivateProfileIntA("host", "fast_plasma", 0, ini_path()) ? NET_MUT_FAST_PLASMA : 0) |
	       (GetPrivateProfileIntA("host", "bombs", 0, ini_path()) ? NET_MUT_BOMBS : 0) |
	       (GetPrivateProfileIntA("host", "fast_ball", 0, ini_path()) ? NET_MUT_FAST_BALL : 0) |
	       (GetPrivateProfileIntA("host", "jamming_guns", 0, ini_path()) ? NET_MUT_JAMMING : 0) |
	       (GetPrivateProfileIntA("host", "one_moveset", 0, ini_path()) ? NET_MUT_ONE_MOVESET : 0) |
	       (GetPrivateProfileIntA("host", "short_grabs", 0, ini_path()) ? NET_MUT_SHORT_GRABS : 0) |
	       (GetPrivateProfileIntA("host", "one_character", 0, ini_path()) ? NET_MUT_ONE_CHARACTER : 0) |
	       mod_mutators_saved();
}

/* The mutators into Arklite.ini [host], as net_host_char_rules_saved reads them (the Host page, the F1 Admin page) */
void net_host_char_rules_save(u32 rules)
{
	static const struct { const char *key; u32 bit; } keys[] = {
		{ "mutant_muro", NET_CHARS_MUTANT_MURO }, { "shinatama_hasegawa", NET_CHARS_SHINATAMA },
		{ "mini_striker", NET_CHARS_MINI_STRIKER }, { "daodan", NET_MUT_DAODAN }, { "no_weapons", NET_MUT_NO_WEAPONS },
		{ "fast_screamer", NET_MUT_FAST_SCREAMER }, { "fast_plasma", NET_MUT_FAST_PLASMA }, { "bombs", NET_MUT_BOMBS },
		{ "fast_ball", NET_MUT_FAST_BALL }, { "jamming_guns", NET_MUT_JAMMING }, { "one_moveset", NET_MUT_ONE_MOVESET },
		{ "short_grabs", NET_MUT_SHORT_GRABS }, { "one_character", NET_MUT_ONE_CHARACTER },
	};
	for (u32 i = 0; i < sizeof keys / sizeof *keys; i++)
		WritePrivateProfileStringA("host", keys[i].key, rules & keys[i].bit ? "1" : "0", ini_path());
	mod_mutators_save(rules);
}

void net_menu_host(u32 port, const char *name, u32 max_players, u32 time_limit, int score_limit, u32 char_rules)
{
	net_leave();
	g_startup_mode = 0;
	g_mode = NET_HOST;
	view_install();   /* a watching host's view (the rest only changes anything on a joiner) */
	g_port = (u16)(port >= 1 && port <= 65535 ? port : DEFAULT_PORT);
	str_cpy(g_server_name, sizeof g_server_name, name && name[0] ? name : "New Oni multiplayer game");
	g_max_players = max_players >= 2 && max_players <= NET_PLAYERS_MAX ? max_players : NET_PLAYERS_MAX;
	g_time_limit = time_limit;
	g_score_limit = score_limit;
	set_char_rules(char_rules & NET_MUTATORS_ALL, "the Host dialog's");
	g_next_rules_on = 0;   /* (an earlier hosting's Admin page) */
	motd_load();
	g_server_id = GetTickCount() * 2654435761u ^ (u32)GetCurrentProcessId();
	g_host_since = GetTickCount();
	net_prepare();
	load_install();
	pid_start();
	log_msg("net: hosting \"%s\" on UDP port %d, %d players, %d min, %d points; mutators %02x", g_server_name, g_port,
	        g_max_players, g_time_limit, g_score_limit, g_char_rules);
}

/* The Host dialog's Dedicate: hosting as a dedicated server, which stays one until Oni closes */
void net_menu_dedicated(u32 port, const char *name, u32 max_players, u32 time_limit, int score_limit, u32 char_rules)
{
	net_menu_host(port, name, max_players, time_limit, score_limit, char_rules);
	dedicated_begin();
}

void net_menu_join(const char *address)
{
	net_menu_join_as(address, 0);
}

/* The Join page's Join (watch 0) or Spectate (1): a spectator's place, past the players' */
void net_menu_join_as(const char *address, int watch)
{
	net_leave();
	g_startup_mode = 0;
	g_mode = NET_JOIN;
	g_join_gone = 0;          /* ("Joining stops when the host goes") */
	g_join_heard_at = g_join_silent_ms = 0;
	g_watch_want = watch != 0;
	g_move_asked = 0;
	g_queue_want = g_queue_pos = g_queue_len = g_queue_open = 0;
	memset(g_queue_all, 0, sizeof g_queue_all);
	players_spectate_want(g_watch_want);
	set_char_rules(NET_CHARS_ALL, "joining: until the host's come,");
	if (g_qsock != INVALID_SOCKET) {   /* the game goes on with it (see "Hole punching") */
		g_adopt = g_qsock;
		g_qsock = INVALID_SOCKET;
	}
	str_cpy(g_join, sizeof g_join, address);
	net_prepare();
	join_install();
	g_cover_pending = 1;   /* from the level load it starts (a start that fails leaves the menu as it is) */
	log_msg("net: joining %s%s", g_join, g_watch_want ? " as a spectator" : "");
}

/* chat.c's /spectate (on 1) and /join (0) on a joiner: its PC goes back to its lobby and asks the
 * host for the other kind of place (switch_place), then catches up there; a few seconds of loading.
 * Returns the line to show, or 0 on the host (whose player watches in place: players.c). */
const char *net_spectate_move(int on)
{
	u32 spectators = g_state == S_LOBBY ? g_lobby_spectators : bits(g_spect_names);   /* (in a session the lobby's are old) */
	if (g_mode != NET_JOIN) return 0;
	if (g_state == S_IDLE || (g_state == S_LOBBY && !g_host_heard)) return "Only in a network game.";   /* (g_host_heard: lobby and warm-up only) */
	if (on && g_queue_want) {   /* ("The queue to play") */
		g_queue_want = g_queue_pos = 0;
		log_msg("net: /spectate: out of the queue to play");
		return "You left the queue: you keep watching.";
	}
	if (!on && g_queue_want) return "You're in the queue to play already. /spectate leaves it.";
	if (g_watch_want == on) return on ? "You're watching already. /join plays again." : "You're playing already. /spectate watches.";
	if (g_move_pending || g_move_asked) return "Moving already: a moment.";
	if (on && g_delay) return "Spectating needs rollback, and this server has input delay.";
	if (on && spectators >= NET_WATCHERS_MAX) return "No spectator's place is free on this server.";
	/* the host says whether a player's place can be taken (PKT_STATUS, place_open), and the place in the queue */
	if (!on && (!g_queue_open || g_queue_len)) {
		g_queue_want = 1;
		g_queue_pos = 0;
		g_queue_tried = GetTickCount() - 10000;   /* (queue_frame asks once the host gives it place 1) */
		log_msg("net: /join: no player's place free%s: in the queue to play", g_queue_len ? " to take before the queue" : "");
		return "The player roster is full: you're in the queue to play. /spectate leaves it.";
	}
	return move_ask(on);
}

/* joiner, in the queue to play: its first asks for a player's place once the host says one can be taken
 * (PKT_STATUS queue_open: its own count got it wrong, a player still coming in or a match's end, and
 * each refused ask in a session cost a reload: 2026-11-29 hidden test); asked again 10 s on if refused
 * all the same ("The queue to play") */
static void queue_frame(u32 now)
{
	if (g_mode != NET_JOIN || !g_queue_want || g_queue_pos != 1 || !spect_place(g_slot) || g_move_pending || g_move_asked) return;
	if (g_state == S_IDLE || (g_state == S_LOBBY && !g_host_heard) || !g_queue_open || now - g_queue_tried < 10000) return;
	g_queue_tried = now;
	log_msg("net: first in the queue to play, and a player's place is free");
	chat_server(move_ask(0));
}

/* /spectate (on 1) or /join (0): the move goes to the host at the next update (move_frame) */
static const char *move_ask(int on)
{
	g_watch_want = on;
	g_move_asked = 1;
	g_move_seq = g_move_seq + 1 ? g_move_seq + 1 : 1;   /* (never 0: "not known" on the host) */
	g_move_pending = 1;   /* net_update: the ask first, then the reload */
	log_msg("net: /%s: asking the host for a %s's place", on ? "spectate" : "join", on ? "spectator" : "player");
	return on ? "Moving to a spectator's place: a few seconds of loading. No one waits for a spectator's PC."
	          : "Joining as a player: a few seconds of loading.";
}

/* net_update: the move's ask goes to the host before this PC reloads (as phase 0, three times: UDP),
 * so the host gives its place up at once and no one waits for its reload */
static int move_frame(void)
{
	if (!g_move_pending || g_mode != NET_JOIN) return 0;
	g_move_pending = 0;
	g_hello_lobby = 1;
	for (int i = 0; i < 3; i++) send_hello();
	g_hello_lobby = 0;
	if (g_state == S_LOBBY || g_state == S_IDLE) return 0;
	g_quiet_end = 1;   /* no goodbye: the host keeps this PC's link to move it */
	back_to_lobby(g_watch_want ? "/spectate: to a spectator's place" : "/join: to a player's place");
	g_quiet_end = 0;
	return 1;
}

/* ---- Server info for the Join list ------------------------------------------------------- */

static int query_open(void)
{
	u8 wsa[400];
	SOCKADDR_IN local;
	u32 on = 1;

	if (g_qsock != INVALID_SOCKET) return 1;
	if (WSAStartup(0x0202, wsa)) return 0;
	g_qsock = socket(2, 2, 17);
	if (g_qsock == INVALID_SOCKET) return 0;
	memset(&local, 0, sizeof local);
	local.family = 2;
	if (bind(g_qsock, &local, sizeof local)) {
		closesocket(g_qsock);
		g_qsock = INVALID_SOCKET;
		return 0;
	}
	ioctlsocket(g_qsock, FIONBIO, &on);
	setsockopt(g_qsock, 0xffff /* SOL_SOCKET */, 0x20 /* SO_BROADCAST */, &on, 4);
	return 1;
}

/* Name lookups (gethostbyname waits for DNS, seconds for a name that doesn't exist) run on a
 * thread of their own, one at a time; the Join dialog asks and polls every frame */
static volatile int g_rs_state;        /* 0 idle, 1 asked, 2 answered */
static char g_rs_address[300];
static SOCKADDR_IN g_rs_result;
static int g_rs_ok;
static HANDLE g_rs_thread;

static u32 WINAPI resolver_thread(void *unused)
{
	u8 wsa[400];
	WSAStartup(0x0202, wsa);
	for (;;) {
		while (g_rs_state != 1) Sleep(5);
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		g_rs_ok = resolve(g_rs_address, &g_rs_result) && g_rs_result.port;
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		g_rs_state = 2;
	}
	return 0;
}

int net_resolve_start(const char *address)
{
	if (g_rs_state != 0 || !address[0]) return 0;
	if (!g_rs_thread) {
		g_rs_thread = CreateThread(0, 0, resolver_thread, 0, 0, 0);
		if (!g_rs_thread) return 0;
	}
	str_cpy(g_rs_address, sizeof g_rs_address, address);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	g_rs_state = 1;
	return 1;
}

int net_resolve_poll(u32 *addr, u16 *port)
{
	if (g_rs_state != 2) return -1;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	*addr = g_rs_result.addr;
	*port = g_rs_result.port;
	int ok = g_rs_ok;
	g_rs_state = 0;
	return ok;
}

void net_query_send(u32 token, u32 addr, u16 port)
{
	union { PktInfoReq q; u8 pad[sizeof(PktInfo)]; } u;   /* as big as the answer (see "Strangers") */
	SOCKADDR_IN to;

	if (!query_open()) return;
	memset(&u, 0, sizeof u);
	head(&u.q.h, PKT_INFO_REQ);
	u.q.token = token;
	u.q.sent = GetTickCount();
	memset(&to, 0, sizeof to);
	to.family = 2;
	to.addr = addr;
	to.port = port;
	helper_route_out(g_qsock, &to.addr, &to.port);   /* a host by a guessed port or the relay (helper.c "Strict NATs") */
	sendto(g_qsock, &u, sizeof u, 0, &to, sizeof to);
}

/* Servers on this PC and the local network: the default port and Arklite.ini's */
void net_query_broadcast(u32 token)
{
	u32 ports[2] = { DEFAULT_PORT, GetPrivateProfileIntA("net", "port", DEFAULT_PORT, ini_path()) };
	for (int i = 0; i < 2; i++) {
		if (i && (ports[i] == ports[0] || ports[i] < 1 || ports[i] > 65535)) continue;
		net_query_send(token, 0xffffffffu, htons((u16)ports[i]));   /* 255.255.255.255 */
		net_query_send(token, 0x0100007fu, htons((u16)ports[i]));   /* 127.0.0.1 */
	}
}

/* A PKT_INFO answer of n bytes from `from` (the Join list's, or a joiner's game socket: "Server info in a game")
 * read into *out; 0 if it can't be read */
static int info_parse(const u8 *buf, u32 n, const SOCKADDR_IN *from, NetServerInfo *out)
{
	const PktInfo *p = (const PktInfo *)buf;
	if (n < sizeof p->h || p->h.magic != MAGIC || p->h.type != PKT_INFO) return 0;
	memset(out, 0, sizeof *out);
	/* another protocol's reply may not be laid out like ours: only its token and time count
	 * (before protocol 19 the head was 8 bytes, the token and time right after it) */
	if (p->h.proto < 19) {
		if ((u32)n < 16) return 0;
		out->token = ((const u32 *)buf)[2];
		out->ping_ms = GetTickCount() - ((const u32 *)buf)[3];
	} else {
		if ((u32)n < 2 * 4 + sizeof p->h) return 0;   /* (the head, token and time) */
		out->token = p->token;
		/* an Arklite of protocol 19 to 31 answers another protocol's question in 20 bytes, its
		 * time not echoed (a 0.6.0 host: "your Arklite is newer"; the Join list times it from its question) */
		out->ping_ms = (u32)n < 3 * 4 + sizeof p->h && p->h.proto < INFO_VERSION_PROTO ? NET_PING_UNKNOWN : GetTickCount() - p->sent;
	}
	out->from_addr = from->addr;
	out->from_port = from->port;
	out->same_version = p->h.proto == PROTO && (u32)n >= INFO_SHORT;
	out->proto = p->h.proto;
	if (p->h.proto >= INFO_VERSION_PROTO && (u32)n >= sizeof(PktInfoOther)) {   /* the host's own word, any protocol */
		const PktInfoOther *o = (const PktInfoOther *)buf;
		memcpy(out->version, o->version, sizeof out->version);
		out->version[sizeof out->version - 1] = 0;
		for (char *s = out->version; *s; s++)
			if ((u8)*s < 0x20 || (u8)*s >= 0x7f) *s = '?';
	}
	if (out->same_version && !out->version[0]) helper_version(out->version, sizeof out->version);
	if (out->same_version) {
		out->level = p->level;
		out->players = p->players;
		out->max_players = p->max_players;
		out->spectators = p->spectators;
		out->max_spectators = p->max_spectators;
		out->in_match = p->in_match;
		out->server_id = p->server_id;
		memcpy(out->name, p->name, sizeof out->name);
		memcpy(out->folder, p->folder, sizeof out->folder);
		memcpy(out->map, p->map, sizeof out->map);
		out->name[sizeof out->name - 1] = out->folder[sizeof out->folder - 1] = out->map[sizeof out->map - 1] = 0;
		clean_text(out->name, sizeof out->name);
		out->has_download = 1;
		out->l0[0] = p->l0[0];
		out->l0[1] = p->l0[1];
		out->l0_bytes = p->l0_bytes;
		out->map_hash = p->map_hash;
		out->map_bytes = p->map_bytes;
		out->map_ok = p->map_ok;
		out->nmods = p->nmods;
		memcpy(out->mods, p->mods, sizeof out->mods);
		if ((u32)n >= INFO_CONTENTS) {   /* (a build of 25 from before Contents: none) */
			out->has_contents = 1;
			out->rules = p->rules;
			out->nnames = p->nnames < NPL ? p->nnames : NPL;
			out->watching = p->watching;
			for (u32 i = 0; i < out->nnames; i++) {
				memcpy(out->names[i], p->names[i], sizeof out->names[i]);
				out->names[i][sizeof out->names[i] - 1] = 0;
				clean_text(out->names[i], sizeof out->names[i]);
			}
		}
		if ((u32)n >= sizeof *p) {   /* (a build of 25 from before Status: none) */
			out->has_status = 1;
			memcpy(out->admin, p->admin, sizeof out->admin);
			out->admin[sizeof out->admin - 1] = 0;
			clean_text(out->admin, sizeof out->admin);
			out->type = p->type;
			out->uptime_s = p->uptime_s;
			out->score_limit = p->score_limit;
			out->time_limit = p->time_limit;
			out->time_left_s = p->time_left_s;
			out->dedicated = p->dedicated != 0;
			for (u32 i = 0; i < out->nnames; i++) {
				out->scores[i] = p->scores[i];
				out->pings[i] = p->pings[i];
			}
		}
	}
	return 1;
}

int net_query_poll(NetServerInfo *out)
{
	static u8 buf[2048];
	SOCKADDR_IN from;
	int len, n;

	if (g_qsock == INVALID_SOCKET) return 0;
	stun_frame(g_qsock, GetTickCount());   /* the address a host behind CGNAT punches toward (see "Hole punching") */
	helper_frame(g_qsock, GetTickCount());
	for (;;) {
		len = sizeof from;
		n = recvfrom(g_qsock, buf, sizeof buf, 0, &from, &len);
		if (n < 0) {
			if (WSAGetLastError() == 10054) continue;   /* WSAECONNRESET: nobody on that port */
			return 0;
		}
		if (stun_packet(buf, (u32)n, &from) || helper_packet(g_qsock, buf, (u32)n, &from)) continue;
		const PktInfo *p = (const PktInfo *)buf;
		helper_route_in(g_qsock, &from.addr, &from.port, (u32)n >= sizeof p->h && p->h.magic == MAGIC && p->h.type == PKT_COOKIE);
		if ((u32)n < sizeof p->h || p->h.magic != MAGIC || p->h.type != PKT_INFO) continue;
		if (!info_parse(buf, (u32)n, &from, out)) continue;
		return 1;
	}
}

/* The Join list: the helper's server list, and introductions to hosts that don't answer (helper.c) */
void net_helper_list(void)
{
	if (query_open()) helper_list(g_qsock);
}

void net_helper_intro(u32 addr, u16 port)
{
	if (query_open()) helper_intro(g_qsock, addr, port);
}

int net_helper_intro_ack(u32 *asked_addr, u16 *asked_port, int *known, u32 *addr, u16 *port)
{
	return g_qsock != INVALID_SOCKET && helper_intro_ack(g_qsock, asked_addr, asked_port, known, addr, port);
}

void net_helper_reach(u32 addr, u16 port)
{
	if (query_open()) helper_reach(g_qsock, addr, port, GetTickCount());
}

int net_helper_reach_state(u32 addr, u16 port)
{
	return g_qsock != INVALID_SOCKET ? helper_reach_state(g_qsock, addr, port, GetTickCount()) : REACH_NONE;
}

/* ARKLITE_JOIN (or [net] join=) with ARKLITE_AUTOSTART naming a map this PC doesn't have
 * (custom_game.c): the host's map, as Join's Play gets it (user, 2026-11-27: "the laptop should be
 * able to download the missing map"; it stayed in the main menu, "autostart: no level in ..."). The
 * host is asked what it runs (INFO, as the Join list asks: its map folder and level) every
 * JOIN_ASK_EVERY_MS for up to JOIN_ASK_MS, the window's messages handled meanwhile (Esc gives up),
 * then net_map_fetch downloads it into CustomLevels\<its folder>. 1: folder is the host's, there. */
#define JOIN_ASK_MS       8000
#define JOIN_ASK_EVERY_MS 500
int net_join_fetch_host_map(char *folder, u32 size)
{
	SOCKADDR_IN host;
	NetServerInfo s;
	u32 token, t0, asked = 0;

	if (g_mode != NET_JOIN || !g_join[0]) return 0;
	if (!resolve(g_join, &host)) {
		log_msg("net: can't find host %s to ask for its map", g_join);
		return 0;
	}
	token = GetTickCount() ^ 0x6d617021u;
	t0 = GetTickCount();
	log_msg("net: asking %s which map it runs (this PC doesn't have the one to start)", g_join);
	for (;;) {
		u32 now = GetTickCount();
		if (now - t0 >= JOIN_ASK_MS) {
			log_msg("net: %s didn't say which map it runs in %d s", g_join, JOIN_ASK_MS / 1000);
			return 0;
		}
		if (!asked || now - asked >= JOIN_ASK_EVERY_MS) {
			net_query_send(token, host.addr, host.port);
			asked = now;
		}
		while (net_query_poll(&s)) {
			if (s.token != token) continue;
			if (!s.same_version) {
				log_msg("net: %s runs another Arklite (protocol %u, this one %u): not downloading its map", g_join, s.proto, PROTO);
				return 0;
			}
			if (!s.folder[0]) {
				log_msg("net: %s is on level %u, not a custom map: nothing to download", g_join, s.level);
				return 0;
			}
			str_cpy(folder, size, s.folder);
			return net_map_fetch(folder, size, s.level);
		}
		if (dl_cancelled()) {   /* (Windows messages; Esc or WM_QUIT gives up) */
			log_msg("net: asking %s for its map: stopped", g_join);
			if (g_dl_quit) {
				PostQuitMessage(g_dl_quit & 0xffff);
				g_dl_quit = 0;
			}
			return 0;
		}
		Sleep(15);
	}
}

void net_query_close(void)
{
	if (g_qsock != INVALID_SOCKET) helper_closed(g_qsock), closesocket(g_qsock);
	g_qsock = INVALID_SOCKET;
}

/* ---- Install ------------------------------------------------------------------------------ */

/* The stock menu's New Game (0x4d2e0b) and Load Game (0x4d2eed; from the pause menu too, which
 * runs live in a network game) start a single player level: out of the network game first, as
 * Custom Game's Play does (net_menu_local), so no lobby, chat, mutators or host rules come along,
 * and the level's load puts this PC's own level0 back after a host's (level_load: "not joining any
 * more"). Up to 0.6.0 the session stayed on and the level showed "Press F3 to be ready", the chat,
 * and the host's level0 (2026-11-16). Only a dedicated server stays (it quits instead). */
static void ONI_FC menu_start_level(u32 level)
{
	if (g_mode != NET_OFF && !g_dedicated) {
		log_msg("net: the menu starts level %u alone: leaving the network game%s", level & 0xff,
		        g_startup_mode ? " (set by ARKLITE_HOST/ARKLITE_JOIN or Arklite.ini [net])" : "");
		g_startup_mode = 0;
		net_leave();
	}
	ONrGame_StartLevel(level);
}

static void exit_hook_install(void);

void net_install(void)
{
	char host_env[32], ded_env[96] = "";
	u32 port;

	exit_hook_install();   /* the goodbye when Oni exits, while Winsock still works ("Closing the window") */
	/* Always on: the kill camera (players_killcam) is every PC's and a local game's too; the rest
	 * of camera_update only changes anything on a joiner */
	if (patch_call(0x4fb141, (u32)ONrCamera_Update, (u32)camera_update) &&
	    patch_call(0x4fb170, (u32)ONrCamera_Update, (u32)camera_update)) {
		log_msg("net: the camera follows this PC's player");
		rollback_gap_allow();   /* (the frame's call ends a protection kept between ticks) */
	}
	if (!patch_call(0x4d2e0b, (u32)ONrGame_StartLevel, (u32)menu_start_level) ||
	    !patch_call(0x4d2eed, (u32)ONrGame_StartLevel, (u32)menu_start_level))
		log_msg("net: the menu's level start isn't the expected call: New Game or Load Game may keep a network game on");
	/* also always on: photo mode hides the player with it */
	if (!patch_call(ONcDraw_OnScreenCall, (u32)ONrCharacter_OnScreen, (u32)character_on_screen))
		log_msg("net: draw pass call 0x%x changed, a watching host's character stays drawn", ONcDraw_OnScreenCall);

	helper_set_proto(PROTO);   /* the server list shows only games of this protocol */
	{   /* AEInstaller\\vanilla's level0 hashes, for level0 patches (once per install, on a thread) */
		u32 vh[2];
		vanilla_pair(vh);
	}

	/* The server's description, as the Host dialog saved it */
	ini_text("host", "name", g_server_name, g_server_name, sizeof g_server_name);
	g_max_players = GetPrivateProfileIntA("host", "max_players", NET_PLAYERS_MAX, ini_path());
	if (g_max_players < 2 || g_max_players > NET_PLAYERS_MAX) g_max_players = NET_PLAYERS_MAX;   /* (an older Arklite allowed 64) */
	g_time_limit = GetPrivateProfileIntA("host", "time_limit", 10, ini_path());
	g_score_limit = (int)GetPrivateProfileIntA("host", "score_limit", 20, ini_path());
	g_char_rules = net_host_char_rules_saved();   /* a host started from the ini or ARKLITE_DEDICATED (a joiner's come from LOBBY) */
	motd_load();
	if (g_time_limit > NET_TIME_LIMIT_MAX) g_time_limit = 10;   /* (a negative one reads as huge) */
	port = GetPrivateProfileIntA("net", "port", DEFAULT_PORT, ini_path());
	g_delay = GetPrivateProfileIntA("net", "delay", 0, ini_path());   /* 0: rollback, no input delay */
	g_record = GetPrivateProfileIntA("net", "record", 1, ini_path()) != 0;
	if (g_delay > 30) g_delay = 30;
	{   /* TEMP (lab): the aim held back while unarmed, the same on every PC */
		char v[8];
		g_aim_delay = GetEnvironmentVariableA("ARKLITE_AIM_DELAY", v, sizeof v) && v[0] >= '0' && v[0] <= '9' ? (u32)(v[0] - '0') : 0;
		if (g_aim_delay) log_msg("net: TEMP aim held back %u ticks while unarmed", g_aim_delay);
	}
	if (port < 1 || port > 65535) port = DEFAULT_PORT;
	g_port = (u16)port;

	{   /* a recording to play again, no network (see "Playback") */
		char pb[MAX_PATH];
		if (GetEnvironmentVariableA("ARKLITE_PLAYBACK", pb, sizeof pb) && pb[0]) {
			if (!pb_load(pb)) { log_msg("playback: nothing to play, networking off"); return; }
			g_playback = 1;
			g_mode = NET_JOIN;
			g_startup_mode = 1;
			g_join[0] = 0;
			net_prepare();
			pb_level0();
			join_install();
			log_msg("playback: the level loads in its lobby, then the recording plays (ARKLITE_AUTOSTART must be its map)");
			return;
		}
	}
	if (GetEnvironmentVariableA("ARKLITE_DEDICATED", ded_env, sizeof ded_env)) {   /* <map folder>[:port] */
		const char *colon = ded_env;
		while (*colon && *colon != ':') colon++;
		g_mode = NET_HOST;
		host_env[0] = 0;
		if (*colon) str_cpy(host_env, sizeof host_env, colon + 1);   /* the port, read as ARKLITE_HOST's below */
	} else if (GetEnvironmentVariableA("ARKLITE_HOST", host_env, sizeof host_env)) g_mode = NET_HOST;
	else if (GetEnvironmentVariableA("ARKLITE_JOIN", g_join, sizeof g_join)) {
		char w[4];
		g_mode = NET_JOIN;
		/* ARKLITE_SPECTATE=1: as the Join page's Spectate does (a spectator's place, see "Spectators") */
		if (GetEnvironmentVariableA("ARKLITE_SPECTATE", w, sizeof w) && w[0] == '1') {
			g_watch_want = 1;
			players_spectate_want(1);
			log_msg("net: joining as a spectator (ARKLITE_SPECTATE)");
		}
	} else {   /* Arklite.ini [net] host=1 or join=<ip>[:port], for Windows shortcuts */
		host_env[0] = 0;
		if (GetPrivateProfileIntA("net", "host", 0, ini_path())) g_mode = NET_HOST;
		else if (GetPrivateProfileStringA("net", "join", "", g_join, sizeof g_join, ini_path()) && g_join[0])
			g_mode = NET_JOIN;
	}
	if (g_mode == NET_OFF) {
		log_msg("net: off until Custom Game hosts or joins (or ARKLITE_HOST / ARKLITE_JOIN, or host/join in Arklite.ini [net])");
		return;
	}
	g_startup_mode = 1;
	g_server_id = GetTickCount() * 2654435761u ^ (u32)GetCurrentProcessId();
	g_host_since = GetTickCount();

	if (g_mode == NET_HOST) {   /* ARKLITE_HOST=1, or a port number */
		u32 v = 0;
		for (const char *s = host_env; *s >= '0' && *s <= '9'; s++) v = v * 10 + (*s - '0');
		if (v > 1 && v < 65536) g_port = (u16)v;
	}
	log_msg("net: %s, input delay %d ticks; the game waits at the level's start for the %s",
	        g_mode == NET_HOST ? "hosting" : "joining", g_delay, g_mode == NET_HOST ? "joiner" : "host");
	net_prepare();
	if (g_mode == NET_JOIN) join_install(), g_cover_pending = 1;
	else view_install(), load_install(), pid_start();   /* a watching host's view; the map a vote picks */
	if (g_mode == NET_HOST && ded_env[0]) dedicated_begin();
	/* a second Oni on the same PC, for testing: skip "There is already an instance". Daodan
	 * replaces Oni's platform setup (0x50f670) with DD_ONrPlatform_Initialize, which checks
	 * the same way (FindWindowA for class "ONI ", call eax; sub esp,8; test eax,eax; je at
	 * Daodan +0xc2c3); Oni's own je is patched too, for an Oni without Daodan. */
	{
		static const u8 daodan_check[] = { 0xff, 0xd0, 0x83, 0xec, 0x08, 0x85, 0xc0, 0x74, 0x22 };
		u32 daodan = (u32)GetModuleHandleA("binkw32.dll");
		int ok = patch_byte(ONcSingleInstanceJe, 0x74, 0xeb);
		if (daodan && code_matches(daodan + 0xc2bc, daodan_check, sizeof daodan_check)) {
			u8 jmp = 0xeb;
			patch_write(daodan + 0xc2c3, &jmp, 1);
		} else {
			ok = 0;
			log_msg("net: Daodan's instance check not found: a second Oni on this PC will refuse to start");
		}
		if (ok) log_msg("net: more than one Oni may run on this PC");
	}
}

/* Quitting a match goes to the main menu, where the update (and so session_end, which says
 * goodbye) doesn't run until the next level: the other PC saw silence and "connection lost",
 * and the goodbye at process exit came after Winsock was gone. The mode stays for the next level. */
void net_main_menu(void)
{
	g_join_gone = 0;   /* (a join given up is over: "Joining stops when the host goes") */
	cover_end("this PC left to the main menu");
	g_cover_pending = g_mode == NET_JOIN;   /* (the mode stays: the next level joins again) */
	lobby_goodbye();
	session_end("left to the main menu");
}

/* Closing the window (2026-11-29): Alt+F4 or the title bar's X sends Oni's window WM_CLOSE (its window procedure leaves
 * it to DefWindowProc) and Oni then exits through its C runtime (exit -> ExitProcess at 0x51f28f). Its goodbye came
 * only from net_exit, in DllMain at process exit, where on Windows Winsock is already shut down (sendto:
 * WSANOTINITIALISED, dropped in send_addr): the log said "goodbye", the others heard nothing and waited LOST_MS for
 * "stopped answering", and the host sent a drop report (Linux under Wine still sent it). Now the goodbye goes in
 * Oni's call to ExitProcess, before any DLL lets go: every normal way out (the window closed, Quit) passes there.
 * (Saying it at WM_CLOSE instead raced with the exit: the host then sent this PC no more inputs, and a PC that
 * waited for them never quit.) Windows logging off ends the process without ExitProcess: chat.c's window procedure
 * says it at WM_ENDSESSION (net_window_closing). */
#define ONcExitProcessCall 0x51f28f   /* Oni.exe's exit: call [ExitProcess] */
#define IAT_ExitProcess    0x52914c
static void (WINAPI *g_exit_process)(u32);

static int g_bye_said;   /* goodbye_now said it: net_exit doesn't again */

static void goodbye_now(const char *why)
{
	if (g_bye_said || g_sock == INVALID_SOCKET) return;
	g_bye_said = 1;
	log_msg("net: %s: goodbye now", why);
	lobby_goodbye();
	if (g_state != S_LOBBY && !g_quiet_end && (g_state == S_RUN || g_state == S_CATCHUP || (g_state == S_OVER && !g_over_lost))) send_bye();
}

static void WINAPI exit_process_hook(u32 code)
{
	goodbye_now("Oni is closing");
	g_exit_process(code);
}

static void exit_hook_install(void)
{
	static const u8 call[6] = { 0xff, 0x15, IAT_ExitProcess & 0xff, IAT_ExitProcess >> 8 & 0xff, IAT_ExitProcess >> 16 & 0xff, 0 };
	void *hook = (void *)exit_process_hook;
	if (g_exit_process) return;
	if (!code_matches(ONcExitProcessCall, call, 6)) {
		log_msg("net: Oni's exit isn't as expected (0x%x): closing Oni's window says goodbye only at process exit", ONcExitProcessCall);
		return;
	}
	g_exit_process = *(void (WINAPI **)(u32))IAT_ExitProcess;
	patch_write(IAT_ExitProcess, &hook, 4);
}

void net_window_closing(void) { goodbye_now("Windows is logging off"); }

void net_exit(void)
{
	/* (once: after goodbye_now's, the BYE went out again here, "goodbye to 1 player(s)" twice, 2026-12-06 a0f93a6) */
	if (!g_bye_said) lobby_goodbye();
	else g_quiet_end = 1;
	session_end("game closed");
	upnp_stop();
	net_query_close();
	helper_probe_frame(0, 0);
	if (g_sock != INVALID_SOCKET) closesocket(g_sock);
	g_sock = INVALID_SOCKET;
}
