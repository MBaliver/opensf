#!/usr/bin/env python3
"""compare.py NAME RESULTDIR SFINFO INPUT: compare RESULTDIR/orig with RESULTDIR/osf (see compare.sh).
Writes RESULTDIR/report.md and RESULTDIR/diff_<shot>.png (original | OpenSF | difference)."""
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

HUD_Y = 405          # rows from here down are the bottom bar (HP/MP, belt, buttons)
TOL = 24             # a pixel differs when any channel is off by more than this


def sfinfo(sfinfo_bin, path):
    if not os.path.exists(path):
        return None
    out = subprocess.run([sfinfo_bin, "-v", path], capture_output=True, text=True).stdout
    return out.splitlines()


def parse_save(lines):
    """label -> text. 'stats' and 'vars' lines are split per index so one number differing is named."""
    d = {}
    for ln in lines:
        if ln.startswith("ok "):
            ln = re.sub(r"^ok\s+\S+\s+ssv\s+", "summary ", ln)
        toks = ln.split()
        if not toks:
            continue
        if toks[0] == "stats":
            for i, v in enumerate(toks[1:]):
                d["stats[%d]" % i] = v
            continue
        label = toks[0]
        if len(toks) > 1 and toks[1].isdigit():
            label += " " + toks[1]
            rest = " ".join(toks[2:])
        else:
            rest = " ".join(toks[1:])
        d[label] = rest
    return d


def compare_saves(sfinfo_bin, seed, orig, osf):
    L = []
    s, a, b = (sfinfo(sfinfo_bin, p) for p in (seed, orig, osf))
    if a is None or b is None:
        L.append("- save missing: original %s, OpenSF %s" % ("ok" if a else "MISSING", "ok" if b else "MISSING"))
        return L, 0
    ds, da, db = parse_save(s or []), parse_save(a), parse_save(b)
    keys = sorted(set(da) | set(db), key=lambda k: (re.sub(r"\[.*|\s.*", "", k), int(re.findall(r"\d+", k)[0]) if re.findall(r"\d+", k) else -1))
    # bag/belt: the original re-orders the item list when it writes; compare as multisets too
    diffs = 0
    L.append("| field | seed (input) | original | OpenSF | |")
    L.append("|---|---|---|---|---|")
    for k in keys:
        va, vb, vs = da.get(k, "-"), db.get(k, "-"), ds.get(k, "-")
        if va == vb:
            continue
        diffs += 1
        L.append("| %s | %s | %s | %s | %s |" % (k, vs, va, vb, "orig=seed" if va == vs else "osf=seed" if vb == vs else "both changed"))
    def items(d, pre):
        return sorted(re.sub(r"cell=\(\d+,\d+\)", "", v) for k, v in d.items() if k.startswith(pre + " "))
    for pre in ("bag", "belt"):
        same = items(da, pre) == items(db, pre)
        L.append("")
        L.append("- %s items as a multiset (ignoring order and cell): %s" % (pre, "SAME" if same else "DIFFERENT"))
    return L, diffs


def load(p):
    return np.asarray(Image.open(p).convert("RGB"), dtype=np.int16)


