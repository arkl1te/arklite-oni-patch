#!/usr/bin/env python3
"""Compares the two tick-by-tick desync files a network game writes at its first DESYNC.

    tools/desync_ticks.py Arklite-desyncticks-host_*.bin Arklite-desyncticks-join_*.bin [ticks to show, default 2]

Each file holds the last 256 ticks up to the tick whose state hash differed: per tick, the
state after it (both RNG seeds, Konoko's input state gs+0xb8, each character in use and its
active data) and the inputs it ran with. Prints the first tick where anything differs and what:
the inputs of that tick and the one before, the seeds, and every 4-byte value of the characters
(as desync_diff.py, without the fields each PC's drawing writes and pairs of pointers). Inputs that
differ alone don't count (a guess a rollback corrects, a joiner's input before it's in the game). Only the first TRING_CHARS (4)
characters are in these files: on a map with AIs, compare the Arklite-desync-*.bin pair too."""
import struct
import sys

CHR_SIZE, ACTIVE_SIZE = 0x16A0, 0x2838
IMG = CHR_SIZE + ACTIVE_SIZE

# fields each PC's drawing or sound card writes (as akr_diff.py)
RENDER = {0x163C, 0x1640, 0x1660, 0x166C, 0x15F4}
RENDER |= {CHR_SIZE + o for o in (0x2218, 0x221C, 0x2220, 0x2224, 0x27E8, 0x27FC)}
RENDER |= {CHR_SIZE + 0x1CA8 + 16 * i + 4 for i in range(16)}
# each PC's own addresses (ONtCharacterParticleInstance: +0 definition, +4 reference, +8 the
# particle, +0xc body part): the animation's particles at active +0x1ca8, its TRtParticle list
# at +0x1da8, the super particles at +0x1db0. A Windows joiner's heap reached 0x3e000000, where
# addresses look like floats (0.2), so the pointer test below can't tell them apart.
RENDER |= {CHR_SIZE + 0x1CA8 + 16 * i + k for i in range(16) for k in (0, 8)} | {CHR_SIZE + 0x1DA8}
RENDER |= {CHR_SIZE + 0x1DB0 + 16 * i + k for i in range(16) for k in (4, 8)}
# active +0x4 is a pointer too: a Windows joiner's 0x48e20068 against the host's 0x0edbfd08 (2026-11-28, v0.6.0) is
# past the pointer test's range, and the tool stopped there at the window's first tick instead of the real difference
RENDER |= {CHR_SIZE + 0x4}
# active +0x18c (lastParticleDamageRef) is a particle reference: block, slot, class and salt in that PC's own particle
# pool, which decorative particles fill differently on each PC. Unhashed; it differed for 250 ticks before a real
# desync (2026-11-29, v0.6.0) and the tool stopped there
RENDER |= {CHR_SIZE + 0x18C}
MASKS = {4: ~0x4000 & 0xFFFFFFFF, 0x1604: 0xFF, 0x161C: 0xFF}
# the stun counters (active +0x1c94 dizzy/block, +0x1c98 stagger/staggerStun, u16 each) are never pointers:
# staggerStun 0x0023 against 0 (0x00230000 / 0) passed the pointer test and hid a desync's cause (2026-11-26)
MASKS.update({CHR_SIZE + 0x1C94: 0xFFFFFFFF, CHR_SIZE + 0x1C98: 0xFFFFFFFF})


def pointer(v):
    if v == 0 or (0x00100000 <= v < 0x30000000 and not v & 3):
        return True
    return 0x80 <= v >> 24 <= 0x87


# Oni-4GB.exe's heap goes past 0x30000000, where pointer() can't follow (floats of 2.0 and up look the same).
# A field whose value on one PC is a sure heap address (as a float: under 1e-9) is a pointer field: the other
# PC's may be any address. chr+0x188 (currentPathnode), +0x8c8, +0xf7c, +0x116c, +0x1170 read as differences
# from tick 1 with Oni-4GB on Windows against Linux (2026-11-30 StressTest dev tests)
def low_pointer(v):
    return 0x00100000 <= v < 0x30000000 and not v & 3


def any_pointer(v):
    return v == 0 or (v >= 0x00100000 and not v & 3)


def f(v):
    return struct.unpack("<f", struct.pack("<I", v))[0]


