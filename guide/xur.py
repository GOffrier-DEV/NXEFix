# Readers of the two binary scene formats that follow the loaders themselves.
#  load8: xam 17559  817E0C10 (header) 817DF660 (pool) 817DFB68 817E0970 817DFF50 817DFC00 817E0288 817E0040 817E04F0 817E0570 817E06F0 817DF2D8
#  load5: dash 9199  921B4930.. 921B46A0 921B4538 921B41D0 921B3C20 921B37E8 921B3A48
# hard errors = the loader (or the player 817BF330) fails; notes = it would read or write out of bounds or leave holes without noticing
import struct,json,os,sys
H=os.path.dirname(os.path.abspath(__file__))
class Bad(Exception): pass
U=struct.unpack_from
def tables(*names):
    r={}
    for n in names:
        for k,(b,P,_) in json.load(open(H+'/'+n+'.json')).items():
            if k not in r: r[k]=(b,P)
    return r
def xml_only(r,ver,names):
    import cmpdef
    T={v:k for k,v in cmpdef.T.items()}; d=cmpdef.defs(ver)
    for n in names: r[n]=(d[n][0],[{'name':p,'type':T[t],'flags':int(i),'sub':None} for p,t,i in d[n][1]])
    return r
def chain(C,n):
    L=[]
    while n:
        if n not in C: raise Bad('80300004 class %s not registered'%n)
        L.append(n); n=C[n][0]
    return L           # itself first
class Obj:
    __slots__=('cls','props','kids','frames','tl')
class R:
    def __init__(s,b,o,z): s.b=b;s.o=o;s.e=o+z
    def u8(s): s.o+=1; return s.b[s.o-1]
    def pk(s):                                   # 817DF530
        v=s.u8()
        if v==255: v=U('>I',s.b,s.o)[0]; s.o+=4
        elif v>=0xF0: v=(v<<8)&0xF00|s.u8()
        return v
    def u16(s): s.o+=2; return U('>H',s.b,s.o-2)[0]
    def u32(s): s.o+=4; return U('>I',s.b,s.o-4)[0]
def cust(b,o):
    n,=U('>I',b,o); return b[o:o+4+n]
def fl(b): return struct.unpack('>f',b)[0]
def sections(b,o,n):
    S={}
    for i in range(n):
        k,a,z=b[o+12*i:o+12*i+4].decode('latin1'),*U('>II',b,o+12*i+4)
        if a+z>len(b): raise Bad('section %s outside the file'%k)
        S[k]=(a,z)
    return S
