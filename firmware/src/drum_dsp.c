/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* BEAT-Z's eight drums (D:\Switchblade\drum-mode.md, Phase D.0): synthesised, no samples, after the BEAT-Z prototype's
 * Web Audio voices (its behaviour, not its code). Not engine voices: their own bus, mixed by fx.c mix_block after the
 * four parts (drum_render), so the parts' NVOICE budget is unchanged. Float (the AC79's single-precision FPU), a block
 * at a time; a drum that is silent costs nothing, and with every drum silent drum_render is not called (drum_busy).
 *
 * Four lanes, each a main drum and its mirror, summed into the lane's drive (tanh, gain 1..10x, make-up 1.25 / g^0.55):
 *   0 KICK + SUB, 1 SNARE + CLAP, 2 HAT + OPEN HAT, 3 PERC + COWBELL.
 * The voices (the prototype's; k = the style's kit, below; r = 2^(TUNE / 12)):
 *   KICK   a sine from f * PUNCH (x1.2 on an accent) down to f over kt, exponential; an exponential decay (x1.15 accented);
 *          a 6 ms high-passed noise click at CLICK.                                    knobs TUNE PUNCH DECAY CLICK
 *   SUB    a sine at 0.7 f from 1.4 f (SWEEP) over 30 ms; the kick's decay x1.6.      knobs TUNE SWEEP DECAY LEVEL
 *   SNARE  triangles at 180 and 330 Hz x TONE from x1.18 over 30 ms (decays 110 / 70 ms, DECAY), the tone (1 - SNAP);
 *          noise high-passed at the kit's ss x TONE, at SNAP x1.4, decaying 180 ms (NOISE DECAY; x1.3 accented).
 *                                                                                     knobs TONE SNAP DECAY NOISE DECAY
 *   CLAP   noise band-passed at 1.15 kHz x TONE (Q 1.6): three bursts 11 ms apart (SPREAD), each 1.4 falling to 0.15 in
 *          9 ms, then a 1.1 tail decaying over the kit's cd (DECAY).                   knobs TONE SPREAD DECAY LEVEL
 *   HAT /  one free-running bank of six squares (205.3 304.4 369.6 522.7 540 800 Hz x TUNE) into two band-passes (the
 *   OPEN   kit's hc x COLOUR, and x1.3; Q 1.2), a high-pass at 6.5 kHz and the VCAs: a 1 ms rise, then an exponential
 *          fall (tau DECAY / 4). With CHOKE on a closed hat cuts an open one (in 1 ms).
 *                                                       HAT knobs TUNE COLOUR DECAY DRIVE, OPEN HAT COLOUR CHOKE DECAY LEVEL
 *   PERC   two-operator FM: a sine at the kit's pf x TUNE, its modulator at x RATIO, the index (FM) falling to 1 Hz over
 *          90 ms (x1.5 accented); 150 ms decay (DECAY).                               knobs TUNE FM DECAY RATIO
 *   COWBELL squares at 540 and 800 Hz x TUNE into a band-pass at 900 Hz x TONE (Q 1.2): 0.5 falling to 0.12 in 20 ms,
 *          then out over the kit's cb (DECAY).                                        knobs TUNE TONE DECAY LEVEL
 * A knob's 64 is the style kit's own value; TUNE / TONE +-12 semitones; DECAY x1/4 .. x4; the others 0 .. 2x. Each hit
 * varies its pitch +-1 % and its decay +-3 % (an LFSR), as the prototype's jit(). A main hit sounds at 0.72 (1.3
 * accented), a mirror at its LEVEL x1.1. A retrigger restarts the drum (one voice a drum: 8 at most, the hat bank one). */

enum { DR_KICK, DR_SUB, DR_SNARE, DR_CLAP, DR_HAT, DR_OHAT, DR_PERC, DR_BELL, DR_N,
       DR_TOM_L = DR_N, DR_TOM_M, DR_TOM_H, DR_RIM, DR_ALL };   /* (2026-12-06: the 909's toms and rim, after 9W9) */
