#!/usr/bin/env python3
"""hunt_after.py [FLOW ...]: the screens right after a battle, on the Mac instance. Each flow
starts from a start point, fights a wild battle to one kind of ending and captures the window
(HD overlay included) about once a second from the last turn until the field is back, so a
leftover from the battle (the Caught! card's stat stages, beta.9) shows in the frames.

Flows: win (route4-grass, KO the foe), run (route4-grass, Run), catch (route4-grass, a ball,
the Pokédex entry, "Yes" to a nickname, the keyboard's default name), evolve (route1-rowlet,
Rowlet set 1 Exp. short of Lv. 17: the level-up card, then Dartrix's evolution), learn (route1-rowlet, Rowlet with
an Everstone 1 Exp. short of LEARN_LEVEL, default 18 (Foresight), knowing four moves: the HD
"forget a move" page, B to its "Don't learn" row, A to confirm), tutorial (owner-before-kukui-catch:
walk to Kukui, his catch demo; his tip needs three lines in the HD message box, HXW, beta.9).

Checks per flow: the battle ended the expected way (scene), the field came back, and no overlay
slot is left in the field that was not there before the battle ("overlay" status). Output in
.local/hunt/after/FLOW/NN.png plus sheet-FLOW.png to look over by eye. Exit 1 if a check failed.
"""
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / ".local/hunt/after"
FAILS = []


def sh(*args, timeout=120):
    return subprocess.run(args, capture_output=True, text=True, timeout=timeout).stdout


def send(cmd):
    return sh("python3", str(ROOT / "tools/psd.py"), "send", cmd, timeout=60)


def scene():
    m = re.search(r"^scene: (.*)$", send("scene"), re.M)
    return m.group(1).strip() if m else "?"


def press(key, wait=1.0):
    send(f"press {key} 3")
    time.sleep(wait)


def check(flow, name, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'} {flow}: {name} {detail}", flush=True)
    if not ok:
        FAILS.append(f"{flow}: {name} {detail}")
    return ok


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


class Shots:
    def __init__(self, flow):
        self.dir = OUT / flow
        self.dir.mkdir(parents=True, exist_ok=True)
        for p in [*self.dir.glob("*.png"), *self.dir.glob("*.txt")]:
            p.unlink()
        self.n = 0

    def take(self, label=""):
        self.n += 1
        capture(self.dir / f"{self.n:02d}{'-' + label if label else ''}.png")


FIELD_SLOTS = set()


def slots():
    """Overlay slots with a display list now ("overlay" status: [N: x,y WxH ...])."""
    return set(re.findall(r"\[(\d+): ", send("overlay")))


def encounter(flow):
    global FIELD_SLOTS
    time.sleep(2)
    FIELD_SLOTS = slots()
    s = scene()
    for _ in range(60):
        if s != "FieldRo":
            break
        send("stick -150 0 25"); time.sleep(1.4); s = scene()
        if s != "FieldRo":
            break
        send("stick 150 0 25"); time.sleep(1.4); s = scene()
    for _ in range(10):
        if s == "Battle":
            break
        time.sleep(1.5); s = scene()
    if not check(flow, "wild battle starts", s == "Battle", f"scene {s}"):
        return False
    for _ in range(20):
        if "menu command" in send("battle"):
            return True
        time.sleep(1.5)
    return check(flow, "command menu", False)


def until_field(flow, shots, presses="a", limit=60, label=""):
    """Capture about once a second, pressing a key every few frames, until the field is back.
    Then checks the battle layers are gone (the first shot in the field is kept as -field)."""
    seen = []
    for i in range(limit):
        s = scene()
        if not seen or seen[-1] != s:
            seen.append(s)
        shots.take(label or s.split(":")[0])
        if s == "FieldRo":
            time.sleep(2.5)
            shots.take("field")
            after = slots()
            extra = sorted(after - FIELD_SLOTS)
            check(flow, "no HD layers left over in the field", not extra,
                  f"slots before the battle {sorted(FIELD_SLOTS)}, after {sorted(after)}")
            break
        if presses and i % 2 == 1:
            press(presses, 0.2)
        time.sleep(0.6)
    check(flow, "back in the field", seen and seen[-1] == "FieldRo", " -> ".join(seen))
    return seen


def flow_win():
    shots = Shots("win")
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route4-grass", timeout=200)
    if not encounter("win"):
        return
    for _ in range(4):                  # Fight, first move; Lv. 100 lead: one turn is enough
        press("up", 0.8); press("a", 0.8); press("a", 0.5)
        shots.take("turn")
        if "menu command" not in send("battle"):
            break
    until_field("win", shots)


def flow_run():
    shots = Shots("run")
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route4-grass", timeout=200)
    if not encounter("run"):
        return
    press("down", 0.8)
    shots.take("run-picked")
    press("a", 0.5)
    until_field("run", shots, presses="")


def flow_catch():
    shots = Shots("catch")
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route4-grass", timeout=200)
    if not encounter("catch"):
        return
    caught = False
    for _ in range(6):
        send("action battle-bag"); time.sleep(3)
        for _ in range(6):
            if "Poké Balls" in (sh("python3", str(ROOT / "tools/psd.py"), "log", "120").split("battle-ui: page bag")[-1][:200]):
                break
            press("r", 1.5)
        shots.take("bag")
        press("a", 3)
        for _ in range(14):
            time.sleep(2)
            s = scene()
            shots.take("throw")
            if s == "Zukan":
                caught = True
                break
            if "menu command" in send("battle"):
                break
        if caught:
            break
    if not check("catch", "Pokédex entry after the catch", caught, f"scene {scene()}"):
        return
    for _ in range(4):
        time.sleep(1.2); shots.take("dex")
    press("a", 3); shots.take("after-dex")          # leaves the entry
    for _ in range(6):                               # to the nickname question
        if "choice" in send("ctl state") and "Yes" in send("ctl state"):
            break
        press("a", 1.5); shots.take("to-question")
    shots.take("question")
    press("a", 3); shots.take("keyboard")            # Yes
    press("start", 1.5); press("a", 3)               # the keyboard's OK, default name
    until_field("catch", shots, presses="a")


def flow_evolve():
    shots = Shots("evolve")
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route1-rowlet", timeout=200)
    print("  " + send("partyedit 1 722 16 3119 Rowlet 65").strip().splitlines()[-1][:120])
    if not encounter("evolve"):
        return
    seen = []
    for _ in range(90):
        s = scene()
        if not seen or seen[-1] != s:
            seen.append(s)
        if s == "Evolution" or s == "FieldRo":
            break
        if "menu command" in send("battle"):
            press("up", 0.6); press("a", 0.6); press("a", 0.4)
        else:
            press("a", 0.2)
        shots.take("battle")
        time.sleep(0.6)
    check("evolve", "evolution after the battle", "Evolution" in seen, " -> ".join(seen))
    until_field("evolve", shots, presses="a", limit=90)


def flow_learn():
    shots = Shots("learn")
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "route1-rowlet", timeout=200)
    # Rowlet, an Everstone (no evolution in the way), LEARN_LEVEL - 1 and 1 Exp. short of
    # LEARN_LEVEL (Medium Slow: 6/5 n^3 - 15 n^2 + 100 n - 140), knowing four moves.
    import os
    n = int(os.environ.get("LEARN_LEVEL", "18"))
    exp = int(1.2 * n ** 3 - 15 * n ** 2 + 100 * n - 140) - 1
    for cmd in (f"partyedit 1 722 {n - 1} {exp} Rowlet 65", "partyitem 1 229", "partymoves 1 33 670 45 64"):
        out = send(cmd).strip().splitlines()
        print("  " + next((l for l in out if l.split(":")[0] in ("party", "partyedit", "partyitem", "partymoves")), out[-1] if out else "")[:120])
    if not encounter("learn"):
        return
    seen = []
    for _ in range(60):
        s = scene()
        if not seen or seen[-1] != s:
            seen.append(s)
        if s == "FieldRo":
            break
        if "menu command" in send("battle"):
            press("up", 0.6); press("a", 0.6); press("a", 0.4)
        elif "move-learn: page choose" in send("battleui"):
            press("b", 0.6); press("a", 0.8); press("a", 0.8)   # B: "Don't learn" row, A, A: confirm
        else:
            press("a", 0.2)
        shots.take("battle")
        time.sleep(0.9)
    log = sh("python3", str(ROOT / "tools/psd.py"), "log", "1500")
    check("learn", "the HD move page came up and B, A kept the four moves",
          "did not learn Foresight" in log, f"scenes {' -> '.join(seen)}")
    until_field("learn", shots, presses="a", limit=40)