def load8(b,C):
    N=[]; I={}
    if b[:4]!=b'XUIB' or U('>I',b,4)[0]!=8 or U('>H',b,12)[0]!=14: raise Bad('8030000D header')
    r=R(b,20,len(b)-20); h=[r.pk() for _ in range(12)]
    pool=4*(3*(h[11]+h[9]+h[4]+h[3]+h[2]+h[1])+4*(2*h[7]+h[10]+h[6])+11*h[0]+h[8]+h[5])
    A={'n':0}; per={}
    def al(n,what):
        A['n']+=n; per[what]=per.get(what,0)+n
        if A['n']>pool: raise Bad('8007000E pool: %s of %d at %d of %d'%(what,n,A['n']-n,pool))
    if U('>I',b,14)[0]!=len(b): raise Bad('8030000D file size %d %d'%(U('>I',b,14)[0],len(b)))
    ns,=U('>H',b,18)
    if ns<2: raise Bad('8030000D sections')
    S=sections(b,r.o,ns)
    if 'STRN' not in S or 'DATA' not in S: raise Bad('8030000D no STRN/DATA')
    # strings 817DF2D8
    o,z=S['STRN']; tot,cnt=U('>IH',b,o); p=o+6; left=tot; T=[]
    for i in range(cnt):
        if left==0: raise Bad('8000FFFF strings: length %d used up at %d of %d'%(tot,i,cnt))
        q=b.index(b'\0',p); s=b[p:q].decode('utf-8'); w=len(s.encode('utf-16-be'))//2+1
        if w>left: raise Bad('8000FFFF strings: length %d too small at %d'%(tot,i))
        T.append(s); left-=w; p=q+1
    if left: raise Bad('8000FFFF strings: %d of length %d left'%(left,tot))
    if p!=o+z: N.append('STRN has %d bytes more'%(o+z-p))
    def tab(k,w):
        if k not in S: return []
        o,z=S[k]
        if z%(4*w): raise Bad('8000FFFF %s size'%k)
        return [b[o+i:o+i+4*w] for i in range(0,z,4*w)]
    V,Q,F,K=tab('VECT',3),tab('QUAT',4),tab('FLOT',1),tab('COLR',1)
    cu=S.get('CUST',(0,0))
    al(44,'root')
    def sect(k): o,z=S[k]; return R(b,o,z)
    def end(k,r):
        if r.o!=r.e: N.append('%s: read %+d bytes past its end'%(k,r.o-r.e))
    kp=[];kd=[];nf=[]
    if 'KEYP' in S:
        al(4*h[8],'keyp'); r=sect('KEYP'); kp=[r.pk() for _ in range(h[8])]; end('KEYP',r)
    elif h[8]: N.append('count of KEYP without section')
    if 'KEYD' in S:
        al(12*h[9],'keyframes'); r=sect('KEYD')
        for i in range(h[9]):
            f=r.pk()
            if f>0xffff: raise Bad('8030000D keyframe %d frame'%i)
            t=r.u8(); ty=t&63; e=None
            if ty>12: raise Bad('8030000D keyframe %d type %d'%(i,ty))
            if ty==2: e=(r.u8(),r.u8(),r.u8())
            elif ty in(7,10,11,12):
                e=r.pk()
                if e>=len(V): raise Bad('8030000D keyframe %d vector'%i)
            kd.append((f,ty,t>>6,e,r.pk()))
        end('KEYD',r)
    if 'NAME' in S:
        al(16*h[10],'named frames'); r=sect('NAME')
        for i in range(h[10]):
            n=r.pk(); f=r.pk(); c=r.u8(); t=0
            if c>=2: t=r.pk()
            if n>cnt or t>cnt: raise Bad('8030000D named frame %d string'%i)
            nf.append((T[n-1] if n else None,f,c,T[t-1] if t else None))
        end('NAME',r)
    st=lambda i:None if i==0 or i>cnt else T[i-1]
    r=sect('DATA'); shared=[]; comp=[None]*h[4]; use={'sets':0,'reused':0,'kd':[0]*len(kd),'nf':[0]*len(nf),'kp':[0]*len(kp)}
    def val(ty,x):
        if ty<=3: return x
        if ty==4:
            if x>=len(F): N.append('float %d of %d'%(x,len(F))); return None
            return F[x]
        if ty==5:
            if x>cnt: N.append('string %d of %d'%(x,cnt))
            return st(x)
        if ty==6:
            if x>=len(K): N.append('colour %d of %d'%(x,len(K))); return None
            return K[x]
        L=V if ty==7 else Q
        if x>=len(L): N.append('vector/quaternion %d of %d'%(x,len(L))); return None
        return L[x]
    def props(P):
        out=[]; m=r.pk()
        if m>>len(P): N.append('bits %x for %d properties'%(m,len(P)))
        for i,p in enumerate(P):
            if not m>>i&1: continue
            n=1
            if p['flags']&1: n=r.pk()
            for k in range(n):
                t=p['type']
                if t==9:
                    j=r.pk()
                    if j>=len(comp): N.append('object slot %d of %d (write past the list)'%(j,len(comp))); comp.extend([None]*(j+1-len(comp)))
                    if comp[j] is None:
                        c=r.pk(); al(12*c+12,'object values'); s=props(p['sub'])
                        if sum(1 for _ in s)!=c: N.append('object value: %d announced, %d read'%(c,len(s)))
                        comp[j]=s
                    v=comp[j]
                elif t==10:
                    v=r.pk()
                    if v>=cu[1]: N.append('points outside CUST'); v=None
                    else: v=cust(b,cu[0]+v)
                elif t==1: v=int(r.u8()!=0)
                else: v=val(t,r.pk())
                out.append((p['name'],k,t,v))
        return out
    def track(o,target):
        x=r.u8(); n=x&0x7f; al(4*n,'track path')
        for k in o.kids:
            if any(p[0]=='Id' and p[3]==target for p in k.props): break
        else: raise Bad('8030000D timeline target %r not among the children'%target)
        ch=chain(C,k.cls); path=[]; idx=0; ty=0
        if n:
            d,i=r.u8(),r.u8()
            if d>=len(ch): raise Bad('80300007 depth')
            P=C[ch[d]][1]
            if i>=len(P): raise Bad('80300007 property %d of %s'%(i,ch[d]))
            p=P[i]; path=[p['name']]
        for _ in range(n-1):
            i=r.u8()
            if not p.get('sub') or i>=len(p['sub']): raise Bad('8030000D sub property %d of %s'%(i,p['name']))
            p=p['sub'][i]; path.append(p['name'])
        if x&0x80: idx=r.pk()
        return ('.'.join(path),idx,p['type'] if n else 0)
    def obj(depth):
        o=Obj(); o.props=[];o.kids=[];o.frames=[];o.tl=[]
        i=r.pk(); f=r.u8()
        if i==0: raise Bad('8030000E class 0')
        if i>cnt: raise Bad('8030000E class string %d'%i)
        o.cls=T[i-1]; ch=chain(C,o.cls)
        if f&~15: N.append('object flags %x'%f)
        if f&1:
            n=r.pk(); al(12*n+12,'values'); L=[]
            for c in reversed(ch): L+=props(C[c][1])
            if len(L)>n: raise Bad('8030000D %s: %d values announced, %d read'%(o.cls,n,len(L)))
            if len(L)<n: N.append('%s: %d values announced, %d read (holes)'%(o.cls,n,len(L)))
            if len(shared)>=h[2]: N.append('value sets: %d and only %d counted (write past the list)'%(len(shared)+1,h[2]))
            shared.append(L); o.props=L; use['sets']+=1
        elif f&8:
            i=r.pk(); use['reused']+=1
            if i>=len(shared): raise Bad('value set %d of %d: stray pointer'%(i,len(shared)))
            o.props=shared[i]
        if f&2:
            n=r.pk()
            if n:
                al(44*n+12,'objects')
                for _ in range(n): o.kids.append(obj(depth+1))
        if f&4:
            n=r.pk()
            if n:
                places.append((r.o,)); s=r.pk(); places[-1]+=(s,n)
                if s+n>len(nf): N.append('%s: named frames %d+%d of %d'%(o.cls,s,n,len(nf)))
                o.frames=nf[s:s+n]
                for q in range(s,min(s+n,len(nf))): use['nf'][q]+=1
            if o.kids:
                n=r.pk(); al(32*n,'timelines')
                for _ in range(n):
                    i=r.pk()
                    if i>cnt: raise Bad('8030000E timeline string')
                    tg=st(i); m=r.pk(); al(4*m,'track index'); al(12*m,'tracks')
                    tr=[track(o,tg) for _ in range(m)]; kn=r.pk(); ks=r.pk(); L=[]
                    if ks+kn>len(kd): N.append('%s: keyframes %d+%d of %d'%(tg,ks,kn,len(kd)))
                    for q in range(ks,min(ks+kn,len(kd))):
                        fr,ty,un,e,k0=kd[q]; vs=[]; use['kd'][q]+=1
                        for w,(pn,ix,t) in enumerate(tr):
                            if t in(0,9,10): raise Bad('8000FFFF track type %d of %s.%s'%(t,tg,pn))
                            if k0+w>=len(kp): N.append('KEYP %d of %d'%(k0+w,len(kp))); vs.append(None); continue
                            use['kp'][k0+w]=1; x=kp[k0+w]
                            if t==5 and x>cnt: raise Bad('8000FFFF key string')
                            vs.append(int(x!=0) if t==1 else val(t,x))

                        L.append((fr,ty,e,vs)); use['bits']=use.get('bits',0)+(un!=0)
                    if [k[0] for k in L]!=sorted(k[0] for k in L): N.append('%s: keyframes out of order'%tg)
                    o.tl.append((tg,tr,L))
        return o
    places=[]; root=obj(0); end('DATA',r)
    if len(shared)!=h[2]: N.append('value sets %d, counted %d'%(len(shared),h[2]))
    I.update(places=places,head=h,pool=pool,used=A['n'],slack=pool-A['n'],per=per,strings=T,use=use,sections=S,size=len(b),nf=nf,kd=kd,kp=kp,shared=shared)
    return root,I,N
