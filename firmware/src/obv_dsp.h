/* SPDX-License-Identifier: GPL-3.0-only */
/* OberVave DSP building blocks, all fixed point (no FPU, no 64-bit division on the chip).
 * Oscillators: naive saw / pulse with polyBLEP corrections applied as discontinuity events, one sample late:
 * a jump of height H at fraction t before the current sample (t = 0..32767 ~ 0..1 sample) adds
 * H/2 * t^2 to the previous sample and takes H/2 * (1-t)^2 from the current one. A natural wrap and a
 * hard-sync reset are the same event, so one piece of code serves both (as the plan in CLAUDE.md). */
#include "obv_tables.h"

static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* tanh(x / 32768) * 32767, interpolated (unity slope at 0): x = +-32768 -> 0.76 full scale, +-65536 -> 0.96 */
static inline __attribute__((always_inline)) int32_t softclip(int32_t x)
{
    int32_t a = x < 0 ? -x : x, i = a >> 8, y;
    if (i >= 256)
        y = TANH_Q15[256];
    else
        y = TANH_Q15[i] + (((TANH_Q15[i + 1] - TANH_Q15[i]) * (a & 255)) >> 8);
    return x < 0 ? -y : y;
}

/* a soft knee: linear to +-32768, tanh above, +-65535 at most: the rails of the mixer and the filter (nothing in a
 * voice clips hard; the originals' op-amps round off too) */
static inline __attribute__((always_inline)) int32_t sat_knee(int32_t x)
{
    int32_t a = x < 0 ? -x : x;
    if (a <= 32768) return x;
    a = 32768 + softclip(a - 32768);
    return x < 0 ? -a : a;
}

/* tanh(x / 98304) * 98301: the filter's input stage (unity below ~30000, ~-0.6 dB at a two-saw chord) */
static inline __attribute__((always_inline)) int32_t sat_in(int32_t x) { return softclip((x * 85) >> 8) * 3; }

/* tanh(x / 65536) * 65534: the ladder's loop */
static inline __attribute__((always_inline)) int32_t sat_tanh(int32_t x) { return softclip(x >> 1) * 2; }   /* (* 2: a shift of a negative is undefined in C) */

static inline uint32_t xorshift(uint32_t *st)
{
    uint32_t s = *st;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    *st = s;
    return s;
}

/* Q8 semitones (0 = MIDI 0, 8.18 Hz) -> phase step per frame; 12 octave values x 256 fine steps */
static inline uint32_t pitch_inc(int32_t p)
{
    uint32_t n, o;
    p = clampi(p, 0, 131 * 256 + 255);
    n = (uint32_t)p >> 8;
    o = n / 12u;
    return (uint32_t)(((uint64_t)INC_C9[n - o * 12u] * FINE_Q16[p & 255]) >> (26u - o));
}

/* ---- oscillators */
typedef struct {
    uint32_t ph;                                /* phase, wraps */
    int32_t prev;                               /* this sample's naive value (the X-MOD source) */
    uint32_t w;                                 /* (NOTTURNO) q's slot of the current sample */
    int32_t q[BL_N];                            /* the samples still open to corrections: BL_N / 2 back (the output is that
                                                 * late: 0.14 ms) and BL_N / 2 - 1 ahead */
} osc_t;

#define OSC_SAW 1u
#define OSC_PLS 2u

static inline __attribute__((always_inline)) int32_t osc_naive(uint32_t ph, uint32_t pw, uint32_t wave)   /* -98304 .. 98303 */
{
    int32_t v = 0;
    if (wave & OSC_SAW)
        v = (int32_t)(ph >> 16) - 32768;
    if (wave & OSC_PLS)                         /* saw(ph) - saw(ph + pw): a pulse with mean 0 */
        v += (int32_t)(ph >> 16) - (int32_t)((ph + pw) >> 16);
    return v;
}

/* the event: a jump of H (any size up to +-200000) at t (0..32767 = 0..1 sample) before the current sample.
 * (NOTTURNO) H x the band-limited step's residual (BLEP_Q15: 12 taps, a Kaiser-windowed sinc) on the 12 samples around
 * it, n - 6 .. n + 5: aliases -79 dB in the leads' octave, where the 2-point polyBLEP left -40 dB (tests/osc_alias.c) */
