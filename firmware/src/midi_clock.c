/* SPDX-License-Identifier: GPL-3.0-only
 * Adapted from MIDI clock contributions by ChanceTheMaker and keremimo (2026).
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Audio ISR state. Input timestamps keep USB/TRS jitter outside the render loop. On the device (usb.c mi_vt_on) the
 * pulses carry TIMER4 ticks (0.1 ms, the TRS bytes' own) and are taken in the block they arrived in, one half later:
 * the tempo (6 pulses), the pulse spacing and the steps between pulses come from those ticks and the block's end
 * (mi_vt_end), not from milliseconds that the four blocks of a half share (2026-12-05: steps followed the half buffer,
 * up to 2.9 ms loose, and a 20.8 ms pulse measured as 20 or 21 ms ran fast, then waited). Host tests without the
 * audio ISR keep the milliseconds */
#ifndef FM1_TICKS_PER_US
#define FM1_TICKS_PER_US 1u
#endif
#define MC_TPMS (1000u * FM1_TICKS_PER_US)             /* ticks a millisecond */
_Static_assert((FS * 4u) % 100u == 0u && (FS * 24u) % 100u == 0u, "midi_clock: the beat from microseconds");
static struct {
    uint32_t pos, rendered, last_ms, start_ms, rem, interval_ms;
    uint32_t pulse_samples, interp_q8, tempo_ms;
    uint32_t last_t, interval_t, tempo_t;              /* the same in TIMER4 ticks (mi_vt_on) */
    uint8_t mode, have_pulse, tempo_valid, tempo_n;
} midi_clock;

static __attribute__((noinline)) void midi_clock_transport(uint32_t status, uint32_t ms)
{
    if (status == 0xFAu) {                         /* Start: step zero */
        midi_clock.pos = midi_clock.rendered = midi_clock.rem = 0;
        midi_clock.have_pulse = midi_clock.tempo_valid = 0;
        midi_clock.interval_ms = midi_clock.interval_t = 0;
        midi_clock.start_ms = ms;
        seq_start();
    } else if (status == 0xFBu) {                  /* Continue: preserve the step */
        midi_clock.pos = midi_clock.rendered;
        midi_clock.rem = 0;
        midi_clock.have_pulse = midi_clock.tempo_valid = 0;
        midi_clock.interval_ms = midi_clock.interval_t = 0;
        midi_clock.start_ms = ms;
        if (!song.playing)
            motion_begin();
        song.playing = 1;
    } else if (status == 0xFCu) {
        seq_stop();
    }
}

