# Measures the plugin's own warp aliasing (Normal quality) for the host test limits: python3 tools/plugin_warp_alias.py ../whiskerwave-vst
import numpy as np, re, sys
names=re.findall(r'"([^"]+)"', open(sys.argv[1]+"/src/TableNames.h").read())
idx=names.index("Sine to Saw")
raw=np.fromfile(sys.argv[1]+"/data/ww_tables.bin",dtype='<i2').reshape(-1,32,2048)
src=raw[idx,31]/32767.0
SR=44117.647; f0=440*2**(3/12); N=2048; H=N//2
maxH=max(1,int(np.floor(SR*.5/f0))); m=min(10,int(np.ceil(np.log2(1024.0/maxH)))) if maxH<1024 else 0
X=np.fft.fft(src); mh=max(1,H>>m); Y=np.zeros_like(X); Y[1:mh+1]=X[1:mh+1]; Y[N-mh:]=X[N-mh:]
tab=np.real(np.fft.ifft(Y)); tab=np.append(tab,tab[0])
AN=16384; n=AN+4096; t=np.arange(n)
p=(t*f0/SR)%1.0
def rd(q):
    ix=q*2048; i0=ix.astype(int); f=ix-i0; return tab[i0]+(tab[i0+1]-tab[i0])*f
def adaa(x,f,F):
    xp=np.concatenate([[x[0]],x[:-1]]); d=x-xp; out=np.where(np.abs(d)>1e-5,(F(x)-F(np.where(np.abs(d)>1e-5,xp,x-1)))/np.where(np.abs(d)>1e-5,d,1),f((x+xp)*.5)); return out
def foldTri(x): mm=np.mod(x+1,4.0); return np.where(mm<2,mm-1,3-mm)
def foldInt(x): mm=np.mod(x+1,4.0); return np.where(mm<2,mm*mm*.5-mm,3*(mm-2)-(mm*mm-4)*.5)
def alias(x):
    k=np.arange(AN); tt=2*np.pi*k/(AN-1); w=0.35875-0.48829*np.cos(tt)+0.14128*np.cos(2*tt)-0.01168*np.cos(3*tt)
    S=np.abs(np.fft.fft(x[-AN:]*w))**2; fr=np.arange(AN)*SR/AN; h=fr/f0; d=np.abs(h-np.floor(h+.5))*f0
    sel=slice(1,AN//2); harm=d[sel]<5*SR/AN; P=S[sel]; return 10*np.log10(P[~harm].sum()/P[harm].sum()+1e-30)
a=0.6
w=.5-a*.45; q=np.where(p<w,p*.5/w,.5+(p-w)*.5/(1-w)); print("plugin bend (mode 5) %.1f"%alias(rd(q)))
q=(p*(1+7*a))%1.0; print("plugin sync (mode 1) %.1f"%alias(rd(q)))
s=rd(p)*(1+6*a); print("plugin fold (ADAA)  %.1f"%alias(adaa(s,foldTri,foldInt)))
s=rd(p)*(1+8*a); print("plugin clip (ADAA)  %.1f"%alias(adaa(s,lambda v:np.clip(v,-1,1),lambda v:np.where(np.abs(v)<=1,v*v*.5,np.abs(v)-.5))*(1-.3*a)))
print("plain saw %.1f"%alias(rd(p)))
