#!/usr/bin/env python3
"""mctpatch.py MCT [--spawn X Y] [--boss ATK HP] [--park R] [--list]
Patch a SANDBOX copy of a Scenario.Mct so a boss map is reachable in a short scenario (compare.sh's `# spawnat:` and
`# bosspatch:` lines). The pristine file is kept as MCT.orig (made on first use) and every patch starts from it.
  --spawn X Y   spawn entry 0 moved to (X, Y)
  --boss ATK HP every rank-100 enemy (tail word 8) gets melee and spell powers (words 24..26, 36..38, non-zero ones) ATK and HP (word 9) HP
  --park R      every enemy with a body within R of spawn 0 (after --spawn) moved onto the spot of the enemy farthest
                from it, where they sleep: a field-object scenario then meets no walker (compare.sh's `# park: R`)
  --list        print the spawns and the enemies (id, char, AI, rank, HP, melee powers, position)"""
import os, shutil, struct, sys

def i32(b, o): return struct.unpack_from('<i', b, o)[0]

def parse(b):
    """-> (enemies [(record offset, x offset, tail offset)], spawn list offset)"""
    o = 16 + 260 + 260 + 12 + 256
    for _ in range(3): o += 4 + 4 * i32(b, o)
    n = i32(b, o); o += 4
    for _ in range(n):
        nl = i32(b, o + 8); o += 12 + nl + (4 if nl > 0 else 0) + 4 * (1 + 2 + 4) + 4 * 11 + 4 * 5 + 16
    def chars(o, tail):
        out = []
        for _ in range(i32(b, o - 4)):
            s = o; nl = i32(b, o + 8); x = o + 12 + nl + (4 if nl > 0 else 0) + 4
            o = x + 28 + 4 + 4 * i32(b, x + 28)
            hl = i32(b, o); o += 4
            if hl: o += 4 + 10 * i32(b, o)
            out.append((s, x, o)); o += tail
        return out, o
    _, o = chars(o + 4, 48)
    en, o = chars(o + 4, 320)
    assert i32(b, o) == 0, 'placed items present'   # n_extra: 0 in all 36 shipped maps
    return en, o + 4

def main():
    a = sys.argv[1:]
    if not a: sys.exit(__doc__)
    m = a.pop(0)
    if not os.path.exists(m + '.orig'): shutil.copy(m, m + '.orig')
    b = bytearray(open(m + '.orig', 'rb').read())
    en, sp = parse(b)
    assert sp + 4 + 16 * i32(b, sp) + 12 == len(b), 'parse did not reach the end'
    dirty = False
    while a:
        k = a.pop(0)
        if k == '--list':
            for i in range(i32(b, sp)): print('spawn', *struct.unpack_from('<4i', b, sp + 4 + 16 * i))
            for s, x, t in en:
                w = struct.unpack_from('<80i', b, t)
                ai = bytes(b[t + 64:t + 96]).split(b'\0')[0].decode('cp932', 'replace')
                print('enemy', i32(b, s), i32(b, s + 4), ai, 'rank', w[8], 'hp', w[9], 'atk', w[24:27], 'spells', w[33:36], w[36:39], 'at', i32(b, x), i32(b, x + 4))
        elif k == '--spawn':
            x, y = int(a.pop(0)), int(a.pop(0)); dirty = True
            for i in range(i32(b, sp)):
                if i32(b, sp + 4 + 16 * i) == 0: struct.pack_into('<2i', b, sp + 8 + 16 * i, x, y)
        elif k == '--park':
            r = int(a.pop(0)); dirty = True
            sx, sy = next(struct.unpack_from('<2i', b, sp + 8 + 16 * i) for i in range(i32(b, sp)) if i32(b, sp + 4 + 16 * i) == 0)
            body = [x for s, x, t in en if i32(b, s + 4) >= 0]
            d2 = lambda x: (i32(b, x) - sx) ** 2 + (i32(b, x + 4) - sy) ** 2
            far = struct.unpack_from('<2i', b, max(body, key=d2))
            for x in body:
                if d2(x) < r * r: struct.pack_into('<2i', b, x, *far)
        elif k == '--boss':
            atk, hp = int(a.pop(0)), int(a.pop(0)); dirty = True
            for _, _, t in en:
                if i32(b, t + 32) != 100: continue
                struct.pack_into('<i', b, t + 36, hp)
                for w in list(range(24, 27)) + list(range(36, 39)):
                    if i32(b, t + 4 * w): struct.pack_into('<i', b, t + 4 * w, atk)
        else: sys.exit('unknown ' + k)
    # a new file renamed over the old one: never writes through a link into the game folder the copy came from
    if dirty: open(m + '.new', 'wb').write(b); os.replace(m + '.new', m)

main()
