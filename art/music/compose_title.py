#!/usr/bin/env python3
"""compose_title.py: "Starlight over the Sea", the Stars Deluxe title theme. An original
composition written as code: General MIDI notes, one track per instrument.

    python3 art/music/compose_title.py          -> art/music/stars-deluxe-title.mid (+ .json)
    python3 art/music/compose_title.py STEMDIR  -> also the render score (intro + loop twice)
                                                   as one MIDI file per instrument, for render.py

Mood: a dreamy night sky, wonder and twinkle (not a fanfare). 96 BPM, E major, 4/4.

  pickup (1.5 beats)  a harp glissando, a soft concert-cymbal swell and a rising sparkle
  bar 1               the BLOOM on beat 1 at 0.9375 s, when the title logo lands (950 ms): a
                      tubular bell, a belltree, a rolled celesta/glockenspiel cluster, the pad
                      and the choir opening up on a Lydian E chord; a music-box hint of the hook
  bar 2               the turnaround: bVI - bVII (C - D) into E. Bar 34 is the same bar, note
                      for note, so the loop's join is seamless.
  bars 3-10   A       the hook on celesta over harp arpeggios, a pad and a tonic pedal
  bars 11-18  A'      the hook again with a new ending; flute joins, glockenspiel, soft horns
  bars 19-26  B       the bridge: longer notes, choir "oohs", music-box answers; bVI - bVII of
                      F# (D - E) lifts the key a whole step
  bars 27-34  A''     the hook in F# major with strings, choir and a synth sparkle; bar 34 is the
                      turnaround back home
  loop: bars 3-34, 5.9375 s to 85.9375 s (the pickup, bloom and first turnaround play once)

Pokémon fingerprints kept on purpose (all generic idioms, nothing copied from a real piece): a
major key, the bVI - bVII - I lift, a hook that opens with a rising leap and fills in stepwise, and
2-bar question-and-answer phrases. No melody, chord sequence or arrangement is taken from any
existing piece.
"""
import json, os, random, struct, sys

PPQ = 480
BPM = 96
HERE = os.path.dirname(os.path.abspath(__file__))
PICKUP = 1.5                       # beats before bar 1
LOOP_FROM, LOOP_TO = 3, 35         # bars: the loop is bars 3..34
rng = random.Random(1225)          # humanisation is fixed, so every render is the same

def bar(b, beat=0.0):
    return PICKUP + 4 * (b - 1) + beat
def secs(beats):
    return beats * 60.0 / BPM

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
def n(name):
    p, i = NAMES[name[0]], 1
    while i < len(name) and name[i] in "#b":
        p += 1 if name[i] == "#" else -1
        i += 1
    return 12 * (int(name[i:]) + 1) + p

# --- tracks ---------------------------------------------------------------------------------------
class Track:
    """One instrument on one MIDI channel. Volume, pan, reverb and chorus are written as
    controllers at the start (so a DAW such as GarageBand opens it balanced)."""
    def __init__(self, name, ch, program, bank=0, volume=100, pan=64, reverb=90, chorus=0, drums=False):
        self.name, self.ch, self.program, self.bank = name, ch, program, bank
        self.volume, self.pan, self.reverb, self.chorus, self.drums = volume, pan, reverb, chorus, drums
        self.ev = []                       # (tick, order, bytes): order puts offs before ons
    def _t(self, beat):
        return max(0, int(round(beat * PPQ)))
    def note(self, beat, dur, pitch, vel, jitter_ms=0.0, late_only=False):
        j = 0.0
        if jitter_ms:
            j = rng.uniform(0 if late_only else -jitter_ms, jitter_ms) / 1000.0 * BPM / 60.0
        t0, t1 = self._t(beat + j), self._t(beat + dur) - 6
        vel = max(1, min(127, int(round(vel))))
        if t1 <= t0:
            t1 = t0 + 12
        self.ev.append((t0, 2, bytes([0x90 | self.ch, pitch, vel])))
        self.ev.append((t1, 0, bytes([0x80 | self.ch, pitch, 0])))
    def cc(self, beat, num, value):
        self.ev.append((self._t(beat), 1, bytes([0xB0 | self.ch, num, max(0, min(127, int(value)))])))
    def ramp(self, beat, beats, num, v0, v1, steps_per_beat=8):
        k = max(1, int(beats * steps_per_beat))
        for i in range(k + 1):
            self.cc(beat + beats * i / k, num, v0 + (v1 - v0) * i / k)
    def header(self):
        out = [bytes([0xB0 | self.ch, 0, self.bank])]
        if self.program is not None:
            out.append(bytes([0xC0 | self.ch, self.program]))
        out += [bytes([0xB0 | self.ch, 7, self.volume]), bytes([0xB0 | self.ch, 10, self.pan]),
                bytes([0xB0 | self.ch, 91, self.reverb]), bytes([0xB0 | self.ch, 93, self.chorus]),
                bytes([0xB0 | self.ch, 11, 100]), bytes([0xB0 | self.ch, 64, 0])]
        return out

