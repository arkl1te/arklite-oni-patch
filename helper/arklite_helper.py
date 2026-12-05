#!/usr/bin/env python3
"""Arklite helper: the server list and introductions for Oni multiplayer games (Arklite.dll).

One UDP port, Python 3 standard library only. It carries game traffic only for relayed players
(--relay-ports, below).

- A host sends BEAT every 15 s from its game socket: what its game is (name, map, players). The
  helper lists it under the address and port the packets came from, which is the host's NAT
  mapping, the one players must send to. BEAT_ACK tells the host it's listed, and its address.
- The Join list asks LIST: the games of the same protocol, in pages of LIST_PAGE. A LIST_REQ with
  want bit 0 (WANT_ALL, Arklite 0.7.0) gets LIST_ALL instead: every protocol's games, its own first,
  each entry with the host's Arklite version (BEAT's tail after the STUN address; "" from an older
  Arklite). Its Join list shows the other versions' games in gray. A LIST_REQ without want (an
  older Arklite) gets LIST exactly as before.
- A player that wants to reach a host asks INTRO_REQ with the host's address (the port may be the
  default one: a host behind CGNAT gets a random public port, found by its IP if only one host is
  there). The helper sends the host INTRO with the player's address, and the host knocks toward it,
  which opens the host's NAT for the player (hole punching). INTRO_ACK tells the player the host's
  real address and port (after the one asked about).

Strict NATs (Arklite.dll helper.c "Strict NATs"):
- BEAT and INTRO_REQ may carry the sender's address as a STUN server saw it. The same as the address
  the helper sees: an open NAT (one public port for every destination); different: a strict one (a
  new port per destination); none: unknown. INTRO_ACK tells the player both kinds and the caps
  (CAP_GUESS, CAP_RELAY), INTRO tells the host both and whether the player wants guessing now. The
  open side guesses the strict side's port (the game does that; the helper only tells the kinds).
- RELAY_REQ (a player, after guessing didn't work): the helper opens a UDP port of its own for this
  player and host (--relay-ports), with a random token for each side: RELAY_ACK to the player,
  RELAY to the host (with the player's address, so the host kicks and counts the player by its own
  IP). Each side sends R_BIND with its token to that port from its game socket; from then on the
  port passes every packet from one side's address to the other's, and nothing from anyone else.
  The same player asking again gets the same relay. A relay closes when it hasn't passed anything for
  RELAY_IDLE_S (or wasn't bound by both in RELAY_BIND_S). Limits: relays per player IP and per game,
  bytes a second per relay, and a daily byte budget for all relays (--relay-gb-per-day), both
  directions counted with IP/UDP headers, in and out (as the provider counts them).

For testing the above (the dev helper):
- --events logs each event as it happens: games listed (and their NAT kind), introductions (both
  kinds, the STUN port, whether guessing was asked), relays asked for, opened, refused (why), bound,
  rate-limited and closed (packets and bytes each way). Addresses appear only as tags ("ip3fa2:41234"):
  the IP's keyed hash with a secret made at random each start, so a run's log tells the same IP
  apart from another but never says which IP it is. Ports stay (port guessing is about them).
- --relay-capture DIR keeps every packet each relay passes (or drops over its limits), one file per
  relay, DIR/<UTC time>_port<N>.akrc: "AKRC", version 1, the relay port, the UTC time it opened (ms);
  then a record per packet: ms since it opened (u32), flags (u8: 1 from the player, else the host;
  2 dropped; 4 a side bound, no payload: tokens are never written), length (u16), the payload. No
  addresses. It holds the game's traffic, chat included. Files older than REPORT_KEEP_DAYS go, and
  the oldest when DIR holds more than --relay-capture-max-mb (a relay still open stops capturing then).
  tools/relay_capture.py reads them.

Safety:
- Every request needs the key of its sender's address (a keyed hash only the helper can make, sent
  back in a 12-byte COOKIE to any request of 12 bytes or more). Only the real owner of an address
  sees its key, so nobody can list a game for, get a list sent to, or be introduced as someone
  else's address, and no answer ever goes to an address that didn't ask for it.
- Packets per address are limited (a token bucket), and so are games per IP and introductions per
  game.
- Addresses live only in memory and go when a game stops sending BEAT for EXPIRE_S. The log has
  counts, never addresses (--events: tags, see above).

Problem reports (TCP, the same port number; --reports DIR, off without it):
- Arklite sends one when a network game goes out of sync (desync), a player drops (drop), Oni
  crashed (crash, at its next start), its memory guard stopped a bad free (heap), a warm-up or
  match of 30 s or more ended (match: with its recording, .akn) and when a player types /bug (bug:
  a note, a screenshot and the recording so far): the log, the machine and setup dump and the
  dumps, cleaned on the player's PC (no addresses or absolute paths; names and chat stay), each
  file an LZ4 block, up to 7 files and 12 MB packed (Arklite 0.6.0). One report per connection: "AKRP", version, body length, the body
  (Arklite version, source hash, reason, player slot, tick, session ID, the files), answered "OK".
- Kept in DIR/<day>/<session>/<slot>-<reason>-<time>-<n>/: info.json and each file as <name>.lz4.
  With --by-commit (the dev helper, for test builds): DIR/<commit>/<day>/..., the commit taken from the
  sender's Arklite version (0.6.0+aae9b9f), "unknown" without one.
  The sender's address is never written (it only rate-limits, in memory: reports and bytes an hour
  per IP, so every PC of a LAN behind one address gets its match reports in). Reports older than
  REPORT_KEEP_DAYS go, and the oldest go first when DIR holds more than --reports-max-mb.
"""
import argparse
import json
import re
import shutil
import hashlib
import hmac
import os
import select
import signal
import socket
import struct
import sys
import time

