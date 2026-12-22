# our 35 files after what pack4.py does to them, taken from the packed archives themselves
import sys,os,glob; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); from xur import *
W=H+'/../../w/'; exec(open(W+'un.py').read().split("R={}")[0])
HUD=un(open(H+'/../../m/hud.xzp','rb').read(),0)[1]; SKIN=un(open(H+'/../../m/skin.xzp','rb').read(),0)[1]
C8=tables('x17559','h9199'); C5=xml_only(tables('d9199','h9199'),'V5',['HUDScene','XuiGamerCard'])
C5['XuiControl']=(C5['XuiControl'][0],[p for p in C5['XuiControl'][1] if not p['name'].startswith('NavTab')])   # the dash has two more here than xam 9199: its Text would be read as NavTabForward
def ours():
    for f in sorted(glob.glob(W+'n8/*.xur')):
        n=os.path.basename(f); A=HUD if n!='skin.xur' else SKIN
        k=next(k for k in A if k.lower()==n.lower() or k.split('.')[0].lower()==n.split('.')[0].lower() and k.endswith('.xur')); yield n,k,A[k],open(f,'rb').read(),open(W+'n5/'+n,'rb').read()
if __name__=='__main__':
    for n,k,b,b8,b5 in ours():
        l=[]
        for w,x,ld,C in(('pack',b,load8,C8),('5',b5,load5,C5)):
            try: r,I,N=ld(x,C); l.append('%s size %d pool %d slack %d %s'%(w,len(x),I['pool'],I['pool']-I['used'],N[:3]+[len(N)] if N else 'ok'))
            except Bad as e: l.append(w+' FAILS '+str(e))
        print(n,' | '.join(l))
