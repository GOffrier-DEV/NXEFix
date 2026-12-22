import struct,glob,os,re
exec(open('w/un.py').read().split("R={}")[0])
import importlib.util as u
s=u.spec_from_file_location('v','vis.py'); V=u.module_from_spec(s); s.loader.exec_module(V)
SH='w/x/s9_49180/'; XM='w/x/s9_ef00/'; SK='w/x/s9_75c80/'
rd=lambda f:open(f,'rb').read()
def xus(b,n):
    ver,flag,size,cnt=struct.unpack('>BBIH',b[4:12]); assert ver==1; p=12; S=[]; K=[]
    while len(S)<cnt:
        l,=struct.unpack('>H',b[p:p+2]); S.append(b[p+2:p+2+2*l].decode('utf-16-be')); p+=2+2*l
        if not flag&2: assert flag&1; K.append(b[p:p+4]); p+=4
    assert p==len(b),n
    body=b''.join(s.encode('utf-8','surrogatepass')+b'\0'+(K[i] if K else b'') for i,s in enumerate(S))
    return b'XUIS'+bytes([2,flag])+struct.pack('>IH',12+len(body),cnt)+body
def xzp(out,fn):
    D=b'';dirs=b'';seen={}
    for n,b in out.items():
        if b not in seen: seen[b]=len(D); D+=b
        e=n.encode('latin1'); dirs+=struct.pack('>IIB',len(b),seen[b],len(e))+e
    h=b'XUIZ'+struct.pack('>IIIIH',3,22+len(dirs)+len(D),0,len(dirs),len(out)); open(fn,'wb').write(h+dirs+D); un(h+dirs+D,0); print(fn,len(out),len(h+dirs+D))
def strn(b):
    n,=struct.unpack('>H',b[18:20]); t=b.find(b'STRN')
    for i in range(n):
        o,z=struct.unpack('>II',b[t+12*i+4:t+12*i+12])
        if b[t+12*i:t+12*i+4]==b'STRN': tot,=struct.unpack('>I',b[o:o+4]); return [x.decode() for x in b[o+6:o+6+tot].split(b'\0')]
def own(b,out):        # shared images 9199 has go along, under their plain names
    M={}
    for s in strn(b):
        m=re.match(r'(sharedres|xam)://(.+)$',s)
        if not m: continue
        f=(SH if m[1]=='sharedres' else XM)+m[2]
        if os.path.exists(f):
            assert m[2] not in out or out[m[2]]==rd(f),m[2]; out[m[2]]=rd(f); M[s]=m[2]
        else: print('  stays',s)
    return V.edit(b,M)[0]
d=rd('hud9199.bin'); fl,r=un(d,0x25000); out={}
for n,b in r.items():
    if not n.endswith('.xur'): out[n]=xus(b,n) if n.endswith('.xus') else b
for n in r:
    if n.endswith('.xur'):
        f=[g for g in glob.glob('w/n8/*') if os.path.basename(g).split('.')[0]==n[:-4]]; out[n]=own(rd(f[0]),out)
for n in 'ico_32x_OpticalMedia ico_32x_messenger ico_32x_messenger_highlight ico_32x_lobby GScore_white'.split():
    v=rd(SH+n+'.png'); k=('shr_messenger' if n=='ico_32x_messenger' else n)+'.png'; assert out.get(k,v)==v; out[k]=v
xzp(out,'m/hud.xzp')
out={}
for g in glob.glob(SK+'**/*',recursive=True):
    n=os.path.relpath(g,SK)
    if os.path.isfile(g) and not n.endswith('.xur'): out[n]=xus(rd(g),n) if n.endswith('.xus') else rd(g)
sk=rd('w/n8/skin.xur'); used=set(strn(sk)); out={n:b for n,b in out.items() if n in used}
out['skin.xur']=own(sk,out)
for g in glob.glob(SH+'**/*',recursive=True):
    n=os.path.relpath(g,SH)
    if os.path.basename(g) in('LiveAll.xus','LiveProfile.xus'): out[n]=xus(rd(g),n)
xzp(out,'m/skin.xzp'); print(sorted(out)[:12],len(sk))
