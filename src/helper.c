/* The Arklite helper: a server list and introductions on a public machine (arklite/helper/).
 *
 * A host behind its provider's shared address (CGNAT) can't be reached by anyone it didn't send to
 * first (see net.c "Hole punching"). The helper is reachable by everyone, so:
 *   - The host sends it BEAT every BEAT_MS from the game's socket: what its game is. That keeps the
 *     host's NAT open toward the helper, and the helper lists the game under the address and port
 *     the packets came from: the host's internet mapping, the one players send to.
 *   - The Join list asks LIST (from its own socket, which becomes the game's on Play) and shows them.
 *     Every version's games (2026-11-21): BEAT ends with the host's Arklite version, LIST_REQ with
 *     want bit 0, and a helper that knows them answers LIST_ALL, its entries with the version: the
 *     Join list shows another version's games in gray (they can't be joined). An older helper reads
 *     neither tail and answers LIST, this protocol's games only; an older Arklite asks without want
 *     and gets LIST as before.
 *   - A player asks INTRO_REQ with the host's address; the helper sends the host INTRO with the
 *     player's, and the host knocks toward it (net.c), opening its NAT for that player: /punch
 *     without anyone typing. INTRO_ACK gives the player the host's real port (a CGNAT host's public
 *     port is random; a player who typed only the IP gets it).
 * Every request carries the key the helper gave its address (COOKIE), so the helper never answers
 * an address that didn't ask. Packets from anywhere but the helper's address, or whose key isn't
 * the one the helper gave this socket, are dropped.
 *
 * [net] helper (default 51.20.130.46:27780, a test build's :27781: net_helper_address; empty: none). [host] listed=0 keeps a game off the list
 * (introductions still work). The name is looked up on a thread of its own, once.
 *
 * Each socket has its own NAT mapping and so its own key: the state is kept per socket (the Join
 * list's and the game's may both be open while a host's pause menu shows the Join list).
 *
 * Strict NATs (2026-11-21, a real match that never connected: docs/multiplayer.md "Strict NAT on a
 * real match"). Some NATs give a socket a new public port for every address it sends to (endpoint-
 * dependent mapping, "symmetric"): the port the helper saw is not the one the other PC must answer,
 * so the knocking above can't work, from either side. A helper that knows more (caps in INTRO_ACK;
 * an older helper sends none, and nothing below happens) gets each side's STUN address (stun.c)
 * with BEAT and INTRO_REQ, compares it with the address it sees, and tells each side what kind of
 * NAT the other has (NAT_OPEN: one port for every address; NAT_STRICT; NAT_UNKNOWN). Then, while a
 * player wants that host (helper_reach: the Join list's selected server, or a joining game):
 *   1. Port guessing, when one side is open and the other strict: the open side's mapping is the
 *      same toward everyone, so the strict side's packets toward it come from some new port near
 *      the one the helper saw. The open side sends small knocks to the strict side's IP at the
 *      ports around that one (SPRAY_WIDTH each way, SPRAY_PER_S, for GUESS_MS): the knock that hits
 *      the strict side's new port opens the open side's own NAT for it, and the strict side's
 *      packets come through. A joiner that is the open side sprays here (route_frame) and takes the
 *      host's first knock from that new port as its address (helper_route_in); a host that is the
 *      open side sprays cookies (net.c "spray"), and the joiner's packets arrive from their real
 *      port. The strict side never sprays: each knock would take one more port of its provider's
 *      share (a CGNAT gives each customer a block), and the guess would have nothing to aim at.
 *   2. The relay, when that didn't work (or couldn't: both strict, or unknown): the helper gives
 *      this link a UDP port of its own (RELAY_ACK to the joiner, RELAY to the host, each with a
 *      token); each side sends R_BIND with its token there from its game socket, and the helper
 *      passes everything between the two addresses that bound it. Each side sees the other at the
 *      helper's IP and that port, so the rest of net.c works as for any address: the joiner's sends
 *      to the host go there (helper_route_out) and what comes from there counts as the host's
 *      (helper_route_in). The host knows each relay port's player by its real address (RELAY), so
 *      kicks, votes and reloads go by that player's own IP (helper_relay_peer, net.c ip_of), not by
 *      the helper's, which every relayed player shares. */
#include "arklite.h"

typedef struct { u16 family, port; u32 addr; u8 zero[8]; } SOCKADDR_IN;
typedef struct { char *name; char **aliases; short type, length; char **addrs; } HOSTENT;

__declspec(dllimport) int  WINAPI WSAStartup(u16, void *);
__declspec(dllimport) int  WINAPI sendto(u32, const void *, int, int, const void *, int);
__declspec(dllimport) u32  WINAPI inet_addr(const char *);
__declspec(dllimport) u16  WINAPI htons(u16);
__declspec(dllimport) u16  WINAPI ntohs(u16);
__declspec(dllimport) HOSTENT * WINAPI gethostbyname(const char *);
__declspec(dllimport) u32  WINAPI GetTickCount(void);
__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) u32  WINAPI socket(int, int, int);
__declspec(dllimport) int  WINAPI recvfrom(u32, void *, int, int, void *, int *);
__declspec(dllimport) int  WINAPI ioctlsocket(u32, u32, u32 *);
__declspec(dllimport) int  WINAPI closesocket(u32);

void *memcpy(void *, const void *, unsigned);
void *memset(void *, int, unsigned);

#define HMAGIC          0x50484b41u   /* "AKHP" */
#define HVERSION        1
enum { H_COOKIE = 1, H_BEAT, H_BEAT_ACK, H_LIST_REQ, H_LIST, H_INTRO_REQ, H_INTRO_ACK, H_INTRO, H_RELAY_REQ, H_RELAY_ACK, H_RELAY,
       H_LIST_ALL };
