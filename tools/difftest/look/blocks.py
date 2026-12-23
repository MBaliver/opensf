# blocks.py RESDIR...: 32x32 blocks of each shot against OpenSF's frames around it: one frame must match all of them, pixel for pixel.
# (OPENSF_REPLAY_NEAR=N, up to 40, makes the round keep more than 5 of them on each side.)
# Prints the shots where it does not: the frame that fits most blocks, how many blocks are off it and by how much, and the first few
# (x, y, the frames that would fit). Off by one everywhere for one kind of object = its counter is counted before it is drawn.
import sys,os,collections
from PIL import Image,ImageChops
B=32
for r in sys.argv[1:]:
    if not os.path.isdir(r+'/orig'): continue
    for n in sorted(os.listdir(r+'/orig')):
        if not n.endswith('.png'): continue
        k=n[:-4]; o=Image.open(f'{r}/orig/{n}').convert('RGB'); F={}
        for d in range(-40,41):
            f=f'{r}/osf/{k}{"" if d==0 else "_"+("m" if d<0 else "p")+str(abs(d))}.png'
            if os.path.exists(f): F[d]=ImageChops.difference(o,Image.open(f).convert('RGB')).convert('L')
        if not F: continue
        v={}
        for y in range(0,480,B):
            for x in range(0,640,B):
                for d,im in F.items():
                    h=im.crop((x,y,x+B,y+B)).histogram(); v[x,y,d]=sum(h[9:])
        cells=sorted({(x,y) for x,y,_ in v})
        best=min(F,key=lambda d:(sum(v[x,y,d]>0 for x,y in cells),abs(d)))
        off=[(x,y) for x,y in cells if v[x,y,best]>0]
        if off:
            print(r.rstrip('/').split('/')[-1],k,'frame',best,'blocks off',len(off),'pixels',sum(v[x,y,best] for x,y in off),
                  [(x,y,[d for d in F if v[x,y,d]==0]) for x,y in off[:4]])
