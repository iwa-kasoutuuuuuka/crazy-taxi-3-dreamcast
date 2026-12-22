"""How much of a song in a simulated mix is still the song?  usage: mus_state.py NAME_CITY SONG.str  (best delay per 5 s, SNR against the decoded file, DC)"""
import sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from aclib import *
import numpy as np
D,h=strm(OUT+'/'+sys.argv[2]); n=h['frames']*4096; Y=[aica(b,n)[0].astype(np.float64) for b in D]
w=np.fromfile(WORK+'/sim/%s.wav'%sys.argv[1],'<i2')[22:].astype(np.float64); w=w[:len(w)//2*2].reshape(-1,2).T
L=44100*5
for i in range(0,w.shape[1]-L,L*3):
    r=[]
    for k in(0,1):
        a=w[k,i:i+L]
        if a.std()<1: continue
        N=1<<int(np.ceil(np.log2(n+L))); c=np.fft.irfft(np.fft.rfft(Y[k],N)*np.conj(np.fft.rfft(a-a.mean(),N)),N)[:n-L]; d=int(np.argmax(c)); y=Y[k][d:d+L]; y0=y-y.mean(); g=(a*y0).sum()/(y0**2).sum(); e=a-a.mean()-g*y0
        r.append('%s at %6.1f s gain %6.1f dB, song/rest %5.1f dB, DC %6.0f'%('LR'[k],d/44100,20*np.log10(max(g,1e-6)),10*np.log10((g*y0).var()/e.var()),a.mean()))
    print('%6.1f s'%(i/44100),' | '.join(r))
