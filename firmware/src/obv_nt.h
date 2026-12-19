/* SPDX-License-Identifier: GPL-3.0-only */
/* NOTTURNO: the ITALO fork's own screens. Black, thin neon lines, a wireframe drawing per page that the four knobs
 * move, the four values in the corners (label over value, each knob its colour: pink, cyan, violet, yellow).
 * 240 x 240, three strips:
 *   0..71     the title line, knobs 1 and 2
 *   72..187   the scene (redrawn ~20 times a second)
 *   188..239  knobs 3 and 4
 * Everything here is integer: Q8 fractions (256 = 1), angles in 1/256 of a turn, NT_SIN in Q12. */
#define NT_BG RGB(7, 6, 12)
#define NT_PINK RGB(255, 95, 184)
#define NT_CYAN RGB(63, 227, 208)
#define NT_VIOL RGB(165, 139, 255)
#define NT_YELL RGB(255, 210, 63)
#define NT_WHITE RGB(237, 235, 245)
#define NT_DIMT RGB(142, 137, 168)
#define NT_DARK RGB(94, 90, 117)
#define NT_WARM RGB(255, 243, 196)
#define NT_CORE RGB(255, 198, 230)
static const uint16_t NT_K[4] = {NT_PINK, NT_CYAN, NT_VIOL, NT_YELL};
static const int16_t NT_SIN[256] = {
    0, 101, 201, 301, 401, 501, 601, 700, 799, 897, 995, 1092, 1189, 1285, 1380, 1474,
    1567, 1660, 1751, 1842, 1931, 2019, 2106, 2191, 2276, 2359, 2440, 2520, 2598, 2675, 2751, 2824,
    2896, 2967, 3035, 3102, 3166, 3229, 3290, 3349, 3406, 3461, 3513, 3564, 3612, 3659, 3703, 3745,
    3784, 3822, 3857, 3889, 3920, 3948, 3973, 3996, 4017, 4036, 4052, 4065, 4076, 4085, 4091, 4095,
    4096, 4095, 4091, 4085, 4076, 4065, 4052, 4036, 4017, 3996, 3973, 3948, 3920, 3889, 3857, 3822,
    3784, 3745, 3703, 3659, 3612, 3564, 3513, 3461, 3406, 3349, 3290, 3229, 3166, 3102, 3035, 2967,
    2896, 2824, 2751, 2675, 2598, 2520, 2440, 2359, 2276, 2191, 2106, 2019, 1931, 1842, 1751, 1660,
    1567, 1474, 1380, 1285, 1189, 1092, 995, 897, 799, 700, 601, 501, 401, 301, 201, 101,
    0, -101, -201, -301, -401, -501, -601, -700, -799, -897, -995, -1092, -1189, -1285, -1380, -1474,
    -1567, -1660, -1751, -1842, -1931, -2019, -2106, -2191, -2276, -2359, -2440, -2520, -2598, -2675, -2751, -2824,
    -2896, -2967, -3035, -3102, -3166, -3229, -3290, -3349, -3406, -3461, -3513, -3564, -3612, -3659, -3703, -3745,
    -3784, -3822, -3857, -3889, -3920, -3948, -3973, -3996, -4017, -4036, -4052, -4065, -4076, -4085, -4091, -4095,
    -4096, -4095, -4091, -4085, -4076, -4065, -4052, -4036, -4017, -3996, -3973, -3948, -3920, -3889, -3857, -3822,
    -3784, -3745, -3703, -3659, -3612, -3564, -3513, -3461, -3406, -3349, -3290, -3229, -3166, -3102, -3035, -2967,
    -2896, -2824, -2751, -2675, -2598, -2520, -2440, -2359, -2276, -2191, -2106, -2019, -1931, -1842, -1751, -1660,
    -1567, -1474, -1380, -1285, -1189, -1092, -995, -897, -799, -700, -601, -501, -401, -301, -201, -101};
static const uint16_t NT_EXP[65] = {   /* 256 exp(-i / 8) */
    256, 226, 199, 176, 155, 137, 121, 107, 94, 83, 73, 65, 57, 50, 44, 39,
    35, 31, 27, 24, 21, 19, 16, 14, 13, 11, 10, 9, 8, 7, 6, 5,
    5, 4, 4, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1,
    1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0};
static const uint16_t NT_P2[16] = { 256, 267, 279, 292, 304, 318, 332, 347, 362, 378, 395, 412, 431, 450, 470, 490 };   /* 256 * 2^(i / 16) */

static inline int32_t nt_sin(int32_t a) { return NT_SIN[a & 255]; }
static inline int32_t nt_cos(int32_t a) { return NT_SIN[(a + 64) & 255]; }
static inline int32_t nt_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t nt_abs(int32_t v) { return v < 0 ? -v : v; }
static inline int32_t nt_mod(int32_t a, int32_t m) { a %= m; return a < 0 ? a + m : a; }

/* 256 exp(-x / 256), x >= 0 */
static int32_t nt_exp(int32_t x)
{
    int32_t i, f;
    if (x <= 0) return 256;
    if (x >= 64 * 32) return 0;
    i = x >> 5; f = x & 31;
    return NT_EXP[i] + (((int32_t)NT_EXP[i + 1] - NT_EXP[i]) * f >> 5);
}

/* 256 * 2^(x / 256), 0 <= x < 16 * 256 */
static int32_t nt_pow2(int32_t x)
{
    int32_t n = x >> 8, i = (x >> 4) & 15;
    return (int32_t)NT_P2[i] << n;
}

/* the phase after ms at hz100 / 100 Hz, in 1/256 turn (wraps after 65536 turns; no 64-bit division on the chip) */
static int32_t nt_turns(uint32_t ms, int32_t hz100)
{
    uint32_t r = (uint32_t)hz100 * 65536u / 100u, q = (ms / 1000u) * r + (ms % 1000u) * r / 1000u;
    return (int32_t)(q >> 8);
}

static uint32_t nt_rnd(uint32_t s)         /* 0..255 from a seed */
{
    s *= 0x9E3779B1u; s ^= s >> 15; s *= 0x85EBCA77u; s ^= s >> 13;
    return s & 255u;
}

static int32_t nt_isqrt(int32_t v)
{
    int32_t r = 0, b = 1 << 14;
    if (v <= 0) return 0;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

/* asin of a Q12 value, in 1/256 turn (-64..64) */
static int32_t nt_asin(int32_t v)
{
    int32_t a = 0, s = v < 0 ? -1 : 1;
    v = nt_abs(v);
    while (a < 64 && NT_SIN[a] < v) a++;
    return s * a;
}

static uint16_t nt_mix(uint16_t a, uint16_t b, int32_t t)
{
    uint32_t u = (uint32_t)nt_clamp(t, 0, 256);
    uint32_t r = ((a >> 11) * (256u - u) + (b >> 11) * u) >> 8;
    uint32_t g = (((a >> 5) & 63u) * (256u - u) + ((b >> 5) & 63u) * u) >> 8;
    uint32_t bl = ((a & 31u) * (256u - u) + (b & 31u) * u) >> 8;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static inline uint16_t nt_a(uint16_t c, int32_t a) { return nt_mix(NT_BG, c, a); }

static inline uint16_t nt_get(int32_t x, int32_t y)
{
    y += cv_oy;
    if ((uint32_t)x < cv_w && (uint32_t)y < cv_h)
        return swap16(cv_px[(uint32_t)y * cv_w + (uint32_t)x]);
    return NT_BG;
}

/* a filled polygon (scanline, even-odd), blended at a over what is there */
static void nt_fill(const int32_t *xy, uint32_t n, uint16_t c, int32_t a)
{
    int32_t ymin = 9999, ymax = -9999, y, xs[16], top = -cv_oy, bot = (int32_t)cv_h - 1 - cv_oy;
    uint32_t i, m, j;
    if (n < 3u || n > 16u || a <= 0) return;
    for (i = 0; i < n; i++) { if (xy[2 * i + 1] < ymin) ymin = xy[2 * i + 1]; if (xy[2 * i + 1] > ymax) ymax = xy[2 * i + 1]; }
    if (ymin < top) ymin = top;
    if (ymax > bot) ymax = bot;
    for (y = ymin; y <= ymax; y++) {
        m = 0;
        for (i = 0; i < n; i++) {
            int32_t x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * ((i + 1) % n)], y1 = xy[2 * ((i + 1) % n) + 1];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) xs[m++] = x0 + (y - y0) * (x1 - x0) / (y1 - y0);
        }
        for (i = 1; i < m; i++) for (j = i; j > 0 && xs[j - 1] > xs[j]; j--) { int32_t t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
        for (i = 0; i + 1 < m; i += 2) {
            int32_t x, x0 = nt_clamp(xs[i], 0, 239), x1 = nt_clamp(xs[i + 1], 0, 240);
            for (x = x0; x < x1; x++) cv_pset(x, y, a >= 256 ? c : nt_mix(nt_get(x, y), c, a));
        }
    }
}

static void nt_poly(const int32_t *xy, uint32_t n, int closed, uint16_t c)
{
    uint32_t i;
    for (i = 0; i + 1 < n; i++) cv_line(xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], c);
    if (closed && n > 2u) cv_line(xy[2 * n - 2], xy[2 * n - 1], xy[0], xy[1], c);
}