#define LIST_WANT_ALL   1   /* LIST_REQ want: every version's games (LIST_ALL) */
#define RMAGIC          0x4c524b41u  /* "AKRL": a relay port's own packets (R_BIND), never passed on */
enum { R_BIND = 1, R_BIND_ACK };
enum { NAT_UNKNOWN, NAT_OPEN, NAT_STRICT };
#define CAP_GUESS       1            /* INTRO_ACK caps: the NAT kinds are the helper's */
#define CAP_RELAY       2            /* ...and it relays */
#define ROUTES          4
#define HRELAYS         (NET_SLOTS - 1)   /* host: a relay port toward each joiner (8 players and 3 spectators, protocol 35) */
#define GUESS_MS        8000         /* the open side sprays this long after the introduction... */
#define SPRAY_WIDTH     256          /* ...this many ports each way from the strict side's known one... */
#define SPRAY_PER_S     500          /* ...this many knocks a second (12 bytes, 40 with the headers: 20 KB/s) */
#define DIRECT_WAIT_MS  3000         /* no guessing possible: the introduction's knocking alone, this long */
#define RELAY_ASK_MS    2000         /* the relay asked for again this often until the helper answers */
#define RELAY_WAIT_MS   12000        /* relayed: the host silent this long, it can't be reached */
#define BIND_RETRY_MS   500          /* R_BIND again this soon until answered... */
#define BIND_EVERY_MS   15000        /* ...then this often (it keeps this PC's NAT open toward the relay port) */
#define ROUTE_IDLE_MS   120000       /* a route nobody wants or uses goes; so does a host's relay */
#define BEAT_MS         15000        /* host: what its game is, this often (also keeps its NAT open toward the helper) */
#define BEAT_RETRY_MS   2000         /* ...until the helper answers */
#define SILENT_MS       10000        /* no answer this long: the helper is down (said once) */
#define KEY_ASK_MS      1000         /* no key yet: asked again this soon */
#define LIST_PAGE       6
#define LIST_MAX        64
#define ACKS_MAX        16
#define CONNS           2
#define INTROS_MAX      8

#pragma pack(push, 1)
typedef struct { u32 magic; u8 version, type; u16 proto; u32 key; } HHead;
typedef struct { u32 server_id, flags, level, players, max_players, spectators, max_spectators, in_match;
                 char name[48], folder[64], map[48]; } HGame;
typedef struct { u32 addr; u16 port, pad; } HAddr;
typedef struct { u32 addr; u16 port, proto; u32 server_id, level, players, max_players, spectators, max_spectators, in_match;
                 char name[48], folder[64], map[48]; } HEntry;
typedef struct { HEntry e; char version[16]; } HEntryAll;   /* version: the host's ("0.7.0"; "": an older Arklite) */
/* Fields after an older helper's end (stun, want, caps...) are read only when they came: an older
 * helper sends the short packets and ignores the longer ones' tails */
typedef struct { HHead h; HGame g; HAddr stun; char version[16]; } PktBeat;   /* stun: this socket as the STUN server saw it (0: not known) */
typedef struct { HHead h; u32 listed; HAddr a; } PktBeatAck;
typedef struct { HHead h; u32 page, want; } PktListReq;   /* want: LIST_WANT_ALL */

typedef struct { HHead h; u32 total, page, count; HEntry e[LIST_PAGE]; } PktList;
typedef struct { HHead h; u32 total, page, count; HEntryAll e[LIST_PAGE]; } PktListAll;
typedef struct { HHead h; HAddr a; HAddr stun; u32 want; } PktIntroReq;   /* want: guess (this player is trying to reach it) */
typedef struct { HHead h; u32 status; HAddr asked, a; } PktIntroAck;
typedef struct { PktIntroAck o; u32 caps, host_nat, my_nat; } PktIntroAck2;
typedef struct { HHead h; HAddr a; } PktIntro;
typedef struct { PktIntro o; u32 nat, want, host_nat; } PktIntro2;   /* nat: the player's; host_nat: this host's */
typedef struct { HHead h; HAddr a; } PktRelayReq;                    /* the host, as INTRO_ACK named it */
typedef struct { HHead h; u32 status; HAddr asked; u16 port, pad; u32 token[2]; } PktRelayAck;   /* status 1 ok, 0 no such game, 2 refused */
typedef struct { HHead h; HAddr a; u16 port, pad; u32 token[2]; } PktRelay;   /* a: the player, as the helper sees it */
typedef struct { u32 magic; u8 version, type; u16 pad; u32 token[2]; } PktBind;   /* to/from a relay port */
#pragma pack(pop)

typedef char check_entry[sizeof(HEntry) == 196 && sizeof(HEntryAll) == 212 && sizeof(PktListReq) == 12 + 8 ? 1 : -1];
typedef char check_game[sizeof(HGame) == 192 ? 1 : -1];
typedef char check_sizes[sizeof(PktBeat) == 12 + 216 && sizeof(PktIntroReq) == 12 + 20 && sizeof(PktIntroAck2) == 12 + 32 &&
                         sizeof(PktIntro2) == 12 + 20 && sizeof(PktRelayAck) == 12 + 24 && sizeof(PktRelay) == 12 + 20 &&
                         sizeof(PktBind) == 16 ? 1 : -1];

static char g_name[128];
static SOCKADDR_IN g_helper;
static volatile int g_resolved;        /* 0 not yet, 1 looking up, 2 done (g_helper.addr 0: none) */
static int g_on = -1, g_listed = 1;
static u16 g_proto;

typedef struct {
	u32 sock;                          /* 0xffffffff: unused */
	u32 key, key_asked, used_at;
	u32 beat_at, beat_ack_at, first_beat;
	int listed;                        /* the helper's last BEAT_ACK: 1 on the list, 0 refused (full) */
	int told_silent;
	u32 list_page, list_total;         /* LIST pages being asked for */
	int list_logged;                   /* the count the log last said (-1: none yet) */
	int list_wanted;
	HAddr intro[INTROS_MAX];           /* INTRO_REQs waiting for the key */
	u32 nintro;
} Conn;
static Conn g_conn[CONNS] = { { 0xffffffffu }, { 0xffffffffu } };

/* what came, until taken */
static NetServerInfo g_list[LIST_MAX];
static u32 g_list_n, g_list_taken, g_list_serial;
static struct { u32 sock, asked_addr; u16 asked_port; int status; u32 addr; u16 port; } g_acks[ACKS_MAX];
static u32 g_acks_n;                   /* (per socket: the Join list's and a joining game's both ask) */
static struct { u32 addr; u16 port; int spray; } g_intros[8];   /* spray: the host sprays toward it (guessing) */
static u32 g_intros_n;
static int g_listed_news = -1;         /* host: 1 listed, 0 refused, 2 silent: said once by net.c */

