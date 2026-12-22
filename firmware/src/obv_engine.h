/* SPDX-License-Identifier: GPL-3.0-only */
/* The engine: 8 voices for four sounds (one per track) in the audio ISR, as the originals' eight voice cards. The main
 * loop sends note events through a ring and writes the live patches and the controllers; the ISR owns the voices, the
 * held-note lists, the arpeggiators and the sustain. */
#ifndef RING_PUBLISH                            /* (one core: the ISR runs whole between two main-loop instructions) */
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#endif
#ifndef RING_TAKE
#define RING_TAKE() __asm__ volatile("" ::: "memory")
#endif
#define NV 8u
#define NPART 4u                               /* the four tracks' sounds */
#define NCARD 8u                                /* the originals' voice cards: the tables below, the LEDs */
#define NHELD 16u
#define ENV_ONE (1 << 24)
#define LEVEL_FLOOR 2048                        /* -78 dB: a release below this frees the voice */

enum { E_IDLE, E_ATT, E_DEC, E_SUS, E_REL };
typedef struct { uint32_t stage; int32_t level; } env_t;   /* level Q24 */

typedef struct {
    osc_t o1, o2;
    uint32_t noise;
    env_t fe, ae;
    svf_state_t f1;
    svf_coef_t c1, c10;                         /* (NOTTURNO) c10, lc0, c20: the last block's, the samples glide from them */
    union {                                     /* (ITALO) one or the other, never both: the RAM stays as it was */
        struct { lad_state_t lad; lad_coef_t lc, lc0; };   /* the 24 dB ladder */
        struct { svf_state_t f2; svf_coef_t c2, c20; };    /* TRAVEL's high-pass */
        struct { uint32_t mph[6]; int32_t te, ne, pe; uint8_t inst, choke, kit; } dr;   /* a DRUM hit: the hat's six
                                                 * square phases, the tone's, the noise's and the pitch's decays (Q24) */
    };
    int32_t bnd8;                               /* (ITALO) BENDER: the bend still to come, Q8 semitones (to 0) */
    uint32_t rep_ph;                            /* (ITALO) REPEAT's phase: a wrap retriggers the envelopes */
    uint32_t inc1, inc2, pw1, pw2;              /* this block's oscillator settings */
    int32_t amp0, amp1;                         /* Q15 at the block's start and end */
    int32_t pitch16, target16;                  /* Q16 semitones: the glide */
    int32_t det8;                               /* unison / dual offset, Q8 */
    int32_t gl, gr;                             /* pan gains Q12 */
    int32_t drift;                              /* the vintage random walk */
    uint32_t lfo_blk;                           /* blocks since the note on (LFO delay / fade) */
    int32_t lfo_fade;                           /* Q15 */
    uint32_t seq;                               /* allocation order */
    uint8_t note, vel, gate;                    /* gate: the key (or the arp) holds it */
    uint8_t part;                               /* the track whose sound it is, 0..3 */
    uint8_t grp;                                /* a card of its sound's MONO / UNISON group */
    uint8_t drum;                               /* (ITALO) 1: a DRUM hit (its union holds the kit's numbers); 2: a PARA card */
    uint8_t ft_was;                             /* (NOTTURNO) the filter type of the last block (0xFF: none: no glide) */
} voice_t;

/* four sounds, one per track (A's also sets the effects). The main loop writes, the ISR reads. */
static patch_t live_p[NPART];
#define live (live_p[0])                        /* track A's sound: the effects' settings are its */
/* the mixer (main loop writes): per track a level 0..127, a pan -64..64, a send into the effects 0..127; muted: bit t */
static volatile uint8_t ctl_mix_lvl[NPART] = {100, 100, 100, 100};
static volatile uint8_t ctl_mix_cho[NPART] = {127, 127, 127, 127}, ctl_mix_dly[NPART] = {127, 127, 127, 127}, ctl_mix_rev[NPART] = {127, 127, 127, 127};   /* (VIBE) the three sends */
static volatile int8_t ctl_mix_pan[NPART];
static volatile uint8_t ctl_mix_drv[NPART];   /* (VIBE) the 4th send: DRIVE */
static volatile uint32_t ctl_mix_off;           /* bit t: track t silent (muted, or another one soloed) */
/* the next pattern's mixer, drive and master, prepared by the main loop with the pattern (pat_q), taken by the ISR on
 * the downbeat it swaps the pattern in: the mix changes with the first note, not a frame later */
typedef struct { uint8_t lvl[NPART], cho[NPART], dly[NPART], rev[NPART], drv[NPART]; int8_t pan[NPART]; uint32_t off;
                 uint8_t dv_type, dv_amt, dv_tone, dv_mix, m_vol, m_dj, m_drive, m_comp; } mxq_t;
static mxq_t mx_q;
static volatile uint32_t ctl_mx_swap;
static voice_t vc[NV];
static uint32_t vseq, rr;                       /* allocation counter, round-robin pointer */

/* main loop -> ISR: note events */
typedef struct { uint8_t type, note, vel, part; } nev_t;   /* type 1 on, 0 off; part: the track's sound */
#define NQ 64u
static nev_t nq[NQ];
static volatile uint32_t nq_w, nq_r;
static void note_event_p(uint32_t part, uint32_t on, uint32_t note, uint32_t vel)
{
    if (nq_w - nq_r >= NQ) return;              /* a flood: drop (the ISR drains 64 per block) */
    nq[nq_w % NQ].part = (uint8_t)part;
    nq[nq_w % NQ].type = (uint8_t)on;
    nq[nq_w % NQ].note = (uint8_t)note;
    nq[nq_w % NQ].vel = (uint8_t)vel;
    RING_PUBLISH();
    nq_w++;
}
static void note_event(uint32_t on, uint32_t note, uint32_t vel) { note_event_p(0, on, note, vel); }

/* the controllers (main loop writes) */
static volatile int32_t ctl_bend;               /* -8192..8191 */
static volatile uint32_t ctl_sustain, ctl_hold, ctl_cc7 = 127;   /* ctl_hold: bit p = sound p's HOLD */
#if BOARD_SMK37
static volatile int32_t ctl_vib;                /* the SMK-37's mod wheel 0..127: a vibrato from the LFO, up to +-1/2 semitone */
#endif
static volatile int32_t ctl_tune8;              /* global tune, Q8 semitones */
static int32_t tun16[128];                      /* (3.6) TUNING: each key's offset from 12-TET, Q16 semitones (obv_scale.h fills it) */
#define NOTE16(n) (((int32_t)(n) << 16) + tun16[(n) & 127u])
static volatile uint32_t ctl_tempo = 120, ctl_ext_quarter;   /* MIDI clock: frames per quarter, 0 = none */
static volatile uint32_t ctl_ext_lock, ctl_ext_beats;   /* the transport came from the clock's START (its phase is locked
                                                 * on), and the master's quarters counted since (24 clocks each) */
static volatile uint32_t ctl_ext_link;          /* (4.0) SYNC LINK: Ableton Link's pulses lead (obv_net.h); the clock out
                                                 * goes on with them (no echo: they never came in over MIDI) */
static volatile uint32_t ctl_clk_out;           /* (3.7) MIDI clock, start and stop go out (obv_seq.h) */
static uint32_t ck_t0 __attribute__((unused)), ck_off;   /* this audio half's start (timer ticks) and the block's frame in it */
static volatile uint32_t ctl_arp_restart, ctl_panic;

/* ISR -> main loop */
static volatile int32_t ui_vlevel[NV];          /* each voice's amp envelope, Q15 */
static volatile uint8_t ui_vnote[NV];
static volatile uint32_t ui_render_us, ui_arp_step;
#define SCOPE_N 240u
static int16_t scope[SCOPE_N];
static volatile uint32_t scope_state, scope_stride = 4;   /* 0 idle, 1 armed, 2 running, 3 done */

/* ---- the held notes (ISR): in order of pressing, physically down or held by the pedal / latch */
static struct { uint8_t note, vel, phys; } held[NPART][NHELD];   /* per sound: its keys */
static uint32_t nheld[NPART];
static uint32_t rnd_state = 0x9E3779B9u;

/* ---- the four sounds as the ISR sees them: the patch, its LFO (global per sound, as the originals'), the numbers
 * derived from the patch once per block */
typedef struct {
    const patch_t *p;
    uint32_t lfo_ph, lfo_rnd_a, lfo_rnd_b;
    int32_t lfo_val;                            /* this block, Q15 */
    int32_t last_pitch16;                       /* where a glide starts from */
    int32_t fenv_amt, keytrk, velflt, lfo_pd, lfo_fd, lfo_pwd, lfo_ad, wheel_q, bend8, env_o2, det_fine8;
    int32_t lvl1, lvl2, lvln, drive_q12, reso_k, lad_k, vint, sus_f, sus_a, gain_q12, morph_q;
    int32_t cut_sm, reso_sm;                    /* CUTOFF and RESO slewed (Q8), ~25 ms: a CC sweep in semitone steps glides */
    int32_t bend_sm;                            /* the bend slewed (Q16 semitones), ~6 ms: a wheel in coarse steps glides */
    uint32_t pw1_base, pw2_base, w1, w2, ftype, sync_on, xmod_q, glide_k;
    uint32_t mode, cw1, cw2, cw_ph1, cw_ph2, tv_ph;   /* (ITALO) MODE; CHO I / II on the oscillators, their PWM phases;
                                                 * the filter's own vibrato */
    int32_t tv_val, tv_d;
} part_t;
static part_t pt[NPART] = {{&live_p[0], 0, 0, 0, 0, 60 << 16}, {&live_p[1], 0, 0, 0, 0, 60 << 16},
                            {&live_p[2], 0, 0, 0, 0, 60 << 16}, {&live_p[3], 0, 0, 0, 0, 60 << 16}};

/* ---- (ITALO) PARA: one card per sound, as a string machine's one filter and envelope for every key. Each key held
 * is a pair of oscillators in it, with an envelope of its own (ATTACK, RELEASE: the keying), summed before the filter */
#define NPARA 6u
typedef struct { osc_t o1, o2; uint32_t inc1, inc2, seq; env_t e; int32_t lv0, lv1; uint8_t note, on; } para_t;
static para_t para[NPART][NPARA];
static uint32_t para_seq;
static void para_on(uint32_t p, uint32_t note)  /* the key's pair: its own (struck again), a silent one, the quietest
                                                 * released one, else the oldest */
{
    para_t *s = para[p];
    uint32_t i, pick = NPARA, best = 0xFFFFFFFFu;
    for (i = 0; i < NPARA && pick == NPARA; i++) if (s[i].note == note && (s[i].on || s[i].e.stage)) pick = i;
    for (i = 0; i < NPARA && pick == NPARA; i++) if (!s[i].on && !s[i].e.stage) pick = i;
    if (pick == NPARA)
        for (i = 0; i < NPARA; i++) if (!s[i].on && (uint32_t)s[i].e.level < best) { best = (uint32_t)s[i].e.level; pick = i; }
    if (pick == NPARA)
        for (i = 0, best = 0xFFFFFFFFu; i < NPARA; i++) if (s[i].seq < best) { best = s[i].seq; pick = i; }
    s[pick].note = (uint8_t)note;
    s[pick].on = 1;
    s[pick].seq = ++para_seq;
    if (s[pick].e.stage == E_IDLE || s[pick].e.stage == E_REL) s[pick].e.stage = E_ATT;
}
static void para_off(uint32_t p, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < NPARA; i++) if (para[p][i].note == note) para[p][i].on = 0;
}
static void para_clear(uint32_t p)
{
    uint32_t i;
    for (i = 0; i < NPARA; i++) { para[p][i].on = 0; para[p][i].e.stage = E_IDLE; para[p][i].e.level = 0; para[p][i].lv0 = para[p][i].lv1 = 0; }
}