/* a quad: filled at fa (0: not filled), outlined in oc (0: not outlined) */
static void nt_quad(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy, int32_t dx, int32_t dy,
                    uint16_t fc, int32_t fa, uint16_t oc)
{
    int32_t q[8] = {ax, ay, bx, by, cx, cy, dx, dy};
    if (fa > 0) nt_fill(q, 4, fc, fa);
    if (oc) nt_poly(q, 4, 1, oc);
}

static void nt_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)   /* an outline */
{
    cv_line(x, y, x + w, y, c); cv_line(x + w, y, x + w, y + h, c);
    cv_line(x + w, y + h, x, y + h, c); cv_line(x, y + h, x, y, c);
}

static void nt_ellipse(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c)
{
    int32_t a, x0 = cx + rx, y0 = cy;
    for (a = 8; a <= 256; a += 8) {
        int32_t x1 = cx + (rx * nt_cos(a) + 2048) / 4096, y1 = cy + (ry * nt_sin(a) + 2048) / 4096;
        cv_line(x0, y0, x1, y1, c);
        x0 = x1; y0 = y1;
    }
}

static void nt_dot(int32_t cx, int32_t cy, int32_t r, uint16_t c)   /* a filled disc */
{
    int32_t x, y;
    for (y = -r; y <= r; y++) for (x = -r; x <= r; x++) if (x * x + y * y <= r * r + r) cv_pset(cx + x, cy + y, c);
}

/* a dashed line: on 2, off 2 */
static void nt_dash(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    int32_t n = nt_abs(x1 - x0) > nt_abs(y1 - y0) ? nt_abs(x1 - x0) : nt_abs(y1 - y0), i;
    for (i = 0; i <= n; i++) if ((i & 3) < 2) cv_pset(x0 + (x1 - x0) * i / (n ? n : 1), y0 + (y1 - y0) * i / (n ? n : 1), c);
}

/* a floor of parallelograms: front edge x0..x1 at y, rows receding by (dx, dy) */
static void nt_ofloor(int32_t x0, int32_t x1, int32_t y, int32_t rows, int32_t dx, int32_t dy, int32_t step, uint16_t c)
{
    int32_t i, x;
    for (i = 0; i <= rows; i++) cv_line(x0 + dx * i / rows, y + dy * i / rows, x1 + dx * i / rows, y + dy * i / rows, c);
    for (x = x0; x <= x1; x += step) cv_line(x, y, x + dx, y + dy, c);
}

/* the disco ball: r px, turning, its glints at fl (0..256) */
static void nt_ball(int32_t x, int32_t y, int32_t r, uint32_t t, int32_t fl)
{
    int32_t a = (int32_t)(t * 122u / 1000u), m = r * nt_abs(nt_cos(a)) / 4096, b = (int32_t)(t * 64u / 1000u), k;
    uint16_t c = NT_CYAN;
    nt_dot(x, y, r, NT_BG);
    nt_ellipse(x, y, r, r, c);
    nt_ellipse(x, y - r / 2, r * 7 / 8, r / 5 + 1, nt_a(c, 180));
    nt_ellipse(x, y, r, r / 4 + 1, nt_a(c, 180));
    nt_ellipse(x, y + r / 2, r * 7 / 8, r / 5 + 1, nt_a(c, 180));
    if (m > 0) nt_ellipse(x, y, m, r, nt_a(c, 180));
    for (k = 0; k < 4; k++) {
        int32_t g = b + k * 64, h = g + 32;
        cv_line(x + (r + 2) * nt_cos(g) / 4096, y + (r + 2) * nt_sin(g) / 4096, x + (r + 5) * nt_cos(g) / 4096, y + (r + 5) * nt_sin(g) / 4096, nt_a(NT_PINK, fl));
        cv_line(x + (r + 2) * nt_cos(h) / 4096, y + (r + 2) * nt_sin(h) / 4096, x + (r + 4) * nt_cos(h) / 4096, y + (r + 4) * nt_sin(h) / 4096, nt_a(NT_YELL, fl));
    }
    cv_pset(x - r / 3, y - r / 3, NT_WARM);
}

/* ---- the corners */
typedef struct { const char *label; const char *value; int32_t v, max, bip, present; } nt_knob_t;

/* a value's unit, drawn small after it: ms, s, Hz, %, OCT, st, c (only after a number) */
static uint32_t nt_unit_at(const char *s)
{
    static const char *const U[] = {" OCT", "ms", "Hz", "st", "%", "s", "c"};
    uint32_t n = 0, i, k;
    while (s[n]) n++;
    if (!n || !((s[0] >= '0' && s[0] <= '9') || s[0] == '+' || s[0] == '-' || s[0] == '.')) return n;
    for (i = 0; i < sizeof(U) / sizeof(U[0]); i++) {
        for (k = 0; U[i][k]; k++) ;
        if (k < n) {
            uint32_t j = 0;
            while (j < k && s[n - k + j] == U[i][j]) j++;
            if (j == k && s[n - k - 1] >= '0' && s[n - k - 1] <= '9') return n - k;
        }
    }
    return n;
}

static void nt_ring(int32_t cx, int32_t cy, const nt_knob_t *k, uint16_t c)   /* the knob's position, small */
{
    int32_t f = k->max ? nt_clamp(k->v * 256 / k->max, 0, 256) : 0, a, a1 = 96 + 192 * f / 256, x0, y0, x1, y1, r = 5;
    nt_ellipse(cx, cy, r, r, nt_a(c, 72));
    x0 = cx + r * nt_cos(96) / 4096; y0 = cy + r * nt_sin(96) / 4096;
    for (a = 104; a <= a1 + 7; a += 8) {
        int32_t aa = a > a1 ? a1 : a;
        x1 = cx + (r * nt_cos(aa) + 2048) / 4096; y1 = cy + (r * nt_sin(aa) + 2048) / 4096;
        cv_line(x0, y0, x1, y1, c); cv_line(x0 + 1, y0, x1 + 1, y1, c);
        x0 = x1; y0 = y1;
    }
}

/* knob i (0..3) in its corner, in screen coordinates (the strip's cv_oy set by the caller) */
static void nt_readout(uint32_t i, const nt_knob_t *k)
{
    char num[16], unit[8];
    uint32_t n, u, j;
    int32_t right = i & 1u, y = i < 2u ? 22 : 188, lw, vw, uw, x;
    uint16_t c = NT_K[i & 3u];
    if (!k->present || !k->label) return;
    u = nt_unit_at(k->value);
    for (n = 0; n < u && n < 15u; n++) num[n] = k->value[n];
    num[n] = 0;
    for (j = 0; k->value[u + j] && j < 7u; j++) unit[j] = k->value[u + j];
    unit[j] = 0;
    if (unit[0] == ' ') { for (j = 0; unit[j]; j++) unit[j] = unit[j + 1]; }
    lw = text_w(&FONT_S, k->label);
    vw = text_w(&FONT_L, num);
    uw = unit[0] ? text_w(&FONT_S, unit) + 2 : 0;
    x = right ? 234 - lw : 20;
    nt_ring(x - 9, y + 8, k, c);
    cv_text(x, y, &FONT_S, k->label, c);
    x = right ? 234 - vw - uw : 6;
    x = cv_text(x, y + 17, &FONT_L, num, c);
    if (unit[0]) cv_text(x + 2, y + 31, &FONT_S, unit, c);
}

