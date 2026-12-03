"""Convert this star's bolometric flux to photopic illuminance using the CIE standard observer."""
import hashlib
import io
import json
from pathlib import Path
from urllib.request import urlopen

import numpy as np
from scipy import constants

ROOT=Path(__file__).resolve().parents[2]
URL="https://files.cie.co.at/Publications-datasets/CIE_sle_photopic.csv"
CACHE=ROOT/"Build/OvernightWork/Ephemeris/CIE_sle_photopic.csv"
CACHE.parent.mkdir(parents=True,exist_ok=True)
table=CACHE.read_bytes() if CACHE.exists() else urlopen(URL,timeout=25).read()
if hashlib.md5(table).hexdigest()!="f389958555461a7d9a7562145e8ca9c0":
    raise ValueError("The table differs from the CIE 018:2019 standard observer, DOI 10.25039/CIE.DS.dktna2s3")
CACHE.write_bytes(table)
wavelength,efficiency=np.loadtxt(io.BytesIO(table),delimiter=",").T
wavelength*=1e-9
luminosity=.00055*3.828e26
temperature=(luminosity/(4*np.pi*(81e6)**2*constants.sigma))**.25
spectral_exitance=2*np.pi*constants.h*constants.c**2/wavelength**5/np.expm1(constants.h*constants.c/(wavelength*constants.k*temperature))
efficacy=683*np.trapezoid(spectral_exitance*efficiency,wavelength)/(constants.sigma*temperature**4)
lux={world:efficacy*luminosity/(4*np.pi*(a*1e9)**2) for world,a in zip(("Meridian","Ferrum","Rime","Cinder"),(4.71,2.87,12.86,3.43))}
print(json.dumps(dict(blackbody_k=temperature,lumens_per_watt=efficacy,mean_distance_normal_lux=lux),indent=2))
