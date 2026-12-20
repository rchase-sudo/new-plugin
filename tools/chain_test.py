import numpy as np, subprocess, sys
FS=48000; R='/home/claude/build2/ApolloRender_artefacts/Release/ApolloRender'
def pluck(freqs,dur=2.5,amp=0.3,seed=0):
    r=np.random.default_rng(seed); n=int(dur*FS); out=np.zeros(n)
    for f0 in freqs:
        N=int(FS/f0); buf=np.cumsum(r.uniform(-1,1,N)); buf-=np.linspace(buf[0],buf[-1],N); buf-=buf.mean()
        y=np.zeros(n); idx=0
        for i in range(n):
            y[i]=buf[idx]; nxt=(idx+1)%N; buf[idx]=0.497*(buf[idx]+buf[nxt]); idx=nxt
        out+=y
    from scipy import signal
    b,a=signal.iirpeak(3000,1.5,fs=FS); out=out+0.6*signal.lfilter(b,a,out)
    b,a=signal.butter(2,5000,fs=FS); out=signal.lfilter(b,a,out)
    return amp*out/np.abs(out).max()
def run(x,preset,extra=(),block=128,fs=FS):
    x.astype(np.float32).tofile('/tmp/cin.f32')
    o=subprocess.run([R,'render','/tmp/cin.f32','/tmp/cout.f32',str(fs),str(block),str(preset)]+list(extra),capture_output=True,text=True)
    y=np.fromfile('/tmp/cout.f32',np.float32).reshape(-1,2).astype(float); return y,o.stdout.strip()+o.stderr.strip()
def db(v): return round(20*np.log10(max(v,1e-12)),1)
if __name__=='__main__':
    chord=np.concatenate([pluck([82.4,123.5,164.8]),np.zeros(FS)])
    note=np.concatenate([pluck([329.6],amp=0.15,seed=1),np.zeros(FS)])
    S=np.abs(np.fft.rfft(chord[:int(1.5*FS)])); f=np.fft.rfftfreq(int(1.5*FS),1/FS); tot=np.sum(S**2)
    print('input chord bands',[db(np.sqrt(np.sum(S[(f>=a)&(f<b)]**2)/tot)) for a,b in [(60,150),(150,400),(400,1000),(1000,2500),(2500,5000),(5000,10000)]])
    names=['Recto Rhythm','Recto Lead','Brit Crunch','Brit Lead','Blues Clean','Blues Breakup','Glass Chorus','Octave Lead']
    extras=[('',[])]
    if len(sys.argv)>1: extras=[(a,a.split(',') if a else []) for a in sys.argv[1:]]
    for i,nm in enumerate(names):
      for tag,ex in extras:
        for sig,sn in ((chord,'chord'),):
            y,info=run(sig,i,ex); nm2=nm+' '+tag
            seg=y[int(.05*FS):int(1.5*FS)]; S=np.abs(np.fft.rfft(seg[:,0]*np.hanning(len(seg)))); f=np.fft.rfftfreq(len(seg),1/FS)
            bands=[(60,150),(150,400),(400,1000),(1000,2500),(2500,5000),(5000,10000)]
            tot=np.sum(S**2); bl=[float(db(np.sqrt(np.sum(S[(f>=a)&(f<b)]**2)/tot))) for a,b in bands]
            print(f'{nm2:22s} {sn:5s} peak {db(np.abs(y).max()):6} rms {db(np.sqrt(np.mean(seg**2))):6} end {db(np.sqrt(np.mean(y[-FS//4:]**2))):7} bands {bl} | {info}')
