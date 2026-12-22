import struct,sys,hashlib
# ---- AES-128 decrypt
sb=[0]*256; p=q=1
while True:
    p=p^((p<<1)&255)^(0x1b if p&0x80 else 0); q^=(q<<1)&255; q^=(q<<2)&255; q^=(q<<4)&255
    if q&0x80: q^=9
    r=lambda x,s:((x<<s)|(x>>(8-s)))&255
    sb[p]=q^r(q,1)^r(q,2)^r(q,3)^r(q,4)^0x63
    if p==1: break
sb[0]=0x63; inv=[0]*256
for i,x in enumerate(sb): inv[x]=i
def mu(a,b):
    r=0
    while b:
        if b&1:r^=a
        a=(a<<1)^(0x11b if a&0x80 else 0); b>>=1
    return r
M=[[mu(x,k) for x in range(256)] for k in (14,11,13,9)]
T=[[ (M[0][inv[x]]<<24|M[3][inv[x]]<<16|M[2][inv[x]]<<8|M[1][inv[x]]) for x in range(256)]]
for k in range(3): T.append([(v>>8)|((v&255)<<24) for v in T[-1]])
def keys(k):
    w=list(struct.unpack('>4I',k)); rc=1
    for i in range(4,44):
        t=w[i-1]
        if i%4==0:
            t=((t<<8)|(t>>24))&0xffffffff; t=sb[t>>24]<<24|sb[t>>16&255]<<16|sb[t>>8&255]<<8|sb[t&255]; t^=rc<<24; rc=mu(rc,2)
        w.append(w[i-4]^t)
    d=[w[i:i+4] for i in range(0,44,4)]
    im=lambda v:M[0][v>>24]<<24^M[3][v>>24]<<16^M[2][v>>24]<<8^M[1][v>>24]^(M[1][v>>16&255]<<24|M[0][v>>16&255]<<16|M[3][v>>16&255]<<8|M[2][v>>16&255])^(M[2][v>>8&255]<<24|M[1][v>>8&255]<<16|M[0][v>>8&255]<<8|M[3][v>>8&255])^(M[3][v&255]<<24|M[2][v&255]<<16|M[1][v&255]<<8|M[0][v&255])
    return [d[10]]+[[im(v) for v in d[i]] for i in range(9,0,-1)]+[d[0]]
