import numpy as np, sys
sys.path.insert(0,'tools'); from chain_test import run, db, FS
n=FS*2; t=np.arange(n)/FS
off=['gate_on=0','rev_on=0','od1_on=0','od2_on=0','comp_on=0','cab_on=0','dly_on=0','cho_on=0','mv_on=0']
def spec(y):
    seg=y[FS//2:FS//2+FS,0]*np.hanning(FS); return np.abs(np.fft.rfft(seg))/(FS/4)
def thd(y,f0):
    S=spec(y); fund=S[f0]; harm=np.sqrt(sum(S[f0*k]**2 for k in range(2,20) if f0*k<FS//2)); return 100*harm/fund
print('--- THD of a 220 Hz sine (amp only), by gain knob')
for preset,amp,key in ((4,'Blues','blues_gain'),(2,'Brit','brit_gain'),(0,'Recto','rect_gain')):
    for a in (0.05,0.2):
        row=[]
        for g in (0.2,0.35,0.5,0.7,0.9):
            y,_=run(a*np.sin(2*np.pi*220*t),preset,off+[f'{key}={g}']); row.append('%5.1f%%'%thd(y,220))
        print(amp,'in',a,row)
print('--- aliasing: 1661 Hz sine into Recto gain 0.7; energy off the harmonic grid vs total')
for q in (0,1):
    y,info=run(0.2*np.sin(2*np.pi*1661*t),0,off+['rect_gain=0.7',f'quality={q}']); S=spec(y)
    mask=np.ones(len(S),bool)
    for k in range(1,15):
        c=1661*k
        if c<len(S): mask[max(0,c-4):c+5]=False
    mask[:30]=False
    print('quality',q,'alias',db(np.sqrt(np.sum(S[mask]**2)/np.sum(S**2))),'dB',info)
print('--- multi voicer: 196 Hz sine, voice only')
for st in (-12,-5,7,12):
    y,_=run(0.2*np.sin(2*np.pi*196*t),0,off+['amp_on=0','mv_on=1','mv_dry=0',f'mv1_semi={st}','mv1_level=1','mv2_level=0']); S=spec(y)
    target=196*2**(st/12); pk=np.argmax(S); 
    near=np.sqrt(np.sum(S[max(0,pk-3):pk+4]**2)); tot=np.sqrt(np.sum(S[20:]**2))
    print('interval',st,'target %.1f Hz got %d Hz'%(target,pk),'level',db(S[pk]/0.2),'dB  artefacts',db(np.sqrt(max(tot**2-near**2,1e-20))/tot),'dB')
print('--- stability: silence, full-scale noise, sample rates, block sizes')
r=np.random.default_rng(0)
for fs,blk in ((44100,32),(48000,64),(96000,512),(48000,1024)):
    x=np.concatenate([r.uniform(-1,1,fs),np.zeros(fs)]); 
    for pr in (1,6,7):
        y,info=run(x,pr,[],blk,fs); print(fs,blk,'preset',pr,'peak',db(np.abs(y).max()),'nan',bool(np.isnan(y).any()),'tail',db(np.abs(y[-fs//8:]).max()),info)