/* ---- (ITALO) DRUM: a synthesized kit, as the early-80s drum machines'. The note's name picks the instrument (any
 * octave: C2 36 the kick, D2 the snare, F#2 the closed hat, as General MIDI there); the patch: FINE tunes the kit
 * (+-12), DECAY scales every decay (1/4 .. 3x), CUTOFF moves the noise and the hats' colour, NOISE is the snares'
 * snap, DRIVE drives, SPREAD the instruments' places in the stereo */
enum { DK_KICK, DK_RIM, DK_SNARE, DK_CLAP, DK_SNARE2, DK_TOMLO, DK_HATC, DK_TOMMID, DK_HATP, DK_TOMHI, DK_HATO, DK_BELL, NDK };
enum { DKK_TONE, DKK_METAL, DKK_BELL, DKK_CLAP };
enum { DKN_BP, DKN_HP, DKN_RAW };
typedef struct { int16_t p8, p8b; uint16_t t_ms, n_ms; uint8_t pdep, p_ms; uint8_t ncut, nmode, tlev, nlev; int8_t pan; uint8_t kind, snap; } dkit_t;
#include "obv_kits.h"                           /* (NOTTURNO) ten kits, made by tools/gen_kits.py; 0 = ITALO, as it was */
#include "obv_sampler.h"
static const int16_t DK_METAL8[6] = {14286, 16031, 16891, 18427, 18572, 20314};   /* the hats' six squares (the 808's) */
static const uint16_t DK_SCALE[16] = {64, 76, 91, 108, 128, 152, 181, 215, 256, 304, 362, 431, 512, 609, 724, 861};   /* DECAY: Q8 */
static inline int32_t dk_coef(uint32_t ms)      /* a decay of ms per block (Q16) */
{
    uint32_t n = ms * 441u / 10u;
    if (n < 32u) n = 32u;
    return 65536 - (int32_t)((65536u * CTL) / n);
}
static inline int32_t dk_sin(uint32_t ph)       /* Q15: a parabola a half, refined (y + 0.225 (y|y| - y)): within 0.1 % of
                                                 * a sine, so the kick's body is clean, not buzzy */
{
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x, y = (x * (32768 - ax)) >> 13, ay = y < 0 ? -y : y;
    return y + (((((y * ay) >> 15) - y) * 7373) >> 15);
}
_Static_assert(sizeof(((voice_t *)0)->dr) <= sizeof(lad_state_t) + sizeof(lad_coef_t), "the hit outgrew the ladder's room");

static void held_remove(uint32_t p, uint32_t note)
{
    uint32_t i, j;
    for (i = j = 0; i < nheld[p]; i++)
        if (held[p][i].note != note) held[p][j++] = held[p][i];
    nheld[p] = j;
}

/* ---- vintage: each voice card has its own small offsets, scaled by the knob */
static const int16_t VINT_TUNE8[NCARD] = {-20, 12, 7, -15, 18, -9, 3, -17};     /* +-8 cents */
static const int16_t VINT_CUT8[NCARD] = {-300, 250, 120, -380, 60, 330, -180, 220};   /* +-1.5 semitones */
static const int8_t VINT_ENV[NCARD] = {10, -6, 14, -12, 3, -16, 8, -4};         /* /128: +-12 % on the times */
static const int8_t PAN_CARD[NCARD] = {-40, 40, -24, 24, -56, 56, -10, 10};     /* the originals' pan pots */

static void voice_pan(voice_t *v, int32_t pan)   /* -64..64 */
{
    uint32_t pos = (uint32_t)(clampi(pan, -64, 64) + 64);
    v->gl = PAN_Q12[128u - pos];
    v->gr = PAN_Q12[pos];
}

static void voice_start(voice_t *v, uint32_t part, uint32_t note, uint32_t vel, int32_t det8, int32_t pan)
{
    const uint8_t *pv = pt[part].p->v;
    if (v->drum) { memset(&v->lad, 0, sizeof(lad_state_t) + sizeof(lad_coef_t)); v->drum = 0; }   /* (ITALO) a hit's numbers
                                                 * are no filter's state */
    v->bnd8 = -(int32_t)pv[P_BENDER] * 24;      /* (ITALO) up to an octave below, into the note */
    v->rep_ph = 0;
    v->part = (uint8_t)part;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->gate = 1;
    v->seq = ++vseq;
    v->det8 = det8;
    v->target16 = NOTE16(note);
    v->pitch16 = pv[P_GLIDE] ? pt[part].last_pitch16 : v->target16;
    v->fe.stage = E_ATT;
    v->ae.stage = E_ATT;
    v->lfo_blk = 0;
    v->lfo_fade = pv[P_LFO_DELAY] ? 0 : 32767;
    voice_pan(v, pan);
}

static int part_grouped(uint32_t part)
{
    uint32_t m = pt[part].p->v[P_MODE];
    return m == M_MONO || m == M_UNISON || m == M_PARA;
}

/* the eight cards are shared by the four sounds. POLY / DUAL: round robin over the cards; steal the oldest released,
 * then the oldest. A card that sounds in another sound's MONO / UNISON group is kept (a held bass or lead is never
 * cut by a chord); only if nothing else is left */
static uint32_t voice_alloc(uint32_t part)
{
    uint32_t i, v, pick = 0xFFFFFFFFu, best = 0xFFFFFFFFu;
#define KEPT(v) (vc[v].grp && vc[v].gate && vc[v].part != part)
    for (i = 0; i < NV; i++) {
        v = (rr + i) % NV;
        if (vc[v].ae.stage == E_IDLE && !KEPT(v)) { rr = v + 1u; return v; }
    }
    for (v = 0; v < NV; v++)
        if (!KEPT(v) && !vc[v].gate && !(vc[v].drum == 1u && vc[v].lfo_blk < 250u) && vc[v].seq < best) { best = vc[v].seq; pick = v; }
                                                /* (NOTTURNO: a hit is a released card from its start; its first 90 ms are not
                                                 * taken for a pad's note while anything else will do: the kick keeps its body) */
    if (best == 0xFFFFFFFFu)
        for (v = 0; v < NV; v++)
            if (!KEPT(v) && vc[v].seq < best) { best = vc[v].seq; pick = v; }
    if (pick == 0xFFFFFFFFu)                    /* (every card held by another group: the oldest anyway) */
        for (v = 0; v < NV; v++)
            if (vc[v].seq < best) { best = vc[v].seq; pick = v; }
#undef KEPT
    rr = pick + 1u;
    return pick;
}

/* a MONO / UNISON group: n cards for one note. Its own cards first, then idle ones, then released, then the oldest
 * POLY ones; another group's sounding cards last. Returns them in g[] (its order: the detune / pan spread) */
static void group_pick(uint32_t part, uint32_t n, uint8_t *g)
{
    uint32_t i, v, taken = 0;
    for (i = 0; i < n; i++) {
        uint32_t best = 0xFFFFFFFFu, pick = 0, score, bs = 0xFFFFFFFFu;
        for (v = 0; v < NV; v++) {
            if (taken >> v & 1u) continue;
            if (vc[v].part == part && vc[v].grp) score = 0;
            else if (vc[v].ae.stage == E_IDLE && !vc[v].gate) score = 1;
            else if (!vc[v].gate) score = 2;
            else if (!vc[v].grp) score = 3;
            else score = 4;
            if (score < bs || (score == bs && vc[v].seq < best)) { bs = score; best = vc[v].seq; pick = v; }
        }
        taken |= 1u << pick;
        g[i] = (uint8_t)pick;
    }
}

static uint32_t uni_count(uint32_t part)
{
    uint32_t m = pt[part].p->v[P_MODE];
    return m == M_MONO ? 1u : m == M_UNISON ? (uint32_t)clampi(pt[part].p->v[P_UNI_N], 1, (int32_t)NV) : 0u;
}
static uint8_t grp_v[NPART][NV];                /* each sound's group: its cards, in spread order */
static uint32_t grp_n[NPART];

static void drum_start(voice_t *v, uint32_t inst, uint32_t kit)   /* (ITALO) after voice_start: the hit from its first sample */
{
    v->drum = 1;
    memset(&v->dr, 0, sizeof v->dr);
    v->dr.inst = (uint8_t)inst; v->dr.kit = (uint8_t)kit;
    v->dr.te = v->dr.ne = v->dr.pe = ENV_ONE;
    v->o1.ph = v->o2.ph = 0;                    /* (the body from its zero crossing: no click but the stick's) */
    v->f1.ic1 = v->f1.ic2 = 0;
    v->ft_was = 0xFF;                           /* (the union now holds the hit: a filter after it starts afresh) */
    v->amp0 = v->amp1 = 0;
    v->pw1 = v->pw2 = 0;
    v->lfo_blk = 0;
    v->gate = 0;                                /* one-shot: no key holds it, it is a released card for the allocator */
    v->ae.stage = E_DEC;
    v->ae.level = ENV_ONE;
    v->fe.stage = E_IDLE;
}