static __attribute__((noinline)) void midi_clock_pulse(uint32_t ms, uint32_t t)
{
    uint32_t q, fine = mi_vt_on, counted = 0;
    if (fine && song.playing && midi_clock.have_pulse) {   /* (the device: this pulse at the tempo it closes, before a */
        q = beat_samples() + midi_clock.rem;           /* new one is read, so the steps and the pulses stay one grid) */
        midi_clock.pos += q / 24u;
        midi_clock.rem = q % 24u;
        counted = 1;
    }
    if (!midi_clock.tempo_valid) {
        midi_clock.tempo_valid = 1;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_t = t;
        midi_clock.tempo_n = 0;
    } else if (++midi_clock.tempo_n == 6u) {
        uint32_t dt = ms - midi_clock.tempo_ms, dtt = t - midi_clock.tempo_t;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_t = t;
        midi_clock.tempo_n = 0;
        /* Six clocks are a quarter of a beat. Reject gaps and corrupt bursts. */
        if (fine ? dtt >= 62u * MC_TPMS && dtt <= 375u * MC_TPMS : dt >= 62u && dt <= 375u) {
            uint32_t old_beat = beat_samples(), new_beat = fine ? dtt / FM1_TICKS_PER_US * (FS * 4u / 100u) / 10000u :
                                                                  (uint32_t)FS * dt / 250u;
            if (fine)                               /* (a whole number of samples a pulse: a 1/16 is then exactly 6 pulses,
                                                     * 1/32 3, 16T 4. With FS * 4 * dt / 1000 ms as it fell, a pulse was
                                                     * 918.75 samples at 120 BPM and a 1/16 5512 (beat / 4, cut): the steps
                                                     * slipped 0.5 sample a 1/16 against the master's pulses, for good) */
                new_beat = (new_beat + 12u) / 24u * 24u;
            if (fine && midi_beat_samples && new_beat + old_beat / 512u >= old_beat && new_beat <= old_beat + old_beat / 512u)
                new_beat = old_beat;                /* (within 0.2 %: the stamps' 0.1 ms, not the tempo: each change
                                                     * rescales the steps' phase; the pulses keep the time either way) */
            if (song.playing && new_beat != old_beat) {
                uint32_t i, ratio = (new_beat << 12) / old_beat;
                /* Preserve each track's fractional step phase when the master
                 * changes tempo. The next pulse then lands on its new boundary. */
                for (i = 0; i < NTRK; i++) {
                    if (trk[i].seq_pos < (uint32_t)FS * 2u)
                        trk[i].seq_pos = (uint32_t)(((uint64_t)trk[i].seq_pos * ratio + 2048u) >> 12);
                    if (trk[i].seq_off)
                        trk[i].seq_off = (uint32_t)(((uint64_t)trk[i].seq_off * ratio + 2048u) >> 12);
                    if (trk[i].nd_late)            /* (NUDGE: the latched plays, seq_pos + 1, with the step) */
                        trk[i].nd_late = (uint32_t)(((uint64_t)(trk[i].nd_late - 1u) * ratio + 2048u) >> 12) + 1u;
                    if (trk[i].nd_early)
                        trk[i].nd_early = (uint32_t)(((uint64_t)(trk[i].nd_early - 1u) * ratio + 2048u) >> 12) + 1u;
                }
                if (clk_pos < (uint32_t)FS * 2u)   /* (the metronome's beat as the steps) */
                    clk_pos = (uint32_t)(((uint64_t)clk_pos * ratio + 2048u) >> 12);
                if (fine) {                        /* (the device: how far the sequencer is from this pulse scales with
                                                     * the steps' phases, so the next step boundary is still this pulse's
                                                     * grid. Before, a start at another tempo than the master's (the first
                                                     * beat runs at the FM-1's BPM until 6 pulses are read) left the steps
                                                     * a fixed few ms off the pulses for the whole song: 120 -> 174 BPM
                                                     * 6.2 ms late, -> 90 6.7 ms early) */
                    int32_t d = (int32_t)(midi_clock.pos - midi_clock.rendered);
                    midi_clock.rendered = midi_clock.pos - (uint32_t)(((int64_t)d * ratio + 2048) >> 12);
                    midi_clock.rem = 0;
                }
            }
            midi_beat_samples = new_beat;
            song.g[G_BPM] = (int16_t)clamp(fine ? (int32_t)((15000u * MC_TPMS + dtt / 2u) / dtt) : (int32_t)((15000u + dt / 2u) / dt),
                                           40, 240);
        }
    }
    if (song.playing) {
        if (midi_clock.have_pulse) {
            uint32_t interval = ms - midi_clock.last_ms, it = t - midi_clock.last_t;
            if (interval >= 8u && interval <= 80u)
                midi_clock.interval_ms = interval;
            if (it >= 8u * MC_TPMS && it <= 80u * MC_TPMS)
                midi_clock.interval_t = it;
            if (!counted) {
                q = beat_samples() + midi_clock.rem;
                midi_clock.pos += q / 24u;
                midi_clock.rem = q % 24u;
            }
        }
        midi_clock.have_pulse = 1;
    }
    midi_clock.pulse_samples = beat_samples() / 24u;
    if (!midi_clock.interval_ms)
        midi_clock.interval_ms = beat_samples() * 1000u / ((uint32_t)FS * 24u);
    midi_clock.interp_q8 = midi_clock.pulse_samples * 256u / midi_clock.interval_ms;
    if (!midi_clock.interval_t)
        midi_clock.interval_t = beat_samples() * 10000u / ((uint32_t)FS * 24u / 100u) * FM1_TICKS_PER_US;   /* (us; no 64-bit
                                                     * divide on the device) */
    midi_clock.last_ms = ms;
    midi_clock.last_t = t;
}

static __attribute__((noinline)) uint32_t midi_clock_advance(uint32_t now)   /* (out of the ISR's body: its layout) */
{
    uint32_t target, elapsed, offset, n;
    if (!midi_clock.have_pulse)
        return 0;
    /* Interpolate to the next pulse, never across it before it arrives. */
    if (mi_vt_on) {                                /* (the device: to this block's end, in ticks) */
        elapsed = mi_vt_end - midi_clock.last_t;
        if ((int32_t)elapsed < 0)
            elapsed = 0;
        if (elapsed > midi_clock.interval_t)
            elapsed = midi_clock.interval_t;
        offset = (elapsed >> 4) * midi_clock.pulse_samples / ((midi_clock.interval_t >> 4) ? midi_clock.interval_t >> 4 : 1u);
                                                   /* (in 16 ticks, 0.67 us: no 64-bit divide on the device) */
    } else {
        elapsed = now - midi_clock.last_ms;
        if (elapsed > midi_clock.interval_ms)
            elapsed = midi_clock.interval_ms;
        offset = elapsed * midi_clock.interp_q8 >> 8;
    }
    if (offset >= midi_clock.pulse_samples)
        offset = midi_clock.pulse_samples - 1u;
    target = midi_clock.pos + offset;
    n = (int32_t)(target - midi_clock.rendered) > 0 ? target - midi_clock.rendered : 0u;
    if (n > (uint32_t)FS / 8u)
        n = (uint32_t)FS / 8u;
    midi_clock.rendered += n;
    return n;
}

