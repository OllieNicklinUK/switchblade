/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* PERFORM: the effects of the FX hold layer, on the master. A key pressed while FX is held belongs to the
 * layer (seq.c keyboard_block): it plays no note, sends no MIDI, records nothing, and holds its effect until
 * it is let go (ui_input.c opens the layer and shows the map). The 16 white keys (F3 .. G5) hold the effect the map
 * gives them (perf_map: the settings, ui_layer.c; any effect on any key, or none). The default (PF_DEF, 1.1.5's
 * keys and the two of 1.2 after them):
 *   REPEAT 1/8 1/16 1/32, REVERSE, LPF | HPF, TAPE STOP, FREEZE, OCT UP, OCT DN, FLANGER, PHASER, REV THROW, ECHO
 *   THROW (1.5.1, D5 E5);  the other 2 white keys nothing; black keys 1..4 (F#3 G#3 A#3 C#4): tracks 1..4 muted while
 *   held (not P_MUTE, never saved).
 * REV THROW / ECHO THROW (1.5.1): while held every track's reverb / delay send is full (as REV / DLY 127; perf_throw),
 * ECHO THROW also lifts the delay's feedback to 0.7 if it is lower (fx.c fx_buses); both glide in and out over 11.6 ms
 * (THR_SLOPE). Let go, the sends are the tracks' own again and what the buses hold rings out. The buses are the song's
 * (no RAM of their own); the tracks' REV / DLY / FDBK values are never touched (nothing saved, nothing recorded).
 * REPEAT and REVERSE start on the next 1/16 (at once while stopped); the others at once; all end when let go,
 * with a 2.9 ms ramp. Effects of different kinds stack; of the buffer ones (REPEAT, REVERSE, TAPE STOP,
 * FREEZE, OCT UP, OCT DN) the last pressed plays, and letting it go returns to the one held before.
 * OCT UP / OCT DN: a harmonizer, the mix an octave up / down beside itself (after the author's earlier
 * fxHarmonizer, the classic rotating-delay shifter): two read taps of a delay sweep 128 .. 2176 samples, half a sweep apart, at the
 * speed that makes the pitch 2x / 0.5x; a raised-cosine cross-fade (the sine table) hides each tap's jump
 * back; reads between samples, linear. Left and right apart, at 44.1 kHz in the loop's frames (4096 of
 * them). Out: 0.56 the live mix + 0.7 the shifted one (its 0.55, 0.7). While it plays, DEPTH (KNOB 4) is its
 * SHIMMER instead of the level: the shifted sound fed back into its own delay (0 .. 0.82, through the soft
 * clip): with OCT UP each pass climbs another octave.
 * FLANGER (1.2): left and right each through a short delay swept 0.5 .. 8 ms (a squared triangle: longer near the
 * short end, where the comb sweeps fastest), a bar a sweep in time with the transport (the 1/16 clock), the right a
 * quarter of it behind the left; feedback 0.5 (through the soft clip); out (x + delayed) / 2 * 0.85: the comb's peaks
 * and DC +2 dB, its notches -17 dB, white noise -4 dB. Its own line (fl_buf, 356 frames: 1.4 KB; the loop's buffer is the buffer
 * effects', which it stacks with); heard once the line holds 8 ms (8 ms after the press).
 * PHASER (1.2): four first-order all-pass stages a side (the classic four-stage pedal), their break swept 150 Hz ..
 * 4.8 kHz (log; a triangle of half a bar, the right a quarter of it behind; the coefficients a block at a time), the
 * last stage's output fed back (0.4) into the first; out (x + all-passed) / 2 * 0.9: two notches moving, the peaks
 * +1.6 dB, white noise -1 .. -3.5 dB. KNOB 4 DEPTH is the FLANGER's and the PHASER's level too (OCT UP /
 * DN playing: full, KNOB 4 its shimmer).
 * The buffer: the SLICER's recordings (sl_buf, 32 KB) borrowed as one stereo loop of 8192 frames at 22.05 kHz
 * (371 ms). While borrowed, STUT tracks play live; their recordings are dropped afterwards. A REPEAT 1/8 or
 * REVERSE longer than the loop at the tempo (below 81 BPM) does nothing (the map shows it dimmed).
 * KNOB 1..4 with FX: the macros FILTER (the LPF / HPF), CRUSH, THROW (the dry mix into the delay and reverb
 * sends), DEPTH (the buffer effects' level, FLANGER's and PHASER's; OCT UP / DN: the shimmer).
 * MENU > FX LATCH ON (#40, a hand that cannot hold FX, a key and a knob together): a key pressed with FX turns its
 * effect on, the next press turns it off (perf_latched; letting the key or FX go does nothing), the macros keep
 * their values when FX is let go, FX + OCT- turns everything off (ui_layer.c), so does the menu or a dialog.
 * Chain: [REPEAT / REVERSE / TAPE / FREEZE] -> LPF -> HPF -> CRUSH -> FLANGER -> PHASER, after the master level and
 * before master_out (the limiter); THROW and the mutes act before the buses (fx.c mix_block / mix_part).
 * Idle (no key, no knob, no ramp left) every stage is skipped: the output is bit-identical. */
/* the effects (their numbers are stored: the key map in the settings, ui_layer.c perf_map_put; append-only, before
 * PF_M1), then the mutes of the black keys */
enum { PF_R8, PF_R16, PF_R32, PF_REV, PF_LPF, PF_HPF, PF_TAPE, PF_FRZ, PF_OUP, PF_ODN, PF_FLG, PF_PHS,
       PF_RTHR, PF_ETHR,                      /* 1.5.1: REV THROW, ECHO THROW */
       PF_GLCH, PF_BILD, PF_DOWN, PF_GATE, PF_PUMP, PF_RAND, PF_CRSH,   /* the scenes plan G.5 (2026-11-21), below */
       PF_M1, PF_N = PF_M1 + NTRK };
#define PF_NFX PF_M1                          /* the effects a white key can hold */
#define PF_KEYS 16u                           /* the white keys F3 .. G5 */
#define PF_BIT(e) (1u << (e))
#define PF_REPEAT 0x7u                                         /* the three REPEAT rates */
#define PF_Q (PF_REPEAT | PF_BIT(PF_REV))                      /* start on the 1/16 */
#define PF_HARM (PF_BIT(PF_OUP) | PF_BIT(PF_ODN))
#define PF_BUF (PF_REPEAT | PF_BIT(PF_REV) | PF_BIT(PF_TAPE) | PF_BIT(PF_FRZ) | PF_HARM | PF_BIT(PF_GLCH) | PF_BIT(PF_BILD) | \
                PF_BIT(PF_DOWN))                       /* (GLITCH, BUILD, DOWNLIFTER take the buffer too, G.5) */
#define PF_MUTE (((1u << NTRK) - 1u) << PF_M1)
#define PF_MOD (PF_BIT(PF_FLG) | PF_BIT(PF_PHS))   /* FLANGER, PHASER: their own stages after CRUSH */
#define PB_FRAMES (NTRK * SL_LEN / 2u)        /* stereo frames in sl_buf: 8192, 371 ms at 22.05 kHz */
#define PB_MAX (2u * PB_FRAMES)               /* the longest loop, 44.1 kHz samples */
#define PB_TAPE 32000u                        /* TAPE STOP takes 1 beat, at most this (it lags a quarter of it) */
#define PB_FREC 4096u                         /* FREEZE: frames it records (186 ms) */
#define PB_GRAIN 2048u                        /* .. its two overlapping grains, samples (46 ms) */
#define HB_MASK 4095u                         /* OCT UP / DN: the delay's frames (of the loop's 8192) */
#define HB_BASE 128u                          /* .. the taps' shortest delay, samples; the sweep: 2048 */
#define HB_FB 269                             /* .. KNOB 4 (0 .. 100) -> the shimmer, Q15: 0 .. 0.82 */
#define PF_TOP (63 << 8)                      /* filter cutoff index, Q8 (PF_SVF): the LPF's open end */
#define PF_LOW (14 << 8)                      /* .. the LPF sweep's end, the HPF sweep's (and K1's) top */
enum { BM_NONE, BM_LOOP, BM_TAPE, BM_FRZ, BM_HARM, BM_GLCH };
/* GLITCH's moves (perf_glitch_plan / perf_glitch): 1..4 as before the plan 2026-12-03 (the centre's), then the sides' */
enum { GM_NONE, GM_TREP, GM_REV, GM_ODN, GM_SIL, GM_STUT, GM_RAT, GM_CHOP, GM_TAPE };
/* the sequencer's 1/16 grid this block (seq.c click_tick; defined there, included after this file) */
static uint32_t clk_blk_pos, clk_blk_step, clk_blk_adv, clk_bar;
static uint8_t clk_blk_ok;
static void perf_glitch_plan(uint32_t n);
#ifndef GLITCH_HOOK                           /* (tests/glitch_test.c: each move planned, at its tick's offset in the block) */
#define GLITCH_HOOK(off, step, half, move, len) ((void)0)
#endif
#define FL_LEN 356u                           /* FLANGER: its line's frames (8.1 ms: FL_MAX + 2) */
#define FL_MIN 22u                            /* .. the delay's sweep, samples: 0.5 .. 8 ms */
#define FL_MAX 353u
#define FL_FB 16384                           /* .. the feedback, Q15: 0.5 */
#define PH_ST 4u                              /* PHASER: all-pass stages a side (two notches, the classic pedal's) */
#define PH_FB 13107                           /* .. the feedback, Q15: 0.4 */
#define THR_SLOPE 64                          /* REV / ECHO THROW: the sends' glide a sample, Q15 (11.6 ms end to end) */
#define THR_FB 22938                          /* ECHO THROW: the delay's feedback while held at least this, Q15 (0.7) */

/* the white keys' effects by default (the scenes plan G.5, 2026-11-21: GLOBAL's chips, the same on every page's FX
 * layer): R16 R32 REV GLCH | LPF HPF BILD DOWN | TAPE FRZ GATE PUMP | ECHO RVTH RAND CRSH. REPEAT 1/8, OCT UP / DN,
 * FLANGER and PHASER left the default map (the map can still place them). A key a user mapped keeps its effect (the
 * settings store 0 for "the default") */
static const uint8_t PF_DEF[PF_KEYS] = {PF_R16, PF_R32, PF_REV, PF_GLCH, PF_LPF, PF_HPF, PF_BILD, PF_DOWN, PF_TAPE, PF_FRZ,
                                        PF_GATE, PF_PUMP, PF_ETHR, PF_RTHR, PF_RAND, PF_CRSH};
static volatile uint8_t perf_map[PF_KEYS] = {PF_R16, PF_R32, PF_REV, PF_GLCH, PF_LPF, PF_HPF, PF_BILD, PF_DOWN, PF_TAPE,
                                             PF_FRZ, PF_GATE, PF_PUMP, PF_ETHR, PF_RTHR, PF_RAND, PF_CRSH};
                                      /* main: white key p's effect (PF_N none), from the settings (ui_layer.c) */
static volatile uint8_t perf_remap;   /* main: perf_map changed (seq.c: a key held takes its new effect) */

static volatile uint32_t perf_mask;   /* main: the FX button's bit while its layer may own keys, 0 = none */
static volatile uint32_t kb_mask;     /* main: the button bits whose hold makes keys a layer's (ui_layer.c), 0 = none */
static volatile uint8_t kb_lock;      /* main: a layer locked open (#83, no button held): 1 keys are the layer's, 2 FX's */
static volatile uint8_t perf_solo;    /* main: tracks soloed in the GLO layer (the others muted as by a black key) */
static volatile uint8_t perf_kill;    /* main: every effect off (the menu, a dialog, UBOOT) */
static volatile int8_t perf_k[4];     /* main: the knob macros, 0 = untouched: FILTER -100..100 (- LPF, + HPF),
                                       * CRUSH 0..100, THROW 0..100, DEPTH cut 0..100 (the buffer effects' level) */
static volatile uint32_t kb_layer;    /* ISR: the keys held that are the layer's, a bit per key */
static volatile uint32_t perf_held;   /* ISR: the effects held (PF_*) */
static volatile uint8_t perf_latch_on;   /* main: MENU > FX LATCH ON (#40): a key with FX toggles its effect */
static volatile uint32_t perf_latched;   /* ISR: the effects latched (FX LATCH; main clears it: OCT-, the menu) */
static volatile uint32_t perf_act;    /* ISR: .. running (a 1/16 one from its start on) */
static uint32_t perf_ord[PF_N], perf_seq;   /* press order: the last pressed buffer effect plays */
/* GLOBAL's KNOB 4, AMOUNT (the scenes plan, section 5): the main control of the effect pressed last of those held or
 * latched, 0..100 %, kept per effect for the session (main loop; G.5 gives each effect its use) */
static uint8_t perf_amt[PF_N];                  /* + 1, 0: the effect's default (PF_AMT0) */
static const uint8_t PF_AMT0[PF_NFX] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 50,
                                        50, 100, 100, 100, 50, 50, 70};   /* (GLITCH half the steps, PUMP -12 dB, ECHO 0.7,
                                                                          * RANDOMISE half way, CRUSH strong) */
static uint32_t perf_last(void)               /* the active effect: the last pressed of those held or latched, PF_N none */
{
    uint32_t e, best = PF_N, bo = 0, m = perf_held | perf_latched;
    for (e = 0; e < PF_NFX; e++)
        if (((m >> e) & 1u) && perf_ord[e] >= bo) {
            bo = perf_ord[e];
            best = e;
        }
    return best;
}
static uint32_t perf_amount(uint32_t e) { return e < PF_NFX ? (perf_amt[e] ? perf_amt[e] - 1u : PF_AMT0[e]) : 0u; }
static void perf_amount_set(uint32_t e, int32_t v) { if (e < PF_NFX) perf_amt[e] = (uint8_t)(clamp(v, 0, 100) + 1); }

/* the ZDF state-variable filter at cutoff index i (30 Hz * 2^(i / 7), 0..63: up to 15.4 kHz), k = 1:
 * a1 a2 a3 in Q14 (tools: g = tan(pi fc / fs), a1 = 1 / (1 + g (g + k)), a2 = g a1, a3 = g a2) */
static const int16_t PF_SVF[64][3] = {
    {16349, 35, 0}, {16345, 39, 0}, {16341, 43, 0}, {16337, 47, 0}, {16332, 52, 0}, {16327, 57, 0}, {16321, 63, 0},
    {16314, 70, 0}, {16307, 77, 0}, {16299, 85, 0}, {16290, 94, 1}, {16280, 103, 1}, {16269, 114, 1},
    {16257, 126, 1}, {16244, 139, 1}, {16229, 153, 1}, {16213, 169, 2}, {16196, 186, 2}, {16176, 205, 3},
    {16154, 227, 3}, {16130, 250, 4}, {16104, 275, 5}, {16075, 303, 6}, {16043, 334, 7}, {16007, 368, 8},
    {15968, 406, 10}, {15925, 447, 13}, {15877, 492, 15}, {15824, 541, 19}, {15766, 596, 22}, {15702, 655, 27},
    {15631, 720, 33}, {15553, 791, 40}, {15467, 869, 49}, {15372, 953, 59}, {15267, 1046, 72}, {15151, 1146, 87},
    {15024, 1255, 105}, {14883, 1374, 127}, {14729, 1502, 153}, {14559, 1640, 185}, {14372, 1790, 223},
    {14166, 1950, 268}, {13940, 2121, 323}, {13692, 2304, 388}, {13420, 2499, 465}, {13122, 2704, 557},
    {12797, 2921, 667}, {12441, 3147, 796}, {12053, 3382, 949}, {11631, 3624, 1129}, {11173, 3870, 1341},
    {10677, 4119, 1589}, {10140, 4365, 1879}, {9562, 4605, 2218}, {8940, 4832, 2612}, {8274, 5040, 3070},
    {7563, 5219, 3602}, {6807, 5359, 4219}, {6006, 5444, 4934}, {5163, 5456, 5766}, {4282, 5369, 6733},
    {3372, 5149, 7863}, {2449, 4745, 9190},
};

static struct {
    uint32_t ph, P, split;             /* samples since play; the 1/16; this block: where a 1/16 starts */
    uint32_t act, act0;                /* running after / before split */
    uint8_t busy, sync, mute;          /* sync: a 1/16 starts with the next block; mute: tracks to ramp */
    /* the buffer */
    uint8_t mode, src, next, rev;      /* BM_*, the effect it plays (PF_N none), one waiting for the fade, REVERSE */
    uint8_t state, odd, xrev;          /* LOOP: 0 recording, 1 playing; the sample of a pair; the old loop's */
    uint32_t len, wr, rp;              /* loop length (samples), frames written, read (samples into the loop) */
    uint32_t xrp, xlen, xn;            /* the loop it switched from, faded over xn samples */
    uint32_t tv, dv, tpos;             /* TAPE: speed Q16, its step, read position Q16 frames */
    uint32_t gp[2], gs[2];             /* FREEZE: grain positions (samples), starts (frames) */
    uint32_t hph, hinc;                /* OCT UP / DN: tap A's place in the sweep (Q32), its step a sample */
    int32_t hfb;                       /* .. the shimmer now, Q15 (glides to KNOB 4's a block at a time) */
    int32_t w, tw, hl, hr;             /* the buffer's share and its target, Q15; the first of a pair */
    /* the filters, CRUSH, THROW, mutes */
    int32_t lc, hc, la, ha;            /* cutoffs (Q8 index) and shares (Q15) of LPF and HPF */
    int32_t lz[4], hz[4];              /* their states: L ic1 ic2, R ic1 ic2 */
    int16_t lk[3], hk[3];              /* their coefficients this block */
    uint32_t lt, ht;                   /* samples the LPF / HPF key has been held */
    int32_t cw, cc, chl, chr;          /* CRUSH share, amount, held sample */
    uint32_t cn;
    int32_t td;                        /* THROW: the share of the dry mix sent, Q15 */
    int32_t rw, ew, rw1, ew1;          /* REV / ECHO THROW: their shares (Q15) at this block's start and end */
    uint8_t thr;                       /* .. either at work this block (mix_part: perf_throw) */
    int32_t mg[NTRK];                  /* mute gains, Q15 (32768 = open) */
    /* FLANGER, PHASER */
    int32_t fw, pw;                    /* their shares, Q15 */
    uint32_t fwp, fn;                  /* FLANGER: the frame written next; frames written since it started */
    int32_t px[2][PH_ST], py[2][PH_ST], pfb[2];   /* PHASER: each stage's last input and output, L and R; the fed back */
    /* G.5 */
    uint32_t bt, dt;                   /* BUILD / DOWNLIFTER: samples since pressed (BUILD: until the beat after let go) */
    uint8_t hdyn;                      /* the shifter (BM_HARM): 0 OCT UP / DN, 1 BUILD, 2 DOWNLIFTER */
    int32_t hs;                        /* .. BUILD / DOWNLIFTER: the shifted share this block, Q15 */
    uint32_t gj, gP, gbase, glen;      /* GLITCH: the sample in its move, the 1/16's length, the frame it began at, its slice */
    uint8_t gmove, grs;                /* .. the move playing (GM_*), its edges' ramp (SL_RAMP << grs) */
    uint16_t gw;                       /* .. its share against the live sound, Q15 (32768: all of it) */
    uint32_t gE;                       /* .. its length, samples */
    uint32_t gtp, gtv, gtd;            /* .. TAPE: the read position (Q16 samples), the speed (Q16), its fall a sample */
    uint32_t gcd;                      /* .. samples + 1 until the next grid tick in this block (0: none) */
    uint8_t gnm, gnrs;                 /* .. the move planned for that tick (GM_NONE: the live sound), its ramp */
    uint16_t gnw;
    uint32_t gnE, gnS;
    uint32_t gfp, gfs, gfb;            /* .. stopped: its own grid (samples into its 1/16, the step of its bar, the bar) */
    int32_t ga, pa;                    /* TRANCE GATE, PUMP: how far down now, Q15 (0: open; zeroed state is idle) */
    int32_t efb;                       /* ECHO THROW: the delay's feedback while held at least this, Q15 (fx.c; 0: THR_FB) */
    uint8_t rnd;                       /* RANDOMISE: offsets set (voice.c perf_rnd) */
    int32_t lvl;                       /* the buffer effect's level this block, Q15 (its AMOUNT x KNOB 4 DEPTH) */
    uint32_t lprev;                    /* (rev 7) perf_latched at the last block: an un-latch waits for the 1/16 */
} pf = {.src = PF_N, .next = PF_N, .lc = PF_TOP, .mg = {32768, 32768, 32768, 32768}, .lvl = 32768};
/* TRANCE GATE's pattern, a bit a 1/16 (bit 0 the bar's first; 1 open): the scene's (scene.c, main) */
static volatile uint16_t perf_gpat = 0xDB5Du;
/* its 16 built-in patterns (GLOBAL: SHIFT + KNOB 4 while GATE is on): straight 8ths .. trance chops .. off-beats */
static const uint16_t GATE_PAT[16] = {0xDB5D, 0x5555, 0x3333, 0x1111, 0xAAAA, 0x4444, 0x7777, 0x6D6D, 0x9249, 0x4949,
                                      0x56DB, 0xDAB5, 0x0F0F, 0xB515, 0x6666, 0x5999};
/* PUMP's floor by AMOUNT (every 5 %): 0 .. -24 dB, Q15 */
static const uint16_t PUMP_FL[21] = {32768, 28540, 24857, 21650, 18856, 16423, 14304, 12458, 10851, 9450, 8231, 7169,
                                     6244, 5438, 4736, 4125, 3593, 3129, 2726, 2374, 2068};

static int16_t fl_buf[FL_LEN][2];      /* FLANGER's line: L R, at half the level (headroom) */

/* the key map in the settings (ui_layer.c: favorites.factory[15][14..23]): white key p's code in 5 bits from bit 5p
 * of b: 0 its default (PF_DEF), 1 none, 2 + e effect e (an unknown code, a later firmware's effect: the default) */
static uint32_t perf_map_of(const uint8_t *b, uint32_t p)
{
    uint32_t i = 5u * p, c = (uint32_t)b[i >> 3] >> (i & 7u);
    if ((i & 7u) > 3u)
        c |= (uint32_t)b[(i >> 3) + 1u] << (8u - (i & 7u));
    c &= 31u;
    return c == 1u ? PF_N : c >= 2u && c - 2u < PF_NFX ? c - 2u : PF_DEF[p];
}
static void perf_map_put(uint8_t *b, uint32_t p, uint32_t e)
{
    uint32_t i = 5u * p, sh = i & 7u, c = e == PF_DEF[p] ? 0u : e >= PF_NFX ? 1u : e + 2u, two = sh > 3u, v;
    v = b[i >> 3] | (two ? (uint32_t)b[(i >> 3) + 1u] << 8 : 0u);
    v = (v & ~(31u << sh)) | c << sh;
    b[i >> 3] = (uint8_t)v;
    if (two)
        b[(i >> 3) + 1u] = (uint8_t)(v >> 8);
}

/* the loop length of a REPEAT / REVERSE (1/8) at the tempo, 44.1 kHz samples; 0 = not one */
static const uint8_t PF_DEN[PF_REV + 1] = {2, 4, 8, 2};
static uint32_t perf_len(uint32_t e) { return e <= PF_REV ? beat_samples() / PF_DEN[e] : 0u; }
/* the effects that can run at the tempo: a REPEAT / REVERSE longer than the loop cannot */
static uint32_t perf_avail(void)
{
    uint32_t e, m = ~0u, b = beat_samples();
    for (e = PF_R8; e <= PF_REV; e++)
        if (b > PB_MAX * PF_DEN[e])
            m &= ~PF_BIT(e);
    return m;
}

/* seq.c keyboard_block: a layer key down / up (e: PF_*, PF_N = no effect) */
static void perf_press(uint32_t e, int down)
{
    if (e >= PF_N)
        return;
    if (perf_latch_on) {                  /* FX LATCH: a press turns it on or off, letting go does nothing */
        if (down) {
            perf_latched ^= PF_BIT(e);
            perf_ord[e] = ++perf_seq;
        }
        return;
    }
    if (down) {
        perf_held |= PF_BIT(e);
        perf_ord[e] = ++perf_seq;
    } else {
        perf_held &= ~PF_BIT(e);
    }
}

/* GLOBAL's white keys (rev 7, seq.c perf_key_hold): held while down, FX LATCH or not (a tap's latch: the main loop) */
static void perf_hold(uint32_t e, int down)
{
    if (e >= PF_N)
        return;
    if (down) {
        perf_held |= PF_BIT(e);
        perf_ord[e] = ++perf_seq;
    } else
        perf_held &= ~PF_BIT(e);
}
/* main: GLOBAL is up (rev 7): every effect starts, and a latch ends, on the next 1/16 (a hold's release: at once) */
static volatile uint8_t perf_qall;

static void perf_start(void) { pf.ph = 0; pf.sync = 1; }      /* seq_start: a 1/16 starts with the transport */

/* the SLICER's recordings dropped (when the buffer is taken and given back) */
static void perf_drop_slicer(void)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        sl[k].rec = sl[k].loop = sl[k].rec_on = 0;
}

