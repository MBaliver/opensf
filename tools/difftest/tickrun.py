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

TICK_ADDR = int(os.environ.get("TICKRUN_ADDR", "0x48CE98"), 0)   # TICKRUN_ADDR: publish another counter (the title's, 0x482d3c)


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


class MemFile:
    """/proc/PID/mem with seek/read, but safe for the helper threads (pread at a per-thread position)."""
    def __init__(self, path):
        import threading
        self.fd = os.open(path, os.O_RDONLY)
        self.pos = threading.local()
    def seek(self, a):
        self.pos.a = a
    def read(self, n):
        try:
            return os.pread(self.fd, n, self.pos.a)
        except OverflowError as e:
            raise ValueError(e)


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


def find_objs(pid, mem, vtable):
    """Addresses of the objects whose first dword is `vtable` (the enemies: 0x476d98), in address order."""
    key = struct.pack("<I", vtable)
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
        i = buf.find(key)
        while i >= 0:
            if i % 4 == 0 and rd_u32(mem, a + i + 0x5c) is not None:
                hits.append(a + i)
            i = buf.find(key, i + 1)
    return hits


def rd_u32(mem, a):
    if a is None:
        return None
    try:
        mem.seek(a)
        return struct.unpack("<I", mem.read(4))[0]
    except (OSError, ValueError, struct.error):
        return None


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
    # The frame counter changes at some point inside the logic tick, with the tick's draws (the bar sparks) still to come;
    # the value read the instant it changes is a random point in them. So log the LAST value read while the previous tick
    # was current (the logic thread then sleeps until the next 33 ms): `tick N` = draws at the end of tick N - 1.
    vals = tabs.get("last_vals") or [rd(a) for a in rng_addr]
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
    # draw trace (patch_trace.py): copy the records of every rand() call out of the process as they appear
    trace = open(os.environ["TICKRUN_TRACE"], "wb") if os.environ.get("TICKRUN_TRACE") else None
    done = 0
    snd, sdone = open(os.environ["TICKRUN_SOUND"], "w") if os.environ.get("TICKRUN_SOUND") else None, 0
    watch, wlast = None, None
    if os.environ.get("TICKRUN_WATCH") and os.environ.get("TICKRUN_WATCHLOG"):
        waddrs = [(int(w[1:w.index("]")], 0), int(w[w.index("]") + 2:] or "0", 0)) if w.startswith("[") else (None, int(w, 0))
                  for w in os.environ["TICKRUN_WATCH"].split(",")]
        watch = open(os.environ["TICKRUN_WATCHLOG"], "w")
    # TICKRUN_POS=FILE: `frame x y` of the player (+0x2e0, +0x2e4) at the END of each frame
    posf = open(os.environ["TICKRUN_POS"], "w") if os.environ.get("TICKRUN_POS") else None
    prev_pos = None
    prev_pa = None
    last_keys = {}; last_in = None
    # TICKRUN_ENEMIES=FILE: `frame x,y x,y ...` of every enemy object (vtable 0x476d98, x/y at +0x18/+0x1c), read 12 ms into each frame
    enef = open(os.environ["TICKRUN_ENEMIES"], "w") if os.environ.get("TICKRUN_ENEMIES") else None
    enes, chg, eth = None, None, None
    # TICKRUN_MISSILES=FILE: a thread scans the process for option objects (vtable 0x476e10: missiles, spell objects, traps; a scan takes a few
    # ticks, so the log is a sample) and writes `frame addr x y ended age n speed x0 y0 box(4) walls endwall` of each (+0x18, +0x1c, +0xc4, +0xc8, +0xcc,
    # +0x118, +0x11c, +0x120, +0x20..0x2c, +0x110, +0x114)
    if os.environ.get("TICKRUN_MISSILES"):
        import threading
        def miss_loop():
            sg = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
            while True:
                if mem is None or gp is None or not os.path.exists("/proc/%d" % gp):
                    time.sleep(0.2); continue
                f0 = rd_u32(mem, TICK_ADDR)
                if f0 is None or f0 < 1: time.sleep(0.05); continue
                try: objs = find_objs(gp, mem, 0x476e10)
                except Exception: continue
                f1 = rd_u32(mem, TICK_ADDR)
                tabs.setdefault("arrows", set()).update(a for a in objs if rd_u32(mem, a + 0x118) in (50, 60) and rd_u32(mem, a + 0x110) == 1)
                with open(os.environ["TICKRUN_MISSILES"], "a") as mf:
                    for a in objs:
                        w = [sg(rd_u32(mem, a + o)) for o in (0x18, 0x1c, 0xc4, 0xc8, 0xcc, 0x118, 0x11c, 0x120, 0x20, 0x24, 0x28, 0x2c, 0x110, 0x114)]
                        if None in w: continue
                        mf.write("%d-%d %x %s\n" % (f0, f1, a, " ".join(map(str, w))))
        threading.Thread(target=miss_loop, daemon=True).start()
    while (gp is None and time.time() - t_start < 120) or (gp is not None and os.path.exists("/proc/%d" % gp)):
        if mem is None:
            gp = find_game()
            try:
                mem = MemFile("/proc/%d/mem" % gp) if gp else None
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
        if posf is not None:
            pl = (lambda m: rd_u32(mem, m + 4) and rd_u32(mem, rd_u32(mem, m + 4)))(rd_u32(mem, 0x48ce0c) or 0)
            cur = None if not pl else (v, rd_u32(mem, pl + 0x2e0), rd_u32(mem, pl + 0x2e4))
            if cur is not None and None in cur: cur = None
            if v != last and prev_pos is not None:
                posf.write("%d %d %d\n" % tuple(x - (1 << 32) if i and x >= 1 << 31 else x for i, x in enumerate(prev_pos)))
                posf.flush()
            if os.environ.get("TICKRUN_PANIM") and pl:
                # TICKRUN_PANIM=FILE: `frame` then the player's swing state at the END of each frame: +0x314 state, +0x308 frame, +0x30c counter,
                # +0x310 last frame, +0x1610 flag, +0x1614 lunge, +0x1554, +0x31c facing, +0x1268 aim
                sg2 = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                pa = [sg2(rd_u32(mem, pl + o)) for o in (0x314, 0x308, 0x30c, 0x310, 0x1610, 0x1614, 0x1554, 0x31c, 0x1268)]
                if v != last and prev_pa is not None:
                    with open(os.environ["TICKRUN_PANIM"], "a") as paf:
                        paf.write("%d %s\n" % (prev_pa[0], " ".join(map(str, prev_pa[1]))))
                prev_pa = (v, pa)
            prev_pos = cur
            if os.environ.get("TICKRUN_KILLS") and pl and 1 <= v <= 60 and v != last:
                # TICKRUN_KILLS=N (`# kills: N` of the scenario): the player's kill count +0x1550 (not saved) is set to N in the first
                # ticks, so Increased-Power Mode is ready; written into the process, never into a file of the game
                k = int(os.environ["TICKRUN_KILLS"])
                if (rd_u32(mem, pl + 0x1550) or 0) < k:
                    wfd = os.open("/proc/%d/mem" % gp, os.O_RDWR)
                    os.pwrite(wfd, struct.pack("<I", k), pl + 0x1550)
                    os.close(wfd)
                    print("tickrun: kill count := %d at tick %d" % (k, v), file=sys.stderr, flush=True)
            if os.environ.get("TICKRUN_SCENE") and pl and v != last and (str(v) in os.environ.get("TICKRUN_SCENE_AT", "").split(",") or not os.environ.get("TICKRUN_SCENE_AT") and v % 90 == 80):
                # TICKRUN_SCENE=FILE: every 90 ticks (or at TICKRUN_SCENE_AT=T,T..) the scene's display objects as the engine holds them: `frame block number x y slot
                # pattern status height l t r b no N opacity red green blue` of the map's own block (S, 0x482d1c -> +0x34) and of the frame's (D, +0x38, +0x3c)
                sc = rd_u32(mem, 0x482d1c); s16 = lambda x: x - 65536 if x >= 32768 else x
                with open(os.environ["TICKRUN_SCENE"], "a") as scf:
                    for nm, bo in (("S", 0x34), ("D", 0x38), ("E", 0x3c)):
                        bl = rd_u32(mem, (sc or 0) + bo); ob = rd_u32(mem, bl + 4) if bl else None; n = 0
                        while ob and n < 4000:
                            mem.seek(ob); r = mem.read(0x40)
                            x, y, no = struct.unpack_from("<iii", r, 4); sl, = struct.unpack_from("<h", r, 0x10); pt, = struct.unpack_from("<i", r, 0x14)
                            st, ht = struct.unpack_from("<Hh", r, 0x1c); rc = struct.unpack_from("<4i", r, 0x28)
                            scf.write("%d %s %d %d %d %d %d %x %d %d %d %d %d no %d %d %d %d %d\n" % ((v, nm, n, x, y, sl, pt, st, ht) + rc + (no,) + struct.unpack_from("<h", r, 0x1a) + struct.unpack_from("<hhh", r, 0x20)))
                            ob, = struct.unpack_from("<I", r, 0x3c); n += 1
            if os.environ.get("TICKRUN_INPUT") and pl and v != last:
                # TICKRUN_INPUT=FILE: `frame lheld lpress rheld rpress` when they change: the mouse as the game took it (the
                # player's input block +0x3f8: +0x8, +0x10, +0x24, +0x2c), read at the first sight of each frame
                ib = rd_u32(mem, pl + 0x3f8)
                iw = tuple(rd_u32(mem, ib + o) for o in (0x8, 0x10, 0x24, 0x2c)) if ib else None
                if iw is not None and None not in iw and iw != last_in:
                    last_in = iw
                    with open(os.environ["TICKRUN_INPUT"], "a") as inf: inf.write("%d %d %d %d %d\n" % ((v,) + iw))
                # beside it keys.log: `frame vk held` when a key's held word changes, from the block's own list (0x4562f0: count, then
                # a pointer to 0x1c-byte entries vk, last, held, ..), the global 0x48d8b4
                kb = rd_u32(mem, 0x48d8b4)
                kn, ka = (rd_u32(mem, kb), rd_u32(mem, kb + 4)) if kb else (0, 0)
                if ka and kn and kn < 256:
                    try:
                        mem.seek(ka)
                        kd = struct.unpack("<%dI" % (7 * kn), mem.read(28 * kn))
                    except (OSError, ValueError, struct.error):
                        kd = ()
                    for i in range(len(kd) // 7):
                        vk, held = kd[7 * i], kd[7 * i + 2]
                        if vk > 2 and held != last_keys.get(vk, 0):
                            last_keys[vk] = held
                            with open(os.path.join(os.path.dirname(os.environ["TICKRUN_INPUT"]), "keys.log"), "a") as kf: kf.write("%d %d %d\n" % (v, vk, held))
            if os.environ.get("TICKRUN_PTGT") and pl and v != last:
                # TICKRUN_PTGT=FILE: `frame target-id state angle` of the player: the click's target enemy (+0x1264, -1 none), the state (+0x314), the aim angle (+0x1268, double)
                sgn2 = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                lo, hi = rd_u32(mem, pl + 0x1268), rd_u32(mem, pl + 0x126c)
                ang = struct.unpack("<d", struct.pack("<II", lo, hi))[0] if lo is not None and hi is not None else 0.0
                with open(os.environ["TICKRUN_PTGT"], "a") as tf:
                    # then the scroll words the click reads (0x48cdf4 - 0x48cdfc, 0x48cdf8 - 0x48ce00)
                    sc = [sgn2(rd_u32(mem, a)) for a in (0x48cdf4, 0x48cdfc, 0x48cdf8, 0x48ce00)]
                    sc += [sgn2(rd_u32(mem, pl + 0x31c)), sgn2(rd_u32(mem, pl + 0x308))]   # facing, the state's tick counter
                    # the click's inputs: the input block (+0x3f8) words +0x8 +0x10 +0x24 +0x2c +0x40 +0x158, busy +0x2dc,
                    # +0x43c, the hovered object 0x48ce10, 0x48ce34, 0x48d540, 0x48d708
                    ib = rd_u32(mem, pl + 0x3f8) or 0
                    sc += ["|"] + [sgn2(rd_u32(mem, ib + o)) if ib else 0 for o in (0x8, 0x10, 0x24, 0x2c, 0x40, 0x158)]
                    sc += [sgn2(rd_u32(mem, pl + o)) for o in (0x2dc, 0x43c)] + ["%x" % (rd_u32(mem, a) or 0) for a in (0x48ce10, 0x48ce34, 0x48d540, 0x48d708)]
                    tf.write("%d %s %s %.6f %s\n" % (v, sgn2(rd_u32(mem, pl + 0x1264)), sgn2(rd_u32(mem, pl + 0x314)), ang, " ".join(map(str, sc))))
            if os.environ.get("TICKRUN_PSTAT") and pl and v != last:
                # TICKRUN_PSTAT=FILE: `frame` then the player's derived stat block (+0x170, 0x58 dwords) and the durability (+0xbc) of the items at +0x4e8..+0x508
                sgn = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                blk = [sgn(rd_u32(mem, pl + 0x170 + 4 * k)) for k in range(0x58)]
                dur = [(sgn(rd_u32(mem, it + 0xbc)) if it else -1) for it in (rd_u32(mem, pl + 0x4e8 + 4 * k) for k in range(9))]
                with open(os.environ["TICKRUN_PSTAT"], "a") as pf:
                    pf.write("%d %s | %s\n" % (v, " ".join(map(str, blk)), " ".join(map(str, dur))))
            if os.environ.get("TICKRUN_PDUMP") and pl and v != last:
                # TICKRUN_PDUMP=FILE: `frame` then the player's dwords +0x2d0 .. +0x4a0 (position, state, walker at +0x378), hex, at the END of the previous frame
                with open(os.environ["TICKRUN_PDUMP"], "a") as pf:
                    pf.write("%d %s\n" % (v, " ".join("%x" % (rd_u32(mem, pl + 0x2d0 + 4 * k) or 0) for k in range(0x74))))
        if os.environ.get("TICKRUN_NPC") and v != last and v >= 1:
            # TICKRUN_NPC=FILE: `frame addr:x,y,dir,state,req,busy,timer,frame,movable ...` of every NPC object (vtable 0x476dc0)
            if "npcs" not in tabs or (not tabs["npcs"] and v % 20 == 0):
                tabs["npcs"] = sorted(find_objs(gp, mem, 0x476dc0))
            row = []
            for a in tabs["npcs"]:
                w = [rd_u32(mem, a + o) for o in (0x18, 0x1c, 0x10, 0xf0, 0xf4, 0xf8, 0xfc, 0xec, 0x100, 0xd8, 0xdc, 0xe0, 0xe4, 0x118, 0x11c, 0x120, 0x124, 0x14c)]
                if None in w: continue
                row.append("%x:%s" % (a, ",".join(str(x - (1 << 32) if x >= 1 << 31 else x) for x in w)))
            with open(os.environ["TICKRUN_NPC"], "a") as nf:
                nf.write("%d %s\n" % (v, " ".join(row)))
        if enef is not None:
            if v != last: chg = (v, time.time())
            if chg is None and enes is None and eth is None: chg = (v, 0)
            if chg and time.time() - chg[1] > 0.012:
                if enes is None and eth is None:
                    def scan_enemies():
                        while True:
                            found = sorted(find_objs(gp, mem, 0x476d98))
                            if len(found) >= int(os.environ.get("TICKRUN_MINENEMIES", "20")):
                                tabs["enes"] = found
                                tabs["par"] = find_objs(gp, mem, 0x476e38)   # companion objects (vtable +0x1c = 0x462810)
                                print("tickrun: %d enemy objects" % len(found), file=sys.stderr, flush=True)
                                return
                            time.sleep(0.3)
                    import threading
                    eth = threading.Thread(target=scan_enemies, daemon=True); eth.start()
                if enes is None: enes = tabs.get("enes")
                if os.environ.get("TICKRUN_PARTNER"):   # `frame x y state hp speed frame counter hit damage` of the companion object (vtable 0x476e38; x, y +0x18/+0x1c, state +0x164, HP +0xfc, attack speed +0xe4, attack frame +0x158, counter +0x15c, hit +0x104, attack +0x100)
                    if "part_th" not in tabs:
                        def scan_partner():
                            while True:
                                f = find_objs(gp, mem, 0x476e38)
                                if f:
                                    tabs["part"] = f
                                    return
                                time.sleep(0.3)
                        import threading
                        tabs["part_th"] = threading.Thread(target=scan_partner, daemon=True); tabs["part_th"].start()
                    if tabs.get("part"):
                        sg = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                        with open(os.environ["TICKRUN_PARTNER"], "a") as pf2:
                            pf2.write("%d %s\n" % (chg[0], " ".join(",".join(str(sg(rd_u32(mem, a + o))) for o in (0x18, 0x1c, 0x164, 0xfc, 0xe4, 0x158, 0x15c, 0x104, 0x100)) for a in tabs["part"])))
                if enes:
                    row = []
                    for a in enes:
                        xs = [rd_u32(mem, a + o) for o in (0x18, 0x1c)]
                        row.append("%d,%d" % tuple((x - (1 << 32) if x is not None and x >= 1 << 31 else (x or 0)) for x in xs))
                    if not os.path.exists(os.environ["TICKRUN_ENEMIES"] + ".rect"):   # once: the box +0x20..+0x2c of each
                        with open(os.environ["TICKRUN_ENEMIES"] + ".rect", "w") as rf:
                            for a in enes:
                                rf.write(" ".join(str(((lambda x: x - (1 << 32) if x >= 1 << 31 else x)(rd_u32(mem, a + 0x20 + 4 * k) or 0))) for k in range(4)) + "\n")
                    if os.environ.get("TICKRUN_AI"):   # `frame cur,action,event,timer ...`: +0x1fc, +0x200, +0x204, +0x208 of each enemy
                        sg = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                        with open(os.environ["TICKRUN_AI"], "a") as af:
                            af.write("%d %s\n" % (chg[0], " ".join(",".join(str(sg(rd_u32(mem, a + o))) for o in (0x1fc, 0x200, 0x204, 0x208, 0x1f4, 0x1f8, 0x278, 0x1e8, 0x10)) for a in enes)))
                    if os.environ.get("TICKRUN_PARTBOX") and tabs.get("par"):   # `frame x,y,l,t,r,b ...` of each companion object, `x,y` at +0x18, box +0x20
                        sg3 = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                        with open(os.environ["TICKRUN_PARTBOX"], "a") as paf2:
                            paf2.write("%d %s\n" % (chg[0], " ".join(",".join(str(sg3(rd_u32(mem, a + o))) for o in (0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c)) for a in tabs["par"])))
                    if os.environ.get("TICKRUN_EHP") and not os.path.exists(os.environ["TICKRUN_EHP"] + ".def"):   # once: +0xe8 (defense), +0xf0 (magic defense), +0xd8 (element) of each enemy
                        with open(os.environ["TICKRUN_EHP"] + ".def", "w") as df:
                            for a in enes:
                                df.write("%d,%d,%d,%d,%d\n" % tuple(((lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x))(rd_u32(mem, a + o)) for o in (0x18, 0x1c, 0xe8, 0xf0, 0xd8)))
                    if os.environ.get("TICKRUN_EHP"):   # `frame hp ...`: +0xd4 of each enemy (same order as the enemies log)
                        with open(os.environ["TICKRUN_EHP"], "a") as hf:
                            hf.write("%d %s\n" % (chg[0], " ".join(str(((lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x))(rd_u32(mem, a + 0xd4))) for a in enes)))
                    if os.environ.get("TICKRUN_MISSILES") and tabs.get("arrows"):
                        # `frame addr x y ended age n` of every arrow found so far, 12 ms into each frame (the state after the frame's logic)
                        sg4 = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                        with open(os.environ["TICKRUN_MISSILES"] + ".t", "a") as mt:
                            for a in sorted(tabs["arrows"]):
                                mt.write("%d %x %s\n" % (chg[0], a, " ".join(str(sg4(rd_u32(mem, a + o))) for o in (0x18, 0x1c, 0xc4, 0xc8, 0xcc))))
                    enef.write("%d %s\n" % (chg[0], " ".join(row)))
                    enef.flush()
                chg = None
        if v != last:
            os.pwrite(fd, b"%010d\n" % v, 0)
            last = v
            if os.environ.get("TICKRUN_SCENERY") and v in (5, 30):
                # TICKRUN_SCENERY=FILE: at frames 5 and 30, `frame addr x y l t r b` of every scenery object (vtable 0x476de8,
                # built at 0x45dca8): position +0x18/+0x1c, display box +0x20..+0x2c as for the enemies
                sg3 = lambda x: x - (1 << 32) if x is not None and x >= 1 << 31 else x
                with open(os.environ["TICKRUN_SCENERY"], "a") as sf:
                    for a in find_objs(gp, mem, 0x476de8):
                        sf.write("%d %x %s\n" % (v, a, " ".join(str(sg3(rd_u32(mem, a + o))) for o in (0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c))))
            if os.environ.get("TICKRUN_ITEMS") and v in {int(x) for x in os.environ.get("TICKRUN_ITEMS_AT", "1").split(",")}:
                # TICKRUN_ITEMS=FILE, TICKRUN_ITEMS_AT=F1,F2..: at those frames, the item manager's ([0x48ce14]) five template
                # lists (+cat*4, linked by +0x8c): `frame cat n` then `id:rarity:level:weight:mask` (+0x14, +0x18, +0xc0 weapons and armour /
                # +0x90 others, +0x78, +0x88)
                im = rd_u32(mem, 0x48ce14) or 0
                with open(os.environ["TICKRUN_ITEMS"], "a") as itf:
                    for cat in range(5):
                        p, out = rd_u32(mem, im + 4 * cat) if im else 0, []
                        while p and len(out) < 5000:
                            out.append(":".join(str(rd_u32(mem, p + o)) for o in (0x14, 0x18, 0xc0 if cat < 2 else 0x90, 0x78, 0x88)))
                            p = rd_u32(mem, p + 0x8c)
                        itf.write("%d %d %d %s\n" % (v, cat, len(out), " ".join(out)))
            if os.environ.get("TICKRUN_RNG") and v >= 1:
                rng_addr, cands = rng_step(gp, mem, v, rng_addr, cands, tabs, os.environ["TICKRUN_RNG"])
        if snd is not None:
            # TICKRUN_SOUND=FILE: `frame slot clip loop volume caller` of every RKC_DSOUND::Play the game asks for (patch_trace.py)
            n = min(rd_u32(mem, 0xd12000) or 0, 0x3bfe)
            while sdone < n:
                try:
                    mem.seek(0xd12020 + 32 * sdone); w = struct.unpack("<IiiiiiiI", mem.read(32))
                except (OSError, ValueError, struct.error): break
                if not w[7]: break
                snd.write("%d %d %d %d %d %x\n" % (w[1], w[2], w[3], w[4], w[6], w[0])); snd.flush()
                sdone += 1
        if trace is not None:
            try:
                mem.seek(0x492000)
                n = min(struct.unpack("<I", mem.read(4))[0], 0x80000)
                if n > done:
                    mem.seek(0x492010 + 16 * done)
                    b = mem.read(16 * (n - done))
                    # the cave claims a slot before it writes it, the _tiddata last: copy only the written ones
                    k = 0
                    while k < n - done and struct.unpack_from("<I", b, 16 * k + 8)[0]:
                        k += 1
                    trace.write(b[:16 * k])
                    trace.flush()
                    done += k
            except (OSError, ValueError, struct.error):
                pass
        if rng_addr:
            tabs["last_vals"] = [rd_u32(mem, a) for a in rng_addr]
        if watch is not None:   # TICKRUN_WATCH=ADDR,[PTR]+OFF,.. + TICKRUN_WATCHLOG=FILE: `epoch_ms v..` of those dwords when they change
            cur = tuple(rd_u32(mem, a) if p is None else (lambda b: b and rd_u32(mem, b + a))(rd_u32(mem, p)) for p, a in waddrs)
            if cur != wlast:
                watch.write("%d %s\n" % (time.time() * 1000, " ".join(str(-1 if not isinstance(x, int) else x - (1 << 32) if x >= 1 << 31 else x) for x in cur)))
                watch.flush()
                wlast = cur
        time.sleep(0.0005)


if __name__ == "__main__":
    main()
