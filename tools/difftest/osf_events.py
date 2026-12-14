#!/usr/bin/env python3
"""OpenSF's replay script from the original's run: osf_events.py INPUT.in ORIG_DIR > replay.in
Every event fires at the tick it fired at in the original (events.log `tick+N`, N ms = N * 33), not at its planned time.
A mouse press or release is moved to the frame the game took it (input.log of tickrun.py: the held word of the button
changed in frame F, so the event goes to tick F - t0 - 1, the usual one-frame step from firing to taking): the
original sometimes takes a press 2..3 frames after it fired, run to run, and that is the probe, not the game.
With OSF_LAG=N (sfplay delays every event N ticks) a shot is written N ticks earlier, so it still pictures its tick."""
import os, re, sys

def main():
    src, orig = sys.argv[1], sys.argv[2]
    ev = open(orig + "/events.log").read().split("\n")
    t0 = 0
    for ln in ev:
        m = re.search(r"engine tick at t0: (-?\d+)", ln)
        if m: t0 = int(m.group(1))
    taken = {1: [], 3: []}          # button -> [(frame, held)] when the held word changed
    try:
        last = {1: 0, 3: 0}
        for ln in open(orig + "/input.log"):
            f, lh, _, rh, _ = map(int, ln.split())
            for b, h in ((1, lh), (3, rh)):
                if h != last[b]: taken[b].append((f, h)); last[b] = h
    except FileNotFoundError:
        pass
    out, last_t = [], 0
    lag = int(os.environ.get("OSF_LAG") or 0)
    for ln in ev:
        p = ln.split()
        if len(p) < 4 or ln.startswith("#") or not p[0].isdigit(): continue
        op = p[3]
        # no tick (the probe could not read the counter: tick+-1): the planned time
        n = int(p[2][5:]) if re.fullmatch(r"tick\+\d+", p[2]) else (int(p[0]) + 16) // 33
        if op in ("down", "up") and p[4] in ("1", "3"):
            b = int(p[4])
            want = 1 if op == "down" else 0
            # the first change of the held word to `want` at or after the firing frame (within 10 frames)
            hit = [f for f, h in taken[b] if h == want and t0 + n <= f <= t0 + n + 10]
            if hit: n = hit[0] - t0 - 1
            p[4] = "r" if b == 3 else "l"
        # OSF_LAG (compare.sh) makes every event act a tick later; a shot is a picture, not an input: it stays on its tick
        if op == "shot": n -= lag
        t = max(n * 33, last_t)
        last_t = t
        out.append(" ".join([str(t), op] + p[4:]))
    end = [ln.split()[0] for ln in open(src) if re.match(r"\s*\d+\s+end\b", ln)]
    if end: out.append("%d end" % max(int(end[-1]), last_t))
    print("\n".join(out))

main()