#define DR_LANE(d) ((d) < DR_N ? (d) >> 1 : 3u) /* main and mirror share a lane; the toms and rim: PERC's */
enum { DRK_TOMS = DR_N, DRK_RIM, DRK_N };      /* drum_knob's rows: the eight, the toms (one row for the three), the rim */
static uint32_t dr_krow(uint32_t d) { return d < DR_N ? d : d == DR_RIM ? DRK_RIM : DRK_TOMS; }
#define DR_STYLES 8

/* the kits of the prototype's eight styles (STY[].k), in order TEKNO ACID BREAKS ELECTRO DUB RAVE TRAP JUNGLE */
typedef struct {
    float kf, kp, kt, kd, ck;                   /* KICK: Hz, sweep start x, sweep time s, decay s, click level */
    float ss, sb;                               /* SNARE: noise high-pass Hz, snap (noise share) */
    float hc, hd, ho;                           /* HAT: band-pass Hz, closed / open decay s */
    float cd;                                   /* CLAP: tail decay s */
    float pf, pr, dr;                           /* PERC: Hz, ratio, index x f */
    float cb;                                   /* COWBELL: decay s */
} drum_kit_t;
static const drum_kit_t DRUM_KIT[DR_STYLES] = {
    {48, 4, .05f, .5f, .5f, 1400, .45f, 8200, .05f, .32f, .16f, 620, 1.41f, 2.2f, .25f},     /* TEKNO */
    {56, 5, .03f, .3f, .9f, 2200, .35f, 9500, .035f, .22f, .12f, 880, 2.0f, 3, .18f},        /* ACID */
    {62, 3, .03f, .25f, .6f, 1000, .6f, 7400, .06f, .4f, .2f, 420, 1.5f, 1.6f, .3f},         /* BREAKS */
    {44, 2.5f, .08f, .8f, .2f, 2600, .3f, 9000, .04f, .3f, .14f, 1240, 3.5f, 1.8f, .35f},    /* ELECTRO */
    {40, 2, .09f, .9f, .15f, 900, .55f, 6800, .08f, .5f, .3f, 330, 1.0f, 1.3f, .4f},         /* DUB */
    {52, 6, .04f, .4f, 1, 1800, .4f, 8800, .045f, .28f, .15f, 740, 2.76f, 3.4f, .2f},        /* RAVE */
    {42, 2, .1f, 1.1f, .4f, 2000, .4f, 9800, .03f, .25f, .18f, 960, 1.98f, 2.4f, .22f},      /* TRAP */
    {58, 3.5f, .035f, .3f, .7f, 1300, .55f, 7800, .05f, .35f, .2f, 1500, 1.2f, 1.2f, .2f},   /* JUNGLE */
};
/* the knobs: 4 a drum (SOUND page), 0..127, 64 = the kit's own value */
enum { DK_A, DK_B, DK_C, DK_D };
static uint8_t drum_knob[DRK_N][4] = {
    {64, 64, 64, 64},                           /* KICK  TUNE PUNCH DECAY CLICK */
    {64, 64, 64, 0},                            /* SUB   TUNE SWEEP DECAY LEVEL (0: the mirror off) */
    {64, 64, 64, 64},                           /* SNARE TONE SNAP DECAY NOISE DECAY */
    {64, 64, 64, 51},                           /* CLAP  TONE SPREAD DECAY LEVEL (the prototype's 40 %) */
    {64, 64, 64, 25},                           /* HAT   TUNE COLOUR DECAY DRIVE (its 20 %) */
    {64, 127, 64, 44},                          /* OPEN  COLOUR CHOKE DECAY LEVEL (35 %) */
    {64, 64, 64, 64},                           /* PERC  TUNE FM DECAY RATIO */
    {64, 64, 64, 0},                            /* BELL  TUNE TONE DECAY LEVEL */
    {64, 64, 64, 64},                           /* TOMS  TUNE DECAY STICK SWEEP (the three: LO MID HI) */
    {64, 64, 64, 64},                           /* RIM   TUNE DECAY NOISE LEVEL */
};
static const float DR_LANE_DRV[4] = {.45f, .30f, 0, .30f};   /* KICK SNARE PERC: the prototype's (HAT: its knob) */
static uint8_t drum_style;                      /* the kit's style, 0..7 */
static uint16_t drum_bus_q8 = 256;              /* the DRUM bus level (MAP's SELECT), Q8 */

