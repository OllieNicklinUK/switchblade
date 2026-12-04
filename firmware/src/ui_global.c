/* SPDX-License-Identifier: GPL-3.0-only */
/* ui_global.c: GLOBAL, the scenes and the global effects, in the rack's style (the scenes plan
 * d:\Switchblade\2026-11-20-scenes-and-performance.md rev 6, G.4; included by ui_big.c after ui_rack.c):
 *
 *    0  header (ui_draw.c draw_head), 24 px
 *   24  the scene grid, 120 px: a steel faceplate in the rack's ears, 4 x 4 recessed slots (scenes 1..16, the white keys
 *       F3 .. G5 in order), then the status line: the scene now, the one queued ("NEXT 08", blinking) or the knob turned
 *  144  the effect chips, 48 px: 2 x 8, one per white key in key order (the FX layer's key map), 4 letters each
 *  192  the knob panel, 48 px (ui_rack.c rk_panel): KNOB 1 the scene, 2 FILTER, 3 THROW, 4 AMOUNT (rev 7)
 *
 * A slot: its number; filled, four little squares in the four parts' machine colours (that scene's machines) and the
 * number lit; empty, dim. The scene now: a lit edge; queued: an amber edge, blinking; MORPH's target: a half-lit edge;
 * saved while playing and not yet in the flash: an amber dot. A chip: off dim; held lit in the selected machine's colour; latched outlined in it; the one
 * KNOB 4 sets (the last pressed): a dot. Each strip is drawn again only when what it shows changed (gl_sig). */
#define GL_Y0 H_HEAD                                    /* the grid strip: 24 .. 143 */
#define GL_GH 120
#define GL_CY (GL_Y0 + GL_GH)                           /* the chips: 144 .. 191 */
#define GL_CH 48
typedef char gl_fits[GL_CY + GL_CH == RK_KY ? 1 : -1];
#define GL_CX0 14                                       /* the slots: x 14 .. 225, rows 3 .. 104 of the strip */
#define GL_CW 50
#define GL_CG 4
#define GL_RH 23
#define GL_RG 3
#define GL_STEEL RGB(58, 62, 70)                        /* GLOBAL's faceplate: no machine's, the rack's steel */
#define GL_LIT RGB(236, 240, 244)
#define GL_DIM RGB(78, 82, 90)
#define GL_QUEUE RK_AMBER

static uint32_t gl_sig[3];                              /* the grid, the chips, the knobs */
static uint32_t gl_gate_t;                              /* when SHIFT + KNOB 4 last stepped GATE's pattern (ui_input.c) */
#define GL_GATE_MS 1500u                                /* .. the chips show it that long */
static int gl_gate_on(void) { return gl_gate_t && fm1_ms - gl_gate_t < GL_GATE_MS; }

/* "01".."16" */
static void gl_num(char *b, uint32_t n) { b[0] = (char)('0' + n / 10u); b[1] = (char)('0' + n % 10u); b[2] = 0; }

/* the chips' labels: the FX layer's effects (perform.c PF_*), 4 letters at most (D's glyphs) */
static const char *const GL_CHIP[PF_NFX] = {"R8", "R16", "R32", "REV", "LPF", "HPF", "TAPE", "FRZ", "OCT+", "OCT-", "FLNG",
                                            "PHSR", "RVTH", "ECHO", "GLCH", "BILD", "DOWN", "GATE", "PUMP", "RAND", "CRSH"};

/* the status line's right-hand text (rev 7): a knob just turned (KNOB 4 "AMT GATE 72", PRESETS "MORPH 40 09", FILTER,
 * THROW), else the queued scene ("NEXT 09", blinking); 0 none */
