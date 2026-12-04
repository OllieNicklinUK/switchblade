/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* GLITCH in time (the plan 2026-12-03 Phase 3; firmware/src/perform.c perf_glitch_plan), through the real block
 * (fx.c mix_block: seq.c events_block, then perform.c perf_begin / perf_block), same sources as the firmware.
 *   grid      at 90, 120, 140 and 174 BPM on the internal clock, and at 120 and 174 on an external MIDI clock (24
 *             pulses a quarter, as the Syntakt sends them), with AMOUNT 0, 25, 50, 75 and 100: every move starts within
 *             one block (32 samples) of a tick of the sequencer's own 1/16 grid (the block its step changes in), or of
 *             the 1/32 between two of them; every length is a division of the 1/16 (2, 1 or 1/2 of it).
 *   tempo     a tempo change while playing (120 -> 133 BPM mid-bar): the moves stay on the sequencer's steps.
 *   pattern   AMOUNT held: the same moves on the same steps every bar (bars 2..4); another AMOUNT: another pattern.
 *   sides     AMOUNT 0: moves only on the bar's last beat (the fill), and only repeats; 50 (the centre): the four moves
 *             of before (a short repeat, reverse, half speed, silence), on fewer than half the steps; 100: a move on
 *             every 1/16, the 1/32s too.
 *   bounded   the output of every setting at 120 BPM on a full-scale sine stays inside +-2^17 (the loop's x2 read). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#define MAXE 4096
static struct { uint32_t t, step, half, move, len, P, blk, seq; } gev[MAXE];
static uint32_t ngev, cur_blk;
/* each move planned (seq: on the sequencer's grid; 0: stopped, GLITCH's own grid: not measured against the steps) */
#define GLITCH_HOOK(o_, s_, h_, m_, l_)                                                                   \
    (ngev < MAXE ? (gev[ngev].t = cur_blk * CTL + (o_), gev[ngev].step = (s_), gev[ngev].half = (h_),           \
                    gev[ngev].move = (m_), gev[ngev].len = (l_), gev[ngev].P = div_samples(2),                    \
                    gev[ngev].blk = cur_blk, gev[ngev].seq = clk_blk_ok, ngev++) : 0)
#define main hostsim_main
#include "hostsim.c"
#undef main

static int check(const char *what, int ok)
{
    printf("glitch: %-74s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

#define MAXB 40000u
static uint32_t blk_step[MAXB];          /* clk_step after each block (the sequencer's 1/16, 0..15), 99 stopped */
static uint32_t nb;
static int32_t pk;                       /* the largest |output| seen */

static void fresh(uint32_t bpm, uint32_t ext, uint32_t amount)
{
    uint32_t p;
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    memset(&midi_clock, 0, sizeof midi_clock);
    host_tracks_init();
    for (p = 0; p < NPART; p++)
        host_preset(&trk[p], 0, 0);
    for (p = 0; p < NPART; p++)
        trk[p].p[P_DIST] = trk[p].p[P_CHOR] = trk[p].p[P_DLY] = trk[p].p[P_REV] = 0;
    transport_req = panic_req = 0;
    seq_stop();
    clk_pos = CLK_START;
    clk_step = 0;
    mi_r = mi_w = 0;
    midi_in_overflow = 0;
    midi_beat_samples = 0;
    fm1_ms = 0;
    memset(&pf, 0, sizeof pf);
    pf.src = pf.next = PF_N;
    pf.lc = PF_TOP;
    pf.mg[0] = pf.mg[1] = pf.mg[2] = pf.mg[3] = 32768;
    perf_held = perf_latched = perf_act = 0;
    perf_kill = 0;
    memset((void *)perf_k, 0, sizeof perf_k);
    sl_lent = 0;
    memset(sl, 0, sizeof sl);
    song.g[G_BPM] = (int16_t)bpm;
    song.g[G_CLOCK] = (int16_t)ext;
    perf_amount_set(PF_GLCH, (int32_t)amount);
    nb = 0;
    ngev = 0;
    pk = 0;
}
static void blocks(uint32_t n)           /* n blocks through mix_block (a 220 Hz full-scale sine into the mix: GLITCH plays it) */
{
    int32_t o[2 * CTL];
    while (n-- && nb < MAXB) {
        uint32_t i;
        cur_blk = nb;
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++)
            pk = abs(o[i]) > pk ? abs(o[i]) : pk;
        blk_step[nb] = song.playing && clk_pos != CLK_START ? clk_step : 99u;
        nb++;
        fm1_ms = (uint32_t)((uint64_t)nb * CTL * 1000u / FS);
    }
}
/* play GLITCH (held) for `bars` bars from the transport's start; ext: a MIDI clock at bpm into it */
static void play(uint32_t bpm, uint32_t ext, uint32_t amount, uint32_t bars)
{
    uint32_t total = (uint32_t)((double)bars * 4.0 * FS * 60.0 / bpm / CTL) + 8u, b, p = 0;
    double pulse = (double)FS * 60.0 / bpm / 24.0;
    fresh(bpm, ext, amount);
    perf_hold(PF_GLCH, 1);
    if (!ext) {
        transport_req = 1;
        blocks(total);
        return;
    }
    blocks(4);                                          /* (the clock mode taken) */
    midi_enqueue(0xFu | 0xFAu << 8, 1u);                /* Start, then the pulses due in each block */
    for (b = 0; b < total; b++) {
        double now = (double)b * CTL;
        while ((double)p * pulse <= now + CTL - 1) {
            midi_enqueue(0xFu | 0xF8u << 8, 1u);
            p++;
        }
        blocks(1);
    }
}
/* the block the sequencer's step s starts in at or after block b0 (its clk_step changes to s), MAXB none */
static uint32_t step_blk(uint32_t b0, uint32_t s)
{
    uint32_t b;
    if (b0 == 0u && nb && blk_step[0] == s)
        return 0u;
    for (b = b0 ? b0 : 1u; b < nb; b++)
        if (blk_step[b] == s && blk_step[b - 1u] != s)
            return b;
    return MAXB;
}
/* every move on the grid: within a block of its step's (or for a 1/32 the middle of its step's) start */
static int dbg_grid = 1;                          /* (each move off the grid printed) */
static int on_grid(uint32_t *worst)
{
    uint32_t i, ok = 1;
    *worst = 0;
    for (i = 0; i < ngev; i++) {
        uint32_t b = gev[i].blk, s = gev[i].step, sb, nbk, d;
        int32_t want;
        if (!gev[i].seq)
            continue;                                   /* (before the transport ran: GLITCH's own grid) */
        if (gev[i].half) {                              /* between step s's start and the next's */
            sb = step_blk(b > 400u ? b - 400u : 0u, s);
            while (sb < MAXB && step_blk(sb + 1u, s) < b)
                sb = step_blk(sb + 1u, s);
            nbk = sb < MAXB ? step_blk(sb + 1u, (s + 1u) & 15u) : MAXB;
            if (sb >= MAXB || nbk >= MAXB)
                continue;                               /* (the run's end) */
            want = (int32_t)((sb + nbk) * CTL / 2u);
        } else {
            sb = step_blk(b > 2u ? b - 2u : 0u, s);
            if (sb >= MAXB) { ok = 0; continue; }
            want = (int32_t)(sb * CTL);
        }
        d = (uint32_t)abs((int32_t)gev[i].t - want);
        if (d > 3u * CTL && dbg_grid)
            printf("glitch:     off the grid: block %u step %u half %u len %u t %u want %d sb %u\n", b, s, gev[i].half, gev[i].len, gev[i].t, want, sb);
        *worst = d > *worst ? d : *worst;
        ok &= d <= (gev[i].half ? 3u : 2u) * CTL;       /* (a tick lies anywhere in its block: +-1 block; a 1/32's
                                                         * middle, from two steps' blocks: +-1.5) */
        ok &= gev[i].len == gev[i].P || gev[i].len == 2u * gev[i].P || gev[i].len == gev[i].P / 2u;
    }
    return (int)ok;
}

int main(void)
{
    static const uint32_t BPM[4] = {90, 120, 140, 174}, AMT[5] = {0, 25, 50, 75, 100};
    int bad = 0;
    uint32_t i, k, c, ok, worst, all_worst = 0, moves = 0;
    char what[160];
    /* the grid, internal clock */
    for (ok = 1, i = 0; i < 4u; i++)
        for (k = 0; k < 5u; k++) {
            play(BPM[i], 0, AMT[k], 6);
            c = (uint32_t)on_grid(&worst);
            if (!c)
                printf("glitch:   off the grid at %u BPM, AMOUNT %u (worst %u samples)\n", BPM[i], AMT[k], worst);
            ok &= c;
            moves += ngev;
            all_worst = worst > all_worst ? worst : all_worst;
        }
    snprintf(what, sizeof what, "internal clock, 90 120 140 174 BPM x AMOUNT 0..100: %u moves on the grid (worst %u samples)",
             moves, all_worst);
    bad += check(what, ok && moves > 0);
    /* the grid, external clock */
    for (ok = 1, moves = 0, all_worst = 0, i = 1; i < 4u; i += 2u)
        for (k = 0; k < 5u; k++) {
            play(BPM[i], 1, AMT[k], 6);
            c = (uint32_t)on_grid(&worst);
            if (!c)
                printf("glitch:   off the grid at %u BPM (external), AMOUNT %u (worst %u samples)\n", BPM[i], AMT[k], worst);
            ok &= c && song.playing;
            moves += ngev;
            all_worst = worst > all_worst ? worst : all_worst;
        }
    snprintf(what, sizeof what, "external MIDI clock, 120 and 174 BPM x AMOUNT 0..100: %u moves on the grid (worst %u samples)",
             moves, all_worst);
    bad += check(what, ok && moves > 0);
    /* a tempo change mid-bar */
    {
        uint32_t half = (uint32_t)(2.0 * FS * 60.0 / 120.0 / CTL);
        fresh(120, 0, 100);
        perf_hold(PF_GLCH, 1);
        transport_req = 1;
        blocks(4u * half + 37u);
        song.g[G_BPM] = 133;
        blocks(8u * half);
        bad += check("a tempo change mid-bar (120 -> 133): the moves stay on the sequencer's steps", on_grid(&worst) && ngev > 32u);
    }
    /* the pattern: the same every bar at a setting held, another at another */
    {
        uint32_t bar[2][8][32], nbar[2][8], s, b, a;
        memset(nbar, 0, sizeof nbar);
        for (a = 0; a < 2u; a++) {
            uint32_t bs[16], nbs = 0, j;
            play(120, 0, a ? 70u : 60u, 6);
            for (j = step_blk(0, 0); j < MAXB && nbs < 16u; j = step_blk(j + 1u, 0))
                bs[nbs++] = j;                          /* the blocks each bar starts in */
            for (i = 0; i < ngev; i++) {
                for (b = 0; b + 1u < nbs && bs[b + 1u] <= gev[i].blk + 2u; b++)
                    ;
                if (b < 8u && nbar[a][b] < 32u)
                    bar[a][b][nbar[a][b]++] = gev[i].step * 64u + gev[i].half * 32u + gev[i].move;
            }
        }
        for (ok = 1, a = 0; a < 2u; a++)
            for (b = 2; b < 5u; b++) {
                ok &= nbar[a][b] == nbar[a][1] && nbar[a][1] > 0u;
                for (s = 0; s < nbar[a][1] && s < 32u; s++)
                    ok &= bar[a][b][s] == bar[a][1][s];
            }
        c = nbar[0][1] != nbar[1][1];
        for (s = 0; !c && s < nbar[0][1]; s++)
            c = bar[0][1][s] != bar[1][1][s];
        bad += check("AMOUNT held (60, 70): the same moves on the same steps every bar (bars 2..5); 60 and 70 differ", ok && c);
    }
    /* the sides */
    {
        uint32_t fill = 1, reps = 1, cent4 = 1, n50 = 0, full = 1, steps = 0, halves = 0;
        play(120, 0, 0, 16);
        for (i = 0; i < ngev; i++) {
            if (!(gev[i].step >= 12u && !gev[i].half) || !(gev[i].move == GM_TREP || gev[i].move == GM_STUT))
                printf("glitch:   AMOUNT 0: step %u half %u move %u seq %u\n", gev[i].step, gev[i].half, gev[i].move, gev[i].seq);
            fill &= gev[i].step >= 12u && !gev[i].half;
            reps &= gev[i].move == GM_TREP || gev[i].move == GM_STUT;
        }
        bad += check("AMOUNT 0 (subtle end): moves only on the bar's last beat, only repeats", fill && reps && ngev > 0u);
        play(120, 0, 50, 16);
        for (i = 0; i < ngev; i++) {
            cent4 &= gev[i].move >= GM_TREP && gev[i].move <= GM_SIL && !gev[i].half && gev[i].len == gev[i].P;
            n50 += gev[i].step < 16u;
        }
        snprintf(what, sizeof what, "AMOUNT 50 (the centre): the four moves of before only, %u of 256 steps (fewer than half)", n50);
        bad += check(what, cent4 && n50 > 0u && n50 < 128u);
        play(120, 0, 100, 4);
        for (i = 0; i < ngev; i++) {
            steps += !gev[i].half && gev[i].seq;
            halves += gev[i].half && gev[i].seq;
        }
        full = steps >= 4u * 16u - 2u;                  /* (a 1/16 a move, less the run's end) */
        snprintf(what, sizeof what, "AMOUNT 100 (hard end): a move on every 1/16 (%u of 64), the 1/32s too (%u)", steps, halves);
        bad += check(what, full && halves > 0u);
    }
    /* bounded */
    for (ok = 1, k = 0; k < 5u; k++) {
        play(120, 0, AMT[k], 4);
        ok &= pk < (1 << 17);
    }
    bad += check("every AMOUNT at 120 BPM: the output bounded", ok);
    printf(bad ? "glitch: %d FAILED\n" : "glitch: all passed\n", bad);
    return bad ? 1 : 0;
}
