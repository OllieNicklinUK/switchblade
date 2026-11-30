# PRO-5: Melodee's Prophet-5 engine (eng_pro5.c; the plan d:/Switchblade/2026-11-29-pro5-engine.md). 50 of Sequential's 200
# Prophet-5/10 v1.03 factory programs (Sequential's patch data, attributed in CREDITS.md / LICENSING.md), chosen in the plan
# section 3.4; "gbp" is Sequential's group / bank / program number.
#
# P1 (2026-11-29): the names, categories and order are final. The values are placeholders: every e is 0 (an offset on the
# program, 0 = the program itself), env / fx by category. P3's converter (tools/pro5_presets.py) writes this file again from
# the native bank, with each program's amp ADSR, its glide, mono and the P5_PX extras.
# e = [MIX, TUNB, PW, PMOD, CUT, RES, LFO, VINT]: offsets on the program's own values (eng_pro5.c ENG_PRO5); fenv is the
# offset on its filter envelope's amount (the common ENV, HOME's K3)

ENV = dict(KEYS=[0, 80, 40, 60], BRASS=[20, 70, 90, 50], LEAD=[0, 60, 110, 40],
           STRINGS=[70, 90, 110, 90], ATMOS=[80, 100, 110, 100], BASS=[0, 60, 90, 30])
FX = dict(KEYS=(0, 0, 0, 20), BRASS=(0, 0, 0, 20), LEAD=(0, 0, 16, 16),
          STRINGS=(0, 0, 0, 40), ATMOS=(0, 0, 0, 48), BASS=(0, 0, 0, 0))

P = [   # (gbp, Sequential's name, ours, category)
    (111, "It's a Prophet 5", "PROPHET 5", "KEYS"),
    (113, "Forever Keys", "FOREVER", "KEYS"),
    (123, "Clavicle", "CLAVICLE", "KEYS"),
    (213, "Reed EP", "REED EP", "KEYS"),
    (236, "Vintage Wurly", "WURLY", "KEYS"),
    (533, "ELECTRIC PIANO I", "E.PIANO I", "KEYS"),
    (234, "Harpsi-Vibe", "HARPSIVIBE", "KEYS"),
    (122, "PDG Organ", "PDG ORGAN", "KEYS"),
    (311, "Pulse Pluck", "PULSEPLUCK", "KEYS"),
    (425, "Pretty Pluck", "PRETTY PLK", "KEYS"),
    (136, "Antique Bell", "ANTIQ BELL", "KEYS"),
    (116, "Stabby Brass", "STAB BRASS", "BRASS"),
    (423, "Iconic Brass", "ICON BRASS", "BRASS"),
    (117, "No Whining", "NO WHINING", "LEAD"),
    (124, "Blow by Blow", "BLOW BLOW", "LEAD"),
    (223, "Hum-Along Solo", "HUM ALONG", "LEAD"),
    (253, "Morse Code Lead", "MORSE LEAD", "LEAD"),
    (318, "Dirty Lead", "DIRTY LEAD", "LEAD"),
    (328, "Skreamer Solo", "SKREAMER", "LEAD"),
    (335, "Velo Res Lead 2", "VELO RES", "LEAD"),
    (231, "Aggro Synth", "AGGRO", "LEAD"),
    (131, "Synchrotrill", "SYNCHROTRL", "LEAD"),
    (532, "SYNC II", "SYNC II", "LEAD"),
    (521, "UNISON GLIDE W RES", "UNI GLIDE", "LEAD"),
    (317, "Ravecave", "RAVECAVE", "LEAD"),
    (127, "Reedy String Pad", "REEDY PAD", "STRINGS"),
    (214, "Cars Strings", "CARS STRNG", "STRINGS"),
    (242, "80s Horror Strings", "80S HORROR", "STRINGS"),
    (345, "Soft Swell", "SOFT SWELL", "STRINGS"),
    (421, "Old String Machine", "OLD STRING", "STRINGS"),
    (512, "LOW STRINGS", "LOW STRING", "STRINGS"),
    (226, "Midnight PWM", "MIDNIGHT", "ATMOS"),
    (235, "Instability Pad", "INSTABLE", "ATMOS"),
    (246, "Vocal Pad", "VOCAL PAD", "ATMOS"),
    (212, "Tangerine Chrch Thm", "TANGERINE", "ATMOS"),
    (424, "Sync Swellpad", "SYNC SWELL", "ATMOS"),
    (217, "Choral Voices", "CHORAL", "ATMOS"),
    (458, "End Credits", "END CREDIT", "ATMOS"),
    (114, "Funk Bass II", "FUNK BASS", "BASS"),
    (135, "Bass Face", "BASS FACE", "BASS"),
    (146, "Tumescent Bass", "TUMESCENT", "BASS"),
    (216, "Fat Poly Bass", "FAT POLY", "BASS"),
    (224, "Fat Bass Stack", "BASS STACK", "BASS"),
    (316, "Uptight Bass", "UPTIGHT", "BASS"),
    (333, "Impact Bass", "IMPACT", "BASS"),
    (347, "Lagoon Bass", "LAGOON", "BASS"),
    (427, "Feature My Bass", "FEATURE", "BASS"),
    (442, "Bull By The Horns", "BULL HORNS", "BASS"),
    (447, "Tight Bass (556?)", "TIGHT BASS", "BASS"),
    (528, "BASS IN FIFTHS", "FIFTHS", "BASS"),
]

PRESETS = [dict(name=n, cat=c, gbp=g, e=[0] * 8, env=ENV[c], fenv=0, mono=1 if c in ("LEAD", "BASS") else 0, fx=FX[c])
           for g, _, n, c in P]
