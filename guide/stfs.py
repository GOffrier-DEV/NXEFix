import zipfile,struct,sys,os,hashlib
Z,OUT=sys.argv[1:3]
z=zipfile.ZipFile(Z)
for i in z.infolist(): print(i.file_size,i.filename)
def stfs(b,name):
    magic=b[:4]; hs=struct.unpack('>I',b[0x340:0x344])[0]; ct=struct.unpack('>I',b[0x344:0x348])[0]; print('==',name,magic,'type %x'%ct,'header %x'%hs)
    v=b[0x379:0x379+0x24]; sep=v[2]; ftc=struct.unpack('<H',v[3:5])[0]; ftb=v[5]|v[6]<<8|v[7]<<16
    base=(hs+0xFFF)&~0xFFF; female=bool(sep&1); sh=0; print('  sep',sep,'table blocks',ftc,'at',ftb,'root hash at %x'%base)      # female: one hash table per level
    def off(n):
        k=n
        for lv in(0xAA,0x70E4):
            if n>=lv: k+=((n//lv)+1)<<sh if 1 else 0
            else:
                if lv==0xAA: k+=1<<sh
                else: pass
                if lv==0xAA and n<0xAA: return base+k*0x1000
                break
        return base+k*0x1000
    # generic: count of hash blocks before data block n
    def off(n):
        m=1 if female else 2
        c=(n//0xAA+1)*m
        if n>=0xAA: c+=(n//0x70E4+1)*m
        if n>=0x70E4: c+=m
        return base+(n+c)*0x1000
    def hashent(n):
        g=n//0xAA; first=off(g*0xAA)-0x1000*(1 if female else 2)
        return b[first+(n%0xAA)*0x18:first+(n%0xAA)*0x18+0x18]
    R=[]; bad=0; n=ftb
    ent=[]
    for i in range(ftc):
        ent.append(b[off(n):off(n)+0x1000]); h=hashent(n); bad+=hashlib.sha1(ent[-1]).digest()!=h[:20]; n=int.from_bytes(h[21:24],'big')
    t=b''.join(ent); names=[]
    for i in range(0,len(t),64):
        e=t[i:i+64]; l=e[0x28]&0x3F
        if not l: break
        nm=e[:l].decode('latin1'); d=e[0x28]&0x80; blk=e[0x29]|e[0x2A]<<8|e[0x2B]<<16; st=e[0x2F]|e[0x30]<<8|e[0x31]<<16; par=struct.unpack('>h',e[0x32:0x34])[0]; sz,=struct.unpack('>I',e[0x34:0x38]); names.append((nm,par,bool(d)))
        if d: continue
        p=nm; q=par
        while q>=0: p=names[q][0]+'/'+p; q=names[q][1]
        data=[]; n=st
        if sz>len(b): print('  bad size',nm,sz); continue
        for _ in range((sz+0xFFF)//0x1000):
            x=b[off(n):off(n)+0x1000]; h=hashent(n); bad+=hashlib.sha1(x).digest()!=h[:20]; data.append(x); n=int.from_bytes(h[21:24],'big')
        f=b''.join(data)[:sz]; assert '..' not in p and ':' not in p; o=os.path.join(OUT,name,p); os.makedirs(os.path.dirname(o),exist_ok=True); open(o,'wb').write(f); print('  %9d %s %s'%(sz,p,f[:4]))
    print('  bad hashes',bad)
for i in z.infolist():
    if i.is_dir(): continue
    b=z.read(i)
    if b[:4] in(b'LIVE',b'PIRS',b'CON '): stfs(b,os.path.basename(i.filename))
