/* SPDX-License-Identifier: GPL-3.0-only */
/* (NOTTURNO) The sampler: eight short recordings (the iPhone app records them, obv_remote.h brings them over), played by
 * a fifth track of the sequencer, by the app's pads or by the keys. Mono, 22.05 kHz, 8-bit mu-law, read straight from the
 * flash (no RAM); they have their own voices, so they never take one of the eight cards.
 *   0xB9000 the directory (one sector), 0xBA000-0xDFFFF the sound: 152 KB = ~7 s. Free on the FM-1: between OberVave's
 *   patterns and the update loader's staging area. The SMK-37 has no such room: no sampler there. */
#include "obv_ulaw.h"
#define SMP_N 8u
#define SMP_STEPS 64u                           /* four bars of sixteenths */
#define SMP_RATE 22050u
#define SMP_MAX 44100u                          /* 2 s each (the play position is Q16 in 32 bits: 65535 at most) */
#define SMP_SECT 38u
#define SMP_ON (!BOARD_SMK37)
#define SMP_MAGIC 0x31504D53u                   /* "SMP1" */
typedef struct {
    uint32_t len;                               /* bytes = samples; 0 = empty */
    uint8_t sec, a, b, vol;                     /* the first sector; played from a to b (0..100 %), volume 0..127 */
    int8_t pitch;                               /* -24..24 semitones */
    uint8_t rev, pad[2];
    char name[10];
    uint8_t pad2[2];
} smp_t;
typedef struct { uint32_t magic; smp_t s[SMP_N]; uint32_t sum; } smpdir_t;
static smpdir_t smpd;
static uint32_t smp_dirty, smp_t0;              /* a trim, a pitch moved: the directory to write, since when */

#if defined(OBV_HOST)                           /* the host's flash */
static uint8_t smp_ram[SMP_SECT * 4096u];
static smpdir_t smp_dir_ram;
static const uint8_t *smp_ptr(uint32_t sec) { return smp_ram + sec * 4096u; }
static int smp_erase(uint32_t sec) { memset(smp_ram + sec * 4096u, 0xFF, 4096); return 0; }
static int smp_write(uint32_t sec, uint32_t off, const uint8_t *p, uint32_t n) { memcpy(smp_ram + sec * 4096u + off, p, n); return 0; }
static int smp_dir_read(void) { smpd = smp_dir_ram; return 0; }
static int smp_dir_write(void) { smp_dir_ram = smpd; return 0; }
#elif SMP_ON
static const uint8_t *smp_ptr(uint32_t sec) { return (const uint8_t *)FL_XIP(SMP_AT + sec * 0x1000u); }
static int smp_erase(uint32_t sec) { uint32_t took; fm1_wdt_feed(); return flash_ok && sec < SMP_SECT ? fl_erase4k(SMP_AT + sec * 0x1000u, &took) : -1; }
static int smp_write(uint32_t sec, uint32_t off, const uint8_t *p, uint32_t n) { return flash_ok && sec * 0x1000u + off + n <= SMP_SECT * 0x1000u ? fl_write(SMP_AT + sec * 0x1000u + off, p, n) : -1; }
static int smp_dir_read(void) { return flash_ok ? st_read(SMP_DIR_AT, &smpd, sizeof smpd) : -1; }
static int smp_dir_write(void)
{
    uint32_t took;
    fm1_wdt_feed();
    if (!flash_ok || fl_erase4k(SMP_DIR_AT, &took)) return -1;
    return fl_write(SMP_DIR_AT, (const uint8_t *)&smpd, sizeof smpd);
}
#else
static const uint8_t *smp_ptr(uint32_t sec) { (void)sec; return 0; }
static int smp_erase(uint32_t sec) { (void)sec; return -1; }
static int smp_write(uint32_t sec, uint32_t off, const uint8_t *p, uint32_t n) { (void)sec; (void)off; (void)p; (void)n; return -1; }
static int smp_dir_read(void) { return -1; }
static int smp_dir_write(void) { return -1; }
#endif
static uint32_t smp_sum(const smpdir_t *d)      /* FNV-1a over the entries */
{
    const uint8_t *p = (const uint8_t *)d->s;
    uint32_t h = 0x811C9DC5u, i;
    for (i = 0; i < sizeof d->s; i++) h = (h ^ p[i]) * 0x01000193u;
    return h;
}
static uint32_t smp_sectors(uint32_t len) { return (len + 4095u) / 4096u; }
static void smp_fix(smp_t *s)                   /* an entry within its bounds, whatever was in the flash */
{
    if (s->len > SMP_MAX || s->sec + smp_sectors(s->len) > SMP_SECT) s->len = 0;
    if (s->b > 100u) s->b = 100;
    if (!s->b) s->b = 1;
    if (s->a >= s->b) s->a = (uint8_t)(s->b - 1u);
    if (s->vol > 127u) s->vol = 127;
    if (s->pitch > 24) s->pitch = 24;
    if (s->pitch < -24) s->pitch = -24;
    s->rev = s->rev ? 1 : 0;
}
static void smp_init(void)
{
    uint32_t i;
    if (smp_dir_read() || smpd.magic != SMP_MAGIC || smpd.sum != smp_sum(&smpd)) memset(&smpd, 0, sizeof smpd);
    smpd.magic = SMP_MAGIC;
    for (i = 0; i < SMP_N; i++) smp_fix(&smpd.s[i]);
}
static int smp_dir_save(void) { smpd.sum = smp_sum(&smpd); return smp_dir_write(); }
static int32_t smp_room(uint32_t slot, uint32_t len)   /* the first free run of sectors that holds len; -1: none */
{
    uint32_t need = smp_sectors(len), at, i, ok;
    for (at = 0; at + need <= SMP_SECT; at++) {
        for (ok = 1, i = 0; i < SMP_N && ok; i++) {
            const smp_t *s = &smpd.s[i];
            if (i != slot && s->len && at < s->sec + smp_sectors(s->len) && s->sec < at + need) ok = 0;
        }
        if (ok) return (int32_t)at;
    }
    return -1;
}