static uint32_t global_save_frac(void);                 /* (ui_input.c: GLO + SAVE over a full slot, how far) */
static int gl_status(char *s, uint16_t *col)
{
    uint32_t q = scene_queued();
    *col = RK_GLOW[rk_eng(TSEL)];
    if (ui.hot_t && ui.hot_col == 3u) {
        uint32_t e = perf_last();
        str_cpy(s, "AMT ", 24);
        if (e >= PF_NFX) {
            str_cpy(s + 4, "NONE", 20);
            return 1;
        }
        str_cpy(s + 4, GL_CHIP[e], 20);
        str_cpy(s + str_len(s), " ", 24 - str_len(s));
        if (e == PF_GLCH) {                             /* GLITCH (the plan 2026-12-03): from the centre, MID (48..52) */
            int32_t a = (int32_t)perf_amount(e);
            if (a >= 48 && a <= 52) {
                str_cpy(s + str_len(s), "MID", 24 - str_len(s));
                return 1;
            }
            str_cpy(s + str_len(s), a < 48 ? "SUBTLE " : "HARD ", 24 - str_len(s));
            fmt_int(s + str_len(s), a < 48 ? (50 - a) * 2 : (a - 50) * 2);
            return 1;
        }
        fmt_int(s + str_len(s), (int32_t)perf_amount(e));
        return 1;
    }
    if (ui.hot_t && ui.hot_col == 4u) {                 /* PRESETS: MORPH toward the highlight */
        str_cpy(s, "MORPH ", 24);
        fmt_int(s + 6, (int32_t)scene_morph() * 100 / 127);
        str_cpy(s + str_len(s), " ", 24 - str_len(s));
        gl_num(s + str_len(s), scene_hl() + 1u);
        return 1;
    }
    if (ui.hot_t && (ui.hot_col == 1u || ui.hot_col == 2u)) {
        str_cpy(s, ui.hot_col == 1u ? "FILTER " : "THROW ", 24);
        fmt_int(s + str_len(s), ui.hot_col == 1u ? perf_k[0] : perf_k[2]);
        return 1;
    }
    if (q < SCN_SLOTS) {
        str_cpy(s, "NEXT ", 24);
        gl_num(s + 5, q + 1u);
        *col = (fm1_ms / 250u) & 1u ? GL_QUEUE : GL_DIM;
        return 1;
    }
    return 0;
}

/* the grid strip (rev 7): the highlight (KNOB 1) a chrome frame round its slot, apart from the scene now's lit edge;
 * the queued slot blinks amber with the loop left as a bar along its foot (scene song: the scene now's whole run);
 * an empty highlighted slot says SAVE HERE; a filled one's loops (x2..x16) in its corner; GLO + SAVE over a full slot
 * fills it as it counts */