def flow_tutorial():
    """Kukui's catch demo: his tip ("You've gotta weaken a Pokémon up a bit before you try
    lobbing a Poké Ball at it!") takes three lines in the HD box; the third was never drawn."""
    shots = Shots("tutorial")
    sh("zsh", str(ROOT / ".local/loadsave.sh"), "owner-before-kukui-catch-20261128-181502", timeout=200)
    for _ in range(30):                       # up the road to Kukui, through his lines
        if scene() == "Battle":
            break
        send("stick 0 150 40"); time.sleep(1.2); press("a", 0.8)
        send("stick -40 150 60"); time.sleep(1.4)
    if not check("tutorial", "Kukui's demo battle starts", scene() == "Battle", f"scene {scene()}"):
        return
    tip = False
    for i in range(120):
        if scene() != "Battle":
            break
        t = re.search(r'toast "(.*)"', send("plates"))
        if t and "Ball at it" in t.group(1):
            time.sleep(1.0)
            shots.take("tip")
            tip = True
            break
        if i % 3 == 0:
            press("a", 0.1)
        time.sleep(0.3)
    check("tutorial", "the tip reached the HD box whole", tip)
    global FIELD_SLOTS
    FIELD_SLOTS = {"0"}          # Kukui talks right after the demo: the HD dialogue box (slot 0)
    until_field("tutorial", shots, presses="a", limit=60)


FLOWS = {"win": flow_win, "run": flow_run, "catch": flow_catch, "evolve": flow_evolve, "learn": flow_learn,
         "tutorial": flow_tutorial}


def sheet(flow):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return
    files = sorted((OUT / flow).glob("*.png"))
    if not files:
        return
    w, cols = 400, 5
    imgs = [Image.open(p).convert("RGB") for p in files]
    imgs = [im.resize((w, int(im.height * w / im.width))) for im in imgs]
    h = max(im.height for im in imgs) + 18
    rows = (len(imgs) + cols - 1) // cols
    out = Image.new("RGB", (cols * w, rows * h), "black")
    d = ImageDraw.Draw(out)
    for i, (p, im) in enumerate(zip(files, imgs)):
        x, y = (i % cols) * w, (i // cols) * h
        out.paste(im, (x, y + 18))
        d.text((x + 4, y + 3), p.stem, fill="white")
    out.save(OUT / f"sheet-{flow}.png")


def main():
    for name in sys.argv[1:] or list(FLOWS):
        print(f"{name}:", flush=True)
        FLOWS[name]()
        sheet(name)
    print(f"=== {len(FAILS)} failed check(s); sheets in {OUT}")
    for f in FAILS:
        print(f"  {f}")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
