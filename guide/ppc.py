# A small integer PowerPC interpreter: runs xam/hud code offline, enough for class registration and property tables
import struct
M32=0xffffffff
class Stop(Exception): pass
class Cpu:
    def __init__(s,images,stops={}):
        s.im=images; s.st=stops; s.reset()
    def reset(s): s.w={}; s.r=[0]*32; s.r[1]=0x70000000; s.r[13]=0x60000000; s.lr=0xdead0000; s.ctr=0; s.cr=[0]*8; s.n=0
    def rb(s,a):
        a&=M32
        if a in s.w: return s.w[a]
        for b,d in s.im:
            if b<=a<b+len(d): return d[a-b]
        return 0
    def rd(s,a,n): return int.from_bytes(bytes(s.rb(a+i) for i in range(n)),'big')
    def wr(s,a,v,n):
        for i,b in enumerate((v&((1<<8*n)-1)).to_bytes(n,'big')): s.w[(a+i)&M32]=b
    def ws(s,a,m=400):
        if not a: return None
        o=''
        while len(o)<m:
            c=s.rd(a,2)
            if not c: return o
            o+=chr(c); a+=2
        return o
    def cmp(s,f,a,b): s.cr[f]=8 if a<b else 4 if a>b else 2
    def run(s,pc,args=(),limit=200000):
        for i,a in enumerate(args): s.r[3+i]=a
        s.lr=0xdead0000; r=s.r
        sg=lambda v:(v&M32)-((v&0x80000000)<<1)
        while pc!=0xdead0000:
            if pc in s.st:
                v=s.st[pc](s); r[3]=v or 0; pc=s.lr; continue
            s.n+=1
            if s.n>limit: raise Stop('limit %x'%pc)
            w=s.rd(pc,4); op=w>>26; d=w>>21&31; a=w>>16&31; b=w>>11&31; i=w&0xffff; si=(i^0x8000)-0x8000; nx=pc+4; ra=r[a] if a else 0
            if op==14: r[d]=(ra+si)&M32
            elif op==15: r[d]=(ra+(si<<16))&M32
            elif op in(12,13): r[d]=(r[a]+si)&M32; op==13 and s.cmp(0,sg(r[d]),0)
            elif op==7: r[d]=(sg(r[a])*si)&M32
            elif op==8: r[d]=(si-r[a])&M32
            elif op==24: r[a]=r[d]|i
            elif op==25: r[a]=r[d]|i<<16
            elif op==26: r[a]=r[d]^i
            elif op==28: r[a]=r[d]&i; s.cmp(0,sg(r[a]),0)
            elif op==29: r[a]=r[d]&i<<16; s.cmp(0,sg(r[a]),0)
            elif op==10: s.cmp(d>>2,r[a]&M32,i)
            elif op==11: s.cmp(d>>2,sg(r[a]),si)
            elif op in(21,20):
                sh,mb,me=b,w>>6&31,w>>1&31; x=r[d]&M32; x=((x<<sh)|(x>>(32-sh)))&M32
                m=(M32>>mb)&(M32<<(31-me))&M32 if mb<=me else ((M32>>mb)|(M32<<(31-me)))&M32
                r[a]=(x&m)|(r[a]&~m&M32 if op==20 else 0)
                if w&1: s.cmp(0,sg(r[a]),0)
            elif op in(32,33): r[d]=s.rd(ra+si,4); op&1 and r.__setitem__(a,(ra+si)&M32)
            elif op in(34,35): r[d]=s.rd(ra+si,1); op&1 and r.__setitem__(a,(ra+si)&M32)
            elif op in(40,41): r[d]=s.rd(ra+si,2); op&1 and r.__setitem__(a,(ra+si)&M32)
            elif op in(36,37): s.wr(ra+si,r[d],4); op&1 and r.__setitem__(a,(ra+si)&M32)
            elif op in(38,39): s.wr(ra+si,r[d],1); op&1 and r.__setitem__(a,(ra+si)&M32)
            elif op in(44,45): s.wr(ra+si,r[d],2); op&1 and r.__setitem__(a,(ra+si)&M32)
            elif op==62: ea=ra+(si&~3); s.wr(ea,r[d],8); w&3==1 and r.__setitem__(a,ea&M32)
            elif op==58: ea=ra+(si&~3); r[d]=s.rd(ea,8) ; w&3==1 and r.__setitem__(a,ea&M32)
            elif 48<=op<=55: pass
            elif op in(18,16,19):
                go=True
                if op!=18:
                    bo,bi=d,a
                    if op==19 and (w>>1&1023) not in(16,528): raise Stop('op19 %x'%pc)
                    if not bo&4: s.ctr=(s.ctr-1)&M32; go=(s.ctr!=0)!=bool(bo&2)
                    if not bo&16: go=go and bool(s.cr[bi>>2]>>(3-(bi&3))&1)==bool(bo&8)
                if op==18: o=w&0x3fffffc; t=o-((o&0x2000000)<<1)
                elif op==16: o=w&0xfffc; t=o-((o&0x8000)<<1)
                else: t=(s.lr if w>>1&1023==16 else s.ctr); 
                t=t&~3 if op==19 else (t if w&2 else pc+t)&M32
                if w&1: s.lr=nx
                if go: nx=t
            elif op==30:
                sh=b|(w&2)<<4; mb=(w>>6&31)|(w&0x20); k=w>>2&7; x=r[d]&(1<<64)-1; x=((x<<sh)|(x>>(64-sh)))&(1<<64)-1
                r[a]=x&((1<<64)-1>>mb) if k==0 else x&~((1<<63-mb)-1) if k==1 else x&((1<<64)-1>>mb)
            elif op==31:
                x=w>>1&1023; ea=(ra+r[b])&M32; A,Bv,S=r[a],r[b],r[d]; res=None
                if x==444: res=S|Bv
                elif x==28: res=S&Bv
                elif x==60: res=S&~Bv&M32
                elif x==316: res=S^Bv
                elif x==124: res=~(S|Bv)&M32
                elif x==26: res=32-(S&M32).bit_length()
                elif x==922: res=((S&0xffff)^0x8000)-0x8000&M32
                elif x==954: res=((S&255)^128)-128&M32
                elif x==24: res=(S<<(Bv&63))&M32
                elif x==536: res=(S&M32)>>(Bv&63)
                elif x==824: res=sg(S)>>b&M32
                elif x==792: res=sg(S)>>(Bv&63)&M32
                elif x==986: res=S
                if res is not None: r[a]=res; w&1 and s.cmp(0,sg(res),0)
                elif x==266 or x==10: r[d]=(A+Bv)&M32
                elif x==40 or x==8: r[d]=(Bv-A)&M32
                elif x==104: r[d]=-A&M32
                elif x==235: r[d]=(A*Bv)&M32
                elif x==459: r[d]=(A&M32)//(Bv&M32) if Bv&M32 else 0
                elif x==0: s.cmp(d>>2,sg(A),sg(Bv))
                elif x==32: s.cmp(d>>2,A&M32,Bv&M32)
                elif x==339: r[d]=s.lr if (w>>16&31)==8 else s.ctr
                elif x==467:
                    if a==8: s.lr=S
                    else: s.ctr=S
                elif x in(23,55,20): r[d]=s.rd(ea,4)
                elif x==21 or x==84: r[d]=s.rd(ea,8)
                elif x==87: r[d]=s.rd(ea,1)
                elif x==279: r[d]=s.rd(ea,2)
                elif x==151: s.wr(ea,S,4)
                elif x==183: s.wr(ea,S,4); r[a]=ea
                elif x==215: s.wr(ea,S,1)
                elif x==407: s.wr(ea,S,2)
                elif x==149: s.wr(ea,S,8)
                elif x==150 or x==214: s.wr(ea,S,4 if x==150 else 8); s.cr[0]=2
                elif x in(83,146,178,598,854,1014,86,54,278,246,982): 
                    if x==83: r[d]=0
                elif x in(4,68,535,599,663,727): pass
                else: raise Stop('op31 %d @%x'%(x,pc))
                if x in(266,40,104,235) and w&1: s.cmp(0,sg(r[d]),0)
            elif w==0x60000000: pass
            else: raise Stop('op %d %08x @%x'%(op,w,pc))
            pc=nx
        return r[3]
