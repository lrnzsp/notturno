/* SPDX-License-Identifier: GPL-3.0-only */
/* (NOTTURNO) How clean the filters are at low cutoffs, where the bass lives: a sine in the pass band through the
 * 24 dB ladder and the 12 dB SVF, the residual after taking out the sine (distortion + noise) in dB under the output,
 * and where a step settles against where it should (a dead band). Integers as on the chip, the analysis in double.
 *   cc -O2 -Ifirmware/src -Ifirmware/gen -o build/filter_quality tests/filter_quality.c -lm && build/filter_quality */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "obv_dsp.h"

#define FS 44100.0
#define N 88200

static double cut_q8(double hz) { return 12.0 * log2(hz / 8.1758) * 256.0; }

/* the residual of y after the best-fit sine at f (and DC), relative to that sine, in dB */
static double residual_db(const double *y, int n, double f)
{
    double s = 0, c = 0, d = 0, e = 0, amp;
    int i;
    for (i = 0; i < n; i++) { s += y[i] * sin(2 * M_PI * f * i / FS); c += y[i] * cos(2 * M_PI * f * i / FS); d += y[i]; }
    s *= 2.0 / n; c *= 2.0 / n; d /= n;
    for (i = 0; i < n; i++) { double r = y[i] - d - s * sin(2 * M_PI * f * i / FS) - c * cos(2 * M_PI * f * i / FS); e += r * r; }
    amp = sqrt((s * s + c * c) / 2.0);
    return 20.0 * log10(sqrt(e / n) / amp);
}

static double y_l[N], y_s[N];

int main(void)
{
    static const double CUTS[] = {35, 50, 80, 120, 200, 400, 1000, 3000};
    unsigned k;
    int worst = 0;
    printf("cutoff Hz   ladder resid dB   svf resid dB   ladder step err   svf step err   (sine at cutoff/2, 8000 peak)\n");
    for (k = 0; k < sizeof CUTS / sizeof CUTS[0]; k++) {
        double fc = CUTS[k], f = fc / 2;
        int32_t cq = (int32_t)lround(cut_q8(fc));
        lad_coef_t lc; lad_state_t ls; svf_coef_t sc; svf_state_t ss;
        int i, n0 = 22050, lerr, serr;
        memset(&ls, 0, sizeof ls); memset(&ss, 0, sizeof ss);
        lad_coef(&lc, cq, 0);
        svf_coef(&sc, cq, 5793);
        for (i = 0; i < N + n0; i++) {
            int32_t x = (int32_t)lround(8000.0 * sin(2 * M_PI * f * i / FS));
            int32_t a = lad_step(&lc, &ls, x), b = svf_lp(&sc, &ss, x);
            if (i >= n0) { y_l[i - n0] = a; y_s[i - n0] = b; }
        }
        /* a step from 0 to 1000: where it settles (a perfect low-pass ends at 1000) */
        memset(&ls, 0, sizeof ls); memset(&ss, 0, sizeof ss);
        for (i = 0; i < 400000; i++) { lerr = lad_step(&lc, &ls, 1000); serr = svf_lp(&sc, &ss, 1000); }
        lerr -= 1000; serr -= 1000;
        {
            double rl = residual_db(y_l, N, f), rs = residual_db(y_s, N, f);
            printf("%8.0f   %14.1f   %12.1f   %15d   %12d\n", fc, rl, rs, lerr, serr);
            if (rl > -70 || rs > -70 || lerr < -8 || lerr > 8 || serr < -8 || serr > 8) worst = 1;
        }
    }
    printf(worst ? "filter_quality: some cutoff under -70 dB clean or a step off by more than 8\n" : "filter_quality: clean\n");
    return worst;
}
