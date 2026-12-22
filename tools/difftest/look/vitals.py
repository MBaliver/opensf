# vitals.py RESDIR...: HP and MP of the player, tick by tick (orig pstat.log, osf panim.log): the first ticks that differ
import sys,os
for r in sys.argv[1:]:
    n=os.path.basename(r)
    try:
        o={int(l.split()[0]):tuple(map(int,(l.split()[14],l.split()[16]))) for l in open(r+'/orig/pstat.log')}
        s={int(p[0]):(int(p[6]),int(p[7])) for p in map(str.split,open(r+'/osf/panim.log'))}
    except Exception as e: print(n,'ERR',e); continue
    best=None
    for lag in (0,1,2):
        b=[(t,o[t],s[t+lag]) for t in sorted(o) if t+lag in s and o[t]!=s[t+lag]]
        if best is None or len(b)<len(best[1]): best=(lag,b)
    print(n,'lag',best[0],'ticks',len(o),'differ',len(best[1]),best[1][:4])