static void voice_trigger(uint32_t part, uint32_t note, uint32_t vel)
{
    const uint8_t *pv = pt[part].p->v;
    uint32_t mode = pv[P_MODE], n, i, legato = 0;
    int32_t det = (pv[P_UNI_DET] * pv[P_UNI_DET]) >> 6, spread = pv[P_SPREAD];
    if (mode == M_POLY) {
        uint32_t v = voice_alloc(part);
        voice_start(&vc[v], part, note, vel, 0, (PAN_CARD[v % NCARD] * spread) >> 7);
        vc[v].grp = 0;
    } else if (mode == M_DRUM) {                /* (ITALO) a hit on a card of its own; the closed hat chokes the open one,
                                                 * an instrument struck again cuts its last hit (as the machines' voices) */
        static const uint8_t MAP[12] = {DK_KICK, DK_RIM, DK_SNARE, DK_CLAP, DK_SNARE2, DK_TOMLO, DK_HATC, DK_TOMMID, DK_HATP,
                                        DK_TOMHI, DK_HATO, DK_BELL};
        uint32_t inst = MAP[note % 12u], v, kit = pv[P_FMORPH] < NKIT ? pv[P_FMORPH] : NKIT - 1u;   /* (NOTTURNO: MORPH = the KIT) */
        for (v = 0; v < NV; v++) {
            voice_t *w = &vc[v];
            if (w->part != part || w->drum != 1u || w->ae.stage == E_IDLE) continue;
            if (w->dr.inst == inst || (w->dr.inst == DK_HATO && (inst == DK_HATC || inst == DK_HATP))) w->dr.choke = 1;
        }
        v = voice_alloc(part);
        voice_start(&vc[v], part, note, vel, 0, (DKIT[kit][inst].pan * spread) >> 6);
        drum_start(&vc[v], inst, kit);
        vc[v].grp = 0;
        return;
    } else if (mode == M_PARA) {                /* (ITALO) one card for the sound; each key adds its oscillators to it */
        voice_t *w = grp_n[part] == 1u ? &vc[grp_v[part][0]] : 0;
        para_on(part, note);
        if (w && w->part == part && w->grp && w->drum == 2u && w->ae.stage != E_IDLE) {
            legato = w->gate;                   /* (still sounding: the filter envelope goes on, as the one gate of the keys) */
            w->note = (uint8_t)note;
            w->vel = (uint8_t)vel;
            w->target16 = w->pitch16 = NOTE16(note);
            w->gate = 1;
        } else {
            for (i = 0; i < NPARA; i++)         /* (a new card: what an old one left behind is gone) */
                if (!para[part][i].on) { para[part][i].e.stage = E_IDLE; para[part][i].e.level = 0; para[part][i].lv0 = para[part][i].lv1 = 0; }
            group_pick(part, 1, grp_v[part]);
            grp_n[part] = 1;
            w = &vc[grp_v[part][0]];
            voice_start(w, part, note, vel, 0, 0);
            w->pitch16 = w->target16;
            w->drum = 2;
        }
        w->grp = 1;
    } else if (mode == M_DUAL) {
        uint32_t a = voice_alloc(part), b;
        voice_start(&vc[a], part, note, vel, -det / 2, (-48 * spread) >> 7);
        vc[a].grp = 0;
        b = voice_alloc(part);
        voice_start(&vc[b], part, note, vel, det / 2, (48 * spread) >> 7);
        vc[b].grp = 0;
    } else {
        n = uni_count(part);
        if (grp_n[part] == n) {                 /* a key still down in the group (all its cards still its own): legato */
            uint32_t own = 1;
            for (i = 0; i < n; i++) {
                const voice_t *w = &vc[grp_v[part][i]];
                if (w->part != part || !w->grp) own = 0;
                else if (w->gate) legato = 1;
            }
            legato &= own;
        }
        if (!legato) {
            for (i = 0; i < grp_n[part]; i++)   /* (the cards it had and gives up fall silent) */
                if (vc[grp_v[part][i]].part == part && vc[grp_v[part][i]].grp) vc[grp_v[part][i]].gate = 0;
            group_pick(part, n, grp_v[part]);
            grp_n[part] = n;
        }
        for (i = 0; i < n; i++) {
            voice_t *v = &vc[grp_v[part][i]];
            int32_t d = n > 1 ? (det * (int32_t)(2u * i) / (int32_t)(n - 1u)) - det : 0;
            int32_t pan = n > 1 ? ((int32_t)(128u * i) / (int32_t)(n - 1u) - 64) * spread >> 7 : 0;
            if (legato) {                       /* a key still down: slide, no retrigger */
                v->note = (uint8_t)note;
                v->target16 = NOTE16(note);
                if (!pv[P_GLIDE]) v->pitch16 = v->target16;
                v->det8 = d;
                v->gate = 1;
                voice_pan(v, pan);
            } else
                voice_start(v, part, note, vel, d, pan);
            v->grp = 1;
        }
    }
    pt[part].last_pitch16 = NOTE16(note);
    if (pv[P_LFO_PHASE] == LP_SYNC && !legato) {
        for (i = 0; i < NV; i++)
            if (vc[i].gate && vc[i].part == part && vc[i].note != note) break;
        if (i == NV) pt[part].lfo_ph = 0;       /* the first key of a chord restarts the LFO */
    }
}

/* the key (or the arp, the sequencer) let go of a note. In MONO / UNISON a key still held takes over (legato) */
static void voice_release(uint32_t part, uint32_t note, uint32_t from_arp)
{
    const uint8_t *pv = pt[part].p->v;
    uint32_t v, mode = pv[P_MODE];
    if (mode == M_PARA || mode == M_DRUM) {    /* (ITALO) PARA: the key's pair lets go, the card follows the pairs; DRUM: a hit runs
                                                 * its course. A voice struck before the change (a POLY chord held into it) ends */
        if (mode == M_PARA) para_off(part, note);
        for (v = 0; v < NV; v++)
            if (vc[v].gate && vc[v].note == note && vc[v].part == part && !vc[v].drum) vc[v].gate = 0;
        return;
    }
    if ((mode == M_MONO || mode == M_UNISON) && !from_arp && nheld[part] && pv[P_ARP_MODE] == A_OFF) {
        uint32_t n = grp_n[part], i;
        voice_t *v0 = &vc[grp_v[part][0]];
        if (n && v0->gate && v0->part == part && v0->grp && v0->note == note) {
            for (i = 0; i < n; i++) {
                voice_t *w = &vc[grp_v[part][i]];
                if (w->part != part || !w->grp) continue;   /* (a card another sound took meanwhile) */
                w->note = held[part][nheld[part] - 1u].note;
                w->target16 = NOTE16(w->note);
                if (!pv[P_GLIDE]) w->pitch16 = w->target16;
            }
            pt[part].last_pitch16 = v0->target16;
            for (v = 0; v < NV; v++)            /* (a POLY voice of this note from before the change: ended, the group goes on) */
                if (vc[v].gate && vc[v].note == note && vc[v].part == part && !vc[v].grp) vc[v].gate = 0;
            return;
        }
        /* no hand-over: on as below. A key let go that the group does not sound finds no voice there; one struck before
         * the program became MONO / UNISON (a POLY chord held through the change) is ended, not left hanging */
    }
    for (v = 0; v < NV; v++)
        if (vc[v].gate && vc[v].note == note && vc[v].part == part) vc[v].gate = 0;
}

static void voices_release_all(void)
{
    uint32_t v;
    for (v = 0; v < NV; v++) vc[v].gate = 0;
    for (v = 0; v < NPART; v++) para_clear(v);  /* (ITALO) */
}
static void voices_release_part(uint32_t part)
{
    uint32_t v;
    for (v = 0; v < NV; v++)
        if (vc[v].part == part) vc[v].gate = 0;
    para_clear(part);                           /* (ITALO) */
}

static int seq_phase(uint32_t *ph);             /* the sequencer (its file): running, and where in the beat (frames) */
static int seq_starting(void);                  /* the transport starts (or starts over) in this block */
static void seq_tick(void);                     /* the step sequencer (obv_seq.h): per block, after the arp */

/* the click (main: ctl_click on / off) and a one-bar count-in before a recording (main: ctl_count) */
static volatile uint32_t ctl_click, ctl_count, ui_seq_count;
static int32_t click_amp;
static uint32_t click_ph, click_inc;
static void click_start(uint32_t accent)        /* beat 1 higher and louder */
{
    click_amp = accent ? 9000 : 6000;
    click_ph = 0;
    click_inc = accent ? 233739600u : 155826400u;   /* 2400 / 1600 Hz in 2^32 / 44100 steps */
}

/* ---- the arpeggiators (per block, 0.36 ms steps): one per sound, each on its own keys and its own ARP settings */
typedef struct { uint32_t cnt, period, gate_at, pos, dir, sounding, note, was_on; } arp_t;
static arp_t arp[NPART];

/* ISR -> main loop: the notes the arps play (REC records them, not the keys that feed them), each with the key's
 * velocity and where its track was when it played (step * 256 + how far into it): REC puts it exactly there, however
 * late the main loop takes it */
#define AQ 64u
typedef struct { uint8_t on, note, part, vel; uint32_t q8; } arpev_t;
static arpev_t arp_q[AQ];
static volatile uint32_t arp_qw, arp_qr;
static uint32_t seq_q8_now(uint32_t t);         /* (obv_seq.h) where track t is in this block, 0xFFFFFFFF: not running */
static void arp_post(uint32_t p, uint32_t on, uint32_t note, uint32_t vel)
{
    arpev_t *e;
    if (arp_qw - arp_qr >= AQ) return;
    e = &arp_q[arp_qw % AQ];
    e->on = (uint8_t)on; e->note = (uint8_t)note; e->part = (uint8_t)p; e->vel = (uint8_t)vel;
    e->q8 = seq_q8_now(p);
    RING_PUBLISH();
    arp_qw++;
}

static volatile uint32_t eng_t;                 /* frames the engine has made (the MIDI clock is measured in them) */

/* a quarter in frames. The internal tempo rounded to 48 frames (~1 ms): the beat (counted in blocks of CTL) and every
 * step length (q / 1, 2, 3, 4, 6, 8, 12) come out whole, so the arp, the tracks and the bar stay locked forever (else
 * at 121 BPM the tracks slid off the beat). The tempo is off by at most 0.1 % for it. */
static uint32_t tempo_quarter(void)             /* the tempo's quarter: the MIDI clock's, else ours */
{
    if (ctl_ext_quarter) return ctl_ext_quarter;
    return (60u * FS / (uint32_t)clampi((int32_t)ctl_tempo, 40, 240) + 24u) / 48u * 48u;
}
/* the transport's: one quarter latched on each beat (obv_seq.h, with the MIDI clock's phase correction in it), so a
 * tempo that changes inside a beat cannot put the steps already counted off it; 0 = stopped */
static uint32_t seq_q;
static uint32_t quarter_len(void) { return seq_q ? seq_q : tempo_quarter(); }

static void arp_stop_note(uint32_t p)
{
    arp_t *a = &arp[p];
    if (a->sounding) { voice_release(p, a->note, 1); a->sounding = 0; arp_post(p, 0, a->note, 0); }
}

static void arp_step(uint32_t p)
{
    const uint8_t *pv = pt[p].p->v;
    arp_t *a = &arp[p];
    uint8_t sorted[NHELD];
    uint32_t i, j, n = nheld[p], oct = clampi(pv[P_ARP_OCT], 1, 4), len, k, mode = pv[P_ARP_MODE], idx;
    for (i = 0; i < n; i++) sorted[i] = held[p][i].note;
    if (mode != A_PLAY)
        for (i = 1; i < n; i++) {               /* insertion sort: 16 at most */
            uint8_t t = sorted[i];
            for (j = i; j && sorted[j - 1u] > t; j--) sorted[j] = sorted[j - 1u];
            sorted[j] = t;
        }
    len = n * oct;
    if (mode == A_RND)
        k = xorshift(&rnd_state) % len;
    else if (mode == A_UPDN && len > 2u) {
        if (a->pos >= 2u * len - 2u) a->pos = 0;
        k = a->pos < len ? a->pos : 2u * len - 2u - a->pos;
        a->pos++;
    } else {
        if (a->pos >= len) a->pos = 0;
        k = mode == A_DOWN ? len - 1u - a->pos : a->pos;
        a->pos++;
    }
    idx = k % n;
    a->note = (uint32_t)clampi((int32_t)sorted[idx] + 12 * (int32_t)(k / n), 0, 127);
    for (i = 0; i < n; i++)                     /* the velocity of that key */
        if (held[p][i].note == sorted[idx]) break;
    voice_trigger(p, a->note, i < n ? held[p][i].vel : 100u);
    arp_post(p, 1, a->note, i < n ? held[p][i].vel : 100u);
    a->sounding = 1;
    ui_arp_step++;
}