def load5(b,C):
    N=[]
    if b[:4]!=b'XUIB' or U('>I',b,4)[0]!=5 or U('>H',b,12)[0]!=12: raise Bad('8030000D header')
    o=20; pool=0x4000
    if U('>I',b,8)[0]&1:
        c=U('>10I',b,20); o=60
        pool=4*(2*(2*(2*c[7]+c[8]+c[6]+c[5]+c[1])+c[9]+c[2])+5*c[3]+11*c[0]+c[4])
    if U('>I',b,14)[0]!=len(b): raise Bad('size')
    S=sections(b,o,U('>H',b,18)[0]); a,z=S['STRN']; r=R(b,a,z); T=[]
    while r.o<r.e:
        n=r.u16(); T.append(b[r.o:r.o+2*n].decode('utf-16-be')); r.o+=2*n
    def tab(k,w):
        a,z=S.get(k,(0,0)); return [b[a+i:a+i+4*w] for i in range(0,z,4*w)]
    V,Q=tab('VECT',3),tab('QUAT',4); cu=S.get('CUST',(0,0)); A=[44]
    r=R(b,*S['DATA'])
    def st(i):
        if i>len(T): raise Bad('string')
        return T[i-1] if i else None
    def val(t):
        if t==1: return int(r.u8()!=0)
        if t==5: return st(r.u16())
        x=r.u32()
        if t in(2,3): return x
        if t in(4,6): return struct.pack('>I',x)
        return (V if t==7 else Q)[x]
    def props(P):
        f=r.u8()&7; m=0 if f==0 else r.u8() if f==1 else r.u16() if f==2 else r.u32() if f==4 else 1/0
        if m>>len(P): N.append('bits %x for %d properties'%(m,len(P)))
        out=[]
        for i,p in enumerate(P):
            if not m>>i&1: continue
            n=1
            if p['flags']&1:
                n=r.u8()
                if n&0x80: n&=0x7f; n=r.u8() if n==1 else r.u16() if n==2 else r.u32()
            for k in range(n):
                t=p['type']
                if t==9: c=r.u16(); A[0]+=16*c+8; v=props(p['sub']); len(v)!=c and N.append('object value count')
                elif t==10: v=cust(b,cu[0]+r.u32())
                else: v=val(t)
                out.append((p['name'],k,t,v))
        return out
    def obj():
        o=Obj(); o.props=[];o.kids=[];o.frames=[];o.tl=[]; o.cls=st(r.u16()); f=r.u8(); ch=chain(C,o.cls)
        if f&1:
            n=r.u16(); A[0]+=16*n+8
            for c in reversed(ch): o.props+=props(C[c][1])
            if len(o.props)!=n: raise Bad('8030000D %s: %d values announced, %d read'%(o.cls,n,len(o.props)))
        if f&2:
            n=r.u32(); A[0]+=n and 44*n+8
            o.kids=[obj() for _ in range(n)]
        if f&4:
            for _ in range(r.u32()): n=r.u16();x=r.u32();c=r.u8();t=r.u16(); o.frames.append((st(n),x,c,st(t))); A[0]+=16
            if o.kids:
                for _ in range(r.u32()):
                    tg=st(r.u16()); m=r.u32(); tr=[]; A[0]+=32+16*m
                    for k in o.kids:
                        if any(p[0]=='Id' and p[3]==tg for p in k.props): break
                    else: raise Bad('8030000D target %r'%tg)
                    kc=chain(C,k.cls)
                    for _ in range(m):
                        x=r.u8(); n=x&127; d,i=r.u8(),r.u8(); p=C[kc[d]][1][i]; path=[p['name']]; ix=0; A[0]+=4*n
                        for _ in range(n-1): p=p['sub'][r.u8()]; path.append(p['name'])
                        if x&128: ix=r.u32()
                        tr.append(('.'.join(path),ix,p['type']))
                    L=[]
                    for _ in range(r.u32()):
                        fr=r.u32(); ty=r.u8()&15; e=(r.u8(),r.u8(),r.u8()); A[0]+=16+20*m
                        L.append((fr,ty,e if ty==2 else None,[val(t[2]) for t in tr]))
                    o.tl.append((tg,tr,L))
        return o
    root=obj()
    if r.o!=r.e: N.append('DATA: %+d'%(r.o-r.e))
    return root,{'pool':pool,'used':A[0],'strings':T,'size':len(b)},N
def walk(o,p=''):
    i=next((x[3] for x in o.props if x[0]=='Id'),None); q=p+'/'+(i or o.cls); yield q,o
    for k in o.kids: yield from walk(k,q)
