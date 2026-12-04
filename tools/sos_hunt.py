#!/usr/bin/env python3
"""sos_hunt.py: an SOS-chain shiny hunt on the Thor, through the game's own inputs (docs/SOS-HUNT.md).

  sos_hunt.py [--hours H] [--name NAME]

Start it with the hunt save loaded and the player in tall grass. It walks until a wild battle,
False Swipes the wild Pokémon (the caller) to 1 HP, uses an Adrenaline Orb, then each turn
knocks out the ally it called (Aerial Ace) or, while the caller is alone, passes the turn with
False Swipe (it can't knock out a Pokémon at 1 HP). Before the caller's PP runs out (Struggle
would make it faint), the caller is knocked out and the ally becomes the caller.

Every decision is made from the plugin's `battle` report (both foes' species, PID, HP, moves,
shiny) and the HD battle screen's own log line; every damaging action is checked against them
right before A is pressed. A shiny comes before anything: the other foe is knocked out, then
the shiny gets a Master Ball, the game is saved and the save copied and checked.

If anything about a shiny is uncertain (its status can't be read, two shinies, a target that
doesn't check out, a throw that doesn't end the battle) the runner stops pressing anything and
exits 9 with evidence. Logs: .local/hunt/NAME/log.txt (one line per turn) and evidence shots.

Exit codes: 0 shiny caught and verified; 9 stopped for a person (shiny uncertainty);
3 stuck (not shiny-related, evidence saved); 2 time up.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import thor_suite as t  # noqa: E402

ROOT = t.ROOT
FALSE_SWIPE, AERIAL_ACE, ROOST = 206, 332, 355
DIRS = ["up", "right", "down", "left"]                  # the HD diamond: moves 1 to 4
MASTER_BALL, ORB, MAX_ELIXIR, MAX_POTION = 1, 846, 41, 24
NAMES = {MASTER_BALL: "Master Ball", ORB: "Adrenaline Orb", MAX_ELIXIR: "Max Elixir", MAX_POTION: "Max Potion"}
POCKET = {MASTER_BALL: 3, ORB: 4, MAX_ELIXIR: 1, MAX_POTION: 1}
REPLACE_PP = 4          # the caller's PP (all moves) at which it is replaced by an ally
NO_CALL_TURNS = 45      # turns alone with the Orb and no call: this one doesn't call; next battle
Z = "0" * 32
SAVE_PATH = f"/sdcard/StarsDeluxe/sdmc/Nintendo 3DS/{Z}/{Z}/title/00040000/001b5000/data/00000001/main"

# --- the device --------------------------------------------------------------------------
# HUNT_MAC=1: a dry run against the Mac's desktop instance (tools/psd.py) instead of the Thor.
# Every Thor / adb call is then refused, so a dry run can never touch the Thor or its save.
# HUNT_DRYRUN_SHINY=N (Mac only): when the Nth SOS ally arrives, its data is made shiny in RAM,
# to exercise the shiny path end to end. Never allowed against the Thor.
MAC = os.environ.get("HUNT_MAC") == "1"
DRYRUN_SHINY = int(os.environ.get("HUNT_DRYRUN_SHINY", "0"))
if DRYRUN_SHINY and not MAC:
    raise SystemExit("HUNT_DRYRUN_SHINY only with HUNT_MAC=1 (never on the Thor)")
MAC_SDMC = ROOT / ".local" / "desktop" / "data" / "azahar-emu" / "sdmc"
MAC_SAVE = MAC_SDMC / "Nintendo 3DS" / Z / Z / "title" / "00040000" / "001b5000" / "data" / "00000001" / "main"
if MAC:
    _real_sh = t.sh

    def _psd(*args, timeout=60):
        return _real_sh("python3", str(ROOT / "tools" / "psd.py"), *args, timeout=timeout)

    def _guarded_sh(*args, timeout=60):
        if any(a == t.THOR or a == "adb" for a in args):
            raise RuntimeError(f"Mac dry run: refused a Thor/adb call {args[:3]}")
        return _real_sh(*args, timeout=timeout)

    t.send = lambda *cmds: _psd("send", *cmds).replace("\r", "")
    t.sh = _guarded_sh


def dev_log(n):
    return _psd("log", str(n)) if MAC else t.sh(t.THOR, "log", str(n))


def dev_screencap(path):
    if MAC:
        _psd("shot", "hunt-dry")
        src = ROOT / ".local" / "shots" / "hunt-dry-bottom.png"
        top = ROOT / ".local" / "shots" / "hunt-dry-top.png"
        subprocess.run([str(ROOT / ".local" / "sheet"), str(path), "2", str(top), str(src)], capture_output=True)
        return
    with open(path, "wb") as out:
        subprocess.run(["adb", "-s", t.SERIAL, "exec-out", "screencap", "-p"], stdout=out, timeout=20)


def dev_alive():
    if MAC:
        return subprocess.run(["pgrep", "-f", "azahar-mac[^/]*/.*/MacOS/azahar"], capture_output=True).returncode == 0
    return t.alive()


def dev_restart():
    if MAC:
        subprocess.run([str(ROOT / "tools" / "boot.sh")], capture_output=True, timeout=120)
        if os.environ.get("HUNT_MAC_HOST", "1") == "1":
            t.send("overlay host on")   # the Thor's code paths (diamond menus etc.)
    else:
        t.sh(t.THOR, "stop")
        t.sh(t.THOR, "start", timeout=90)
    for _ in range(20):
        t.press("a", 2.0)
        if t.scene() == "FieldRo":
            break


def dev_pull_save(dest):
    if MAC:
        dest.write_bytes(MAC_SAVE.read_bytes())
    else:
        t.sh("adb", "-s", t.SERIAL, "pull", SAVE_PATH, str(dest))


DRY_ORIGINAL = {}     # dry run: shiny PID in battle -> the PID the stored catch keeps


def make_shiny(param):
    """Dry run only: rewrite a foe's PID in RAM so the game's own shiny check passes."""
    assert MAC and DRYRUN_SHINY
    spec = importlib.util.spec_from_file_location("pk7ram", ROOT / ".local" / "pk7ram.py")
    pk = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pk)
    import struct
    _, core_at, calc_at = struct.unpack("<3I", pk.peek(int(param, 16), 3))
    core, calc = pk.peek(core_at, pk.CORE // 4), pk.peek(calc_at, pk.CALC // 4)
    ec, plain, stats = pk.decode(core, calc)
    plain = bytearray(plain)
    tid, sid, pid = struct.unpack_from("<HHI", plain, 0x0C)[0], struct.unpack_from("<H", plain, 0x0E)[0], \
        struct.unpack_from("<I", plain, 0x18)[0]
    lo = pid & 0xFFFF
    new = ((tid ^ sid ^ lo) << 16) | lo
    struct.pack_into("<I", plain, 0x18, new)
    # The battle keeps its own copy: a catch is stored from the original (PID unchanged).
    DRY_ORIGINAL[f"{new:08X}"] = f"{pid:08X}"
    new_core, _ = pk.encode(ec, plain, stats)
    return pk.poke_diff(core_at, core, new_core)


class Stop(Exception):
    """Stop all input: (code, why)."""


# --- reading the game ---------------------------------------------------------------------
class Foe:
    def __init__(self, m):
        self.rec, self.target, self.sp, self.level = int(m[0]), int(m[1]), int(m[2]), int(m[3])
        self.hp, self.max_hp, self.shiny, self.pid = int(m[4]), int(m[5]), m[6], m[7]
        self.param = m[8]
        self.moves = [(int(a), int(b), int(c)) for a, b, c in re.findall(r"(\d+):(\d+)/(\d+)", m[9])]

    @property
    def pp(self):
        return sum(p for _, p, _ in self.moves)

    def __repr__(self):
        return f"{self.sp}/L{self.level}/{self.hp}hp/{self.pid}/pp{self.pp}{'/SHINY' if self.shiny == '1' else ''}"


class Battle:
    def __init__(self, text):
        self.text = text
        head = t.first(text, "battle:")
        self.on = bool(head) and "not in a battle" not in head and "not found" not in head
        m = re.search(r"menu (\w+( page)?)", head)
        self.menu = m.group(1) if m else ""
        m = re.search(r"kind (\d+)", head)
        self.kind = int(m.group(1)) if m else -1
        m = re.search(r"pocket (\d+)", head)
        self.pocket = int(m.group(1)) if m else -1
        b = re.search(r"\[([^\]]*)\]", head) if self.menu == "bag" else None
        self.items = [int(x) for x in re.findall(r"(\d+) x\d+", b.group(1))] if b else []
        p = t.first(text, "  player")
        m = re.search(r"sp (\d+) L(\d+) hp (\d+)/(\d+)", p)
        self.player_sp, self.hp, self.max_hp = (int(m.group(1)), int(m.group(3)), int(m.group(4))) if m else (0, 0, 1)
        self.player_moves = [(int(a), int(b)) for a, b, _ in re.findall(r"(\d+):(\d+)/(\d+)", p)][:4]
        self.foes = [Foe(x) for x in re.findall(
            r"foe rec (\d+) target (-?\d+) sp (\d+) L(\d+) hp (\d+)/(\d+) shiny (\S) pid ([0-9A-F]{8})"
            r"(?: param ([0-9A-F]{8}))? moves(.*)", text)]
        self.live = [f for f in self.foes if f.hp > 0]

    def pp_of(self, move):
        return next((p for mv, p in self.player_moves if mv == move), 0)

    def slot_of(self, move):
        return next((i for i, (mv, _) in enumerate(self.player_moves) if mv == move), -1)


def battle():
    return Battle(t.send("battle"))


def hd_page():
    """The HD battle screen's page, cursor and state now (the `battleui` command's own reply;
    the log is buffered and lags behind)."""
    for _ in range(4):          # right after a press the reply can come without it: again
        line = t.first(t.send("battleui"), "battle-ui:")
        i = line.find("; page ")
        if i >= 0:
            return "battle-ui: " + line[i + 2:].split("; ")[0]
        time.sleep(0.25)
    return ""


def wait_for(cond, seconds, step=0.4):
    end = time.time() + seconds
    while time.time() < end:
        v = cond()
        if v:
            return v
        time.sleep(step)
    return None


class Hunt:
    def __init__(self, name, hours):
        self.dir = ROOT / ".local" / "hunt" / name
        self.dir.mkdir(parents=True, exist_ok=True)
        self.log = open(self.dir / "log.txt", "a", buffering=1)
        self.end = time.time() + hours * 3600
        self.started = time.time()
        self.battles = self.calls = self.allies_ko = self.chain_breaks = self.restarts = 0
        self.turns = 0
        self.best_chain = 0
        self.shots = 0
        self.next_perf = 0
        self.rested = 0.0
        self.meant = None           # (move, the four PP before) of the last move chosen
        self.wrong_moves = 0
        self.home = None
        self.note(f"=== hunt start: {name}, up to {hours} h ===")

    def note(self, text):
        line = time.strftime("%m-%d %H:%M:%S ") + text
        print(line, flush=True)
        self.log.write(line + "\n")

    def shot(self, label, small=True):
        self.shots += 1
        f = self.dir / f"{time.strftime('%H%M%S')}-{label}.png"
        dev_screencap(f)
        if small:
            subprocess.run(["sips", "-Z", "640", str(f)], capture_output=True, timeout=20)
        return f

    def evidence(self, label):
        """Before anything else is done: screenshots, the battle report and the plugin's log."""
        for k in range(3):
            self.shot(f"{label}-{k}", small=False)
            time.sleep(0.5)
        (self.dir / f"{time.strftime('%H%M%S')}-{label}.txt").write_text(
            t.send("battle") + "\n----\n" + dev_log(400))
        self.note(f"evidence saved: {label}")

    # --- health of the device and the app --------------------------------------------------
    def perf(self, force=False):
        if not force and time.time() < self.next_perf:
            return
        self.next_perf = time.time() + 600
        if MAC:
            self.note("perf: (Mac dry run: not measured)")
            return
        a, t0 = t.frames(), time.time()
        time.sleep(10)
        b, t1 = t.frames(), time.time()
        fps = (b - a) / (t1 - t0) if a >= 0 and b >= 0 else 0.0
        bat = t.battery()
        mem = re.search(r"TOTAL PSS:\s+(\d+)", t.sh("adb", "-s", t.SERIAL, "shell", "dumpsys", "meminfo", t.PKG))
        zones = t.sh("adb", "-s", t.SERIAL, "shell",
                     "for z in /sys/class/thermal/thermal_zone*; do echo $(cat $z/type) $(cat $z/temp); done")
        cpu = [int(v) for k, v in re.findall(r"^(cpu\S*) (\d+)$", zones, re.M)]
        gpu = [int(v) for k, v in re.findall(r"^(gpu\S*) (\d+)$", zones, re.M)]
        loop = t.first(t.send("loop"), "loop")
        self.shot("periodic")                   # for reviewing the screens over the hours
        self.note(f"perf: {fps:.1f} fps | app {int(mem.group(1)) // 1024 if mem else '?'} MB | battery "
                  f"{bat[0] if bat else '?'}% {bat[1] if bat else '?'} C {'charging' if bat and bat[2] else ''} | "
                  f"cpu max {max(cpu) / 1000 if cpu else '?'} C gpu max {max(gpu) / 1000 if gpu else '?'} C | {loop[:120]}")

    def rest_if_needed(self):
        """Battery low or hot: wait with no input at all (a battle waits at its menu)."""
        b = None if MAC else t.battery()
        if b is None or (b[0] >= t.LOW_LEVEL and b[1] < t.HOT_TEMP):
            return
        self.note(f"resting (no input): battery {b[0]}%, battery temperature {b[1]} C")
        began = time.time()
        while True:
            time.sleep(60)
            b = t.battery()
            if b and b[0] >= t.RESUME_LEVEL and b[1] < t.RESUME_TEMP:
                self.note(f"resuming: battery {b[0]}%, {b[1]} C")
                self.rested += time.time() - began
                return

    def check_app(self):
        if dev_alive():
            return
        self.restarts += 1
        self.chain_breaks += 1
        self.note(f"APP NOT RUNNING: restart {self.restarts}; any chain in progress is broken (counted)")
        self.evidence("app-gone")
        dev_restart()

    # --- field -----------------------------------------------------------------------------
    def position(self):
        m = re.search(r"pos (-?[\d.]+) -?[\d.]+ (-?[\d.]+)", t.first(t.send("where"), "where:"))
        return (float(m.group(1)), float(m.group(2))) if m else None

    def find_battle(self):
        if self.home is None:
            self.home = self.position()
            self.note(f"home (in the grass): {self.home}")
        for i in range(200):
            if t.scene() == "Battle":
                return True
            if i % 20 == 19:
                t.Run.go_home(self)         # back to where the hunt started (the walk drifts)
            t.send(f"stick {120 if i % 2 == 0 else -120} 0 8")
            time.sleep(0.8)
        return t.scene() == "Battle"

    # --- battle input ----------------------------------------------------------------------
    def wait_command(self, seconds=90):
        """The game's command menu, steady (or the field). Returns a Battle, or None in the field.
        A sub-menu left open for 10 s (a lost press) is backed out of with B (never Run)."""
        end = time.time() + seconds
        in_menu = None
        while time.time() < end:
            if t.scene() == "FieldRo":
                return None
            b = battle()
            if b.on and b.menu in ("moves", "target", "bag"):
                in_menu = in_menu or time.time()
                if time.time() - in_menu > 10:
                    self.note(f"  left in the {b.menu} menu: backing out with B")
                    self.to_command_page()
                    in_menu = None
            else:
                in_menu = None
            if b.on and b.menu == "command":
                time.sleep(0.8)
                b2 = battle()
                if b2.on and b2.menu == "command":
                    return b2
            time.sleep(0.6)
        raise Stop(3, "no command menu within %d s" % seconds)

    def to_command_page(self):
        """Back on the HD command diamond from a sub-page (B once or twice)."""
        for _ in range(3):
            if "page command" in hd_page():
                return True
            t.press("b", 1.0)
        return "page command" in hd_page()

    def select_command(self, name, key):
        """The HD command page's cursor onto `name` (Fight / Bag), checked by its label before
        anything is confirmed. `key` is its direction on the diamond; other layouts (a list)
        are stepped through with down. Never presses A."""
        t.press(key, 0.5)
        for _ in range(5):
            page = hd_page()
            if f"({name})" in page and "page command" in page:
                return
            t.press("down", 0.5)
        raise Stop(9 if any(f.shiny == "1" for f in battle().live) else 3,
                   f"could not put the command cursor on {name}: {hd_page()[-80:]}")

    def commit_turn(self, done=None):
        """After the last A of an action: the turn has to start, i.e. the game leaves its
        command, moves, target and Bag menus (to its messages and animations), or the HD page
        hides for the turn, or `done()` (the move's PP went down) says it happened."""
        menus = ("command", "moves", "target", "bag")
        def started():
            if t.scene() != "Battle" or (done is not None and done()):
                return True
            if "page hidden" in hd_page():
                return True
            if battle().menu in menus:
                return False
            time.sleep(0.4)                     # not a passing state between two menus
            return t.scene() != "Battle" or battle().menu not in menus
        if not wait_for(started, 12, 0.3) and not (done is not None and done()):
            # The press was lost: back to the command diamond; the turn is decided again
            # (with every check) by the caller's loop.
            self.note("  the action was not taken (a lost press): back to the commands, deciding again")
            self.meant = None               # no turn happened: nothing to compare
            self.to_command_page()
            return False
        self.turns += 1
        return True

    def use_move(self, move, target_pid=None):
        """Fight, the move by its slot (checked on the HD page), and the target by PID when asked."""
        b = battle()
        slot = b.slot_of(move)
        pp_before = b.pp_of(move)
        self.meant = (move, list(b.player_moves))
        if slot < 0:
            raise Stop(3, f"move {move} not known")
        if not self.to_command_page():
            raise Stop(3, "HD command page not up")
        self.select_command("Fight", "up")
        t.press("a", 1.0)
        if not wait_for(lambda: "page moves" in hd_page(), 5):
            raise Stop(3, "moves page did not open")
        t.press(DIRS[slot], 0.7)
        # The diamond (host) picks the slot directly; other layouts (a grid, a list) are
        # searched by trying each direction, the label checked each time.
        page = None
        for k in range(9):
            page = wait_for(lambda: (lambda p: p if f"cursor {slot} of" in p else None)(hd_page()), 1.5)
            if page:
                break
            t.press(DIRS[k % 4], 0.5)
        if not page:
            raise Stop(9 if any(f.shiny == "1" for f in battle().live) else 3, f"move cursor not on slot {slot}")
        # The last check before a damaging move: the foes as they are now.
        if move != ROOST:
            self.check_foes_before_attack(target_pid)
        t.press("a", 0.9)
        if wait_for(lambda: "page target" in hd_page() or battle().menu == "target", 2.5):
            if target_pid is None:
                raise Stop(3, "the game asks for a target for a move without one")
            self.choose_target(target_pid)
        return self.commit_turn(lambda: battle().pp_of(move) < pp_before)

    def check_foes_before_attack(self, target_pid):
        b = battle()
        if any(f.shiny == "?" for f in b.live):
            raise Stop(9, "a foe's shiny status can't be read right before an attack")
        if target_pid is not None:
            tgt = [f for f in b.live if f.pid == target_pid]
            if not tgt:
                raise Stop(9 if any(f.shiny == "1" for f in b.live) else 3, f"target {target_pid} is gone")
            if tgt[0].shiny != "0":
                raise Stop(9, f"about to attack a shiny ({target_pid}): refused")

    def choose_target(self, pid):
        """On the HD target page: the cursor onto the foe with this PID, checked twice."""
        for _ in range(6):
            b = battle()
            want = next((f for f in b.live if f.pid == pid), None)
            if want is None or want.target < 0:
                raise Stop(9 if any(f.shiny == "1" for f in b.live) else 3, f"target {pid} not on the target list")
            if want.shiny != "0":
                raise Stop(9, "the target is shiny or unreadable: refused")
            page = hd_page()
            m = re.search(r"page target, cursor (\d+)", page)
            if m and int(m.group(1)) == want.target:
                time.sleep(0.4)
                b2 = battle()
                again = next((f for f in b2.live if f.pid == pid), None)
                m2 = re.search(r"page target, cursor (\d+)", hd_page())
                if again and again.target == want.target and again.shiny == "0" and m2 and int(m2.group(1)) == want.target:
                    t.press("a", 0.1)
                    if MAC:
                        # Dry run: the game's bottom screen right after the confirm, kept with
                        # this turn (a "no move used" warning then shows what happened).
                        for k in range(8):
                            _psd("shot", "turn-confirm")
                            src = ROOT / ".local" / "shots" / "turn-confirm-top.png"
                            if src.exists():
                                (self.dir / f"lastturn-{k}.png").write_bytes(src.read_bytes())
                    else:
                        time.sleep(0.5)
                    return
            t.press("left" if not m or int(m.group(1)) > want.target else "right", 0.6)
        raise Stop(9 if any(f.shiny == "1" for f in battle().live) else 3, "could not put the target cursor on " + pid)

    def use_item(self, item, on_self=True):
        """Bag on the diamond, the item's pocket, the item (checked by name on the HD page), Use."""
        if not self.to_command_page():
            raise Stop(3, "HD command page not up")
        self.select_command("Bag", "right")
        t.press("a", 1.5)
        if not wait_for(lambda: battle().menu == "bag", 6):
            raise Stop(3, "the battle Bag did not open")
        want = POCKET[item]
        for _ in range(8):
            b = battle()
            if b.pocket == want:
                break
            t.press("r" if b.pocket < want else "l", 1.2)
        b = battle()
        if b.pocket != want or item not in b.items:
            self.to_command_page()
            raise Stop(3, f"item {item} not in pocket {want} ({b.items})")
        # The HD list is not in the game's pocket order (it adds Rotom Powers, for one): find
        # the item by the name under the HD cursor, never by position.
        time.sleep(0.8)
        name = NAMES[item]
        seen_names = []
        for _ in range(30):
            m = re.search(r"page bag, [^,]+, cursor (\d+) of (\d+) \((.+?) x\d+\)", hd_page())
            if m and m.group(3) == name:
                break
            if m:
                seen_names.append(m.group(3))
            t.press("down", 0.55)
        time.sleep(0.5)
        page = hd_page()
        if f"({name} x" not in page:
            self.to_command_page()
            raise Stop(9 if any(f.shiny == "1" for f in battle().live) else 3,
                       f"{name} not found under the HD Bag cursor (saw {seen_names[:8]})")
        t.press("a", 1.5)                       # its page
        t.press("a", 1.5)                       # Use
        if on_self and wait_for(lambda: "pick" in hd_page(), 3):
            if not re.search(r"pick 0 of", hd_page()):
                raise Stop(3, "pick cursor not on the active Pokemon")
            t.press("a", 1.0)
        return self.commit_turn()

    # --- one battle ------------------------------------------------------------------------
    def run_battle(self):
        self.battles += 1
        caller, orb, alone_turns, seen, calls_here = None, False, 0, set(), 0
        self.note(f"battle {self.battles}: started")
        # Started (or restarted) inside a menu: back out with B only (never Run).
        if t.scene() == "Battle" and battle().menu in ("moves", "target", "bag"):
            self.to_command_page()
        while True:
            self.check_app()
            b = self.wait_command(120)
            if b is None:
                self.note(f"battle {self.battles}: over (field), {calls_here} calls in it")
                if calls_here:
                    self.chain_breaks += 1
                return None
            if b.kind != 1:
                # A trainer saw us: fight it out (its Pokémon can't be caught, shiny or not).
                if not b.live:
                    raise Stop(3, "trainer battle with no live foe")
                self.note(f"trainer battle (kind {b.kind}): Aerial Ace on {b.live[0]}")
                self.use_move(AERIAL_ACE, b.live[0].pid)
                continue
            # Which move did the last turn really use? (PP that went down.)
            if self.meant is not None:
                move, before = self.meant
                self.meant = None
                used = [mv for (mv, p0), (mv1, p1) in zip(before, b.player_moves) if mv == mv1 and p1 < p0]
                if move not in used:
                    self.wrong_moves += 1
                    what = f"the game used {used}" if used else "no move's PP went down (the turn passed without it)"
                    self.note(f"  WARNING: meant move {move}, {what}; evidence kept")
                    self.evidence("wrong-move")
                    stamp = time.strftime("%H%M%S")
                    for k in range(8):
                        f = self.dir / f"lastturn-{k}.png"
                        if f.exists():
                            f.rename(self.dir / f"{stamp}-wrong-move-confirm-{k}.png")
            # Every foe's shiny flag must be readable.
            if any(f.shiny == "?" for f in b.live):
                time.sleep(1.5)
                b = battle()
                if any(f.shiny == "?" for f in b.live):
                    self.evidence("shiny-unreadable")
                    raise Stop(9, "a foe's shiny status can't be read")
            for f in b.live:
                if f.pid not in seen:
                    seen.add(f.pid)
                    if caller is not None:
                        calls_here += 1
                        self.calls += 1
                        self.best_chain = max(self.best_chain, calls_here)
                        self.note(f"  ally #{calls_here}: {f}")
                        if DRYRUN_SHINY and calls_here == DRYRUN_SHINY and f.param:
                            n = make_shiny(f.param)
                            self.note(f"  DRY RUN: ally {f.pid} made shiny in RAM ({n} words); re-reading")
                            b = battle()
                            break
            shinies = [f for f in b.live if f.shiny == "1"]
            if shinies:
                return self.shiny(b, shinies)
            if caller is None or caller not in [f.pid for f in b.live]:
                if not b.live:
                    raise Stop(3, "command menu with no live foe")
                old = caller
                caller = b.live[0].pid if len(b.live) == 1 else next(
                    (f.pid for f in b.live if f.hp < f.max_hp), b.live[0].pid)
                if old:
                    self.note(f"  caller {old} gone: {caller} is the caller now")
            me = b
            callerf = next(f for f in b.live if f.pid == caller)
            others = [f for f in b.live if f.pid != caller]
            self.perf()
            self.rest_if_needed()
            state = (f"turn {self.turns} | me {me.hp}/{me.max_hp} FS {me.pp_of(FALSE_SWIPE)} AA {me.pp_of(AERIAL_ACE)} "
                     f"| caller {callerf} | others {others} | chain {calls_here}")
            # Upkeep first (a turn without an attack never touches a foe).
            if me.hp < me.max_hp * 0.45:
                if me.pp_of(ROOST) > 0:
                    self.note(state + " -> Roost")
                    self.use_move(ROOST)
                else:
                    self.note(state + " -> Max Potion")
                    self.use_item(MAX_POTION)
                continue
            if me.pp_of(FALSE_SWIPE) <= 2 or me.pp_of(AERIAL_ACE) <= 2:
                self.note(state + " -> Max Elixir")
                self.use_item(MAX_ELIXIR)
                continue
            if others:
                alone_turns = 0
                ally = others[0]
                if callerf.pp <= REPLACE_PP and callerf.hp > 0:
                    self.note(state + f" -> caller low on PP: Aerial Ace on the caller {callerf.pid}")
                    if self.use_move(AERIAL_ACE, callerf.pid):
                        caller = ally.pid
                else:
                    self.note(state + f" -> Aerial Ace on ally {ally.pid}")
                    if self.use_move(AERIAL_ACE, ally.pid):
                        self.allies_ko += 1
                continue
            if callerf.hp * 5 > callerf.max_hp:       # above 20%: the call rate wants it low
                self.note(state + " -> False Swipe the caller")
                self.use_move(FALSE_SWIPE, callerf.pid)
                continue
            if not orb:
                self.note(state + " -> Adrenaline Orb")
                # Once per battle: if the game refused it (already active after a runner
                # restart) it isn't tried again.
                if not self.use_item(ORB, on_self=False):
                    self.note("  the Orb was not used (already active?): not trying again this battle")
                orb = True
                continue
            alone_turns += 1
            if alone_turns > NO_CALL_TURNS and calls_here == 0:
                self.note(state + f" -> no call in {alone_turns} turns: knocking it out, next battle")
                self.use_move(AERIAL_ACE, callerf.pid)
                continue
            self.note(state + " -> False Swipe (pass)")
            self.use_move(FALSE_SWIPE, callerf.pid)

    # --- the shiny -------------------------------------------------------------------------
    def shiny(self, b, shinies):
        self.note(f"SHINY: {shinies} | all foes {b.live}")
        self.evidence("SHINY")
        if len(shinies) > 1:
            raise Stop(9, "two shinies at once: can't throw a ball with two foes; stopping for a person")
        sh = shinies[0]
        while True:
            b = self.wait_command(120)
            if b is None:
                raise Stop(9, "the battle ended while a shiny was in it")
            if any(f.shiny == "?" for f in b.live):
                raise Stop(9, "shiny status unreadable during the catch")
            live_shiny = [f for f in b.live if f.pid == sh.pid]
            if not live_shiny:
                raise Stop(9, "the shiny is gone from the battle")
            others = [f for f in b.live if f.pid != sh.pid]
            if any(f.shiny == "1" for f in others):
                raise Stop(9, "a second shiny")
            if b.hp < b.max_hp * 0.35:
                self.note("shiny: healing first (Max Potion)")
                self.use_item(MAX_POTION)
                continue
            if others:
                o = others[0]
                self.note(f"shiny: knocking out the other foe {o} (Aerial Ace, target checked)")
                self.use_move(AERIAL_ACE, o.pid)
                continue
            self.note(f"shiny: alone, throwing a Master Ball at {sh}")
            self.use_item(MASTER_BALL, on_self=False)
            return self.after_catch(sh)

    def after_catch(self, sh):
        caught = False
        for _ in range(60):
            time.sleep(2)
            s = t.scene()
            if s == "FieldRo":
                caught = True
                break
            if s == "Battle":
                b = battle()
                if b.on and b.menu == "command":
                    if any(f.pid == sh.pid for f in b.live):
                        raise Stop(9, "the Master Ball did not catch the shiny (still in battle)")
                t.press("b", 0.3)       # "Give it a nickname?" No; messages on
            else:
                t.press("b", 0.3)       # the Pokédex entry (a new species) and its messages
        if not caught:
            raise Stop(9, "after the throw the game never came back to the field")
        self.note("caught: back in the field")
        self.shot("caught-field", small=False)
        where = self.find_in_pc(sh.pid)
        if not where:
            raise Stop(9, f"the shiny {sh.pid} is not in the party or the PC")
        if "NOT SHINY" in where and sh.pid not in DRY_ORIGINAL:
            raise Stop(9, f"found {sh.pid} but it is not shiny there: {where}")
        self.note(f"in the PC: {where}")
        out = t.send("save")
        time.sleep(10)
        if "save: saved" not in dev_log(40):
            raise Stop(9, "the game's save after the catch did not report success: " + t.first(out, "save:"))
        stamp = time.strftime("%Y%m%d-%H%M%S")
        copies = [ROOT / ".local" / "startpoints" / f"sos-shiny-{stamp}",
                  Path.home() / "Documents" / "StarsDeluxe-saves" / f"sos-shiny-{stamp}"]
        if MAC:     # a dry run's catch is not a real one: its copies stay with the run
            copies = [self.dir / f"dryrun-save-{stamp}-a", self.dir / f"dryrun-save-{stamp}-b"]
        for c in copies:
            d = c / "title" / "data" / "00000001"
            d.mkdir(parents=True, exist_ok=True)
            dev_pull_save(d / "main")
            if not file_has_shiny(d / "main", DRY_ORIGINAL.get(sh.pid, sh.pid), dry=sh.pid in DRY_ORIGINAL):
                raise Stop(9, f"the save copy {d / 'main'} doesn't hold the shiny")
        self.note("saved and copied (shiny verified in each file): " + ", ".join(map(str, copies)))
        # Restart normally and look for it again in the loaded save.
        dev_restart()
        time.sleep(3)
        where = self.find_in_pc(sh.pid)
        if not where:
            raise Stop(9, "after the restart the shiny was not found in the loaded save")
        self.note(f"after a restart the loaded save has it: {where}")
        return sh


    def find_in_pc(self, pid):
        pid = DRY_ORIGINAL.get(pid, pid)
        party = t.send("party")
        if pid in party:
            return "party"
        for box in range(1, 33):            # the box command counts from 1 (0 is box 1 too)
            out = t.send(f"box {box}")
            for line in out.splitlines():
                if f"pid {pid}" in line:
                    return f"box {box}: {line.strip()}" + ("" if "SHINY" in line else " (NOT SHINY?)")
        return None

    def summary(self):
        hrs = (time.time() - self.started) / 3600
        self.note(f"summary: {hrs:.2f} h elapsed, {hrs - self.rested / 3600:.2f} h active, {self.battles} battles, {self.turns} turns, {self.calls} calls, "
                  f"{self.allies_ko} allies knocked out, best chain {self.best_chain}, chain breaks "
                  f"{self.chain_breaks}, app restarts {self.restarts}, wrong moves {self.wrong_moves}")


