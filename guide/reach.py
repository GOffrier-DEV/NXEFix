# which visuals of the 9199 skin can the Guide ask for?
import sys,os,re; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from refs4 import *
D=open(H+'/../../hud9199.bin','rb').read()[:0x25000]
code={m[0][:-2].decode('utf-16-be') for m in re.finditer(rb'(?:\0[\x20-\x7e]){2,}\0\0',D)}
def asks(o,vals=()):
    P={q[0]:q[3] for q in o.props}; r=set()
    if P.get('Visual'): r.add(P['Visual'])
    else:
        for c in (P.get('ClassOverride'),o.cls):
            if not c or c not in C8: continue
            ch=chain(C8,c)
            if 'XuiControl' in ch: r|={z for z in ch if z in vis}
    for t in o.tl:
        for i,tr in enumerate(t[1]):
            if tr[2]==5: r|={f[3][i] for f in t[2] if f[3][i] in vis}
    for q in o.props:
        if q[2]==5 and q[3] in vis and q[0]!='Id': r.add(q[3])
    return r&set(vis)
def closure(R):
    R=set(R)
    while 1:
        N=set(R)
        for v in R:
            for _,o in walk(vis[v]): N|=asks(o)
        if N==R: return R
        R=N
why={}
for n,k,b,b8,b5 in ours():
    if n=='skin.xur': continue
    for p,o in walk(load8(b,C8)[0]):
        for v in asks(o): why.setdefault(v,n+p)
for v in vis:
    if v in code: why.setdefault(v,'code')
for v in('HUD_Bladedark','HUD_Bladegrey'): why.setdefault(v,'frame')
keep=closure(why); drop=set(vis)-keep
if __name__=='__main__':
    print('direct',len(why),'keep',len(keep),'drop',len(drop)); print('code only',[v for v in why if why[v]=='code'])
    print('KEEP',sorted(keep)); print('DROP',sorted(drop))
    fm=[s for s in code if '%' in s and len(s)<50]; print('formats in code',fm[:60])
    print([s for s in sorted(code) if re.match(r'(?i)(btn|list|label|legend|tab|scr|xui|edit|prg|ring|txt|visual)',s)])