static void nt_top(const char *title, const char *right, int32_t bat, const nt_knob_t *k)
{
    int32_t rx = 234;
    cv_begin(240, 72, NT_BG);
    cv_oy = 0;
    cv_text(6, 2, &FONT_S, title, NT_WHITE);
    if (bat >= 0) {                             /* the battery: a cell with up to three bars */
        uint16_t bc = bat ? NT_DIMT : NT_PINK;
        int32_t i;
        nt_rect(216, 5, 16, 8, bc);
        cv_rect(233, 7, 2, 5, bc);
        for (i = 0; i < bat && i < 3; i++) cv_rect(218 + 5 * i, 7, 4, 5, bat == 1 ? NT_YELL : NT_WHITE);
        rx = 210;
    }
    cv_text(rx - text_w(&FONT_S, right), 2, &FONT_S, right, NT_DIMT);
    nt_readout(0, &k[0]);
    nt_readout(1, &k[1]);
    cv_blit(0, 0);
}

static void nt_bottom(const nt_knob_t *k)
{
    cv_begin(240, 52, NT_BG);
    cv_oy = -188;
    nt_readout(2, &k[2]);
    nt_readout(3, &k[3]);
    cv_oy = 0;
    cv_blit(0, 188);
}

/* ---- the scenes: v[0..3] the four knobs' raw values, t the clock in ms */
enum { NT_GRID, NT_PERFORM, NT_OSC, NT_OSC2, NT_FILTER, NT_FENV, NT_AENV, NT_BENDER, NT_LFO, NT_ARP, NT_CHORUS, NT_DELAY, NT_NSCENE };

static void sc_grid(const int32_t *v, uint32_t t)   /* the pages without a drawing of their own: the road at night */
{
    int32_t i;
    (void)v;
    for (i = -200; i <= 440; i += 40) cv_line(120, 96, i, 187, nt_a(NT_VIOL, 90));
    for (i = 0; i < 16; i++) {
        int32_t z = 77 + nt_mod(i * 96 - (int32_t)(t * 300u / 1000u), 1536), y = 96 + 30 * 256 / z;
        if (y < 187) cv_line(0, y, 239, y, nt_a(NT_VIOL, nt_clamp((1536 - z) * 256 / 1200, 0, 200)));
    }
    cv_line(0, 96, 239, 96, nt_a(NT_PINK, 200));
}

static void sc_perform(const int32_t *v, uint32_t t)   /* the headlights: CUTOFF how far they reach */
{
    int32_t i, env = nt_exp((int32_t)(t % 1000u) * 32 / 25), c, zc = 614, zr, yr, bw, r, f, f2;
    uint32_t s = 4;
    int32_t x = 63;
    while (x < 177) {                           /* the city on the horizon */
        int32_t w = 5 + 2 * (int32_t)((s = s * 1103515245u + 12345u) >> 16 & 3u) % 6, h;
        s = s * 1103515245u + 12345u; h = 3 + (int32_t)(s >> 16 & 3u) * 3;
        if (nt_abs(x + w / 2 - 120) > 7) { uint16_t sc = nt_a(NT_VIOL, 115); cv_line(x, 84, x, 84 - h, sc); cv_line(x, 84 - h, x + w, 84 - h, sc); cv_line(x + w, 84 - h, x + w, 84, sc); }
        x += w + 1;
    }
    c = nt_clamp(v[0] * 256 / 127 + (v[2] - 64) * 4 * 154 / 256 * env / 256, 0, 256);
    zr = zc - c * 358 / 256;
    cv_line(0, 84, 239, 84, nt_a(NT_VIOL, 180));
    cv_line(120, 84, 15, 186, NT_VIOL); cv_line(120, 84, 225, 186, NT_VIOL);
    cv_line(120, 84, 67, 186, nt_a(NT_VIOL, 90)); cv_line(120, 84, 172, 186, nt_a(NT_VIOL, 90));
    for (i = 0; i < 14; i++) {                  /* the road comes on */
        int32_t z = 218 + nt_mod(i * 115 - (int32_t)(t * 384u / 1000u), 1613), y = 84 + 102 * 256 / z, hw, lit;
        if (y > 186) continue;
        hw = (y - 84) * 105 / 102;
        lit = z <= zc && z >= zr - 3;
        cv_line(120 - hw, y, 120 + hw, y, lit ? nt_a(NT_YELL, 230) : nt_a(NT_VIOL, 100 * nt_clamp((1792 - z) * 256 / 640, 0, 256) / 256));
    }
    f = 26 + 218 * v[3] / 127; f2 = f * 5 / 4 > 256 ? 256 : f * 5 / 4;   /* RELEASE: the trails */
    for (i = 0; i < 2; i++) {
        int32_t sx = i ? 137 : 103, sy = 115;
        cv_line(sx, sy, sx + (120 - sx) * f2 / 256, sy + (84 - sy) * f2 / 256, nt_a(NT_PINK, 77));
        cv_line(sx, sy, sx + (120 - sx) * f / 256, sy + (84 - sy) * f / 256, nt_a(NT_PINK, 210));
    }
    yr = 84 + 102 * 256 / zr;
    bw = (yr - 84) * 105 / 102 * 217 / 256; if (bw < 17) bw = 17;
    nt_quad(103, 126, 137, 126, 120 + bw, yr, 120 - bw, yr, NT_YELL, 20 + 36 * c / 256, nt_a(NT_YELL, 140));
    nt_quad(100, 126, 102, 116, 138, 116, 140, 126, NT_BG, 256, NT_WHITE);   /* the car, coming */
    cv_line(105, 116, 108, 108, NT_WHITE); cv_line(108, 108, 132, 108, NT_WHITE); cv_line(132, 108, 135, 116, NT_WHITE);
    cv_line(108, 108, 120, 116, NT_WHITE); cv_line(120, 116, 132, 108, NT_WHITE);
    nt_rect(102, 126, 6, 4, NT_WHITE); nt_rect(132, 126, 6, 4, NT_WHITE);
    nt_rect(116, 122, 8, 3, NT_DIMT);
    r = v[1] * 256 / 127;                       /* RESO: the stars on the lamps */
    for (i = 0; i < 2; i++) {
        int32_t hx = i ? 134 : 106, hy = 121, L = 2 + r * 11 / 256, d = L * 154 / 256;
        if (r > 13) nt_ellipse(hx, hy, 2 + r * 6 / 256, 2 + r * 6 / 256, nt_a(NT_PINK, r * 205 / 256));
        cv_line(hx - L, hy, hx + L, hy, NT_WARM); cv_line(hx, hy - L, hx, hy + L, NT_WARM);
        cv_line(hx - d, hy - d, hx + d, hy + d, NT_WARM); cv_line(hx - d, hy + d, hx + d, hy - d, NT_WARM);
        nt_dot(hx, hy, 2, NT_WARM);
    }
}

/* OSC: a neon sign bent into the wave. WAVE its shape, PW the pulse, LEVEL its light, NOISE (OSC 1) a faulty tube */
static void sc_osc(const int32_t *v, uint32_t t, int has_noise)
{
    int32_t pts[64], np = 0, X0 = 54, W = 44, TOP = 102, BOT = 138, H = 36, c, w = v[0], pw = 13 + v[1] * 230 / 127;
    int32_t L = v[2] * 256 / 127, n = has_noise ? v[3] * 256 / 127 : 0, on, i, k, refl[64];
    uint32_t seed = t / 71u;
    static const int8_t OFF[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-2, 0}, {2, 0}, {0, -2}, {0, 2}};
    cv_line(70, 70, 70, 84, NT_DIMT); cv_line(179, 70, 179, 84, NT_DIMT); cv_line(64, 70, 185, 70, NT_DIMT);
    nt_quad(198, 88, 207, 82, 207, 146, 198, 152, NT_BG, 256, nt_a(NT_VIOL, 200));
    nt_quad(42, 88, 51, 82, 207, 82, 198, 88, NT_BG, 256, nt_a(NT_VIOL, 200));
    nt_rect(42, 88, 156, 64, NT_VIOL);
    cv_line(46, 92, 48, 92, NT_VIOL); cv_line(192, 92, 194, 92, NT_VIOL); cv_line(46, 148, 48, 148, NT_VIOL); cv_line(192, 148, 194, 148, NT_VIOL);
    cv_line(20, 159, 220, 159, nt_a(NT_VIOL, 77)); cv_line(12, 169, 228, 169, nt_a(NT_VIOL, 77)); cv_line(4, 181, 236, 181, nt_a(NT_VIOL, 77));