/* Joiner: how this socket reaches a host (see "Strict NATs" above) */
enum { ROUTE_DIRECT, ROUTE_GUESSED, ROUTE_RELAY };
typedef struct {
	u32 sock;                          /* 0xffffffff: free */
	HAddr host;                        /* the host as the server list knows it (network order) */
	u32 want_at, ack_at, contact_at, used_at;
	u32 caps, host_nat, my_nat;        /* INTRO_ACK's */
	u32 spray_at, spray_i;
	int kind;                          /* ROUTE_* */
	u16 via;                           /* GUESSED: the host's IP at this port; RELAY: the helper's IP at this port */
	u32 token[2];
	u32 relay_asked_at, relay_at, bind_at, bound_at;
	int refused, said_fail;
} Route;
static Route g_route[ROUTES] = { { 0xffffffffu }, { 0xffffffffu }, { 0xffffffffu }, { 0xffffffffu } };

/* Host: the relay ports the helper opened toward its players (RELAY) */
static struct { u32 sock; u16 port; u32 token[2]; u32 real_addr; u16 real_port; u32 got_at, used_at, bind_at, bound_at; } g_hrel[HRELAYS];

static u32 WINAPI resolver(void *unused)
{
	u8 wsa[400];
	char host[128];
	u32 n = 0, port = 27780;
	WSAStartup(0x0202, wsa);
	while (g_name[n] && g_name[n] != ':' && n + 1 < sizeof host) host[n] = g_name[n], n++;
	host[n] = 0;
	if (g_name[n] == ':') {
		port = 0;
		for (const char *c = g_name + n + 1; *c >= '0' && *c <= '9'; c++) port = port * 10 + (*c - '0');
	}
	memset(&g_helper, 0, sizeof g_helper);
	if (n && port && port < 65536) {
		g_helper.family = 2;
		g_helper.port = htons((u16)port);
		g_helper.addr = inet_addr(host);
		if (g_helper.addr == 0xffffffffu) {
			HOSTENT *h = gethostbyname(host);
			g_helper.addr = 0;
			if (h && h->addrs && h->addrs[0]) memcpy(&g_helper.addr, h->addrs[0], 4);
		}
	}
	if (!g_helper.addr) log_msg("helper: can't find the helper %s: no server list or introductions", g_name);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	g_resolved = 2;
	return 0;
}

static int ready(void)
{
	if (g_on < 0) {
		net_helper_address(g_name, sizeof g_name);   /* (a test build: the dev helper) */
		g_listed = GetPrivateProfileIntA("host", "listed", 1, ini_path()) != 0;
		g_on = g_name[0] != 0;
		if (!g_on) log_msg("helper: off (Arklite.ini [net] helper is empty): no server list or introductions");
	}
	if (!g_on) return 0;
	if (!g_resolved) {
		g_resolved = 1;
		if (!CreateThread(0, 0, resolver, 0, 0, 0)) g_resolved = 2;
		return 0;
	}
	if (g_resolved != 2) return 0;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	return g_helper.addr != 0;
}

/* 1: [net] helper names one (found or still being looked up) */
int helper_on(void)
{
	ready();
	return g_on > 0 && (g_resolved != 2 || g_helper.addr);
}

static Conn *conn(u32 sock, int make)
{
	Conn *old = &g_conn[0];
	for (int i = 0; i < CONNS; i++)
		if (g_conn[i].sock == sock) return &g_conn[i];
	if (!make) return 0;
	for (int i = 1; i < CONNS; i++)
		if (g_conn[i].used_at < old->used_at) old = &g_conn[i];
	memset(old, 0, sizeof *old);
	old->sock = sock;
	old->used_at = GetTickCount();
	old->listed = -1;
	old->list_logged = -1;
	return old;
}

void helper_set_proto(u16 proto) { g_proto = proto; }

/* This Arklite's version as the server list carries it: ARKLITE_VERSION up to its "+commit" */
void helper_version(char *out, u32 size)
{
	u32 n = 0;
	for (const char *c = ARKLITE_VERSION; *c && *c != '+' && n + 1 < size; c++) out[n++] = *c;
	out[n] = 0;
}

int helper_version_is_mine(const char *v)
{
	char mine[16];
	helper_version(mine, sizeof mine);
	return str_len(v) == str_len(mine) && str_ieq_n(v, mine, sizeof mine);
}

static void send_h(Conn *c, void *p, u32 n, u8 type)
{
	HHead *h = p;
	h->magic = HMAGIC;
	h->version = HVERSION;
	h->type = type;
	h->proto = g_proto;
	h->key = c->key;
	sendto(c->sock, p, (int)n, 0, &g_helper, sizeof g_helper);
}

/* no key yet: any request brings it (a 12-byte COOKIE back) */
static int keyed(Conn *c, u32 now)
{
	if (c->key) return 1;
	if (!c->key_asked || now - c->key_asked >= KEY_ASK_MS) {
		PktListReq q;
		memset(&q, 0, sizeof q);
		send_h(c, &q, sizeof q, H_LIST_REQ);
		c->key_asked = now ? now : 1;
	}
	return 0;
}

/* ---- Routes (joiner) and relays (host): see "Strict NATs" at the top ---------------------------- */

static void log_addr(const char *what, u32 addr, u16 port, const char *rest)
{
	const u8 *ip = (const u8 *)&addr;
	log_msg("helper: %s %d.%d.%d.%d:%d%s", what, ip[0], ip[1], ip[2], ip[3], ntohs(port), rest);
}

static Route *route_find(u32 sock, u32 addr, u16 port, int make)
{
	Route *old = &g_route[0];
	for (int i = 0; i < ROUTES; i++)
		if (g_route[i].sock == sock && g_route[i].host.addr == addr && g_route[i].host.port == port) return &g_route[i];
	if (!make) return 0;
	for (int i = 0; i < ROUTES; i++) {
		if (g_route[i].sock == 0xffffffffu) {
			old = &g_route[i];
			break;
		}
		if ((int)(g_route[i].want_at - old->want_at) < 0) old = &g_route[i];
	}
	memset(old, 0, sizeof *old);
	old->sock = sock;
	old->host.addr = addr;
	old->host.port = port;
	return old;
}

/* whether this side sprays (open, toward a strict host), and whether either side can guess */
static int route_sprays(const Route *r) { return (r->caps & CAP_GUESS) && r->my_nat == NAT_OPEN && r->host_nat == NAT_STRICT; }
static int route_guessable(const Route *r)
{
	return (r->caps & CAP_GUESS) && ((r->my_nat == NAT_OPEN && r->host_nat == NAT_STRICT) || (r->my_nat == NAT_STRICT && r->host_nat == NAT_OPEN));
}

static void send_bind(u32 sock, u16 port, const u32 *token)
{
	PktBind b;
	SOCKADDR_IN to = g_helper;
	memset(&b, 0, sizeof b);
	b.magic = RMAGIC;
	b.version = 1;
	b.type = R_BIND;
	b.token[0] = token[0];
	b.token[1] = token[1];
	to.port = port;
	sendto(sock, &b, sizeof b, 0, &to, sizeof to);
}

