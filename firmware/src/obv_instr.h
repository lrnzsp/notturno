/* SPDX-License-Identifier: GPL-3.0-only */
/* (NOTTURNO) The INSTRUMENT page: every setting of what the keys play, on one screen. It comes up by itself when the
 * keys get another instrument (the app, ALGORITHM) and with the first key played on the road (PERFORM); HOME goes back
 * to the road. SELECT picks a row, KNOB 1-4 its four values, PRESETS the sound (the sampler: which sample).
 *   a synth: eighteen rows, six in sight; the drum kit: its twelve instruments, lit as they are hit, and three rows;
 *   the sampler: the chosen sample's wave, the eight slots, three rows. */
#define IT ((uint32_t)NTRK)                     /* the sampler as a track number */
static uint32_t rm_keys, rm_slot, rec_smp;      /* (defined below, with the keys) */
static uint32_t dirty_page;
static uint32_t ins_row[3] = {2, 0, 0}, ins_pin, ins_t;     /* the row per kind; HOME was pressed: the road stays; the last touch */
enum { IX_NONE = 100, IX_LVL, IX_CHO, IX_DLY, IX_REV, IX_SLOT, IX_A, IX_B, IX_PIT, IX_VOL, IX_RVS, IX_SLVL, IX_SCHO, IX_SDLY, IX_SREV, IX_SMUTE };
typedef struct { const char *l; uint8_t p; } icell_t;
static const char *const INS_NAME[5] = {"BASS", "SYNTH 1", "SYNTH 2", "DRUM KIT", "SAMPLER"};
static const uint16_t INS_COL[5] = {NT_PINK, NT_CYAN, NT_VIOL, NT_YELL, RGB(255, 138, 76)};   /* the app's */
static const icell_t INS_SYN[][4] = {
    {{"WAVE 1", P_O1_WAVE}, {"PW 1", P_O1_PW}, {"LEV 1", P_O1_LVL}, {"NOISE", P_NOISE}},
    {{"WAVE 2", P_O2_WAVE}, {"PIT 2", P_O2_SEMI}, {"LEV 2", P_O2_LVL}, {"FINE 2", P_O2_FINE}},
    {{"CUTOFF", P_CUTOFF}, {"RESO", P_RESO}, {"ENV AMT", P_FENV_AMT}, {"FILTER", P_FTYPE}},
    {{"F.ATT", P_FA}, {"F.DEC", P_FD}, {"F.SUS", P_FS}, {"F.REL", P_FR}},
    {{"ATTACK", P_AA}, {"DECAY", P_AD}, {"SUST", P_AS}, {"RELEASE", P_AR}},
    {{"VOLUME", IX_LVL}, {"CHORUS", IX_CHO}, {"DELAY", IX_DLY}, {"REVERB", IX_REV}},
    {{"LFO", P_LFO_RATE}, {"L>PIT", P_LFO_PITCH}, {"L>PW", P_LFO_PWM}, {"L>FLT", P_LFO_FLT}},
    {{"SHAPE", P_LFO_SHAPE}, {"L.DLY", P_LFO_DELAY}, {"L.PHS", P_LFO_PHASE}, {"L>AMP", P_LFO_AMP}},
    {{"ARP", P_ARP_MODE}, {"DIV", P_ARP_DIV}, {"OCTAVE", P_ARP_OCT}, {"GATE", P_ARP_GATE}},
    {{"MODE", P_MODE}, {"VOICES", P_UNI_N}, {"DETUNE", P_UNI_DET}, {"GLIDE", P_GLIDE}},
    {{"PW 2", P_O2_PW}, {"SYNC", P_SYNC}, {"X-MOD", P_XMOD}, {"ENV>O2", P_ENV_O2}},
    {{"DRIVE", P_DRIVE}, {"MORPH", P_FMORPH}, {"KEYTRK", P_KEYTRK}, {"V>FLT", P_VEL_FLT}},
    {{"BENDER", P_BENDER}, {"REPEAT", P_REPEAT}, {"TV RT", P_TVIB_RATE}, {"TV DEP", P_TVIB_DEPTH}},
    {{"VINT", P_VINTAGE}, {"SPREAD", P_SPREAD}, {"V>AMP", P_VEL_AMP}, {"GAIN", P_VOLUME}},
    {{"PIT TO", P_LFO_PITCH_TO}, {"PWM TO", P_LFO_PWM_TO}, {"WHEEL", P_MOD_DEPTH}, {"BEND", P_BEND}},
    {{"CH.RT", P_CHO_RATE}, {"CH.DEP", P_CHO_DEPTH}, {"CH.MIX", P_CHO_MIX}, {"CH.MOD", P_CHO_MODE}},
    {{"DL.TIM", P_DLY_TIME}, {"DL.FB", P_DLY_FB}, {"DL.TON", P_DLY_TONE}, {"DL.MIX", P_DLY_MIX}},
    {{"RV.SIZ", P_REV_SIZE}, {"RV.DMP", P_REV_DAMP}, {"RV.PRE", P_REV_PRE}, {"RV.MIX", P_REV_MIX}}};
