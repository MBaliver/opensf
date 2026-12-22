#!/usr/bin/env python3
"""Every sound effect asked for, the original against OpenSF.
  sounds.py RESULTDIR...            one line a scenario: effects matched / original / OpenSF
  sounds.py RESULTDIR --list        the unmatched ones: `frame orig|osf clip`, a pair a few ticks apart on one line
RESULTDIR has orig/sound.log (tickrun.py TICKRUN_SOUND: `frame slot clip loop volume caller`) and osf/sound.log
(OPENSF_SOUND_LOG: `tick clip`); the frame and the tick are the same number. Clip 500 (the music) and the title's
sounds of a loaded save (frame 0) are left out; only frames both runs reached are compared."""
import collections, os, sys

def load(res):
    o = [list(map(lambda x: int(x, 16) if len(x) == 6 and not x.isdigit() else int(x), l.split()[:3])) + [l.split()[5]]
         for l in open(os.path.join(res, "orig", "sound.log")) if len(l.split()) == 6]
    s = [list(map(int, l.split())) for l in open(os.path.join(res, "osf", "sound.log"))]
    def last(p):
        try: return max(int(l.split()[0]) for l in open(os.path.join(res, p)) if l.split())
        except (OSError, ValueError): return 1 << 30
    end = min(last("orig/pos.log"), last("osf/pos.log"))
    return ([(f, c, a) for f, sl, c, a in o if sl == 0 and 0 < f < end], [(t, c) for t, c in s if 0 < t < end], end)

def match(o, s):
    left = collections.Counter(s)
    miss = []
    for f, c, a in o:
        if left[(f, c)] > 0: left[(f, c)] -= 1
        else: miss.append((f, c, a))
    return miss, sorted(left.elements())

if __name__ == "__main__":
    lst = "--list" in sys.argv
    for res in [a for a in sys.argv[1:] if a != "--list"]:
        try: o, s, end = load(res)
        except OSError as e: print(os.path.basename(res), "no log", e.filename); continue
        mo, ms = match(o, s)
        print("%-20s %d / %d / %d  (to frame %d)" % (os.path.basename(res.rstrip("/")), len(o) - len(mo), len(o), len(s), end))
        if lst:
            for f, c, a in mo:
                near = [x for x in ms if x[1] == c and abs(x[0] - f) <= 6]
                if near: ms.remove(near[0]); print("  %5d orig clip 0x%02x (%d) from %s, osf at %d (%+d)" % (f, c, c, a, near[0][0], near[0][0] - f))
                else: print("  %5d orig clip 0x%02x (%d) from %s, osf none" % (f, c, c, a))
            for t, c in ms: print("  %5d osf  clip 0x%02x (%d), orig none" % (t, c, c))