def vlq(x):
    b = [x & 0x7F]; x >>= 7
    while x:
        b.append(0x80 | (x & 0x7F)); x >>= 7
    return bytes(reversed(b))

def track_chunk(name, header, events, end_tick):
    out = bytearray()
    nm = name.encode()
    out += vlq(0) + b"\xFF\x03" + vlq(len(nm)) + nm
    for e in header:
        out += vlq(0) + e
    last = 0
    for t, _, e in sorted(events, key=lambda x: (x[0], x[1])):
        if t > end_tick:
            continue
        out += vlq(t - last) + e
        last = t
    out += vlq(max(0, end_tick - last)) + b"\xFF\x2F\x00"
    return b"MTrk" + struct.pack(">I", len(out)) + bytes(out)

def tempo_chunk(end_tick, markers):
    out = bytearray(b"\x00\xFF\x03\x0BStars Title")
    out += b"\x00\xFF\x51\x03" + struct.pack(">I", int(60_000_000 / BPM))[1:]
    out += b"\x00\xFF\x58\x04\x04\x02\x18\x08"                 # 4/4
    out += b"\x00\xFF\x59\x02\x04\x00"                         # E major
    last = 0
    for t, txt in markers:
        out += vlq(t - last) + b"\xFF\x06" + vlq(len(txt)) + txt
        last = t
    out += vlq(max(0, end_tick - last)) + b"\xFF\x2F\x00"
    return b"MTrk" + struct.pack(">I", len(out)) + bytes(out)

#                Track(name,               ch, program, bank, volume, pan, reverb, chorus)
celesta = Track("Celesta (hook)",           0, 8,   0, 112, 54, 92)
flute   = Track("Flute",                    1, 73,  0, 92,  74, 74)
musicbox = Track("Music box",               2, 10,  0, 92,  44, 100)
glock   = Track("Glockenspiel",             3, 9,   0, 70,  88, 100)
harp    = Track("Harp",                     4, 46,  0, 96,  36, 92)
strings = Track("Strings",                  5, 49,  0, 88,  64, 100, 10)
pad     = Track("Halo pad",                 6, 94,  0, 70,  64, 104, 36)
choir   = Track("Choir ahh",                7, 52,  0, 78,  64, 108, 12)
oohs    = Track("Voice oohs",               8, 53,  0, 74,  70, 104, 10)
perc    = Track("Orchestral percussion",    9, 48,  0, 84,  70, 100, 0, drums=True)
sparkle = Track("Sparkle synth",           10, 98,  0, 62,  64, 110, 20)
basses  = Track("Basses",                  11, 43,  0, 82,  60, 70)
bells   = Track("Tubular bells",           12, 14,  0, 70,  58, 104)
horns   = Track("Horns (soft swells)",     13, 60,  0, 74,  40, 96)
TRACKS = [celesta, flute, musicbox, glock, harp, strings, pad, choir, oohs, perc, sparkle,
          basses, bells, horns]

# Orchestral kit notes (GeneralUser GS percussion map)
CYMBAL, CYMBAL2, BELLTREE, TRIANGLE = 59, 57, 84, 81