/* ms from t to now, signed: a time a packet handler took with a fresh GetTickCount can be a little
 * after the frame's now (unsigned, that would read as 49 days) */
static int since(u32 now, u32 t) { return (int)(now - t); }

/* the later of two GetTickCount times, 0 being "never" (not a time after a 24.8-day wrap) */
static u32 later(u32 a, u32 b) { return !a ? b : !b ? a : (int)(b - a) > 0 ? b : a; }

/* host: when relay entry i last mattered (the helper's RELAY, or a packet through it) */
static u32 hrel_last(int i) { return later(g_hrel[i].got_at, g_hrel[i].used_at); }

/* this socket's routes and the host's relays: sprays, relay requests, binds; idle ones go */
static void route_frame(Conn *c, u32 now)
{
	for (int i = 0; i < ROUTES; i++) {
		Route *r = &g_route[i];
		if (r->sock != c->sock) continue;
		if (since(now, later(later(r->want_at, r->used_at), r->contact_at)) > ROUTE_IDLE_MS) {
			r->sock = 0xffffffffu;
			continue;
		}
		if (r->kind == ROUTE_RELAY && (!r->bind_at || since(now, r->bind_at) >= (r->bound_at ? BIND_EVERY_MS : BIND_RETRY_MS))) {
			send_bind(c->sock, r->via, r->token);
			r->bind_at = now ? now : 1;
		}
		if (r->contact_at || !r->ack_at || !r->caps || since(now, r->want_at) > 1500) continue;   /* heard, or nobody wants it now */
		if (r->kind == ROUTE_DIRECT && route_sprays(r) && since(now, r->ack_at) < GUESS_MS) {
			int ms = r->spray_at ? since(now, r->spray_at) : 16;
			u32 n = ms > 0 ? (u32)ms * SPRAY_PER_S / 1000 : 0;
			if (n > 64) n = 64;
			if (n) r->spray_at = now ? now : 1;
			while (n--) {
				int off = (int)(r->spray_i + 1) / 2 * (r->spray_i & 1 ? 1 : -1);
				int port = (int)ntohs(r->host.port) + off;
				r->spray_i = r->spray_i >= 2 * SPRAY_WIDTH ? 0 : r->spray_i + 1;
				if (port >= 1024 && port <= 65535) net_knock(c->sock, r->host.addr, htons((u16)port));
			}
		}
		if ((r->caps & CAP_RELAY) && r->kind != ROUTE_RELAY && !r->refused &&
		    since(now, r->ack_at) >= (route_guessable(r) ? GUESS_MS : DIRECT_WAIT_MS) &&
		    (!r->relay_asked_at || since(now, r->relay_asked_at) >= RELAY_ASK_MS)) {
			PktRelayReq q;
			memset(&q, 0, sizeof q);
			q.a = r->host;
			send_h(c, &q, sizeof q, H_RELAY_REQ);
			if (!r->relay_asked_at) log_addr("asking for the relay toward", r->host.addr, r->host.port, " (no other way through got an answer)");
			r->relay_asked_at = now ? now : 1;
		}
	}
	for (int i = 0; i < HRELAYS; i++) {
		if (g_hrel[i].sock != c->sock || !g_hrel[i].port) continue;
		if (since(now, hrel_last(i)) > ROUTE_IDLE_MS) {
			g_hrel[i].port = 0;
			continue;
		}
		if (!g_hrel[i].bind_at || since(now, g_hrel[i].bind_at) >= (g_hrel[i].bound_at ? BIND_EVERY_MS : BIND_RETRY_MS)) {
			send_bind(c->sock, g_hrel[i].port, g_hrel[i].token);
			g_hrel[i].bind_at = now ? now : 1;
		}
	}
}

/* Joiner: this socket wants the host at addr:port (the server list's address, network order) and
 * hasn't heard it: each frame while so (the Join list's selected server, a joining game) */
void helper_reach(u32 sock, u32 addr, u16 port, u32 now)
{
	Route *r;
	if (!ready()) return;
	r = route_find(sock, addr, port, 1);
	r->want_at = now ? now : 1;
}

/* Joiner: where packets for addr:port really go (rewritten in place): 1 if not there itself */
int helper_route_out(u32 sock, u32 *addr, u16 *port)
{
	Route *r = route_find(sock, *addr, *port, 0);
	if (!r || r->kind == ROUTE_DIRECT) return 0;
	r->used_at = GetTickCount();
	if (r->kind == ROUTE_RELAY) *addr = g_helper.addr;
	*port = r->via;
	return 1;
}

/* Joiner: a packet came from addr:port (rewritten in place to the host's own address when it came
 * by a host's route). knock: an Arklite PKT_COOKIE, which a guessed port must first bring */
void helper_route_in(u32 sock, u32 *addr, u16 *port, int knock)
{
	u32 now = GetTickCount();
	for (int i = 0; i < ROUTES; i++) {
		Route *r = &g_route[i];
		if (r->sock != sock) continue;
		if (*addr == r->host.addr && *port == r->host.port) {
			r->contact_at = now ? now : 1;
			return;
		}
		if (r->kind == ROUTE_DIRECT && knock && *addr == r->host.addr && route_sprays(r) && r->ack_at && since(now, r->ack_at) < GUESS_MS + 4000) {
			char t[40];
			r->kind = ROUTE_GUESSED;
			r->via = *port;
			fmt(t, " (guessed: it answered from port %d)", ntohs(*port));
			log_addr("found a way through to", r->host.addr, r->host.port, t);
		}
		if ((r->kind == ROUTE_GUESSED && *addr == r->host.addr && *port == r->via) ||
		    (r->kind == ROUTE_RELAY && *addr == g_helper.addr && *port == r->via)) {
			if (!r->contact_at && r->kind == ROUTE_RELAY) log_addr("the relay reached", r->host.addr, r->host.port, "");
			r->contact_at = now ? now : 1;
			*addr = r->host.addr;
			*port = r->host.port;
			return;
		}
	}
}

