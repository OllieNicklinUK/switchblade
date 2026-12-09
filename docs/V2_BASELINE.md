# Switch Blade V2: baseline (2026-11-18)

The starting point of Phase 0 (`../../2026-11-17-eight-machines.md`), on branch `v2`. Everything below was measured on the
0.2-beta code (`main` 9d07527), with no DSP change. The only firmware change is the flash identification (Phase 0.1); the
other changes are test tooling.

## Build machine (new)

The Mac build is replaced by **Windows 10 + WSL2 Ubuntu 24.04** (`wsl -d Ubuntu-24.04 -u root`, the tree at `/mnt/d/Switchblade/FM1-Four`):
- **Host:** GCC 13.3, Python 3 with Pillow, fontTools and NumPy, valgrind.
- **Target:** the JieLi toolchain `~/.jieli/toolchain` (jieli-linux-toolchains-20260730.1, clang 4.0.1 for pi32v2) and the AC79 SDK `~/fw-AC79_AIoT_SDK` (tag AC79NN_SDK_V1.2.1_2023-12-13). On Linux x86-64 `build.sh` runs them natively, without Docker.
- **Commands:** `sh ./build.sh`, then `sh tests/run_tests.sh` (about 6 min), from the repo root inside WSL.
- **Git:**
  - `.gitattributes` keeps LF line endings (the global `core.autocrlf=true` would otherwise convert the `.sh` files to CRLF and break them in WSL).
  - `core.fileMode false`: the Windows copy lost the executable bits.

## Image and memory (`build.py check()`)

| | V2 baseline | Limit | Free |
|---|---:|---:|---:|
| app image | 413,356 B | APP_SLOT 581,564 B | **168,208 B** |
| RAM `.data+.bss` | 43,492 B | 73,728 B | 30,236 B (floor 4,096) |
| pool | 279,480 B | 368,640 B | 89,160 B (floor 8,192) |
| loader | 6,930 B | | |
| package | 610,086 B, identity FM-1_940 | | |

The flash identification port added +120 B to the image (413,236 → 413,356). Flash allocation for V2 (the plan, §2): about 90 KB for the four machines, 60 KB for the UI and 15 KB in reserve.

## Tests

