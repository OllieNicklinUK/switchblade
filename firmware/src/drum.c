/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* BEAT-Z's pattern engine (D:\Switchblade\drum-mode.md, Phase D.1): a beat map per style, after the BEAT-Z prototype's
 * gen() (its behaviour: the same steps for the same position, style and bar). Included by fx.c after drum_dsp.c.
 *   the map    16 x 16 positions; X (0..15) syncopates the kick, Y (screen row 0..15, 0 at the top: the most
 *              syncopated snare) the snare; HAT follows .4 X + .6 Y, PERC .6 X + .4 Y.
 *   a lane     its 16 steps weighted between the style's straight and syncopated tables (DRS_W) by its syncopation,
 *              plus a fixed hash of the position (+-.15), odd bars a little more (+-.07), CHAOS a fresh draw a bar; the
 *              kick takes step 1, the snare 5 then 13; the N heaviest are hits (N = density x 10 9 16 10, at least 1
 *              above 0), .85 and up accents; the mirror (SUB CLAP OPEN HAT COWBELL) halfway between hits, by weight,
 *              as many as the density's share, while its LEVEL is up; the cycle's last bar fills (FILL, CYCLE > 1).
 *   time       the sequencer's own 1/16s (seq.c click_tick -> drum_clock: the external clock's too); SHUFFLE delays the
 *              odd 1/16s; a bar is regenerated at its start and when anything changes (from the next step); a style
 *              chosen while playing waits for the next bar. The drums play while the transport runs, whatever the
 *              screen; every density starts at 0 (silent until a MAP knob is turned: the user's choice). */

#define DRL_N 4
/* the styles' names (the user, 2026-12-09; the prototype's TEKNO ACID BREAKS ELECTRO DUB RAVE TRAP JUNGLE, in that order, which
 * the tables and kits below still name): at most 68 px in AF_S (ui_drum.c drd_side's 80 px column, PATTERN's 112 px boxes) */
static const char *const DRS_NAME[DR_STYLES] = {"4X4 STYLE 1", "4X4 STYLE 2", "BREAKS 1", "BREAKS 2", "BREAKS 3", "BREAKS 4",
                                                "IDM STYLE 1", "IDM STYLE 2"};
/* the step weights (the prototype's STY[].p, 0..9, step 1 first): [style][lane][straight / syncopated] */
static const char DRS_W[DR_STYLES][DRL_N][2][17] = {
    {{"9102910291029102", "9027806280387068"}, {"1000920110009201", "1030902413029045"},
     {"3393339333933393", "4697469746974697"}, {"0002009000020060", "0503027050307020"}},   /* TEKNO */
    {{"9101910191019101", "9015906190259017"}, {"0000900000009002", "0020903004009036"},
     {"5585558555855585", "7978797879787979"}, {"0050030005003000", "3707057070360703"}},   /* ACID */
    {{"9050000080300000", "9080003070840030"}, {"0000902000009003", "0000907060009058"},
     {"7050705070507050", "8484848484848486"}, {"0000005000000070", "0300036003000570"}},   /* BREAKS */
    {{"9000006000700000", "9003009000800600"}, {"0000900000009000", "0000900300009046"},
     {"6363636363636363", "7575757576767979"}, {"0050000000500000", "0306004003060080"}},   /* ELECTRO */
    {{"9000700090007000", "9003600870036080"}, {"0000902000009002", "0040903004009030"},
     {"0090009000900090", "0393039303950397"}, {"0000004000000060", "0030046000030560"}},   /* DUB */
    {{"9000000080700000", "9070000380700300"}, {"0000900300009005", "0000907005009078"},
     {"3939393939393939", "5959595959595999"}, {"0000006000000060", "0606030606060396"}},   /* RAVE */
    {{"9000005000700000", "9003007003900050"}, {"0000900000009000", "0000900200009405"},
     {"8484848484848484", "8686868688888999"}, {"0005000000050000", "0006003003060040"}},   /* TRAP */
    {{"9000000000700000", "9070003000800400"}, {"0000903002009003", "0030906040709057"},
     {"7070707070707070", "8686868686868686"}, {"4252425242524252", "6474647464746475"}},   /* JUNGLE */
};
/* the styles' colours (the prototype's t: a, its lanes L[4], the map's ramp[3]), RGB565 */
#define DRC(r, g, b) ((uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | ((b) >> 3)))   /* (bytes: not an address to the lint) */
static const uint16_t DRS_COL[DR_STYLES][8] = {   /* a, L0..L3, ramp0..2 */
    {DRC(0xff, 0x2a, 0x3d), DRC(0xff, 0x2a, 0x3d), DRC(0xff, 0x8a, 0x1f), DRC(0xff, 0xe9, 0xa8), DRC(0x29, 0xe0, 0xff), DRC(0x14, 0x03, 0x06), DRC(0xc0, 0x14, 0x2a), DRC(0xff, 0xc0, 0x4a)},
    {DRC(0xc8, 0xff, 0x00), DRC(0xc8, 0xff, 0x00), DRC(0xff, 0xe6, 0x00), DRC(0xf4, 0xff, 0xd0), DRC(0xff, 0x3e, 0xa5), DRC(0x04, 0x07, 0x00), DRC(0x3f, 0x7a, 0x00), DRC(0xea, 0xff, 0x5a)},
    {DRC(0xff, 0x3e, 0x8e), DRC(0xff, 0x3e, 0x8e), DRC(0x19, 0xe3, 0xc4), DRC(0xf2, 0xf2, 0xe8), DRC(0xff, 0xd2, 0x3a), DRC(0x02, 0x09, 0x0b), DRC(0x0b, 0x6c, 0x72), DRC(0xff, 0x6f, 0xae)},
    {DRC(0x3e, 0xa0, 0xff), DRC(0x3e, 0xa0, 0xff), DRC(0xa8, 0xf0, 0xff), DRC(0xff, 0xff, 0xff), DRC(0xff, 0x5a, 0x3a), DRC(0x01, 0x04, 0x0c), DRC(0x0b, 0x4f, 0xb0), DRC(0xe0, 0xf8, 0xff)},
    {DRC(0xff, 0xb5, 0x2e), DRC(0xff, 0xb5, 0x2e), DRC(0xe0, 0x48, 0x2f), DRC(0xff, 0xf0, 0xc8), DRC(0x7c, 0xf0, 0xb0), DRC(0x03, 0x0a, 0x06), DRC(0x1f, 0x6e, 0x46), DRC(0xff, 0xcf, 0x6a)},
    {DRC(0xff, 0x2f, 0xd0), DRC(0xff, 0x2f, 0xd0), DRC(0xff, 0xe1, 0x4a), DRC(0xff, 0xf6, 0xff), DRC(0x3d, 0xfc, 0xff), DRC(0x0b, 0x00, 0x10), DRC(0xb0, 0x10, 0x8e), DRC(0xff, 0xf0, 0x7a)},
    {DRC(0xe8, 0xf1, 0xff), DRC(0xe8, 0xf1, 0xff), DRC(0xff, 0x33, 0x55), DRC(0xa9, 0xc4, 0xd8), DRC(0x9d, 0xff, 0x3a), DRC(0x02, 0x06, 0x0a), DRC(0x1f, 0x3c, 0x52), DRC(0x8f, 0xb8, 0xd8)},
    {DRC(0xff, 0x7a, 0x1a), DRC(0xff, 0x7a, 0x1a), DRC(0x3e, 0xe0, 0x7a), DRC(0xf4, 0xff, 0xe0), DRC(0xff, 0xf0, 0x4a), DRC(0x03, 0x08, 0x02), DRC(0x2d, 0x6a, 0x14), DRC(0xff, 0xb3, 0x5a)},
};
static const uint8_t DRL_MAXN[DRL_N] = {10, 9, 16, 10};

static struct {
    uint8_t on, page;                           /* drum mode open; MAP 0, SOUND 1, PATTERN 2 (ui_drum.c) */
    uint8_t x, y;                               /* the position, 0..15 (y: the screen's row, 0 the top) */
    uint8_t dens[DRL_N];                        /* 0..100 % (all 0 at power-on: silent until turned up) */
    uint8_t lock[DRL_N], lxy[DRL_N][2];         /* LOCK POS: the lane keeps lxy while the map moves */
    uint8_t cycle, fill, shuffle, chaos;        /* 1 2 4 bars; FILL; 50..75 %; 0..100 % */
    uint8_t mute[DRL_N];
    uint8_t row;                                /* SOUND: the drum on the knobs */
    uint8_t pvoice;                             /* the PERC lane's sound: 0 PERC (FM), 1 RIM, 2..4 TOM LO MID HI (the 909's) */
    uint8_t pend_style;                         /* a style chosen while playing (DR_STYLES: none) */
    volatile uint8_t dirty;                     /* main: something changed (the ISR regenerates the bar) */
    volatile uint8_t fill_now;                  /* main: FILL NOW (the rest of this bar, once) */
    uint8_t pat[DRL_N][16];                     /* this bar: 0 rest, 1 mirror, 2 hit, 3 accent */
    uint8_t bar, step;                          /* the bar of the cycle and the 1/16 playing */
    uint8_t pend_step;                          /* a shuffled 1/16 waiting (0xFF none) */
    int32_t pend_cd;                            /* .. its delay left, the sequencer's samples */
    volatile uint32_t hits;                     /* the drums hit since the main loop looked (LEDs / the screen) */
    uint32_t chaos_seed;
} drm = {.x = 3, .y = 12, .cycle = 4, .fill = 1, .shuffle = 54, .chaos = 20, .pend_style = DR_STYLES, .pend_step = 0xFF};

/* the prototype's hsh(): FNV-1a over 32-bit words, a final mix, / 2^32 */
static float drm_hash(uint32_t n, const uint32_t *a)
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < n; i++)
        h = (h ^ a[i]) * 16777619u;
    h ^= h >> 13;
    h *= 2246822507u;
    h ^= h >> 16;
    return (float)h * (1.0f / 4294967296.0f);
}
static float drm_rand(void)                     /* (CHAOS: 0..1) */
{
    drm.chaos_seed = drm.chaos_seed * 1664525u + 1013904223u;
    return (float)(drm.chaos_seed >> 8) * (1.0f / 16777216.0f);
}
static uint32_t drm_mirror_level(uint32_t l) { return drum_knob[l * 2u + 1u][DK_D]; }
/* the drum a lane's main hit plays: its own, but the PERC lane's as chosen (pvoice) */
static uint32_t drm_main(uint32_t l)
{
    static const uint8_t PV[5] = {DR_PERC, DR_RIM, DR_TOM_L, DR_TOM_M, DR_TOM_H};
    return l == 3u ? PV[drm.pvoice % 5u] : l * 2u;
}

