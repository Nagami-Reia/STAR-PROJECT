"""Render short one-shot boot and pressure-mechanism sounds, at 48 kHz."""
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io.wavfile import write

out=Path(__file__).resolve().parents[1]/"Build/CrewReview/Foley"
out.mkdir(parents=True,exist_ok=True)
rate=48000
def render(name,seed,style):
    rng=np.random.default_rng(seed)
    t=np.arange(int(rate*.55))/rate
    def strike(start,frequency,decay):
        dt=np.maximum(0,t-start)
        return (t>=start)*(1.-np.exp(-dt*850.))*np.exp(-dt*decay)*np.sin(2.*np.pi*frequency*dt)
    def noise(start,low,high,decay):
        dt=np.maximum(0,t-start)
        band=signal.sosfilt(signal.butter(2,(low,high),fs=rate,btype="bandpass",output="sos"),rng.standard_normal(len(t)))
        return (t>=start)*(1.-np.exp(-dt*700.))*np.exp(-dt*decay)*band
    if style=="soil":
        data=.65*strike(.004,82,28)+.55*noise(.006,60,410,22)+.46*noise(.019,950,5400,27)
        for k in range(12):
            data+=.09*noise(.012+rng.random()*.095,1920,5900,145.)
    elif style in ("paving","deck"):
        data=.82*strike(.004,101,34)+.44*noise(.005,120,1800,41)+.22*strike(.037,146,47)
        if style=="deck":
            data+=.28*strike(.011,297,20)+.11*strike(.012,656,23)+.07*strike(.04,1148,37)
    elif style=="latch":
        data=.56*noise(.005,800,6200,185)+.36*strike(.008,875,76)+.23*strike(.056,494,47)+.57*noise(.053,460,2400,95)
    elif style=="seal":
        data=.70*strike(.011,89,23)+.4*strike(.018,181,30)+.32*noise(.005,115,1330,35)+.19*noise(.052,1430,5600,12)
    else:
        data=.4*noise(.007,95,470,20)+.2*noise(.06,220,1700,17)+.11*strike(.12,210,48)
    data=data/max(1.,np.abs(data).max())*.79
    write(out/(name+".wav"),rate,np.asarray(data*32767,dtype="<i2"))
for args in (("BootSoil",401,"soil"),("BootPaving",402,"paving"),("BootDeck",403,"deck"),("PressureLatch",404,"latch"),("HatchSeal",405,"seal"),("SeatHarness",406,"harness")):
    render(*args)