/* the buffer effect to play: the last pressed of those running */
static uint32_t perf_pick(uint32_t a)
{
    uint32_t e, best = PF_N;
    a &= PF_BUF;
    for (e = 0; e < PF_M1; e++)
        if (((a >> e) & 1u) && (best == PF_N || perf_ord[e] - perf_ord[best] < 0x80000000u))
            best = e;
    return best;
}

static void perf_buf_start(uint32_t e)
{
    if (!sl_lent) {
        sl_lent = 1;
        perf_drop_slicer();
    }
    pf.src = (uint8_t)e;
    pf.next = PF_N;
    pf.wr = pf.rp = 0;
    pf.odd = 0;
    pf.xn = 0;
    if (e == PF_TAPE) {
        uint32_t t = beat_samples();
        pf.mode = BM_TAPE;
        if (t > PB_TAPE)
            t = PB_TAPE;
        pf.tv = 65536;
        pf.dv = 65536u / t + 1u;
        pf.tpos = 0;
    } else if (e == PF_OUP || e == PF_ODN || e == PF_BILD || e == PF_DOWN) {   /* (wr: the frame written next, len: frames
                                                                         * written) */
        pf.mode = BM_HARM;
        pf.len = 0;
        pf.hph = 0;
        pf.hdyn = (uint8_t)(e == PF_BILD ? 1u : e == PF_DOWN ? 2u : 0u);
        pf.hinc = e == PF_OUP ? 0u - (1u << 21) : e == PF_ODN ? 1u << 20 : 0u;   /* the delay: -1 / +0.5 sample a sample;
                                                                         * BUILD / DOWNLIFTER: from 0, a block at a time */
        pf.hfb = 0;
    } else if (e == PF_GLCH) {                  /* GLITCH: recording on; its moves on the sequencer's grid (perf_glitch_plan) */
        pf.mode = BM_GLCH;
        pf.gP = div_samples(2);
        pf.gmove = GM_NONE;
        pf.gcd = 0;
        pf.gbase = 0;
        pf.gfp = pf.ph % pf.gP;                 /* (stopped: its grid from the transport's last start) */
        pf.gfs = (pf.ph / pf.gP) & 15u;
        pf.gfb = pf.ph / pf.gP / 16u;
    } else if (e == PF_FRZ) {
        pf.mode = BM_FRZ;
        pf.gp[0] = 0;
        pf.gp[1] = PB_GRAIN / 2u;
        pf.gs[0] = pf.gs[1] = 0;
    } else {
        pf.mode = BM_LOOP;
        pf.state = 0;
        pf.len = perf_len(e);
        pf.rev = e == PF_REV;
    }
}

