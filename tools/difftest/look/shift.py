# shift.py RESDIR SHOT x0 y0 x1 y1: best (frame, dx, dy) of OpenSF for that region of the original
import sys,numpy as np
from PIL import Image
r,s=sys.argv[1:3]; x0,y0,x1,y1=map(int,sys.argv[3:7]); L=lambda p: np.asarray(Image.open(p).convert('RGB')).astype(int)
o=L(f'{r}/orig/{s}.png')[y0:y1,x0:x1]; out=[]
for k in ['_m5','_m4','_m3','_m2','_m1','','_p1','_p2','_p3','_p4','_p5']:
    try: b=L(f'{r}/osf/{s}{k}.png')
    except OSError: continue
    for dx in range(-6,7):
        for dy in range(-8,9):
            if not(0<=y0+dy and y1+dy<=480 and 0<=x0+dx and x1+dx<=640): continue
            out.append((np.abs(o-b[y0+dy:y1+dy,x0+dx:x1+dx]).mean(),k or '0',dx,dy))
for v in sorted(out)[:3]: print('%.2f %s dx %d dy %d'%v,end=' | ')
print()