static void gl_grid(void)
{
    uint32_t s, cur = scene_cur(), q = scene_queued(), m = scene_mask(), hl = scene_hl(), sig, k, loop = 0, of = 0;
    uint32_t prog = scene_progress(), svf = global_save_frac(), loops[SCN_SLOTS];
    int song_on = scene_song(&loop, &of);
    uint8_t eng[SCN_SLOTS][NTRK];
    char st[24], b[16];
    uint16_t sc = 0;
    int on = gl_status(st, &sc);
    sig = 0x474Cu + m * 2654435761u + cur * 7919u + q * 104729u + ux.gen * 3u + (on ? str_hash(sc, st) : 0u) +
          hl * 131071u + svf * 977u + scene_glide() * 7u + (uint32_t)song_on * 31u + loop * 37u;
    for (s = 0; s < SCN_SLOTS; s++) {
        if (!scene_engines(s, eng[s]))
            memset(eng[s], 0xFF, NTRK);
        loops[s] = scene_loops(s);
        for (k = 0; k < NTRK; k++)
            sig = sig * 31u + eng[s][k];
        sig = sig * 17u + loops[s];
    }
    if (q < SCN_SLOTS)
        sig += ((fm1_ms / 250u) & 1u) * 524287u + (prog >> 3) * 8191u;   /* (the queued slot blinks; its bar moves) */
    if (song_on)
        sig += (prog >> 3) * 4099u;
    if (!ui.force && sig == gl_sig[0])
        return;
    gl_sig[0] = sig;
    cv_begin(240, GL_GH, RK_BLACK);
    rk_plate(0, GL_GH, GL_STEEL, 1);
    rk_ears(GL_GH, 8, GL_GH - 9);
    for (s = 0; s < SCN_SLOTS; s++) {
        int32_t x = GL_CX0 + (int32_t)(s % 4u) * (GL_CW + GL_CG), y = 3 + (int32_t)(s / 4u) * (GL_RH + GL_RG);
        int used = (m >> s) & 1u, now = s == cur, queued = s == q;
        uint16_t edge = now ? GL_LIT : queued && ((fm1_ms / 250u) & 1u) ? GL_QUEUE : 0;
        if (s == hl)                                     /* the highlight: a chrome frame, 2 px out */
            cv_rrect(x - 2, y - 2, GL_CW + 4, GL_RH + 4, 5, RGB(176, 184, 196), GL_STEEL);
        if (edge)
            cv_rrect(x - 1, y - 1, GL_CW + 2, GL_RH + 2, 4, edge, s == hl ? RGB(176, 184, 196) : GL_STEEL);
        rk_window(x, y, GL_CW, GL_RH, edge ? edge : s == hl ? RGB(176, 184, 196) : GL_STEEL);
        gl_num(b, s + 1u);
        rk_glow(x + 5, y + HALF_UP(GL_RH - AF_DS_CAP_H) - AF_DS_CAP_Y, &AF_DS, b, used ? GL_LIT : GL_DIM, RK_WIN, 0);
        if (used) {
            for (k = 0; k < NTRK; k++)                  /* the scene's four machines */
                cv_rrect(x + GL_CW - 29 + (int32_t)k * 6, y + GL_RH - 9, 5, 5, 1,
                         eng[s][k] < NENGINES ? RK_GLOW[eng[s][k]] : GL_DIM, RK_WIN);
            if (loops[s] > 1u) {                         /* its loops in scene song */
                b[0] = 'X';
                fmt_int(b + 1, (int32_t)loops[s]);
                rk_glow(x + GL_CW - 9 - text_w(&AF_DS, b), y + 2 - AF_DS_CAP_Y, &AF_DS, b, GL_DIM, RK_WIN, 0);
            }
        } else if (s == hl) {                            /* an empty highlighted slot */
            rk_glow(x + 21, y + 2 - AF_DS_CAP_Y, &AF_DS, "SAVE", GL_LIT, RK_WIN, 0);
            rk_glow(x + 21, y + 13 - AF_DS_CAP_Y, &AF_DS, "HERE", GL_LIT, RK_WIN, 0);
        }
        if ((m >> 16 >> s) & 1u)                         /* saved while playing: not in the flash yet */
            cv_rrect(x + GL_CW - 6, y + 3, 3, 3, 1, GL_QUEUE, RK_WIN);
        if ((queued || (song_on && now && q >= SCN_SLOTS)) && prog) {   /* the loop left (scene song: the run) */
            uint32_t f = queued ? prog : ((loop - 1u) * 256u + prog) / (of ? of : 1u);
            cv_rect(x + 2, y + GL_RH - 3, (int32_t)((GL_CW - 4) * (f > 255u ? 255u : f) / 255u), 2, GL_QUEUE);
        }
        if (s == hl && svf)                              /* GLO + SAVE over a full slot, counting */
            cv_rect(x + 2, y + GL_RH - 4, (int32_t)((GL_CW - 4) * svf / 255u), 3, GL_LIT);
    }
    {   /* the status line: the scene now (scene song: its loop), left; a knob turned or the queued one, right */
        int32_t y = 3 + 4 * (GL_RH + GL_RG) - 1;
        if (song_on) {
            str_cpy(b, "SONG ", sizeof b);
            gl_num(b + 5, cur + 1u);
            str_cpy(b + 7, " ", sizeof b - 7u);
            fmt_int(b + 8, (int32_t)loop);
            str_cpy(b + str_len(b), "/", sizeof b - str_len(b));
            fmt_int(b + str_len(b), (int32_t)of);
        } else {
            str_cpy(b, "SCENE ", sizeof b);
            if (cur < SCN_SLOTS)
                gl_num(b + 6, cur + 1u);
            else
                str_cpy(b + 6, "--", sizeof b - 6u);
        }
        if (scene_glide())
            str_cpy(b + str_len(b), " GLIDE", sizeof b - str_len(b));
        rk_glow(GL_CX0, y, &AF_DS, b, GL_LIT, GL_STEEL, 0);
        if (on)
            rk_glow(GL_CX0 + 4 * GL_CW + 3 * GL_CG - text_w(&AF_DS, st), y, &AF_DS, st, sc, GL_STEEL, 0);
    }
    cv_blit(0, GL_Y0);
}