MAGIC = 0x50484B41          # "AKHP"
VERSION = 1
HEAD = struct.Struct("<IBBHI")  # magic, version, type, game protocol, key
COOKIE, BEAT, BEAT_ACK, LIST_REQ, LIST, INTRO_REQ, INTRO_ACK, INTRO, RELAY_REQ, RELAY_ACK, RELAY, LIST_ALL = range(1, 13)
WANT_ALL = 1                # LIST_REQ want: every protocol's games (LIST_ALL)
NAT_UNKNOWN, NAT_OPEN, NAT_STRICT = 0, 1, 2
CAP_GUESS, CAP_RELAY = 1, 2
RMAGIC = 0x4C524B41         # "AKRL": a relay port's own packets
BIND = struct.Struct("<IBBHII")              # magic, version, type (1 bind, 2 its answer), pad, token
R_BIND, R_BIND_ACK = 1, 2

GAME = struct.Struct("<IIIIIIII48s64s48s")   # server_id, flags, level, players, max_players, spectators, max_spectators, in_match, name, folder, map
ENTRY = struct.Struct("<IHHIIIIIII48s64s48s")  # addr, port (network order bytes as stored), proto, then GAME without flags
VER = struct.Struct("<16s")                  # BEAT's tail after the STUN address, LIST_ALL's after each ENTRY: the host's Arklite version
ADDR = struct.Struct("<4sHH")                # IPv4 address and port (both network order), status/pad
FLAG_HIDDEN = 1                              # host: introductions only, not on the list
RELAY_IDLE_S = 120          # a relay that passed nothing for this long closes...
RELAY_BIND_S = 30           # ...and one both sides didn't bind in this long
RELAY_PER_PLAYER_IP = 2    # (--relay-per-ip: a test of many PCs behind one address needs more)
RELAY_PER_GAME = 11        # Arklite 0.7.0+ (game protocol 35): 8 players and 3 spectators, a dedicated server's
                           # own place being its own: up to 11 joiners a game, each its own relay
RELAY_RATE = 2 << 20        # bytes a second through one relay (a match is ~30 KB/s each way; downloads more)...
RELAY_BURST = 4 << 20       # ...with this many at once
RELAY_REUSE_S = 300         # a closed relay's port waits this long before it's given again (the host forgets it)
CAP_HEAD = struct.Struct("<4sIHHQ")          # --relay-capture: "AKRC", version, relay port, pad, UTC ms it opened
CAP_REC = struct.Struct("<IBH")              # ms since it opened, flags, length; the payload follows
CAP_PLAYER, CAP_DROPPED, CAP_BOUND = 1, 2, 4
NAT_NAMES = {NAT_UNKNOWN: "unknown", NAT_OPEN: "open", NAT_STRICT: "strict"}

LIST_PAGE = 6               # entries per LIST (12 + 12 + 6 * 196 = 1200 bytes)
EXPIRE_S = 45               # a game that stopped sending BEAT for this long goes
MAX_GAMES = 2000
MAX_GAMES_PER_IP = 4
RATE = 20.0                 # packets per second per address...
BURST = 40.0                # ...with this many at once
INTRO_RATE = 10.0           # introductions per second per game...
INTRO_BURST = 20.0
COOKIE_RATE = 2000.0        # cookies per second in all (an answer to anyone who asks)
LOG_EVERY_S = 3600

REPORT_MAGIC = 0x50524B41   # "AKRP"
REPORT_HEAD = struct.Struct("<III")          # magic, version, body length
REPORT_INFO = struct.Struct("<32sIIII40sI")  # version, source hash, reason, slot, tick, session, files
REPORT_FILE = struct.Struct("<64sII")        # name, raw size, packed size
REPORT_MAX = 16 << 20       # a report's body, at most
REPORT_FILE_MAX = 64 << 20  # a file unpacked, at most
REPORT_FILES = 8
REPORT_RATE = 120.0 / 3600  # reports per second per IP: 120 an hour (0.6.0 sends one per warm-up or match from every
REPORT_BURST = 40.0         # PC, and players behind one address share it), with this many at once
REPORT_BYTES_RATE = (256 << 20) / 3600   # bytes per second per IP: 256 MB an hour...
REPORT_BYTES_BURST = 128 << 20           # ...with this many at once (a flood can't push everyone's reports out)
REPORT_CONNS = 6            # connections at once (each holds up to REPORT_MAX in memory)...
REPORT_CONNS_PER_IP = 2     # ...and from one IP (a slow sender can't keep everyone else's out)
REPORT_IDLE_S = 60          # a connection that sent nothing for this long is closed...
REPORT_TIMEOUT_S = 900      # ...and one that hasn't sent its report by then (12 MB on a slow upload takes minutes)
REPORT_KEEP_DAYS = 30
REASONS = {1: "desync", 2: "crash", 3: "drop", 4: "heap", 5: "match", 6: "bug", 7: "memory"}