def shot_diff(res, name):
    po, ps = os.path.join(res, "orig", name + ".png"), os.path.join(res, "osf", name + ".png")
    if not (os.path.exists(po) and os.path.exists(ps)):
        return None
    a = load(po)
    # the original's picture is the frame of the event's tick or a neighbour (README): of OpenSF's frame at that
    # tick and the ones either side (NAME_m1..m5, NAME_p1..p5) the closest one is compared
    best = None
    for suf in [""] + ["_%s%d" % (c, k) for k in range(1, 6) for c in "pm"]:
        pv = os.path.join(res, "osf", name + suf + ".png")
        if not os.path.exists(pv):
            continue
        bv = load(pv)
        e = float((np.abs(a - bv).max(axis=2) > TOL).mean())
        if best is None or e < best[0] - 1e-9:
            best = (e, bv, suf)
    b = best[1]
    d = np.abs(a - b).max(axis=2) > TOL
    world = d[:HUD_Y]
    r = {
        "all": 100.0 * d.mean(),
        "world": 100.0 * world.mean(),
        "hud": 100.0 * d[HUD_Y:].mean(),
        "variant": best[2] or "0",
        "mad": float(np.abs(a - b)[:HUD_Y].mean()),
        "bright_o": float(a[:HUD_Y].mean()),
        "bright_s": float(b[:HUD_Y].mean()),
    }
    dx, dy, conf = shift(a, b)
    wa, wb = a[:HUD_Y], b[:HUD_Y]
    wb2 = np.roll(wb, (dy, dx), axis=(0, 1))
    ys, xs = slice(max(dy, 0), HUD_Y + min(dy, 0)), slice(max(dx, 0), 640 + min(dx, 0))
    al = np.abs(wa[ys, xs] - wb2[ys, xs]).max(axis=2) > TOL
    r["shift"] = (dx, dy, conf)
    r["aligned"] = 100.0 * al.mean()
    vis = np.zeros_like(a, dtype=np.uint8)
    vis[..., 0] = np.clip(np.abs(a - b).max(axis=2) * 2, 0, 255)
    sheet = np.concatenate([a.astype(np.uint8), b.astype(np.uint8), vis], axis=1)
    Image.fromarray(sheet).save(os.path.join(res, "diff_%s.png" % name))
    return r


