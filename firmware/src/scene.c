/* SPDX-License-Identifier: GPL-3.0-only */
/* SCENES (Switch Blade V2, the scenes plan d:/Switchblade/2026-11-20-scenes-and-performance.md rev 6, G.2): GLOBAL's 16
 * slots, each a whole section of a track: the four parts' sounds (engine, preset, every parameter: the machines'
 * extras are parameters too), their patterns (steps, LEN DIV SWING GATE QUANTIZE), the automation and locks, the
 * mutes and the transposes (P_MUTE, P_TRANS: parameters), and the TRANCE GATE pattern. Not the project's globals
 * (tempo, the FX buses, MIDI).
 *
 * A scene's record is a FOR4 project image (project.c proj_pack: P_COUNT and the step layout carried, refused when
 * they differ, the same checks as a project), captured as a project save captures (project_capture). FOR4's song-chain
 * bytes, which nothing reads since SONG left (2026-11-20), hold the scene's own: row 15 slot 0..1 the TRANCE GATE
 * pattern (16 bits, LE; the plan's G.5), rows 0..14 zero; count 0, so the bytes are a valid chain.
 *
 * One bank for the device (rev 6: every storage object is an A/B pair, the free store fits 16, not four projects'
 * 64): storage.c OBJ_SCENE0.. . The bank is mirrored in RAM (scn_img, .pool, read at power-on): a recall never waits
 * on the flash. A save writes the mirror at once and the flash when the transport is stopped (an erase silences the
 * audio ~40 ms): saved while playing, the slot is unsaved (scn.dirty) until STOP (scene_poll).
 *
 * Recall: stopped, at once. Playing, queued to the end of the loop (seq.c scn_tick: the longest track's, in time):
 * every track then starts its new pattern on step 1 together, in time with the clock. Another key meanwhile changes
 * the queued one; the current slot's key cancels it. A recall keeps the state just before it (scn_prev) for PREV,
 * which swaps the two (PREV again: back). NEXT: the next filled slot after the current one, queued as a key is.
 * Main loop only (scene_poll from ui_input), never the audio ISR.
 *
 * Rev 7 (d:/Switchblade/2026-11-22-global-controls.md): KNOB 1 moves a highlight (scn.hl) over the slots and recalls it
 * (playing: queued; stopped: once the knob has been still 300 ms; GLO + KNOB 1: at once); GLO + SAVE saves into the
 * highlight (a full slot: SAVE held 1 s); the ALGORITHM encoder sets the highlighted slot's loops (1..16), written into
 * its record at once; GLO + PLAY plays the filled slots in order, each its loops (scene song); MORPH (PRESETS, CC 86)
 * goes toward the highlight; GLIDE: a queued scene is reached by MORPH over the rest of the loop; RANDOM queues a random
 * other filled slot. Row 14 of the chain bytes: slots 0..1 the effects latched, a bit a white key (bit k: key k's effect,
 * perf_map), slot 2 the loops (0 reads as 1). */
#define SCN_NONE 0xFFu
#define SCN_GATE_DEF 0xDB5Du                          /* the plan's default TRANCE GATE: x.xx x.x. xx.x x.xx (bit 0 the 1st 1/16) */
static project_store_t scn_img[SCN_SLOTS] __attribute__((section(".pool")));   /* the bank's mirror */
static project_store_t scn_prev __attribute__((section(".pool")));            /* the state before the last recall */
static project_t scn_dec __attribute__((section(".pool")));                   /* a scene decoded (main loop) */
static struct {
    uint16_t used;                                    /* slots holding a scene (mirror) */
    uint16_t dirty;                                   /* .. saved since the flash had it: written at STOP */
    uint8_t cur;                                      /* the scene now (the last recalled or saved), SCN_NONE none */
    uint8_t q;                                        /* the scene queued for the loop's end, SCN_NONE none */
    uint8_t has_prev;                                 /* scn_prev holds a state */
    uint8_t err;                                      /* the last flash write failed (retried at the next STOP) */
    uint16_t gate;                                    /* the TRANCE GATE pattern of the state now (G.5 plays it) */
    uint8_t hl;                                       /* rev 7: the highlighted slot (KNOB 1) */
    uint8_t pend;                                     /* .. stopped: the highlight loads once KNOB 1 is still (sel_ms) */
    uint8_t song, glide;                              /* scene song on; GLIDE on (global) */
    uint32_t sel_ms, base, dirty_ms;                  /* KNOB 1's last turn; the scene's first loop (seq.c scn_loops);
                                                       * the last unsaved change (the flash write waits 1 s) */
} scn = {0, 0, SCN_NONE, SCN_NONE, 0, 0, SCN_GATE_DEF, 0, 0, 0, 0, 0, 0, 0};
/* MORPH (G.6): KNOB 1 / CC 86 glide the four parts from the scene now (the base, kept when MORPH leaves 0) towards the
 * target slot (OCT+ and a short press of a filled slot): each part's four knobs (the machine's CUT RES ENV and its own)
 * and LEVEL; a part whose machine differs plays its own sound to the middle, the target's after it, its level dipping
 * to nothing at the middle. Back at 0: the base again, exactly. A recall, PREV or MUTATE ends it (the base is the new
 * state's) */
