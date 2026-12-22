import subprocess,os,re,glob
W=os.path.dirname(os.path.abspath(__file__)); X=W+r'\xb8\XUIHelper.CLI.exe'
def mass(s,f,g,o):
    os.makedirs(o,exist_ok=True); r=subprocess.run([X,'massconv','-s',s,'-f',f,'-g',g,'-o',o],cwd=W+r'\xb8',capture_output=True,text=True,timeout=55); print(os.path.basename(o),(r.stdout+r.stderr).strip()[-160:])
import shutil
src=W+r'\n5'; shutil.rmtree(src,ignore_errors=True); os.makedirs(src)
for f in glob.glob(W+r'\x\h9_25000\*.xur')+[W+r'\sk9\skin.xur']: shutil.copy(f,src)
for d in('nx5','n8','nx8'): shutil.rmtree(W+'\\'+d,ignore_errors=True)
mass(src,"xuiv12","V5",W+r"\nx5"); mass(W+r"\nx5","xurv8","V8",W+r"\n8"); mass(W+r"\n8","xuiv12","V8",W+r"\nx8")
def norm(f):
    s=open(f,encoding='utf-8-sig').read()
    return re.sub(r'<Interpolation>([01])</Interpolation>\s*<EaseIn>\d+</EaseIn>\s*<EaseOut>\d+</EaseOut>\s*<EaseScale>\d+</EaseScale>',r'<Interpolation>\1</Interpolation>',s)
import difflib
ok=0
for f in sorted(glob.glob(W+r'\nx5\*')):
    g=W+r'\nx8'+'\\'+os.path.basename(f)
    if not os.path.exists(g): print('MISSING',os.path.basename(f)); continue
    a,b=norm(f).splitlines(),norm(g).splitlines()
    if a==b: ok+=1; continue
    d=[l for l in difflib.unified_diff(a,b,n=0,lineterm='') if l[:2] not in('--','++','@@')]; print(os.path.basename(f),len(d),d[:8])
print('same',ok,'of',len(glob.glob(src+r'\*')))
