/* SPDX-License-Identifier: GPL-3.0-only */
/* (NOTTURNO) osc_run_* (sixteen samples at once) against osc_step (one at a time): the same numbers to the bit, for saws,
 * pulses, both, X-MOD steps and hard-sync resets, mixed with blocks made by osc_step. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <complex.h>
#include "obv_dsp.h"
#define N 65536
static uint32_t R = 1;
static uint32_t rnd32(void) { R ^= R << 13; R ^= R >> 17; R ^= R << 5; return R; }
int main(void)
{
    uint32_t k, i, bad = 0, n = 0;
    osc_t a[2], b[2];
    memset(a, 0, sizeof a); memset(b, 0, sizeof b);
    for (k = 0; k < 400000u; k++) {
        uint32_t inc[2], pw[2], wv[2], fm[16], kind = rnd32() % 5u, x;
        int32_t oa[2][16], ob[2][16 + BL_N], rt[16], nv[16], na[16];
        for (x = 0; x < 2u; x++) { inc[x] = rnd32() >> (3u + rnd32() % 16u); pw[x] = rnd32(); wv[x] = rnd32() & 3u; }
        for (i = 0; i < 16u; i++) fm[i] = kind == 2u ? (inc[0] >> 1) + rnd32() % (inc[0] + 1u) : inc[0];
        for (i = 0; i < 16u; i++) {
            int32_t h0 = (wv[0] & 1u ? -65536 : 0) + (wv[0] & 2u ? -65536 : 0), h1 = (wv[1] & 1u ? -65536 : 0) + (wv[1] & 2u ? -65536 : 0), r = -1;
            uint32_t d = fm[i] >> 15;
            na[i] = a[1].prev;
            oa[0][i] = osc_step(&a[0], fm[i], d, pw[0], wv[0], h0, -1);
            if (kind == 3u && a[0].ph < fm[i] && d) r = (int32_t)(a[0].ph / d);
            oa[1][i] = osc_step(&a[1], inc[1], inc[1] >> 15, pw[1], wv[1], h1, r);
        }
        if (kind == 2u) { osc_run_any(&b[1], ob[1], inc[1], pw[1], wv[1], 0, 0, 0, nv); osc_run_any(&b[0], ob[0], inc[0], pw[0], wv[0], fm, 0, 0, 0); for (i = 0; i < 16u; i++) bad += nv[i] != na[i]; }
        else if (kind == 3u) { osc_run_any(&b[0], ob[0], inc[0], pw[0], wv[0], 0, 0, rt, 0); osc_run_any(&b[1], ob[1], inc[1], pw[1], wv[1], 0, rt, 0, 0); }
        else if (kind == 4u) for (x = 0; x < 2u; x++) for (i = 0; i < 16u; i++) ob[x][i] = osc_step(&b[x], inc[x], inc[x] >> 15, pw[x], wv[x], (wv[x] & 1u ? -65536 : 0) + (wv[x] & 2u ? -65536 : 0), -1);
        else for (x = 0; x < 2u; x++) osc_run(&b[x], ob[x], inc[x], pw[x], wv[x]);
        for (x = 0; x < 2u; x++) { for (i = 0; i < 16u; i++, n++) bad += oa[x][i] != ob[x][i]; bad += a[x].ph != b[x].ph || a[x].prev != b[x].prev; }
    }
    printf("osc_block: %u samples, %u differ\n", n, bad);
    return bad != 0;
}
