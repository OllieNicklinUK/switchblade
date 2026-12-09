# Switch Blade V2 — context for AI agents

Switch Blade is custom firmware for the M-VAVE / Hügelton **FM-1** (JieLi AC79, 240×240 screen, 27 keys F3..G5,
four knobs + SELECT / ALGORITHM / PRESETS, 14 buttons: FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+;
**there is no SHIFT button**). It descends from Felucca (Leo Kuroshita, GPL-3.0). V2 has **eight machines** (any four on the
four parts): OB-Z, WAVE, NANO, JUNO, JP-Z, CZ-Z, PRO-5, MICRO, 50 presets each. PRO-5 (engine 6, pink) replaced GW-Z on
2026-11-29 and is being ported from Melodee's Prophet-5 engine: plan `D:\Switchblade\2026-11-29-pro5-engine.md`
(complete).

Read `docs/V2_BASELINE.md` (the change log, newest at the end) before changing anything.

## Current release: Switch Blade 2.0 (2026-12-01)

- Built from branch **`v2-rackui`** (worktree `D:\Switchblade\FM1-Four-rackui`), tag `v2.0` (local until pushed).
  `build/release-2.0/switchblade-2.0.fwsc`, identity FM-1_9420, version `v2.0`; installer site `build/v2.0-site`.
  Release notes: `docs/RELEASE_2.0.md`.
