/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* BEAT-Z's drums, Phase D.0 (D:\Switchblade\drum-mode.md: the budget): firmware/src/drum_dsp.c through hostsim.c.
 *   voices   every drum in every style's kit, hit and accent: finite, bounded, sounding, and silent again (the drum
 *            frees itself) within its decay; LEVEL 0 mutes a mirror.
 *   choke    an open hat cut by a closed hat within 2 ms (CHOKE on); with CHOKE off it rings on.
 *   idle     no drum sounding: drum_render is not called (drum_busy 0), the mix bit for bit as without drums.
 *   cost     host instructions a sample: drum_render alone with all eight drums hit on every 1/16 at 130 BPM (the worst
 *            the pattern can ask), its first 50 ms after a hit on all eight (the peak), and against the dearest mix of
 *            the parts (regress.c cpu/mix/worst8) and a JUNO voice (the plan's yardstick: well under one).
 *   demos    with a directory: per style, each drum alone and a 2-bar groove, as WAV (44.1 kHz, 16 bit, mono). */
#define main hostsim_main
#include "host_pins.h"
#include "hostsim.c"
#undef main
#include "instr_linux.h"

static int check(const char *what, int ok)
{
    printf("drum: %-76s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
static uint64_t instr_now(void)
{
#if defined(__linux__)
    return instr_linux();
#else
    return 0;
#endif
}
static void drum_reset(void)
{
    memset(dv, 0, sizeof dv);
    memset(&hb, 0, sizeof hb);
    drum_busy = 0;
}
#define NMAX (4u * 44100u)
static int32_t bl[NMAX + CTL], br[NMAX + CTL];
/* render n samples of the drums alone into bl (mono: the left), from what is sounding */
static void render(uint32_t n0, uint32_t n)
{
    uint32_t t;
    for (t = n0; t < n0 + n; t += CTL) {
        memset(bl + t, 0, CTL * 4);
        memset(br + t, 0, CTL * 4);
        if (drum_busy)
            drum_render(bl + t, br + t, CTL);
    }
}
static void wav(const char *dir, const char *name, const int32_t *x, uint32_t n)
{
    char p[512];
    FILE *f;
    uint32_t i, sr = FS, b = n * 2u;
    snprintf(p, sizeof p, "%s/%s.wav", dir, name);
    if (!(f = fopen(p, "wb")))
        return;
    fwrite("RIFF", 1, 4, f); i = 36u + b; fwrite(&i, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    i = 16; fwrite(&i, 4, 1, f); i = 1u | 1u << 16; fwrite(&i, 4, 1, f); fwrite(&sr, 4, 1, f); i = sr * 2u; fwrite(&i, 4, 1, f);
    i = 2u | 16u << 16; fwrite(&i, 4, 1, f); fwrite("data", 1, 4, f); fwrite(&b, 4, 1, f);
    for (i = 0; i < n; i++) {
        int16_t s = (int16_t)clamp(x[i] * 2, -32767, 32767);   /* (the bus at its mix scale, x2 for listening) */
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}
static const char *const DN[DR_N] = {"kick", "sub", "snare", "clap", "hat", "openhat", "perc", "cowbell"};
static const char *const SN[DR_STYLES] = {"tekno", "acid", "breaks", "electro", "dub", "rave", "trap", "jungle"};

int main(int argc, char **argv)
{
    int bad = 0;
    uint32_t s, d, k, i, ok = 1, sounding = 1, frees = 1, bounded = 1;
    int32_t pk = 0;
    char what[200];
    host_tracks_init();
    drum_knob[DR_SUB][DK_D] = drum_knob[DR_BELL][DK_D] = 80;      /* (the mirrors on, for the test) */
    /* every drum, every style, hit and accent */
    for (s = 0; s < DR_STYLES; s++)
        for (d = 0; d < DR_N; d++)
            for (k = 2; k <= 3u; k++) {
                int32_t p = 0;
                drum_reset();
                drum_style = (uint8_t)s;
                drum_trig(d, k);
                render(0, NMAX);
                for (i = 0; i < NMAX; i++) {
                    int32_t a = abs(bl[i]);
                    p = a > p ? a : p;
                }
                pk = p > pk ? p : pk;
                sounding &= p > 300;
                bounded &= p < 30000;
                frees &= !drum_busy;                /* (4 s: every decay at x1 is under 1.8 s) */
                for (i = NMAX - 2u * 44100u; i < NMAX; i++)
                    frees &= bl[i] == 0;
            }
    snprintf(what, sizeof what, "8 drums x 8 kits, hit and accent: sounding, bounded (peak %d of 30000), silent and freed after", pk);
    bad += check(what, sounding && bounded && frees);
    {   /* a mirror at LEVEL 0: nothing */
        drum_reset();
        drum_knob[DR_CLAP][DK_D] = 0;
        drum_trig(DR_CLAP, 1);
        ok = !drum_busy;
        drum_knob[DR_CLAP][DK_D] = 51;
        bad += check("a mirror hit at LEVEL 0 (CLAP): nothing sounds", (int)ok);
    }
    {   /* the choke */
        float before, after;
        drum_reset();
        drum_style = 0;
        drum_knob[DR_OHAT][DK_B] = 127;
        drum_trig(DR_OHAT, 2);
        render(0, 4410);
        before = hb.vo;
        drum_trig(DR_HAT, 2);
        render(4416, 96);                           /* 2.2 ms */
        after = hb.vo;
        ok = before > 0.1f && after == 0.0f;
        drum_reset();
        drum_knob[DR_OHAT][DK_B] = 0;
        drum_trig(DR_OHAT, 2);
        render(0, 4410);
        before = hb.vo;
        drum_trig(DR_HAT, 2);
        render(4416, 96);
        ok &= hb.vo > before * 0.5f;
        drum_knob[DR_OHAT][DK_B] = 127;
        bad += check("CHOKE on: a closed hat cuts the open one within 2 ms; off: it rings on", (int)ok);
    }
    {   /* idle: the mix without drums is bit for bit what it was */
        int32_t o1[2 * CTL], o2[2 * CTL];
        drum_reset();
        host_tracks_init();
        mix_block(o1, CTL);
        host_tracks_init();
        mix_block(o2, CTL);
        bad += check("idle: no drum sounding, drum_render not called (the mix as without drums)", !drum_busy && !memcmp(o1, o2, sizeof o1));
    }
    {   /* cost: drum_render alone; all eight on every 1/16 at 130 BPM (2 s), and the 50 ms after a hit on all eight */
        uint32_t six = (uint32_t)(FS * 60.0 / 130.0 / 4.0), t, nxt = 0;
        uint64_t i0;
        double avg, peak;
        drum_reset();
        drum_style = 5;                             /* RAVE: the longest kick, the hardest drive */
        i0 = instr_now();
        for (t = 0; t < 2u * FS; t += CTL) {
            if (t >= nxt) {
                for (d = 0; d < DR_N; d++)
                    drum_trig(d, d & 1u ? 1u : 3u);
                nxt += six;
            }
            memset(bl, 0, CTL * 4);
            memset(br, 0, CTL * 4);
            if (drum_busy)
                drum_render(bl, br, CTL);
        }
        avg = i0 ? (double)(instr_now() - i0) / (2.0 * FS) : 0;
        drum_reset();
        for (d = 0; d < DR_N; d++)
            drum_trig(d, d & 1u ? 1u : 3u);
        i0 = instr_now();
        for (t = 0; t < FS / 20u; t += CTL) {
            memset(bl, 0, CTL * 4);
            memset(br, 0, CTL * 4);
            drum_render(bl, br, CTL);
        }
        peak = i0 ? (double)(instr_now() - i0) / (FS / 20.0) : 0;
        printf("drum: cost, host instructions a sample: all 8 on every 1/16 at 130 BPM %.0f; the 50 ms after a hit on all 8 %.0f\n",
               avg, peak);
        drum_reset();                               /* the four main drums only (no SUB CLAP OPEN HAT COWBELL) */
        for (d = 0; d < DR_N; d += 2u)
            drum_trig(d, 3);
        i0 = instr_now();
        for (t = 0; t < FS / 20u; t += CTL) {
            memset(bl, 0, CTL * 4);
            memset(br, 0, CTL * 4);
            drum_render(bl, br, CTL);
        }
        printf("drum:   KICK SNARE HAT PERC only (no mirrors), the 50 ms after a hit on all 4: %.0f\n",
               i0 ? (double)(instr_now() - i0) / (FS / 20.0) : 0);
        printf("drum:   each alone, the 50 ms after its hit:");
        for (d = 0; d < DR_N; d++) {
            drum_reset();
            drum_trig(d, 3);
            i0 = instr_now();
            for (t = 0; t < FS / 20u; t += CTL) {
                memset(bl, 0, CTL * 4);
                memset(br, 0, CTL * 4);
                drum_render(bl, br, CTL);
            }
            printf(" %s %.0f", DN[d], i0 ? (double)(instr_now() - i0) / (FS / 20.0) : 0);
        }
        printf("\n");
        printf("drum:   for scale (tests/cpu_baseline.txt): cpu/mix/worst8, the four parts' dearest legal mix, 5987; a JUNO voice ~400\n");
        snprintf(what, sizeof what, "cost: the peak, all 8 at once (%.0f / sample, %.1f JUNO voices), under 10 %% of worst8 (5987)",
                 peak, peak / 400.0);
        bad += check(what, peak > 0 && peak < 598.7);
    }
    if (argc > 1) {                                 /* the demos */
        uint32_t six = (uint32_t)(FS * 60.0 / 128.0 / 4.0), t;
        /* a fixed groove (D.0: no pattern engine yet): kick 1 5 9 13 (accent 1), sub 8, snare 5 13, clap 13, hats every
         * 1/16 (accents on the 8ths), open hat the off-beat 8ths, perc 4 11 15, cowbell 7 */
        static const char *const G[DR_N] = {"3000200020002000", "0000000100000001", "0000300000002000", "0000000000001000",
                                           "3232323232323232", "0010001000100010", "0002000000200020", "0000001000000000"};
        for (s = 0; s < DR_STYLES; s++) {
            char nm[64];
            drum_style = (uint8_t)s;
            for (d = 0; d < DR_N; d++) {
                drum_reset();
                drum_trig(d, 2);
                render(0, FS);
                snprintf(nm, sizeof nm, "%s_%s", SN[s], DN[d]);
                wav(argv[1], nm, bl, FS);
            }
            drum_reset();
            for (t = 0; t < 32u * six && t < NMAX; t += CTL) {
                uint32_t st = t / six;
                if (t % six < CTL)
                    for (d = 0; d < DR_N; d++) {
                        char c = G[d][st % 16u];
                        if (c != '0')
                            drum_trig(d, d & 1u ? 1u : (uint32_t)(c - '0'));
                    }
                memset(bl + t, 0, CTL * 4);
                memset(br + t, 0, CTL * 4);
                if (drum_busy)
                    drum_render(bl + t, br + t, CTL);
            }
            snprintf(nm, sizeof nm, "%s_groove", SN[s]);
            wav(argv[1], nm, bl, 32u * six);
        }
        printf("drum: demos in %s (each drum alone and a 2-bar groove per style)\n", argv[1]);
    }
    printf(bad ? "drum: %d FAILED\n" : "drum: all passed\n", bad);
    return bad ? 1 : 0;
}
