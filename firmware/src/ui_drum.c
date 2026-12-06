/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* BEAT-Z drum mode (D:\Switchblade\drum-mode.md, Phase D.2, first look for the device test; included by ui_input.c).
 * SEL (the button by FX: B_SCL) toggles it, back to the screen it left; OCT+ / OCT- go round MAP -> SOUND -> PATTERN
 * (OCT- on MAP leaves); HOME, a page button or a layer's tap (FX GLO EDIT SEQ SAVE) leaves it and acts as ever; PLAY,
 * REC as ever. SEL held is still the SCL layer (the key, the scale, the chord). The parts play on underneath.
 *   MAP      KNOB 1..4 the densities of KICK SNARE HAT PERC (0 at power-on: silent until turned up); PRESETS X,
 *            ALGORITHM Y (clockwise: up the map, the snare more syncopated); SELECT the drums' level.
 *   SOUND    ALGORITHM (or PRESETS) the drum; KNOB 1..4 its four (drum_dsp.c drum_knob: the user's sets).
 *   PATTERN  PRESETS the style (stopped: at once; playing: at the next bar); KNOB 1 CYCLE 1 2 4, 2 FILL, 3 SHUFFLE
 *            50..75 %, 4 CHAOS.
 *   keys     white 1..8 play KICK SUB SNARE CLAP HAT OPEN HAT PERC COWBELL (seq.c kb_drum, the ISR); black 1..4 LOCK the
 *            lanes at the position now, 5 SPAWN a random position, 6 RANDOM densities, 7 FILL NOW, 8..11 MUTE the lanes.
 * Not yet (D.3): saving (projects, scenes), pattern presets, MIDI channel 10; the LEDs. */

static const char *const DRL_NAME[DRL_N] = {"KICK", "SNARE", "HAT", "PERC"};
static const char *const DRD_NAME[DR_N] = {"KICK", "SUB", "SNARE", "CLAP", "HAT", "OPEN HAT", "PERC", "COWBELL"};
static const char *const DRD_KNOB[DR_N][4] = {
    {"TUNE", "PUNCH", "DECAY", "CLICK"}, {"TUNE", "SWEEP", "DECAY", "LEVEL"},
    {"TONE", "SNAP", "DECAY", "N.DEC"},  {"TONE", "SPREAD", "DECAY", "LEVEL"},
    {"TUNE", "COLOUR", "DECAY", "DRIVE"}, {"COLOUR", "CHOKE", "DECAY", "LEVEL"},
    {"TUNE", "FM", "DECAY", "RATIO"},     {"TUNE", "TONE", "DECAY", "LEVEL"}};
static const char *const DRP_NAME[3] = {"MAP", "SOUND", "PATTERN"};
#define DR_BG RGB(8, 6, 8)

/* SEL's tap: drum mode (1, the user's choice) or, as before BEAT-Z, the SCL pages (0; tests/ui_test.c's power-on, whose
 * older checks are of that; MENU's choice with D.3) */
static uint8_t sel_drums = 1;
static int drum_view(void) { return drm.on && !ui.menu && !ui.confirm && !ui.layer && !name_on(); }
static void drum_toggle(void)
{
    drm.on = (uint8_t)!drm.on;
    if (drm.on)
        drm.page = 0;
    ui_message(drm.on ? "DRUMS" : "DRUMS OFF");
    ui.force = 1;
}

/* a drum knob's value as shown: TUNE / TONE / COLOUR / RATIO in semitones from the kit's, CHOKE ON / OFF, a mirror's
 * LEVEL OFF / %, the others % of the knob */
static void drd_fmt(char *b, uint32_t d, uint32_t k)
{
    int32_t v = drum_knob[d][k];
    const char *l = DRD_KNOB[d][k];
    if (str_eq(l, "TUNE") || str_eq(l, "TONE") || str_eq(l, "COLOUR") || str_eq(l, "RATIO")) {
        int32_t st = (v - 64) * 12 / 64;
        b[0] = st > 0 ? '+' : st < 0 ? '-' : ' ';
        fmt_int(b + 1, st < 0 ? -st : st);
    } else if (str_eq(l, "CHOKE")) {
        str_cpy(b, v >= 64 ? "ON" : "OFF", 6);
    } else if (str_eq(l, "LEVEL") && !v) {
        str_cpy(b, "OFF", 6);
    } else {
        fmt_int(b, v * 100 / 127);
    }
}

/* ---------------------------------------------------------------- input --- */
static void drum_keys(uint32_t notes)
{
    uint32_t k, p, l;
    for (k = 0; k < 27u; k++) {
        if (!((notes >> k) & 1u) || !key_black(k))
            continue;                                   /* (white keys: the ISR plays them, seq.c kb_drum) */
        p = key_place(k);
        if (p < 4u) {                                   /* LOCK POS */
            drm.lock[p] = (uint8_t)!drm.lock[p];
            drm.lxy[p][0] = drm.x;
            drm.lxy[p][1] = drm.y;
            ui_say(drm.lock[p] ? "LOCK " : "UNLOCK ", DRL_NAME[p]);
        } else if (p == 4u) {                           /* SPAWN XY */
            drm.x = (uint8_t)(rng() & 15u);
            drm.y = (uint8_t)((rng() >> 8) & 15u);
            ui_message("SPAWN");
        } else if (p == 5u) {                           /* RANDOM DENSITY */
            static const uint8_t LO[4] = {30, 10, 20, 0}, SPAN[4] = {51, 61, 76, 71};
            for (l = 0; l < DRL_N; l++)
                drm.dens[l] = (uint8_t)(LO[l] + rng() % SPAN[l]);
            ui_message("RANDOM DENSITY");
        } else if (p == 6u) {                           /* FILL NOW */
            drm.fill_now = 1;
            ui_message("FILL");
        } else if (p - 7u < 4u) {                       /* MUTE */
            l = p - 7u;
            drm.mute[l] = (uint8_t)!drm.mute[l];
            ui_say(drm.mute[l] ? "MUTE " : "UNMUTE ", DRL_NAME[l]);
        }
        drm.dirty = 1;
        ui.force = 1;
    }
}
static void drum_knobs(void)
{
    int32_t s;
    uint32_t k;
    if ((s = panel_enc(EN_SELECT)) != 0) {              /* the drums' level */
        char b[8];
        drum_bus_q8 = (uint16_t)clamp((int32_t)drum_bus_q8 + accel(EN_SELECT, s, 64) * 8, 0, 512);
        fmt_int(b, (int32_t)drum_bus_q8 * 100 / 256);
        ui_say("DRUM LEVEL ", b);
    }
    if (drm.page == 0u) {                               /* MAP */
        if ((s = panel_enc(EN_PRESET)) != 0)
            drm.x = (uint8_t)clamp((int32_t)drm.x + (s > 0 ? 1 : -1), 0, 15);
        if ((s = panel_enc(EN_ALGO)) != 0)
            drm.y = (uint8_t)clamp((int32_t)drm.y - (s > 0 ? 1 : -1), 0, 15);
        for (k = 0; k < DRL_N; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0)
                drm.dens[k] = (uint8_t)clamp((int32_t)drm.dens[k] + accel(EN_K1 + k, s, 100), 0, 100);
    } else if (drm.page == 1u) {                        /* SOUND */
        if ((s = panel_enc(EN_ALGO)) != 0 || (s = panel_enc(EN_PRESET)) != 0)
            drm.row = (uint8_t)clamp((int32_t)drm.row + (s > 0 ? 1 : -1), 0, DR_N - 1);
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                uint8_t *v = &drum_knob[drm.row][k];
                *v = (uint8_t)clamp((int32_t)*v + accel(EN_K1 + k, s, 127), 0, 127);
            }
    } else {                                            /* PATTERN */
        if ((s = panel_enc(EN_PRESET)) != 0) {
            uint32_t cur = drm.pend_style < DR_STYLES ? drm.pend_style : drum_style;
            uint32_t st = (cur + DR_STYLES + (s > 0 ? 1u : DR_STYLES - 1u)) % DR_STYLES;
            if (song.playing)
                drm.pend_style = (uint8_t)st;           /* (the next bar) */
            else {
                drum_style = (uint8_t)st;
                drm.pend_style = DR_STYLES;
            }
        }
        panel_enc(EN_ALGO);                             /* (pattern presets: D.3) */
        if ((s = panel_enc(EN_K1)) != 0)
            drm.cycle = (uint8_t)(s > 0 ? (drm.cycle >= 4u ? 4u : drm.cycle * 2u) : (drm.cycle <= 1u ? 1u : drm.cycle / 2u));
        if ((s = panel_enc(EN_K2)) != 0)
            drm.fill = (uint8_t)(s > 0);
        if ((s = panel_enc(EN_K3)) != 0)
            drm.shuffle = (uint8_t)clamp((int32_t)drm.shuffle + (s > 0 ? 1 : -1), 50, 75);
        if ((s = panel_enc(EN_K4)) != 0)
            drm.chaos = (uint8_t)clamp((int32_t)drm.chaos + accel(EN_K4, s, 100), 0, 100);
    }
    drm.dirty = 1;                                      /* (cheap: the ISR redoes this bar at its next 1/16) */
}
/* ui_input: drum mode's buttons, knobs and keys. lytap: a layer's tap (SEL: leave; another's: leave, then as ever);
 * the OCT+ / OCT- presses are taken out of pressed. 1 = everything taken (nothing else this frame) */