static const icell_t INS_DRM[][4] = {
    {{"KIT", P_FMORPH}, {"TUNE", P_O2_FINE}, {"DECAY", P_AD}, {"TONE", P_CUTOFF}},
    {{"NOISE", P_NOISE}, {"DRIVE", P_DRIVE}, {"SPREAD", P_SPREAD}, {"GAIN", P_VOLUME}},
    {{"VOLUME", IX_LVL}, {"CHORUS", IX_CHO}, {"DELAY", IX_DLY}, {"REVERB", IX_REV}}};
static const icell_t INS_SMP[][4] = {
    {{"SAMPLE", IX_SLOT}, {"START", IX_A}, {"END", IX_B}, {"PITCH", IX_PIT}},
    {{"LEVEL", IX_VOL}, {"REVRSE", IX_RVS}, {"MUTE", IX_SMUTE}, {"", IX_NONE}},
    {{"VOLUME", IX_SLVL}, {"CHORUS", IX_SCHO}, {"DELAY", IX_SDLY}, {"REVERB", IX_SREV}}};

static uint32_t ins_track(void) { return rm_keys ? IT : seq_trk % NTRK; }
static uint32_t ins_kind(void) { return rm_keys ? 2u : ed_patch(P_MODE)->v[P_MODE] == M_DRUM ? 1u : 0u; }
static const icell_t (*ins_rows(uint32_t kind, uint32_t *n))[4]
{
    *n = kind == 2u ? sizeof INS_SMP / sizeof INS_SMP[0] : kind ? sizeof INS_DRM / sizeof INS_DRM[0] : sizeof INS_SYN / sizeof INS_SYN[0];
    return kind == 2u ? INS_SMP : kind ? INS_DRM : INS_SYN;
}
static void ins_poke(void) { ins_t = fm1_ms; }
static void ins_show(void)                      /* another instrument under the keys: its page, unless the sequencer or a layer is open */
{
    ins_pin = 0; ins_poke();
    if (!is_seq_page(page) && !layer) req_page = PG_INSTR + 1u;
    dirty_page = 1;
}
static void ins_key(void)                       /* a key played: on the road its instrument's page comes up */
{
    ins_poke();
    if (page == PG_PERFORM && !ins_pin && !layer && !rec) req_page = PG_INSTR + 1u;
}