/* Joiner, for the Join list's line: REACH_* about that host on this socket */
int helper_reach_state(u32 sock, u32 addr, u16 port, u32 now)
{
	Route *r = route_find(sock, addr, port, 0);
	if (!r || !r->ack_at || !r->caps) return REACH_NONE;
	if (r->contact_at) return REACH_OK;
	if (r->refused || (r->kind == ROUTE_RELAY && since(now, r->relay_at) > RELAY_WAIT_MS) ||
	    (!(r->caps & CAP_RELAY) && since(now, r->ack_at) > (route_guessable(r) ? GUESS_MS : DIRECT_WAIT_MS) + 2000)) {
		if (!r->said_fail) {
			r->said_fail = 1;
			log_addr("no way through to", r->host.addr, r->host.port,
			         r->refused ? ": the helper refused a relay" : r->kind == ROUTE_RELAY ? ": the host never answered through the relay" : "");
		}
		return REACH_FAILED;
	}
	if (r->kind == ROUTE_RELAY || r->relay_asked_at) return REACH_RELAY;
	return route_guessable(r) ? REACH_GUESS : REACH_DIRECT;
}

/* Host: the player behind a relay address (the helper's IP and a relay port): its own IP
 * (network order), and *port its port as the helper saw it; 0 if a isn't one */
u32 helper_relay_peer(u32 addr, u16 port, u16 *real_port)
{
	if (!g_helper.addr || addr != g_helper.addr) return 0;
	for (int i = 0; i < HRELAYS; i++)
		if (g_hrel[i].port && g_hrel[i].port == port) {
			g_hrel[i].used_at = GetTickCount();
			if (real_port) *real_port = g_hrel[i].real_port;
			return g_hrel[i].real_addr;
		}
	return 0;
}

static void send_intro_reqs(Conn *c)
{
	u32 now = GetTickCount();
	for (u32 i = 0; i < c->nintro; i++) {
		PktIntroReq q;
		Route *r = route_find(c->sock, c->intro[i].addr, c->intro[i].port, 0);
		memset(&q, 0, sizeof q);
		q.a = c->intro[i];
		stun_mapping(c->sock, &q.stun.addr, &q.stun.port);   /* (0: not known) */
		/* the host sprays (it's open, this side strict) while this player wants it, during the guess */
		q.want = r && since(now, r->want_at) < 1500 && !r->contact_at && (!r->ack_at || since(now, r->ack_at) < GUESS_MS);
		send_h(c, &q, sizeof q, H_INTRO_REQ);
	}
	c->nintro = 0;
}

static void send_list_req(Conn *c)
{
	PktListReq q;
	memset(&q, 0, sizeof q);
	q.page = c->list_page;
	q.want = LIST_WANT_ALL;
	send_h(c, &q, sizeof q, H_LIST_REQ);
	c->list_wanted = 0;
}

/* Each frame the socket is open */
void helper_frame(u32 sock, u32 now)
{
	Conn *c;
	if (!ready()) return;
	c = conn(sock, 1);
	c->used_at = now;
	if (!keyed(c, now)) return;
	if (c->nintro) send_intro_reqs(c);
	if (c->list_wanted) send_list_req(c);
	route_frame(c, now);
}

/* host: a BEAT is due (then helper_beat) */
int helper_beat_due(u32 sock, u32 now)
{
	Conn *c;
	if (!ready() || !(c = conn(sock, 0)) || !c->key) return 0;
	if (!c->first_beat) c->first_beat = now ? now : 1;
	if (!c->told_silent && !c->beat_ack_at && now - c->first_beat >= SILENT_MS) {
		c->told_silent = 1;
		g_listed_news = 2;
		log_msg("helper: %s doesn't answer: the game isn't on the server list", g_name);
	}
	return !c->beat_at || now - c->beat_at >= (c->beat_ack_at && c->listed >= 0 ? BEAT_MS : BEAT_RETRY_MS);
}

void helper_beat(u32 sock, const NetServerInfo *g)
{
	Conn *c = conn(sock, 0);
	PktBeat p;
	if (!c) return;
	memset(&p, 0, sizeof p);
	p.g.server_id = g->server_id;
	p.g.flags = g_listed ? 0 : 1;
	p.g.level = g->level;
	p.g.players = g->players;
	p.g.max_players = g->max_players;
	p.g.spectators = g->spectators;
	p.g.max_spectators = g->max_spectators;
	p.g.in_match = g->in_match;
	str_cpy(p.g.name, sizeof p.g.name, g->name);
	str_cpy(p.g.folder, sizeof p.g.folder, g->folder);
	str_cpy(p.g.map, sizeof p.g.map, g->map);
	stun_mapping(sock, &p.stun.addr, &p.stun.port);   /* (the helper tells strict NATs from open ones) */
	helper_version(p.version, sizeof p.version);
	send_h(c, &p, sizeof p, H_BEAT);
	c->beat_at = GetTickCount();
	if (!c->beat_at) c->beat_at = 1;
}

/* host: 1 on the list, 0 refused, 2 the helper is silent, 3 introductions only ([host] listed=0); once */
int helper_take_news(void)
{
	int n = g_listed_news;
	g_listed_news = -1;
	if (n == 1 && !g_listed) n = 3;
	return n;
}

/* The Join list: the games on the list, from the first page */
void helper_list(u32 sock)
{
	Conn *c;
	if (!ready()) return;
	c = conn(sock, 1);
	c->list_page = 0;
	c->list_wanted = 1;
	g_list_n = g_list_taken = 0;
	g_list_serial++;
	helper_frame(sock, GetTickCount());
}

/* the next game the list brought (out->from_addr/from_port its address); 0: none */
int helper_list_next(NetServerInfo *out)
{
	if (g_list_taken >= g_list_n) return 0;
	*out = g_list[g_list_taken++];
	return 1;
}

/* Introduce this socket to the host at addr:port (network order) */
void helper_intro(u32 sock, u32 addr, u16 port)
{
	Conn *c;
	if (!ready()) return;
	c = conn(sock, 1);
	for (u32 i = 0; i < c->nintro; i++)
		if (c->intro[i].addr == addr && c->intro[i].port == port) return;
	if (c->nintro >= INTROS_MAX) return;
	c->intro[c->nintro].addr = addr;
	c->intro[c->nintro].port = port;
	c->intro[c->nintro].pad = 0;
	c->nintro++;
	helper_frame(sock, GetTickCount());
}

/* An INTRO_ACK: the host asked about, whether the helper knows it, and its real address; 0: none */
int helper_intro_ack(u32 sock, u32 *asked_addr, u16 *asked_port, int *known, u32 *addr, u16 *port)
{
	for (u32 k = 0; k < g_acks_n; k++) {
		if (g_acks[k].sock != sock) continue;
		*asked_addr = g_acks[k].asked_addr;
		*asked_port = g_acks[k].asked_port;
		*known = g_acks[k].status;
		*addr = g_acks[k].addr;
		*port = g_acks[k].port;
		g_acks_n--;
		for (u32 i = k; i < g_acks_n; i++) g_acks[i] = g_acks[i + 1];
		return 1;
	}
	return 0;
}