# --- harmony --------------------------------------------------------------------------------------
# A chord is (bass note, pad intervals above the bass's octave-3 root, harp tones).
KINDS = {
    "add9": [0, 7, 14, 16],  "maj7": [0, 7, 11, 16], "m7": [0, 7, 10, 15],
    "sus4": [0, 5, 7, 14],   "sus2": [0, 7, 14, 19], "maj": [0, 7, 12, 16],
    "lyd":  [2, 6, 9, 14],   # II over I: the Lydian #4 colour (F#/E in E)
    "bloom": [0, 7, 11, 16, 18],
}
def chord(root, kind):
    r = n(root + "3")
    if r < n("C#3"):
        r += 12
    pad_notes = [r + i for i in KINDS[kind]]
    pcs = sorted(set(i % 12 for i in KINDS[kind] + ([0] if kind != "lyd" else [0, 2])))
    return {"root": r, "pad": pad_notes, "pcs": pcs, "kind": kind}

def bass_of(c):
    """The chord's root for the basses, between A1 and G#2."""
    low = c["root"]
    while low > n("G#2"):
        low -= 12
    while low < n("A1"):
        low += 12
    return low

def T(root, kind, beats=4):
    return (root, kind, beats)

# The progression per section, one or two chords per bar (beats)
HOME = "E"
A_CHORDS = [[T("E", "add9")], [T("E", "lyd")], [T("G#", "m7")], [T("A", "maj7")],
            [T("C#", "m7")], [T("A", "maj7")], [T("F#", "m7")], [T("B", "sus4", 2), T("B", "maj", 2)]]
A2_CHORDS = A_CHORDS[:4] + [[T("F#", "m7")], [T("G#", "m7")], [T("A", "maj7")],
                            [T("B", "sus4", 2), T("B", "sus2", 2)]]
B_CHORDS = [[T("A", "maj7")], [T("G#", "m7")], [T("C#", "m7")], [T("B", "sus2")],
            [T("A", "maj7")], [T("G#", "m7")], [T("F#", "m7")], [T("D", "add9", 2), T("E", "add9", 2)]]
def up(chords, semis):
    names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
    return [[T(names[(n(r + "4") + semis) % 12], k, b) for r, k, b in bar_] for bar_ in chords]
A3_CHORDS = up(A_CHORDS[:7], 2)           # bars 27-33 in F#; bar 34 is the turnaround
TURN = [T("C", "add9", 2), T("D", "add9", 2)]

# --- the hook (original) --------------------------------------------------------------------------
# bar -> [(beat, beats, note)]: celesta plays it an octave up, flute at pitch.
HOOK = [
    [(0, 1, "B4"), (1, 2, "G#5"), (3, .5, "F#5"), (3.5, .5, "E5")],          # rising 6th, step down
    [(0, 1.5, "F#5"), (1.5, .5, "G#5"), (2, 1, "A#5"), (3, 1, "G#5")],         # the Lydian #4 (A#)
    [(0, 2.5, "B5"), (2.5, .5, "G#5"), (3, 1, "E5")],
    [(0, 2, "F#5"), (2, 1, "C#5"), (3, 1, "D#5")],
    [(0, 1, "E5"), (1, 1.5, "G#5"), (2.5, .5, "F#5"), (3, 1, "E5")],
    [(0, 2, "C#6"), (2, 1, "B5"), (3, .5, "A5"), (3.5, .5, "G#5")],
    [(0, 1.5, "A5"), (1.5, .5, "G#5"), (2, 1, "F#5"), (3, 1, "E5")],
    [(0, 2, "F#5"), (2, 2, "D#5")],
]
HOOK2_END = [   # A': the last four bars answer differently and lean up into the bridge
    [(0, 1, "A5"), (1, 1.5, "C#6"), (2.5, .5, "B5"), (3, 1, "A5")],
    [(0, 2, "B5"), (2, 1, "G#5"), (3, 1, "E5")],
    [(0, 1.5, "E5"), (1.5, .5, "F#5"), (2, 1, "G#5"), (3, 1, "A5")],
    [(0, 3, "B5"), (3, .5, "C#6"), (3.5, .5, "D#6")],
]
BRIDGE = [      # B: longer notes, sung by the oohs and flute; music box answers in the gaps
    [(0, 2, "E5"), (2, 1, "C#5"), (3, 1, "E5")],
    [(0, 2, "D#5"), (2, 2, "B4")],
    [(0, 1, "E5"), (1, 1, "G#5"), (2, 2, "B5")],
    [(0, 3, "F#5")],
    [(0, 2, "E5"), (2, 1, "C#5"), (3, 1, "E5")],
    [(0, 1, "D#5"), (1, 1, "F#5"), (2, 2, "B5")],
    [(0, 2, "C#6"), (2, 1, "A5"), (3, 1, "F#5")],
    [(0, 2, "F#5"), (2, 2, "G#5")],
]
TURN_MELODY = [(0, 2, "G5"), (2, 1.5, "F#5"), (3.5, .5, "A4")]   # G natural: the bVI colour

