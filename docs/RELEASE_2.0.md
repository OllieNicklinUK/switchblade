# Switch Blade 2.0

Firmware for the M-VAVE / Hügelton FM-1. Package `switchblade-2.0.fwsc`, identity FM-1_9420, version `v2.0`.
Install it with the web installer (Chrome or Edge) as before.

This is the 2.0 build of 2026-12-09. It replaces the first 2.0 build (2026-12-01) under the same name and identity, and
adds everything below "New in this build".

## New in this build

### BEAT-Z: a drum machine on SEL

- Tap **SEL** to open drum mode and again to leave it; the four parts keep playing. OCT+ / OCT- move between MAP, SOUND
  and PATTERN.
- Eight drums: kick, sub, snare, clap, hat, open hat, perc and cowbell. The PERC lane can also play a rim or three toms
  modelled on the TR-909.
- **MAP:** KNOB 1-4 set how busy the kick, snare, hat and perc lanes are (all start at 0). PRESETS and ALGORITHM move
  across the map; each place is a different beat in the same style.
- **PATTERN:** eight styles, 4X4 STYLE 1-2, BREAKS 1-4 and IDM STYLE 1-2 (a new style starts at the next bar), and
  CYCLE, FILL, SHUFFLE and CHAOS.
- **SOUND:** four controls per drum.
- Keys: the white keys play the drums; the black keys lock a lane, jump somewhere random, randomise the densities,
  fill now and mute a lane.
- Drum settings are not yet saved with projects or scenes.

### Sound

- **CUT glides.** Turning the cutoff knob now sweeps smoothly on every machine instead of stepping (WAVE, JUNO and
  CZ-Z were the most audible).

### Playing

- **Tempo on every screen:** hold OCT+ and turn KNOB 1.
- **BARS:** each scene's parts run 1 to 4 bars (the PATTERN layer's KNOB 1).
- **GLITCH** follows the sequencer's grid, one pattern a bar; its AMOUNT goes both ways from the middle.
- **MIDI in time:** incoming notes and clock are played in the audio block they arrive in. Timing jitter drops from
  about 3 ms to under 1 ms.
- **Clearing scenes:** on GLOBAL, hold GLO + OCT- for a second to empty the highlighted slot; MENU > SYSTEM > CLEAR
  SCENES empties all 16 (OCT+, then OCT+ again).
- Factory preset names now fit the HOME screen's large type (at most 10 characters).


## New since v0.3 (in both 2.0 builds)

### PRO-5: a Prophet-5 replaces GW-Z

- Engine 6 is now **PRO-5**, a port of the Prophet-5 engine from Melodee (Kerem Kilic). It has two oscillators with
  hard sync, the SSI (Rev 1/2) and Curtis (Rev 3/4) filters, Poly-Mod, the wheel LFO, both envelopes and Vintage
  drift. It plays up to five voices.
- **50 presets** from Sequential's Prophet-5/10 factory programs: 12 keys, 3 brass, 11 leads, 6 strings, 7 pads and
  11 basses, each level-matched to the rest of the library. Preset 1 is "PROPHET 5", Sequential's *It's a Prophet 5*.
- **Knobs** are offsets from the stored program, so 0 is always Sequential's sound:
  - HOME: CUT, RES, ENV (the filter envelope's amount), VINTAGE.
  - EDIT: MIX, TUNB, PW, PMOD | CUT, RES, LFO, VINT.
  - ENV is the amp envelope and FLT ENV the filter envelope; both start as the program's own.
- Pink on the rack.

**GW-Z is gone.** A project or scene saved in v0.3 with a GW-Z part now loads that part as PRO-5 with the same
preset number, so it sounds different. Load another machine on that part if you want the old sound's role back.

### GLOBAL

- The GLOBAL screen in the rack style: 16 scene slots, a status line and the effect chips.
- The keys play effects: tap a white key to latch an effect, hold it to play the effect while held. Every effect
  starts on the next 1/16. The black keys are part mutes, PREV, MUTATE, NEXT, FILL, RESTART, RANDOM and GLIDE.
- KNOB 1 picks a scene. When stopped, it loads once the knob rests. When playing, it switches at the end of the loop.
  GLO + KNOB 1 jumps at once.
- New effects: GLITCH, BUILD, DOWNLIFTER, TRANCE GATE, PUMP, RANDOMISE and CRUSH.
- PRESETS morphs toward the highlighted scene, and MUTATE nudges the cutoff, resonance and envelope.
- Each scene keeps its latched effects. GLO + PLAY runs the scenes as a song.

### Knobs

- **Faster knobs.** Values with a wide range (0–127, −64..63, the FX macros, LEVEL, PAN, CHANCE, BPM) move 3 steps every
  2 detents while you turn. Going from 0 to full now takes about 4 turns instead of 6.
- A single click after a pause (about 0.15 s) is still exactly one step, so every value can still be reached.
- Short ranges and lists of names are unchanged at one step per detent.
- MENU > KNOB ACCEL, when on, still speeds up fast turns on top of this.

### Performance

- JUNO's voice now runs from the chip's RAM instead of flash, which makes it cheaper to play.

## Credits

The PRO-5 engine is from Melodee by Kerem Kilic (Ellic Studio), GPL-3.0. Its presets are Sequential's factory
programs, and the rights to them stay with Sequential. See `CREDITS.md` and `LICENSING.md`.
