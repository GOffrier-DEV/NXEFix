# do the translated tables still hit the right property of the right object?  key = (class depth<<8 | property)<<16 | object number (817EC3F0/817EC988, numbered after its children 817C3AD8)
import sys,os,glob; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from ours import *
import collections
def xus(b):
    v,fl,sz,n=U('>BBIH',b,4); p=12; L=[]
    for i in range(n):
        if v==1: l,=U('>H',b,p); s=b[p+2:p+2+2*l].decode('utf-16-be','surrogatepass'); p+=2+2*l
        else: q=b.index(b'\0',p); s=b[p:q].decode('utf-8','surrogatepass'); p=q+1
        k=i
        if not fl&2: k=U('>I',b,p)[0]; p+=4
        L.append((k,s))
    if p!=len(b) or sz!=len(b): raise Bad('xus size')
    return fl,L
def number(root):
    r={}; c=[1]
    def go(o):
        for k in o.kids: go(k); r[c[0]]=k; c[0]+=1
    go(root); r[c[0]]=root; return r
def prop(o,C,pid):
    ch=chain(C,o.cls)[::-1]; d,i=pid>>8,pid&255
    return (ch[d],C[ch[d]][1][i]['name']) if d<len(ch) and i<len(C[ch[d]][1]) else None
def new(o,pid):
    c,n=prop(o,C5,pid); ch=chain(C8,o.cls)[::-1]; return ch.index(c)<<8|[p['name'] for p in C8[c][1]].index(n)
if __name__=='__main__':
    bad=collections.Counter(); rem=collections.Counter(); tot=0; lost=collections.Counter()
    for n,k,b,b8,b5 in ours():
        a,c=load5(b5,C5)[0],load8(b,C8)[0]; X,Y=number(a),number(c)
        for f in HUD:
            if '\\' not in f or f.split('\\')[1][:-4].lower()!=k[:-4].lower(): continue
            fl,L=xus(HUD[f])
            if [x[0] for x in L]!=sorted({x[0] for x in L}): bad['unsorted '+f]+=1
            for key,s in L:
                tot+=1; o,q=X.get(key&0xffff),Y.get(key&0xffff)
                if not o or not prop(o,C5,key>>16): bad['no such object/property '+f]+=1; continue
                p5=prop(o,C5,key>>16); 
                if not any(z[0]==p5[1] for z in o.props): bad['object has no '+p5[1]+' '+k]+=1
                p8=prop(q,C8,key>>16); np=new(o,key>>16)
                if p8!=p5: lost[(p5,p8)]+=1
                rem[(hex(key>>16),hex(np))]+=1
    print('entries',tot); print('9199 key does not fit:',dict(bad)); print('sets on 17559 instead of ->',dict(lost)); print('key change',dict(rem))