static void arp_tick(uint32_t p)
{
    const uint8_t *pv = pt[p].p->v;
    arp_t *a = &arp[p];
    uint32_t mode = pv[P_ARP_MODE], div = DIV_PER_QUARTER[pv[P_ARP_DIV] % NDIV], q;
    if (mode == A_OFF) {
        if (a->was_on) { arp_stop_note(p); a->was_on = 0; }
        return;
    }
    if (!a->was_on) { voices_release_part(p); a->was_on = 1; a->pos = 0; a->cnt = 0xFFFFFFFFu; }
    if (!nheld[p]) { arp_stop_note(p); a->pos = 0; a->cnt = 0xFFFFFFFFu; return; }
    q = quarter_len();
    a->period = q / div;
    if (a->period < CTL) a->period = CTL;
    a->gate_at = (a->period * (pv[P_ARP_GATE] + 1u)) >> 7;
    {                                           /* the transport running: on its grid (the first key: at once if just
                                                 * after a line, else on the next one), as a DAW's arp */
        uint32_t ph;
        if (seq_starting()) {                   /* the transport starts in this block: the downbeat */
            if (a->sounding && a->cnt != 0xFFFFFFFFu && a->cnt < a->period / 4u) { a->cnt = 0; return; }   /* (its note
                                                 * just came, e.g. the one that started REC: it is the downbeat's) */
            a->cnt = 0; arp_stop_note(p); arp_step(p); return;
        }
        if (seq_phase(&ph)) {
            if (ph / a->period >= div) return;  /* (the last sliver of a beat: its line is the next beat's start) */
            ph %= a->period;
            if (ph < CTL || (a->cnt == 0xFFFFFFFFu && ph < a->period / 4u)) { a->cnt = ph; arp_stop_note(p); arp_step(p); return; }
            if (a->cnt == 0xFFFFFFFFu) return;  /* (waiting for the line) */
            a->cnt = ph;
            if (a->sounding && a->cnt >= a->gate_at && pv[P_ARP_GATE] < 127u) arp_stop_note(p);
            return;
        }
    }
    if (a->cnt == 0xFFFFFFFFu || a->cnt + CTL >= a->period) {
        a->cnt = a->cnt == 0xFFFFFFFFu ? 0 : a->cnt + CTL - a->period;
        arp_stop_note(p);
        arp_step(p);
    } else {
        a->cnt += CTL;
        if (a->sounding && a->cnt >= a->gate_at && pv[P_ARP_GATE] < 127u) arp_stop_note(p);
    }
}

/* ---- note events (ISR), per sound: its held keys, its arp, its HOLD; the pedal holds them all */
static uint32_t sus_was;                        /* bit p: sound p was held */
static inline uint32_t part_sus(uint32_t p) { return ctl_sustain || (ctl_hold >> p & 1u); }
static void ev_note_on(uint32_t p, uint32_t note, uint32_t vel)
{
    uint32_t i, arp_on = pt[p].p->v[P_ARP_MODE] != A_OFF, sus = part_sus(p);
    if (arp_on && sus) {                        /* latch: a new chord after all keys were up starts over */
        for (i = 0; i < nheld[p]; i++)
            if (held[p][i].phys) break;
        if (i == nheld[p]) { nheld[p] = 0; arp[p].pos = 0; arp[p].cnt = 0xFFFFFFFFu; }
    }
    held_remove(p, note);
    if (nheld[p] == NHELD) { for (i = 1; i < NHELD; i++) held[p][i - 1u] = held[p][i]; nheld[p]--; }
    held[p][nheld[p]].note = (uint8_t)note;
    held[p][nheld[p]].vel = (uint8_t)vel;
    held[p][nheld[p]].phys = 1;
    nheld[p]++;
    if (arp_on) {
        if (nheld[p] == 1u) { arp[p].pos = 0; arp[p].cnt = 0xFFFFFFFFu; }   /* the first key: a step right away */
        return;
    }
    voice_trigger(p, note, vel);
}

static void ev_note_off(uint32_t p, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < nheld[p]; i++)
        if (held[p][i].note == note) held[p][i].phys = 0;
    if (part_sus(p)) return;                    /* the pedal / its HOLD keeps it */
    held_remove(p, note);
    if (pt[p].p->v[P_ARP_MODE] != A_OFF) return;
    voice_release(p, note, 0);
}

static void ev_sustain_up(uint32_t p)           /* the pedal / its HOLD let go: what no key holds is released */
{
    uint32_t i, j;
    {
        uint8_t gone[NHELD], ng = 0;
        for (i = j = 0; i < nheld[p]; i++)
            if (held[p][i].phys) held[p][j++] = held[p][i];
            else gone[ng++] = held[p][i].note;
        nheld[p] = j;
        if (pt[p].p->v[P_ARP_MODE] != A_OFF) return;
        for (i = 0; i < ng; i++) voice_release(p, gone[i], 0);
    }
}

static void parts_off(uint32_t p)               /* a panic: its keys, its arp, its notes */
{
    nheld[p] = 0;
    arp_stop_note(p);
    arp[p].was_on = 0;
    voices_release_part(p);
}

static void engine_events(void)
{
    uint32_t sus = 0, p;
    for (p = 0; p < NPART; p++) sus |= part_sus(p) << p;
    if (ctl_panic) { ctl_panic = 0; for (p = 0; p < NPART; p++) parts_off(p); voices_release_all(); }
    for (p = 0; p < NPART; p++)                 /* each sound on its own: A's HOLD off never touches B */
        if ((sus_was & ~sus) >> p & 1u) ev_sustain_up(p);
    sus_was = sus;
    while (nq_r != nq_w) {
        nev_t e;
        RING_TAKE();
        e = nq[nq_r % NQ];
        p = e.part % NPART;
        nq_r++;
        if (e.type) ev_note_on(p, e.note, e.vel);
        else ev_note_off(p, e.note);
    }
}

/* ---- envelopes: analog RC curves per block (CTL frames), level Q24 */
static inline void env_tick(env_t *e, uint32_t a, uint32_t d, int32_t sus, uint32_t r, int32_t gate, int32_t vint)
{
    int32_t k, target;
    if (gate && e->stage >= E_REL) e->stage = E_ATT;
    if (!gate && e->stage && e->stage < E_REL) e->stage = E_REL;
    switch (e->stage) {
    case E_ATT:
        k = (int32_t)ENV_K_ATT[a];
        k += (int32_t)(((int64_t)k * vint) >> 7);
        target = ENV_ONE + (ENV_ONE * 3 >> 3);  /* aims at 1.3, stops at 1.0 */
        e->level += (int32_t)(((int64_t)(target - e->level) * k) >> 24);
        if (e->level >= ENV_ONE) { e->level = ENV_ONE; e->stage = E_DEC; }
        break;
    case E_DEC:
        k = (int32_t)ENV_K_DEC[d];
        k += (int32_t)(((int64_t)k * vint) >> 7);
        e->level += (int32_t)(((int64_t)(sus - e->level) * k) >> 24) - 16;
        if (e->level <= sus + 64) { e->level = sus; e->stage = E_SUS; }
        break;
    case E_SUS:
        e->level = sus;                         /* the knob moves it */
        break;
    case E_REL:
        k = (int32_t)ENV_K_DEC[r];
        k += (int32_t)(((int64_t)k * vint) >> 7);
        e->level += (int32_t)(((int64_t)(0 - e->level) * k) >> 24) - 32;
        if (e->level < LEVEL_FLOOR) { e->level = 0; e->stage = E_IDLE; }
        break;
    default:
        e->level = 0;
    }
}

/* ---- the LFO (global; per voice a phase offset in SPREAD and a delay / fade) */
static int32_t lfo_shape(const part_t *g, uint32_t ph, uint32_t shape)
{
    int32_t p;
    switch (shape) {
    case L_TRI:
        p = (int32_t)((ph + 0x40000000u) >> 15);
        return p < 65536 ? p - 32768 : 98303 - p;
    case L_SAW: return 32767 - (int32_t)(ph >> 16);
    case L_RAMP: return (int32_t)(ph >> 16) - 32768;
    case L_SQR: return ph < 0x80000000u ? 32767 : -32767;
    case L_SH: return (int32_t)(g->lfo_rnd_b >> 16) - 32768;
    default: {                                  /* smooth random: a line from one random value to the next */
        int32_t a = (int32_t)(g->lfo_rnd_a >> 16) - 32768, b = (int32_t)(g->lfo_rnd_b >> 16) - 32768;
        return a + (int32_t)(((int64_t)(b - a) * (ph >> 8)) >> 24);
    }
    }
}

static void lfo_tick(part_t *g)
{
    uint32_t inc = LFO_INC[g->p->v[P_LFO_RATE]], old = g->lfo_ph;
    g->lfo_ph += inc;
    if (g->lfo_ph < old) { g->lfo_rnd_a = g->lfo_rnd_b; g->lfo_rnd_b = xorshift(&rnd_state); }
    g->lfo_val = lfo_shape(g, g->lfo_ph, g->p->v[P_LFO_SHAPE]);
}

/* ---- one control block for a voice: pitch, cutoff, envelopes, amp */
static int32_t vol_q12;                         /* the output stage: CC 7 (each sound's VOLUME is in its voices) */

