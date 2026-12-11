import struct,sys
def i32(b,o): return struct.unpack_from('<i',b,o)[0]
def parse(b):
    o=16+260+260+12+256
    for _ in range(3):
        n=i32(b,o); o+=4+4*n
    nobjs=i32(b,o); o+=4
    for _ in range(nobjs):
        nl=i32(b,o+8); o+=12+nl+(4 if nl>0 else 0)
        o+=4*(1+2+4)+4*11+4*5+16
    def chars(o,tail):
        n=i32(b,o); o+=4; res=[]
        for _ in range(n):
            id_=i32(b,o); ch=i32(b,o+4); nl=i32(b,o+8); p=o+12+nl+(4 if nl>0 else 0)
            p+=4  # label_y
            res.append((id_,ch,p))  # p = offset of x
            p+=4*2+16+4
            nf=i32(b,p); p+=4+4*nf
            # tail follows directly (has_layers is the word before tail?) 
            hl=i32(b,p); p+=4
            if hl: nl2=i32(b,p); p+=4+10*nl2
            o=p+tail
        return res,o
    npcs,o=chars(o,48)
    en,o=chars(o,320)
    return en,o
if __name__=='__main__':
    b=open(sys.argv[1],'rb').read(); en,o=parse(b)
    print(len(en),o,len(b))
    for id_,ch,p in en[:3]: print(id_,ch,i32(b,p),i32(b,p+4))