def load(path):
    data = open(path, "rb").read()
    magic, version, tick, n, npl, nchars, img, rec = struct.unpack_from("<8I", data)
    if magic != 0x54444B41 or version != 1 or img != IMG:
        sys.exit(f"{path}: not an Arklite tick-by-tick desync file")
    # A record holds the inputs of the players' places only (net.c TickRec input[PLS]), but from
    # 2026-11-15 (spectator places) to 0.6.0 the header gave every netcode place (8): take the
    # count from the record's size, which is always right.
    npl = (rec - 24 - 48 - nchars * (8 + IMG)) // 48
    ticks, pos = {}, 32
    for _ in range(n):
        t, s0, s1, nplayers, guessed, nc = struct.unpack_from("<6I", data, pos)
        q = pos + 24
        inputs = [struct.unpack_from("<12I", data, q + p * 48) for p in range(npl)]
        q += npl * 48
        gs_input = struct.unpack_from("<12I", data, q)
        q += 48
        chars = {}
        for c in range(nc):
            index = struct.unpack_from("<I", data, q + c * (8 + IMG))[0]
            chars[index] = data[q + c * (8 + IMG) + 8 : q + c * (8 + IMG) + 8 + IMG]
        ticks[t] = dict(seeds=(s0, s1), nplayers=nplayers, guessed=guessed, inputs=inputs[:nplayers],
                        gs_input=gs_input, chars=chars)
        pos += rec
    return tick, ticks


def char_diffs(a, b):
    out = []
    for o in range(0, IMG, 4):
        if o in RENDER:
            continue
        x, y = struct.unpack_from("<I", a, o)[0], struct.unpack_from("<I", b, o)[0]
        m = MASKS.get(o, 0xFFFFFFFF)
        # the flags words are never pointers: 0x10009000 against 0x10008000 (BeingThrown) looked
        # like two heap addresses and was left out (2026-11-20 reports)
        if x & m == y & m or (o not in MASKS and pointer(x) and pointer(y)):
            continue
        if o not in MASKS and ((low_pointer(x) and any_pointer(y)) or (low_pointer(y) and any_pointer(x))):
            continue
        out.append((o, x, y))
    return out


def where(o):
    return f"chr+{o:#x}" if o < CHR_SIZE else f"act+{o - CHR_SIZE:#x}"


def name(img):
    return img[0x14:0x14 + 32].split(b"\0")[0].decode("latin-1")


def words(r):
    return " ".join(f"{w:08x}" for w in r)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    show = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    (ta, a), (tb, b) = load(sys.argv[1]), load(sys.argv[2])
    common = sorted(set(a) & set(b))
    print(f"desync at tick {ta} / {tb}; ticks in both files: {common[0] if common else '-'}..{common[-1] if common else '-'}")
    shown = 0
    for t in common:
        x, y = a[t], b[t]
        problems = []
        # inputs alone aren't where the games split (they're shown for the tick that is): one PC's guess
        # that a rollback corrected later, and around a join the host's zeros for a player not yet in
        # against the joiner's own input (2026-11-21: both came 70 and 250 ticks before the real split)
        if x["seeds"] != y["seeds"]:
            problems.append("seeds")
        diffs = {}
        for i in sorted(set(x["chars"]) | set(y["chars"])):
            if i not in x["chars"] or i not in y["chars"]:
                problems.append(f"#{i} only in one")
                continue
            d = char_diffs(x["chars"][i], y["chars"][i])
            if d:
                diffs[i] = d
        if not problems and not diffs:
            continue
        print(f"\n=== after tick {t}: " + ", ".join(problems + [f"#{i} {len(d)} values" for i, d in diffs.items()]))
        for k in (t - 1, t):
            if k in a and k in b:
                for p in range(max(len(a[k]["inputs"]), len(b[k]["inputs"]))):
                    ia = a[k]["inputs"][p] if p < len(a[k]["inputs"]) else ()
                    ib = b[k]["inputs"][p] if p < len(b[k]["inputs"]) else ()
                    mark = "" if ia == ib else "   <-- differs"
                    print(f"  tick {k} player {p + 1} input A {words(ia)}{mark}")
                    if mark:
                        print(f"  tick {k} player {p + 1} input B {words(ib)}")
                print(f"  tick {k} guessed A {a[k]['guessed']:#x} B {b[k]['guessed']:#x}; seeds A {a[k]['seeds'][0]:08x}/{a[k]['seeds'][1]:08x} B {b[k]['seeds'][0]:08x}/{b[k]['seeds'][1]:08x}")
        if x["gs_input"] != y["gs_input"]:
            print(f"  gs+0xb8 A {words(x['gs_input'])}\n  gs+0xb8 B {words(y['gs_input'])}")
        for i, d in diffs.items():
            print(f"  #{i} {name(x['chars'][i])}: {len(d)} values differ")
            for o, va, vb in d[:80]:
                print(f"    {where(o):12} {va:08x} {vb:08x}   {f(va):<14.6g} {f(vb):<14.6g}")
        shown += 1
        if shown >= show:
            break
    if not shown:
        print("no tick differs in what both files hold")


if __name__ == "__main__":
    main()
