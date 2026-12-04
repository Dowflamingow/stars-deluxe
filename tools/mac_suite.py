#!/usr/bin/env python3
"""mac_suite.py [--cycles N] [--log FILE]: tools/thor_suite.py's regression cycle against the Mac's
desktop instance (tools/psd.py), for when the Thor is busy (an SOS hunt). Every Thor or adb call is
rerouted to the Mac (send, log, shot, restart) or answered as "unknown" (battery, memory), so this
can never touch the Thor. The plugin is told the host draws ("overlay host on"), so the same code
paths as on the Thor record their display lists. Stock desktop Azahar shows nothing for them;
the self-built one with the patch's Qt overlay (emulator/README.md, "Desktop (macOS) build") draws
them like the Thor: boot with AZAHAR_BIN pointing at it.

Start it with the Mac instance booted in the field (tools/boot.sh, a start point in tall grass:
.local/startpoints/route4-grass or postgame).
"""
import argparse
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import thor_suite as t  # noqa: E402

ROOT = t.ROOT
_real_sh = t.sh


def psd(*args, timeout=60):
    return _real_sh("python3", str(ROOT / "tools" / "psd.py"), *args, timeout=timeout)


def mac_sh(*args, timeout=60):
    if args and args[0] == t.THOR:
        cmd = args[1] if len(args) > 1 else ""
        if cmd == "send":
            return psd("send", *args[2:], timeout=timeout)
        if cmd == "log":
            return psd("log", *(args[2:] or ("20",)))
        if cmd == "shot":
            return psd("shot", *args[2:])
        if cmd == "start":
            out = _real_sh(str(ROOT / "tools" / "boot.sh"), timeout=120)
            psd("send", "overlay host on")
            return out
        if cmd == "stop":
            subprocess.run(["pkill", "-9", "-f", "azahar-mac[^/]*/.*/MacOS/azahar"])
            return ""
        raise RuntimeError(f"mac_suite: unsupported Thor call {args[:3]}")
    if args and args[0] == "adb":
        return ""                       # battery, memory, pulls: unknown on the Mac
    return _real_sh(*args, timeout=timeout)


t.sh = mac_sh
t.send = lambda *cmds: psd("send", *cmds).replace("\r", "")
t.alive = lambda: subprocess.run(["pgrep", "-f", "azahar-mac[^/]*/.*/MacOS/azahar"], capture_output=True).returncode == 0
t.battery = lambda: None


def _perf(self):
    """The Mac runs unthrottled (~145 fps): the rate is reported, not checked against 30."""
    import time
    a, t0 = t.frames(), time.time()
    time.sleep(10)
    b, t1 = t.frames(), time.time()
    self.note(f"info frame rate {(b - a) / (t1 - t0):.1f} fps (Mac, unthrottled; not a check)")


t.Run.perf = _perf


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cycles", type=int, default=2)
    ap.add_argument("--log", default=str(ROOT / ".local" / "mac-suite.log"))
    args = ap.parse_args()
    t.send("overlay host on")
    run = t.Run(args.log)
    for n in range(1, args.cycles + 1):
        run.cycle(n)
    run.note(f"=== {args.cycles} cycle(s): {run.passed} passed, {run.failed} failed ===")
    return 0 if run.failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
