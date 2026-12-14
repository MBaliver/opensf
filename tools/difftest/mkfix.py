#!/usr/bin/env python3
"""mkfix.py OUT.Mct SPEC...  : build a fixture Scenario.Mct from the pristine 00000001 one.
SPEC = AINAME_SUBSTR:char:index:dx:dy[:capatk[:drop]]  picks the index-th enemy (survey order) of that ai/char from any scenario, places it at spawn0+dx,dy;
capatk caps its attack powers (0 = keep), drop sets its drop table (word 15, a Table.Tbd 0x1E row)
Env GAME = sandbox game dir (default ~/.cache/sfdd4/game); needs Scenario.Mct.orig in 00000001 (made on first run)."""
import struct,sys,os,shutil
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import mctmod
G=os.environ.get('GAME',os.path.expanduser('~/.cache/sfdd4/game'))
i32=mctmod.i32
def recs(path):
    b=open(path,'rb').read()
    # find enemy record extents
    o=16+260+260+12+256
    for _ in range(3):
        n=i32(b,o); o+=4+4*n
    nobjs=i32(b,o); o+=4
    for _ in range(nobjs):
        nl=i32(b,o+8); o+=12+nl+(4 if nl>0 else 0); o+=4*(1+2+4)+4*11+4*5+16
    n=i32(b,o); o+=4
    for _ in range(n):
        nl=i32(b,o+8); p=o+12+nl+(4 if nl>0 else 0)+4; o=p+28+4+4*i32(b,p+28)
        hl=i32(b,o); o+=4
        if hl: o+=4+10*i32(b,o)
        o+=48
    n_en=i32(b,o); o+=4; start=o; out=[]
    for _ in range(n_en):
        s=o
        nl=i32(b,o+8); p=o+12+nl+(4 if nl>0 else 0)+4; xo=p-s; o=p+28+4+4*i32(b,p+28)
        hl=i32(b,o); o+=4
        if hl: o+=4+10*i32(b,o)
        to=o-s; o+=320
        out.append(dict(raw=bytearray(b[s:o]),xo=xo,to=to))
    return b,start,n_en,o,out
def ainame(r):
    t=r['to']; return bytes(r['raw'][t+64:t+96]).split(b'\0')[0].decode('cp932')
def main():
    out=sys.argv[1]; specs=sys.argv[2:]
    base=G+'/Scenario/00000001/Scenario.Mct'
    if not os.path.exists(base+'.orig'): shutil.copy(base,base+'.orig')
    b,start,n,end,_=recs(base+'.orig')
    chosen=[]
    cache={}
    for sp in specs:
        f=sp.split(':'); key,ch,idx,dx,dy=f[0],int(f[1]),int(f[2]),int(f[3]),int(f[4]); cap=int(f[5]) if len(f)>5 else 0
        cand=[]
        for sc in sorted(os.listdir(G+'/Scenario')):
            # 00000001's Mct is the last fixture after a first run: survey its pristine copy, or the picks change run to run
            if sc not in cache: cache[sc]=recs(G+'/Scenario/%s/Scenario.Mct'%sc+('.orig' if sc=='00000001' else ''))
            for r in cache[sc][4]:
                chid=i32(r['raw'],4)
                if chid==ch and key in ainame(r): cand.append(r)
        r=dict(raw=bytearray(cand[idx]['raw']),xo=cand[idx]['xo'],to=cand[idx]['to'])
        struct.pack_into('<i',r['raw'],r['xo'],90581+dx); struct.pack_into('<i',r['raw'],r['xo']+4,5288+dy)
        struct.pack_into('<i',r['raw'],0,10000+len(chosen))  # id
        if cap:
            for k in range(24,27):
                v=i32(r['raw'],r['to']+4*k) if False else struct.unpack_from('<i',r['raw'],r['to']+4*(k-1))[0]
        chosen.append(r)
    # tail word d of the table = loader word d-1? the survey's w24 = tail offset 4*24 (decode uses tail[4*w]); keep: tail = 320 bytes = words 0..79
    for r,sp in zip(chosen,specs):
        f=sp.split(':')
        if len(f)>5:
            cap=int(f[5])
            for k in list(range(24,27))+list(range(36,39)):
                o=r['to']+4*k; v=struct.unpack_from('<i',r['raw'],o)[0]
                if cap and v>cap: struct.pack_into('<i',r['raw'],o,cap)
        if len(f)>6: struct.pack_into('<i',r['raw'],r['to']+4*15,int(f[6]))
    body=b''.join(bytes(r['raw']) for r in chosen)
    nb=bytearray(b[:start-4])+struct.pack('<i',len(chosen))+body+b[end:]
    # model id list 3
    o=16+260+260+12+256
    for _ in range(2):
        k=i32(b,o); o+=4+4*k
    k=i32(nb,o); ids=sorted(set(i32(r['raw'],4) for r in chosen)); 
    old=set(struct.unpack_from('<%di'%k,nb,o+4)); 
    ids=sorted(old|set(i32(r['raw'],4) for r in chosen if i32(r['raw'],4)>=0))   # a hole (char -1) has no model: -1 in the list crashes the loader
    nb[o:o+4+4*k]=struct.pack('<i%di'%len(ids),len(ids),*ids)
    open(out,'wb').write(nb)
    print('fixture',len(chosen),'enemies',[ainame(r)+'@%d'%i32(r['raw'],4) for r in chosen])
main()
