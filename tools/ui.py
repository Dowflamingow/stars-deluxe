#!/usr/bin/env python3
"""Tiny Android UI helper over adb (uiautomator): list visible texts, or tap a node by text.

  ui.py list                 print text / content-desc of visible nodes with their centres
  ui.py tap "Get started"    tap the first node whose text or description contains the string
"""
import re, subprocess, sys
S = "af4731df"
def adb(*a): return subprocess.run(["adb", "-s", S, *a], capture_output=True, text=True).stdout
def nodes():
    adb("shell", "uiautomator", "dump", "/sdcard/window_dump.xml")
    xml = adb("shell", "cat", "/sdcard/window_dump.xml")
    out = []
    for m in re.finditer(r'<node [^>]*?>', xml):
        n = m.group(0)
        t = re.search(r' text="([^"]*)"', n); d = re.search(r'content-desc="([^"]*)"', n)
        b = re.search(r'bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', n)
        label = (t.group(1) if t else "") or (d.group(1) if d else "")
        if label and b:
            x1, y1, x2, y2 = map(int, b.groups()); out.append((label, (x1 + x2) // 2, (y1 + y2) // 2))
    return out
if __name__ == "__main__":
    if sys.argv[1] == "list":
        for l, x, y in nodes(): print(f"{x:5d} {y:5d}  {l[:70]}")
    else:
        for l, x, y in nodes():
            if sys.argv[2].lower() in l.lower():
                adb("shell", "input", "tap", str(x), str(y)); print("tapped", l[:50], x, y); break
        else: sys.exit("not found: " + sys.argv[2])
