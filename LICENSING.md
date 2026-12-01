# Felucca licensing

Felucca is free software, licensed under the GNU General Public License, version 3 only
(`GPL-3.0-only`, full text in `LICENSE`). That covers the code and its own assets. A few
bundled or ported parts keep their own licences; they are listed below, and their licence
texts are in `LICENSES/`.

Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments

## What is GPL-3.0-only

Every file in this tree that carries an `SPDX-License-Identifier: GPL-3.0-only` header:

- the firmware: `firmware/` (app, HAL, update loader)
- the build script and tools: `build.sh`, `tools/`
- the web pages (installer, editor, the browser emulator `web/emu/`) and their tests: `web/` (not the Fukiai and DotGothic16 fonts, below)
- the host tests: `tests/`

Three source files are ports and keep the licence of their originals:
`firmware/src/phys_dsp.c` (DaisySP, MIT), `firmware/src/phys_symp.c` (Rings, MIT) and
`firmware/src/fm6_core.c` (msfa, Apache-2.0). The firmware built with them is GPL-3.0-only as
a whole.

You may use, study, change and share Felucca under the GPL. If you distribute Felucca, or
firmware derived from it, you must also give your recipients its complete corresponding
source under the same licence. That includes devices that ship with modified Felucca inside.

## Hügelton Instruments' own work

All by Hügelton Instruments (Leo Kuroshita), in this tree:

| What | Licence | Where |
| --- | --- | --- |
| Felucca: firmware, tools, web pages, tests | GPL-3.0-only | `LICENSE` |
| The PHASE engine's waveforms: a C port of the oscillator of CrispyZebra (<https://github.com/hugelton/CrispyZebra>) | GPL-3.0 | `firmware/src/eng_phase.c` |
| The DRUM voices and kit | GPL-3.0-only | `firmware/src/drum_voice.c`, `firmware/src/eng_drum.c` |
| The Hügelton Sample Pack: Felucca's drum sounds, made by `tools/gen_waves.py`, from which the SLICE engine's BREAK is built (not CC0) | GPL-3.0-only | `tools/gen_waves.py` |
| The controls picture | GPL-3.0-only | `docs/controls.jpg` |
| The Fukiai icon font (<https://github.com/hugelton/Fukiai>): the firmware's icons (rasterised at build time by `tools/gen_aa_icons.py`) and the web editor's | MIT | `web/fukiai.ttf`, `LICENSES/MIT-Fukiai.txt`, `web/FUKIAI-LICENSE.txt` |

## Third-party material

| What | Licence | Where |
| --- | --- | --- |
| Exo 2 font by Natanael Gama: the UI text, rasterised into the firmware at build time (`tools/gen_aa_font.py --preset exo2`; the generated tables are not offered as a font and are not named Exo, the Reserved Font Name) | SIL OFL 1.1 | `assets/fonts/Exo2-Medium.otf`, `assets/fonts/Exo2-SemiBold.otf`, `LICENSES/OFL-Exo2.txt` |
| Inter Tight font by The Inter Project Authors: the keycap pills, rasterised into the firmware at build time (`tools/gen_aa_font.py`; the generated tables are not offered as a font, and the font declares no Reserved Font Name) | SIL OFL 1.1 | `assets/fonts/InterTight[wght].ttf`, `LICENSES/OFL-InterTight.txt` (also `assets/fonts/OFL.txt`) |
| Instrument samples (Versilian Studios VSCO-2 Community Edition, VCSL): the SAMPLE sets, also the SLICE engine's PIANO (the PIANO set's middle C) | CC0 1.0 | `assets/samples-cc0/`, provenance in `ATTRIBUTION.txt` there |
| DaisySP by Electrosmith, Corp and Emilie Gillet (<https://github.com/electro-smith/DaisySP>): the PHYS engine's modal and string models and the resonator, ported to fixed point | MIT | `firmware/src/phys_dsp.c`, `LICENSES/MIT-DaisySP.txt` |
| Rings by Emilie Gillet (<https://github.com/pichenettes/eurorack>): the PHYS engine's sympathetic strings, ported to fixed point | MIT | `firmware/src/phys_symp.c`, `LICENSES/MIT-Rings.txt` |
| Open303 by Robin Schmidt (RS-MET) (<https://github.com/RobinSchmidt/Open303>): the NANO machine's 303 voice (the ACID engine's; signal path, filter, envelopes), as a float / no-libm C port by way of fm1-x0x's `dsp/bass303` (GPL-3.0; itself after schwung-303, GPL-3.0, Devilfish ranges after jc303 by midilab) | MIT (Open303 parts); the port and the RAT drive model (after davemollen/dm-Rat, GPL-3.0) are GPL-3.0 | `firmware/src/bass303.c`, `firmware/src/bass303.h`, `firmware/src/fastmath.h`, `LICENSES/MIT-Open303.txt` |
| Ultramaster KR-106 by Karl LaRocca (kayrockscreenprinting) (<https://github.com/kayrockscreenprinting/ultramaster_kr106>): the DRIFT engine's Juno voice (the OTA ladder, the polyBLEP DCO, drift and variance, the HPF, the half-band resampler), as a float / no-libm C port; the half-band's coefficients are Laurent de Soras' HIIR (WTFPL) | GPL-3.0 (compatible with, and part of, Felucca's GPL-3.0-only) | `firmware/src/dsp_va.c`, `firmware/src/eng_drift.c`, `LICENSES/GPL-3-KR106.txt` |
| MAME's uPD933 by Devin Acker (<https://github.com/mamedev/mame>, `src/devices/sound/upd933.cpp`): the CZ-Z machine's voice, the NEC/Casio uPD933 phase-distortion chip (its transfer and window functions, cosine, level, ring modulation, pitch limit on the DCW), as a C port held sample for sample to the original; the original file is built on the host as the reference | BSD-3-Clause (the original, unmodified in tests/cz_ref/); the port keeps its notice and is distributed under GPL-3.0-only, which BSD-3-Clause allows | `firmware/src/cz_core.h`, `firmware/src/eng_cz.c`, `tests/cz_ref/upd933.cpp`, `tests/cz_ref/upd933.h`, `LICENSES/BSD-3-MAME-upd933.txt` |
| Melodee by Kerem Kilic (Ellic Studio), a Felucca firmware for the FM-1: its Prophet-5 engine (PROPHET: the oscillators, the SSI / Curtis filters, Poly-Mod, the wheel LFO, the envelopes, Vintage) and its curves fitted to a Rev-4 recording, ported to the PRO-5 machine | GPL-3.0-only | `firmware/src/eng_pro5.c`, `tools/gen_pro5_tables.py` |
| Sequential Prophet-5/10 factory programs v1.03 (Sequential, 2025; <https://sequential.com/support/download/prophet-5-10-sounds/>): 50 of the 200 programs, their native bytes unchanged, as PRO-5's presets. Sound data for Prophet-5 compatibility; the rights stay with Sequential. Shipped with this attribution at the maintainer's decision (2026-12-01), as the JP-Z (Roland) and CZ-Z (Casio) factory data | Sequential's (no licence granted) | `presets/four/pro5.py` (made by `tools/pro5_presets.py` from the `.syx`, which is not in this tree) |
| msfa by Google Inc. and Pascal Gauthier, from Dexed (<https://github.com/asb2m10/dexed>): the FM6 engine's synthesis, ported to integer C (Dexed itself is GPL-3.0; only msfa is used; the FM6 factory patches are Felucca's own) | Apache-2.0 | `firmware/src/fm6_core.c`, `LICENSES/Apache-2.0-msfa.txt` |
| klattsch by Tony Gies (<https://github.com/tgies/klattsch>): design reference for the VOICE engine; no code copied. Formant data from Klatt (1980) / Hillenbrand et al. (1995) | MIT (klattsch) | credit only |
| X0X by charlesvestal (<https://github.com/charlesvestal/fm1-x0x>), a Felucca fork: the design of the browser emulator (the worklet, the device clock driven by its audio, the exports); its files credit it in their headers | GPL-3.0 | `web/emu/` |
| DotGothic16 font by The DotGothic16 Project Authors (<https://github.com/fontworks-fonts/DotGothic16>): the browser emulator's knob labels, served with its page (cut to printable ASCII; the font declares no Reserved Font Name) | SIL OFL 1.1 | `web/emu/fonts/DotGothic16-subset.woff`, `LICENSES/OFL-DotGothic16.txt` (also `web/emu/fonts/OFL.txt`) |
| JieLi AC79 SDK by JieLi Technology: three of its files go into every `.fwsc` package (below); none are in this tree | Apache-2.0 | `LICENSES/Apache-2.0.txt` |

On the device, HOME held > ABOUT opens the information screen; turning PRESETS scrolls on into
CREDITS, a short list of these authors, licences and source URLs.

## JieLi SDK files in the packages (Apache-2.0)

A `.fwsc` package made by `tools/build.py` (with `tools/fm1pkg_make.py`; this is the package the
web installer installs) holds three unmodified files from the JieLi AC79 SDK
(<https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK>, `cpu/wl82/tools/`). They are read from your SDK
checkout at build time (see BUILDING.md); no SDK files are in this tree.

| File in the package | What it is |
| --- | --- |
| `uboot.boot` | the first-stage boot loader (SPL) |
| `cfg_tool.bin` | the chip configuration block |
| `eq_cfg_hw.bin` | the default hardware EQ table |

They are licensed under the Apache License, Version 2.0 (`LICENSES/Apache-2.0.txt`), not under
the GPL, and their copyright stays with JieLi Technology. The SDK has no NOTICE file. Apache-2.0
files may be distributed together with GPL-3.0 code; Felucca itself stays GPL-3.0-only.

Every distribution of a package carries the licence texts with it: the release folder
(`tools/build.py --release`) and the site (`web/make_site.py`, next to the package in
`firmware/` and linked from the installer page).

## No vendor material

No M-VAVE material is part of Felucca. The firmware links no vendor code and contains no vendor
data, and the packages hold only Felucca and the three SDK files above. The installer's
"Return to official V15" holds only the official file's size and SHA-256: you select the
official firmware file you downloaded yourself, and it is checked and installed in your browser,
never uploaded or redistributed.

## Contributions

Contributions are welcome under GPL-3.0-only.

## Trademarks

"Felucca" and "Hügelton Instruments" are names of Hügelton Instruments.

"M-VAVE" and "FM-1" are trademarks of their respective owners. Felucca is independent
firmware that runs on FM-1 hardware. It is not affiliated with, endorsed by or supported
by those owners.

## Radio

Felucca never enables the Bluetooth / Wi-Fi radio of the hardware.
