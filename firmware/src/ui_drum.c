/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* BEAT-Z drum mode (D:\Switchblade\drum-mode.md, Phase D.2, first look for the device test; included by ui_input.c).
 * SEL (the button by FX: B_SCL) toggles it, back to the screen it left; OCT+ / OCT- go round MAP -> SOUND -> PATTERN
 * (OCT- on MAP leaves); HOME, a page button or a layer's tap (FX GLO EDIT SEQ SAVE) leaves it and acts as ever; PLAY,
 * REC as ever. SEL held is still the SCL layer (the key, the scale, the chord). The parts play on underneath.
 *   MAP      KNOB 1..4 the densities of KICK SNARE HAT PERC (0 at power-on: silent until turned up), drawn as knobs
 *            along the top, the map below (the prototype's layout, the user's: 2026-12-06); PRESETS X,
 *            ALGORITHM Y (clockwise: up the map, the snare more syncopated); SELECT the drums' level.
 *   SOUND    ALGORITHM (or PRESETS) the drum; KNOB 1..4 its four (drum_dsp.c drum_knob: the user's sets). On the PERC
 *            row PRESETS is the lane's sound: PERC (FM), RIM, TOM LO / MID / HI (the 909's, 2026-12-06), the knobs its.
 *   PATTERN  PRESETS the style (stopped: at once; playing: at the next bar); KNOB 1 CYCLE 1 2 4, 2 FILL, 3 SHUFFLE
 *            50..75 %, 4 CHAOS.
 *   keys     white 1..8 play KICK SUB SNARE CLAP HAT OPEN HAT PERC COWBELL, 9..12 TOM LO MID HI RIM (seq.c kb_drum,
 *            the ISR); black 1..4 LOCK the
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
/* the PERC row (2026-12-06): its sound (drum.c pvoice: PRESETS on the row) and that sound's four */
static const char *const DRV_NAME[5] = {"PERC", "RIM", "TOM LO", "TOM MID", "TOM HI"};
static const char *const DRV_KNOB[2][4] = {{"TUNE", "DECAY", "NOISE", "LEVEL"}, {"TUNE", "DECAY", "STICK", "SWEEP"}};
static uint32_t drd_krow(uint32_t r) { return r == DR_PERC ? dr_krow(drm_main(3)) : r; }
static const char *drd_name(uint32_t r) { return r == DR_PERC ? DRV_NAME[drm.pvoice % 5u] : DRD_NAME[r]; }
static const char *drd_label(uint32_t r, uint32_t k)
{
    if (r == DR_PERC && drm.pvoice)
        return DRV_KNOB[drm.pvoice >= 2u][k];
    return DRD_KNOB[r][k];
}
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
    int32_t v = drum_knob[drd_krow(d)][k];
    const char *l = drd_label(d, k);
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
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                drm.dens[k] = (uint8_t)clamp((int32_t)drm.dens[k] + accel(EN_K1 + k, s, 100), 0, 100);
                ui.hot_col = (uint8_t)k;                /* (its knob marked a moment: drd_knobs) */
                ui.hot_t = 40;
            }
    } else if (drm.page == 1u) {                        /* SOUND */
        if ((s = panel_enc(EN_ALGO)) != 0)
            drm.row = (uint8_t)clamp((int32_t)drm.row + (s > 0 ? 1 : -1), 0, DR_N - 1);
        if ((s = panel_enc(EN_PRESET)) != 0) {          /* the PERC row: its sound; elsewhere the row, as ALGORITHM */
            if (drm.row == DR_PERC) {
                drm.pvoice = (uint8_t)clamp((int32_t)drm.pvoice + (s > 0 ? 1 : -1), 0, 4);
                ui_say("PERC IS ", DRV_NAME[drm.pvoice]);
            } else
                drm.row = (uint8_t)clamp((int32_t)drm.row + (s > 0 ? 1 : -1), 0, DR_N - 1);
        }
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                uint8_t *v = &drum_knob[drd_krow(drm.row)][k];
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
static uint32_t drd_sig[5];
static uint16_t drd_heat_col(uint32_t v)                /* the style's three-colour ramp at v (0..255) */
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    return v < 128u ? ux_mix(c[5], c[6], (int32_t)(v * 100u / 128u)) : ux_mix(c[6], c[7], (int32_t)((v - 128u) * 100u / 127u));
}
/* MAP (the prototype's layout): the four densities as knobs along the top (56 px at y 24), the map below it (160 x 160,
 * 10 px cells, at (0, 80)), and on its right the style, X / Y, the bar and its 16 steps (80 x 160 at (160, 80)) */
