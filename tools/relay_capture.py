#!/usr/bin/env python3
"""relay_capture.py FILE.akrc [--packets]: what a relay of the dev helper passed (arklite_helper.py --relay-capture).

Prints when the relay opened, when each side bound, the packets and bytes each way with their Arklite packet
types (net.c PKT_*), each second's rate, and the gaps: a side silent for GAP_MS or more. --packets lists every
packet (time, side, type, size, dropped).
"""
import struct
import sys
import time
from collections import Counter

CAP_HEAD = struct.Struct("<4sIHHQ")
CAP_REC = struct.Struct("<IBH")
CAP_PLAYER, CAP_DROPPED, CAP_BOUND = 1, 2, 4
NET_HEAD = struct.Struct("<IHBBI")   # net.c PktHead: magic, protocol, type, pad, key
NET_MAGIC = 0x544E4B41               # "AKNT"
TYPES = ["?", "HELLO", "START", "INPUT", "BYE", "LOBBY", "NAME", "MAP_LIST_REQ", "MAP_LIST", "MAP_REQ", "MAP_DATA",
         "INFO_REQ", "INFO", "CHAT", "CHAT_ACK", "END", "NAMES", "HIST_REQ", "HIST", "COOKIE", "L0_REQ", "L0_DATA", "VOTE"]
GAP_MS = 500
SIDES = ("host", "player")


def kind(payload):
    if len(payload) < NET_HEAD.size:
        return f"short ({len(payload)} bytes)"
    magic, proto, t, _, _ = NET_HEAD.unpack_from(payload)
    if magic != NET_MAGIC:
        return "not Arklite's"
    return TYPES[t] if t < len(TYPES) else f"type {t}"


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    data = open(sys.argv[1], "rb").read()
    listing = "--packets" in sys.argv[2:]
    if len(data) < CAP_HEAD.size:
        print("not a capture: too short")
        return 1
    magic, version, port, _, opened = CAP_HEAD.unpack_from(data)
    if magic != b"AKRC" or version != 1:
        print("not a capture (or a newer version)")
        return 1
    print(f"relay port {port}, opened {time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime(opened / 1000))} UTC")
    at = CAP_HEAD.size
    packets, nbytes, dropped = [0, 0], [0, 0], [0, 0]
    types = [Counter(), Counter()]
    per_second = [Counter(), Counter()]
    last, gaps, end = [None, None], [], 0
    while at + CAP_REC.size <= len(data):
        ms, flags, n = CAP_REC.unpack_from(data, at)
        payload = data[at + CAP_REC.size:at + CAP_REC.size + n]
        at += CAP_REC.size + n
        if len(payload) < n:
            print(f"(cut short at {ms} ms: the relay was still open, or the file was cut)")
            break
        side = flags & CAP_PLAYER
        end = ms
        if flags & CAP_BOUND:
            print(f"{ms / 1000:9.3f} s  the {SIDES[side]} bound")
            continue
        k = kind(payload)
        if listing:
            print(f"{ms / 1000:9.3f} s  {SIDES[side]:6} {k:12} {n:5} bytes" + ("  DROPPED" if flags & CAP_DROPPED else ""))
        if flags & CAP_DROPPED:
            dropped[side] += 1
            continue
        packets[side] += 1
        nbytes[side] += n
        types[side][k] += 1
        per_second[side][ms // 1000] += n
        if last[side] is not None and ms - last[side] >= GAP_MS:
            gaps.append((last[side], ms, side))
        last[side] = ms
    secs = max(end / 1000, 0.001)
    print(f"{end / 1000:.1f} s captured")
    for side in (0, 1):
        print(f"from the {SIDES[side]}: {packets[side]} packets, {nbytes[side]} bytes ({nbytes[side] / secs / 1000:.1f} KB/s), "
              f"{dropped[side]} dropped")
        if per_second[side]:
            print(f"  busiest second: {max(per_second[side].values()) / 1000:.1f} KB")
        print("  " + ", ".join(f"{k} {c}" for k, c in types[side].most_common()))
    if gaps:
        print(f"gaps of {GAP_MS} ms or more:")
        for a, b, side in gaps[:50]:
            print(f"  {SIDES[side]:6} silent {a / 1000:.3f}-{b / 1000:.3f} s ({b - a} ms)")
        if len(gaps) > 50:
            print(f"  ... {len(gaps) - 50} more")
    return 0


if __name__ == "__main__":
    sys.exit(main())
