"""Write the French menu table (Includes/UI/TextFr.inc) from a translation sheet.

Usage: py -3 -I tools/tr_import.py <sheet.csv> [out.inc]

The sheet is a ';'-separated CSV (UTF-8, Excel's BOM allowed) whose first two
columns are the English text, exactly as the plugin draws it, and its French
translation; a first row naming the columns is skipped. Rows with no French, or
French equal to the English, are left out. "\\n" in a cell is a line break.
UI/Text.cpp looks entries up by binary search, so they are written sorted by
the English text's UTF-8 bytes (strcmp order).
"""
import csv
import sys
from pathlib import Path

DEFAULT_OUT = Path(__file__).resolve().parents[1] / "Includes" / "UI" / "TextFr.inc"


def c_string(s):
    s = s.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t").replace("\r", "")
    return '"' + s.replace("\\\\n", "\\n").replace("\n", "\\n") + '"'


def read_sheet(path):
    with open(path, encoding="utf-8-sig", newline="") as f:
        rows = list(csv.reader(f, delimiter=";"))
    if rows and rows[0] and rows[0][0].strip().lower() in ("anglais", "english"):
        rows = rows[1:]
    table = {}
    for n, row in enumerate(rows, 2):
        if len(row) < 2 or not row[0] or not row[1].strip() or row[1] == row[0]:
            continue
        if row[0] in table and table[row[0]] != row[1]:
            sys.exit(f"{path}:{n}: '{row[0]}' has two translations")
        table[row[0]] = row[1]
    return table


def main(argv):
    if not argv:
        sys.exit(__doc__)
    out = Path(argv[1]) if len(argv) > 1 else DEFAULT_OUT
    table = read_sheet(argv[0])
    lines = ["// French menu text for UI/Text.cpp, sorted by the English text (strcmp order).",
             "// Written by tools/tr_import.py from the translation sheet: edit the sheet, then rerun it."]
    for en in sorted(table, key=lambda s: s.encode("utf-8")):
        lines.append(f"{{ {c_string(en)}, {c_string(table[en])} }},")
    out.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{out}: {len(table)} entries")


if __name__ == "__main__":
    main(sys.argv[1:])
