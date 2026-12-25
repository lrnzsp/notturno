#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""(NOTTURNO) the iPhone app's protocol, the sampler, its track and the ten kits, on the host build.
  python3 tests/remote_test.py [--fuzz N]     (--fuzz: N rounds of random and cut frames under ASan + UBSan)"""
import math
import os
import random
import re
import struct
import subprocess
import sys
import wave

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT = "build/host"
os.makedirs(OUT, exist_ok=True)
E = {n: 0x10 + i for i, n in enumerate("HELLO STATE GET_STEPS SET_STEPS GET_META SET_META GET_PATCH SET_PARAM LOAD_PROG PROG_NAME PLAY TEMPO PATTERN MUTE "
                                       "LEVEL KEYS NOTE SAVE SMP_DIR SMP_SET SMP_BEGIN SMP_DATA SMP_END SMP_DEL SMP_PLAY SMT_GET SMT_SET SMT_MIX SMP_PEAKS REC CLEAR SMT_PIT".split())}
fails = 0


def check(ok, what):
    global fails
    print("  %-4s %s" % ("ok" if ok else "FAIL", what))
    fails += not ok


def build(name, flags):
    subprocess.run(["cc", *flags, "-Wno-unused-function", "-DOBV_HOST", '-DAPP_VER="1.0"', "-Ifirmware/src", "-Ifirmware/gen", "-o", name, "firmware/src/obervave.c"],
                   check=True, stderr=subprocess.DEVNULL)


def pack(b):
    o = bytearray()
    for i in range(0, len(b), 7):
        c = b[i:i + 7]
        o.append(sum((x >> 7) << j for j, x in enumerate(c)))
        o += bytes(x & 127 for x in c)
    return bytes(o)


def unpack(b):
    o, i = bytearray(), 0
    while i < len(b):
        hi, c = b[i], b[i + 1:i + 8]
        o += bytes(x | (hi >> j & 1) << 7 for j, x in enumerate(c))
        i += 1 + len(c)
    return bytes(o)


def n21(v):
    return bytes([v & 127, v >> 7 & 127, v >> 14 & 127])


def ulaw(x):                                    # G.711
    s = 0x80 if x < 0 else 0
    x = min(32635, abs(int(x))) + 0x84
    e = x.bit_length() - 8
    return ~(s | e << 4 | (x >> (e + 3) & 15)) & 255


class Script:
    def __init__(self):
        self.t, self.l = 2600, []

    def sx(self, cmd, data=b"", dt=8):
        self.l.append("%d sx %s" % (self.t, (bytes([0x7D, 0x4E, 0x54, E[cmd]]) + bytes(data)).hex()))
        self.t += dt

    def raw(self, line, dt=8):
        self.l.append("%d %s" % (self.t, line))
        self.t += dt

    def upload(self, slot, pcm, name=b"TEST"):
        d = bytes(ulaw(x) for x in pcm)
        self.sx("SMP_BEGIN", bytes([slot]) + n21(len(d)) + name, 20)
        h = 0x811C9DC5
        for i in range(0, len(d), 256):
            self.sx("SMP_DATA", n21(i) + pack(d[i:i + 256]), 4)
        for b in d:
            h = (h ^ b) * 0x01000193 & 0xFFFFFFFF
        self.sx("SMP_END", n21(h & 0x1FFFFF), 20)

    def run(self, exe, name, end=500):
        p = OUT + "/" + name
        open(p + ".txt", "w").write("\n".join(self.l) + "\n%d end\n" % (self.t + end))
        r = subprocess.run([exe, p, p + ".txt"], capture_output=True, text=True, errors="replace")
        self.rc, self.err = r.returncode, r.stderr
        rep = [(int(m[1]), bytes.fromhex(m[2].replace(" ", ""))) for m in re.finditer(r"^ *(\d+) ms  SX((?: [0-9A-F]{2})+)$", r.stdout, re.M)]
        self.rep = [(t, b[4], b[5:-1]) for t, b in rep]
        w = wave.open(p + ".wav") if self.rc == 0 else None
        self.pcm = struct.unpack("<%dh" % (2 * w.getnframes()), w.readframes(w.getnframes()))[::2] if w else ()
        return self

    def get(self, cmd):
        return [d for _, c, d in self.rep if c == E[cmd]]

    def at(self, ms, n):
        i = int(ms * 44.1)
        return self.pcm[i:i + int(n * 44.1)]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / max(1, len(x)))


def power(x, f):
    s = sum(v * math.sin(2 * math.pi * f * i / 44100) for i, v in enumerate(x))
    c = sum(v * math.cos(2 * math.pi * f * i / 44100) for i, v in enumerate(x))
    return 2 * math.hypot(s, c) / len(x)


def steps(notes, n=32):
    return b"".join(bytes([notes.get(i, 0), 0, 0, 0, 100, 60, 0, 100, 0]) for i in range(n))


def main():
    exe = OUT + "/remote"
    build(exe, ["-O2"])
    print("== the app's protocol")
    s = Script()
    s.sx("HELLO"); s.sx("STATE")
    s.sx("SET_META", [1, 64, 0, 3, 50, 64])
    s.sx("SET_STEPS", bytes([1, 0, 0]) + pack(steps({0: 45, 4: 48})))
    s.sx("GET_STEPS", [1, 0, 0, 32]); s.sx("GET_META", [1]); s.sx("STATE")
    s.sx("SET_PARAM", [3, 47, 3]); s.sx("GET_PATCH", [3]); s.sx("PROG_NAME", [0])
    s.sx("SET_PARAM", [9, 1, 1]); s.sx("TEMPO", [10, 0]); s.sx("GET_STEPS", [1, 120, 1, 32])   # refused
    s.sx("TEMPO", [118, 0]); s.sx("KEYS", [2]); s.sx("MUTE", [4, 1]); s.sx("STATE")
    s.run(exe, "remote1")
    h, st = s.get("HELLO")[0], s.get("STATE")
    check(h[:4] == bytes([1, 4, 8, 10]) and h[5] == 8 and h[8:] == b"1.0", "HELLO: protocol, tracks, patterns, kits, slots, version")
    check(unpack(s.get("GET_STEPS")[0][4:]) == steps({0: 45, 4: 48}), "steps come back as they were sent")
    check(s.get("GET_META")[0] == bytes([1, 64, 0, 3, 50, 64]), "length, note value, swing, transpose")
    H = 1 + 2 + 8 + 4 + 4
    check(st[0][H + 2:H + 4] != st[1][H + 2:H + 4] and st[0][H:H + 2] == st[1][H:H + 2], "STATE: only the changed track's hash moved")
    check(unpack(s.get("GET_PATCH")[0][1:])[47] == 3, "a parameter set on track D")
    check(s.get("PROG_NAME")[0][1:11] == b"PAWN ARP  ", "program names")
    check([d for _, c, d in s.rep if d == b"\x01"] == [b"\x01"] * 3, "what is out of bounds is refused")
    check(st[2][1] == 118 and st[2][7] == 2 and st[2][8] == 16, "tempo, the keys' track, the sampler's mute")

    print("== the sampler")
    s = Script()
    s.sx("PATTERN", [2], 100)
    sine = [12000 * math.sin(2 * math.pi * 441 * i / 22050) for i in range(22050)]
    s.upload(0, sine, b"SINE")
    s.upload(3, [x * .5 for x in sine[:9000]])
    s.sx("SMP_DIR"); s.sx("SMP_PEAKS", [0]); s.sx("SMP_PEAKS", [7])
    t_a = s.t; s.sx("SMP_PLAY", [0, 64, 127], 1300)
    s.sx("SMP_SET", [0, 25, 75, 100, 76, 1])
    t_b = s.t; s.sx("SMP_PLAY", [0, 64, 127], 700)
    s.sx("KEYS", [4]); t_c = s.t; s.raw("keys 0x80", 600); s.raw("keys 0", 300)
    s.upload(1, sine * 2); s.upload(2, sine * 2); s.upload(4, sine * 2); s.upload(5, sine)
    s.sx("SMP_DIR")
    s.sx("SMP_DEL", [1]); s.upload(4, sine * 2); s.sx("SMP_DIR")
    s.run(exe, "remote2")
    d = s.get("SMP_DIR")
    check(d[0][:3] == n21(22050) and d[0][8:12] == b"SINE", "uploaded, checked, in the directory")
    k = s.get("SMP_PEAKS")
    check(len(k[0]) == 121 and all(40 <= q <= 48 for q in k[0][1:]) and k[1] == b"\x07", "its waveform's peaks")
    x = s.at(t_a + 200, 300)
    x = x[:len(x) // 100 * 100]                 # (whole periods)
    a = power(x, 441)
    res = math.sqrt(max(0, rms(x) ** 2 - a * a / 2)) / (a / 2 ** .5)
    check(a > 3000, "it sounds, at its pitch (peak %d)" % a)
    check(20 * math.log10(res) < -34, "clean: noise and distortion %.1f dB under it (8-bit mu-law)" % (20 * math.log10(res)))
    check(rms(s.at(t_a + 1150, 80)) < 3, "it ends after its second")
    y = s.at(t_b + 60, 120)
    check(power(y, 882) > 20 * power(y, 441), "an octave up")
    check(rms(s.at(t_b + 340, 80)) < 3, "trimmed to its half, twice as fast: 0.25 s")
    z = s.at(t_c + 60, 100)
    check(power(z, 882) > 1500, "the keys play it, C4 = as recorded")
    big = max(abs(p - q) for p, q in zip(s.pcm[int((t_a - 20) * 44.1):], s.pcm[int((t_a - 20) * 44.1) + 1:int((t_b + 400) * 44.1)]))
    check(big < 2600, "no click at its start or end (largest step %d)" % big)
    n5 = lambda q: q[5 * 18] | q[5 * 18 + 1] << 7 | q[5 * 18 + 2] << 14
    n4 = lambda q: q[4 * 18] | q[4 * 18 + 1] << 7 | q[4 * 18 + 2] << 14
    check(b"\x03" in s.get("SMP_BEGIN") and n4(d[1]) == 0 and n5(d[1]) == 22050, "no room: refused, nothing overwritten; a shorter one still fits")
    check(n4(d[2]) == 44100, "a slot emptied: its room is used again")

    print("== its track")
    s = Script()
    s.upload(0, [16000 * math.exp(-i / 60) * math.sin(i) for i in range(1200)])
    s.sx("PATTERN", [3], 100)
    s.sx("TEMPO", [120, 0]); s.sx("SMT_SET", [0] + [1, 0, 0, 0, 0, 0, 1, 0] + [0] * 8); s.sx("SMT_GET")
    s.sx("PLAY", [1], 9000); s.sx("STATE"); s.sx("PLAY", [0], 1200)
    s.sx("SAVE", b"", 1500); s.sx("PATTERN", [1], 100); s.sx("SMT_GET"); s.sx("PATTERN", [3], 100); s.sx("SMT_GET")
    t_run = [int(m.split()[0]) for m in s.l if " sx 7d4e541a01" in m][0]
    s.run(exe, "remote3")
    hits, i, p0 = [], int((t_run - 20) * 44.1), s.pcm
    while i < int((t_run + 8800) * 44.1):
        if abs(p0[i]) > 1500:
            hits.append(i); i += 3000
        i += 1
    gaps = [q - p for p, q in zip(hits, hits[1:])]
    q = 22032                                   # (a quarter at 120 BPM, in whole 48-frame steps as the sequencer's)
    want = [6 * q / 4, 58 * q / 4]
    check(len(hits) == 4 and all(abs(g - want[j % 2]) <= 32 for j, g in enumerate(gaps)), "steps 1 and 7 of four bars, on the beat (gaps %s)" % gaps)
    g = [unpack(q) for q in s.get("SMT_GET")]
    check(g[0][12] == 1 and g[0][18] == 1 and not any(g[1][12:]) and g[2] == g[0], "saved with its pattern, back with it")

    print("== the kits")
    specs = []
    for k in range(10):
        s = Script()
        s.sx("PATTERN", [2], 100); s.sx("LOAD_PROG", [3, 15]); s.sx("SET_PARAM", [3, 51, k]); s.sx("GET_PATCH", [3])
        t = []
        for m in (36, 38, 39, 42, 46, 41):
            t.append(s.t); s.sx("NOTE", [3, m, 110], 30); s.sx("NOTE", [3, m, 0], 670)
        s.run(exe, "kit%d" % k)
        v = []
        for u in t:
            x = s.at(u, 500); e = rms(x) or 1e-9
            zc = sum(1 for p, q in zip(x, x[1:]) if (p < 0) != (q < 0)) / len(x)
            v += [math.log(e), 8 * zc, 2 * rms(s.at(u + 150, 200)) / e]
        specs.append((v, max(map(abs, s.pcm)), [math.exp(v[j]) for j in range(0, 18, 3)]))
    near = min((math.dist(a[0], b[0]), i, j) for i, a in enumerate(specs) for j, b in enumerate(specs) if i < j)
    check(all(q[1] < 32000 and min(q[2]) > 60 for q in specs), "every piece of every kit sounds, none clips (peaks %s)" % [q[1] for q in specs])
    check(near[0] > .35, "no two alike (nearest: %d and %d, %.2f)" % (near[1], near[2], near[0]))
    loud = [20 * math.log10(rms(q[2])) for q in specs]
    check(max(loud) - min(loud) < 9, "their loudness: within %.1f dB (%s)" % (max(loud) - min(loud), " ".join("%.0f" % q for q in loud)))

    print("== a line recorded, cleared; the sampler played on the keys")
    s = Script()
    s.sx("PATTERN", [4], 100)
    s.upload(0, sine, b"SINE")
    s.t += 300
    s.sx("TEMPO", [120, 0]); s.sx("SET_META", [1, 64, 0, 3, 50, 64])
    t0 = s.t; s.sx("REC", [1, 1]); s.sx("STATE")            # a bar of clicks (2 s), then the 1
    s.t = t0 + 2500; s.raw("keys 0x80", 120); s.raw("keys 0", 0)     # the 5th sixteenth, C4
    s.t = t0 + 3000; s.sx("NOTE", [1, 64, 100], 120); s.sx("NOTE", [1, 64, 0], 0)   # the 9th, a pad of the app
    s.sx("STATE"); s.sx("REC", [1, 0]); s.sx("STATE"); s.sx("GET_STEPS", [1, 0, 0, 32])
    s.sx("PLAY", [0], 400)
    t1 = s.t; s.sx("REC", [4, 1]); s.sx("STATE")
    s.t = t1 + 1940; s.raw("keys 0x80", 60); s.raw("keys 0", 0)      # just before the 1: the 1's
    s.t = t1 + 2480; s.raw("keys 0x200", 60); s.raw("keys 0", 0)     # early: the 5th, D4, heard once
    s.t = t1 + 3010; s.sx("SMP_PLAY", [0, 59, 100])                  # the 9th, a fifth... five semitones down
    s.sx("STATE"); s.sx("SMT_GET"); s.sx("PLAY", [0]); s.sx("STATE"); s.sx("SAVE", b"", 1500)
    s.sx("PATTERN", [5], 300); s.sx("PATTERN", [4], 300); s.sx("SMT_GET")
    s.sx("SMT_SET", [0, 1, 0, 0, 0, 0]); s.sx("SMT_GET"); s.sx("SMT_PIT", [0, 71, 70]); s.sx("SMT_GET")
    s.sx("CLEAR", [1]); s.sx("CLEAR", [4]); s.sx("GET_STEPS", [1, 0, 0, 32]); s.sx("SMT_GET")
    s.sx("KEYS", [2]); s.sx("STATE"); s.sx("REC", [6, 1]); s.sx("CLEAR", [9])
    s.run(exe, "remote5")
    st, R = s.get("STATE"), 46
    check(st[0][R] == 2 | 8 and 1 <= st[0][R + 1] <= 4 and st[1][R] == 2 and st[2][R] == 0, "REC on track B: counting in, recording, off")
    g = unpack(s.get("GET_STEPS")[0][4:])
    check({i: g[i * 9] for i in range(32) if g[i * 9]} == {4: 60, 8: 64}, "a key and a pad land where they were played")
    check(st[3][R] == 5 | 8 and st[4][R] == 5 and st[5][R] == 0, "REC on the sampler; STOP ends it")
    q = [unpack(d) for d in s.get("SMT_GET")]
    on = lambda d: {i: (d[12 + i], d[76 + i] - 256 * (d[76 + i] > 127)) for i in range(64) if d[12 + i]}
    check(on(q[0]) == {0: (1, 0), 4: (1, 2), 8: (1, -5)}, "the sampler's line with its pitches, the early 1 kept")
    check(on(q[1]) == on(q[0]), "saved and read back with the pattern")
    check(on(q[2]) == {0: (1, 0), 8: (1, -5)} and on(q[3]) == {0: (1, 7), 8: (1, -5)}, "a step rubbed out, a pitch set")
    check(not any(unpack(s.get("GET_STEPS")[1][4:])[i * 9] for i in range(32)) and not on(q[4]), "CLEAR empties the line")
    check(st[6][7] == 2 and s.rep[-1][2] == b"\x01" and s.rep[-2][2] == b"\x01", "KEYS; out of bounds refused")


def fuzz(n):
    exe = OUT + "/remote_san"
    build(exe, ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"])
    rnd = random.Random(5)
    print("== %d rounds of random frames (ASan + UBSan)" % n)
    for r in range(n):
        s = Script()
        for _ in range(900):
            c = rnd.choice(list(E))
            q = rnd.random()
            if c == "PLAY" and q < .5: d = [rnd.randrange(2)]
            elif c in ("SET_STEPS",) and q < .7: d = bytes([rnd.randrange(5), rnd.randrange(128), rnd.randrange(3)]) + pack(bytes(rnd.randrange(256) for _ in range(9 * rnd.randrange(1, 34))))
            elif c == "SMP_BEGIN" and q < .8: d = bytes([rnd.randrange(9)]) + n21(rnd.randrange(1, 6000)) + b"AB"
            elif c == "SMP_DATA" and q < .8: d = n21(rnd.choice([0, 256, 512])) + pack(bytes(rnd.randrange(256) for _ in range(rnd.choice([256, 100, 300]))))
            else: d = bytes(rnd.choice([0, 1, 2, 3, 4, 7, 50, 64, 100, 127, rnd.randrange(128)]) for _ in range(rnd.randrange(0, 9)))
            s.sx(c, d, rnd.choice([1, 2, 9, 40]))
            if rnd.random() < .1: s.raw("keys 0x%x" % (rnd.getrandbits(27) & rnd.getrandbits(27)), 3)
            if rnd.random() < .03: s.raw("btn %d" % rnd.randrange(14), 5)
        s.raw("keys 0"); s.sx("PLAY", [0]); s.t += 6000; s.raw("voices")
        s.run(exe, "rfuzz")
        if s.rc:
            check(False, "round %d: %s" % (r, s.err.strip()[:300])); return
    check(True, "nothing out of bounds")


if "--fuzz" in sys.argv:
    fuzz(int(sys.argv[sys.argv.index("--fuzz") + 1]))
else:
    main()
print("remote_test: " + ("FAILED" if fails else "passed"))
sys.exit(bool(fails))