def hook_bars(semis=0, second=False):
    bars = HOOK[:4] + (HOOK2_END if second else HOOK[4:])
    return [[(b, d, n(p) + semis) for b, d, p in bar_] for bar_ in bars]

# --- writers --------------------------------------------------------------------------------------
def play_melody(track, start_bar, bars, vel, octave=0, jitter=6, swell=0):
    for i, items in enumerate(bars):
        for beat, d, p in items:
            v = vel + (6 if beat == 0 else 0) + (4 if d >= 2 else 0) + rng.uniform(-4, 4) + swell * i / max(1, len(bars) - 1)
            track.note(bar(start_bar + i, beat), d, p + 12 * octave, v, jitter, late_only=True)

def harp_arp(start, beats, c, vel, density=2):
    """Rolling 8ths (density 2) or 16ths (4) across two octaves, with the pedal down."""
    r = c["root"] - 12 if c["root"] >= n("A3") else c["root"]
    tones = sorted(set(r + 12 * o + pc for o in range(3) for pc in c["pcs"]))
    tones = [t for t in tones if n("E3") <= t <= n("B5")][:7]
    shape = tones + tones[-2:0:-1]
    harp.cc(start, 64, 127)
    k = int(beats * density)
    for i in range(k):
        p = shape[i % len(shape)]
        harp.note(start + i / density, 1.5 / density + 0.6, p, vel + (8 if i % density == 0 else 0) + rng.uniform(-5, 5), 4)
    harp.cc(start + beats - 0.03, 64, 0)

def harp_gliss(start, beats, lo, hi, vel0, vel1, pcs):
    notes = [p for p in range(n(lo), n(hi) + 1) if (p - n(HOME + "0")) % 12 in pcs]
    harp.cc(start, 64, 127)
    for i, p in enumerate(notes):
        harp.note(start + beats * i / len(notes), 0.6, p, vel0 + (vel1 - vel0) * i / max(1, len(notes) - 1), 3)
    harp.cc(start + beats + 0.4, 64, 0)

def cymbal_swell(peak_beat, beats, v0, v1, note=CYMBAL):
    """A soft-mallet roll rising into `peak_beat`, then left to ring."""
    k = int(beats * 4)
    for i in range(k):
        perc.note(peak_beat - beats + i / 4, 0.25, note, v0 + (v1 - v0) * i / k, 3)
    perc.note(peak_beat, 3, note, v1 + 4, 2)

def pads(start, beats, c, vel, strings_on=True, pad_on=True, choir_on=False, choir_vel=48):
    for p in c["pad"]:
        if strings_on:
            strings.note(start, beats, p, vel + rng.uniform(-3, 3), 10)
        if pad_on:
            pad.note(start, beats, p + 12 if p < n("G3") else p, vel - 6 + rng.uniform(-3, 3), 10)
    if choir_on:
        for p in c["pad"][1:]:
            choir.note(start, beats, p + (12 if p < n("G4") else 0), choir_vel + rng.uniform(-3, 3), 10)

