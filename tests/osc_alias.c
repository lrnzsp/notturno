#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <complex.h>
/* (NOTTURNO) the oscillators' aliasing (saw, pulse, hard sync) under 16 kHz, against their harmonics.
 *   cc -O2 -Ifirmware/src -Ifirmware/gen -o build/osc_alias tests/osc_alias.c -lm && build/osc_alias */
#include "obv_dsp.h"
#define N 65536
static double y[N];
/* power spectrum by a plain DFT on harmonics/non-harmonics would be slow: use an FFT */
static void fft(double complex *a, int n) { int i, j, k, m; for (i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { double complex t = a[i]; a[i] = a[j]; a[j] = t; } }
  for (m = 2; m <= n; m <<= 1) { double complex w = cexp(-2 * M_PI * I / m); for (k = 0; k < n; k += m) { double complex wk = 1; for (j = 0; j < m / 2; j++) { double complex u = a[k + j], t = wk * a[k + j + m / 2]; a[k + j] = u + t; a[k + j + m / 2] = u - t; wk *= w; } } } }
static double complex A[N];
int main(void)
{
    int notes[] = {48, 60, 72, 84, 96}, k, wv, bad = 0;
    printf("note   Hz      saw alias dB   pulse alias dB   sync 2.71x dB   (aliases under 16 kHz vs the harmonics, Blackman-Harris)\n");
    for (k = 0; k < 5; k++) {
        double f = 440.0 * pow(2, (notes[k] - 69) / 12.0), res[3];
        for (wv = 0; wv < 3; wv++) {
            osc_t o, o2; uint32_t inc = (uint32_t)(f / 44100.0 * 4294967296.0), inc2 = (uint32_t)(f * 2.71 / 44100.0 * 4294967296.0), i, d1 = inc >> 15; double ph = 0, ea = 0, eh = 0;
            memset(&o, 0, sizeof o); memset(&o2, 0, sizeof o2);
            for (i = 0; i < N + 1000; i++) {
                int32_t s;
                if (wv < 2) s = osc_step(&o, inc, inc >> 15, 0x80000000u, wv ? OSC_PLS : OSC_SAW, -65536, -1);
                else { int32_t rt = -1; osc_step(&o, inc, d1, 0x80000000u, OSC_SAW, -65536, -1); if (o.ph < inc) rt = (int32_t)(o.ph / d1); s = osc_step(&o2, inc2, inc2 >> 15, 0x80000000u, OSC_SAW, -65536, rt); }
                if (i >= 1000) y[i - 1000] = s;
            }
            for (i = 0; i < N; i++) { double w = 0.35875 - 0.48829 * cos(2 * M_PI * i / N) + 0.14128 * cos(4 * M_PI * i / N) - 0.01168 * cos(6 * M_PI * i / N); A[i] = y[i] * w; }
            fft(A, N);
            for (i = 1; i < N / 2; i++) {
                double fr = i * 44100.0 / N, p = creal(A[i] * conj(A[i])), hn = fr / f, d = fabs(hn - round(hn)) * f;
                if (fr > 16000) continue;
                if (d < 8 * 44100.0 / N) eh += p; else ea += p;
            }
            (void)ph;
            res[wv] = 10 * log10(ea / eh);
        }
        printf("%4d  %6.0f  %13.1f  %15.1f  %14.1f\n", notes[k], f, res[0], res[1], res[2]);
        if (res[0] > -70 || res[1] > -70 || res[2] > -55) bad = 1;
    }
    printf(bad ? "osc_alias: aliasing above the bounds\n" : "osc_alias: clean\n");
    return bad;
}
