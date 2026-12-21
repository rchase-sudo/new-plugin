# Generates the built-in cabinet impulse responses (minimum-phase, designed magnitude curves).
import numpy as np, sys, os
from scipy.io import wavfile
FS=48000; NFFT=32768; TAPS=2048
f=np.fft.rfftfreq(NFFT,1/FS); f[0]=1e-3
def hp2(f0,q):  s=1j*f/f0; return 20*np.log10(np.abs(s*s/(s*s+s/q+1))+1e-12)
def lpn(fc,n):  return -10*np.log10(1+(f/fc)**(2*n))
def pk(g,fc,w): return g*np.exp(-0.5*(np.log2(f/fc)/w)**2)
def ripple(seed,amt,fstart):
    r=np.random.default_rng(seed); x=np.log2(np.maximum(f,20)); out=np.zeros_like(f)
    for i in range(14):
        out+=np.sin(2*np.pi*(x*r.uniform(2.5,9)+r.uniform()))*r.uniform(0.3,1)
    return amt*out/4*np.clip((np.log2(np.maximum(f,1))-np.log2(fstart))/1.0,0,1)
cabs={
 'cab_recto_412': hp2(95,1.3)+pk(1.5,190,.6)+pk(-3.2,450,.8)+pk(1.8,1300,.6)+pk(6.5,2600,.42)+pk(-4.5,3400,.12)+pk(5.2,4200,.28)
                  +lpn(5300,4)+lpn(8200,5)+pk(-7,6300,.09)+pk(3,7200,.08)+ripple(1,1.3,900),
 'cab_brit_412':  hp2(105,1.4)+pk(1.8,160,.5)+pk(-2.2,400,.7)+pk(1.2,750,.6)+pk(5.2,2200,.5)+pk(-3.5,2900,.1)+pk(4.2,3400,.3)
                  +lpn(4700,4)+lpn(7600,4)+pk(-6,5600,.09)+ripple(2,1.2,900),
 'cab_ember_412': hp2(85,1.2)+pk(2.4,150,.55)+pk(1.2,420,.7)+pk(-1.0,900,.5)+pk(4.8,2000,.5)+pk(-3.8,3000,.12)+pk(3.6,3800,.28)
                  +lpn(4600,4)+lpn(7400,5)+pk(-6,5400,.09)+ripple(4,1.25,900),
 'cab_open_212':  hp2(80,0.9)+pk(-1.8,250,.6)+pk(1.2,700,.6)+pk(4.6,2500,.5)+pk(3.4,4400,.3)+pk(-3,3500,.1)
                  +lpn(6500,3)+lpn(10000,4)+pk(-5,7600,.09)+ripple(5,1.2,1000),
 'cab_blue_212':  hp2(92,0.9)+pk(-1.5,300,.6)+pk(1.0,900,.6)+pk(5.5,2500,.5)+pk(4.2,4200,.32)+pk(-2.5,3300,.1)
                  +lpn(6200,3)+lpn(9800,4)+pk(-4.5,7400,.09)+ripple(6,1.2,1000),
 'cab_crystal_212': hp2(76,0.85)+pk(0.8,140,.5)+pk(-2.4,420,.8)+pk(2.6,2400,.6)+pk(3.2,5200,.4)
                  +lpn(7200,3)+lpn(11000,4)+pk(-4,8200,.09)+ripple(7,1.0,1100),
 'cab_tweed_410': hp2(84,0.95)+pk(1.5,180,.5)+pk(2.2,1100,.7)+pk(4.2,2700,.5)+pk(-3,3600,.1)+pk(2.6,4400,.3)
                  +lpn(5600,3)+lpn(8800,4)+pk(-5,6600,.09)+ripple(8,1.2,1000),
 'cab_fury_412':  hp2(102,1.35)+pk(1.4,170,.5)+pk(-3.6,480,.8)+pk(1.5,1400,.6)+pk(6.2,2450,.42)+pk(-4.2,3300,.12)+pk(4.6,3900,.28)
                  +lpn(5000,4)+lpn(7800,5)+pk(-7,6000,.09)+ripple(9,1.3,900),
 'cab_titan_810': hp2(44,1.1)+pk(2.5,90,.6)+pk(1.5,220,.6)+pk(-2,500,.8)+pk(3.0,2200,.5)+pk(-3,3000,.12)
                  +lpn(3800,3)+lpn(5600,4)+ripple(10,1.0,900),
 'cab_blues_112': hp2(88,0.95)+pk(-2.6,280,.55)+pk(1.5,820,.6)+pk(5.0,2800,.55)+pk(3.2,4600,.3)+pk(-3,3700,.1)
                  +lpn(6000,3)+lpn(9500,4)+pk(-5,7100,.09)+ripple(3,1.2,1000),
}
os.makedirs(sys.argv[1],exist_ok=True)
for name,db in cabs.items():
    db=np.maximum(db,-90)
    band=(f>100)&(f<4000); db-=np.mean(db[band])-2.0
    logmag=db/20*np.log(10)
    full=np.concatenate([logmag,logmag[-2:0:-1]])
    cep=np.fft.ifft(full).real
    w=np.zeros(NFFT); w[0]=1; w[1:NFFT//2]=2; w[NFFT//2]=1
    h=np.fft.ifft(np.exp(np.fft.fft(cep*w))).real[:TAPS]
    fade=np.ones(TAPS); fade[-256:]=np.hanning(512)[256:]
    h=(h*fade).astype(np.float32)
    wavfile.write(os.path.join(sys.argv[1],name+'.wav'),FS,h)
    H=20*np.log10(np.abs(np.fft.rfft(h,NFFT))+1e-9)
    print(name,'peak',float(np.abs(h).max()), [round(float(H[np.argmin(abs(f-x))]),1) for x in (60,100,200,450,1000,2600,4200,6000,8000,12000)])