class Bucket:
    __slots__ = ("tokens", "at")

    def __init__(self, burst):
        self.tokens = burst
        self.at = time.monotonic()

    def take(self, rate, burst, now, amount=1.0):
        self.tokens = min(burst, self.tokens + (now - self.at) * rate)
        self.at = now
        if self.tokens < amount:
            return False
        self.tokens -= amount
        return True


class Game:
    __slots__ = ("addr", "proto", "fields", "flags", "last", "intros", "nat", "version")

    def __init__(self, addr):
        self.addr = addr
        self.intros = Bucket(INTRO_BURST)
        self.nat = NAT_UNKNOWN
        self.version = bytes(VER.size)


def nat_of(addr, raw):
    """The NAT kind from an ADDR as a STUN server saw the sender, against the address seen here"""
    ip, port_n, _ = ADDR.unpack_from(raw)
    if ip == b"\0\0\0\0":
        return NAT_UNKNOWN
    return NAT_OPEN if (socket.inet_ntoa(ip), socket.ntohs(port_n)) == addr else NAT_STRICT


class Relay:
    """One relayed player and host: a UDP port of the helper's own (see the top)"""
    __slots__ = ("sock", "port", "game", "player", "tokens", "peers", "made", "last", "bucket", "packets", "bytes", "dropped",
                 "cap", "cap_path")

    def __init__(self, sock, port, game, player, now):
        self.sock = sock
        self.port = port
        self.game = game          # the host's address (the game's key)
        self.player = player      # the player's address as the helper sees it
        self.tokens = (os.urandom(8), os.urandom(8))   # host's, player's
        self.peers = [None, None]   # the addresses that bound it: host, player
        self.made = self.last = now
        self.bucket = Bucket(RELAY_BURST)
        self.packets = [0, 0]       # passed from the host, from the player
        self.bytes = [0, 0]
        self.dropped = 0
        self.cap = None             # --relay-capture: its file, open
        self.cap_path = None


class Capture:
    """--relay-capture: every packet a relay passes, a file per relay (see the top)"""

    def __init__(self, folder, max_bytes):
        self.folder = folder
        self.max_bytes = max_bytes
        self.count = lambda what: None
        self.used = 0
        os.makedirs(folder, exist_ok=True)
        self.tidy(())

    def tidy(self, open_paths):
        """Old files go, then the oldest while over the limit; returns the bytes kept"""
        files = []
        for e in os.scandir(self.folder):
            if e.is_file() and e.name.endswith(".akrc"):
                st = e.stat()
                files.append((st.st_mtime, e.path, st.st_size))
        files.sort()
        used = sum(f[2] for f in files)
        for mtime, path, size in files:
            if path in open_paths:
                continue
            if time.time() - mtime > REPORT_KEEP_DAYS * 86400 or used > self.max_bytes:
                try:
                    os.remove(path)
                    used -= size
                    self.count("capture: deleted")
                except OSError:
                    pass
        self.used = used
        return used

    def open(self, r, open_paths):
        """r's file, opened: its path, or None (the folder is full, or it can't be made)"""
        if self.tidy(open_paths) >= self.max_bytes:
            return None
        name = time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + f"_port{r.port}.akrc"
        path = os.path.join(self.folder, name)
        try:
            f = open(path, "xb", buffering=1 << 16)
        except OSError:
            return None
        f.write(CAP_HEAD.pack(b"AKRC", 1, r.port, 0, int(time.time() * 1000)))
        self.used += CAP_HEAD.size
        r.cap, r.cap_path = f, path
        return path

    def write(self, r, now, flags, data):
        if r.cap is None:
            return
        n = CAP_REC.size + len(data)
        if self.used + n > self.max_bytes:
            self.close(r)
            self.count("capture: full")
            return
        try:
            r.cap.write(CAP_REC.pack(max(0, min(int((now - r.made) * 1000), 0xFFFFFFFF)), flags, len(data)) + data)
        except OSError:
            self.close(r)
            return
        self.used += n

    def flush(self, relays):
        for r in relays:
            if r.cap is not None:
                try:
                    r.cap.flush()
                except OSError:
                    pass

    def close(self, r):
        if r.cap is not None:
            try:
                r.cap.close()
            except OSError:
                pass
            r.cap = None


