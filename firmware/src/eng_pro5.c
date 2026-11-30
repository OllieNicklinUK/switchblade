/* SPDX-License-Identifier: GPL-3.0-only
 * PRO-5: the Prophet-5 machine (the plan d:/Switchblade/2026-11-29-pro5-engine.md), engine 6 (GW-Z's number before it).
 *
 * P1 (2026-11-29), Switch Blade's own: the machine's contract and a PLACEHOLDER voice, so the part plays while the port is
 * under way. The voice is a band-limited saw into a 24 dB low-pass (two TPT SVF stages), nothing of the Prophet: P2 replaces
 * it with Melodee's PROPHET (Melodee's firmware/src/eng_prophet_test.c, by Kerem Kilic / Ellic Studio, GPL-3.0-only; the
 * copy used is D:\Switchblade\melodee-main), whose file header then credits him.
 *
 * What stays from P1 on:
 *   - the base program: P5_BASE (the part's P_RSV_LN + 2, GW-Z's model slot before) holds the factory program 0..49 a
 *     preset load picked (pro5_track_loaded). User presets, projects and scenes keep the parameters, not the preset number,
 *     so the program travels with them;
 *   - the eight EDIT slots are offsets on the program's own values (0 = the program as Sequential stored it): MIX TUNB PW
 *     PMOD on EDIT 1, CUT RES LFO VINT on EDIT 2 (E4 CUT, E5 RES, E7 the machine knob, as every machine; LFO the wheel
 *     LFO's initial depth); the filter envelope's amount is the common ENV (P_ED_FLT, HOME's K3, as every machine);
 *   - 50 presets (presets/four/pro5.py, Sequential's Prophet-5/10 v1.03 factory programs; their data comes with P3). */

#define P5_BASE (P_RSV_LN + 2)           /* the factory program of the part (0..49), set by a preset load */
#define P5_POLY 5u                       /* the Prophet's five (the plan D4: device PERF decides 5 / 4 / 3) */

/* a preset just loaded (ui.c apply_preset_to, hostsim): its program */
static void pro5_track_loaded(track_t *t)
{
    if (t->eng_req % NENGINES != ENGI_PRO5 || t->preset >= NPRESET)
        return;
    t->p[P5_BASE] = (int16_t)t->preset;
}

static void pro5_note_on(track_t *t, voice_t *v)
{
    (void)t;
    v->s[0] = v->s[1] = v->s[2] = v->s[3] = 0;   /* the two SVF stages (kept on a retrigger: .keep) */
}

/* the P1 placeholder: a saw, CUT / RES as offsets around a mid setting, the part's ENV / LFO / matrix on the cutoff */
static void pro5_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    int32_t a1 = v->s[0], a2 = v->s[1], b1 = v->s[2], b2 = v->s[3];
    int32_t cut = ((80 + clamp(p[P_E4], -64, 63)) << 8) + m->cutoff;
    int32_t kres = 8192 - clamp(24 + clamp(p[P_E5], -64, 63), 0, 127) * 7600 / 127;
    uint32_t i, ph = v->ph[0], inc = m->inc;
    tsvf_t ca, cb;
    tsvf_coef_k(&ca, clamp(cut, 0, 127 << 8), kres);
    tsvf_coef_k(&cb, clamp(cut, 0, 127 << 8), 5793);
    for (i = 0; i < n; i++) {
        int32_t y = osc_saw(ph, inc) >> 1;
        ph += inc;
        y = tsvf_lp(&ca, y, &a1, &a2);
        y = tsvf_lp(&cb, y, &b1, &b2);
        out[i] += voice_amp(soft_knee(y, 28000), m, i);
    }
    v->ph[0] = ph;
    v->s[0] = a1, v->s[1] = a2, v->s[2] = b1, v->s[3] = b2;
}

static uint8_t pro5_poly_of(const track_t *t) { (void)t; return (uint8_t)P5_POLY; }

static const engine_t ENG_PRO5 = {
    .name = "PRO-5", .page_title = {"OSC", "FILTER"},
    .edit = {                            /* offsets on the program (0 = as stored) */
        {"MIX", F_BIPCT, -64, 63, 0, 0, 0},   {"TUNB", F_SEMI, -24, 24, 0, 0, 0},
        {"PW", F_BIPCT, -64, 63, 0, 0, 0},    {"PMOD", F_BIPCT, -64, 63, 0, 0, 0},
        {"CUT", F_BIPCT, -64, 63, 0, 0, 0},   {"RES", F_BIPCT, -64, 63, 0, 0, 0},
        {"LFO", F_BIPCT, -64, 63, 0, 0, 0},   {"VINT", F_BIPCT, -64, 63, 0, 0, 0},
    },
    .presets = PRO5_PRESETS, .npresets = NELEM(PRO5_PRESETS),   /* presets/four/pro5.py */
    .knob = {P_E4, P_E5, P_ED_FLT, P_E7},   /* (K3: the machine contract's ENV, P2: the offset on the filter envelope's amount) */
    .poly_of = pro5_poly_of,
    .keep = 0x0Fu,                       /* the SVF stages (s0..s3) on a retrigger */
    .note_on = pro5_note_on, .render = pro5_render,
};
