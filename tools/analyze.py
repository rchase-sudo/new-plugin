import numpy as np, subprocess, sys
FS=192000
def run(x,typ,p,od=None):
    x.astype(np.float32).tofile('/tmp/in.f32')
    a=['/tmp/amp_test','/tmp/in.f32','/tmp/out.f32',str(FS),str(typ)]+[str(v) for v in p]+([str(v) for v in od] if od else [])
    subprocess.check_call(a); return np.fromfile('/tmp/out.f32',np.float32).astype(float)
def pluck(freqs,dur=2.0,amp=0.3,seed=0):
    r=np.random.default_rng(seed); n=int(dur*FS); out=np.zeros(n)
    for f0 in freqs:
        N=int(FS/f0); buf=r.uniform(-1,1,N)
        # lowpass the excitation (pickup-ish)
        for _ in range(12): buf=0.5*(buf+np.roll(buf,1))
        y=np.zeros(n); 
        idx=0
        for i in range(n):
            y[i]=buf[idx]; nxt=(idx+1)%N
            buf[idx]=0.4985*(buf[idx]+buf[nxt]); idx=nxt
        out+=y
    return amp*out/np.abs(out).max()
def db(v): return 20*np.log10(max(v,1e-12))
def smallsig(typ,p,freqs):
    res=[]
    for f in freqs:
        n=int(0.25*FS); t=np.arange(n)/FS; x=1e-7*np.sin(2*np.pi*f*t)
        y=run(x,typ,p)[n//2:]; res.append(db(np.sqrt(2*np.mean(y**2))/1e-7))
    return res
names=['Recto','Blues','Brit']
fr=[60,100,200,400,800,1600,3200,6400,10000]
mid=[0.5]*6
if 'fr' in sys.argv:
    for t in range(3):
        for g in (0.2,0.5,0.8):
            p=[g,.5,.5,.5,.5,.5]; r=smallsig(t,p,fr); print(names[t],'gain',g,[round(v-r[4],1) for v in r],'abs@800',round(r[4],1))
if 'lvl' in sys.argv:
    ch=pluck([82.4,123.5,164.8]); sn=pluck([329.6],amp=0.12,seed=1)
    for t in range(3):
        for g in (0.15,0.35,0.5,0.7,1.0):
            for sig,nm in ((ch,'chord'),(sn,'note')):
                y=run(sig,t,[g,.5,.5,.5,.5,.5]); seg=y[int(.05*FS):int(1.0*FS)]; tail=y[int(1.6*FS):]
                S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)))); f=np.fft.rfftfreq(len(seg),1/FS)
                cen=np.sum(f*S**2)/np.sum(S**2)
                print(names[t],'g',g,nm,'peak',round(db(np.abs(y).max()),1),'rms',round(db(np.sqrt(np.mean(seg**2))),1),'tailrms',round(db(np.sqrt(np.mean(tail**2))),1),'centroid',int(cen),'dc',round(float(np.mean(y)),4), 'nan',bool(np.isnan(y).any()))
