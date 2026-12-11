#!/usr/bin/env python3
"""pstatcmp.py RESULTDIR: the derived stat block of the original (orig/pstat.log, +0x170..: stats[i] at k = i + 6)
against OpenSF's eff[] (osf/pstat.log), field by field; prints the differing indices."""
import sys, os
res = sys.argv[1]
orig = None
for ln in open(os.path.join(res, "orig", "pstat.log")):
    t = ln.split("|")[0].split()
    if int(t[0]) >= 5: orig = list(map(int, t[1:])); break
osf = list(map(int, open(os.path.join(res, "osf", "pstat.log")).read().split()))
bad = 0
for i, v in enumerate(osf):
    o = orig[i + 6] if i + 6 < len(orig) else None
    if o != v:
        bad += 1; print("stat %d: original %s, OpenSF %d" % (i, o, v))
print("pstat: %d of %d differ" % (bad, len(osf)))
