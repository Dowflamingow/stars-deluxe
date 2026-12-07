#!/usr/bin/env python3
"""PC box tests: drive the Box screen of a running instance and check every move.

Needs the game on the Box screen (`psd.py send pc` from the field) with nothing carried, and the
plugin's `boxes trace` command (each cursor change with its frame). Nothing is saved: the moves
and swaps only touch the game's memory.

  boxtest.py [nav|held|carry|swap|all] ...   (default: all)

The HD layout (docs/BOXES.md): the box is 6x5 slots (0-29), the party one row of six under it
(30-35), the Box List pill under the last party slot (38) and the box name above (36). Moves wrap
along rows; down from the last box row goes to the party slot under it; up from party slot i to
box slot 24+i; down from the party to the Box List; the name and the Box List keep the game's own
up/down (Box List down -> name, name up -> Box List, name down -> the column last left).
"""
import re
import sys
import time
from collections import deque
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import psd  # noqa: E402

SDMC = psd.DEFAULT_SDMC
NAME, LIST = 36, 38
DIRS = ("up", "down", "left", "right")
STICK = {"up": (0, 150), "down": (0, -150), "left": (-150, 0), "right": (150, 0)}
GAP = 0.12          # extra wait after each press (the send itself takes ~0.4 s)

failures = []
checks = 0


def send(*cmds):
    return psd.send(SDMC, list(cmds))


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        failures.append(what)
        print("  FAIL", what)
    return ok


def cursor_number(text):
    m = re.match(r"slot (\d+)", text)
    if m:
        return int(m.group(1))
    m = re.match(r"party (\d+)", text)
    if m:
        return 29 + int(m.group(1))
    return {"box list": LIST, "box name": NAME}.get(text, -1)


def status():
    out = send("boxes status")
    line = [l for l in out.splitlines() if l.startswith("boxes: menu flips")][-1]
    m = re.search(r", box (\d+), mode (\w+), cursor (slot \d+|party \d+|box list|box name|\w+)"
                  r"(?: \(([^)]*)\))?(?:, holding ([^,]+))?", line)
    real = re.search(r"real cursor (\d+)", line)
    return {
        "box": int(m.group(1)), "mode": m.group(2), "cursor": cursor_number(m.group(3)),
        "label": m.group(4) or "", "holding": (m.group(5) or "").strip(),
        "real": int(real.group(1)) if real else -1, "line": line,
    }


def trace(with_frame=False):
    """Cursor changes since the last read: [(frame, cursor, mode letter)] (and the frame now)."""
    out = send("boxes trace")
    line = [l for l in out.splitlines() if l.startswith("boxes trace")][-1]
    frame = int(re.search(r"frame (\d+)", line).group(1))
    steps = []
    for item in line.split(":", 1)[1].split()[0:]:
        m = re.match(r"(\d+):(\d+)([a-z])", item)
        if m:
            steps.append((int(m.group(1)), int(m.group(2)), m.group(3)))
    return (frame, steps) if with_frame else steps


def remember(c, lastcol):
    """The column the game goes back to from the name: the last box column, 5 after the Box List."""
    return c % 6 if c < 30 else 5 if c == LIST else lastcol


def model(c, d, lastcol):
    """Where the HD layout sends the cursor; None where it is left to the game and not modelled."""
    if c < 30:
        r, col = divmod(c, 6)
        return {"up": c - 6 if r else NAME, "down": c + 6 if r < 4 else 30 + col,
                "left": c - 1 if col else c + 5, "right": c + 1 if col < 5 else c - 5}[d]
    if 30 <= c <= 35:
        i = c - 30
        return {"left": 30 + (i + 5) % 6, "right": 30 + (i + 1) % 6, "up": 24 + i, "down": LIST}[d]
    if c == LIST:
        return {"up": 35, "down": NAME}.get(d)
    if c == NAME:
        return {"up": LIST, "down": lastcol}.get(d)
    return None


def press(d, how):
    if how == "dpad":
        send(f"press {d} 2")
    else:
        x, y = STICK[d]
        send(f"stick {x} {y} 2")
    time.sleep(GAP)


def where(c):
    if c < 30:
        return f"slot {c}"
    if c < 36:
        return f"party {c - 29}"
    return {NAME: "name", LIST: "box list"}.get(c, str(c))


