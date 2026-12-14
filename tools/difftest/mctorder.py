#!/usr/bin/env python3
"""mctorder.py GAMEDIR [-a]: list the maps whose Scenario.Mct record order differs from id order, per class.

The objects pass 0x429ce0 walks the map's list sorted by object number (0x4298c0 inserts before the first
larger number); the Mct loader 0x427b50 numbers scenery 10000000 + id, people 12000000 + id and enemies
14000000 + id.  OpenSF ticks people in slot (file) order, so a map listed with "npc unsorted" would need a
sort.  Reads Scenario/*/Scenario.Mct (or its .orig, as mctpatch.py leaves it).  -a lists every map.
"""
import struct, sys, glob, os
def i32(b, o): return struct.unpack_from('<i', b, o)[0]
def parse(b):
    o = 16 + 260 + 260 + 12 + 256
    for _ in range(3): o += 4 + 4 * i32(b, o)
    n = i32(b, o); o += 4; objs = []
    for _ in range(n):
        objs.append(i32(b, o)); nl = i32(b, o + 8); o += 12 + nl + (4 if nl > 0 else 0) + 4 * (1 + 2 + 4) + 4 * 11 + 4 * 5 + 16
    def chars(o, tail):
        out = []
        for _ in range(i32(b, o - 4)):
            s = o; nl = i32(b, o + 8); x = o + 12 + nl + (4 if nl > 0 else 0) + 4
            o = x + 28 + 4 + 4 * i32(b, x + 28)
            hl = i32(b, o); o += 4
            if hl: o += 4 + 10 * i32(b, o)
            out.append((i32(b, s), struct.unpack_from('<12i', b, o) if tail == 48 else None)); o += tail
        return out, o
    npcs, o = chars(o + 4, 48)
    en, o = chars(o + 4, 320)
    return objs, npcs, en
for d in sorted(glob.glob(sys.argv[1] + '/Scenario/*/Scenario.Mct')):
    b = open(d + ('.orig' if os.path.exists(d + '.orig') else ''), 'rb').read()
    objs, npcs, en = parse(b)
    scen = d.split('/')[-2]
    out = []
    for name, ids in (('obj', objs), ('npc', [i for i, _ in npcs]), ('enemy', [i for i, _ in en])):
        if ids != sorted(ids): out.append(f'{name}:{len(ids)} unsorted')
        if len(set(ids)) != len(ids): out.append(f'{name}: dup ids')
    wand = [(i, t[1], t[3]) for i, t in npcs if t[10] == 0]
    if out or '-a' in sys.argv: print(scen, ' '.join(out), 'npc ids', [i for i,_ in npcs], 'wanderers(id,speed,idle)', wand)