#define NT_PT(px, py) do { pts[np++] = (px); pts[np++] = (py); } while (0)
    NT_PT(X0, w == 0 ? 120 : BOT);
    for (c = 0; c < 3; c++) {
        int32_t x = X0 + c * W, d = pw;
        if (w == 4) d += 72 * nt_sin((int32_t)(t * 128u / 1000u) + c * 84) / 4096;
        if (w == 5) d += 97 * nt_sin((int32_t)(t * 77u / 1000u) + c * 128) / 4096;
        d = nt_clamp(d, 15, 241);
        if (w == 0) NT_PT(x + W, 120);
        else if (w == 1) { NT_PT(x + W, TOP); NT_PT(x + W, BOT); }
        else if (w == 3) { int32_t yd = BOT - d * H / 512; NT_PT(x + d * W / 256, yd); NT_PT(x + d * W / 256, yd - H / 2); NT_PT(x + W, TOP); NT_PT(x + W, BOT); }
        else { NT_PT(x, TOP); NT_PT(x + d * W / 256, TOP); NT_PT(x + d * W / 256, BOT); NT_PT(x + W, BOT); }
    }
#undef NT_PT
    np /= 2;
    on = w == 0 ? 0 : (n > 0 && (int32_t)nt_rnd(seed) < n / 2) ? L * 77 / 256 : L;
    for (i = 0; i < np; i++) { refl[2 * i] = pts[2 * i]; refl[2 * i + 1] = 159 + (BOT - pts[2 * i + 1]) * 115 / 256; }
    if (on) nt_poly(refl, (uint32_t)np, 0, nt_a(NT_PINK, 56 * on / 256));
    if (w == 0) { for (i = 0; i + 1 < np; i++) nt_dash(pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], NT_DARK); return; }
    for (k = 7; k >= 0; k--) {                  /* the glow, then the tube */
        int32_t q[64];
        for (i = 0; i < np; i++) { q[2 * i] = pts[2 * i] + OFF[k][0]; q[2 * i + 1] = pts[2 * i + 1] + OFF[k][1]; }
        nt_poly(q, (uint32_t)np, 0, nt_a(NT_PINK, (k >= 4 ? 40 : 110) * on / 256));
    }
    nt_poly(pts, (uint32_t)np, 0, nt_a(NT_CORE, 77 + 179 * on / 256));
    if (n > 0) {
        int32_t m = n * 7 / 256;
        for (i = 0; i < m; i++) {
            int32_t p, a;
            if ((int32_t)nt_rnd(seed * 7u + (uint32_t)i) > 128 + n * 102 / 256) continue;
            p = 1 + (int32_t)(nt_rnd(seed * 3u + (uint32_t)i) * (uint32_t)(np - 1) / 256u);
            a = (int32_t)nt_rnd(seed * 5u + (uint32_t)i);
            cv_line(pts[2 * p] + 3 * nt_cos(a) / 4096, pts[2 * p + 1] + 3 * nt_sin(a) / 4096, pts[2 * p] + 6 * nt_cos(a) / 4096, pts[2 * p + 1] + 6 * nt_sin(a) / 4096, NT_WARM);
        }
    }
}

/* FILTER: a tower with two lifts that cannot pass; the lit windows between them are what goes through */
static void sc_filter(const int32_t *v, uint32_t t)
{
    static const int8_t NOTES[6] = {0, 5, 7, 12, 7, 5};
    int32_t nt = NOTES[(t / 500u) % 6u], env = nt_exp((int32_t)(t % 500u) * 1792 / 1000), ea = (v[1] - 64) * 4;
    int32_t kt = v[2] * nt * 77 / (127 * 12), lp = 148 + ea * env / 256 * 82 / 256 + kt, hp = 51 + kt, ty = v[3];
    int32_t showLP = 1, showHP = 1, slope, r = v[0] * 256 / 127, i, y, ly, hy, cab;
    nt_ofloor(70, 165, 186, 5, 30, -20, 10, nt_a(NT_VIOL, 115));
    nt_quad(142, 52, 156, 43, 156, 172, 142, 181, NT_BG, 256, NT_VIOL);
    nt_quad(98, 52, 112, 43, 156, 43, 142, 52, NT_BG, 256, NT_VIOL);
    for (y = 61; y < 181; y += 8) cv_line(142, y, 156, y - 9, nt_a(NT_VIOL, 90));
    nt_quad(98, 52, 142, 52, 142, 181, 98, 181, NT_BG, 256, NT_VIOL);
    cv_line(123, 47, 127, 35, NT_VIOL); cv_line(127, 35, 131, 47, NT_VIOL); cv_line(127, 35, 127, 28, NT_VIOL);
    nt_dot(127, 27, 1, NT_PINK);
    if (ty == 0 || ty == 4 || ty == 5) showHP = 0;
    if (ty == 1) { showLP = 0; hp = lp - 64; }
    if (ty == 2 || ty == 3) { int32_t m = lp - 26; hp = m - 23; lp = m + 23; }
    if (ty == 6 && hp > lp - 31) hp = lp - 31;
    lp = nt_clamp(lp, 20, 248); hp = nt_clamp(hp, 8, 230);
    slope = ty == 0 ? 41 : ty == 5 ? 28 : 15;
    for (i = 0; i < 14; i++) {
        int32_t yc = 63 + i * 8 + 2, p = (172 - yc) * 256 / 107, g, below, above, edge, res, x;
        below = p <= lp ? 256 : nt_clamp(256 - (p - lp) * 256 / slope, 0, 256);
        above = p >= hp ? 256 : nt_clamp(256 - (hp - p) * 256 / slope, 0, 256);
        if (ty == 1) g = above;
        else if (ty == 3) g = (p > hp && p < lp) ? 256 - (below < above ? below : above) : 256;
        else if (showHP) g = below < above ? below : above;
        else g = below;
        edge = nt_abs(p - (showLP ? lp : hp));
        res = r > 13 && edge < 18 && ty != 3;
        for (x = 103; x <= 130; x += 9) cv_rect(x, 63 + i * 8, 6, 4, res ? nt_a(NT_PINK, 128 + r / 2) : nt_a(NT_YELL, 20 + 205 * g / 256));
    }
    ly = 172 - lp * 107 / 256 - 7; hy = 172 - hp * 107 / 256 - 7;
    cab = showLP ? ly : hy;
    cv_line(120, 52, 120, cab, nt_a(NT_WHITE, 150));
    if (r > 13) { nt_rect(101, cab - 3, 38, 20, nt_a(NT_PINK, r * 205 / 256)); if (r > 128) nt_rect(100, cab - 4, 40, 22, nt_a(NT_PINK, r / 2)); }
    nt_quad(104, ly, 136, ly, 136, ly + 14, 104, ly + 14, NT_BG, 256, nt_a(NT_PINK, showLP ? 256 : 40));
    nt_quad(104, hy, 136, hy, 136, hy + 14, 104, hy + 14, NT_BG, 256, nt_a(NT_CYAN, showHP ? 256 : 40));
    cv_text(78, ly - 1, &FONT_S, "LP", nt_a(NT_PINK, showLP ? 256 : 40));
    cv_text(78, hy - 1, &FONT_S, "HP", nt_a(NT_CYAN, showHP ? 256 : 40));
}

/* ADSR in Q8 along u = 0..256: A D, a held sustain, R */
static int32_t nt_env(const int32_t *v, int32_t u)
{
    int32_t a = 15 + v[0] * 256 / 127, d = 15 + v[1] * 256 / 127, h = 205, r = 15 + v[3] * 256 / 127, s = v[2] * 256 / 127;
    int32_t T = a + d + h + r, x = u * T / 256;
    if (x < a) return x * 256 / a;
    if (x < a + d) return 256 + (s - 256) * (x - a) / d;
    if (x < a + d + h) return s;
    return nt_clamp(s - s * (x - a - d - h) / r, 0, 256);
}

