import struct,sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import importlib.util
def mod(n): s=importlib.util.spec_from_file_location(n,os.path.join(os.path.dirname(os.path.abspath(__file__)),n+'.py')); m=importlib.util.module_from_spec(s); s.loader.exec_module(m); return m
I=mod('imp'); OLD=0x913E0000; NEW=0x91A00000; D=(NEW-OLD)>>16
h=open('hud9199.bin.hdr','rb').read(); b=bytearray(open('hud9199.bin','rb').read()); W=lambda o:struct.unpack('>I',b[o:o+4])[0]
imp=I.imports(h,bytes(b),OLD); recs=[]
for lib in imp:
    for o,l in imp[lib].items():
        for t,a in l: recs.append((a-OLD,t,0 if 'xam' in lib else 1,o))
skip={r[0]+k for r in recs for k in((0,) if r[1]==0 else (0,4,8,12))}
n=m=0
for o in range(0x6000,0x6000+0x1cc8c,4):
    w=W(o)
    if o not in skip and w>>26==15 and (w>>16&31)==0 and 0x913E<=(w&0xffff)<=0x9140: struct.pack_into('>I',b,o,w+D); n+=1
for o in list(range(0x400,0x6000,4))+list(range(0x23000,0x25000,4)):
    w=W(o)
    if o not in skip and OLD<=w<OLD+0x25000: struct.pack_into('>I',b,o,w+(D<<16)); m+=1
print('moved',n,'instructions',m,'pointers; imports',len(recs),{t:sum(1 for r in recs if r[1]==t) for t in(0,1)})
# AsyncTaskManager comes from xam, where everything in it moved by four bytes: use a pointer four further on
P=0x914003A4-OLD; was=[0x817F0000,0x38600000,0x93CB0008,0x817F0000,0x93AB000C,0x817F0000,0x938B0028]; assert [W(P+4*i) for i in range(7)]==was
for i,w in enumerate([0x817F0000,0x38600000,0x396B0004,0x917F0000,0x93CB0008,0x93AB000C,0x938B0028]): struct.pack_into('>I',b,P+4*i,w)
# XUI messages that changed: 'parent changed' is number 6, 'current selection' has 28 bytes
XUI=[ # 17559's XUI: XM_PARENT_CHANGED is 6 (5 is "child added" there)
 (0x913F3A6C,0x2B090005,0x2B090006),(0x913F48C8,0x2B0A0005,0x2B0A0006),(0x913F4B74,0x2B0A0005,0x2B0A0006),(0x913FAE40,0x2B090005,0x2B090006),
 # XM_GET_CURSEL's data grew from 8 to 28 bytes: larger frame, message at 50h, data at 70h
 (0x913FB538,0x38A00008,0x38A0001C),(0x913FB5B8,0x9421FF70,0x9421FF50),(0x913FB5C4,0x38810050,0x38810070),(0x913FB5C8,0x38610060,0x38610050),
 (0x913FB5D0,0x38810060,0x38810050),(0x913FB5E4,0x81610054,0x81610074),(0x913FB5EC,0x80610050,0x80610070),(0x913FB5F0,0x38210090,0x382100B0)]
for a,old,new in XUI: assert W(a-OLD)==old,hex(a); struct.pack_into('>I',b,a-OLD,new)
# shared icons 9199 had its own of are in the module: plain names
for a in (0x913e0bc0,0x913e10c8,0x913e1110,0x913e12b0,0x913e12fc,0x913e1344,0x913e139c):
    o=a-OLD; e=o
    while b[e:e+2]!=b'\0\0': e+=2
    t=bytes(b[o:e]); assert t.startswith('sharedres://'.encode('utf-16-be')); t=t[24:] if a!=0x913e10c8 else 'shr_messenger.png'.encode('utf-16-be'); b[o:e]=t+bytes(e-o-len(t))
ret=next(o for o in range(0x6000,0x22c00,4) if W(o)==0x38600001 and W(o+4)==0x4E800020); print('return-true at',hex(ret))
sec=[('.rdata',0x400,0x45c8,0x40000040),('.pdata',0x4a00,0x14b0,0x40000040),('.text',0x6000,0x1cc8c,0x60000020),('.data',0x23000,0x2000,0xC0000040)]
e=0x80; pe=bytearray(0x400); pe[:2]=b'MZ'; struct.pack_into('<I',pe,60,e); pe[e:e+4]=b'PE\0\0'
struct.pack_into('<HHIIIHH',pe,e+4,0x1F2,len(sec),0x4B7D142C,0,0,0xE0,0x2102); o=e+24
struct.pack_into('<HBBIIIIII',pe,o,0x10B,8,0,0x1ce00,0x8000,0,ret,0x6000,0x400); struct.pack_into('<IIIHHHHHHIIIIHHIIIIII',pe,o+28,NEW,0x1000,0x200,0,0,0,0,1,0,0,0x25000,0x400,0,14,0,0x40000,0x40000,0x100000,0x1000,0,16)
struct.pack_into('<II',pe,o+96+8*3,0x4a00,0x14b0); q=o+0xE0; out=bytearray(pe)
for nm,va,sz,fl in sec:
    raw=bytes(b[va:va+sz]); raw+=bytes(-len(raw)%0x200); struct.pack_into('<8sIIIIIIHHI',pe,q,nm.encode(),sz,va,len(raw),len(out),0,0,0,0,fl); out+=raw; q+=40
out[:0x400]=pe; open('m/hud9199.exe','wb').write(out)
open('m/imports.bin','wb').write(struct.pack('>III',len(recs),(0x913FC0A0-OLD)+NEW,NEW)+b''.join(struct.pack('>IBBH',NEW+a,t,l,o) for a,t,l,o in sorted(recs)))