static void block_globals(part_t *g)            /* a sound's derived numbers, once per block */
{
    const uint8_t *pv = g->p->v;
    int32_t d;
    g->fenv_amt = (int32_t)pv[P_FENV_AMT] - 64;
    g->keytrk = pv[P_KEYTRK];
    g->velflt = pv[P_VEL_FLT];
    d = pv[P_LFO_PITCH]; g->lfo_pd = (d * d) >> 7;
    d = pv[P_LFO_FLT]; g->lfo_fd = (d * d) >> 7;
    d = pv[P_LFO_PWM]; g->lfo_pwd = (d * d) >> 7;
    g->lfo_ad = pv[P_LFO_AMP];
    g->wheel_q = pv[P_MOD_DEPTH];               /* the knob and the mod wheel (CC 1) are the same value */
    d = ((ctl_bend * pv[P_BEND] * 256) >> 13) * 256;   /* (MIDI bends come every few ms, often 7-bit; the SMK's wheel
                                                 * has ~100 positions a side: unslewed each one is a step) */
    g->bend_sm += (d - g->bend_sm) >> 4;        /* tau = 16 blocks = 5.8 ms */
    if (g->bend_sm - d < 16 && d - g->bend_sm < 16) g->bend_sm = d;
    g->bend8 = (g->bend_sm + 128) >> 8;
    g->env_o2 = (int32_t)pv[P_ENV_O2] - 64;
    g->det_fine8 = ((int32_t)pv[P_O2_FINE] - 64) * 2;
    d = pv[P_O1_LVL]; g->lvl1 = (d * d) >> 7;
    d = pv[P_O2_LVL]; g->lvl2 = (d * d) >> 7;
    d = pv[P_NOISE]; g->lvln = (d * d) >> 7;
    d = pv[P_DRIVE]; g->drive_q12 = 4096 + (d * d * 15 * 4096 / 16129);   /* 1 .. 16 into the filter's input stage */
    g->cut_sm += ((pv[P_CUTOFF] << 8) - g->cut_sm) >> 6;   /* tau = 64 blocks = 23 ms */
    g->reso_sm += ((pv[P_RESO] << 8) - g->reso_sm) >> 6;
    g->reso_k = 8192 - g->reso_sm * 8400 / (127 * 256);
    g->lad_k = (8192 - g->reso_k) >> 1;         /* the ladder's feedback, Q10: 0 .. 4.1 */
    g->vint = pv[P_VINTAGE];
    g->sus_f = pv[P_FS] * (ENV_ONE / 127);
    g->sus_a = pv[P_AS] * (ENV_ONE / 127);
    d = pv[P_VOLUME];
    g->gain_q12 = (d * d) >> 2;                 /* (x CC 7 at the output: as VOLUME x CC 7 squared was) */
    g->pw1_base = ((uint32_t)pv[P_O1_PW] << 25) + (1u << 24);
    g->pw2_base = ((uint32_t)pv[P_O2_PW] << 25) + (1u << 24);
    g->w1 = pv[P_O1_WAVE];
    g->w2 = pv[P_O2_WAVE];
    g->ftype = pv[P_FTYPE];
    g->morph_q = pv[P_FMORPH];                  /* SEM: 0 LP, 64 notch, 127 HP */
    g->sync_on = pv[P_SYNC];
    d = pv[P_XMOD]; g->xmod_q = (uint32_t)((d * d) >> 7);
    g->glide_k = GLIDE_K[pv[P_GLIDE]];
    /* (ITALO) */
    g->mode = pv[P_MODE];
    g->cw1 = g->w1 == W_CH1 ? 1u : g->w1 == W_CH2 ? 2u : 0u;
    g->cw2 = g->w2 == W_CH1 ? 1u : g->w2 == W_CH2 ? 2u : 0u;
    if (g->cw1) g->w1 = OSC_PLS;                /* (CHO I / II are pulses to the oscillator) */
    if (g->cw2) g->w2 = OSC_PLS;
    g->cw_ph1 += LFO_INC[48];                   /* ~0.55 Hz */
    g->cw_ph2 += LFO_INC[84];                   /* ~3.4 Hz */
    g->tv_ph += LFO_INC[pv[P_TVIB_RATE]];
    g->tv_val = lfo_shape(g, g->tv_ph, L_TRI);
    d = pv[P_TVIB_DEPTH]; g->tv_d = (d * d) >> 7;
}

/* ---- (ITALO) a DRUM hit's block: its decays, its pitch, its filter, its level */
static void drum_block(voice_t *v, uint32_t card)
{
    const part_t *g = &pt[v->part];
    const uint8_t *pv = g->p->v;
    const dkit_t *k = &DKIT[v->dr.kit % NKIT][v->dr.inst % NDK];
    uint32_t sc = DK_SCALE[(pv[P_AD] >> 3) & 15u];
    int32_t tune8 = ((int32_t)pv[P_O2_FINE] - 64) * 48, cut8, velg, gn, ct, cn, top;
    ct = dk_coef((k->t_ms * sc) >> 8);
    cn = dk_coef((k->n_ms * sc) >> 8);
    if (k->kind == DKK_CLAP) {                  /* the hands: three quick bursts, then the room's tail */
        uint32_t b = v->lfo_blk;
        if (b == 28u || b == 55u) v->dr.ne = ENV_ONE;
        if (b < 80u) cn = dk_coef(7);
    }
    if (v->dr.choke) { ct = cn = dk_coef(5); }
    v->dr.te = (int32_t)(((int64_t)v->dr.te * ct) >> 16);
    v->dr.ne = (int32_t)(((int64_t)v->dr.ne * cn) >> 16);
    v->dr.pe = (int32_t)(((int64_t)v->dr.pe * dk_coef(k->p_ms)) >> 16);
    v->lfo_blk++;
    v->inc1 = k->p8 ? pitch_inc(k->p8 + tune8 + (int32_t)(((int64_t)v->dr.pe * k->pdep) >> 16)) : 0;
    v->inc2 = k->p8b ? pitch_inc(k->p8b + tune8 + (int32_t)(((int64_t)v->dr.pe * k->pdep) >> 16)) : 0;
    cut8 = k->ncut * 256 + ((int32_t)pv[P_CUTOFF] - 100) * 128;
    svf_coef(&v->c1, cut8, k->kind == DKK_CLAP ? 2600 : k->nmode == DKN_HP ? 5793 : 3600);
    velg = (int32_t)v->vel * (int32_t)v->vel * 2;
    gn = (int32_t)(((int64_t)velg * g->gain_q12) >> 12);
    v->amp0 = v->amp1;
    v->amp1 = (int32_t)(((int64_t)(v->dr.te >> 9) * gn) >> 15);
    v->pw1 = v->pw2;
    v->pw2 = (uint32_t)(int32_t)(((int64_t)(v->dr.ne >> 9) * gn) >> 15);
    top = v->dr.te > v->dr.ne ? v->dr.te : v->dr.ne;
    if (top < LEVEL_FLOOR && v->amp0 < 8 && (int32_t)v->pw1 < 8) {   /* the hit is over: the card is free */
        v->ae.stage = E_IDLE; v->ae.level = 0; v->amp0 = v->amp1 = 0; v->pw1 = v->pw2 = 0;
    } else
        v->ae.level = top;
    ui_vlevel[card] = top >> 9;
    ui_vnote[card] = v->note;
}

static void drum_render(voice_t *v, int32_t *out)
{
    const part_t *g = &pt[v->part];
    const uint8_t *pv = g->p->v;
    const dkit_t *k = &DKIT[v->dr.kit % NKIT][v->dr.inst % NDK];
    uint32_t i, j, minc[6] = {0, 0, 0, 0, 0, 0}, inc1 = v->inc1, inc2 = v->inc2;
    int32_t a0 = v->amp0, da = v->amp1 - v->amp0, n0 = (int32_t)v->pw1, dn = (int32_t)v->pw2 - (int32_t)v->pw1;
    const kitx_t *kx = &KITX[v->dr.kit % NKIT];
    int32_t gl = (v->gl * kx->lev) >> 6, gr = (v->gr * kx->lev) >> 6, drv = (g->drive_q12 * (int32_t)kx->drv) >> 8, tl = k->tlev, yh = 0;
    uint32_t hm = kx->hold - 1u;                /* (a power of two: 1, 2, 4 within the block's 16) */
    int32_t nl = k->snap ? (k->nlev * (32 + (int32_t)pv[P_NOISE])) / 159 : k->nlev;
    if (k->kind == DKK_METAL) {
        int32_t tune8 = ((int32_t)pv[P_O2_FINE] - 64) * 48;
        for (j = 0; j < 6u; j++) minc[j] = pitch_inc(DK_METAL8[j] + tune8 + kx->metal8);
    }
    for (i = 0; i < CTL; i++) {
        int32_t ta = a0 + ((da * (int32_t)i) >> 4), na = n0 + ((dn * (int32_t)i) >> 4), y = 0, t, nz, lp, bp, hp;
        switch (k->kind) {
        case DKK_TONE:
            v->o1.ph += inc1;
            t = dk_sin(v->o1.ph) * 2;
            if (inc2) { v->o2.ph += inc2; t = (t * 5 + dk_sin(v->o2.ph) * 2 * 3) >> 3; }
            y = (int32_t)(((int64_t)((t * tl) >> 7) * ta) >> 16);
            if (nl) {
                nz = ((int32_t)(xorshift(&v->noise) >> 16) - 32768) * 2;
                if (k->nmode != DKN_RAW) { svf_step(&v->c1, &v->f1, nz, &lp, &bp, &hp); nz = k->nmode == DKN_HP ? hp : bp * 2; }
                y += (int32_t)(((int64_t)((nz * nl) >> 7) * na) >> 16);
            }
            break;
        case DKK_METAL:                         /* six squares, the high-pass leaves their edges: the hats */
            for (t = 0, j = 0; j < 6u; j++) { v->dr.mph[j] += minc[j]; t += (v->dr.mph[j] >> 31) ? 10922 : -10922; }
            svf_step(&v->c1, &v->f1, t, &lp, &bp, &hp);
            y = (int32_t)(((int64_t)((hp * 2 * tl) >> 7) * ta) >> 16);
            break;
        case DKK_BELL:                          /* two squares through a band-pass */
            v->o1.ph += inc1; v->o2.ph += inc2;
            t = ((v->o1.ph >> 31) ? 16384 : -16384) + ((v->o2.ph >> 31) ? 16384 : -16384);
            svf_step(&v->c1, &v->f1, t, &lp, &bp, &hp);
            y = (int32_t)(((int64_t)((bp * 3 * tl) >> 7) * ta) >> 16);
            break;
        default:                                /* the clap: noise through a band-pass */
            nz = ((int32_t)(xorshift(&v->noise) >> 16) - 32768) * 2;
            svf_step(&v->c1, &v->f1, nz, &lp, &bp, &hp);
            y = (int32_t)(((int64_t)((bp * 3 * nl) >> 7) * na) >> 16);
            break;
        }
        y = sat_in(((y >> 3) * drv) >> 9);
        if (kx->drop) { if (!(i & hm)) yh = (y >> (kx->drop + 3)) * (1 << (kx->drop + 3)); y = yh; }   /* (CASSETTA, TASCABILE: an old sampler's rate and bits) */
        out[2u * i] += (y * gl) >> 12;
        out[2u * i + 1u] += (y * gr) >> 12;
    }
}

static inline uint32_t pw_mod(uint32_t base, int32_t mod)
{
    int64_t p = (int64_t)base + (int64_t)mod * 256;
    if (p < (1 << 26)) p = 1 << 26;
    if (p > (int64_t)0xFFFFFFFFu - (1 << 26)) p = (int64_t)0xFFFFFFFFu - (1 << 26);
    return (uint32_t)p;
}