/* ---- the fifth track: a slot per sixteenth, four bars at most, on the sequencer's beat; its mix */
#define SMT_MAGIC 0x32544D53u                   /* "SMT2" */
#define SMT_MAGIC1 0x31544D53u                  /* "SMT1": without the pitches */
typedef struct { uint32_t magic; uint8_t len, lvl, cho, dly, rev, mute, pad[2]; uint8_t st[SMP_STEPS]; int8_t pit[SMP_STEPS]; } smptrk_t;   /* st: slot + 1, 0 none; pit: semitones (played on the keys) */
_Static_assert(sizeof(smptrk_t) <= 256u, "the end of a pattern slot");
static smptrk_t smt, smt_q;                     /* the working pattern's, the next pattern's (with pat_q) */
static smptrk_t smt_old, smt_clip;              /* the one a save waits with (pat_old), MEMORY's COPY */
static void smt_init(smptrk_t *t) { memset(t, 0, sizeof *t); t->magic = SMT_MAGIC; t->len = 64; t->lvl = 100; }
static void smt_fix(smptrk_t *t)
{
    uint32_t i;
    if (t->magic == SMT_MAGIC1) { t->magic = SMT_MAGIC; memset(t->pit, 0, sizeof t->pit); }
    if (t->magic != SMT_MAGIC) { smt_init(t); return; }
    if (t->len != 16u && t->len != 32u && t->len != 48u) t->len = 64;
    if (t->lvl > 127u) t->lvl = 127;
    t->cho &= 127u; t->dly &= 127u; t->rev &= 127u; t->mute = t->mute ? 1 : 0;
    for (i = 0; i < SMP_STEPS; i++) { if (t->st[i] > SMP_N) t->st[i] = 0; if (!t->st[i] || t->pit[i] > 36 || t->pit[i] < -36) t->pit[i] = 0; }
}

/* ---- its voices (ISR). Two sound at once, two more only fade: a new hit never cuts one dead */
#define SMV_N 4u
#define SMV_FADE 128u                           /* 2.9 ms */
typedef struct { const uint8_t *p; uint32_t ph, end, inc, last, dying, age; int32_t g; uint8_t on, rev, slot; } smv_t;   /* ph, end: Q16 */
static smv_t smv[SMV_N];
static uint32_t smv_n;                          /* hits so far: the oldest goes first */
static volatile uint32_t ctl_smp_off;           /* another track is soloed */
static volatile uint32_t ui_smp_peak;
static volatile uint32_t smp_lock;              /* slot + 1 being written: it does not start */

static void smp_hit(uint32_t slot, uint32_t vel, int32_t semi)
{
    const smp_t *s = &smpd.s[slot % SMP_N];
    smv_t *v = 0;
    uint32_t i, nlive = 0, old = 0xFFFFFFFFu, a, b;
    int32_t st, oc = 0;
    if (!s->len || smp_lock == slot % SMP_N + 1u) return;
    for (i = 0; i < SMV_N; i++) if (smv[i].on && !smv[i].dying) nlive++;
    while (nlive > 1u) {                         /* the oldest sounding ones fade */
        smv_t *w = 0;
        for (i = 0, old = 0xFFFFFFFFu; i < SMV_N; i++) if (smv[i].on && !smv[i].dying && smv[i].last < old) { old = smv[i].last; w = &smv[i]; }
        w->dying = SMV_FADE; nlive--;
    }
    for (i = 0; i < SMV_N && !v; i++) if (!smv[i].on) v = &smv[i];
    if (!v) for (v = &smv[0], i = 1; i < SMV_N; i++) if (smv[i].dying && (!v->dying || smv[i].dying < v->dying)) v = &smv[i];
    st = s->pitch + semi;
    if (st < -36) st = -36;
    if (st > 36) st = 36;
    while (st < 0) { st += 12; oc--; }
    while (st >= 12) { st -= 12; oc++; }
    v->on = 0;
    v->inc = oc < 0 ? SMP_INC[st] >> -oc : SMP_INC[st] << oc;
    a = s->len * s->a / 100u; b = s->len * s->b / 100u;
    if (b <= a) return;
    v->p = smp_ptr(s->sec) + (s->rev ? b - 1u : a);
    v->ph = 0; v->end = (b - a) << 16;
    v->rev = s->rev; v->slot = (uint8_t)(slot % SMP_N);
    v->g = (int32_t)(vel * s->vol * 33u) >> 5;  /* Q14: 127 x 127 = ~1 */
    v->dying = 0; v->age = 0; v->last = ++smv_n;
    v->on = 1;
}
static void smp_stop(uint32_t slot)             /* slot SMP_N: all */
{
    uint32_t i;
    for (i = 0; i < SMV_N; i++) if (smv[i].on && !smv[i].dying && (slot >= SMP_N || smv[i].slot == slot)) smv[i].dying = SMV_FADE;
}
static int smp_sounding(void) { uint32_t i, r = 0; for (i = 0; i < SMV_N; i++) r |= smv[i].on; return (int)r; }