/* host: a player the helper introduced (knock toward it); *spray: also spray cookies at the ports
 * around it (it's behind a strict NAT, this host's is open: see "Strict NATs"); 0: none */
int helper_take_intro(u32 *addr, u16 *port, int *spray)
{
	if (!g_intros_n) return 0;
	g_intros_n--;
	*addr = g_intros[g_intros_n].addr;
	*port = g_intros[g_intros_n].port;
	*spray = g_intros[g_intros_n].spray;
	return 1;
}

/* A packet on sock: 1 if it was the helper's (taken here) */
int helper_packet(u32 sock, const u8 *p, u32 n, const void *from_)
{
	const SOCKADDR_IN *from = from_;
	const HHead *h = (const HHead *)p;
	Conn *c;

	if (g_resolved == 2 && g_helper.addr && from->addr == g_helper.addr && from->port != g_helper.port) {
		const PktBind *b = (const PktBind *)p;   /* a relay port's answer to R_BIND (anything else from there is a player's) */
		if (n != sizeof *b || b->magic != RMAGIC || b->version != 1 || b->type != R_BIND_ACK) return 0;
		for (int i = 0; i < ROUTES; i++)
			if (g_route[i].sock == sock && g_route[i].kind == ROUTE_RELAY && g_route[i].via == from->port &&
			    g_route[i].token[0] == b->token[0] && g_route[i].token[1] == b->token[1] && !g_route[i].bound_at) {
				g_route[i].bound_at = GetTickCount() | 1;
				log_addr("this PC's end of the relay toward", g_route[i].host.addr, g_route[i].host.port, " is open");
			}
		for (int i = 0; i < HRELAYS; i++)
			if (g_hrel[i].sock == sock && g_hrel[i].port == from->port && g_hrel[i].token[0] == b->token[0] &&
			    g_hrel[i].token[1] == b->token[1] && !g_hrel[i].bound_at) {
				g_hrel[i].bound_at = GetTickCount() | 1;
				log_addr("this host's end of the relay for", g_hrel[i].real_addr, g_hrel[i].real_port, " is open");
			}
		return 1;
	}
	if (g_resolved != 2 || !g_helper.addr || from->addr != g_helper.addr || from->port != g_helper.port) return 0;
	if (n < sizeof *h || h->magic != HMAGIC || h->version != HVERSION || !(c = conn(sock, 0))) return 1;
	if (h->type == H_COOKIE) {
		if (h->key && h->key != c->key) {
			if (c->key) log_msg("helper: a new key (the helper restarted?)");
			c->key = h->key;
			c->beat_at = 0;   /* a host's BEAT goes again at once, with it */
		}
		return 1;
	}
	if (!c->key || h->key != c->key) return 1;   /* not the helper's answer to this socket */
	if (h->type == H_BEAT_ACK && n >= sizeof(PktBeatAck)) {
		const PktBeatAck *a = (const PktBeatAck *)p;
		int was = c->listed;
		c->beat_ack_at = GetTickCount();
		c->listed = a->listed != 0;
		if (c->listed != was) {
			const u8 *ip = (const u8 *)&a->a.addr;
			log_msg(c->listed ? "helper: the game is on the server list as %d.%d.%d.%d:%d%s" : "helper: the server list is full (%d.%d.%d.%d:%d)%s",
			        ip[0], ip[1], ip[2], ip[3], ntohs(a->a.port), g_listed ? "" : " (hidden: [host] listed=0)");
			g_listed_news = c->listed;
		}
		c->told_silent = 0;
	} else if ((h->type == H_LIST || h->type == H_LIST_ALL) && n >= 12 + sizeof(HHead)) {
		/* LIST: this protocol's games (an older helper); LIST_ALL: every version's, each with its own */
		const PktList *l = (const PktList *)p;
		int all = h->type == H_LIST_ALL;
		u32 count = l->count, size = all ? sizeof(HEntryAll) : sizeof(HEntry);
		if (l->page != c->list_page) return 1;   /* an old answer */
		if (count > LIST_PAGE || n < sizeof(HHead) + 12 + count * size) return 1;
		for (u32 i = 0; i < count && g_list_n < LIST_MAX; i++) {
			const HEntry *e = all ? &((const PktListAll *)p)->e[i].e : &l->e[i];
			NetServerInfo *o = &g_list[g_list_n++];
			memset(o, 0, sizeof *o);
			o->proto = all ? e->proto : g_proto;
			if (all) {
				memcpy(o->version, ((const PktListAll *)p)->e[i].version, sizeof o->version);
				o->version[sizeof o->version - 1] = 0;
				for (char *s = o->version; *s; s++)
					if ((u8)*s < 0x20 || (u8)*s >= 0x7f) *s = '?';
			} else
				helper_version(o->version, sizeof o->version);
			/* (the same protocol and version string: joinable, unless the handshake finds another build) */
			o->same_version = o->proto == g_proto && (!o->version[0] || helper_version_is_mine(o->version));
			o->from_addr = e->addr;
			o->from_port = e->port;
			o->server_id = e->server_id;
			o->level = e->level;
			o->players = e->players;
			o->max_players = e->max_players;
			o->spectators = e->spectators;
			o->max_spectators = e->max_spectators;
			o->in_match = e->in_match;
			memcpy(o->name, e->name, sizeof o->name);
			memcpy(o->folder, e->folder, sizeof o->folder);
			memcpy(o->map, e->map, sizeof o->map);
			o->name[sizeof o->name - 1] = o->folder[sizeof o->folder - 1] = o->map[sizeof o->map - 1] = 0;
			for (char *s = o->name; *s; s++)
				if ((u8)*s < 0x20 || *s == 0x7f) *s = ' ';
			text_clean(o->name, sizeof o->name, o->name);   /* whole characters beyond ASCII only (text.c) */
			for (char *s = o->map; *s; s++)
				if ((u8)*s < 0x20 || *s == 0x7f) *s = ' ';
		}
		if (!l->page && (int)l->total != c->list_logged) {
			log_msg("helper: the server list has %d game%s%s", l->total, l->total == 1 ? "" : "s", all ? " (every version)" : " of this version");
			c->list_logged = (int)l->total;
		}
		c->list_total = l->total;
		if ((c->list_page + 1) * LIST_PAGE < l->total && g_list_n < LIST_MAX) {   /* the next page */
			c->list_page++;
			send_list_req(c);
		}
	} else if (h->type == H_INTRO_ACK && n >= sizeof(PktIntroAck) && g_acks_n < ACKS_MAX) {
		const PktIntroAck *a = (const PktIntroAck *)p;
		if (n >= sizeof(PktIntroAck2) && a->status) {   /* a helper that tells NAT kinds: the route to that host learns them */
			const PktIntroAck2 *a2 = (const PktIntroAck2 *)p;
			Route *r = route_find(sock, a->a.addr, a->a.port, 0);
			if (!r && (r = route_find(sock, a->asked.addr, a->asked.port, 0))) r->host = a->a;   /* a CGNAT host's real port */
			if (r) {
				static const char *kind[3] = { "unknown", "open", "strict" };
				u32 hn = a2->host_nat < 3 ? a2->host_nat : 0, mn = a2->my_nat < 3 ? a2->my_nat : 0;
				if (!r->ack_at || r->host_nat != hn || r->my_nat != mn) {
					char t[96];
					fmt(t, ": its NAT %s, this PC's %s%s", kind[hn], kind[mn],
					    (a2->caps & CAP_GUESS) && ((mn == NAT_OPEN && hn == NAT_STRICT) || (mn == NAT_STRICT && hn == NAT_OPEN)) ?
					    (mn == NAT_OPEN ? " (this PC guesses its port)" : " (it guesses this PC's port)") : "");
					log_addr("the helper knows", a->a.addr, a->a.port, t);
				}
				if (!r->ack_at) r->ack_at = GetTickCount() | 1;
				r->caps = a2->caps;
				r->host_nat = hn;
				r->my_nat = mn;
			}
		}
		g_acks[g_acks_n].sock = sock;
		g_acks[g_acks_n].asked_addr = a->asked.addr;
		g_acks[g_acks_n].asked_port = a->asked.port;
		g_acks[g_acks_n].status = a->status != 0;
		g_acks[g_acks_n].addr = a->a.addr;
		g_acks[g_acks_n].port = a->a.port;
		g_acks_n++;
	} else if (h->type == H_INTRO && n >= sizeof(PktIntro) && g_intros_n < sizeof g_intros / sizeof g_intros[0]) {
		const PktIntro *a = (const PktIntro *)p;
		const PktIntro2 *a2 = (const PktIntro2 *)p;
		g_intros[g_intros_n].addr = a->a.addr;
		g_intros[g_intros_n].port = a->a.port;
		g_intros[g_intros_n].spray = n >= sizeof *a2 && a2->want && a2->nat == NAT_STRICT && a2->host_nat == NAT_OPEN;
		g_intros_n++;
	} else if (h->type == H_RELAY_ACK && n >= sizeof(PktRelayAck)) {   /* joiner: the relay toward a host */
		const PktRelayAck *a = (const PktRelayAck *)p;
		Route *r = route_find(sock, a->asked.addr, a->asked.port, 0);
		if (r && r->kind != ROUTE_RELAY) {
			if (a->status == 1 && a->port) {
				char t[48];
				r->kind = ROUTE_RELAY;
				r->via = a->port;
				r->token[0] = a->token[0];
				r->token[1] = a->token[1];
				r->relay_at = GetTickCount() | 1;
				r->bind_at = r->bound_at = 0;
				fmt(t, " through the relay (port %d)", ntohs(a->port));
				log_addr("reaching", r->host.addr, r->host.port, t);
			} else if (!r->refused) {
				r->refused = 1;
				log_addr("the helper has no relay for", r->host.addr, r->host.port, a->status ? " (busy, or its traffic limit)" : " (it doesn't know that game)");
			}
		}
	} else if (h->type == H_RELAY && n >= sizeof(PktRelay) && ((const PktRelay *)p)->port) {   /* host: a player comes through a relay port */
		const PktRelay *a = (const PktRelay *)p;
		int k = -1;
		u32 now = GetTickCount();
		for (int i = 0; i < HRELAYS && k < 0; i++)
			if (g_hrel[i].port == a->port && g_hrel[i].sock == sock) k = i;
		if (k >= 0 && g_hrel[k].token[0] == a->token[0] && g_hrel[k].token[1] == a->token[1]) {
			g_hrel[k].got_at = now | 1;   /* (the same relay again: the player still asks) */
			return 1;
		}
		if (k < 0)   /* a free entry, else the one used longest ago */
			for (int i = 0; i < HRELAYS; i++) {
				if (!g_hrel[i].port) {
					k = i;
					break;
				}
				if (k < 0 || (int)(hrel_last(i) - hrel_last(k)) < 0) k = i;
			}
		if (g_hrel[k].port) net_relay_reused(g_helper.addr, g_hrel[k].port);   /* that port's old player is no one now */
		memset(&g_hrel[k], 0, sizeof g_hrel[k]);
		g_hrel[k].sock = sock;
		g_hrel[k].port = a->port;
		g_hrel[k].token[0] = a->token[0];
		g_hrel[k].token[1] = a->token[1];
		g_hrel[k].real_addr = a->a.addr;
		g_hrel[k].real_port = a->a.port;
		g_hrel[k].got_at = now | 1;
		{
			char t[64];
			fmt(t, " comes through the relay (port %d)", ntohs(a->port));
			log_addr("a player at", a->a.addr, a->a.port, t);
		}
	}
	return 1;
}

