#!/usr/bin/env python3
"""render.py: render the title theme to the bundled audio, with a mix. Cross-platform (Linux and
macOS): needs fluidsynth, ffmpeg, numpy and scipy, and a General MIDI SoundFont (we use
GeneralUser GS; see README.md for where it goes and its licence).

    python3 art/music/render.py [SOUNDFONT] [OUTDIR]

  1. compose_title.py writes the render score (intro + the loop body twice), one MIDI file per
     instrument.
  2. fluidsynth renders each instrument dry (its own reverb and chorus off) at 48 kHz.
  3. The mix: a level per instrument (pan is in the MIDI), a reverb send per instrument into
     one stereo hall (a synthetic impulse response: early reflections and a 2.9 s tail that
     darkens as it decays), a gentle bus compressor, then loudness to about -17 LUFS with
     peaks under -1.5 dBFS.
  4. The loop: the bundled file is the intro, then the SECOND pass of the loop body, so the
     reverb and release tails of the loop's last bar are already in its first bars; jumping
     from the loop end back to the loop start is seamless. The intro's last half second
     crossfades into the loop body's last bar, so the one-time join is seamless too.
  5. Out: title-theme.wav (master), title-theme.m4a (AAC 160 kb/s, the bundled file) and
     title-theme-preview.m4a (intro, the loop twice and a fade, for listening).
"""
import json, os, subprocess, sys, wave
import numpy as np
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SF2 = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, ".local/soundfonts/generaluser/src/GeneralUser-GS.sf2")
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, ".local/music-build")
STEMS = os.path.join(OUT, "stems")
RATE = 48000

# Per instrument: level in dB, reverb send (0..1), balanced by measurement against the hook
# (loudness while playing: flute and voices 3-5 dB under the celesta, harp and strings 5-8,
# twinkle layers 10-14, basses 12). Names as compose_title.py's tracks.
MIX = {
    "Celesta (hook)":          (0.0, 0.42),
    "Flute":                   (-8.4, 0.32),
    "Music box":               (6.0, 0.50),
    "Glockenspiel":            (10.0, 0.55),
    "Harp":                    (-5.8, 0.40),
    "Strings":                 (-5.8, 0.50),
    "Halo pad":                (-3.5, 0.55),
    "Choir ahh":               (-1.0, 0.60),
    "Voice oohs":              (3.5, 0.50),
    "Orchestral percussion":   (-3.8, 0.60),
    "Sparkle synth":           (-0.6, 0.65),
    "Basses":                  (-2.4, 0.25),
    "Tubular bells":           (5.0, 0.60),
    "Horns (soft swells)":     (-3.4, 0.45),
}

