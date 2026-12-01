/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio): the Prophet-5 engine (Melodee's PROPHET, firmware/src/eng_prophet_test.c,
 *   prophet_patch.c; the copy ported is D:\Switchblade\melodee-main)
 * Switch Blade: this port (the plan d:/Switchblade/2026-11-29-pro5-engine.md, P2)
 *
 * PRO-5: the Prophet-5, engine 6 (GW-Z's number before 2026-11-29). Melodee's DSP, line for line where it is the sound:
 *   - two oscillators: band-limited saw / pulse (polyBLEP), B's triangle, B's Lo-Freq (7 octaves down, free-running) and
 *     keyboard-off, fractional hard sync; the mixer with noise;
 *   - the filter's two characters: SSI (Rev 1/2: every stage saturated, the filter envelope's linear decay) and Curtis
 *     (Rev 3/4: the input saturated), four TPT one-poles with the feedback solved, table tanh;
 *   - audio-rate exponential Poly-Mod (the filter envelope and B into A's frequency, A's width, the cutoff); the wheel LFO
 *     (saw / triangle / square mixed, noise blended, 0.022..500 Hz), the native filter and amp envelopes, per-note
 *     Vintage mismatch, glide, unison, velocity switches, aftertouch, keyboard tracking from the lowest C;
 *   - the output's coupling capacitor (~5 Hz high-pass: the CEM3340's oscillators are unipolar).
 * Its calibration (the LFO's rate and depth, the cutoff knob, the envelope times, key tracking, the Poly-Mod ranges) is
 * Melodee's fit to a Rev-4 factory demo recording (its docs/PROPHET5_PROTOTYPE.md): one dry recording, not a hardware
 * calibration; the tables are tools/gen_pro5_tables.py.
 *
 * What changed for Switch Blade:
 *   - the patch: each part plays a factory program (P5_BASE, the part's P_RSV_LN + 2: a preset load sets it), its native
 *     bytes from PRO5_RAW (presets/four/pro5.py, tools/pro5_presets.py: Sequential's v1.03 programs); the eight EDIT slots
 *     and the common ENV are OFFSETS on its values (0 = the program as stored): MIX (A down, B up), TUNB (semitones), PW
 *     (A and B), PMOD (both Poly-Mod sources), CUT, RES, LFO (the initial amount), VINT; ENV (P_ED_FLT) the filter
 *     envelope's amount. The amp ADSR is the part's ENV page (P_ATK..P_REL: the preset writes the program's), the same
 *     10000^(v/127) ms law as the Prophet's. The native panel's other values stay the program's (no native editor);
 *   - the envelopes tick in .amp (voice.c calls it once a block before the voices, ownenv): the amp envelope, velocity
 *     and the Vintage level mismatch reach voice.c as the block's amplitude, whose ramp is Melodee's a0 -> a1
 *     interpolation; voice.c's own ENV -> cutoff term (envq15 x P_ED_FLT) is taken back out in the render;
 *   - the coupling capacitor per voice (it is linear: the same as Melodee's after the voices' sum), in float;
 *   - state for all 8 voice slots (Melodee: 5, by index modulo 5), in the part's engine memory (engines.c ENG_MEM);
 *   - the sample kernel p5_samples runs from SRAM (dsp.c DSP_HOT), its three per-sample tables in RAM;
 *   - not ported: Melodee's dual-core and batch paths, the 2x oversampling option, its native patch store, SysEx, the
 *     native bend range (the part's own), the MIDI release override. 1x sampling, as Melodee's default. */
#include "pro5_tables.h"

/* the native bytes of a program (Melodee's prophet_patch.c order); PRO5_RAW rows: 0..54, then BEND, RETRIGGER */
enum {
    P5_FREQ_A, P5_FREQ_B, P5_FINE_B, P5_SAW_A, P5_PULSE_A,
    P5_SAW_B, P5_TRI_B, P5_PULSE_B, P5_PW_A, P5_PW_B,
    P5_SYNC, P5_LOW_B, P5_KEY_B, P5_GLIDE, P5_LEVEL_A, P5_LEVEL_B,
    P5_NOISE, P5_CUTOFF, P5_RESONANCE, P5_KEY_FILTER, P5_FILTER_REV,
    P5_LFO_RATE, P5_LFO_INITIAL, P5_LFO_SAW, P5_LFO_TRI, P5_LFO_PULSE,
    P5_WHEEL_MIX, P5_WHEEL_FREQ_A, P5_WHEEL_FREQ_B, P5_WHEEL_PW_A,
    P5_WHEEL_PW_B, P5_WHEEL_FILTER, P5_POLY_ENV, P5_POLY_B,
    P5_POLY_FREQ, P5_POLY_PW, P5_POLY_FILTER, P5_VINTAGE,
    P5_PRESS_FILTER, P5_PRESS_LFO, P5_ENV_FILTER, P5_VEL_FILTER,
    P5_VEL_AMP, P5_ATTACK_FILTER, P5_ATTACK_AMP, P5_DECAY_FILTER,
    P5_DECAY_AMP, P5_SUSTAIN_FILTER, P5_SUSTAIN_AMP, P5_RELEASE_FILTER,
    P5_RELEASE_AMP, P5_RELEASE_ON, P5_UNISON, P5_UNISON_COUNT,
    P5_UNISON_DETUNE, P5_NV,                 /* 55 panel values */
    P5_RAW_BEND = P5_NV, P5_RAW_RETRIGGER    /* PRO5_RAW[k][55], [56] */
};
_Static_assert(P5_RAW_RETRIGGER + 1 == (int)sizeof PRO5_RAW[0], "PRO5_RAW: 55 panel bytes, BEND, RETRIGGER");

#define P5_BASE (P_RSV_LN + 2)           /* the factory program of the part (0..49), set by a preset load */
#define P5_POLY 5u                       /* the Prophet's five (the plan D4: device PERF decides 5 / 4 / 3) */
#define P5_ENV_END (1.0f / 1024.0f)      /* about -60 dB */
#define P5_DC_K 0.999287611f             /* the coupling capacitor: 1 - 2 pi 5 / FS */
_Static_assert(FS == 44100, "P5_DC_K: the sample rate");

typedef struct { float value; uint8_t stage; } p5_env_t;
typedef struct {
    uint32_t phase[2];
    float z[4], triangle, sync_tail, dc_x1, dc_y1;
    int32_t noise, drift, filter_drift, amp_drift, env_drift, glide_pitch;
    float f0, f1;                        /* the filter envelope at the block's start and end (pro5_amp) */
    float coeff_cut, coeff_k, coeff_g[4], coeff_inv;
    uint32_t coeff_valid;
    p5_env_t filter, amp;
} p5_voice_t;
typedef struct {
    float f0, f1, cut, k, filter_gain, filter_velocity, env_amount;
    float pa_env, pa_b, pf_env, pf_b, pw_env, pw_b, pwm_a, pwm_b, la, lb, ln;
    uint32_t ia, ib;
    const float *wheel, *wheel_pitch;
} p5_render_params_t;
typedef struct {
    p5_voice_t voice[NVOICE];
    uint32_t lfo;
    int32_t last_pitch, mod_noise;
    float wheel[CTL], wheel_pitch[CTL];
    uint8_t value[P5_NV], base_valid;
    int16_t key[10];                     /* what value[] was made from: the program, E0..E7, ENV */
    int32_t coarse_a, coarse_b, fixed_b, fine_b;
    float trim;                          /* the program's level trim as a gain (PRO5_TRIM, half dB) */
    p5_render_params_t base;
} p5_part_t;
#define P5_MEM ((uint16_t)sizeof(p5_part_t))

static inline p5_part_t *p5_part(const track_t *t) { return (p5_part_t *)ENG_MEM((uint32_t)(t - trk) % NPART); }
static inline p5_voice_t *p5_voice(const track_t *t, const voice_t *v) { return &p5_part(t)->voice[(uint32_t)(v - t->v) % NVOICE]; }
static inline uint32_t p5_base(const track_t *t) { return (uint32_t)clamp(t->p[P5_BASE], 0, (int32_t)NELEM(PRO5_RAW) - 1); }

/* ------------------------------------------------------------------ the sample helpers (all inline: the kernel is in SRAM) */
static inline __attribute__((always_inline)) uint32_t p5_noise(int32_t *st)   /* xorshift32, as dsp.c noise32 */
{
    uint32_t s = (uint32_t)*st;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    *st = (int32_t)s;
    return s;
}
/* Integer phase counters keep low-frequency tuning precise; everything after the phase is normalised fp32 */
static inline __attribute__((always_inline)) float p5_fast_blep(uint32_t ph, uint32_t inc)
{
    if (!inc)
        return 0.0f;
    if (ph < inc) {
        float x = (float)ph / (float)inc;
        return x + x - x * x - 1.0f;
    }
    if (ph > 0xFFFFFFFFu - inc) {
        float x = -(float)(0xFFFFFFFFu - ph) / (float)inc;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}
static inline __attribute__((always_inline)) float p5_fast_osc_saw(uint32_t ph, uint32_t inc)
{
    return (float)ph * (1.0f / 2147483648.0f) - 1.0f - p5_fast_blep(ph, inc);
}
/* tanh by table, linearly interpolated (< 6e-6 error, no integer steps) */
static inline __attribute__((always_inline)) float p5_fast_softclip(float x)
{
    float a = fm_fabsf(x) * 128.0f, y;
    uint32_t i;
    if (a >= 1024.0f)
        return x < 0.0f ? -1.0f : 1.0f;
    i = (uint32_t)a;
    y = P5_TANH[i] + (P5_TANH[i + 1u] - P5_TANH[i]) * (a - (float)i);
    return x < 0.0f ? -y : y;
}
/* 2^x for x in [-8, 6]: one octave interpolated, the power of two exact (< 1 ppm) */
static inline __attribute__((always_inline)) float p5_pitch_ratio(float x)
{
    int32_t octave = (int32_t)x;
    float pos, ratio;
    uint32_t i;
    fm_bits_t scale;
    if ((float)octave > x)
        octave--;
    pos = (x - (float)octave) * 512.0f;
    i = (uint32_t)pos;
    ratio = P5_EXP2[i] + (P5_EXP2[i + 1u] - P5_EXP2[i]) * (pos - (float)i);
    scale.u = (uint32_t)(octave + 127) << 23;
    return ratio * scale.f;
}
/* the native modulation sources: triangle +-0.5, saw / pulse 0..1 */
static inline __attribute__((always_inline)) float p5_lfo_wave(uint32_t phase, const uint8_t *p)
{
    float pos = (float)phase * (1.0f / 4294967296.0f), y = 0.0f;
    uint32_t n = 0;
    if (p[P5_LFO_SAW]) { y += pos; n++; }
    if (p[P5_LFO_TRI]) { y += phase < 0x80000000u ? pos * 2.0f - 0.5f : 1.5f - pos * 2.0f; n++; }
    if (p[P5_LFO_PULSE]) { y += phase < 0x80000000u ? 1.0f : 0.0f; n++; }
    return n == 1u ? y : n == 2u ? y * 0.5f : n == 3u ? y / 3.0f : 0.0f;
}
/* Four trapezoidal one-poles with the feedback solved algebraically. Curtis saturates the input, SSI each stage */
static inline __attribute__((always_inline)) float p5_filter_core(p5_voice_t *s, float input, float cutoff, float k, float gain, int curtis)
{
    float g, g2, g3, g4, reciprocal, sigma, u;
    cutoff = fm_clampf(cutoff, 0.0f, 127.0f);
    if (s->coeff_valid && cutoff == s->coeff_cut && k == s->coeff_k) {
        g = s->coeff_g[0]; g2 = s->coeff_g[1]; g3 = s->coeff_g[2]; g4 = s->coeff_g[3]; reciprocal = s->coeff_inv;
    } else {
        uint32_t i = (uint32_t)cutoff;
        g = P5_TPT_G[i];
        if (i < 127u)
            g += (P5_TPT_G[i + 1u] - g) * (cutoff - (float)i);
        g2 = g * g; g3 = g2 * g; g4 = g3 * g;
        reciprocal = 1.0f / (1.0f + k * g4);
        s->coeff_g[0] = g; s->coeff_g[1] = g2; s->coeff_g[2] = g3; s->coeff_g[3] = g4;
        s->coeff_cut = cutoff; s->coeff_k = k; s->coeff_inv = reciprocal; s->coeff_valid = 1;
    }
    sigma = (1.0f - g) * (g3 * s->z[0] + g2 * s->z[1] + g * s->z[2] + s->z[3]);
    u = p5_fast_softclip((input * gain - k * sigma) * reciprocal);
#define P5_STAGE(j, clip) do { \
    float delta = g * (u - s->z[j]), y = s->z[j] + delta; \
    s->z[j] = fm_clampf(y + delta, -1.83105469f, 1.83105469f); \
    if (fm_fabsf(s->z[j]) < 1e-20f) s->z[j] = 0.0f; \
    u = clip(y); \
} while (0)
#define P5_LINEAR(y) (y)
    if (curtis) { P5_STAGE(0, P5_LINEAR); P5_STAGE(1, P5_LINEAR); P5_STAGE(2, P5_LINEAR); P5_STAGE(3, P5_LINEAR); }
    else { P5_STAGE(0, p5_fast_softclip); P5_STAGE(1, p5_fast_softclip); P5_STAGE(2, p5_fast_softclip); P5_STAGE(3, p5_fast_softclip); }
#undef P5_LINEAR
#undef P5_STAGE
    return p5_fast_softclip(u);
}
static inline __attribute__((always_inline)) float p5_wave(uint32_t phase, uint32_t inc, uint32_t pw, int saw, int pulse, int tri, float *triangle)
{
    float y = 0.0f, a, square = 0.0f;
    if (!saw && !pulse && !tri)
        return 0.0f;
    a = p5_fast_osc_saw(phase, inc);
    if (saw)
        y += a * 0.5f;
    if (pulse) {
        square = (a - p5_fast_osc_saw(phase + pw, inc)) * 0.5f;
        y += square;
    }
    if (tri) {
        if (!pulse || pw != 0x80000000u)
            square = (a - p5_fast_osc_saw(phase + 0x80000000u, inc)) * 0.5f;
        *triangle = fm_clampf(*triangle * (32767.0f / 32768.0f) + square * (float)inc * (8.0f / 4294967296.0f), -1.220703125f, 1.220703125f);
        y += *triangle * 0.5f;
    }
    return y;
}
static inline __attribute__((always_inline)) float p5_sync_fraction(uint32_t distance, uint32_t inc)
{
    return inc ? fm_minf((float)distance / (float)inc, 1.0f) : 0.0f;
}
static inline __attribute__((always_inline)) uint32_t p5_pw(float value)
{
    return (uint32_t)(fm_clampf(value, 0.03125f, 31743.0f / 32768.0f) * 4294967296.0f);
}
/* exponential Poly-Mod, x in octaves, capped below Nyquist */
static inline __attribute__((always_inline)) uint32_t p5_inc(uint32_t base, float x)
{
    if (!x)
        return base;
    return (uint32_t)fm_clampf((float)base * p5_pitch_ratio(fm_clampf(x, -8.0f, 6.0f)), 1.0f, 1932735232.0f);
}
static inline __attribute__((always_inline)) uint32_t p5_wheel_inc(uint32_t base, float ratio)
{
    if (ratio == 1.0f)
        return base;
    return (uint32_t)fm_minf((float)base * ratio, 1932735232.0f);
}

/* ------------------------------------------------------------------ the kernel (SRAM): one voice, one block */
/* Oscillators do not depend on the filter: the two passes keep each sample's arithmetic and lower register pressure
 * (Melodee). Then the filter, the amplitude ramp (voice.c: the amp envelope, velocity, mismatch), the coupling capacitor */
static DSP_HOT void p5_samples(p5_voice_t *restrict s, const uint8_t *restrict p, int32_t *restrict out, uint32_t n,
                               const vmod_t *m, const p5_render_params_t *c)
{
    float inputs[CTL], cuts[CTL], x1 = s->dc_x1, y1 = s->dc_y1;
    uint32_t i, fixed_pw_b = p5_pw(c->pwm_b), fixed_pw_a = p5_pw(c->pwm_a);
    int curtis = !!p[P5_FILTER_REV];
    for (i = 0; i < n; i++) {
        float time = (float)i * (1.0f / CTL), fe = c->f0 + (c->f1 - c->f0) * time;
        float noise = (float)(p5_noise(&s->noise) >> 8) * (1.0f / 16777216.0f) - 0.5f;
        float lfo = c->wheel[i], wheel_pitch = c->wheel_pitch[i], unused = 0.0f, a, b, bn, x, fc;
        uint32_t db = p[P5_WHEEL_FREQ_B] ? p5_wheel_inc(c->ib, wheel_pitch) : c->ib, da, pw, nb, na;
        b = p5_wave(s->phase[1], db, p[P5_WHEEL_PW_B] ? p5_pw(c->pwm_b + lfo) : fixed_pw_b, p[P5_SAW_B], p[P5_PULSE_B], p[P5_TRI_B], &s->triangle);
        bn = b * 2.0f;
        da = p[P5_POLY_FREQ] ? p5_inc(c->ia, fe * c->pa_env + bn * c->pa_b) : c->ia;
        if (p[P5_WHEEL_FREQ_A])
            da = p5_wheel_inc(da, wheel_pitch);
        pw = !(p[P5_POLY_PW] || p[P5_WHEEL_PW_A]) ? fixed_pw_a :
             p5_pw(c->pwm_a + (p[P5_POLY_PW] ? fe * c->pw_env + b * c->pw_b : 0.0f) + (p[P5_WHEEL_PW_A] ? lfo : 0.0f));
        a = p5_wave(s->phase[0], da, pw, p[P5_SAW_A], p[P5_PULSE_A], 0, &unused) + s->sync_tail;
        s->sync_tail = 0.0f;
        nb = s->phase[1] + db;
        na = s->phase[0] + da;
        if (p[P5_SYNC] && nb < s->phase[1] && db) {   /* B wrapped: A restarts at the fraction, its jump band-limited */
            float frac = p5_sync_fraction(0u - s->phase[1], db), remain = 1.0f - frac, before, after, jump;
            uint32_t at = s->phase[0] + (uint32_t)((float)da * frac);
            before = p5_wave(at, da, pw, p[P5_SAW_A], p[P5_PULSE_A], 0, &unused);
            after = p5_wave(0, da, pw, p[P5_SAW_A], p[P5_PULSE_A], 0, &unused);
            jump = (after - before) * 0.5f;
            a += jump * remain * remain;
            s->sync_tail = -jump * frac * frac;
            na = (uint32_t)((float)da * remain);
        }
        s->phase[0] = na;
        s->phase[1] = nb;
        x = a * c->la + b * c->lb + noise * c->ln;
        fc = c->cut + fe * c->filter_velocity * c->env_amount;
        if (p[P5_POLY_FILTER])
            fc += fe * c->pf_env + bn * c->pf_b;
        if (p[P5_WHEEL_FILTER])
            fc += lfo * 112.0f;
        inputs[i] = p5_fast_softclip(x);
        cuts[i] = fc;
    }
    for (i = 0; i < n; i++) {
        float y = p5_filter_core(s, inputs[i], cuts[i], c->k, c->filter_gain, curtis), d;
        y *= (float)(m->amp0 + (((m->amp1 - m->amp0) * (int32_t)i) >> 5)) * (2.0f * VOICE_FS / 32768.0f);
        d = y - x1 + P5_DC_K * y1;                   /* the coupling capacitor */
        x1 = y;
        y1 = d;
        out[i] += (int32_t)(d + 12582912.0f) - 12582912;   /* (to the nearest) */
    }
    s->dc_x1 = x1;
    s->dc_y1 = y1;
}

/* ------------------------------------------------------------------ the part: its program's values, the wheel LFO */
/* value[] = the program's bytes (0..127, Melodee's interpretation) plus the part's offsets; the DSP coefficients from them.
 * Remade when the program or an offset changed (once a block at most) */
static __attribute__((noinline)) void p5_cache_update(const track_t *t, p5_part_t *s)
{
    const int16_t *tp = t->p;
    int16_t key[10];
    uint32_t k, base = p5_base(t);
    const uint8_t *row = PRO5_RAW[base], *q = s->value;
    p5_render_params_t *c = &s->base;
    int32_t cut, res;
    int curtis;
    key[0] = (int16_t)base;
    for (k = 0; k < 8u; k++)
        key[1 + k] = tp[P_E0 + k];
    key[9] = tp[P_ED_FLT];
    if (s->base_valid && !memcmp(s->key, key, sizeof key))
        return;
    memcpy(s->key, key, sizeof key);
    for (k = 0; k < P5_NV; k++)
        s->value[k] = (uint8_t)(row[k] > 127u ? 127u : row[k]);
#define P5_OFF(id, d) (s->value[id] = (uint8_t)clamp((int32_t)s->value[id] + (d), 0, 127))
    P5_OFF(P5_LEVEL_A, -tp[P_E0]);  P5_OFF(P5_LEVEL_B, tp[P_E0]);           /* MIX */
    P5_OFF(P5_PW_A, tp[P_E2]);      P5_OFF(P5_PW_B, tp[P_E2]);              /* PW */
    P5_OFF(P5_POLY_ENV, tp[P_E3]);  P5_OFF(P5_POLY_B, tp[P_E3]);            /* PMOD */
    P5_OFF(P5_CUTOFF, tp[P_E4]);    P5_OFF(P5_RESONANCE, tp[P_E5]);         /* CUT, RES */
    P5_OFF(P5_LFO_INITIAL, tp[P_E6]); P5_OFF(P5_VINTAGE, tp[P_E7]);         /* LFO, VINT */
    P5_OFF(P5_ENV_FILTER, tp[P_ED_FLT]);                                     /* ENV */
#undef P5_OFF
    s->base_valid = 1;
    /* the level trim (Switch Blade, 2026-11-30): Sequential's programs differ by ~15 dB, a coherent 5-voice unison most;
     * each preset's measured trim brings its loudest moment to the bank's (tools/pro5_presets.py TRIM) */
    s->trim = fm_exp2f((float)PRO5_TRIM[base] * (0.5f / 6.0206f));
    curtis = !!q[P5_FILTER_REV];
    /* keyed coarse tuning: semitone detents, adjacent raw values share one (24 / 25 the C1 anchor), the top at 96;
     * keyboard-off B spans nine octaves continuously. TUNB: semitones on B */
    s->coarse_a = (clamp(q[P5_FREQ_A], 0, 96) / 2 - 12) * 16;
    s->coarse_b = (clamp(q[P5_FREQ_B], 0, 96) / 2 - 12) * 16 + clamp(tp[P_E1], -24, 24) * 16;
    s->fixed_b = 12 * 16 + q[P5_FREQ_B] * 108 * 16 / 127 + clamp(tp[P_E1], -24, 24) * 16;
    s->fine_b = q[P5_FINE_B] * 100 / 128;
    cut = q[P5_CUTOFF];
    res = q[P5_RESONANCE];
    /* the cutoff in the coefficient table's steps (14.02 an octave, 30 Hz at 0), fitted to Rev-4 recordings: Curtis puts the
     * lowest C near 870 Hz * 2^((raw - 67) / 15.2); SSI ~0.7 octave higher below the knob's middle, meeting at the top */
    c->cut = (float)(1618 + cut * 236 + (curtis ? 0 : (127 - cut > 66 ? 66 : 127 - cut) * 38)) / 256.0f;
    c->k = (float)(res * (curtis ? 19200 : 18800) / 127) / 4096.0f;
    c->filter_gain = (float)(32767 - res * (curtis ? 100 : 45)) / 32768.0f;
    c->env_amount = (float)(q[P5_ENV_FILTER] * 165) / 256.0f;
    c->pa_env = (float)(q[P5_POLY_ENV] * 85) / 4096.0f;
    c->pa_b = (float)(q[P5_POLY_B] * 35) / 4096.0f;
    c->pf_env = (float)(q[P5_POLY_ENV] * 226) / 256.0f;
    c->pf_b = (float)(q[P5_POLY_B] * 226) / 256.0f;
    c->pw_env = (float)(q[P5_POLY_ENV] * 64) / 32768.0f;
    c->pw_b = (float)(q[P5_POLY_B] * 258) / 32768.0f;
    c->pwm_a = (float)(q[P5_PW_A] * 258) / 32768.0f;
    c->pwm_b = (float)(q[P5_PW_B] * 258) / 32768.0f;
    c->la = (float)(q[P5_LEVEL_A] * 258) / 32768.0f;
    c->lb = (float)(q[P5_LEVEL_B] * 258) / 32768.0f;
    c->ln = (float)(q[P5_NOISE] * 258) / 32768.0f;
    c->wheel = s->wheel;
    c->wheel_pitch = s->wheel_pitch;
}

/* the wheel's modulation, shared by the part's voices: the LFO (or noise) x the amount; the Rev-4's full triangle swings
 * +-235 cents */
static void p5_mod_samples(p5_part_t *s, const uint8_t *p, uint32_t inc, float amount, float mix)
{
    uint32_t phase = s->lfo, i;
    if (!s->mod_noise)
        s->mod_noise = 0x517953;
    for (i = 0; i < CTL; i++) {
        float noise = (float)(int32_t)(p5_noise(&s->mod_noise) >> 8) * (1.0f / 16777216.0f) - 0.5f;
        float w = (p5_lfo_wave(phase, p) * (1.0f - mix) + noise * mix) * amount;
        s->wheel[i] = w;
        s->wheel_pitch[i] = amount != 0.0f ? p5_pitch_ratio(w * (470.0f / 1200.0f)) : 1.0f;
        phase += inc;
    }
    s->lfo = phase;
}
/* once a block, before the voices (engine_t.block) */
static void pro5_block(track_t *t)
{
    p5_part_t *s = p5_part(t);
    const uint8_t *q;
    uint32_t inc, i, live = 0;
    p5_cache_update(t, s);
    q = s->value;
    inc = P5_LFO_INC[q[P5_LFO_RATE]] / P5_OVERSAMPLE;
    for (i = 0; i < NVOICE; i++)
        live |= t->v[i].active;
    if (!live) {                         /* keep the wheel's clock and noise exact, skip what no voice reads */
        if (!s->mod_noise)
            s->mod_noise = 0x517953;
        for (i = 0; i < CTL; i++)
            p5_noise(&s->mod_noise);
        s->lfo += inc * CTL;
        return;
    }
    p5_mod_samples(s, q, inc, P5_AMOUNT[clamp(q[P5_LFO_INITIAL] + t->mw + (q[P5_PRESS_LFO] ? t->at : 0), 0, 127)],
                   (float)q[P5_WHEEL_MIX] * (1.0f / 127.0f));
}

/* ------------------------------------------------------------------ the voice */
/* attack linear, decay / release exponential; the SSI filter envelope's decay linear (measured), full scale in 3.6 tau */
static float p5_env_tick(p5_env_t *e, int gate, uint32_t a, uint32_t d, uint32_t su, uint32_t r, int32_t variation, int ssm)
{
    float target = (float)su * (1.0f / 127.0f), scale = 1.0f + (float)variation * (1.0f / 32768.0f);
    if (!gate && e->stage != 0u)
        e->stage = 3;
    if (e->stage == 1u) {
        e->value += P5_ENV_ATK[a] * scale;
        if (e->value >= 1.0f) {
            e->value = 1.0f;
            e->stage = 2;
        }
    } else if (ssm && e->stage >= 2u) {
        float step = P5_ENV_SSM[e->stage == 2u ? d : r] * scale;
        if (e->stage == 3u)
            target = 0.0f;
        e->value += fm_clampf(target - e->value, -step, step);
    } else if (e->stage == 2u) {
        e->value += (target - e->value) * fm_minf(P5_ENV_EXP[d] * scale, 1.0f);
    } else if (e->stage == 3u) {
        e->value -= e->value * fm_minf(P5_ENV_EXP[r] * scale, 1.0f);
    }
    if (e->stage == 3u && e->value < P5_ENV_END) {
        e->value = 0.0f;
        e->stage = 0;
    }
    return e->value;
}

static void pro5_note_on(track_t *t, voice_t *v)
{
    p5_part_t *part = p5_part(t);
    p5_voice_t *s = p5_voice(t, v);
    const uint8_t *q;
    int32_t vintage;
    p5_cache_update(t, part);
    q = part->value;
    if (!v->env) {                       /* a fresh voice (voice.c leaves env 0 only then); a retriggered one goes on */
        uint32_t i, *w = (uint32_t *)s;
        for (i = 0; i < sizeof *s / 4u; i++)
            w[i] = 0;
        s->phase[0] = v->ph[0];
        s->phase[1] = v->ph[1];
        s->triangle = 1.0f;
        /* the filter already oscillating behind the closed VCA: a self-oscillating program with the mixer shut starts */
        if (q[P5_RESONANCE] >= 110u && !q[P5_LEVEL_A] && !q[P5_LEVEL_B] && !q[P5_NOISE]) {
            s->z[0] = 0.5f;
            s->z[2] = -0.5f;
        }
        s->noise = (int32_t)(0x5A1793u + v->age * 17u + (uint32_t)(v - t->v) * 101u);
        s->glide_pitch = part->last_pitch ? part->last_pitch : v->pitch16;
    }
    part->last_pitch = v->pitch16;
    s->filter.stage = s->amp.stage = 1;
    /* Vintage: 0 the stable Rev 4 .. 127 the loose Rev 1; a fixed mismatch for the note's life */
    vintage = q[P5_VINTAGE];
    s->drift = ((int32_t)(p5_noise(&s->noise) & 255u) - 128) * vintage / 1024;
    s->filter_drift = ((int32_t)(p5_noise(&s->noise) & 255u) - 128) * vintage / 32;
    s->amp_drift = ((int32_t)(p5_noise(&s->noise) & 255u) - 128) * vintage / 16;
    s->env_drift = ((int32_t)(p5_noise(&s->noise) & 255u) - 128) * vintage / 128;
    if (!v->env && q[P5_LOW_B])          /* Lo-Freq B free-runs: a key finds it anywhere in its cycle */
        s->phase[1] = p5_noise(&s->noise);
}

/* the envelopes, once a block (voice.c, before the render): the filter envelope kept for the render; the amp envelope with
 * velocity and the Vintage level mismatch is the voice's amplitude (Q15) */
static int32_t pro5_amp(const track_t *t, const voice_t *v)
{
    p5_part_t *part = p5_part(t);
    p5_voice_t *s = p5_voice(t, v);
    const uint8_t *q = part->value;
    const int16_t *tp = t->p;
    float a, g;
    s->f0 = s->f1;
    s->f1 = p5_env_tick(&s->filter, v->gate, (uint32_t)clamp(tp[P_FM1_ATK], 0, 127), (uint32_t)clamp(tp[P_FM1_DEC], 0, 127),
                        (uint32_t)clamp(tp[P_FM1_SUS], 0, 127), (uint32_t)clamp(tp[P_FM1_REL], 0, 127), s->env_drift,
                        !q[P5_FILTER_REV]);   /* (the FLT ENV page: the preset writes the program's, pro5_track_loaded) */
    a = p5_env_tick(&s->amp, v->gate, (uint32_t)clamp(tp[P_ATK], 0, 127), (uint32_t)clamp(tp[P_DEC], 0, 127),
                    (uint32_t)clamp(tp[P_SUS], 0, 127), (uint32_t)clamp(tp[P_REL], 0, 127), s->env_drift, 0);
    g = a * (q[P5_VEL_AMP] ? (float)v->mvel * (1.0f / 127.0f) : 1.0f) * (1.0f + (float)s->amp_drift * (1.0f / 32768.0f));
    g *= part->trim;                     /* the preset's level trim (PRO5_TRIM) */
    return (int32_t)fm_clampf(g * 32767.0f, 0.0f, 32767.0f);
}
static int pro5_done(const track_t *t, const voice_t *v)
{
    return !v->gate && p5_voice(t, v)->amp.stage == 0u;
}

static void pro5_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    p5_part_t *part = p5_part(t);
    p5_voice_t *s = p5_voice(t, v);
    const uint8_t *q = part->value;
    const p5_render_params_t *base = &part->base;
    p5_render_params_t c;
    int32_t glide = 0, pitch_a, pitch_b, cut;
    uint32_t ia, ib;
    void (*volatile run)(p5_voice_t *, const uint8_t *, int32_t *, uint32_t, const vmod_t *, const p5_render_params_t *) = p5_samples;
    if (n > CTL)
        n = CTL;
    if (q[P5_GLIDE]) {                   /* the Prophet's glide, from the part's last note (every mode) */
        int32_t d = v->pitch16 - s->glide_pitch, step = (int32_t)(ENV_LIN[q[P5_GLIDE]] >> 14);
        if (step < 1)
            step = 1;
        s->glide_pitch += clamp(d, -step, step);
        glide = s->glide_pitch - v->pitch_cur;
    } else {
        s->glide_pitch = v->pitch16;
    }
    pitch_a = m->pitch16 + glide + part->coarse_a;
    pitch_b = q[P5_KEY_B] ? m->pitch16 + glide + part->coarse_b : part->fixed_b;
    ia = cents_inc(pitch_a, s->drift, m->fine) / P5_OVERSAMPLE;
    ib = cents_inc(pitch_b, part->fine_b - s->drift, m->fine) / P5_OVERSAMPLE;
    if (q[P5_LOW_B])                     /* Lo-Freq: seven octaves down */
        ib >>= 7;
    /* the cutoff: the part's (ENV / LFO / the matrix; voice.c's ENV term taken back out: ENV is the native amount here),
     * the mismatch, key tracking from the lowest C (full: an octave an octave), pressure */
    cut = m->cutoff - ((m->envq15 * t->p[P_ED_FLT]) >> 7) + s->filter_drift;
    cut += (m->pitch16 - 36 * 16) * clamp(q[P5_KEY_FILTER], 0, 2) * P5_KEYTRACK_HALF_Q7 / 128;
    if (q[P5_PRESS_FILTER])
        cut += t->at * 96;
    c = *base;
    c.f0 = s->f0;
    c.f1 = s->f1;
    c.cut = base->cut + (float)cut / 256.0f;
    c.filter_velocity = q[P5_VEL_FILTER] ? (float)v->mvel * (1.0f / 127.0f) : 1.0f;
    c.pwm_a = base->pwm_a + (float)(m->shape - (64 << 8)) / 32768.0f;   /* SHAPE (LFO, matrix): the widths */
    c.pwm_b = base->pwm_b + (float)(m->shape - (64 << 8)) / 32768.0f;
    c.ia = ia;
    c.ib = ib;
    run(s, q, out, n, m, &c);            /* (from XIP to SRAM: through a pointer, beyond the call range) */
}

/* voices: the five, or the program's unison count while the part is in UNISON */
static uint8_t pro5_poly_of(const track_t *t)
{
    const uint8_t *row = PRO5_RAW[p5_base(t)];
    if (row[P5_UNISON] && t->p[P_VOICE] == V_UNISON)
        return (uint8_t)clamp(row[P5_UNISON_COUNT] ? row[P5_UNISON_COUNT] : 5, 1, (int32_t)P5_POLY);
    return (uint8_t)P5_POLY;
}

/* a preset just loaded (ui.c apply_preset_to, hostsim): its program, and the program's voice assignment as the part's
 * (Melodee's p5_track_accept): UNISON or POLY, LOW / LAST priority, unison detune, repeated keys reuse a voice */
static void pro5_track_loaded(track_t *t)
{
    const uint8_t *row;
    if (t->eng_req % NENGINES != ENGI_PRO5 || t->preset >= NPRESET)
        return;
    t->p[P5_BASE] = (int16_t)t->preset;
    row = PRO5_RAW[t->preset % NELEM(PRO5_RAW)];
    t->p[P_VOICE] = row[P5_UNISON] ? V_UNISON : V_POLY;
    t->p[P_PRIO] = row[P5_RAW_RETRIGGER] < 2u ? 1 : 0;
    t->p[P_DETUNE] = (int16_t)(clamp(row[P5_UNISON_DETUNE], 0, 7) * 127 / 7);
    t->p[P_ALLOC] = 1;
    /* the filter envelope on the FLT ENV page (P4): the program's, its release 16 with the RELEASE switch off (as the amp's
     * REL on the ENV page, tools/pro5_presets.py) */
    t->p[P_FM1_ATK] = (int16_t)(row[P5_ATTACK_FILTER] > 127u ? 127 : row[P5_ATTACK_FILTER]);
    t->p[P_FM1_DEC] = (int16_t)(row[P5_DECAY_FILTER] > 127u ? 127 : row[P5_DECAY_FILTER]);
    t->p[P_FM1_SUS] = (int16_t)(row[P5_SUSTAIN_FILTER] > 127u ? 127 : row[P5_SUSTAIN_FILTER]);
    t->p[P_FM1_REL] = (int16_t)(!row[P5_RELEASE_ON] ? 16 : row[P5_RELEASE_FILTER] > 127u ? 127 : row[P5_RELEASE_FILTER]);
}

static const engine_t ENG_PRO5 = {
    .name = "PRO-5", .page_title = {"OSC", "FILTER"},
    .edit = {                            /* offsets on the program (0 = as stored) */
        {"MIX", F_BIPCT, -64, 63, 0, 0, 0},   {"TUNB", F_SEMI, -24, 24, 0, 0, 0},
        {"PW", F_BIPCT, -64, 63, 0, 0, 0},    {"PMOD", F_BIPCT, -64, 63, 0, 0, 0},
        {"CUT", F_BIPCT, -64, 63, 0, 0, 0},   {"RES", F_BIPCT, -64, 63, 0, 0, 0},
        {"LFO", F_BIPCT, -64, 63, 0, 0, 0},   {"VINT", F_BIPCT, -64, 63, 0, 0, 0},
    },
    .presets = PRO5_PRESETS, .npresets = NELEM(PRO5_PRESETS),   /* presets/four/pro5.py (tools/pro5_presets.py) */
    .knob = {P_E4, P_E5, P_ED_FLT, P_E7},   /* (K3: the machine contract's ENV, here the filter envelope's amount) */
    .poly_of = pro5_poly_of,
    .ownenv = 1, .amp = pro5_amp, .done = pro5_done,
    .note_on = pro5_note_on, .render = pro5_render,
    .mem = P5_MEM,
    .block = pro5_block,
};