static void drum_input(uint32_t *lytap, uint32_t home, uint32_t *pressed, uint32_t notes)
{
    uint32_t up = 1u << panel.btn[B_OCTUP], dn = 1u << panel.btn[B_OCTDN], pg = (1u << panel.btn[B_ENV]) |
                  (1u << panel.btn[B_LFO]) | (1u << panel.btn[B_ARP]);
    if (*lytap == LAYER_SCL && sel_drums) {             /* SEL: on / off */
        drum_toggle();
        *lytap = 0;
        return;
    }
    if (!drm.on)
        return;
    if ((*lytap && *lytap != LAYER_REC) || home == BT_TAP || (*pressed & pg)) {   /* another page: drum mode off */
        drm.on = 0;
        ui.force = 1;
        return;
    }
    if (!drum_view())
        return;
    if (*pressed & up) {
        drm.page = (uint8_t)((drm.page + 1u) % 3u);
        ui.force = 1;
    }
    if (*pressed & dn) {
        if (!drm.page)
            drum_toggle();
        else
            drm.page--;
        ui.force = 1;
    }
    *pressed &= ~(up | dn);
    if (!drm.on)
        return;
    drum_keys(notes);
    drum_knobs();
}

/* ---------------------------------------------------------------- the screen --- */
static uint32_t drd_sig[4];
static uint16_t drd_heat_col(uint32_t v)                /* the style's three-colour ramp at v (0..255) */
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    return v < 128u ? ux_mix(c[5], c[6], (int32_t)(v * 100u / 128u)) : ux_mix(c[6], c[7], (int32_t)((v - 128u) * 100u / 127u));
}
static void drd_map(void)                               /* 192 x 192 at (0, 24): two canvases of 96 rows */
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    uint32_t h, x, y, l;
    for (h = 0; h < 2u; h++) {
        cv_begin(240, 96, DR_BG);
        for (y = 0; y < 8u; y++)
            for (x = 0; x < 16u; x++)
                cv_rect((int32_t)x * 12, (int32_t)y * 12, 12, 12, drd_heat_col(drm_heat[(h * 8u + y) * 16u + x]));
        for (l = 0; l < DRL_N; l++)                     /* the locked lanes, their squares */
            if (drm.lock[l] && drm.lxy[l][1] / 8u == h)
                cv_frame(drm.lxy[l][0] * 12 + 2, (drm.lxy[l][1] % 8u) * 12 + 2, 8, 8, c[1u + l]);
        if (drm.y / 8u == h) {                          /* the puck */
            int32_t px = drm.x * 12, py = (drm.y % 8u) * 12;
            cv_frame(px, py, 12, 12, RGB(255, 255, 255));
            cv_disc((px + 6) * 8, (py + 6) * 8, 4 * 8, RGB(240, 242, 246));
        }
        {   /* the right column: the style, X / Y, the four densities as meters */
            char b[24];
            if (h == 0u) {
                cv_text(196, 2, &AF_S, DRS_NAME[drum_style % DR_STYLES], c[0]);
                str_cpy(b, "X", 4);
                fmt_int(b + 1, drm.x + 1);
                cv_text(196, 18, &AF_S, b, RGB(200, 200, 205));
                str_cpy(b, "Y", 4);
                fmt_int(b + 1, 16 - drm.y);
                cv_text(220, 18, &AF_S, b, RGB(200, 200, 205));
            }
            for (l = 0; l < DRL_N; l++) {               /* meters: 60 px tall, rows 36 .. 96 + 0 .. 60 of the second */
                int32_t x0 = 196 + (int32_t)l * 11, full = 120, n = drm.dens[l] * full / 100, top = 36;
                int32_t y0 = top - (int32_t)h * 96, fy = y0 + full - n;
                cv_rect(x0, y0, 8, full, drm.mute[l] ? RGB(40, 30, 34) : ux_mix(c[1u + l], DR_BG, 80));
                cv_rect(x0, fy, 8, n, drm.mute[l] ? RGB(90, 80, 84) : c[1u + l]);
            }
            if (h == 1u)
                for (l = 0; l < DRL_N; l++) {
                    fmt_int(b, drm.dens[l]);
                    cv_text(194 + (int32_t)l * 11, 62, &AF_DS, l == 0u ? "K" : l == 1u ? "S" : l == 2u ? "H" : "P", c[1u + l]);
                    (void)b;
                }
        }
        cv_blit(0, 24u + h * 96u);
    }
}
static void drd_strip(void)                             /* the bar now: 16 steps x 4 lanes, 24 px at y 216 */
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    uint32_t s, l;
    cv_begin(240, 24, DR_BG);
    for (s = 0; s < 16u; s++)
        for (l = 0; l < DRL_N; l++) {
            uint32_t r = drm.pat[l][s];
            uint16_t col = r == 3u ? c[1u + l] : r == 2u ? ux_mix(c[1u + l], DR_BG, 35) : r == 1u ? ux_mix(c[1u + l], DR_BG, 70) :
                           (s & 3u) ? RGB(26, 20, 24) : RGB(42, 32, 36);
            cv_rect((int32_t)s * 15 + 1, (int32_t)l * 6, 13, 5, drm.mute[l] && r ? RGB(70, 60, 64) : col);
        }
    if (song.playing)
        cv_frame(drm.step * 15, 0, 15, 24, RGB(255, 255, 255));
    {
        char b[16] = "BAR ";
        fmt_int(b + 4, drm.bar + 1);
        str_cpy(b + str_len(b), "/", 2);
        fmt_int(b + str_len(b), drm.cycle);
        (void)b;
    }
    cv_blit(0, 216);
}
static void drd_sound(void)                             /* 8 rows of 27 px at y 24: the drum on the knobs bright */
{
    uint32_t h, r, k;
    for (h = 0; h < 2u; h++) {
        cv_begin(240, 108, DR_BG);
        for (r = h * 4u; r < h * 4u + 4u; r++) {
            int32_t y = (int32_t)(r - h * 4u) * 27;
            uint16_t lc = DRS_COL[drum_style % DR_STYLES][1u + DR_LANE(r)], fg = r == drm.row ? RGB(250, 248, 250) : RGB(150, 140, 146);
            if (r == drm.row)
                cv_rect(0, y, 240, 26, ux_mix(lc, DR_BG, 78));
            cv_rect(0, y, 4, 26, lc);
            cv_text(8, y + 6, &AF_S, DRD_NAME[r], r == drm.row ? lc : fg);
            for (k = 0; k < 4u; k++) {
                char b[8];
                int32_t x = 84 + (int32_t)k * 39;
                drd_fmt(b, r, k);
                if (r == drm.row)
                    cv_text(x, y + 1, &AF_DS, DRD_KNOB[r][k], RGB(200, 196, 200));
                cv_text(x, y + (r == drm.row ? 13 : 6), &AF_S, b, fg);
            }
        }
        cv_blit(0, 24u + h * 108u);
    }
}
static void drd_pattern(void)                           /* the styles (2 x 4), then CYCLE FILL SHUFFLE CHAOS */
{
    uint32_t h, s, k;
    for (h = 0; h < 2u; h++) {
        cv_begin(240, 108, DR_BG);
        if (h == 0u)
            for (s = 0; s < DR_STYLES; s++) {
                int32_t x = (int32_t)(s & 1u) * 120 + 4, y = (int32_t)(s >> 1) * 26 + 2;
                uint16_t c = DRS_COL[s][0];
                int cur = s == drum_style, pend = s == drm.pend_style;
                if (cur)
                    cv_rect(x, y, 112, 23, c);
                else
                    cv_frame(x, y, 112, 23, pend ? c : ux_mix(c, DR_BG, 60));
                cv_text(x + 8, y + 4, &AF_S, DRS_NAME[s], cur ? RGB(8, 8, 8) : c);
                if (pend)
                    cv_text(x + 70, y + 4, &AF_S, "NEXT", c);
            }
        else {
            static const char *const L[4] = {"CYCLE", "FILL", "SHUFFLE", "CHAOS"};
            for (k = 0; k < 4u; k++) {
                char b[12];
                int32_t x = (int32_t)k * 60 + 6;
                if (k == 0u) {
                    fmt_int(b, drm.cycle);
                    str_cpy(b + str_len(b), drm.cycle > 1u ? " BARS" : " BAR", 6);
                } else if (k == 1u)
                    str_cpy(b, drm.fill ? "ON" : "OFF", 4);
                else {
                    fmt_int(b, k == 2u ? drm.shuffle : drm.chaos);
                    str_cpy(b + str_len(b), "%", 2);
                }
                cv_text(x, 40, &AF_DS, L[k], RGB(180, 174, 180));
                cv_text(x, 58, &AF_S, b, DRS_COL[drum_style % DR_STYLES][0]);
            }
        }
        cv_blit(0, 24u + h * 108u);
    }
}
static void draw_drum(void)
{
    uint32_t s0, s1, l, s;
    if (ui.force)
        memset(drd_sig, 0, sizeof drd_sig);
    if (drm.page == 0u) {
        drum_heat();
        s0 = drum_style * 7919u + drm.x * 131u + drm.y * 17u + drm_heat_sig;
        for (l = 0; l < DRL_N; l++)
            s0 = s0 * 33u + drm.dens[l] + drm.mute[l] * 1000u + drm.lock[l] * (drm.lxy[l][0] * 16u + drm.lxy[l][1] + 3000u);
        s0 |= 1u;
        if (s0 != drd_sig[0]) {
            drd_sig[0] = s0;
            drd_map();
        }
        s1 = drm.step * 7u + song.playing * 131u + drm.bar * 1031u + drum_style;
        for (l = 0; l < DRL_N; l++)
            for (s = 0; s < 16u; s++)
                s1 = s1 * 5u + drm.pat[l][s] + drm.mute[l];
        s1 |= 1u;
        if (s1 != drd_sig[1]) {
            drd_sig[1] = s1;
            drd_strip();
        }
    } else if (drm.page == 1u) {
        s0 = drm.row * 977u + drum_style;
        for (l = 0; l < DR_N; l++)
            s0 = s0 * 131u + drum_knob[l][0] + drum_knob[l][1] * 3u + drum_knob[l][2] * 7u + drum_knob[l][3] * 11u;
        s0 |= 1u;
        if (s0 != drd_sig[2]) {
            drd_sig[2] = s0;
            drd_sound();
            lcd_fill(0, 240u - 24u, 240, 24, DR_BG);
        }
    } else {
        s0 = (drum_style * 9u + drm.pend_style) * 131u + drm.cycle * 7u + drm.fill * 3u + drm.shuffle * 101u + drm.chaos * 1009u;
        s0 |= 1u;
        if (s0 != drd_sig[3]) {
            drd_sig[3] = s0;
            drd_pattern();
            lcd_fill(0, 240u - 24u, 240, 24, DR_BG);
        }
    }
    (void)DRP_NAME;
}
