# phase.py RESDIR SHOT x0 y0 x1 y1 [...]: per region, the % of pixels that differ for each OpenSF frame m5..p5
import sys,numpy as np
from PIL import Image
r,s=sys.argv[1:3]; a=[int(x) for x in sys.argv[3:]]
L=lambda p: np.asarray(Image.open(p).convert('RGB')).astype(int)
o=L(f'{r}/orig/{s}.png')
for i in range(0,len(a),4):
    x0,y0,x1,y1=a[i:i+4]; out=[]
    for k in ['_m5','_m4','_m3','_m2','_m1','','_p1','_p2','_p3','_p4','_p5']:
        try: b=L(f'{r}/osf/{s}{k}.png')
        except OSError: continue
        d=(np.abs(o-b).max(axis=2)>24)[y0:y1,x0:x1]; out.append('%s %.1f'%(k or '0',100*d.mean()))
    print((x0,y0,x1,y1),'  '.join(out))
