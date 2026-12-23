# pose.py RESDIR...: the player's state, its counter and the facing, tick by tick (panim.log of both; the original's row N is
# OpenSF's N + 1): scenes where they part for more than SLIP ticks (the recorder's own slips are one tick long)
import sys,os,collections
SLIP=5; NAME={1:0,2:1,3:2,4:3}   # +0x318 of the original -> OpenSF's chart
for r in sys.argv[1:]:
    try:
        o={int(p[0]):p for p in map(str.split,open(r+'/orig/panim.log'))}; s={int(p[0]):p for p in map(str.split,open(r+'/osf/panim.log'))}
    except OSError: continue
    bad=collections.defaultdict(list)
    for t in o:
        if t+1 not in s: continue
        a,b=o[t],s[t+1]; st=NAME.get(int(a[1]))
        if st is None: continue                       # a blow, a spell, a fall
        if int(b[1])!=st: bad['state'].append(t)
        elif st==0 and int(a[2])!=int(float(b[2]))+1 and int(a[2])!=int(float(b[2])): bad['idle count'].append(t)
        if int(a[8])!=int(b[5]): bad['facing'].append(t)
    out=[f'{k} {len(v)} from {v[0]}' for k,v in bad.items() if len(v)>SLIP]
    if out: print(os.path.basename(r),'; '.join(out))
