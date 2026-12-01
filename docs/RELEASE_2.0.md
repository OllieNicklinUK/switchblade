# Switch Blade 2.0

Firmware for the M-VAVE / Hügelton FM-1. Package `switchblade-2.0.fwsc`, identity FM-1_9420, version `v2.0`.
Install it with the web installer (Chrome or Edge) as before.

## New since v0.3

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