def shift(a, b):
    """(dx, dy) the picture b is scrolled against a, by phase correlation of the world area."""
    ga = a[:HUD_Y].mean(axis=2)
    gb = b[:HUD_Y].mean(axis=2)
    ga = ga - ga.mean(); gb = gb - gb.mean()
    F = np.fft.fft2(ga) * np.conj(np.fft.fft2(gb))
    F /= np.abs(F) + 1e-9
    c = np.fft.ifft2(F).real
    y, x = np.unravel_index(np.argmax(c), c.shape)
    h, w = c.shape
    return (x if x < w // 2 else x - w), (y if y < h // 2 else y - h), float(c.max())


def parse_events(path):
    ev = {}
    if not os.path.exists(path):
        return ev
    for ln in open(path):
        p = ln.split()
        if len(p) >= 4 and p[0].isdigit() and p[2].startswith("tick+") and p[3] == "shot":   # t at tick+N shot NAME
            ev[p[4]] = (int(p[0]), int(p[1]), int(p[2][5:]))
        elif len(p) >= 3 and p[0].isdigit() and p[2] == "shot":                              # the old wall-clock format
            ev[p[3]] = (int(p[0]), int(p[1]), -1)
    return ev


def parse_rng(path):
    """tick -> draws; the original's file has one column per candidate thread block: the logic thread is the one
    that grew most (the others stay constant)."""
    if not os.path.exists(path):
        return {}
    rows = [ln.split() for ln in open(path) if ln.strip()]
    if not rows:
        return {}
    ncol = min(len(r) for r in rows) - 1
    if ncol < 1:
        return {}
    best = max(range(ncol), key=lambda c: int(rows[-1][1 + c]) - int(rows[0][1 + c]))
    return {int(r[0]): int(r[1 + best]) for r in rows}


def nearest(d, t):
    """draws at tick t, or at the closest tick logged within 3"""
    for dt in (0, -1, 1, -2, 2, -3, 3):
        if t + dt in d:
            return d[t + dt]
    return "?"


def parse_osf_log(path):
    ticks, order = {}, []
    if not os.path.exists(path):
        return ticks, ""
    txt = open(path, errors="replace").read()
    for m in re.finditer(r"replay: shot (\S+?)\.ppm\n(?:replay: shot \S+_m\d\.ppm\n)*replay: shot at tick (\d+) \(world ticks (\d+), (\d+) ms\)", txt):
        nm = os.path.basename(m.group(1))
        ticks[nm] = (int(m.group(2)), int(m.group(3)), int(m.group(4)))
    rc = re.findall(r"^rc=(\d+)", txt, re.M)
    return ticks, rc[-1] if rc else "?"


def main():
    name, res, sfinfo_bin, inp = sys.argv[1:5]
    shots = [l.split()[2] for l in open(inp) if re.match(r"\s*\d+\s+shot\s+\S+", l.split("#")[0])]
    out = ["# difftest report: %s" % name, "", "Input: `%s`. Original = Wine + the unpatched ShadowFlare.exe, OpenSF = `sfplay --replay`." % inp, ""]

    out.append("## 1. Saves (field by field, `sfinfo -v`)")
    seed = os.path.join(os.environ.get("DIFFTEST_SEED") or os.path.join(os.path.dirname(os.path.dirname(res)), "seed"), "0000.Ssv")
    L, nd = compare_saves(sfinfo_bin, seed, os.path.join(res, "orig", "Save", "0000.Ssv"), os.path.join(res, "osf", "Save", "0000.Ssv"))
    out += L if nd or len(L) > 1 else ["- identical"]
    out.append("")

    out.append("## 2. Screenshots (pixel diff, tolerance %d/255 per channel; HUD = rows >= %d excluded from `world`)" % (TOL, HUD_Y))
    out.append("")
    out.append("| shot | planned ms | orig actual ms | OpenSF tick (ms) | all % | world % | HUD % | mean abs diff (world) | scroll offset OpenSF vs orig (dx,dy) c | world % after that offset |")
    out.append("|---|---|---|---|---|---|---|---|---|---|")
    planned = {}
    for l in open(inp):
        m = re.match(r"\s*(\d+)\s+shot\s+(\S+)", l.split("#")[0])
        if m:
            planned[m.group(2)] = int(m.group(1))
    evo = parse_events(os.path.join(res, "orig", "events.log"))
    tko, rc = parse_osf_log(os.path.join(res, "osf", "osf.log"))
    for s in shots:
        r = shot_diff(res, s)
        o = evo.get(s, ("?", "?", -1))
        o = "%s (tick %d)" % (o[1], o[2]) if o[2] >= 0 else o[1]
        t = tko.get(s)
        tt = "%d (%d)" % (t[0], t[0] * 33) if t else "?"
        if r is None:
            out.append("| %s | %d | %s | %s | missing | | | | | |" % (s, planned[s], o, tt))
        else:
            out.append("| %s | %d | %s | %s%s | %.1f | %.1f | %.1f | %.1f | (%d,%d) c=%.2f | %.1f |" % (s, planned[s], o, tt, "" if r["variant"] == "0" else " frame " + r["variant"][1:], r["all"], r["world"], r["hud"], r["mad"], r["shift"][0], r["shift"][1], r["shift"][2], r["aligned"]))
    out.append("")
    out.append("Side-by-side pictures (original | OpenSF | difference x2): `diff_<shot>.png` in this folder.")
    out.append("")

    out.append("## 3. Timing")
    out.append("")
    out.append("OpenSF: logic tick = 33 ms of the replay clock (ticks counted per frame). exit code of sfplay: %s." % rc)
    if tko:
        drift = [(s, tko[s][0] * 33 - planned[s]) for s in shots if s in tko]
        out.append("- OpenSF shot time minus planned (ms): " + ", ".join("%s %+d" % x for x in drift))
    jit = [(s, evo[s][1] - evo[s][0]) for s in shots if s in evo]
    if jit:
        out.append("- original: wall ms the shot was taken minus planned: " + ", ".join("%s %+d" % x for x in jit))
    if tko and len(tko) > 1:
        ks = sorted(tko, key=lambda k: tko[k][0])
        t0_, t1_ = tko[ks[0]], tko[ks[-1]]
        if t1_[0] > t0_[0]:
            out.append("- OpenSF real time per logic tick over the run: %.2f ms (the tick is 33 ms: %d ticks in %d ms of wall clock)" % ((t1_[2] - t0_[2]) / (t1_[0] - t0_[0]), t1_[0] - t0_[0], t1_[2] - t0_[2]))
    # scroll speed between consecutive shots (the camera follows the player)
    prev = None
    rows = []
    for s in shots:
        po, ps = os.path.join(res, "orig", s + ".png"), os.path.join(res, "osf", s + ".png")
        if not (os.path.exists(po) and os.path.exists(ps)) or s not in evo or s not in tko:
            prev = None
            continue
        a, b = load(po), load(ps)
        if prev is not None:
            ps_, (pa, pb) = prev
            dto = evo[s][1] - evo[ps_][1]
            dts = (tko[s][0] - tko[ps_][0]) * 33
            ra, rb = shift(pa, a), shift(pb, b)
            if (ra[0] or ra[1] or rb[0] or rb[1]) and (ra[2] > 0.08 or rb[2] > 0.08):
                va = (ra[0] ** 2 + ra[1] ** 2) ** 0.5 / dto * 1000
                vb = (rb[0] ** 2 + rb[1] ** 2) ** 0.5 / dts * 1000
                rows.append("| %s -> %s | %d | (%d,%d) c=%.2f | %.0f | %d | (%d,%d) c=%.2f | %.0f |" % (ps_, s, dto, ra[0], ra[1], ra[2], va, dts, rb[0], rb[1], rb[2], vb))
        prev = (s, (a, b))
    if rows:
        out.append("")
        out.append("Camera scroll between consecutive shots (phase correlation of the world area; c = confidence; the camera follows the player, so px/s is the walking speed; pairs where neither side moved are omitted; the original's dt is wall time, OpenSF's is ticks x 33 ms):")
        out.append("")
        out.append("| pair | orig dt ms | orig (dx,dy) | orig px/s | OpenSF dt ms | OpenSF (dx,dy) | OpenSF px/s |")
        out.append("|---|---|---|---|---|---|---|")
        out += rows
    # ---- the rand() stream: draws so far, at the shots' ticks (orig: tickrun.py's rng.log; OpenSF: OPENSF_RNG_LOG) ----
    ro, rs = parse_rng(os.path.join(res, "orig", "rng.log")), parse_rng(os.path.join(res, "osf", "rng.log"))
    if ro and rs:
        out.append("")
        out.append("## 4. The rand() stream")
        out.append("")
        out.append("Number of `rand()` calls so far (the original's logic-thread holdrand read from process memory, as the number of LCG steps from seed 1; OpenSF's `sf_crt.draws`). The original's tick is its frame counter (0 at its session start, the load); OpenSF's tick k is the original's frame k - 1, and the two are read at the same state (the log line of tick N). The original's probe only finds the thread's counter at about tick 28, so earlier shots show `?`. OpenSF's `OPENSF_REPLAY_T0` makes its script clock start at the original's t0 tick, so an event meets the same state.")
        out.append("")
        out.append("| shot | orig tick | orig draws | OpenSF tick | OpenSF draws | difference |")
        out.append("|---|---|---|---|---|---|")
        t0 = 0
        for ln in open(os.path.join(res, "orig", "events.log")):
            m = re.search(r"engine tick at t0: (-?\d+)", ln)
            if m:
                t0 = int(m.group(1))
        for s in shots:
            if s in evo and evo[s][2] >= 0 and s in tko:
                ot, st_ = evo[s][2] + t0, tko[s][0]
                # both logs are written when the tick counter moves to N, with the draws of the ticks before it:
                # the original's log at its tick N is the state after its frame N-1, OpenSF's line N the state after
                # its tick N (which is the original's frame N-1), so equal numbers are the same moment
                od, sd = nearest(ro, ot), nearest(rs, ot)
                out.append("| %s | %d | %s | %d (shot at %d) | %s | %s |" % (s, ot, od, ot, st_, sd, od - sd if isinstance(od, int) and isinstance(sd, int) else "?"))
        out.append("")
        out.append("A constant difference is draws made before the script's t0 (load); a growing one is a per-tick difference. The sparks of the HUD bars (`0x4039f0`) are about 120 draws a tick in both.")
    open(os.path.join(res, "report.md"), "w").write("\n".join(out) + "\n")
    print("\n".join(out))


if __name__ == "__main__":
    main()
