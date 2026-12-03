"""Render original one-shot cockpit Foley and warning tones for Air Cover."""
from pathlib import Path
import wave
import numpy as np

out=Path(__file__).resolve().parent/"AirCover"
out.mkdir(exist_ok=True)
rate=24000
rng=np.random.default_rng(413)
for name,duration in [("Gun",.18),("Radar",.83),("Infrared",.69),("Chaff",.48),("Flare",.60),("Warning",.65),("Hit",.38)]:
    t=np.arange(int(rate*duration))/rate
    noise=rng.normal(0,.65,len(t))
    low=np.convolve(noise,np.ones(17)/17,"same")
    if name=="Gun":
        y=np.zeros_like(t)
        for beat in (0.,.046,.094):
            u=np.maximum(t-beat,0)
            y+=(t>=beat)*np.exp(-u*72)*(.62*np.sin(2*np.pi*(118*u-130*u*u))+low*1.6+.19*noise)
    elif name in ("Radar","Infrared"):
        base=94 if name=="Radar" else 168
        y=(low*1.8+.13*noise+.27*np.sin(2*np.pi*(base*t+45*t*t)))*np.exp(-t*4)
    elif name=="Chaff":
        y=noise*np.exp(-t*10)*(.35+.35*np.cos(t*91)**8)
    elif name=="Flare":
        y=np.exp(-t*7)*(.47*np.sin(2*np.pi*(154*t-71*t*t))+.9*low+.12*noise)
    elif name=="Warning":
        y=.39*np.sin(2*np.pi*574*t)*(np.sin(2*np.pi*3*t)>.08)
    else:
        y=(.55*np.sin(2*np.pi*(82*t-48*t*t))+1.1*low+.19*noise)*np.exp(-t*13)
    y*=np.minimum(1,t*1400)*np.minimum(1,(duration-t)*120)
    with wave.open(str(out/("Air"+name+".wav")),"wb") as f:
        f.setparams((1,2,rate,0,"NONE",""));f.writeframes((np.clip(y,-1,1)*26000).astype("<i2").tobytes())
