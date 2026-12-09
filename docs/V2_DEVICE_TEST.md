# V2 device test (build v0.3-v2test6; test1 to test5 also work with this sheet)

The first V2 build on a real FM-1. It checks that saving still works on your unit, measures the CPU on the device for
the first time, and tries the new MIDI. About 30–40 minutes. Note what you see against each step; anything odd is
worth writing down, even if you are not sure it is a fault.

**The build (use this one):** `build/release-0.3-v2test6/switchblade-0.3-v2test6.fwsc`, identity `FM-1_9403`, version
`v0.3-v2test6`, SHA-256 `b826fc16…c43669022` (`SHA256SUMS` beside it). Branch `v2`, Phases 0 to 4: **all eight machines
have their own voices**. Its installer site is `build\v2test6-site`.
(test6 is test5 plus new preset banks for JP-Z (Alan Marcero's), JUNO 33-50 (the KR-106's keys and leads) and CZ-Z (the
CZ-230S's tones), WAVE 4 dB louder with four more basses, section 3c.)
(test5 is test4 plus WAVE upgraded to the VOID WAVE V2 plugin: 50 new WAVE presets, PENV / SUB / NOISE, section 3b.
test4, `v0.3-v2test4`, `build\v2test4-site`, has the old WAVE bank.)
(test4 is test3 plus OCT+ held and the PRESETS knob to switch machine, section 3.)
(test3 is test2 with JP-Z's crackle fixed: its mix ran 8x hot, so the saws in phase clipped its filter and wrapped its
voice gain. test2, `v0.3-v2test2`, `build\v2test2-site`, has that crackle.)
(test1, `v0.3-v2test1`, `build\v2test-site`: Phases 0 and 1 only, JP-Z, GW-Z and MICRO a placeholder saw.)

**What it is not yet:** presets 33–50 of the four old machines are copies named SLOT 33..50, and the new machines'
presets are a first voicing, not yet set by ear. The screens look as before, with stand-in colours for the new
machines. All of that is expected.

**Also try on test2 (section 3):** JP-Z (key 5): DTN on the machine knob, WID on EDIT page 2 for stereo; GW-Z (key 7):
an ORGAN preset (ROTR on the machine knob speeds the rotor), a VOX choir, an ADD bell; MICRO (key 8): EPOS on the
machine knob sweeps the wavetable, GRIT on page 2. For CPU (section 4), add mix D: four parts of JP-Z SUPER PAD
(preset 17), 2 notes each.

## 0. Before installing (on 0.2-beta)

1. **Back up.** Serve the site (step 1 below), open `http://localhost:8000/webapp/editor/` in Chrome or Edge, connect,
   and use the **Backup** panel to save everything (projects, user presets, settings) to a file. Keep it.
2. **A CPU reading on 0.2-beta, for comparison.** This gives the first conversion from host numbers to the device:
   - Parts 1 and 4: JUNO, preset 23 **DRIFT KEYS**, JUNO page CHOR **I+II**. Hold or sequence 3 notes on each.
   - Parts 2 and 3: NANO, preset 2 **BASSLINE**. One note each.
   - All four playing together (a pattern on each is easiest). Read **MENU > SYSTEM > INFO > CPU**.
     Write it down, and note any clicks or dropouts.

## 1. Install

The command-line installer needs `python-rtmidi`, which is not on this PC, so use the web installer from a local copy:

```
cd D:\Switchblade\FM1-Four\build\v2test6-site
py -3 -m http.server 8000
```

Open `http://localhost:8000/webapp/installer/` in **Chrome or Edge**, connect the FM-1 by USB and install. Close the
editor tab and any DAW using the FM-1's MIDI port first. Leave the server window open until the FM-1 has restarted.

## 2. Saving (the most important check)

- [ ] MENU > SYSTEM > INFO shows **v0.3-v2test6**.
- [ ] Your 0.2-beta projects and user presets are still there, and load and sound as before.
- [ ] Change a MENU setting, save a **project** and a **user preset**, switch the FM-1 off and on: all three kept.
- [ ] Optional: the USB serial console's `status` shows `flash 1` (saving allowed).

If saving fails: stop, and roll back (section 6). Nothing else matters until this works.

## 3. The eight machines

- [ ] EDIT held, white keys 1..8: OB-Z, WAVE, NANO, JUNO, JP-Z, CZ-Z, GW-Z, MICRO.
- [ ] (test4) **OCT+ held, PRESETS knob turned:** the machines one a detent, in that order (each at its first preset);
      let go: the octave has not moved. OCT+ tapped alone still goes up an octave (now when you let go). SAVE held
      afterwards undoes the whole hold. (EDIT held + KNOB 1 does the same, as before.)
- [ ] **CZ-Z** (key 6) plays its own sound. Try a few presets of each kind (KEYS, BASS, LEAD, ATMOS). EDIT pages
      OSC (WAV1 WAV2 LINE DTN) and DCW (CUT KEYF MOD DCWE). CUT and the machine knob (DCWE) should brighten it.
- [ ] Presets now go to **50** on every machine ("10 / 50" on the panel).

## 3b. WAVE, from the V2 plugin (test5)

WAVE's 50 presets are now converted from the VOID WAVE **V2** plugin's factory set: ATMOS 1-10, LEAD 11-22, KEYS
23-32, BASS 33-50 (test6: the four stabs swapped for basses 47-50, and WAVE 4 dB louder). `docs/void_presets.md` lists
each one and what it lost. The old 32-preset bank is gone, so a saved project that used a WAVE preset by number now
loads the new sound in that slot.

- [ ] EDIT held, white key 2 (WAVE): presets 1-50 all play. At least try SUPRSAW WARM (1), FORMNT CHOIR (6),
      ACID SCREECH (12), DEEP HSE KEY (23), SUB KICK (38), REESE DNB (46) and SUB STAB TEK (49).
- [ ] (test6) WAVE now sits level with the other machines (it was about 4 dB quieter).
- [ ] **PENV** (MACHINE 1, 4th knob, -24..+24): SUB KICK and the HOOVERs start with a pitch sweep. On any preset,
      turning it gives a ~50 ms blip at the start of each note and nothing after.
- [ ] **SUB** (MACHINE 2, 3rd knob): a sine under the note (SUB ROLL, REESE DEEP); turning it up on a bass adds weight.
- [ ] **NOISE page** (EDIT pages, after FLT ENV; WAVE only): NOISE and COLOR. Plucks 23-28 use it for their attack;
      turning COLOR down darkens it.
- [ ] The mod wheel opens the filter on almost every preset and brings in vibrato on the leads (GOOD VIBES, ZEN FLUTE).
- [ ] Levels: nothing far louder or quieter than its neighbours. The FORMNT pads are the quietest (they were in the
      plugin too). Note any preset that clicks, crackles or sounds broken.
- [ ] CPU: hold a note of REESE DNB (UNISON takes the part's 6 voices) plus a WAVE pad chord on another part, and read
      MENU > SYSTEM > INFO > CPU.

## 3c. New preset banks: JP-Z, JUNO, CZ-Z (test6)

Each list of what a preset kept and lost is in `docs/jpz_presets.md`, `docs/drift_presets.md` and `docs/czz_presets.md`.

- [ ] **JP-Z** (key 5): all 50 are Alan Marcero's JP-8000 patches (LEAD 1-22, ATMOS 23-39, KEYS 40-42, BASS 43-50).
      Try CLASSIC TRNC (1), 1999 TRANCE (5), 70S SUPERSAW (6), JP8 BRASS (11), CALMING SAWS (29), WARM BLANKET (38),
      VAN DYK LIKE (40), SUPER BASS (48), PORTA SPRSAW (50). New: OSC2 pulse / triangle, the JP's own filter envelope
      (a FLT ENV page on JP-Z now), its pitch envelope (GAS BRASS, JP8 BRASS). The mod wheel brings in vibrato on many.
- [ ] **JUNO** (key 4): presets 1-32 as before; 33-50 are new, Juno-106 and Juno-60 factory keys and leads from the
      KR-106: E PIANO I (33), PIANO 60 (35), CLAV I (37), NYLON GUITAR (41), HAMMER LEAD (43), BLIP LEAD (46),
      SOLO TRUMPET (49). Some have vibrato or the HPF (E PIANO I).
- [ ] **CZ-Z** (key 6): all 50 are the Casio CZ-230S's tones (LEAD 1-13, ATMOS 14-24, KEYS 25-46, BASS 47-50). Try
      BRASS ENS 1 (1), STRINGS 1 (15), FEMALE CHOIR (21), JAZZ ORGAN 1 (28), PIANO 1 (32), MARIMBA (44), ELEC BASS 1
      (47), SLAP BASS (49). Their attack pitch blips are not there (CZ-Z has no pitch envelope); note any that sound
      wrong without them.
- [ ] Note any preset on any machine that clicks, crackles, is far louder or quieter than its neighbours, or sounds
      broken.

## 4. CPU on the device

Read **MENU > SYSTEM > INFO > CPU** for each mix, with all four parts playing. Note any click, dropout or cut-off note.

| Mix | What | Host figure |
|---|---|---|
| A | Section 0.2's mix again (JUNO DRIFT KEYS x3 on parts 1 and 4, CHOR I+II; NANO BASSLINE x1 on 2 and 3) | 3,863 (`worst8`) |
| B | All four parts CZ-Z preset 49 **SHIMMER PD**, 2 notes each (8 voices) | ~2,030 for 8 voices |
| C | Mix A, then turn DIST up to full on all four parts | (DIST is the known heavy one) |

CZ-Z is the one to watch: it does one hardware divide per line per sample. If B reads high or clicks, that is the fix
for the next build.

Optional, the USB serial console (a COM port appears when MENU > SYSTEM > USB SERIAL is ON; any serial terminal):
`status` prints `cpu_pct`, `audio_max_us` (the slowest half-buffer), `audio_late` (late buffers: clicks),
`voices_shed` (the overload fade), `load_tight_count` (the new load limit came on) and `midi_in_shed`.

## 5. MIDI with the Syntakt (TRS into the FM-1)

Syntakt track set to a MIDI track on **channel 1** (plays part 1); MENU > MIDI > MIDI IN left at CH1-4.

- [ ] Notes play part 1; channels 2..4 play parts 2..4.
- [ ] The MIDI track's CC slots set to **102..109** move the part's E1..E8 (watch the EDIT pages); 74 moves CUT.
- [ ] BANK **5** and PROG **10** on the MIDI track: at the next pattern change part 1 becomes **CZ-Z preset 11**
      (Switch Blade takes program numbers from 0, so the panel shows one more; if the Syntakt counts its PROG from 1
      you will see preset 10 instead: note which). BANK 0..7 is the machine (0 OB-Z .. 7 MICRO), 8 your user presets.
- [ ] MENU > MIDI > **PC IN OFF**: pattern changes no longer change the sound. ON again: they do.
- [ ] Hold a chord and twist several CC knobs fast for a few seconds: no stuck notes, and no sudden all-notes-off.
- [ ] MENU > SYSTEM now also holds SCREEN WAKE (it moved from MIDI to make room for PC IN).

## 6. Rolling back to 0.2-beta

```
cd D:\Switchblade\FM1-Four\build\v2rollback-site
py -3 -m http.server 8000
```

Then the installer page as in step 1. **Note:** a project saved in this build using JP-Z, CZ-Z, GW-Z or MICRO will not
open in 0.2-beta (it refuses machines it does not know rather than guess). Projects using only the four old machines
are fine, and so is the backup from step 0.

## What to send back

The CPU readings (0.2-beta mix, A, B, C), whether saving held, anything that clicked, stuck or looked wrong, and your
first impression of CZ-Z's sound.

## 7. Build 2.1-test1 (plan 2026-12-03, Phases 1 + 2)

Install `build/2.1-test1-site` as in step 1. Your projects and scenes from 2.0 load unchanged.

**Preset names** (every factory name now fits HOME's large type):
- [ ] On HOME, turn PRESETS through each machine: every name on the selected (big) part is in the large type; none
      drops to the small one. The full old -> new list is in `docs/V2_BASELINE.md` (Phase 1): note any you want different.
- [ ] SAVE > USER > save a sound and type a name: NAME stops at 10 characters (the count shows /10). A project name
      still takes 12.

**Tempo on OCT+ + KNOB 1:**
- [ ] On HOME, hold OCT+ and turn KNOB 1: the tempo moves (the header's BPM lights), a slow click is one BPM, a fast
      turn goes faster. Let go of OCT+: the octave has not changed. Tap OCT+ alone: an octave up, as before.
- [ ] The same on a value page (FILTER), on STEP and on GLOBAL (the scene highlight does not move).
- [ ] While playing: the tempo follows smoothly, nothing clicks.
- [ ] Hold FX and OCT+ and turn KNOB 1: the FILTER macro moves, not the tempo. With LFO held (MOMENTARY): KNOB 1 is
      MOMENTARY's. With a step held on STEP: KNOB 1 locks the step.
- [ ] GLO + SELECT still sets the tempo too.
- [ ] With MENU > CLOCK on external MIDI clock: OCT+ + KNOB 1 shows TEMPO: CLK IS EXT and changes nothing.

## 8. Build 2.1-test2 (plan 2026-12-03, Phase 3: GLITCH)

Install `build/2.1-test2-site` as in step 1. Open GLOBAL, start a beat (the Syntakt's clock as well as the FM-1's own),
latch GLITCH (its white key) and turn KNOB 4 (AMOUNT). The status line shows MID, SUBTLE n or HARD n.

- [ ] **MID** (KNOB 4 at 12 o'clock, where it starts): does it sound like the GLITCH you liked at its low settings?
      Too busy or too sparse? (The rate is one 1/16 in five: say more or less.)
- [ ] **Turn right to HARD 100**: more and more cut up, ratchets and chops, but the kick and snare stay on the beat
      all the way. Nothing should drift.
- [ ] **Turn left to SUBTLE 100**: quieter and rarer, until only a stutter on the last 1/8 of every 4th bar is left.
- [ ] Hold any setting: the same pattern every bar. Nudge the knob: a new pattern.
- [ ] On the Syntakt's clock (MENU > CLOCK external), at 120 and at a fast tempo (~170): still on the beat.
- [ ] Change the tempo while it plays (OCT+ + KNOB 1): it stays on the steps.
- [ ] Let GLITCH go: the sound back at once, no click.

## 9. Build 2.1-test3 (plan 2026-12-03, Phase 4: BARS)

Install `build/2.1-test3-site`. Power on: the parts play their patterns as before (now 4 bars of them).

- [ ] Hold SEQ (the PATTERN layer): KNOB 1 is BARS (1 2 3 4), for all four parts at once. Turn it to 1, then 4: each
      part's bar is repeated over the new ones, nothing goes silent.
- [ ] Record or edit something into bar 3, turn BARS to 2 and back to 4: bar 3 is still there.
- [ ] Set a part's DIV to 1/32 (KNOB 2) with BARS at 4: the BARS number goes dim (that part plays 2 bars).
- [ ] OCT- while SEQ is held: BARS and every part back as when you pressed SEQ.
- [ ] Scenes: save scenes at different BARS; recall while playing: the switch comes at the end of the scene's bars.
- [ ] Your 2.0 projects and scenes load and play exactly as before (a 12-step part shows "12 ST" on KNOB 1).

## 10. Build 2.1-test4 (MIDI in time)

Install `build/2.1-test4-site`. The Syntakt into the TRS jack.

- [ ] A Syntakt MIDI track playing 1/16 notes into a part, the Syntakt's own hats alongside: the two stay locked, no
      flamming that comes and goes.
- [ ] MENU > CLOCK TRS, the FM-1's sequencer following the Syntakt: start at 120, 90 and ~170 BPM (the FM-1 left at
      another BPM): its steps sit with the Syntakt's from the first bar, the same way at every tempo.
- [ ] Leave it running 5 minutes: no drift.
- [ ] Change the Syntakt's tempo while playing: the FM-1 follows and stays locked.
- [ ] If it is consistently a hair late against the Syntakt, set that MIDI track's delay/latency on the Syntakt by ~6 ms.

## 11. Build 2.1-test5 (BEAT-Z drum mode, first look)

Install `build/2.1-test5-site`. The drums are silent until you turn them up; nothing is saved yet (D.3).

- [ ] SEL (by FX): drum mode, the MAP. SEL again: back where you were. SEL held: the SCL layer as before.
- [ ] PLAY, then turn KNOB 1 (KICK) up: a kick pattern; KNOB 2 SNARE, 3 HAT, 4 PERC. The step strip at the bottom
      follows the playhead.
- [ ] PRESETS moves the puck right (the kick syncopates), ALGORITHM up (the snare syncopates). The map's colour
      shows how busy each position is.
- [ ] OCT+: SOUND. ALGORITHM picks a drum, KNOB 1..4 its four (snare: TONE SNAP DECAY NOISE DECAY). The mirror
      sounds (SUB CLAP OPEN HAT COWBELL) play between the main hits while their LEVEL is up.
- [ ] OCT+: PATTERN. PRESETS the style (while playing it changes at the next bar), KNOB 1 CYCLE, 2 FILL,
      3 SHUFFLE, 4 CHAOS.
- [ ] Keys: white 1..8 play each drum; black 1..4 lock a lane where it is, 5 random position, 6 random densities,
      7 a fill now, 8..11 mute the lanes.
- [ ] With the Syntakt's clock (CLOCK TRS): the drums lock to it.
- [ ] The synth parts play on underneath; listen for CPU trouble (clicks, dropouts) with four busy parts and all
      eight drums.
- [ ] SELECT in drum mode: the drums' level. Too loud or too quiet against the parts?

## 12. Build 2.1-test7 (clearing scenes; the 909's toms and rim)

- [ ] GLOBAL: highlight a saved scene, hold GLO + OCT- for a second: "SCENE nn CLEARED", the slot empty. Let go
      early: nothing. Power off and on: still empty.
- [ ] MENU > SYSTEM > CLEAR SCENES: OCT+ asks, OCT+ again clears all 16.
- [ ] Drum mode, white keys 9..12: TOM LO, TOM MID, TOM HI, RIM.
- [ ] SOUND, the PERC row: PRESETS picks PERC / RIM / TOM LO / MID / HI for the PERC lane; KNOB 1..4 that sound's.
      A tom fill on the PERC lane with the density up.

## 13. Build 2.1-test8 (CUT's glide)

- [ ] WAVE, JUNO, CZ-Z: sweep CUT slowly with some RES on a held note: a smooth sweep, no stair. JP-Z as before.
- [ ] A fast twist still arrives quickly (about 50 ms behind the knob), no lag you can feel when playing.
- [ ] Every machine: CUT turned while nothing plays, then a note: it starts at the new CUT (no sweep in).
- [ ] Automation of CUT recorded and played back: smooth too.
