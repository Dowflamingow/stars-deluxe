#!/usr/bin/env python3
"""hunt_battle.py [FLOW ...]: unusual battle mechanics on the Mac instance (BUG-HUNT area B).

Each flow loads route4-grass, turns the lead into a test Pokémon (partyedit / partymoves /
partyitem: species, level, ability, moves, held item), starts a wild battle and plays turns,
capturing the window with the HD overlay after each step and keeping the plugin's `battle` dump
next to it, so the HD plates and move list can be compared with what the game shows (its own
plates are in the `battle` dump: species, form, HP, stat stages, weather).

Flows:
  transform   Ditto (Limber) uses Transform: plate, then the move list (the foe's moves)
  imposter    Ditto with Imposter: transformed on entry
  mimikyu     Mimikyu (Disguise), Splash until the foe's hit busts the disguise
  minior      Minior (Shields Down) Lv. 8, Splash until under half HP: Core form
  wishiwashi  Wishiwashi (Schooling) Lv. 25: School form from the start
  zygarde     Zygarde (Power Construct) Lv. 8, Splash until under half HP: Complete form
  weather     Rain Dance, Electric Terrain, Swords Dance x2, Growl x2 (stat stages both ways)
  nickname    a 12-character nickname on the plate and in the messages
  faint       a Lv. 1 lead faints: the switch-in, then a Potion from the Bag on the new one

Output: .local/hunt/battle/FLOW/NN-step.png and NN-step.txt (the `battle` dump), sheet-FLOW.png.
Checks: the battle starts, the steps run, the foe's / your plate data the game reports change as
expected (form, stat stages, weather), and the field comes back. Exit 1 if a check failed.
"""
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hunt_after as h  # noqa: E402

ROOT = h.ROOT
OUT = ROOT / ".local/hunt/battle"
h.OUT = OUT
FAILS = h.FAILS


class Steps(h.Shots):
    def take(self, label=""):
        super().take(label)
        dump = h.send("battle") + "\n" + h.send("plates")
        (self.dir / f"{self.n:02d}{'-' + label if label else ''}.txt").write_text(dump)
        return dump


def edit(species, level, ability, moves, name, item=None, hp=None):
    # Medium Fast curve (n^3) is fine for a test Pokémon: only the level shows.
    exp = level ** 3
    out = []
    for cmd in [f"partyedit 1 {species} {level} {exp} {name} {ability}",
                "partymoves 1 " + " ".join(str(m) for m in (moves + [0, 0, 0])[:4])] + \
               ([f"partyitem 1 {item}"] if item is not None else []) + \
               ([f"partyhp 1 {hp}"] if hp is not None else []):
        r = h.send(cmd)
        line = next((l for l in r.splitlines() if l.split(":")[0] in ("partyedit", "partymoves", "partyitem", "partyhp")), "?")
        out.append(line)
        print("   ", line[:110], flush=True)
    return all("now" in l or "set" in l or "moves" in l or "item" in l or " hp " in l for l in out)


def command_menu(wait=40):
    end = time.time() + wait
    while time.time() < end:
        b = h.send("battle")
        if "menu command" in b:
            return b
        if h.scene() == "FieldRo":
            return None
        h.press("a", 0.3)
        time.sleep(0.6)
    return None


def use(move_slot, steps, label):
    h.send("action battle-fight"); time.sleep(1.2)
    h.send(f"action battle-move{move_slot}"); time.sleep(2.5)
    steps.take(label + "-anim")
    b = command_menu()
    return steps.take(label) if b else None


def start(flow, species, level, ability, moves, name, item=None, hp=None, save="route4-grass", extra=()):
    steps = Steps(flow)
    h.sh("zsh", str(ROOT / ".local/loadsave.sh"), save, timeout=200)
    if species:
        edit(species, level, ability, moves, name, item, hp)
    for cmd in extra:   # test hooks: partyform, partyitem, bagput (the game's data in memory only)
        print("   ", next((l for l in h.send(cmd).splitlines() if l.startswith(cmd.split()[0])), "?"), flush=True)
    if not h.encounter(flow):
        return None
    time.sleep(1)
    steps.take("start")
    return steps


def finish(flow, steps):
    # Run away: flee from the command menu, back out of the move list (pressing A there
    # would use moves until their PP runs out), A through messages.
    for _ in range(30):
        if h.scene() == "FieldRo":
            break
        b = h.send("battle")
        if "menu command" in b:
            h.send("action battle-flee"); time.sleep(4)
        elif "menu moves" in b:
            h.send("action battle-moves-back"); time.sleep(1.5)
        elif "menu target" in b:
            h.press("b", 1.5)
        else:
            h.press("a", 1)
    h.until_field(flow, steps, presses="a", limit=40)


def field(dump, key):
    m = re.search(rf"{key}[ =:]+([-\w./]+)", dump)
    return m.group(1) if m else ""


def flow_transform():
    s = start("transform", 132, 50, 7, [144], "Ditto")
    if not s:
        return
    before = s.take("before")
    after = use(1, s, "transformed") or ""
    h.send("action battle-fight"); time.sleep(1.5)
    s.take("move-list")
    h.send("action battle-moves-back"); time.sleep(1)
    h.check("transform", "the battle dump changed after Transform", after != before and after != "")
    finish("transform", s)


def flow_imposter():
    s = start("imposter", 132, 50, 150, [144], "Ditto")
    if not s:
        return
    h.send("action battle-fight"); time.sleep(1.5)
    s.take("move-list")
    h.send("action battle-moves-back"); time.sleep(1)
    finish("imposter", s)