/* lane l's bar (out[16]) at style st, position (px, py), bar b of the cycle; ch the chaos weight (0: none) */
static __attribute__((noinline)) void drum_gen(uint8_t *out, uint32_t l, uint32_t st, uint32_t px, uint32_t py, uint32_t b,
                                              float ch, uint32_t dens, uint32_t mirror)
{
    float w[16], sx = (float)px / 15.0f, sy = (float)(15u - py) / 15.0f, s, d = (float)dens / 100.0f;
    uint8_t idx[16], hits[16], cand[16];
    uint32_t i, j, n, nh = 0, nc = 0, fill = drm.fill && drm.cycle > 1u && b == drm.cycle - 1u && l > 0u;
    const char (*T)[17] = DRS_W[st % DR_STYLES][l];
    for (i = 0; i < 16u; i++)
        out[i] = 0;
    if (!dens)
        return;
    s = l == 0u ? sx : l == 1u ? sy : l == 2u ? sx * 0.4f + sy * 0.6f : sx * 0.6f + sy * 0.4f;
    for (i = 0; i < 16u; i++) {
        uint32_t a[6] = {st, l, px, py, i, 7};
        w[i] = (float)(T[0][i] - '0') / 9.0f * (1.0f - s) + (float)(T[1][i] - '0') / 9.0f * s + (drm_hash(5, a) - 0.5f) * 0.3f;
        if (b & 1u)
            w[i] += (drm_hash(6, a) - 0.5f) * 0.14f;
        if (ch > 0.0f)
            w[i] += (drm_rand() - 0.5f) * ch;
        if (fill && i >= 12u)
            w[i] += 0.6f;
    }
    if (fill)
        d = fm_minf(1.0f, d + 0.3f);
    if (l == 0u)
        w[0] = 9;
    if (l == 1u) {
        w[4] = 9;
        w[12] = 8;
    }
    n = (uint32_t)(d * DRL_MAXN[l] + 0.5f);
    n = n < 1u ? 1u : n;
    for (i = 0; i < 16u; i++) {                 /* the steps by weight, heaviest first (stable: the earlier on a tie) */
        for (j = i; j > 0u && w[idx[j - 1u]] < w[i]; j--)
            idx[j] = idx[j - 1u];
        idx[j] = (uint8_t)i;
    }
    {                                           /* the n heaviest, in step order */
        uint8_t is[16] = {0};
        for (i = 0; i < n; i++)
            is[idx[i]] = 1;
        for (i = 0; i < 16u; i++)
            if (is[i]) {
                hits[nh++] = (uint8_t)i;
                out[i] = w[i] >= 0.85f ? 3u : 2u;
            }
    }
    if (!mirror || !nh)
        return;
    for (i = 0; i < nh; i++) {                  /* halfway to the next hit (round the bar), if 2 or more steps apart */
        uint32_t a = hits[i], g = ((uint32_t)hits[(i + 1u) % nh] + 16u - a) % 16u, m;
        g = g ? g : 16u;
        if (g < 2u)
            continue;
        m = (a + (g >> 1)) % 16u;
        if (out[m])
            continue;
        for (j = 0; j < nc && cand[j] != m; j++)
            ;
        if (j == nc)
            cand[nc++] = (uint8_t)m;
    }
    for (i = 1; i < nc; i++) {                  /* by weight, heaviest first (stable) */
        uint8_t c = cand[i];
        for (j = i; j > 0u && w[cand[j - 1u]] < w[c]; j--)
            cand[j] = cand[j - 1u];
        cand[j] = c;
    }
    n = (uint32_t)(nc * d + 0.9999f);           /* ceil */
    for (i = 0; i < n && i < nc; i++)
        out[cand[i]] = 1;
}

