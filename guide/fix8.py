# Corrections for pack4.py. Self-contained (no imports from this folder).
#  keys(b)       .xus made by pack4's xus(): Text, PointSize and ImagePath of XuiControl are two properties further on in 17559
#  boxes(b8,b5)  gives the shapes the size 9199 stored back (the converter works one out from the control points)
#  frames(b8)    stores equal runs of named frames once, as Microsoft's own files do
import struct
U=struct.unpack_from
def keys(b):
    assert b[:5]==b'XUIS\x02'; fl=b[5]
    if fl&2: return b
    n,=U('>H',b,10); out=bytearray(b); p=12; last=-1
    for _ in range(n):
        p=b.index(b'\0',p)+1; k,=U('>I',b,p)
        if 0x108<=k>>16<=0x10A: k+=0x20000; struct.pack_into('>I',out,p,k)
        assert k>last; last=k; p+=4                 # looked up by halving: must stay sorted
    assert p==len(b); return bytes(out)
def _sec(b):
    r=[20,b]
    n,=U('>H',b,18); h=[]
    p=20
    for _ in range(12): v,p=_pk(b,p); h.append(v)
    return h,[(b[p+12*i:p+12*i+4],)+U('>II',b,p+12*i+4) for i in range(n)],p+12*n
def _pk(b,p):
    v=b[p]
    if v==255: return U('>I',b,p+1)[0],p+5
    if v>=0xF0: return (v&15)<<8|b[p+1],p+2
    return v,p+1
def _wp(v): return bytes([v]) if v<0xF0 else bytes([0xF0|v>>8,v&255]) if v<0xF00 else b'\xff'+struct.pack('>I',v)
def _file(b,h,S):       # S: [(name, bytes)]
    hd=b''.join(map(_wp,h)); o=20+len(hd)+12*len(S); t=b'';d=b''
    for n,x in S: t+=n+struct.pack('>II',o+len(d),len(x)); d+=x
    r=bytearray(b[:20]+hd+t+d); struct.pack_into('>I',r,14,len(r)); struct.pack_into('>H',r,18,len(S)); return bytes(r)
def _figs(b,o,z):
    p=o
    while p<o+z: n,=U('>I',b,p); yield p,n; p+=4+n
    assert p==o+z
def boxes(b8,b5):
    n,=U('>H',b5,18); t=60 if U('>I',b5,8)[0]&1 else 20; S5={b5[t+12*i:t+12*i+4]:U('>II',b5,t+12*i+4) for i in range(n)}
    c=next((s for s in _sec(b8)[1] if s[0]==b'CUST'),None)
    if not c: return b8
    want={}
    for p,n in _figs(b5,*S5[b'CUST']): want.setdefault(b5[p+12:p+4+n],set()).add(b5[p+4:p+12])
    out=bytearray(b8)
    for p,n in _figs(b8,c[1],c[2]):
        w=want[b8[p+12:p+4+n]]; assert len(w)==1,'one shape, two sizes'; out[p+4:p+12]=next(iter(w))
    return bytes(out)
def frames(b,places):   # places: [(offset of the start number in DATA, start, count)], from xur.load8(..)[1]['places']
    h,S,_=_sec(b); D={n:b[o:o+z] for n,o,z in S}
    if b'NAME' not in D: return b
    p=0;F=[];x=D[b'NAME']
    while p<len(x):
        q=p; _,p=_pk(x,p); _,p=_pk(x,p); c=x[p]; p+=1
        if c>=2: _,p=_pk(x,p)
        F.append(x[q:p])
    N=[];at={}
    for r in sorted({tuple(F[s:s+c]) for _,s,c in places},key=lambda r:(-len(r),r)):
        i=next((i for i in range(len(N)-len(r)+1) if tuple(N[i:i+len(r)])==r),None)
        if i is None: i=len(N); N+=r
        at[r]=i
    d=D[b'DATA']; o=next(s[1] for s in S if s[0]==b'DATA'); out=b'';p=0
    for a,s,c in places: out+=d[p:a-o]+_wp(at[tuple(F[s:s+c])]); p=_pk(d,a-o)[1]
    D[b'DATA']=out+d[p:]; D[b'NAME']=b''.join(N); h[10]=len(N); return _file(b,h,[(n,D[n]) for n,_,_ in S])
