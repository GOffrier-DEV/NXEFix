import struct,sys,json,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=[sys.argv[0]]+sys.argv[1:]
def imports(h,img,base):
    hs,_,sec,n=struct.unpack('>4I',h[8:24]); H=dict(struct.unpack('>II',h[24+8*i:32+8*i]) for i in range(n)); o=H[0x103FF]
    sz,sl,cnt=struct.unpack('>3I',h[o:o+12]); names=[x.decode() for x in h[o+12:o+12+sl].split(b'\0') if x]; p=o+12+sl; r={}
    for _ in range(cnt):
        z,=struct.unpack('>I',h[p:p+4]); ni,c=struct.unpack('>HH',h[p+36:p+40])
        for a in struct.unpack('>%dI'%c,h[p+40:p+40+4*c]):
            v,=struct.unpack('>I',img[a-base:a-base+4]); r.setdefault(names[ni],{}).setdefault(v&0xffff,[]).append((v>>24,a))
        p+=z
    return r
if __name__=='__main__':
    import xexp
    a=imports(open('hud9199.bin.hdr','rb').read(),open('hud9199.bin','rb').read(),0x913e0000)
    d=open('hud17559.xex','rb').read(); i=xexp.base(d); open('hud17559.bin','wb').write(i); hs=struct.unpack('>I',d[8:12])[0]; b=imports(d[:hs],i,0x913e0000)
    E={int(l.split('\t')[0]):('0x'+l.split('\t')[1],l.rstrip().split('\t')[2] if len(l.rstrip().split('\t'))>2 else '') for l in open('ex17559.txt')}
    print('17559 xam exports',len(E))
    for lib in a:
        x,y=set(a[lib]),set(b.get(lib,{})); print(lib,'9199 uses',len(x),'| 17559 guide uses',len(y),'| shared',len(x&y))
        if lib=='xam.xex':
            miss=[o for o in sorted(x) if o not in E or E[o][0]=='0x0']; print(' MISSING in xam 17559:',miss)
            print(' only the 9199 guide uses:'); print('  ',', '.join('%d %s'%(o,E.get(o,('',''))[1]) for o in sorted(x-y)))
            print(' only the 17559 guide uses:',len(y-x)); print('  ',', '.join('%d %s'%(o,E.get(o,('',''))[1]) for o in sorted(y-x))[:3500])
        else: print(' only 9199:',sorted(x-y))
