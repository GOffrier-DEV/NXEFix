# 9199 system pages for xam 17559.   py -X utf8 -I mkpage.py NAME.. | skin | guide | toast | all [lang]
#  NAME   hud\pg\NAME.bin/.hdr -> ag2\2\out\NAME.xex: same address, no xex imports, sections "imports" {count, entry, base, records} first, then the page's own
#  skin   the visuals, images, sounds and Live texts that all pages and the Guide use -> ag2\2\out\skin.xex (section "skin")
#  guide  m\hud9199.exe + m\hud.xzp without the skin and without the shared images -> ag2\2\out\guide.xex
#  toast  9199's pop-ups and message box icons, the one file that stays in memory -> ag2\2\out\toast.xex (section "toast")
#  lang   also one build per language, with only its texts -> ag2\2\out\<locale>\
# Shared pictures of 9199 (sharedres://, xam://) go into the page's own archive under their plain names. LiveAll/LiveProfile/LiveAddressStrings
# keep sharedres:// and are in skin.xex: guide.cpp's LoadTexts sends them there. Party and XMsgr aren't built: 17559 has its own.
import struct,sys,os,re,glob,shutil,subprocess,json,importlib.util
H=os.path.dirname(os.path.abspath(__file__)); Z=H+'\\ag2\\2'; sys.path[:0]=[Z+'\\fin',Z]; os.chdir(H)
from xur import *
import fix8,cmp8
H=os.path.dirname(os.path.abspath(__file__))
SDK=r'C:\Program Files (x86)\Microsoft Xbox 360 SDK\bin\win32\imagexex.exe'
PAGES='Friends Voicemail Quickchat Marketplace Feedback signin gamerprofile createprofile deviceselector vk minimediaplayer AvatarMiniCreator'.split()
LANGS='ja-jp zh-tw de-de es-es fr-fr it-it ko-kr pt-br zh-chs ru-ru pl-pl'.split()
BUILDS=LANGS+['en-us']           # en-us: no translations at all
SKINBASE=0x91B00000; TOASTBASE=0x91A80000; SCHEME=''; HAS={}      # HAS: files of the page itself, small letters -> bytes
rd=lambda f:open(f,'rb').read()
def mod(p,n):
    s=importlib.util.spec_from_file_location(n,p); m=importlib.util.module_from_spec(s); s.loader.exec_module(m); return m
un=None; exec(open(H+'\\w\\un.py').read().split("R={}")[0])
REPORT=[]
def say(*a): t=' '.join(map(str,a)); print('  '+t); REPORT.append(t)

# ---------------------------------------------------------------- shared files of 9199
def load_shared():
    S={}
    for scheme,dirs in(('sharedres',('w/x/s9_49180','ag/7/x9/424f00')),('xam',('w/x/s9_ef00','ag/7/x9/442780'))):
        for d in dirs:
            for r,_,F in os.walk(d):
                for f in F: S.setdefault((scheme,os.path.relpath(os.path.join(r,f),d).replace('/','\\').lower()),rd(os.path.join(r,f)))
    return S
SHARED=load_shared()
URL=re.compile(r'(sharedres|xam)://(.+)$')
def wide(b): return {m.start():m[0][:-2].decode('utf-16-be') for m in re.finditer(rb'(?:\0[\x20-\x7e]){3,}\0\0',b)}
def shared_url(s,need,where):      # new name, or None when 9199 doesn't have it
    m=URL.match(s)
    if not m: return None
    if (m[1],m[2].lower()) not in SHARED: say('NOT IN 9199',s,where); return None
    if m[2].lower().endswith('.xus'): return None
    b=SHARED[m[1],m[2].lower()]; n=m[2] if HAS.get(m[2].lower(),b)==b else 'shr_'+m[2]; assert need.setdefault(n,b)==b,n; return n

# ---------------------------------------------------------------- strings of an XUR8
def strs(b):
    _,S,_=fix8._sec(b); o,z=next((o,z) for n,o,z in S if n==b'STRN'); return b[o+6:o+z].decode('utf-8').split('\0')[:-1],o,z
