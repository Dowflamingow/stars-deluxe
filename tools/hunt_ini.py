#!/usr/bin/env python3
"""hunt_ini.py [--make-fixtures]: boot the current plugin on the Mac instance with the settings
files older releases wrote (tools/fixtures/ini/*.ini) and with the ways players edit them
(Windows Notepad's CRLF and byte-order mark, an empty file, a typo), and flag every case whose
settings come out different from a fresh install or that logs a settings warning.

--make-fixtures first boots each old plugin in dist/ with no settings file and keeps the file it
writes (beta.1's default is also beta.2's: Settings.cpp did not change between them).

Uses the Mac instance only (tools/boot.sh, the self-built emulator). The instance's own
usum-onescreen.ini and plugin are put back at the end. Output: a report on stdout,
exit 1 if anything was flagged. Each boot takes ~30 s.
"""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SD = ROOT / ".local/desktop/data/azahar-emu/sdmc"
INI, LOG = SD / "usum-onescreen.ini", SD / "usum-onescreen.log"
PLUG = SD / "luma/plugins/00040000001B5000/usum-onescreen.3gx"
CURRENT = ROOT / "plugin/usum-onescreen.3gx"
FIX = ROOT / "tools/fixtures/ini"
# Lines an old file is meant to log (beta.4-6's default Rotom, migrated once).
EXPECTED = {"settings: the old default Rotom (vector) is now the game's art (rotom_style = game)"}
OLD = ["beta.1", "beta.4", "beta.6", "beta.8", "beta.9"]
os.environ.setdefault("AZAHAR_BIN", str(ROOT / ".local/azahar-mac-build/bin/Release/azahar.app/Contents/MacOS/azahar"))


def boot(plugin, ini_bytes):
    """Boot with this plugin and settings file (None: no file). Returns (log lines, ini after)."""
    shutil.copy(plugin, PLUG)
    if ini_bytes is None:
        INI.unlink(missing_ok=True)
    else:
        INI.write_bytes(ini_bytes)
    subprocess.run([str(ROOT / "tools/boot.sh")], capture_output=True, timeout=150)
    for _ in range(30):                     # the settings block follows the hooks line
        lines = LOG.read_text(errors="replace").splitlines()
        if any(l.startswith("scenes:") for l in lines):
            break
        time.sleep(1)
    time.sleep(2)
    lines = LOG.read_text(errors="replace").splitlines()
    return lines, INI.read_bytes() if INI.exists() else None


def settings_of(lines):
    """The 'settings: panel_key ...' block (to its 'scenes:' line) and any other settings lines."""
    block, other, inside = [], [], False
    for l in lines:
        if l.startswith("settings: panel_key"):
            inside, block = True, [l]
            continue
        if inside:
            block.append(l)
            inside = not l.startswith("scenes:")
            continue
        if l.startswith("settings: "):
            other.append(l)
    return block, other


def variants(text):
    """Ways a player's file can differ from what the plugin wrote."""
    crlf = text.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
    yield "crlf", crlf
    yield "bom-crlf", b"\xef\xbb\xbf" + crlf
    yield "no-final-newline", text.rstrip(b"\r\n")
    yield "spaces-tabs", b"\n".join(l.replace(b" = ", b"\t=  ") if b" = " in l else l for l in text.split(b"\n"))
    yield "uppercase-values", b"\n".join(l.replace(b"= on", b"= On").replace(b"= off", b"= OFF") for l in text.split(b"\n"))
    yield "empty", b""


def make_fixtures():
    FIX.mkdir(parents=True, exist_ok=True)
    for v in OLD:
        plugin = ROOT / f"dist/release-0.1.0-{v}/usum-onescreen-0.1.0-{v}.3gx"
        if not plugin.exists():
            print(f"  {v}: no plugin at {plugin}")
            continue
        _, ini = boot(plugin, None)
        if ini:
            (FIX / f"{v}.ini").write_bytes(ini)
            print(f"  {v}: {len(ini)} bytes")
        else:
            print(f"  {v}: wrote no settings file")


def main():
    saved_ini = INI.read_bytes() if INI.exists() else None
    saved_plug = PLUG.read_bytes() if PLUG.exists() else None
    flagged = 0
    try:
        if "--make-fixtures" in sys.argv:
            print("fixtures:")
            make_fixtures()
        lines, fresh = boot(CURRENT, None)
        base, base_other = settings_of(lines)
        print(f"fresh install: {len(base)} settings lines, {len(fresh or b'')} byte file")
        if not base:
            print("  FLAG: no settings block in the log")
            return 1
        cases = [(p.stem, p.read_bytes()) for p in sorted(FIX.glob("*.ini"))]
        cases += [(f"current/{name}", data) for name, data in variants(fresh)]
        for name, data in cases:
            lines, after = boot(CURRENT, data)
            block, other = settings_of(lines)
            problems = []
            if "hooks: all ok" not in "\n".join(lines):
                problems.append("plugin did not report hooks ok")
            problems += [f"block: {b!r} (fresh: {a!r})" for a, b in zip(base, block) if a != b]
            if len(block) != len(base):
                problems.append(f"block has {len(block)} lines, fresh {len(base)}")
            problems += [f"log: {l}" for l in other if l not in base_other and l not in EXPECTED]
            print(f"{'FLAG' if problems else 'ok  '} {name}")
            for p in problems:
                print(f"       {p}")
            if after != data and data:
                print(f"       (the plugin rewrote the file: {len(data)} -> {len(after or b'')} bytes)")
            flagged += bool(problems)
    finally:
        if saved_ini is None:
            INI.unlink(missing_ok=True)
        else:
            INI.write_bytes(saved_ini)
        if saved_plug is not None:
            PLUG.write_bytes(saved_plug)
        subprocess.run(["pkill", "-9", "-f", "azahar-mac[^/]*/.*/MacOS/azahar"])
    print(f"=== {flagged} case(s) flagged")
    return 1 if flagged else 0


if __name__ == "__main__":
    sys.exit(main())
