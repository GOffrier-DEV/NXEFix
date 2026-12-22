# every class xam 17559 registers, with its property table (name, type, flags, sub table), taken from xam's own code
import sys,os,json,struct
H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); import ppc
def classes(images,reg,ranges,layout,callsites=None):
    out={}; cur=[None]
    def props(c,t,n):
        L=[]
        for i in range(n):
            e=t+48*i; f,k=c.rd(e,4),c.rd(e+20,4); g=c.rd(e+40,4)
            q={'raw':[c.rd(e+4*j,4) for j in range(12)],'name':None,'type':k,'flags':f}
            q['name']=c.ws(c.rd(e+16,4)); 
            if k==9:
                p=0x68000000; tt=c.run(g,(p,)); q['sub']=props(c,tt,c.rd(p,4))
            L.append(q)
        return L
    def hit(c):
        s=c.r[3]; nm=c.ws(c.rd(s+layout[0],4)); ba=c.ws(c.rd(s+layout[1],4)); t,n=c.rd(s+layout[2],4),c.rd(s+layout[3],4)
        sv=(list(c.r),c.lr,c.ctr,list(c.cr)); P=props(c,t,n) if n else []; c.r[:],c.lr,c.ctr,c.cr=sv
        out[nm]=(ba,P,cur[0]); raise ppc.Stop('ok')
    c=ppc.Cpu(images,{reg:hit})
    d=lambda a:c.rd(a,4)
    img=images[0]
    for lo,hi in ranges:
        for a in range(lo,hi,4):
            w=struct.unpack_from('>I',img[1],a-img[0])[0]
            if w>>26!=18: continue
            o=w&0x3fffffc; o-=(o&0x2000000)<<1
            if (w&2)==0 and a+o==reg:
                f=a
                while f>a-0x400:
                    f-=4; v=struct.unpack_from('>I',img[1],f-img[0])[0]
                    if v==0x7d8802a6: break
                c.reset(); cur[0]=hex(f)
                try: c.run(f); print('end',hex(f))
                except ppc.Stop as e:
                    if str(e)!='ok': print(hex(a),hex(f),e)
    return out
if __name__=='__main__':
    S=os.path.dirname(os.path.dirname(os.path.dirname(H)))
    x=open(S+'/hud/xam17559.bin','rb').read()
    r=classes([(0x815f0000,x)],0x817B87D8,[(0x81650000,0x81A80000)],(4,8,0x1c,0x20)); r.update(classes([(0x815f0000,x)],0x817B8A58,[(0x81650000,0x81A80000)],(4,8,0x1c,0x20)))
    json.dump(r,open(H+'/cls17.json','w'))
    for k,(b,P,f) in r.items(): print(f,k,'<',b,' '.join('%s:%d%s'%(q['name'],q['type'],'*' if q['flags']&1 else '') for q in P))