class Reports:
    """The TCP side: one problem report per connection (see the top)."""

    def __init__(self, sock, folder, max_bytes, count, by_commit=False):
        self.sock = sock
        self.folder = folder
        self.by_commit = by_commit
        self.max_bytes = max_bytes
        self.count = count
        self.conns = {}           # socket -> [buffer, opened at, ip, last data at]
        self.buckets = {}         # ip -> [reports Bucket, bytes Bucket] (memory only)
        self.serial = 0
        os.makedirs(folder, exist_ok=True)

    def sockets(self):
        return [self.sock] + list(self.conns)

    def close(self, c):
        self.conns.pop(c, None)
        try:
            c.close()
        except OSError:
            pass

    def accept(self, now):
        for _ in range(16):
            try:
                c, addr = self.sock.accept()
            except (BlockingIOError, OSError):
                return
            if len(self.conns) >= REPORT_CONNS or sum(1 for st in self.conns.values() if st[2] == addr[0]) >= REPORT_CONNS_PER_IP:
                self.count("report refused: busy")
                c.close()
                continue
            c.setblocking(False)
            self.conns[c] = [bytearray(), now, addr[0], now]

    def readable(self, c, now):
        st = self.conns.get(c)
        if st is None:
            return
        try:
            data = c.recv(1 << 16)
        except BlockingIOError:
            return
        except OSError:
            self.close(c)
            return
        if not data:
            self.close(c)
            return
        buf = st[0]
        buf += data
        st[3] = now
        if len(buf) >= REPORT_HEAD.size:
            magic, version, n = REPORT_HEAD.unpack_from(buf)
            if magic != REPORT_MAGIC or version != 1 or n > REPORT_MAX or n < REPORT_INFO.size:
                self.count("report refused: not one")
                self.close(c)
                return
            if len(buf) >= REPORT_HEAD.size + n:
                self.finish(c, bytes(buf[REPORT_HEAD.size:REPORT_HEAD.size + n]), st[2], now)

    def finish(self, c, body, ip, now):
        b = self.buckets.get(ip)
        if b is None:
            b = self.buckets[ip] = [Bucket(REPORT_BURST), Bucket(REPORT_BYTES_BURST)]
        answer = b"NO\0\0"
        if not b[0].take(REPORT_RATE, REPORT_BURST, now):
            self.count("report refused: too many")
        elif not b[1].take(REPORT_BYTES_RATE, REPORT_BYTES_BURST, now, float(len(body))):
            self.count("report refused: too many bytes")
        else:
            try:
                self.store(body)
                answer = b"OK\0\0"
                self.count("reports stored")
            except (ValueError, OSError, struct.error):
                self.count("report refused: bad")
        try:
            c.send(answer)
        except OSError:
            pass
        self.close(c)

    @staticmethod
    def text(raw):
        return raw.split(b"\0", 1)[0].decode("ascii", "replace")

    def store(self, body):
        version, src_hash, reason, slot, tick, session, nfiles = REPORT_INFO.unpack_from(body)
        if nfiles > REPORT_FILES:
            raise ValueError
        session = re.sub(r"[^A-Za-z0-9-]", "", self.text(session))[:40] or "none"
        files, pos = [], REPORT_INFO.size
        for _ in range(nfiles):
            name, raw, packed = REPORT_FILE.unpack_from(body, pos)
            pos += REPORT_FILE.size
            name = re.sub(r"[^A-Za-z0-9._-]", "_", self.text(name))[:64].lstrip(".") or "file"
            if raw > REPORT_FILE_MAX or pos + packed > len(body):
                raise ValueError
            files.append((name, raw, body[pos:pos + packed]))
            pos += packed
        t = time.gmtime()
        self.serial += 1
        base = self.folder
        if self.by_commit:
            m = re.search(r"\+([0-9a-f]{7,40})", self.text(version))
            base = os.path.join(self.folder, m.group(1) if m else "unknown")
        where = os.path.join(base, time.strftime("%Y-%m-%d", t), session,
                             f"{slot if slot < 64 else 'x'}-{REASONS.get(reason, 'other')}-{time.strftime('%H%M%S', t)}-{self.serial}")
        os.makedirs(where, exist_ok=True)
        info = {"arklite": self.text(version), "source": f"{src_hash:08x}", "reason": REASONS.get(reason, str(reason)),
                "slot": slot, "tick": tick, "session": session, "received_utc": time.strftime("%Y-%m-%d %H:%M:%S", t),
                "files": [{"name": n, "size": r, "packed": len(d)} for n, r, d in files]}
        for n, _, d in files:
            with open(os.path.join(where, n + ".lz4"), "wb") as f:
                f.write(d)
        with open(os.path.join(where, "info.json"), "w") as f:
            json.dump(info, f, indent=1)

    def expire(self, now):
        for c in [c for c, st in self.conns.items() if now - st[3] > REPORT_IDLE_S or now - st[1] > REPORT_TIMEOUT_S]:
            self.count("report closed: too slow")
            self.close(c)
        for ip in [ip for ip, b in self.buckets.items() if now - max(b[0].at, b[1].at) > 3 * 3600]:
            del self.buckets[ip]

    def tidy(self):
        """Days older than REPORT_KEEP_DAYS go, then the oldest days while over the size limit (with
        --by-commit, every commit's days together)."""
        bases = [self.folder]
        if self.by_commit:
            bases = [os.path.join(self.folder, c) for c in os.listdir(self.folder) if os.path.isdir(os.path.join(self.folder, c))]
        days = sorted((d, os.path.join(b, d)) for b in bases for d in os.listdir(b) if re.fullmatch(r"\d{4}-\d{2}-\d{2}", d))
        cutoff = time.strftime("%Y-%m-%d", time.gmtime(time.time() - REPORT_KEEP_DAYS * 86400))
        for d, path in [x for x in days if x[0] < cutoff]:
            shutil.rmtree(path, ignore_errors=True)
        days = [x for x in days if x[0] >= cutoff]

        def size(path):
            total = 0
            for root, _, names in os.walk(path):
                for n in names:
                    try:
                        total += os.path.getsize(os.path.join(root, n))
                    except OSError:
                        pass
            return total
        sizes = {path: size(path) for _, path in days}
        total = sum(sizes.values())
        while days and total > self.max_bytes:
            _, path = days.pop(0)
            shutil.rmtree(path, ignore_errors=True)
            total -= sizes[path]