/* ---- Probes: the master server as a third witness (2026-12-09) ---------------------------------
 * A host whose remote PCs are all at one address (one PC, or one house's) can't tell from their round trips alone whose
 * connection hiccuped (net.c "The host's own
 * connection"; the user's pick, 2026-12-09: "Master server"). The master server is a third PC both reach: while net.c
 * asks for it, a socket of its own sends it a 12-byte packet with no key every PROBE_MS, and the master server answers
 * each at once with its COOKIE (any of them does: the released 0.7.0 one too), which carries the packet's protocol field
 * back as it came: the probe's number. A probe sent while this PC's own connection stalled comes back that much late.
 * 12 + 28 bytes each way, 5 a second: 400 bytes a second, ~1.4 MB an hour of the master server's traffic, only then. */
#define PROBE_MS        200
#define PROBE_N         128          /* probes remembered (25.6 s) */
#define PROBE_SECS      16           /* seconds of round trips for the usual one (as net.c's PING_SECS) */
#define PROBE_LOST_MS   3000         /* a probe not back is late by its age, up to this */

static u32 g_psock = 0xffffffffu;
static u16 g_pseq;
static u32 g_psent[PROBE_N];           /* when each probe went (0: none), by its number % PROBE_N */
static u16 g_pnum[PROBE_N];            /* ...its number */
static int g_prtt[PROBE_N];            /* ...its round trip (-1: not back) */
static u32 g_pnext;
static u16 g_phi[PROBE_SECS];          /* the longest round trip of each of the last PROBE_SECS seconds */
static u8  g_pseen[PROBE_SECS];
static u32 g_psec;
static u32 g_ppoll;                    /* the frame before's read: an answer read now came after it */