- `sh tests/run_tests.sh`: **ALL HOST TESTS PASSED.**
  - The perform FLANGER/PHASER failure the Mac always had is gone; it was the Mac's timing.
  - ASan/UBSan stages run on Linux (macOS's ASan runtime aborted them).
- `regress`: 141 golden renders, 0 changed. `union_test`: 168 engine-switch sequences, 0 differ.
- `ui_render`: 204 screens × 4 palettes, 0 lint findings; alignment 1,481,763 measurements, 0 off by 1 px.
- New: `flash_id_test` (both documented FM-1 flash parts, see below).

## The host CPU counter on Linux (new)

The cost checks read macOS's `proc_pid_rusage ri_instructions`. On Linux every one of them silently skipped: `regress` reported "0 instr" and "0 CPU entries over budget" without measuring anything. `tests/instr_linux.h` adds the kernel's user-space instruction counter (`perf_event_open`, `PERF_COUNT_HW_INSTRUCTIONS`). WSL2 provides it, and it is exact run to run (the same loop read 6,000,017 three times).

x86-64 GCC counts are not the Mac's arm64 clang counts, and not by one factor: 1.14× to 1.66×. So:
- **`tests/cpu_baseline.txt` was re-recorded on this machine**, on unchanged code (`BUDGET_UPDATE=1`, goldens untouched, then two clean runs). The Mac file is in `build/v2_logs/cpu_baseline_mac.txt`. This follows the precedent in `BASELINE.md`.
- **The fixed pins in the unit tests** (`DIST_COST_MAX`, `ACID_COST_MAX`, `LADDER_COST_MAX`, `CHORUS_COST_MAX`, WAVE's VOWEL and WARP checks, perform's OCT UP, FLANGER and PHASER) are now `HOST_PIN(mac, linux)` (`tests/host_pins.h`). Each Linux value is the figure measured on this code + 10 %. The Mac values are unchanged.

Key figures (host instructions per sample, `-O2`, this machine):

| | Linux x86-64 | Mac arm64 (old file) |
|---|---:|---:|
| `cpu/mix/idle` | 474 | 321 |
| `cpu/mix/4parts_light` | 2,465 | 2,292 |
| `cpu/mix/4parts_full` | 2,562 | 2,248 |
| `cpu/DIST/worst_mix_off` | 3,408 | 3,654 |
| `cpu/DIST/worst_mix_on` | 3,658 | 5,126 (the retired Scream DIST) |

`target_budget.py` (static pi32v2 loop counts) passes unchanged: it reads the target's own disassembly, so the build machine does not matter.

**None of this is a device figure.** The device has never been measured. The first V2 build that goes onto the user's FM-1 gets PERF on the `worst8` mix and on 0.2-beta's worst mix; that gives the first conversion from host to device numbers (the plan, §3.4).

## Phase 0.1: saving on newer FM-1s

0.2-beta allowed flash writes only if the JEDEC ID read `0x856014` (the Puya P25Q80H, `project.c persist_boot`). Newer FM-1s ship a UCUN UC25HQ80 (`0xB36014`); on those units Switch Blade stayed RAM-only, and no project, preset or setting saved.

`hal/fm1_flash_id.h` (from Quantum GammaWave, the same author and licence) now allows writes on either documented 1 MiB part, under these conditions:
- two ID reads must agree;
- the capacity byte must say 1 MiB;
- the status register must be idle, with no block-protect bits set.

Anything else stays RAM-only, as before. `tests/flash_id_test.c` covers both parts, a floating bus, a shorted bus, reads that disagree, unknown parts, another density, BP bits and busy. Both chips use the same standard SPI NOR commands, so nothing else in the driver depends on the chip.

**Not verified on a UCUN unit**: nobody here has one. The user's unit, the older chip, must keep saving as it does now; check that on the first device test.

## Phase 0.5 and 0.6: MIDI and the load budget (2026-11-18)

- Image 426,636 B (+1.5 KB on Phase 0.4); RAM .data+.bss 45,316 B of 73,728 (+1.8 KB: the 256-event MIDI IN ring).
- 413 goldens unchanged. The host never turns the load budget on (its ticks do not advance inside the render), so it cannot change a golden; `tests/audio_test.c load_budget` drives it with simulated times.
- `cpu/mix/worst8` (host, Linux counter): **3,863 instructions / sample**. `regress.c` picks it from each machine's dearest measured line, per voice, within each machine's cap, every part sounding, 8 voices in all. Today: JUNO DRIFT KEYS x3 on two parts, NANO BASSLINE x1 on two. It moves as the four new machines get their real voices (Phases 1-4), and it is the mix to PERF on the device with 0.2-beta's worst DIST mix (`cpu/DIST/worst_mix_on`).
- `fm1_alnk0_irq` static count 31,155 (budget 30,886, +0.9 %).

## Phase 0.7: the preset audit and the level report (2026-11-18)

- `tests/preset_audit_test.c` (in the suite): every factory preset loaded as PRESETS loads it, one C4 held for ~1 s, each preset in its own child process from power-on state. Fails on: E0..E7 outside the machine's (model's) range, an envelope stage or send past its range, a bad name (empty, unprintable, over 14), a name repeated in a machine, silence (RMS < 8). Reports: hot (2 % of the note at |x| >= 32000), exact duplicates.
- Today: 400 presets, 0 silent, 0 hot, 0 repeated names, 0 out of range; 264 exact duplicates, all Phase 0 placeholders (4 x 18 SLOT copies, 4 x 48 INIT twins).
- Levels (loudest ~93 ms, dBFS; `--levels`, `tools/gen_preset_levels.py`): target -14.1 (the median of the 128 voiced presets). Spread inside a machine: OB-Z 16.4 dB, WAVE 14.0, NANO 25.2, JUNO 12.6; 54 voiced presets are more than 3 dB off. The corrections go into the presets in Phase 5; the tool writes no firmware (LEVEL is the part's own fader on Switch Blade, kept across a preset load).
- Found on the way: measuring presets one after another in one process let the last preset's state (buses, engine memory) change the next one's level by up to 14 dB. The audit forks per preset; anything that measures presets must start each from power-on state.

## Phase 1: CZ-Z (2026-11-18)

- The voice: `firmware/src/cz_core.h` (the uPD933 after MAME's `upd933.cpp`, Devin Acker, BSD-3-Clause) and `firmware/src/eng_cz.c` (two lines, LINE 1 / 2 / 1+1' / 1+2', RING, NOISE, the 8-step DCW envelope, a DC blocker). Tables `build/gen/cz_tables.h` (cosine 4 KB, envelope rates).
- `tests/cz_ref.cpp`: MAME's file built unmodified on the host; 17,340,000 samples, 0 different; the cosine 0 of 2048 different. `tests/cz_test.c`: the parts that are ours (modes, DCW controls, the envelope's SUS and release, RING / NOISE, the preset's slots, every preset sounds with no DC).
- Image 433,648 B (+7.0 KB); RAM unchanged (45,316 B).
- Host CPU: CZ-Z presets 1,261 .. 2,027 instructions / sample for 8 voices (idle 474), about 190 a voice in the two-line modes; `worst8` unchanged at 3,863 (JUNO is still dearer per voice). Static target count: `cz_render` 114, `cz_wave` 18 (out of line; it holds one divide a line a sample: the device figure to watch).
- Goldens: the 50 CZ-Z lines replaced (the stub's are gone); the 363 others unchanged. Preset audit: CZ-Z level median -16.9 dBFS (target -14.1), spread 16.9 dB.

## Phase 3: JP-Z (2026-11-18, before Phase 2 at the user's request)

- `firmware/src/eng_jpz.c`: 7 free-running naive saws (the ESP2 detune law and knob curve, 25/128 centre + MIX/128 sides), OSC2 by BAL, a one-pole HPF at f0 (Q8, so no truncation DC), a 12/24 dB TPT SVF (P_FTYPE), KTR, WID = the Juno chorus as the part's stereo; engine memory 7 phases x 8 voices + a chorus, seeded per claim. Not checked against a JP-8000 (no OS files).
- Image 435,380 B (+1.7 KB); RAM unchanged. Host CPU: JP-Z presets 2,117 .. 2,380 instructions / sample for 8 voices, ~240 a voice; `worst8` unchanged (3,861). Static: `jpz_render` 216, no divides.
- Goldens: the 50 JP-Z lines replaced, the others unchanged. `union_test` 168 -> 264 sequences (the four new machines to and from the four originals; the 168 unchanged). Preset audit: JP-Z median -10.9 dBFS, spread 19.8 dB.

## Phase 2: GW-Z (2026-11-18)

- `firmware/src/eng_gwz.c`: Quantum GammaWave's WHEEL / VOICE / ADDTV as GW-Z's ORGAN / VOX / ADD models, by preset; every slot 0..127; ORGAN with a tone filter and a continuous ROTR speed; `engine_t.block` added (voice.c track_render). Engine memory: the model's per-part state and 8 voices.
- Image 443,488 B (+8.1 KB). Host CPU: GW-Z presets up to 2,453 instructions / sample for 8 voices (VOX 4), ~250 a voice; `worst8` unchanged (3,865). Static: `gw_render` 901 (4 divides: VOX's per-block coefficient work), `gw_block` 80.
- Goldens: the 50 GW-Z lines replaced, the others unchanged; `union_test`: only the GW-Z (6) switch lines re-recorded. Preset audit: GW-Z median -14.5 dBFS (on the library's -14.1), spread 21.8 dB.

## Phase 4: MICRO (2026-11-18) — all eight machines voiced

- `firmware/src/eng_micro.c`: two stepped 8-bit wavetable oscillators (16 own PPG-style tables, 64 waves each, no crossfade, no sample interpolation), EPOS sweep, OSC2 detune, GRIT (bits + hold), a 24 dB TPT SVF pair with KTR, a DC blocker. `eng_stub.c` removed.
- Image 460,836 B (+17 KB, 16 KB of it the tables; ~120 KB of the app area left). RAM unchanged (45,316 B).
- Host CPU per voice (heaviest preset, 8 voices, less idle): JUNO ~400 (cap 3), NANO ~510 (cap 1), GW-Z ~250, JP-Z ~240, CZ-Z ~190, MICRO ~180. `worst8` unchanged at 3,861 (JUNO + NANO). Static: `micro_render` 169, no divides.
- Preset audit, all 400 pass: level medians OB-Z -12.3, WAVE -14.3, NANO -15.2, JUNO -11.8, JP-Z -10.9, CZ-Z -16.9, GW-Z -14.5, MICRO -15.1 dBFS; 72 exact duplicates left, all the SLOT 33..50 placeholders of the four 0.2 machines.

## WAVE from the VOID WAVE V2 plugin (2026-11-19) — the "lean" upgrade, build v0.3-v2test5

- Source: the V2 plugin, `D:/VOID SYNTH/VoidWave` (git e280794); the reference tests now build its `Filter.cpp` (`VOIDWAVE_DIR`, default `../../VOID SYNTH/VoidWave`; `tools/void_ref/JuceHeader.h` gained `SmoothedValue`). Every case matches within 0.06 dB (levels) and 0.55 dB (harmonics), the drive cases included.
- `tools/gen_void_tables.py`: the frames normalised as V2's `normalize()` (DC out, RMS 0.35, peak at most 0.999); SQUARE's level per width in `VOID_SQ_GAIN`; SPECTRAL's 17 keyframes chosen again; `VOID_NCOL` (the noise colour).
- `eng_wave.c`: V2's drive shaper (not its 4x oversampling); FLT ENV on V2's law (63 = 4 octaves); PENV in E3 (was the hidden MIX), SUB in E6 (was OSC2), NOISE / COLOR / sub octave in P_FM2_ATK / SUS / DEC (a new NOISE page, WAVE only, after FLT ENV), OLVL (the oscillator's level, a preset's own) in P_FM3_ATK. SUB and NOISE at 0 run the old loops (8 specialised loops now: `void_render` static cost 8,579 -> 26,981, code, not per-sample cost).
- Presets: all 50 from the V2 factory set, `tools/wave_v2_presets.py` -> `presets/four/wave.py` (generated) and `docs/void_presets.md` (31 with nothing lost). WAVE categories ATMOS 10, LEAD 12, KEYS 14, BASS 14; the N_OLD rule no longer applies to WAVE. The 2026-10-20 bank is in git history.
- Host CPU: WAVE presets 1,284 .. 2,637 instructions / sample at the 6-voice cap (the old bank 1,436 .. 2,492); the heaviest (SUB ROLL, REESE DEEP: UNISON + SUB) 1.53 x 8 voices of OB-Z RAVE, inside the 1.75 x limit. Image 467,360 B (+6.5 KB on test4); RAM unchanged.
- Goldens: the 50 WAVE lines replaced, plus the two four-machine mixes (a WAVE part each) and the union_test lines; CPU baseline and target budget: only WAVE's entries. VOWEL's corner DC bound 1 % -> 2 % (V2's asymmetric fold through the symmetric clipper: 1.6-1.8 %).
- Levels (preset audit): WAVE median -18.4 dBFS (the library's -14.1), spread 26.7 dB, the FORMNT pads the quietest (-35.4): V2's own Phase B levels, carried by OLVL. To set in Phase 5 by ear.

## New preset banks for JP-Z, JUNO, CZ-Z; WAVE +4 dB and more basses (2026-11-19) — build v0.3-v2test6

- JP-Z: all 50 from Alan Marcero's JP-8000 / JP-8080 bank `jp80x0_rev_2`, with his permission (CREDITS.md; `presets/jp/`, `tools/jpz_alan_presets.py`, `docs/jpz_presets.md`): the 50 whose oscillators JP-Z plays. `eng_jpz.c` gained OSC2 PULSE (its width; DC-free) and TRI, OSC2 FINE, the JP's filter envelope (FLT ENV, now on JP-Z's pages too), its pitch envelope (to OSC1+2 or OSC2), OSC SHIFT and AMP LEVEL, in the retired operator ids, set per preset from `JPZ_PX` by `jpz_track_loaded`. Fixed: the SVF's floored `>> 13` integrated into DC at a cutoff near 30 Hz (1999 TRANCE: -879 -> -12); it rounds now. Categories LEAD 22, ATMOS 17, KEYS 3, BASS 8.
- JUNO: presets 33..50 (the SLOT placeholders) are 18 keys and leads from the Ultramaster KR-106's factory banks (Juno-60 and Juno-106; `tools/drift_kr106_presets.py`, real units from `tools/kr106_values.cpp` -> `presets/kr106/kr106_values.txt`, `docs/drift_presets.md`). `DRIFT_LX` carries their HPF, LFO (rate, delay, to pitch and filter) and octave switch (P_FM4_DEC); releases capped at 4 s (a voice must end). Categories BASS 12, LEAD 18, KEYS 20; the 32 seeds unchanged.
- CZ-Z: all 50 from the Casio CZ-230S's tones as CZ-101 SysEx (`tools/czz_cz230s_presets.py`, `docs/czz_presets.md`; Casio's factory data, used at the user's decision): line 1's 8-step DCW envelope exactly, the 8-step DCA as an ADSR, the vibrato as the LFO (`CZ_LX`), line 2's interval in semitones (slot 18: 64 + semitones; 0..4 still the old octaves). Lost: line 2's own envelopes, second waveforms, the DCO (pitch) envelopes. Categories KEYS 22, LEAD 13, ATMOS 11, BASS 4.
- WAVE: +4 dB after the clipper (`VOID_POST`: the clipper and filter unchanged); the four stabs swapped for V2's ACID TECHNO, SUB SAW LAYR, SUB STAB TEK, REESE WOBBLE (KEYS 10, BASS 18). VOWEL's corner DC bound 2 -> 2.5 % (the corner now reaches the master's limiter).
- Tests: `jpz_test.c` and `cz_test.c` pin their scenarios to the first voicing's TRANCE LEAD / CZ BASS / CZ BRASS (the banks changed under them); the WAVE scenario hashes re-recorded. Goldens, union, CPU and budget: only these four machines' entries (plus the two four-machine mixes and the switch sequences). All host tests pass.
- Levels (preset audit, dBFS median): WAVE -13.4 (was -18.4), JUNO -12.7, JP-Z -12.0, CZ-Z -15.6. Image 473,400 B; RAM unchanged.

## JP-Z bank: Roland factory + Alan Marcero (2026-11-20)

- JP-Z's 50: 21 of Roland's JP-8000 factory patches, the user's choice (singles S006 S007 S008 S010 S011 S028..S031 S073..S080 S096, performance parts P01U P12U P28L), read from the JP-8000 v1.05 firmware ROM (`../ROMS/jp8000_v1.05.bin`, not in the repo: single patches at 0x562B6, 160 bytes; performances at 0x5B2B6, 0x180 bytes, Upper +0x40, Lower +0xE0; bytes 0x00..0x49 are the SysEx patch layout, the rest internal: converted with VELOCITY off), and 29 of Alan Marcero's (18 leads, 4 atmos, 3 keys, 4 bass). `tools/jpz_presets.py` replaces `tools/jpz_alan_presets.py` (the same conversion). Categories LEAD 18, ATMOS 13, KEYS 10, BASS 9.
- Every JP-Z name is at most 10 characters (the home screen's large type); the other machines' names are unchanged (12).
- Goldens and the CPU baseline: only the JP-Z preset entries re-recorded. Roland's factory data: settle the licensing before the repo goes public (as CZ-Z).

## Scenes plan G.1: SONG leaves GLOBAL (2026-11-20)

- `d:\Switchblade\2026-11-20-scenes-and-performance.md` rev 6. GLO's only page is **GLOBAL** (`GR_SCENE`, a placeholder until G.4); the keyboard plays no notes there (`song.grid` 3: every key the screen's). The SONG page, its timeline, the A..D keys, TOOLS' DELETE ROW / CLEAR SONG, the header's song disc and section, and song playback are gone.
- `song_chain.c` stays in the tree, out of the build. `chain_busy()` is a stub (0) until its guards go. FOR4 unchanged: a save writes default chain bytes, a load still checks them, so every older project loads as before. Editor command 33 SONG keeps its reply shape, refuses every set / start (rc 1), op 3 still stops (`web/EDITOR_PROTOCOL.md`).
- Image 462,704 B (-10.7 KB); RAM .data+.bss 32,020 B (-13.3 KB: the song's four pattern sources, for the scenes' buffers).
- Tests retired with SONG: ui_test `test_chain`, `test_song_timeline`, `test_song_lanes`, `test_song_lanes_drawn`, `test_song_pictures`, `chain_screens` and the "while a song plays" checks; motion_test's song motion / locks; seq155 `cond_song` (a scene variant comes with G.2); persistence's pending-SONG and song-source checks; detail_test's song check; ui_render's 16 SONG screens (S_GLOBAL in their place) and its SONG band lint. editor_test's SONG test rewritten for the retired reply. Goldens unchanged (0 changed); all host tests pass.

## Scenes plan G.2: the scenes (2026-11-20)

- `firmware/src/scene.c` (included at the end of `project.c`): 16 slots, one bank for the device. A scene is a FOR4 image (`project_capture` + `proj_pack`: every parameter, engine, preset, the steps, the automation; mutes and transposes are parameters; the TRANCE GATE pattern in the unused chain bytes, row 15). Mirrored in `.pool` (16 x 3840 B + the PREV state + a decode buffer), read at power-on (`scene_boot`, main.c).
- Storage: `OBJ_SCENE0` .. +15 (types 10..25), A/B pairs at 0x9F000 .. 0xBEFFF (the retired user-sample space; a sector with no valid record reads as empty). A save stopped writes at once; playing, the mirror only (msg2 TO FLASH AT STOP), written at STOP by `scene_poll`.
- GLOBAL's keys (`ui_input.c global_keys`): a white key recalls; OCT+ (SHIFT) + a white key saves (empty at once, full after 1 s held); black 1..4 mute parts 1..4, 5 PREV (swaps with the state before the last recall), 7 NEXT (the next filled slot); 6 MUTATE is G.6. OCT+/- shift no octave on GLOBAL. LEDs: filled slots, sounding parts. The page shows the scene now / queued / count until G.4's grid.
- Playing, a recall is queued to the end of the longest track's loop (`seq.c scn_tick`, LEN x DIV): the tracks wait at their top while the main loop applies it, then start step 1 with the wait carried (in time with the clock; CONDITIONS from the scene's loop 1). The current slot cancels a queued one, another key replaces it, STOP applies it at once. `scn_tick_slow` is noinline: the audio ISR's static cost stays in budget (`tests/target_budget.py`).
- Image 465,820 B (+3.1 KB); RAM 32,100 B; pool 349,040 of 368,640 B (19.6 KB spare, floor 8 KB).
- Tests: ui_test `test_scenes` (keys silent, save / recall exact, PREV, the 1 s hold, mutes, NEXT, the loop-end switch in time, cancel / replace / STOP, save while playing); persistence_test `scenes_test` (flash at once / at STOP, power-on read back, old bytes read empty); storage_test (the scenes' sectors apart from every other object). All host tests pass; goldens unchanged.

## Scenes plan G.3: channel 16 (2026-11-20)

- `midi_control.c midi_event`: on channel 16, before ROUT's block filter, a Program Change selects scene PC mod 16 at once (an Elektron's PROG CH SEND on CH 16: A01..A16, later banks wrapping; playing, the next block, every track from step 1), CC 85 a scene (mod 16) as a GLOBAL key (playing: at the loop's end), CC 86 the MORPH amount (kept for G.6). Only these three: channel 16's notes and its other CCs go on as ROUT says (CH13-16 / TRACK: part 4 still plays there), a narrower take than rev 6's "channel 16 taken". MENU > MIDI > PC IN OFF ignores the scenes' PC and CC 85 too.
- Tests: midi_control_test `scenes_midi_test` (PC mod 16, CC 85, CC 86, channel 1's PC still a sound, CH13-16 notes / CC 102 still part 4's, PC IN OFF, playing: at once from step 1).

## Scenes plan G.4-G.6: the GLOBAL screen, the new effects, MORPH / MUTATE (2026-11-21, branch v2-rackui)

- G.4 (`ui_global.c`, 7fa7d24): GLOBAL in the rack style (the slots, a status line, the effect chips, the rack's knob panel via `ui_rack.c rk_panel`). Knobs: MORPH, FILTER, THROW, AMOUNT (`perform.c perf_amount`, per effect).
- G.5 (`perform.c`): PF_GLCH PF_BILD PF_DOWN PF_GATE PF_PUMP PF_RAND PF_CRSH (codes 16..22 in the key map), the new default map (every white key). GLITCH: `BM_GLCH`, the loop buffer recorded always, a move a 1/16. BUILD / DOWNLIFTER: the OCT shifter with a ratio and a wet share following their bar (`pf.hdyn`). GATE / PUMP: `perf_gain` after CRUSH (attenuations `pf.ga` / `pf.pa`: a zeroed state is idle). RANDOMISE: `perf_rand` writes `voice.c perf_rnd` (cutoff, shape) a 1/16. AMOUNT also sets the buffer effects' level, the LPF / HPF sweep, ECHO THROW's feedback (0.5-0.9, `pf.efb`), REV THROW's level. `perf_buf` is noinline (perf_block's static cost 836 -> 347). Host cost: the heaviest stack (GLITCH LPF HPF CRUSH GATE PUMP ECHO) +453 instructions a sample (~7.7 % device estimate; the old heaviest +318).
- G.6 (`scene.c`): MORPH (`scn_morph_poll`: the base kept at leaving 0, the target decoded once; same machine: knobs and LEVEL glide; another machine: swapped at 64, level dipping), MUTATE (CUT RES ENV +-1/8 of their range, PREV undoes), latched effects saved per scene (chain row 14) and restored on recall. GATE's pattern: `perf_gpat` (the scene's), SHIFT + KNOB 4 steps `GATE_PAT`'s 16; the default fixed to x.xx x.x. xx.x x.xx (0xDB5D; scenes saved by v0.3 hold 0xB6DB).
- Tests: perform_test `test_g5` (each effect on / off bit for bit / no click; GATE, PUMP, GLITCH, RANDOMISE, BUILD / DOWNLIFTER specifics; the heaviest stack's cost), the key-map tests for the new map; ui_test `test_scenes_g6` (MUTATE, latched effects, MORPH target, MORPH glide / swap / back to the base) and the FX layer tests for the new map (OCT UP / DN through the user's map). ui_test: the same 97 rack-UI failures as before (none new).


## GLOBAL controls rev 7: effects on the keys, scenes on KNOB 1 (2026-11-22, branch v2-rackui)

- Plan `d:\Switchblade\2026-11-22-global-controls.md` (rev 7, replaces rev 6's controls). OCT+ is no longer SHIFT on GLOBAL; GLO is the modifier there.
- White keys (`seq.c kb_global`, `ui_input.c global_keys`): each the effect of the FX key map, silent. A tap (< 250 ms) latches / un-latches it, a hold plays it while held (`perform.c perf_hold`, whatever FX LATCH says). On GLOBAL every effect, latched or held, starts on the next 1/16 (`perf_qall`); a latched one kept on stays on through the boundary (`pf.lprev`).
- Black keys: 1..4 mute parts 1..4, 5 PREV, 6 MUTATE, 7 NEXT, 8 FILL while held (`gl_fill` -> `seq_fill`), 9 RESTART (stopped: PLAY), 10 RANDOM (queues another filled slot), 11 GLIDE on / off (lit).
- KNOB 1 moves a highlight over the 16 slots (`scene.c scene_hl_move`): stopped, the slot loads once the knob is still 300 ms (no load passing over); playing, it is queued to the longest track's loop end, back on the scene now cancels the queue; GLO + KNOB 1 jumps at once. An empty highlighted slot says SAVE HERE. KNOB 2 FILTER, KNOB 3 THROW, KNOB 4 AMOUNT (GLO + KNOB 4, GATE on: GATE's 16 patterns). PRESETS is MORPH toward the highlight.
- GLO + SAVE saves into the highlight (an empty slot at once; a full one with SAVE held 1 s, the slot filling as it counts; let go early: nothing). A GLO tap on GLOBAL turns every effect and both macros off (no layer opens; a double tap still locks it). GLO + SELECT the tempo. GLO + PLAY scene song: from the highlight, each scene its loops (ALGORITHM, x1..x16, kept in row 14 slot 2 of its record, `scn_set_loops` rehashes it), then the next filled slot on its loop end, wrapping; STOP ends it. GLIDE on: the MORPH glides to the queued scene over the loop.
- Latched effects are stored per scene as key bits (row 14 slots 0..1, slot 2 the loops) and mapped back through the key map.
- Screen (`ui_global.c`): the highlight a chrome frame, the queued slot's progress bar (scene song: the run), the loops in the corner (X2..), the status line SONG nn l/n and GLIDE, KNOB 1's arc the highlight.
- Image 506,728 B; RAM 33,604 B; pool 353,424 of 368,640 B. target_budget in budget (perf_block 347 of 836).
- Tests: ui_test `test_scenes_r7` (15 checks: tap / hold, 1/16 quantise, GLO tap, GLO + SELECT, saves empty / full / early let-go, the 300 ms load, PREV, black keys, the queued switch on the loop end, cancel, jump, loops, scene song x2 x1 x3 on loop ends, MORPH, MUTATE, RANDOM) replaces `test_scenes` and `test_scenes_g6`; the GLO-layer tests skip GLOBAL. ui_test: the same 97 rack-UI failures as before (none new).


## PRO-5 plan P0 + P1: JUNO from SRAM; GW-Z out, PRO-5 in at engine 6 (2026-11-29, branch v2-rackui)

- Plan `d:\Switchblade\2026-11-29-pro5-engine.md` (rev 2): Melodee's Prophet-5 engine (Kerem Kilic / Ellic Studio, GPL-3.0-only) replaces GW-Z; 50 of Sequential's Prophet-5/10 v1.03 factory programs. Decisions: engine id 6 reused (a v0.3 project's GW-Z part loads as PRO-5 preset n), Sequential's data attributed and its `.syx` kept out of the repo, curated controls, 5 voices until device PERF.
- **P0** (`dsp.c DSP_HOT`): a machine's render loop in `.ram_text` (SRAM), as `dsp_chorus.c chorus_run` already was. JUNO's `drift_render` moved: 7,192 B, the same instructions (target cost 40,029 unchanged); every helper it reaches forced inline (`fastmath.h` fm_fabsf floorf exp2_nf expf sin_pi tanf sin_turns sqrtf rsqrtf; all of `dsp_va.c`'s ladder; `eng_drift.c`'s, plus `drift_iclamp`), since a call out of `.ram_text` is beyond the 23-bit range (the linker refuses it; `build.py` refuses any call there). `.ram_text` 1,085 -> 2,964 instructions (10.6 KB of 24 KB). WAVE's `void_render` (11.7 KB, two calls out) stays in XIP: the room is kept for PRO-5. Device A/B of a JUNO part: to do (not flashed).
- **P1**: `eng_gwz.c`, `tests/gwz_test.c`, `presets/four/gwz.py` removed. `ENGI_PRO5` 6, `eng_pro5.c`: the machine contract and a placeholder voice (a BLEP saw, two SVF stages) until P2. `P5_BASE` = `P_RSV_LN + 2` (GW-Z's model slot) holds the factory program, set by `pro5_track_loaded` (ui.c apply_preset_to, hostsim). EDIT: MIX TUNB PW PMOD | CUT RES LFO VINT, all offsets on the program (`F_BIPCT`, TUNB `F_SEMI` +-24); HOME K1..K4 CUT RES ENV (P_ED_FLT, the contract's) VINTAGE. `presets/four/pro5.py`: the 50 names (10 characters at most) and categories (KEYS 11, BRASS 2, LEAD 12, STRINGS 6, ATMOS 7, BASS 12); values placeholders until P3. Palette, trim, rack plate / glow (walnut, red LEDs), rack icon, big-knob label VINTAGE.
- Image 506,672 -> 499,240 B (-7.4 KB); RAM 33,588 B; pool 353,424 of 368,640 B (unchanged).
- Goldens: GW-Z's 50 lines replaced by PRO-5's 50 (the placeholder), every other render unchanged; `union_golden.txt` only the 48 sequences with engine 6; `cpu_baseline.txt` and `target_budget.txt` only GW-Z's entries out and PRO-5's in (gw_render, gw_block -> pro5_render 148), every other entry kept as it was.
- Test fixes found on the way: `midi_control_test` CC74 end-to-end sent the V2 four on channels 5..8, which ROUT CH1-4 ignores (they passed on the value the part's earlier machine had left); now the track's channel. `ui_test screen_on_palette` now lists the machines' rack colours (`RK_PLATE`, `RK_GLOW`): OB-Z's glow on SCL's pages had passed only as a blend of JP-Z's theme and GW-Z's text. That also fixes two of the 97 known rack-UI failures; one new: "a two-figure value" on the big page (the page does not open on v2-rackui, one of the known failures), which PRO-5's bipolar K4 now hits as MICRO's did. ui_test: 96 failures, the known rack-UI ones.


## PRO-5 plan P2: Melodee's Prophet-5 engine ported (2026-11-30, branch v2-rackui)

- `eng_pro5.c`: Melodee's PROPHET (Kerem Kilic, GPL-3.0-only) line for line where it is the sound: BLEP oscillators, B's triangle / Lo-Freq / keyboard-off, fractional hard sync, SSI and Curtis four-poles, audio-rate exponential Poly-Mod, the wheel LFO, the native envelopes, Vintage, glide, the coupling capacitor. Adapted: the program from `PRO5_RAW` (P5_BASE), the eight EDIT slots and ENV (P_ED_FLT) as offsets on it, the amp ADSR from the ENV page; the envelopes tick in `.amp` (ownenv) with velocity and the level mismatch, voice.c's ramp the a0 -> a1 interpolation; voice.c's ENV -> cutoff term taken back out; the coupling capacitor per voice (linear: the same); state for all 8 slots in the part's engine memory; `p5_samples` in SRAM (DSP_HOT), `P5_TPT_G` `P5_TANH` `P5_EXP2` in RAM (`.data.p5`). Not ported: dual core, batch, 2x, the native store, SysEx, native bend, the MIDI release override.
- `tools/gen_pro5_tables.py` (Melodee's curves), `tools/pro5_presets.py` (Sequential's v1.03 `.syx`, SHA-256 checked, from melodee-main; not in the repo) -> `presets/four/pro5.py`: each preset's 57 native bytes, its amp ADSR (REL 16 with the program's RELEASE off). `four_presets.py` emits `PRO5_RAW`. Voice assignment from the program (UNISON / POLY, LOW / LAST, detune, REUSE).
- `tests/pro5_test.c` (20 checks): Melodee's calibration points (LFO rate curve within 60 cents, vibrato depth within 15 %, It's a Prophet 5: 3.35 Hz, +-7.9 cents: Melodee renders the same), both filters bounded and distinct, self-oscillation, every preset sounding / bounded / no DC / freed, each offset moving the sound, determinism, unison.
- `regress.c FREE_CAP_S` 12 -> 16 s: the Prophet's release is a time constant; Sequential's release 105 (UNI GLIDE, SOFT SWELL) reaches -60 dB after ~14 s. No other render changed.
- Image 517,772 B (+18.5 KB: code, tables and their RAM copies, the 50 programs); RAM 40,260 B (+6.7 KB: the three tables); pool unchanged; `.ram_text` 4,015 instructions (p5_samples ~1,050, no calls).
- Host CPU: PRO-5 is now the dearest machine: FAT POLY 649 instructions a voice (JUNO 398); `worst8` 3,863 -> 5,938 (PRO-5 x5 + x1 x3). Not over any budget; the device PERF decides the cap (plan D4: 5 / 4 / 3). The 50 at C4: RMS 1,110 .. 11,073 (levelling is P3).
- Goldens: PRO-5's 50 renders and the 48 engine-6 union lines re-recorded; cpu_baseline / target_budget: only PRO-5's entries (`p5_samples` 8,794). ui_test: 96, the known rack-UI failures.
- Device test build `v0.3-pro5test1` (FM-1_9403), site `build/pro5test1-site`.
- After the user's audition of `v0.3-pro5test1` (2026-11-30): 11 presets swapped for others of Sequential's bank (out: ANTIQ BELL, BLOW BLOW, DIRTY LEAD, CARS STRNG, END CREDIT, VOCAL PAD, FUNK BASS, BULL HORNS, FIFTHS, BASS STACK, RAVECAVE; in: LESLIED, MUTED CLAV, NAIVE MEL, CLARINET, SOFT BRASS, HI STRINGS, PWM PAD, ORGONON, BASSMENT, HOUSE MOVR, J3 808). The bank has no more bass programs: KEYS 12, BRASS 3, LEAD 11, STRINGS 6, ATMOS 7, BASS 11.
- Level trims (`PRO5_TRIM`, half dB, `tools/pro5_presets.py TRIM`): the unison stacks (5 voices, some coherent) sat 13..18 dB over the bank's median and drove the master limiter (the "distorted" ones); each preset's loudest ~93 ms of C4 at LEVEL 30 now within ~2 dB of the median. Device build `v0.3-pro5test2`, site `build/pro5test2-site`. Host worst8 5,983.


## PRO-5 plan P3 + P4: levels against the library, the audition, the FLT ENV page, the rack look (2026-12-01, branch v2-rackui)

- P3: the preset audit (`preset_audit_test --levels`, `tools/gen_preset_levels.py`): PRO-5's median -14.3 dBFS is the library's target; its spread 11.5 dB the smallest of the eight. The six it still flagged (LESLIED MUTED CLAV PWM PAD SYNC II TUMESCENT HI STRINGS, 4.5..9 dB low at LEVEL 100) raised by the audit's corrections (`TRIM`; range now +-24 dB). The audition (`build/host/audition build/audition`, `tools/audition_index.py`): PRO-5 0 of 50 flagged. The plan's 3.4 table regenerated from `presets/four/pro5.py`.
- P4: the FLT ENV page for PRO-5 (`ui.c page_visible`): `pro5_track_loaded` writes the program's filter ADSR to P_FM1_ATK..REL (REL 16 with RELEASE off), the engine reads them (every preset sounds as before: goldens unchanged but the six trims). The trim: a walnut band along the header's top and under EDIT's header (the Prophet's cheeks; `ui_trim.c TRIM_PRO5`), the rule under the header.
- Tests: pro5_test + FLT ENV (each preset writes its program's envelope; DEC moves the sound); ui_test's page-visibility check names PRO-5. ui_test: 96, the known rack-UI failures. Goldens: the six re-trimmed PRO-5 renders and the engine-6 union lines; cpu_baseline: PRO-5's.
- Image 518,152 B. Device build `v0.3-pro5test3`, site `build/pro5test3-site`.


## Switch Blade 2.0 (2026-12-01, branch v2-rackui, tag v2.0)

- Release `--release 2.0`: identity FM-1_9420, version v2.0, `switchblade-2.0.fwsc`; notes `docs/RELEASE_2.0.md`. PRO-5's voice cap stays 5 (the user's device test: 5-note chords hold with four machines playing).
- PRO-5 in pink (the user's: its walnut / red read as JUNO's red): palette PRO-5 bg (12,9,11) surf (30,22,27) text (240,232,236) theme (240,110,175) accent (255,196,226) (gen_ui_palettes.py contrast rules pass); rack plate (176,56,120), glow (255,160,214); the trim bands (240,110,175).
- Knobs (the user's: 0..full took 6 turns, 4 wanted; then "all parameter knobs"): `ui_input.c wide_steps` after KNOB ACCEL's multiplier (`accel_m`, unchanged): a wide value (range > 64) moves 3 steps every 2 detents, the half step carried per knob and dropped on a reversal or after 150 ms (WIDE_REST): a lone click is one step, every value reachable. Narrow values and lists: one step a detent (#23).
- Licensing: the vendor factory data (Roland, Casio, Sequential) ships with attribution, the user's decision (CLAUDE.md rule 3, LICENSING.md).
- Tests: ui_test's expectations of a wide value moved to the new law (`wide(n)`, `knob_rest()`); the KNOB ACCEL multiplier tests call `accel_m`; MIXER LEVEL 8 detents: 30 with ACCEL (12 without). ui_test: 96, the known rack-UI failures.
- Also for the knob law: motion_test, step15_test, detail_test, seq155_test, ui155_test, v156_test, midi_control_test (they include ui_test.c): expectations of wide values in `wide(n)`; detail / seq155's `kt()` (a slow hand) now from rest. DETAIL's step conditions past 100 % stay one a detent (a list). `cpu_baseline.txt cpu/mix/worst8` 3,863 -> 5,987: PRO-5 x5 is the dearest mix (the user's device test holds it).
- Release build `build/release-2.0/` (switchblade-2.0.fwsc, 610,177 B, SHA256SUMS, the licences, RELEASE_2.0.md), site `build/v2.0-site`. Host suite: all pass but ui_test's 96 known rack-UI checks.


## Plan 2026-12-03 Phase 1: every preset name fits HOME's large type (2026-12-03, branch v2-rackui)

- Plan `D:\Switchblade\2026-12-03-switchblade-names-tempo-glitch-bars.md`. The selected part's 2U unit draws the name in `AF_DL` only if it fits 158 px (`ui_rack.c`), else in the 1U size. 81 factory names were over 10 characters; the width gate then found 58 more of 10 or fewer (JP-Z's included) that were 159..173 px. The user chose shorter names over tighter spacing.
- **The gate:** `tests/ui_test.c test_name_fit`: every factory name `text_w(&AF_DL) <= 158` and at most 10 characters (all 400 pass, the widest JUNO CHASE at 158). It reports the 1U units' cut too (AF_D in 109 px: none). The authoring rule, 10 characters, is `tools/four_presets.py NAME_MAX` (was 12) and the generators' own checks: `wave_v2_presets.py` and `drift_kr106_presets.py` fail on a PICK name over 10; `czz_cz230s_presets.py` no longer cuts at 12 (a `FIT` table for tones whose CZ name passes `SHORT` unchanged; a picked tone over 10 fails); `jpz_presets.py` already refused over 10. A name that is 10 characters but too wide is caught by the ui_test gate.
- **115 renames, by hand** (sound unchanged; PRO-5's level trims keyed by name follow theirs):
  - OB-Z (4): ROYAL HORNS → ROYAL HRN, SOLO TRUMPET → SOLO TRPT, MELLOW BONE → MELLO TBN, SYNTH BRASS → SYN BRASS
  - WAVE (35): SUPRSAW WARM → SSAW WRM, SUPRSAW RAVE → SSAW RAVE, SUPRSAW SMTH → SSAW SMTH, SUPRSAW BRTH → SSAW BRTH, SUPRSAW DARK → SSAW DARK, FORMNT CHOIR → FMT CHOIR, FORMNT DIST → FMT DIST, FORMNT DRONE → FMT DRONE, FORMNT SPACE → FMT SPACE, FORMNT VOWEL → FMT VOWEL, ACID RUBBER → ACID RUBR, ACID SCREECH → SCREECH, HOLLOW SWELL → HOLLO SWL, JUNO CHASER → JUNO CHASE, SOOTHNG SINE → SOOTH SINE, THERAMIN AIR → THRMN AIR, THERAMIN THK → THRMN THK, UNDERWTR GLW → UNDERWTR, DEEP HSE KEY → DEEP HOUSE, FULL ON SNAP → FULLON SNP, GARAGE SKIP → UKG SKIP, HOUSE SNAP → HOUSE SNP, LO FI PLUCK → LOFI PLUCK, PROG PLUCK → PROG PLCK, PSY RUBBER → PSY RUBBR, ACID SQUELCH → ACID SQLCH, SUB NZ PUNCH → SUB PUNCH, PLUCK BASS → PLUCK BS, HOOVER CLSC → HOOVER OG, HOOVER HARD → HOOVR HRD, REESE DRKSD → DARK REESE, ACID TECHNO → ACID TECH, SUB SAW LAYR → SUB LAYER, SUB STAB TEK → TEK STAB, REESE WOBBLE → REESE WOB
  - JUNO (16): DEEP RUMBLE → DEEP RMBL, FAT SAW BASS → FAT SAW BS, ANALOG ACID → ANLG ACID, SYNC SCREAM → SYNC SCRM, BRIGHT LEAD → BRITE LEAD, WARM PAD KEY → PAD KEYS, ANALOG BELL → ANLG BELL, DRIFT CHORDS → DRIFT CHRD, STRING KEYS → STRNG KEYS, CHIME PIANO → CHIME PNO, FLAMENCO GTR → FLAMENCO, NYLON GUITAR → NYLON GTR, BRIGHT PLUCK → BRITE PLCK, HAMMER LEAD → HAMMER LD, SOLO TRUMPET → SOLO TRPT, PICCOLO TRMP → PICCOLO TP
  - JP-Z (11): SAW LEGND1 → LEGEND 1, SAW LEGND6 → LEGEND 6, SAW LEGND8 → LEGEND 8, TRANCY ARP → TRNCY ARP, 70S SPRSAW → 70S SSAW, DOUBLETREE → DOUBLTREE, PUNCHY 7TH → PUNCH 7TH, WHATS THAT → WHATS THT, STR MACHIN → STR MACHN, BREAD+BUTR → BREAD+BTR, MOOGTASTIC → MOOGTASTC
  - CZ-Z (31): BRASS ENS 1 → BRASS EN 1, BRASS ENS 2 → BRASS EN 2, BRASS ENS 3 → BRASS EN 3, FUNKY HORN → FUNKY HRN, BLUES HARP → BLUES HRP, SHAKUHACHI → SHAKUHAC, MEOW ATTACK → MEOW ATTK, SYMPHONIC 3 → SYMPHNY 3, SYNTH ENS 1 → SYN ENS 1, MARS SOUND → MARS SND, SWEET STRNGS → SWEET STR, LIGHT ATTACK → LIGHT ATTK, FEMALE CHOIR → FEM CHOIR, MALE CHORUS → MALE CHOR, SPACE VOX 2 → SPACE VOX2, SYNTH HARP → SYN HARP, METAL SOUND → METAL SND, JAZZ ORGAN 1 → JAZZ ORG 1, PIPE ORGAN 2 → PIPE ORG 2, PEARL DROP → PEARL DRP, HONKY TONK → HONKY TNK, METAL HONKY → METL HONK, DOUBLE ATTCK → DBL ATTACK, SYNTH CELSTA → SYN CELSTA, SYNTH VIB 1 → SYN VIB 1, SYNTH VIB 2 → SYN VIB 2, SYNTH VIB 3 → SYN VIB 3, ACO GUITAR 2 → ACO GTR 2, SEMIACO GTR → SEMIAC GTR, ELEC BASS 1 → ELEC BS 1, ELEC BASS 2 → ELEC BS 2
  - PRO-5 (6): PULSEPLUCK → PULSE PLK, MUTED CLAV → MUTE CLAV, MORSE LEAD → MORSE LD, SYNCHROTRL → SYNCHROTR, 80S HORROR → 80 HORROR, HOUSE MOVR → HSE MOVER
  - MICRO (12): STRING WAVE → STR WAVE, FORMANT AIR → FORMNT AIR, PARTIAL SEA → PARTL SEA, HOLLOW KEYS → HOLLO KEYS, SYNC SCREAM → SYNC SCRM, FORMANT LEAD → FORMNT LD, HOLLOW PAD → HOLLO PAD, ORGAN HAZE → ORGN HAZE, SLOW UPPER → SLOW UPPR, WARM WAVES → WARM WAVE, COLD CHOIR → COLD CHOR, ORGAN BASS → ORGAN BS
- **USER presets:** NAME holds 10 characters for a USER preset (`ui_name.c NM_USER_LEN`, the count shows /10, the field 10 cells), 12 for a project. An older USER preset with a longer name still loads and shows in the 1U size (the plan's default); typing into it says NAME FULL, deleting works.
- Docs: `docs/void_presets.md`, `czz_presets.md`, `drift_presets.md`, `jpz_presets.md` tables. Tests that find presets by name follow (`dist_test.c`, `regress.c` FAT SAW BS; comments in `drift_test.c`, `ui_render.c`). ui_test's NAME walk-through types to 10 (USER).


## Plan 2026-12-03 Phase 2: the tempo on OCT+ held + KNOB 1 (2026-12-03, branch v2-rackui)

- `ui_input.c oct_tempo`: while OCT+ is held, KNOB 1 turns `song.g[G_BPM]` by GLO + SELECT's law (`accel(EN_K1, s, 200)`, 40..240) and lights the header's BPM (`ui.bpm_t`). The turn is consumed: no page edit, no motion, no lock. A hold that turned it sets `OM_TEMPO`, so OCT+'s release takes no octave (as PRESETS' machine switch, `OM_SWITCHED`); a tap still takes one.
- Where: every screen whose knobs reach the page loop: HOME, the value pages, EDIT, STEP, GLOBAL (OCT+ does nothing else there; KNOB 1 alone stays the scene highlight). Not where OCT+ answers on release (a dialog, an action page, a SET layer, MIDI LEARN); the menu and NAME return before the knobs.
- Precedence (each wins): FX or another layer held (KNOB 1 is the layer's: FX's FILTER macro), LFO held (MOMENTARY: OCT+ is KEEP), a step held on STEP (KNOB 1 is its lock). External clock: nothing changes, `TEMPO: CLK IS EXT`.
- GLO + SELECT and CLOCK's KNOB 1 still set the tempo (the user: keep GLO + SELECT).
- HOME's hint (MENU > SYSTEM > HELP): `[OCT+]K1 TEMPO [HOME]HOLD: MENU`, in place of `[PRESETS]SOUND` (three do not fit the row: 295 px of 224).
- Tests: `ui_test test_oct_tempo` (14 checks): a step and BPM lit, HOME's KNOB 1 untouched; no octave after a turn, an octave after a tap; acceleration equal to GLO + SELECT's for the same 12 detents; 40 / 240; external clock; FILTER (no track parameter moved), STEP, GLOBAL (highlight unchanged, KNOB 1 alone still moves it); FX, LFO (MOMENTARY) and a held step each keep KNOB 1. ui_test: 96, the known rack-UI failures.
- Device build `2.1-test1` (Phases 1 + 2; the plan's "v0.4-test1", renamed: the v0.4-test builds of November exist and 2.0 shipped): `--release 2.1-test1`, identity FM-1_9421, site `build/2.1-test1-site`, checklist `docs/V2_DEVICE_TEST.md` section 7. Image 518,212 B (2.0: 518,152); RAM 40,292 B; pool 353,424 of 368,640 B (unchanged). Host suite: all pass but ui_test's 96 known rack-UI checks and `text_spacing_test.py`'s KeyError 'D' (it has no limit for the rack's D faces; it was there before this plan). Goldens: 0 changed.


## Plan 2026-12-03 Phase 3: GLITCH in time, its sweet spot in the middle of the knob (2026-12-04, branch v2-rackui)

- **Why it drifted** (read from the code first, as the plan asks): GLITCH kept its own 1/16 count, `pf.ph % (beat_samples() >> 2)`, advanced by real-time samples. (1) Under an external clock the sequencer advances by the clock's samples (`seq_n`) and `midi_beat_samples` is re-measured every block, so the 1/16 GLITCH computed jumped from block to block and its grid wandered against the steps (the Syntakt case). (2) A tempo change made `ph % P` a new phase at once (now also on OCT+ + KNOB 1). (3) The sound: each move replayed the step *before* the tick: the last 1/32 or 1/64 of it, the whole of it reversed, or slowed. At a low AMOUNT a few steps changed and the groove held; at a high AMOUNT nearly every step did, so the hits left the beat although every move began on it. That is the drift the user heard as the knob went up.
- **The grid:** `seq.c click_tick` records each block's start on the sequencer's own 1/16 grid (`clk_blk_pos`, `clk_blk_step`, the sequencer samples it advanced, `clk_bar`); `perform.c perf_glitch_plan` (noinline, once a block) finds the 1/16 or 1/32 tick in the block from it, scaled to the block's real samples under an external clock, and plans its move. Stopped, GLITCH keeps its own grid from the transport's last start. A tick falling on the next block's first sample is kept (the countdown runs into that block; without it every step ending on a block boundary was lost: at 120 BPM the beats). `perf_glitch` plays the move a sample at a time.
- **The knob:** AMOUNT 0..100 is bipolar; 48..52 is the centre, MID. GLOBAL's status line shows `AMT GLCH MID / SUBTLE n / HARD n` and KNOB 4's arc starts from the centre for GLITCH. The default (50) is the centre. AMOUNT is kept per session (not in scenes or projects), so there is nothing to migrate.
  - **Centre:** the four moves of before, as they were (a 1/32 or 1/64 repeat of what came just before, the 1/16 before reversed, the 1/16 before at half speed, a 1/32 of silence; 25 % each) on one 1/16 in five (`GL_MID` 200 per mille), the sound of the old low settings.
  - **Subtle (left):** fewer moves (the centre's chance x (1 - t)^2), the moves other than repeats fading out, a 1/8 stutter (the 1/16 from the tick caught, then again) fading in, softer edges (the ramp x2, then x4), less of it (down to 0.6). The fill: the last beat of every 4th bar (`clk_bar & 3 == 3`); at 0 its last 1/8 always stutters. That is the only place moves happen at 0.
  - **Hard (right):** more moves (every 1/16 at 100), ratchets of the 1/16 caught **on its own beat** (slices 1/32, 1/32T, 1/64: the hit stays where it was), gate chops (every other slice of 1/64 or 1/128 silent, the first sounding), a tape stop over the bar's last 1/16; from 75, half-length moves, and the 1/32 after them gets a move of its own (a ratchet or a chop). Reverse and half speed thin out as it rises.
  - Every length is a division of the 1/16 (2, 1, 1/2; slices 1/2, 1/3, 1/4, 1/8). No random lengths.
  - **A pattern a bar** (the user's choice over chaos): each step's move is a hash of AMOUNT and the step of the bar (`gl_hash`), so a setting held repeats bar to bar (the subtle side's fill every 4 bars) and any turn of the knob is a new pattern.
  - Low tempo: a move that would read back further than the loop holds (below ~41 BPM) becomes a repeat; a 1/8 stutter starts only on even steps (never over a bar's end).
- Tests: `tests/glitch_test.c` (new, in run_tests.sh), through the real block (`mix_block`: events_block, perf_begin, perf_block): at 90 / 120 / 140 / 174 BPM internal and 120 / 174 on a 24 ppq external MIDI clock, AMOUNT 0 / 25 / 50 / 75 / 100, every move within a block of the sequencer's step (worst 32 samples internal, 85 external, for a 1/32 tick placed between two steps' blocks) and every length a division; a tempo change mid-bar; the same pattern every bar at 60 and at 70, and the two differ; AMOUNT 0 only on the last beat and only repeats; 50 only the four old moves, on fewer than half the steps; 100 a move on every 1/16 and the 1/32s; bounded. `perform_test`: GLITCH at AMOUNT 0 now plays the first three beats of each bar bit for bit (it was all of it: AMOUNT 0 was off); the rest unchanged. ui_test: GLOBAL's GLITCH readout.
- Not done from the plan: the centre is not bit-identical to the old low setting (it plays the same moves at the same rate, but on the corrected grid and in a repeating pattern, not a fresh random draw each 1/16); there is no recorded reference to match. The device test decides whether the centre and the two sides feel right; `GL_MID` and the side curves are the knobs to tune.
- Image 520,124 B (+1,912); RAM 40,340 B (+48); pool unchanged. Host: G.5's heaviest stack (GLITCH at 100 with LPF HPF CRUSH GATE PUMP ECHO) +465 instructions a sample over idle (~7.9 % on the device, under perform_test's 8 % gate; it was +453); `target_budget` unchanged (`perf_glitch_plan` is a block's work, outside the loops). Goldens: 0 changed. Host suite: all pass but ui_test's 96 known rack-UI checks and `text_spacing_test.py`'s KeyError 'D' (both there before). Device build `2.1-test2` (FM-1_9421), site `build/2.1-test2-site`, checklist `docs/V2_DEVICE_TEST.md` section 8.


## Plan 2026-12-03 Phase 4: the sequencer in BARS, 4 per scene (2026-12-04, branch v2-rackui)

- The user's answers: BARS per scene (all four parts share it), the bar copied over new bars when lengthening, BARS values that do not fit dimmed (not DIV limited), free LEN out of the UI.
- `ui.c` BARS: `ui_bars` 1..4 (4 at power-on). Each part's LEN is BARS bars at its own DIV (`bars_len`: 1/4 4 a bar, 1/8 8, 1/16 16, 1/32 32, 8T 12, 16T 24, 1/2 2, 1/1 1, 2BAR / 4BAR a step per 2 / 4 bars), at most NSTEP 64 (`bars_fit_len`: 1/32 and 16T stop at 2 bars). `bars_fit` sets a part's LEN and, when every new step is empty, copies its old loop over them (a 1-bar loop made 4 still plays); shortening keeps the steps past the end, as LEN did. Its automation and locks are not copied (the steps only).
- **Nothing in a format changed.** The plan proposed a stored global `G_BARS`; it is not needed: a part's LEN is already in every project and scene (FOR4 3,840 B unchanged), so `ui_bars` is worked out from the parts on each load (`bars_from_tracks`: the longest whole number of bars; 4 if none is). A LEN that is no whole number of bars (an older project's 12) plays as it was until BARS is turned. (Scenes never restored globals: `scn_apply` loads the parts; the scene's bars come with them.) Scene recall and its switch point are unchanged (`scn_tick`: LEN x DIV, now BARS bars).
- **The PATTERN layer** (SEQ held): KNOB 1 is BARS (a detent a bar, every part; "STOP TO EDIT" while the old song chain runs); its card shows BARS, dim where this part plays fewer (its DIV), or its steps ("12 ST", dim) when its LEN is not whole bars. KNOB 2 DIV as ever, and a part in whole bars keeps BARS at the new DIV (1/16 x 4 bars -> 1/8: 32 steps). OCT- puts back BARS, every part's LEN and the copies made since the layer opened (the copies only ever went into empty steps, so a mask a part is enough: no snapshot of the other parts). Its hint: `[K1]BARS [K3]SWING [K4]GATE`. LEN is in no other UI; SEQ TOOLS' DOUBLE / HALF still change one part's LEN (shown as its steps if no longer whole bars).
- Loads: power-on: every part 4 bars, its default 16-step pattern four times (it sounds as before). PHRASES (factory or a user preset's): a whole bar fitted to BARS, repeated; a user preset's 12 steps stay 12.
- Tests: `ui_test test_bars` (8 checks): the LEN table at every DIV and BARS; dim; power-on; KNOB 1 1 -> 4 over all parts (1/32: 2 bars), back to 2 keeping steps, OCT- putting back everything; no copy over steps of its own; projects with LENs 16 / 12 / 64 load unchanged with BARS 4, then 1. Changed: the PHRASES loads (`steps_are`: the phrase repeated over BARS), U06's load, the PATTERN put-back (KNOB 1 BARS). `ui_power_on` mirrors felucca_init's 4 bars. hostsim's `host_tracks_init` (the goldens' tracks) is unchanged.
- Image 521,260 B (+1,136); RAM 40,372 B (+32); pool unchanged. Goldens: 0 changed. Host suite: all pass but ui_test's 96 known rack-UI checks and `text_spacing_test.py`'s KeyError 'D'. Device build `2.1-test3` (FM-1_9421), site `build/2.1-test3-site`, checklist `docs/V2_DEVICE_TEST.md` section 9.


## MIDI in time: TRS notes and the external clock (2026-12-05, branch v2-rackui)

- The user, on 2.1-test3 with the Syntakt over the TRS jack: "not ultra sharp, a few ms off". Found, from the code:
  1. **Notes waited for the next render.** The audio ISR renders a half buffer (128 frames, 2.9 ms) in one burst; `seq.c events_block` took everything in the MIDI ring at its first block. A note sounded 0..2.9 ms later depending on where in the half it arrived: jitter, not a delay.
  2. **The external clock's steps followed the half buffer.** `midi_clock_advance` interpolated between pulses with `fm1_ms`, which the four blocks of a half share: the first block took the whole advance, the steps landed on half-buffer edges (up to 2.9 ms); a 20.83 ms pulse measured as 20 or 21 ms ran fast, then waited.
  3. **The steps slipped against the pulses.** A pulse advanced `beat / 24` samples with the remainder kept (918.75 at 120 BPM), a 1/16 was `beat / 4` cut (5512): 0.5 sample a 1/16 for good (11 ms after 1000 steps). Pre-existing.
  4. **A start at another tempo left the steps a fixed few ms off for the whole song.** The first beat runs at the FM-1's BPM until 6 pulses are read; the tempo change rescaled the steps' phases but not the sequencer's distance to the pulse grid: 120 -> 174 BPM 6.2 ms late, -> 90 6.7 ms early. Pre-existing.
  5. TRS bytes were parsed at 2 kHz and only outside a render, with ms stamps.
- **The fix:**
  - Every MIDI event keeps the TIMER4 tick it arrived at (`usb.c midi_in_t`, `midi_in_now`). TRS bytes are stamped on the 10 kHz tick, during a render too (`midi_uart.c uart_midi_stamp`: only UART1's count register and the ring's state), and parsed on every tick outside a render (10 kHz, was 2 kHz); a message takes its last byte's stamp. USB events take their poll's tick.
  - The audio ISR keeps a time base one half behind its entry (`audio.c vt_base`: a straight line of halves, drawn 1/8 toward the entry; a half off: taken as it is) and gives each block its end (`mi_vt_end`). `events_block` takes only what arrived before that: each event sounds in the 32-frame block it arrived in, a fixed one half later. Host tests that call `mix_block` without the ISR (`mi_vt_on` 0) take everything at once, as before.
  - The clock (`midi_clock.c`, the device's path): tempo, pulse spacing and the steps between pulses from the ticks and the block's end; the beat a multiple of 24 samples (a pulse a whole number of samples: a 1/16 exactly 6 pulses, 1/32 3, 16T 4); tempo readings within 0.2 % of the last ignored (the stamps' 0.1 ms; each change rescales the phases); each pulse counted at the tempo it closes, before a new one is read, and on a tempo change the sequencer's distance to the pulse grid scaled with the steps' phases. The ms path (host tests without the ISR) is as before.
- **Measured** (`tests/midi_timing_test.c`, new, in run_tests.sh: the device's timing emulated on TIMER4 ticks through the real audio ISR, entry up to 50 us late, a 1.6 ms render, TRS stamps and parse as the firmware does; `-DMIDI_VT_OLD` builds the "before"):

  | | before | after |
  |---|---|---|
  | TRS notes, jitter | 3.00 ms (2.9 .. 5.9) | 0.82 ms (5.1 .. 5.9) |
  | CLOCK TRS 120 BPM, a step vs its pulse | 3.26 ms jitter | 0.09 ms |
  | CLOCK TRS 174 BPM | 4.81 ms, ~12 ms late | 0.16 ms, 6.0 ms |
  | CLOCK TRS 90 BPM | steps before their pulses | 0.11 ms, 6.2 ms |
  | 120 -> 140 BPM mid-song | 4.42 ms, read as 139 | 0.14 ms, 140 |

  The delay is now the same at every tempo (~6.1 ms: two halves and the stamp); the average latency of a note grew by ~1.5 ms (a fixed one-half delay where it was 0..2.9 ms).
- No 64-bit divide on the device (`__udivdi3` is not linked): the clock's arithmetic in 32 bits (the beat from microseconds x 1764 / 10000, the offset in 16-tick units; GLITCH's tick offsets were 32-bit already in value). Image 521,692 B (+432); RAM 41,940 B (+1,568: the ring's 256 stamps, the UART's 128); pool unchanged. Host suite: all pass but ui_test's 96 known rack-UI checks and `text_spacing_test.py`'s KeyError 'D'; goldens 0 changed; G.5's heaviest stack +465 (unchanged). Device build `2.1-test4` (FM-1_9421), site `build/2.1-test4-site`, checklist `docs/V2_DEVICE_TEST.md` section 10.


## BEAT-Z drum mode, Phase D.0: the voices and their cost (2026-12-06, branch v2-rackui)

- Plan `D:\Switchblade\drum-mode.md` (rev 1). The user's choices: the button next to FX (the firmware's `B_SCL`, printed SEL) toggles drum mode; every density starts at 0 (silent until a MAP knob is turned); OCT+ / OCT- cycle the three pages; the SOUND page's knobs per drum: KICK TUNE PUNCH DECAY CLICK, SUB TUNE SWEEP DECAY LEVEL, SNARE TONE SNAP DECAY NOISE DECAY, CLAP TONE SPREAD DECAY LEVEL, HAT TUNE COLOUR DECAY DRIVE, OPEN HAT COLOUR CHOKE DECAY LEVEL, PERC TUNE FM DECAY RATIO, COWBELL TUNE TONE DECAY LEVEL (KICK / SNARE / PERC drive fixed at the prototype's 45 / 30 / 30 %). If the CPU is tight: KICK SNARE HAT PERC only (no mirrors).
- `firmware/src/drum_dsp.c`: the eight voices after the BEAT-Z prototype (its Web Audio graph's behaviour), float, a block at a time; the eight styles' kits (`DRUM_KIT`, from the prototype's `STY[].k`); the hat bank (six squares as phase counters, their signs summed as integers, two band-passes, a high-pass, closed and open VCAs, CHOKE in 1 ms); each lane's drive (a rational tanh, make-up 1.25 / g^0.55); the DRUM bus into fx.c `mix_block` after the parts, only while a drum sounds (`drum_busy`). A cheap sine (two parabolas, < 0.1 %) and tanh (< 2 %) instead of fastmath's: the drums cost 683 -> 578.
- Nothing calls `drum_trig` yet (D.1's pattern engine does): the firmware's linker drops the code, the image is unchanged, and `target_budget.py` gets the drum functions in D.1.
- **Cost** (`tests/drum_test.c`, host instructions a sample): all 8 drums hit at once, the 50 ms after: **578** (1.4 JUNO voices, 9.7 % of `cpu/mix/worst8` 5987); all 8 on every 1/16 at 130 BPM: 547; KICK SNARE HAT PERC only: **427**; alone: kick 88, sub 81, snare 123, clap 96, hat 145, open hat 146, perc 117, cowbell 91. Half rate (the plan's fallback) not tried.
- Tests: every drum in every kit, hit and accent, sounds, stays bounded and frees itself; a mirror at LEVEL 0 is silent; the choke; idle leaves the mix bit for bit; the cost under 10 % of worst8. Demos: `build/drum_demo/` (each drum alone and a 2-bar fixed groove per style, WAV). The drums peak ~5.4 k in the mix's units (parts reach ~16 k at LEVEL 100): the bus level is set by ear in D.1.


## BEAT-Z D.1 + a first D.2: the pattern engine and drum mode, for the device test (2026-12-06, branch v2-rackui)

- The user: all 8 drums; test it on the device. So this build carries D.1 (the engine) and a working D.2 (the screens: a first look; the look itself is signed off on the device before it is finished). Not yet (D.3): saving the drums with projects and scenes, pattern presets, MIDI channel 10, the LEDs.
- `drum.c` (in fx.c after drum_dsp.c): the prototype's `gen()` per lane (its STY[].p tables for the 8 styles, the same hash, weights, anchors, ranked density, accents, mirrors halfway between hits by weight, fill in the cycle's last bar, chaos a fresh draw a bar while playing); the styles' colours. `drum_clock` from `seq.c click_tick` (the sequencer's own 1/16s: the external clock's too, the MIDI timing fix's): a bar regenerated at its start and on any change (from the next 1/16), SHUFFLE delays the odd 1/16s by (2 x SHUFFLE - 1) x a 1/16 counted from the 1/16's start, a style chosen while playing waits for the bar. Every density starts at 0 (silent until a MAP knob is turned). `drum_heat`: the map's heat (main loop, when the style, a density or a mirror changes).
- `ui_drum.c` (included at the end of ui_input.c): SEL (B_SCL) toggles drum mode back to the screen it left (SEL held: the SCL layer, as ever; `sel_drums` 0 = the old SCL pages, ui_test's power-on, a MENU choice with D.3); OCT+ / OCT- MAP -> SOUND -> PATTERN (OCT- on MAP leaves); HOME, ENV / LFO / ARP or a layer's tap leave it and act. MAP: KNOB 1..4 densities, PRESETS X, ALGORITHM Y, SELECT the drums' level; the 192 px heat map with the puck and the locked lanes, the four density meters, the bar's 16 steps with the playhead. SOUND: ALGORITHM the drum, KNOB 1..4 its four. PATTERN: PRESETS the style, KNOB 1..4 CYCLE FILL SHUFFLE CHAOS. Keys (`song.grid` 4): white 1..8 play the drums in the ISR (`seq.c kb_drum`), black 1..4 LOCK, 5 SPAWN, 6 RANDOM DENSITY, 7 FILL NOW, 8..11 MUTE.
- The drums' level: `DRUM_Q` 28000 (the kits peak ~12.7 k in the mix's units, the parts ~16 k at LEVEL 100).
- Tests: `drum_test` + the pattern rules (every style x 256 cells x densities 0..100 in 5s: the kick on step 1, the snare 5 then 13, counts never falling, mirrors never on a main hit, the same every time), the lock, playback through the sequencer (TEKNO straight: four on the floor, each within a block), SHUFFLE 75 % (the odd 1/16s half one late). `ui_test test_drum_mode` (7): SEL in and back, OCT+ / OCT-, each page's knobs, the keys, HOME leaves, every page draws. ui_test: 96, the known rack-UI failures. `target_budget.txt`: the drum functions added (only theirs). Image 540,440 B (+18.7 KB), RAM 44,964 B (+3 KB: the heat, the voices).
- `target_budget`: the audio ISR `fm1_alnk0_irq` 30,886 -> 35,375 (re-recorded, that entry only): it had drifted to 33,374..33,907 (the scenes, the MIDI timing fix) and the drum hooks add three calls (`drum_clock`, `drum_render`, `kb_drum`) and a branch; the drums' own work is in those noinline functions (their entries added). Host suite: all pass but ui_test's 96 known and `text_spacing_test.py`'s KeyError 'D'; goldens 0 changed.
- Device build `2.1-test5` (FM-1_9421), site `build/2.1-test5-site`, checklist `docs/V2_DEVICE_TEST.md` section 11.


## BEAT-Z MAP: the prototype's layout (2026-12-06, branch v2-rackui)

- The user, on 2.1-test5: "works very well"; the MAP screen should look like the prototype, the four density knobs along the top and the map below, not vertical faders. `ui_drum.c`: the four densities as rack knobs across the top (56 px: each lane's name and value in its colour, its arc in the lane colour, dim when muted, the knob just turned marked), the map below (160 x 160, smoothed between the cells' centres as the prototype's canvas drew it; ACID and TRAP in blocks, as its dots / hex styles; the puck a chrome dot ringed in the style's accent), and on its right the style (NEXT and the style waiting while playing), X / Y, BAR n / N, the bar's 16 steps with the playhead, the locked and muted lanes. Fixed: SOUND's last row (COWBELL) and PATTERN's bottom were cleared by a leftover of the old strip. ui_test: 96, the known; drum_test all pass; target_budget unchanged. Device build `2.1-test6`, site `build/2.1-test6-site`.


## Clearing scenes (2026-12-06, branch v2-rackui)

- The user asked how to clear a scene: there was no way (a slot could only be saved over). Now:
  - **GLOBAL: GLO + OCT- held 1 s** empties the highlighted slot (`scene.c scene_clear`; let go early: nothing; an empty slot: EMPTY SLOT; the hold shows on the slot's bar as GLO + SAVE's does, `global_save_frac`). "SCENE 03 CLEARED". The flash as a save's: now when stopped, at STOP when playing ("TO FLASH AT STOP"). A scene now or queued there is no longer one.
  - **MENU > SYSTEM > CLEAR SCENES** (a new row; its value the scenes filled, NONE): OCT+ says "OCT+ AGAIN TO CLEAR", a second OCT+ within 2 s clears all 16 (`scene_clear_all`; the flash a slot a second while stopped, as scene_poll writes saves). The menu has no dialog; the second press is its confirmation.
- Tests: `ui_test test_scene_clear` (3). The menu's SYSTEM tab is 8 rows. ui_test: 96, the known.


## BEAT-Z: the 909's toms and rim (2026-12-06, branch v2-rackui)

- The user: add any drum sounds from `D:\Switchblade\fm1-x0x-main` that cost little or nothing. X0X's 909 (`drum909.c`, after 9W9 / ER-99, GPL-3.0) has a kick, snare, three toms, rim, clap and sampled hats / ride / crash. **The samples don't fit**: the image has 40 KB left of APP_SLOT and the hat, ride and crash samples are 40, 94 and 87 KB. Porting the 909 engine whole would bring its fitted tables (~76 KB of source) too. So the **toms and the rim** are rewritten in `drum_dsp.c`'s float voice from the 909 models (their structure and constants; CREDITS.md):
  - **TOM LO / MID / HI** (`drum_tom`): three triangles at f, 1.5 f, 2.75 f (68 / 102 / 132 Hz) through the 909's diode (tanh(2x) / tanh(2) as a quintic: no divide), the pitch from f x 1.12 down over 200 / 180 / 160 ms, decays 1700 / 1050 / 1100 ms, 110 and 70 ms, an 8 ms band-passed stick. Knobs (one row for the three): TUNE DECAY STICK SWEEP.
  - **RIM** (`drum_rim`): two samples of noisy impulse into band-passes at 210 Hz and x2.286 (Q 10, peak gain Q), a 200 ms fall, the 909's 1.4 drive, a 120 Hz high-pass. Knobs: TUNE DECAY NOISE LEVEL.
- **Where they play, at little or no cost:** the PERC lane's sound (`drum.c pvoice`: SOUND, the PERC row, PRESETS: PERC, RIM, TOM LO, TOM MID, TOM HI; the knobs that sound's): one voice in the lane either way. Live: white keys 9..12 play TOM LO / MID / HI and RIM (nothing until played).
- **Cost** (host instructions a sample, the 50 ms after a hit): rim 119 (PERC 121: the same), toms 152..154 (+33 over PERC while a tom rings in its place, ~0.5 % of worst8). The all-8 peak with PERC: 576 (unchanged).
- **The audio ISR's static cost** (target_budget) jumped to 110,842 with this build: `midi_clock_advance` (the MIDI timing fix's tick branch), inlined into the ISR, was laid out at its end with a jump back that the static count reads as a 1,800-instruction loop. Not a loop: `midi_clock_advance` is now noinline (a call a block) and the ISR is 35,492 (budget 35,375, inside +10 %). `drum_render` 1,187 -> 1,834 (the two new voices' calls, re-recorded), `drum_tom` 4,258 and `drum_rim` 5,810 added (static counts; their nested loops weigh x4).
- Tests: drum_test (the 12 voices x 8 kits sound, are bounded and free; the PERC lane as TOM MID plays the tom), ui_test (the PERC row's sound and its knobs; white keys 9 and 12). Image 545,328 B (40 KB -> 36 KB free).
- Host suite: all pass but ui_test's 96 known and `text_spacing_test.py`'s KeyError 'D'; goldens 0 changed. Device build `2.1-test7` (FM-1_9421), site `build/2.1-test7-site`, checklist `docs/V2_DEVICE_TEST.md` section 12.


## CUT's glide (2026-12-09, branch v2-rackui)

- The user: WAVE, JUNO and CZ-Z step audibly through the cutoff; JP-Z is smooth. Every machine moved CUT in whole knob steps, landed in one block (only JUNO and CZ-Z eased it, over that 2.9 ms block), and a detent is 1 .. 8 steps (`wide_steps` 3 a 2 detents, ACCEL up to x8). A step is 0.86 semitone on the display law (JP-Z, JUNO, OB-Z, MICRO); WAVE's law (the plugin's 20 + 19980 x^4 Hz) moves 1.1 .. 4+ semitones a step below CUT 64; CZ-Z's CUT is the DCW, linear. JUNO's resonant ladder makes its steps heard as pitches; JP-Z's 12 dB SVF hides the same steps.
- **The glide** (`voice.c track_render`, `track_t cut_glide`): each part's smoothed CUT (Q8) follows P_E4 by 1/16 of the distance a 32-frame block (at least 8/256 a step: lands exactly, ~45 ms for a step of 10); the difference goes into every voice's `m->cutoff`, so every engine reading `(P_E4 << 8) + m->cutoff` (OB-Z, NANO, JUNO, JP-Z, CZ-Z, MICRO; PRO-5 adds m->cutoff / 256 to its cutoff) glides. WAVE takes it back out of mc and reads its own knob law `VOID_CUT_Q8` at the fractional knob (interpolated). It snaps (no glide) on a part that sounded nothing in its last block, another engine or preset (a preset loaded over ringing notes jumps, as before), and during the engine cross-fade: a note after silence starts where CUT is. The state is the part's own (`track_t cut_q8 cut_glide cut_eng cut_pre`, int16 / uint8: the six bytes of the pad `rsv_sz`, so `track_t` keeps its size). ENV / LFO / the matrix are not touched (smooth already); RES and the other knobs are not glided.
- Tests: `tests/cutglide_test.c` (follow and land, a step down, all eight machines darker while gliding than the same step snapped and alike at the end, averaged over four notes for PRO-5's spread; silent, engine and preset snaps; bounded). Re-recorded on purpose: `void_test` SCEN_HASH (its swept-CUT scenarios, 4 steps a block; the held ones checked bit for bit against the tree before), `sub_test` COST_PIN 352 -> 354 (measured 353: the glide's ~20 instructions a block).


## BEAT-Z's style names (2026-12-09, branch v2-rackui)

- The user: the eight styles are now **4X4 STYLE 1, 4X4 STYLE 2, BREAKS 1, BREAKS 2, BREAKS 3, BREAKS 4, IDM STYLE 1, IDM STYLE 2**, in the old order (TEKNO ACID BREAKS ELECTRO DUB RAVE TRAP JUNGLE: the beat maps, kits and colours are the same; only `drum.c DRS_NAME` changed). Upper case as every name on the screen (AF_DS has no lower case).
- They fit (AF_S, at most 68 px): MAP's side column (80 px from x 6); its NEXT line moved its name 32 -> 29 (AF_DS, 49 px); PATTERN's NEXT is now AF_DS at the box's right (x + 89), clear of a 68 px name (it was AF_S at x + 70, over the longer names). Rendered and checked: every style on MAP, NEXT on MAP and PATTERN, SOUND.
- Tests: drum_test all pass; ui_test the 96 known (the failure list unchanged).


## Switch Blade 2.0 rebuilt from the current tree (2026-12-09, branch v2-rackui)

- The user: package a release of the firmware and the website, the firmware saying Switch Blade 2.0. `build.sh --release 2.0` at 658b358: identity FM-1_9420, `Switch Blade v2.0` (the splash, INFO); image 545,584 B, RAM 45,396 B, pool 353,424 B. It holds everything since the 2026-12-01 2.0 (the 2.1 test builds' work: tempo on OCT+ + KNOB 1, GLITCH, BARS, the MIDI timing, BEAT-Z, CUT's glide, clearing scenes). The 2026-12-01 build is kept as `build/release-2.0-2026-12-01/`; tag `v2.0` was not moved.
- SHA-256: `switchblade-2.0.fwsc` ac019cb5b67ba4ef3f5bf9e25854be1c18c8b82fc765256901e01805460edd91, `switchblade-2.0-app.bin` 9b19fabb2626de10f61c91a3dad0501e0c8ed35cd25f05cd0d3449e59a535240.
- Website (`D:\Switchblade\SwitchBlade\switchblade`): `_build/make_flash.py` (the installer now fetches `firmware/switchblade-2.0.fwsc?v=<sha256[:10]>`, so a cached Dec 2 package under the same name is not used), `_build/make_play.py` (the browser version, `EMU_VERSION=v2.0 EMU_PREVIEW=0`), the source zip `git archive` of 658b358. The site's "2.1" tags became "NEW". Upload folder: `D:\Switchblade\Switchblade-2.0-release`.
- README rewritten for 2.0 (eight machines, scenes, BEAT-Z, the vendor presets' attribution); `docs/RELEASE_2.0.md` gained "New in this build". Tag `v2.0` moved to this docs commit (the firmware's sources are 658b358's); the first build's commit is tag `v2.0-2026-12-01` (local). The Firmware Hub: not submitted (the user keeps the vendor factory presets, which the hub refuses).