static void voice_block(voice_t *v, uint32_t card)
{
    const part_t *g = &pt[v->part];
    const uint8_t *pv = g->p->v;
    int32_t lfo, p8, p1, p2, cut, fenv, tmp, velg, trem, vint = g->vint, vt = (vint * VINT_ENV[card % NCARD]) >> 7, lfo_to, a;
    uint32_t ph, glide_k = g->glide_k, paraon = 0;
    if (v->drum == 1u) { drum_block(v, card); return; }   /* (ITALO) a hit: its own block */
    if (v->drum == 2u && g->mode != M_PARA) { v->drum = 0; v->gate = 0; para_clear(v->part); }   /* (ITALO) a PARA card whose sound changed: no
                                                 * key holds it any more (its keys were the pairs') */
    /* glide */
    if (v->pitch16 != v->target16) {
        if (!glide_k) v->pitch16 = v->target16;
        else {
            int32_t diff = v->target16 - v->pitch16;
            v->pitch16 += (int32_t)(((int64_t)diff * glide_k) >> 16);
            if (diff > -64 && diff < 64) v->pitch16 = v->target16;
        }
    }
    /* (ITALO) REPEAT: held, the envelopes start again at its rate */
    if (pv[P_REPEAT] && v->gate && v->drum != 2u) {
        uint32_t old = v->rep_ph;
        v->rep_ph += LFO_INC[REP_IDX(pv[P_REPEAT])];
        if (v->rep_ph < old) { v->ae.stage = E_ATT; v->fe.stage = E_ATT; }
    }
    /* envelopes */
    if (v->drum == 2u) {                        /* (ITALO) each key its keying envelope (ATTACK, RELEASE); the card's amp
                                                 * just opens while any sounds; the filter envelope follows the keys' one gate */
        para_t *s = para[v->part];
        uint32_t i, any = 0;
        for (i = 0; i < NPARA; i++) {
            s[i].lv0 = s[i].lv1;
            env_tick(&s[i].e, pv[P_AA], 0, ENV_ONE, pv[P_AR], s[i].on, 0);
            s[i].lv1 = s[i].e.level >> 9;
            if (s[i].on) paraon = 1;
            if (s[i].e.stage || s[i].lv0) any = 1;
        }
        v->gate = (uint8_t)any;
        env_tick(&v->fe, pv[P_FA], pv[P_FD], g->sus_f, pv[P_FR], (int32_t)paraon, vt);
        env_tick(&v->ae, 0, 0, ENV_ONE, 0, v->gate, 0);
    } else {
        env_tick(&v->fe, pv[P_FA], pv[P_FD], g->sus_f, pv[P_FR], v->gate, vt);
        env_tick(&v->ae, pv[P_AA], pv[P_AD], g->sus_a, pv[P_AR], v->gate, vt);
    }
    fenv = v->fe.level >> 9;                    /* Q15 */
    /* the LFO as this voice sees it */
    ph = g->lfo_ph;
    if (pv[P_LFO_PHASE] == LP_SPREAD) ph += card << 29;
    lfo = pv[P_LFO_PHASE] == LP_SPREAD ? lfo_shape(g, ph, pv[P_LFO_SHAPE]) : g->lfo_val;
    if (v->lfo_fade < 32767) {
        uint32_t dl = LFO_DELAY_BLK[pv[P_LFO_DELAY]];
        if (v->lfo_blk >= dl) { v->lfo_fade += 32767 / (int32_t)(dl / 2u + 1u) + 1; if (v->lfo_fade > 32767) v->lfo_fade = 32767; }
        v->lfo_blk++;
    }
    lfo = (lfo * v->lfo_fade) >> 15;
    /* vintage: a slow random walk on the pitch */
    v->drift += (int32_t)(xorshift(&v->noise) & 31u) - 16;
    v->drift -= v->drift >> 11;
    /* pitch, Q8 semitones */
    p8 = (v->pitch16 >> 8) + g->bend8 + ctl_tune8 + v->det8 + ((VINT_TUNE8[card % NCARD] * vint) >> 7) + ((v->drift * vint) >> 10);
    p8 += (lfo * g->wheel_q * 4) >> 15;         /* the wheel's vibrato */
    if (v->bnd8) { p8 += v->bnd8; v->bnd8 = v->bnd8 * 247 / 248; }   /* (ITALO) BENDER: up into the note, ~90 ms */
#if BOARD_SMK37
    p8 += (lfo * ctl_vib) >> 15;                /* the SMK-37's mod wheel: pitch only, gentle */
#endif
    lfo_to = (lfo * g->lfo_pd * 24) >> 15;
    p1 = p8 + (pv[P_LFO_PITCH_TO] != TO_O2 ? lfo_to : 0);
    p2 = p8 + (pv[P_LFO_PITCH_TO] != TO_O1 ? lfo_to : 0) + ((int32_t)pv[P_O2_SEMI] - 24) * 256 + g->det_fine8
       + ((fenv * g->env_o2 * 97) >> 15);
    v->inc1 = pitch_inc(p1);
    v->inc2 = pitch_inc(p2);
    tmp = (lfo * g->lfo_pwd);
    v->pw1 = pw_mod(g->pw1_base, pv[P_LFO_PWM_TO] != TO_O2 ? tmp : 0);
    v->pw2 = pw_mod(g->pw2_base, pv[P_LFO_PWM_TO] != TO_O1 ? tmp : 0);
    if (g->cw1) v->pw1 = pw_mod(v->pw1, lfo_shape(g, (g->cw1 == 1u ? g->cw_ph1 : g->cw_ph2) + (card << 29), L_TRI) * (g->cw1 == 1u ? 110 : 70));
    if (g->cw2) v->pw2 = pw_mod(v->pw2, lfo_shape(g, (g->cw2 == 1u ? g->cw_ph1 : g->cw_ph2) + (card << 29) + 0x60000000u, L_TRI) * (g->cw2 == 1u ? 110 : 70));
    if (v->drum == 2u) {                        /* (ITALO) each key's pair: the card's pitch offsets on its note */
        para_t *s = para[v->part];
        int32_t o1 = p1 - (v->pitch16 >> 8), o2 = p2 - (v->pitch16 >> 8);
        uint32_t i;
        for (i = 0; i < NPARA; i++)
            if (s[i].on || s[i].lv1 || s[i].lv0) { int32_t n8 = NOTE16(s[i].note) >> 8; s[i].inc1 = pitch_inc(n8 + o1); s[i].inc2 = pitch_inc(n8 + o2); }
    }
    /* cutoff, Q8 semitones */
    cut = g->cut_sm + 8 * 256 + ((fenv * g->fenv_amt * 390) >> 15)
        + ((int32_t)v->note - 60) * g->keytrk * 2 + (((int32_t)v->vel - 64) * g->velflt >> 1)
        + ((lfo * g->lfo_fd * 97) >> 15) + ((lfo * g->wheel_q * 48) >> 15) + ((VINT_CUT8[card % NCARD] * vint) >> 7)
        + ((v->drift * vint) >> 7)              /* the vintage walk on the cutoff too: ~1/4 semitone at the default */
        + ((g->tv_val * g->tv_d * 24) >> 15);   /* (ITALO) the filter's own vibrato: up to +-12 semitones */
    /* (NOTTURNO) the coefficients of this block's end; the samples glide to them from the last block's (voice_render):
     * a cutoff stepping every 16 samples left a grain on fast resonant sweeps (-33 dB), gliding -72 dB */
    if (g->ftype == F_LP24) {
        lad_coef_t n;
        lad_coef(&n, cut, g->lad_k);
        v->lc0 = v->ft_was == F_LP24 ? v->lc : n;
        v->lc = n;
    } else {
        svf_coef_t n;
        svf_coef(&n, cut, g->reso_k);
        v->c10 = v->ft_was != F_LP24 && v->ft_was != 0xFFu ? v->c1 : n;
        v->c1 = n;
    }
    if (g->ftype == F_TRAVEL) {                 /* (ITALO) the high-pass slider: 8 Hz .. 8 kHz, never above the low-pass (as
                                                 * the original's two sliders, which cannot cross and leave silence) */
        int32_t hp8 = (g->morph_q * 30962) >> 7;
        svf_coef_t n;
        if (hp8 > cut) hp8 = cut;
        svf_coef(&n, hp8, 5793);                /* k = sqrt 2: a plain 12 dB, the resonance stays on the low-pass */
        v->c20 = v->ft_was == F_TRAVEL ? v->c2 : n;
        v->c2 = n;
    }
    v->ft_was = (uint8_t)g->ftype;
    /* amp */
    velg = 32767 - ((((127 - (int32_t)v->vel) * (int32_t)pv[P_VEL_AMP]) >> 7) * 258);
    trem = 32767 - (((32767 - lfo) * g->lfo_ad) >> 8);
    v->amp0 = v->amp1;
    a = (int32_t)(((int64_t)(v->ae.level >> 9) * velg >> 15) * trem >> 15);
    v->amp1 = (a * g->gain_q12) >> 12;          /* the sound's VOLUME */
    ui_vlevel[card] = a;
    ui_vnote[card] = v->note;
}

/* the filter of one sample (the input stage's output in, the filter's out) */
#if CTL != 16
#error "fglide_* step by >> 4: one block = 16 samples"
#endif
typedef struct { lad_coef_t lc, dl; svf_coef_t c1, d1, c2, d2; } fglide_t;   /* (NOTTURNO) a block's coefficients as they glide */
static inline __attribute__((always_inline)) void fglide_start(fglide_t *f, const voice_t *v, uint32_t ft)
{
    if (ft == F_LP24) {
        f->lc = v->lc0; f->lc.k = v->lc.k; f->lc.gin = v->lc.gin;
        f->dl.G = (v->lc.G - f->lc.G) >> 4; f->dl.G2 = (v->lc.G2 - f->lc.G2) >> 4; f->dl.G3 = (v->lc.G3 - f->lc.G3) >> 4;
        f->dl.G4 = (v->lc.G4 - f->lc.G4) >> 4; f->dl.inv = (v->lc.inv - f->lc.inv) >> 4;
        return;
    }
    f->c1 = v->c10; f->c1.k = v->c1.k;
    f->d1.a1 = (v->c1.a1 - f->c1.a1) >> 4; f->d1.a2 = (v->c1.a2 - f->c1.a2) >> 4; f->d1.a3 = (v->c1.a3 - f->c1.a3) >> 4;
    if (ft == F_TRAVEL) {
        f->c2 = v->c20; f->c2.k = v->c2.k;
        f->d2.a1 = (v->c2.a1 - f->c2.a1) >> 4; f->d2.a2 = (v->c2.a2 - f->c2.a2) >> 4; f->d2.a3 = (v->c2.a3 - f->c2.a3) >> 4;
    }
}
static inline __attribute__((always_inline)) void fglide_step(fglide_t *f, uint32_t ft)
{
    if (ft == F_LP24) {
        f->lc.G += f->dl.G; f->lc.G2 += f->dl.G2; f->lc.G3 += f->dl.G3; f->lc.G4 += f->dl.G4; f->lc.inv += f->dl.inv;
        return;
    }
    f->c1.a1 += f->d1.a1; f->c1.a2 += f->d1.a2; f->c1.a3 += f->d1.a3;
    if (ft == F_TRAVEL) { f->c2.a1 += f->d2.a1; f->c2.a2 += f->d2.a2; f->c2.a3 += f->d2.a3; }
}

/* (NOTTURNO) from the mix to the bus, sixteen samples through one filter type: ft is a constant in each copy, so nothing
 * is decided a sample, and the states stay in registers (the voice and the bus could be the same memory to the compiler) */