class Walker:
    def __init__(self, mode):
        s = status()
        self.c, self.mode = s["cursor"], mode
        self.lastcol = self.c % 6 if self.c < 30 else 0
        check(s["mode"] == mode, f"start mode {s['mode']} (want {mode})")
        trace()

    def step(self, d, how, log):
        want = model(self.c, d, self.lastcol)
        press(d, how)
        log.append((self.c, d, how, want))
        if want is not None:
            self.c = want
            self.lastcol = remember(want, self.lastcol)

    def verify(self, log, label):
        """Compare the trace with the moves pressed since the last verify."""
        got = trace()
        s = status()
        seen = [c for _, c, _ in got]
        modes = {m for _, _, m in got}
        want = [w for _, _, _, w in log if w is not None]
        ok = check(seen == want, f"{label}: moves {[where(c) for c in seen]} (want {[where(c) for c in want]})")
        if not ok:
            for (frm, d, how, w), g in zip(log, seen + [None] * len(log)):
                if g != w:
                    print(f"    first wrong: {how} {d} from {where(frm)} -> {where(g) if g is not None else 'nothing'}"
                          f" (want {where(w)})")
                    break
        check(modes <= {self.mode[0]}, f"{label}: mode changed {modes}")
        check(s["cursor"] == s["real"], f"{label}: drawn cursor {where(s['cursor'])} vs game {where(s['real'])}")
        check(s["cursor"] == self.c, f"{label}: ended on {where(s['cursor'])} (want {where(self.c)})")
        self.c = s["cursor"]     # carry on from where it really is
        self.lastcol = remember(self.c, self.lastcol)
        return ok

    def goto(self, target, how="dpad", log=None):
        """Shortest walk over modelled moves."""
        prev = {self.c: None}
        q = deque([self.c])
        while q:
            c = q.popleft()
            if c == target:
                break
            for d in DIRS:
                n = model(c, d, self.lastcol)
                if n is not None and n not in prev and n != NAME:
                    prev[n] = (c, d)
                    q.append(n)
        path = []
        c = target
        while prev.get(c):
            c, d = prev[c]
            path.append(d)
        for d in reversed(path):
            self.step(d, how, log)


def test_nav(mode):
    """Every cell of the box, the party and the Box List, each direction, by D-pad and stick."""
    print(f"nav ({mode}): every cell x 4 directions x D-pad/stick")
    w = Walker(mode)
    cells = list(range(30)) + list(range(30, 36)) + [LIST]
    todo = {(c, d, how) for c in cells for d in DIRS for how in ("dpad", "stick")
            if model(c, d, 0) is not None}
    log, batch = [], 0
    while todo:
        here = [(d, how) for (c, d, how) in todo if c == w.c]
        if not here:
            # nearest cell with work left
            best = min({c for c, _, _ in todo}, key=lambda c: (abs(c - w.c), c))
            w.goto(best, "dpad", log)
            continue
        d, how = sorted(here)[0]
        todo.discard((w.c, d, how))
        w.step(d, how, log)
        if w.c == NAME:          # name down depends on the game's memory: step back up the way it came
            w.step("up", "dpad", log)
        if len(log) >= 40:
            batch += 1
            w.verify(log, f"nav {mode} batch {batch}")
            log = []
    if log:
        w.verify(log, f"nav {mode} batch {batch + 1}")