static uint8_t scn_morph;                             /* 0..127: KNOB 1, CC 86 on channel 16 */
static uint8_t scn_mt = SCN_NONE;                     /* the morph's target slot */
static struct {
    uint8_t on, last, swapped;                        /* base kept; the value applied last; parts on the target's machine */
    uint8_t eng[NTRK], preset[NTRK], teng[NTRK], tpreset[NTRK];
    int16_t p[NTRK][P_COUNT], tp[NTRK][P_COUNT];      /* the base's parameters, the target's */
} mo __attribute__((section(".pool")));

static uint16_t scn_gate_of(const project_t *p)
{
    uint16_t g = (uint16_t)(p->chain.row[15].slot[0] | p->chain.row[15].slot[1] << 8);
    return g ? g : SCN_GATE_DEF;                      /* (0: none stored, a gate that never opens: the default) */
}
/* the state now -> img (0 failed: a value FOR4 cannot hold) */
static int scn_capture(project_store_t *img)
{
    project_capture(&proj_scratch);
    proj_scratch.chain.row[15].slot[0] = (uint8_t)scn.gate;
    proj_scratch.chain.row[15].slot[1] = (uint8_t)(scn.gate >> 8);
    {   /* (rev 7) the effects latched now, a bit a white key (perf_map): row 14 slots 0..1 */
        uint32_t k, l = 0;
        for (k = 0; k < PF_KEYS; k++)
            if (perf_map[k] < PF_NFX && ((perf_latched >> perf_map[k]) & 1u))
                l |= 1u << k;
        proj_scratch.chain.row[14].slot[0] = (uint8_t)l;
        proj_scratch.chain.row[14].slot[1] = (uint8_t)(l >> 8);
        proj_scratch.chain.row[14].slot[2] = 1;       /* (the loops: scene_save keeps the slot's own) */
    }
    proj_scratch.sum = proj_sum(&proj_scratch);
    return proj_pack(img, &proj_scratch);
}
static int scene_used(uint32_t s) { return s < SCN_SLOTS && ((scn.used >> s) & 1u); }
/* for the screen (ui_graph.c): the scene now, the one queued (SCN_NONE none), the filled and unsaved slots */
static uint32_t scene_cur(void) { return scn.cur; }
static uint32_t scene_queued(void) { return scn.q; }
static uint32_t scene_mask(void) { return scn.used | (uint32_t)scn.dirty << 16; }
/* slot s's four machines (e[0..3], engine numbers), read from its image (FOR4: each track's engine byte after its
 * P_COUNT parameters); 0 = an empty slot */
static int scene_engines(uint32_t s, uint8_t *e)
{
    uint32_t t;
    if (!scene_used(s))
        return 0;
    for (t = 0; t < NTRK; t++)
        e[t] = (uint8_t)(scn_img[s].raw[68u + t * (P_COUNT + 2u + NSTEP * 9u) + P_COUNT] % NENGINES);
    return 1;
}
static uint32_t scene_morph(void);
static void scene_morph_set(int32_t v);
static void mo_part(uint32_t k, int target);
/* TRANCE GATE's pattern of the state now (saved with a scene): one of GATE_PAT (perform.c), stepped by d */
static uint32_t scene_gate(void) { return scn.gate; }
static void scene_gate_step(int32_t d)
{
    uint32_t i;
    for (i = 0; i < 16u && GATE_PAT[i] != scn.gate; i++) ;
    i = (uint32_t)((int32_t)(i < 16u ? i : 0u) + d) & 15u;
    scn.gate = GATE_PAT[i];
    perf_gpat = scn.gate;
}

