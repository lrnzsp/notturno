#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""NOTTURNO sullo strumento vero: il protocollo dell'app, i kit, il campionatore, il carico. Non salva niente e rimette i suoni com'erano."""
import math, sys, time
import mido
from notturno_stats import ports, stats
E = {n: 0x10 + i for i, n in enumerate("HELLO STATE GET_STEPS SET_STEPS GET_META SET_META GET_PATCH SET_PARAM LOAD_PROG PROG_NAME PLAY TEMPO PATTERN MUTE "
                                       "LEVEL KEYS NOTE SAVE SMP_DIR SMP_SET SMP_BEGIN SMP_DATA SMP_END SMP_DEL SMP_PLAY SMT_GET SMT_SET SMT_MIX SMP_PEAKS".split())}
i, o = ports()
rt = []


def send(c, d=()):
    o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, E[c], *d]))


def ask(c, d=(), wait=0.5, tries=3):
    for _ in range(tries):
        for _ in i.iter_pending(): pass
        t0 = time.monotonic(); send(c, d)
        while time.monotonic() < t0 + wait:
            for m in i.iter_pending():
                if m.type == "sysex" and len(m.data) > 3 and m.data[:4] == (0x7D, 0x4E, 0x54, E[c]):
                    rt.append((time.monotonic() - t0) * 1000); return bytes(m.data[4:])
            time.sleep(0.0005)
    print("   NESSUNA RISPOSTA:", c); return b""


def pack(b):
    o = bytearray()
    for k in range(0, len(b), 7):
        c = b[k:k + 7]; o.append(sum((x >> 7) << j for j, x in enumerate(c))); o += bytes(x & 127 for x in c)
    return bytes(o)


def unpack(b):
    o, k = bytearray(), 0
    while k < len(b):
        c = b[k + 1:k + 8]; o += bytes(x | (b[k] >> j & 1) << 7 for j, x in enumerate(c)); k += 1 + len(c)
    return bytes(o)


def n21(v): return bytes([v & 127, v >> 7 & 127, v >> 14 & 127])


def ulaw(x):
    s = 0x80 if x < 0 else 0; x = min(32635, abs(int(x))) + 0x84; e = x.bit_length() - 8
    return ~(s | e << 4 | (x >> (e + 3) & 15)) & 255


def carico(nome, t):
    time.sleep(0.2); stats(i, o, quiet=True); time.sleep(t); v = stats(i, o, quiet=True)
    print(f"  {nome:26} picco {v[1]:5} us  media {v[2]:5}  in ritardo {v[3]}  core1 {v[4]:5}  voci {v[9]}  stack {v[8]}", flush=True)


h = ask("HELLO"); print("HELLO", list(h[:8]), h[8:])
st = ask("STATE"); print("STATE", len(st), "tempo", st[1] | st[2] << 7, "pattern", st[3], "tasti", st[7], "muti", st[8], "solo", st[9], "accese", st[10], "programmi", list(st[11:15]), "livelli", list(st[15:19]))
prog = list(st[11:15]); tempo = st[1:3]; suoni = [unpack(ask("GET_PATCH", [t])[1:]) for t in range(4)]
print("== synth, otto note su SYNTH 1")
SOLO = len(sys.argv) > 1
carico("a riposo", 1)
for p in ((2, 3, 20, 28) if SOLO else (0, 1, 2, 3, 8, 6, 16, 17, 20, 28, 34, 56)):
    ask("LOAD_PROG", [1, p]); time.sleep(0.25)
    nome = ask("PROG_NAME", [p])[1:11].decode()
    ch = [36, 48, 55, 60, 63, 67, 70, 74]
    for n in ch: send("NOTE", [1, n, 100])
    for _ in range(3): time.sleep(0.4); ask("STATE")
    carico(f"{p + 1:2} {nome}", 1.2)
    for n in ch: send("NOTE", [1, n, 0])
    time.sleep(0.4)
