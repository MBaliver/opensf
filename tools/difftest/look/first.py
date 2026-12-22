# first.py RESDIR...: for the first shot, which OpenSF frame matches the compass, the HUD bars and the world
import sys,glob,os,numpy as np
from PIL import Image
L=lambda p: np.asarray(Image.open(p).convert('RGB')).astype(int)
R={'comp':(10,10,90,68),'bars':(81,424,310,456),'world':(200,110,440,380)}
for r in sys.argv[1:]:
    ss=sorted(glob.glob(r+'/orig/*.png'),key=os.path.getmtime)
    if not ss: continue
    s=os.path.basename(ss[0])[:-4]; o=L(ss[0]); res={k:[] for k in R}
    for i,k in enumerate(['_m5','_m4','_m3','_m2','_m1','','_p1','_p2','_p3','_p4','_p5']):
        try: b=L(f'{r}/osf/{s}{k}.png')
        except OSError: continue
        for n,(x0,y0,x1,y1) in R.items(): res[n].append((round(np.abs(o-b)[y0:y1,x0:x1].mean(),2),i-5))
    print(os.path.basename(r),s,' '.join(f"{n}:{[f for d,f in sorted(v) if d<=min(v)[0]+0.005]}({min(v)[0]})" for n,v in res.items()))