def run(cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def read_wav(path):
    with wave.open(path) as w:
        assert w.getframerate() == RATE and w.getnchannels() == 2, path
        width = w.getsampwidth()
        raw = w.readframes(w.getnframes())
    if width == 2:
        x = np.frombuffer(raw, "<i2").astype(np.float32) / 32768.0
    elif width == 4:
        x = np.frombuffer(raw, "<f4").astype(np.float32)
    else:
        raise SystemExit(f"{path}: {width}-byte samples")
    return x.reshape(-1, 2)

def write_wav(path, x):
    y = np.clip(x, -1.0, 1.0)
    pcm = (y * 32767.0).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(pcm.tobytes())

def hall_ir(seconds=3.4, rt60=2.9, predelay=0.022, seed=7):
    """A stereo hall: sparse early reflections, then decorrelated noise whose high end decays
    faster than its low end (bands with their own RT60), with a soft onset."""
    rng = np.random.default_rng(seed)
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    ir = np.zeros((n, 2), np.float32)
    bands = [(0, 400, rt60 * 1.15), (400, 2500, rt60), (2500, 7000, rt60 * 0.7), (7000, 20000, rt60 * 0.4)]
    for ch in range(2):
        noise = rng.standard_normal(n)
        spec = np.fft.rfft(noise)
        f = np.fft.rfftfreq(n, 1 / RATE)
        tail = np.zeros(n)
        for lo, hi, rt in bands:
            band = np.fft.irfft(spec * ((f >= lo) & (f < hi)), n)
            tail += band * np.exp(-6.91 * t / rt)
        onset = np.clip((t - predelay) / 0.06, 0, 1) ** 1.5
        tail *= onset
        er = np.zeros(n)
        for k in range(14):
            d = predelay * 0.3 + rng.uniform(0.004, predelay + 0.05)
            er[int(d * RATE)] += rng.uniform(0.2, 0.6) * (1 if rng.random() > 0.5 else -1) * np.exp(-d * 20)
        ir[:, ch] = tail / np.sqrt(np.sum(tail ** 2)) + er * 0.35
    return ir

def convolve(x, ir):
    out = np.zeros((len(x) + len(ir) - 1, 2), np.float32)
    for ch in range(2):
        out[:, ch] = signal.fftconvolve(x[:, ch], ir[:, ch])
    return out[: len(x)]

def compress(x, threshold_db=-20.0, ratio=1.8, attack=0.03, release=0.35):
    """A gentle RMS bus compressor (stereo-linked)."""
    level = np.sqrt(np.mean(x ** 2, axis=1) + 1e-12)
    b, a = signal.butter(1, 1 / (np.pi * attack * RATE))     # attack-speed smoothing of the level
    env = signal.filtfilt(b, a, level)
    b2, a2 = signal.butter(1, 1 / (np.pi * release * RATE))
    env = np.maximum(env, signal.filtfilt(b2, a2, level))
    db = 20 * np.log10(env + 1e-9)
    over = np.maximum(0, db - threshold_db)
    gain = 10 ** (-(over - over / ratio) / 20)
    return x * gain[:, None].astype(np.float32)

def loudness_lufs(path):
    r = subprocess.run(["ffmpeg", "-nostats", "-i", path, "-af", "ebur128=peak=true", "-f", "null", "-"],
                       capture_output=True, text=True)
    lines = [l for l in r.stderr.splitlines() if l.strip().startswith("I:")]
    return float(lines[-1].split()[1])

def main():
    subprocess.run([sys.executable, os.path.join(HERE, "compose_title.py"), STEMS], check=True)
    score = json.load(open(os.path.join(STEMS, "score.json")))
    length = int((score["length"] + 4.0) * RATE)
    dry = np.zeros((length, 2), np.float32)
    send = np.zeros((length, 2), np.float32)
    for i, name in enumerate(score["stems"]):
        wav = os.path.join(STEMS, f"{i:02d}.wav")
        run(["fluidsynth", "-ni", "-q", "-F", wav, "-r", str(RATE), "-g", "0.6",
             "-o", "synth.reverb.active=0", "-o", "synth.chorus.active=1", "-o", "synth.polyphony=512",
             SF2, os.path.join(STEMS, f"{i:02d}.mid")])
        x = read_wav(wav)[:length]
        db, rev = MIX[name]
        g = 10 ** (db / 20)
        dry[: len(x)] += x * g
        send[: len(x)] += x * g * rev
        print(f"  {name:24s} peak {20 * np.log10(np.max(np.abs(x)) + 1e-9):6.1f} dBFS")
    # a little low cut on the reverb return keeps the low end clear
    b, a = signal.butter(2, 180 / (RATE / 2), "high")
    wet = convolve(signal.lfilter(b, a, send, axis=0).astype(np.float32), hall_ir())
    mix = dry + wet * 0.55
    # gentle tone: a touch of air, a dip in the low mids
    b, a = signal.butter(2, 40 / (RATE / 2), "high")
    mix = signal.lfilter(b, a, mix, axis=0).astype(np.float32)
    mix = compress(mix)

    # the bundled file: intro, then the second pass of the loop body
    ls, le = int(round(score["loop_start"] * RATE)), int(round(score["loop_end"] * RATE))
    span = le - ls
    second = mix[le: le + span]
    theme = np.concatenate([mix[:ls], second])
    # The one-time join from the intro: in the last half second before the loop start (played
    # only once) crossfade from the first pass's bar 2 into bar 34, the true predecessor of the
    # second pass. Both bars are the same notes; only the synth's free-running modulation phases
    # and the faint tails of bars 1 and 33 differ.
    x = int(0.5 * RATE)
    w = (0.5 - 0.5 * np.cos(np.linspace(0, np.pi, x, dtype=np.float32)))[:, None]
    theme[ls - x: ls] = mix[ls - x: ls] * (1 - w) + mix[le - x: le] * w

    # loudness: target -17 LUFS integrated, peaks under -1.5 dBFS
    tmp = os.path.join(OUT, "_measure.wav")
    write_wav(tmp, theme / max(1e-9, np.max(np.abs(theme))) * 0.5)
    lufs = loudness_lufs(tmp)
    gain = 10 ** ((-17.0 - lufs) / 20) * 0.5 / max(1e-9, np.max(np.abs(theme)))
    theme *= gain
    peak = np.max(np.abs(theme))
    ceiling = 10 ** (-1.5 / 20)
    if peak > ceiling:   # soft-knee limiting of the few highest peaks
        over = np.abs(theme) > ceiling * 0.8
        theme[over] = np.sign(theme[over]) * (ceiling * 0.8 + (ceiling * 0.2) * np.tanh((np.abs(theme[over]) - ceiling * 0.8) / (ceiling * 0.2)))
    os.remove(tmp)

    # 100 ms past the loop end: the loop's own continuation (the loop start again), never played,
    # a margin for decoders that trim the AAC padding more than they should.
    playable = len(theme)
    theme = np.concatenate([theme, theme[ls: ls + int(0.1 * RATE)]])
    master = os.path.join(OUT, "title-theme.wav")
    write_wav(master, theme)
    m4a = os.path.join(OUT, "title-theme.m4a")
    run(["ffmpeg", "-y", "-i", master, "-c:a", "aac", "-b:a", "160k", "-movflags", "+faststart", m4a])
    # preview: intro + loop twice + 4 s fade into the third pass
    fade = int(4 * RATE)
    loop = theme[ls:playable]
    prev = np.concatenate([theme[:playable], loop, loop[:fade] * np.linspace(1, 0, fade, dtype=np.float32)[:, None]])
    pw = os.path.join(OUT, "title-theme-preview.wav")
    write_wav(pw, prev)
    run(["ffmpeg", "-y", "-i", pw, "-c:a", "aac", "-b:a", "192k", os.path.join(OUT, "title-theme-preview.m4a")])
    os.remove(pw)
    onset = int(np.argmax(np.max(np.abs(theme), axis=1) > 10 ** (-50 / 20)))
    info = {"rate": RATE, "frames": len(theme), "loop_start_frame": ls, "loop_end_frame": le,
            "bloom_s": score["bloom"], "first_sound_frame": onset,
            "lufs": round(loudness_lufs(master), 1), "peak_dbfs": round(float(20 * np.log10(np.max(np.abs(theme)))), 1)}
    json.dump(info, open(os.path.join(OUT, "title-theme.json"), "w"), indent=1)
    print(json.dumps(info))

if __name__ == "__main__":
    main()
