import numpy as np, cv2
N=512; rng=np.random.default_rng(7)
def fnoise(beta, seed):
    r=np.random.default_rng(seed); w=r.standard_normal((N,N))
    f=np.fft.fft2(w); ky=np.fft.fftfreq(N)[:,None]; kx=np.fft.fftfreq(N)[None,:]
    k=np.sqrt(kx**2+ky**2); k[0,0]=1; f/=k**beta; f[0,0]=0
    n=np.real(np.fft.ifft2(f)); n=(n-n.mean())/n.std(); return n
fine=fnoise(0.3,1); mid=fnoise(1.0,2); blot=fnoise(1.6,3)
# dark layer: grain + blotchy grime + pits
dark=np.clip(0.10+0.07*fine,0,1)
dark+=np.clip(blot-0.4,0,None)*0.22
pits=(rng.random((N,N))<0.0025).astype(np.float32); pits=cv2.GaussianBlur(cv2.dilate(pits,np.ones((2,2))),(0,0),0.8)
dark+=pits*0.9
# scratches (wrapping): dark grooves + light edges
scr_d=np.zeros((N,N),np.float32); scr_l=np.zeros((N,N),np.float32)
for i in range(260):
    x,y=rng.random(2)*N; a=rng.normal(0.5,0.9) if i<200 else rng.random()*np.pi
    L=rng.uniform(6,60) if i<230 else rng.uniform(60,180); w=rng.uniform(0.15,0.6)
    dx,dy=np.cos(a)*L,np.sin(a)*L
    for ox in (-N,0,N):
        for oy in (-N,0,N):
            p1=(int((x+ox)*16),int((y+oy)*16)); p2=(int((x+ox+dx)*16),int((y+oy+dy)*16))
            cv2.line(scr_l,p1,p2,w,1,cv2.LINE_AA,4)
            p1=(p1[0]+16,p1[1]+16); p2=(p2[0]+16,p2[1]+16)
            cv2.line(scr_d,p1,p2,w*0.8,1,cv2.LINE_AA,4)
dark+=scr_d
light=np.clip(0.05*fine,0,1)+np.clip(mid-1.2,0,None)*0.08+scr_l*0.9
for name,a in (('grime_dark',dark),('grime_light',light)):
    a=np.clip(a,0,1); c=0 if 'dark' in name else 255
    img=np.zeros((N,N,4),np.uint8); img[...,:3]=c; img[...,3]=(a*255).astype(np.uint8)
    cv2.imwrite(f'/home/claude/new-plugin/Resources/ui/{name}.png',img)
print(dark.mean(),light.mean())