/* a cell that is not a parameter of the sound: the mixer's byte or the sample's */
static uint8_t *ins_byte(uint32_t p)
{
    uint32_t t = seq_trk % NTRK;
    switch (p) {
    case IX_LVL: return &set.mix_lvl[t];
    case IX_CHO: return &set.mix_cho[t];
    case IX_DLY: return &set.mix_dly[t];
    case IX_REV: return &set.mix_rev[t];
    case IX_SLVL: return &smt.lvl;
    case IX_SCHO: return &smt.cho;
    case IX_SDLY: return &smt.dly;
    case IX_SREV: return &smt.rev;
    case IX_VOL: return &smpd.s[rm_slot % SMP_N].vol;
    default: return 0;
    }
}
static void ins_cell(const icell_t *c, knob_view_t *k)
{
    const smp_t *s = &smpd.s[rm_slot % SMP_N];
    uint32_t p = c->p;
    const uint8_t *b = ins_byte(p);
    k->label = c->l; k->value[0] = 0; k->present = p != IX_NONE; k->bip = 0; k->v = 0; k->max = 1;
    if (p < NPARAM) {
        k->v = ed_patch(p)->v[p]; k->max = PDEF[p].max;
        k->bip = PDEF[p].kind == K_BIP || PDEF[p].kind == K_SEMI;
        param_value(k->value, p, (uint32_t)k->v);
        return;
    }
    if (b) { k->v = *b; k->max = 127; fmt_u(k->value, *b); }
    if (p == IX_SLOT) { k->v = (int32_t)(rm_slot % SMP_N); k->max = SMP_N - 1u; fmt_u(k->value, (uint32_t)k->v + 1u); return; }
    if (p == IX_SMUTE) { k->v = smt.mute; scat(k->value, smt.mute ? "ON" : "OFF"); return; }
    if (p < IX_SLOT || p > IX_RVS) return;
    if (!s->len) { k->v = 0; k->bip = 0; k->value[0] = 0; scat(k->value, "-"); return; }
    if (p == IX_A || p == IX_B) { k->v = p == IX_A ? s->a : s->b; k->max = 100; fmt_u(k->value, (uint32_t)k->v); scat(k->value, "%"); }
    else if (p == IX_PIT) { k->v = s->pitch + 24; k->max = 48; k->bip = 1; if (s->pitch) scat(k->value, s->pitch < 0 ? "-" : "+"); fmt_u(k->value + slen(k->value), (uint32_t)(s->pitch < 0 ? -s->pitch : s->pitch)); }
    else if (p == IX_RVS) { k->v = s->rev; scat(k->value, s->rev ? "ON" : "OFF"); }
}
static void ins_slot(int32_t d) { rm_slot = (uint32_t)clampi((int32_t)(rm_slot % SMP_N) + d, 0, SMP_N - 1); dirty_page = 1; }
static void ins_turn(uint32_t k, int32_t e)     /* KNOB k + 1 by e detents (a fast turn: x 3) */
{
    uint32_t n, kind = ins_kind(), p;
    const icell_t (*r)[4] = ins_rows(kind, &n);
    smp_t *s = &smpd.s[rm_slot % SMP_N];
    uint8_t *b;
    ins_poke();
    p = r[ins_row[kind] % n][k & 3u].p;
    if (p < NPARAM) {
        set_param(p, (int32_t)ed_patch(p)->v[p] + e * (PDEF[p].max >= 100 && !(p == P_FMORPH && kind == 1u) ? 2 : 1));
        auto_rec(p);
        return;
    }
    if (p == IX_SLOT) { ins_slot(e > 0 ? 1 : -1); return; }
    if (p == IX_SMUTE) { smt.mute = e > 0; pat_edited = 1; return; }
    if (p >= IX_A && p <= IX_RVS) {
        smp_t q = *s;
        if (!s->len) return;
        if (p == IX_A) q.a = (uint8_t)clampi((int32_t)q.a + e, 0, (int32_t)q.b - 1);
        else if (p == IX_B) q.b = (uint8_t)clampi((int32_t)q.b + e, (int32_t)q.a + 1, 100);
        else if (p == IX_PIT) q.pitch = (int8_t)clampi(q.pitch + (e > 0 ? 1 : -1), -24, 24);
        else if (p == IX_VOL) q.vol = (uint8_t)clampi((int32_t)q.vol + e * 2, 0, 127);
        else q.rev = e > 0;
        smp_fix(&q); *s = q;
        smp_dirty = 1; smp_t0 = fm1_ms;
        return;
    }
    b = ins_byte(p);
    if (!b) return;
    *b = (uint8_t)clampi((int32_t)*b + e * 2, 0, 127);
    if (p >= IX_SLVL) pat_edited = 1; else { mix_apply(); set_dirty = 1; set_t = fm1_ms; }
}
static void ins_select(int32_t e)
{
    uint32_t n, kind = ins_kind();
    (void)ins_rows(kind, &n);
    ins_poke();
    ins_row[kind] = (uint32_t)clampi((int32_t)(ins_row[kind] % n) + (e > 0 ? 1 : -1), 0, (int32_t)n - 1);
}

