/* SPDX-License-Identifier: GPL-3.0-only */
/* The NOTTURNO screens (firmware/src/obv_nt.h) drawn on this computer: build/nt/<name>.ppm, and the time per frame.
 *   cc -O2 -Ifirmware/src -Ifirmware/gen -o build/nt/shots tests/nt_shots.c && build/nt/shots build/nt */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static uint16_t fb[240 * 240];
static void lcd_sync(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t r, c;
    for (r = 0; r < h; r++) for (c = 0; c < w; c++) if (x + c < 240 && y + r < 240) {
        uint16_t v = px[r * w + c];
        fb[(y + r) * 240 + x + c] = (uint16_t)((v >> 8) | (v << 8));
    }
}
#define CV_MAX (240u * 120u)
#include "gfx.c"
#include "obv_nt.h"

static void save(const char *dir, const char *name)
{
    char p[256];
    FILE *f;
    uint32_t i;
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    f = fopen(p, "wb");
    fprintf(f, "P6 240 240 255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t v = fb[i];
        unsigned char rgb[3] = {(unsigned char)((v >> 11) << 3), (unsigned char)(((v >> 5) & 63) << 2), (unsigned char)((v & 31) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

typedef struct { const char *name, *title, *right; uint32_t scene; const char *lab[4], *val[4]; int32_t v[4], max[4]; } shot_t;
static const shot_t S[] = {
    {"perform", "PERFORM", "A 01 PAWN ARP", NT_PERFORM, {"CUTOFF", "RESO", "ENV AMT", "RELEASE"}, {"1600Hz", "30", "+26", "846ms"}, {80, 30, 90, 60}, {127, 127, 127, 127}},
    {"osc", "OSC 1", "A 03 PWM SWIRL", NT_OSC, {"WAVE", "PW", "LEVEL", "NOISE"}, {"CHO I", "50%", "110", "18"}, {4, 64, 110, 18}, {5, 127, 127, 127}},
    {"filter", "FILTER", "A 01 PAWN ARP", NT_FILTER, {"RESO", "ENV AMT", "KEY TRK", "TYPE"}, {"40", "+26", "50%", "TRAVEL"}, {40, 90, 64, 6}, {127, 127, 127, 6}},
    {"fenv", "FILTER ENV", "A 01 PAWN ARP", NT_FENV, {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"}, {"40ms", "1.7s", "40", "1.1s"}, {20, 70, 40, 60}, {127, 127, 127, 127}},
    {"aenv", "AMP ENV", "A 07 NOIR STRNG", NT_AENV, {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"}, {"313ms", "1.7s", "80", "1.1s"}, {40, 70, 80, 60}, {127, 127, 127, 127}},
    {"bender", "BENDER +", "A 15 PAWN TRILL", NT_BENDER, {"BENDER", "REPEAT", "TV RATE", "TV DEPTH"}, {"70", "6.1Hz", "3.1Hz", "60"}, {70, 46, 82, 60}, {127, 127, 127, 127}},
    {"lfo", "LFO", "A 04 TRAVEL PAD", NT_LFO, {"SHAPE", "RATE", "DELAY", "PHASE"}, {"TRI", "0.85Hz", "30", "FREE"}, {0, 60, 30, 1}, {5, 127, 127, 2}},
    {"arp", "ARP", "A 01 PAWN ARP", NT_ARP, {"ARP", "DIV", "OCTAVES", "GATE"}, {"UP", "1/16", "2 OCT", "50%"}, {1, 3, 2, 64}, {5, 6, 4, 127}},
    {"chorus", "CHORUS", "A 01 PAWN ARP", NT_CHORUS, {"RATE", "DEPTH", "MIX", "MODE"}, {"40", "50", "100", "ENSEMBL"}, {40, 50, 100, 1}, {127, 127, 127, 1}},
    {"delay", "DELAY", "A 01 PAWN ARP", NT_DELAY, {"TIME", "FEEDBK", "TONE", "MIX"}, {"1/8", "70", "70", "90"}, {2, 70, 70, 90}, {6, 127, 127, 127}},
    {"grid", "VOICE", "A 01 PAWN ARP", NT_GRID, {"MODE", "VOICES", "DETUNE", "GLIDE"}, {"POLY", "4", "30", "0ms"}, {0, 4, 30, 0}, {5, 8, 127, 127}},
};

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t i, k;
    for (i = 0; i < sizeof S / sizeof S[0]; i++) {
        nt_knob_t kn[4];
        clock_t c0;
        double us;
        for (k = 0; k < 4; k++) { kn[k].label = S[i].lab[k]; kn[k].value = S[i].val[k]; kn[k].v = S[i].v[k]; kn[k].max = S[i].max[k]; kn[k].bip = 0; kn[k].present = 1; }
        nt_top(S[i].title, S[i].right, -1, kn);
        nt_bottom(kn);
        nt_scene(S[i].scene, S[i].v, 10600u);
        save(dir, S[i].name);
        c0 = clock();
        for (k = 0; k < 200u; k++) nt_scene(S[i].scene, S[i].v, 10000u + k * 50u);
        us = (double)(clock() - c0) * 1e6 / CLOCKS_PER_SEC / 200.0;
        printf("%-8s scene %6.1f us/frame (host)\n", S[i].name, us);
    }
    for (k = 0; k < 3u; k++) {
        static const uint32_t T[3] = {160, 1300, 2600};
        char n[16];
        nt_boot_frame(T[k]);
        snprintf(n, sizeof n, "boot%u", (unsigned)k);
        save(dir, n);
    }
    return 0;
}