def dec(k,data,cbc=True):
    K=keys(k); out=bytearray(); prev=(0,0,0,0); T0,T1,T2,T3=T
    for o in range(0,len(data)//16*16,16):
        c=struct.unpack_from('>4I',data,o); s=[c[i]^K[0][i] for i in range(4)]
        for rk in K[1:10]: s=[T0[s[i]>>24]^T1[s[i-1]>>16&255]^T2[s[i-2]>>8&255]^T3[s[i-3]&255]^rk[i] for i in range(4)]
        s=[(inv[s[i]>>24]<<24|inv[s[i-1]>>16&255]<<16|inv[s[i-2]>>8&255]<<8|inv[s[i-3]&255])^K[10][i]^(prev[i] if cbc else 0) for i in range(4)]
        out+=struct.pack('>4I',*s); prev=c
    return bytes(out)
# ---- LZX
EX=[0,0,0,0]+[i//2-1 for i in range(4,36)]+[17]*16; BASE=[0]
for e in EX: BASE.append(BASE[-1]+(1<<e))
class Bits:
    def __init__(s,d): s.d=d;s.p=0;s.v=0;s.n=0
    def need(s,n):
        while s.n<n:
            w=s.d[s.p]|s.d[s.p+1]<<8 if s.p+1<len(s.d) else 0; s.p+=2; s.v=(s.v<<16|w)&((1<<64)-1); s.n+=16
    def get(s,n):
        if not n:return 0
        s.need(n); s.n-=n; return s.v>>s.n&((1<<n)-1)
def table(L):
    c={}; code=0
    for l in range(1,17):
        for i,x in enumerate(L):
            if x==l: c[(l,code)]=i; code+=1
        code<<=1
    return c
def sym(b,t):
    code=0
    for l in range(1,17):
        code=code<<1|b.get(1)
        if (l,code) in t: return t[(l,code)]
    raise ValueError('bad code')
def lengths(b,L,a,z):
    pt=table([b.get(4) for _ in range(20)]); i=a
    while i<z:
        s=sym(b,pt)
        if s==17: n=b.get(4)+4; v=0
        elif s==18: n=b.get(5)+20; v=0
        elif s==19: n=b.get(1)+4; v=(L[i]-sym(b,pt))%17
        else: n=1; v=(L[i]-s)%17
        for _ in range(n):
            if i<z: L[i]=v; i+=1
def lzx(data,size,win,ref=b'',frames=None):
    # frames: list of chunks for the normal format (each restarts byte alignment)
    slots={0x8000:30,0x10000:32,0x20000:34,0x40000:36,0x80000:38,0x100000:42,0x200000:50}[win]
    out=bytearray(ref); start=len(out); R=[1,1,1]; ML=[0]*(256+8*slots); LL=[0]*249; b=Bits(data); left=0; typ=0
    e8=0
    if b.get(1): e8=b.get(16)<<16; e8|=b.get(16)
    end=start+size; fr=start+0x8000
    while len(out)<end:
        if not left:
            if typ==3 and b.p&1: b.p+=1
            typ=b.get(3); left=b.get(24)
            if typ==2: AT=table([b.get(3) for _ in range(8)])
            if typ in(1,2):
                lengths(b,ML,0,256); lengths(b,ML,256,256+8*slots); lengths(b,LL,0,249); MT=table(ML); LT=table(LL)
            elif typ==3:
                b.need(16) if b.n==0 else None
                b.p-=b.n//16*2; b.n=0; b.v=0; R=list(struct.unpack_from('<3I',data,b.p)); b.p+=12
            else: raise ValueError('block type %d'%typ)
        if typ==3:
            n=min(left,end-len(out)); out+=data[b.p:b.p+n]; b.p+=n; left-=n; continue
        lim=min(end,fr)
        while left>0 and len(out)<lim:
            s=sym(b,MT)
            if s<256: out.append(s); left-=1; continue
            s-=256; n=s&7; sl=s>>3
            if n==7: n+=sym(b,LT)
            n+=2
            if sl==0: o=R[0]
            elif sl==1: o=R[1]; R[1]=R[0]; R[0]=o
            elif sl==2: o=R[2]; R[2]=R[0]; R[0]=o
            else:
                e=EX[sl]
                if typ==2 and e>=3: v=b.get(e-3)<<3; v+=sym(b,AT)
                else: v=b.get(e)
                o=BASE[sl]+v-2; R=[o,R[0],R[1]]
            left-=n; q=len(out)-o
            if q<0: raise ValueError('offset')
            for i in range(n): out.append(out[q+i])
        if len(out)>=fr and len(out)<end:
            b.n-=b.n%16; fr+=0x8000
    o=out[start:end]
    if e8:
        for f in range(0,min(len(o),0x8000*0x8000),0x8000):
            n=min(0x8000,len(o)-f)
            if n<=10: break
            i=f; z=f+n-10
            while True:
                i=o.find(0xE8,i,z)
                if i<0: break
                a,=struct.unpack_from('<i',o,i+1); c=i
                if -c<=a<e8: struct.pack_into('<I',o,i+1,(a-c if a>=0 else a+e8)&0xffffffff)
                i+=5
    return bytes(o)
RET=bytes.fromhex('20B185A59D28FDC340583FBB0896BF91')
def parse(d):
    hs,_,sec,n=struct.unpack('>4I',d[8:24]); H=dict(struct.unpack('>II',d[24+8*i:32+8*i]) for i in range(n)); return hs,sec,H
def blocks(d,o,size):
    while size:
        nx,=struct.unpack('>I',d[o:o+4]); yield d[o+24:o+size] , hashlib.sha1(d[o:o+size]).digest(); o+=size; size=nx
def base(d):
    hs,sec,H=parse(d); key=dec(RET,d[sec+0x150:sec+0x160],False); img,=struct.unpack('>I',d[sec+4:sec+8]); o=H[0x3FF]; enc=struct.unpack('>H',d[o+4:o+6])[0]; body=dec(key,d[hs:]) if enc else d[hs:]
    if enc and struct.unpack('>I',body[:4])[0]>len(d): body=dec(dec(bytes(16),d[sec+0x150:sec+0x160],False),d[hs:])
    win,sz=struct.unpack('>II',d[o+8:o+16]); st=b''
    for b,h in blocks(body,0,sz):
        p=0
        while p+2<=len(b):
            c,=struct.unpack('>H',b[p:p+2])
            if not c:break
            st+=b[p+2:p+2+c]; p+=2+c
    return bytearray(lzx(st,img,win))
def delta(buf,p,win):
    n=0
    while p is not None and len(p)>=12:
        old,new,u,c=struct.unpack('>IIHH',p[:12])
        if not(old or new or u or c): break
        if c==0: buf[new:new+u]=bytes(u); l=0
        elif c==1: buf[new:new+u]=bytes(buf[old:old+u]); l=0
        else: buf[new:new+u]=lzx(p[12:12+c],u,win,bytes(buf[old:old+u])); l=c
        p=p[12+l:]; n+=1
    return n
def patched(d,x):
    img=base(d); hs,sec,H=parse(d); xs,xsec,X=parse(x); o=X[0x5FF]; sz=struct.unpack('>I',x[o:o+4])[0]
    tgt,src=struct.unpack('>II',x[o+4:o+12]); k=o+12+20+16; sh,hso,hss,hto,iso,iss,ito=struct.unpack('>7I',x[k:k+28]); win,first=struct.unpack('>II',x[X[0x3FF]+8:X[0x3FF]+16])
    h=bytearray(d[:hs])+bytearray(max(0,sh-hs)+0x10000)
    if hss: h[hto:hto+hss]=bytes(h[hso:hso+hss])
    delta(h,x[k+28:o+sz],win); h=bytes(h[:sh]); _,nsec,NH=parse(h)
    nk=dec(RET,h[nsec+0x150:nsec+0x160],False); pk=dec(nk,x[xsec+0x150:xsec+0x160],False)
    isz,=struct.unpack('>I',h[nsec+4:nsec+8]); img+=bytes(max(0,isz-len(img))+0x20000)
    if iss: img[ito:ito+iss]=bytes(img[iso:iso+iss])
    body=dec(pk,x[xs:]); n=0
    for b,_ in blocks(body,0,first): n+=delta(img,b,win)
    return h,bytes(img[:isz]),n
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read(); b=base(d); print('base',b[:2],len(b)); 
    if len(sys.argv)>3:
        h,i,n=patched(d,open(sys.argv[2],'rb').read()); print('patched',i[:2],len(i),n,'pieces'); open(sys.argv[3],'wb').write(i); open(sys.argv[3]+'.hdr','wb').write(h)
