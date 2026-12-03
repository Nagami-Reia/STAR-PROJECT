"""Validate GMAT against the independent five-body solver and export the game's little-endian tables."""
import argparse
from dataclasses import asdict
import json
from math import pi, radians, sin, cos
from pathlib import Path
import shutil
import struct

import numpy as np
from scipy.interpolate import CubicHermiteSpline
from gmat_orbits import DEFAULT_GMAT, WORK, states_from_spk
from system_model import DAY, YEAR, PLANETS, STAR_MU, STAR_RADIUS, LUMINOSITY, SIGMA, heliocentric, nbody

DATA = Path(__file__).parent / "data"
CONTENT = Path(__file__).resolve().parents[2] / "Content/SurveyData"
STEP = 1800.


def binary(path, magic, states, step, extra=b""):
    # All states are in SI for the reader. Each row contains x,y,z,vx,vy,vz per object.
    rows = np.ascontiguousarray(states*1000., dtype="<f8")
    with path.open("wb") as file:
        file.write(struct.pack("<8sIId", magic, 1, len(rows), step))
        file.write(extra)
        file.write(rows.tobytes())


def export(gmat, work, data):
    data.mkdir(parents=True, exist_ok=True)
    source = work/(work/"result.txt").read_text().strip()
    seconds = np.arange(0., YEAR+1., STEP)
    states = states_from_spk(gmat, source, seconds)
    # Independent solver uses the published Cartesian values, with both trajectories compared heliocentrically.
    sample_t = np.linspace(0., YEAR, 2923)
    reference = heliocentric(nbody(YEAR), sample_t)
    measured = states_from_spk(gmat, source, sample_t)
    diff = np.linalg.norm(reference[:,:,:3]-measured[:,:,:3],axis=-1)
    velocity_error = np.linalg.norm(reference[:,:,3:]-measured[:,:,3:],axis=-1)
    mid_t = seconds[:-1:23]+STEP/2
    hermite = CubicHermiteSpline(seconds, states[:,:,:3], states[:,:,3:])
    interp_error = np.linalg.norm(hermite(mid_t)-states_from_spk(gmat, source, mid_t)[:,:,:3], axis=-1)
    references = []
    meta = bytearray(struct.pack("<3d", STAR_MU*1e9, STAR_RADIUS*1e3, LUMINOSITY))
    for i, body in enumerate(PLANETS):
        lon, inc = radians(body.longitude), radians(body.inclination)
        pole = [sin(inc)*sin(lon), -sin(inc)*cos(lon), cos(inc)]
        meta.extend(struct.pack("<9d", body.mu*1e9, body.radius*1000., body.sma*1000., body.period,
                                *pole, radians(body.prime_deg), body.albedo))
        references.append(dict(**asdict(body), mu_km3_s2=body.mu, period_days=body.period/DAY,
                               pole_j2000=pole, **body.climate(), initial_error_km=float(diff[0,i]),
                               year_error_km=float(diff[-1,i]), maximum_error_km=float(diff[:,i].max()),
                               maximum_velocity_error_m_s=float(velocity_error[:,i].max()*1000),
                               max_midpoint_interpolation_m=float(interp_error[:,i].max()*1000)))
    binary(data/"PlanetTracks.bin", b"STARORB1", states, STEP, meta)
    station = np.load(work/"station/states.npz")
    binary(data/"StationTrack.bin", b"STARSTN1", station["states"], 60.)
    summary = dict(epoch="GMAT TAI ModJulian 21545.0", timescale="elapsed SI seconds", frame="heliocentric J2000",
                   interval_days=YEAR/DAY, sample_interval_s=STEP, rows=len(states),
                   solver="GMAT R2026a RK89; independent five-body barycentric DOP853",
                   iteration=source.name, star=dict(mu_km3_s2=STAR_MU, radius_km=STAR_RADIUS,
                   luminosity_w=LUMINOSITY, temperature_k=(LUMINOSITY/(4*pi*(1000*STAR_RADIUS)**2*SIGMA))**.25),
                   age_years=2.e9, spin="synchronous sidereal rotation about the initial orbit normal",
                   bodies=references, station=json.loads((work/"station/check.json").read_text()))
    (data/"Validation.json").write_text(json.dumps(summary,indent=2)+"\n")
    if diff.max() > 50:
        raise RuntimeError(f"Independent N-body discrepancy {diff.max():.3f} km exceeds 50 km")
    print(f"{len(states)} epochs; maximum difference {diff.max():.4f} km; final {diff[-1].round(5)} km")
    print(f"Sampled interpolation error {1000*interp_error.max():.2f} m; station {summary['station']}")


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--gmat",type=Path,default=DEFAULT_GMAT)
    ap.add_argument("--work",type=Path,default=WORK)
    ap.add_argument("--output",type=Path,default=DATA)
    ap.add_argument("--stage",action="store_true",help="Copy the generated binary tables into packaged survey data")
    args=ap.parse_args()
    export(args.gmat.resolve(),args.work.resolve(),args.output)
    if args.stage:
        for name in ("PlanetTracks.bin","StationTrack.bin"):
            shutil.copyfile(args.output/name,CONTENT/name)
