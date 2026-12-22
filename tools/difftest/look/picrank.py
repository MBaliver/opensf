# picrank.py MIN RES...: every shot whose picture differs by MIN % or more (best nearby frame), worst first
import re,sys,os
out=[]
for r in sys.argv[2:]:
    try: L=open(r+'/report.md').read().split('\n')
    except OSError: continue
    for l in L:
        c=[x.strip() for x in l.strip('| ').split('|')]
        if len(c)>=10 and re.fullmatch(r'[a-z]+\d+\w*',c[0]) and 'tick' in c[2] and c[4].replace('.','').isdigit():
            v=float(c[4]); 
            if v>=float(sys.argv[1]): out.append((v,os.path.basename(r),c[0],c[3],c[5],c[6],c[7]))
for o in sorted(out,reverse=True): print(*o)