class Helper:
    def __init__(self, sock, per_ip=MAX_GAMES_PER_IP, relay_ports=(), relay_bind="0.0.0.0", relay_bytes_per_day=0, events=False,
                 capture=None, relay_per_ip=RELAY_PER_PLAYER_IP):
        self.sock = sock
        self.relay_per_ip = relay_per_ip
        self.per_ip = per_ip
        self.relay_free = {p: 0.0 for p in relay_ports}   # port -> when it was let go (monotonic)
        self.relay_bind = relay_bind
        self.relays = {}          # socket -> Relay
        self.relay_of = {}        # (player addr, game addr) -> Relay
        self.relay_budget = relay_bytes_per_day
        self.relay_day = None
        self.relay_bytes = 0
        self.secret = os.urandom(32)
        self.games = {}           # (ip, port) -> Game
        self.buckets = {}         # (ip, port) -> Bucket
        self.cookies = Bucket(COOKIE_RATE)
        self.counts = {}
        self.logged_at = time.monotonic()
        self.events = events
        self.capture = capture
        self.tag_secret = os.urandom(32)

    def count(self, what):
        self.counts[what] = self.counts.get(what, 0) + 1

    def event(self, text):
        if self.events:
            print(text, flush=True)

    def tag(self, addr):
        """--events: an address as "ip<keyed hash>:port" (see the top)"""
        ip, port = addr
        return "ip" + hmac.new(self.tag_secret, socket.inet_aton(ip), hashlib.sha256).hexdigest()[:4] + f":{port}"

    def stun_note(self, addr, raw):
        """--events: what the sender's STUN address says next to the one seen here"""
        ip, port_n, _ = ADDR.unpack_from(raw)
        if ip == b"\0\0\0\0":
            return "no STUN address"
        same = socket.inet_ntoa(ip) == addr[0]
        return f"STUN port {socket.ntohs(port_n)}" + ("" if same else " on another IP")

    def key_of(self, addr):
        ip, port = addr
        d = hmac.new(self.secret, socket.inet_aton(ip) + struct.pack(">H", port), hashlib.sha256).digest()
        return struct.unpack("<I", d[:4])[0] or 1

    def send(self, addr, ptype, proto, body=b""):
        try:
            self.sock.sendto(HEAD.pack(MAGIC, VERSION, ptype, proto, self.key_of(addr)) + body, addr)
        except OSError:
            self.count("send failed")

    def packet(self, data, addr, now):
        if len(data) < HEAD.size:
            return
        magic, version, ptype, proto, key = HEAD.unpack_from(data)
        if magic != MAGIC or version != VERSION:
            return
        b = self.buckets.get(addr)
        if b is None:
            if len(self.buckets) > 100000:
                self.expire(now, force=True)
            b = self.buckets[addr] = Bucket(BURST)
        if not b.take(RATE, BURST, now):
            self.count("over the rate")
            return
        if key != self.key_of(addr):
            # its key, no bigger than what came (and in all no faster than COOKIE_RATE)
            if self.cookies.take(COOKIE_RATE, COOKIE_RATE, now):
                self.send(addr, COOKIE, proto)
                self.count("cookie")
            return
        body = data[HEAD.size:]
        if ptype == BEAT and len(body) >= GAME.size:
            self.beat(addr, proto, body, now)
        elif ptype == LIST_REQ and len(body) >= 4:
            want = struct.unpack_from("<I", body, 4)[0] if len(body) >= 8 else 0   # (an older Arklite: no want)
            if want & WANT_ALL:
                self.list_all(addr, proto, struct.unpack_from("<I", body)[0], now)
            else:
                self.list(addr, proto, struct.unpack_from("<I", body)[0], now)
        elif ptype == INTRO_REQ and len(body) >= ADDR.size:
            self.intro(addr, proto, body, now)
        elif ptype == RELAY_REQ and len(body) >= ADDR.size:
            self.relay_req(addr, proto, body, now)

    def caps(self):
        return CAP_GUESS | (CAP_RELAY if self.relay_free or self.relays else 0)

    def beat(self, addr, proto, body, now):
        g = self.games.get(addr)
        if g is None:
            if len(self.games) >= MAX_GAMES or sum(1 for a in self.games if a[0] == addr[0]) >= self.per_ip:
                self.send(addr, BEAT_ACK, proto, struct.pack("<I", 0) + ADDR.pack(socket.inet_aton(addr[0]), socket.htons(addr[1]), 0))
                self.count("game refused: full")
                return
            g = self.games[addr] = Game(addr)
            self.count("game listed")
            self.event(f"game {self.tag(addr)} listed (protocol {proto}, " +
                       (self.stun_note(addr, body[GAME.size:]) if len(body) >= GAME.size + ADDR.size else "no STUN address") + ")")
            g.nat = None
        f = GAME.unpack_from(body)
        nat = g.nat
        if len(body) >= GAME.size + ADDR.size:   # (an older Arklite sends no STUN address: unknown)
            g.nat = nat_of(addr, body[GAME.size:])
        elif g.nat is None:
            g.nat = NAT_UNKNOWN
        if g.nat != nat:
            self.event(f"game {self.tag(addr)}: NAT {NAT_NAMES[g.nat]}" + (f" (was {NAT_NAMES[nat]})" if nat is not None else ""))
        if len(body) >= GAME.size + ADDR.size + VER.size:   # (an older Arklite sends no version)
            g.version = VER.unpack_from(body, GAME.size + ADDR.size)[0]
        g.proto = proto
        g.flags = f[1]
        g.fields = (f[0],) + f[2:]
        g.last = now
        self.send(addr, BEAT_ACK, proto, struct.pack("<I", 1) + ADDR.pack(socket.inet_aton(addr[0]), socket.htons(addr[1]), 0))

    def list(self, addr, proto, page, now):
        games = sorted((g for g in self.games.values() if g.proto == proto and not g.flags & FLAG_HIDDEN and now - g.last < EXPIRE_S),
                       key=lambda g: (g.fields[7], g.addr))   # by name, then address: pages stay in order
        part = games[page * LIST_PAGE:(page + 1) * LIST_PAGE]
        body = struct.pack("<III", len(games), page, len(part))
        for g in part:
            body += ENTRY.pack(struct.unpack("<I", socket.inet_aton(g.addr[0]))[0], socket.htons(g.addr[1]), g.proto, *g.fields)
        self.send(addr, LIST, proto, body)
        self.count("list")

    def list_all(self, addr, proto, page, now):
        """LIST_ALL: every protocol's games, the asker's own first, each with its version"""
        games = sorted((g for g in self.games.values() if not g.flags & FLAG_HIDDEN and now - g.last < EXPIRE_S),
                       key=lambda g: (g.proto != proto, g.fields[7], g.addr))   # (pages stay in order)
        part = games[page * LIST_PAGE:(page + 1) * LIST_PAGE]
        body = struct.pack("<III", len(games), page, len(part))
        for g in part:
            body += ENTRY.pack(struct.unpack("<I", socket.inet_aton(g.addr[0]))[0], socket.htons(g.addr[1]), g.proto, *g.fields)
            body += VER.pack(g.version)
        self.send(addr, LIST_ALL, proto, body)
        self.count("list (every version)")

    def find(self, ip, port, now):
        g = self.games.get((ip, port))
        if g and now - g.last < EXPIRE_S:
            return g
        same = [g for g in self.games.values() if g.addr[0] == ip and now - g.last < EXPIRE_S]
        return same[0] if len(same) == 1 else None

    def intro(self, addr, proto, body, now):
        raw, port_n, _ = ADDR.unpack_from(body)
        ip, port = socket.inet_ntoa(raw), socket.ntohs(port_n)
        g = self.find(ip, port, now)
        asked = ADDR.pack(raw, port_n, 0)
        nat, want = NAT_UNKNOWN, 0
        if len(body) >= 2 * ADDR.size + 4:   # (an older Arklite: no STUN address, no want)
            nat = nat_of(addr, body[ADDR.size:])
            want = struct.unpack_from("<I", body, 2 * ADDR.size)[0] & 1
        if g is None or g.proto != proto or g.addr == addr:
            self.send(addr, INTRO_ACK, proto, struct.pack("<I", 0) + asked + asked)
            self.count("intro: no such game")
            self.event(f"intro: player {self.tag(addr)} asked for {self.tag((ip, port))}: no such game (protocol {proto})")
            return
        if g.intros.take(INTRO_RATE, INTRO_BURST, now):
            self.send(g.addr, INTRO, proto, ADDR.pack(socket.inet_aton(addr[0]), socket.htons(addr[1]), 0) + struct.pack("<III", nat, want, g.nat))
            self.count("intro")
            guess = want and nat != NAT_UNKNOWN and g.nat != NAT_UNKNOWN and nat != g.nat
            if guess:
                self.count("intro: port guessing")
            if self.events:
                stun = self.stun_note(addr, body[ADDR.size:]) if len(body) >= 2 * ADDR.size + 4 else "an older Arklite"
                what = ("guessing asked: the " + ("host" if nat == NAT_STRICT else "player") + " guesses" if guess else
                        "guessing asked, nothing to guess" if want else "no guessing asked")
                self.event(f"intro: player {self.tag(addr)} (NAT {NAT_NAMES[nat]}, {stun}) to game {self.tag(g.addr)} "
                           f"(NAT {NAT_NAMES[g.nat]}), {what}")
        else:
            self.count("intro: over the rate")
            self.event(f"intro: player {self.tag(addr)} to game {self.tag(g.addr)}: over the rate")
        self.send(addr, INTRO_ACK, proto, struct.pack("<I", 1) + asked + ADDR.pack(socket.inet_aton(g.addr[0]), socket.htons(g.addr[1]), 0) +
                  struct.pack("<III", self.caps(), g.nat, nat))

    # ---- relays (see the top) ----

    def relay_req(self, addr, proto, body, now):
        raw, port_n, _ = ADDR.unpack_from(body)
        g = self.find(socket.inet_ntoa(raw), socket.ntohs(port_n), now)
        asked = ADDR.pack(raw, port_n, 0)

        def answer(status, r=None):
            self.send(addr, RELAY_ACK, proto, struct.pack("<I", status) + asked +
                      (struct.pack("<HH", socket.htons(r.port), 0) + r.tokens[1] if r else bytes(12)))
        if g is None or g.proto != proto or g.addr == addr:
            self.count("relay: no such game")
            self.event(f"relay: player {self.tag(addr)} asked for {self.tag((socket.inet_ntoa(raw), socket.ntohs(port_n)))}: no such game")
            return answer(0)
        r = self.relay_of.get((addr, g.addr))
        if r is None:
            self.relay_new_day()
            why = ("no relay port free" if not self.relay_free else
                   f"{self.relay_per_ip} relays for that player's IP already"
                   if sum(1 for x in self.relays.values() if x.player[0] == addr[0]) >= self.relay_per_ip else
                   f"{RELAY_PER_GAME} relays for that game already"
                   if sum(1 for x in self.relays.values() if x.game == g.addr) >= RELAY_PER_GAME else
                   "the day's budget is spent" if self.relay_budget and self.relay_bytes >= self.relay_budget else None)
            if why:
                self.count("relay refused: busy or over the budget")
                self.event(f"relay: player {self.tag(addr)} to game {self.tag(g.addr)} refused: {why}")
                return answer(2)
            port = min(self.relay_free, key=lambda p: self.relay_free[p])   # the one let go longest ago
            if now - self.relay_free[port] < RELAY_REUSE_S and self.relay_free[port]:
                self.count("relay refused: no port rested")
                self.event(f"relay: player {self.tag(addr)} to game {self.tag(g.addr)} refused: no port rested {RELAY_REUSE_S} s yet")
                return answer(2)
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            try:
                s.bind((self.relay_bind, port))
            except OSError as e:
                s.close()
                self.count("relay refused: port in use")
                self.event(f"relay: port {port} can't be opened ({e}): player {self.tag(addr)} refused")
                self.relay_free[port] = now
                return answer(2)
            s.setblocking(False)
            del self.relay_free[port]
            r = self.relays[s] = self.relay_of[(addr, g.addr)] = Relay(s, port, g.addr, addr, now)
            self.count("relay opened")
            cap = self.capture.open(r, {x.cap_path for x in self.relays.values() if x.cap is not None}) if self.capture else None
            self.event(f"relay port {port} opened: player {self.tag(addr)}, game {self.tag(g.addr)}" +
                       (f", captured to {os.path.basename(cap)}" if cap else ", not captured (the folder is full)" if self.capture else ""))
        else:
            self.event(f"relay port {r.port}: player {self.tag(addr)} asked again")
        answer(1, r)
        # the host hears of it (again: it may have missed the first)
        self.send(g.addr, RELAY, proto, ADDR.pack(socket.inet_aton(addr[0]), socket.htons(addr[1]), 0) +
                  struct.pack("<HH", socket.htons(r.port), 0) + r.tokens[0])

    def relay_new_day(self):
        day = time.strftime("%Y-%m-%d", time.gmtime())
        if day != self.relay_day:
            if self.relay_day is not None and self.relay_bytes:
                print(f"relays: {self.relay_bytes} bytes on {self.relay_day}", flush=True)
            self.relay_day = day
            self.relay_bytes = 0

    def relay_packet(self, r, data, addr, now):
        if len(data) == BIND.size:
            magic, version, ptype, _, t0, t1 = BIND.unpack(data)
            if magic == RMAGIC and version == 1 and ptype == R_BIND:
                tok = struct.pack("<II", t0, t1)
                for side in (0, 1):
                    if hmac.compare_digest(tok, r.tokens[side]):
                        if r.peers[side] != addr:
                            self.count("relay bound" if r.peers[side] is None else "relay rebound")
                            self.event(f"relay port {r.port}: the {('host', 'player')[side]} " +
                                       ("bound" if r.peers[side] is None else "bound again") + f" from {self.tag(addr)}")
                            if self.capture:
                                self.capture.write(r, now, CAP_BOUND | (CAP_PLAYER if side else 0), b"")
                        r.peers[side] = addr
                        r.last = now
                        try:
                            r.sock.sendto(BIND.pack(RMAGIC, 1, R_BIND_ACK, 0, t0, t1), addr)
                        except OSError:
                            pass
                        return
                return
        if addr == r.peers[0]:
            to, side = r.peers[1], 0
        elif addr == r.peers[1]:
            to, side = r.peers[0], 1
        else:
            return                      # nobody that bound it
        if to is None:
            return
        cost = 2 * (len(data) + 28)     # in and out, with the IPv4/UDP headers
        if not r.bucket.take(RELAY_RATE, RELAY_BURST, now, float(len(data))):
            self.count("relay: over the rate")
            self.relay_dropped(r, now, side, data, "over its rate")
            return
        self.relay_new_day()
        if self.relay_budget and self.relay_bytes >= self.relay_budget:
            self.count("relay: over the day's budget")
            self.relay_dropped(r, now, side, data, "the day's budget is spent")
            return
        try:
            r.sock.sendto(data, to)
        except OSError:
            return
        self.relay_bytes += cost
        r.last = now
        r.packets[side] += 1
        r.bytes[side] += len(data)
        if self.capture:
            self.capture.write(r, now, CAP_PLAYER if side else 0, data)

    def relay_dropped(self, r, now, side, data, why):
        if not r.dropped:
            self.event(f"relay port {r.port}: dropping packets: {why}")
        r.dropped += 1
        if self.capture:
            self.capture.write(r, now, CAP_DROPPED | (CAP_PLAYER if side else 0), data)

    def relay_close(self, r, now, why):
        self.relays.pop(r.sock, None)
        if self.relay_of.get((r.player, r.game)) is r:
            del self.relay_of[(r.player, r.game)]
        try:
            r.sock.close()
        except OSError:
            pass
        self.relay_free[r.port] = now
        self.count("relay closed: " + why)
        if self.capture:
            self.capture.close(r)
        self.event(f"relay port {r.port} closed ({why}) after {now - r.made:.0f} s: from the host {r.packets[0]} packets, "
                   f"{r.bytes[0]} bytes; from the player {r.packets[1]} packets, {r.bytes[1]} bytes; {r.dropped} dropped")

    def relay_expire(self, now):
        for r in list(self.relays.values()):
            if now - r.last >= RELAY_IDLE_S:
                self.relay_close(r, now, "idle")
            elif (r.peers[0] is None or r.peers[1] is None) and now - r.made >= RELAY_BIND_S:
                self.relay_close(r, now, "never bound")

    def expire(self, now, force=False):
        for a in [a for a, g in self.games.items() if now - g.last >= EXPIRE_S]:
            del self.games[a]
        for a in [a for a, b in self.buckets.items() if force or now - b.at > 60]:
            del self.buckets[a]

    def log(self, now):
        if now - self.logged_at < LOG_EVERY_S:
            return
        self.logged_at = now
        what = ", ".join(f"{k} {v}" for k, v in sorted(self.counts.items())) or "nothing"
        relays = f", {len(self.relays)} relays open, {self.relay_bytes} relay bytes today" if self.relay_free or self.relays else ""
        print(f"{len(self.games)} games listed{relays}; last hour: {what}", flush=True)
        self.counts.clear()

    def run(self, reports=None):
        last_expire = last_tidy = time.monotonic()
        if reports:
            reports.tidy()
        while True:
            r, _, _ = select.select([self.sock] + list(self.relays) + (reports.sockets() if reports else []), [], [], 5.0)
            now = time.monotonic()
            for s in r:
                rl = self.relays.get(s)
                if rl is None:
                    continue
                for _ in range(256):
                    try:
                        data, addr = s.recvfrom(2048)
                    except BlockingIOError:
                        break
                    except OSError:
                        continue
                    self.relay_packet(rl, data, addr, now)
            if reports:
                for c in r:
                    if c is reports.sock:
                        reports.accept(now)
                    elif c is not self.sock and c not in self.relays:
                        reports.readable(c, now)
                if now - last_tidy >= 3600:
                    reports.tidy()
                    last_tidy = now
            if self.sock in r:
                for _ in range(256):
                    try:
                        data, addr = self.sock.recvfrom(2048)
                    except BlockingIOError:
                        break
                    except OSError:
                        continue
                    self.packet(data, addr, now)
            if now - last_expire >= 5:
                self.expire(now)
                self.relay_expire(now)
                if self.capture:
                    self.capture.flush(self.relays.values())
                if reports:
                    reports.expire(now)
                last_expire = now
            self.log(now)