static inline __attribute__((always_inline)) void osc_event(osc_t *o, int32_t h, int32_t t)
{
    const int16_t *a, *b;
    int32_t f;
    uint32_t j, s = o->w + BL_N / 2u;
    if ((uint32_t)t > 32767u) t = t < 0 ? 0 : 32767;   /* (ph / d can reach 32768 just under a wrap: the table's end) */
    a = BLEP_Q15 + (uint32_t)(t >> 9) * BL_N; b = a + BL_N; f = t & 511;
    if (s >= BL_N) s -= BL_N;                   /* the slot of sample n - 6 */
    for (j = 0; j < BL_N; j++) {
        int32_t r = a[j] + (((b[j] - a[j]) * f) >> 9);
        o->q[s] += (int32_t)(((int64_t)h * r) >> 15);
        if (++s >= BL_N) s = 0;
    }
}

/* one sample: advance by inc (d = inc >> 15, hw = the height of a wrap of ph: -65536 per saw component,
 * both precomputed per block), return the output BL_N / 2 samples late; o->prev then holds this sample's naive value (the
 * X-MOD source). reset_t >= 0: a hard-sync reset to phase 0 happened reset_t before the current sample
 * (0..32767 = 0..1 sample). Inlined by force: it is the inner loop. */
static inline __attribute__((always_inline)) int32_t osc_step(osc_t *o, uint32_t inc, uint32_t d, uint32_t pw,
                                                              uint32_t wave, int32_t hw, int32_t reset_t)
{
    uint32_t old = o->ph, ph = old + inc, s;
    int32_t cur, out;
    if (reset_t < 0 || !d) {
        cur = osc_naive(ph, pw, wave);
        if (ph < inc && d)                      /* wrapped: the saw(s) drop */
            osc_event(o, hw, (int32_t)(ph / d));
        if ((wave & OSC_PLS) && ph + pw < inc && d)   /* the subtracted saw wraps: the pulse rises */
            osc_event(o, 65536, (int32_t)((ph + pw) / d));
    } else {
        uint32_t at = ph - d * (uint32_t)reset_t;   /* the phase at the reset instant */
        int32_t t;
        ph = d * (uint32_t)reset_t;             /* reset, then reset_t on */
        cur = osc_naive(ph, pw, wave);
        if (at < old) {                         /* ph wrapped on the way to the reset */
            t = (int32_t)(at / d) + reset_t;
            osc_event(o, hw, t > 32767 ? 32767 : t);
        }
        if ((wave & OSC_PLS) && at + pw < old + pw) {   /* ph + pw wrapped on the way to the reset */
            t = (int32_t)((at + pw) / d) + reset_t;
            osc_event(o, 65536, t > 32767 ? 32767 : t);
        }
        osc_event(o, osc_naive(0, pw, wave) - osc_naive(at, pw, wave), reset_t);
    }
    o->q[o->w] += cur;                          /* this sample's naive value joins its corrections */
    s = o->w + BL_N / 2u;
    if (s >= BL_N) s -= BL_N;
    out = o->q[s];                              /* sample n - 6 is done: out; its slot becomes n + 6's */
    o->q[s] = 0;
    if (++o->w >= BL_N) o->w = 0;
    o->ph = ph;
    o->prev = cur;
    return out;
}

/* (NOTTURNO) sixteen samples of an oscillator at once: osc_step's numbers to the bit (tests/osc_block.c), without its ring:
 * the corrections go into a straight line, b[i] = the output of sample i, b[i + 6] = the sample itself, and the last
 * BL_N samples of the line are the next block's first. Wraps are rare (a 440 Hz saw: one in 100 samples), so the loop is
 * an add, a compare and a store. fm: OSC1's step a sample (X-MOD); rt_in: OSC2's resets (HARD SYNC, -1 = none);
 * rt_out: where OSC1 wrapped; nv: the naive values, one sample late (X-MOD's source). 0 = not wanted */
