/* SPDX-License-Identifier: GPL-3.0-only
 * PRO-5 (eng_pro5.c, the PRO-5 plan's P2): Melodee's Prophet-5 engine in Switch Blade. Its calibration points (Melodee's
 * tests/prophet_test.c: the LFO rate curve and the vibrato depth curve measured on a Rev-4 factory demo, the first
 * preset's 3.37 Hz +-7.9 cents), both filter characters stable and distinct, self-oscillation with no oscillator, every
 * preset sounding, bounded, without DC and freed after its release, the offsets (EDIT, ENV) moving the sound, the
 * program kept in the part's parameters, unison from the program. */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int bad;
static void check(const char *what, int ok)
{
    printf("pro5: %-100s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}
#define NB 1400u                                 /* blocks: ~1 s held, then the release */
#define NHOLD 1000u
static int32_t L[NB * CTL];
typedef struct { double rms, mean, bright; int32_t peak; uint64_t h; int freed, finite; } meas_t;

static void part_reset(void)
{
    host_tracks_init();
    memset(eng_mem, 0, sizeof eng_mem);           /* (the part's engine state: the LFO and noise free-run, as the Prophet's) */
    memset(eng_mem_owner, 0, sizeof eng_mem_owner);
    vage = 0;                                     /* (voice.c: a note's age seeds its noise, so its Vintage mismatch) */
    memset(trk[0].v, 0, sizeof trk[0].v);
    trk[0].rr = 0;
    lim_env = LIM_T;
    lc_l1 = lc_l2 = lc_r1 = lc_r2 = dc_l = dc_r = dce_l = dce_r = 0;
}
/* preset k on part 1 (as PRESETS loads it), the sends off, edits applied; C4 held ~1 s, then released */
static int rel_short;                             /* the freed check: ENV REL short (the Prophet's releases run to seconds) */
static int fenv_dec = -1;                         /* >= 0: the FLT ENV page's DEC set to it after the load */
static meas_t play(uint32_t k, uint32_t note, const int16_t *e, int ed_flt)
{
    meas_t r = {0, 0, 0, 0, 1469598103934665603ull, 0, 1};
    uint32_t b, i, n = 0;
    double s = 0, m = 0, d = 0;
    part_reset();
    host_preset(&trk[0], ENGI_PRO5, k);
    trk[0].p[P_LEVEL] = 100;
    trk[0].p[P_DIST] = trk[0].p[P_CHOR] = trk[0].p[P_DLY] = trk[0].p[P_REV] = 0;
    if (e)
        for (i = 0; i < 8u; i++)
            trk[0].p[P_E0 + i] = e[i];
    trk[0].p[P_ED_FLT] = (int16_t)ed_flt;
    if (rel_short)
        trk[0].p[P_REL] = 30;                     /* (-60 dB in ~60 ms) */
    if (fenv_dec >= 0)
        trk[0].p[P_FM1_DEC] = (int16_t)fenv_dec;
    trk_note_on(&trk[0], note, 100);
    for (b = 0; b < NB; b++) {
        int32_t o[2 * CTL];
        if (b == NHOLD)
            trk_note_off(&trk[0], note);
        mix_block(o, CTL);
        for (i = 0; i < CTL; i++) {
            int32_t x = o[2 * i];
            L[b * CTL + i] = x;
            r.h = (r.h ^ (uint32_t)x) * 1099511628211ull;
            if ((x < 0 ? -x : x) > r.peak)
                r.peak = x < 0 ? -x : x;
        }
    }
    for (i = 1; i < NHOLD * CTL; i++)
        if (i >= NHOLD * CTL / 4u) {
            double x = L[i], dx = L[i] - L[i - 1u];
            s += x * x, m += x, d += dx * dx, n++;
        }
    r.rms = sqrt(s / n);
    r.mean = m / n;
    r.bright = r.rms > 0 ? sqrt(d / n) / r.rms : 0;
    r.freed = 1;
    for (i = 0; i < NVOICE; i++)
        r.freed &= !trk[0].v[i].active;
    return r;
}

/* Melodee's p5_filter: the core at a raw resonance */
static float filt(p5_voice_t *s, float x, float cut, float res, int curtis)
{
    return p5_filter_core(s, x, cut, res * (curtis ? 19200.0f : 18800.0f) / (127.0f * 4096.0f),
                          1.0f - res * (curtis ? 100.0f : 45.0f) / 32768.0f, curtis);
}

int main(void)
{
    uint32_t k, i;
    {   /* the LFO rate: raw 74 / 80 / 89 / 94 / 97 measured at 2.40 / 3.37 / 5.48 / 7.10 / 8.39 Hz, the ends .022 / 500 Hz */
        static const struct { uint8_t raw; double hz; } rate[] = {{0, .022}, {74, 2.40}, {80, 3.37}, {89, 5.48}, {94, 7.10}, {97, 8.39}, {127, 500}};
        int ok = 1;
        for (k = 0; k < NELEM(rate); k++)
            ok &= fabs(1200 * log2((double)P5_LFO_INC[rate[k].raw] * FS / 4294967296.0 / rate[k].hz)) < 60;
        check("the LFO rate follows the measured Rev-4 curve and the documented range (within 60 cents)", ok);
    }
    {   /* the vibrato: a full triangle peaks at +-0.5 x amount; initial 18 / 30 / 42 / 55 peak at 7.5 / 20 / 36 / 50 cents */
        static const struct { uint8_t a; double cents; } rev4[] = {{18, 7.5}, {30, 20}, {42, 36}, {55, 50}};
        int ok = 1, exact = 1;
        for (k = 0; k < NELEM(rev4); k++) {
            float w = 0.5f * P5_AMOUNT[rev4[k].a];
            double c = 1200 * log2((double)p5_pitch_ratio(w * (470.0f / 1200.0f)));
            ok &= fabs(c / rev4[k].cents - 1) < .15;
        }
        for (i = 0; i <= 1000u; i++) {   /* the shared ratio within 1 ppm of 2^(cents / 1200) */
            float x = -8.0f + 14.0f * (float)i / 1000.0f;
            exact &= fabs(p5_pitch_ratio(x) / pow(2, x) - 1) < 1e-6;
        }
        check("the vibrato depth follows the measured Rev-4 amount curve (within 15 %)", ok);
        check("the pitch ratio (Poly-Mod, the wheel) within 1 ppm of 2^x over -8..6 octaves", exact);
    }
    {   /* both characters: stable over cutoff x resonance, different; self-oscillation from an impulse */
        int bounded = 1, distinct = 0, mode;
        int32_t seed = 42;
        for (k = 0; k <= 127u; k += 7)
            for (i = 0; i <= 127u; i += 7) {
                p5_voice_t a, b;
                uint32_t j, z;
                memset(&a, 0, sizeof a);
                memset(&b, 0, sizeof b);
                for (j = 0; j < 2048u; j++) {
                    float x = (float)((int32_t)(noise32(&seed) >> 16) - 32768) / 32768.0f;
                    float ya = filt(&a, x, (float)k, (float)i, 1), yb = filt(&b, x, (float)k, (float)i, 0);
                    bounded &= isfinite(ya) && isfinite(yb) && fabsf(ya) <= 1.0f && fabsf(yb) <= 1.0f;
                    distinct |= ya != yb;
                    for (z = 0; z < 4u; z++)
                        bounded &= fabsf(a.z[z]) <= 1.84f && fabsf(b.z[z]) <= 1.84f;
                }
            }
        check("both four-pole characters (SSI, Curtis) stay bounded over every cutoff and resonance", bounded);
        check("SSI and Curtis sound different", distinct);
        for (mode = 0; mode <= 1; mode++) {
            p5_voice_t s;
            double power = 0;
            memset(&s, 0, sizeof s);
            for (k = 0; k < FS * 2u; k++) {
                double y = 32768.0 * filt(&s, k == 0 ? 10000.0f / 32768.0f : 0.0f, 82.0f, 127.0f, mode);
                if (k > FS)
                    power += y * y;
            }
            printf("pro5: %s self-oscillation RMS %.1f\n", mode ? "Curtis" : "SSI", sqrt(power / FS));
            check(mode ? "Curtis: full resonance sustains with no oscillator" : "SSI: full resonance sustains with no oscillator",
                  power / FS > 10000);
        }
    }
    {   /* every preset: the program in the part, sounding, bounded, no DC, the voices free after the release */
        int stored = 1, sounds = 1, bounded = 1, nodc = 1, freed = 1;
        double lo = 1e9, hi = 0;
        for (k = 0; k < NPRESET; k++) {
            meas_t r = play(k, 60, 0, 0);
            stored &= trk[0].p[P5_BASE] == (int16_t)k;
            sounds &= r.rms > 200;
            bounded &= r.peak < 32767 * 2;
            nodc &= fabs(r.mean) < 0.05 * r.rms + 20;
            if (r.rms < lo) lo = r.rms;
            if (r.rms > hi) hi = r.rms;
            if (r.rms <= 200 || fabs(r.mean) >= 0.05 * r.rms + 20)
                printf("pro5:   preset %u %s: rms %.0f mean %.0f peak %d\n", (unsigned)k, PRO5_PRESETS[k].name,
                       r.rms, r.mean, (int)r.peak);
            rel_short = 1;
            r = play(k, 60, 0, 0);
            rel_short = 0;
            freed &= r.freed;
            if (!r.freed)
                printf("pro5:   preset %u %s: a voice still active 290 ms after a 60 ms release\n", (unsigned)k, PRO5_PRESETS[k].name);
        }
        printf("pro5: the 50 at C4: rms %.0f .. %.0f\n", lo, hi);
        check("a preset load keeps its program in the part (P5_BASE): projects, user presets and scenes carry it", stored);
        check("every preset sounds at C4", sounds);
        check("every preset stays bounded", bounded);
        check("no DC: the coupling capacitor (mean under 5 % of the RMS)", nodc);
        check("every preset's voices end with the amp envelope (ENV REL short: free 290 ms after the key)", freed);
    }
    {   /* the first preset, It's a Prophet 5: its wheel at 3.37 Hz, +-7.9 cents (Melodee's render of the demo's values) */
        p5_part_t *s;
        double cmax = -1e9, cmin = 1e9;
        uint32_t ups = 0, first = 0, last = 0, b;
        float prev = 0.0f;
        part_reset();
        host_preset(&trk[0], ENGI_PRO5, 0);
        trk[0].p[P_DIST] = trk[0].p[P_CHOR] = trk[0].p[P_DLY] = trk[0].p[P_REV] = 0;   /* (no tail into the later renders) */
        trk_note_on(&trk[0], 60, 100);
        s = p5_part(&trk[0]);
        for (b = 0; b < (uint32_t)(4 * FS / CTL); b++) {
            int32_t o[2 * CTL];
            mix_block(o, CTL);
            for (i = 0; i < CTL; i++) {
                double c = 1200 * log2((double)s->wheel_pitch[i]);
                float w = s->wheel[i];
                if (c > cmax) cmax = c;
                if (c < cmin) cmin = c;
                if (prev < 0.0f && w >= 0.0f) {
                    if (!ups) first = b * CTL + i;
                    last = b * CTL + i;
                    ups++;
                }
                prev = w;
            }
        }
        {
            double hz = ups > 1u ? (double)(ups - 1u) * FS / (double)(last - first) : 0;
            printf("pro5: It's a Prophet 5: wheel %.2f Hz, %+.1f / %+.1f cents\n", hz, cmin, cmax);
            check("It's a Prophet 5: the wheel LFO at 3.37 Hz (within 3 %)", fabs(hz / 3.37 - 1) < .03);
            check("It's a Prophet 5: vibrato +-7.9 cents (within 15 %), equal sharp and flat",
                  fabs(cmax / 7.9 - 1) < .15 && fabs(cmax + cmin) < .5);
        }
        trk_note_off(&trk[0], 60);               /* (the part's held keys: the next plays start from none) */
    }
    {   /* the offsets: 0 is the program; CUT, RES, MIX, TUNB, PW, VINT, ENV move it (preset 0 has both pulses...) */
        static const char *const NAME[8] = {"MIX", "TUNB", "PW", "PMOD", "CUT", "RES", "LFO", "VINT"};
        int16_t e[8] = {0};
        meas_t base = play(0, 60, e, 0), cut_up, cut_dn;
        int moved = 1;
        e[4] = 30; cut_up = play(0, 60, e, 0);
        e[4] = -30; cut_dn = play(0, 60, e, 0);
        e[4] = 0;
        check("CUT +30 brightens, -30 darkens (the program's own cutoff in between)", cut_up.bright > base.bright && cut_dn.bright < base.bright);
        for (k = 0; k < 8u; k++) {
            meas_t r;
            if (k == 2u || k == 3u)              /* (It's a Prophet 5: saws only, no Poly-Mod destination: PW, PMOD below) */
                continue;
            e[k] = k == 1u ? 7 : 40;
            r = play(0, 60, e, 0);
            e[k] = 0;
            if (r.h == base.h) {
                printf("pro5:   %s does not change the sound\n", NAME[k]);
                moved = 0;
            }
        }
        check("MIX TUNB CUT RES LFO VINT each change the sound of It's a Prophet 5", moved);
        {   /* Harpsi-Vibe (preset 6): both pulses, Poly-Mod to the filter */
            meas_t hv = play(6, 60, e, 0), pw, pm;
            e[2] = 40; pw = play(6, 60, e, 0); e[2] = 0;
            e[3] = 40; pm = play(6, 60, e, 0); e[3] = 0;
            check("PW and PMOD change the sound of Harpsi-Vibe (its pulses, its Poly-Mod)", pw.h != hv.h && pm.h != hv.h);
        }
        check("ENV (the filter envelope's amount) changes the sound", play(0, 60, e, 30).h != base.h);
        check("0 everywhere is the program: the same render twice", play(0, 60, e, 0).h == base.h);
        {   /* P4: the FLT ENV page (P_FM1_*) holds the program's filter envelope and moves the sound */
            int ok = 1;
            for (k = 0; k < NPRESET; k++) {
                const uint8_t *row = PRO5_RAW[k];
                part_reset();
                host_preset(&trk[0], ENGI_PRO5, k);
                ok &= trk[0].p[P_FM1_ATK] == (row[P5_ATTACK_FILTER] > 127u ? 127 : row[P5_ATTACK_FILTER]) &&
                      trk[0].p[P_FM1_DEC] == (row[P5_DECAY_FILTER] > 127u ? 127 : row[P5_DECAY_FILTER]) &&
                      trk[0].p[P_FM1_SUS] == (row[P5_SUSTAIN_FILTER] > 127u ? 127 : row[P5_SUSTAIN_FILTER]) &&
                      trk[0].p[P_FM1_REL] == (!row[P5_RELEASE_ON] ? 16 : row[P5_RELEASE_FILTER] > 127u ? 127 : row[P5_RELEASE_FILTER]);
            }
            check("FLT ENV: a preset load writes its program's filter envelope (RELEASE off: 16)", ok);
        }
        {
            meas_t a = play(0, 60, e, 0), b2;
            part_reset();
            host_preset(&trk[0], ENGI_PRO5, 0);
            fenv_dec = 20;
            b2 = play(0, 60, e, 0);
            fenv_dec = -1;
            check("FLT ENV: its DEC changes the sound (It's a Prophet 5's filter sweep)", a.h != b2.h);
        }
    }
    {   /* unison: a unison program plays UNISON with its count; the voices of a POLY one: the five */
        int found = 0, ok = 1;
        for (k = 0; k < NPRESET; k++) {
            part_reset();
            host_preset(&trk[0], ENGI_PRO5, k);
            if (PRO5_RAW[k][P5_UNISON]) {
                found = 1;
                ok &= trk[0].p[P_VOICE] == V_UNISON && pro5_poly_of(&trk[0]) >= 1u && pro5_poly_of(&trk[0]) <= P5_POLY;
            } else {
                ok &= trk[0].p[P_VOICE] == V_POLY && pro5_poly_of(&trk[0]) == P5_POLY;
            }
        }
        check("a unison program plays UNISON (at most 5 voices), the others POLY with the five", found && ok);
    }
    printf("pro5: %s\n", bad ? "FAILED" : "all ok");
    return bad ? 1 : 0;
}