static void drd_knobs(void)
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    uint32_t k;
    cv_begin(240, 56, RGB(22, 20, 24));
    cv_rect(0, 55, 240, 1, RGB(60, 56, 62));
    for (k = 0; k < DRL_N; k++) {
        int32_t cx = 30 + 60 * (int32_t)k, cy = 34, x8 = cx * 8, y8 = cy * 8, a = rk_angle(drm.dens[k], 0, 100);
        uint16_t lc = drm.mute[k] ? RGB(90, 84, 88) : c[1u + k];
        char b[16];
        str_cpy(b, DRL_NAME[k], sizeof b);
        str_cpy(b + str_len(b), " ", 2);
        fmt_int(b + str_len(b), drm.dens[k]);
        cv_text_in(cx - 30, 2, 60, &AF_DS, b, lc, RGB(22, 20, 24));
        cv_disc(x8, y8, 148, RGB(12, 10, 13));          /* the well, the track, the density */
        cv_arc(x8, y8, 142, 122, 225, 495, RGB(44, 40, 46));
        if (drm.dens[k])
            cv_arc(x8, y8, 142, 122, 225, a, lc);
        if (ui.hot_t && ui.hot_col == k)                /* the knob just turned */
            cv_arc(x8, y8, 158, 150, a - 30, a + 30, ux_mix(lc, RGB(255, 255, 255), 30));
        rk_knob(cx, cy, 28, a);
    }
    cv_blit(0, 24);
}
/* the map's heat at a pixel (160 x 160, 10 a cell): between the cells' centres, bilinear (the prototype's smoothing),
 * but blocks for ACID and TRAP (its dots and hex styles drew them so) */