/* a knob as a factor: 64 = 1; DECAY-like x1/4 .. x4, tune-like 2^(+-12 st), linear 0 .. 2 */
static float dk_exp(uint32_t v, float oct) { return fm_exp2f(((float)v - 64.0f) * (oct / 64.0f)); }
static float dk_lin(uint32_t v) { return (float)v * (1.0f / 64.0f); }

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } dr_biq_t;
static void dr_bp(dr_biq_t *q, float f, float Q)        /* RBJ band-pass, 0 dB peak */
{
    float w = FM_TWO_PI * fm_clampf(f, 20.0f, 18000.0f) / FS, s = fm_sinf(w), c = fm_cosf(w), al = s / (2.0f * Q), a0 = 1.0f / (1.0f + al);
    q->b0 = al * a0;
    q->b1 = 0;
    q->b2 = -al * a0;
    q->a1 = -2.0f * c * a0;
    q->a2 = (1.0f - al) * a0;
}
static void dr_hp(dr_biq_t *q, float f, float Q)        /* RBJ high-pass */
{
    float w = FM_TWO_PI * fm_clampf(f, 20.0f, 18000.0f) / FS, s = fm_sinf(w), c = fm_cosf(w), al = s / (2.0f * Q), a0 = 1.0f / (1.0f + al);
    q->b0 = (1.0f + c) * 0.5f * a0;
    q->b1 = -(1.0f + c) * a0;
    q->b2 = q->b0;
    q->a1 = -2.0f * c * a0;
    q->a2 = (1.0f - al) * a0;
}
static inline __attribute__((always_inline)) float dr_biq(dr_biq_t *q, float x)   /* transposed direct form II */
{
    float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}

