/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* MIDI in time (2026-12-05: the Syntakt over TRS sounded a few ms loose). The device's timing, emulated on its own
 * clock (TIMER4, 24 MHz): the audio ISR every half buffer (128 frames, 69,632 ticks) with its entry up to 50 us late
 * and a render of 1.6 ms (TIMER5's ticks nested in it do not parse), TRS bytes stamped on the 10 kHz tick after they
 * arrive and parsed on the first tick outside a render, as main.c / midi_uart.c do. Through the real audio ISR
 * (audio.c fm1_alnk0_irq -> mix_block -> seq.c events_block); each event's sound leaves the DMA with the block that
 * takes it (AUDIO_BLOCK_HOOK: that block's DMA time).
 *   notes   2000 note-ons at random times (channel 1, TRS): latency = DMA time - arrival. Its spread (the jitter) is
 *           at most a block (32 frames, 0.73 ms) plus the 0.1 ms stamp; before (build with -DMIDI_VT_OLD) a half
 *           buffer (2.9 ms).
 *   clock   the Syntakt's 24 ppq at 120 and 174 BPM into CLOCK TRS, Start then 8 bars: each 1/16 step's first block
 *           against its pulse's arrival: the spread at most a block and a stamp; the tempo read exactly.
 * Prints the before / after numbers it measures. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static uint32_t cur_out;                                 /* the block being rendered: when it leaves the DMA (ticks) */
static uint32_t ev_n, ev_t[8192], ev_kind[8192];         /* events taken: their block's DMA time, note-on 1 / clock 2 */
/* each block: its DMA time; before it, the sequencer's samples, its 1/16 step and the samples into it (seq.c clk_*) */
static uint32_t hb_n, hb_out[40000], hb_r[40000], hb_cp[40000], hb_cs[40000];
#define AUDIO_BLOCK_HOOK(t)                                                                                          (cur_out = (t), hb_n < 40000u ? (hb_out[hb_n] = (t), hb_r[hb_n] = midi_clock.rendered, hb_cp[hb_n] = clk_pos,                                        hb_cs[hb_n++] = clk_step) : 0u)
#define MIDI_IN_HOOK(pkt, tt)                                                                                    \
    do {                                                                                                         \
        if (ev_n < 8192u && (((pkt) >> 8 & 0xF0u) == 0x90u || ((pkt) >> 8 & 0xFFu) == 0xF8u)) {                 \
            ev_t[ev_n] = cur_out;                                                                                \
            ev_kind[ev_n++] = ((pkt) >> 8 & 0xFFu) == 0xF8u ? 2u : 1u;                                           \
        }                                                                                                        \
    } while (0)
#define FM1_TICKS_PER_US 24u                             /* (TIMER4, before seq.c / midi_clock.c see it) */
#define main hostsim_main
#include "hostsim.c"
#undef main
#define FM1_AUDIO_HALF 0x80u
static uint32_t host_clock, host_half;
static volatile uint32_t t5_nested_ticks;
static uint32_t fm1_ticks(void) { return host_clock; }
static uint8_t fm1_audio_pending(void) { return FM1_AUDIO_HALF; }
static void fm1_audio_ack_aux(uint8_t p) { (void)p; }
static uint32_t fm1_audio_free_half(void) { return host_half++ & 1u; }
static void fm1_audio_ack_half(void) {}
static void fm1_audio_init(int32_t *b, uint32_t n, void (*isr)(void), uint32_t p) { (void)b; (void)n; (void)isr; (void)p; }
void isr_alnk0(void) {}
#define FELUCCA_UAC 0
#include "../firmware/src/audio.c"

static int check(const char *what, int ok)
{
    printf("midi time: %-70s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
#define TICK 2400u                                       /* TIMER5: 100 us */
#define RENDER (1600u * 24u)                             /* a render: 1.6 ms */
#define NH 6000u                                         /* halves emulated (17.4 s) */
static uint32_t isr_t[NH + 1u];
static uint32_t rnd = 12345u;
static uint32_t rn(void) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return rnd; }

static void fresh(uint32_t clock)
{
    uint32_t p;
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    memset(&midi_clock, 0, sizeof midi_clock);
    host_tracks_init();
    for (p = 0; p < NPART; p++)
        host_preset(&trk[p], 0, 0);
    transport_req = panic_req = 0;
    seq_stop();
    clk_pos = CLK_START;
    mi_r = mi_w = 0;
    midi_in_overflow = 0;
    midi_beat_samples = 0;
    song.g[G_CLOCK] = (int16_t)clock;
    song.g[G_BPM] = 120;
    vt_ok = 0;
    mi_vt_on = 0;
    host_half = 0;
    ev_n = 0;
    for (p = 0; p <= NH; p++)                            /* the ISR's entries: on the half, up to 50 us late */
        isr_t[p] = 1000000u + p * HALF_TICKS + rn() % 1200u;
}
/* when a byte that arrived at a is queued (stamped on the next tick; parsed on the first tick outside a render) */
static uint32_t parse_at(uint32_t s)
{
    uint32_t k;
    for (k = 0; k <= NH; k++)
        if (s >= isr_t[k] && s < isr_t[k] + RENDER)
            return (isr_t[k] + RENDER + TICK - 1u) / TICK * TICK;
    return s;
}
/* run the halves with these arrivals (sorted): each queued (pkt, source) when parsed, stamped when seen */
static uint32_t *arr_t, *arr_pkt, narr;
static void emulate(uint32_t src)
{
    uint32_t k, i = 0;
    for (k = 0; k < NH; k++) {
        while (i < narr) {
            uint32_t s = (arr_t[i] + TICK - 1u) / TICK * TICK, p = parse_at(s);
            if (p >= isr_t[k])
                break;
            midi_in_now = s;
            fm1_ms = s / (1000u * FM1_TICKS_PER_US);
            (void)midi_enqueue(arr_pkt[i], src);
            i++;
        }
        host_clock = isr_t[k];
        fm1_ms = host_clock / (1000u * FM1_TICKS_PER_US);
        fm1_alnk0_irq();
    }
}

int main(void)
{
    static uint32_t at[8192], pk[8192];
    uint32_t i, k, n, lo, hi, ok;
    int bad = 0;
    char what[200];
    /* notes on channel 1 at random times */
    fresh(0);
    for (n = 0, k = 1500000u; n < 4000u && k < isr_t[NH - 8u]; n += 2u) {
        k += 150000u + rn() % 300000u;                   /* every 6..19 ms */
        at[n] = k;
        pk[n] = 0x9u | 0x90u << 8 | (48u + n % 24u) << 16 | 100u << 24;
        at[n + 1u] = k + 60000u;
        pk[n + 1u] = 0x8u | 0x80u << 8 | (48u + n % 24u) << 16;
    }
    arr_t = at; arr_pkt = pk; narr = n;
    emulate(2);
    lo = ~0u; hi = 0;
    for (i = 0, k = 0; i < ev_n && k < narr; i++, k += 2u) {
        uint32_t l = ev_t[i] - at[k];
        lo = l < lo ? l : lo;
        hi = l > hi ? l : hi;
    }
    snprintf(what, sizeof what, "%u TRS notes: latency %.2f .. %.2f ms, jitter %.2f ms%s", ev_n, lo / 24000.0, hi / 24000.0,
             (hi - lo) / 24000.0,
#ifdef MIDI_VT_OLD
             " (before)"
#else
             ""
#endif
    );
#ifdef MIDI_VT_OLD
    printf("midi time: %s\n", what);
#else
    bad += check(what, ev_n == narr / 2u && hi - lo <= CTL * DAC_TICKS + TICK + 1200u);
#endif
    /* the external clock: Start, then 24 ppq for 8 bars; the FM-1 at 120 BPM before (its first beat runs at that until 6
     * pulses are read). The last case changes tempo after 2 bars (120 -> 140) */
    {
        static const uint32_t B0[4] = {120, 174, 90, 120}, B1[4] = {120, 174, 90, 140};
        uint32_t b, base = 0;
        for (b = 0; b < 4u; b++) {
            uint32_t np = 24u * 4u * 8u, step, kk, sum = 0, cnt = 0;
            double tt = 2000000.0 + 2400.0;
            fresh(2);
            at[0] = 2000000u;
            pk[0] = 0xFu | 0xFAu << 8;
            for (i = 0; i < np; i++) {
                at[1u + i] = (uint32_t)tt;
                pk[1u + i] = 0xFu | 0xF8u << 8;
                tt += 60.0 / (i < 192u ? B0[b] : B1[b]) / 24.0 * 24e6;
            }
            arr_t = at; arr_pkt = pk; narr = np + 1u;
            hb_n = 0;
            emulate(2);
            /* the k-th step change is pulse 6k's step; inside its block at the share of the block's advance that reaches
             * the step's end. Left out: the first two beats and the beat after a tempo change (the tempo being read) */
            lo = ~0u; hi = 0; ok = hb_n > 8u;
            for (step = 0, kk = 0; ok && kk + 1u < hb_n; kk++) {
                uint32_t adv, P, t, r;
                if (hb_cp[kk] == CLK_START || hb_cp[kk + 1u] == CLK_START || hb_cs[kk + 1u] == hb_cs[kk])
                    continue;
                step++;
                adv = hb_r[kk + 1u] - hb_r[kk];
                P = hb_cp[kk] + adv - hb_cp[kk + 1u];       /* (the step's length: what the wrap took) */
                t = hb_out[kk] + (uint32_t)((uint64_t)(P - hb_cp[kk]) * CTL * DAC_TICKS / (adv ? adv : 1u));
                if (step < 8u || 1u + 6u * step >= narr - 24u || (B0[b] != B1[b] && step >= 32u && step < 40u))
                    continue;
                r = t - at[1u + 6u * step];
                lo = r < lo ? r : lo;
                hi = r > hi ? r : hi;
                sum += r;
                cnt++;
            }
            ok &= step > 100u && cnt;
            if (b == 0u && cnt)
                base = sum / cnt;
            if (B0[b] == B1[b])
                snprintf(what, sizeof what, "CLOCK TRS at %u BPM: each 1/16 vs its pulse %.2f .. %.2f ms (jitter %.2f), BPM %d",
                         B0[b], lo / 24000.0, hi / 24000.0, (hi - lo) / 24000.0, song.g[G_BPM]);
            else
                snprintf(what, sizeof what, "CLOCK TRS %u -> %u BPM after 2 bars: %.2f .. %.2f ms (jitter %.2f), BPM %d",
                         B0[b], B1[b], lo / 24000.0, hi / 24000.0, (hi - lo) / 24000.0, song.g[G_BPM]);
#ifdef MIDI_VT_OLD
            printf("midi time: %s (before)\n", what);
#else
            /* jitter within a block and a stamp; the same delay at every tempo (within 0.5 ms of 120's) */
            bad += check(what, ok && hi - lo <= CTL * DAC_TICKS + TICK + 1200u && song.g[G_BPM] == (int16_t)B1[b] &&
                               (uint32_t)abs((int32_t)(sum / (cnt ? cnt : 1u)) - (int32_t)base) <= 12000u);
#endif
        }
    }
    printf(bad ? "midi time: %d FAILED\n" : "midi time: all passed\n", bad);
    return bad ? 1 : 0;
}
