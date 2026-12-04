#!/usr/bin/env python3
"""ctl.py: persistent gameplay controller for the Mac instance (scripted playthroughs).

Talks to the plugin's controller (plugin/Sources/Controller.cpp, "ctl ..." commands) through
the SD-card command file like tools/psd.py, but in one process, batching commands and waiting
for the plugin's own reply lines instead of fixed sleeps. On top of that:

- go(x, z): the plugin walks there by itself (it steers every frame, learns the camera from the
  player's motion, slides around obstacles). Events end the walk; the controller handles them
  (battle: fight / flee / catch through .local/story.py's battle logic; dialogue: advance;
  choices: a policy) and resumes.
- A learned walkability map per zone (cells the player has stood in, edges that blocked), cached
  in .local/navmaps/, and A* over it for routes; stuck spots are marked and the route replanned.
- Named places per zone (doors, Pokemon Centers, NPCs) in the same cache.

Plays through the game's own mechanics only: stick and buttons, no teleports, no flag edits.

  python3 tools/ctl.py state
  python3 tools/ctl.py go X Z            walk (pathfinding + events), then print the state
  python3 tools/ctl.py place NAME        remember the player's position as NAME in this zone
  python3 tools/ctl.py goplace NAME
  python3 tools/ctl.py bench X Z         time a walk
"""
import heapq
import json
import math
import os
import re
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDMC = Path(os.environ["PSD_SDMC"]) if os.environ.get("PSD_SDMC") else ROOT / ".local" / "desktop" / "data" / "azahar-emu" / "sdmc"
NAV = ROOT / ".local" / "navmaps"
CELL = 40.0


class ThorLink:
    """The same link to the AYN Thor over adb (CTL_THOR=1): the command file is pushed, the
    plugin's log is read from where we last were. The Thor plays at normal speed."""
    SERIAL = os.environ.get("THOR_SERIAL", "af4731df")
    SD = "/sdcard/StarsDeluxe/sdmc"

    def __init__(self):
        import subprocess
        self.sp = subprocess
        self.cmd = f"{self.SD}/usum-cmd.txt"
        self.log = f"{self.SD}/usum-onescreen.log"
        self.pos = self._size()
        self.tmp = Path(os.environ.get("TMPDIR", "/tmp")) / f"ctl-thor-{os.getpid()}.txt"

    def _sh(self, cmd, data=False):
        r = self.sp.run(["adb", "-s", self.SERIAL, "shell", cmd], capture_output=True, timeout=20)
        return r.stdout if data else r.stdout.decode("utf-8", "replace")

    def _size(self):
        out = self._sh(f"stat -c %s {self.log} 2>/dev/null").strip()
        return int(out) if out.isdigit() else 0

    def _new_lines(self):
        data = self._sh(f"tail -c +{self.pos + 1} {self.log} 2>/dev/null", data=True)
        if not data and self._size() < self.pos:       # the log was truncated (app restart)
            self.pos = 0
            return []
        cut = data.rfind(b"\n") + 1
        self.pos += cut
        return data[:cut].decode("utf-8", "replace").splitlines()

    def send(self, *commands, timeout=10.0):
        self._new_lines()
        for _ in range(100):
            if self._sh(f"[ -e {self.cmd} ] && echo busy").strip() != "busy":
                break
            time.sleep(0.05)
        self.tmp.write_text("\n".join(commands) + "\n")
        self.sp.run(["adb", "-s", self.SERIAL, "push", str(self.tmp), self.cmd], capture_output=True, timeout=20)
        end = time.time() + timeout
        lines = []
        want = "cmd: " + commands[-1]
        grace = time.time() + timeout + 90     # a busy game (map load, long text) can stall the
        while time.time() < end or time.time() < grace:   # plugin for a while: wait while unread
            lines += self._new_lines()
            if any(l.startswith(want) or l.startswith("cmd: unknown") for l in lines):
                return lines
            if time.time() >= end and self._sh(f"[ -e {self.cmd} ] && echo busy").strip() != "busy":
                time.sleep(2)                  # read but unanswered: give it one last look
                lines += self._new_lines()
                if any(l.startswith(want) or l.startswith("cmd: unknown") for l in lines):
                    return lines
                break
            time.sleep(0.05 if time.time() < end else 1.0)
        raise TimeoutError(f"no reply to {commands[-1]!r} in {timeout:g} s (Thor plugin hung?)")

    first = None   # set below (shared with Link)
    wait_line = None


