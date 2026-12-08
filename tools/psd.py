#!/usr/bin/env python3
"""Drive a running Azahar + USUM One Screen instance without touching the screen.

Talks to the plugin through files on the emulated SD card (the plugin's own
test channel: usum-cmd.txt, usum-shot.req, usum-onescreen.log), so it works the
same against the desktop instance and, over adb, against Android.

  psd.py [--sdmc DIR] send "press a" "scene" ...   send commands, print new log lines
  psd.py [--sdmc DIR] shot NAME                    save NAME-top.png / NAME-bottom.png
  psd.py [--sdmc DIR] wait-scene SCENE [SECONDS]   wait until the plugin logs that scene
  psd.py [--sdmc DIR] log [N]                      last N log lines (default 20)
  psd.py [--sdmc DIR] overlay NAME                 desktop HD overlay only: NAME-overlay.png
                                                   (transparent, display resolution) + state

Default SDMC: .local/desktop/data/azahar-emu/sdmc. Shots go to .local/shots/.
"""
import re
import struct
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
import os
# PSD_SDMC=DIR points every caller at another instance (a second Mac instance for experiments).
DEFAULT_SDMC = Path(os.environ["PSD_SDMC"]) if os.environ.get("PSD_SDMC") else ROOT / ".local" / "desktop" / "data" / "azahar-emu" / "sdmc"
SHOTS = ROOT / ".local" / "shots"


def read_log(sdmc):
    p = sdmc / "usum-onescreen.log"
    return p.read_text(encoding="utf-8", errors="replace") if p.exists() else ""


def wait_gone(path, timeout):
    end = time.time() + timeout
    while path.exists() and time.time() < end:
        time.sleep(0.1)
    if path.exists():
        path.unlink(missing_ok=True)
        sys.exit(f"no answer from the plugin within {timeout:g} s")


def send(sdmc, commands, timeout=20):
    before = read_log(sdmc)
    f = sdmc / "usum-cmd.txt"
    f.write_text("\n".join(commands) + "\n")
    wait_gone(f, timeout)
    time.sleep(0.3)
    after = read_log(sdmc)
    return after[len(before):] if after.startswith(before) else after


def write_png(path, w, h, rgb):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    row = w * 3
    raw = b"".join(b"\0" + rgb[y * row:(y + 1) * row] for y in range(h))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def shot(sdmc, name, timeout=20):
    outs = {"top": sdmc / "usum-shot-top.ppm", "bottom": sdmc / "usum-shot-bottom.ppm"}
    for p in outs.values():
        p.unlink(missing_ok=True)
    req = sdmc / "usum-shot.req"
    req.write_bytes(b"")
    wait_gone(req, timeout)
    SHOTS.mkdir(parents=True, exist_ok=True)
    paths = []
    for screen, ppm in outs.items():
        magic, dims, _maxval, body = ppm.read_bytes().split(b"\n", 3)
        w, h = map(int, dims.split())
        out = SHOTS / f"{name}-{screen}.png"
        write_png(out, w, h, body)
        paths.append(out)
    return paths


def overlay(sdmc, name, timeout=5):
    """What the desktop build's HD overlay draws over the top screen (src/citra_qt/stars_overlay.cpp
    answers usum-overlay.req; the emulated-screen shot above does not include it)."""
    png, txt = sdmc / "usum-overlay.png", sdmc / "usum-overlay.txt"
    png.unlink(missing_ok=True)
    txt.unlink(missing_ok=True)  # written after the picture: its arrival means the PNG is complete
    req = sdmc / "usum-overlay.req"
    req.write_bytes(b"")
    wait_gone(req, timeout)
    end = time.time() + timeout
    while not txt.exists() and time.time() < end:
        time.sleep(0.1)
    SHOTS.mkdir(parents=True, exist_ok=True)
    out = SHOTS / f"{name}-overlay.png"
    out.write_bytes(png.read_bytes())
    # The emulated picture as laid out (usum-frame.png, a moment later) under the overlay:
    # NAME-full.png is what the player sees (needs Pillow: .local/buildtools/bin/python3).
    frame = sdmc / "usum-frame.png"
    end = time.time() + timeout
    while not frame.exists() and time.time() < end:
        time.sleep(0.1)
    time.sleep(0.3)
    if frame.exists():
        (SHOTS / f"{name}-frame.png").write_bytes(frame.read_bytes())
        try:
            from PIL import Image
            f = Image.open(frame).convert("RGBA")
            o = Image.open(out).convert("RGBA")
            # The overlay covers the top screen only ("top WxH at X,Y" in usum-overlay.txt). In
            # the panel views the frame is wider than that (a band at the left): place the
            # overlay where the top screen is instead of stretching it over the whole frame.
            m = re.search(r"top (\d+)x(\d+) at (-?\d+),(-?\d+)", txt.read_text() if txt.exists() else "")
            if o.size != f.size and m and o.height == f.height:
                k = o.width / int(m.group(1))
                f.alpha_composite(o, (round(int(m.group(3)) * k), round(int(m.group(4)) * k)))
                f.save(SHOTS / f"{name}-full.png")
            else:
                Image.alpha_composite(f, o.resize(f.size)).save(SHOTS / f"{name}-full.png")
        except Exception as e:  # no Pillow in this Python: the two parts are saved anyway
            print(f"(no composite: {e})")
    return out, txt.read_text().strip() if txt.exists() else ""


def current_scene(sdmc):
    m = re.findall(r"(?m)^scene: ?(.*)$", read_log(sdmc))
    return (m[-1].strip() or "(none)") if m else "(none)"


def main(argv):
    sdmc = DEFAULT_SDMC
    if argv[:1] == ["--sdmc"]:
        sdmc, argv = Path(argv[1]), argv[2:]
    if not argv:
        sys.exit(__doc__)
    cmd, args = argv[0], argv[1:]
    if cmd == "send":
        print(send(sdmc, args), end="")
    elif cmd == "shot":
        for p in shot(sdmc, args[0] if args else time.strftime("%H%M%S")):
            print(p)
    elif cmd == "wait-scene":
        end = time.time() + (float(args[1]) if len(args) > 1 else 60)
        while time.time() < end:
            if current_scene(sdmc) == args[0]:
                print("scene:", args[0])
                return
            time.sleep(0.3)
        sys.exit(f"scene is {current_scene(sdmc)}, wanted {args[0]}")
    elif cmd == "overlay":
        out, state = overlay(sdmc, args[0] if args else time.strftime("%H%M%S"))
        print(out)
        print(state)
    elif cmd == "log":
        print("\n".join(read_log(sdmc).splitlines()[-int(args[0]) if args else -20:]))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
