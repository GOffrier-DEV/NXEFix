import sys,os,struct,importlib.util as u
H=os.path.dirname(os.path.abspath(__file__))
def mod(n):
    s=u.spec_from_file_location(n,H+'/'+n+'.py'); m=u.module_from_spec(s); a=sys.argv; sys.argv=['x']; s.loader.exec_module(m); sys.argv=a; return m
X=mod('xexp'); I=mod('imp'); n,src=sys.argv[1:3]; px=sys.argv[3] if len(sys.argv)>3 else None
d=open(src,'rb').read(); R0=X.RET
for k in(R0,bytes.fromhex('A26C10F71FD935E98B99922CE9321572')):
    X.RET=k
    try:
        i=bytes(X.base(d)); 
        if i[:2]==b'MZ': break
    except Exception as e: i=b''
hdr=d[:struct.unpack('>I',d[8:12])[0]]
if px and i[:2]==b'MZ':
    good=X.RET
    for k in(good,R0): 
        X.RET=k
        try: hdr,i,c=X.patched(d,open(px,'rb').read()); i=bytes(i); break
        except Exception as e: err=e
    else: print(n,'PATCH FAILED',repr(err)[:80]); sys.exit()
if i[:2]!=b'MZ': print(n,'cannot unpack'); sys.exit()
open(H+'/pg/%s.bin'%n,'wb').write(i); open(H+'/pg/%s.hdr'%n,'wb').write(hdr)
cnt,=struct.unpack('>I',hdr[20:24]); O=dict(struct.unpack('>II',hdr[24+8*j:32+8*j]) for j in range(cnt)); b=O[0x10201]
v=''
if 0x40006 in O: q,=struct.unpack('>I',hdr[O[0x40006]+4:O[0x40006]+8]); v='%d.%d.%d'%(q>>28,q>>24&15,q>>8&0xffff)
E={int(l.split('\t')[0]):(l.split('\t')[1],l.rstrip().split('\t')[2] if l.count('\t')>1 else '') for l in open(H+'/ex17559.txt')}
im=I.imports(hdr,i,b); x=set(im.get('xam.xex',{})); hudi=set(eval(open(H+'/pg/hud.ord').read()))
miss=[o for o in sorted(x) if o not in E or E[o][0]=='0']; oth=[l for l in im if l not in('xam.xex','xboxkrnl.exe')]
secs=[]
if 0x2FF in O:
    o=O[0x2FF]; z,=struct.unpack('>I',hdr[o:o+4]); secs=[(hdr[o+4+16*j:o+12+16*j].rstrip(b'\0').decode(),struct.unpack('>I',hdr[o+16+16*j:o+20+16*j])[0]) for j in range((z-4)//16)]
print('%-17s v%s image %dK base %08x sections %s | xam imports %d, new to us %d, GONE in 17559: %s%s'%(n,v,len(i)>>10,b,secs,len(x),len(x-hudi),miss,' other '+str(oth) if oth else ''))