class Link:
    """The command file and the plugin's log, from one process."""

    def __init__(self, sdmc=SDMC):
        self.cmd = sdmc / "usum-cmd.txt"
        self.log = sdmc / "usum-onescreen.log"
        self.pos = self.log.stat().st_size if self.log.exists() else 0

    def _new_lines(self):
        if not self.log.exists():
            return []
        size = self.log.stat().st_size
        if size < self.pos:          # the log was truncated (plugin restart)
            self.pos = 0
        with open(self.log, "rb") as f:
            f.seek(self.pos)
            data = f.read()
        # Keep a partial last line for next time.
        cut = data.rfind(b"\n") + 1
        self.pos += cut
        return data[:cut].decode("utf-8", "replace").splitlines()

    def send(self, *commands, timeout=10.0):
        """Send commands in one file; return the log lines up to the reply to the last one."""
        self._new_lines()                       # drop older output
        while self.cmd.exists():                # a previous batch still unread
            time.sleep(0.01)
        self.cmd.write_text("\n".join(commands) + "\n")
        end = time.time() + timeout
        lines = []
        want = "cmd: " + commands[-1]
        while time.time() < end:
            lines += self._new_lines()
            if any(l.startswith(want) or l.startswith("cmd: unknown") for l in lines):
                return lines
            time.sleep(0.015)
        raise TimeoutError(f"no reply to {commands[-1]!r} in {timeout:g} s (plugin hung?)")

    def first(self, lines, prefix):
        for l in lines:
            if l.startswith(prefix):
                return l
        return ""

    def wait_line(self, prefix, timeout):
        """Wait for a log line starting with prefix (an event the plugin reports by itself)."""
        end = time.time() + timeout
        while time.time() < end:
            for l in self._new_lines():
                if l.startswith(prefix):
                    return l
            time.sleep(0.02)
        return ""


def parse_state(line):
    s = {"raw": line}
    m = re.search(r"scene (\S+)", line); s["scene"] = m.group(1) if m else ""
    m = re.search(r"zone (\d+)", line); s["zone"] = int(m.group(1)) if m else -1
    m = re.search(r"pos (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)", line)
    s["x"], s["y"], s["z"] = (float(m.group(1)), float(m.group(2)), float(m.group(3))) if m else (0.0, 0.0, 0.0)
    m = re.search(r'\| text "([^"]*)" "([^"]*)" "([^"]*)"', line)
    s["text"] = (m.group(1) + " " + m.group(2)).strip() if m else None
    s["speaker"] = m.group(3) if m else ""
    m = re.search(r"\| choice (-?\d+)((?: \[[^\]]*\])+)", line)
    s["choice"] = (int(m.group(1)), re.findall(r"\[([^\]]*)\]", m.group(2))) if m else None
    m = re.search(r"walk ([^|]+)", line); s["walk"] = m.group(1).strip() if m else ""
    return s


ThorLink.first = Link.first
ThorLink.wait_line = Link.wait_line
THOR = os.environ.get("CTL_THOR") == "1"
if THOR:                                   # learned maps are per device (same game, but keep apart)
    NAV = ROOT / ".local" / "navmaps"      # same coordinates: the maps are shared on purpose


class NavMap:
    """Learned walkability for one zone: cells stood in, blocked cells, named places."""

    def __init__(self, zone):
        self.zone = zone
        self.path = NAV / f"zone_{zone}.json"
        self.walk, self.blocked, self.places = set(), set(), {}
        if self.path.exists():
            d = json.loads(self.path.read_text())
            self.walk = {tuple(c) for c in d.get("walk", [])}
            self.blocked = {tuple(c) for c in d.get("blocked", [])}
            self.places = d.get("places", {})

    @staticmethod
    def cell(x, z):
        return (int(math.floor(x / CELL)), int(math.floor(z / CELL)))

    def saw(self, x, z):
        c = self.cell(x, z)
        self.walk.add(c)
        self.blocked.discard(c)

    def block_ahead(self, x, z, tx, tz):
        """Stuck at (x, z) heading for (tx, tz): the next cell that way is blocked."""
        # The plugin already tried sliding up to +-130 degrees: the obstacle is wide. Block a
        # short cone ahead (cells the player has never stood in).
        a = math.atan2(tx - x, tz - z)
        for da in (0.0, 0.5, -0.5, 0.9, -0.9):
            for r in (1.0, 1.8):
                c = self.cell(x + math.sin(a + da) * CELL * r, z + math.cos(a + da) * CELL * r)
                if c not in self.walk and c != self.cell(x, z):
                    self.blocked.add(c)

    def save(self):
        NAV.mkdir(parents=True, exist_ok=True)
        self.path.write_text(json.dumps({"walk": sorted(self.walk), "blocked": sorted(self.blocked),
                                         "places": self.places}))

    def route(self, x, z, tx, tz, limit=40000):
        """A* from (x, z) to (tx, tz) on the cell grid: known-walkable cells cost 1, unknown 2.5,
        blocked never. Returns world waypoints (cell centres at turns) or None."""
        s, g = self.cell(x, z), self.cell(tx, tz)
        if s == g:
            return [(tx, tz)]
        def h(c):
            return math.hypot(c[0] - g[0], c[1] - g[1])
        openq = [(h(s), 0.0, s, None)]
        came, cost = {}, {s: 0.0}
        n = 0
        while openq and n < limit:
            _, gc, c, parent = heapq.heappop(openq)
            if c in came:
                continue
            came[c] = parent
            if c == g:
                break
            n += 1
            for dx in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    if dx == 0 and dz == 0:
                        continue
                    nc = (c[0] + dx, c[1] + dz)
                    if nc in self.blocked:
                        continue
                    if dx and dz and ((c[0] + dx, c[1]) in self.blocked or (c[0], c[1] + dz) in self.blocked):
                        continue
                    # Unknown ground costs a little more than walked ground (prefer known routes
                    # when they're about as short) but not so much that the planner drags the
                    # player back to known cells in a new area.
                    step = (1.4142 if dx and dz else 1.0) * (1.0 if nc in self.walk else 1.7)
                    ng = gc + step
                    if ng < cost.get(nc, 1e18):
                        cost[nc] = ng
                        heapq.heappush(openq, (ng + h(nc), ng, nc, c))
        if g not in came:
            return None
        cells = []
        c = g
        while c is not None:
            cells.append(c)
            c = came[c]
        cells.reverse()
        # String-pull: from each kept point, jump to the farthest cell still in clear sight
        # (no blocked cell on the straight line). Fewer, longer legs suit the plugin's walker.
        centre = [((c[0] + 0.5) * CELL, (c[1] + 0.5) * CELL) for c in cells]
        centre[0], centre[-1] = (x, z), (tx, tz)
        pts, i = [], 0
        while i < len(centre) - 1:
            j = len(centre) - 1
            while j > i + 1 and not self.clear(*centre[i], *centre[j]):
                j -= 1
            pts.append(centre[j])
            i = j
        return pts

    def clear(self, x, z, tx, tz):
        """No blocked cell on the straight line (x, z) -> (tx, tz)."""
        d = math.hypot(tx - x, tz - z)
        n = max(1, int(d / (CELL * 0.5)))
        for k in range(1, n + 1):
            c = self.cell(x + (tx - x) * k / n, z + (tz - z) * k / n)
            if c in self.blocked:
                return False
        return True


