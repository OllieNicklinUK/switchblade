# Switch Blade

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

Free firmware for the **M-VAVE FM-1** that turns it into a four-part groovebox: eight synth machines, any four at once
(one per part), a sequencer, 16 scenes with live effects, and a drum machine on one button.

- **OB-Z**: a big, brassy poly
- **WAVE**: the voice of [Void Wave](https://ollienicklin.com/projects/void-synth.html), a wavetable synth
- **NANO**: a 303 plus a polyphonic subtractive synth
- **JUNO**: a warm DCO poly with the Juno chorus (I, II, I+II)
- **JP-Z**: the JP-8000 Super Saw
- **CZ-Z**: Casio CZ phase distortion, on a port of its uPD933 chip
- **PRO-5**: a Prophet-5, ported from [Melodee](https://github.com/keremimo/melodee)
- **MICRO**: a Microwave-style wavetable synth

Each machine has 50 presets. From HOME, knobs 1-4 play cutoff, resonance, envelope and one parameter per machine;
SELECT is the part's volume. **GLO** opens the performance page: 16 scenes (recalled in time, MORPH between them), 16
live effects on the white keys, mutes and fills on the black keys, scene control on MIDI channel 16. **SEL** opens
**BEAT-Z**, eight drum voices playing patterns from a map in eight styles, alongside the four parts.

Some factory presets are converted from other instruments' factory sounds, with attribution: Roland JP-8000 patches and
Alan Marcero's JP-8000 bank (his permission) on JP-Z, the Casio CZ-230S's tones on CZ-Z, Sequential's Prophet-5/10
programs on PRO-5 and the KR-106's Juno presets on JUNO. Details in [CREDITS.md](CREDITS.md) and
[LICENSING.md](LICENSING.md).

**Download:** the `.fwsc` from [Releases](https://github.com/OllieNicklinUK/switchblade/releases).

**Install, try it in your browser, read more:** https://ollienicklin.com/switchblade/
(install from desktop Chrome or Edge over USB in about two minutes; the flasher also returns the FM-1 to the official
firmware).

## Building

The firmware builds with the JieLi toolchain in Docker: see [BUILDING.md](BUILDING.md). Host tests: `sh tests/run_tests.sh`.
The browser version is `web/emu/` (`sh web/emu/build.sh`, needs emsdk).

## Built on Felucca

Switch Blade is a fork of [Felucca](https://hugelton.github.io/Felucca/) by Leo Kuroshita
([@kurogedelic](https://github.com/kurogedelic), [Hügelton Instruments](https://hugelton.com)), the open FM-1 firmware.
Felucca's own README is kept in [docs/FELUCCA_README.md](docs/FELUCCA_README.md). Every other credit and licence:
[CREDITS.md](CREDITS.md), [LICENSING.md](LICENSING.md).

Switch Blade is an independent project, not affiliated with or endorsed by M-VAVE. Product names belong to their owners.
Install at your own risk.

## Licence

GPL-3.0-only, as Felucca: [LICENSE](LICENSE).
