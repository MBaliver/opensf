#!/usr/bin/env python3
"""Build or refresh docs/re/catalog.csv, the function catalog of the original engine.

One row per function of ShadowFlare.exe and of the engine DLLs, from the Ghidra
export (decomp/<binary>.c, "// ===== NAME @ ADDR" headers). Measured columns are
recomputed on every run; the hand-written columns (subsystem, name, status,
opensf, summary) are kept from the existing catalog.

    tools/re_catalog.py DECOMP_DIR            # writes docs/re/catalog.csv
    tools/re_catalog.py DECOMP_DIR --stats    # also prints the progress per binary

Columns
  bin        binary file name
  addr       entry point, hex
  ghidra     Ghidra's name (FUN_xxxxxxxx until renamed)
  lines      lines of decompiled C
  bytes      distance to the next function (code size, upper bound)
  callers    functions of the same binary that reference it
  callees    functions of the same binary it references
  depth      calls from the game's roots (exe only; -1 = not reached)
  subsystem  hand-written: combat, spells, items, ui, ai, partner, world, save, audio, script, net, boot, util, crt
  name       hand-written: a readable name (applied to Ghidra by ApplyCatalog.java)
  status     library | unread | read | documented | implemented | verified
  opensf     hand-written: the OpenSF function(s) that reproduce it
  summary    hand-written: one line on what it does

Status meaning
  library      C runtime, MFC, import stubs, exception unwinding: not game code
  unread       nobody has read it yet
  read         read and understood; notes not yet in docs/formats.md
  documented   its behaviour is written in docs/formats.md (seeded: its address is cited there)
  implemented  OpenSF reproduces it (opensf column filled)
  verified     OpenSF checked against it (headless test or side-by-side)
The seeding only ever raises a status from unread to read/documented; a hand-set
status is never lowered.
"""
import bisect
import csv
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'docs', 're', 'catalog.csv')
COLS = ['bin', 'addr', 'ghidra', 'lines', 'bytes', 'callers', 'callees', 'depth',
        'subsystem', 'name', 'status', 'opensf', 'summary']
HAND = ['subsystem', 'name', 'status', 'opensf', 'summary']
RANK = {s: i for i, s in enumerate(['unread', 'read', 'documented', 'implemented', 'verified'])}
LIB = re.compile(r'^(_|Unwind@|Catch@|FID_|entry$|operator|Rtl|Imm|RK_[A-Z]|`|\$)')
EXE_CODE_END = 0x467830          # import thunks and the C runtime start here
EXE_ROOTS = [0x41e4f0,           # game frame tick
             0x4023d0,           # state switcher: title / select / game
             0x402b30]           # window procedure


def parse(path):
    src = open(path, errors='ignore').read()
    parts = re.split(r'^// ===== (\S+) @ ([0-9a-f]{8})\n', src, flags=re.M)
    fns = [(int(parts[i + 1], 16), parts[i], parts[i + 2]) for i in range(1, len(parts), 3)]
    fns.sort()
    return fns


def citations():
    """Addresses cited in the docs and in the code, as two sets of ints."""
    out = {}
    for kind, pats in (('docs', ['docs/**/*.md']), ('code', ['src/**/*.c', 'src/**/*.h'])):
        s = set()
        for pat in pats:
            for f in glob.glob(os.path.join(ROOT, pat), recursive=True):
                if f.endswith(os.path.join('re', 'catalog.csv')):
                    continue
                for h in re.findall(r'(?:0x|FUN_)([0-9a-fA-F]{6,8})\b', open(f, errors='ignore').read()):
                    s.add(int(h, 16))
        out[kind] = s
    return out


def main():
    if len(sys.argv) < 2 or sys.argv[1].startswith('-') or not os.path.isdir(sys.argv[1]):
        sys.exit(__doc__)
    ddir = sys.argv[1]
    if not glob.glob(os.path.join(ddir, '*.c')):
        sys.exit('no decomp .c files in %s; the catalog was not touched' % ddir)
    old = {}
    if os.path.exists(OUT):
        with open(OUT, newline='') as f:
            for r in csv.DictReader(f):
                old[(r['bin'], r['addr'])] = r
    cite = citations()
    rows = []
    for path in sorted(glob.glob(os.path.join(ddir, '*.c'))):
        binname = os.path.basename(path)[:-2]
        exe = binname.lower().endswith('.exe')
        fns = parse(path)
        starts = [a for a, _, _ in fns]
        addrset = set(starts)

        def owner(addr):
            i = bisect.bisect_right(starts, addr) - 1
            return starts[i] if i >= 0 else None

        callees = {}
        for a, _, body in fns:
            refs = {int(x, 16) for x in re.findall(r'(?:FUN|LAB|thunk_FUN)_([0-9a-f]{8})', body)}
            callees[a] = {r for r in refs if r in addrset and r != a}
        callers = {a: 0 for a in starts}
        for a in starts:
            for c in callees[a]:
                callers[c] += 1
        depth = {}
        if exe:
            frontier = [r for r in EXE_ROOTS if r in addrset]
            for r in frontier:
                depth[r] = 0
            while frontier:
                nxt = []
                for a in frontier:
                    for c in callees[a]:
                        if c not in depth:
                            depth[c] = depth[a] + 1
                            nxt.append(c)
                frontier = nxt
        # cited addresses that fall inside a function count for that function
        cited_docs, cited_code = set(), set()
        if exe:
            for h in cite['docs']:
                if 0x401000 <= h < EXE_CODE_END and owner(h) is not None:
                    cited_docs.add(owner(h))
            for h in cite['code']:
                if 0x401000 <= h < EXE_CODE_END and owner(h) is not None:
                    cited_code.add(owner(h))
        for k, (a, name, body) in enumerate(fns):
            nxt = fns[k + 1][0] if k + 1 < len(fns) else a
            lib = bool(LIB.match(name)) or (exe and a >= EXE_CODE_END)
            key = (binname, '%08x' % a)
            r = {c: '' for c in COLS}
            prev = old.get(key, {})
            for c in HAND:
                r[c] = prev.get(c, '')
            seed = 'library' if lib else ('documented' if a in cited_docs else
                                          'read' if a in cited_code else 'unread')
            if not r['status']:
                r['status'] = seed
            elif r['status'] in RANK and seed in RANK and RANK[seed] > RANK[r['status']]:
                r['status'] = seed
            if lib and not r['subsystem']:
                r['subsystem'] = 'crt'
            r.update(bin=binname, addr='%08x' % a, ghidra=name, lines=body.count('\n'),
                     bytes=nxt - a, callers=callers[a], callees=len(callees[a]),
                     depth=depth.get(a, -1) if exe else -1)
            rows.append(r)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=COLS)
        w.writeheader()
        w.writerows(rows)
    if '--stats' in sys.argv:
        bins = sorted({r['bin'] for r in rows}, key=lambda b: (not b.endswith('.exe'), b))
        order = ['unread', 'read', 'documented', 'implemented', 'verified']
        print('%-26s %5s ' % ('binary', 'game') + ' '.join('%11s' % s for s in order))
        for b in bins:
            g = [r for r in rows if r['bin'] == b and r['status'] != 'library']
            print('%-26s %5d ' % (b, len(g)) + ' '.join('%11d' % sum(r['status'] == s for r in g) for s in order))
    print('wrote %s (%d rows)' % (os.path.relpath(OUT, ROOT), len(rows)))


if __name__ == '__main__':
    main()