#define OSC_BLK 16u
static inline __attribute__((always_inline)) void osc_ev_lin(int32_t *q, int32_t h, int32_t t)
{
    const int16_t *a, *b;
    int32_t f;
    uint32_t j;
    if ((uint32_t)t > 32767u) t = t < 0 ? 0 : 32767;
    a = BLEP_Q15 + (uint32_t)(t >> 9) * BL_N; b = a + BL_N; f = t & 511;
    for (j = 0; j < BL_N; j++) {
        int32_t r = a[j] + (((b[j] - a[j]) * f) >> 9);
        q[j] += (int32_t)(((int64_t)h * r) >> 15);
    }
}
static inline __attribute__((always_inline)) void osc_run_in(osc_t *o, int32_t *restrict b, uint32_t inc, uint32_t pw, uint32_t wave,
                                                             const uint32_t *fm, const int32_t *rt_in, int32_t *rt_out, int32_t *nv)
{
    uint32_t i, j, ph = o->ph, d = inc >> 15;
    int32_t hw = (wave & OSC_SAW ? -65536 : 0) + (wave & OSC_PLS ? -65536 : 0), cur = o->prev;
    if (o->w == BL_N / 2u) for (i = 0; i < BL_N; i++) b[i] = o->q[i];   /* (as the last block left it) */
    else for (i = 0, j = o->w + BL_N / 2u; i < BL_N; i++, j++) { if (j >= BL_N) j -= BL_N; b[i] = o->q[j]; }
    for (; i < OSC_BLK + BL_N; i++) b[i] = 0;
    if (!fm && !rt_in && !rt_out && !nv && inc < 1u << 28 && ph < 0u - (inc << 4) && (!(wave & OSC_PLS) || ph + pw < 0u - (inc << 4))) {
        for (i = 0; i < OSC_BLK; i++) {         /* no wrap in this block (most of them, below 1 kHz): only the ramp */
            ph += inc;
            cur = osc_naive(ph, pw, wave);
            b[i + BL_N / 2u] += cur;
        }
        goto done;
    }
    for (i = 0; i < OSC_BLK; i++) {
        uint32_t old = ph;
        if (nv) nv[i] = cur;
        if (fm) { inc = fm[i]; d = inc >> 15; }
        ph += inc;
        if (rt_in && rt_in[i] >= 0 && d) {      /* as osc_step's reset */
            uint32_t at = ph - d * (uint32_t)rt_in[i];
            int32_t t;
            ph = d * (uint32_t)rt_in[i];
            cur = osc_naive(ph, pw, wave);
            if (at < old) { t = (int32_t)(at / d) + rt_in[i]; osc_ev_lin(b + i, hw, t > 32767 ? 32767 : t); }
            if ((wave & OSC_PLS) && at + pw < old + pw) { t = (int32_t)((at + pw) / d) + rt_in[i]; osc_ev_lin(b + i, 65536, t > 32767 ? 32767 : t); }
            osc_ev_lin(b + i, osc_naive(0, pw, wave) - osc_naive(at, pw, wave), rt_in[i]);
        } else {
            cur = osc_naive(ph, pw, wave);
            if (rt_out) rt_out[i] = -1;
            if (ph < inc && d) {
                int32_t t = (int32_t)(ph / d);
                osc_ev_lin(b + i, hw, t);
                if (rt_out) rt_out[i] = t;
            }
            if ((wave & OSC_PLS) && ph + pw < inc && d) osc_ev_lin(b + i, 65536, (int32_t)((ph + pw) / d));
        }
        b[i + BL_N / 2u] += cur;
    }
done:
    o->ph = ph; o->prev = cur; o->w = BL_N / 2u;
    for (i = 0; i < BL_N; i++) o->q[i] = b[OSC_BLK + i];
}
/* the usual ones, each its own loop: a saw, a pulse, both; an oscillator that is off only turns */
static void __attribute__((noinline)) osc_run_saw(osc_t *o, int32_t *b, uint32_t inc) { osc_run_in(o, b, inc, 0, OSC_SAW, 0, 0, 0, 0); }
static void __attribute__((noinline)) osc_run_pls(osc_t *o, int32_t *b, uint32_t inc, uint32_t pw, uint32_t wave) { osc_run_in(o, b, inc, pw, wave, 0, 0, 0, 0); }
static void __attribute__((noinline)) osc_run_any(osc_t *o, int32_t *b, uint32_t inc, uint32_t pw, uint32_t wave, const uint32_t *fm, const int32_t *rt_in, int32_t *rt_out, int32_t *nv)
{
    osc_run_in(o, b, inc, pw, wave, fm, rt_in, rt_out, nv);
}
static inline void osc_run(osc_t *o, int32_t *b, uint32_t inc, uint32_t pw, uint32_t wave)
{
    if (wave == OSC_SAW) osc_run_saw(o, b, inc);
    else osc_run_pls(o, b, inc, pw, wave);
}

/* ---- (NOTTURNO) the filters' precision. The cutoff's g comes from a Q24 table and the states carry FQ = 8 bits under
 * the signal's last one: at 35 Hz the old Q12 coefficients and states let a quiet signal stop dead (a step of 1000 settled
 * at 0) and left ~1 % distortion on the bass. The chip multiplies 32 x 32 -> 64 in one instruction, so this costs about
 * what the old one did (tests/filter_quality.c). */
