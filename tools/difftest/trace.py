#!/usr/bin/env python3
"""Per-tick rand() draw counts from the original's draw trace (draws.bin of tickrun.py, see patch_trace.py).
  trace.py draws.bin rng.log        writes `tick draws` lines: draws of the logic thread made in frames < tick.. see below
  trace.py draws.bin --sites A B    per-caller counts for frames A..B
The logic thread is the _tiddata with the most draws. A record carries the frame counter F at the draw; `rng.log`
line `N D` has D = draws of frames <= N - 1 ... i.e. the count at the START of frame N's work, the number OpenSF logs
for its tick N + 1 - 1... (see README: OpenSF tick k = original frame k - 1), so the two logs line up by tick number."""
import collections, struct, sys

def load(path):
    b = open(path, "rb").read()
    n = len(b) // 16
    recs = [struct.unpack_from("<IiII", b, 16 * i) for i in range(n)]   # caller, frame, tid, 0
    # A record copied after the cave claimed its slot but before it wrote it is all zero (older tickrun.py runs):
    # the draw happened, so keep it, as a draw of its neighbour's thread and frame (a HUD spark if a neighbour is one).
    for i, r in enumerate(recs):
        if r == (0, 0, 0, 0) and 0 < i < n - 1:
            p, q = recs[i - 1], recs[i + 1]
            spark = lambda c: 0x404000 <= c < 0x404500
            recs[i] = (p[0] if spark(p[0]) or not spark(q[0]) else q[0], p[1], p[2], 0)
    return recs

def logic(recs):
    c = collections.Counter(r[2] for r in recs if r[2])
    tid = c.most_common(1)[0][0]
    # an all-zero record is one tickrun.py copied before the game had written it (fixed there since): it is a draw all
    # the same, so it keeps its place in the logic thread's stream (frame 0: left out of the per-frame and score lists)
    for i, r in enumerate(recs):
        if r == (0, 0, 0, 0): recs[i] = (0, 0, tid, 0)
    return tid

if __name__ == "__main__":
    recs = load(sys.argv[1])
    tid = logic(recs)
    mine = [r for r in recs if r[2] == tid]
    if sys.argv[2] == "--sites":
        a, b = int(sys.argv[3]), int(sys.argv[4])
        for f in range(a, b + 1):
            c = collections.Counter(r[0] for r in mine if r[1] == f)
            print(f, sum(c.values()), " ".join("%x:%d" % kv for kv in sorted(c.items())))
    else:
        cum = collections.Counter(r[1] for r in mine if 0 <= r[1] < 1000000)
        tot = 0
        with open(sys.argv[2], "w") as f:
            for fr in range(0, max(cum) + 2):
                # draws at the start of frame fr's work = all draws with frame < fr
                f.write("%d %d\n" % (fr, tot))
                tot += cum.get(fr, 0)