/* n frames added to the mix and its sends, at the buses' scale. Four-point Hermite between the samples: the plain line
 * would dull the top and leave images above 11 kHz */
static int32_t smp_g0;                          /* the level as it moves */
static void smp_render(int32_t *out, int32_t *sc, int32_t *sd, int32_t *sr, uint32_t n)
{
    uint32_t k, i, pk = 0;
    int32_t lvl = smt.mute || ctl_smp_off ? 0 : (int32_t)smt.lvl, target = lvl * lvl * 4096 / 10000, g0 = smp_g0, dg;
    int32_t cs = smt.cho, ds = smt.dly, rs = smt.rev;
    smp_g0 += (target - smp_g0) / 2;
    if (target - smp_g0 < 2 && smp_g0 - target < 2) smp_g0 = target;
    dg = (smp_g0 - g0) * 256 / (int32_t)n;
    for (k = 0; k < SMV_N; k++) {
        smv_t *v = &smv[k];
        const uint8_t *p = v->p;
        int32_t d = v->rev ? -1 : 1, g = g0 * 256;
        uint32_t last;
        if (!v->on) continue;
        last = (v->end >> 16) - 1u;
        for (i = 0; i < n; i++, g += dg) {
            uint32_t x = v->ph >> 16;
            int32_t f = (int32_t)(v->ph >> 4 & 4095u), y0, y1, y2, y3, c, e, y;
            if (v->ph >= v->end) { v->on = 0; break; }
            y1 = ULAW[p[(int32_t)x * d]];
            y0 = x ? ULAW[p[(int32_t)(x - 1u) * d]] : y1;
            y2 = x < last ? ULAW[p[(int32_t)(x + 1u) * d]] : y1;
            y3 = x + 1u < last ? ULAW[p[(int32_t)(x + 2u) * d]] : y2;
            c = (3 * (y1 - y2) + y3 - y0) >> 1;
            e = y0 - ((5 * y1) >> 1) + 2 * y2 - (y3 >> 1);
            y = y1 + ((((((c * f) >> 12) + e) * f >> 12) + ((y2 - y0) >> 1)) * f >> 12);
            if (!v->dying && v->end - v->ph <= v->inc * SMV_FADE) v->dying = (v->end - v->ph) / v->inc + 1u;   /* its end: a fade, no click */
            if (v->age < 32u) y = (y * (int32_t)++v->age) >> 5;   /* a start in the middle of a wave */
            if (v->dying) { y = (y * (int32_t)(v->dying > SMV_FADE ? SMV_FADE : v->dying)) >> 7; if (!--v->dying) v->on = 0; }
            y = (int32_t)(((int64_t)(y * (v->g >> 2) >> 12) * (g >> 8)) >> 12);
            if ((uint32_t)(y < 0 ? -y : y) > pk) pk = (uint32_t)(y < 0 ? -y : y);
            out[2u * i] += y; out[2u * i + 1u] += y;
            sc[i] += (y * cs) >> 7; sd[i] += (y * ds) >> 7; sr[i] += (y * rs) >> 7;
            v->ph += v->inc;
            if (!v->on) break;
        }
    }
    if (pk > ui_smp_peak) ui_smp_peak = pk;
}

/* ---- the hits asked for by the main loop (the app's pads, the keys): one writer, one reader */
#define SMQ 16u
static struct { uint8_t slot, vel; int8_t semi; uint8_t off; } smq[SMQ];
static volatile uint32_t smq_w, smq_r;
static void smp_ask(uint32_t slot, uint32_t vel, int32_t semi, uint32_t off)
{
    if (smq_w - smq_r >= SMQ) return;
    smq[smq_w % SMQ].slot = (uint8_t)slot; smq[smq_w % SMQ].vel = (uint8_t)vel; smq[smq_w % SMQ].semi = (int8_t)semi; smq[smq_w % SMQ].off = (uint8_t)off;
    RING_PUBLISH();
    smq_w++;
}
static void smp_take(void)
{
    while (smq_r != smq_w) {
        RING_TAKE();
        if (smq[smq_r % SMQ].off) smp_stop(smq[smq_r % SMQ].slot);
        else smp_hit(smq[smq_r % SMQ].slot, smq[smq_r % SMQ].vel, smq[smq_r % SMQ].semi);
        smq_r++;
    }
}
