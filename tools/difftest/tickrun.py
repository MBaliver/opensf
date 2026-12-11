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


LCG_MAX = 3_000_000   # how many draws from seed 1 the rng probe can count


def lcg_table():
    """state -> number of draws, for the MSVC rand() from seed 1 (state = state * 0x343fd + 0x269ec3, mod 2^32)."""
    import numpy as np
    cache = os.path.join(os.environ.get("TMPDIR", "/tmp"), "sf_lcg_%d.npy" % LCG_MAX)
    try:
        return np.load(cache)
    except OSError:
        pass
    st = np.zeros(LCG_MAX + 1, dtype=np.uint32)
    x = 1
    for k in range(LCG_MAX + 1):
        st[k] = x
        x = (x * 0x343FD + 0x269EC3) & 0xFFFFFFFF
    try:
        np.save(cache, st)
    except OSError:
        pass
    return st


def find_holdrand(pid, mem, st):
    """The address of the logic thread's holdrand: CRT per-thread data is {tid, thandle, terrno, tdoserrno, fpds,
    holdrand, ...} (holdrand at +0x14), holdrand is `1 + k draws` of the LCG, and the thread is the one that ticks.
    Scans the process' read-write mappings for aligned dwords that are a state of the first LCG_MAX draws and sit
    at +0x14 of a block whose first dword (the thread id) is small. Returns [(addr, draws)]."""
    import numpy as np
    order = np.argsort(st)
    sst = st[order]
    hits = []
    for ln in open("/proc/%d/maps" % pid):
        f = ln.split()
        if not f[1].startswith("rw") or f[1][3] == "s" or (len(f) > 5 and f[5].startswith("/dev")):
            continue
        a, b = (int(x, 16) for x in f[0].split("-"))
        if b - a > 0x4000000 or a >= 0x100000000:
            continue
        try:
            mem.seek(a)
            buf = mem.read(b - a)
        except (OSError, ValueError):
            continue
        d = np.frombuffer(buf[: len(buf) // 4 * 4], dtype=np.uint32)
        if len(d) < 8:
            continue
        cand = d[5:]
        idx = np.searchsorted(sst, cand)
        idx[idx >= len(sst)] = len(sst) - 1
        ok = sst[idx] == cand
        for i in np.nonzero(ok)[0]:
            base = i  # d[i] is the dword 5 before holdrand
            tid, th = int(d[base]), int(d[base + 1])
            if 0 < tid < 0x10000 and th == 0xFFFFFFFF:   # (thandle is -1 for a thread the CRT adopted: CreateThread)
                hits.append((a + (int(i) + 5) * 4, int(order[idx[i]])))
    return hits


def rng_step(pid, mem, tick, rng_addr, cands, tabs, logpath):
    """Called on every tick change (TICKRUN_RNG=LOGFILE): finds the logic thread's holdrand once (the candidate that
    keeps advancing along the LCG over a few ticks) and appends `tick draws` to LOGFILE."""
    import numpy as np
    if "sst" not in tabs:
        st = lcg_table()   # (cached by main() before the game starts)
        tabs["sst_raw"] = st
        tabs["order"] = np.argsort(st)
        tabs["sst"] = st[tabs["order"]]
    def draws(val):
        i = int(np.searchsorted(tabs["sst"], np.uint32(val)))
        if i < len(tabs["sst"]) and tabs["sst"][i] == val:
            return int(tabs["order"][i])
        return -1
    def rd(a):
        try:
            mem.seek(a)
            return struct.unpack("<I", mem.read(4))[0]
        except (OSError, ValueError, struct.error):
            return None
    if rng_addr is None:
        # first call: every plausible per-thread block (tid small, thandle -1, holdrand = a state of the first
        # LCG_MAX draws), found by a helper thread (the scan takes ~1 s and the tick file must keep up); from
        # then on `tick draws...` is logged for all of them, one column each
        if "thread" not in tabs:
            def scan():
                tabs["found"] = [a for a, k in find_holdrand(pid, mem, tabs["sst_raw"]) if k > 0]
                print("tickrun: holdrand of %d thread block(s) at %s (found at tick %d)" % (len(tabs["found"]), ["0x%x" % a for a in tabs["found"]], tick), file=sys.stderr, flush=True)
            import threading
            tabs["thread"] = threading.Thread(target=scan, daemon=True)
            tabs["thread"].start()
            return None, cands
        if "found" not in tabs:
            return None, cands
        if not tabs["found"]:
            del tabs["thread"], tabs["found"]
            return None, cands
        rng_addr = tabs["found"]
    vals = [rd(a) for a in rng_addr]
    with open(logpath, "a") as f:
        f.write("%d %s\n" % (tick, " ".join(str(draws(v) if v is not None else -1) for v in vals)))
    return rng_addr, cands


def main():
    if len(sys.argv) < 5 or sys.argv[3] != "--":
        sys.exit(__doc__)
    tickfile, cwd, cmd = sys.argv[1], sys.argv[2], sys.argv[4:]
    if os.environ.get("TICKRUN_RNG"):
        lcg_table()   # (cached) so that the scan at the first tick is quick
    subprocess.Popen(cmd, cwd=cwd)
    fd = os.open(tickfile, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o644)
    os.pwrite(fd, b"-000000001\n", 0)
    mem, gp, last, rng_addr, cands, tabs = None, None, None, None, {}, {}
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
            if os.environ.get("TICKRUN_RNG") and v >= 1:
                rng_addr, cands = rng_step(gp, mem, v, rng_addr, cands, tabs, os.environ["TICKRUN_RNG"])
        time.sleep(0.0005)


if __name__ == "__main__":
    main()
