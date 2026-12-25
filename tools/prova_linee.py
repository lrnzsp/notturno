#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""NOTTURNO sullo strumento vero: prova_linee.py salva FILE | rimetti FILE | prova
  salva / rimetti: il pattern su cui si lavora, se non e' salvato (un aggiornamento lo perderebbe)
  prova: la pagina dello strumento, registrare e svuotare una linea. Non salva niente e rimette tutto com'era."""
import json, sys, time
import mido
from notturno_stats import ports, stats, shot
E = {n: 0x10 + i for i, n in enumerate("HELLO STATE GET_STEPS SET_STEPS GET_META SET_META GET_PATCH SET_PARAM LOAD_PROG PROG_NAME PLAY TEMPO PATTERN MUTE LEVEL KEYS NOTE SAVE SMP_DIR SMP_SET "
     "SMP_BEGIN SMP_DATA SMP_END SMP_DEL SMP_PLAY SMT_GET SMT_SET SMT_MIX SMP_PEAKS REC CLEAR SMT_PIT".split())}
i, o = ports()


def ask(c, d=(), wait=0.5):
    for _ in range(4):
        for _ in i.iter_pending(): pass
        o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, E[c], *d])); t = time.monotonic() + wait
        while time.monotonic() < t:
            for m in i.iter_pending():
                if m.type == "sysex" and m.data[:4] == (0x7D, 0x4E, 0x54, E[c]): return bytes(m.data[4:])
            time.sleep(.0005)
    print("NESSUNA RISPOSTA", c); return b""


def pack(b):
    r = []
    for k in range(0, len(b), 7): c = b[k:k + 7]; r += [sum((x >> 7) << j for j, x in enumerate(c))] + [x & 127 for x in c]
    return r


def unpack(b):
    r, k = [], 0
    while k < len(b): c = b[k + 1:k + 8]; r += [x | (b[k] >> j & 1) << 7 for j, x in enumerate(c)]; k += 8
    return r


def passi(t): return sum((unpack(ask("GET_STEPS", [t, k, 0, 32])[4:]) for k in (0, 32)), [])
def leggi():
    s = ask("STATE")
    return dict(stato=list(s), passi=[passi(t) for t in range(4)], meta=[list(ask("GET_META", [t])) for t in range(4)],
                suoni=[unpack(ask("GET_PATCH", [t])[1:]) for t in range(4)], smt=unpack(ask("SMT_GET")))


def rimetti(c):
    s = c["stato"]
    for t in range(4):
        ask("SET_META", c["meta"][t])
        for k in (0, 32): ask("SET_STEPS", [t, k, 0] + pack(c["passi"][t][k * 9:(k + 32) * 9]))
        if ask("STATE")[11 + t] != s[11 + t]: ask("LOAD_PROG", [t, s[11 + t]])
        v = unpack(ask("GET_PATCH", [t])[1:])
        for q in range(68):
            if v[q] != c["suoni"][t][q]: ask("SET_PARAM", [t, q, c["suoni"][t][q]])
        ask("LEVEL", [t, s[15 + t]])
    m = c["smt"]
    ask("SMT_SET", [0] + m[12:76]); ask("SMT_MIX", m[5:9])
    if len(m) >= 140: ask("SMT_PIT", [0] + [(x - 256 if x > 127 else x) + 64 for x in m[76:140]])


def dice(ok, s): print("  ok  " if ok else "  FAIL", s, flush=True)
if sys.argv[1] == "salva":
    c = leggi(); json.dump(c, open(sys.argv[2], "w"))
    print("lavoro in corso non salvato:", bool(c["stato"][0] & 2), " pattern", c["stato"][3] + 1)
elif sys.argv[1] == "rimetti":
    c = json.load(open(sys.argv[2]))
    if c["stato"][0] & 2:
        if ask("STATE")[3] != c["stato"][3]: ask("PATTERN", [c["stato"][3]]); time.sleep(1)
        rimetti(c); n = leggi(); dice(n["passi"] == c["passi"] and [x[:68] for x in n["suoni"]] == [x[:68] for x in c["suoni"]], "il lavoro non salvato rimesso")
    else: print("  niente da rimettere: era tutto salvato")
else:
    c = leggi(); tasti = c["stato"][7]
    dice(len(c["stato"]) == 53, "STATE %d byte" % len(c["stato"]))
    for t, n in ((0, "basso"), (3, "batteria"), (4, "sampler")):
        ask("KEYS", [t]); time.sleep(.5); ask("STATE")
        for _ in range(3):
            if t < 4: o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, E["NOTE"], t, 36, 110]))
            time.sleep(.05)
        shot(i, o, "schermo-%s.png" % n, 2.5)
        if t < 4: o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, E["NOTE"], t, 36, 0]))
        stats(i, o, quiet=True); time.sleep(1.5); v = stats(i, o, quiet=True)
        dice(v[3] == 0, "%s: pagina %d us, disegno vivo %d us, suono %d us, in ritardo %d, stack %d" % (n, v[5], v[6], v[1], v[3], v[8]))
    ask("PLAY", [0]); time.sleep(.3)
    ask("CLEAR", [1]); dice(not any(passi(1)[k * 9] for k in range(64)), "una linea svuotata")
    if ask("STATE")[0] & 16 == 0:
        m = c["meta"][1]; ask("SET_META", [1, 64, 0, 3, m[4], 64])
        ap = c["suoni"][1][47]; ask("SET_PARAM", [1, 47, 0])
        ask("REC", [1, 1]); s = ask("STATE"); dice(s[46] == 10, "REC: conta (%d, %d)" % (s[46], s[47]))
        t = time.monotonic() + 8
        while not 4 <= ask("STATE")[5] < 127 and time.monotonic() < t: pass
        for n in (60, 64):
            o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, E["NOTE"], 1, n, 100])); time.sleep(.12)
            o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, E["NOTE"], 1, n, 0])); time.sleep(.3)
        ask("REC", [1, 0]); p = passi(1); q = {k + 1: p[k * 9] for k in range(64) if p[k * 9]}
        dice(sorted(q.values()) == [60, 64] and min(q) < 12, "due note scritte ai passi %s" % q)
        ask("PLAY", [0]); time.sleep(.3)
    rimetti(c); n = leggi()
    dice(n["passi"] == c["passi"] and n["smt"][12:] == c["smt"][12:] and [x[:68] for x in n["suoni"]] == [x[:68] for x in c["suoni"]], "tutto rimesso com'era")
    ask("KEYS", [tasti])
