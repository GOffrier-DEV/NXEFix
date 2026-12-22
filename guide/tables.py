import sys,os,json
H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); import ppc,cls17
S=os.path.dirname(os.path.dirname(os.path.dirname(H)))
def memset(c):
    for i in range(c.r[5]): c.w[c.r[3]+i]=c.r[4]&255
    return c.r[3]
rd=lambda f:open(f,'rb').read()
def go(name,img,regs,rng,lay,ms):
    ppc_c=ppc.Cpu
    def mk(im,st): st=dict(st); st[ms]=memset; st[0x913fd8c4]=st[0x913fd8d4]=st[0x914024DC]=st[0x914024EC]=lambda c:0; return ppc_c(im,st)
    cls17.ppc.Cpu=mk; r={}
    for g in regs: r.update({k:v for k,v in cls17.classes(img,g,rng,lay).items() if k})
    cls17.ppc.Cpu=ppc_c; json.dump(r,open(H+'/'+name+'.json','w')); print(name,len(r)); return r
if __name__=='__main__':
    go('x17559',[(0x815f0000,rd(S+'/hud/xam17559.bin'))],(0x817B87D8,0x817B8A58),[(0x81670000,0x81a76a00)],(4,8,0x1c,0x20),0x81722A30)
    go('d9199',[(0x92000000,rd(S+'/dash9199.bin'))],(0x92184738,),[(0x9213d000,0x92743c00)],(4,8,0x1c,0x20),0x926585c0)
    go('h9199',[(0x913e0000,rd(S+'/hud/hud9199.bin'))],(0x914025DC,),[(0x913e8000,0x91402000)],(4,8,0x18,0x1c),1)
