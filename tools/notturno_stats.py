#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""NOTTURNO on the device, from a computer over USB-MIDI (mido + python-rtmidi).

  notturno_stats.py stats                  the render time, the screen's draw times, free stack
  notturno_stats.py tap BUTTON [...]       tap buttons (names as below, or numbers), 0.4 s apart
  notturno_stats.py shot FILE.png [SECS]   the screen through FM-1 Mirror (SECS: how long to collect, default 2)
  notturno_stats.py load [FIRST LAST]      each program: an 8-note chord held 2.5 s, then the render time

The firmware side: stats_poll in obervave.c (F0 7D 4E 54 ..), the mirror: obv_mirror.h."""
import struct
import sys
import time
import zlib

import mido

BTN = {"octdown": 0, "octup": 1, "fx": 2, "sel": 3, "env": 4, "lfo": 5, "edit": 6, "glo": 7, "home": 8,
       "save": 9, "arp": 10, "seq": 11, "play": 12, "rec": 13}
NAMES = ["format", "render peak us", "render mean us", "late halves", "core-1 peak us", "page draw max us",
         "scene draw max us", "main loop max us", "free stack B", "voices", "seconds up", "page"]


def ports():
    ins = [n for n in mido.get_input_names() if "felucca" in n.lower() or "fm-1" in n.lower()]
    if not ins:
        sys.exit("FM-1 not found")
    outs = [n for n in mido.get_output_names() if n.split(" ")[0] == ins[0].split(" ")[0]]
    i, o = mido.open_input(ins[0]), mido.open_output(outs[0])
    time.sleep(0.3)
    return i, o


def stats(i, o, quiet=False):
    for _ in i.iter_pending():
        pass
    end, ask = time.monotonic() + 3.0, 0.0
    while time.monotonic() < end:
        if time.monotonic() >= ask:             # (asked again: a question can be lost while the screen draws)
            o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, 0]))
            ask = time.monotonic() + 0.7
        for m in i.iter_pending():
            d = m.data if m.type == "sysex" else ()
            if len(d) == 40 and d[:4] == (0x7D, 0x4E, 0x54, 1):
                v = [d[4 + 3 * k] | d[5 + 3 * k] << 7 | d[6 + 3 * k] << 14 for k in range(12)]
                if not quiet:
                    for n, x in zip(NAMES, v):
                        print(f"  {n:20} {x}")
                return v
        time.sleep(0.005)
    sys.exit("no answer (an older firmware?)")


def crash(i, o, part=0):
    """The last crash's record (it outlives restarts, not a power-off); look the PC up in build/obervave.dis of the build that crashed."""
    names = ["magic", "count", "vector", "pc", "rets", "emu", "dbg", "sp", "psr", "icfg", "uptime ms", "etm0", "etm1", "etm2", "etm3", "early", "reset why"]
    for _ in range(4):
        o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, 3] + ([part] if part else [])))
        end = time.monotonic() + 0.7
        while time.monotonic() < end:
            for m in i.iter_pending():
                d = m.data if m.type == "sysex" else ()
                if len(d) == 89 and d[:4] == (0x7D, 0x4E, 0x54, 4):
                    for k, n in enumerate(names):
                        print(f"  {n:10} {sum(d[4 + 5 * k + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF:08X}")
                    return
            time.sleep(0.005)
    sys.exit("no answer")


def tap(o, b):
    o.send(mido.Message("sysex", data=[0x7D, 0x4E, 0x54, 2, b]))
    time.sleep(0.4)


def shot(i, o, path, secs=2.0):
    fb = [[0] * 240 for _ in range(240)]
    for _ in i.iter_pending():
        pass
    o.send(mido.Message("sysex", data=[0x7D, 0x46, 0x53, 1]))
    t0 = time.monotonic()
    last = t0
    while time.monotonic() - t0 < secs:
        if time.monotonic() - last > 0.8:
            o.send(mido.Message("sysex", data=[0x7D, 0x46, 0x53, 0]))
            last = time.monotonic()
        for m in i.iter_pending():
            d = m.data if m.type == "sysex" else ()
            if len(d) < 8 or d[:4] != (0x7D, 0x46, 0x53, 1):
                continue
            y, x, k = d[4] | d[5] << 7, d[6] | d[7] << 7, 8
            while k + 3 < len(d) + 1 and k + 4 <= len(d):
                n, c = d[k], d[k + 1] | d[k + 2] << 7 | d[k + 3] << 14
                k += 4
                for _ in range(n):
                    if 0 <= y < 240 and 0 <= x < 240:
                        fb[y][x] = c
                    x += 1
        time.sleep(0.002)
    raw = bytearray()
    for y in range(240):
        raw.append(0)
        for c in fb[y]:
            raw += bytes((((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31))

    def chunk(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 240, 240, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def load(i, o, first=1, last=64):
    chord = [36, 48, 55, 60, 63, 67, 70, 74]
    print("prog  peak_us  mean_us  late  core1_us  voices")
    for p in range(first, last + 1):
        o.send(mido.Message("program_change", program=p - 1))
        time.sleep(0.3)
        stats(i, o, quiet=True)                # (resets the means)
        for n in chord:
            o.send(mido.Message("note_on", note=n, velocity=110))
        time.sleep(2.5)
        v = stats(i, o, quiet=True)
        for n in chord:
            o.send(mido.Message("note_off", note=n, velocity=0))
        print(f"{p:4}  {v[1]:7}  {v[2]:7}  {v[3]:4}  {v[4]:8}  {v[9]:6}", flush=True)
        time.sleep(0.6)
    o.send(mido.Message("control_change", control=123, value=0))


def main(a):
    if not a:
        sys.exit(__doc__)
    i, o = ports()
    if a[0] == "stats":
        stats(i, o)
    elif a[0] == "crash":
        crash(i, o, int(a[1]) if len(a) > 1 else 0)
    elif a[0] == "tap":
        for b in a[1:]:
            tap(o, BTN[b] if b in BTN else int(b))
    elif a[0] == "shot":
        shot(i, o, a[1], float(a[2]) if len(a) > 2 else 2.0)
    elif a[0] == "load":
        load(i, o, *(int(x) for x in a[1:3]))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
