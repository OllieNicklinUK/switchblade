/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* CUT's glide (2026-12-09; firmware/src/voice.c track_render, track_t cut_glide), on the firmware's own sources.
 *   follow    a CUT step of 10 on a sounding part: the smoothed CUT moves toward it a block at a time, never past it,
 *             and lands exactly within 128 blocks (~93 ms); a step down the same.
 *   reach     on each of the eight machines the glide reaches the sound: CUT 60 -> 90, the first blocks after the step
 *             darker than the same step snapped, the end as bright (the glide changes the path, not where it lands).
 *   snap      a silent part, an engine change, a preset change: no glide (a preset or engine loads where it is).
 *   bounded   no machine's output past +-2^20 while gliding. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#define main hostsim_main
#include "hostsim.c"
#undef main

static int check(const char *what, int ok)
{
    printf("cutglide: %-72s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

static void fresh(uint32_t e)
{
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    host_tracks_init();
    host_preset(&trk[0], e, 0);
    trk[0].p[P_E4] = 60;
    trk[0].p[P_SUS] = 127;
    trk[0].p[P_ED_FLT] = trk[0].p[P_LD_FLT] = 0;
    if (!strcmp(ENGINES[e]->name, "CZ-Z"))
        trk[0].p[P_E7] = 0;                       /* CZ-Z's DCWE: its envelope would hold the DCW at the top */
    if (!strcmp(ENGINES[e]->name, "PRO-5"))
        trk[0].p[P_E6] = -127;                    /* PRO-5's LFO (an offset on the program's initial amount): none */
}

#define NB 240u
static int32_t peak;

/* render NB blocks of part 0 after CUT 60 -> 90 (snap: the glide forced off), the outputs into o[NB][CTL] */
static void run(uint32_t e, int snap, int32_t (*o)[CTL])
{
    int32_t buf[CTL];
    uint32_t b, i;
    fresh(e);
    trk_note_on(&trk[0], 60, 100);
    for (b = 0; b < 600u; b++)
        track_render(&trk[0], buf, CTL);
    trk[0].p[P_E4] = 90;
    for (b = 0; b < NB; b++) {
        if (snap)
            trk[0].cut_eng = 0;            /* "silent": it snaps */
        track_render(&trk[0], buf, CTL);
        for (i = 0; i < CTL; i++) {
            o[b][i] = buf[i];
            if (buf[i] > peak || -buf[i] > peak)
                peak = buf[i] < 0 ? -buf[i] : buf[i];
        }
    }
}

static int32_t og[NB][CTL], os[NB][CTL];

/* blocks b0..b1-1: the energy of x[i] - x[i-1] over that of x (a low-pass's brightness, whatever the phases) */
static double bright(int32_t (*o)[CTL], uint32_t b0, uint32_t b1)
{
    double d2 = 0, x2 = 0;
    uint32_t b, i;
    for (b = b0; b < b1; b++)
        for (i = 1; i < CTL; i++) {
            double d = (double)o[b][i] - o[b][i - 1];
            d2 += d * d;
            x2 += (double)o[b][i] * o[b][i];
        }
    return x2 > 0 ? d2 / x2 : 0;
}

int main(void)
{
    int fails = 0;
    int32_t buf[CTL];
    uint32_t e, b, i;
    char what[96];
    {   /* follow */
        int32_t prev = -2560, ok = 1, landed = -1;
        fresh(0);
        trk_note_on(&trk[0], 48, 100);
        for (b = 0; b < 4u; b++)
            track_render(&trk[0], buf, CTL);
        ok &= trk[0].cut_glide == 0;
        trk[0].p[P_E4] = 70;
        for (b = 0; b < 200u; b++) {
            track_render(&trk[0], buf, CTL);
            ok &= trk[0].cut_glide <= 0 && trk[0].cut_glide >= prev && (b == 0 || trk[0].cut_glide > prev || trk[0].cut_glide == 0);
            if (trk[0].cut_glide == 0 && landed < 0)
                landed = (int32_t)b;
            prev = trk[0].cut_glide;
        }
        fails += check("a step up: the smoothed CUT rises a block at a time, never past it", ok);
        snprintf(what, sizeof what, "  it lands exactly within 128 blocks (block %d)", landed);
        fails += check(what, landed > 20 && landed < 128);
        trk[0].p[P_E4] = 60;
        track_render(&trk[0], buf, CTL);
        fails += check("  a step down: the glide starts from above", trk[0].cut_glide > 2000 && trk[0].cut_glide < 2560);
    }
    for (e = 0; e < NENGINES; e++) {     /* reach: brightness (the first difference's share of the energy: phase-blind) */
        double bg = 0, bs = 0, eg = 0, es = 0;
        uint32_t r;
        for (r = 0; r < 4u; r++) {       /* four notes each (PRO-5's run-to-run spread is about 2x) */
            run(e, 0, og);
            run(e, 1, os);
            bg += bright(og, 0, 32), bs += bright(os, 0, 32);   /* the glide's first 23 ms; its end: the last 110 ms */
            eg += bright(og, NB - 150u, NB), es += bright(os, NB - 150u, NB);
        }
        snprintf(what, sizeof what, "%-6s gliding darker than snapped (%.2g < %.2g); the end alike (%.2g, %.2g)",
                 ENGINES[e]->name, bg, bs, eg, es);
        fails += check(what, bg < 0.97 * bs && fabs(eg - es) < 0.25 * es);
    }
    {   /* snap */
        fresh(0);
        track_render(&trk[0], buf, CTL);
        trk[0].p[P_E4] = 100;
        track_render(&trk[0], buf, CTL);
        fails += check("a silent part: CUT lands at once", trk[0].cut_glide == 0);
        trk_note_on(&trk[0], 48, 100);
        track_render(&trk[0], buf, CTL);
        track_render(&trk[0], buf, CTL);
        memset(trk[0].v, 0, sizeof trk[0].v);   /* another machine: its own voices (cut_eng still says the part sounded) */
        host_preset(&trk[0], 1, 0);
        trk[0].p[P_E4] = 40;
        trk_note_on(&trk[0], 48, 100);
        track_render(&trk[0], buf, CTL);
        fails += check("an engine change: CUT lands at once", trk[0].cut_glide == 0);
        track_render(&trk[0], buf, CTL);
        host_preset_req(&trk[0], 1, 1);          /* another preset of the same machine, its notes still ringing */
        trk[0].p[P_E4] = 100;
        track_render(&trk[0], buf, CTL);
        fails += check("a preset change, notes ringing: CUT lands at once", trk[0].cut_glide == 0);
        trk[0].p[P_E4] = 60;
        track_render(&trk[0], buf, CTL);
        fails += check("  then a knob turn on it glides", trk[0].cut_glide > 0);
    }
    snprintf(what, sizeof what, "bounded: peak %d", peak);
    fails += check(what, peak < (1 << 20));
    printf("cutglide: %s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