static uint32_t drd_heat_at(int32_t px, int32_t py)
{
    int32_t fx = px * 16 - 75, fy = py * 16 - 75, x0, y0, u, v, x1, y1, a, b, c, d;   /* (1/16 of a cell, from centre 0) */
    if (drum_style == 1u || drum_style == 6u)
        return drm_heat[(uint32_t)(py / 10) * 16u + (uint32_t)(px / 10)];
    fx = clamp(fx, 0, 15 * 160);
    fy = clamp(fy, 0, 15 * 160);
    x0 = fx / 160;
    y0 = fy / 160;
    u = fx % 160;
    v = fy % 160;
    x1 = x0 < 15 ? x0 + 1 : 15;
    y1 = y0 < 15 ? y0 + 1 : 15;
    a = drm_heat[y0 * 16 + x0];
    b = drm_heat[y0 * 16 + x1];
    c = drm_heat[y1 * 16 + x0];
    d = drm_heat[y1 * 16 + x1];
    a = a * (160 - u) + b * u;
    c = c * (160 - u) + d * u;
    return (uint32_t)((a * (160 - v) + c * v) / (160 * 160));
}
static void drd_map(void)                               /* 160 x 160 at (0, 80): two canvases of 80 rows */
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    uint32_t h, x, y, l;
    for (h = 0; h < 2u; h++) {
        cv_begin(160, 80, DR_BG);
        for (y = 0; y < 80u; y++)
            for (x = 0; x < 160u; x++)
                cv_rect((int32_t)x, (int32_t)y, 1, 1, drd_heat_col(drd_heat_at((int32_t)x, (int32_t)(h * 80u + y))));
        for (l = 0; l < DRL_N; l++)                     /* the locked lanes, their squares */
            if (drm.lock[l] && drm.lxy[l][1] / 8u == h)
                cv_frame(drm.lxy[l][0] * 10 + 1, (drm.lxy[l][1] % 8u) * 10 + 1, 8, 8, c[1u + l]);
        if (drm.y / 8u == h) {                          /* the puck */
            int32_t px = drm.x * 10, py = (drm.y % 8u) * 10;
            cv_disc((px + 5) * 8, (py + 5) * 8, 44, c[4u]);   /* (a ring in the style's fourth lane colour) */
            cv_disc((px + 5) * 8, (py + 5) * 8, 30, RGB(240, 242, 246));
        }
        cv_blit(0, 80u + h * 80u);
    }
}
static void drd_side(void)                              /* 80 x 160 at (160, 80): the style, X / Y, the bar, its steps */
{
    const uint16_t *c = DRS_COL[drum_style % DR_STYLES];
    uint32_t s, l;
    char b[16];
    cv_begin(80, 160, DR_BG);
    cv_rect(0, 0, 1, 160, RGB(50, 44, 50));
    cv_text(6, 4, &AF_S, DRS_NAME[drum_style % DR_STYLES], c[0]);
    if (drm.pend_style < DR_STYLES) {                   /* (the next bar's) */
        cv_text(6, 20, &AF_DS, "NEXT", RGB(160, 150, 156));
        cv_text(29, 20, &AF_DS, DRS_NAME[drm.pend_style], DRS_COL[drm.pend_style][0]);   /* (29: a name of 49 px still fits) */
    }
    str_cpy(b, "X ", 4);
    fmt_int(b + 2, drm.x + 1);
    cv_text(6, 40, &AF_S, b, RGB(210, 206, 210));
    str_cpy(b, "Y ", 4);
    fmt_int(b + 2, 16 - drm.y);
    cv_text(44, 40, &AF_S, b, RGB(210, 206, 210));
    str_cpy(b, "BAR ", 6);
    fmt_int(b + 4, drm.bar + 1);
    str_cpy(b + str_len(b), "/", 2);
    fmt_int(b + str_len(b), drm.cycle);
    cv_text(6, 62, &AF_S, b, RGB(170, 162, 168));
    for (s = 0; s < 16u; s++)                           /* the bar: 16 steps x 4 lanes, 5 x 7 px, from y 86 */
        for (l = 0; l < DRL_N; l++) {
            uint32_t r = drm.pat[l][s];
            uint16_t col = r == 3u ? c[1u + l] : r == 2u ? ux_mix(c[1u + l], DR_BG, 35) : r == 1u ? ux_mix(c[1u + l], DR_BG, 70) :
                           (s & 3u) ? RGB(26, 20, 24) : RGB(44, 34, 38);
            cv_rect((int32_t)s * 5, 86 + (int32_t)l * 8, 4, 7, drm.mute[l] && r ? RGB(70, 60, 64) : col);
        }
    if (song.playing)
        cv_frame((int32_t)drm.step * 5 - 1, 84, 6, 35, RGB(255, 255, 255));
    for (l = 0; l < DRL_N; l++)                         /* the locks and mutes, a word each */
        if (drm.lock[l] || drm.mute[l]) {
            cv_text(6 + (int32_t)(l & 1u) * 38, 124 + (int32_t)(l >> 1) * 16, &AF_DS, drm.mute[l] ? "MUTE" : "LOCK", c[1u + l]);
        }
    cv_blit(160, 80);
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
            cv_text(8, y + 6, &AF_S, drd_name(r), r == drm.row ? lc : fg);
            for (k = 0; k < 4u; k++) {
                char b[8];
                int32_t x = 84 + (int32_t)k * 39;
                drd_fmt(b, r, k);
                if (r == drm.row)
                    cv_text(x, y + 1, &AF_DS, drd_label(r, k), RGB(200, 196, 200));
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
                    cv_text(x + 89, y + 4, &AF_DS, "NEXT", c);   /* (at the box's right: clear of a 68 px name) */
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
        s0 = drum_style * 7919u + (ui.hot_t ? ui.hot_col + 1u : 0u) * 104729u;
        for (l = 0; l < DRL_N; l++)
            s0 = s0 * 131u + drm.dens[l] + drm.mute[l] * 1000u;
        s0 |= 1u;
        if (s0 != drd_sig[0]) {
            drd_sig[0] = s0;
            drd_knobs();
        }
        s0 = drum_style * 7919u + drm.x * 131u + drm.y * 17u + drm_heat_sig;
        for (l = 0; l < DRL_N; l++)
            s0 = s0 * 33u + drm.lock[l] * (drm.lxy[l][0] * 16u + drm.lxy[l][1] + 3000u);
        s0 |= 1u;
        if (s0 != drd_sig[3]) {
            drd_sig[3] = s0;
            drd_map();
        }
        s1 = drm.step * 7u + song.playing * 131u + drm.bar * 1031u + drum_style + drm.x * 9973u + drm.y * 337u + drm.cycle +
             drm.pend_style * 65537u;
        for (l = 0; l < DRL_N; l++) {
            s1 = s1 * 3u + drm.mute[l] + drm.lock[l] * 2u;
            for (s = 0; s < 16u; s++)
                s1 = s1 * 5u + drm.pat[l][s];
        }
        s1 |= 1u;
        if (s1 != drd_sig[1]) {
            drd_sig[1] = s1;
            drd_side();
        }
    } else if (drm.page == 1u) {
        s0 = drm.row * 977u + drum_style + drm.pvoice * 7919u;
        for (l = 0; l < DRK_N; l++)
            s0 = s0 * 131u + drum_knob[l][0] + drum_knob[l][1] * 3u + drum_knob[l][2] * 7u + drum_knob[l][3] * 11u;
        s0 |= 1u;
        if (s0 != drd_sig[2]) {
            drd_sig[2] = s0;
            drd_sound();
        }
    } else {
        s0 = (drum_style * 9u + drm.pend_style) * 131u + drm.cycle * 7u + drm.fill * 3u + drm.shuffle * 101u + drm.chaos * 1009u;
        s0 |= 1u;
        if (s0 != drd_sig[4]) {
            drd_sig[4] = s0;
            drd_pattern();
        }
    }
    (void)DRP_NAME;
}
