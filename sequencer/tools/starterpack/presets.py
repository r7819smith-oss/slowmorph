"""Setup 1 of each genre: the exact Ableton preset for each of Genvolve's 8.

Listed in band order, NOT track order: the style's 4 parts (band.PARTS), then
its 4 extra instruments (band.EXTRA). band.slots() puts them on T1-T8 (drums
T1, PERC T5).

Each entry is the file's place in Ableton's browser, as found on Roy's Mac
(Live 12 Suite Core Library plus installed Packs), and an optional tip.
  "Instruments/<Device>/<Folder>/<Name>.adv"  -> Library > Instruments > <Device>
  "Drums/<Folder>/<Name>.adg"                  -> Library > Drums
  "Packs/<Pack>/<Folder...>/<Name>.adg"        -> Places > Packs > <Pack>
"""

PERC = ("Drums/Acoustic/Percussion Core Kit.adg",
        "PERC plays its claves (C#1), cabasa (F#1), bongo (A1) and tambourine (C#2).")
KIT = "Its pads already sit where DRUM MAP GM plays: kick C1, snare D1, clap D#1, hats F#1 / A#1."

P = {
 "AMBIENT": [
  ("Instruments/Drift/Bass/Deep Bass.adv", "Keep it low and soft; roll the Filter down if it gets busy."),
  ("Instruments/Drift/Plucked/FM Four Pluck.adv", "Add Echo or a long Reverb after it."),
  ("Instruments/Electric/Piano & Keys/E-Piano MKI Mellow.adv", ""),
  ("Instruments/Collision/Mallets/Bells Glass.adv", ""),
  ("Instruments/Drift/Pad/Bloom Pad.adv", ""),
  ("Instruments/Wavetable/Ambient & Evolving/Drifting Ambient Pad.adv", "Pan it away from the other pad."),
  PERC,
  ("Instruments/Wavetable/Ambient & Evolving/Tones From Nowhere.adv", "Keep it low in the mix."),
 ],
 "DRONE": [
  ("Instruments/Wavetable/Bass/Super Sub Drone Bass.adv", ""),
  ("Instruments/Analog/Synth Pad/Fifth Pad.adv", ""),
  ("Instruments/Meld/Pad/Drivetime Sine.adv", ""),
  ("Instruments/Operator/Mallets/Tubular Bells.adv", "Long Reverb after it."),
  ("Instruments/Meld/Pad/Sines By The Sea.adv", ""),
  ("Instruments/Collision/Ambient & Evolving/Air Of Dread.adv", ""),
  ("Instruments/Collision/Mallets/Bells Mellow.adv", ""),
  ("Drums/Acoustic/Percussion Spirit Kit.adg", "PERC plays its congas and cabasa (C#1, F#1, A1, C#2)."),
 ],
 "DUB TECHNO": [
  ("Instruments/Drift/Bass/Dub Techno Bass.adv", ""),
  ("Instruments/Drift/Plucked/Big Floor Stab.adv", "Echo after it, feedback about 60%, is the dub sound."),
  ("Instruments/Wavetable/Ambient & Evolving/Echoic Chamber.adv", ""),
  ("Drums/Drum Machines/909 Core Kit.adg", KIT),
  ("Instruments/Wavetable/Synth Pad/Atmos Pad.adv", ""),
  PERC,
  ("Instruments/Drift/Synth Rhythmic/Echo Pulse.adv", ""),
  ("Instruments/Operator/Guitar & Plucked/FM Basic Pluck.adv", ""),
 ],
 "TRIP HOP": [
  ("Instruments/Tension/Bass/Upright Ambient Bass.adv", ""),
  ("Instruments/Tension/Strings/Vintage Strings.adv", ""),
  ("Instruments/Collision/Mallets/Vibes Mellow.adv", ""),
  ("Packs/Chop and Swing/Drums/Around The Corner Kit.adg", KIT),
  ("Instruments/Electric/Piano & Keys/E-Piano MKI Dirty.adv", ""),
  ("Drums/Acoustic/Perc Kitchen Kit.adg", "Found-sound kit: pots, knives, a drip and a kettle on the PERC pads."),
  ("Instruments/Wavetable/Ambient & Evolving/Prehistoric VHS.adv", ""),
  ("Packs/Chop and Swing/Sounds/Brass/Old School Stab.adg", ""),
 ],
 "MELODIC": [
  ("Instruments/Analog/Bass/Smooth SQU Bass.adv", ""),
  ("Instruments/Wavetable/Guitar & Plucked/Arpeggiate Me.adv", ""),
  ("Instruments/Meld/Synth Lead/Flutish.adv", ""),
  ("Instruments/Operator/Synth Lead/Sine Vibrato Lead.adv", "Pan it away from the CALL part: call and answer."),
  ("Instruments/Electric/Piano & Keys/E-Piano MKII Bright.adv", ""),
  ("Instruments/Drift/Pad/Morning Chorus Pad.adv", ""),
  ("Drums/Drum Machines/707 Core Kit.adg", KIT),
  ("Instruments/Collision/Mallets/Bells Glass.adv", ""),
 ],
 "TECHNO": [
  ("Instruments/Operator/Synth Percussion/Zapp Kick.adv", "Genvolve's KICK plays one note, A0. If it is too low, set Operator's Transpose to +12."),
  ("Instruments/Operator/Synth Percussion/Analog HiHat Bleep.adv", "Genvolve's HATS play note G2."),
  ("Instruments/Analog/Bass/Saw Filter Bass.adv", ""),
  ("Instruments/Meld/Synth Keys/Stab Twice for Murder.adv", ""),
  PERC,
  ("Instruments/Wavetable/Synth Rhythmic/Neo Post Acid.adv", ""),
  ("Instruments/Wavetable/Synth Pad/Mechanix Pad.adv", "Low in the mix."),
  ("Instruments/Wavetable/Effects/Warehouse Shivers.adv", ""),
 ],
 "HOUSE": [
  ("Instruments/Operator/Bass/House Bass.adv", ""),
  ("Packs/Grand Piano/Sounds/Grand Piano Production/Grand Piano Equal Bright Production.adg", ""),
  ("Instruments/Meld/Synth Lead/Old School Raver.adv", ""),
  ("Drums/Drum Machines/909 Core Kit.adg", KIT),
  PERC,
  ("Instruments/Operator/Piano & Keys/Organ Dance.adv", ""),
  ("Instruments/Analog/Synth Pad/Strings Detuned Pad.adv", ""),
  ("Instruments/Drift/Plucked/Chirp Pluck.adv", ""),
 ],
 "DEEP HOUSE": [
  ("Instruments/Operator/Bass/Housy Bass.adv", ""),
  ("Instruments/Electric/Piano & Keys/E-Piano MKI Mellow.adv", ""),
  ("Instruments/Meld/Synth Lead/Velvet Hourglass.adv", ""),
  ("Drums/Drum Machines/808 Core Kit.adg", KIT),
  ("Drums/Acoustic/Perc Tamuz Kit.adg", "PERC plays its C#1, F#1, A1 and C#2 pads."),
  ("Instruments/Wavetable/Synth Pad/Analog Soft Pad.adv", ""),
  ("Instruments/Meld/Synth Lead/House Chords.adv", ""),
  ("Packs/Voice Box/Instruments/Chromatic Voices/Basic Voices/Chromatic Voice Veronica.adg", ""),
 ],
 "HIP HOP": [
  ("Packs/Chop and Swing/Sounds/Bass/Dusty Bass.adg", ""),
  ("Packs/Chop and Swing/Sounds/Piano & Keys/Smokey Keys.adg", ""),
  ("Packs/Chop and Swing/Sounds/Mallets/Dilla Marimba.adg", ""),
  ("Drums/Sampled/Boom Bap Kit.adg", KIT),
  ("Drums/Acoustic/Perc Kitchen Kit.adg", "Found-sound kit: pots, knives, a drip and a kettle on the PERC pads."),
  ("Instruments/Tension/Strings/Ensemble Strings.adv", ""),
  ("Packs/Chop and Swing/Sounds/Brass/Old School Stab.adg", ""),
  ("Instruments/Operator/Synth Voices/Choir Reverb.adv", ""),
 ],
 "LO-FI": [
  ("Instruments/Simpler/Bass/Upright Bass.adv", ""),
  ("Packs/Beat Tools/Sounds/Piano & Keys/Vintage Vinyl Jazz.adg", ""),
  ("Packs/Chop and Swing/Sounds/Mallets/LoFi FM EP.adg", ""),
  ("Packs/Chop and Swing/Drums/Zoned Kit.adg", KIT),
  ("Drums/Acoustic/Perc Kitchen Kit.adg", "Found-sound kit: pots, knives, a drip and a kettle on the PERC pads."),
  ("Instruments/Wavetable/Synth Pad/Organic Lo-Fi Pad.adv", ""),
  ("Instruments/Wavetable/Ambient & Evolving/Prehistoric VHS.adv", ""),
  ("Instruments/Collision/Mallets/Music Box Basic.adv", ""),
 ],
 "FUNK": [
  ("Instruments/Tension/Bass/Slap Bass.adv", ""),
  ("Instruments/Tension/Piano & Keys/Clav Wah.adv", ""),
  ("Instruments/Wavetable/Synth Lead/Funk Wah Solo.adv", ""),
  ("Drums/Sampled/That Feel Kit.adg", KIT),
  PERC,
  ("Instruments/Wavetable/Brass/Matrix Horns.adv", ""),
  ("Instruments/Tension/Guitar & Plucked/Strat Muted Guitar.adv", ""),
  ("Packs/Electric Keyboards/Sounds/Tonewheel Organ/Organ Funk Shimmer.adg", ""),
 ],
 "DRUM N BASS": [
  ("Instruments/Operator/Bass/Sub Sine Bass.adv", ""),
  ("Instruments/Tension/Ambient & Evolving/Slow String Pad.adv", ""),
  ("Instruments/Electric/Piano & Keys/E-Piano MKII Hollow.adv", ""),
  ("Drums/Sampled/Driller Kit.adg", KIT + " Drum Buss after it for crunch."),
  ("Packs/Grand Piano/Sounds/Grand Piano Production/Grand Piano Equal Mellow Production.adg", ""),
  ("Instruments/Sampler/Synth Lead/DnB Tools 1 Lead.adv", ""),
  PERC,
  ("Instruments/Wavetable/Ambient & Evolving/Spacey Ambient Pad.adv", ""),
 ],
 "TRANCE": [
  ("Instruments/Analog/Bass/Saw Filter Bass.adv", ""),
  ("Instruments/Wavetable/Guitar & Plucked/Velo-Rezzo Plucks.adv", ""),
  ("Instruments/Wavetable/Synth Lead/Saw Stack.adv", "Delay 1/8 dotted after it."),
  ("Drums/Drum Machines/909 Core Kit.adg", KIT),
  ("Instruments/Wavetable/Synth Pad/Silver Surfer.adv", ""),
  PERC,
  ("Instruments/Meld/Synth Lead/Happy Chords.adv", ""),
  ("Instruments/Wavetable/Effects/Riser Windup Light.adv", ""),
 ],
 "SYNTHWAVE": [
  ("Instruments/Wavetable/Bass/Jupiter Plus Bass.adv", ""),
  ("Instruments/Wavetable/Synth Keys/Classic Juno Wave.adv", ""),
  ("Instruments/Wavetable/Synth Lead/Sync Juno Lead.adv", ""),
  ("Drums/Drum Machines/LD Core Kit.adg", KIT + " Big Reverb on the snare for the 80s sound."),
  ("Instruments/Wavetable/Synth Pad/Somewhere Deep In The 80's.adv", ""),
  ("Instruments/Analog/Brass/80s VCO Brass.adv", ""),
  ("Drums/Drum Machines/DMX Core Kit.adg", "PERC plays its rimshot, closed hat, low tom and crash."),
  ("Instruments/Drift/Pad/Star Talk Pad.adv", ""),
 ],
 "UK GARAGE": [
  ("Instruments/Wavetable/Bass/Sub Terrain.adv", ""),
  ("Instruments/Operator/Piano & Keys/Organ Dance.adv", ""),
  ("Instruments/Operator/Synth Lead/FM Short Lead.adv", ""),
  ("Drums/Electronic/Garage Kit.adg", KIT),
  ("Drums/Acoustic/Perc Tamuz Kit.adg", "PERC plays its C#1, F#1, A1 and C#2 pads."),
  ("Instruments/Meld/Synth Lead/House Chords.adv", ""),
  ("Instruments/Wavetable/Synth Pad/Anna Pad.adv", ""),
  ("Packs/Voice Box/Instruments/Chromatic Voices/Basic Voices/Chromatic Voice Issara.adg", ""),
 ],
 "REGGAE": [
  ("Instruments/Operator/Bass/Selekta Bass.adv", ""),
  ("Instruments/Tension/Guitar & Plucked/Reggae Chords Guitar.adv", ""),
  ("Instruments/Wavetable/Synth Lead/Air Flute Magnus.adv", ""),
  ("Drums/Electronic/Dancehall 80s Kit.adg", KIT + " The rim pad (C#1) gives the one-drop cross-stick."),
  PERC,
  ("Instruments/Analog/Brass/Horn2 Hollow Brass.adv", ""),
  ("Packs/Electric Keyboards/Sounds/Tonewheel Organ/Basic Tonewheel Organ.adg", ""),
  ("Instruments/Operator/Effects/Dub Filter FX.adv", ""),
 ],
}

def place(path):
    """('Operator/Zapp Kick.adv', 'Library > Instruments > Operator > Synth Percussion')"""
    parts = path.split("/")
    name = parts[-1]
    if parts[0] == "Instruments":
        return f"{parts[1]}/{name}", "Library > Instruments > " + " > ".join(parts[1:-1])
    if parts[0] == "Drums":
        return f"Drum Rack/{name}", "Library > Drums > Drum Rack > " + " > ".join(parts[1:-1])
    return f"{parts[1]}/{name}", "Places > Packs > " + " > ".join(parts[1:-1])