static inline __attribute__((always_inline)) void voice_out_in(voice_t *v, int32_t *restrict out, const int32_t *restrict mx, uint32_t ft)
{
    const part_t *g = &pt[v->part];
    int32_t amp0 = v->amp0, da = v->amp1 - v->amp0, gl = v->gl, gr = v->gr, drv = g->drive_q12, morph_q = g->morph_q;
    lad_state_t ls = {{0}};
    svf_state_t s1 = {0, 0}, s2 = {0, 0};
    fglide_t fg;
    uint32_t i;
    fglide_start(&fg, v, ft);
    if (ft == F_LP24) ls = v->lad; else s1 = v->f1;
    if (ft == F_TRAVEL) s2 = v->f2;
    for (i = 0; i < CTL; i++) {
        int32_t y, amp, lp, bp, hp, mix = sat_in((((mx[i] >> 7) >> 3) * drv) >> 9);   /* the input stage: DRIVE's gain, then a tanh (never a hard clip) */
        if (ft == F_LP24) y = lad_step(&fg.lc, &ls, mix);
        else {
            svf_step(&fg.c1, &s1, mix, &lp, &bp, &hp);
            y = ft == F_HP12 ? hp : ft == F_BP12 ? bp : ft == F_NOTCH ? hp + lp
              : ft == F_SEM ? lp + (((hp - lp) * morph_q) >> 7)   /* the SEM's LP .. notch .. HP pot */
              : ft == F_TRAVEL ? svf_hp(&fg.c2, &s2, lp) : lp;   /* (ITALO) TRAVEL: low-pass, then high-pass */
        }
        y = sat_knee(y);
        fglide_step(&fg, ft);
        amp = amp0 + ((da * (int32_t)i) >> 4);
        y = (y * amp) >> 16;
        out[2u * i] += (y * gl) >> 12;
        out[2u * i + 1u] += (y * gr) >> 12;
    }
    if (ft == F_LP24) v->lad = ls; else v->f1 = s1;
    if (ft == F_TRAVEL) v->f2 = s2;
}
static void __attribute__((noinline)) voice_out_lp24(voice_t *v, int32_t *out, const int32_t *mx) { voice_out_in(v, out, mx, F_LP24); }
static void __attribute__((noinline)) voice_out_lp12(voice_t *v, int32_t *out, const int32_t *mx) { voice_out_in(v, out, mx, F_LP12); }
static void __attribute__((noinline)) voice_out_trv(voice_t *v, int32_t *out, const int32_t *mx) { voice_out_in(v, out, mx, F_TRAVEL); }
static void __attribute__((noinline)) voice_out_any(voice_t *v, int32_t *out, const int32_t *mx, uint32_t ft) { voice_out_in(v, out, mx, ft); }
static void voice_out(voice_t *v, int32_t *out, const int32_t *mx, uint32_t ft)
{
    if (ft == F_LP24) voice_out_lp24(v, out, mx);
    else if (ft == F_LP12) voice_out_lp12(v, out, mx);
    else if (ft == F_TRAVEL) voice_out_trv(v, out, mx);
    else voice_out_any(v, out, mx, ft);
}

/* (ITALO) a PARA card: every key's pair at its keying's level, one sum, then the card's one input stage, filter, amp */
static void para_render(voice_t *v, int32_t *out)
{
    const part_t *g = &pt[v->part];
    para_t *ps = para[v->part];
    uint32_t i, k;
    int32_t l1 = g->lvl1, l2 = g->lvl2, ln = g->lvln, mx[CTL], b1[CTL + BL_N], b2[CTL + BL_N];
    for (i = 0; i < CTL; i++) mx[i] = 0;
    for (k = 0; k < NPARA; k++) {
        para_t *q = &ps[k];
        int32_t lv0 = q->lv0, dl = q->lv1 - q->lv0;
        if (!q->lv0 && !q->lv1) continue;       /* (only the sounding pairs) */
        if (l1) osc_run(&q->o1, b1, q->inc1, v->pw1, g->w1);
        if (l2) osc_run(&q->o2, b2, q->inc2, v->pw2, g->w2);
        for (i = 0; i < CTL; i++)               /* (each at half: a chord stays in range) */
            mx[i] += (int32_t)(((int64_t)((l1 ? b1[i] * l1 : 0) + (l2 ? b2[i] * l2 : 0)) * (lv0 + ((dl * (int32_t)i) >> 4))) >> 16);
    }
    if (ln) for (i = 0; i < CTL; i++) mx[i] += ((int32_t)(xorshift(&v->noise) >> 16) - 32768) * ln;
    voice_out(v, out, mx, g->ftype);
}

/* ---- the samples of one voice: oscillators -> mix -> input stage (drive) -> filter -> amp -> pan */
static inline uint32_t xmod_inc(uint32_t inc1, int32_t src, uint32_t xq)   /* OSC2 -> OSC1 linear FM, the step never below inc/16 */
{
    int32_t m = (int32_t)(inc1 >> 8 > 0x200000u ? 0x200000u : inc1 >> 8) * (((src >> 8) * (int32_t)xq) >> 6);
    m += (int32_t)inc1;
    return m < (int32_t)(inc1 >> 4) ? inc1 >> 4 : (uint32_t)m;
}
static void voice_render(voice_t *v, int32_t *out)
{
    const part_t *g = &pt[v->part];
    uint32_t i, inc1 = v->inc1, inc2 = v->inc2, pw1 = v->pw1, pw2 = v->pw2, xq = g->xmod_q, sy = g->sync_on, ww1 = g->w1, ww2 = g->w2;
    int32_t l1 = g->lvl1, l2 = g->lvl2, ln = g->lvln, mx[CTL], b1[CTL + BL_N], b2[CTL + BL_N];
    if (v->drum == 1u) { drum_render(v, out); return; }   /* (ITALO) a hit, a PARA card: their own loops */
    if (v->drum == 2u) { para_render(v, out); return; }
    if (xq && sy) {                             /* each needs the other's last sample: one at a time */
        int32_t hw1 = (ww1 & OSC_SAW ? -65536 : 0) + (ww1 & OSC_PLS ? -65536 : 0), hw2 = (ww2 & OSC_SAW ? -65536 : 0) + (ww2 & OSC_PLS ? -65536 : 0);
        for (i = 0; i < CTL; i++) {
            uint32_t ie = xmod_inc(inc1, v->o2.prev, xq), d1 = ie >> 15;
            int32_t rt = -1;
            b1[i] = osc_step(&v->o1, ie, d1, pw1, ww1, hw1, -1);
            if (v->o1.ph < ie && d1) rt = (int32_t)(v->o1.ph / d1);
            b2[i] = osc_step(&v->o2, inc2, inc2 >> 15, pw2, ww2, hw2, rt);
        }
    } else if (xq) {
        int32_t nv[CTL];
        uint32_t fm[CTL];
        osc_run_any(&v->o2, b2, inc2, pw2, ww2, 0, 0, 0, nv);
        for (i = 0; i < CTL; i++) fm[i] = xmod_inc(inc1, nv[i], xq);
        osc_run_any(&v->o1, b1, inc1, pw1, ww1, fm, 0, 0, 0);
    } else if (sy) {
        int32_t rt[CTL];
        osc_run_any(&v->o1, b1, inc1, pw1, ww1, 0, 0, rt, 0);
        osc_run_any(&v->o2, b2, inc2, pw2, ww2, 0, rt, 0, 0);
    } else {
        osc_run(&v->o1, b1, inc1, pw1, ww1);
        osc_run(&v->o2, b2, inc2, pw2, ww2);
    }
    for (i = 0; i < CTL; i++) mx[i] = b1[i] * l1 + b2[i] * l2;
    if (ln) for (i = 0; i < CTL; i++) mx[i] += ((int32_t)(xorshift(&v->noise) >> 16) - 32768) * ln;
    voice_out(v, out, mx, g->ftype);
}

static int32_t bus[NPART][2u * HALF_FRAMES], snd_c[HALF_FRAMES], snd_d[HALF_FRAMES], snd_r[HALF_FRAMES], snd_v[HALF_FRAMES];
/* ---- (3.8) core 1's half. One job a half: the reverb in chunks while there is nothing else to do, and in every
 * block the voices core 0 hands it (vj_v), into its own block of buses (c1bus: core 0 adds it in when both are
 * done, so the sum is the same numbers as on one core). Core 0 says "block b's voices" with vj_req = b + 1, core 1
 * answers vj_done = b + 1. */
static int32_t c1bus[NPART][2u * CTL];
static uint8_t vj_v[NV];
static volatile uint32_t vj_n;
static uint32_t vj_rev, vj_out;                 /* the block's voices for core 1; the job has a reverb half to make; it is out */
static volatile uint32_t vj_req, vj_done, vj_idle;   /* (vj_idle: ticks core 1 had nothing to do in its half) */
static uint32_t vj_wait;                        /* ticks core 0 waited for it */
static int32_t vj_bias;                         /* voices more (less) for core 1 than the rule's: follows who waited */
static void c1_voices(void)
{
    uint32_t k, i, p;
    for (p = 0; p < NPART; p++)
        for (i = 0; i < 2u * CTL; i++) c1bus[p][i] = 0;
    for (k = 0; k < vj_n; k++) {
        voice_t *v = &vc[vj_v[k]];
        voice_block(v, vj_v[k]);
        voice_render(v, c1bus[v->part % NPART]);
    }
}
static void c1_half_job(uint32_t n)             /* (core 1) */
{
    uint32_t b = 0, nb = n / CTL, ri = vj_rev ? 0 : n, t0 = C1_TICKS(), idle = 0;
    while (b < nb) {
        if (C1_LD(vj_req) > b) { c1_voices(); b++; C1_ST(vj_done, b); continue; }
        if (ri < n) { rev_chunk(ri, ri + 4u); ri += 4u; continue; }
        {
            uint32_t ti = C1_TICKS();
            while (C1_LD(vj_req) <= b)
                if (C1_TICKS() - ti > C1_TPU * 8000u) return;   /* (core 0 never came: it has given up on us) */
            idle += C1_TICKS() - ti;
        }
    }
    if (ri < n) rev_chunk(ri, n);
    ui_c1_us = (C1_TICKS() - t0 - idle) / C1_TPU;
    if (ui_c1_us > ui_c1_pk) ui_c1_pk = ui_c1_us;
    C1_ST(vj_idle, idle);
}
static void c1_half_start(uint32_t n)           /* after fx_block, before the voices */
{
    rvj_mode = REV_DIV == 1u && n == RVJ_N && C1_OK();
    vj_out = 0;
    if (!rvj_mode) { rvj_have = 0; return; }
    rev_pre_n = rev_pre_n > n ? rev_pre_n - n : 1u;   /* (the half the reverb is late: off the pre-delay) */
    {                                           /* the last half: whoever waited more than ~1/10 ms gets a voice less */
        uint32_t id = C1_LD(vj_idle), m = C1_TPU * 100u;
        if (vj_wait > id + m && vj_bias > -3) vj_bias--;
        else if (id > vj_wait + m && vj_bias < 3) vj_bias++;
        vj_wait = 0; vj_idle = 0;
    }
    vj_rev = rvj_have;
    rvj_have = 0;
    vj_req = vj_done = 0;
    C1_ST(vj_n, 0);
    vj_out = (uint32_t)C1_RUN(c1_half_job, n);
    if (!C1_LIVE && vj_out && vj_rev) rev_chunk(0, n);
}
static void c1_lost(void) { C1_LOST(); vj_out = 0; vj_rev = 0; }
static uint32_t c1_half_end(void)               /* (fx_process) 1 = the reverb's half is in rvj_wet */
{
    if (!vj_out) return 0;
    vj_out = 0;
    {
        uint32_t t0 = C1_TICKS();
        if (C1_WAIT() != 0) { c1_lost(); return 0; }
        vj_wait += C1_TICKS() - t0;
    }
    return vj_rev;
}
/* a block's sounding voices (act, na), shared out: core 1 takes the last of them, fewer while it has the reverb
 * (about 2 3/4 voices' work), core 0 the others; then core 1's buses are added */