def file_has_shiny(path, pid, dry=False):
    """The PK7 record with this PID in a save file, decrypted, and its shiny check."""
    import struct
    data = Path(path).read_bytes()
    want = int(pid, 16)
    pos = [[0, 1, 2, 3], [0, 1, 3, 2], [0, 2, 1, 3], [0, 3, 1, 2], [0, 2, 3, 1], [0, 3, 2, 1],
           [1, 0, 2, 3], [1, 0, 3, 2], [2, 0, 1, 3], [3, 0, 1, 2], [2, 0, 3, 1], [3, 0, 2, 1],
           [1, 2, 0, 3], [1, 3, 0, 2], [2, 1, 0, 3], [3, 1, 0, 2], [2, 3, 0, 1], [3, 2, 0, 1],
           [1, 2, 3, 0], [1, 3, 2, 0], [2, 1, 3, 0], [3, 1, 2, 0], [2, 3, 1, 0], [3, 2, 1, 0]]
    for o in range(0, len(data) - 232, 4):
        ec = struct.unpack_from("<I", data, o)[0]
        if ec == 0:
            continue
        seed, words = ec, []
        for i in range(8, 232, 2):
            seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
            words.append(struct.unpack_from("<H", data, o + i)[0] ^ (seed >> 16))
        if sum(words) & 0xFFFF != struct.unpack_from("<H", data, o + 6)[0]:
            continue
        raw = struct.pack("<%dH" % len(words), *words)
        sv = ((ec >> 13) & 31) % 24
        blocks = [raw[pos[sv][b] * 0x38:(pos[sv][b] + 1) * 0x38] for b in range(4)]
        plain = b"\0" * 8 + b"".join(blocks)
        if struct.unpack_from("<I", plain, 0x18)[0] != want:
            continue
        tid, sid = struct.unpack_from("<HH", plain, 0x0C)
        return dry or (tid ^ sid ^ (want >> 16) ^ (want & 0xFFFF)) < 16   # dry run: present is enough
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--hours", type=float, default=24.0)
    ap.add_argument("--name", default=time.strftime("hunt-%Y%m%d-%H%M"))
    args = ap.parse_args()
    h = Hunt(args.name, args.hours)
    if MAC:
        t.send("overlay host on" if os.environ.get("HUNT_MAC_HOST", "1") == "1" else "overlay host off")
    try:
        h.perf(force=True)
        while time.time() < h.end:
            h.check_app()
            if t.scene() != "Battle":
                if not h.find_battle():
                    h.note("no battle after 200 steps; checking where we are")
                    h.shot("no-battle")
                    continue
            got = h.run_battle()
            if got is not None:
                h.note(f"SHINY CAUGHT AND VERIFIED: {got}")
                h.summary()
                return 0
        h.summary()
        return 2
    except Stop as e:
        code, why = e.args
        h.note(f"STOPPED ({code}): {why}")
        if code != 9:
            h.evidence("stuck")
        h.summary()
        return code


if __name__ == "__main__":
    sys.exit(main())