/* one drum: its state (what a voice needs; unused fields idle) */
typedef struct {
    uint8_t on;
    uint32_t t;                                 /* samples since the hit */
    float ph, ph2, f, fend, fmul;               /* oscillator(s): phase in turns, frequency now, its target, its sweep */
    float a, amul;                              /* the amplitude, its decay a sample */
    float b, bmul;                              /* a second envelope (snare 330 Hz / noise, the click, the FM index) */
    float c, cmul;                              /* a third (snare noise) */
    float g;                                    /* the hit's gain */
    float x1, x2;                               /* a small state (the clap's burst spacing, the cowbell's 2nd stage) */
    dr_biq_t q;                                 /* its filter */
} drum_v_t;
static drum_v_t dv[DR_ALL];
static struct {                                 /* the hat bank: six squares, two band-passes, a high-pass, two VCAs */
    uint32_t ph[6], inc[6];
    dr_biq_t b1, b2, hp;
    float vc, vo, cmul, omul, crise, orise, ctop, otop;   /* closed / open VCA, their fall, rise a sample, peaks */
    uint32_t ct, ot;                            /* samples since each hit */
    uint8_t on;
} hb;
static const float HAT_F[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
static dr_biq_t dr_rim2, dr_rimhp;              /* the rim's second band-pass (x2.286) and its high-pass */
static uint32_t dr_lfsr = 0x1234567u;
static inline __attribute__((always_inline)) float dr_noise(void)   /* -1 .. 1 */
{
    dr_lfsr ^= dr_lfsr << 13;
    dr_lfsr ^= dr_lfsr >> 17;
    dr_lfsr ^= dr_lfsr << 5;
    return (float)(int32_t)dr_lfsr * (1.0f / 2147483648.0f);
}
static float dr_jit(float a) { return 1.0f + dr_noise() * a; }      /* the prototype's jit(): +-a */
/* a sine of a phase in turns, cheap (a drum needs no more): two parabolas and a refinement, error under 0.1 % */
static inline __attribute__((always_inline)) float dr_sin(float ph)
{
    float x = ph - fm_floorf(ph + 0.5f), y = 8.0f * x * (1.0f - 2.0f * fm_fabsf(x));   /* [-0.5, 0.5) */
    return y * (0.775f + 0.225f * fm_fabsf(y));
}
/* tanh, cheap: x (27 + x^2) / (27 + 9 x^2) to +-3, then +-1 (within 2 %; the lane's drive) */
static inline __attribute__((always_inline)) float dr_tanh(float x)
{
    float z;
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    z = x * x;
    return x * (27.0f + z) / (27.0f + 9.0f * z);
}
/* the decay a sample of a fall to 1e-4 over s seconds (the prototype's exponentialRampToValueAtTime(.0001, t + s)) */
static float dr_fall(float s) { return fm_expf(-9.2103f / (fm_maxf(s, 0.001f) * FS)); }
static float dr_glide(float from, float to, float s) { return fm_expf(fm_logf(to / from) / (fm_maxf(s, 0.001f) * FS)); }

static uint8_t drum_busy;                       /* a drum sounding: mix_block calls drum_render */
static uint8_t drum_lane_on;                    /* lanes with a drum sounding this block */

/* a hit: drum d, kind 1 mirror, 2 hit, 3 accent (the prototype's r) */
static __attribute__((noinline)) void drum_trig(uint32_t d, uint32_t kind)
{
    const drum_kit_t *k = &DRUM_KIT[drum_style % DR_STYLES];
    const uint8_t *kn = drum_knob[dr_krow(d % DR_ALL)];
    drum_v_t *v = &dv[d % DR_ALL];
    int acc = kind == 3u;
    float g = kind == 1u ? (float)kn[DK_D] * (1.1f / 127.0f) : acc ? 1.3f : 0.72f, f, dec;
#ifdef DRUM_TRIG_HOOK
    DRUM_TRIG_HOOK(d, kind);                    /* (tests/drum_test.c: each hit) */
#endif
    if (kind == 1u && !kn[DK_D])
        return;                                 /* (a mirror at LEVEL 0: off) */
    if (d == DR_HAT || d == DR_OHAT) {          /* the hat bank */
        int open = d == DR_OHAT;
        float r = dk_exp(drum_knob[DR_HAT][DK_A], 1.0f), col = dk_exp(kn[open ? DK_A : DK_B], 1.0f), hc = k->hc * col * r;
        uint32_t i;
        for (i = 0; i < 6u; i++)
            hb.inc[i] = (uint32_t)(HAT_F[i] * r * (4294967296.0f / FS));
        dr_bp(&hb.b1, hc, 1.2f);
        dr_bp(&hb.b2, hc * 1.3f, 1.2f);
        dr_hp(&hb.hp, 6500.0f, 0.707f);
        if (open) {
            hb.otop = (kind == 1u ? g * 0.9f / 1.1f : (acc ? 0.95f : 0.7f)) * 1.6f;
            hb.orise = hb.otop / (0.001f * FS);
            hb.omul = fm_expf(-1.0f / (k->ho * dk_exp(kn[DK_C], 2.0f) * dr_jit(0.05f) * 0.25f * FS));
            hb.ot = 0;
            hb.vo = fm_minf(hb.vo, hb.otop);
        } else {
            hb.ctop = (acc ? 0.95f * 1.15f : 0.7f) * 1.6f;
            hb.crise = hb.ctop / (0.001f * FS);
            hb.cmul = fm_expf(-1.0f / (k->hd * dk_exp(kn[DK_C], 2.0f) * dr_jit(0.05f) * 0.25f * FS));
            hb.ct = 0;
            if (drum_knob[DR_OHAT][DK_B] >= 64u)
                hb.ot = 0xFFFFFFFFu;            /* CHOKE: the open hat goes (in 1 ms: drum_hats) */
        }
        hb.on = 1;
        drum_busy = 1;
        return;
    }
    v->on = 1;
    v->t = 0;
    v->g = g;
    switch (d) {
    case DR_KICK:
    case DR_SUB:
        f = DRUM_KIT[drum_style % DR_STYLES].kf * dk_exp(kn[DK_A], 1.0f) * dr_jit(0.01f);
        if (d == DR_SUB) {                      /* (its own DECAY knob: x1.6 the kick's as the kit sets it) */
            f *= 0.7f;
            dec = k->kd * 1.6f * dk_exp(kn[DK_C], 2.0f) * dr_jit(0.03f);
            v->f = f * (1.0f + 0.4f * dk_lin(kn[DK_B]));
            v->fmul = v->f > f ? dr_glide(v->f, f, 0.03f) : 1.0f;
            v->b = 0;
        } else {
            dec = k->kd * dk_exp(kn[DK_C], 2.0f) * dr_jit(0.03f) * (acc ? 1.15f : 1.0f);
            v->f = f * fm_maxf(1.0f, 1.0f + (k->kp * (acc ? 1.2f : 1.0f) - 1.0f) * dk_lin(kn[DK_B]));
            v->fmul = v->f > f ? dr_glide(v->f, f, k->kt) : 1.0f;
            v->b = k->ck * dk_lin(kn[DK_D]);    /* the click */
            v->bmul = dr_fall(0.006f);
            dr_hp(&v->q, 2500.0f, 0.707f);
        }
        v->fend = f;
        v->a = 1.1f;
        v->amul = dr_fall(dec);
        break;
    case DR_SNARE: {
        float r = dk_exp(kn[DK_A], 1.0f), sb = fm_clampf(k->sb * dk_lin(kn[DK_B]), 0.0f, 1.0f);
        v->f = 180.0f * r * 1.18f;              /* (330 Hz: 11/6 of it) */
        v->fend = 180.0f * r;
        v->fmul = dr_glide(1.18f, 1.0f, 0.03f);
        v->a = 1.0f - sb;                       /* the 180 Hz triangle */
        v->amul = dr_fall(0.11f * dk_exp(kn[DK_C], 2.0f));
        v->b = (1.0f - sb) * 0.6f;              /* the 330 Hz */
        v->bmul = dr_fall(0.07f * dk_exp(kn[DK_C], 2.0f));
        v->c = sb * 1.4f;                       /* the noise */
        v->cmul = dr_fall(0.18f * dk_exp(kn[DK_D], 2.0f) * dr_jit(0.05f) * (acc ? 1.3f : 1.0f));
        dr_hp(&v->q, k->ss * r, 0.707f);
        break;
    }
    case DR_CLAP:
        dr_bp(&v->q, 1150.0f * dk_exp(kn[DK_A], 1.0f), 1.6f);
        v->x1 = 0.011f * FS * fm_maxf(0.25f, dk_lin(kn[DK_B]));   /* burst spacing, samples */
        v->amul = dr_fall(0.009f * 9.2103f / fm_logf(1.4f / 0.15f));   /* (1.4 -> 0.15 in 9 ms) */
        v->bmul = dr_fall(k->cd * dk_exp(kn[DK_C], 2.0f));
        v->a = 1.4f;
        break;
    case DR_PERC: {
        float fp = k->pf * dk_exp(kn[DK_A], 1.0f) * dr_jit(0.008f);
        v->f = fp;
        v->fend = fp * k->pr * dk_exp(kn[DK_D], 1.0f);   /* the modulator */
        v->b = fp * k->dr * dk_lin(kn[DK_B]) * (acc ? 1.5f : 1.0f);   /* the index, Hz of deviation */
        v->bmul = v->b > 1.0f ? dr_glide(v->b, 1.0f, 0.09f) : 1.0f;
        v->a = 0.5f;
        v->amul = dr_fall(0.15f * dk_exp(kn[DK_C], 2.0f));
        break;
    }
    /* the 909's toms (9W9's er99_tom909): three triangles at f, 1.5 f, 2.75 f through a diode, the pitch from f x SWEEP
     * down over 200 / 180 / 160 ms, decays DECAY / 110 / 70 ms, an 8 ms stick of band-passed noise */
    case DR_TOM_L:
    case DR_TOM_M:
    case DR_TOM_H: {
        static const float TF[3] = {68.0f, 102.0f, 132.0f}, TS[3] = {200.0f, 180.0f, 160.0f}, TD[3] = {1700.0f, 1050.0f, 1100.0f};
        uint32_t i = d - DR_TOM_L;
        float fb = TF[i] * dk_exp(kn[DK_A], 1.0f) * dr_jit(0.01f);
        v->fend = fb;
        v->f = fb * (1.0f + 0.12f * dk_lin(kn[DK_D]));
        v->fmul = v->f > fb ? dr_glide(v->f, fb, TS[i] * 0.001f) : 1.0f;
        v->ph = v->ph2 = v->x1 = 0.25f;
        v->a = 1.0f;
        v->amul = fm_expf(-11.513f / (TD[i] * 0.001f * dk_exp(kn[DK_B], 2.0f) * dr_jit(0.03f) * FS));   /* (to 1e-5, as 9W9) */
        v->b = 0.55f;
        v->bmul = fm_expf(-11.513f / (0.110f * FS));
        v->c = 0.45f;
        v->cmul = fm_expf(-11.513f / (0.070f * FS));
        v->x2 = 0.27f * dk_lin(kn[DK_C]);       /* the stick (9W9: attack 0.18 x 1.5) */
        v->g = g * 0.55f * 1.6f;
        dr_bp(&v->q, 1200.0f, 1.2f);
        break;
    }
    case DR_RIM: {                              /* the 909's rim (9W9's er99_rim909): two samples of noisy impulse into
                                                 * band-passes at TUNE and x2.286 (Q 10, their peak gain Q), a 200 ms
                                                 * (DECAY) fall, a diode, a 120 Hz high-pass */
        float t = 210.0f * dk_exp(kn[DK_A], 1.0f);
        dr_bp(&v->q, t, 10.0f);
        v->x1 = 2.0f;                           /* (the impulse's samples left) */
        v->x2 = 0.35f * dk_lin(kn[DK_C]);       /* its noise */
        v->a = 1.0f;
        v->amul = fm_expf(-11.513f / (0.2f * dk_exp(kn[DK_B], 2.0f) * FS));
        dr_bp(&dr_rim2, t * 2.286f, 11.0f);
        dr_hp(&dr_rimhp, 120.0f, 0.707f);
        v->g = g * dk_lin(kn[DK_D]) * 1.1f;
        break;
    }
    default: {                                  /* DR_BELL */
        float r = dk_exp(kn[DK_A], 1.0f);
        v->f = 540.0f * r;
        v->fend = 800.0f * r;
        dr_bp(&v->q, 900.0f * r * dk_exp(kn[DK_B], 1.0f), 1.2f);
        v->a = 0.5f;
        v->amul = dr_glide(0.5f, 0.12f, 0.02f);
        v->x2 = 0.12f;
        v->bmul = dr_fall(k->cb * dk_exp(kn[DK_C], 2.0f));
        break;
    }
    }
    drum_busy = 1;
}

/* the voices, a block each into their lane's buffer (+=); 0 = silent now (the voice ends) */
static float dr_lane[4][CTL], dr_sum[CTL];
static __attribute__((noinline)) int drum_kick(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float s = dr_sin(v->ph) * v->a;
        v->ph += v->f * (1.0f / FS);
        v->ph -= (float)(int32_t)v->ph;
        if (v->f > v->fend)
            v->f *= v->fmul;
        v->a *= v->amul;
        if (v->b > 1e-4f) {                     /* the click */
            s += dr_biq(&v->q, dr_noise()) * v->b;
            v->b *= v->bmul;
        }
        o[i] += s * v->g;
    }
    return v->a > 1e-4f;
}
static float dr_tri(float ph) { float x = ph - (float)(int32_t)ph; return 4.0f * fm_fabsf(x - 0.5f) - 1.0f; }
static __attribute__((noinline)) int drum_snare(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float s = dr_tri(v->ph) * v->a + dr_tri(v->ph2) * v->b + dr_biq(&v->q, dr_noise()) * v->c;
        v->ph += v->f * (1.0f / FS);
        v->ph2 += v->f * (11.0f / 6.0f / FS);
        v->ph -= (float)(int32_t)v->ph;
        v->ph2 -= (float)(int32_t)v->ph2;
        if (v->f > v->fend)
            v->f *= v->fmul;
        v->a *= v->amul;
        v->b *= v->bmul;
        v->c *= v->cmul;
        o[i] += s * v->g;
    }
    return v->a > 1e-4f || v->c > 1e-4f;
}
static __attribute__((noinline)) int drum_clap(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++, v->t++) {
        float t = (float)v->t, e;
        if (t < 3.0f * v->x1) {                 /* the three bursts */
            float u = t - v->x1 * (float)(int32_t)(t / v->x1);
            if (u < 1.0f)
                v->a = 1.4f;
            e = v->a;
            v->a *= v->amul;
        } else {                                /* the tail */
            if (v->b == 0.0f)
                v->b = 1.1f;
            e = v->b;
            v->b *= v->bmul;
        }
        o[i] += dr_biq(&v->q, dr_noise()) * e * v->g;
    }
    return v->t < 4u * (uint32_t)v->x1 || v->b > 1e-4f;
}
static __attribute__((noinline)) int drum_perc(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float m = dr_sin(v->ph2) * v->b;       /* the modulator, Hz of deviation */
        o[i] += dr_sin(v->ph) * v->a * v->g;
        v->ph += (v->f + m) * (1.0f / FS);
        v->ph2 += v->fend * (1.0f / FS);
        v->ph -= fm_floorf(v->ph);
        v->ph2 -= (float)(int32_t)v->ph2;
        if (v->b > 1.0f)
            v->b *= v->bmul;
        v->a *= v->amul;
    }
    return v->a > 1e-4f;
}
static __attribute__((noinline)) int drum_bell(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float s = (v->ph < 0.5f ? 1.0f : -1.0f) + (v->ph2 < 0.5f ? 1.0f : -1.0f);
        v->ph += v->f * (1.0f / FS);
        v->ph2 += v->fend * (1.0f / FS);
        v->ph -= (float)(int32_t)v->ph;
        v->ph2 -= (float)(int32_t)v->ph2;
        if (v->a > v->x2)                       /* 0.5 -> 0.12 in 20 ms, then out over cb */
            v->a *= v->amul;
        else
            v->a *= v->bmul;
        o[i] += dr_biq(&v->q, s * 0.5f) * v->a * v->g;
    }
    return v->a > 1e-4f;
}
static __attribute__((noinline)) int drum_hats(float *o, uint32_t n)
{
    uint32_t i, k;
    for (i = 0; i < n; i++) {
        float s, x, vc, vo;
        int32_t c = 0;
        for (k = 0; k < 6u; k++) {              /* (the six squares' signs, summed as integers: -6 .. 6) */
            hb.ph[k] += hb.inc[k];
            c += (int32_t)hb.ph[k] >> 31;       /* -1 high, 0 low */
        }
        s = (float)(-2 * c - 6) * 0.18f;
        x = dr_biq(&hb.hp, dr_biq(&hb.b1, s) + dr_biq(&hb.b2, s));
        if (hb.ct < (uint32_t)(0.001f * FS))    /* closed: 1 ms up, then down */
            hb.vc = fm_minf(hb.vc + hb.crise, hb.ctop);
        else
            hb.vc *= hb.cmul;
        hb.ct++;
        if (hb.ot == 0xFFFFFFFFu)               /* choked: out in 1 ms */
            hb.vo = fm_maxf(0.0f, hb.vo - hb.otop / (0.001f * FS));
        else if (hb.ot++ < (uint32_t)(0.001f * FS))
            hb.vo = fm_minf(hb.vo + hb.orise, hb.otop);
        else
            hb.vo *= hb.omul;
        vc = hb.vc;
        vo = hb.vo;
        o[i] += x * (vc + vo);
    }
    return hb.vc > 1e-4f || hb.vo > 1e-4f;
}

