import numpy as np, sys
sys.path.insert(0,'/home/claude/new-plugin/tools'); from chain_test import run, db, FS, pluck
off=['gate_on=0','rev_on=0','od1_on=0','od2_on=0','comp_on=0','cab_on=0','dly_on=0','cho_on=0','mv_on=0','amp_on=0','out_gain=0']
n=FS*2; t=np.arange(n)/FS
def spec(y):
    seg=y[FS//2:FS//2+FS,0]*np.hanning(FS); return np.abs(np.fft.rfft(seg))/(FS/4)
for hq in (1,0):
  for st in (-12,-5,-2,-1,1,2,5,12):
    f0=196.0; x=0.2*np.sin(2*np.pi*f0*t)
    y,info=run(x,0,off+[f'transpose={st}',f'transpose_hq={hq}']); S=spec(y)
    pk=np.argmax(S[20:])+20; target=f0*2**(st/12)
    near=np.sqrt(np.sum(S[max(0,pk-4):pk+5]**2)); tot=np.sqrt(np.sum(S[20:]**2))
    print('hq',hq,'st',st,'target %.1f got %d'%(target,pk),'gain',db(S[pk]/0.2),'artefacts',db(np.sqrt(max(tot**2-near**2,1e-20))/tot),info)
# chord: E5 power chord + octave, drop 2
ch=pluck([82.4,123.5,164.8],dur=2.0)
for hq in (1,0):
  y,_=run(ch,0,off+['transpose=-2',f'transpose_hq={hq}']);   S=np.abs(np.fft.rfft(y[FS//4:FS//4+FS,0]*np.hanning(FS)))
  print('hq',hq,'peaks',peaks(S) if 'peaks' in dir() else '')
  print('hq',hq,'chord rms dB',round(20*np.log10(np.sqrt(np.mean(y[FS//4:,0]**2))/np.sqrt(np.mean(ch[FS//4:]**2))),1))
S0=np.abs(np.fft.rfft(ch[FS//4:FS//4+FS]*np.hanning(FS)))
def peaks(S): 
    idx=[i for i in range(40,600) if S[i]==S[i-3:i+4].max() and S[i]>S.max()*0.08]; return idx
print('chord in peaks',peaks(S0)); print('chord out peaks (last)',peaks(S),'expected', [round(f*2**(-2/12),1) for f in (82.4,123.5,164.8)])
# latency: impulse
x=np.zeros(FS); x[1000]=0.5
for hq in (1,0):
    y,_=run(x,0,off+['transpose=-2',f'transpose_hq={hq}']); print('hq',hq,'latency samples (peak)', int(np.argmax(np.abs(y[:,0])))-1000)
