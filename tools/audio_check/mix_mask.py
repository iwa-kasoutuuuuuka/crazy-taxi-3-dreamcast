"""mix_mask.py NAME SCENE,SCENE ['[{}, {"music": 6}]']   what covers the song in renderings of mix.sh: bands from 200 Hz to 10 kHz in parts of 0.1 s; and how far speech stands out.
The third argument tries other levels, dB per group, on the stems without rendering again. env as in mix_report.py"""
import sys,os
import numpy as np, mix_report as m
name=sys.argv[1]; S=sys.argv[2].split(","); H=4410; F=np.fft.rfftfreq(H,1/44100); e=np.geomspace(200,10000,17); idx=[np.where((F>=e[i])&(F<e[i+1]))[0] for i in range(16)]; w=np.hanning(H)[None,:]
V=eval(sys.argv[3]) if len(sys.argv)>3 else [{}]
acc=[[] for _ in V]
for s in S:
    P,X,ev,a,b=m.scene(name,s); E={}
    for g,d in X.items():
        n=len(d)//H; E[g]=np.stack([ (abs(np.fft.rfft(d[:,c][:n*H].reshape(n,H)*w,axis=1))**2) for c in (0,1)]).sum(0); E[g]=np.stack([E[g][:,i].sum(1) for i in idx],1)
    sp=[g for g in ("driver","customers") if g in E]
    for v,o in zip(V,acc):
        G={g:10**(v.get(g,0)/10) for g in E}; T=sum(E[g]*G[g] for g in E); mu=E["music"]*G["music"]; r=T-mu
        car=sum(E[g]*G[g] for g in ("engine","car noises","drift") if g in E)
        aud=mu>r; sph=sum(E[g]*G[g] for g in sp); on=sph.sum(1)>.02*np.percentile(sph.sum(1),99); mid=slice(2,14)
        snr=10*np.log10((sph[on][:,mid]+1e-9)/(T-sph)[on][:,mid].clip(1e-9)); sii=(np.clip(snr,-12,18)+12).mean()/30
        M=sum(X[g]*10**(v.get(g,0)/20) for g in X); pk=np.abs(M).max(); cl=(np.abs(M)>1).sum()
        few=(aud.mean(1)<.25)
        o.append((aud.mean(),few.mean(),10*np.log10((mu[~on].sum())/(car[~on].sum())),10*np.log10(np.median(mu.sum(1))/np.median((r).sum(1))),snr.mean(),sii,20*np.log10(pk),cl,m.loud(sum(P[g]*G[g] for g in P))[0]))
print("scenes",S); print("music>rest: share of time*bands | time with music in <1/4 of bands | music-car dB | music-rest median dB | speech-rest dB, index 0..1 | peak dB | clipped | all LUFS")
for v,o in zip(V,acc):
    o=np.array(o); print("%5.1f%% %5.1f%% %6.1f %6.1f %6.1f %.2f %5.1f %5d %6.1f "%(100*o[:,0].mean(),100*o[:,1].mean(),o[:,2].mean(),o[:,3].mean(),o[:,4].mean(),o[:,5].mean(),o[:,6].max(),o[:,7].sum(),o[:,8].mean()),v)
