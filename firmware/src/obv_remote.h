/* SPDX-License-Identifier: GPL-3.0-only */
/* (NOTTURNO) The iPhone app's side of the instrument, over the same USB-MIDI SysEx as tools/notturno_stats.py:
 *   F0 7D 'N' 'T' cmd .. F7, every request answered with the same cmd (NOTE and SMP_PLAY are not: they must be quick).
 * The app asks ~8 times a second for STATE; it carries a short hash of each track's steps, sound and of the sampler, so
 * the app reads again only what changed here (a knob turned, a take recorded) and nothing has to be sent unasked.
 * Every command names its track: the panel stays where the player's hands are. Notes the app holds are let go when it
 * falls silent for RM_GONE_MS (the cable pulled). pack7: obv_backup.h's. Numbers: 7 bits, LSB first.
 * The handler takes a request and gives a reply, no USB in it: tests/host.c calls it too ("T sx HEX"). */
#define RM_PROTO 1u
#define RM_GONE_MS 2500u
#define RM_STEPS 32u                            /* steps a message */
enum { RM_HELLO = 0x10, RM_STATE, RM_GET_STEPS, RM_SET_STEPS, RM_GET_META, RM_SET_META, RM_GET_PATCH, RM_SET_PARAM, RM_LOAD_PROG,
       RM_PROG_NAME, RM_PLAY, RM_TEMPO, RM_PATTERN, RM_MUTE, RM_LEVEL, RM_KEYS, RM_NOTE, RM_SAVE,
       RM_SMP_DIR, RM_SMP_SET, RM_SMP_BEGIN, RM_SMP_DATA, RM_SMP_END, RM_SMP_DEL, RM_SMP_PLAY, RM_SMT_GET, RM_SMT_SET, RM_SMT_MIX, RM_SMP_PEAKS,
       RM_REC, RM_CLEAR, RM_SMT_PIT, RM_END };
enum { RC_OK, RC_BAD, RC_BUSY, RC_FULL, RC_FLASH };   /* BUSY: stop and let it ring out, a flash write stalls the sound */
static uint8_t rm_out[420] SPARE, rm_buf[RM_STEPS * sizeof(step_t) + 8u] SPARE;
_Static_assert(sizeof(step_t) == 9u, "the app reads a step as nine bytes");
_Static_assert(6u + 4u + (RM_STEPS * 9u + 6u) / 7u * 8u <= 420u, "rm_out");
static uint32_t rm_seen_t, rm_on;               /* the app's last word; it is there */
static uint32_t rm_held[NTRK][4];               /* the notes the app holds */
static struct { uint32_t on, slot, len, got, sum; smp_t s; } rm_up;   /* a sample coming in */

