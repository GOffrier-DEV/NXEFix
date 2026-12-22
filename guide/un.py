import struct,os,re,collections
def un(d,o):
    fl,tot,_,ds,n=struct.unpack('>IIIIH',d[o+4:o+22]); p=o+22; r={}
    for _ in range(n):
        sz,of,l=struct.unpack('>IIB',d[p:p+9]); p+=9
        if fl&2: nm=d[p:p+l].decode('latin1'); p+=l
        else: nm=d[p:p+2*l].decode('utf-16-be'); p+=2*l
        r[nm]=d[o+22+ds+of:o+22+ds+of+sz]
    return fl,r
R={}
for t,f in(('h9','hud9199.bin'),('h17','hud17559.bin'),('s9','w/skin9.bin'),('s17','w/skin17.bin')):
    d=open(f,'rb').read()
    for m in re.finditer(b'XUIZ',d):
        fl,r=un(d,m.start()); k='%s_%x'%(t,m.start())
        for n,b in r.items():
            q='w/x/'+k+'/'+n.replace('\\','/'); os.makedirs(os.path.dirname(q),exist_ok=True); open(q,'wb').write(b)
        c=collections.Counter(n.rsplit('.',1)[-1] for n in r)
        print(k,'ver',fl,len(r),dict(c),'xur vers',collections.Counter(struct.unpack('>I',b[4:8])[0] for n,b in r.items() if n.endswith('xur')), 'magic',collections.Counter(b[:4] for n,b in r.items() if n.endswith(('xur','xus'))))
        if len(r)<60: print('   ',[ (n,len(b)) for n,b in r.items()])
