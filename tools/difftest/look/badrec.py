# badrec.py RESBASE: originals whose harness stalled: events planned >= 200 ms apart that fired on one tick, or a clock > 8 ticks off
import sys,os,re
for s in sorted(os.listdir(sys.argv[1])):
    f=f'{sys.argv[1]}/{s}/orig/events.log'
    if not os.path.exists(f): print(s,'none'); continue
    last=None; bad=0; worst=0
    for l in open(f):
        p=l.split()
        if len(p)<4 or l[0]=='#' or not p[0].isdigit() or not re.fullmatch(r'tick\+\d+',p[2]): continue
        t=int(p[2][5:]); pl=int(p[0]); worst=max(worst,abs(t-(pl+16)//33))
        if last and p[3] in('down','keydown') and last[1]==t and pl-last[0]>=200: bad+=1
        if p[3] in('down','keydown'): last=(pl,t)
    if bad: print(s,'same-tick clicks',bad,'worst',worst)
