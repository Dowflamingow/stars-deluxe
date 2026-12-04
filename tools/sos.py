#!/usr/bin/env python3
"""sos.py: in a wild battle's command menu, use an Adrenaline Orb, then pass turns with X items
(from the HD battle Bag) until an ally answers the call (a second foe plate). Each item is
chosen by its ID, with the cursor read back from the plugin before A is pressed, so a wrong
item (a Poké Doll ends the battle) is never used. Screenshots go to .local/shots/sos-*.png.
"""
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import thor_suite as t  # noqa: E402

ORB, X_SPDEF, X_SPATK = 846, 62, 61


def bag_state():
    b = t.first(t.send("battle"), "battle:")
    m = re.search(r"menu (\w+)", b)
    c = re.search(r"cursor (\d+) of (\d+)", b)
    p = re.search(r"pocket (\d+)", b)
    items = [int(x) for x in re.findall(r"(\d+) x\d+", (re.search(r"\[([^\]]*)\]", b) or [None, ""])[1])]
    return (m.group(1) if m else "", int(c.group(1)) if c else -1, int(p.group(1)) if p else -1, items)


NAMES = {ORB: "Adrenaline Orb", X_SPDEF: "X Sp. Def", X_SPATK: "X Sp. Atk"}


def hd_cursor():
    """The HD battle Bag's own cursor and the item under it, from its newest log line."""
    lines = [l for l in t.sh(t.THOR, "log", "80").splitlines()
             if l.startswith("battle-ui: page bag") and "busy" not in l]
    m = re.search(r"cursor (\d+) of \d+ \((.+?) x\d+\)", lines[-1]) if lines else None
    return (int(m.group(1)), m.group(2)) if m else (-1, "")


def wait_command(seconds=40):
    end = time.time() + seconds
    while time.time() < end:
        if t.scene() == "FieldRo":
            return False
        if "menu command" in t.send("battle"):
            time.sleep(1.5)                    # settle: the command bar takes input after it shows
            if "menu command" in t.send("battle"):
                return True
        time.sleep(1.5)
    return False


def hd_pocket():
    lines = [l for l in t.sh(t.THOR, "log", "80").splitlines()
             if l.startswith("battle-ui: page bag") and "busy" not in l]
    m = re.search(r"page bag, ([^,]+),", lines[-1]) if lines else None
    return m.group(1) if m else ""


def use(item):
    """Bag, the Battle Items pocket, `item` by name (read back from the HD Bag), A, Use."""
    name = NAMES[item]
    t.press("right", 0.8)                     # Bag on the diamond
    t.press("a", 3.0)
    if "menu command" in t.send("battle"):    # the press came too early: once more
        t.press("right", 0.8)
        t.press("a", 3.0)
    items = []
    for _ in range(12):                        # the game's pocket 4: Battle Items
        menu, cur, pocket, items = bag_state()
        if menu == "bag" and pocket == 4:
            break
        if menu != "bag":                      # not open yet (a message, the transition)
            time.sleep(1.0)
            continue
        t.press("r", 2.0)
    if pocket != 4 or item not in items:
        print(f"no {name} in Battle Items (pocket {pocket})")
        t.press("b", 1.5)
        return False
    time.sleep(1.0)                            # the HD list has switched to it (cursor 0)
    for _ in range(items.index(item)):
        t.press("down", 0.7)
    time.sleep(1.2)
    if hd_cursor()[1] != name:
        print(f"{name} not reached (cursor on {hd_cursor()[1]}): not using anything")
        t.press("b", 1.5)
        return False
    t.press("a", 2.5)                          # its page
    t.press("a", 3.0)                          # Use
    return True


def plates():
    o = t.first(t.send("overlay"), "overlay:")
    return re.findall(r"\[\d+: (\d+,\d+)", o)


def main():
    if not wait_command():
        print("not in a battle's command menu")
        return 1
    if not use(ORB):
        return 3
    for turn in range(1, 11):
        if not wait_command():
            print(f"battle over at turn {turn}")
            return 1
        p = plates()
        print(f"turn {turn}: {' '.join(p)}")
        if "216,58" in p:
            print("SOS")
            t.sh(t.THOR, "shot", "sos-ally")
            return 0
        if not use(X_SPDEF if turn % 2 else X_SPATK):
            return 3
    return 2


if __name__ == "__main__":
    sys.exit(main())