/* the buffer effect to play becomes e (at a 1/16 for REPEAT / REVERSE): a shorter REPEAT of what is
 * recorded switches with a cross-fade, anything else fades the old one out first */
static void perf_buf_select(uint32_t e)
{
    if (e == pf.src && pf.next == PF_N)
        return;
    if (e != PF_N && pf.mode == BM_LOOP && pf.state && e <= PF_REV && pf.src != PF_N &&
        perf_len(e) <= 2u * pf.wr) {
        pf.xrp = pf.rp;
        pf.xlen = pf.len;
        pf.xrev = pf.rev;
        pf.xn = SL_RAMP;
        pf.src = (uint8_t)e;
        pf.next = PF_N;
        pf.len = perf_len(e);
        pf.rev = e == PF_REV;
        pf.rp = 0;
        return;
    }
    if (pf.mode == BM_NONE || !pf.w) {
        if (e == PF_N) {
            pf.src = PF_N;
            pf.next = PF_N;
        } else {
            perf_buf_start(e);
        }
        return;
    }
    pf.src = PF_N;                                  /* fade out, then the next one (perf_seg) */
    pf.next = (uint8_t)e;
}

/* RANDOMISE: new offsets for every part (on), or none (off). noinline: perf_begin's loops stay as they were */
static __attribute__((noinline)) void perf_rand(int on)
{
    uint32_t k;
    int32_t a = (int32_t)perf_amount(PF_RAND) * 48 / 100;
    for (k = 0; k < NTRK; k++) {
        uint32_t r = on ? rng() : 0u;
        perf_rnd[k][0] = (int8_t)(on ? (int32_t)((r & 255u) * (uint32_t)(2 * a + 1) >> 8) - a : 0);
        perf_rnd[k][1] = (int8_t)(on ? (int32_t)(((r >> 8) & 255u) * (uint32_t)(2 * a + 1) >> 8) - a : 0);
    }
    pf.rnd = (uint8_t)on;
    perf_rnd_on = (uint8_t)on;
}