/* a decoded scene becomes the four parts (not the globals). Playing, called while the tracks wait at their top (seq.c
 * scn_due), so no step is half old, half new. A part that keeps its machine keeps its voices (they finish on the new
 * values); one that changes it fades through the engine switch */
static void scn_apply(const project_t *p)
{
    uint32_t k, i;
    mom_back(0);                                      /* (MOMENTARY: the values as they were, then the load) */
    fm1_irq_off();
    motion = p->motion;
    memset(motion_active, 0, sizeof motion_active);
    motion_base_valid = 0;
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        const proj_trk_t *s = &p->t[k];
        uint32_t e = s->engine % NENGINES;
        int16_t voice = t->p[P_VOICE];
        t->eng_req = (uint8_t)e;
        t->user = 0;
        for (i = 0; i < P_COUNT; i++)
            t->p[i] = (int16_t)param_fit(param_desc_of(e, i), s->p[i]);
        t->preset = (uint8_t)(ENGINES[e]->npresets ? (s->preset == PROJ_DEF_SOUND ? 0u : s->preset) % ENGINES[e]->npresets : 0u);
        memcpy(t->step, s->step, sizeof t->step);
        proj_steps(t->step);
        if (t->p[P_VOICE] != voice)
            panic_req |= (uint8_t)(1u << k);          /* (MONO / POLY changed: what sounds lets go) */
        mout_load[k] = (uint8_t)(t->p[P_MOUT] != MOUT_INT ? 2u : 3u);   /* MIDI OUT: its machine's PC, as a load's */
    }
    fm1_irq_on();
    scn.gate = scn_gate_of(p);
    {   /* (rev 7) its latched effects: the keys' (row 14 slots 0..1), through the map now */
        uint32_t k, l = (uint32_t)p->chain.row[14].slot[0] | (uint32_t)p->chain.row[14].slot[1] << 8, m = 0;
        for (k = 0; k < PF_KEYS; k++)
            if (((l >> k) & 1u) && perf_map[k] < PF_NFX)
                m |= 1u << perf_map[k];
        perf_latched = m;
    }
    mo.on = 0;                                        /* (MORPH: this is the base now) */
    mo.last = 0;
    scn_morph = 0;
    perf_gpat = scn.gate;                             /* (perform.c: the ISR's copy; latched GATE: from the next 1/16) */
    pat_from_set(0);                                  /* (the header's PROJECT letter: none) */
    undo.trk = 0;                                     /* (ui.c: the undo copy was another scene's) */
    for (k = 0; k < NTRK; k++)
        pat_sig[k] = ~steps_sig(&trk[k]);
    bars_from_tracks();                               /* (ui.c BARS: the scene's, from its parts' LENs) */
    sync_reload = 1;
    ui.force = 1;
}
/* img (a scene, or the PREV state) -> the parts; 0 = not one */
static int scn_load_img(const project_store_t *img)
{
    if (!proj_import(&scn_dec, img, sizeof *img))
        return 0;
    proj_bound(&scn_dec);
    scn_apply(&scn_dec);
    return 1;
}
static void scn_say(const char *what, uint32_t s)
{
    char b[12] = "SCENE 00";
    b[6] = (char)('0' + (s + 1u) / 10u);
    b[7] = (char)('0' + (s + 1u) % 10u);
    ui_say(b, what);
}
/* slot s becomes the music now (stopped, or the tracks waiting at their top); the state before it kept for PREV */
static void scn_switch(uint32_t s)
{
    if (scn_capture(&scn_prev))
        scn.has_prev = 1;
    if (scn_load_img(&scn_img[s])) {
        scn.cur = (uint8_t)s;
        scn.hl = (uint8_t)s;                          /* (rev 7: the highlight follows the scene now) */
        scn.base = scn_loops;                         /* (scene song: its loops from here) */
        scn_say("", s);
    }
}

/* GLOBAL: a white key: recall slot s. Stopped, at once; playing, queued to the loop's end (another key changes the
 * queued one; the current slot, with one queued, cancels it). An empty slot: nothing */
