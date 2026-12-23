# blocks.py RESDIR...: 32x32 blocks of each shot against OpenSF's frames around it: one frame must match all of them, pixel for pixel.
# (OPENSF_REPLAY_NEAR=N, up to 40, makes the round keep more than 5 of them on each side.)
# Prints the shots where it does not: the frame that fits most blocks, how many blocks are off it and by how much, and the first few
# (x, y, the frames that would fit). Off by one everywhere for one kind of object = its counter is counted before it is drawn.
import sys,os
import numpy as np
from PIL import Image,ImageChops
B=32
for r in sys.argv[1:]:
    if not os.path.isdir(r+'/orig'): continue
    for n in sorted(os.listdir(r+'/orig')):
        if not n.endswith('.png'): continue
        k=n[:-4]; o=Image.open(f'{r}/orig/{n}').convert('RGB'); F={}
        for d in sorted(range(-40,41),key=abs):
            f=f'{r}/osf/{k}{"" if d==0 else "_"+("m" if d<0 else "p")+str(abs(d))}.png'
            if os.path.exists(f):
                F[d]=ImageChops.difference(o,Image.open(f).convert('RGB')).convert('L')
                if F[d].getextrema()[1]<=8: break  # this frame matches everywhere: no need to look further
        else: d=None
        if d is not None: continue
        F=dict(sorted(F.items()))
        if not F: continue
        v={}
        for d,im in F.items():
            h=(np.asarray(im)[:480,:640]>8).reshape(480//B,B,640//B,B).sum(axis=(1,3))
            for (j,i),c in np.ndenumerate(h): v[i*B,j*B,d]=int(c)
        cells=sorted({(x,y) for x,y,_ in v})
        best=min(F,key=lambda d:(sum(v[x,y,d]>0 for x,y in cells),abs(d)))
        off=[(x,y) for x,y in cells if v[x,y,best]>0]
        if off:
            print(r.rstrip('/').split('/')[-1],k,'frame',best,'blocks off',len(off),'pixels',sum(v[x,y,best] for x,y in off),
                  [(x,y,[d for d in F if v[x,y,d]==0]) for x,y in off[:4]])