/* t of the length bar, clamped, as Q15 (32768 = all of it), in 32 bits (1/1024 steps) */
static uint32_t pf_frac(uint32_t t, uint32_t bar) { return t >= bar ? 32768u : ((t * 1024u) / bar) << 5; }

/* each block, after the keys (seq.c) and before the parts: what runs, the 1/16, the filters, the mutes.
 * Returns 1 when a stage has something to do */
static __attribute__((noinline)) int perf_begin(uint32_t n)
{
    uint32_t held = perf_kill ? 0u : (perf_held | perf_latched | (perf_solo ? (~(uint32_t)perf_solo & 15u) << PF_M1 : 0u)) & perf_avail();
    uint32_t q, k, ph0, bnd;
    int32_t m;
    if (!held && !pf.busy && !(perf_k[0] | perf_k[1] | perf_k[2])) {   /* idle: the clock only */
        pf.ph += n;
        pf.sync = 0;
        perf_act = 0;
        pf.lprev = perf_latched;
        return 0;
    }
    pf.P = beat_samples() >> 2;
    if (pf.sync) {
        pf.ph = 0;
        pf.sync = 0;
    }
    if (pf.mode == BM_GLCH)                         /* GLITCH: this block's grid tick and its move (the plan 2026-12-03) */
        perf_glitch_plan(n);
    ph0 = pf.ph % pf.P;                             /* the 1/16 in this block (n: none) */
    bnd = ph0 ? (pf.P - ph0 < n ? pf.P - ph0 : n) : 0u;
    pf.ph += n;
    {   /* let go: at once; GLOBAL (rev 7): an un-latch on the next 1/16, every start on it too */
        uint32_t gone = pf.act & ~held, qm = perf_qall ? ~0u : PF_Q;
        if (perf_qall && song.playing && bnd >= n)
            gone &= ~pf.lprev;                      /* (latched last block: it waits for the 1/16) */
        pf.act &= ~gone;
        pf.act |= held & ~qm;
        pf.act0 = pf.act;
        q = held & qm & ~pf.act;
    }
    pf.lprev = perf_latched;
    pf.split = n;
    if (q && (!song.playing || bnd < n)) {
        pf.split = song.playing ? bnd : 0u;
        pf.act |= q;
    }
    {   /* BUILD: while held, a bar from the press; let go, until the next beat. DOWNLIFTER: while held (let go: at once) */
        uint32_t beat = 4u * pf.P;
        if (pf.act & PF_BIT(PF_BILD))
            pf.bt += n;
        else if (pf.bt && (pf.ph % beat) >= n)          /* (let go: on until a beat starts in this block) */
            pf.act |= PF_BIT(PF_BILD);
        else
            pf.bt = 0;
        pf.dt = pf.act & PF_BIT(PF_DOWN) ? pf.dt + n : 0u;
    }
    perf_act = pf.act;
    /* the filters: LPF from open down over a bar while its key is held (AMOUNT: how far), KNOB 1 left; HPF up; BUILD
     * raises the HPF to ~1.2 kHz over its bar, DOWNLIFTER closes the LPF over its bar (both: by AMOUNT) */
    m = perf_k[0];
    {
        uint32_t bar = 16u * pf.P, t;
        int32_t lt = PF_TOP, ht = 0, span = PF_TOP - PF_LOW;
        pf.lt = (pf.act & PF_BIT(PF_LPF)) ? pf.lt + n : 0u;
        pf.ht = (pf.act & PF_BIT(PF_HPF)) ? pf.ht + n : 0u;
        if (pf.lt) {
            t = pf.lt < bar ? pf.lt : bar;
            lt = PF_TOP - span * (int32_t)perf_amount(PF_LPF) / 100 * (int32_t)(t * 64u / bar) / 64;
        }
        if (pf.dt) {
            int32_t d;
            t = pf.dt < bar ? pf.dt : bar;
            d = PF_TOP - span * (int32_t)perf_amount(PF_DOWN) / 100 * (int32_t)(t * 64u / bar) / 64;
            if (d < lt)
                lt = d;
        }
        if (m < 0 && PF_TOP + m * span / 100 < lt)
            lt = PF_TOP + m * span / 100;
        if (pf.ht) {
            t = pf.ht < bar ? pf.ht : bar;
            ht = span * (int32_t)perf_amount(PF_HPF) / 100 * (int32_t)(t * 64u / bar) / 64;
        }
        if (pf.bt) {                                /* (37 << 8: index 37, 30 Hz x 2^(37 / 7), ~1.2 kHz) */
            int32_t b;
            t = pf.bt < bar ? pf.bt : bar;
            b = (37 << 8) * (int32_t)perf_amount(PF_BILD) / 100 * (int32_t)(t * 64u / bar) / 64;
            if (b > ht)
                ht = b;
        }
        if (m > 0 && m * span / 100 > ht)
            ht = m * span / 100;
        pf.lc += clamp(lt - pf.lc, -192, 192);      /* ~45 ms over the range */
        pf.hc += clamp(ht - pf.hc, -192, 192);
        for (k = 0; k < 3u; k++) {                  /* the coefficients, between two table rows */
            int32_t i = pf.lc >> 8, f = pf.lc & 255, j = pf.hc >> 8, g = pf.hc & 255;
            pf.lk[k] = (int16_t)(PF_SVF[i][k] + (((PF_SVF[i < 63 ? i + 1 : 63][k] - PF_SVF[i][k]) * f) >> 8));
            pf.hk[k] = (int16_t)(PF_SVF[j][k] + (((PF_SVF[j < 63 ? j + 1 : 63][k] - PF_SVF[j][k]) * g) >> 8));
        }
        /* BUILD / DOWNLIFTER on the shifter: the ratio and the shifted share follow their bar (by AMOUNT). BUILD: up to
         * +2 semitones (the delay shortens 0.1225 a sample: 256901 / 2^21); DOWNLIFTER: down to an octave below, the
         * ratio 2^-x (1 - 2^-x ~ x (0.693 - 0.193 x)) */
        if (pf.mode == BM_HARM && pf.hdyn) {
            uint32_t tt = pf.hdyn == 1u ? pf.bt : pf.dt, fr = pf_frac(tt, bar), x;
            x = (fr << 1) * (pf.hdyn == 1u ? perf_amount(PF_BILD) : perf_amount(PF_DOWN)) / 100u;   /* Q16 */
            if (pf.hdyn == 1u)
                pf.hinc = 0u - ((256901u * (x >> 4)) >> 12);
            else
                pf.hinc = ((x * ((45416u - ((12648u * x) >> 16)) >> 4)) >> 12) << 5;   /* (Q16 x (.693 - .193 x), << 21) */
            pf.hs = (int32_t)fr;
        }
    }
    {   /* REV / ECHO THROW: their shares glide (THR_SLOPE a sample) to their AMOUNT while held, back to 0 when let go;
         * BUILD's bar also takes the reverb send to full. ECHO THROW's feedback 0.5 .. 0.9 by its AMOUNT (fx.c) */
        int32_t s = THR_SLOPE * (int32_t)n, rt = 0;
        uint32_t bar = 16u * pf.P;
        if (pf.act & PF_BIT(PF_RTHR))
            rt = (int32_t)perf_amount(PF_RTHR) * 32768 / 100;   /* (100 %: full) */
        if (pf.bt && (int32_t)pf_frac(pf.bt, bar) > rt)
            rt = (int32_t)pf_frac(pf.bt, bar);
        pf.rw = pf.rw1;
        pf.ew = pf.ew1;
        pf.rw1 += clamp(rt - pf.rw1, -s, s);
        pf.ew1 += clamp((pf.act & PF_BIT(PF_ETHR) ? 32768 : 0) - pf.ew1, -s, s);
        pf.efb = 16384 + (int32_t)perf_amount(PF_ETHR) * 131;
        pf.thr = (pf.rw | pf.rw1 | pf.ew | pf.ew1) != 0;
    }
    /* RANDOMISE: at each 1/16 every part's cutoff and shape get a new offset (voice.c perf_rnd: through the voices'
     * modulation, nothing stored), up to +-AMOUNT x 48; let go: none */
    if ((pf.act & PF_BIT(PF_RAND)) && (!ph0 || bnd < n || !pf.rnd))
        perf_rand(1);
    else if (!(pf.act & PF_BIT(PF_RAND)) && pf.rnd)
        perf_rand(0);
    pf.mute = 0;
    for (k = 0; k < NTRK; k++)
        if (((held >> (PF_M1 + k)) & 1u) || pf.mg[k] != 32768)
            pf.mute |= (uint8_t)(1u << k);
    pf.busy = 1;
    return 1;
}

/* a track muted by its black key: its signal ramps to 0 and back (fx.c mix_part, after the SLICER) */
static __attribute__((noinline)) void perf_mute(uint32_t k, int32_t *b, uint32_t n)
{
    uint32_t i;
    int32_t g = pf.mg[k], t = (pf.act >> (PF_M1 + k)) & 1u ? 0 : 32768;
    for (i = 0; i < n; i++) {
        g += clamp(t - g, -SL_SLOPE, SL_SLOPE);
        b[i] = mulq16(b[i], (uint32_t)g << 1);
    }
    pf.mg[k] = g;
}
/* perf_mute with SPREAD's side signal sd (fx.c mix_spread): the same ramp on both */
static __attribute__((noinline)) void perf_mute_sd(uint32_t k, int32_t *b, int32_t *sd, uint32_t n)
{
    uint32_t i;
    int32_t g = pf.mg[k], t = (pf.act >> (PF_M1 + k)) & 1u ? 0 : 32768;
    for (i = 0; i < n; i++) {
        g += clamp(t - g, -SL_SLOPE, SL_SLOPE);
        b[i] = mulq16(b[i], (uint32_t)g << 1);
        sd[i] = mulq16(sd[i], (uint32_t)g << 1);
    }
    pf.mg[k] = g;
}

