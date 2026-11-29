"""What Genvolve's NEW FROM STYLE puts on T1-T8 for each genre (browser).

PARTS: the style's four parts (src/gen.c STYLE_SET / PROFILE parts); the
TRACK card shows INSTRUMENT AS MADE for them. ROLE is the instrument the
part plays like, used to match sheet tracks to it.
EXTRA: the genre's other four, INSTRUMENT + STYLE from src/gen.c EXTRA
(style_extra_role). slots() places all 8 on T1-T8 like style_band() in
src/gen.c: drums on T1, PERC on T5, the rest in order. Keep them in step.
"""
PARTS = {
 "AMBIENT": [("LOW", "BASS"), ("ARP", "ARP"), ("MOTIF", "LEAD"), ("HIGH", "TEXTURE")],
 "DRONE": [("BASS", "BASS"), ("PAD", "PADS"), ("DRIFT", "LEAD"), ("BELLS", "TEXTURE")],
 "DUB TECHNO": [("SUB", "BASS"), ("CHORD", "STAB"), ("DRIFT", "TEXTURE"), ("DRUMS", "DRUMS")],
 "TRIP HOP": [("BASS", "BASS"), ("PAD", "PADS"), ("BELLS", "LEAD"), ("DRUMS", "DRUMS")],
 "MELODIC": [("BASS", "BASS"), ("ARP", "ARP"), ("CALL", "LEAD"), ("ANSWER", "LEAD")],
 "TECHNO": [("KICK", "KICK"), ("HATS", "HATS"), ("BASS", "BASS"), ("STAB", "STAB")],
 "HOUSE": [("BASS", "BASS"), ("CHORDS", "KEYS"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "DEEP HOUSE": [("BASS", "BASS"), ("CHORDS", "KEYS"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "HIP HOP": [("BASS", "BASS"), ("KEYS", "KEYS"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "LO-FI": [("BASS", "BASS"), ("KEYS", "KEYS"), ("MELODY", "LEAD"), ("DRUMS", "DRUMS")],
 "FUNK": [("BASS", "BASS"), ("KEYS", "KEYS"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "DRUM N BASS": [("SUB", "BASS"), ("PAD", "PADS"), ("STAB", "STAB"), ("DRUMS", "DRUMS")],
 "TRANCE": [("BASS", "BASS"), ("ARP", "ARP"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "SYNTHWAVE": [("BASS", "BASS"), ("ARP", "ARP"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "UK GARAGE": [("BASS", "BASS"), ("ORGAN", "KEYS"), ("LEAD", "LEAD"), ("DRUMS", "DRUMS")],
 "REGGAE": [("BASS", "BASS"), ("SKANK", "KEYS"), ("MELODY", "LEAD"), ("DRUMS", "DRUMS")],
}
EXTRA = {
 "AMBIENT": [("PADS", ""), ("PADS", "DRONE"), ("PERC", ""), ("TEXTURE", "DRONE")],
 "TECHNO": [("PERC", ""), ("SYNTH", ""), ("PADS", "DUB TECHNO"), ("TEXTURE", "")],
 "MELODIC": [("KEYS", ""), ("PADS", ""), ("DRUMS", ""), ("TEXTURE", "")],
 "DRONE": [("PADS", "AMBIENT"), ("TEXTURE", ""), ("ARP", "AMBIENT"), ("PERC", "")],
 "HIP HOP": [("PERC", ""), ("PADS", ""), ("STAB", ""), ("TEXTURE", "")],
 "DRUM N BASS": [("KEYS", ""), ("LEAD", ""), ("PERC", ""), ("TEXTURE", "")],
 "HOUSE": [("PERC", ""), ("STAB", ""), ("PADS", ""), ("ARP", "")],
 "TRIP HOP": [("KEYS", ""), ("PERC", ""), ("TEXTURE", ""), ("STAB", "")],
 "FUNK": [("PERC", ""), ("STAB", ""), ("ARP", ""), ("PADS", "")],
 "DEEP HOUSE": [("PERC", ""), ("PADS", ""), ("STAB", ""), ("TEXTURE", "")],
 "DUB TECHNO": [("PADS", ""), ("PERC", ""), ("SYNTH", ""), ("ARP", "")],
 "TRANCE": [("PADS", ""), ("PERC", ""), ("STAB", ""), ("TEXTURE", "")],
 "SYNTHWAVE": [("PADS", ""), ("STAB", ""), ("PERC", ""), ("TEXTURE", "")],
 "LO-FI": [("PERC", ""), ("PADS", ""), ("TEXTURE", ""), ("ARP", "")],
 "UK GARAGE": [("PERC", ""), ("STAB", ""), ("PADS", ""), ("TEXTURE", "")],
 "REGGAE": [("PERC", ""), ("STAB", ""), ("KEYS", ""), ("TEXTURE", "")],
}


def slots(style):
    """8 entries in T1..T8 order: (entry, is_extra, k, name, role, style).
    entry 0-3 = PARTS[k], 4-7 = EXTRA[k] (the order presets.P lists them in)."""
    ents = [(e, False, e, n, r, "") for e, (n, r) in enumerate(PARTS[style])] + \
           [(4 + k, True, k, r, r, st or style) for k, (r, st) in enumerate(EXTRA[style])]
    drum = next((x for x in ents if x[4] == "DRUMS"), None)
    perc = next((x for x in ents if x[1] and x[4] == "PERC"), None)
    out = [None] * 8
    if drum: out[0] = drum
    if perc: out[4] = perc
    rest = iter(x for x in ents if x is not drum and x is not perc)
    return [o if o else next(rest) for o in out]
