#!/usr/bin/env python3
"""Compares the two tick-by-tick desync files a network game writes at its first DESYNC.

    tools/desync_ticks.py Arklite-desyncticks-host_*.bin Arklite-desyncticks-join_*.bin [ticks to show, default 2]

Each file holds the last 256 ticks up to the tick whose state hash differed: per tick, the
state after it (both RNG seeds, Konoko's input state gs+0xb8, each character in use and its
active data) and the inputs it ran with. Prints the first tick where anything differs and what:
the inputs of that tick and the one before, the seeds, and every 4-byte value of the characters
(as desync_diff.py, without the fields each PC's drawing writes and pairs of pointers). Inputs that
differ alone don't count (a guess a rollback corrects, a joiner's input before it's in the game). Only the first TRING_CHARS (4)
characters are in these files: on a map with AIs, compare the Arklite-desync-*.bin pair too.

Files written from 2026-12-05 (version 2) also hold, per tick, how many draws the tick made from the
effects stream and which particle classes made them. When those differ, the classes are listed in the
order they first drew in that tick: the first one marked is the likeliest place the PCs' effects came
apart ("every character equal, only the effects seed apart"); those after it may differ only because
the stream had already shifted."""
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
    if magic != 0x54444B41 or version not in (1, 2) or img != IMG:
        sys.exit(f"{path}: not an Arklite tick-by-tick desync file")
    extra = DRAWS_SIZE if version >= 2 else 0   # net.c TickRec's draws, after the characters
    # A record holds the inputs of the players' places only (net.c TickRec input[PLS]), but from
    # 2026-11-15 (spectator places) to 0.6.0 the header gave every netcode place (8): take the
    # count from the record's size, which is always right.
    npl = (rec - extra - 24 - 48 - nchars * (8 + IMG)) // 48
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
        draws = None
        if extra:
            total, other, more = struct.unpack_from("<3I", data, pos + rec - extra)
            by = {}
            for i in range(DRAW_CLASSES):
                c, k = struct.unpack_from("<2H", data, pos + rec - extra + 12 + 4 * i)
                if k:
                    by[c] = k
            draws = dict(total=total, other=other, more=more, by=by)
        ticks[t] = dict(seeds=(s0, s1), nplayers=nplayers, guessed=guessed, inputs=inputs[:nplayers],
                        gs_input=gs_input, chars=chars, draws=draws)
        pos += rec
    names = {}
    if extra and data[pos:pos + 4] == b"AKCN":
        for q in range(pos + 4, len(data) - 67, 68):
            names[struct.unpack_from("<I", data, q)[0]] = data[q + 4:q + 68].split(b"\0")[0].decode("latin-1")
    return tick, ticks, names


DRAW_CLASSES = 14
DRAWS_SIZE = 12 + 4 * DRAW_CLASSES   # arklite.h TickDraws


def draw_lines(x, y, names):
    """The two PCs' effects-stream draws of one tick, the classes whose counts differ first"""
    out = [f"  effects draws: A {x['total']} B {y['total']}; outside any particle class: A {x['other']} B {y['other']}"
           + (f"; of classes past the list: A {x['more']} B {y['more']}" if x["more"] or y["more"] else "")]
    # in the order the classes first drew in the tick (the PC that names more of them, then the other's own): the
    # first one marked is the likeliest origin, the ones after it may differ only because the stream had shifted
    first, second = (y, x) if len(y["by"]) > len(x["by"]) else (x, y)
    rows = list(first["by"]) + [c for c in second["by"] if c not in first["by"]]
    for c in rows:
        ka, kb = x["by"].get(c, 0), y["by"].get(c, 0)
        out.append(f"    class {c:4} {names.get(c, '?'):32} A {ka:5} B {kb:5}" + ("" if ka == kb else "   <-- differs"))
    return out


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
    (ta, a, na), (tb, b, nb) = load(sys.argv[1]), load(sys.argv[2])
    names = {**nb, **na}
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
        both_draws = x["draws"] is not None and y["draws"] is not None
        if both_draws and x["draws"] != y["draws"]:
            problems.append("effects draws")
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
        if both_draws and (x["draws"] != y["draws"] or x["seeds"][1] != y["seeds"][1]):
            print("\n".join(draw_lines(x["draws"], y["draws"], names)))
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
