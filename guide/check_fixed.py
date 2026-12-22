# applies fix8 and the drop lists to today's archives, packs them here and checks the result against 9199 once more
import sys,os,glob,shutil; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import fix8, loc, trim
from trim import *
from loc import xus,number,prop
def pack(out,fn):
    D=b'';dirs=b'';seen={}
    for n,b in out.items():
        if b not in seen: seen[b]=len(D); D+=b
        e=n.encode('latin1'); dirs+=struct.pack('>IIB',len(b),seen[b],len(e))+e
    open(fn,'wb').write(b'XUIZ'+struct.pack('>IIIIH',3,22+len(dirs)+len(D),0,len(dirs),len(out))+dirs+D); return 22+len(dirs)+len(D)
def fx(b8,b5):
    b=fix8.boxes(b8,b5); return fix8.frames(b,load8(b,C8)[1]['places'])
def tree(o,f=lambda s:s): return (o.cls,repr([(p[0],p[1],p[3]) for p in o.props]),repr(o.frames),repr([(t[0],t[1],t[2]) for t in o.tl]),[tree(k) for k in o.kids])
NXE='dash9199-extracted/xam/shrdres/'
ICONS=['ico_32x_Mail.png','ico_32x_Friend.png','ico_64x_GameDownloads.png','ico_64x_controller.png','ico_64x_trophy.png','ico_64x_voiceChatInvite.png']
import importlib.util as u
s=u.spec_from_file_location('v',H+'/../../vis.py'); Vz=u.module_from_spec(s); s.loader.exec_module(Vz)
P0=P1=0; hud=dict(HUD)
for n,k,b,b8,b5 in ours():
    if n=='skin.xur': continue
    c=fx(b,b5); r0,I0,_=load8(b,C8); 
    c,hit=Vz.edit(c,{'sharedres://'+i:i for i in ICONS})
    r1,I1,N=load8(c,C8); assert not N and not I1['slack']; P0+=I0['pool'];P1+=I1['pool']; hud[k]=c
    a5=load5(b5,C5)[0]
    for (p,x),(q,y),(w,z) in zip(walk(a5),walk(r1),walk(r0)):
        A,Bb,Z=[next((v[3] for v in o.props if v[0]=='Points'),None) for o in(x,y,z)]
        assert A==Bb and x.frames==y.frames and [t for t in y.tl]==[t for t in z.tl]
    for f in list(hud):
        if '\\' in f and f.split('\\')[1][:-4].lower()==k[:-4].lower():
            hud[f]=fix8.keys(HUD[f]); X=number(a5);Y=number(r1)
            for (o,s0),(m,s1) in zip(xus(HUD[f])[1],xus(hud[f])[1]): assert s0==s1 and prop(X[o&0xffff],C5,o>>16)==prop(Y[m&0xffff],C8,m>>16)
            if not xus(hud[f])[1]: del hud[f]
for i in ICONS: hud[i]=open(NXE+i,'rb').read()
print('pages: pool',P0,'->',P1)
x=open(W+'nx5/skin.xui',encoding='utf-8-sig',newline='').read(); b5=open(W+'n5/skin.xur','rb').read(); 
full=fx(SKIN['skin.xur'],b5); I=load8(full,C8)[1]; print('whole skin fixed: file',len(full),'pool',I['pool'],'slack',I['slack'])
t=convert(trim(x,drop),'trim'); t=Vz.edit(t,{'sharedres://'+i:i for i in SKIN})[0]; t=fx(t,b5); r,I,N=load8(t,C8); assert not N and not I['slack']
print('trimmed skin: file',len(t),'pool',I['pool'],'strings',sum(2*len(s)+2 for s in I['strings'])+4*len(I['strings']))
o5={next(p[3] for p in o.props if p[0]=='Id'):o for o in load5(b5,C5)[0].kids}
for o in r.kids:
    i=next(p[3] for p in o.props if p[0]=='Id')
    for (p,x1),(q,y1) in zip(walk(o5[i]),walk(o)): assert x1.cls==y1.cls and x1.frames==y1.frames and next((v[3] for v in x1.props if v[0]=='Points'),0)==next((v[3] for v in y1.props if v[0]=='Points'),0) and len(x1.tl)==len(y1.tl)
S=set(I['strings']); skin={n:b for n,b in SKIN.items() if n.endswith('.xus') or n in S or n in('A-Button.png','B-Button.png','X-Button.png','Y-Button.png')}; skin['skin.xur']=t; skin['hudbkgnd.xur']=open(H+'/../../w/frame.xur','rb').read()
for n in('HUD_open.xma','HUD_close.xma'): skin[n]=open(H+'/../../w/x/s9_ef00/'+n,'rb').read()
skin['PlayTimerIconSmall.png']=open(H+'/../../w/x/s9_ef00/PlayTimerIconSmall.png','rb').read()
z=lambda d:len(pack(d,H+'/x') if 0 else b'')
a=pack(HUD,H+'/x.xzp'),pack(SKIN,H+'/x.xzp'); c=pack(hud,H+'/hud.xzp'),pack(skin,H+'/skin.xzp'); os.remove(H+'/x.xzp')
print('hud.xzp',a[0],'->',c[0],'files',len(HUD),'->',len(hud)); print('skin.xzp',a[1],'->',c[1],'files',len(SKIN),'->',len(skin))
L={}
for d in(hud,skin):
    for n,b in d.items():
        if '\\' in n: L[n[:n.index('\\')]]=L.get(n[:n.index('\\')],0)+len(b)+9+len(n)
print('languages',L)