def section(start_bar, chords, *, harp_vel=50, pad_vel=54, strings_on=True, pad_on=True,
            choir_on=False, bass_vel=56, pedal=None, sparkle_on=False, glock_on=False):
    for i, segs in enumerate(chords):
        beat = 0.0
        for root, kind, beats in segs:
            c = chord(root, kind)
            at = bar(start_bar + i, beat)
            harp_arp(at, beats, c, harp_vel)
            pads(at, beats, c, pad_vel, strings_on, pad_on, choir_on)
            low = n(pedal + "2") if pedal and i < 4 else bass_of(c)
            basses.note(at, beats, low, bass_vel + rng.uniform(-3, 3), 6)
            if sparkle_on:
                tones = sorted(set(n("E6") + o * 12 + ((pc + c["root"]) % 12) - 4 for o in (-1, 0, 1) for pc in c["pcs"]))
                tones = [t for t in tones if n("B5") <= t <= n("E7")][:6]
                for k in range(int(beats * 4)):
                    sparkle.cc(at + k / 4, 10, 30 if k % 2 == 0 else 98)
                    sparkle.note(at + k / 4, 0.5, tones[(k * 3) % len(tones)], 34 + (6 if k % 4 == 0 else 0) + rng.uniform(-4, 4), 3)
            if glock_on and beat == 0:
                top = sorted(set(n("G#5") + ((pc + c["root"] - n("G#5")) % 12) for pc in c["pcs"]))
                for k, off in enumerate((1.5, 2.5, 3.25)[: 2 + (i % 2)]):
                    g = top[(i + k) % len(top)] + 12 * (k == 2)
                    glock.note(at + off, 0.5, g - 12 if g > n("G#6") else g, 40 + rng.uniform(-6, 6), 4)
            beat += beats
        # a pad swell through each 2-bar phrase
        if i % 2 == 0:
            for tr in (strings, pad):
                tr.ramp(bar(start_bar + i), 4, 11, 78, 104)
                tr.ramp(bar(start_bar + i, 4), 4, 11, 104, 86)

def turnaround(b):
    """Bar b: C add9 - D add9 rising to E, with a harp glissando and a small cymbal swell.
    Written by the same code for bar 2 and bar 34, so the loop joins seamlessly. Every
    controller the loop depends on is set here explicitly."""
    for tr in (strings, pad):
        tr.cc(bar(b), 11, 88)
        tr.ramp(bar(b), 4, 11, 88, 100)
    choir.cc(bar(b), 11, 70)
    choir.ramp(bar(b), 4, 11, 70, 92)
    oohs.cc(bar(b), 11, 90)
    beat = 0
    for root, kind, beats in TURN:
        c = chord(root, kind)
        at = bar(b, beat)
        pads(at, beats, c, 52, choir_on=True, choir_vel=42)
        basses.note(at, beats, bass_of(c), 54, 6)
        harp_arp(at, beats if beat == 0 else 1, c, 46)
        beat += beats
    for beat, d, p in TURN_MELODY:
        celesta.note(bar(b, beat), d, n(p) + 12, 62, 6, late_only=True)
        flute.note(bar(b, beat), d, n(p), 54, 6, late_only=True)
    harp_gliss(bar(b, 3), 1, "E3", "B5", 34, 60, [0, 2, 4, 7, 9])       # E major pentatonic
    cymbal_swell(bar(b + 1), 2, 14, 52)
    perc.note(bar(b + 1), 2, TRIANGLE, 44, 2)

# --- the score ------------------------------------------------------------------------------------
def intro():
    # pickup: harp glissando up, a cymbal swell and a sparkle rising into the bloom
    harp_gliss(0.0, PICKUP, "B2", "G#5", 30, 66, [0, 2, 4, 7, 9])
    cymbal_swell(bar(1), PICKUP, 12, 60)
    for i, p in enumerate(["B5", "E6", "F#6", "G#6", "B6", "E7"]):
        sparkle.cc(i * 0.25, 10, 30 if i % 2 == 0 else 98)
        sparkle.note(i * 0.25, 0.5, n(p), 26 + i * 4, 2)
    for tr in (strings, pad):
        tr.cc(0, 11, 40)
        tr.ramp(0, PICKUP, 11, 40, 96)
        tr.ramp(bar(1), 4, 11, 112, 92)
    choir.cc(0, 11, 30)
    choir.ramp(bar(1), 3, 11, 50, 100)
    # bar 1: the bloom on a Lydian E chord (E B D# G# A#)
    t = bar(1)
    c = chord("E", "bloom")
    for p in c["pad"]:
        strings.note(t, 4, p, 60, 4)
        pad.note(t, 4, p + 12 if p < n("G3") else p, 56, 4)
    for p in [n("B4"), n("D#5"), n("G#5"), n("A#5")]:
        choir.note(t + 0.05, 4, p, 50, 4)
    basses.note(t, 4, n("E2"), 60)
    bells.note(t, 4, n("E5"), 52)
    bells.note(t + 0.02, 4, n("B5"), 40)
    perc.note(t, 3, BELLTREE, 56, 0)
    for k, p in enumerate([n("E6"), n("F#6"), n("B6"), n("D#7")]):          # rolled cluster
        celesta.note(t + k * 0.03, 2, p, 56 + rng.uniform(-3, 3))
        glock.note(t + k * 0.035 + 0.01, 1.5, p + (12 if p < n("G#6") else 0) - 12, 38)
    harp_arp(t + 0.5, 3.5, chord("E", "add9"), 44)
    # a music-box hint of the hook, an octave up: the first gesture only
    for beat, d, p in [(1, .5, "B5"), (1.5, 1, "G#6"), (2.5, .5, "F#6"), (3, 1, "E6")]:
        musicbox.note(t + beat, d, n(p), 58, 4, late_only=True)
    turnaround(2)