/* ---- drawing: 20 px of title, then what the kind has, then rows of 36 */
static uint32_t ins_new = 1;                    /* the screen was cleared or showed something else: every row */
static void ins_draw_rows(int32_t y0, uint32_t in_sight)
{
    uint32_t n, kind = ins_kind(), i, j, sel, top;
    const icell_t (*r)[4] = ins_rows(kind, &n);
    sel = ins_row[kind] % n;
    top = n <= in_sight || sel < in_sight / 2u ? 0u : sel - in_sight / 2u;
    if (n > in_sight && top > n - in_sight) top = n - in_sight;
    for (j = 0; j < in_sight && top + j < n; j++) {
        static uint32_t was[6];                 /* what each row in sight shows: only a changed one is drawn (six are 75 ms) */
        int on = top + j == sel;
        uint32_t h = (kind * 64u + top + j) * 8u + ins_track() + (on ? 4096u : 0u);
        for (i = 0; i < 4u; i++) {
            knob_view_t k;
            const char *q = k.value;
            ins_cell(&r[top + j][i], &k);
            for (h = (h ^ (uint32_t)k.v) * 0x01000193u; *q; q++) h = (h ^ (uint8_t)*q) * 0x01000193u;
        }
        if (!ins_new && was[j] == h) continue;
        was[j] = h;
        cv_begin(240, 36, on ? nt_a(INS_COL[ins_track()], 40) : NT_BG);
        for (i = 0; i < 4u; i++) {
            knob_view_t k;
            int32_t x = 4 + 59 * (int32_t)i, f;
            uint16_t c = NT_K[i];
            ins_cell(&r[top + j][i], &k);
            if (!k.present) continue;
            cv_text(x, -1, &FONT_S, k.label, on ? c : nt_a(NT_DIMT, 190));
            cv_text(x, 15, &FONT_S, k.value, on ? NT_WHITE : nt_a(NT_WHITE, 200));
            cv_rect(x, 32, 52, 2, nt_a(c, on ? 90 : 40));
            f = k.max ? nt_clamp(k.v * 52 / k.max, 0, 52) : 0;
            if (k.bip) { int32_t m = 26, a = f < m ? f : m, z = f < m ? m : f; cv_rect(x + a, 32, z - a + 1, 2, on ? c : nt_a(c, 150)); }
            else cv_rect(x, 32, f, 2, on ? c : nt_a(c, 150));
        }
        if (n > in_sight) {                     /* where the rows are: a thread on the right edge */
            int32_t a = (int32_t)(top * 216u / n), z = (int32_t)((top + in_sight) * 216u / n), y = (int32_t)j * 36;
            cv_rect(238, 0, 2, 36, nt_a(NT_DARK, 80));
            if (z > y && a < y + 36) { int32_t p = a > y ? a - y : 0, q = z < y + 36 ? z - y : 36; cv_rect(238, p, 2, q - p, NT_WHITE); }
        }
        cv_blit(0, (uint32_t)(y0 + 36 * (int32_t)j));
        app_idle();
    }
    ins_new = 0;
}
static uint32_t ins_rec(void) { return rec_smp && rm_keys ? 1u : rec == REC_ON && !rm_keys; }
static void ins_draw_top(void)
{
    char right[32];
    uint32_t t = ins_track(), i, e;
    int32_t rx = 234;
    uint16_t c = INS_COL[t], rc = NT_DIMT;
    right[0] = 0;
    if (ins_rec()) {                            /* recording, counting in, waiting for the bar */
        rc = NT_PINK;
        if (ui_seq_count) { scat(right, "REC IN "); fmt_u(right + slen(right), 5u - ui_seq_count); }
        else scat(right, rec_wait ? "REC NEXT BAR" : "RECORDING");
    } else if (t == IT) {
        const smp_t *s = &smpd.s[rm_slot % SMP_N];
        fmt_u(right, rm_slot % SMP_N + 1u); scat(right, " ");
        if (!s->len) scat(right, "EMPTY");
        else for (e = slen(right), i = 0; i < 10u && s->name[i]; i++) { right[e + i] = s->name[i]; right[e + i + 1u] = 0; }
    } else {
        const uint8_t *nm = ed_patch(0)->v + NPARAM;
        fmt_u(right, ed_prog() + 1u); scat(right, " ");
        for (e = slen(right), i = 0; i < PATCH_NAME && nm[i]; i++) { right[e + i] = (char)nm[i]; right[e + i + 1u] = 0; }
    }
    for (e = slen(right); e && right[e - 1u] == ' '; e--) right[e - 1u] = 0;
    if (!ins_rec() && t != IT && ed_edited()) scat(right, "*");
    cv_begin(240, 20, NT_BG);
    cv_text(4, 1, &FONT_S, INS_NAME[t], c);
    if (ui_bat >= 0) {
        uint16_t bc = ui_bat ? NT_DIMT : NT_PINK;
        nt_rect(216, 5, 16, 8, bc); cv_rect(233, 7, 2, 5, bc);
        for (i = 0; i < (uint32_t)ui_bat && i < 3u; i++) cv_rect(218 + 5 * (int32_t)i, 7, 4, 5, ui_bat == 1 ? NT_YELL : NT_WHITE);
        rx = 210;
    }
    cv_text(rx - text_w(&FONT_S, right), 1, &FONT_S, right, rc);
    cv_blit(0, 0);
}
static void ins_draw(void)                      /* what changed by hand: the title, the rows */
{
    uint32_t kind = ins_kind();
    ins_draw_top();
    ins_draw_rows(kind ? 132 : 24, kind ? 3u : 6u);
}