/* FILTER ENV: a tunnel whose width is the envelope; the ball rides through it */
static void sc_fenv(const int32_t *v, uint32_t t)
{
    int32_t cx[22], cy[22], R[22], e[22], i, j, ph = (int32_t)(t % 3600u) * 256 / 3600, q[44];
    for (i = 0; i < 22; i++) {
        int32_t u = i * 256 / 21, sc = 256 - u * 56 / 256;
        e[i] = nt_env(v, u);
        cx[i] = 31 + u * 165 / 256; cy[i] = 131 - u * 17 / 256;
        R[i] = (8 * 256 + e[i] * 37) * sc / 65536;
    }
    cv_line(20, 176, 220, 176, nt_a(NT_VIOL, 90)); cv_line(35, 165, 235, 165, nt_a(NT_VIOL, 90));
    for (j = 0; j < 8; j++) {
        int32_t a = j * 32;
        for (i = 0; i < 22; i++) { q[2 * i] = cx[i] + R[i] * 82 / 256 * nt_cos(a) / 4096; q[2 * i + 1] = cy[i] + R[i] * nt_sin(a) / 4096; }
        nt_poly(q, 22, 0, nt_a(NT_VIOL, nt_sin(a) < -2048 ? 217 : 102));
    }
    for (i = 21; i >= 0; i--) {
        int32_t cur = nt_abs(i * 256 / 21 - ph) < 7;
        nt_ellipse(cx[i], cy[i], R[i] * 82 / 256, R[i], cur ? NT_PINK : nt_a(NT_VIOL, 77 + 153 * e[i] / 256));
    }
    for (i = 0; i < 22; i++) { q[2 * i] = cx[i]; q[2 * i + 1] = cy[i] + (R[i] * 200 / 256 > 4 ? R[i] * 200 / 256 : 4); }
    nt_poly(q, 22, 0, nt_a(NT_VIOL, 180));
    {
        int32_t fi = ph * 21, i0 = fi / 256, i1 = i0 < 21 ? i0 + 1 : 21, f = fi & 255, bx, by, rr, sc = 256 - ph * 56 / 256, br;
        bx = cx[i0] + (cx[i1] - cx[i0]) * f / 256; by = cy[i0] + (cy[i1] - cy[i0]) * f / 256;
        rr = R[i0] + (R[i1] - R[i0]) * f / 256;
        br = 4 + 2 * sc / 256;
        nt_ball(bx, by + (rr * 200 / 256 > 4 ? rr * 200 / 256 : 4) - br, br, t, 140 + 116 * nt_abs(nt_sin((int32_t)(t / 8u))) / 4096);
    }
}

/* AMP ENV: the envelope is a viaduct; the ball runs over it at every note */
static void sc_aenv(const int32_t *v, uint32_t t)
{
    int32_t G = 165, TOP = 91, DX = 11, DY = -8, x0 = 28, wa = 4 + v[0] * 46 / 127, wd = 4 + v[1] * 46 / 127, ws = 35, wr = 4 + v[3] * 46 / 127;
    int32_t sum = wa + wd + ws + wr, ys = G - v[2] * (G - TOP) / 127, xs[5], P[10], i, x, ph, bx, by;
    if (sum > 176) { wa = wa * 176 / sum; wd = wd * 176 / sum; ws = ws * 176 / sum; wr = wr * 176 / sum; }
    xs[0] = x0; xs[1] = x0 + wa; xs[2] = xs[1] + wd; xs[3] = xs[2] + ws; xs[4] = xs[3] + wr;
    P[0] = xs[0]; P[1] = G; P[2] = xs[1]; P[3] = TOP; P[4] = xs[2]; P[5] = ys; P[6] = xs[3]; P[7] = ys; P[8] = xs[4]; P[9] = G;
#define NT_YAT(xx, out) do { int32_t s_, xq_ = (xx); out = G; for (s_ = 0; s_ < 4; s_++) if (xq_ <= P[2 * s_ + 2]) { int32_t dx_ = P[2 * s_ + 2] - P[2 * s_]; out = P[2 * s_ + 1] + (dx_ ? (P[2 * s_ + 3] - P[2 * s_ + 1]) * (xq_ - P[2 * s_]) / dx_ : 0); break; } } while (0)
    cv_line(20, 165, 220, 165, nt_a(NT_VIOL, 115)); cv_line(31, 157, 231, 157, nt_a(NT_VIOL, 115));
    for (x = 20; x <= 220; x += 15) cv_line(x, 165, x + 11, 157, nt_a(NT_VIOL, 90));
    for (i = 0; i < 4; i++) nt_quad(P[2 * i], P[2 * i + 1], P[2 * i + 2], P[2 * i + 3], P[2 * i + 2] + DX, P[2 * i + 3] + DY, P[2 * i] + DX, P[2 * i + 1] + DY, NT_VIOL, 20, 0);
    for (x = x0 + 6; x < xs[4] - 2; x += 12) { int32_t y; NT_YAT(x, y); if (G - y > 3) { cv_line(x, y, x, G, nt_a(NT_VIOL, 140)); cv_line(x + DX, y + DY, x + DX, G + DY, nt_a(NT_VIOL, 140)); } }
    for (i = 0; i < 4; i++) cv_line(P[2 * i] + DX, P[2 * i + 1] + DY, P[2 * i + 2] + DX, P[2 * i + 3] + DY, nt_a(NT_VIOL, 180));
    for (x = x0; x <= xs[4]; x += 8) { int32_t y; NT_YAT(x, y); cv_line(x, y, x + DX, y + DY, nt_a(NT_VIOL, 128)); }
    for (i = 0; i < 4; i++) { cv_line(P[2 * i], P[2 * i + 1], P[2 * i + 2], P[2 * i + 3], NT_PINK); cv_line(P[2 * i], P[2 * i + 1] + 1, P[2 * i + 2], P[2 * i + 3] + 1, NT_PINK); }
    ph = (int32_t)(t % 3200u) * 256 / 3200;
    bx = x0 + ph * (xs[4] - x0) / 256; NT_YAT(bx, by);
    nt_dash(bx + DX / 2, by + DY / 2, bx + DX / 2, G + DY / 2, nt_a(NT_YELL, 200));
    nt_ball(bx + DX / 2, by + DY / 2 - 6, 6, t, 140 + 116 * nt_abs(nt_sin((int32_t)(t / 8u))) / 4096);
#undef NT_YAT
}

/* BENDER +: the note comes down a ramp (BENDER), REPEAT flashes the ball, TV makes it bounce */
static void sc_bender(const int32_t *v, uint32_t t)
{
    int32_t G = 160, DX = 11, DY = -8, X0 = 30, X1 = 215, XL = 100, h = v[0] * 65 / 127, P[80], n = 0, x, i, ph, bx, by, b;
    int32_t hz = nt_pow2(v[2] * 1957 / 127) * 10 / 256, amp = v[3] * 896 / 127, rate10 = 10 + v[1] * 140 / 127, sp = (X1 - X0) * 1000 / 3400;
#define NT_YR(xx) ((xx) >= XL ? G : G - h * (((XL - (xx)) * 256 / (XL - X0)) * ((XL - (xx)) * 256 / (XL - X0)) / 256 * nt_isqrt(((XL - (xx)) * 256 / (XL - X0)) * 256) / 256) / 256)
#define NT_BOUNCE(xx) ((xx) < XL ? 0 : amp * nt_clamp(((xx) - XL) * 256 / 30, 0, 256) / 256 * nt_sin(hz * ((xx) - XL) * 256 / (100 * sp)) / 4096 / 256)
    if (hz > 600) hz = 600;
    for (x = X0; x <= X1 && n < 78; x += 5) { P[n++] = x; P[n++] = NT_YR(x); }
    n /= 2;
    cv_line(20, 168, 220, 168, nt_a(NT_VIOL, 100)); cv_line(33, 158, 233, 158, nt_a(NT_VIOL, 100));
    for (x = 20; x <= 220; x += 15) cv_line(x, 168, x + 13, 158, nt_a(NT_VIOL, 77));
    for (i = 0; i + 1 < n; i++) nt_quad(P[2 * i], P[2 * i + 1], P[2 * i + 2], P[2 * i + 3], P[2 * i + 2] + DX, P[2 * i + 3] + DY, P[2 * i] + DX, P[2 * i + 1] + DY, NT_VIOL, 20, 0);
    for (x = X0 + 5; x < XL; x += 13) { int32_t y = NT_YR(x); if (G - y > 4) { cv_line(x, y, x, G + 8, nt_a(NT_VIOL, 140)); cv_line(x + DX, y + DY, x + DX, G + DY + 8, nt_a(NT_VIOL, 140)); } }
    for (i = 0; i + 1 < n; i++) cv_line(P[2 * i] + DX, P[2 * i + 1] + DY, P[2 * i + 2] + DX, P[2 * i + 3] + DY, nt_a(NT_VIOL, 180));
    for (i = 0; i + 1 < n; i++) { cv_line(P[2 * i], P[2 * i + 1], P[2 * i + 2], P[2 * i + 3], NT_VIOL); cv_line(P[2 * i], P[2 * i + 1] + 1, P[2 * i + 2], P[2 * i + 3] + 1, NT_VIOL); }
    ph = (int32_t)(t % 3400u); bx = X0 + ph * (X1 - X0) / 3400; by = NT_YR(bx);
    if (v[1] > 0) {
        int32_t d = sp * 10 / rate10; if (d < 6) d = 6;
        for (x = X0 + d; x < X1; x += d) { int32_t y = NT_YR(x) + DY / 2; cv_line(x + DX / 2, y + 3, x + DX / 2, y + 6, nt_a(NT_CYAN, x <= bx ? 240 : 77)); }
    }
    {
        int32_t px = X0 + DX / 2, py = NT_YR(X0) + DY / 2 - 17;
        for (x = X0 + 2; x <= bx; x += 2) { int32_t qy = NT_YR(x) + DY / 2 - 17 + NT_BOUNCE(x); cv_line(px, py, x + DX / 2, qy, NT_PINK); cv_line(px, py + 1, x + DX / 2, qy + 1, NT_PINK); px = x + DX / 2; py = qy; }
    }
    b = NT_BOUNCE(bx);
    {
        int32_t blink = v[1] > 0 && nt_sin((int32_t)(t * (uint32_t)(rate10 > 80 ? 80 : rate10) * 256u / 10000u)) > 0;
        nt_ball(bx + DX / 2, by + DY / 2 - 6 - nt_abs(b) * 3 / 2, 6, t, v[1] == 0 ? 64 : blink ? 256 : 26);
    }
#undef NT_YR
#undef NT_BOUNCE
}