def body(b0):
    """The loop body, bars b0 .. b0+31 (32 bars). b0 = 3 in the score."""
    # A: celesta hook, harp, pads, tonic pedal
    section(b0, A_CHORDS, harp_vel=50, pad_vel=52, pedal="E")
    play_melody(celesta, b0, hook_bars(), 66, octave=1)
    perc.note(bar(b0), 2, TRIANGLE, 40, 2)
    # A': flute joins at pitch, glockenspiel accents, soft horn swells under the line
    A2 = b0 + 8
    section(A2, A2_CHORDS, harp_vel=52, pad_vel=55, pedal="E", glock_on=True)
    play_melody(celesta, A2, hook_bars(second=True), 68, octave=1, swell=6)
    play_melody(flute, A2, hook_bars(second=True), 58, swell=6)
    for i, segs in enumerate(A2_CHORDS):
        if i % 2 == 0:
            c = chord(segs[0][0], segs[0][1])
            third = [p for p in c["pad"] if (p - c["root"]) % 12 in (3, 4)] or [c["pad"][1]]
            for p in (c["pad"][1] + 12, third[0] + 12):
                horns.note(bar(A2 + i), 8, p if p <= n("E5") else p - 12, 44, 8)
            horns.ramp(bar(A2 + i), 4, 11, 50, 100)
            horns.ramp(bar(A2 + i, 4), 4, 11, 100, 60)
    perc.note(bar(A2), 2, TRIANGLE, 44, 2)
    # B: the bridge. Oohs and flute sing it; music box answers in the gaps; choir underneath
    B = b0 + 16
    cymbal_swell(bar(B), 1, 10, 40, CYMBAL2)
    section(B, B_CHORDS, harp_vel=46, pad_vel=52, strings_on=True, pad_on=True, choir_on=False)
    play_melody(oohs, B, [[(b, d, n(p)) for b, d, p in bar_] for bar_ in BRIDGE], 56, jitter=10)
    play_melody(flute, B, [[(b, d, n(p)) for b, d, p in bar_] for bar_ in BRIDGE], 52)
    answers = {1: ["B5", "D#6", "F#6"], 3: ["F#6", "A#6", "C#7"], 5: ["B5", "D#6", "F#6"], 6: ["A6", "C#7", "E7"]}
    for i, notes in answers.items():
        for k, p in enumerate(notes):
            musicbox.note(bar(B + i, 2 + k * 0.5), 0.75, n(p), 54 + rng.uniform(-4, 4), 4, late_only=True)
    for i in range(0, 8, 2):
        oohs.ramp(bar(B + i), 4, 11, 70, 100)
        oohs.ramp(bar(B + i, 4), 4, 11, 100, 84)
    # the lift: bVI - bVII of F# (bar B+7), harp glissando and cymbal swell into F#
    harp_gliss(bar(B + 7, 3), 1, "F#3", "C#6", 36, 64, [2, 4, 6, 9, 11])   # F# pentatonic (from E)
    cymbal_swell(bar(B + 8), 3, 12, 62)
    # A'': the hook in F# with strings an octave below, choir, sparkle, horns
    A3 = b0 + 24
    bells.note(bar(A3), 4, n("F#5"), 46)
    perc.note(bar(A3), 3, BELLTREE, 50, 0)
    section(A3, A3_CHORDS, harp_vel=54, pad_vel=56, choir_on=True, sparkle_on=True, glock_on=True,
            pedal="F#")
    lifted = hook_bars(semis=2)[:7]
    play_melody(celesta, A3, lifted, 70, octave=1)
    play_melody(flute, A3, lifted, 62)
    play_melody(strings, A3, lifted, 50, octave=-1, jitter=8)
    for i in range(0, 7, 2):
        c = chord(A3_CHORDS[i][0][0], A3_CHORDS[i][0][1])
        for p in (c["pad"][1] + 12, c["pad"][3]):
            horns.note(bar(A3 + i), 8 if i < 6 else 4, p if p <= n("F#5") else p - 12, 48, 8)
        horns.ramp(bar(A3 + i), 4, 11, 50, 104)
        horns.ramp(bar(A3 + i, 4), 4 if i < 6 else 0.1, 11, 104, 70)
    choir.ramp(bar(A3), 8, 11, 60, 100)
    turnaround(b0 + 31)

