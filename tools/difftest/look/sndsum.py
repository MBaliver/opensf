# sndsum.py RES...: over all scenarios, per clip: matched, only in the original, only in OpenSF, off by a few ticks
import sys,collections,os
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')); import sounds
T=collections.defaultdict(lambda:[0,0,0,collections.Counter(),collections.Counter()])
for r in sys.argv[1:]:
    try: o,s,e=sounds.load(r)
    except Exception as x: continue
    n=os.path.basename(r); miss,left=sounds.match(o,s); left=list(left)
    for f,c,a in o: T[c][0]+=1
    for f,c,a in miss:
        near=[x for x in left if x[1]==c and abs(x[0]-f)<=4]
        if near: x=min(near,key=lambda x:abs(x[0]-f)); left.remove(x); T[c][3][x[0]-f]+=1; T[c][4][n]+=1
        else: T[c][1]+=1; T[c][4][n]+=1
    for x in left: T[x[1]][2]+=1; T[x[1]][4][n]+=1
for c,(n,m,l,d,w) in sorted(T.items()):
    if m or l or d: print(f'clip {c:#x} orig {n} missing {m} extra {l} shifted {dict(d)} in {dict(w.most_common(5))}')
