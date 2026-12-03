"""Pilot frame in metres, with a 16:9 gate and normalized top-left artwork coordinates."""
import math

EYE=(3.98,0.,1.39)
PITCH=-19.
FOV=92.
SIZE=(1672.,941.)
SCREENS={
    "NAV": ((458,263,654,434),(0,0,320,320)),
    "TERR": ((1028,263,1226,433),(320,0,320,320)),
    "SYS": ((757,463,911,567),(640,0,256,172)),
    "DATA": ((755,223,916,263),(640,176,256,60)),
    "ENGINE": ((452,505,547,581),(0,322,184,140)),
    "GEAR": ((619,504,676,580),(185,322,106,140)),
}
GAUGES=[("CAB",266,336,54),("ATT",1040,521,39),("V/S",1135,522,38),("AGL",1232,523,39),
        ("BANK",1040,619,34),("PITCH",1136,618,35),("HDG",1230,619,35)]
KEYS=("1","2","3","4","5","6","7","8","9","CLR","0","ENT")
LEGENDS=KEYS+("NAV","WPT","HDG","DIM","TERR","RNG","ENV","SYS","MAIN","LIFT","PWR","GEAR","STAIR","CAB","SURVEY","AUX","RADIO","PRESS","TEMP","RATE","BRT","ENGINE","DATA","ATT","AGL","V/S","BANK","PITCH","COM","BUS","VENT","PUMP","TRIM","AMP","TEST","AUTO","M","KM","HZ","ON","OFF")
def plane(u,v):
    # Raked front rack, with the outboard returns sweeping back towards the pilot.
    return 4.99-.28*(abs(2*u/SIZE[0]-1)**1.65)-.115*(v-300.)/450.
def at(u,v,x=None):
    u,v=float(u),float(v)
    if x is None:x=plane(u,v)
    pitch=math.radians(PITCH);tan=math.tan(math.radians(FOV/2))
    h=(2*u/SIZE[0]-1)*tan;k=(1-2*v/SIZE[1])*tan*SIZE[1]/SIZE[0]
    dx=math.cos(pitch)-k*math.sin(pitch)
    dz=math.sin(pitch)+k*math.cos(pitch)
    t=(x-EYE[0])/dx
    return (x,-h*t,EYE[2]+dz*t)

