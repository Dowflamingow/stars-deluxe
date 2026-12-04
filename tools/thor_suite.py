#!/usr/bin/env python3
"""Regression loop and soak test for Stars Deluxe on the Thor.

  thor_suite.py [--minutes N] [--log FILE]

Each cycle opens every native screen, plays a turn of a wild battle, quick-saves, and
measures frame rate, logging one line per check. Runs until the time is up (default: one
cycle). Start it with the game in the overworld on the current start point (.local/startpoints/current:
the newest save, which since 2026-11-23 holds the user's shinies; a shiny met by chance is caught,
saved and becomes current). A crash of
the app is detected, logged and recovered from by relaunching. Between cycles it rests
while the Thor's battery is below 20% or above 50 C, and goes on at 40% and below 42 C.

Exit code 0 only if every check of every cycle passed.
"""
import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
THOR = str(ROOT / "tools" / "thor.sh")
SERIAL = "af4731df"
PKG = "io.github.starsdeluxe.emu"
ROUTE4_GRASS = (16409.9, 28293.0)   # the route4-grass start point, in the tall grass
ROUTE5_GRASS = (20301.0, 16470.0)   # Route 5 tall grass by the cliff (the Thor playthrough save)


def sh(*args, timeout=60):
    try:
        return subprocess.run(args, capture_output=True, text=True, timeout=timeout).stdout
    except subprocess.TimeoutExpired:
        return ""


def send(*cmds):
    return sh(THOR, "send", *cmds).replace("\r", "")


def first(text, prefix):
    for line in text.splitlines():
        if line.startswith(prefix):
            return line
    return ""


def scene():
    return first(send("scene"), "scene:")[6:].strip()


def press(key, wait=1.0):
    send(f"press {key} 3")
    time.sleep(wait)