class Game:
    def __init__(self, battle="fight", catch=(), nicknames=None, choose=None, verbose=True):
        self.link = ThorLink() if THOR else Link()
        self.battle_policy = battle        # "fight" or "flee" for wild battles
        self.catch = set(catch)            # species ids to catch
        self.nicknames = nicknames or {}
        self.choose = choose               # function(state) -> choice index, or None for 0
        self.verbose = verbose
        self.events = []
        self.maps = {}
        self.indoor = {}
        self.events_moved = False
        self.last_walk_start = None

    def say(self, *a):
        if self.verbose:
            print(time.strftime("%H:%M:%S"), *a, flush=True)

    def state(self):
        return parse_state(self.link.first(self.link.send("ctl state"), "ctl-state:"))

    def nav(self, zone, y=None):
        """The learned map for a zone; indoor zones are split by floor (same x/z, other height)."""
        if y is None:
            y = self.state()["y"]
        if zone not in self.indoor:
            self.indoor[zone] = "indoor" in self.link.first(self.link.send("where"), "where:")
        # Outdoor zones share the island's world coordinates: one map for all of them.
        key = "outdoor" if not self.indoor[zone] else (f"{zone}_f{int(round(y / 120.0))}" if round(y / 120.0) else zone)
        if key not in self.maps:
            self.maps[key] = NavMap(key)
        return self.maps[key]

    # --- events --------------------------------------------------------------------------
    def handle_battle(self):
        sys.path.insert(0, str(ROOT / ".local"))
        if THOR:                                        # the Thor plays at normal speed
            os.environ.pop("STORY_MAC", None)
            os.environ["STORY_SPEED"] = "1"
        else:
            os.environ["STORY_MAC"] = "1"
            os.environ.setdefault("STORY_SPEED", "3")
        import story                                    # noqa: E402  (battle logic, reused)
        story.t.send = lambda *c: "\n".join(self.link.send(*c, timeout=20)) + "\n"
        os.environ["WILD"] = "fight" if self.battle_policy == "fight" else ""
        if self.catch:
            os.environ["CATCH"] = ",".join(str(s) for s in self.catch)
        for sp, name in self.nicknames.items():
            os.environ[f"NICK_{sp}"] = name
        b = "\n".join(self.link.send("battle"))
        foe = re.search(r"foe rec 0 .*?sp (\d+) L(\d+).*?shiny (\S)", b)
        r = story.fight()
        self.events.append(("battle", foe.groups() if foe else None, r))
        self.say("battle", foe.groups() if foe else "?", "->", {0: "over", 9: "SHINY: stopped", 3: "stuck"}.get(r, r))
        if r == 9:
            raise SystemExit("shiny in battle: stopped for a person")
        return r

    def handle_text(self, max_lines=200):
        """Advance dialogue; answer choices with the policy (default: first option)."""
        last = None
        st = self.state()
        x0, z0, zone0 = st["x"], st["z"], st["zone"]
        for _ in range(max_lines):
            s = self.state()
            if s["scene"] == "Battle":
                return self.handle_battle()
            if s["choice"]:
                idx = self.choose(s) if self.choose else 0
                self.say("choice", s["choice"][1], "->", s["choice"][1][idx] if idx < len(s["choice"][1]) else idx)
                cur = s["choice"][0]
                key = "down" if idx > cur else "up"
                for _ in range(abs(idx - cur)):
                    self.link.send(f"press {key} 3")
                    time.sleep(0.15)
                self.link.send("press a 3")
                time.sleep(0.4)
                continue
            if s["text"] is None:
                time.sleep(0.3)
                if self.state()["text"] is None:
                    time.sleep(0.3)
                    e = self.state()
                    if e["text"] is None:
                        # Positions read outside the field (battle, fades) are 0,0: no evidence.
                        known = (x0 or z0) and (e["x"] or e["z"]) and e["zone"] == zone0
                        self.events_moved = bool(known) and math.hypot(e["x"] - x0, e["z"] - z0) > 300
                        return 0
                continue
            if s["text"] != last:
                self.say("text", (s["speaker"] + ": " if s["speaker"] else "") + s["text"])
                last = s["text"]
            self.link.send("press a 3")
            time.sleep(0.25)
        return 0

    def settle(self):
        """Handle whatever is going on until the player is free in the field."""
        for _ in range(30):
            s = self.state()
            if s["scene"] == "Battle":
                self.handle_battle()
            elif s["text"] is not None or s["choice"]:
                self.handle_text()
            elif s["scene"].startswith("FieldRo"):
                return s
            else:
                time.sleep(0.5)
        return self.state()

    # --- walking ---------------------------------------------------------------------------
    def walk(self, pts, tol=40, frames=2400, anyzone=False):
        """One plugin walk along pts; samples positions into the nav map. Returns (result, state)."""
        s0 = self.state()
        self.last_walk_start = (s0["x"], s0["z"])
        zone = s0["zone"]
        nav = self.nav(zone, s0["y"])
        nav.saw(s0["x"], s0["z"])
        args = " ".join(f"{x:.0f} {z:.0f}" for x, z in pts)
        # Always walk across zone lines: some areas are split into zones that share coordinates
        # (Paniola Ranch 150/151), and a door still ends the walk through its fade ("scene").
        anyzone = True
        self.link.send(f"ctl path {args} tol {tol} frames {frames}" + (" any" if anyzone else ""))
        result = ""
        last = (s0["x"], s0["z"])
        prev = last
        while True:
            line = self.link.wait_line("ctl: goto ", 0.25)
            s = self.state()
            if ((s["zone"] == zone or not self.indoor.get(s["zone"], True)) and s["scene"].startswith("FieldRo")
                    and math.hypot(s["x"] - last[0], s["z"] - last[1]) < 400):   # not a mid-fade sample
                nav.saw(s["x"], s["z"])
                if math.hypot(s["x"] - last[0], s["z"] - last[1]) > 15:
                    prev = last
                last = (s["x"], s["z"])
            if line:
                result = line.split()[2]
                m = re.search(r"(\d+) waypoints left", line)
                self.left = int(m.group(1)) if m else len(pts)
                m = re.search(r"bumped at (-?\d+) (-?\d+) toward (-?\d+) (-?\d+)", line)
                self.bump = tuple(float(v) for v in m.groups()) if m else None
                break
            if "walking" not in s["walk"]:
                result = s["walk"].split()[0] if s["walk"] else "?"
                break
        nav.save()
        s = self.state()
        if result.startswith("scene"):                 # a door's fade: wait for the new map
            for _ in range(40):
                s = self.state()
                if s["scene"].startswith("FieldRo") and s["zone"] >= 0 and (s["x"] or s["z"]):
                    time.sleep(0.4)                     # the zone number settles after the position
                    s2 = self.state()
                    if s2["zone"] == s["zone"] and s2["scene"].startswith("FieldRo"):
                        break
                    s = s2
                time.sleep(0.25)
        if s["scene"].startswith("FieldRo") and s["zone"] not in (zone, -1) and not (s["zone"] == 0 and not (s["x"] or s["z"])):
            self.nav(s["zone"], s["y"])        # learns whether the new zone is indoors
        # Outdoor zones share coordinates: crossing between them is no door (a big jump there
        # is only sparse sampling).
        # A fade between two outdoor zones (a beach path, a cave mouth) is a real warp though.
        both_outdoor_raw = not self.indoor.get(zone, True) and not self.indoor.get(s["zone"], True)
        both_outdoor = both_outdoor_raw and not result.startswith("scene")
        if (s["zone"] not in (zone, -1) and s["scene"].startswith("FieldRo") and not both_outdoor
                and math.hypot(s["x"] - last[0], s["z"] - last[1]) > (1500 if both_outdoor_raw else 400)):
            ddx, ddz = last[0] - prev[0], last[1] - prev[1]
            n = math.hypot(ddx, ddz)
            self.record_link(zone, last, s["zone"], (s["x"], s["z"]), (ddx / n, ddz / n) if n > 1 else None)
            result = "zone"
        return result, s

    def record_link(self, za, pa, zb, pb, d=None):
        """A doorway / zone edge: from zone za at pa you come out in zb at pb."""
        a, b = self.nav(za), self.nav(zb)
        links_a = a.places.setdefault("_links", [])
        for l in links_a:          # a crossing seen again: keep the latest place and direction
            if l["to"] == zb and math.hypot(l["at"][0] - pa[0], l["at"][1] - pa[1]) < 120:
                l["at"] = [round(pa[0]), round(pa[1])]
                if d:
                    l["dir"] = [round(d[0], 2), round(d[1], 2)]
        if not any(l["to"] == zb and math.hypot(l["at"][0] - pa[0], l["at"][1] - pa[1]) < 120 for l in links_a):
            links_a.append({"to": zb, "at": [round(pa[0]), round(pa[1])], "arrive": [round(pb[0]), round(pb[1])],
                            "dir": [round(d[0], 2), round(d[1], 2)] if d else None})
        links_b = b.places.setdefault("_links", [])
        if not any(l["to"] == za and math.hypot(l["at"][0] - pb[0], l["at"][1] - pb[1]) < 120 for l in links_b):
            links_b.append({"to": za, "at": [round(pb[0]), round(pb[1])], "arrive": [round(pa[0]), round(pa[1])],
                            "dir": [round(-d[0], 2), round(-d[1], 2)] if d else None})
        a.save(); b.save()
        self.say(f"link: zone {za} ({pa[0]:.0f},{pa[1]:.0f}) -> zone {zb} ({pb[0]:.0f},{pb[1]:.0f})")

    def cam(self):
        m = re.search(r"cam (-?[\d.]+)", self.state()["raw"])
        return float(m.group(1)) if m else 0.0

    def push(self, dx, dz, frames=30):
        """Hold the stick toward the world direction (dx, dz) for some frames, like a player
        walking into a door. Returns the state after (zone changes are recorded as links)."""
        s0 = self.state()
        ang = math.atan2(dx, -dz) - self.cam()
        self.link.send(f"stick {round(150 * math.sin(ang))} {round(150 * math.cos(ang))} {frames}")
        time.sleep(frames / 60 + 0.3)
        s = self.state()
        for _ in range(30):
            if s["scene"].startswith("FieldRo") and (s["x"] or s["z"]):
                break
            time.sleep(0.25)
            s = self.state()
        if s["zone"] == s0["zone"]:
            # Still outside: a door that opens with A (the game shows an A prompt while the
            # player faces it squarely; Pokemon Center doors). Face it again, then press A.
            # The plugin's walker knows the camera it learned: a short walk at a point past the
            # door turns the player squarely toward it.
            s1 = self.state()
            self.link.send(f"ctl goto {s1['x'] + dx * 300:.0f} {s1['z'] + dz * 300:.0f} 10 12")
            time.sleep(0.4)
            self.link.send("press a 3")
            time.sleep(1.5)
            s = self.state()
            for _ in range(30):
                if s["scene"].startswith("FieldRo") and (s["x"] or s["z"]):
                    break
                time.sleep(0.25)
                s = self.state()
            if s["text"] is not None:
                self.handle_text()
                s = self.state()
        if s["zone"] != s0["zone"] and s["scene"].startswith("FieldRo"):
            n = math.hypot(dx, dz) or 1
            self.record_link(s0["zone"], (s0["x"], s0["z"]), s["zone"], (s["x"], s["z"]), (dx / n, dz / n))
        return s

    def enter(self, x, z, dx, dz, frames=40):
        """Go to (x, z) in front of a door, then push in the direction (dx, dz) through it."""
        self.go(x, z, tol=30)
        return self.push(dx, dz, frames)

    def head(self, dx, dz, dist=1500, tol=60):
        """Head a distance in a world direction (dx, dz), handling events on the way."""
        s = self.state()
        n = math.hypot(dx, dz) or 1
        return self.go(s["x"] + dx / n * dist, s["z"] + dz / n * dist, tol=tol)

    def links(self, zone):
        return self.nav(zone).places.get("_links", [])

    def goto_zone(self, target, max_hops=6):
        """Walk to another zone through known door links (breadth-first over zones)."""
        for _ in range(max_hops):
            s = self.settle()
            if s["zone"] == target:
                return s
            # BFS over the link graph for the next hop.
            prev, queue = {s["zone"]: None}, [s["zone"]]
            while queue:
                z = queue.pop(0)
                for l in self.links(z):
                    if l["to"] not in prev:
                        prev[l["to"]] = (z, l)
                        queue.append(l["to"])
            if target not in prev:
                self.say(f"no known way from zone {s['zone']} to zone {target}")
                return s
            hop = target
            while prev[hop][0] != s["zone"]:
                hop = prev[hop][0]
            link = prev[hop][1]
            ax, az = link["at"]
            # Stand a little inside the door, then push through it the way it was crossed.
            self.go(ax, az, tol=30)
            ex, ez = link["arrive"]
            # Direction: away from the room's middle (the door is at the edge we came in by).
            if link.get("dir"):
                dx, dz = link["dir"]
            else:
                mx, mz = self.room_centre(s["zone"])
                dx, dz = ax - mx, az - mz
            n = math.hypot(dx, dz) or 1
            s2 = self.push(dx / n, dz / n, 40)
            if s2["zone"] == s["zone"]:
                self.say(f"door at {ax},{az} did not open")
                return s2
        return self.state()

    def room_centre(self, zone):
        w = self.nav(zone).walk
        if not w:
            return (0.0, 0.0)
        return (sum(c[0] for c in w) / len(w) * CELL, sum(c[1] for c in w) / len(w) * CELL)

    def models(self):
        line = self.link.first(self.link.send("ctl models"), "ctl-models:")
        out = []
        for part in line.split("|")[1:]:
            m = re.match(r"\s*(\d+) (\S+) vt (\S+) pos (-?\d+) (-?\d+) (-?\d+)(?: kind (\d+) id (\d+) shape (-?\d+))?", part)
            if m:
                out.append({"i": int(m.group(1)), "vt": m.group(3), "x": float(m.group(4)), "y": float(m.group(5)),
                            "z": float(m.group(6)), "kind": int(m.group(7) or -1), "id": int(m.group(8) or -1),
                            "shape": int(m.group(9) or 0)})
        return out

    def npcs(self, radius=2500):
        """Non-player models near the player, nearest first."""
        s = self.state()
        ms = [m for m in self.models() if m["i"] > 0 and (m["x"] or m["z"]) and abs(m["y"] - s["y"]) < 100]
        for m in ms:
            m["d"] = math.hypot(m["x"] - s["x"], m["z"] - s["z"])
        return sorted([m for m in ms if m["d"] < radius], key=lambda m: m["d"])

    def talk_to(self, x, z):
        """Walk up to the NPC at (x, z), face it, press A, and play the conversation (and any
        battle it starts)."""
        s = self.state()
        d = math.hypot(x - s["x"], z - s["z"])
        if d > 95:
            # Stand beside it on our side (its own spot is occupied).
            ax, az = x + (s["x"] - x) / d * 60, z + (s["z"] - z) / d * 60
            self.go(ax, az, tol=35, replans=12)
        self.link.send(f"ctl goto {x:.0f} {z:.0f} 20 25")     # a short push toward it: face it
        time.sleep(0.4)
        self.link.send("press a 3")
        time.sleep(0.5)
        return self.settle()

    def flag(self):
        """The story objective the Rotom map points at ("follows flag X Z" in `where`), or None.
        Indoors the flag is the island position of the objective, not room coordinates."""
        m = re.search(r"flag (-?[\d.]+) (-?[\d.]+)", self.link.first(self.link.send("where"), "where:"))
        return (float(m.group(1)), float(m.group(2))) if m else None

    def party(self):
        """The party: [{slot, species, nick, level, hp, maxhp}] from the plugin's 'party' dump."""
        out = []
        for line in self.link.send("party"):
            m = re.match(r"\s*(\d) \S+ (\S+)\((\d+)\) \"([^\"]*)\" L(\d+) hp (\d+)/(\d+)", line)
            if m:
                out.append({"slot": int(m.group(1)), "name": m.group(2), "species": int(m.group(3)),
                            "nick": m.group(4), "level": int(m.group(5)), "hp": int(m.group(6)),
                            "maxhp": int(m.group(7))})
        return out

    def worn(self, p=None, floor=0.45):
        """True when the team should go heal: anyone fainted, or under `floor` of total HP."""
        p = p or self.party()
        if not p:
            return False
        up = [m for m in p if m["hp"] > 0]
        if len(up) * 2 <= len(p) or p[0]["hp"] == 0 and len(up) < len(p) - 1:
            return True                           # half the team down
        # CTL_HEAL_ON_FAINT=1: any fainted member not in SKIP_LEVEL sends the team to heal (a
        # fainted Pokemon gets no Exp. Share, so grinding on without it wastes the time).
        if os.environ.get("CTL_HEAL_ON_FAINT") == "1":
            skip = {x for x in os.environ.get("SKIP_LEVEL", "").split(",") if x}
            if any(m["hp"] == 0 and m["nick"] not in skip for m in p):
                return True
        return sum(m["hp"] for m in up) < floor * sum(m["maxhp"] for m in up)

    def grind(self, a, b, battles=10, level=None, floor=0.45):
        """Walk back and forth between points a and b (in grass) fighting wild Pokemon until
        `battles` are done, everyone reaches `level`, or the team is worn down. Returns why."""
        done, i, dry = 0, 0, 0
        t0 = time.time()
        size0 = len(self.party())
        while done < battles:
            if len(self.party()) > size0:     # caught something (CATCH=species list)
                why = "caught"
                break
            if dry >= 16:              # 16 legs without an encounter: not grass
                why = "no encounters"
                break
            p = self.party()
            if self.worn(p, floor):
                why = "worn"
                break
            if level and all(m["level"] >= level for m in p):
                why = "level"
                break
            n0 = len(self.events)
            self.go(*(a if i % 2 == 0 else b), tol=50, replans=4)
            self.settle()
            got = sum(1 for e in self.events[n0:] if e[0] == "battle")
            done += got
            dry = 0 if got else dry + 1
            i += 1
        else:
            why = "battles"
        p = self.party()
        self.say(f"grind: {why} after {done} battles in {time.time() - t0:.0f} s | " +
                 ", ".join(f"{m['nick'] or m['name']} L{m['level']} {m['hp']}/{m['maxhp']}" for m in p))
        return why

    def go(self, tx, tz, tol=40, replans=30):
        """Walk to (tx, tz) in the current zone: A* on the learned map, events handled, stuck
        spots marked and the route replanned. Returns the final state."""
        before = self.state()
        for attempt in range(replans):
            s = self.settle()
            # Fighting wild battles on the way: stop when the team needs a Pokemon Center.
            if self.battle_policy == "fight" and self.events and self.events[-1][0] == "battle" and self.worn():
                self.say("team worn down: stopping the walk to heal")
                return s
            # A cutscene moved the player (or changed the map): the old destination is stale.
            if attempt and self.events_moved:
                self.say("a scene moved us: stopping this walk")
                return s
            if math.hypot(s["x"] - tx, s["z"] - tz) <= tol:
                return s
            nav = self.nav(s["zone"], s["y"])
            # Standing in a doorway we don't want: step out of it first (away from the door).
            for l in nav.places.get("_links", []):
                ax, az = l["at"]
                if l.get("dir") and math.hypot(ax - s["x"], az - s["z"]) < 120 and math.hypot(ax - tx, az - tz) > 250:
                    self.walk([(ax - l["dir"][0] * 160, az - l["dir"][1] * 160)], tol=40, frames=120)
                    s = self.state()
                    break
            # People standing around are obstacles for this route (not saved to the map).
            people = set()
            for m in self.models():
                if m["i"] > 0 and m["kind"] != 0 and math.hypot(m["x"] - tx, m["z"] - tz) > 70:
                    cx, cz = nav.cell(m["x"], m["z"])
                    people |= {(cx + a, cz + b) for a in (-1, 0, 1) for b in (-1, 0, 1)}
            # Known doorways are walls unless one is where we're going (walking past a door
            # mustn't take us inside).
            doors = set()
            for l in nav.places.get("_links", []):
                ax, az = l["at"]
                if math.hypot(ax - tx, az - tz) > 250 and math.hypot(ax - s["x"], az - s["z"]) > 160:
                    cx, cz = nav.cell(ax, az)
                    doors |= {(cx + a, cz + b) for a in range(-2, 3) for b in range(-2, 3)}
            saved = nav.blocked
            nav.blocked = saved | ((people | doors) - {nav.cell(s["x"], s["z"])})
            if nav.clear(s["x"], s["z"], tx, tz):
                pts = [(tx, tz)]        # straight line: the plugin's walker slides round small things
            else:
                pts = nav.route(s["x"], s["z"], tx, tz) or [(tx, tz)]
            nav.blocked = saved
            result, s = self.walk(pts, tol=tol)
            self.say(f"walk -> {result} at {s['x']:.0f} {s['z']:.0f} zone {s['zone']} ({len(pts)} waypoints)")
            if result == "arrived":
                return s
            if result == "stuck":
                if getattr(self, "bump", None):
                    bx, bz, btx, btz = self.bump
                    nav.block_ahead(bx, bz, btx, btz)
                else:
                    left = getattr(self, "left", len(pts)) or 1
                    nxt = pts[len(pts) - left] if 0 < left <= len(pts) else (tx, tz)
                    nav.block_ahead(s["x"], s["z"], nxt[0], nxt[1])
                nav.save()
            elif result == "zone" and not self.indoor.get(s["zone"], True) and not self.indoor.get(before["zone"], True):
                continue
            elif result == "zone":
                # A door changes the coordinate frame (interiors are local): that ends the walk.
                if not self.last_walk_start or math.hypot(s["x"] - self.last_walk_start[0], s["z"] - self.last_walk_start[1]) > 3000:
                    return s
                if math.hypot(s["x"] - tx, s["z"] - tz) > 6000:
                    return s
            # battle / text / scene: settle() at the top of the loop handles it, then we resume.
        return self.state()