/* the 909's diode on a triangle (|x| <= 1): tanh(2 x) / tanh(2) as an odd quintic through its ends and their slopes (no
 * divide; within 6 % at |x| = .5) */
static inline __attribute__((always_inline)) float dr_diode2(float x)
{
    float z = x * x;
    return x * (2.0746f + z * (-1.7235f + z * 0.6489f));
}
/* the toms: three triangles (the 909's: a phase in turns, each through the diode), the stick */
static __attribute__((noinline)) int drum_tom(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float f = v->f * (1.0f / FS), y;
        v->ph += f;
        v->ph -= (float)(int32_t)v->ph;
        y = dr_diode2(dr_tri(v->ph)) * v->a;
        if (v->b > 1e-4f) {
            v->ph2 += f * 1.5f;
            v->ph2 -= (float)(int32_t)v->ph2;
            y += dr_diode2(dr_tri(v->ph2)) * v->b;
            v->b *= v->bmul;
        }
        if (v->c > 1e-4f) {
            v->x1 += f * 2.75f;
            v->x1 -= (float)(int32_t)v->x1;
            y += dr_diode2(dr_tri(v->x1)) * v->c;
            v->c *= v->cmul;
        }
        if (v->x2 > 1e-4f) {                    /* the stick: 8 ms */
            y += dr_biq(&v->q, dr_noise()) * v->x2 * 1.5f;
            v->x2 *= 0.9721f;                   /* (exp(-11.513 / (8 ms x 44.1 kHz))) */
        }
        if (v->f > v->fend)
            v->f *= v->fmul;
        v->a *= v->amul;
        o[i] += y * v->g;
    }
    return v->a > 1e-4f;
}
/* the rim: the impulse into its two band-passes (the second dr_rim2), a diode, the high-pass (dr_rimhp) */
static __attribute__((noinline)) int drum_rim(drum_v_t *v, float *o, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float e = 0, y;
        if (v->x1 > 0.0f) {
            e = 1.0f + dr_noise() * v->x2;
            v->x1 -= 1.0f;
        }
        y = (dr_biq(&v->q, e) * 60.0f + dr_biq(&dr_rim2, e) * 32.0f) * 10.0f * v->a;   /* (x Q: their peak gain Q) */
        y = dr_tanh(1.4f * y) * 1.1259f;        /* (the 909's drive 1.4: / tanh(1.4)) */
        o[i] += dr_biq(&dr_rimhp, y) * v->g;
        v->a *= v->amul;
    }
    return v->a > 1e-4f;
}