- What it holds over v0.3: PRO-5 (Melodee's Prophet-5) in GW-Z's place (plan `D:\Switchblade\2026-11-29-pro5-engine.md`,
  done: 5 voices, 50 of Sequential's programs), GLOBAL G.4–G.6 and the rev 7 controls, JUNO's renderer in SRAM,
  faster knobs (wide values 3 steps per 2 detents: `ui_input.c wide_steps`), PRO-5 in pink.
- **Rebuilt 2026-12-09** (the user: release the current firmware as 2.0): commit 658b358, still identity FM-1_9420 and
  `v2.0`, now with everything from the 2.1 test builds (OCT+ + KNOB 1 tempo, GLITCH, BARS, MIDI timing, BEAT-Z with the
  renamed styles, CUT's glide, clearing scenes). `build/release-2.0/` (the 2026-12-01 build kept as
  `build/release-2.0-2026-12-01/`); the upload folder `D:\Switchblade\Switchblade-2.0-release` (website + firmware).
  Tag `v2.0` moved to the release's docs commit (firmware identical to 658b358; the 2026-12-01 commit is tag
  `v2.0-2026-12-01`, local). Pushed to GitHub with `main` fast-forwarded to `v2-rackui`; the GitHub release is the user's.
- **The Firmware Hub** (thefirmwarehub.com): **not submitted** (the user, 2026-12-09). The hub refuses other companies'
  factory banks (JP-Z's Roland, CZ-Z's Casio, PRO-5's Sequential, JUNO's KR-106 presets); the user keeps them. Its
  other requirements were met or easy: identity FM-1_9420 free in its catalogue, the loader in the package, GPL.
- The previous release v0.3 (tag `v0.3`, FM-1_9403) held the rack UI, scenes G.1–G.3, the JP-Z bank.
## Branches and trees

| Branch | Tree | What |
|---|---|---|
| `v2-rackui` | `D:\Switchblade\FM1-Four-rackui` | **the shipping line**: `v2` + the rack UI. Build releases from here |
| `v2` | `D:\Switchblade\FM1-Four` | engines, presets, scenes; merged into `v2-rackui` (`git merge v2`) |
| `main` | (GitHub) | the 0.2-beta line; behind `v2` |

New work: the scenes plan's G.4 (the GLOBAL screen) belongs on `v2-rackui` (it is drawn in the rack style). Engine and
preset work can stay on `v2` and be merged across.

## Build, test, install (WSL Ubuntu-24.04; JieLi toolchain `~/.jieli`, SDK `~/fw-AC79_AIoT_SDK`)

```
wsl -d Ubuntu-24.04 -u root -- sh -c "cd /mnt/d/Switchblade/FM1-Four-rackui && sh build.sh"                 # dev build
wsl -d Ubuntu-24.04 -u root -- sh -c "cd /mnt/d/Switchblade/FM1-Four-rackui && sh build.sh --release 2.0"   # release X.Y
wsl -d Ubuntu-24.04 -u root -- sh -c "cd /mnt/d/Switchblade/FM1-Four-rackui && sh tests/run_tests.sh"       # host tests (> 10 min)
python web/make_site.py build/release-2.0/switchblade-2.0.fwsc 2.0 build/v2.0-site                          # installer site
cd build/v2.0-site && py -3 -m http.server 8000      # then http://localhost:8000/webapp/installer/ in Chrome / Edge
```

- Build gates (`tools/build.py`): RAM, a pool headroom of at least 8 KiB, and the image size.
- Test gates: `tests/target_budget.py` checks the audio ISR's static cost. Put heavy work behind a `noinline` slow path.
- Goldens: `GOLDEN_UPDATE=1` and `BUDGET_UPDATE=1` re-record them. Do this only for an intended sound change, and keep
  every unaffected entry.
- **Known:** 98 `ui_test` checks of the old HOME / EDIT / palette screens fail on `v2-rackui`. They come from the rack UI's
  first pass, which the old tests were not rewritten for. Nothing else fails. Compare the failure list before and after a
  change.

## The UI (rack style, `v2-rackui`)

- HOME (`firmware/src/ui_rack.c`): four rack units in their machine's colour. The selected part is 2U, with its name large,
  a dot-matrix meter and its own scope. The others are 1U: name, meter, volume knob, MIDI light, the machine's badge.
- Value pages (`ui_rows.c`, `ui.c rows_list` / `rows_turn`): each page is a row of a sheet, and the focused row is 2U with
  big knobs. ALGORITHM moves along the rows.
- Fonts: Oswald SemiBold, faces D / DL / DS (OFL). Knob caps come from `tools/gen_ui_knobs.py`.
- **Text is always drawn sharp, with no glow or halo** (the user's rule).
- Design: `D:\Switchblade\2026-11-19-rack-ui.md`, mockup `D:\Switchblade\SB-new.jpg`.

## GLOBAL and the scenes (plan `D:\Switchblade\2026-11-20-scenes-and-performance.md`, rev 6)

- **Screen rule:** every screen except EDIT works on its own keys and four knobs. No menus, dialogs or hidden modes.
- **GLO** opens **GLOBAL** (`GR_SCENE`). SONG is removed: `song_chain.c` stays in the tree but out of the build, and
  `chain_busy()` is a 0 stub. FOR4 projects keep their chain bytes, so old projects load. Editor command 33 refuses.
- **GLOBAL's controls are rev 7** (plan `D:\Switchblade\2026-11-22-global-controls.md`; `ui_input.c global_keys`,
  `global_knob`, `global_glo`). The keys play no notes (`song.grid` 3). **GLO is the modifier on GLOBAL** (OCT+ is not
  SHIFT any more):
  - white keys are the effects of the FX key map: a tap (< 250 ms) latches / un-latches, a hold plays while held; on
    GLOBAL every effect starts on the next 1/16;
  - black keys: 1..4 mute parts 1..4, 5 PREV, 6 MUTATE, 7 NEXT, 8 FILL held, 9 RESTART, 10 RANDOM, 11 GLIDE;
  - KNOB 1 moves the highlight (stopped: loads once still 300 ms; playing: queued to the loop end, back on the scene now
    cancels; GLO + KNOB 1 at once); K2 FILTER, K3 THROW, K4 AMOUNT (GLO + K4 with GATE on: its 16 patterns);
    PRESETS is MORPH toward the highlight; ALGORITHM the highlighted slot's loops (x1..x16, for scene song);
  - GLO + SAVE saves into the highlight (empty at once, full with SAVE held 1 s); a GLO tap turns every effect and macro
    off; GLO + SELECT the tempo (OCT+ + KNOB 1 too, on every screen); GLO + PLAY scene song (each scene its loops,
    then the next filled slot; STOP ends it).
- **The screen** (`ui_global.c`, G.4, rack style): the 4x4 slots (each scene's machines as coloured squares; the
  highlight a chrome frame, now lit, queued blinking amber with its progress bar, SAVE HERE on an empty highlight, the
  loops X2.. in the corner, saved-while-playing dotted), a status line (SCENE / SONG nn l/n, GLIDE, a knob turned or
  NEXT), 16 effect chips (held lit, latched outlined, KNOB 4's dotted), the rack's knob panel.
- **Effects** (`perform.c`, G.5): the default FX map on every screen is R16 R32 REV GLCH | LPF HPF BILD DOWN | TAPE FRZ
  GATE PUMP | ECHO RVTH RAND CRSH (REPEAT 1/8, OCT UP/DN, FLANGER, PHASER left it; the map can still place them).
  GLITCH (plan 2026-12-03: on the sequencer's grid; AMOUNT bipolar, MID the old low setting, SUBTLE / HARD; a pattern a
  bar), BUILD (HPF to ~1.2 kHz, reverb to full, up to +2 semitones over a bar; let go at
  the next beat), DOWNLIFTER (an octave down, the LPF closing, over a bar), TRANCE GATE (the scene's 16-bit pattern, 1 ms
  edges), PUMP (a duck a beat, 0 .. -24 dB), RANDOMISE (each part's cutoff and shape offset a 1/16 through `voice.c
  perf_rnd`; RES and ENV have no modulation path), the CRUSH key. Each restores what it changed when let go.
- **G.6:** MORPH glides the parts' four knobs and LEVEL toward the target (another machine swaps at the middle behind a
  level dip; 0 restores the base exactly); MUTATE nudges CUT RES ENV (PREV undoes it); a scene stores its latched
  effects (chain row 14 slots 0..1 as key bits; slot 2 its loops) and brings them back.
- **Scenes** (`firmware/src/scene.c`, included at the end of `project.c`):
  - one bank of 16 for the device, each a FOR4 image (every parameter, machine, preset, steps, automation), with the
    TRANCE GATE pattern in chain row 15;
  - mirrored in `.pool` and read at boot (`scene_boot`);
  - flash objects 10..25 (A/B at 0x9F000..0xBEFFF);
  - **flash is written only while stopped** (an erase silences audio ~40 ms), so a save while playing waits in RAM for STOP.
- **Recall while playing** waits for the end of the longest track's loop (`seq.c scn_tick`, LEN × DIV). Every track then
  starts step 1 in time, and CONDITIONS count from the scene's loop 1.
- **MIDI on channel 16**, before ROUT: a Program Change recalls scene PC mod 16 at once (the Syntakt's PROG CH SEND on 16),
  CC 85 selects a scene as a key does, and CC 86 holds MORPH's amount. Channel 16's notes still route.
- **To do:** G.7, the device PERF (the worst-case recall and the heaviest effect stack: host +453 instructions a sample,
  ~7.7 % estimated) and listening sign-off of G.5 / G.6. Ask before flashing.

## Recent patches (newest first; details in `docs/V2_BASELINE.md`)

- **MIDI in time** (2026-12-05): every MIDI event carries its TIMER4 arrival tick (`usb.c midi_in_t`; TRS bytes stamped on
  the 10 kHz tick even during a render, `midi_uart.c uart_midi_stamp`); the audio ISR plays each in the 32-frame block it
  arrived in, one half later (`audio.c vt_base`, `mi_vt_end`; `seq.c events_block` waits for it). The external clock runs on
  the ticks, its beat a multiple of 24 samples (steps exactly on pulses), its phase kept on tempo changes. Jitter 3 ms ->
  0.8 ms (notes), 0.1-0.2 ms (clock steps), the same ~6.1 ms delay at every tempo. `tests/midi_timing_test.c`
  (`-DMIDI_VT_OLD`: the before). Host tests that call `mix_block` without the ISR keep the old path (`mi_vt_on` 0).

- **Plan 2026-12-03** (`D:\Switchblade\2026-12-03-switchblade-names-tempo-glitch-bars.md`), the user's answers: Phase 1 renames
  by Claude, GLO + SELECT kept, GLITCH a pattern repeating per bar, BARS per scene.
  - **Phase 1 done** (1d9604d): every factory name at most 10 characters **and** 158 px in AF_DL (`ui_test
    test_name_fit` is the gate; `four_presets.py NAME_MAX`); USER names cap at 10. Golden keys follow the names.
  - **Phase 2 done**: OCT+ held + KNOB 1 is the tempo on every screen (`ui_input.c oct_tempo`, precedence in its
    comment). Device build `2.1-test1` (the plan's "v0.4-test1": v0.4 names were taken in November and 2.0 shipped).
  - **Phase 3 done**: GLITCH on the sequencer's own grid (`seq.c click_tick` clk_blk_*, `perform.c perf_glitch_plan`),
    AMOUNT bipolar from MID, a pattern a bar; `tests/glitch_test.c`. Device build `2.1-test2`.
  - **Phase 4 done**: BARS 1..4 per scene (`ui.c ui_bars`, `bars_fit`; the PATTERN layer's KNOB 1, LEN out of the UI),
    worked out from the parts' LENs on a load (no format change); a bar copied over new empty bars. Build `2.1-test3`.
  - Next: Phase 5 the SEQ mockup (three concepts at 240x240; the user signs one off before any drawing code).

- **Juno chorus fade fix** (`dsp_chorus.c`, JUNO and JP-Z): the fade bounced every 8 samples, giving faint high tones at
  odd multiples of FS/16 around the note. 66 goldens were re-recorded (b917c32).
- **Scenes G.1–G.3** (448cb72, cc3b2b6, 75fd6e7): SONG removed, GLOBAL scenes, channel 16.
- **JP-Z bank** (798660c): 21 Roland JP-8000 factory patches and 29 of Alan Marcero's (his permission).
  - Converter: `tools/jpz_presets.py`. It reads `D:\Switchblade\ROMS\jp8000_v1.05.bin`; the ROM is **never** committed.
  - Patch layout in the ROM: singles at 0x562B6 (160 B each), performances at 0x5B2B6 (0x180 B).
  - JP-Z names are at most 10 characters (the home screen's large type).
- **Device test 6 fixes** (2b1ce3b): JP-Z's LFO pitch and pitch envelope depths scaled down.
- **v0.3-v2test6** (7a71988): the JUNO 33–50 KR-106 presets, CZ-Z's CZ-230S tones, WAVE +4 dB and more basses.
- **v0.3-v2test5** (639988c): WAVE upgraded to the VOID WAVE V2 plugin.

## Rules

1. **Never flash the device without asking** in that session.
2. **Stage only your own files** (`git add <paths>`, never `-A`). Other Claude sessions work in these trees at the same
   time: a chorus fix was once swept into an unrelated commit.
3. **Licensing (settled 2026-12-01, the user's decision):** the vendor factory data (JP-Z's Roland, CZ-Z's Casio, PRO-5's
   Sequential) ships with attribution (CREDITS.md, LICENSING.md); the ROMs and `.syx` sources stay out of the repo.
   `origin` (GitHub) is public: still ask before pushing.
4. Saving must keep working on the newer FM-1 flash (UCUN 0xB36014) as well as the Puya part.
5. Keep `docs/V2_BASELINE.md` updated with every change, and this file when the release, branches or plan status change.