static void scene_recall(uint32_t s)
{
    if (s >= SCN_SLOTS)
        return;
    if (!scene_used(s)) {
        scn_say(" EMPTY", s);
        return;
    }
    if (song.playing || seq_counting()) {
        if (s == scn.cur && scn.q != SCN_NONE) {
            scn.q = SCN_NONE;
            scn_arm = 0;
            ui_message("CANCELLED");
        } else if (s != scn.cur || scn.q != SCN_NONE) {
            scn.q = (uint8_t)s;
            scn_arm = 1;
            ui.force = 1;
        }
        return;
    }
    scn.q = SCN_NONE;
    scn_switch(s);
}
/* .. at once while playing too (a Program Change: it arrives on the controller's pattern boundary; G.3) */
static void scene_recall_now(uint32_t s)
{
    if (!scene_used(s))
        return;
    if (song.playing) {
        scn.q = (uint8_t)s;
        scn_arm = 2;
    } else
        scn_switch(s);
}
/* NEXT: the next filled slot after the current one (wrapping), as a key */
static void scene_next(void)
{
    uint32_t i, from = scn.q != SCN_NONE ? scn.q : scn.cur != SCN_NONE ? scn.cur : SCN_SLOTS - 1u;
    for (i = 1; i <= SCN_SLOTS; i++) {
        uint32_t s = (from + i) % SCN_SLOTS;
        if (scene_used(s)) {
            scene_recall(s);
            return;
        }
    }
    ui_message("NO SCENES");
}
/* PREV: the state before the last recall, and the one now kept in its place (PREV again: back) */
static void scene_prev(void)
{
    if (!scn.has_prev) {
        ui_message("NO PREVIOUS");
        return;
    }
    if (!scn_capture(&proj_wire))                     /* (proj_wire: a free 3840 B while the swap is made) */
        return;
    proj_wire_gen++;
    mo.on = 0;                                        /* (MORPH: the base is the state PREV brings back) */
    if (scn_load_img(&scn_prev)) {
        memcpy(&scn_prev, &proj_wire, sizeof scn_prev);
        scn.q = SCN_NONE;
        scn_arm = 0;
        scn.cur = SCN_NONE;
        ui_message("PREVIOUS");
    }
}

#if FELUCCA_FLASH
static int scn_flash(uint32_t s)                      /* the mirror of slot s -> flash (stopped only): 0 done */
{
    if (!flash_ok)
        return 0;
    return st_save(OBJ_SCENE0 + s, &scn_img[s], scene_used(s) ? sizeof scn_img[s] : 0u) != 0;
}
#endif
/* GLOBAL: SHIFT (OCT+) + a white key: the four parts -> slot s (the mirror now; the flash now, or at STOP) */
static uint32_t scene_loops(uint32_t s);
static void scn_set_loops(uint32_t s, uint32_t n);
static void scene_save(uint32_t s)
{
    uint32_t loops;
    if (s >= SCN_SLOTS)
        return;
    loops = scene_used(s) ? scene_loops(s) : 1u;      /* (rev 7: an arrangement setting, kept over a save) */
    if (!scn_capture(&scn_img[s])) {
        ui_message("SAVE ERROR");
        return;
    }
    scn.used |= (uint16_t)(1u << s);
    scn_set_loops(s, loops);
    scn.cur = (uint8_t)s;
    scn.hl = (uint8_t)s;
    scn.dirty |= (uint16_t)(1u << s);
    scn.dirty_ms = fm1_ms - 1000u;                    /* (a save: the flash at once when stopped) */
#if FELUCCA_FLASH
    if (!transport_busy()) {
        if (scn_flash(s)) {
            scn.err = 1;
            ui_message("SAVE ERROR");
            return;
        }
        scn.dirty &= (uint16_t)~(1u << s);
    }
#else
    scn.dirty = 0;
#endif
    {
        char b[12] = "SAVED 00";
        b[6] = (char)('0' + (s + 1u) / 10u);
        b[7] = (char)('0' + (s + 1u) % 10u);
        ui_message(b);
    }
    if (scn.dirty & (1u << s))
        str_cpy(ui.msg2, "TO FLASH AT STOP", sizeof ui.msg2);   /* (playing: the mirror now, the flash at STOP) */
}

/* main loop, once a pass: a queued scene at the loop's end (or at once, stopped meanwhile), then one unsaved slot to
 * the flash when stopped */