#define FQ 8
static inline int32_t g24_at(const uint32_t *t, int32_t cut)     /* cut: Q8 semitones (0..136 << 8) -> Q24 */
{
    int32_t i, g;
    cut = clampi(cut, 0, 136 << 8);
    i = cut >> 8;
    g = (int32_t)t[i];
    if (i < 136)
        g += (int32_t)(((int64_t)((int32_t)t[i + 1] - g) * (cut & 255)) >> 8);
    return g;
}

/* ---- trapezoidal state-variable filter (A. Simper): a1 a2 a3 per block in Q30, the states Q(signal + FQ) */
typedef struct { int32_t a1, a2, a3, k; } svf_coef_t;
typedef struct { int32_t ic1, ic2; } svf_state_t;

/* cut: Q8 semitones (0..136 << 8); k: damping Q12 (2.0 = 8192; ~0 self-oscillates) */
static inline void svf_coef(svf_coef_t *c, int32_t cut, int32_t k)
{
    int32_t g = g24_at(SVF_G24, cut), d20, d, s = 0, q;
    /* a1 = 1 / (1 + g (g + k)): den in Q20 (1 .. ~60), a1 in Q30 = 2^50 / den, as a 32-bit division of the normalized
     * den (16 bits kept: a1 within 2^-15) */
    d20 = (1 << 20) + (int32_t)(((int64_t)g * (g + k * 4096)) >> 28);
    d = d20;
    while (d >= 65536) { d >>= 1; s++; }
    q = (int32_t)(0x80000000u / (uint32_t)d);   /* 2^31 / d: 2^15 .. 2^16 */
    c->a1 = s <= 19 ? q << (19 - s) : q >> (s - 19);
    if (c->a1 > (1 << 30)) c->a1 = 1 << 30;
    c->a2 = (int32_t)(((int64_t)c->a1 * g) >> 24);
    c->a3 = (int32_t)(((int64_t)c->a2 * g) >> 24);
    c->k = k;
}

/* one sample; *lp, *bp, *hp out. The band-pass state passes a soft saturation: resonance stays warm and bounded
 * (self-oscillation settles instead of running away). in within +-2^22. */
static inline __attribute__((always_inline)) void svf_step(const svf_coef_t *c, svf_state_t *s, int32_t in, int32_t *lp, int32_t *bp, int32_t *hp)
{
    int32_t x = in * (1 << FQ), v3 = x - s->ic2;   /* (a multiply: a shift of a negative is undefined in C) */
    int32_t v1 = (int32_t)(((int64_t)c->a1 * s->ic1 + (int64_t)c->a2 * v3) >> 30);
    int32_t v2 = s->ic2 + (int32_t)(((int64_t)c->a2 * s->ic1 + (int64_t)c->a3 * v3) >> 30);
    int32_t n1 = 2 * v1 - s->ic1;
    s->ic1 = (uint32_t)(n1 + (24576 << FQ)) < (uint32_t)(49152 << FQ) ? n1 : softclip(n1 >> (FQ + 1)) * (2 << FQ);   /* linear below +-0.75, then soft */
    s->ic2 = 2 * v2 - s->ic2;
    *lp = (v2 + (1 << (FQ - 1))) >> FQ;
    *bp = (v1 + (1 << (FQ - 1))) >> FQ;
    *hp = (x - (int32_t)(((int64_t)c->k * v1) >> 12) - v2 + (1 << (FQ - 1))) >> FQ;
}

static inline __attribute__((always_inline)) int32_t svf_lp(const svf_coef_t *c, svf_state_t *s, int32_t in)   /* the plain stage */
{
    int32_t x = in * (1 << FQ), v3 = x - s->ic2;   /* (a multiply: a shift of a negative is undefined in C) */
    int32_t v1 = (int32_t)(((int64_t)c->a1 * s->ic1 + (int64_t)c->a2 * v3) >> 30);
    int32_t v2 = s->ic2 + (int32_t)(((int64_t)c->a2 * s->ic1 + (int64_t)c->a3 * v3) >> 30);
    s->ic1 = 2 * v1 - s->ic1;
    s->ic2 = 2 * v2 - s->ic2;
    return (v2 + (1 << (FQ - 1))) >> FQ;
}