/* the bar now (b of the cycle), every lane; chaos drawn afresh */
static __attribute__((noinline)) void drum_bar(uint32_t b)
{
    uint32_t l;
    float ch = song.playing ? (float)drm.chaos * (0.5f / 100.0f) : 0.0f;   /* (the prototype's CHAOS / 160 x .5: .5 at
                                                     * its top, 100 %; only while playing) */
    for (l = 0; l < DRL_N; l++) {
        uint32_t px = drm.lock[l] ? drm.lxy[l][0] : drm.x, py = drm.lock[l] ? drm.lxy[l][1] : drm.y;
        drum_gen(drm.pat[l], l, drum_style, px, py, b, ch, drm.dens[l], drm_mirror_level(l) > 0u);
    }
}

/* a 1/16 sounds: its hits (main 2 / 3, mirror 1), unmuted lanes */
static void drum_play_step(uint32_t st)
{
    uint32_t l;
    if (drm.fill_now && st < 16u) {             /* FILL NOW: the rest of this bar, as the cycle's last */
        uint8_t keep = drm.fill, kc = drm.cycle;
        drm.fill = 1;
        drm.cycle = 4;
        drum_bar(3);
        drm.fill = keep;
        drm.cycle = kc;
        drm.fill_now = 0;
    }
    for (l = 0; l < DRL_N; l++) {
        uint32_t r = drm.pat[l][st & 15u];
        if (!r || drm.mute[l])
            continue;
        drum_trig(r == 1u ? l * 2u + 1u : drm_main(l), r);
        drm.hits |= 1u << (r == 1u ? l * 2u + 1u : drm_main(l));
    }
}