static void voices_render(const uint8_t *act, uint32_t na, uint32_t b)
{
    uint32_t k, i, p, n1 = 0, m1 = 0;
    if (vj_out) n1 = (uint32_t)clampi((int32_t)(vj_rev ? (na > 2u ? (na - 2u) / 2u : 0u) : na / 2u) + vj_bias, 0, (int32_t)na);
    if (vj_out) {
        for (k = 0; k < n1; k++) { vj_v[k] = act[na - n1 + k]; m1 |= 1u << (vc[vj_v[k]].part % NPART); }
        vj_n = n1;
        C1_ST(vj_req, b / CTL + 1u);
        if (!C1_LIVE) c1_voices();
    }
    for (k = 0; k < na - n1; k++) {
        voice_t *v = &vc[act[k]];
        voice_block(v, act[k]);
        voice_render(v, bus[v->part % NPART] + 2u * b);
    }
    if (!vj_out) return;
    if (C1_LIVE) {
        uint32_t t0 = C1_TICKS();
        while (C1_LD(vj_done) != b / CTL + 1u)
            if (C1_TICKS() - t0 > C1_TPU * 8000u) {   /* it does not answer: held, and its voices are made here */
                c1_lost();
                for (k = 0; k < n1; k++) { voice_t *v = &vc[vj_v[k]]; voice_block(v, vj_v[k]); voice_render(v, bus[v->part % NPART] + 2u * b); }
                return;
            }
        vj_wait += C1_TICKS() - t0;
    }
    for (p = 0; p < NPART; p++)
        if (m1 >> p & 1u)
            for (i = 0; i < 2u * CTL; i++) bus[p][2u * b + i] += c1bus[p][i];
}

/* the mixer: each sound into its own bus, then by its level and pan to the output, and by its three sends into the
 * effects (VIBE: chorus, delay, reverb side by side, as return tracks; their MIX = the return's level) */
static volatile uint32_t ui_trk_peak[NPART];   /* (VIBE) each track's peak after its fader, for the mixer's meters (the UI takes it) */
static int32_t mix_g[NPART];                    /* the level as it moves (Q12, slewed per block: no zipper) */

static void engine_audio(int32_t *out, uint32_t n)
{
    uint32_t b, v, i, p, used = 0, na;
    uint8_t act[NV];
    static int32_t sc_prev;
    static uint32_t sc_i, sc_sub;
    fx_block(&live, tempo_quarter());           /* (the delay: not each beat's phase correction, its tape slew would wobble) */
    c1_half_start(n);                           /* (3.8) the second core starts on its half, if there is one */
    vol_q12 = (int32_t)((ctl_cc7 * ctl_cc7) >> 2);
    for (p = 0; p < NPART; p++)
        for (i = 0; i < 2u * n; i++) bus[p][i] = 0;
    for (i = 0; i < n; i++) snd_c[i] = snd_d[i] = snd_r[i] = snd_v[i] = 0;
    for (b = 0; b < n; b += CTL) {
        engine_events();
        smp_take();
        eng_t += CTL;
        if (ctl_arp_restart) { ctl_arp_restart = 0; for (p = 0; p < NPART; p++) { arp[p].pos = 0; arp[p].cnt = 0xFFFFFFFFu; } }
        for (p = 0; p < NPART; p++) arp_tick(p);
        ck_off = b;
        seq_tick();                             /* (may swap the pattern in) */
        for (p = 0; p < NPART; p++) { lfo_tick(&pt[p]); block_globals(&pt[p]); }
        for (v = 0, na = 0; v < NV; v++) {
            if (vc[v].ae.stage == E_IDLE && !vc[v].gate) {
                if (ui_vlevel[v]) { ui_vlevel[v] = 0; vc[v].amp0 = vc[v].amp1 = 0; }
                continue;
            }
            used |= 1u << (vc[v].part % NPART);
            act[na++] = (uint8_t)v;
        }
        voices_render(act, na, b);
    }
    for (p = 0; p < NPART; p++) {               /* the mixer */
        int32_t lvl = ctl_mix_off >> p & 1u ? 0 : (int32_t)ctl_mix_lvl[p], target = lvl * lvl * 4096 / 10000, g0 = mix_g[p], gl, gr, sc, sd, sr, sv;   /* 100 = unity */
        uint32_t pos = (uint32_t)(clampi(ctl_mix_pan[p], -64, 64) + 64);
        if (!(used >> p & 1u)) { mix_g[p] = target; continue; }
        mix_g[p] += (target - g0) / 2;
        gl = PAN_Q12[128u - pos] * 4096 / 2896; /* (centre = unity: the pan law's -3 dB taken back) */
        gr = PAN_Q12[pos] * 4096 / 2896;
        gl = gl > 4096 ? 4096 : gl; gr = gr > 4096 ? 4096 : gr;
        sc = ctl_mix_cho[p]; sd = ctl_mix_dly[p]; sr = ctl_mix_rev[p]; sv = ctl_mix_drv[p];
        {
        int32_t g = g0 * 256, dg = (mix_g[p] - g0) * 256 / (int32_t)n;   /* (the level glides over the half, Q8) */
        uint32_t pk = 0;
        for (i = 0; i < n; i++, g += dg) {
            int32_t l = (int32_t)(((int64_t)bus[p][2u * i] * (g >> 8) >> 12) * gl >> 12), r = (int32_t)(((int64_t)bus[p][2u * i + 1u] * (g >> 8) >> 12) * gr >> 12);
            int32_t m = (l + r) >> 1;
            uint32_t al = (uint32_t)(l < 0 ? -l : l), ar = (uint32_t)(r < 0 ? -r : r);
            if (al > pk) pk = al;
            if (ar > pk) pk = ar;
            out[2u * i] += l; out[2u * i + 1u] += r;
            snd_c[i] += (m * sc) >> 7; snd_d[i] += (m * sd) >> 7; snd_r[i] += (m * sr) >> 7; snd_v[i] += (m * sv) >> 7;
        }
        if (pk > ui_trk_peak[p]) ui_trk_peak[p] = pk;
        }
    }
    smp_render(out, snd_c, snd_d, snd_r, n);    /* (NOTTURNO) the sampler: its own voices, its own sends */
    for (i = 0; i < n; i++) {                   /* the output stage: a gentle tanh, never a hard clip */
        int32_t l = softclip((clampi(out[2u * i], -262144, 262143) >> 2) * vol_q12 >> 10);
        int32_t r = softclip((clampi(out[2u * i + 1u], -262144, 262143) >> 2) * vol_q12 >> 10);
        int32_t m = (l + r) >> 1;
        out[2u * i] = l;
        out[2u * i + 1u] = r;
        if (scope_state == 1u) {                /* armed: wait for a rising zero crossing */
            if (sc_prev < 0 && m >= 0) { scope_state = 2; sc_i = 0; sc_sub = 0; }
        } else if (scope_state == 2u) {
            if (!sc_sub++) scope[sc_i++] = (int16_t)m;
            if (sc_sub >= scope_stride) sc_sub = 0;
            if (sc_i >= SCOPE_N) scope_state = 3;
        }
        sc_prev = m;
    }
    for (i = 0; i < n; i++) {                   /* the sends at the output's scale (the effects work after the output stage) */
        snd_c[i] = sat16((clampi(snd_c[i], -262144, 262143) >> 2) * vol_q12 >> 10);
        snd_d[i] = sat16((clampi(snd_d[i], -262144, 262143) >> 2) * vol_q12 >> 10);
        snd_r[i] = sat16((clampi(snd_r[i], -262144, 262143) >> 2) * vol_q12 >> 10);
        snd_v[i] = sat16((clampi(snd_v[i], -262144, 262143) >> 2) * vol_q12 >> 10);
    }
    fx_process(out, snd_c, snd_d, snd_r, n);
    drive_process(out, snd_v, n);
    master_process(out, n);
    for (i = 0; i < n && click_amp; i++) {     /* the click: after the effects, never recorded */
        int32_t c;
        click_ph += click_inc;
        c = click_ph & 0x80000000u ? click_amp : -click_amp;
        out[2u * i] += c;
        out[2u * i + 1u] += c;
        click_amp -= (click_amp >> 8) + 1;      /* ~6 ms */
        if (click_amp < 64) click_amp = 0;
    }
}

/* nothing sounds: a flash erase is safe (it stops the audio ~50 ms a sector: heard as a crackle over anything still
 * sounding). The voices idle is not enough: a delay or reverb tail still rings, and a short release goes idle between
 * two staccato notes. So the output itself must have stayed under ~-60 dBFS for QUIET_MS too; a tail that never gets
 * there (the delay's FEEDBK at 127 keeps a residue going) is taken under ~-36 dBFS once the voices have been idle
 * QUIET_WAIT_MS, so a save is put off, never lost */
#define QUIET_MS 300u
#define QUIET_WAIT_MS 20000u
static uint32_t quiet_idle_t, quiet_idle;
static int engine_quiet(void)
{
    uint32_t v;
    for (v = 0; v < NV; v++)
        if (vc[v].ae.stage != E_IDLE || vc[v].gate) { quiet_idle = 0; return 0; }
    if (nq_r != nq_w || smq_r != smq_w || smp_sounding()) { quiet_idle = 0; return 0; }
    if (!quiet_idle) { quiet_idle = 1; quiet_idle_t = fm1_ms; }
    if (fm1_ms - eng_loud_ms >= QUIET_MS) return 1;
    return fm1_ms - quiet_idle_t >= QUIET_WAIT_MS && fm1_ms - eng_soft_ms >= QUIET_MS;
}

static void engine_init(void)
{
    uint32_t v;
    for (v = 0; v < NV; v++) {
        vc[v].noise = 0x12345678u * (v + 1u) + 0x9E3779B9u;
        vc[v].o1.ph = xorshift(&vc[v].noise);  /* free-running oscillators start anywhere */
        vc[v].o2.ph = xorshift(&vc[v].noise);
        vc[v].gl = vc[v].gr = 2896;
    }
    for (v = 0; v < NPART; v++) {
        pt[v].lfo_rnd_a = xorshift(&rnd_state);
        pt[v].lfo_rnd_b = xorshift(&rnd_state);
    }
    fx_init();
}