/* the effect chips */
static void gl_chips(void)
{
    uint16_t glow = RK_GLOW[rk_eng(TSEL)];
    uint32_t p, held = perf_held, lat = perf_latched, last = perf_last(), sig = 0x4348u + held * 31u + lat * 7919u +
             last * 131u + rk_eng(TSEL) * 104729u + ux.gen * 3u;
    for (p = 0; p < PF_KEYS; p++)
        sig = sig * 33u + perf_map[p];
    if (gl_gate_on())
        sig = sig * 977u + scene_gate() + 1u;
    if (!ui.force && sig == gl_sig[1])
        return;
    gl_sig[1] = sig;
    cv_begin(240, GL_CH, RGB(26, 29, 33));
    ctl_brushed_c(0, 240, GL_CY, GL_CH, RGB(24, 27, 31), RGB(44, 48, 54));
    cv_rect(0, 0, 240, 1, RK_BLACK);
    cv_rect(0, 1, 240, 1, RGB(64, 68, 76));
    if (gl_gate_on()) {                                 /* GATE's pattern: its 16 steps, lit = open */
        uint32_t g = scene_gate();
        for (p = 0; p < 16u; p++) {
            int32_t x = 8 + (int32_t)(p % 8u) * 28, y = 5 + (int32_t)(p / 8u) * 21;
            cv_rrect(x + 4, y + 3, 18, 12, 2, (g >> p) & 1u ? glow : RGB(40, 44, 50), RGB(30, 33, 38));
        }
        cv_blit(0, GL_CY);
        return;
    }
    for (p = 0; p < PF_KEYS; p++) {
        uint32_t e = perf_map[p];
        int32_t x = 8 + (int32_t)(p % 8u) * 28, y = 5 + (int32_t)(p / 8u) * 21, w = 26, h = 18;
        int on = e < PF_NFX && ((held >> e) & 1u), la = e < PF_NFX && ((lat >> e) & 1u);
        const char *lb = e < PF_NFX ? GL_CHIP[e] : "";
        uint16_t fill = on ? glow : RK_WIN, ink = on ? RK_BLACK : la ? glow : e < PF_NFX ? RGB(150, 156, 164) : GL_DIM;
        if (la && !on)
            cv_rrect(x - 1, y - 1, w + 2, h + 2, 4, glow, RGB(30, 33, 38));   /* latched: outlined */
        cv_rrect(x, y, w, h, 3, fill, la && !on ? glow : RGB(30, 33, 38));
        if (lb[0])
            rk_glow_in(x, w, y + HALF_UP(h - AF_DS_CAP_H) - AF_DS_CAP_Y, &AF_DS, lb, ink, fill);
        if (e == last && e < PF_NFX)                    /* KNOB 4 sets this one */
            cv_rrect(x + w - 5, y + 2, 3, 3, 1, on ? RK_BLACK : glow, fill);
    }
    cv_blit(0, GL_CY);
}

/* the knob panel: MORPH (0..127), FILTER (-100..100, from the centre), THROW, AMOUNT (0..100; no effect: at 0, dim) */
static void gl_knobs(void)
{
    uint16_t glow = RK_GLOW[rk_eng(TSEL)];
    uint32_t e = perf_last(), k, sig;
    int32_t a[4], lo[4];
    a[0] = rk_angle((int32_t)scene_hl(), 0, SCN_SLOTS - 1);   /* (rev 7: KNOB 1 the scene highlight) */
    a[1] = rk_angle(perf_k[0], -100, 100);
    a[2] = rk_angle(perf_k[2], 0, 100);
    a[3] = rk_angle(e < PF_NFX ? (int32_t)perf_amount(e) : 0, 0, 100);
    lo[0] = lo[2] = lo[3] = 225;
    lo[1] = rk_angle(0, -100, 100);
    if (e == PF_GLCH)                                   /* (GLITCH's AMOUNT is bipolar: its arc from the centre) */
        lo[3] = rk_angle(50, 0, 100);
    sig = 0x4B47u + ux.gen * 7u + rk_eng(TSEL) * 131u + (ui.hot_t ? ui.hot_col + 1u : 0u) * 7919u;
    for (k = 0; k < 4u; k++)
        sig = sig * 2654435761u + (uint32_t)a[k];
    if (!ui.force && sig == gl_sig[2])
        return;
    gl_sig[2] = sig;
    rk_panel(a, lo, glow);
}

/* GLOBAL is up: no menu, dialog, layer, NAME or HOME over it */
static int global_view(void)
{
    return !ui.home && !ui.menu && !ui.confirm && !ui.layer && !name_on() && cur_page()->graph == GR_SCENE;
}
static void draw_global(void)
{
    gl_grid();
    gl_chips();
    gl_knobs();
}