static void probe_second(u32 rtt, u32 now)
{
	u32 sec = now / 1000;
	if (sec != g_psec) {
		for (u32 s = 1; s <= PROBE_SECS && s <= sec - g_psec; s++) {
			g_phi[(g_psec + s) % PROBE_SECS] = 0;
			g_pseen[(g_psec + s) % PROBE_SECS] = 0;
		}
		g_psec = sec;
	}
	if (rtt > 0xffff) rtt = 0xffff;
	if (rtt > g_phi[sec % PROBE_SECS]) g_phi[sec % PROBE_SECS] = (u16)rtt;
	g_pseen[sec % PROBE_SECS] = 1;
}

/* the usual round trip to the master server: the shortest of the last seconds' longest (4 seconds at least), -1 not known */
int helper_probe_usual(u32 now)
{
	u32 age = now / 1000 - g_psec, n = 0;
	int best = -1;
	if (g_psock == 0xffffffffu || !g_psec || age >= PROBE_SECS) return -1;
	for (u32 s = 0; s < PROBE_SECS - age; s++) {
		u32 i = (g_psec - s) % PROBE_SECS;
		if (!g_pseen[i]) continue;
		n++;
		if (best < 0 || g_phi[i] < best) best = g_phi[i];
	}
	return n >= 4 ? best : -1;
}

/* Each frame: on, probes go (the socket opened at the first); off, the socket closes */
void helper_probe_frame(u32 now, int on)
{
	u8 buf[64];
	SOCKADDR_IN from;
	int len, n;
	if (!on || !ready()) {
		if (g_psock != 0xffffffffu) {
			closesocket(g_psock);
			g_psock = 0xffffffffu;
			log_msg("helper: probes to the master server stop");
		}
		return;
	}
	u32 prev = g_ppoll;
	g_ppoll = now;
	if (g_psock == 0xffffffffu) {
		u32 nb = 1;
		g_psock = socket(2 /* AF_INET */, 2 /* SOCK_DGRAM */, 17 /* IPPROTO_UDP */);
		if (g_psock == 0xffffffffu) return;
		ioctlsocket(g_psock, 0x8004667e /* FIONBIO */, &nb);
		memset(g_psent, 0, sizeof g_psent);
		memset(g_phi, 0, sizeof g_phi);
		memset(g_pseen, 0, sizeof g_pseen);
		g_psec = 0;
		g_pnext = now;
		log_msg("helper: probes to the master server start (the remote PCs at one address: a witness of whose connection hiccups)");
	}
	for (;;) {
		const HHead *h = (const HHead *)buf;
		u32 i;
		len = sizeof from;
		n = recvfrom(g_psock, buf, sizeof buf, 0, &from, &len);
		if (n < 0) break;
		if (n < (int)sizeof *h || h->magic != HMAGIC || h->type != H_COOKIE || from.addr != g_helper.addr ||
		    from.port != g_helper.port)
			continue;
		i = h->proto % PROBE_N;
		if (!g_psent[i] || g_pnum[i] != h->proto || g_prtt[i] >= 0) continue;
		/* (it came after the frame before's read, or after it went: a long frame of this PC's own isn't its connection,
		 * 2026-12-10 W5: the laptop host's 235 ms frame of a rollback's re-run ticks read as late probes) */
		g_prtt[i] = (int)(prev - g_psent[i]) > 0 ? (int)(prev - g_psent[i]) : 0;
		probe_second((u32)g_prtt[i], now);
	}
	if ((int)(now - g_pnext) >= 0) {
		HHead q;
		u32 i = (u16)(g_pseq + 1) % PROBE_N;
		g_pseq++;
		memset(&q, 0, sizeof q);   /* (key 0: never one the master server gives, so it answers with a COOKIE) */
		q.magic = HMAGIC;
		q.version = HVERSION;
		q.type = H_COOKIE;
		q.proto = g_pseq;
		g_psent[i] = now ? now : 1;
		g_pnum[i] = g_pseq;
		g_prtt[i] = -1;
		sendto(g_psock, &q, sizeof q, 0, &g_helper, sizeof g_helper);
		g_pnext = (int)(now - g_pnext) > PROBE_MS ? now + PROBE_MS : g_pnext + PROBE_MS;
	}
}

/* How late this PC's own connection made the probes sent from..to (ms past the usual round trip; one not back yet
 * by its age), the latest of them; -1: not known (no probes, no usual round trip yet, or none sent then) */
int helper_probe_late(u32 from, u32 to, u32 now)
{
	int usual = helper_probe_usual(now), late = -1;
	if (usual < 0) return -1;
	for (u32 i = 0; i < PROBE_N; i++) {
		int rtt, l;
		if (!g_psent[i] || (int)(g_psent[i] - from) < 0 || (int)(to - g_psent[i]) < 0) continue;
		rtt = g_prtt[i] >= 0 ? g_prtt[i] : (int)(now - g_psent[i]);
		if (rtt > PROBE_LOST_MS) rtt = PROBE_LOST_MS;
		l = rtt > usual ? rtt - usual : 0;
		if (l > late) late = l;
	}
	return late;
}

/* the socket closed: its key and state go */
void helper_closed(u32 sock)
{
	Conn *c = conn(sock, 0);
	if (c) memset(c, 0, sizeof *c), c->sock = 0xffffffffu;
	for (int i = 0; i < ROUTES; i++)
		if (g_route[i].sock == sock) g_route[i].sock = 0xffffffffu;
	for (int i = 0; i < HRELAYS; i++)
		if (g_hrel[i].sock == sock) g_hrel[i].port = 0;
	for (u32 k = 0; k < g_acks_n;)
		if (g_acks[k].sock == sock) {
			g_acks_n--;
			for (u32 i = k; i < g_acks_n; i++) g_acks[i] = g_acks[i + 1];
		} else
			k++;
}
