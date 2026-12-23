#!/usr/bin/env python3
"""Who draws, per tick: the original's draw trace against OpenSF's.
  sites.py RESULTDIR SFPLAY A B      per frame A..B: draws of the original (by caller address, 0xADDR:n) and of OpenSF
                                     (by function: callers' names), the original frame N lining up with OpenSF tick N + 1
  sites.py RESULTDIR SFPLAY --first  the first frame at which the two logs differ in the non-spark draws
RESULTDIR has orig/draws.bin (tickrun.py TICKRUN_TRACE) and osf/draws.txt (sfplay OPENSF_RNG_TRACE).
The HUD sparks (0x4039f0, 'S') are listed apart: their count depends on the frame's phase, not on the game state."""
import bisect, collections, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace as tr

SPARK_LO, SPARK_HI = 0x404000, 0x404500   # the two bars' spark loops (callers of rand lie in it)
SHIFT = int(os.environ.get("SITES_SHIFT", "0"))

def osf_syms(sfplay):
    out = subprocess.run(["nm", "-n", "--defined-only", sfplay], capture_output=True, text=True).stdout.split("\n")
    addrs, names, main = [], [], 0
    for ln in out:
        p = ln.split()
        if len(p) == 3 and p[1] in "tTwW":
            addrs.append(int(p[0], 16)); names.append(p[2])
            if p[2] == "main": main = int(p[0], 16)
    return addrs, names, main

def load_osf(path, syms):
    addrs, names, main = syms
    rows = collections.defaultdict(list)       # tick -> [(draw index, [function names])]
    for ln in open(path):
        p = ln.split()
        fs = []
        for x in p[2:]:
            a = main + int(x)
            if 0 <= int(x) + main - addrs[0] < 0x10000000:
                i = bisect.bisect_right(addrs, a) - 1
                if i >= 0 and a - addrs[i] < 0x40000: fs.append(names[i])
        rows[int(p[0])].append((int(p[1]), fs))
    return rows

def main():
    res, sfplay = sys.argv[1], sys.argv[2]
    if not all(os.path.exists(os.path.join(res, *f)) for f in (("orig", "draws.bin"), ("osf", "draws.txt"))):
        print("no draws recorded (a title scene: pictures and sounds only)")
        return
    recs = tr.load(os.path.join(res, "orig", "draws.bin"))
    tid = tr.logic(recs)
    if sys.argv[3] == "--title":
        # the title loop's draws (0x4218c2) before the world: 10 or 11 from run to run (a plume ends on a timer); OpenSF's --skip-draws must match
        print(sum(1 for c, f, t, _ in recs if t == tid and c == 0x4218c2))
        return
    orig = collections.defaultdict(list)
    for c, f, t, _ in recs:
        if t == tid: orig[f].append(c)
    osf = load_osf(os.path.join(res, "osf", "draws.txt"), osf_syms(sfplay))
    def is_spark(c): return SPARK_LO <= c < SPARK_HI
    if sys.argv[3] == "--score":
        o = [i for i, (c, f, t, _) in enumerate(r for r in recs if r[2] == tid) if not is_spark(c) and f >= 1]
        s = sorted(i for t, rows in osf.items() for i, fs in rows if not any(n.startswith(("bar_step", "bar_sparks")) for n in fs))
        n = 0
        for a, b in zip(o, s):
            if a != b: break
            n += 1
        print(n)
        return
    if sys.argv[3] == "--seq":
        # the whole stream as the list of its non-spark draws with their global index: the first one that differs
        o = [(i, c, f) for i, (c, f, t, _) in enumerate(r for r in recs if r[2] == tid) if not is_spark(c) and f >= 1]
        s = [(i, fs[0] if fs else "?", t) for t, rows in sorted(osf.items()) for i, fs in rows if not any(n.startswith(("bar_step", "bar_sparks")) for n in fs)]
        s.sort()
        n = 0
        for (i, c, f), (j, name, t) in zip(o, s):
            if i != j:
                print("non-spark draw #%d: orig index %d (0x%x, frame %d), osf index %d (%s, tick %d)" % (n, i, c, f, j, name, t))
                for k in range(max(0, n - 6), n + 6):
                    if k < len(o) and k < len(s): print("   ", k, o[k], s[k])
                return
            n += 1
        print("all %d/%d non-spark draws at the same index" % (n, len(o))
              + ("" if n == len(o) else " (OpenSF stopped at tick %d, the next one is in frame %d)" % (max(osf), o[n][2])))
        return
    if sys.argv[3] == "--cnt":
        # per frame, the non-spark draws without the walker goal roll (0x4546e8 / exec_move, sf_walker_goal: the companion follow and the enemies jitter roll, whose
        # count depends on where it stands): the frames whose number of draws differs, with both sides' callers
        n = 0
        for f in range(1, max(orig)):
            a = [c for c in orig[f] if not is_spark(c) and c not in (0x4546e8, 0x4546fe, 0x454832, 0x45484c)]
            b = [fs[0] if fs else "?" for _, fs in osf.get(f + SHIFT, []) if not any(x.startswith(("bar_step", "bar_sparks")) for x in fs) and not (fs and fs[0] in ("exec_move", "sf_walker_goal", "sf_walker_start"))]
            if len(a) != len(b):
                print("frame %d: orig %d %s | osf %d %s" % (f, len(a), " ".join("%x" % c for c in a), len(b), " ".join(b)))
                n += 1
                if n >= int(sys.argv[4]) if len(sys.argv) > 4 else n >= 12: break
        if not n: print("no frame differs in the count of non-companion draws")
        return
    if sys.argv[3] == "--first":
        for f in range(1, max(orig)):
            a = [c for c in orig[f] if not is_spark(c)]
            b = [x for x in osf.get(f + SHIFT, []) if not any(n.startswith(("bar_step", "bar_sparks")) for n in x[1])]
            if len(a) != len(b):
                print("first differing frame", f, "orig", len(a), "osf", len(b)); return
        print("no difference in the non-spark counts")
        return
    for f in range(int(sys.argv[3]), int(sys.argv[4]) + 1):
        a = collections.Counter(c for c in orig[f] if not is_spark(c))
        sp = sum(1 for c in orig[f] if is_spark(c))
        b = collections.Counter()
        spb = 0
        for _, fs in osf.get(f + SHIFT, []):
            if any(n.startswith(("bar_step", "bar_sparks")) for n in fs): spb += 1
            else: b[fs[0] if fs else "?"] += 1
        print("frame %d  orig: sparks %d, others %d: %s" % (f, sp, sum(a.values()), " ".join("%x:%d" % kv for kv in sorted(a.items()))))
        print("          osf : sparks %d, others %d: %s" % (spb, sum(b.values()), " ".join("%s:%d" % kv for kv in sorted(b.items()))))

if __name__ == "__main__": main()