static uint32_t scene_morph(void) { return scn_morph; }
static uint32_t scene_morph_target(void) { return scn_mt; }
/* OCT+ and a short press of a filled slot: the morph's target */
static void scene_morph_to(uint32_t s)
{
    if (!scene_used(s))
        return;
    if (mo.on && s != scn_mt) {                       /* (another target: from the base again) */
        uint32_t k;
        for (k = 0; k < NTRK; k++)
            mo_part(k, 0);
        mo.on = 0;
        mo.swapped = 0;
        mo.last = 0;
        scn_morph = 0;
    }
    scn_mt = (uint8_t)s;
    scn_say(" MORPH TARGET", s);
    ui.force = 1;
}
/* a part k becomes the base's or the target's whole sound (machine, preset, every parameter) */
static void mo_part(uint32_t k, int target)
{
    track_t *t = &trk[k];
    uint32_t e = target ? mo.teng[k] : mo.eng[k];
    int16_t v = t->p[P_VOICE];
    fm1_irq_off();
    t->eng_req = (uint8_t)e;
    t->preset = target ? mo.tpreset[k] : mo.preset[k];
    memcpy(t->p, target ? mo.tp[k] : mo.p[k], sizeof t->p);
    fm1_irq_on();
    if (t->p[P_VOICE] != v)
        panic_req |= (uint8_t)(1u << k);
}
static void scn_morph_poll(void)
{
    uint32_t m = scn_morph, k, i;
    if (m == mo.last)
        return;
    if (!m) {                                         /* back at 0: the base, exactly */
        for (k = 0; mo.on && k < NTRK; k++)
            mo_part(k, 0);
        mo.on = 0;
        mo.swapped = 0;
        mo.last = 0;
        ui.force = 1;
        return;
    }
    if (!mo.on) {                                     /* leaving 0: the base now, the target from its image */
        if (!scene_used(scn_mt) || !proj_import(&scn_dec, &scn_img[scn_mt], sizeof scn_img[scn_mt])) {
            mo.last = (uint8_t)m;
            return;
        }
        proj_bound(&scn_dec);
        for (k = 0; k < NTRK; k++) {
            uint32_t e = scn_dec.t[k].engine % NENGINES;
            mo.eng[k] = trk[k].eng_req;
            mo.preset[k] = trk[k].preset;
            memcpy(mo.p[k], trk[k].p, sizeof mo.p[k]);
            mo.teng[k] = (uint8_t)e;
            mo.tpreset[k] = (uint8_t)(ENGINES[e]->npresets ? scn_dec.t[k].preset % ENGINES[e]->npresets : 0u);
            for (i = 0; i < P_COUNT; i++)
                mo.tp[k][i] = (int16_t)param_fit(param_desc_of(e, i), scn_dec.t[k].p[i]);
        }
        mo.on = 1;
        mo.swapped = 0;
    }
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        if (mo.teng[k] == mo.eng[k]) {                /* one machine: its four knobs and LEVEL glide */
            const engine_t *en = ENGINES[mo.eng[k] % NENGINES];
            uint32_t j;
            for (j = 0; j < 5u; j++) {
                uint32_t id = j < 4u ? en->knob[j] : P_LEVEL;
                if (id < P_COUNT)
                    t->p[id] = (int16_t)(mo.p[k][id] + ((int32_t)(mo.tp[k][id] - mo.p[k][id]) * (int32_t)m) / 127);
            }
        } else {                                      /* another machine: the swap at the middle, the level dipping */
            int tgt = m >= 64u;
            if (tgt != (int)((mo.swapped >> k) & 1u)) {
                mo_part(k, tgt);
                mo.swapped ^= (uint8_t)(1u << k);
            }
            t->p[P_LEVEL] = (int16_t)(tgt ? mo.tp[k][P_LEVEL] * (int32_t)(m - 64u) / 63 :
                                            mo.p[k][P_LEVEL] * (int32_t)(64u - m) / 64);
        }
    }
    mo.last = (uint8_t)m;
    sync_reload = 1;
}
/* MUTATE (black key 6): a random nudge to every part's CUT, RES and ENV (+-1/8 of each one's range), the state before it
 * kept for PREV; SHIFT + a slot saves it */
static void scene_mutate(void)
{
    uint32_t k, j;
    if (scn_capture(&scn_prev))
        scn.has_prev = 1;
    mo.on = 0;
    mo.last = 0;
    scn_morph = 0;
    for (k = 0; k < NTRK; k++) {
        const engine_t *en = ENGINES[trk[k].eng_req % NENGINES];
        for (j = 0; j < 3u; j++) {
            uint32_t id = en->knob[j];
            const param_desc_t *d;
            int32_t span;
            if (id >= P_COUNT || !(d = track_desc(&trk[k], id)))
                continue;
            span = (d->max - d->min) / 8;
            if (span < 1)
                span = 1;
            trk[k].p[id] = (int16_t)clamp(trk[k].p[id] + (int32_t)(rng() % (uint32_t)(2 * span + 1)) - span, d->min, d->max);
        }
    }
    scn.cur = SCN_NONE;                               /* (no slot holds this) */
    sync_reload = 1;
    ui.force = 1;
    ui_message("MUTATED");
}
static void scene_morph_set(int32_t v) { scn_morph = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }

