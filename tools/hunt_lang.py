#!/usr/bin/env python3
"""hunt_lang.py [CODE ...]: the Mac regression cycle (tools/mac_suite.py) in every game language,
with a window capture (HD overlay included) of each screen it opens, a Z-Crystal on the lead so
the move list shows the Z-Power button, and tools/logscan.py over each language's log.

Languages (save language byte, MyStatus +0x35): ja 1, en 2, fr 3, it 4, de 5, es 7, ko 8,
zh-hans 9, zh-hant 10. Each one's save is made once from the route4-grass start point (the byte
poked in RAM, then a quick save; the game sets its text language from it when the save loads)
and kept in .local/saves-inbox/route4-CODE.

Output in .local/hunt/lang/: CODE/suite.log, CODE/scan.txt, CODE/*.png, and sheet-STEP.png (one
screen in all languages side by side, to look over by eye). Summary on stdout; exit 1 if a check
failed or the scanner flagged a line. Mac instance only; ~4 minutes per language.
"""
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import mac_suite  # noqa: E402,F401  (reroutes thor_suite to the Mac)
import thor_suite as t  # noqa: E402

LANGS = {"ja": 1, "en": 2, "fr": 3, "it": 4, "de": 5, "es": 7, "ko": 8, "zh-hans": 9, "zh-hant": 10}
LANG_WORD = 0x3301284C          # MyStatus +0x34..0x37 in RAM; the language is its second byte
GRASSIUM_Z = 780                # the lead (Decidueye) knows a Grass move
SD = ROOT / ".local/desktop/data/azahar-emu/sdmc"
SAVE = SD / "Nintendo 3DS" / ("0" * 32) / ("0" * 32) / "title/00040000/001b5000/data/00000001/main"
OUT = ROOT / ".local/hunt/lang"


def sh(*args, timeout=300):
    return subprocess.run(args, capture_output=True, text=True, timeout=timeout).stdout


def psd(*args):
    return sh("python3", str(ROOT / "tools/psd.py"), *args, timeout=60)


def make_save(code):
    dest = ROOT / f".local/saves-inbox/route4-{code}/main"
    if dest.exists() or code == "en":
        return
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route4-grass")
    peek = psd("send", f"peek {LANG_WORD:08X} 4")
    word = int(peek.split(f"peek {LANG_WORD:08X}:")[1].split()[0], 16) if f"peek {LANG_WORD:08X}:" in peek else None
    if word is None:
        raise SystemExit(f"{code}: could not read the language word ({peek.strip()[:200]})")
    word = (word & ~0xFF00) | (LANGS[code] << 8)
    psd("send", f"poke {LANG_WORD:08X} {word:08X}")
    psd("send", "save")
    for _ in range(15):
        time.sleep(2)
        if "save: saved" in psd("log", "40"):
            break
    else:
        raise SystemExit(f"{code}: quick save did not finish")
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(SAVE.read_bytes())


def capture(path):
    """What the player sees, HD overlay included: tools/psd.py overlay (the desktop build's own
    overlay render over the emulated picture; Pillow from .local/buildtools for the composite)."""
    name = "hunt-" + Path(path).stem
    py = ROOT / ".local/buildtools/bin/python3"
    sh(str(py if py.exists() else "python3"), str(ROOT / "tools/psd.py"), "overlay", name, timeout=30)
    shots = ROOT / ".local/shots"
    for src in (shots / f"{name}-full.png", shots / f"{name}-overlay.png"):
        if src.exists():
            src.replace(path)
            break
    for rest in shots.glob(f"{name}-*.png"):
        rest.unlink()


def run_language(code):
    d = OUT / code
    d.mkdir(parents=True, exist_ok=True)
    for old in d.glob("*.png"):
        old.unlink()
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route4-grass" if code == "en" else f"route4-{code}")
    peek = [l for l in psd("send", "peek 00671A10 1").splitlines() if l.startswith("peek ")]
    lang = peek[-1] if peek else "?"
    psd("send", f"partyitem 1 {GRASSIUM_Z}")
    real_check = t.Run.check

    def check(self, name, ok, detail=""):
        # Shots while the screen is up: "open X" is checked before the menu closes, and the
        # battle checks run with the menu or move list on screen.
        if name.startswith("open ") or name in ("battle command menu", "move list", "battle HUD drawn in HD"):
            capture(d / (name.replace(" ", "_") + ".png"))
        if name == "move list":
            self.note("power " + t.first(t.send("powerprobe"), "power"))
        return real_check(self, name, ok, detail)

    t.Run.check = check
    try:
        t.send("overlay host on")
        run = t.Run(str(d / "suite.log"))
        run.note(f"language {code}: text language byte {lang.strip()[-40:]}")
        run.cycle(1)
    finally:
        t.Run.check = real_check
    scan = sh("python3", str(ROOT / "tools/logscan.py"), str(SD / "usum-onescreen.log"))
    (d / "scan.txt").write_text(scan)
    flagged = "flagged:  nothing" not in scan
    return run.passed, run.failed, flagged


def sheets(codes):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("(no PIL: no contact sheets)")
        return
    steps = sorted({p.stem for c in codes for p in (OUT / c).glob("*.png")})
    for step in steps:
        shots = [(c, OUT / c / f"{step}.png") for c in codes if (OUT / c / f"{step}.png").exists()]
        imgs = [(c, Image.open(p).convert("RGB")) for c, p in shots]
        w = 640
        imgs = [(c, im.resize((w, int(im.height * w / im.width)))) for c, im in imgs]
        h = max(im.height for _, im in imgs) + 24
        cols = 3
        rows = (len(imgs) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * w, rows * h), "black")
        draw = ImageDraw.Draw(sheet)
        for i, (c, im) in enumerate(imgs):
            x, y = (i % cols) * w, (i // cols) * h
            sheet.paste(im, (x, y + 24))
            draw.text((x + 6, y + 4), c, fill="white")
        sheet.save(OUT / f"sheet-{step}.png")


def main():
    codes = sys.argv[1:] or list(LANGS)
    results = {}
    for code in codes:
        make_save(code)
        results[code] = run_language(code)
        print(f"{code}: {results[code][0]} passed, {results[code][1]} failed, "
              f"scanner {'FLAGGED' if results[code][2] else 'clean'}", flush=True)
    sheets(codes)
    bad = [c for c, (_, failed, flagged) in results.items() if failed or flagged]
    print(f"=== {len(codes)} language(s); look at: {', '.join(bad) if bad else 'none'}; sheets in {OUT}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