def main():
    p = argparse.ArgumentParser(description="Arklite helper: server list and introductions for Oni multiplayer")
    p.add_argument("--bind", default="0.0.0.0")
    p.add_argument("--port", type=int, default=27780)
    p.add_argument("--games-per-ip", type=int, default=MAX_GAMES_PER_IP, help="for tests on one PC")
    p.add_argument("--reports", help="folder for problem reports (TCP on the same port); none: off")
    p.add_argument("--reports-max-mb", type=int, default=4000, help="the reports folder's size limit")
    p.add_argument("--by-commit", action="store_true", help="file reports under the sender's commit (the dev helper)")
    p.add_argument("--relay-ports", default="", help="UDP ports for relays, as FIRST-LAST (none: no relays)")
    p.add_argument("--relay-gb-per-day", type=float, default=20.0, help="all relays' traffic a day, in and out (0: no limit)")
    p.add_argument("--events", action="store_true", help="log each event as it happens, addresses as tags (the dev helper)")
    p.add_argument("--relay-capture", help="folder to keep every relayed packet in, a file per relay (the dev helper); none: off")
    p.add_argument("--relay-capture-max-mb", type=int, default=2000, help="the capture folder's size limit")
    p.add_argument("--relay-per-ip", type=int, default=RELAY_PER_PLAYER_IP,
                   help="relays one player's IP address may hold at once (a lab of many PCs behind one address needs more)")
    a = p.parse_args()
    ports = ()
    if a.relay_ports:
        first, _, last = a.relay_ports.partition("-")
        ports = range(int(first), int(last or first) + 1)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((a.bind, a.port))
    s.setblocking(False)
    print(f"Arklite helper on UDP {a.bind}:{a.port}", flush=True)
    capture = Capture(a.relay_capture, a.relay_capture_max_mb << 20) if a.relay_capture and ports else None
    helper = Helper(s, a.games_per_ip, ports, a.bind, int(a.relay_gb_per_day * 1e9), a.events, capture, a.relay_per_ip)
    if capture:
        capture.count = helper.count
    if ports:
        print(f"relays on UDP {a.bind}:{ports[0]}-{ports[-1]}, {a.relay_gb_per_day:g} GB a day" +
              (f", captured into {a.relay_capture} (up to {a.relay_capture_max_mb} MB)" if capture else ""), flush=True)
    if a.events:
        print("events logged as they happen (addresses as tags)", flush=True)
    reports = None
    if a.reports:
        t = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        t.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        t.bind((a.bind, a.port))
        t.listen(32)
        t.setblocking(False)
        reports = Reports(t, a.reports, a.reports_max_mb << 20, helper.count, a.by_commit)
        print(f"problem reports on TCP {a.bind}:{a.port} into {a.reports}", flush=True)
    def stop(*_):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop)   # (systemd's stop: the open captures are closed whole)
    try:
        helper.run(reports)
    except KeyboardInterrupt:
        pass
    finally:
        if capture:
            for r in list(helper.relays.values()):
                capture.close(r)
    return 0


if __name__ == "__main__":
    sys.exit(main())
