#!/usr/bin/env python3
"""logscan.py LOG [LOG...]: flag the lines in a tester's usum-onescreen.log (or .prev.log) that
point at a problem, so a report can be triaged without reading the whole log.

Prints, per file: the game and plugin lines from the top, the settings in use, any settings-file
warnings, then every flagged line (with its line number and how often it repeats), and the last
lines of the log (what was happening when the game closed or the log was copied).
Exit code: 0 nothing flagged, 1 something flagged, 2 a file could not be read.

Patterns come from the plugin's own messages (grep plugin/Sources for the words below). Test
harness lines ("cmd: ...", the status dumps that follow a command) are not flagged.
"""
import re
import sys
from collections import OrderedDict

# Worst first: the category decides the order of the report.
PATTERNS = [
    ("hooks", r"hooks: FAILED|unsupported game|other game version"),
    ("memory", r"NO MEMORY|no memory|out of memory|largest \d{1,3} KB\b"),
    ("save", r"langselect: the game shows a save-data error|save: .*(fail|can't|error)"),
    ("failed", r"\bFAILED\b|\bfailed\b|gave up [1-9]|giving up"),
    ("timeout", r"timed out|timeout"),
    ("missing", r"not found|can't (read|open|write)|missing|not loaded|fallback look|drawn icons"),
    ("language", r"language byte \d+ not 0-9"),
    ("settings", r"^settings: usum-onescreen\.ini |^settings: can't"),
    ("stuck", r"\bstuck\b|steps aside \(L\+R panel\)|too many steps"),
    ("invalid", r"\binvalid\b|mismatch"),
]
IGNORE = [
    r"^cmd: ",                      # harness commands (also "cmd: unknown ...": a harness typo)
    r"^(auto|panel|cursor|buttons|ctl-state): ",   # status dumps after a command
    r"^  \d+ t\d+ ",                # padlog rows
    r"gave up 0\b",                 # layergpu counters
    r"fallbacks 0 ",
    r"\binvalid 0\b",                # ride-pager counters
    r"mismatch: slow 0 frames \(longest 0\), fast 0 ",   # fps60 status with no mismatch
    r"Power tap failed; choose again",   # a player message, shown when it happens
    r"stays in the battle if it can't run",
    r"\(the default: native top-screen menus come first, the panel is a fallback\)",
    r"ProtectMemory fallback; permissions restored",   # worked on the second way
]
PAT = [(name, re.compile(rx)) for name, rx in PATTERNS]
IGN = [re.compile(rx) for rx in IGNORE]


def scan(path):
    try:
        lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
    except OSError as e:
        print(f"== {path}: can't read ({e})")
        return 2
    print(f"== {path}: {len(lines)} lines")
    for line in lines[:1]:
        print(f"  game:     {line}")
    for line in lines:
        if line.startswith("settings: panel_key"):
            print(f"  settings: {line[10:]}")
            break
    flagged = OrderedDict()             # (category, text) -> [first line number, count]
    for n, line in enumerate(lines, 1):
        text = line.strip()
        if not text or any(rx.search(text) for rx in IGN):
            continue
        for name, rx in PAT:
            if rx.search(text):
                key = (name, re.sub(r"\b\d+\b", "#", text))   # repeats differ only in numbers
                if key in flagged:
                    flagged[key][1] += 1
                else:
                    flagged[key] = [n, 1, text]
                break
    order = {name: i for i, (name, _) in enumerate(PATTERNS)}
    if flagged:
        print(f"  flagged:  {len(flagged)} distinct line(s)")
        for (name, _), (n, count, text) in sorted(flagged.items(), key=lambda kv: (order[kv[0][0]], kv[1][0])):
            times = f" (x{count})" if count > 1 else ""
            print(f"    [{name}] line {n}{times}: {text[:200]}")
    else:
        print("  flagged:  nothing")
    tail = [l for l in lines if l.strip()][-8:]
    print("  last lines:")
    for line in tail:
        print(f"    {line[:200]}")
    return 1 if flagged else 0


def main(argv):
    if len(argv) < 2:
        print(__doc__.strip())
        return 2
    return max(scan(p) for p in argv[1:])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
