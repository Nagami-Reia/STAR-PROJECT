"""Synthesize seamless equipment loops for the station's public transit route."""
from pathlib import Path
import wave
import numpy as np

out=Path(__file__).resolve().parents[2]/"ArtSource/OrbitalStation/City"
out.mkdir(parents=True,exist_ok=True)
rate=24000
t=np.arange(rate*8)/rate
rng=np.random.default_rng(437)
# Circulate filtered noise within the loop, including its seam.
f=np.fft.rfftfreq(t.size,1/rate)
spectrum=np.fft.rfft(rng.normal(size=len(t)))
def band(center,width):
    a=np.fft.irfft(spectrum*np.exp(-((f-center)/width)**2),n=len(t))
    return a/(np.max(np.abs(a))+.0001)
def tone(hz):return np.sin(2*np.pi*hz*t)
def write(name,data):
    with wave.open(str(out/("S_"+name+".wav")),"wb") as w:
        w.setparams((1,2,rate,0,"NONE",""));w.writeframes((np.clip(data,-1,1)*32767).astype("<i2").tobytes())
write("GardenAir",.20*band(660,420)+.04*tone(145)*(.68+.24*tone(.5))+.02*band(2120,240))
write("CrosslineMotor",.16*tone(71.5)+.095*tone(143)+.06*tone(286)+.22*band(242,135)+.11*band(810,220))
write("KilnService",.13*tone(62.5)+.05*tone(187.5)+.28*band(1500,580)*(.62+.24*tone(.375))+.08*band(395,155))
write("YardHoist",.12*tone(47)+.06*tone(94)+.19*band(290,165)*(.55+.38*tone(.25))+.09*band(1590,100)*(.5+.48*tone(.5)))
