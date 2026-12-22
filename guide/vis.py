import struct,glob,os,sys
MAP={'btn_Count1':'btn_standard','btn_2Line-2text-Guide':'btn_twoline-icon','btn_mediaplayer':'btn_standard','Label_BodyEllipse':'Label_Body_1line'}
def edit(b,M):
    n,=struct.unpack('>H',b[18:20]); t=b.find(b'STRN'); T=[(b[t+12*i:t+12*i+4],)+struct.unpack('>II',b[t+12*i+4:t+12*i+12]) for i in range(n)]
    o,z=next((x[1],x[2]) for x in T if x[0]==b'STRN'); s=b[o:o+z]; tot,c=struct.unpack('>IH',s[:6]); L=s[6:6+tot].split(b'\0')
    assert L[-1]==b'' and len(L)-1 in(c,c-1,c+1),(len(L),c,tot,z); hit=[x for x in L if x.decode('utf-8') in M]
    if not hit: return b,0
    L=[M.get(x.decode('utf-8'),x.decode('utf-8')).encode() for x in L]; r=b'\0'.join(L); ns=struct.pack('>IH',len(r),c)+r+s[6+tot:]; d=len(ns)-z
    out=bytearray(b[:o]+ns+b[o+z:]); struct.pack_into('>I',out,14,len(out))
    for i,(nm,a,q) in enumerate(T): struct.pack_into('>II',out,t+12*i+4,a+(d if a>o else 0),len(ns) if nm==b'STRN' else q)
    return bytes(out),len(hit)
if __name__=='__main__':
    os.makedirs('w/v8m',exist_ok=True); 
    for f in glob.glob('w/v8/h9_25000/*'):
        r,k=edit(open(f,'rb').read(),MAP); open('w/v8m/'+os.path.basename(f),'wb').write(r)
        if k: print(os.path.basename(f),k)