/* the lanes' drive: gain 1 .. 10 into tanh, make-up 1.25 / g^0.55 (the prototype's laneIn[].i / .o), then the bus into
 * the mix (Q15-ish, the parts' scale: DRUM_Q at full) */
#define DRUM_Q 28000.0f                         /* (D.1: the drums at their kits peak ~12.7 k, the parts ~16 k at LEVEL 100) */
static __attribute__((noinline)) void drum_render(int32_t *ml, int32_t *mr, uint32_t n)
{
    uint32_t d, i, l, lanes = 0;
    float drv, gin, gout, bus = (float)drum_bus_q8 * (DRUM_Q * 0.7f / 256.0f);
    for (l = 0; l < 4u; l++)
        for (i = 0; i < n; i++)
            dr_lane[l][i] = 0;
    for (d = 0; d < DR_ALL; d++) {
        drum_v_t *v = &dv[d];
        int on;
        if (d == DR_HAT || d == DR_OHAT || !v->on)
            continue;
        on = d <= DR_SUB ? drum_kick(v, dr_lane[0], n) : d == DR_SNARE ? drum_snare(v, dr_lane[1], n) :
             d == DR_CLAP ? drum_clap(v, dr_lane[1], n) : d == DR_PERC ? drum_perc(v, dr_lane[3], n) :
             d == DR_BELL ? drum_bell(v, dr_lane[3], n) : d == DR_RIM ? drum_rim(v, dr_lane[3], n) :
             drum_tom(v, dr_lane[3], n);
        v->on = (uint8_t)on;
        lanes |= 1u << DR_LANE(d);
    }
    if (hb.on) {
        hb.on = (uint8_t)drum_hats(dr_lane[2], n);
        lanes |= 4u;
    }
    for (i = 0; i < n; i++)
        dr_sum[i] = 0;
    for (l = 0; l < 4u; l++) {
        if (!((lanes >> l) & 1u))
            continue;
        drv = l == 2u ? (float)drum_knob[DR_HAT][DK_D] * (1.0f / 127.0f) : DR_LANE_DRV[l];
        gin = 1.0f + drv * 9.0f;
        gout = 1.25f / fm_powf(gin, 0.55f);
        for (i = 0; i < n; i++)
            dr_sum[i] += dr_tanh(dr_lane[l][i] * gin) * gout;
    }
    for (i = 0; i < n; i++) {
        int32_t s = (int32_t)(dr_sum[i] * bus);
        ml[i] += s;
        mr[i] += s;
    }
    drum_lane_on = (uint8_t)lanes;
    drum_busy = 0;
    for (d = 0; d < DR_ALL; d++)
        drum_busy |= dv[d].on;
    drum_busy |= hb.on;
}
