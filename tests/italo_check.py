#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# (ITALO) the fork's checks through the host build (tests/run_host.sh): the demo pattern, the DRUM kit, PARA, TRAVEL,
# a program change under held PARA keys (no note left hanging). Each renders a script to WAV and measures it.
#   python3 tests/italo_check.py            (needs numpy, scipy, pillow)
import os, subprocess, sys, wave, pathlib, tempfile
import numpy as np
from scipy.signal import butter, sosfilt, find_peaks

ROOT = pathlib.Path(__file__).resolve().parent.parent
SR = 44100
fail = 0

def check(ok, what):
    global fail
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok: fail = 1

def render(script):
    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as f:
        f.write(script.strip() + "\n")
    subprocess.run(["sh", str(ROOT / "tests/run_host.sh"), f.name], cwd=ROOT, check=True, stdout=subprocess.DEVNULL,
                       env=dict(os.environ, OBV_CFLAGS="-DDEMO_SLOT=0u"))   # (the demo in the first pattern, as in the simulator)
    w = wave.open(str(ROOT / "build/host/obervave.wav"))
    a = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2).astype(np.float64) / 32768
    return a

def seg(a, t0, t1): return a[int(t0 * SR):int(t1 * SR)]
def rms(x): return float(np.sqrt((x ** 2).mean())) if len(x) else 0.0
def band(x, lo, hi):
    sos = butter(4, [lo, hi] if hi else lo, btype="band" if hi else "high", fs=SR, output="sos")
    return sosfilt(sos, x)
def onsets(x, t0, dist, rel):
    env = np.convolve(np.abs(x), np.ones(220) / 220, "same")
    pk, _ = find_peaks(env, distance=int(dist * SR), height=env.max() * rel)
    return pk / SR + t0

print("demo pattern (PLAY at 3 s, 120 BPM, Am F C G)")
a = render("3000 btn 12\n12000 btn 12\n13000 end")
m = a.mean(1)
check(np.isfinite(a).all(), "no NaN / Inf")
check(np.abs(a).max() < 0.98, f"no clipping (peak {np.abs(a).max():.2f})")
check(0.08 < rms(seg(a, 3, 11)) < 0.4, f"level (rms {rms(seg(a, 3, 11)):.3f})")
k = onsets(band(seg(m, 3, 7), 35, 90), 3, 0.3, 0.35)
iv = np.diff(k)
check(len(k) >= 7 and np.all(np.abs(iv - 0.5) < 0.03), f"kick on the beats ({len(k)} hits, every {iv.mean() if len(iv) else 0:.3f} s)")
h = onsets(band(seg(m, 3, 5), 7000, None), 3, 0.1, 0.2)
check(len(h) >= 14 and np.all(np.abs(np.diff(h) - 0.125) < 0.02), f"hats on the sixteenths ({len(h)} in 2 s)")
names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
want = [{"A", "C", "E"}, {"F", "A", "C"}, {"C", "E", "G"}, {"G", "B", "D"}]
for b in range(4):
    x = seg(m, 3 + 2 * b, 5 + 2 * b) * np.hanning(2 * SR)
    sp = np.abs(np.fft.rfft(x)); f = np.fft.rfftfreq(len(x), 1 / SR); ch = np.zeros(12)
    sel = (f > 100) & (f < 1200)
    np.add.at(ch, np.round(12 * np.log2(f[sel] / 440) + 69).astype(int) % 12, sp[sel] ** 2)
    top = {names[i] for i in np.argsort(ch)[::-1][:3]}
    check(top == want[b], f"bar {b + 1}: {sorted(top)}")

print("DRUM kit (program 16): each instrument sounds and dies away; the closed hat chokes the open one")
lines = ["3000 midi 0xC0 15 0"]
t = 3200
for n in (36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47):
    lines += [f"{t} midi 0x90 {n} 110", f"{t + 50} midi 0x80 {n} 0"]; t += 1500
lines += [f"{t} midi 0x90 46 110", f"{t + 120} midi 0x90 42 110", f"{t + 1500} end"]
a = render("\n".join(lines)); m = a.mean(1)
check(np.isfinite(a).all() and np.abs(a).max() < 0.98, f"no NaN, no clipping (peak {np.abs(a).max():.2f})")
for i, n in enumerate(("kick", "rim", "snare", "clap", "snare 2", "tom low", "closed hat", "tom mid", "pedal hat", "tom high", "open hat", "cowbell")):
    t0 = 3.2 + 1.5 * i
    hit, tail = rms(band(seg(m, t0, t0 + 0.15), 30, 16000)), rms(seg(m, t0 + 1.2, t0 + 1.45))
    check(hit > 0.01 and tail < hit * 0.35, f"{n}: hit {hit:.3f}, after 1.2 s {tail:.4f}")
t0 = 3.2 + 1.5 * 12
o_free = rms(band(seg(m, 3.2 + 1.5 * 10 + 0.2, 3.2 + 1.5 * 10 + 0.35), 7000, None))
o_choked = rms(band(seg(m, t0 + 0.2, t0 + 0.35), 7000, None))
check(o_choked < o_free * 0.4, f"choke: the open hat after a closed one {o_choked:.4f} (alone {o_free:.4f})")

print("PARA (program 13): a held chord sounds; a program change under it leaves nothing hanging")
a = render("3000 midi 0xC0 12 0\n3200 midi 0x90 57 100\n3200 midi 0x90 60 100\n3200 midi 0x90 64 100\n"
           "4500 midi 0xC0 1 0\n5000 midi 0x80 57 0\n5000 midi 0x80 60 0\n5000 midi 0x80 64 0\n"
           "12000 midi 0xC0 12 0\n12500 midi 0x90 69 100\n13000 midi 0x80 69 0\n21000 end")
check(rms(seg(a, 3.6, 4.4)) > 0.02, f"the chord sounds (rms {rms(seg(a, 3.6, 4.4)):.3f})")
check(rms(seg(a, 11, 12)) < 0.002, f"silence after (rms {rms(seg(a, 11, 12)):.5f})")
check(rms(seg(a, 20, 21)) < 0.002, f"back on PARA, one key and let go: silence after, no old key back (rms {rms(seg(a, 20, 21)):.5f})")

print("TRAVEL (program 2): the high-pass slider takes the bass away")
a = render("3000 midi 0xC0 1 0\n3050 midi 0xB0 66 0\n3100 midi 0x90 45 100\n5000 midi 0xB0 66 90\n7000 midi 0x80 45 0\n8000 end")
def ratio(t0):
    x = seg(a.mean(1), t0, t0 + 0.8); sp = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / SR)
    return sp[(f > 80) & (f < 400)].sum() / sp[(f > 1500) & (f < 6000)].sum()
check(ratio(4.0) > 10 * ratio(6.0), f"low / high energy {ratio(4.0):.1f} -> {ratio(6.0):.2f}")

print("ITALO CHECK " + ("FAILED" if fail else "PASSED"))
sys.exit(fail)
