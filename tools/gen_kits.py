#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""(NOTTURNO) the drum kits and the sampler's mu-law table -> firmware/gen/obv_kits.h (committed).
Kit 0 is the ITALO kit as it was; the others are it with each group (kick, snares, clap, hats, toms, perc) moved:
semitones, decay factors, pitch drop, noise colour, levels. Made here, so a kit costs the chip nothing."""
import sys

INST = ["KICK", "RIM", "SNARE", "CLAP", "SNARE2", "TOMLO", "HATC", "TOMMID", "HATP", "TOMHI", "HATO", "BELL"]
F = ["p8", "p8b", "t", "n", "pdep", "pms", "ncut", "nmode", "tlev", "nlev", "pan", "kind", "snap"]
BP, HP, RAW = 0, 1, 2
TONE, METAL, BELL, CLAP = 0, 1, 2, 3
BASE = {
    "KICK": (8199, 0, 300, 7, 24, 32, 0, RAW, 96, 30, 0, TONE, 0),
    "RIM": (23654, 0, 22, 18, 0, 1, 100, BP, 70, 64, -10, TONE, 1),
    "SNARE": (13824, 16389, 110, 200, 4, 20, 95, HP, 80, 104, 6, TONE, 1),
    "CLAP": (0, 0, 0, 170, 0, 1, 86, BP, 0, 127, -6, CLAP, 1),
    "SNARE2": (14846, 17152, 70, 130, 3, 15, 101, HP, 70, 108, 8, TONE, 1),
    "TOMLO": (11008, 0, 320, 40, 8, 70, 90, BP, 127, 18, -30, TONE, 0),
    "HATC": (0, 0, 45, 0, 0, 1, 118, HP, 100, 0, 22, METAL, 0),
    "TOMMID": (12557, 0, 280, 35, 8, 60, 92, BP, 127, 18, -6, TONE, 0),
    "HATP": (0, 0, 90, 0, 0, 1, 118, HP, 90, 0, 22, METAL, 0),
    "TOMHI": (13824, 0, 240, 30, 8, 50, 95, BP, 127, 18, 24, TONE, 0),
    "HATO": (0, 0, 420, 0, 0, 1, 116, HP, 95, 0, 26, METAL, 0),
    "BELL": (18612, 20396, 300, 0, 0, 1, 100, BP, 110, 0, 14, BELL, 0),
}
GROUP = {"KICK": "k", "RIM": "p", "SNARE": "s", "CLAP": "c", "SNARE2": "s", "TOMLO": "t", "TOMMID": "t", "TOMHI": "t",
         "HATC": "h", "HATP": "h", "HATO": "h", "BELL": "p"}
# per group: st semitones, t / n decay factors, dep pitch drop +, pms its time x, cut +, tl / nl level x.
# kit: name, drive (Q8, 256 = as it is), hold (samples a value is held: a low sample rate, 1 = off), bits dropped,
# metal: the hats' six squares moved (semitones)
LEVEL = {"CASSETTA": 41, "ABISSO": 51, "GHIACCIO": 96, "MOTORE": 30, "PALAZZETT": 54, "VELLUTO": 72}   # Q6, after the drive: about as loud as ITALO
KITS = [
    ("ITALO", 256, 1, 0, 0, {}),
    ("NEON", 288, 1, 0, 4, {"k": dict(st=2, t=.7, dep=10, pms=.6, nl=1.8), "s": dict(st=3, t=.7, n=.62, cut=8), "c": dict(n=.65, cut=5),
                         "h": dict(t=.7, cut=5), "t": dict(st=3, t=.7), "p": dict(st=2, t=.7)}),
    ("VELLUTO", 224, 1, 0, -5, {"k": dict(st=-2, t=1.15, dep=-12, pms=1.3, nl=.2), "s": dict(st=-3, t=1.2, n=.8, cut=-12, nl=.72), "c": dict(n=.85, cut=-9, nl=.8),
                             "h": dict(t=.9, cut=-12, tl=.9), "t": dict(st=-2, t=1.2, nl=.3), "p": dict(st=-3, t=.9, tl=.8)}),
    ("CROMO", 300, 1, 0, 9, {"k": dict(st=2, t=.9, dep=12, pms=.7, nl=2.4), "s": dict(st=5, t=1.5, n=.9, cut=6, tl=1.2), "c": dict(cut=9),
                         "h": dict(t=1.35, cut=2), "t": dict(st=5, t=.9, dep=6), "p": dict(st=7, t=1.6)}),
    ("CASSETTA", 520, 2, 3, -3, {"k": dict(st=-1, t=.9, nl=1.4), "s": dict(st=-1, n=.85, cut=-5, nl=1.1), "c": dict(cut=-5),
                             "h": dict(cut=-8, t=.85), "t": dict(t=.85), "p": dict(cut=-6)}),
    ("ABISSO", 256, 1, 0, -2, {"k": dict(st=-4, t=3.2, dep=10, pms=1.6), "s": dict(st=-2, t=1.3, n=1.3), "c": dict(n=1.5),
                            "h": dict(t=1.2), "t": dict(st=-5, t=1.9, pms=1.4), "p": dict(t=1.5)}),
    ("GHIACCIO", 200, 1, 0, 12, {"k": dict(st=5, t=.5, dep=4, pms=.5, nl=1.2), "s": dict(st=7, t=.45, n=.42, cut=12, nl=.9), "c": dict(n=.45, cut=14),
                             "h": dict(t=.5, cut=8), "t": dict(st=8, t=.55), "p": dict(st=9, t=.6)}),
    ("MOTORE", 900, 1, 0, 2, {"k": dict(st=1, t=.85, dep=16, pms=.55, nl=3), "s": dict(st=1, t=.9, n=.8, nl=1.2), "c": dict(n=.8),
                           "h": dict(t=.75), "t": dict(t=.8, dep=8), "p": dict(t=.7)}),
    ("PALAZZETT", 300, 1, 0, 0, {"k": dict(t=1.25, dep=4), "s": dict(st=-3, t=1.9, n=2.7, cut=-3, nl=1.2), "c": dict(n=2.4, cut=-2),
                              "h": dict(t=1.1), "t": dict(st=-2, t=1.8, pms=1.3), "p": dict(t=1.4)}),
    ("TASCABILE", 340, 4, 5, 7, {"k": dict(st=10, t=.36, dep=-10, pms=.5, nl=1.5), "s": dict(st=9, t=.5, n=.4, cut=6), "c": dict(n=.45, cut=8),
                              "h": dict(t=.5, cut=2), "t": dict(st=11, t=.45), "p": dict(st=6, t=.5)}),
]


def clamp(v, lo, hi):
    return int(max(lo, min(hi, round(v))))


def inst(name, mods):
    d = dict(zip(F, BASE[name]))
    m = mods.get(GROUP[name], {})
    st = m.get("st", 0) * 256
    if d["p8"]:
        d["p8"] = clamp(d["p8"] + st, 1, 30000)
    if d["p8b"]:
        d["p8b"] = clamp(d["p8b"] + st, 1, 30000)
    d["t"] = clamp(d["t"] * m.get("t", 1), 0, 2000)
    d["n"] = clamp(d["n"] * m.get("n", m.get("t", 1) if GROUP[name] != "k" else 1), 0, 2000)
    if d["pdep"]:
        d["pdep"] = clamp(d["pdep"] + m.get("dep", 0), 0, 60)
        d["pms"] = clamp(d["pms"] * m.get("pms", 1), 1, 200)
    d["ncut"] = clamp(d["ncut"] + (m.get("cut", 0) if d["ncut"] else 0), 0, 126)
    d["tlev"] = clamp(d["tlev"] * m.get("tl", 1), 0, 127)
    d["nlev"] = clamp(d["nlev"] * m.get("nl", 1), 0, 127)
    return "{%s}" % ", ".join(str(d[f]) for f in F)


def ulaw(b):                                    # G.711: the byte on the wire is inverted
    b = ~b & 255
    t = ((b & 15) << 3) + 0x84
    t <<= (b >> 4) & 7
    return -(t - 0x84) if b & 0x80 else t - 0x84


out = ["/* made by tools/gen_kits.py: do not edit */", "#define NKIT %du" % len(KITS),
       "static const char *const KIT_NAME[NKIT] = {%s};" % ", ".join('"%s"' % k[0] for k in KITS),
       "typedef struct { uint16_t drv; uint8_t hold, drop; int16_t metal8; uint8_t lev; } kitx_t;",
       "static const kitx_t KITX[NKIT] = {%s};" % ", ".join("{%d, %d, %d, %d, %d}" % (k[1], k[2], k[3], k[4] * 256, LEVEL.get(k[0], 64)) for k in KITS),
       "static const dkit_t DKIT[NKIT][NDK] = {"]
for k in KITS:
    out.append("    {   /* %s */" % k[0])
    out += ["        " + inst(i, k[5]) + "," for i in INST]
    out.append("    },")
out.append("};")
open(sys.argv[1] if len(sys.argv) > 1 else "firmware/gen/obv_kits.h", "w").write("\n".join(out) + "\n")
u = [ulaw(b) for b in range(256)]
rows = ["    " + ", ".join(map(str, u[i:i + 16])) + "," for i in range(0, 256, 16)]
inc = [round(32768 * 2 ** (i / 12)) for i in range(12)]
open("firmware/gen/obv_ulaw.h", "w").write("/* made by tools/gen_kits.py: do not edit */\nstatic const int16_t ULAW[256] = {\n" + "\n".join(rows)
     + "\n};\n/* 22050 -> 44100 Hz at 0 .. 11 semitones up, Q16 */\nstatic const uint32_t SMP_INC[12] = {" + ", ".join(map(str, inc)) + "};\n")
