# makes skin.xui without the visuals of reach.py's drop list, converts it, and measures
import sys,os,re,subprocess,shutil; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import reach as R
from reach import *
SAFE=set()           # visuals to keep although nothing asks for them
def trim(xml,drop):
    out=[];p=0;d=0
    for m in re.finditer(r'<(/?)XuiVisual>\r?\n?',xml):
        if not m[1]:
            if d==0: a=m.start()
            d+=1; continue
        d-=1
        if d: continue
        i=re.search(r'<Id>(.*?)</Id>',xml[a:m.end()])[1].replace('&amp;','&')
        if i in drop: out.append(xml[p:a]); p=m.end()
    return ''.join(out)+xml[p:]
def convert(xml,name):
    a,b=H+'\\t_'+name,H+'\\o_'+name
    for d in(a,b): shutil.rmtree(d,ignore_errors=True); os.makedirs(d)
    open(a+'\\skin.xui','w',encoding='utf-8-sig',newline='').write(xml); X=os.path.abspath(W+'xb8')
    r=subprocess.run([X+'\\XUIHelper.CLI.exe','massconv','-s',os.path.abspath(a),'-f','xurv8','-g','V8','-o',os.path.abspath(b)],cwd=X,capture_output=True,text=True,timeout=55); 
    f=b+'\\skin.xur'
    if not os.path.exists(f): print(r.stdout[-600:],r.stderr[-300:]); sys.exit()
    return open(f,'rb').read()
if __name__=='__main__':
    x=open(W+'nx5/skin.xui',encoding='utf-8-sig',newline='').read()
    full=convert(x,'full'); print('converter repeats itself',full==open(W+'n8/skin.xur','rb').read())
    t=convert(trim(x,drop-SAFE),'trim'); r,I,N=load8(t,C8); r0,I0,N0=load8(full,C8)
    for w,b,i,n in(('now',full,I0,N0),('trimmed',t,I,N)): print(w,'file',len(b),'pool',i['pool'],'slack',i['slack'],'strings',2*sum(len(s)+1 for s in i['strings'])+4*len(i['strings']),{k:v[1] for k,v in i['sections'].items()},n,i['per'])
    S=set(I['strings']); used=lambda n:n in S or 'sharedres://'+n in S or 'xam://'+n in S
    im={n:len(b) for n,b in SKIN.items() if not n.endswith(('.xus','.xur')) and not used(n) and 'sharedres://'+n not in code}
    print('images/sounds no longer named',sum(im.values()),im)
    print('left',{n:len(b) for n,b in SKIN.items() if n not in im and not n.endswith('.xus')})
    kept={i for i,o in ((next((p[3] for p in o.props if p[0]=='Id'),None),o) for o in r.kids)}; print('visuals',len(kept),kept==set(vis)-(drop-SAFE))