def held_run(w, d, how, seconds, label, keys=None):
    """Hold for `seconds` of game frames (the Mac may run under 60 fps) and check each move."""
    frames = int(seconds * 60)
    start, _ = trace(True)
    if how == "dpad":
        send(*[f"hold {k}" for k in (keys or [d])])
    else:
        x, y = STICK[d] if keys is None else keys
        send(f"stick {x} {y} {frames}")
    got, now = [], start
    while now < start + frames:
        time.sleep(0.25)
        now, steps = trace(True)
        got += steps
    if how == "dpad":
        send(*[f"release {k}" for k in (keys or [d])])
    end = now
    while now < end + 30:
        time.sleep(0.25)
        now, steps = trace(True)
        got += steps
    s = status()
    # every step one modelled move along d; first after 18 frames, then every 6
    c, ok = w.c, True
    for i, (frame, n, _) in enumerate(got):
        want = model(c, d, w.lastcol)
        if want is not None and n != want:
            check(False, f"{label}: step {i + 1} {where(c)} -> {where(n)} (want {where(want)})")
            ok = False
            break
        w.lastcol = remember(n, w.lastcol)
        c = n
    gaps = [b[0] - a[0] for a, b in zip(got, got[1:])]
    check(len(got) >= frames // 6 - 4, f"{label}: only {len(got)} moves in {frames} frames")
    if gaps:
        check(14 <= gaps[0] <= 22, f"{label}: first repeat after {gaps[0]} frames (want ~18)")
        check(all(4 <= g <= 9 for g in gaps[1:]), f"{label}: repeat gaps {sorted(set(gaps[1:]))} (want ~6)")
    check(s["cursor"] == s["real"], f"{label}: drawn {where(s['cursor'])} vs game {where(s['real'])}")
    check(s["cursor"] == c, f"{label}: ended on {where(s['cursor'])} (want {where(c)})")
    if ok:
        print(f"  ok {label}: {len(got)} moves, " + " ".join(where(n) for _, n, _ in got[:12])
              + (" ..." if len(got) > 12 else ""))
    w.c = s["cursor"]
    w.lastcol = remember(w.c, w.lastcol)


def test_held(mode):
    print(f"held ({mode}): each direction held from the box, the party and the Box List, D-pad and stick")
    w = Walker(mode)
    for start, d in ((2, "down"), (32, "up"), (LIST, "up"), (13, "left"), (33, "right"), (16, "right"),
                     (31, "left")):
        for how in ("dpad", "stick"):
            log = []
            w.goto(start, "dpad", log)
            w.verify(log, f"goto {where(start)}") if log else None
            held_run(w, d, how, 2.0, f"{mode} hold {how} {d} from {where(start)}")
    # diagonals: the vertical one wins and only it repeats
    for start, keys, stick, d in ((14, ["down", "left"], (-110, -110), "down"),
                                  (33, ["up", "right"], (110, 110), "up")):
        log = []
        w.goto(start, "dpad", log)
        w.verify(log, f"goto {where(start)}") if log else None
        held_run(w, d, "dpad", 1.5, f"{mode} diagonal D-pad {'+'.join(keys)} from {where(start)}", keys)
        log = []
        w.goto(start, "dpad", log)
        w.verify(log, f"goto {where(start)}") if log else None
        held_run(w, d, "stick", 1.5, f"{mode} diagonal stick {stick} from {where(start)}", stick)
    # mostly sideways stick: the stronger axis
    log = []
    w.goto(14, "dpad", log)
    w.verify(log, "goto slot 14") if log else None
    held_run(w, "right", "stick", 1.0, f"{mode} stick (150,-90) from slot 14", (150, -90))


def wait_mode(want, timeout=6.0):
    """Status once the game is in `want` with no action of ours running (or the last seen)."""
    end = time.time() + timeout
    while True:
        s = status()
        if (s["mode"] == want and "running 0" in s["line"]) or time.time() > end:
            return s
        time.sleep(0.25)


def press_a(want):
    send("press a 2")
    time.sleep(0.3)
    return wait_mode(want)


def pick_up(slot):
    w = Walker("idle")
    log = []
    w.goto(slot, "dpad", log)
    if log:
        w.verify(log, f"goto {where(slot)}")
    s = status()
    name = s["label"]
    s = press_a("carrying")
    check(s["mode"] == "carrying", f"A on {where(slot)} ({name}): mode {s['mode']} (want carrying)")
    check(s["holding"] == name, f"A on {where(slot)}: holding '{s['holding']}' (want '{name}')")
    return name


def put_down():
    s = press_a("idle")
    check(s["mode"] == "idle", f"A to put down: mode {s['mode']} (want idle)")
    return s


def test_carry():
    print("carrying: pick up box slot 0, then the nav and held tests while carrying")
    name = pick_up(0)
    if failures and status()["mode"] != "carrying":
        return
    test_nav("carrying")
    test_held("carrying")
    w = Walker("carrying")
    log = []
    w.goto(0, "dpad", log)
    w.verify(log, "back to slot 0")
    s = put_down()
    check(s["label"] == name, f"put back on slot 0: '{s['label']}' (want '{name}')")


def label_at(w, cell):
    log = []
    w.goto(cell, "dpad", log)
    if log:
        w.verify(log, f"goto {where(cell)}")
    return status()["label"]


def test_swap():
    """hex's case: a box Pokémon onto a party one and back, by D-pad and by stick."""
    print("swap: box <-> party, party <-> party, box <-> box")
    for how in ("dpad", "stick"):
        for a, b in ((0, 32), (32, 34), (0, 7), (24, 35), (30, 35)):
            w = Walker("idle")
            la, lb = label_at(w, a), label_at(w, b)
            if not la:
                check(False, f"swap {where(a)}: empty")
                continue
            label_at(w, a)
            press_a("carrying")
            w = Walker("carrying")
            log = []
            for d in route(w, b):
                w.step(d, how, log)
            w.verify(log, f"swap {how} carry {where(a)} -> {where(b)}")
            s = press_a("idle")
            check(s["mode"] == "idle", f"swap {where(a)}<->{where(b)}: mode {s['mode']} after A (want idle)")
            w = Walker("idle")
            na, nb = label_at(w, a), label_at(w, b)
            ok = check(na == lb and nb == la, f"swap {how} {where(a)}<->{where(b)}: now '{na}'/'{nb}' (want '{lb}'/'{la}')")
            if ok:
                print(f"  ok swap {how} {where(a)} ({la}) <-> {where(b)} ({lb})")
            # and back
            label_at(w, a)
            press_a("carrying")
            w = Walker("carrying")
            log = []
            w.goto(b, "dpad", log)
            w.verify(log, f"swap back carry {where(a)} -> {where(b)}")
            press_a("idle")
            w = Walker("idle")
            check(label_at(w, a) == la and label_at(w, b) == lb, f"swap back {where(a)}<->{where(b)}")


# --- Taps (layer coordinates, BoxesGrid.cpp) ---
GRID_X, GRID_Y, CELL_W, CELL_H, GAP_PX = 14, 40, 60, 25, 2
PARTY_Y, PARTY_H = GRID_Y + 5 * (CELL_H + GAP_PX) - GAP_PX + 8, 26
NAME_RECT = (GRID_X + 16 + 4, 11, 170, 24)


def cell_center(i):
    if i < 30:
        return GRID_X + (i % 6) * (CELL_W + GAP_PX) + CELL_W // 2, GRID_Y + (i // 6) * (CELL_H + GAP_PX) + CELL_H // 2
    return GRID_X + (i - 30) * (CELL_W + GAP_PX) + CELL_W // 2, PARTY_Y + PARTY_H // 2


def squeeze():
    out = send("aspect")
    m = re.search(r"widescreen: aspect ([0-9.]+)", out)
    a = float(m.group(1)) if m else 0.0
    return 1.0 if a == 0 else a / (400 / 240)


def tap(x, y, sq):
    """A tap at layer (x, y), as a touch on the picture (Cursor.cpp TouchToLayer, inverted)."""
    tx = ((x - 200) / sq + 200) * 320 / 400
    send(f"move {int(round(tx))} {int(y)}", "tap 4")
    time.sleep(0.5)


def log_since(mark):
    text = psd.read_log(SDMC)
    return text[mark:] if len(text) >= mark else text


def test_taps():
    print("taps: move, pick up, drop (swap), arrows, picker, exit and re-open")
    sq = squeeze()
    s = status()
    box = s["box"]
    # move by tap: corners, middle, party ends
    for target in (7, 0, 5, 29, 24, 14, 30, 35, 32):
        trace()
        tap(*cell_center(target), sq)
        s = status()
        moves = [c for _, c, _ in trace()]
        check(s["cursor"] == target and s["real"] == target,
              f"tap {where(target)}: cursor {where(s['cursor'])} / game {where(s['real'])}")
        check(moves == [target], f"tap {where(target)}: moved {[where(c) for c in moves]} (want just {where(target)})")
    # hex's case by touch: box slot onto a party slot and back
    w = Walker("idle")
    la, lb = label_at(w, 0), label_at(w, 32)
    tap(*cell_center(0), sq)
    tap(*cell_center(0), sq)        # tap again: pick up (A)
    s = wait_mode("carrying")
    check(s["mode"] == "carrying" and s["holding"] == la, f"tap tap slot 0: {s['mode']}, holding '{s['holding']}'")
    tap(*cell_center(32), sq)
    s = status()
    check(s["cursor"] == 32 and s["mode"] == "carrying", f"carrying, tap party 3: {where(s['cursor'])} {s['mode']}")
    tap(*cell_center(32), sq)        # drop
    s = wait_mode("idle")
    w = Walker("idle")
    na, nb = label_at(w, 0), label_at(w, 32)
    check(na == lb and nb == la, f"tap swap slot 0 <-> party 3: now '{na}'/'{nb}' (want '{lb}'/'{la}')")
    tap(*cell_center(0), sq)
    tap(*cell_center(0), sq)
    wait_mode("carrying")
    tap(*cell_center(32), sq)
    tap(*cell_center(32), sq)
    wait_mode("idle")
    w = Walker("idle")
    check(label_at(w, 0) == la and label_at(w, 32) == lb, "tap swap back")
    # arrows
    nx, ny, nw, nh = NAME_RECT
    tap(nx + nw + 12, ny + nh // 2, sq)
    s = wait_mode("idle")
    time.sleep(0.8)
    s = status()
    check(s["box"] == box % 32 + 1 or s["box"] == 1, f"tap next arrow: box {s['box']} (was {box})")
    tap(nx - 12, ny + nh // 2, sq)
    time.sleep(1.2)
    s = status()
    check(s["box"] == box, f"tap previous arrow: box {s['box']} (want {box})")
    # the picker: open by the name, choose box 1, then back to the start box
    mark = len(psd.read_log(SDMC))
    tap(nx + nw // 2, ny + nh // 2, sq)
    time.sleep(0.5)
    check("boxes: picker open" in log_since(mark), "tap the box name: picker opens")
    # first tile (box 1): the panel's top-left tile
    mark = len(psd.read_log(SDMC))
    # tile positions depend on the box count: find tile 0 by stepping down the panel's left edge
    for y in range(30, 200, 6):
        tap(30, y, sq)
        if "go to box" in log_since(mark) or "picker closed" in log_since(mark):
            break
    text = log_since(mark)
    check("boxes: go to box 1" in text, f"tap a picker tile: {'go to box 1' if 'go to box 1' in text else text.strip().splitlines()[-3:]}")
    end = time.time() + 30
    while status()["box"] != 1 and time.time() < end:
        time.sleep(0.5)
    check(status()["box"] == 1, f"picker took the boxes to box 1 (now {status()['box']})")
    # open it again and leave it with a tap outside
    mark = len(psd.read_log(SDMC))
    tap(nx + nw // 2, ny + nh // 2, sq)
    time.sleep(0.5)
    tap(2, 2, sq)                    # outside the panel: Back
    time.sleep(0.5)
    check("picker closed (back)" in log_since(mark), "tap outside the picker: closes it")
    s = picker_to(box, 32)
    check(s["box"] == box, f"back to box {box} by the picker: box {s['box']}")
    # exit with B, then re-open
    send("press b 2")
    time.sleep(3)
    send("pc")
    end = time.time() + 20
    while time.time() < end:
        try:
            s = status()
            if s["mode"] == "idle":
                break
        except Exception:
            pass
        time.sleep(1)
    check(s["mode"] == "idle", f"PC re-opened: mode {s['mode']}")


def wait_box(want, timeout=30):
    end = time.time() + timeout
    while time.time() < end:
        s = status()
        if s["box"] == want and s["mode"] in ("idle", "carrying") and "running 0" in s["line"]:
            return s
        time.sleep(0.4)
    return status()


def picker_to(box, unlocked):
    """Box List -> picker -> the D-pad to `box` -> A (the HD picker, keys only)."""
    w = Walker(status()["mode"])
    log = []
    w.goto(LIST, "dpad", log)
    if log:
        w.verify(log, "goto box list")
    send("press a 2")
    time.sleep(0.6)
    s = status()
    m = re.search(r"picker on box (\d+)", s["line"])
    if not check(m is not None, "A on the Box List: picker opens"):
        return s
    here = int(m.group(1))
    steps = (box - here) % unlocked
    key, n = ("right", steps) if steps <= unlocked - steps else ("left", unlocked - steps)
    for _ in range(n):
        send(f"press {key} 2")
        time.sleep(0.15)
    s = status()
    m = re.search(r"picker on box (\d+)", s["line"])
    check(m is not None and int(m.group(1)) == box, f"picker cursor on box {m.group(1) if m else '?'} (want {box})")
    send("press a 2")
    return wait_box(box)


def test_keys():
    print("keys: L/R, held R, Y details, X options, A on the name, the picker by D-pad, deposit/withdraw")
    s = status()
    box = s["box"]
    unlocked = 32   # the test save has every box
    nxt = box % unlocked + 1
    send("press r 2")
    check(wait_box(nxt, 6)["box"] == nxt, f"R: box {status()['box']} (want {nxt})")
    send("press l 2")
    check(wait_box(box, 6)["box"] == box, f"L: box {status()['box']} (want {box})")
    send("hold r")
    time.sleep(2.5)
    send("release r")
    time.sleep(1.5)
    s = wait_mode("idle")
    moved = (s["box"] - box) % unlocked
    check(moved >= 2, f"R held 2.5 s: {moved} boxes on (want it to keep turning)")
    s = picker_to(box, unlocked)
    check(s["box"] == box, f"picker back to box {box}: box {s['box']}")
    # Y: details on and off
    send("press y 2")
    time.sleep(0.6)
    check("(details)" in status()["line"], "Y: details on")
    send("press y 2")
    time.sleep(0.6)
    check("(details)" not in status()["line"], "Y again: details off")
    # X on a Pokemon: the game's menu; B closes it
    w = Walker("idle")
    label_at(w, 0)
    send("press x 2")
    s = wait_mode("modal")
    check(s["mode"] == "modal", f"X on slot 0: mode {s['mode']} (want the menu)")
    send("press b 2")
    s = wait_mode("idle")
    check(s["mode"] == "idle", f"B on the menu: mode {s['mode']} (want idle)")
    # A on the box name: the game's box menu; B closes it
    w = Walker("idle")
    log = []
    w.goto(0, "dpad", log)
    w.step("up", "dpad", log)
    w.verify(log, "goto the name")
    send("press a 2")
    s = wait_mode("modal")
    check(s["mode"] == "modal", f"A on the name: mode {s['mode']} (want the box menu)")
    send("press b 2")
    s = wait_mode("idle")
    time.sleep(0.5)
    s = status()
    check(s["mode"] == "idle" and s["cursor"] == NAME, f"B on the box menu: {s['mode']} at {where(s['cursor'])}")
    # deposit the last party Pokemon into an empty slot (5 left), then take it back
    empty = None
    for _ in range(unlocked):
        w = Walker("idle")
        empty = next((c for c in range(30) if label_at(w, c) == "empty"), None)
        if empty is not None:
            break
        b = status()["box"]
        send("press r 2")
        wait_box(b % unlocked + 1, 6)
    if not check(empty is not None, "a box with an empty slot"):
        return
    last = label_at(w, 35)
    press_a("carrying")
    w = Walker("carrying")
    log = []
    w.goto(empty, "dpad", log)
    w.verify(log, f"carry party 6 -> {where(empty)}")
    press_a("idle")
    w = Walker("idle")
    check(label_at(w, empty) == last and label_at(w, 35) == "empty",
          f"deposit {last}: slot {label_at(w, empty)!r}, party 6 {label_at(w, 35)!r}")
    label_at(w, empty)
    press_a("carrying")
    w = Walker("carrying")
    log = []
    w.goto(35, "dpad", log)
    w.verify(log, f"carry {where(empty)} -> party 6")
    press_a("idle")
    w = Walker("idle")
    check(label_at(w, 35) == last and label_at(w, empty) == "empty", f"withdraw {last} back to party 6")


def test_menu():
    """X on a Pokemon, then each of the game's menu items, backed out of with B; the box must
    come back idle on the same cell with the drawn and the game's cursor agreeing."""
    print("menu: X > Summary, Held Item, Markings, Release (backed out of)")
    for cell in (8, 31):
        for k, item in enumerate(("Move", "Summary", "Held Item", "Markings", "Release")):
            if item == "Move":
                continue
            w = Walker("idle")
            label = label_at(w, cell)
            send("press x 2")
            s = wait_mode("modal")
            if not check(s["mode"] == "modal", f"X on {where(cell)}: menu"):
                continue
            for _ in range(k):
                send("press down 2")
                time.sleep(0.25)
            send("press a 2")
            time.sleep(2.5)
            # back out: B until the box is idle again (Summary is its own screen)
            for _ in range(6):
                s = status()
                if s["mode"] == "idle" and "running 0" in s["line"]:
                    break
                send("press b 2")
                time.sleep(1.5)
            s = wait_mode("idle")
            ok = check(s["mode"] == "idle", f"{item} on {where(cell)}: back to idle ({s['mode']})")
            ok &= check(s["cursor"] == cell and s["real"] == cell,
                        f"{item} on {where(cell)}: cursor {where(s['cursor'])} / game {where(s['real'])} (want {where(cell)})")
            ok &= check(s["label"] == label, f"{item} on {where(cell)}: still '{s['label']}' (want '{label}')")
            # input works again: one step and back
            trace()
            press("right", "dpad")
            press("left", "dpad")
            moves = [c for _, c, _ in trace()]
            want = [model(cell, "right", 0), cell]
            ok &= check(moves == want, f"{item} on {where(cell)}: keys after it moved {[where(c) for c in moves]}")
            if ok:
                print(f"  ok {item} on {where(cell)} ({label})")


def test_lastmon():
    """A 1-Pokemon party (an early save): putting it in a box is refused with the game's
    message over the HD box; A closes it and the Pokemon is back on party 1."""
    print("last Pokemon: the game refuses, the message shows over the box")
    w = Walker("idle")
    if not check(label_at(w, 31) == "empty", "this save has one Pokemon in the party"):
        return
    name = label_at(w, 30)
    press_a("carrying")
    w = Walker("carrying")
    log = []
    w.goto(7, "dpad", log)
    w.verify(log, "carry party 1 -> slot 7")
    send("press a 2")
    time.sleep(1.5)
    s = status()
    check(s["mode"] == "modal" and "running 0" in s["line"], f"refused: the message is up ({s['mode']})")
    send("press a 2")
    s = wait_mode("idle")
    check(s["mode"] == "idle" and s["cursor"] == 30 and s["real"] == 30 and s["label"] == name,
          f"after the message: {s['mode']} on {where(s['cursor'])} ({s['label']}), want idle on party 1 ({name})")
    trace()
    press("right", "dpad")
    press("left", "dpad")
    check([c for _, c, _ in trace()] == [31, 30], "keys work after it")


def route(w, target):
    """The directions of the shortest modelled walk from w.c (without moving)."""
    prev = {w.c: None}
    q = deque([w.c])
    while q:
        c = q.popleft()
        for d in DIRS:
            n = model(c, d, w.lastcol)
            if n is not None and n not in prev and n != NAME:
                prev[n] = (c, d)
                q.append(n)
    path, c = [], target
    while prev.get(c):
        c, d = prev[c]
        path.append(d)
    return list(reversed(path))


def main(argv):
    which = argv or ["all"]
    s = status()
    if s["mode"] != "idle":
        sys.exit(f"put the game on the Box screen with nothing carried first ({s['line']})")
    t0 = time.time()
    if "all" in which or "nav" in which:
        test_nav("idle")
    if "all" in which or "held" in which:
        test_held("idle")
    if "all" in which or "carry" in which:
        test_carry()
    if "all" in which or "swap" in which:
        test_swap()
    if "all" in which or "keys" in which:
        test_keys()
    if "lastmon" in which:      # needs a 1-Pokemon save (route1-rowlet), not in "all"
        test_lastmon()
    if "all" in which or "menu" in which:
        test_menu()
    if "all" in which or "taps" in which:
        test_taps()
    print(f"\n{checks - len(failures)}/{checks} checks passed in {time.time() - t0:.0f} s")
    for f in failures:
        print("  FAIL", f)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