/* seq.c click_tick, each block while the transport runs (the audio ISR): adv the sequencer's samples, step the 1/16 it
 * entered (0..15; 0xFF none) and since how many samples (the block's end), bar the bars since the start, six the 1/16's
 * length */
static __attribute__((noinline)) void drum_clock(uint32_t adv, uint32_t step, uint32_t since, uint32_t bar, uint32_t six)
{
    if (drm.pend_step != 0xFFu) {               /* a shuffled 1/16 waiting */
        drm.pend_cd -= (int32_t)adv;
        if (drm.pend_cd <= 0) {
            drum_play_step(drm.pend_step);
            drm.pend_step = 0xFF;
        }
    }
    if (step == 0xFFu)
        return;
    if (step == 0u) {                           /* a bar: its pattern (a style chosen meanwhile now) */
        if (drm.pend_style < DR_STYLES) {
            drum_style = drm.pend_style;
            drm.pend_style = DR_STYLES;
        }
        drm.bar = (uint8_t)(bar % (drm.cycle ? drm.cycle : 1u));
        drum_bar(drm.bar);
        drm.dirty = 0;
    } else if (drm.dirty) {                     /* a change: this bar again, from this step */
        drm.dirty = 0;
        drum_bar(drm.bar);
    }
    drm.step = (uint8_t)step;
    if ((step & 1u) && drm.shuffle > 50u) {     /* the odd 1/16s: later by (2 x SHUFFLE - 1) x a 1/16 */
        drm.pend_step = (uint8_t)step;
        drm.pend_cd = (int32_t)(six * (2u * drm.shuffle - 100u) / 100u) - (int32_t)since;   /* (from the 1/16's start) */
        return;
    }
    drum_play_step(step);
}
static void drum_stop(void) { drm.pend_step = 0xFF; }