/* before the buses: THROW (KNOB 3) adds the dry mix to the delay and reverb sends */
static __attribute__((noinline)) void perf_pre(const int32_t *ml, const int32_t *mr, int32_t *sd, int32_t *sr,
                                               uint32_t n)
{
    uint32_t i;
    int32_t m = perf_k[2] * 327;
    for (i = 0; i < n; i++) {
        pf.td += clamp(m - pf.td, -SL_SLOPE, SL_SLOPE);
        if (pf.td) {
            int32_t x = mulq16((ml[i] + mr[i]) >> 1, (uint32_t)pf.td << 1);
            sd[i] += x;
            sr[i] += x;
        }
    }
}

/* REV THROW / ECHO THROW (1.5.1): track t's reverb / delay send towards full (127) while held, b its signal as its sends
 * take it (fx.c mix_part, after the mute key; t's values as the matrix has them this block). What the full send adds to
 * the track's own (REV / DLY) goes in at the share rw / ew, which glides from the block's start to its end a sample at
 * a time (THR_SLOPE: no click; every track the same glide). The track's REV / DLY are never changed: nothing is saved
 * or recorded, and when the key is let go the share glides back to 0 and the buses ring out as they are */
static __attribute__((noinline)) void perf_throw(const track_t *t, const int32_t *b, int32_t *sd, int32_t *sr, uint32_t n)
{
    uint32_t i;
    int32_t lvl = LEVEL_Q12[t->p[P_LEVEL] & 127];
    int32_t rg = 32766 - t->p[P_REV] * 258, dg = 32766 - t->p[P_DLY] * 258;   /* full (127 * 258) less its own */
    int32_t rw = pf.rw, ew = pf.ew, r1 = pf.rw1, e1 = pf.ew1;
    for (i = 0; i < n; i++) {
        int32_t x = clamp(((b[i] >> 2) * lvl) >> 10, -65536, 65536);   /* (mix_part's xs at a full send) */
        rw += clamp(r1 - rw, -THR_SLOPE, THR_SLOPE);
        ew += clamp(e1 - ew, -THR_SLOPE, THR_SLOPE);
        sr[i] += mulq15(x, mulq16(rg, (uint32_t)rw << 1));
        sd[i] += mulq15(x, mulq16(dg, (uint32_t)ew << 1));
    }
}

/* x towards y by w (Q15, 32768 = y) */
static inline int32_t pf_mix(int32_t x, int32_t y, int32_t w)
{
    return w == 32768 ? y : x + mulq16(y - x, (uint32_t)w << 1);
}

/* the loop: frame f of it, both channels (Q15) */
static inline void pb_put(uint32_t f, int32_t l, int32_t r)
{
    int16_t *p = &sl_buf[0][0] + 2u * (f & (PB_FRAMES - 1u));
    p[0] = (int16_t)clamp(l, -32768, 32767);
    p[1] = (int16_t)clamp(r, -32768, 32767);
}
/* sample s of the frames recorded from 0 (n of them): between two frames on an odd one */
static inline void pb_at(uint32_t s, uint32_t n, int32_t *l, int32_t *r)
{
    uint32_t f = s >> 1 < n ? s >> 1 : n - 1u;    /* (an odd loop's last sample: the frame before) */
    const int16_t *p = &sl_buf[0][0] + 2u * (f & (PB_FRAMES - 1u));
    const int16_t *q;                               /* a frame is the mean of samples 2f, 2f + 1: sample s */
    if (s & 1u)                                     /* lies a quarter frame from it, towards f + 1 or f - 1 */
        q = f + 1u < n ? p + 2 : p;
    else
        q = f ? p - 2 : p;
    *l = (3 * p[0] + q[0]) >> 1;
    *r = (3 * p[1] + q[1]) >> 1;
}
/* REPEAT / REVERSE at sample rp of a loop of len, windowed at both ends */
static inline void pb_loop(uint32_t rp, uint32_t len, int rev, uint32_t n, int32_t *l, int32_t *r)
{
    uint32_t e = len - 1u - rp;
    pb_at(rev ? e : rp, n, l, r);
    if (rp < e)
        e = rp;
    if (e < (uint32_t)SL_RAMP) {
        *l = (*l * (int32_t)e) >> SL_RAMP_LOG2;
        *r = (*r * (int32_t)e) >> SL_RAMP_LOG2;
    }
}

/* record the pair into frame f (the mean, >> 1: headroom) */
static inline uint32_t pb_rec(uint32_t f, int32_t l, int32_t r)
{
    if (!pf.odd) {
        pf.hl = l;
        pf.hr = r;
        pf.odd = 1;
        return f;
    }
    pf.odd = 0;
    pb_put(f, (pf.hl + l) >> 2, (pf.hr + r) >> 2);
    return f + 1u;
}

/* FREEZE: grain g's sample, by its triangle window, added to yl / yr; a new start at each pass */
static inline void perf_grain(uint32_t g, int32_t *yl, int32_t *yr)
{
    uint32_t p = pf.gp[g], tri = p < PB_GRAIN / 2u ? p : PB_GRAIN - p;
    int32_t a, b;
    if (!p)
        pf.gs[g] = ((rng() >> 16) * (pf.wr - PB_GRAIN / 2u + 1u)) >> 16;
    pb_at(2u * pf.gs[g] + p, pf.wr, &a, &b);
    *yl += a * (int32_t)tri;
    *yr += b * (int32_t)tri;
    pf.gp[g] = p + 1u < PB_GRAIN ? p + 1u : 0u;
}

/* OCT UP / DN: the tap at sweep place ph, both channels (as stored: half the level); silence before the
 * delay has that much in it */
static inline void hb_tap(uint32_t ph, int32_t *l, int32_t *r)
{
    uint32_t d = (HB_BASE << 16) + (ph >> 5), di = d >> 16;   /* the delay, Q16: 128 .. 2176 samples */
    int32_t f = (int32_t)((d >> 1) & 0x7FFFu);
    const int16_t *p, *q;
    if (di + 1u > pf.len) {
        *l = *r = 0;
        return;
    }
    p = &sl_buf[0][0] + 2u * ((pf.wr - di) & HB_MASK);
    q = &sl_buf[0][0] + 2u * ((pf.wr - di - 1u) & HB_MASK);
    *l = p[0] + (((q[0] - p[0]) * f) >> 15);
    *r = p[1] + (((q[1] - p[1]) * f) >> 15);
}
/* OCT UP / DN on one sample: yl / yr the harmonized mix (see the top). noinline: perf_block's loop keeps its
 * code layout (target_budget.py: a block placed out of line looks like a loop round the per-sample code) */
static __attribute__((noinline)) void perf_harm(int32_t l, int32_t r, int32_t *yl, int32_t *yr)
{
    int32_t wa = (32768 - osc_sine(pf.hph + 0x40000000u)) >> 1, al, ar, bl, br, sl_, sr_;   /* A's share, Q15 */
    hb_tap(pf.hph, &al, &ar);
    hb_tap(pf.hph + 0x80000000u, &bl, &br);
    sl_ = (al * wa + bl * (32768 - wa)) >> 15;
    sr_ = (ar * wa + br * (32768 - wa)) >> 15;
    l >>= 1;                                        /* (stored at half: headroom, as the loop's frames) */
    r >>= 1;
    {
        int32_t xl = l, xr = r;
        if (pf.hfb) {                               /* the shimmer: back into the delay, soft-clipped */
            xl += softclip(mulq15(sl_, pf.hfb));
            xr += softclip(mulq15(sr_, pf.hfb));
        }
        if (pf.len < (uint32_t)SL_RAMP) {           /* the recording fades in (2.9 ms): no step where it */
            xl = (xl * (int32_t)pf.len) >> SL_RAMP_LOG2;   /* begins, for a tap to read across */
            xr = (xr * (int32_t)pf.len) >> SL_RAMP_LOG2;
        }
        pb_put(pf.wr & HB_MASK, xl, xr);
    }
    pf.wr++;
    if (pf.len <= HB_MASK)
        pf.len++;
    pf.hph += pf.hinc;
    if (pf.hdyn) {                                  /* BUILD / DOWNLIFTER: towards the shifted alone as their bar goes */
        *yl = pf_mix(l << 1, sl_ << 1, pf.hs);
        *yr = pf_mix(r << 1, sr_ << 1, pf.hs);
        return;
    }
    *yl = l + (l >> 3) + ((sl_ * 45875) >> 15);     /* 0.56 live + 0.7 shifted (x2: stored at half) */
    *yr = r + (r >> 3) + ((sr_ * 45875) >> 15);
}

/* GLITCH (the plan 2026-12-03 Phase 3). AMOUNT is a bipolar knob: 50 (the centre, 48..52) is the sound GLITCH had at
 * its low settings before (the user's favourite): a move on one 1/16 in five, each of the four moves as before (a 1/32
 * or 1/64 repeat of what came just before, the 1/16 before reversed, the 1/16 before at half speed, a 1/32 of silence).
 * Below the centre it gets subtler: fewer moves, then only repeats, the 1/16 repeated over a 1/8, softer edges and
 * less of it; at 0 only a stutter now and then on the bar's last beat (a fill). Above, harder: more moves (every
 * 1/16 at 100), ratchets of the 1/16 caught on its own beat (1/32, 1/32T, 1/64), gate chops, a tape stop on the bar's
 * last 1/16, and from 75 the 1/32s get moves of their own.
 * In time everywhere: every move starts on a tick of the sequencer's own 1/16 grid (seq.c click_tick: clk_blk_*, the
 * external clock's too, a tempo change keeping its place) or, stopped, its own from the transport's last start; every
 * length is a division of that 1/16 (2, 1, 1/2, 1/3, 1/4, 1/8). The choice is a hash of AMOUNT and the step of the
 * bar: a setting held plays the same pattern every bar, a turn of the knob is another one. A move that would read
 * further back than the loop holds (below ~41 BPM) is a repeat instead. All of the choosing is here, a block at a
 * time (noinline); perf_glitch plays it a sample at a time */
