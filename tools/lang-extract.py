#!/usr/bin/env python3
"""Collect every TR("key", "English", "note") in plugin/Sources into plugin/lang/en.json.

The English and the note live next to the code that shows them (Includes/Lang.hpp); this
writes the table translators work from, sorted by key:

    { "options.title": { "text": "Options", "note": "Options screen title, max 20" }, ... }

Each argument may be several adjacent string literals ("a" "b"); C escapes are decoded and
\\xNN bytes are taken as UTF-8. A key used twice must have the same English and note.

    tools/lang-extract.py          write plugin/lang/en.json
    tools/lang-extract.py --check  exit 1 if en.json is out of date (release.sh)
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = os.path.join(ROOT, "plugin", "Sources")
OUT = os.path.join(ROOT, "plugin", "lang", "en.json")

LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def decode(body):
    out = bytearray()
    i = 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out += c.encode("utf-8")
            i += 1
            continue
        e = body[i + 1]
        i += 2
        if e == "n":
            out += b"\n"
        elif e == "t":
            out += b"\t"
        elif e == "x":
            m = re.match(r"[0-9A-Fa-f]{1,2}", body[i:])
            out.append(int(m.group(0), 16))
            i += len(m.group(0))
        elif e == "u":
            out += chr(int(body[i:i + 4], 16)).encode("utf-8")
            i += 4
        else:
            out += e.encode("utf-8")
    return out.decode("utf-8")


def literals(text, pos):
    """Adjacent string literals from pos (skipping spaces): (value, end) or (None, pos)."""
    value, found = "", False
    while True:
        m = re.compile(r'\s*').match(text, pos)
        p = m.end()
        lit = LITERAL.match(text, p)
        if not lit:
            return (value if found else None), pos
        value += decode(lit.group(1))
        found = True
        pos = lit.end()


def extract():
    table, where = {}, {}
    errors = []
    for base, _, files in os.walk(SOURCES):
        for name in sorted(files):
            if not name.endswith((".cpp", ".hpp")):
                continue
            path = os.path.join(base, name)
            with open(path, encoding="utf-8", errors="surrogateescape") as f:
                text = f.read()
            for m in re.finditer(r"\bTR\(", text):
                if text[max(0, m.start() - 8):m.start()].endswith("define "):
                    continue
                args, pos = [], m.end()
                for k in range(3):
                    v, pos = literals(text, pos)
                    if v is None:
                        break
                    args.append(v)
                    sep = re.compile(r"\s*([,)])").match(text, pos)
                    if not sep:
                        break
                    pos = sep.end()
                rel = os.path.relpath(path, ROOT)
                line = text.count("\n", 0, m.start()) + 1
                if len(args) != 3:
                    errors.append(f"{rel}:{line}: TR needs three string literals")
                    continue
                key, english, note = args
                if not re.fullmatch(r"[a-z0-9_]+(\.[a-z0-9_]+)+", key):
                    errors.append(f"{rel}:{line}: bad key {key!r} (dotted lower_case)")
                entry = {"text": english, "note": note}
                if key in table and table[key] != entry:
                    errors.append(f"{rel}:{line}: {key} differs from {where[key]}")
                table[key] = entry
                where[key] = f"{rel}:{line}"
    return dict(sorted(table.items())), errors


def main():
    table, errors = extract()
    for e in errors:
        print("lang-extract: " + e, file=sys.stderr)
    if errors:
        return 1
    text = json.dumps(table, ensure_ascii=False, indent=2) + "\n"
    if "--check" in sys.argv:
        try:
            with open(OUT, encoding="utf-8") as f:
                same = f.read() == text
        except FileNotFoundError:
            same = False
        if not same:
            print("lang-extract: plugin/lang/en.json is out of date (run tools/lang-extract.py)", file=sys.stderr)
            return 1
        return 0
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"lang-extract: {len(table)} texts -> {os.path.relpath(OUT, ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