/* ------------------------------------------------------------------ rev 7 --- */
/* a slot's loops in scene song (row 14 slot 2 of its record; 0 reads as 1) */
#define SCN_ROW14 (68u + NTRK * (P_COUNT + 2u + NSTEP * 9u) + 4u + 14u * 5u)   /* (FOR4: the chain after the steps) */
static uint32_t scene_loops(uint32_t s)
{
    uint32_t n;
    if (!scene_used(s))
        return 1u;
    n = scn_img[s].raw[SCN_ROW14 + 2u];
    return n ? (n > 16u ? 16u : n) : 1u;
}
/* .. written into the record (its hash again), the mirror now, the flash once quiet */
static void scn_set_loops(uint32_t s, uint32_t n)
{
    uint32_t sum;
    uint8_t *b = scn_img[s].raw;
    b[SCN_ROW14 + 2u] = (uint8_t)(n < 1u ? 1u : n > 16u ? 16u : n);
    sum = proj_hash(b, PROJ_STORE_SIZE - 4u);
    memcpy(b + PROJ_STORE_SIZE - 4u, &sum, 4);
}
static void scene_loops_step(int32_t d)
{
    uint32_t s = scn.hl, n;
    if (!scene_used(s))
        return;
    n = (uint32_t)clamp((int32_t)scene_loops(s) + (d > 0 ? 1 : -1), 1, 16);
    if (n == scene_loops(s))
        return;
    scn_set_loops(s, n);
    scn.dirty |= (uint16_t)(1u << s);
    scn.dirty_ms = fm1_ms;
    ui.force = 1;
}
static uint32_t scene_hl(void) { return scn.hl; }
/* KNOB 1: the highlight a slot a detent (1..16, no wrap); it recalls: playing, queued (back on the scene now: the queue
 * cancelled; jump: at once); stopped, once the knob is still 300 ms. An empty slot: nothing (SAVE HERE) */
static void scene_hl_move(int32_t d, int jump)
{
    uint32_t s = (uint32_t)clamp((int32_t)scn.hl + d, 0, SCN_SLOTS - 1);
    scn.hl = (uint8_t)s;
    ui.force = 1;
    if (!scene_used(s)) {
        if (scn.q != SCN_NONE) {
            scn.q = SCN_NONE;
            scn_arm = 0;
        }
        scn.pend = 0;
        return;
    }
    if (song.playing || seq_counting()) {
        if (jump)
            scene_recall_now(s);
        else if (s == scn.cur) {
            if (scn.q != SCN_NONE) {
                scn.q = SCN_NONE;
                scn_arm = 0;
            }
        } else
            scene_recall(s);
        return;
    }
    scn.pend = 1;
    scn.sel_ms = fm1_ms;
}
/* GLO + SAVE: the state now into the highlighted slot */
static void scene_save_hl(void) { scene_save(scn.hl); }
/* (2026-12-06, the user) slot s emptied: out of the mirror, and the flash (now, stopped; at STOP, playing: as a save).
 * The scene now or queued there is no longer one; PREV keeps what it had */