print("== kit")
ask("LOAD_PROG", [3, 15])
for k in range(1 if SOLO else 10):
    ask("SET_PARAM", [3, 51, k]); time.sleep(0.1)
    for n in (36, 42, 38, 42, 39, 46, 41, 47): send("NOTE", [3, n, 110]); send("NOTE", [3, n, 0]); time.sleep(0.11)
    carico(f"kit {k}", 0.3)
print("== campionatore")
d = [list(ask("SMP_DIR")[k * 18:k * 18 + 18]) for k in range(8)]
libero = next((k for k in range(8) if not (d[k][0] | d[k][1] << 7 | d[k][2] << 14)), None)
print("  occupati:", [k + 1 for k in range(8) if d[k][0] | d[k][1] << 7 | d[k][2] << 14], " provo lo slot", libero is not None and libero + 1)
if SOLO: libero = None
if libero is not None:
    for _ in range(30):
        if ask("STATE")[0] & 8: break
        time.sleep(0.5)
    x = bytes(ulaw(14000 * math.sin(2 * math.pi * 330 * k / 22050) * math.exp(-k / 9000)) for k in range(22050))
    t0 = time.monotonic(); r = ask("SMP_BEGIN", bytes([libero]) + n21(len(x)) + b"PROVA", 4, 2); print("  BEGIN", list(r), f"{time.monotonic() - t0:.2f} s")
    t0 = time.monotonic(); bad = 0
    for k in range(0, len(x), 256): bad += ask("SMP_DATA", n21(k) + pack(x[k:k + 256])) != b"\0"
    s = 0x811C9DC5
    for b in x: s = (s ^ b) * 0x01000193 & 0xFFFFFFFF
    print("  DATI", "errori", bad, f"{time.monotonic() - t0:.2f} s   END", list(ask("SMP_END", n21(s & 0x1FFFFF), 2)))
    p = ask("SMP_PEAKS", [libero]); print("  onda", list(p[1:121:12]))
    for semi in (0, 3, 7, 12): send("SMP_PLAY", [libero, 64 + semi, 110]); time.sleep(0.25)
    carico("due campioni insieme", 0.2)
    time.sleep(1.5)
    for _ in range(30):
        if ask("STATE")[0] & 8: break
        time.sleep(0.5)
    print("  svuotato", list(ask("SMP_DEL", [libero], 1)))
print("== tutto insieme: il pattern che suona, piu' otto note")
ask("LOAD_PROG", [1, 3]); ask("PLAY", [1]); time.sleep(1)
for n in (48, 55, 60, 63, 67, 70): send("NOTE", [1, n, 100])
carico("pattern + accordo", 4)
for n in (48, 55, 60, 63, 67, 70): send("NOTE", [1, n, 0])
ask("PLAY", [0])
for t in range(4):
    ask("LOAD_PROG", [t, prog[t]]); v = unpack(ask("GET_PATCH", [t])[1:])
    for q in range(68):
        if v[q] != suoni[t][q]: ask("SET_PARAM", [t, q, suoni[t][q]])
print("suoni rimessi:", all(unpack(ask("GET_PATCH", [t])[1:])[:68] == suoni[t][:68] for t in range(4)))
print("== note MIDI normali, canale per canale")
for c in range(0 if SOLO else 16):
    o.send(mido.Message("note_on", channel=c, note=60, velocity=90)); time.sleep(0.15)
    v = stats(i, o, quiet=True)[9]
    o.send(mido.Message("note_off", channel=c, note=60, velocity=0)); time.sleep(0.25)
    if v: print("  canale", c + 1, "suona", v)
rt.sort(); print(f"risposte: {len(rt)}, meta' entro {rt[len(rt) // 2]:.1f} ms, 95% entro {rt[len(rt) * 95 // 100]:.1f}, la piu' lenta {rt[-1]:.0f}")