static uint32_t gl_hash(uint32_t s, uint32_t k)
{
    s ^= k * 0x9E3779B9u;
    s ^= s >> 16;
    s *= 0x85EBCA6Bu;
    s ^= s >> 13;
    s *= 0xC2B2AE35u;
    s ^= s >> 16;
    return s;
}
#define GL_MID 200u                                     /* the centre's chance of a move on a 1/16, per mille */
static __attribute__((noinline)) void perf_glitch_plan(uint32_t n)
{
    uint32_t P = div_samples(2), hp, off = n + 1u, step = 0, half = 0, a, seed, d, t, w[9], sum, k, pick, m, E, S;
    int32_t x;
    if (!P)
        return;
    hp = P >> 1;
    if (clk_blk_ok) {                                   /* playing: the sequencer's grid */
        uint32_t p0 = clk_blk_pos, adv = clk_blk_adv;
        if (adv && p0 + adv >= P) {
            off = (uint32_t)((uint64_t)(P - (p0 < P ? p0 : P)) * n / adv);
            step = (clk_blk_step + 1u) & 15u;
        } else if (adv && p0 < hp && p0 + adv >= hp) {
            off = (uint32_t)((uint64_t)(hp - p0) * n / adv);
            step = clk_blk_step;
            half = 1;
        }
    } else {                                            /* stopped: its own, a 1/16 at the tempo */
        if (pf.gfp >= P)
            pf.gfp = 0;
        if (pf.gfp + n >= P) {
            off = P - pf.gfp;
            pf.gfs = (pf.gfs + 1u) & 15u;
            pf.gfb += !pf.gfs;
            step = pf.gfs;
            pf.gfp = pf.gfp + n - P;
        } else {
            if (pf.gfp < hp && pf.gfp + n >= hp) {
                off = hp - pf.gfp;
                step = pf.gfs;
                half = 1;
            }
            pf.gfp += n;
        }
    }
    if (off > n)                                        /* (n: a tick on the next block's first sample; the countdown runs into it) */
        return;
    pf.gP = P;
    pf.gcd = off + 1u;
    pf.gnm = GM_NONE;
    if (pf.gmove != GM_NONE && pf.gj + off + CTL < pf.gE) {   /* a move still playing over this tick (a 1/8): it goes on */
        pf.gcd = 0;
        return;
    }
    a = perf_amount(PF_GLCH);
    x = a > 52u ? ((int32_t)a - 50) * 2 : a < 48u ? -(50 - (int32_t)a) * 2 : 0;   /* -100 .. 100, 0 the centre */
    t = (uint32_t)(x < 0 ? -x : x);                     /* how far from the centre, 0..100 */
    seed = a * 2654435761u + 0x5BD1E995u;
    k = step * 2u + half;
    /* the chance of a move here, per mille */
    if (x < 0) {
        d = GL_MID * (100u - t) * (100u - t) / 10000u;
        if (!half && step >= 12u && ((clk_blk_ok ? clk_bar : pf.gfb) & 3u) == 3u)   /* the fill: the last beat of a */
            d += step >= 14u ? 10u * t : 3u * t;        /* 4-bar phrase (its last 1/8 at 0 for sure) */
    } else
        d = GL_MID + (1000u - GL_MID) * t / 100u;
    if (half)                                           /* the 1/32s between: from 75 up */
        d = x > 50 ? d * (uint32_t)(x - 50) / 50u : 0u;
    if (gl_hash(seed, k * 4u) % 1000u >= d)
        return;
    /* which move: weights by side (the centre's four, 25 each) */
    w[GM_NONE] = 0;
    w[GM_TREP] = x <= 0 ? 25u : 25u * (100u - t) / 100u;
    w[GM_REV] = x < 0 ? 25u * (100u - t) / 100u : 25u - 10u * t / 100u;
    w[GM_ODN] = x < 0 ? 25u * (100u - t) / 100u : 25u - 12u * t / 100u;
    w[GM_SIL] = 25u * (100u - t) / 100u;
    w[GM_STUT] = x < 0 ? 25u * t / 100u + (t > 90u ? 50u : 0u) : 0u;
    w[GM_RAT] = x > 0 ? 60u * t / 100u : 0u;
    w[GM_CHOP] = x > 0 ? 30u * t / 100u : 0u;
    w[GM_TAPE] = x > 0 && step == 15u && !half ? 60u * t / 100u : 0u;
    if (half)                                           /* a 1/32's move: a ratchet or a chop of it */
        w[GM_TREP] = w[GM_REV] = w[GM_ODN] = w[GM_SIL] = w[GM_STUT] = w[GM_TAPE] = 0, w[GM_RAT] += 10u, w[GM_CHOP] += 5u;
    for (sum = 0, m = 1; m <= GM_TAPE; m++)
        sum += w[m];
    if (!sum)
        return;
    pick = gl_hash(seed, k * 4u + 1u) % sum;
    for (m = 1; m < GM_TAPE && pick >= w[m]; m++)
        pick -= w[m];
    if (P >= 2u * PB_FRAMES - 64u && (m == GM_REV || m == GM_ODN || m == GM_TAPE || m == GM_STUT))
        m = GM_TREP;                                    /* (it would read back further than the loop holds) */
    if (m == GM_STUT && (step & 1u))                    /* (a 1/8 on the 1/8s: never over the bar's end) */
        m = GM_TREP;
    E = half || (x > 50 && gl_hash(seed, k * 4u + 3u) % 50u < (uint32_t)(x - 50)) ? hp : P;   /* (from 75: half-length, the
                                                                                         * 1/32 after it a move of its own) */
    k = gl_hash(seed, k * 4u + 2u);
    S = P;
    switch (m) {
    case GM_TREP: S = x < 0 || (k & 1u) ? hp : P >> 2; break;   /* (before: a 1/32 or a 1/64, by chance) */
    case GM_STUT: E = 2u * P; S = P; break;             /* the 1/16 caught, then again: a 1/8 */
    case GM_RAT: S = E == hp ? (k & 1u ? P >> 2 : P >> 3) : t >= 50u && k % 3u == 2u ? P / 3u : (k & 1u) ? hp : P >> 2; break;
    case GM_CHOP: S = k & 1u ? P >> 2 : P >> 3; break;
    default: break;
    }
    pf.gnm = (uint8_t)m;
    pf.gnE = E;
    pf.gnS = S ? S : 1u;
    pf.gnw = (uint16_t)(x < 0 ? 32768u - 13107u * t / 100u : 32768u);   /* (subtle at 0: 0.6 of it) */
    pf.gnrs = (uint8_t)(x < 0 ? (t > 50u ? 2u : 1u) : 0u);
    GLITCH_HOOK(off, step, half, m, E);
}

/* GLITCH on one sample (noinline: perf_block's loop keeps its layout): recording always; at a grid tick the move
 * perf_glitch_plan chose for it (none: the live sound). Its edges cross-fade with the live sound (SL_RAMP, longer on the
 * subtle side). The loop's frames hold half the level, so they are read x2 */
static __attribute__((noinline)) void perf_glitch(int32_t l, int32_t r, int32_t *yl, int32_t *yr)
{
    uint32_t j, P, f = 0, e, E, S, rd = 1;
    int32_t a, b;
    const int16_t *q;
    pf.wr = pb_rec(pf.wr, l, r);
    *yl = l;
    *yr = r;
    if (pf.gcd && !--pf.gcd) {                      /* a grid tick: its move begins */
        pf.gmove = pf.wr > pf.gP ? pf.gnm : GM_NONE;    /* (a loop too young to read back from: the live sound) */
        pf.gE = pf.gnE;
        pf.glen = pf.gnS;
        pf.gw = pf.gnw;
        pf.grs = pf.gnrs;
        pf.gj = 0;
        pf.gbase = pf.wr;
        pf.gtp = 0;
        pf.gtv = 65536u;
        pf.gtd = 65536u / (pf.gnE ? pf.gnE : 1u);
    }
    if (pf.gmove == GM_NONE)
        return;
    j = pf.gj++;
    E = pf.gE;
    if (j >= E) {
        pf.gmove = GM_NONE;
        return;
    }
    P = pf.gP;
    S = pf.glen;
    a = l;
    b = r;
    switch (pf.gmove) {
    case GM_TREP: f = pf.gbase - (S >> 1) + ((j % S) >> 1); break;   /* what came just before, again and again */
    case GM_REV: f = pf.gbase - 1u - (j >> 1); break;               /* the 1/16 before, backwards */
    case GM_ODN: f = pf.gbase - (P >> 1) + (j >> 2); break;         /* the 1/16 before, at half speed */
    case GM_SIL:                                                    /* a 1/32 of silence */
        if (j < P >> 1)
            a = b = 0;
        rd = 0;
        break;
    case GM_STUT:                                   /* the slice from the tick (live while it is caught), then again */
    case GM_RAT:
        rd = j >= S;
        f = pf.gbase + ((j % S) >> 1);
        break;
    case GM_CHOP:                                   /* every other slice silent (the first, on the beat, sounds) */
        if ((j / S) & 1u)
            a = b = 0;
        rd = 0;
        break;
    default:                                        /* GM_TAPE: from the tick, slowing to a stop over the 1/16 */
        f = pf.gbase + (pf.gtp >> 17);
        pf.gtp += pf.gtv;
        pf.gtv = pf.gtv > pf.gtd ? pf.gtv - pf.gtd : 0u;
        break;
    }
    if (rd) {
        q = &sl_buf[0][0] + 2u * (f & (PB_FRAMES - 1u));
        a = q[0] << 1;
        b = q[1] << 1;
    }
    e = j < E - 1u - j ? j : E - 1u - j;            /* the edges: from and back to the live sound */
    if (e < ((uint32_t)SL_RAMP << pf.grs)) {
        a = l + (((a - l) * (int32_t)e) >> (SL_RAMP_LOG2 + pf.grs));
        b = r + (((b - r) * (int32_t)e) >> (SL_RAMP_LOG2 + pf.grs));
    }
    if (pf.gw != 32768u) {                          /* the subtle side: less of it */
        a = pf_mix(l, a, pf.gw);
        b = pf_mix(r, b, pf.gw);
    }
    *yl = a;
    *yr = b;
}

