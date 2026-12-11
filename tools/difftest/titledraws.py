#!/usr/bin/env python3
"""titledraws.py RESULTDIR: how many rand() calls the original's title loop (caller 0x4218c2: a plume ends) made before the
world started in this run (10 or 11, run to run: the title's timing). run_osf.sh passes it as --skip-draws."""
import collections, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace as tr
try:
    recs = tr.load(os.path.join(sys.argv[1], "orig", "draws.bin"))
    tid = tr.logic(recs)
    print(sum(1 for r in recs if r[2] == tid and r[1] <= 0 and r[0] == 0x4218c2))
except Exception:
    print(11)