def rename(b,M):
    L,o,z=strs(b)
    if not any(s in M for s in L): return b
    h,S,_=fix8._sec(b); L=[M.get(s,s) for s in L]; assert len(set(L))==len(L)
    d=struct.pack('>IH',sum(len(s.encode('utf-16-be'))//2+1 for s in L),len(L))+b''.join(s.encode()+b'\0' for s in L)
    return fix8._file(b,h,[(n,d if n==b'STRN' else b[a:a+q]) for n,a,q in S])

# ---------------------------------------------------------------- text tables
def table(b):                      # flags, [(key, string)]; flags 2: by position, 1: by object and property, 0: by name
    v,fl,sz,n=U('>BBIH',b,4); p=12; L=[]; assert sz==len(b)
    def st():
        nonlocal p
        if v==1: l,=U('>H',b,p); p+=2+2*l; return b[p-2*l:p].decode('utf-16-be','surrogatepass')
        q=b.index(b'\0',p); r=b[p:q].decode('utf-8','surrogatepass'); p=q+1; return r
    for i in range(n):
        s=st(); k=None
        if not fl&2:
            if fl&1: k=U('>I',b,p)[0]; p+=4
            else: k=st()
        L.append((k,s))
    assert p==len(b); return fl,L
def table2(fl,L):
    e=lambda s:s.encode('utf-8','surrogatepass')+b'\0'; d=b''.join(e(s)+(b'' if fl&2 else struct.pack('>I',k) if fl&1 else e(k)) for k,s in L); r=b'XUIS'+bytes([2,fl])+struct.pack('>IH',12+len(d),len(L))+d; assert table(r)==(fl,L); return r
def number(root):                  # xam 817C3AD8: children first
    r={}; c=[1]
    def go(o):
        for k in o.kids: go(k); r[c[0]]=k; c[0]+=1
    go(root); r[c[0]]=root; return r
def prop(o,C,pid):
    ch=chain(C,o.cls)[::-1]; d,i=pid>>8,pid&255; return (ch[d],C[ch[d]][1][i]['name']) if d<len(ch) and i<len(C[ch[d]][1]) else None
def table_for(b,X,Y,C5,C8,name):   # keys: (class depth<<8 | property)<<16 | object
    fl,L=table(b); out=[]
    if fl&2: return table2(fl,L),0
    for k,s in L:
        o,q=X.get(k&0xffff),Y.get(k&0xffff); p=prop(o,C5,k>>16) if o else None
        if not p: say('TEXT KEY',name,hex(k),'fits nothing in 9199 either, left out'); continue
        ch=chain(C8,q.cls)[::-1]; d=ch.index(p[0]); i=[z['name'] for z in C8[p[0]][1]].index(p[1]); n=(d<<8|i)<<16|k&0xffff; assert prop(q,C8,n>>16)==p; out.append((n,s))
    out.sort(key=lambda x:x[0]); assert len({k for k,_ in out})==len(out); return table2(fl,out),len(out)

# ---------------------------------------------------------------- XUR5 -> XUR8
def mass(s,f,g,o):
    shutil.rmtree(o,ignore_errors=True); os.makedirs(o); X=Z+'\\xbn'
    r=subprocess.run([X+'\\XUIHelper.CLI.exe','massconv','-s',s,'-f',f,'-g',g,'-o',o],cwd=X,capture_output=True,text=True,timeout=110); assert len(os.listdir(o))==len(os.listdir(s)),r.stdout[-400:]
def convert(files,name):           # {file: XUR5} -> {file: (XUR8, tree 9199, tree 17559)}, everything checked
    w=Z+'\\c\\'+name; shutil.rmtree(w,ignore_errors=True); os.makedirs(w+'\\5'); N={}
    for i,(f,b) in enumerate(files.items()): N[f]='f%03d'%i; open(w+'\\5\\'+N[f]+'.xur','wb').write(b)
    if not files: return {}
    mass(w+'\\5','xuiv12','V5',w+'\\x5'); mass(w+'\\x5','xurv8','V8',w+'\\8'); out={}; C5,C8=cmp8.T('x9199',name),cmp8.T('x17559',name)
    for f,b5 in files.items():
        b=rd(w+'\\8\\'+N[f]+'.xur'); a,_,n5=load5(b5,C5); assert not n5,(f,n5)
        b=fix8.boxes(b,b5); b=fix8.frames(b,load8(b,C8)[1]['places']); r,I,n8=load8(b,C8); cmp8.ADDED.clear(); D=cmp8.diff(a,r)
        if n8 or I['slack'] or D: say('SCENE DIFFERS',f,n8[:3],'slack',I['slack'],D[:3])
        if cmp8.ADDED: say('note',f,'animates an unchanging value more:',cmp8.ADDED)
        out[f]=(b,a,r,I['pool'])
    return out

# ---------------------------------------------------------------- archives
def trim(b):                       # pictures without the notes of the program that drew them (tEXt, pHYs): nothing reads those
    if b[:4]!=b'\x89PNG': return b
    p=8; o=b[:8]
    while p<len(b): n=12+U('>I',b,p)[0]; o+=b'' if b[p+4:p+8] in(b'tEXt',b'pHYs') else b[p:p+n]; p+=n
    return o
def xzp(out):
    out={f:trim(b) for f,b in out.items()}; D=[];n=0;dirs=b'';seen={}
    for f,b in out.items():
        if b not in seen: seen[b]=n; D.append(b); n+=len(b)
        e=f.encode('latin1'); dirs+=struct.pack('>IIB',len(b),seen[b],len(e))+e
    r=b'XUIZ'+struct.pack('>IIIIH',3,22+len(dirs)+n,0,len(dirs),len(out))+dirs+b''.join(D); assert un(r,0)[1]==out; return r
def parts(name,what): return [x for _,m in patches(name) for x in getattr(m,what,[])]
def archive(b,off,name,need,r=None):
    r=r or un(b,off)[1]; keep=parts(name,'SCENES')      # SCENES in patch.py: the only ones that are ever opened, the others and their texts stay out
    if keep:
        gone=[f for f in r if f.endswith('.xur') and f not in keep]; assert all(k in r for k in keep); x={f[:-4].lower() for f in gone}; n=len(r)
        r={f:v for f,v in r.items() if f not in gone and not(f.lower().endswith('.xus') and f.split('\\')[-1][:-4].lower() in x)}; say('scenes that are never opened, left out:',len(gone),'files',n-len(r))
    C5,C8=cmp8.T('x9199',name),cmp8.T('x17559',name); out={}; keys=0; dead={}
    cv=convert({f:x for f,x in r.items() if x[:4]==b'XUIB'},name); base={f[:-4].lower():f for f in cv}; num={f:(number(v[1]),number(v[2])) for f,v in cv.items()}
    for f,x in r.items():
        if f in cv:
            M={}
            for s in strs(cv[f][0])[0]:
                u=shared_url(s,need,f)
                if u: M[s]=u
            y=rename(cv[f][0],M); I=load8(y,C8)[1]; assert not I['slack']; out[f]=y
        elif x[:4]==b'XUIS':
            q=f.split('\\')[-1][:-4].lower()
            if not table(x)[0]&1: out[f]=table2(*table(x))
            elif q in base and '\\' in f:
                out[f],n=table_for(x,*num[base[q]],C5,C8,f); keys+=n
                if not n: del out[f]
            else: dead.setdefault(f.split('\\')[-1],[]).append(f)        # 9199 has no such scene any more: nothing can load it
        else: assert x[:4] in(b'\x89PNG',b'RIFF',b'RIFX') or f.lower().endswith(('.xma','.bin')),(f,x[:4]); out[f]=x
    if dead: say('texts of scenes that 9199 no longer has, left out:',*dead)
    say('archive %x: %d files, %d scenes the same as 9199 (pool %d bytes), %d translation keys'%(off,len(r),len(cv),sum(v[3] for v in cv.values()),keys)); return out

# ---------------------------------------------------------------- the code
class Image:
    def __init__(s,name):
        f=H+('\\pg\\'+name if name!='hud' else '\\hud9199'); s.name=name; s.b=bytearray(rd(f+'.bin')); s.h=rd(f+('.hdr' if name!='hud' else '.bin.hdr'))
        n,=U('>I',s.h,20); s.O=dict(U('>II',s.h,24+8*i) for i in range(n)); s.base=s.O[0x10201]; s.entry=s.O[0x10100]; e,=U('<I',s.b,60); s.sec=[]
        for i in range(U('<H',s.b,e+6)[0]):
            nm,vs,va,_,_=U('<8sIIII',s.b,e+248+40*i); nm=nm.rstrip(b'\0').decode()
            if nm in('.rdata','.pdata','.text','.data'): s.sec.append((nm,va,vs,U('<I',s.b,e+284+40*i)[0]))
        assert [x[0] for x in s.sec]==['.rdata','.pdata','.text','.data'],s.sec
        s.res=[]
        if 0x2FF in s.O: o=s.O[0x2FF]; z,=U('>I',s.h,o); s.res=[(s.h[o+4+16*j:o+12+16*j].rstrip(b'\0').decode(),)+U('>II',s.h,o+12+16*j) for j in range((z-4)//16)]
        s.imports=[]
        for lib,L in mod(H+'\\imp.py','imp').imports(s.h,bytes(s.b),s.base).items():
            assert lib in('xam.xex','xboxkrnl.exe'),lib
            for o,l in L.items():
                for t,a in l: s.imports.append((a,t,int('xam' not in lib),o))
        s.imports.sort(); s.end=s.sec[3][1]+s.sec[3][2]; assert not s.res or s.end<=min(r[1] for r in s.res)-s.base
        x,=U('>I',s.h,U('>I',s.h,16)[0]+0x160); s.exports=[]; s.stub={a:o for a,t,l,o in s.imports if t==1 and not l}
        if x: n=U('>11I',s.b,x-s.base); s.exports=[(n[8]<<16)+U('>I',s.b,x-s.base+44+4*i)[0] for i in range(n[9])]; assert n[10]==1
        s.done={}; s.shim28={}
    def W(s,a): return U('>I',s.b,a-s.base)[0]
    def put(s,a,old,new,why):
        if a in s.done: assert s.done[a]==new,(hex(a),'patched twice'); return
        assert s.W(a)==old,(s.name,hex(a),hex(s.W(a)),'expected',hex(old),why); struct.pack_into('>I',s.b,a-s.base,new); s.done[a]=new
    def text(s): return range(s.base+s.sec[2][1],s.base+s.sec[2][1]+(s.sec[2][2]&~3),4)
    def bl(s,a):
        w=s.W(a)
        if w>>26!=18 or not w&1: return None
        d=w&0x3fffffc; return a+d-((d&0x2000000)<<1)
    def string(s,a,old,new):
        o=a-s.base; q=old.encode('utf-16-be')+b'\0\0'; r=new.encode('utf-16-be')+b'\0\0'; assert s.b[o:o+len(q)]==q or s.b[o:o+len(r)]==r,(hex(a),old); assert len(r)<=len(q)
        s.b[o:o+len(q)]=r+bytes(len(q)-len(r))
def common(I):                     # what every page needs, found by pattern
    hit=[]; T=list(I.text()); W=I.W; P=lambda a,o,n,w:(I.put(a,o,n,w),hit.append((w,a)))
    calls={}
    for a in T:
        t=I.bl(a)
        if t: calls.setdefault(t,[]).append(a)
    # message makers: stwu r1,-X; ..; li r4,NUMBER; ..; bl header; li r5,SIZE; mr r4,rX; bl data
    make={}
    for a in T[4:-8]:
        if W(a)>>16!=0x3880: continue
        k=next((k for k in range(a+4,a+40,4) if I.bl(k)),None)
        if k and W(k+4)>>16==0x38A0 and W(k+8)>>26==31 and W(k+8)>>1&1023==444 and I.bl(k+12):
            f=next(q for q in range(a,a-80,-4) if W(q)==0x7D8802A6); make[W(a)&0xffff,a]=(f,k+4,W(k+4)&0xffff,I.bl(k),I.bl(k+12))
    heads={v[3:] for (n,_),v in make.items() if 2000<=n<2060}; make={k:v for k,v in make.items() if v[3:] in heads}
    for (n,a),(f,sz,size,_,_) in make.items():
        if n==6 and size==8: P(a,0x38800006,0x38800007,'XM_GET_BOUNDS is message 7'); continue
        if n==2035:                # XM_SET_SMOOTHSCROLL: a word more at the end; the maker's callers must have room for it behind the data
            for c in calls.get(f,[]):
                q0=next(q for q in range(c,c-48,-4) if W(q)>>16==0x9421); assert W(q0)==0x9421FF60 and any(W(q)==0x38810070 for q in range(q0,c,4)),hex(c)
            P(sz,0x38A00014,0x38A00018,'XM_SET_SMOOTHSCROLL has 24 bytes, sent from '+(' '.join(map(hex,calls.get(f,[]))) or 'nowhere')+', size'); continue
        if n in(5,8,2006,2017) : say('CHECK: makes message',n,hex(a)); continue
        if n not in(2007,2009): continue
        # 8 -> 28 bytes of data. Sent through xam 863: the common shim SendMessage28 (ag2\6\host.h) gives it room and nothing is changed here.
        # Any other sender would need the larger frame: message at 60h, data at 50h, frame 90h -> 50h, 70h, B0h. Never both.
        assert size==8; words=[(sz,0x38A00008,0x38A0001C)]; via=[]
        for c in calls.get(f,[]):
            s=next(q for q in range(c,c-48,-4) if W(q)>>16==0x9421); assert W(s)==0x9421FF70,(hex(s),hex(W(s))); e=next(q for q in range(c,c+80,4) if W(q)==0x38210090)
            words+=[(s,0x9421FF70,0x9421FF50),(e,0x38210090,0x382100B0)]; via+=[I.stub.get(I.bl(q)) for q in range(c+4,e,4) if I.bl(q)]
            for q in range(s+4,e,4):
                w=W(q); op=w>>26
                if op in(14,32,48) and w>>16&31==1: words.append((q,w,w&0xffff0000|{(14,0x50):0x70,(14,0x60):0x50,(32,0x50):0x70,(32,0x54):0x74}[op,w&0xffff]))
        if not calls.get(f): say('message %d: maker'%n,hex(f),'is never called')
        elif all(v==863 for v in via): I.shim28.update({q:new for q,_,new in words}); say('message %d (8 -> 28 bytes): SHIM 863, sent from'%n,*[hex(c) for c in calls[f]])
        else: [P(q,old,new,'message %d (8 -> 28 bytes): WORDS'%n) for q,old,new in words]
    # XM_PARENT_CHANGED: a register loaded from message+4, compared with 5 and with other XUI messages in the same function
    for a in T:
        w=W(a)
        if w>>26!=10 or w&0xffff!=5: continue
        r=w>>16&31; L=None; other=set()
        for q in range(a-4,max(T[0],a-200),-4):
            v=W(q)
            if v in(0x4E800020,0) or v==0x7D8802A6: break
            if v>>26==10 and v>>16&31==r: other.add(v&0xffff)
            if v>>26==32 and v>>21&31==r: L=v; break
            if v>>26 in(14,15) and v>>21&31==r or v>>26==31 and v>>1&1023==444 and v>>16&31==r: break
        for q in range(a+4,min(T[-1],a+60),4):
            v=W(q)
            if v>>26==10 and v>>16&31==r: other.add(v&0xffff)
        if L is not None and L&0xffff==4 and other&{14,19,36,39,2006,2007,2015,2017,2022}: P(a,w,w+1,'XM_PARENT_CHANGED is message 6')
        elif L is not None and L&0xffff==4: say('compares [x+4] with 5, not a message:',hex(a),'other values',sorted(other))
    # AsyncTaskManager: a page has its own class under the first free name (0..9) and its own layout. With a fixed name it would get xam's, which grew
    s=bytes(I.b).find('AsyncTaskManager'.encode('utf-16-be'))
    if s>=0:
        A=s+I.base; pick=[a for a in T if W(a)>>16&0xFC1F==0xB000|(W(a)>>16&31) and W(a)&0xffff==0x20 and any(W(q)&0xFC00FFFF==0x38000030 for q in range(a-16,a,4))]
        store=[a for a in T[:-7] if [W(a+4*i) for i in(0,1,3,5)]==[0x817F0000,0x38600000,0x817F0000,0x817F0000] and W(a+8)&0xFC1FFFFF==0x900B0008 and W(a+16)&0xFC1FFFFF==0x900B000C and W(a+24)&0xFC1FFFFF==0x900B0028]
        assert store,I.name
        if I.name=='hud': say('AsyncTaskManager: the Guide uses xam\'s, see mkmod.py',[hex(a) for a in store])
        elif pick: say('AsyncTaskManager: takes a free name at',[hex(a) for a in pick],'own object, use at',[hex(a) for a in store],'needs nothing')
        else:
            if I.b[s+33]==48: I.string(A,'AsyncTaskManager0','AsyncTaskManagerF')
            say('AsyncTaskManager: fixed name, which is xam\'s; own name at',hex(A),'use at',[hex(a) for a in store])
    by={}
    for w,a in hit: by.setdefault(w,[]).append(hex(a))
    for w,l in by.items(): say(w+':',*l)
    if not by: say('no message patterns in this one')
def patches(only=None):
    for n in [only] if only else PAGES:
        for f in glob.glob(H+'\\ag2\\*\\'+n+'\\patch.py'): yield n,mod(f,'patch_'+n)
def own(I,need):                   # the page's patch.py
    fs=glob.glob(H+'\\ag2\\*\\'+I.name+'\\patch.py')
    for f in fs:
        m=mod(f,'patch_'+I.name)
        W=[w for w in getattr(m,'WORDS',[]) if w[0] not in I.shim28]; left=len(getattr(m,'WORDS',[]))-len(W)
        assert all(I.shim28.get(w[0],w[2])==w[2] for w in m.WORDS)
        if left: say('its',left,'words for the 28 byte messages are left out, the shim does it')
        for w in W: I.put(w[0],w[1],w[2],w[3] if len(w)>3 else '')
        for a,o,n in(x[:3] for x in getattr(m,'STRINGS',[])):
            if not URL.match(o): I.string(a,o,n)                # shared files: urls() below
        for i in getattr(m,'IMAGES',[]):
            if i.lower().endswith('.xus'): continue             # in skin.xex
            u=i if '://' in i else next((s+'://'+os.path.basename(i) for s in('sharedres','xam') if (s,os.path.basename(i).lower()) in SHARED),i)
            if not URL.match(u) or not (shared_url(u,need,'patch.py') or HAS.get(os.path.basename(i).lower())): say('IMAGE WANTED BY patch.py NOT FOUND',i)
        say(os.path.relpath(f,H),len(getattr(m,'WORDS',[])),'words',len(getattr(m,'STRINGS',[])),'strings',len(getattr(m,'IMAGES',[])),'images')
    if not fs: say('no patch.py yet')
def urls(I,need):
    n=0; lim=min([r[1]-I.base for r in I.res]+[I.end])
    wants={x[1] for _,m in patches(I.name) for x in getattr(m,'STRINGS',[])}|{os.path.basename(x).lower() for _,m in patches(I.name) for x in getattr(m,'IMAGES',[])}; any_=bool(list(patches(I.name))); idle=[]
    for o,s in wide(bytes(I.b[:lim])).items():
        m=URL.match(s)
        if m and any_ and not s.endswith('.xus') and s not in wants and m[2].lower() not in wants: idle.append(m[2]); continue
        u=shared_url(s,need,hex(o+I.base))
        if u: I.string(o+I.base,s,u); n+=1
    say(n,'names of shared files in the code now plain'+('; left alone, not in patch.py:' if idle else ''),*idle)
def pe(I):
    W=I.W; ret=next((a for a in I.text() if W(a)==0x38600001 and W(a+4)==0x4E800020),None)
    if not ret:                    # behind the code, where the section's last page has room
        n,v,z,f=I.sec[2]; o=z+7&~7; assert o+8<=I.sec[3][1]-v and not any(I.b[v+z:v+o+8]); struct.pack_into('>II',I.b,v+o,0x38600001,0x4E800020); I.sec[2]=(n,v,o+8,f); ret=I.base+v+o
    sec=[(n,v,z,f,bytes(I.b[v:v+z])) for n,v,z,f in I.sec]; end=(I.end+0xfff)&~0xfff; ex=(0,0)
    if I.exports:                  # an ordinary export table by number; imagexex makes the xex one of it
        nm=(I.name+'.xex').encode()+b'\0'; k=len(I.exports); d=struct.pack('<IIHHIIIIIII',0,0,0,0,end+40+4*k,1,k,0,end+40,0,0)+b''.join(struct.pack('<I',a-I.base) for a in I.exports)+nm
        sec.append(('.edata',end,len(d),0x40000040,d)); ex=(end,len(d)); end+=0x1000; I.dropped=0x1000
    e=0x80; o=e+24; h=bytearray(0x400); h[:2]=b'MZ'; struct.pack_into('<I',h,60,e); h[e:e+4]=b'PE\0\0'
    struct.pack_into('<HHIIIHH',h,e+4,0x1F2,len(sec),0x4B7D142C,0,0,0xE0,0x2102); t=I.sec[2]
    struct.pack_into('<HBBIIIIII',h,o,0x10B,8,0,t[2]+0x1ff&~0x1ff,0x8000,0,ret-I.base,t[1],0x400); struct.pack_into('<IIIHHHHHHIIIIHHIIIIII',h,o+28,I.base,0x1000,0x200,0,0,0,0,1,0,0,end,0x400,0,14,0,0x40000,0x40000,0x100000,0x1000,0,16)
    struct.pack_into('<II',h,o+96,*ex); struct.pack_into('<II',h,o+96+24,I.sec[1][1],I.sec[1][2]); q=o+0xE0; out=bytearray(h)
    for n,v,z,f,d in sec:
        d+=bytes(-len(d)%0x200); struct.pack_into('<8sIIIIIIHHI',h,q,n.encode(),z,v,len(d),len(out),0,0,0,0,f); out+=d; q+=40
    assert q<=0x400; out[:0x400]=h; return bytes(out),end-getattr(I,"dropped",0)      # imagexex takes .edata out again
def link(exe,base,secs,out,imageend):          # skin.xex isn't compressed: 0.17 s to load instead of 0.22, and the Guide waits for it
    w=Z+'\\t'; shutil.rmtree(w,ignore_errors=True); os.makedirs(w); os.makedirs(os.path.dirname(out),exist_ok=True); open(w+'\\i.exe','wb').write(exe); x=''
    for i,(n,b) in enumerate(reversed(secs)): open(w+'\\s%d'%i,'wb').write(b); x+='  <section name="%s" file="s%d"/>\n'%(n,i)       # imagexex puts the last one first
    open(w+'\\x.xml','w').write('<?xml version="1.0"?>\n<xex>\n  %s\n  <mediatypes><allpackages/></mediatypes>\n  <sysdll/>\n  <baseaddr addr="0x%08X"/>\n%s</xex>\n'%('' if out.endswith('skin.xex') else '<format><compressed/></format>',base,x))
    if os.path.exists(out): os.remove(out)
    r=subprocess.run([SDK,'/nologo','/config:x.xml','/out:'+out,'i.exe'],cwd=w,capture_output=True,text=True); assert os.path.exists(out),r.stdout+r.stderr
    import secs as S
    b,z,l,ex,O=S.secs(out); assert b==base and 0x103ff not in O and sorted((n,q) for n,_,q in l)==sorted((n,len(d)) for n,d in secs),(hex(b),l)
    if secs[0][0]=='imports': assert l[0][0]=='imports' and l[0][1]==base+imageend,(l,hex(imageend))
    return z,l,ex
def imports(I): return struct.pack('>III',len(I.imports),I.entry,I.base)+b''.join(struct.pack('>IBBH',a,t,l,o) for a,t,l,o in I.imports)
def only(out,lang):                # one language: its texts, and English for what it doesn't have
    return {f:b for f,b in out.items() if '\\' not in f or f.split('\\')[0].lower()==lang}
def build(name,need,langs):
    print('##',name); REPORT.clear(); I=Image(name); HAS.clear(); [HAS.update({f.lower():x for f,x in un(bytes(I.b),a-I.base)[1].items()}) for _,a,_ in I.res]; common(I); drop=parts(name,'NOSECTIONS'); own(I,need); urls(I,need); A=[(n,archive(bytes(I.b),a-I.base,name,need)) for n,a,z in I.res if n not in drop]
    if drop: say('sections left out:',*drop)
    if need: A[-1][1].update({f:x for f,x in need.items() if f not in A[-1][1]}); say('shared pictures in its archive:',sum(map(len,need.values())),'bytes',*sorted(need))
    exe,end=pe(I); imp=imports(I); z,l,ex=link(exe,I.base,[('imports',imp)]+[(n,xzp(o)) for n,o in A],Z+'\\out\\'+name+'.xex',end); assert bool(ex)==bool(I.exports)
    was=len(I.b); r={'image':was,'now':z,'file':os.path.getsize(Z+'\\out\\'+name+'.xex')}; per={}
    for g in BUILDS if A else []:
        if langs: per[g]=link(exe,I.base,[('imports',imp)]+[(n,xzp(only(o,g))) for n,o in A],Z+'\\out\\'+g+'\\'+name+'.xex',end)[0]
        else: per[g]=(end+0x1000+sum(len(xzp(only(o,g))) for _,o in A)+0xfff)&~0xfff
    if per: r['one language']=max(per.values())
    say('memory 9199 %dK, now %dK, one language at most %dK; file %dK; %d imports%s'%(was>>10,z>>10,r.get('one language',z)>>10,r['file']>>10,len(I.imports),', exports '+' '.join(map(hex,I.exports)) if I.exports else '')); r['report']=list(REPORT); return r
# ---------------------------------------------------------------- the skin
SK='w/x/s9_75c80/'
XAMDRAWN='XuiMessageBox2 XuiMessageBox3 XuiMessageBox4 PasscodeMessageBox btn_PasscodeCheck edit_Error XuiEdit'.split()     # ag2\\8\\xamdrawn\\open.md
XAMFILES='dpad_32x.png lb_32x.png lt_32x.png rb_32x.png rt_32x.png'.split()
def tree5(b,name): return load5(b,cmp8.T('x9199',name))[0]
def ident(o): return next((p[3] for p in o.props if p[0]=='Id'),None)
def wanted(vis):                   # visual -> who asks first
    why={}; C=dict(cmp8.T('x9199','hud'))
    for n in PAGES:
        for k,v in cmp8.PG.get(n,{}).items(): C.setdefault(k,(v[0],v[1]))
    def asks(o):
        P={q[0]:q[3] for q in o.props}; r=set()
        if P.get('Visual'): r.add(P['Visual'])
        else:
            for c in(P.get('ClassOverride'),o.cls):
                if c in C and 'XuiControl' in chain(C,c): r|=set(chain(C,c))&set(vis)
        for t in o.tl:
            for i,x in enumerate(t[1]):
                if x[2]==5: r|={f[3][i] for f in t[2] if f[3][i] and (x[0]=='Visual' or f[3][i] in vis)}
        for q in o.props:
            if q[2]==5 and q[0] not in('Id','Text','Visual') and q[3] in vis: r.add(q[3])
        return r
    miss={}
    def add(v,w):
        if v not in vis: miss.setdefault(v,w); return
        if v in why: return
        why[v]=w
        for p,o in walk(vis[v]):
            for x in asks(o): add(x,v)
    for n in PAGES+['hud']:
        I=Image(n)
        for a,s in wide(bytes(I.b[:I.end])).items():
            if s in vis: add(s,n+' code')
        for _,a,_ in I.res:
            for f,x in un(bytes(I.b),a-I.base)[1].items():
                if x[:4]==b'XUIB' and f in (parts(n,'SCENES') or [f]):
                    for p,o in walk(tree5(x,n)):
                        for v in asks(o): add(v,n+' '+f+p)
    for v in XAMDRAWN: add(v,'drawn by xam')
    for n,m in patches():
        for v in getattr(m,'VISUALS',[]): add(v,n+' patch.py')
    for v in 'Reputation btn_party btn_party1 List_CommunitySessions btn_CommunitySessions List_RecentPlayers btn_RecentPlayers btn_itemSpinnerParty btn_spinner_party Label_MetaHead_1lineMsngr edit_AutoScroll'.split(): add(v,'Friends patch.py NOTES')
    old=un(rd('m/skin.xzp'),0)[1]
    for p,o in walk(load8(old['hudbkgnd.xur'],cmp8.T('x17559','hud'))[0]):
        for v in asks(o):
            if v in vis or o.cls!='XuiControl': add(v,'frame'+p)
    for o in load8(old['skin.xur'],cmp8.T('x17559','hud'))[0].kids:       # what the Guide's skin has now stays
        if ident(o) not in why: say('only in the Guide\'s present skin:',ident(o)); add(ident(o),'guide skin')
    return why,miss,old
def hollow(base):                  # a module with nothing but a return-true. One without any program locked the console up (with XBDM's list of modules)
    I=type('X',(),{})(); I.b=bytearray(0x3000); I.base=base; struct.pack_into('>II',I.b,0x1000,0x38600001,0x4E800020); I.end=0x2004; I.exports=[]; I.text=lambda:range(base+0x1000,base+0x1008,4); I.W=lambda a:U('>I',I.b,a-base)[0]
    I.sec=[('.rdata',0x400,0x100,0x40000040),('.pdata',0x600,8,0x40000040),('.text',0x1000,8,0x60000020),('.data',0x2000,4,0xC0000040)]; return pe(I)
def skin(known,langs):
    print('## skin'); REPORT.clear(); HAS.clear(); b5=rd('w/sk9/skin.xur'); a=tree5(b5,'hud'); vis={ident(o):o for o in a.kids}; why,miss,old=wanted(vis); drop=set(vis)-set(why)
    say('visuals in 9199:',len(vis),'needed:',len(why),'left out:',len(drop))
    for v,w in miss.items(): say('VISUAL NOT IN 9199\'S SKIN',v,w)
    w=Z+'\\c\\skin'; shutil.rmtree(w,ignore_errors=True); os.makedirs(w+'\\5'); open(w+'\\5\\skin.xur','wb').write(b5); mass(w+'\\5','xuiv12','V5',w+'\\x5')
    def conv(drop,d):
        x=open(w+'\\x5\\skin.xui',encoding='utf-8-sig',newline='').read(); out=[];p=0;n=0
        for m in re.finditer(r'<(/?)XuiVisual>\r?\n?',x):
            if not m[1]:
                if not n: q=m.start()
                n+=1; continue
            n-=1
            if n: continue
            i=re.search(r'<Id>(.*?)</Id>',x[q:m.end()])[1].replace('&amp;','&')
            if i in drop: out.append(x[p:q]); p=m.end()
        os.makedirs(w+'\\'+d); open(w+'\\'+d+'\\skin.xui','w',encoding='utf-8-sig',newline='').write(''.join(out)+x[p:]); mass(w+'\\'+d,'xurv8','V8',w+'\\'+d+'8')
        C8=cmp8.T('x17559','hud'); b=fix8.boxes(rd(w+'\\'+d+'8\\skin.xur'),b5); b=fix8.frames(b,load8(b,C8)[1]['places']); r,I,n8=load8(b,C8); assert not n8 and not I['slack'],(n8,I['slack']); return b,r,I
    fb,fr,fi=conv(set(),'full'); b,r,I=conv(drop,'trim'); kept={ident(o):o for o in r.kids}; assert set(kept)==set(why)&set(vis)
    for v,o in kept.items():
        D=cmp8.diff(vis[v],o)
        if D: say('VISUAL DIFFERS',v,D[:3])
    say('skin.xur: file %d -> %d, memory when loaded %d -> %d (now: %d)'%(len(fb),len(b),fi['pool'],I['pool'],load8(old['skin.xur'],cmp8.T('x17559','hud'))[1]['pool']))
    out={}; M={}; need={}
    for s in strs(b)[0]:
        u=shared_url(s,need,'skin.xur')
        if u: M[s]=u
        elif os.path.isfile(SK+s): out[s]=rd(SK+s)
        elif re.search(r'\.(png|xma|jpg)$',s,re.I): say('FILE NOT IN 9199\'S SKIN',s)
    y=rename(b,M); assert not load8(y,cmp8.T('x17559','hud'))[1]['slack']; out={'skin.xur':y,**out}
    def put(f,x): assert out.get(f,x)==x,('two different files',f); out[f]=x
    for f,x in need.items(): put(f,x)
    for f in XAMFILES+[f for _,m in patches() for f in getattr(m,'SKINFILES',[])]:
        if os.path.isfile(SK+f): put(f,rd(SK+f))
        else: say('SKIN FILE WANTED BUT NOT IN 9199',f)
    card={os.path.relpath(f,'w/x/s9_0'):rd(f) for f in glob.glob('w/x/s9_0/**/*',recursive=True) if os.path.basename(f) in('GamerCard.xur','GamerCard.xus','Star.png')}; n2={}       # xam 9199's gamer card, for CardFile
    for f,x in archive(None,0,'hud',n2,card).items(): put(f,x)
    for f,x in n2.items(): put(f,x)
    put('hudbkgnd.xur',old['hudbkgnd.xur'])
    for s in strs(old['hudbkgnd.xur'])[0]:
        if s in old: put(s,old[s])
    for f in old:
        if f not in out and not f.lower().endswith('.xus') and f!='skin.xur': say('in the Guide\'s present skin, nothing names it now:',f)
    urls_={'LiveAll.xus','LiveProfile.xus','LiveAddressStrings.xus'}; assert not any(f.startswith('shr_') for f in need)
    for f in sorted(urls_):
        x=next(SHARED[s,f.lower()] for s in('sharedres','xam') if (s,f.lower()) in SHARED)
        if f.lower().endswith('.xus'):
            put(f,table2(*table(x)))
            for g in LANGS:
                k=('sharedres',g+'\\'+f.lower())
                if k in SHARED: put(g+'\\'+f,table2(*table(SHARED[k])))
                else: say('no',f,'in',g,'in 9199')
        else: put(f,x)
    from collections import Counter; c=Counter(); 
    for f,x in out.items(): c[f.rsplit('.',1)[1].lower()+(' in other languages' if '\\' in f else '')]+=len(x)
    say('contents',dict(c))
    exe,end=hollow(SKINBASE); z=link(exe,SKINBASE,[('skin',xzp(out))],Z+'\\out\\skin.xex',end)[0]; one=0
    for g in BUILDS:
        q=xzp(only(out,g)); one=max(one,end+len(q)+0xfff&~0xfff)
        if langs: link(exe,SKINBASE,[('skin',q)],Z+'\\out\\'+g+'\\skin.xex',end)
    say('memory %dK, one language at most %dK; file %dK; %d files'%(z>>10,one>>10,os.path.getsize(Z+'\\out\\skin.xex')>>10,len(out))); open(Z+'\\visuals.txt','w',encoding='utf-8').write('\n'.join('%s\t%s'%x for x in sorted(why.items()))+'\n\nleft out:\n'+'\n'.join(sorted(drop))); return {'report':list(REPORT),'now':z}
def guide(langs):                  # m\ as mkmod.py and pack4.py left it; only where the shared files are changes
    print('## guide'); REPORT.clear(); HAS.clear(); need={}; I=Image('hud'); HAS.update({f.lower():x for f,x in un(bytes(I.b),0x25000)[1].items()}); mine=archive(bytes(I.b),0x25000,'hud',need); was=un(rd('m/hud.xzp'),0)[1]; orig=un(bytes(I.b),0x25000)[1]; C=cmp8.T('x17559','hud')
    extra={f for f in was if f not in orig}; say('pictures of 9199\'s shared files, as in m\\hud.xzp:',*sorted(extra)); mine.update({f:was[f] for f in extra}); assert all(was.get(f)==x for f,x in need.items())
    for f,x in was.items():
        if f not in mine: say('in m\\hud.xzp but not made here',f); continue
        if x[:4]==b'XUIB':
            p=load8(x,C)[0]; q=load8(mine[f],C)[0]; D=cmp8.diff(p,q)
            if D: say('scene differs from the working Guide\'s',f,len(D),D[:2])
        elif x!=mine[f]: say('file differs from the working Guide\'s',f)
    for f in mine:
        if f not in was: say('made here, not in m\\hud.xzp',f)
    exe=bytearray(rd('m/hud9199.exe'))
    imp=rd('m/imports.bin'); z=link(bytes(exe),0x91A00000,[('imports',imp),('hud',xzp(mine))],Z+'\\out\\guide.xex',0x25000)[0]; one=0
    for g in BUILDS:
        q=xzp(only(mine,g)); one=max(one,0x26000+len(q)+0xfff&~0xfff)
        if langs: link(bytes(exe),0x91A00000,[('imports',imp),('hud',q)],Z+'\\out\\'+g+'\\guide.xex',0x25000)
    say('memory %dK with its small skin -> %dK without a skin, one language at most %dK'%(0x7e000>>10,z>>10,one>>10)); return sorted(need),{'report':list(REPORT),'now':z}
def toast():                       # all languages in one: a few hundred bytes each
    print('## toast'); REPORT.clear(); td=H+'\\ag2\\8\\xamdrawn\\notify\\files'; t={os.path.relpath(f,td):rd(f) for f in sorted(glob.glob(td+'\\**\\*',recursive=True)) if os.path.isfile(f)}
    exe,end=hollow(TOASTBASE); z=link(exe,TOASTBASE,[('toast',xzp(t))],Z+'\\out\\toast.xex',end)[0]; say('memory %dK, %d files'%(z>>10,len(t))); return {'report':list(REPORT),'now':z}
if __name__=='__main__':
    a=sys.argv[1:]; langs='lang' in a; a=[x for x in a if x!='lang']; R={}; J=Z+'\\need.json'
    known=json.load(open(J)) if os.path.exists(J) else {}
    for n in(PAGES if 'all' in a else a):
        if n in PAGES: need={}; R[n]=build(n,need,langs); known[n]=sorted(need)
    if 'guide' in a or 'all' in a: known['hud'],R['guide']=guide(langs)
    if 'toast' in a or 'all' in a: R['toast']=toast()
    if 'skin' in a or 'all' in a: assert set(known)>=set(PAGES+['hud']),'run all first'; R['skin']=skin(known,langs)
    json.dump(known,open(J,'w'),indent=1); f=Z+'\\report.json'; r=json.load(open(f)) if os.path.exists(f) else {}; r.update(R); json.dump(r,open(f,'w'),indent=1)