/* the buffer effect faded out: the next one, or the buffer back. Once per effect, out of the per-sample loop
 * (noinline: its calls stay out of perf_block's loop code) */
static __attribute__((noinline)) void perf_buf_done(void)
{
    if (pf.next != PF_N) {
        perf_buf_start(pf.next);
    } else {
        pf.mode = BM_NONE;
        if (sl_lent) {
            sl_lent = 0;
            perf_drop_slicer();
        }
    }
}

/* the buffer effect on one sample: the share pf.w of what it plays, the rest live. noinline (G.5): perf_block's
 * per-sample loop stays small for every mode (target_budget.py counts what the loop holds); a call a sample while a
 * buffer effect plays */
static __attribute__((noinline)) void perf_buf(int32_t *pl, int32_t *pr)
{
    int32_t l = *pl, r = *pr, yl = 0, yr = 0, on = 0;
    if (pf.mode == BM_LOOP) {
        if (!pf.state) {
            pf.wr = pb_rec(pf.wr, l, r);
            if (++pf.rp >= pf.len) {                /* (rp: samples recorded) */
                pf.state = 1;
                pf.rp = 0;
            }
        } else {
            pb_loop(pf.rp, pf.len, pf.rev, pf.wr, &yl, &yr);
            if (pf.xn) {                            /* the loop it switched from, fading out */
                int32_t ol, orr, g = (int32_t)pf.xn;
                pb_loop(pf.xrp, pf.xlen, pf.xrev, pf.wr, &ol, &orr);
                yl += (ol * g) >> SL_RAMP_LOG2;
                yr += (orr * g) >> SL_RAMP_LOG2;
                pf.xn--;
                if (++pf.xrp >= pf.xlen)
                    pf.xrp = 0;
            }
            if (++pf.rp >= pf.len)
                pf.rp = 0;
            on = 1;
        }
    } else if (pf.mode == BM_TAPE) {
        pf.wr = pb_rec(pf.wr, l, r);
        if (pf.wr >= 2u) {                          /* read behind the writing, slower and slower */
            uint32_t f = pf.tpos >> 16;
            int32_t fr = (int32_t)((pf.tpos >> 1) & 0x7FFFu), a, b, env;
            const int16_t *p = &sl_buf[0][0] + 2u * (f & (PB_FRAMES - 1u));
            const int16_t *s = &sl_buf[0][0] + 2u * ((f + 1u) & (PB_FRAMES - 1u));
            a = p[0];
            b = s[0];
            yl = (a + (((b - a) * fr) >> 15)) << 1;
            a = p[1];
            b = s[1];
            yr = (a + (((b - a) * fr) >> 15)) << 1;
            env = pf.tv >= 8192u ? 32768 : (int32_t)(pf.tv << 2);   /* the last eighth fades to silence */
            yl = mulq16(yl, (uint32_t)env << 1);
            yr = mulq16(yr, (uint32_t)env << 1);
            pf.tpos += pf.tv >> 1;
            pf.tv = pf.tv > pf.dv ? pf.tv - pf.dv : 0u;
            on = 1;
        }
    } else if (pf.mode == BM_FRZ) {
        if (pf.wr < PB_FREC)
            pf.wr = pb_rec(pf.wr, l, r);
        if (pf.wr >= PB_GRAIN / 2u) {               /* two grains of what it caught, triangle windows */
            perf_grain(0, &yl, &yr);
            perf_grain(1, &yl, &yr);
            yl >>= 10;                              /* (the windows sum to PB_GRAIN / 2) */
            yr >>= 10;
            on = 1;
        }
    } else if (pf.mode == BM_HARM) {
        perf_harm(l, r, &yl, &yr);
        on = 2;                                     /* (KNOB 4 is the shimmer: the level stays full) */
    } else if (pf.mode == BM_GLCH) {
        perf_glitch(l, r, &yl, &yr);
        on = 2;                                     /* (the live sound between its moves: full) */
    }
    pf.tw = on && pf.src != PF_N ? on == 2 ? 32768 : pf.lvl : 0;
    pf.w += clamp(pf.tw - pf.w, -SL_SLOPE, SL_SLOPE);
    if (pf.w) {
        *pl = pf_mix(l, yl, pf.w);
        *pr = pf_mix(r, yr, pf.w);
    } else if (pf.src == PF_N) {                    /* faded out: the next one, or the buffer back */
        perf_buf_done();
    }
}

/* one channel of a state-variable filter (k = 1): x in Q15 >> 2 */
static inline int32_t pf_svf(int32_t x, int32_t *z, const int16_t *c, int hp)
{
    int32_t v3 = x - z[1], v1 = (c[0] * z[0] + c[1] * v3) >> 14, v2 = z[1] + ((c[1] * z[0] + c[2] * v3) >> 14);
    z[0] = 2 * v1 - z[0];
    z[1] = 2 * v2 - z[1];
    return hp ? x - v1 - v2 : v2;
}

static __attribute__((noinline)) void perf_switch(uint32_t a) { perf_buf_select(perf_pick(a)); }

/* the UI: OCT UP / DN is the buffer effect playing (KNOB 4 is its shimmer, the card says so) */
static int perf_harm_on(void) { return (PF_HARM >> perf_pick(perf_act)) & 1u; }

/* FLANGER / PHASER: the sweep's place at this block's first sample, a cycle every `s` 1/16s of the transport's clock
 * (pf.ph: in time with the bars while playing), and its step a sample (*inc) */
static uint32_t perf_lfo(uint32_t s, uint32_t n, uint32_t *inc)
{
    uint32_t per = s * pf.P;
    *inc = 0xFFFFFFFFu / per;
    return ((pf.ph - n) % per) * *inc;
}
/* a triangle of the sweep's place q, 0 .. 65534 (Q16) */
static inline uint32_t pf_tri(uint32_t q)
{
    uint32_t t = q >> 16;
    return t < 32768u ? t << 1 : (65535u - t) << 1;
}
/* the share a FLANGER / PHASER fades to: KNOB 4 DEPTH (its shimmer while OCT UP / DN plays: full) */
static int32_t perf_mod_depth(void) { return (PF_HARM >> perf_pick(perf_act)) & 1u ? 32768 : 32768 - perf_k[3] * 327; }

/* FLANGER on one side c: x in, the line read at the sweep's place q (see the top) */
static inline int32_t fl_side(uint32_t c, int32_t x, uint32_t q)
{
    uint32_t t = pf_tri(q), d = (FL_MIN << 16) + (FL_MAX - FL_MIN) * ((t * t) >> 16);   /* the delay, Q16 samples */
    int32_t r0 = (int32_t)pf.fwp - (int32_t)(d >> 16), r1, a, v, fr = (int32_t)((d >> 1) & 0x7FFFu);
    if (r0 < 0)
        r0 += (int32_t)FL_LEN;
    r1 = r0 ? r0 - 1 : (int32_t)FL_LEN - 1;
    a = fl_buf[r0][c];
    v = a + (((fl_buf[r1][c] - a) * fr) >> 15);
    fl_buf[pf.fwp][c] = (int16_t)clamp((x >> 1) + softclip(mulq15(v, FL_FB)), -32767, 32767);
    return pf_mix(x, mulq16((x >> 1) + v, 55706u), pf.fw);   /* (x + delayed) / 2 * 0.85 (v: stored at half) */
}
/* after CRUSH, while held or fading: FLANGER (noinline, its own loop: the audio ISR's code stays as it was) */
static __attribute__((noinline)) void perf_flanger(int32_t *bl, int32_t *br, uint32_t n)
{
    uint32_t i, c, inc, q = perf_lfo(16u, n, &inc);
    int32_t tw = pf.act & PF_BIT(PF_FLG) ? perf_mod_depth() : 0, *const b[2] = {bl, br};
    if (!pf.fw && !(pf.act & PF_BIT(PF_FLG))) {         /* let go and faded: off, the line empty next time */
        pf.fn = 0;
        return;
    }
    if (!pf.fn)                                         /* (starting: the line empty) */
        memset(fl_buf, 0, sizeof fl_buf);
    for (i = 0; i < n; i++, q += inc) {
        pf.fw += clamp((pf.fn > FL_MAX + 1u ? tw : 0) - pf.fw, -SL_SLOPE, SL_SLOPE);   /* (heard once it holds 8 ms) */
        for (c = 0; c < 2u; c++)                        /* (one call: inlined; the right a quarter of the sweep behind) */
            b[c][i] = fl_side(c, b[c][i], q - (c << 30));
        if (++pf.fwp >= FL_LEN)
            pf.fwp = 0;
        if (pf.fn <= FL_MAX + 1u)
            pf.fn++;
    }
}