/* LFO: Q12 value of a shape at phase ph (Q8 turns) */
static int32_t nt_lfo(int32_t sh, int32_t ph)
{
    int32_t f = ph & 255, i = ph >> 8;
    if (sh == 0) return f < 128 ? -4096 + f * 64 : 12288 - f * 64;
    if (sh == 1) return 4096 - f * 32;
    if (sh == 2) return -4096 + f * 32;
    if (sh == 3) return f < 128 ? 4096 : -4096;
    if (sh == 4) return (int32_t)nt_rnd((uint32_t)i) * 32 - 4096;
    {
        int32_t a = (int32_t)nt_rnd((uint32_t)i) * 32 - 4096, b = (int32_t)nt_rnd((uint32_t)i + 1u) * 32 - 4096, u = (4096 - nt_cos(f / 2)) / 2;
        return a + (b - a) * u / 4096;
    }
}

/* the value (Q12, already faded in by DELAY) at time tau (ms), phase offset off (Q8) */
static int32_t nt_lfo_at(const int32_t *v, int32_t tau, int32_t off, int32_t *fade)
{
    int32_t fz = nt_pow2(v[1] * 2213 / 127) * 5 / 256, tn = nt_mod(tau, 2000), a, ph;
    if (fz > 300) fz = 300;
    a = nt_clamp((tn - v[2] * 1200 / 127) * 256 / 600, 0, 256);
    ph = nt_turns((uint32_t)(v[3] == 0 ? tn : tau), fz) + off;
    if (fade) *fade = a;
    return nt_lfo(v[0], ph) * a / 256;
}

/* LFO: a Ferris wheel. SHAPE how it turns, RATE how fast, DELAY how long it waits, PHASE: SYNC / FREE / SPREAD.
 * The pink cabin's height is the LFO, drawn on the right */
static void sc_lfo(const int32_t *v, uint32_t t)
{
    int32_t CX = 95, CY = 115, R = 40, a, val = nt_lfo_at(v, (int32_t)t, 0, &a), th = -nt_asin(val), j, i, q[82], rim;
    int32_t x0 = 0, y0 = 0, py;
    rim = 90 + 102 * a / 256;
    nt_ofloor(40, 160, 176, 3, 18, -13, 12, nt_a(NT_VIOL, 115));
    cv_line(95, 115, 74, 173, nt_a(NT_VIOL, 200)); cv_line(95, 115, 116, 173, nt_a(NT_VIOL, 200));
    cv_line(101, 110, 80, 168, nt_a(NT_VIOL, 200)); cv_line(101, 110, 122, 168, nt_a(NT_VIOL, 200));
    cv_line(74, 173, 80, 168, nt_a(NT_VIOL, 200)); cv_line(116, 173, 122, 168, nt_a(NT_VIOL, 200));
    nt_ellipse(101, 110, R, R, nt_a(NT_VIOL, rim));
    for (j = 0; j < 8; j++) {
        int32_t g = th + j * 32, ex = R * nt_cos(g) / 4096, ey = R * nt_sin(g) / 4096;
        cv_line(CX, CY, CX + ex, CY + ey, nt_a(NT_VIOL, rim));
        cv_line(CX + 6, CY - 5, CX + 6 + ex, CY - 5 + ey, nt_a(NT_VIOL, rim));
        cv_line(CX + ex, CY + ey, CX + 6 + ex, CY - 5 + ey, nt_a(NT_VIOL, rim));
    }
    nt_ellipse(CX, CY, R, R, NT_VIOL); nt_ellipse(CX, CY, R - 1, R - 1, NT_VIOL);
    nt_dot(CX, CY, 3, NT_BG); nt_ellipse(CX, CY, 3, 3, NT_VIOL);
    for (j = 0; j < 16; j++) {
        int32_t g = th + j * 16 + 8;
        cv_pset(CX + (R - 3) * nt_cos(g) / 4096, CY + (R - 3) * nt_sin(g) / 4096, nt_a(NT_YELL, 38 + 218 * a / 256 * (((j + (int32_t)(t / 166u)) & 1) ? 256 : 100) / 256));
    }
    for (j = 7; j >= 0; j--) {
        int32_t g = th + j * 32, x = CX + R * nt_cos(g) / 4096, y = CY + R * nt_sin(g) / 4096;
        cv_line(x, y, x, y + 2, j ? NT_CYAN : NT_PINK);
        nt_quad(x - 4, y + 2, x + 4, y + 2, x + 3, y + 8, x - 3, y + 8, j ? NT_BG : NT_PINK, j ? 256 : 90, j ? NT_CYAN : NT_PINK);
        if (!j) { x0 = x; y0 = y + 5; }
    }
    cv_line(148, 115, 226, 115, nt_a(NT_VIOL, 102)); cv_line(148, 80, 148, 150, nt_a(NT_VIOL, 102));
    if (v[3] == 2) for (j = 1; j < 3; j++) {
        for (i = 0; i <= 40; i++) { q[2 * i] = 148 + i * 78 / 40; q[2 * i + 1] = 115 - nt_lfo_at(v, (int32_t)t - i * 50, j * 85, 0) * 33 / 4096; }
        nt_poly(q, 41, 0, nt_a(NT_VIOL, 153));
    }
    for (i = 0; i <= 40; i++) { q[2 * i] = 148 + i * 78 / 40; q[2 * i + 1] = 115 - nt_lfo_at(v, (int32_t)t - i * 50, 0, 0) * 33 / 4096; }
    nt_poly(q, 41, 0, NT_PINK);
    for (i = 0; i <= 40; i++) q[2 * i + 1]++;
    nt_poly(q, 41, 0, NT_PINK);
    py = 115 - val * 33 / 4096;
    nt_dash(x0, y0, 148, py, nt_a(NT_PINK, 200));
    nt_dot(148, py, 2, NT_PINK);
}