/* the map's heat (the screen: drum-mode.md 5.4), 0..255 a cell: each cell's bar 1 (no chaos, no lock), off-beat hits of
 * the kick and snare 2 (x1.6 on an odd 1/16), of the hat and perc half that, a mirror hit .4; normalised. Main loop,
 * when the style, a density or a mirror LEVEL changes */
static uint8_t drm_heat[256];
static uint32_t drm_heat_sig = 0xFFFFFFFFu;
static void drum_heat(void)
{
    static float sc[256];
    float lo = 1e9f, hi = -1e9f;
    uint32_t c, l, i, sig = drum_style;
    uint8_t o[16];
    for (l = 0; l < DRL_N; l++)
        sig = sig * 131u + drm.dens[l] * 7u + (drm_mirror_level(l) > 0u) * 3u;
    sig = sig * 31u + drm.fill * 5u + drm.cycle;
    if (sig == drm_heat_sig)
        return;
    drm_heat_sig = sig;
    for (c = 0; c < 256u; c++) {
        float n = 0;
        for (l = 0; l < DRL_N; l++) {
            drum_gen(o, l, drum_style, c & 15u, c >> 4, 0, 0, drm.dens[l], drm_mirror_level(l) > 0u);
            for (i = 0; i < 16u; i++) {
                if (o[i] > 1u && (i & 3u))
                    n += ((i & 1u) ? 1.6f : 1.0f) * (l < 2u ? 2.0f : 1.0f);
                if (o[i] == 1u)
                    n += 0.4f;
            }
        }
        sc[c] = n;
        lo = fm_minf(lo, n);
        hi = fm_maxf(hi, n);
    }
    for (c = 0; c < 256u; c++) {
        float v = (sc[c] - lo) / fm_maxf(1.0f, hi - lo);
        if (drum_style == 4u)                   /* DUB: five terraces (the prototype's contour) */
            v = (float)(int32_t)(v * 5.0f + 0.5f) / 5.0f;
        drm_heat[c] = (uint8_t)(v * 255.0f);
    }
}