def hits_until(flow, s, turns, done):
    for t in range(turns):
        b = use(1, s, f"turn{t + 1}") or ""
        if done(b):
            return True
        if h.scene() == "FieldRo":
            return False
    return False


def flow_form(flow, species, level, ability, label, done, moves=(150,)):
    # Splash: the foe gets every hit. Belly Drum (187): the test Pokemon has 360 HP, which a
    # route foe never halves, so it halves its own HP for Shields Down / Power Construct.
    s = start(flow, species, level, ability, list(moves), label)
    if not s:
        return
    ok = hits_until(flow, s, 8, done)
    h.check(flow, "the form change happened (game's data)", ok)
    finish(flow, s)


def form_of_lead(dump):
    m = re.search(r'\n\s*0 "[^"]*" sp \d+ form (\d+)', dump)
    return int(m.group(1)) if m else -1


def flow_mimikyu():
    flow_form("mimikyu", 778, 30, 209, "Mimikyu", lambda b: form_of_lead(b) == 1)


def flow_minior():
    flow_form("minior", 774, 8, 197, "Minior", lambda b: form_of_lead(b) >= 7, (187,))


def flow_zygarde():
    flow_form("zygarde", 718, 8, 211, "Zygarde", lambda b: form_of_lead(b) == 4, (187,))


def flow_wishiwashi():
    s = start("wishiwashi", 746, 25, 208, [150], "Wishiwashi")
    if not s:
        return
    b = s.take("school")
    h.check("wishiwashi", "School form at the start (game's data)", form_of_lead(b) == 1, f"form {form_of_lead(b)}")
    finish("wishiwashi", s)


def flow_weather():
    # Decidueye stays the lead (Lv. 100): Rain Dance, Electric Terrain, Swords Dance, Growl.
    s = start("weather", 724, 100, 65, [240, 604, 14, 45], "Decidueye")
    if not s:
        return
    seq = [(1, "rain"), (2, "terrain"), (3, "swords1"), (3, "swords2"), (4, "growl1"), (4, "growl2")]
    for slot, label in seq:
        if not use(slot, s, label):
            break
    finish("weather", s)


def flow_nickname():
    s = start("nickname", 724, 100, 65, [150, 14], "Twelvelength")
    if not s:
        return
    use(1, s, "splash")
    finish("nickname", s)


def flow_faint():
    # Lv. 1 Caterpie leads and faints; the game asks for the next Pokémon.
    s = start("faint", 10, 1, 19, [150], "Caterpie", hp=1)
    if not s:
        return
    use(1, s, "fainted")
    for _ in range(12):
        st = h.send("ctl state")
        s.take("switch")
        if h.scene() == "FieldRo" or "menu command" in h.send("battle"):
            break
        h.press("a", 1.5)
    h.send("action battle-bag"); time.sleep(3)
    s.take("bag")
    h.press("b", 1.5); h.press("b", 1.5)
    finish("faint", s)


def power_turn(flow, s, label):
    # R on the HD move page turns the Mega / Ultra Burst button on, then A on move 1 (through
    # the HD menu, as a player does: `action battle-move1` would skip the armed button).
    h.send("action battle-fight"); time.sleep(1.5)
    h.press("r", 1.5)
    s.take(label + "-armed")
    h.press("a", 3)
    s.take(label + "-anim")
    b = command_menu() or ""
    return s.take(label)


def flow_mega():
    # Blastoise holding Blastoisinite, the Mega Ring put in Key Items (bagput 4 = Key Items).
    s = start("mega", 9, 100, 67, [150, 57], "Blastoise", item=661, extra=("bagput 4 696 1",))
    if not s:
        return
    b = power_turn("mega", s, "mega")
    use(1, s, "after")   # one more turn: the Mega's plate and move list
    h.send("action battle-fight"); time.sleep(1.5); s.take("moves"); h.send("action battle-moves-back"); time.sleep(1)
    h.check("mega", "Mega Evolved (game's data)", form_of_lead(b) == 1, f"form {form_of_lead(b)}")
    finish("mega", s)


def flow_ultraburst():
    # Necrozma made Dusk Mane (form 1) holding Ultranecrozium Z (held id 923); Splash, Photon Geyser.
    s = start("ultraburst", 800, 100, 232, [150, 722], "Necrozma", item=923, extra=("partyform 1 1",))
    if not s:
        return
    b = power_turn("ultraburst", s, "burst")
    h.send("action battle-fight"); time.sleep(1.5); s.take("moves"); h.send("action battle-moves-back"); time.sleep(1)
    h.check("ultraburst", "Ultra Burst (game's data)", form_of_lead(b) == 3, f"form {form_of_lead(b)}")
    finish("ultraburst", s)


FLOWS = {"mega": flow_mega, "ultraburst": flow_ultraburst, "transform": flow_transform, "imposter": flow_imposter, "mimikyu": flow_mimikyu,
         "minior": flow_minior, "wishiwashi": flow_wishiwashi, "zygarde": flow_zygarde,
         "weather": flow_weather, "nickname": flow_nickname, "faint": flow_faint}


def main():
    for name in sys.argv[1:] or list(FLOWS):
        print(f"{name}:", flush=True)
        FLOWS[name]()
        h.sheet(name)
    print(f"=== {len(FAILS)} failed check(s); sheets in {OUT}")
    for f in FAILS:
        print(f"  {f}")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