static uint32_t rm_hash(const void *p, uint32_t n)   /* 14 bits */
{
    const uint8_t *b = p;
    uint32_t h = 0x811C9DC5u;
    while (n--) h = (h ^ *b++) * 0x01000193u;
    return (h ^ h >> 14 ^ h >> 28) & 0x3FFFu;
}
static uint32_t rm_peak(uint32_t p) { return p >= 6400u ? 127u : (uint32_t)nt_isqrt((int32_t)(p * 5u / 2u)); }   /* a square law, 127 = 0 dBFS */
static uint32_t rm_put14(uint8_t *o, uint32_t v) { o[0] = v & 127u; o[1] = v >> 7 & 127u; return 2; }
static uint32_t rm_get21(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 7 | (uint32_t)p[2] << 14; }
static uint32_t rm_pack(uint8_t *o, const void *src, uint32_t n)
{
    const uint8_t *p = src;
    uint32_t w = 0, i, j;
    for (i = 0; i < n; i += 7u) {
        uint32_t k = n - i < 7u ? n - i : 7u, hi = 0;
        for (j = 0; j < k; j++) hi |= (uint32_t)(p[i + j] >> 7) << j;
        o[w++] = (uint8_t)hi;
        for (j = 0; j < k; j++) o[w++] = p[i + j] & 0x7Fu;
    }
    return w;
}
static int rm_unpack(uint8_t *o, uint32_t max, const uint8_t *p, uint32_t n)
{
    uint32_t w = 0, i = 0, j;
    while (i < n) {
        uint32_t hi = p[i++], k = n - i < 7u ? n - i : 7u;
        if (!k) return -1;
        for (j = 0; j < k; j++) { if (w >= max) return -1; o[w++] = (uint8_t)(p[i + j] | (hi >> j & 1u) << 7); }
        i += k;
    }
    return (int)w;
}
static void rm_step_fix(step_t *s)              /* what comes in stays within a step's bounds */
{
    uint32_t i, k = 0;
    for (i = 0; i < SEQ_CHORD; i++) { uint8_t m = s->note[i] & 127u; s->note[i] = 0; if (m) s->note[k++] = m; }
    s->vel &= 127u; if (!s->vel) s->vel = 100;
    s->gate &= 127u; s->ratch &= STEP_OFF | 3u;
    if (s->chance > 100u) s->chance = 100;
    s->nudge &= 127u;
}
static void rm_release(void)
{
    uint32_t t, n;
    for (t = 0; t < NTRK; t++) for (n = 0; n < 128u; n++) if (rm_held[t][n >> 5] >> (n & 31u) & 1u) play_note(0, n, 0, t);
    memset(rm_held, 0, sizeof rm_held);
}
/* The app's notes and pads come in bunches (a chord: several messages in one millisecond), and the platform holds one
 * SysEx at a time: they have a queue of their own, filled as they arrive (usb.c, in TIMER5) and played by the main loop,
 * also while the screen draws (app_idle) */
#define RMF 64u
static uint8_t rm_fq[RMF][4];
static volatile uint32_t rm_fw, rm_fr;
static void rm_note(uint32_t c, uint32_t t, uint32_t a, uint32_t v)
{
    uint32_t m = 1u << (a & 31u), *h;
    rm_seen_t = fm1_ms; rm_on = 1;
    if (c == RM_SMP_PLAY) {   /* (a pad of the app: recorded with the keys) */
        if (t < SMP_N) { if (rm_slot != t) { rm_slot = t; dirty_page = 1; } smp_ask(t, v ? v : 100u, (int32_t)a - 64, 0); smp_rec(t, (int32_t)a - 64); }
        return;
    }
    if (t >= NTRK || !a) return;
    h = &rm_held[t][a >> 5];
    if (*h & m) { *h &= ~m; play_note(0, a, 0, t); if (rec == REC_ON && t == seq_trk && rec_keys()) rec_note(0, a, 0); }
    if (v) { *h |= m; play_note(1, a, v, t); if (rec == REC_ON && t == seq_trk && rec_keys()) rec_note(1, a, v); }   /* (the app's pads on the track that records) */
}
static void rm_fast(void)
{
    while (rm_fr != rm_fw) {
        const uint8_t *q = rm_fq[rm_fr % RMF];
        RING_TAKE();
        rm_note(q[0], q[1], q[2], q[3]);
        rm_fr++;
    }
}
static int rm_fast_in(const uint8_t *m, uint32_t n)     /* F0 7D 'N' 'T' cmd a b c F7; 1: taken */
{
    uint8_t *q;
    if (n != 9u || m[1] != 0x7Du || m[2] != 'N' || m[3] != 'T' || (m[4] != RM_NOTE && m[4] != RM_SMP_PLAY)) return 0;
    if (rm_fw - rm_fr >= RMF) return 1;
    q = rm_fq[rm_fw % RMF];
    q[0] = m[4]; q[1] = m[5]; q[2] = m[6]; q[3] = m[7];
    RING_PUBLISH();
    rm_fw++;
    return 1;
}
static int rm_can_write(void) { return !ctl_seq_run && engine_quiet(); }