def wait_scene(want, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if scene() == want:
            return True
        time.sleep(1.0)
    return False


def frames():
    m = re.search(r"top frames (\d+)", first(send("status"), "panel:"))
    return int(m.group(1)) if m else -1


def alive():
    return bool(sh("adb", "-s", SERIAL, "shell", "pidof", PKG).strip())


class Run:
    def __init__(self, log):
        self.log = open(log, "a", buffering=1)
        self.failed = 0
        self.home = None
        self.passed = 0

    def note(self, text):
        line = time.strftime("%H:%M:%S ") + text
        print(line, flush=True)
        self.log.write(line + "\n")

    def check(self, name, ok, detail=""):
        if ok:
            self.passed += 1
        else:
            self.failed += 1
        self.note(f"{'PASS' if ok else 'FAIL'} {name}{' | ' + detail if detail else ''}")
        return ok

    # --- recovery ---------------------------------------------------------------
    def to_field(self):
        """Back to the overworld with the X menu closed, whatever is up."""
        for _ in range(8):
            s = scene()
            if s == "FieldRo" and "hidden" in first(send("xmenu status"), "xmenu:"):
                return True
            if s == "Battle":
                b = send("battle")
                # Never run from a shiny (an SOS ally can be one while the first foe isn't):
                # stop here and leave the battle as it is.
                if re.search(r"shiny (1|\?)", b):
                    self.note("to_field: a foe is (or may be) shiny: not running; stopping")
                    self.evidence("shiny-in-recovery")
                    sys.exit(2)
                if "menu moves" in b:
                    press("b", 1.5)                  # back to the commands
                    b = send("battle")
                if "menu command" in b:
                    press("down", 0.7)               # Run on the HD diamond (up Fight, right Bag)
                press("a", 2.5)
            else:
                press("b", 3.5)
        return False

    # --- a shiny that turns up by chance is caught, saved and kept ----------------
    def catch_shiny(self):
        """Never fight or flee: throw the first ball of the ball pocket (a Master Ball in the
        test save) until it is caught, then save in the game and copy the save off the Thor.
        If it cannot be caught the soak stops with the battle left as it is."""
        info = send("battle")
        self.note("SHINY wild Pokemon: catching it | " + first(info, "  opponent").strip()[:120])
        # Two foes (an SOS ally): no ball can be thrown and the other foe would have to be
        # knocked out first with a checked target. Not this routine's job (tools/sos_hunt.py).
        live = [m for m in re.findall(r"foe rec \d+ target -?\d+ sp \d+ L\d+ hp (\d+)/", info) if int(m) > 0]
        if len(live) > 1:
            self.note("STOPPING: a shiny with a second foe in battle; leave it for a person")
            self.evidence("shiny-two-foes")
            sys.exit(2)
        caught = False
        for attempt in range(4):
            for _ in range(15):
                if "menu command" in send("battle"):
                    break
                time.sleep(2)
            press("right", 1.0)                  # Bag on the diamond
            press("a", 3.0)
            on_balls = False
            for _ in range(8):
                if re.search(r"\[1 x\d+", send("battle")):   # pocket starting with the Master Ball
                    on_balls = True
                    break
                press("r", 2.5)
            if not on_balls:
                self.note("shiny: could not find the ball pocket")
                press("b", 1.5)
                press("b", 1.5)
                continue
            press("a", 4.0)                      # throw
            if "item page" in send("battle"):
                press("a", 4.0)
            end = time.time() + 90
            while time.time() < end:
                time.sleep(2.5)
                s = scene()
                if s == "FieldRo":
                    caught = True
                    break
                if s == "Battle" and "menu command" in send("battle"):
                    break                        # broke out: throw again
                press("b", 0.3)                  # "nickname?" No; messages on
            if caught:
                break
        if not self.check("shiny caught", caught, f"after {attempt + 1} throw(s)"):
            self.note("STOPPING: a shiny is still in battle; leave it for the user")
            sys.exit(2)
        out = send("save")
        time.sleep(9)
        saved = "save: saved" in sh(THOR, "log", "30")
        self.check("shiny saved in game", saved, first(out, "save:"))
        stamp = time.strftime("%Y%m%d-%H%M")
        remote = ("/sdcard/StarsDeluxe/sdmc/Nintendo 3DS/" + "0" * 32 + "/" + "0" * 32 +
                  "/title/00040000/001b5000/data/00000001/main")
        copies = [ROOT / ".local" / "startpoints" / f"shiny-{stamp}",
                  Path.home() / "Documents" / "StarsDeluxe-saves" / f"shiny-{stamp}"]
        ok = True
        for c in copies:
            d = c / "title" / "data" / "00000001"
            d.mkdir(parents=True, exist_ok=True)
            sh("adb", "-s", SERIAL, "pull", remote, str(d / "main"))
            ok = ok and (d / "main").exists() and (d / "main").stat().st_size > 400000
        # The newest shiny save is the one to use from now on.
        cur = ROOT / ".local" / "startpoints" / "current"
        if cur.is_symlink() or cur.exists():
            cur.unlink()
        cur.symlink_to(f"shiny-{stamp}")
        self.check("shiny save copied", ok, ", ".join(str(c) for c in copies))

    def restore_pp(self):
        """In a battle's command menu: Bag, HP/PP pocket, Max Elixir (41) on the active
        Pokemon. Returns True once the item was used (it takes the turn)."""
        press("right", 0.8)                      # Bag on the diamond
        press("a", 3.0)
        info = ""
        for _ in range(6):
            info = send("battle")
            if re.search(r"pocket 1\b", info):
                break
            press("r", 2.0)
        items = re.findall(r"(\d+) x\d+", (re.search(r"\[([^\]]*)\]", first(info, "battle:")) or [None, ""])[1])
        if "41" not in items:
            self.note("restore PP: no Max Elixir in the HP/PP pocket")
            press("b", 1.5)
            return False
        for _ in range(items.index("41")):
            press("down", 0.4)
        press("a", 3.0)                          # use: the game asks on whom
        for _ in range(6):
            info = first(send("battle"), "battle:")
            if "pick" in info or "pokemon" in info:
                break
            time.sleep(1.0)
        press("a", 3.0)                          # the active Pokemon (first in the list)
        self.note("restore PP: Max Elixir used | " + info[:80])
        return True

    def evidence(self, what):
        """A failure's state before anything is reset: a screenshot, the battle state and
        the plugin's log (a relaunch starts a new log)."""
        stamp = time.strftime("%H%M%S")
        shots = ROOT / ".local" / "shots"
        shots.mkdir(parents=True, exist_ok=True)
        sh(THOR, "shot", f"fail-{what}-{stamp}")
        out = ROOT / ".local" / f"fail-{what}-{stamp}.log"
        out.write_text(send("battle") + "\n----\n" + sh(THOR, "log", "400"))
        self.note(f"evidence: .local/shots/fail-{what}-{stamp}.png, {out.name}")

    def relaunch(self):
        self.note("relaunching the app")
        sh(THOR, "stop")
        sh(THOR, "start", timeout=90)
        for _ in range(15):
            press("a", 2.0)
            if scene() == "FieldRo":
                break
        time.sleep(2)

    # --- checks -----------------------------------------------------------------
    def menu(self, entry, want_scene, wait=6.0):
        press("x", 3.0)
        shown = "shown" in first(send("xmenu status"), "xmenu:")
        send(f"xmenu open {entry}")
        ok = wait_scene(want_scene, 15)
        time.sleep(wait / 2)
        overlay = first(send("overlay"), "overlay:")
        drawn = bool(re.search(r"\[\d+: [^\]]* (\d{3,}) bytes", overlay))
        panel = first(send("status"), "panel:")
        self.check(f"open {entry}", shown and ok and drawn and "mode off" in panel,
                   f"scene {scene()} xmenu {'shown' if shown else 'NOT shown'} "
                   f"{'drawn' if drawn else 'NO display list'}")
        back = self.to_field()
        self.check(f"close {entry}", back, f"scene {scene()}")

    def boxes(self):
        send("pc")
        ok = wait_scene("Box", 15)
        time.sleep(3)
        self.check("open pc boxes", ok, f"scene {scene()}")
        press("b", 6.0)
        self.check("close pc boxes", self.to_field(), f"scene {scene()}")

    def ride_pager(self):
        # Y in the field: the Ride Pager, drawn as a dock on the right while the host draws.
        before = sh(THOR, "log", "400").count("ride-pager: shown")
        press("y", 2.5)
        shown = sh(THOR, "log", "400").count("ride-pager: shown") > before
        slots = first(send("overlay"), "overlay:")
        self.check("open ride pager", shown and scene() == "FieldRo", f"scene {scene()} {slots[:60]}")
        press("b", 2.5)
        self.check("close ride pager", self.to_field(), f"scene {scene()}")

    def position(self):
        m = re.search(r"pos (-?[\d.]+) -?[\d.]+ (-?[\d.]+)", first(send("where"), "where:"))
        return (float(m.group(1)), float(m.group(2))) if m else None

    def go_home(self):
        """Walk back to where the run started (in the tall grass): fleeing from battles
        and the back-and-forth walk slowly drift the player out of it."""
        if self.home is None:
            return
        for axis in (0, 1):
            sign = 1
            for _ in range(10):
                at = self.position()
                if at is None or abs(at[axis] - self.home[axis]) < 45:
                    break
                before = abs(at[axis] - self.home[axis])
                push = 150 * (1 if self.home[axis] > at[axis] else -1) * sign
                frames = int(min(60, max(8, before / 6)))
                send(f"stick {push} 0 {frames}" if axis == 0 else f"stick 0 {push} {frames}")
                time.sleep(2.5)
                if scene() != "FieldRo":
                    return
                now = self.position()
                if now is not None and abs(now[axis] - self.home[axis]) > before + 5:
                    sign = -sign        # the stick runs the other way on this axis

    def battle(self):
        self.go_home()
        s = scene()
        # Encounters are random: 30 back-and-forth walks missed twice in ~250 tries
        # (soaks 32 and 46), so allow 60 before calling it a failure.
        for walk in range(60):
            if s != "FieldRo":
                break
            # The walk drifts (seen 28 Nov: 200 units out of the grass, no encounter in 60
            # walks, twice): back to the start of the run every 15 walks.
            if walk and walk % 15 == 0:
                self.go_home()
            send("stick -150 0 25")
            time.sleep(1.4)
            s = scene()
            if s != "FieldRo":
                break
            send("stick 150 0 25")
            time.sleep(1.4)
            s = scene()
        for _ in range(10):
            if s == "Battle":
                break
            time.sleep(1.5)
            s = scene()
        if not self.check("wild battle starts", s == "Battle", f"scene {s}, at {self.position()} (home {self.home})"):
            return
        ready = False
        for _ in range(20):
            time.sleep(2)
            if "menu command" in send("battle"):
                ready = True
                break
        self.check("battle command menu", ready)
        if ready and re.search(r"foe shiny 1", send("battle")):
            self.catch_shiny()
            return
        if ready:
            overlay = first(send("overlay"), "overlay:")
            self.check("battle HUD drawn in HD", overlay.count("bytes") >= 3, overlay[-150:])
            press("a", 2.5)                      # Fight
            moves = "menu moves" in send("battle")
            self.check("move list", moves)
            # The move with the most PP left (each soak saves, so PP runs down: Leaf Blade ran
            # out after ~50 soaks and the HD menu rightly refused it). The diamond: up, right,
            # down, left = moves 1 to 4. With no PP anywhere, run instead.
            pps = [int(x) for x in re.findall(r"\d+:(\d+)/\d+", first(send("battle"), "  player"))][:4]
            best = max(range(len(pps)), key=lambda i: pps[i]) if pps else 0
            if pps and pps[best] <= 4:
                # Low on PP: this turn restores it with a Max Elixir from the HD Bag (the
                # item takes the turn). If that does not work, run.
                press("b", 1.5)
                used = self.restore_pp()
                self.check("restore PP from the Bag", used)
                if not used:
                    self.to_field()
            else:
                press(["up", "right", "down", "left"][best], 0.8)
                press("a", 2.0)                  # the move
            done = False
            for _ in range(25):
                time.sleep(2)
                s = scene()
                # A level-up can end the battle in an evolution (Tweet, 28 Nov): the turn
                # resolved; A lets it play out (B would cancel it) and the field follows.
                if s in ("FieldRo", "Evolution") or "menu command" in send("battle"):
                    done = True
                    break
                press("a", 0.2)
            for _ in range(20):
                if scene() != "Evolution":
                    break
                press("a", 2.0)
            if not self.check("turn resolves", done, f"scene {s}"):
                self.evidence("turn")
        self.check("back to the field", self.to_field(), f"scene {scene()}")

    def save(self):
        # A "save: saved" after the last "save: saving" in the log, polled for up to 25 s (a
        # fixed 9 s and the last 30 lines missed a slower save on the Mac, 2 Dec 23:50).
        out = send("save")
        saved = False
        for _ in range(13):
            time.sleep(2)
            lines = sh(THOR, "log", "300").splitlines()
            start = max((i for i, l in enumerate(lines) if "save: saving" in l), default=-1)
            if any("save: saved" in l for l in lines[start + 1:]):
                saved = True
                break
        self.check("quick save", saved, first(out, "save:") + ("" if saved else " (no 'save: saved' within 25 s)"))

    def perf(self):
        a, t0 = frames(), time.time()
        time.sleep(15)
        b, t1 = frames(), time.time()
        fps = (b - a) / (t1 - t0) if a >= 0 and b >= 0 else 0.0
        temp = re.search(r"temperature: (\d+)", sh("adb", "-s", SERIAL, "shell", "dumpsys", "battery"))
        level = re.search(r"level: (\d+)", sh("adb", "-s", SERIAL, "shell", "dumpsys", "battery"))
        mem = re.search(r"TOTAL PSS:\s+(\d+)", sh("adb", "-s", SERIAL, "shell", "dumpsys", "meminfo", PKG))
        m = re.search(r"host flags (\d+)", first(send("overlay"), "overlay:"))
        host = bool(m) and (int(m.group(1)) & 1) == 1     # bit 1: the host draws (2, 4: command file)
        # The field runs at 60 fps by default since 27 Nov (fps60 = field); 30 with it off.
        self.check("frame rate", 57.0 <= fps <= 61.0 or 28.5 <= fps <= 31.0,
                   f"{fps:.1f} fps, battery {int(temp.group(1)) / 10 if temp else '?'} C, "
                   f"level {level.group(1) if level else '?'}%, "
                   f"app memory {int(mem.group(1)) // 1024 if mem else '?'} MB, "
                   f"overlay {'on' if host else 'OFF'}")

    def tags(self):
        # The plugin logs a motion tag id used twice in one display list (UI/Record.cpp).
        log = sh(THOR, "log", "4000")
        clashes = sorted({line.split("|")[0].strip() for line in log.splitlines() if "used twice in one list" in line})
        self.check("motion tags unique", not clashes, "; ".join(clashes)[:200] if clashes else "none")

    def cycle(self, n):
        self.note(f"--- cycle {n} ---")
        if not alive():
            self.check("app alive", False, "process gone")
            self.relaunch()
        if not self.to_field():
            self.check("in the field", False, f"scene {scene()}")
            self.relaunch()
        if self.home is None:
            # On Route 4 (zone 80) the home is the tall grass of the original start point:
            # each soak saves where it stops, and taking the start as home drifted the
            # player ~460 units south over ten soaks, out of the grass (encounter timeouts).
            here = self.position()
            zone = re.search(r"zone (\d+)", first(send("where"), "where:"))
            # Route 5 (zone 81) likewise: a run that started on the grass's edge (after a
            # relaunch put the player at the last save) found no encounters twice on 28 Nov.
            homes = {"80": ROUTE4_GRASS, "81": ROUTE5_GRASS}
            self.home = homes.get(zone.group(1) if zone else "", here)
            self.note(f"home position {self.home} (start {here})")
        self.menu("pokemon", "main:00647FCC")
        self.menu("bag", "main:006488C8")
        self.menu("pokedex", "Zukan", wait=9.0)
        self.menu("options", "Config")
        self.menu("trainer_passport", "TrainerPass")
        self.boxes()
        self.ride_pager()
        self.battle()
        self.save()
        self.perf()
        self.tags()


def battery():
    """(level %, temperature C, charging) of the Thor, or None if it cannot be read."""
    out = sh("adb", "-s", SERIAL, "shell", "dumpsys", "battery")
    level = re.search(r"level: (\d+)", out)
    temp = re.search(r"temperature: (\d+)", out)
    if not level or not temp:
        return None
    charging = any(re.search(rf"{k} powered: true", out) for k in ("AC", "USB", "Wireless"))
    return int(level.group(1)), int(temp.group(1)) / 10, charging


# Below this charge or above this temperature a cycle is not started: the Thor rests (the
# game stays open) until it is back above RESUME_LEVEL and below RESUME_TEMP. A soak on
# 2026-11-22 drained it to 1% at 59 C and logged 30 failures that were the battery's.
LOW_LEVEL, HOT_TEMP = 20, 50.0
RESUME_LEVEL, RESUME_TEMP = 40, 42.0


def rest_if_needed(run, end):
    b = battery()
    if b is None or (b[0] >= LOW_LEVEL and b[1] < HOT_TEMP):
        return True
    run.note(f"resting: battery {b[0]}%, {b[1]} C, {'charging' if b[2] else 'NOT charging'}")
    while time.time() < end:
        time.sleep(60)
        b = battery()
        if b is None:
            continue
        if b[0] >= RESUME_LEVEL and b[1] < RESUME_TEMP:
            run.note(f"resuming: battery {b[0]}%, {b[1]} C")
            return True
    run.note("time ran out while resting")
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--minutes", type=float, default=0)
    ap.add_argument("--log", default=str(ROOT / ".local" / "soak.log"))
    args = ap.parse_args()
    run = Run(args.log)
    end = time.time() + args.minutes * 60
    n = 0
    while True:
        if n > 0 and not rest_if_needed(run, end):
            break
        n += 1
        run.cycle(n)
        if time.time() >= end:
            break
    run.note(f"=== {n} cycle(s): {run.passed} passed, {run.failed} failed ===")
    sys.exit(1 if run.failed else 0)


if __name__ == "__main__":
    main()