/* ARP: an escalator, one floor an octave. MODE the light's way, DIV its speed, GATE how long a step stays lit */
static void sc_arp(const int32_t *v, uint32_t t)
{
    static const uint8_t DIVQ[7] = {1, 2, 3, 4, 6, 8, 12};
    static const uint8_t PLAYED[4] = {2, 0, 3, 1};
    int32_t oct = v[2] < 1 ? 1 : v[2] > 4 ? 4 : v[2], n = 4 * oct, X0 = 44, Y0 = 176, W8 = 134 * 256 / n, H8 = 80 * 256 / n, DX = 15, DY = -10;
    int32_t seq[32], len = 0, i, dur, pos, frac, cur, gate, on, q[70], m = 0;
#define NT_SX(i) (X0 + (i) * W8 / 256)
#define NT_SY(i) (Y0 - ((i) + 1) * H8 / 256)
    if (v[0] <= 1) for (i = 0; i < n; i++) seq[len++] = i;
    else if (v[0] == 2) for (i = n - 1; i >= 0; i--) seq[len++] = i;
    else if (v[0] == 3) { for (i = 0; i < n; i++) seq[len++] = i; for (i = n - 2; i > 0; i--) seq[len++] = i; }
    else if (v[0] == 4) for (i = 0; i < 16; i++) seq[len++] = (int32_t)(nt_rnd((uint32_t)i + 7u) * (uint32_t)n / 256u);
    else for (i = 0; i < oct; i++) { int32_t k; for (k = 0; k < 4; k++) seq[len++] = i * 4 + PLAYED[k]; }
    dur = 500 / DIVQ[nt_clamp(v[1], 0, 6)]; if (dur < 60) dur = 60;
    pos = (int32_t)(t / (uint32_t)dur); frac = (int32_t)(t % (uint32_t)dur) * 256 / dur;
    cur = seq[pos % len]; gate = 13 + v[3] * 243 / 127; on = v[0] != 0 && frac < gate;
    nt_ofloor(28, 165, 183, 3, 22, -14, 13, nt_a(NT_VIOL, 115));
    q[m++] = X0; q[m++] = Y0;
    for (i = 0; i < n; i++) { q[m++] = NT_SX(i); q[m++] = NT_SY(i); q[m++] = NT_SX(i + 1); q[m++] = NT_SY(i); }
    q[m++] = NT_SX(n); q[m++] = Y0;
    {   int32_t b[70], k; for (k = 0; k < m - 2; k += 2) { b[k] = q[k + 2] + DX; b[k + 1] = q[k + 3] + DY; } nt_poly(b, (uint32_t)(m - 4) / 2u, 0, nt_a(NT_VIOL, 140)); }
    for (i = 0; i < n; i++) {
        int32_t x = NT_SX(i), y = NT_SY(i), w = NT_SX(i + 1) - x, lit = on && i == cur;
        nt_quad(x, y, x + w, y, x + w + DX, y + DY, x + DX, y + DY, lit ? NT_PINK : NT_VIOL, lit ? 115 : 15,
                lit ? NT_PINK : (i % 4 == 0) ? NT_YELL : NT_VIOL);
    }
    nt_poly(q, (uint32_t)m / 2u, 1, NT_VIOL);
    cv_line(X0 - 2, Y0 - H8 / 256 - 14, NT_SX(n), Y0 - n * H8 / 256 - 14, NT_CYAN);
    cv_line(X0 - 2 + DX, Y0 - H8 / 256 - 14 + DY, NT_SX(n) + DX, Y0 - n * H8 / 256 - 14 + DY, NT_CYAN);
    for (i = 0; i < n; i += 2) cv_line(NT_SX(i) + (W8 / 512), NT_SY(i), NT_SX(i) + (W8 / 512), NT_SY(i) - 14, nt_a(NT_CYAN, 128));
    if (v[0] != 0) {
        int32_t x = NT_SX(cur) + W8 / 512 + DX / 2, y = NT_SY(cur) + DY / 2 - 4 - 3 * nt_sin(nt_clamp(frac * 2, 0, 256) / 2) / 4096;
        nt_dot(x, y, 3, on ? NT_PINK : nt_a(NT_PINK, 64));
        if (on) nt_ellipse(x, y, 6, 6, nt_a(NT_PINK, 128));
    }
#undef NT_SX
#undef NT_SY
}

/* CHORUS: spotlights sweeping, two (CHORUS) or three a third of a turn apart (ENSEMBLE) */
static void sc_chorus(const int32_t *v, uint32_t t)
{
    static const int16_t E3[3][3] = {{90, -24, 0}, {120, 0, 120}, {150, 24, 240}}, C2[2][3] = {{102, -14, 0}, {138, 14, 180}};
    int32_t ens = v[3] == 1, nl = ens ? 3 : 2, f100 = 10 + v[0] * 150 / 127, amp = v[1] * 22 / 127, mix = v[2] * 256 / 127, i, x;
    static const uint16_t *const COL = NT_K;
    for (x = 50; x <= 190; x += 14) cv_line(120 + (x - 120) * 72 / 72, 172, 120 + (x - 120) * 86 / 72, 186, nt_a(NT_VIOL, 102));
    cv_line(50, 175, 190, 175, nt_a(NT_VIOL, 90)); cv_line(46, 180, 194, 180, nt_a(NT_VIOL, 90)); cv_line(40, 186, 200, 186, nt_a(NT_VIOL, 90));
    for (i = 0; i < nl; i++) {
        const int16_t *L = ens ? E3[i] : C2[i];
        int32_t lx = L[0], deg = L[1] + amp * nt_sin(nt_turns(t, f100) + L[2] * 256 / 360) / 4096;
        int32_t au = deg * 256 / 360, tx = lx + 93 * nt_sin(au) / (nt_cos(au) ? nt_cos(au) : 1);
        uint16_t c = COL[i];
        nt_quad(lx - 3, 165, tx - 20, 78, tx + 20, 78, lx + 3, 165, c, 5 + 36 * mix / 256, nt_a(c, 51 + 179 * mix / 256));
        nt_ellipse(tx, 78, 20, 3, nt_a(c, 51 + 179 * mix / 256));
        nt_quad(lx + 5, 172, lx + 8, 169, lx + 8, 163, lx + 4, 165, NT_BG, 256, nt_a(c, 150));
        nt_quad(lx - 6, 172, lx - 4, 165, lx + 4, 165, lx + 6, 172, NT_BG, 256, c);
    }
    cv_line(64, 172, 176, 172, NT_VIOL); cv_line(64, 173, 176, 173, NT_VIOL);
}

/* DELAY: neon frames down a corridor, one an echo. TIME spaces them, FEEDBACK how many, TONE how fast they fade */
static void sc_delay(const int32_t *v, uint32_t t)
{
    static const uint16_t TMS[7] = {125, 167, 250, 375, 500, 750, 1000};
    int32_t T = TMS[nt_clamp(v[0], 0, 6)], fb = v[1] * 256 / 127, tone = v[2] * 256 / 127, mix = v[3] * 256 / 127;
    int32_t n = (fb * 10 + 128) / 256 + 1, dz = 56 + nt_clamp(v[0], 0, 6) * 230 / 6, tn = (int32_t)(t % 2400u), i;
    cv_line(65, 80, 120, 118, nt_a(NT_VIOL, 90)); cv_line(175, 80, 120, 118, nt_a(NT_VIOL, 90));
    cv_line(65, 156, 120, 118, nt_a(NT_VIOL, 90)); cv_line(175, 156, 120, 118, nt_a(NT_VIOL, 90));
    cv_line(30, 186, 120, 118, nt_a(NT_VIOL, 51)); cv_line(210, 186, 120, 118, nt_a(NT_VIOL, 51));
    cv_line(5, 165, 120, 118, nt_a(NT_VIOL, 51)); cv_line(235, 165, 120, 118, nt_a(NT_VIOL, 51));
    for (i = n; i >= 0; i--) {
        int32_t z = 256 + i * dz, s = 65536 / z, w = 110 * s / 256, h = 76 * s / 256, amp = 256, k, fl, a;
        uint16_t c;
        if (i) { amp = mix; for (k = 0; k < i; k++) amp = amp * (fb * 238 / 256) / 256; }
        fl = tn >= i * T ? nt_exp((tn - i * T) * 1536 / 1000) : 0;
        c = i == 0 ? NT_WHITE : nt_mix(NT_PINK, NT_DARK, nt_clamp((256 - tone) * i / 4, 0, 256));
        a = nt_clamp(31 + 115 * amp / 256 + fl * amp / 256, 0, 256);
        nt_rect(120 - w / 2, 118 - h / 2, w, h, nt_a(c, a));
        if (s > 150) nt_rect(120 - w / 2 + 1, 118 - h / 2 + 1, w - 2, h - 2, nt_a(c, a));
    }
}

static void nt_scene(uint32_t id, const int32_t *v, uint32_t t)
{
    cv_begin(240, 116, NT_BG);
    cv_oy = -72;
    switch (id) {
    case NT_PERFORM: sc_perform(v, t); break;
    case NT_OSC: sc_osc(v, t, 1); break;
    case NT_OSC2: sc_osc(v, t, 0); break;
    case NT_FILTER: sc_filter(v, t); break;
    case NT_FENV: sc_fenv(v, t); break;
    case NT_AENV: sc_aenv(v, t); break;
    case NT_BENDER: sc_bender(v, t); break;
    case NT_LFO: sc_lfo(v, t); break;
    case NT_ARP: sc_arp(v, t); break;
    case NT_CHORUS: sc_chorus(v, t); break;
    case NT_DELAY: sc_delay(v, t); break;
    default: sc_grid(v, t);
    }
    cv_oy = 0;
    cv_blit(0, 72);
}

