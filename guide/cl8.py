import subprocess,os,sys
W=os.path.dirname(os.path.abspath(__file__))
src,dst,fmt,grp,log=sys.argv[1:]; L=os.path.join(W,log)
if os.path.exists(L): os.remove(L)
r=subprocess.run([W+r'\xb8\XUIHelper.CLI.exe','conv','-s',os.path.join(W,src),'-f',fmt,'-g',grp,'-o',os.path.join(W,dst),'-l',L,'-v','verbose'],cwd=W+r'\xb8',capture_output=True,text=True,timeout=58); print(dst,r.stdout.strip()[:7],os.path.getsize(L) if os.path.exists(L) else 0)