static void scene_clear(uint32_t s)
{
    if (s >= SCN_SLOTS || !scene_used(s))
        return;
    scn.used &= (uint16_t)~(1u << s);
    memset(&scn_img[s], 0, sizeof scn_img[s]);
    if (scn.cur == s)
        scn.cur = SCN_NONE;
    if (scn.q == s) {
        scn.q = SCN_NONE;
        scn_arm = 0;
    }
    scn.dirty |= (uint16_t)(1u << s);
    scn.dirty_ms = fm1_ms - 1000u;
#if FELUCCA_FLASH
    if (!transport_busy()) {
        if (scn_flash(s)) {
            scn.err = 1;
            ui_message("CLEAR ERROR");
            return;
        }
        scn.dirty &= (uint16_t)~(1u << s);
    }
#else
    scn.dirty = 0;
#endif
    {
        char b[20] = "SCENE 00 CLEARED";
        b[6] = (char)('0' + (s + 1u) / 10u);
        b[7] = (char)('0' + (s + 1u) % 10u);
        ui_message(b);
    }
    if (scn.dirty & (1u << s))
        str_cpy(ui.msg2, "TO FLASH AT STOP", sizeof ui.msg2);
}
static void scene_clear_hl(void) { scene_clear(scn.hl); }
/* MENU > CLEAR SCENES: every slot (each written as scene_poll writes a save: a slot a second, stopped) */
static void scene_clear_all(void)
{
    uint32_t s;
    for (s = 0; s < SCN_SLOTS; s++)
        if (scene_used(s)) {
            scn.used &= (uint16_t)~(1u << s);
            memset(&scn_img[s], 0, sizeof scn_img[s]);
            scn.dirty |= (uint16_t)(1u << s);
        }
    scn.cur = scn.q = SCN_NONE;
    scn_arm = 0;
    scn.dirty_ms = fm1_ms - 1000u;
#if !FELUCCA_FLASH
    scn.dirty = 0;
#endif
    ui_message("SCENES CLEARED");
}
/* GLO + PLAY: scene song on (from the highlight, filled, else the first filled; stopped: the transport too) or off */
static void scene_song_toggle(void)
{
    uint32_t s, i;
    if (scn.song) {
        scn.song = 0;
        ui_message("SONG OFF");
        ui.force = 1;
        return;
    }
    for (i = 0, s = scn.hl; i < SCN_SLOTS && !scene_used(s); i++)
        s = (s + 1u) % SCN_SLOTS;
    if (!scene_used(s)) {
        ui_message("NO SCENES");
        return;
    }
    scn.song = 1;
    if (song.playing || seq_counting()) {             /* playing: this scene's loop is the first of its run */
        if (s != scn.cur)
            scene_recall(s);
        else
            scn.base = scn_loops - 1u;
    } else {
        if (s != scn.cur)
            scn_switch(s);
        scn.base = scn_loops;
        transport_req = 1;
    }
    ui_message("SONG");
    ui.force = 1;
}
/* RANDOM (black key 10): a random filled slot, never the scene now, queued as a turn of KNOB 1 */
static void scene_random(void)
{
    uint32_t n = 0, i, s, pick;
    for (s = 0; s < SCN_SLOTS; s++)
        n += scene_used(s) && s != scn.cur;
    if (!n) {
        ui_message("NO OTHER SCENE");
        return;
    }
    pick = rng() % n;
    for (s = 0, i = 0; s < SCN_SLOTS; s++)
        if (scene_used(s) && s != scn.cur && i++ == pick)
            break;
    scn.hl = (uint8_t)s;
    scene_recall(s);
}
static void scene_glide_toggle(void)
{
    scn.glide ^= 1u;
    ui_message(scn.glide ? "GLIDE ON" : "GLIDE OFF");
    ui.force = 1;
}
static uint32_t scene_glide(void) { return scn.glide; }
/* scene song for the screen: on, the loop it is in (1..), its loops */
static int scene_song(uint32_t *loop, uint32_t *of)
{
    if (!scn.song || scn.cur >= SCN_SLOTS)
        return 0;
    *of = scene_loops(scn.cur);
    *loop = scn_loops - scn.base;
    if (*loop < 1u)
        *loop = 1u;
    if (*loop > *of)
        *loop = *of;
    return 1;
}
/* the loop played so far, 0..255 (the clock track's step in its LEN) */
static uint32_t scene_progress(void)
{
    const track_t *t = &trk[scn_clk % NTRK];
    uint32_t len = t->p[P_SLEN] > 0 ? (uint32_t)t->p[P_SLEN] : 1u;
    return song.playing ? (uint32_t)t->seq_idx * 256u / len : 0u;
}
/* MORPH's target: the queued scene while GLIDE takes it there, else the highlight; a new target from the base again */
static void scn_morph_target_set(uint32_t s)
{
    if (s == scn_mt)
        return;
    if (mo.on) {
        uint32_t k;
        for (k = 0; k < NTRK; k++)
            mo_part(k, 0);
        mo.on = 0;
        mo.swapped = 0;
        mo.last = 0;
        if (!scn.glide)
            scn_morph = 0;
    }
    scn_mt = (uint8_t)s;
}
static void scn_rev7_poll(void)
{
    uint32_t q = scn.q;
    scn_clk = (uint8_t)scn_clock();                   /* (seq.c: the longest track's wraps count scn_loops) */
    if (scn.pend && fm1_ms - scn.sel_ms >= 300u) {    /* stopped: KNOB 1 still 300 ms */
        scn.pend = 0;
        if (scene_used(scn.hl) && scn.hl != scn.cur && !song.playing)
            scn_switch(scn.hl);
    }
    if (scn.song && !song.playing && !seq_counting() && transport_req != 1u) {   /* PLAY stopped it */
        scn.song = 0;
        ui.force = 1;
    }
    if (scn.song && song.playing && q == SCN_NONE && !scn_arm && !scn_due && scn.cur < SCN_SLOTS &&
        scn_loops - scn.base >= scene_loops(scn.cur)) {   /* its last loop: the next filled slot at its end */
        uint32_t i, s = scn.cur;
        for (i = 1; i <= SCN_SLOTS; i++)
            if (scene_used((s + i) % SCN_SLOTS)) {
                s = (s + i) % SCN_SLOTS;
                break;
            }
        if (s != scn.cur) {
            scn.q = (uint8_t)s;
            scn_arm = 1;
            ui.force = 1;
        } else
            scn.base = scn_loops;                     /* (one scene: it loops on) */
    }
    if (scn.glide && scn.q != SCN_NONE && song.playing) {   /* GLIDE: MORPH to the queued scene over the loop */
        scn_morph_target_set(scn.q);
        scn_morph = (uint8_t)(scene_progress() * 127u / 255u);
    } else
        scn_morph_target_set(scn.hl);
}
static void scene_poll(void)
{
    uint32_t v;
    fm1_irq_off();                                    /* channel 16 (midi_control.c): a PC, CC 85, CC 86 */
    v = (uint32_t)scn_mpc << 16 | (uint32_t)scn_mcc << 8 | scn_mmorph;
    scn_mpc = scn_mcc = scn_mmorph = 0;
    fm1_irq_on();
    if (v & 0x80u)
        scn_morph = (uint8_t)(v & 127u);
    scn_rev7_poll();                                  /* (rev 7) KNOB 1's wait, scene song, GLIDE, MORPH's target */
    scn_morph_poll();                                 /* MORPH: PRESETS or CC 86 moved */
    if (!(ui_prefs2 & (PREF_PCIN_OFF >> 16))) {       /* (MENU > MIDI > PC IN OFF: scenes' too) */
        if ((v >> 16) & 0x80u)
            scene_recall_now((v >> 16) & 15u);        /* Program Change: at once (on the controller's boundary) */
        if ((v >> 8) & 0x80u) {                       /* CC 85: as KNOB 1 */
            scn.hl = (uint8_t)((v >> 8) & 15u);
            scene_recall(scn.hl);
        }
    }
    if (scn.q != SCN_NONE) {
        if (scn_due == 1u) {                          /* the tracks wait at their top: load it, hand them back */
            uint32_t s = scn.q;
            scn.q = SCN_NONE;
            scn_switch(s);
            scn_due = 2;
        } else if (!song.playing && !seq_counting()) {   /* stopped meanwhile: at once */
            uint32_t s = scn.q;
            scn.q = SCN_NONE;
            scn_arm = 0;
            scn_switch(s);
        }
    }
#if FELUCCA_FLASH
    if (scn.dirty && !transport_busy() && fm1_ms - scn.dirty_ms >= 1000u) {
        uint32_t s;
        for (s = 0; s < SCN_SLOTS && !((scn.dirty >> s) & 1u); s++) ;
        if (!scn_flash(s)) {
            scn.dirty &= (uint16_t)~(1u << s);
            scn.err = 0;
        } else
            scn.err = 1, scn.dirty &= (uint16_t)~(1u << s);   /* (failed: kept in RAM; the next save tries again) */
    }
#endif
}

/* power-on (main.c, after the flash is up): the bank from the flash into the mirror */
static void scene_boot(void)
{
    uint32_t s;
    scn.used = scn.dirty = 0;
    scn.cur = scn.q = SCN_NONE;
    scn.has_prev = 0;
    scn.hl = 0;
    scn.pend = scn.song = scn.glide = 0;
    scn.gate = SCN_GATE_DEF;
    perf_gpat = scn.gate;
    for (s = 0; s < SCN_SLOTS; s++) {
        int n = -1;
#if FELUCCA_FLASH
        if (flash_ok)
            n = st_load(OBJ_SCENE0 + s, &scn_img[s], sizeof scn_img[s]);
#endif
        if (n == (int)sizeof scn_img[s] && proj_import(&scn_dec, &scn_img[s], n))
            scn.used |= (uint16_t)(1u << s);
        else
            memset(&scn_img[s], 0, sizeof scn_img[s]);
    }
}