def main(argv):
    if not argv:
        sys.exit(__doc__)
    # CTL_CHOICE: answer choices by index ("2"), or by text ("horns": first option containing it).
    pick = os.environ.get("CTL_CHOICE")
    def choose(st):
        opts = st["choice"][1]
        if pick and pick.isdigit():
            return int(pick)
        if pick:
            return next((i for i, o in enumerate(opts) if pick.lower() in o.lower()), 0)
        return 0
    g = Game(battle=os.environ.get("CTL_BATTLE", "flee"), choose=choose)
    cmd = argv[0]
    if cmd == "state":
        print(g.state()["raw"])
    elif cmd == "go":
        s = g.go(float(argv[1]), float(argv[2]), tol=float(argv[3]) if len(argv) > 3 else 40)
        print(s["raw"])
    elif cmd == "place":
        s = g.state()
        nav = g.nav(s["zone"])
        nav.places[argv[1]] = [round(s["x"]), round(s["z"])]
        nav.save()
        print("saved", argv[1], nav.places[argv[1]], "zone", s["zone"])
    elif cmd == "goplace":
        s = g.state()
        p = g.nav(s["zone"]).places.get(argv[1])
        if not p:
            sys.exit(f"no place {argv[1]} in zone {s['zone']}")
        print(g.go(p[0], p[1])["raw"])
    elif cmd == "bench":
        t0 = time.time()
        s0 = g.state()
        s = g.go(float(argv[1]), float(argv[2]))
        dt = time.time() - t0
        d = math.hypot(s["x"] - s0["x"], s["z"] - s0["z"])
        print(f"bench: {dt:.1f} s, straight-line {d:.0f} units, {d / max(dt, 0.01):.0f} units/s | {s['raw']}")
    elif cmd == "npcs":
        for m in g.npcs():
            kind = "event" if m["kind"] == 0 else f"npc k{m['kind']}"
            print(f"{m['i']:2d} {kind:8s} id {m['id']:4d} at {m['x']:.0f} {m['z']:.0f} ({m['d']:.0f} away)")
    elif cmd == "talk":
        m = [m for m in g.models() if m["i"] == int(argv[1])][0]
        print(g.talk_to(m["x"], m["z"])["raw"])
    elif cmd == "head":
        print(g.head(float(argv[1]), float(argv[2]), float(argv[3]) if len(argv) > 3 else 1500)["raw"])
    elif cmd == "enter":
        print(g.enter(float(argv[1]), float(argv[2]), float(argv[3]), float(argv[4]))["raw"])
    elif cmd == "zone":
        print(g.goto_zone(int(argv[1]))["raw"])
    elif cmd == "push":
        print(g.push(float(argv[1]), float(argv[2]), int(argv[3]) if len(argv) > 3 else 30)["raw"])
    elif cmd == "grind":
        a, b = (float(argv[1]), float(argv[2])), (float(argv[3]), float(argv[4]))
        g.battle_policy = "fight"
        g.grind(a, b, battles=int(argv[5]) if len(argv) > 5 else 10, level=int(argv[6]) if len(argv) > 6 else None)
        print(g.state()["raw"])
    elif cmd == "heal":                    # inside a Pokemon Center: walk to the nurse, rest
        s = g.state()
        g.nav(s["zone"], s["y"])
        if not g.indoor.get(s["zone"]):
            sys.exit("heal: not inside a Pokemon Center")
        # Two Center layouts so far: nurse at (2100, 2300) (Hau'oli, Outskirts) or (2100, 2100)
        # (Route 2, with a cafe and mart).
        ny = 2100 if any(abs(m["x"] - 2100) < 30 and abs(m["z"] - 2100) < 30 for m in g.models() if m["i"] > 0) else 2300
        # A real walk first: the plugin's walker re-learns the camera from it (a short facing
        # nudge with a camera carried in from outside goes sideways).
        g.go(2100, ny + 400, tol=40)
        g.go(2100, ny + (140 if ny == 2100 else 80), tol=30)
        for _ in range(4):                 # face the counter (north), A until the nurse talks
            g.link.send("ctl goto 2100 1900 10 12")
            time.sleep(0.4)
            g.link.send("press a 3")
            time.sleep(0.8)
            if g.state()["text"] is not None:
                break
        g.settle()
        time.sleep(1.0)
        for m in g.party():
            print(f"{m['nick'] or m['name']} L{m['level']} {m['hp']}/{m['maxhp']}")
    elif cmd == "flag":
        print(g.flag())
    elif cmd == "goflag":                  # walk to the story objective on the Rotom map
        tol = float(argv[1]) if len(argv) > 1 else 80
        f, t0 = g.flag(), time.time()
        if not f:
            sys.exit("no objective flag")
        for _ in range(8):                 # resume after events, until there or the flag moves
            s = g.go(f[0], f[1], tol=tol)
            if math.hypot(s["x"] - f[0], s["z"] - f[1]) <= tol + 40 or g.flag() != f:
                break
            if g.battle_policy == "fight" and g.worn():
                break
        g.say(f"goflag: {time.time() - t0:.0f} s, flag now {g.flag()}")
        print(g.state()["raw"])
    elif cmd == "party":
        for m in g.party():
            print(m)
    elif cmd == "via":                     # via X1 Z1 X2 Z2 ...: go through each point in turn
        t0 = time.time()
        v = [float(a) for a in argv[1:]]
        for x, z in zip(v[0::2], v[1::2]):
            s = g.go(x, z, tol=60)
            g.say(f"via ({x:.0f},{z:.0f}) -> {s['x']:.0f} {s['z']:.0f} zone {s['zone']} at {time.time() - t0:.0f} s")
            if math.hypot(s["x"] - x, s["z"] - z) > 400:
                g.say("via: off course, stopping")
                break
        print(g.state()["raw"])
    elif cmd == "settle":
        print(g.settle()["raw"])
    elif cmd == "send":
        print("\n".join(g.link.send(*argv[1:])))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
