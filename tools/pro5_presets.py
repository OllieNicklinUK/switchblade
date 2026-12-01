#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""PRO-5's 50 presets from Sequential's Prophet-5/10 v1.03 factory programs -> presets/four/pro5.py.

  tools/pro5_presets.py [SYX] [OUT.py]

SYX: P5_Factory_Programs_USER_v1.03.syx (default: the copy in D:/Switchblade/melodee-main/assets/prophet5-factory, Melodee's
unmodified file; Sequential's archive at sequential.com/support/download/prophet-5-10-sounds/). It is not in this repository:
the converted programs are (presets/four/pro5.py), as JP-Z's are (tools/jpz_presets.py). Sequential's patch data: CREDITS.md.

A program frame: F0 01 32 02 group program, 152 packed bytes (7-bit groups, the high bits first), F7 -> 133 raw bytes
(Melodee's prophet_patch.c p5_patch_decode). The plan's 50 (d:/Switchblade/2026-11-29-pro5-engine.md 3.4) by group / bank /
program; each decoded name must be the one the plan lists. Kept per preset: raw[0..54] (the panel), raw[86] BEND,
raw[87] RETRIGGER (57 bytes, exact); env = the amp ADSR (raw 44 46 48 50: the ENV page shows it, eng_pro5.c reads it;
with the program's RELEASE switch off, REL is 16, the short release Melodee gives it)."""
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SYX = Path("D:/Switchblade/melodee-main/assets/prophet5-factory/prophet5-v1.03.syx")
SHA256 = "1d6e9dec2753a08ac6d07b98f0f4e755e33b41de11dc3bed46fa23217619d232"   # Melodee's assets/prophet5-factory/README.md
OUT = ROOT / "presets" / "four" / "pro5.py"

PICK = [   # (gbp, Sequential's name, ours, category): the plan's 3.4; 11 swapped after the user's audition (2026-11-30)
    (111, "It's a Prophet 5", "PROPHET 5", "KEYS"), (113, "Forever Keys", "FOREVER", "KEYS"),
    (123, "Clavicle", "CLAVICLE", "KEYS"), (213, "Reed EP", "REED EP", "KEYS"),
    (236, "Vintage Wurly", "WURLY", "KEYS"), (533, "ELECTRIC PIANO I", "E.PIANO I", "KEYS"),
    (234, "Harpsi-Vibe", "HARPSIVIBE", "KEYS"), (122, "PDG Organ", "PDG ORGAN", "KEYS"),
    (311, "Pulse Pluck", "PULSEPLUCK", "KEYS"), (425, "Pretty Pluck", "PRETTY PLK", "KEYS"),
    (441, "Leslied", "LESLIED", "KEYS"), (513, "MUTED CLAVINET", "MUTED CLAV", "KEYS"),
    (116, "Stabby Brass", "STAB BRASS", "BRASS"), (423, "Iconic Brass", "ICON BRASS", "BRASS"),
    (336, "Soft Brass", "SOFT BRASS", "BRASS"), (117, "No Whining", "NO WHINING", "LEAD"),
    (223, "Hum-Along Solo", "HUM ALONG", "LEAD"), (253, "Morse Code Lead", "MORSE LEAD", "LEAD"),
    (328, "Skreamer Solo", "SKREAMER", "LEAD"), (335, "Velo Res Lead 2", "VELO RES", "LEAD"),
    (231, "Aggro Synth", "AGGRO", "LEAD"), (131, "Synchrotrill", "SYNCHROTRL", "LEAD"),
    (532, "SYNC II", "SYNC II", "LEAD"), (521, "UNISON GLIDE W RES", "UNI GLIDE", "LEAD"),
    (443, "Naive Melody", "NAIVE MEL", "LEAD"), (357, "FM Clarinet", "CLARINET", "LEAD"),
    (127, "Reedy String Pad", "REEDY PAD", "STRINGS"), (242, "80s Horror Strings", "80S HORROR", "STRINGS"),
    (345, "Soft Swell", "SOFT SWELL", "STRINGS"), (421, "Old String Machine", "OLD STRING", "STRINGS"),
    (512, "LOW STRINGS", "LOW STRING", "STRINGS"), (534, "HIGH STRINGS", "HI STRINGS", "STRINGS"),
    (226, "Midnight PWM", "MIDNIGHT", "ATMOS"), (235, "Instability Pad", "INSTABLE", "ATMOS"),
    (212, "Tangerine Chrch Thm", "TANGERINE", "ATMOS"), (424, "Sync Swellpad", "SYNC SWELL", "ATMOS"),
    (217, "Choral Voices", "CHORAL", "ATMOS"), (541, "PULSE WIDTH MOD", "PWM PAD", "ATMOS"),
    (331, "Dream of Orgonon", "ORGONON", "ATMOS"), (135, "Bass Face", "BASS FACE", "BASS"),
    (146, "Tumescent Bass", "TUMESCENT", "BASS"), (216, "Fat Poly Bass", "FAT POLY", "BASS"),
    (316, "Uptight Bass", "UPTIGHT", "BASS"), (333, "Impact Bass", "IMPACT", "BASS"),
    (347, "Lagoon Bass", "LAGOON", "BASS"), (427, "Feature My Bass", "FEATURE", "BASS"),
    (447, "Tight Bass (556?)", "TIGHT BASS", "BASS"), (433, "Bassment", "BASSMENT", "BASS"),
    (244, "House Mover", "HOUSE MOVR", "BASS"), (251, "J3 808", "J3 808", "BASS"),
]
FX = dict(KEYS=(0, 0, 0, 20), BRASS=(0, 0, 0, 20), LEAD=(0, 0, 16, 16), STRINGS=(0, 0, 0, 40), ATMOS=(0, 0, 0, 48),
          BASS=(0, 0, 0, 0))   # DIST CHORUS DELAY REVERB: dry as the Prophet, a little space on the pads
KEEP = list(range(55)) + [86, 87]
# each preset's level trim, half dB (eng_pro5.c PRO5_TRIM): the loudest ~93 ms of a held C4 (the preset audit's measure),
# taken at a low LEVEL so the master limiter stays out of it, brought to the bank's median. Measured: the scratch
# levels harness on tests/pro5_test.c play(); re-measure after a change of the engine or the picks
TRIM = {   # measured 2026-11-30 (median 41.1 dB at LEVEL 30): the unison stacks sat 13..18 dB over it, into the limiter;
          # then the preset audit (tools/gen_preset_levels.py, LEVEL 100): LESLIED MUTED CLAV PWM PAD SYNC II TUMESCENT HI STRINGS raised
    "PROPHET 5": -1, "FOREVER": -1, "CLAVICLE": -3, "REED EP": 5, "WURLY": 10, "E.PIANO I": 2, "HARPSIVIBE": 2,
    "PDG ORGAN": 3, "PULSEPLUCK": 2, "PRETTY PLK": 1, "LESLIED": 41, "MUTED CLAV": 31, "STAB BRASS": 11, "ICON BRASS": 3,
    "SOFT BRASS": 5, "NO WHINING": -26, "HUM ALONG": -27, "MORSE LEAD": -25, "SKREAMER": -27, "VELO RES": -9, "AGGRO": 2,
    "SYNCHROTRL": 0, "SYNC II": 22, "UNI GLIDE": 7, "NAIVE MEL": -2, "CLARINET": 0, "REEDY PAD": 2, "80S HORROR": 0,
    "SOFT SWELL": 4, "OLD STRING": -5, "LOW STRING": 8, "HI STRINGS": 20, "MIDNIGHT": 0, "INSTABLE": -1, "TANGERINE": -2,
    "SYNC SWELL": -2, "CHORAL": 10, "PWM PAD": 30, "ORGONON": -4, "BASS FACE": -6, "TUMESCENT": 20, "FAT POLY": -4,
    "UPTIGHT": -4, "IMPACT": -25, "LAGOON": -10, "FEATURE": -27, "TIGHT BASS": -37, "BASSMENT": -9, "HOUSE MOVR": -22,
    "J3 808": -29,
}


def frames(data):
    i, out = 0, []
    while i < len(data):
        if data[i] != 0xF0:
            i += 1
            continue
        j = data.index(0xF7, i)
        out.append(data[i:j + 1])
        i = j + 1
    return out


def decode(f):
    """one single-program frame -> (group, program, 133 raw bytes)"""
    if len(f) != 159 or f[:4] != bytes([0xF0, 1, 0x32, 2]) or f[-1] != 0xF7:
        raise SystemExit(f"pro5_presets: not a v1.03 program frame ({len(f)} bytes)")
    packed, raw, p = f[6:-1], [], 0
    while p < len(packed):
        m = packed[p]
        p += 1
        for j in range(7):
            if p >= len(packed) or len(raw) >= 133:
                break
            raw.append(packed[p] | ((m >> j) & 1) << 7)
            p += 1
    if len(raw) != 133:
        raise SystemExit("pro5_presets: a frame did not unpack to 133 bytes")
    return f[4], f[5], raw


def main():
    syx = Path(sys.argv[1]) if len(sys.argv) > 1 else SYX
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else OUT
    data = syx.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA256:
        raise SystemExit(f"pro5_presets: {syx} is not Sequential's v1.03 USER bank (SHA-256)")
    progs = {}
    for f in frames(data):
        g, pr, raw = decode(f)
        progs[(g + 1) * 100 + (pr // 8 + 1) * 10 + pr % 8 + 1] = raw   # group 0.., program 0..39 -> "111".."558"
    if len(progs) != 200:
        raise SystemExit(f"pro5_presets: {len(progs)} programs, not 200")
    L = ["# generated by tools/pro5_presets.py from Sequential's Prophet-5/10 v1.03 factory programs: do not edit",
         "# (Sequential's patch data; CREDITS.md). PRO-5 (eng_pro5.c): raw = the program's native bytes 0..54, BEND (86),",
         "# RETRIGGER (87), exact; e = offsets on the program (0 = as stored: MIX TUNB PW PMOD CUT RES LFO VINT);",
         "# env = the program's amp ADSR (the ENV page; eng_pro5.c reads it); fenv = the offset on its filter envelope's amount.",
         "", "PRESETS = ["]
    for gbp, seq, name, cat in PICK:
        raw = progs[gbp]
        got = bytes(c if 32 <= c <= 126 else 32 for c in raw[65:85]).decode().rstrip()
        if got != seq:
            raise SystemExit(f"pro5_presets: {gbp} is {got!r}, the plan says {seq!r}")
        env = [min(raw[k], 127) for k in (44, 46, 48, 50)]
        if not raw[51]:                                  # RELEASE off: the Prophet's short release (Melodee's 16)
            env[3] = 16
        L.append(f"    dict(name={name!r}, cat={cat!r}, gbp={gbp}, e=[0] * 8, env={env}, fenv=0, mono=0, fx={FX[cat]},   # {seq}")
        L.append(f"         trim={TRIM.get(name, 0)}, raw={[raw[k] for k in KEEP]}),")
    L.append("]")
    out.write_text("\n".join(L) + "\n")
    print(f"pro5_presets: {len(PICK)} programs -> {out}")


if __name__ == "__main__":
    main()