/* (ITALO) the high-pass half of the TRAVEL filter: the same stage, its high-pass output */
static inline __attribute__((always_inline)) int32_t svf_hp(const svf_coef_t *c, svf_state_t *s, int32_t in)
{
    int32_t x = in * (1 << FQ), v3 = x - s->ic2;   /* (a multiply: a shift of a negative is undefined in C) */
    int32_t v1 = (int32_t)(((int64_t)c->a1 * s->ic1 + (int64_t)c->a2 * v3) >> 30);
    int32_t v2 = s->ic2 + (int32_t)(((int64_t)c->a2 * s->ic1 + (int64_t)c->a3 * v3) >> 30);
    s->ic1 = 2 * v1 - s->ic1;
    s->ic2 = 2 * v2 - s->ic2;
    return (x - (int32_t)(((int64_t)c->k * v1) >> 12) - v2 + (1 << (FQ - 1))) >> FQ;
}

/* ---- the 24 dB ladder: four trapezoidal one-poles with the resonance fed back around all four (as the CEM3320 of the
 * later eight-voices), a tanh in the loop so the resonance compresses and self-oscillation stays round, the input
 * raised with the resonance (1 + k/2) so the bass does not fall away. The feedback is solved for the linear loop
 * (zero delay), the tanh then sits on the first stage's input: the usual cheap and stable approximation.
 * (NOTTURNO) G.. in Q24 from LAD_G24, the states Q(signal + FQ). */
typedef struct { int32_t G, G2, G3, G4, k, inv, gin; } lad_coef_t;   /* G.. Q24, k Q10 (4.0 = 4096 self-oscillates), inv Q16, gin Q12 */
typedef struct { int32_t s[4]; } lad_state_t;

static inline void lad_coef(lad_coef_t *c, int32_t cut, int32_t k10)
{
    int32_t G = g24_at(LAD_G24, cut), den;
    c->G = G;
    c->G2 = (int32_t)(((int64_t)G * G) >> 24);
    c->G3 = (int32_t)(((int64_t)c->G2 * G) >> 24);
    c->G4 = (int32_t)(((int64_t)c->G3 * G) >> 24);
    c->k = k10;
    den = 65536 + (int32_t)(((int64_t)k10 * c->G4) >> 18);   /* 1 + k G^4, Q16 (1 .. 5) */
    c->inv = (int32_t)(0xFFFFFFFFu / (uint32_t)den);   /* Q16 */
    c->gin = 4096 + 2 * k10;                   /* 1 + k/2: the bass stays, the loop is pushed harder as the resonance rises */
}

static inline __attribute__((always_inline)) int32_t lad_step(const lad_coef_t *c, lad_state_t *s, int32_t in)
{
    int32_t G = c->G, *st = s->s, v, y, u, e;
    int32_t S1 = st[0] - (int32_t)(((int64_t)G * st[0]) >> 24), S2 = st[1] - (int32_t)(((int64_t)G * st[1]) >> 24);
    int32_t S3 = st[2] - (int32_t)(((int64_t)G * st[2]) >> 24), S4 = st[3] - (int32_t)(((int64_t)G * st[3]) >> 24);
    int32_t x = ((in * c->gin) >> 12) * (1 << FQ);
    int32_t acc = (int32_t)(((int64_t)c->G3 * S1 + (int64_t)c->G2 * S2 + (int64_t)G * S3) >> 24) + S4;
    int32_t y4 = (int32_t)(((int64_t)((int32_t)(((int64_t)c->G4 * x) >> 24) + acc) * c->inv) >> 16);   /* the loop's output, linear */
    e = x - (int32_t)(((int64_t)c->k * clampi(y4, -(131072 << FQ), (131071 << FQ))) >> 10);
    u = sat_tanh(e >> FQ) * (1 << FQ) + (e & ((1 << FQ) - 1));   /* (the bits under the tanh's step kept: it is linear there) */
    v = (int32_t)(((int64_t)(u - st[0]) * G) >> 24); y = v + st[0]; st[0] = y + v;
    v = (int32_t)(((int64_t)(y - st[1]) * G) >> 24); y = v + st[1]; st[1] = y + v;
    v = (int32_t)(((int64_t)(y - st[2]) * G) >> 24); y = v + st[2]; st[2] = y + v;
    v = (int32_t)(((int64_t)(y - st[3]) * G) >> 24); y = v + st[3]; st[3] = y + v;
    return (y + (1 << (FQ - 1))) >> FQ;
}