/* PHASER: the stages' coefficient a (Q14) for a break of 150 Hz * 2^(5 i / 32): a = (g - 1) / (g + 1), g = tan(pi f / fs) */
static const int16_t PH_A[33] = {
    -16038, -15998, -15955, -15906, -15853, -15793, -15727, -15653, -15572, -15481, -15381, -15270, -15147, -15012,
    -14862, -14696, -14514, -14313, -14092, -13849, -13582, -13290, -12970, -12621, -12240, -11825, -11375, -10886,
    -10356, -9784, -9166, -8500, -7783,
};
/* PHASER: the stages' coefficient at the sweep's place q (Q14) */
static int32_t ph_coef(uint32_t q)
{
    uint32_t t = pf_tri(q), i = t >> 11;
    return PH_A[i] + (((PH_A[i + 1u] - PH_A[i]) * (int32_t)(t & 2047u)) >> 11);
}
/* PHASER on one side c: x in, the stages' coefficient a (rounded: no DC creeping in through the low breaks) */
static inline int32_t ph_side(uint32_t c, int32_t x, int32_t a)
{
    int32_t xs = clamp((x + 2) >> 2, -16383, 16383), u = xs + ((pf.pfb[c] * PH_FB + 16384) >> 15), y = u;
    uint32_t s;
    for (s = 0; s < PH_ST; s++) {                       /* y = a (u - y1) + u1 */
        y = clamp(pf.px[c][s] + ((a * (u - pf.py[c][s]) + 8192) >> 14), -65535, 65535);
        pf.px[c][s] = u;
        pf.py[c][s] = y;
        u = y;
    }
    pf.pfb[c] = clamp(y, -32767, 32767);
    u = xs + y;                                         /* (x + y) / 2 * 0.9, x 4 (>> 2 above): (x + y) * 1.8 */
    return pf_mix(x, u + mulq16(u, 52429u), pf.pw);
}
/* after FLANGER, while held or fading: PHASER (noinline, as FLANGER). The coefficients a block at a time (at its
 * middle: 2.9 ms at most, the sweep moves 1 % in frequency meanwhile) */
static __attribute__((noinline)) void perf_phaser(int32_t *bl, int32_t *br, uint32_t n)
{
    uint32_t i, c, inc, q = perf_lfo(8u, n, &inc) + (n >> 1) * inc;
    int32_t tw = pf.act & PF_BIT(PF_PHS) ? perf_mod_depth() : 0, *const b[2] = {bl, br};
    int32_t a[2] = {ph_coef(q), ph_coef(q - 0x40000000u)};   /* (the right a quarter of the sweep behind) */
    if (!pf.pw) {                                       /* starting: the stages from rest */
        memset(pf.px, 0, sizeof pf.px);
        memset(pf.py, 0, sizeof pf.py);
        pf.pfb[0] = pf.pfb[1] = 0;
    }
    for (i = 0; i < n; i++) {
        pf.pw += clamp(tw - pf.pw, -SL_SLOPE, SL_SLOPE);
        for (c = 0; c < 2u; c++)
            b[c][i] = ph_side(c, b[c][i], a[c]);
    }
}

/* PUMP's gain at q samples into the beat (beat samples long), floor fl (Q15): down in 10 ms, back over the beat (a
 * square law: slow out of the duck, quick at its end) */
static int32_t pump_at(uint32_t q, uint32_t beat, int32_t fl)
{
    uint32_t x;
    if (q < 441u)
        return 32768 - (int32_t)((uint32_t)(32768 - fl) * q / 441u);
    x = beat > 441u ? ((q - 441u) * 1024u / (beat - 441u)) << 5 : 32768u;   /* Q15 */
    if (x > 32768u)
        x = 32768u;
    return fl + (int32_t)(((uint32_t)(32768 - fl) * ((x * x) >> 15)) >> 15);
}
/* TRANCE GATE and PUMP, after CRUSH, while on or gliding back: the master's level a sample at a time. GATE: the 1/16s
 * of its pattern (perf_gpat) open, the others down to 1 - AMOUNT, 1 ms edges. PUMP: ducks on every quarter note to its
 * floor (AMOUNT: 0 .. -24 dB). Both in time with pf.ph (the transport's 1/16 clock) */
static __attribute__((noinline)) void perf_gain(int32_t *bl, int32_t *br, uint32_t n)
{
    uint32_t i, P = pf.P, ph0 = pf.ph - n, st = (ph0 / P) & 15u, left = P - ph0 % P, beat = 4u * P;
    int gate = (pf.act >> PF_GATE) & 1u, pump = (pf.act >> PF_PUMP) & 1u;
    int32_t off = (int32_t)perf_amount(PF_GATE) * 327, p0 = 32768 - pf.pa, p1, fl, gg = 32768 - pf.ga;
    {
        uint32_t a = perf_amount(PF_PUMP), k = a / 5u;
        fl = k >= 20u ? PUMP_FL[20] : PUMP_FL[k] + (((int32_t)PUMP_FL[k + 1u] - PUMP_FL[k]) * (int32_t)(a % 5u)) / 5;
    }
    p1 = pump ? pump_at((ph0 + n) % beat, beat, fl) : 32768;
    if (!pump)                                      /* (let go: back up within the glide) */
        p1 = p0 + clamp(32768 - p0, -745 * (int32_t)n, 745 * (int32_t)n);
    p1 = (p1 - p0) / (int32_t)n;                    /* (now the glide's step a sample) */
    for (i = 0; i < n; i++) {
        int32_t gt, g;
        if (i == left)
            st = (st + 1u) & 15u;
        gt = !gate || ((perf_gpat >> st) & 1u) ? 32768 : 32768 - off;
        gg += clamp(gt - gg, -745, 745);            /* (1 ms edges) */
        g = p0 + p1 * (int32_t)(i + 1u);
        g = (gg * g) >> 15;
        bl[i] = mulq16(bl[i], (uint32_t)g << 1);
        br[i] = mulq16(br[i], (uint32_t)g << 1);
    }
    p0 += p1 * (int32_t)n;
    if (!pump && p0 > 32768 - (int32_t)n)           /* (the glide's rounding: home) */
        p0 = 32768;
    pf.pa = 32768 - p0;
    pf.ga = 32768 - gg;
}

/* after the master level: the buffer effect, LPF, HPF, CRUSH on l / r (stereo, Q15) */
static __attribute__((noinline)) void perf_block(int32_t *bl, int32_t *br, uint32_t n)
{
    uint32_t i, a = pf.act0, sh, hold;
    int32_t c = perf_k[1], lt, ht, ct;
    if ((pf.act & PF_BIT(PF_CRSH)) && (int32_t)perf_amount(PF_CRSH) > c)   /* the CRUSH key: its AMOUNT, KNOB 2's if more */
        c = (int32_t)perf_amount(PF_CRSH);
    if (pf.src < PF_NFX)                            /* the buffer effect's level: its AMOUNT, less KNOB 4's DEPTH cut */
        pf.lvl = ((int32_t)perf_amount(pf.src) * 32768 / 100) * (32768 - perf_k[3] * 327) >> 15;   /* (100 %: 32768) */
    if (c)
        pf.cc = c;
    ct = c ? 32768 : 0;
    sh = 4u + (uint32_t)pf.cc * 7u / 100u;
    hold = sh - 3u;
    if (pf.split)
        perf_switch(a);
    pf.hfb += clamp(perf_k[3] * HB_FB - pf.hfb, -512, 512);   /* OCT UP / DN's shimmer glides (~40 ms) */
    for (i = 0; i < n; i++) {
        int32_t l = bl[i], r = br[i];
        if (i == pf.split) {
            a = pf.act;
            perf_switch(a);
        }
        if (pf.mode != BM_NONE)
            perf_buf(&l, &r);
        lt = (a & PF_BIT(PF_LPF)) || perf_k[0] < 0 || pf.lc < PF_TOP ? 32768 : 0;
        pf.la += clamp(lt - pf.la, -SL_SLOPE, SL_SLOPE);
        if (pf.la) {
            int32_t fl = pf_svf(clamp(l >> 2, -32767, 32767), &pf.lz[0], pf.lk, 0) << 2;
            int32_t fr = pf_svf(clamp(r >> 2, -32767, 32767), &pf.lz[2], pf.lk, 0) << 2;
            l = pf_mix(l, fl, pf.la);
            r = pf_mix(r, fr, pf.la);
        } else {
            pf.lz[0] = pf.lz[1] = pf.lz[2] = pf.lz[3] = 0;
        }
        ht = (a & PF_BIT(PF_HPF)) || perf_k[0] > 0 || pf.hc > 0 ? 32768 : 0;
        pf.ha += clamp(ht - pf.ha, -SL_SLOPE, SL_SLOPE);
        if (pf.ha) {
            int32_t fl = pf_svf(clamp(l >> 2, -32767, 32767), &pf.hz[0], pf.hk, 1) << 2;
            int32_t fr = pf_svf(clamp(r >> 2, -32767, 32767), &pf.hz[2], pf.hk, 1) << 2;
            l = pf_mix(l, fl, pf.ha);
            r = pf_mix(r, fr, pf.ha);
        } else {
            pf.hz[0] = pf.hz[1] = pf.hz[2] = pf.hz[3] = 0;
        }
        {   /* CRUSH: fewer bits, a held sample (KNOB 2) */
            pf.cw += clamp(ct - pf.cw, -SL_SLOPE, SL_SLOPE);
            if (pf.cw) {
                if (++pf.cn >= hold) {
                    pf.cn = 0;
                    pf.chl = ((l >> sh) << sh) + (1 << (sh - 1u));
                    pf.chr = ((r >> sh) << sh) + (1 << (sh - 1u));
                }
                l = pf_mix(l, pf.chl, pf.cw);
                r = pf_mix(r, pf.chr, pf.cw);
            }
        }
        bl[i] = l;
        br[i] = r;
    }
    if ((pf.act & PF_BIT(PF_FLG)) || pf.fw || pf.fn)
        perf_flanger(bl, br, n);
    if ((pf.act & PF_BIT(PF_PHS)) || pf.pw)
        perf_phaser(bl, br, n);
    if ((pf.act & (PF_BIT(PF_GATE) | PF_BIT(PF_PUMP))) || pf.ga || pf.pa)
        perf_gain(bl, br, n);
    pf.busy = pf.act || pf.mode != BM_NONE || pf.w || pf.la || pf.ha || pf.cw || pf.td || pf.mute || pf.fw || pf.pw || pf.thr ||
              pf.fn || perf_k[0] || perf_k[1] || perf_k[2] || pf.ga || pf.pa || pf.rnd || pf.bt || pf.dt;
}
