# zoom.py OUT RESBASE SCEN:SHOT...: the busiest 200x150 window of each diff: original | OpenSF best | diff, x2.5
import sys,os,numpy as np
from PIL import Image,ImageDraw
out,base=sys.argv[1:3]; rows=[]
for a in sys.argv[3:]:
    s,k=a.split(':')
    for p in (f'{base}/{s}/results/{s}/diff_{k}.png',f'{base}/{s}/diff_{k}.png'):
        if os.path.exists(p): break
    im=np.asarray(Image.open(p).convert('RGB')); w=im.shape[1]//3
    d=(im[:405,2*w:,0]>48).astype(float); c=d.cumsum(0).cumsum(1); H,W=150,200
    best=max(((c[y+H-1,x+W-1]-c[y,x+W-1]-c[y+H-1,x]+c[y,x]),y,x) for y in range(0,405-H,10) for x in range(0,w-W,10))
    y,x=best[1:]; strip=np.concatenate([im[y:y+H,x+i*w:x+i*w+W] for i in range(3)],1)
    t=Image.fromarray(strip).resize((1500,375)); ImageDraw.Draw(t).text((4,4),f'{a} @{x},{y}',fill=(255,255,0)); rows.append(t)
c=Image.new('RGB',(1500,375*len(rows)))
for i,r in enumerate(rows): c.paste(r,(0,375*i))
c.save(out,quality=88)
