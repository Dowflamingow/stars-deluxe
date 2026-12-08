"""Many levels at once and several moves offered in a row (PuggyPup, beta.9; BUG-HUNT C3/A5).
Rowlet Lv. 3 with a Lucky Egg leads on route4-grass, switches out, the second Pokemon wins:
about nine levels and three moves (Growl, Peck, Astonish). Usage: hunt_multilevel.py [skip|learn]."""
import sys, time
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import hunt_after as h
mode = sys.argv[1] if len(sys.argv) > 1 else "skip"
shots = h.Shots("multilevel-" + mode)
h.sh("zsh", str(h.ROOT / ".local/loadsave.sh"), "route4-grass", timeout=200)
for c in ("partyedit 1 722 3 57 Rowlet 65", "partyitem 1 231", "partymoves 1 33 670 10 1"):
    print(h.send(c).strip().splitlines()[-1][:110])
if not h.encounter("multilevel"): sys.exit(1)
seen = []; learned = 0; switched = False
for i in range(120):
    s = h.scene()
    ui = h.send("battleui")
    st = h.send("ctl state").strip().splitlines()[0]
    key = (s, st[:120], "move-learn: page" in ui)
    if not seen or seen[-1] != key:
        seen.append(key); print(i, s, "|", st[30:150], flush=True); shots.take(s.split(":")[0])
    if s == "FieldRo": break
    if "menu command" in h.send("battle"):
        if not switched:
            switched = True
            h.send("action battle-pokemon"); time.sleep(2); shots.take("pokemon")
            h.press("down", 0.8); h.press("a", 1.2); shots.take("switch"); h.press("a", 1.0)
            print("   switch:", [l for l in h.sh("python3", str(h.ROOT / "tools/psd.py"), "log", "200").splitlines() if "battle-ui: page" in l][-3:])
        else:
            h.send("action battle-fight"); time.sleep(1.5); h.press("a", 0.6)
    elif "move-learn: page choose" in ui:
        shots.take("learn-choose")
        if mode == "learn" and learned == 0:
            learned += 1
            h.press("a", 1.0); shots.take("learn-confirm"); h.press("a", 1.0)
        else:
            h.press("b", 0.6); shots.take("learn-dont"); h.press("a", 0.8); h.press("a", 0.8)
    else:
        h.press("a", 0.2)
    time.sleep(0.8)
print(h.send("party").splitlines()[1][:140])
log = h.sh("python3", str(h.ROOT / "tools/psd.py"), "log", "3000")
for l in log.splitlines():
    if "move-learn" in l and ("learn" in l.split("move-learn")[1][:40]) or "level card" in l or "battle-ui: level" in l:
        print("  ", l[:140])
