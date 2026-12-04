# Title theme: "Starlight over the Sea"

An original title theme for Stars Deluxe, written as code. It aims for the mood of a starry night
sky over the sea: wonder and twinkle, soft dynamics, no fanfare. The design follows two research
passes on modern Pokémon title themes and on "starry" game and film orchestration. It keeps the
generic Pokémon idioms: a major key, the bVI - bVII - I lift, a hook that opens with a rising
leap, and 2-bar question-and-answer phrases. The melody, chords and arrangement are new;
nothing is copied from an existing piece.

| File | What it is |
| --- | --- |
| `compose_title.py` | The score (96 BPM, E major). Writes the two files below. With a folder argument it also writes the render score: the intro and the loop body twice, one MIDI file per instrument. |
| `stars-deluxe-title.mid` | General MIDI, one track per instrument, with volume, pan, reverb and chorus set on each track. It has `loopStart` / `loopEnd` markers. Open it in GarageBand or a DAW to re-orchestrate it with better instruments. |
| `stars-deluxe-title.json` | The same notes as a flat event list, for `render_midi.swift`. |
| `render.py` | The renderer for the bundled audio. It renders each instrument through FluidSynth, mixes them, adds a hall reverb and gentle bus compression, sets loudness to -17 LUFS, assembles the seamless loop and encodes AAC. |
| `stars-deluxe-title.m4a` | **The bundled theme**: AAC 160 kb/s, 48 kHz stereo, 1.7 MB: 85.94 s to the loop end, plus 100 ms of the loop's own continuation that is never played, as a margin for decoders. It is `assets/title/theme.m4a` in the APK and `Resources/title-theme.m4a` in the Mac app. |
| `render_midi.swift` | The old macOS-only preview renderer (the built-in GM bank). It ignores bank variants and controllers. |

## Form and timing

| Part | Bars | Time | What plays |
| --- | --- | --- | --- |
| pickup | 1.5 beats | 0 – 0.94 s | harp glissando, soft concert-cymbal swell, rising sparkle |
| bloom | 1 | **0.9375 s** | the title logo lands here (950 ms): tubular bell, belltree, rolled celesta and glockenspiel cluster, the pad and choir opening on a Lydian E chord, and a music-box hint of the hook |
| turnaround | 2 | 3.44 s | C - D (bVI - bVII) into E |
| A | 3–10 | **5.9375 s**: loop start | the hook on celesta, harp arpeggios, pad, tonic pedal |
| A′ | 11–18 | 25.94 s | the hook with a new ending: flute joins, glockenspiel, soft horn swells |
| B | 19–26 | 45.94 s | the bridge: oohs and flute, music-box answers; D - E lifts the key a step |
| A″ | 27–34 | 65.94 s | the hook in F# with strings, choir, synth sparkle; bar 34 is the turnaround home |
| | 35 | **85.9375 s**: loop end | jump back to 5.9375 s |

Loop points in 48 kHz frames: **start 285000, end 4125000**. They are used in
`citra_qt/stars_title_music.h` and `overlay/StarsTitleMusic.kt` (both in
`emulator/stars-deluxe.patch`). If the form changes, update them in both places. The file
runs 4,800 frames (100 ms) past the loop end, so players must loop at the frame, not at the end
of the file. GStreamer trims a few frames more off the end than FFmpeg does; the margin covers
that.

The loop is seamless in two ways:

- **The loop join.** The bundled file is the intro followed by the *second* pass of the loop body, so the release and reverb tails of bar 34 are already in bars 3 and 4. The join from 85.94 s back to 5.94 s is exact: the largest sample step across it is 0.003, against 0.047 for ordinary neighbouring samples.
- **The intro join.** Bars 2 and 34 are the same notes. The intro's last half second crossfades into the loop body's last bar, so the one-time join from the intro is seamless too.

## Rendering

```sh
python3 art/music/render.py [SOUNDFONT] [OUTDIR]   # default: .local/soundfonts/generaluser/..., .local/music-build
cp .local/music-build/title-theme.m4a art/music/stars-deluxe-title.m4a
```

It needs `fluidsynth` (2.3 or later), `ffmpeg`, and Python with `numpy` and `scipy`. Each run
gives the same result: the humanisation is seeded. Output in OUTDIR:

- `title-theme.wav`: the master
- `title-theme.m4a`: the file to bundle
- `title-theme-preview.m4a`: the intro, the loop twice and a fade
- `title-theme.json`: the frames, loop points, first sound, loudness and peak

The mix levels in `render.py` were set by measurement against the celesta hook (loudness while
each part plays):

- flute and voices: 3–5 dB below the hook
- harp and strings: 5–8 dB below
- twinkle layers: 10–14 dB below
- basses: 12 dB below

Pan is in the MIDI file: harp left, horns left of centre, glockenspiel right, flute right of
centre, and the sparkle synth alternating left and right on each note.

## SoundFont: GeneralUser GS 2.0.3

By S. Christian Collins. Download it from https://www.schristiancollins.com/generaluser or
https://github.com/mrbumpy409/GeneralUser-GS into `.local/soundfonts/generaluser/src/`. It is
not committed. Its licence (v2.0) says: "You may use GeneralUser GS without restriction for
your own music creation, private or commercial", and its samples allow "full use in music
production". A render of it, such as our bundled theme, can be distributed. The theme uses:

- Celeste (8), Glockenspiel (9), Music Box (10), Tubular Bells (14)
- Orchestral Harp (46), Slow Strings (49), Contrabass (43)
- Concert Choir (52), Voice Oohs (53)
- French Horns (60), Flute (73)
- Halo Pad (94), Crystal (98)
- the Orchestral drum kit (program 48 on channel 10): concert cymbals 57 and 59, belltree 84, triangle 81

## GarageBand

Open `stars-deluxe-title.mid`. Every track arrives with its name. Pick a GarageBand
instrument per track for richer sound, for example:

- Celesta: Celesta or Music Box
- Strings: Cinematic Strings
- Choir: Choir Aahs
- Harp: Harp

Export at 48 kHz, then bounce from the start to 85.9375 s. The second-pass trick in `render.py`
keeps the loop seamless; a plain export loops with a small tail cut at the loop point.
