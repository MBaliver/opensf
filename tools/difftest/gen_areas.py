#!/usr/bin/env python3
"""gen_areas.py GAME OUTDIR: input scripts for the areas and enemies of chapters 2 to 4 (GAME is only read).
  cXXXXXXXX.in   every map from 02000000 on (and the 99xxxxxx ones chapter 1 lacks): stand, then walk to the nearest enemy
  k<MODEL>_<n>.in  every kind of enemy (model + AI list + missile) chapter 1 does not have: the spawn moved next to one of them"""
import math, os, struct, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
G, OUT = sys.argv[1:3]
sys.argv = ['x']
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mctpatch.py')).read().replace('\nmain()\n', '\n')
ns = {}; exec(compile(src, 'mctpatch', 'exec'), ns); parse, i32 = ns['parse'], ns['i32']
CH1 = {0, 1, 3, 4, 5, 6, *range(10000, 10006), *range(1000000, 1060000), *range(99000000, 99000007)}

def click(dx, dy):   # the screen point 225 px from the player toward the world offset
    px, py = (dx - dy) * 0.2, (dx + dy) * 0.0792
    n = math.hypot(px, py) or 1
    return round(320 + px * 225 / n), round(246 + py * 200 / n)

HEAD = '# mksave: 6 %d weapon=0 scenario=%d:0\n0 move 320 246\n1000 shot s0\n'
kinds, ch1kinds, maps = {}, set(), []
for s in sorted(os.listdir(G + '/Scenario')):
    f = f'{G}/Scenario/{s}/Scenario.Mct'
    if not (len(s) == 8 and s.isdigit() and os.path.exists(f)): continue
    b = open(f, 'rb').read(); en, sp = parse(b); n = int(s)
    spawn = {i32(b, sp + 4 + 16 * i): struct.unpack_from('<2i', b, sp + 8 + 16 * i) for i in range(i32(b, sp))}
    body = []
    for r, x, t in en:
        if i32(b, r + 4) < 0: continue
        w = struct.unpack_from('<80i', b, t)
        body.append((i32(b, x), i32(b, x + 4)))
        kind = (i32(b, r + 4), bytes(b[t + 64:t + 96]).split(b'\0')[0], w[45])
        if n in CH1: ch1kinds.add(kind)
        else: kinds.setdefault(kind, (n, body[-1]))
    if n not in CH1: maps.append((n, spawn, body))
lvl = lambda n: {2: 45, 3: 70, 4: 95}.get(n // 1000000, 95)
for n, spawn, body in maps:
    if 0 not in spawn: print('no spawn 0:', n); continue
    x, y = spawn[0]
    o = ''.join('%d shot s%d\n' % (4000 + 3000 * k, k + 1) for k in range(2))
    if body:
        ex, ey = min(body, key=lambda e: math.hypot(e[0] - x, e[1] - y))
        c = click(ex - x, ey - y)
        for k in range(4): o += '%d click %d %d\n%d shot w%d\n' % (8000 + 4000 * k, *c, 11500 + 4000 * k, k)
        o += '24500 end\n'
    else: o += '10000 shot s3\n12500 end\n'
    open(f'{OUT}/c{n:08d}.in', 'w').write(f'# area {n:08d}: stand, then walk to the nearest enemy\n' + HEAD % (lvl(n), n) + o)
new = sorted(set(kinds) - ch1kinds)
seen = {}
for k in new:
    n, (x, y) = kinds[k]; i = seen[k[0]] = seen.get(k[0], -1) + 1
    o = ''.join('%d shot s%d\n' % (3000 + 3000 * j, j + 1) for j in range(5))
    open(f'{OUT}/k{k[0]:04d}_{i}.in', 'w').write(
        f'# enemy model {k[0]}, AI {k[1].decode("cp932", "replace")}, missile {k[2]}\n# spawnat: {n:08d} {x - 300} {y - 300}\n' + HEAD % (lvl(n), n) + o + '17500 end\n')
print(len(maps), 'maps', len(new), 'kinds, chapter 1 has', len(ch1kinds))
