# pairs.py SFPLAY RESDIR...: which OpenSF function sits at each original rand() caller's place (non-spark draws, up to the
# first index mismatch); a caller paired with a rare function = the two sides draw in another order inside the frame
import sys,os,collections
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'))
import sites, trace as tr
def one(a):
    sf,r=a
    try:
        recs=tr.load(r+'/orig/draws.bin'); tid=tr.logic(recs); osf=sites.load_osf(r+'/osf/draws.txt',sites.osf_syms(sf))
        sp=lambda c: sites.SPARK_LO<=c<sites.SPARK_HI
        o=[(i,c,f) for i,(c,f,t,_) in enumerate(x for x in recs if x[2]==tid) if not sp(c) and f>=1]
        HELP=('sf_crt_rand_cb','sf_crt_rand','sf_rng_next','sf_loot_rand','sf_combat_roll_hit','rnd','mine_rnd')
        def nm(fs):
            fs=[x for x in fs if x!='sf_rng_next']
            return '<'.join(fs[:3]) if fs and fs[0] in HELP else '<'.join(fs[:2]) if fs else '?'
        s=sorted((i,nm(fs),t) for t,rows in osf.items() for i,fs in rows if not any(n.startswith(('bar_step','bar_sparks')) for n in fs))
    except Exception as e: return r,repr(e),[]
    out=[]
    for (i,c,f),(j,n,t) in zip(o,s):
        if i!=j: break
        out.append((c,n,f))
    return r,None,out
if __name__=='__main__':
    P=collections.Counter(); W=collections.defaultdict(list)
    with ProcessPoolExecutor(6) as ex:
        for r,e,o in ex.map(one,[(sys.argv[1],r) for r in sys.argv[2:]]):
            if e: print('ERR',r,e); continue
            for c,n,f in o: P[c,n]+=1; W[c,n].append((os.path.basename(r),f))
    by=collections.defaultdict(list)
    for (c,n),k in P.items(): by[c].append((k,n))
    for c,l in sorted(by.items()):
        l.sort(reverse=True)
        if len(l)>1: print('%x'%c,' '.join('%s:%d'%(n,k) for k,n in l),'|',' '.join('%s@%d'%x for x in W[c,l[-1][1]][:3]))
