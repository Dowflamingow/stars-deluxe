#!/usr/bin/env python3
"""Long, varied play sessions on the Thor, for release checks.

  playtest.py --minutes N [--seed S] [--name NAME]

Unlike thor_suite.py (the same fixed checks in a loop), this plays: it walks about Route 4,
talks to whatever is in front, fights wild battles in different ways (moves, the Bag, a
switch, running), and tours the menus (Party and summaries, Bag pockets, Pokédex entries,
the PC, Ride Pager, Options, Trainer Passport), in a random order. After each step it saves
a small screenshot to .local/playtest/NAME/ for review, and logs what it did, the frame
rate, app memory and anything odd in the plugin's log (failed actions, motion tag clashes).
A shiny met by chance is caught and saved (thor_suite.Run.catch_shiny). Nothing is
released, used up or thrown away; the game is saved now and then (soaks do that too).
"""
import argparse
import random
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import thor_suite as t  # noqa: E402

ROOT = t.ROOT


class Play:
    def __init__(self, name, seed):
        self.dir = ROOT / ".local" / "playtest" / name
        self.dir.mkdir(parents=True, exist_ok=True)
        self.log = open(self.dir / "log.txt", "a", buffering=1)
        self.run = t.Run(str(self.dir / "suite.txt"))
        self.rng = random.Random(seed)
        self.shots = 0
        self.steps = 0
        self.issues = []
        self.seen_log = 0

    def note(self, text):
        line = time.strftime("%H:%M:%S ") + text
        print(line, flush=True)
        self.log.write(line + "\n")

    def shot(self, label):
        """A 640-wide screenshot, numbered in order."""
        self.shots += 1
        name = f"{self.shots:04d}-{label}"
        raw = self.dir / f"{name}-raw.png"
        with open(raw, "wb") as f:
            subprocess.run(["adb", "-s", t.SERIAL, "exec-out", "screencap", "-p"], stdout=f, timeout=20)
        subprocess.run(["sips", "-Z", "640", str(raw), "--out", str(self.dir / f"{name}.png")],
                       capture_output=True, timeout=20)
        raw.unlink(missing_ok=True)

    def check_log(self):
        """New warnings in the plugin's log since the last look."""
        text = t.sh(t.THOR, "log", "300")
        for line in text.splitlines():
            if re.search(r"FAILED|used twice|didn't answer|refused|not loaded|error", line):
                key = re.sub(r"\d+", "#", line)[:120]
                if key not in self.issues:
                    self.issues.append(key)
                    self.note("ISSUE " + line[:160])

    def health(self):
        if not t.alive():
            self.note("ISSUE app gone: relaunching")
            self.issues.append("app gone")
            self.run.relaunch()
        # Not across a battle's loading transition (two 28 fps readings in the 30-minute
        # session were taken as an encounter began): only in the field or a menu.
        for _ in range(10):
            if t.scene() != "Battle" or "menu command" in t.send("battle"):
                break
            time.sleep(1.5)
        a, t0 = t.frames(), time.time()
        time.sleep(4)
        b, t1 = t.frames(), time.time()
        fps = (b - a) / (t1 - t0) if a >= 0 and b >= 0 else 0.0
        mem = re.search(r"TOTAL PSS:\s+(\d+)|TOTAL:\s+(\d+)",
                        t.sh("adb", "-s", t.SERIAL, "shell", "dumpsys", "meminfo", t.PKG))
        mb = int(next(g for g in mem.groups() if g)) // 1024 if mem else -1
        temp = re.search(r"temperature: (\d+)", t.sh("adb", "-s", t.SERIAL, "shell", "dumpsys", "battery"))
        self.note(f"health: {fps:.1f} fps, app {mb} MB, battery {int(temp.group(1)) / 10 if temp else '?'} C")
        if 0 < fps < 28:
            self.issues.append(f"low fps {fps:.1f}")
            self.note(f"ISSUE frame rate {fps:.1f}")

    def field(self):
        ok = self.run.to_field()
        if not ok:
            self.note("ISSUE could not get back to the field")
            self.issues.append("stuck outside the field")
            self.shot("stuck")
            self.run.relaunch()

    # --- steps ------------------------------------------------------------------------
    def explore(self):
        self.run.go_home()
        for _ in range(self.rng.randint(2, 4)):
            x, y = self.rng.choice([(150, 0), (-150, 0), (0, 150), (0, -150), (110, 110), (-110, -110)])
            t.send(f"stick {x} {y} {self.rng.randint(15, 45)}")
            time.sleep(1.8)
            if t.scene() == "Battle":
                return self.battle(started=True)
        self.shot("explore")

    def interact(self):
        t.press("a", 1.5)
        self.shot("interact")
        for _ in range(5):
            if t.scene() != "FieldRo":
                break
            t.press("b", 1.0)
        if t.scene() == "Battle":
            return self.battle(started=True)
        self.field()

    def battle(self, started=False):
        if not started:
            self.run.go_home()
            s = t.scene()
            for _ in range(40):
                if s != "FieldRo":
                    break
                t.send("stick -150 0 25"); time.sleep(1.4); s = t.scene()
                if s != "FieldRo":
                    break
                t.send("stick 150 0 25"); time.sleep(1.4); s = t.scene()
            if s != "Battle":
                # An encounter can still be starting (the grass camera, then the scene change):
                # look again before the next step presses anything.
                time.sleep(3)
                if t.scene() == "Battle":
                    return self.battle(started=True)
                self.note("no encounter")
                return
        ready = False
        for _ in range(20):
            time.sleep(1.5)
            if "menu command" in t.send("battle"):
                ready = True
                break
        if not ready:
            self.note("ISSUE battle: no command menu")
            self.issues.append("battle without a command menu")
            self.shot("battle-stuck")
            self.field()
            return
        if re.search(r"foe shiny 1", t.send("battle")):
            self.shot("SHINY")
            self.run.catch_shiny()
            return
        self.shot("battle-start")
        style = self.rng.choice(["fight", "fight", "bag", "switch", "run", "info"])
        self.note(f"battle: {style}")
        if style == "run":
            t.press("down", 0.8)
            t.press("a", 4.0)
        elif style == "bag":
            t.press("right", 0.8); t.press("a", 3.0)
            for _ in range(self.rng.randint(1, 4)):
                t.press("r", 1.5)
            t.press("down", 0.6)
            self.shot("battle-bag")
            t.press("b", 2.0)
        elif style == "switch":
            t.press("left", 0.8); t.press("a", 3.0)
            self.shot("battle-party")
            t.press("down", 0.8); t.press("a", 1.5)      # the next one, then Switch
            self.shot("battle-switch")
            t.press("a", 5.0)
        elif style == "info":
            t.press("a", 2.5)                            # Fight
            t.press("l", 1.5)                            # move info
            self.shot("battle-info")
            t.press("b", 1.0)
            t.press("r", 1.5)                            # power chip
            self.shot("battle-power")
            t.press("r", 1.0)
            t.press("b", 1.5)
        # Fight on until the battle is over (best PP move each turn; Max Elixir when low).
        for turn in range(12):
            if t.scene() == "FieldRo":
                break
            b = t.send("battle")
            if "menu command" not in b and "menu moves" not in b:
                t.press("a", 1.5)
                continue
            if "menu command" in b:
                t.press("a", 2.5)
            pps = [int(x) for x in re.findall(r"\d+:(\d+)/\d+", t.first(t.send("battle"), "  player"))][:4]
            best = max(range(len(pps)), key=lambda i: pps[i]) if pps else 0
            if pps and pps[best] <= 4:
                t.press("b", 1.5)
                self.run.restore_pp()
                continue
            t.press(["up", "right", "down", "left"][best], 0.8)
            if turn == 0:
                self.shot("battle-moves")
            t.press("a", 3.0)
            for _ in range(15):
                time.sleep(1.5)
                if t.scene() == "FieldRo" or re.search(r"menu (command|moves)", t.send("battle")):
                    break
                t.press("b", 0.2)
        self.shot("battle-end")
        self.field()

    def xmenu(self, entry, scene, wait=6.0):
        t.press("x", 3.0)
        self.shot("xmenu")
        t.send(f"xmenu open {entry}")
        if not t.wait_scene(scene, 15):
            self.note(f"ISSUE {entry} did not open (scene {t.scene()})")
            self.issues.append(f"{entry} did not open")
            self.shot(f"{entry}-missing")
            self.field()
            return False
        time.sleep(wait / 2)
        return True

    def party(self):
        if not self.xmenu("pokemon", "main:00647FCC"):
            return
        for _ in range(self.rng.randint(0, 4)):
            t.press("down", 0.7)
        self.shot("party")
        t.press("a", 1.5)                                # the Pokémon's menu
        self.shot("party-menu")
        t.press("a", 3.0)                                # Summary
        for page in range(self.rng.randint(1, 3)):
            self.shot(f"summary-{page}")
            t.press("r", 1.5)
        t.press("down", 1.2)                             # the next Pokémon's summary
        self.shot("summary-next")
        self.field()

    def bag(self):
        if not self.xmenu("bag", "main:006488C8"):
            return
        for _ in range(self.rng.randint(1, 7)):
            t.press("r", 1.5)
        for _ in range(self.rng.randint(0, 8)):
            t.press("down", 0.5)
        self.shot("bag")
        self.field()

    def dex(self):
        if not self.xmenu("pokedex", "Zukan", wait=9.0):
            return
        t.press("a", 5.0)
        for _ in range(self.rng.randint(0, 25)):
            t.press(self.rng.choice(["down", "right"]), 0.3)
        self.shot("dex-list")
        t.press("a", 3.0)
        self.shot("dex-entry")
        if self.rng.random() < 0.5:
            t.press("a", 3.0)
            self.shot("dex-habitat")
        self.field()

    def pc(self):
        t.send("pc")
        if not t.wait_scene("Box", 12):
            self.note("ISSUE pc did not open")
            self.issues.append("pc did not open")
            self.field()
            return
        time.sleep(2)
        for _ in range(self.rng.randint(0, 5)):
            t.press(self.rng.choice(["l", "r"]), 1.2)
        for _ in range(self.rng.randint(0, 10)):
            t.press(self.rng.choice(["down", "right", "left", "up"]), 0.4)
        self.shot("pc")
        t.press("y", 2.5)
        self.shot("pc-details")
        t.press("y", 1.5)
        self.field()

    def pager(self):
        t.press("y", 2.5)
        self.shot("ride-pager")
        t.press("b", 2.5)
        self.field()

    def options(self):
        if self.xmenu("options", "Config"):
            t.press("down", 0.6)
            self.shot("options")
        self.field()

    def passport(self):
        if self.xmenu("trainer_passport", "TrainerPass"):
            self.shot("passport")
        self.field()

    def save(self):
        t.send("save")
        time.sleep(9)
        self.shot("saved")

    def go(self, minutes):
        steps = [(self.explore, 4), (self.interact, 2), (self.battle, 5), (self.party, 2), (self.bag, 2),
                 (self.dex, 1), (self.pc, 1), (self.pager, 1), (self.options, 1), (self.passport, 1),
                 (self.save, 1)]
        funcs = [f for f, w in steps for _ in range(w)]
        end = time.time() + minutes * 60
        self.field()
        self.run.home = t.ROUTE4_GRASS
        self.note(f"play session: {minutes} min")
        last_health = 0
        while time.time() < end:
            f = self.rng.choice(funcs)
            if t.scene() == "Battle":          # an encounter that began as a step ended
                f = lambda: self.battle(started=True)
                f.__name__ = "battle (already on)"
            self.steps += 1
            self.note(f"step {self.steps}: {f.__name__}")
            try:
                f()
            except Exception as e:     # a step that broke must not end the session
                self.note(f"ISSUE step {f.__name__} raised {e!r}")
                self.issues.append(f"{f.__name__} raised")
                self.field()
            self.check_log()
            if time.time() - last_health > 180:
                self.health()
                last_health = time.time()
        self.health()
        self.note(f"done: {self.steps} steps, {self.shots} screenshots, {len(self.issues)} issue(s)")
        for i in self.issues:
            self.note("  - " + i)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--minutes", type=float, default=15)
    ap.add_argument("--seed", type=int, default=int(time.time()))
    ap.add_argument("--name", default=time.strftime("play-%Y%m%d-%H%M"))
    a = ap.parse_args()
    Play(a.name, a.seed).go(a.minutes)


if __name__ == "__main__":
    main()