/* the bytes between F0 and F7 -> the reply's length in rm_out, 0: none */
static uint32_t rm_handle(const uint8_t *p, uint32_t n)
{
    const uint8_t *a = p + 4;
    uint32_t w = 5, c, t, i, rc = RC_OK, m;
    int k;
    if (n < 4u || p[0] != 0x7Du || p[1] != 'N' || p[2] != 'T' || p[3] < RM_HELLO || p[3] >= RM_END) return 0;
    c = p[3]; n -= 4u;                          /* n: the arguments */
    for (i = 0; i < n; i++) if (a[i] > 127u) return 0;
    rm_seen_t = fm1_ms; rm_on = 1;
    rm_out[0] = 0xF0; rm_out[1] = 0x7D; rm_out[2] = 'N'; rm_out[3] = 'T'; rm_out[4] = (uint8_t)c;
    t = n ? a[0] : 0u;
#define NEED(x) if (n < (x)) goto bad
#define TRK(x) if (t >= NTRK) goto bad; NEED(x)
    switch (c) {
    case RM_HELLO: {
        const char *v = APP_VER;
        rm_out[w++] = RM_PROTO; rm_out[w++] = NTRK; rm_out[w++] = NPAT; rm_out[w++] = NKIT; rm_out[w++] = NPROG;
        rm_out[w++] = SMP_ON ? SMP_N : 0u; rm_out[w++] = SMP_SECT; rm_out[w++] = NPARAM;
        for (i = 0; v[i] && i < 12u; i++) rm_out[w++] = (uint8_t)v[i] & 127u;
        break;
    }
    case RM_STATE: {
        uint32_t fl = (ctl_seq_run ? 1u : 0u) | (work_dirty() ? 2u : 0u) | (pend_slot ? 4u : 0u) | (rm_can_write() ? 8u : 0u) | (ctl_ext_quarter ? 16u : 0u) | (rec || rec_smp ? 32u : 0u);
        rm_out[w++] = (uint8_t)fl;
        w += rm_put14(rm_out + w, set.tempo);
        rm_out[w++] = set.pat; rm_out[w++] = (uint8_t)pat_queue;
        rm_out[w++] = ctl_seq_run && !ctl_count ? ui_smt_pos & 127u : 127u; rm_out[w++] = ui_smt_frac & 127u;   /* the sixteenth, 0..63 */
        rm_out[w++] = (uint8_t)(rm_keys ? NTRK : seq_trk % NTRK);
        rm_out[w++] = (uint8_t)((set.mix_mute & 15u) | (smt.mute ? 16u : 0u)); rm_out[w++] = set.mix_solo & 15u;
        rm_out[w++] = (uint8_t)(ctl_trk_on & 15u);
        for (i = 0; i < NTRK; i++) rm_out[w++] = (uint8_t)trk_prog[i];
        for (i = 0; i < NTRK; i++) rm_out[w++] = set.mix_lvl[i] & 127u;
        for (i = 0; i < NTRK; i++) {            /* steps 1-64 with the track's length, note value, swing, transpose */
            uint32_t h = rm_hash(pat.st[i], 64u * sizeof(step_t));
            w += rm_put14(rm_out + w, h ^ rm_hash(&pat.trk[i], sizeof(seqtrk_t)) << 1);
        }
        for (i = 0; i < NTRK; i++) w += rm_put14(rm_out + w, rm_hash(&live_p[i], sizeof(patch_t)));
        w += rm_put14(rm_out + w, rm_hash(&smt, sizeof smt));
        w += rm_put14(rm_out + w, rm_hash(smpd.s, sizeof smpd.s));
        w += rm_put14(rm_out + w, cpu_m.peak > 16383u ? 16383u : cpu_m.peak);
        for (i = 0; i < NTRK; i++) { m = rm_peak(ui_trk_peak[i]); if (page != PG_MIXER) ui_trk_peak[i] = 0; rm_out[w++] = (uint8_t)m; }   /* (the FM-1's own mixer empties them itself) */
        m = rm_peak(ui_smp_peak); ui_smp_peak = 0; rm_out[w++] = m > 127u ? 127u : (uint8_t)m;
        /* the line that records + 1 (5: the sampler), + 8 while it counts in or waits for its bar; the count 1..4; the keys' sample; the sampler's level, sends */
        m = rec_smp ? NTRK + 1u : rec == REC_ON ? seq_trk % NTRK + 1u : 0u;
        rm_out[w++] = (uint8_t)(m | (m && (ctl_count || rec_wait) ? 8u : 0u)); rm_out[w++] = (uint8_t)(ctl_count && ui_seq_count ? 5u - ui_seq_count : 0u);
        rm_out[w++] = (uint8_t)(rm_slot % SMP_N); rm_out[w++] = smt.lvl; rm_out[w++] = smt.cho; rm_out[w++] = smt.dly; rm_out[w++] = smt.rev;
        break;
    }
    case RM_GET_STEPS:                          /* track, first step (2), count */
        TRK(4u); i = (uint32_t)a[1] | (uint32_t)a[2] << 7; m = a[3];
        if (!m || m > RM_STEPS || i + m > SEQ_STEPS) goto bad;
        memcpy(rm_out + w, a, 4); w += 4;
        w += rm_pack(rm_out + w, &pat.st[t][i], m * sizeof(step_t));
        break;
    case RM_SET_STEPS:                          /* track, first step (2), the steps packed */
        TRK(4u); i = (uint32_t)a[1] | (uint32_t)a[2] << 7;
        k = rm_unpack(rm_buf, RM_STEPS * sizeof(step_t), a + 3, n - 3u);
        if (k < 1 || (uint32_t)k % sizeof(step_t) || i + (uint32_t)k / sizeof(step_t) > SEQ_STEPS) goto bad;
        for (m = 0; m < (uint32_t)k / sizeof(step_t); m++) { step_t s; memcpy(&s, rm_buf + m * sizeof s, sizeof s); rm_step_fix(&s); pat.st[t][i + m] = s; }
        pat_edited = 1; dirty_page = dirty_steps = 1;
        break;
    case RM_GET_META:
        TRK(1u); rm_out[w++] = (uint8_t)t;
        w += rm_put14(rm_out + w, pat.trk[t].len); rm_out[w++] = pat.trk[t].div; rm_out[w++] = pat.trk[t].swing; rm_out[w++] = (uint8_t)(clampi(pat.trk[t].transp, -63, 63) + 64);
        break;
    case RM_SET_META: {                         /* track, length (2), note value, swing, transpose + 64 */
        seqtrk_t k2;
        TRK(6u); k2 = pat.trk[t]; m = (uint32_t)a[1] | (uint32_t)a[2] << 7;
        if (m > SEQ_STEPS || a[3] >= NDIV || a[4] < 50u || a[4] > 75u) goto bad;
        k2.len = (uint16_t)m; k2.div = a[3]; k2.swing = a[4]; k2.transp = (int8_t)clampi((int32_t)a[5] - 64, -24, 24);
        pat.trk[t] = k2;
        if (seq_cur[t] >= m) { seq_cur[t] = 0; seq_pg[t] = 0; }
        pat_edited = 1; dirty_page = dirty_steps = dirty_tags = 1;
        break;
    }
    case RM_GET_PATCH: TRK(1u); rm_out[w++] = (uint8_t)t; w += rm_pack(rm_out + w, &live_p[t], sizeof(patch_t)); break;
    case RM_SET_PARAM:                          /* track, parameter, value */
        TRK(3u); if (a[1] >= NPARAM) goto bad;
        set_param_in(is_a_only(a[1]) ? &live_p[0] : &live_p[t], a[1], a[2]);
        dirty_page = dirty_hdr = dirty_tags = 1;
        break;
    case RM_LOAD_PROG: TRK(2u); if (a[1] >= NPROG) goto bad; trk_load(t, a[1]); dirty_hdr = dirty_page = dirty_tags = dirty_steps = 1; break;
    case RM_PROG_NAME: {                        /* the first of up to 24 programs -> their names, ten characters each */
        patch_t q;
        NEED(1u); if (t >= NPROG) goto bad;
        rm_out[w++] = (uint8_t)t;
        for (i = 0; i < 24u && t + i < NPROG; i++) { prog_get(t + i, &q); for (m = 0; m < PATCH_NAME; m++) rm_out[w++] = q.v[NPARAM + m] & 127u; }
        break;
    }
    case RM_PLAY: NEED(1u); if (t) { if (!ctl_seq_run) { ctl_seq_restart = 1; ctl_seq_run = 1; } } else { ctl_seq_run = 0; rec = REC_OFF; rec_wait = 0; } dirty_tags = dirty_steps = dirty_page = 1; break;
    case RM_TEMPO: NEED(2u); m = (uint32_t)a[0] | (uint32_t)a[1] << 7; if (m < 40u || m > 240u) goto bad; set.tempo = (uint8_t)m; ctl_tempo = m; set_dirty = 1; set_t = fm1_ms; dirty_page = 1; break;
    case RM_PATTERN: NEED(1u); if (t >= NPAT) goto bad; if (t != set.pat || pat_queue) pat_go_x(t, 1); dirty_page = dirty_steps = dirty_hdr = dirty_tags = 1; break;
    case RM_MUTE:                               /* track (4 = the sampler), on */
        NEED(2u); if (t > NTRK) goto bad;
        if (t == NTRK) { smt.mute = a[1] ? 1 : 0; pat_edited = 1; }
        else { set.mix_mute = (uint8_t)((set.mix_mute & ~(1u << t)) | (a[1] ? 1u << t : 0u)); mix_apply(); set_dirty = 1; set_t = fm1_ms; }
        dirty_page = dirty_steps = 1;
        break;
    case RM_LEVEL: TRK(2u); set.mix_lvl[t] = a[1]; mix_apply(); set_dirty = 1; set_t = fm1_ms; dirty_page = 1; break;
    case RM_KEYS:                               /* track (4 = the sampler), its sample if named: its page comes up here */
        NEED(1u); if (t > NTRK || (t == NTRK && !SMP_ON)) goto bad;
        if (n > 1u && a[1] < SMP_N) rm_slot = a[1];
        if (rec && t != seq_trk) line_rec(t, 0);   /* (a take belongs to its line) */
        trk_pick(t);
        break;
    case RM_REC: NEED(2u); if (t > NTRK || (t == NTRK && !SMP_ON)) goto bad; line_rec(t, a[1]); break;
    case RM_CLEAR: NEED(1u); if (t > NTRK) goto bad; line_clear(t); break;
    case RM_NOTE:                               /* track, note, velocity (0 = off) */
        TRK(3u); rm_note(c, t, a[1], a[2]); return 0;
    case RM_SAVE: if ((pend_slot && pend_slot != set.pat + 1u) || pat_queue) rc = RC_BUSY; else pat_save_to(set.pat); dirty_page = 1; rm_out[w++] = (uint8_t)rc; break;
    case RM_SMP_DIR:                            /* per slot: length (3), a, b, volume, pitch + 64, reverse, name (10) */
        for (i = 0; i < SMP_N; i++) {
            const smp_t *s = &smpd.s[i];
            rm_out[w++] = s->len & 127u; rm_out[w++] = s->len >> 7 & 127u; rm_out[w++] = s->len >> 14 & 127u;
            rm_out[w++] = s->a; rm_out[w++] = s->b; rm_out[w++] = s->vol; rm_out[w++] = (uint8_t)(s->pitch + 64); rm_out[w++] = s->rev;
            for (m = 0; m < 10u; m++) rm_out[w++] = (uint8_t)s->name[m] & 127u;
        }
        break;
    case RM_SMP_SET: {                          /* slot, a, b, volume, pitch + 64, reverse: heard at once, kept with the next quiet moment */
        smp_t s;
        NEED(6u); if (t >= SMP_N || !smpd.s[t].len) goto bad;
        s = smpd.s[t]; s.a = a[1]; s.b = a[2]; s.vol = a[3]; s.pitch = (int8_t)((int32_t)a[4] - 64); s.rev = a[5];
        smp_fix(&s); smpd.s[t] = s;
        smp_dirty = 1; smp_t0 = fm1_ms; dirty_page = 1;
        break;
    }
    case RM_SMP_BEGIN: {                        /* slot, length (3), name (up to 10): its sectors erased */
        int32_t at;
        NEED(4u); m = rm_get21(a + 1);
        if (!SMP_ON || t >= SMP_N || !m || m > SMP_MAX) goto bad;
        rm_up.on = 0;
        if (!rm_can_write()) { rc = RC_BUSY; goto code; }
        at = smp_room(t, m);
        if (at < 0) { rc = RC_FULL; goto code; }
        smp_lock = t + 1u; smpd.s[t].len = 0;   /* (its old sound is gone from here) */
        memset(&rm_up, 0, sizeof rm_up);
        rm_up.slot = t; rm_up.len = m; rm_up.sum = 0x811C9DC5u;
        rm_up.s.len = m; rm_up.s.sec = (uint8_t)at; rm_up.s.b = 100; rm_up.s.vol = 100;
        for (i = 0; i < 10u; i++) rm_up.s.name[i] = i + 4u < n && a[4u + i] >= 32u ? (char)a[4u + i] : ' ';
        for (i = 0; i < smp_sectors(m) && !rc; i++) if (smp_erase((uint32_t)at + i)) rc = RC_FLASH;
        if (smp_dir_save()) rc = RC_FLASH;      /* (a cut upload leaves an empty slot, never half a sound) */
        rm_up.on = !rc;
        if (rc) smp_lock = 0;
        goto code;
    }
    case RM_SMP_DATA:                           /* offset (3), up to 256 bytes packed, in order; the same one again is fine */
        NEED(5u); m = rm_get21(a);
        k = rm_unpack(rm_buf, 256, a + 3, n - 3u);
        if (!rm_up.on || k < 1) goto bad;
        if (m + (uint32_t)k == rm_up.got) goto code;   /* (its answer was lost: already written) */
        if (m != rm_up.got || m + (uint32_t)k > rm_up.len) goto bad;
        if (ctl_seq_run) { rc = RC_BUSY; goto code; }
        if (smp_write(rm_up.s.sec + (m >> 12), m & 4095u, rm_buf, (uint32_t)k)) { rc = RC_FLASH; goto code; }
        for (i = 0; i < (uint32_t)k; i++) rm_up.sum = (rm_up.sum ^ rm_buf[i]) * 0x01000193u;
        rm_up.got += (uint32_t)k;
        goto code;
    case RM_SMP_END: {                          /* the FNV-1a sum's low 21 bits (3): checked against what the flash holds */
        const uint8_t *q;
        uint32_t h = 0x811C9DC5u;
        NEED(3u);
        if (!rm_up.on || rm_up.got != rm_up.len) goto bad;
        rm_up.on = 0;
        q = smp_ptr(rm_up.s.sec);
        for (i = 0; i < rm_up.len; i++) h = (h ^ q[i]) * 0x01000193u;
        if (h != rm_up.sum || (h & 0x1FFFFFu) != rm_get21(a)) rc = RC_FLASH;
        else { smpd.s[rm_up.slot] = rm_up.s; if (smp_dir_save()) rc = RC_FLASH; }
        smp_lock = 0; dirty_page = 1;
        goto code;
    }
    case RM_SMP_DEL:
        NEED(1u); if (t >= SMP_N) goto bad;
        if (!rm_can_write()) { rc = RC_BUSY; goto code; }
        smpd.s[t].len = 0; if (smp_dir_save()) rc = RC_FLASH;
        goto code;
    case RM_SMP_PLAY: NEED(3u); rm_note(c, t, a[1], a[2]); return 0;
    case RM_SMP_PEAKS: {                        /* slot -> the slot, its waveform as 120 peaks of 7 bits (every 3rd sample is enough for a picture) */
        const smp_t *s;
        const uint8_t *q;
        NEED(1u); if (t >= SMP_N) goto bad;
        rm_out[w++] = (uint8_t)t; s = &smpd.s[t];
        if (!s->len || smp_lock == t + 1u) break;
        q = smp_ptr(s->sec);
        for (i = 0, m = 0; i < 120u; i++) {
            uint32_t e = s->len * (i + 1u) / 120u, pk = 0;
            for (; m < e; m += 3u) { int32_t y = ULAW[q[m]]; if (y < 0) y = -y; if ((uint32_t)y > pk) pk = (uint32_t)y; }
            rm_out[w++] = (uint8_t)(pk >> 8 > 127u ? 127u : pk >> 8);
        }
        break;
    }
    case RM_SMT_GET: w += rm_pack(rm_out + w, &smt, sizeof smt); break;
    case RM_SMT_SET:                            /* first step, then a slot + 1 (0 = none) each */
        NEED(2u); if (t + n - 1u > SMP_STEPS) goto bad;
        for (i = 1; i < n; i++) { uint32_t q = a[i] <= SMP_N ? a[i] : 0u; if (smt.st[t + i - 1u] != q) { smt.st[t + i - 1u] = (uint8_t)q; smt.pit[t + i - 1u] = 0; } }
        pat_edited = 1;
        break;
    case RM_SMT_PIT:                            /* first step, then semitones + 64 each (after SMT_SET, which leaves new steps at 0) */
        NEED(2u); if (t + n - 1u > SMP_STEPS) goto bad;
        for (i = 1; i < n; i++) smt.pit[t + i - 1u] = (int8_t)(smt.st[t + i - 1u] ? clampi((int32_t)a[i] - 64, -36, 36) : 0);
        pat_edited = 1;
        break;
    case RM_SMT_MIX: NEED(4u); smt.lvl = a[0]; smt.cho = a[1]; smt.dly = a[2]; smt.rev = a[3]; pat_edited = 1; dirty_page = 1; break;
    default: goto bad;
    }
    rm_out[w++] = 0xF7;
    return w;
bad:
    rc = RC_BAD;
code:                                           /* a reply that is only a result */
    w = 5; rm_out[w++] = (uint8_t)rc; rm_out[w++] = 0xF7;
    return w;
#undef NEED
#undef TRK
}

static void remote_poll(void)
{
    const uint8_t *p;
    uint32_t n, w;
    if (rm_on && fm1_ms - rm_seen_t > RM_GONE_MS) {   /* the app is gone */
        rm_on = 0; rm_release();
        if (rm_up.on) { rm_up.on = 0; smp_lock = 0; }
    }
    if (smp_dirty && fm1_ms - smp_t0 > 2000u && rm_can_write() && !rm_up.on) { smp_dirty = 0; smp_dir_save(); }
    rm_fast();
    if (!ota_frame_get(&p, &n) || n < 4u || p[0] != 0x7Du || p[1] != 'N' || p[2] != 'T' || p[3] < RM_HELLO || p[3] >= RM_END) return;
    w = rm_handle(p, n);
    ota_frame_done();
#ifndef OBV_HOST
    if (w && usb.config) ota_wire_send(rm_out, w);
#else
    if (w) host_sx_reply(rm_out, w);
#endif
}