static uint8_t ins_pk[120];                     /* the sample's wave, 0..32 */
static void ins_wave(void)
{
    static uint32_t was = 0xFFFFFFFFu;
    const smp_t *s = &smpd.s[rm_slot % SMP_N];
    uint32_t key = smp_lock == rm_slot % SMP_N + 1u ? 0u : s->len * 41u + s->sec * 331u + (uint32_t)s->name[4] + (rm_slot % SMP_N + 1u) * 0x1000000u, i, m = 0;
    const uint8_t *q;
    if (key == was) return;
    was = key;
    memset(ins_pk, 0, sizeof ins_pk);
    if (!s->len || !key) return;
    q = smp_ptr(s->sec);
    for (i = 0; i < 120u; i++) {
        uint32_t e = s->len * (i + 1u) / 120u, pk = 0;
        for (; m < e; m += 3u) { int32_t y = ULAW[q[m]]; if (y < 0) y = -y; if ((uint32_t)y > pk) pk = (uint32_t)y; }
        pk >>= 10; ins_pk[i] = (uint8_t)(pk > 32u ? 32u : pk);
        if (!(i & 15u)) app_idle();
    }
}
static void ins_stripes(int32_t x, int32_t y, int32_t w, int32_t h, int32_t lev, uint16_t c)   /* a flat square filled from below, 0..256 */
{
    int32_t f = h * lev / 256, k;
    for (k = 0; k < f; k += 4) cv_rect(x, y + h - k - 3, w, 3, c);
}
/* what moves, ~20 times a second: the voices' line; the kit's twelve squares; the wave with where it is being read */
static void ins_live(void)
{
    static const char *const DN[NDK] = {"KICK", "RIM", "SNAR", "CLAP", "SNR2", "TOM", "HAT", "TOM", "PEDL", "TOM", "OPEN", "BELL"};
    static const uint8_t DC[NDK] = {0, 4, 1, 1, 1, 2, 3, 2, 3, 2, 3, 4};
    uint32_t kind = ins_kind(), i, t = ins_track();
    uint16_t c = INS_COL[t];
    cv_begin(240, 4, NT_BG);
    for (i = 0; i < NV; i++) {
        int32_t l = kind == 2u ? (i < SMV_N && smv[i].on ? 256 : 0) : vc[i].part == t ? nt_clamp(ui_vlevel[i] >> 7, 0, 256) : 0;
        cv_rect(4 + 29 * (int32_t)i, 1, 27, 2, nt_a(c, 40 + l * 216 / 256));
    }
    cv_blit(0, 20);
    if (!kind) return;
    cv_begin(240, 108, NT_BG);
    if (kind == 1u) {
        static const uint8_t NM[12] = {DK_KICK, DK_RIM, DK_SNARE, DK_CLAP, DK_SNARE2, DK_TOMLO, DK_HATC, DK_TOMMID, DK_HATP, DK_TOMHI, DK_HATO, DK_BELL};
        int32_t lev[NDK];
        memset(lev, 0, sizeof lev);
        for (i = 0; i < NV; i++)
            if (vc[i].part == t && vc[i].drum) { int32_t l = nt_clamp(ui_vlevel[i] >> 7, 0, 256), *q = &lev[NM[ui_vnote[i] % 12u]]; if (l > *q) *q = l; }
        for (i = 0; i < NDK; i++) {
            int32_t x = 4 + 39 * (int32_t)(i % 6u), y = 3 + 52 * (int32_t)(i / 6u);
            uint16_t dc = DC[i] == 1u ? NT_WHITE : NT_K[DC[i] == 0u ? 0 : DC[i] == 2u ? 2 : DC[i] == 3u ? 1 : 3];
            nt_rect(x, y, 36, 48, nt_a(dc, 130));
            ins_stripes(x + 2, y + 2, 32, 44, lev[i], dc);
            if (lev[i] > 90) cv_rect(x + 2, y + 15, 32, 18, dc);
            cv_text(x + 18 - text_w(&FONT_S, DN[i]) / 2, y + 16, &FONT_S, DN[i], lev[i] > 90 ? NT_BG : dc);
        }
    } else {
        const smp_t *s = &smpd.s[rm_slot % SMP_N];
        ins_wave();
        cv_rect(0, 36, 240, 1, nt_a(c, 70));
        if (!s->len) {
            const char *a = "THIS SAMPLE IS EMPTY", *b = "RECORD IT WITH THE APP";
            cv_text(120 - text_w(&FONT_S, a) / 2, 18, &FONT_S, a, c);
            cv_text(120 - text_w(&FONT_S, b) / 2, 40, &FONT_S, b, NT_DIMT);
        } else {
            for (i = 0; i < 120u; i++) {
                int32_t h = ins_pk[i], in = i * 100u >= s->a * 120u && i * 100u < s->b * 120u;
                cv_rect(2 * (int32_t)i, 36 - h, 1, 2 * h + 1, in ? c : NT_DARK);
            }
            cv_rect(s->a * 239 / 100, 2, 1, 68, NT_WHITE); cv_rect(s->b * 239 / 100, 2, 1, 68, NT_WHITE);
            for (i = 0; i < SMV_N; i++)
                if (smv[i].on && !smv[i].dying && smv[i].slot == rm_slot % SMP_N) {
                    int32_t x = (int32_t)((smv[i].ph >> 16) * 240u / s->len);
                    x = smv[i].rev ? s->b * 239 / 100 - x : s->a * 239 / 100 + x;
                    cv_rect(x, 2, 2, 68, NT_CYAN);
                }
        }
        for (i = 0; i < SMP_N; i++) {           /* the eight slots: full ones in colour, the chosen one filled */
            int32_t x = 4 + 29 * (int32_t)i;
            char d[2] = {(char)('1' + i), 0};
            uint16_t sc = smpd.s[i].len ? c : NT_DARK;
            if (i == rm_slot % SMP_N) cv_rect(x, 78, 27, 24, sc); else nt_rect(x, 78, 27, 24, sc);
            cv_text(x + 14 - text_w(&FONT_S, d) / 2, 82, &FONT_S, d, i == rm_slot % SMP_N ? NT_BG : sc);
        }
    }
    cv_blit(0, 24);
}