/* ---- the boot: a night drive. The sun sets behind wireframe hills, the grid and the palms come on, the sign strikes */
static const int8_t NT_PALM[][2] = {   /* a palm at its own scale: the trunk, then five fronds (four points each) */
    {0, 39}, {-1, 31}, {0, 23}, {1, 15}, {0, 7}, {-1, 0},
    {-1, 0}, {-9, -3}, {-16, -1}, {-21, 7}, {-1, 0}, {-10, -7}, {-17, -8}, {-23, -4},
    {-1, 0}, {6, -6}, {13, -5}, {18, 1}, {-1, 0}, {7, -1}, {11, 4}, {13, 11}, {-1, 0}, {0, -6}, {-3, -10}, {-6, -13}};

static void nt_palm(int32_t bx, int32_t flip, int32_t s, uint16_t c)   /* base (bx, 170) at scale s (Q8), toward (120, 140) */
{
    int32_t q[12], i, k, f = flip ? -1 : 1;
#define NT_PX(dx) (120 + (bx + f * (dx) - 120) * s / 256)
#define NT_PY(dy) (140 + (131 + (dy) - 140) * s / 256)
    for (i = 0; i < 6; i++) { q[2 * i] = NT_PX(NT_PALM[i][0]); q[2 * i + 1] = NT_PY(NT_PALM[i][1]); }
    nt_poly(q, 6, 0, nt_a(NT_CYAN, c));
    for (k = 0; k < 5; k++) {
        for (i = 0; i < 4; i++) { q[2 * i] = NT_PX(NT_PALM[6 + k * 4 + i][0]); q[2 * i + 1] = NT_PY(NT_PALM[6 + k * 4 + i][1]); }
        nt_poly(q, 4, 0, nt_a(RGB(77, 240, 138), c));
    }
#undef NT_PX
#undef NT_PY
}

static void nt_boot_scene(uint32_t t, int32_t neon)
{
    static const uint16_t SUN[8] = {RGB(255, 210, 63), RGB(255, 192, 63), RGB(255, 166, 63), RGB(255, 138, 61), RGB(255, 115, 80), RGB(255, 102, 112), RGB(255, 95, 144), RGB(255, 95, 184)};
    static const int16_t ML[] = {0, 140, 15, 129, 29, 135, 46, 120, 62, 131, 75, 126, 88, 140}, MR[] = {152, 140, 165, 127, 178, 134, 196, 118, 210, 130, 224, 123, 240, 133};
    int32_t y, h = 5, gap = 1, i = 0, k, q[14];
    for (y = 99; y < 140; y += h + gap, h = h > 2 ? h - 1 : 2, gap++, i++) {   /* the sun, in stripes */
        int32_t yy;
        for (yy = y; yy < y + h && yy < 140; yy++) { int32_t d = 140 - yy, dx = nt_isqrt(42 * 42 - d * d); cv_line(120 - dx, yy, 120 + dx, yy, SUN[i < 7 ? i : 7]); }
    }
    for (k = 0; k < 14; k++) q[k] = ML[k];
    nt_poly(q, 7, 0, nt_a(NT_VIOL, 200));
    cv_line(15, 129, 29, 140, nt_a(NT_VIOL, 160)); cv_line(46, 120, 40, 140, nt_a(NT_VIOL, 160)); cv_line(46, 120, 56, 140, nt_a(NT_VIOL, 160));
    for (k = 0; k < 14; k++) q[k] = MR[k];
    nt_poly(q, 7, 0, nt_a(NT_VIOL, 200));
    cv_line(165, 127, 173, 140, nt_a(NT_VIOL, 160)); cv_line(196, 118, 190, 140, nt_a(NT_VIOL, 160)); cv_line(196, 118, 203, 140, nt_a(NT_VIOL, 160));
    for (k = -600; k <= 840; k += 60) cv_line(120, 140, k, 239, nt_a(NT_VIOL, 115));
    for (k = 0; k < 12; k++) {                  /* the grid comes on */
        int32_t z = 77 + nt_mod(k * 122 - (int32_t)(t * 307u / 1000u), 1459), yy = 140 + 30 * 256 / z;
        if (yy <= 239) cv_line(0, yy, 239, yy, nt_a(NT_VIOL, 230 * nt_clamp((1459 - z) * 256 / 1100, 0, 256) / 256));
    }
    cv_line(120, 140, 30, 239, NT_PINK); cv_line(120, 140, 210, 239, NT_PINK);
    for (k = 0; k < 6; k++) {
        int32_t z = 77 + nt_mod(k * 243 + 51 - (int32_t)(t * 307u / 1000u), 1459), y1 = 140 + 30 * 256 / z, y2 = 140 + 30 * 256 / (z + 77), w = 300 / z, a = nt_clamp((1536 - z) * 256 / 563, 0, 256);
        for (i = -w / 2; i <= w / 2; i++) cv_line(120 + i, y1 > 239 ? 239 : y1, 120 + i, y2, nt_a(NT_YELL, a));
    }
    cv_line(0, 140, 239, 140, NT_PINK);
    for (k = 3; k >= 0; k--) {                  /* the palms: far ones first */
        int32_t zl = 77 + nt_mod(k * 365 - (int32_t)(t * 307u / 1000u), 1459), zr = 77 + nt_mod(k * 365 + 182 - (int32_t)(t * 307u / 1000u), 1459);
        nt_palm(55, 0, 65536 / zl, nt_clamp((1536 - zl) * 256 / 563, 0, 256));
        nt_palm(185, 1, 65536 / zr, nt_clamp((1536 - zr) * 256 / 563, 0, 256));
    }
    {   /* the car, from behind */
        int32_t b = -(int32_t)((nt_abs(nt_sin((int32_t)(t * 367u / 1000u))) * 3) / 8192);
        nt_quad(88, 226 + b, 92, 212 + b, 148, 212 + b, 152, 226 + b, NT_BG, 256, NT_WHITE);
        nt_quad(100, 212 + b, 106, 202 + b, 134, 202 + b, 140, 212 + b, NT_BG, 256, 0);
        cv_line(100, 212 + b, 106, 202 + b, NT_WHITE); cv_line(106, 202 + b, 134, 202 + b, NT_WHITE); cv_line(134, 202 + b, 140, 212 + b, NT_WHITE);
        cv_line(120, 202 + b, 120, 212 + b, NT_WHITE);
        cv_rect(94, 216 + b, 12, 3, NT_PINK); cv_rect(134, 216 + b, 12, 3, NT_PINK);
        nt_rect(114, 217 + b, 12, 5, NT_DIMT);
        nt_rect(91, 226 + b, 11, 6, NT_WHITE); nt_rect(138, 226 + b, 11, 6, NT_WHITE);
    }
    {   /* the sign: a glow, then the tube */
        static const int8_t G[8][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        const char *s = "NOTTURNO";
        int32_t x = (240 - text_w(&FONT_L, s)) / 2;
        for (k = 0; k < 8; k++) cv_text(x + G[k][0], 20 + G[k][1], &FONT_L, s, nt_a(NT_PINK, (k < 4 ? 50 : 120) * neon / 256));
        cv_text(x, 20, &FONT_L, s, nt_a(NT_CORE, neon));
        s = "ITALO SYNTH  FM-1";
        cv_text((240 - text_w(&FONT_S, s)) / 2, 58, &FONT_S, s, RGB(185, 166, 255));
        s = "0.3  FROM OBERVAVE";
        cv_text((240 - text_w(&FONT_S, s)) / 2, 76, &FONT_S, s, NT_DIMT);
    }
}

/* one frame of the boot, the whole screen in two strips */
static void nt_boot_frame(uint32_t t)
{
    static const uint16_t STRIKE[12] = {0, 90, 20, 0, 200, 60, 30, 256, 180, 256, 256, 256};
    uint32_t f = t / 40u;
    int32_t neon = f < 12u ? STRIKE[f] : 256, s;
    for (s = 0; s < 2; s++) {
        cv_begin(240, 120, NT_BG);
        cv_oy = -120 * s;
        nt_boot_scene(t, neon);
        cv_oy = 0;
        cv_blit(0, (uint32_t)(120 * s));
    }
}
