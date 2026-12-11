#!/usr/bin/env python3
"""enc.py RESULTDIR [LO HI] [-v ENEMY]: per enemy, the first frame where the original's position or AI fields differ from OpenSF's.
Reads orig/{enemies,ai}.log (tickrun.py, TICKRUN_AI) and osf/{enemies,ai}.log (OPENSF_ENEMY_LOG, OPENSF_AI_LOG); the original's
frame f is OpenSF's tick f + 1. Enemies are paired by their first position. AI columns: current action, event, timer (the wander counter and the chosen-action column is represented differently and left out).
-v N prints enemy N's rows around its first difference."""
import sys, os
a = [x for x in sys.argv[1:] if not x.startswith("-")]
d = a[0]; lo = int(a[1]) if len(a) > 1 else 0; hi = int(a[2]) if len(a) > 2 else 10**9
verb = int(sys.argv[sys.argv.index("-v") + 1]) if "-v" in sys.argv else -1
if verb >= 0 and str(verb) in a: a.remove(str(verb))
SH = 1
def load(p):
    r = {}
    for l in open(p):
        t = l.split()
        if t: r[int(t[0])] = [tuple(int(y) for y in x.split(",")) for x in t[1:]]
    return r
oe, se = load(d + "/orig/enemies.log"), load(d + "/osf/enemies.log")
oa, sa = load(d + "/orig/ai.log"), load(d + "/osf/ai.log")
f0 = min(oe); bs = se[1]
m = {i: min(range(len(bs)), key=lambda j: abs(bs[j][0] - p[0]) + abs(bs[j][1] - p[1])) for i, p in enumerate(oe[f0])}
def aiof(o): return (o[0], o[2], o[3] if o[0] in (0, 1, 9, 10) else -1)   # the timer only means something in wait, wander, retreat, approach
def aisf(s): return (s[0], s[2], s[3] if s[0] in (0, 1, 9, 10) else -1)
first = {}
for f in sorted(oe):
    if f < lo or f > hi or f + SH not in se or f not in oa or f + SH not in sa: continue
    for i in range(len(oe[f])):
        j = m[i]
        pa, pb = oe[f][i], se[f + SH][j]
        xa, xb = aiof(oa[f][i]), aisf(sa[f + SH][j])
        if (pa != pb or xa != xb) and i not in first:
            first[i] = f
            print("enemy %d (osf slot %d) first diff frame %d: orig pos %s ai %s | osf pos %s ai %s" % (i, j, f, pa, xa, pb, xb))
print("enemies %d, differing %d, frames %d..%d" % (len(oe[f0]), len(first), min(oe), max(oe)))
if verb >= 0 and verb in first:
    for f in range(max(min(oe), first[verb] - 8), first[verb] + 12):
        if f in oe and f + SH in se:
            print(f, "O", oe[f][verb], aiof(oa[f][verb]), " S", se[f + SH][m[verb]], aisf(sa[f + SH][m[verb]]))
