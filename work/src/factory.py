"""Two original 24-bit kits and a stereo audition fixture, no external samples."""
from math import sin,exp,tanh,pi
from pathlib import Path
import random,wave
for kit,rate in [('Cendre',44100),('Quartz',48000)]:
    folder=Path(kit)
    folder.mkdir(exist_ok=True)
    dark=kit=='Cendre'
    for lane,name in enumerate(['Kick','Snare','Clap','Hi-hat','Open hat']):
        data=bytearray()
        rng=random.Random(3106+lane+rate)
        phases=[0.0]*6
        low=[0.,0.]
        hi=[0.,0.]
        length=[.82,.38,.32,.16,.68][lane]
        for i in range(round(length*rate)):
            t=i/rate
            def osc(k,f):
                phases[k]+=f*2*pi/rate
                return sin(phases[k])
            noise=rng.uniform(-1,1)
            if lane==0:
                x=osc(0,(44 if dark else 54)+145*exp(-48*t)+510*exp(-460*t))
                v=.67*tanh(x*(2 if dark else 1.35)*exp(-t*(6 if dark else 11))+.41*noise*exp(-t*340))
                l=r=v
            else:
                tone=0.
                if lane==1:
                    freq=(168 if dark else 233)+167*exp(-t*53)
                    tone=.34*(osc(0,freq)+.26*osc(1,freq*1.52))*exp(-t*22)
                if lane>2:
                    tone=.042*sum(osc(k,f*(.91 if dark else 1.07)) for k,f in enumerate((2933,3766,5231,5921,6217,8933)))
                def channel(k):
                    sample=.67*noise+.33*rng.uniform(-1,1)
                    low[k]+=(sample-low[k])*(.19 if dark else .28)
                    hi[k]+=(sample-hi[k])*(.47 if dark else .64)
                    band=hi[k]-low[k]
                    if lane==1:return tone+(.55*band+.31*(sample-low[k]))*exp(-t*19)
                    if lane==2:
                        delays=(0,.008,.015,.022) if dark else (0,.005,.012,.02)
                        bursts=sum(exp(-200*(t-z)) for z in delays if t>=z)
                        return .65*(band+.15*(sample-hi[k]))*(bursts+exp(-t*18))
                    return ((sample-hi[k])*.37+tone)*exp(-t*((52 if dark else 80) if lane==3 else (11 if dark else 9)))
                l,r=channel(0),channel(1)
            fade=min(1.,t*3700.,(length-t)*150.)
            for value in (l,r):
                data+=int(8388607*max(-.99,min(.99,value*fade))).to_bytes(3,'little',signed=True)
        with wave.open(str(folder/(name+' '+kit+'.wav')),'wb') as out:
            out.setparams((2,3,rate,0,'NONE','not compressed'))
            out.writeframes(data)
