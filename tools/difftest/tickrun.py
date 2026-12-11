#!/usr/bin/env python3
"""Run a command (the original under Wine) and publish the engine's tick counter.

    tickrun.py TICKFILE CWD -- CMD ARGS...

The original's game object is static at 0x482df4 and its frame counter (+0xa0a4, 0x48ce98) is bumped once per
33 ms logic tick (0x41e4f0 step 8), so it is the engine's own clock. Wine runs ShadowFlare.exe as a process of
its own (a child of the wineserver, not of ours), so reading /proc/PID/mem needs CAP_SYS_PTRACE: run the whole
thing under `unshare -Ur` (a user namespace of our own; yama ptrace_scope 1 only allows ancestors otherwise).
Every change of the counter is written to TICKFILE as `%010d\\n` (one pwrite, so a shell `read` never sees half
of it); -000000001 means "not readable (yet)". Nothing is ever written to the game's memory. Exits when the
game process is gone.
"""
import os
import struct
import subprocess
import sys
import time

TICK_ADDR = 0x48CE98


def find_game():
    """The pid of OUR ShadowFlare.exe, by name and by our WINEPREFIX (another run may be going on)."""
    want = ("WINEPREFIX=" + os.environ.get("WINEPREFIX", "")).encode()
    for d in os.listdir("/proc"):
        if not d.isdigit():
            continue
        try:
            if open("/proc/%s/comm" % d).read().strip() != "ShadowFlare.exe":
                continue
            if want in open("/proc/%s/environ" % d, "rb").read().split(b"\0"):
                return int(d)
        except OSError:
            pass
    return None


def main():
    if len(sys.argv) < 5 or sys.argv[3] != "--":
        sys.exit(__doc__)
    tickfile, cwd, cmd = sys.argv[1], sys.argv[2], sys.argv[4:]
    subprocess.Popen(cmd, cwd=cwd)
    fd = os.open(tickfile, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o644)
    os.pwrite(fd, b"-000000001\n", 0)
    mem, gp, last = None, None, None
    t_start = time.time()
    while (gp is None and time.time() - t_start < 120) or (gp is not None and os.path.exists("/proc/%d" % gp)):
        if mem is None:
            gp = find_game()
            try:
                mem = open("/proc/%d/mem" % gp, "rb", buffering=0) if gp else None
            except OSError as e:
                print("tickrun: cannot open the memory of pid %d: %s" % (gp, e), file=sys.stderr, flush=True)
                mem, gp = None, None
                time.sleep(1)
                continue
            if mem is None:
                time.sleep(0.2)
                continue
            print("tickrun: game pid %d" % gp, file=sys.stderr, flush=True)
        try:
            mem.seek(TICK_ADDR)
            v = struct.unpack("<i", mem.read(4))[0]
        except (OSError, ValueError, struct.error):
            time.sleep(0.01)  # not mapped yet
            continue
        if v != last:
            os.pwrite(fd, b"%010d\n" % v, 0)
            last = v
        time.sleep(0.0005)


if __name__ == "__main__":
    main()