def build(passes):
    for tr in TRACKS:
        tr.ev = []
    global rng
    rng = random.Random(1225)
    intro()
    for k in range(passes):
        rng = random.Random(2026)     # each pass is note-for-note the same (seamless loop renders)
        body(LOOP_FROM + 32 * k)

def write_midi(path, tracks, end_bar, markers=True):
    end_tick = int(round(bar(end_bar) * PPQ))
    mk = [(int(round(bar(LOOP_FROM) * PPQ)), b"loopStart"), (int(round(bar(LOOP_TO) * PPQ)), b"loopEnd")] if markers else []
    chunks = [tempo_chunk(end_tick, mk)] + [track_chunk(t.name, t.header(), t.ev, end_tick) for t in tracks]
    data = b"MThd" + struct.pack(">IHHH", 6, 1, len(chunks), PPQ) + b"".join(chunks)
    open(path, "wb").write(data)

LOOP_START_S = secs(bar(LOOP_FROM))
LOOP_END_S = secs(bar(LOOP_TO))

if __name__ == "__main__":
    build(1)
    write_midi(os.path.join(HERE, "stars-deluxe-title.mid"), TRACKS, LOOP_TO + 1)
    # The same notes as an event list for the macOS preview renderer (render_midi.swift)
    events = []
    for ti, tr in enumerate(TRACKS):
        for t, _, e in tr.ev:
            if e[0] & 0xF0 in (0x80, 0x90):
                events.append([round(t / PPQ * 60 / BPM, 5), ti, 1 if e[0] & 0xF0 == 0x90 else 0, e[1], e[2]])
    events.sort()
    json.dump({"bpm": BPM, "seconds": LOOP_END_S, "loop_start": LOOP_START_S, "loop_end": LOOP_END_S,
               "bloom": secs(bar(1)),
               "programs": [[tr.program if tr.program is not None else 0, tr.drums] for tr in TRACKS],
               "events": events}, open(os.path.join(HERE, "stars-deluxe-title.json"), "w"))
    print(f"{HERE}/stars-deluxe-title.mid: bloom {secs(bar(1)):.4f} s, loop {LOOP_START_S:.4f} - {LOOP_END_S:.4f} s")
    if len(sys.argv) > 1:   # render score: intro + the loop body twice, one file per instrument
        out = sys.argv[1]
        os.makedirs(out, exist_ok=True)
        build(2)
        end = LOOP_FROM + 64 + 2
        for i, tr in enumerate(TRACKS):
            write_midi(os.path.join(out, f"{i:02d}.mid"), [tr], end, markers=False)
        json.dump({"bpm": BPM, "bloom": secs(bar(1)), "loop_start": LOOP_START_S, "loop_end": LOOP_END_S,
                   "length": secs(bar(end)), "stems": [t.name for t in TRACKS]},
                  open(os.path.join(out, "score.json"), "w"), indent=1)
        print(f"render score: {len(TRACKS)} stems in {out}")
