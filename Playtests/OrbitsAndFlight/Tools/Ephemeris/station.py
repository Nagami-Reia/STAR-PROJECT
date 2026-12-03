"""Propagate the research station about oblate Meridian with all five gravitating bodies in GMAT."""
import argparse
import json
from math import cos, pi, sin, sqrt
from pathlib import Path
import numpy as np
import spiceypy as spice
from gmat_orbits import BODY_IDS, custom_body, run_script, DEFAULT_GMAT, WORK
from system_model import DAY, EPOCH_TAI_MJD_GMAT, PLANETS, STAR_MU, STAR_RADIUS

STATION_ID = -104120
STATION_RADIUS_KM = PLANETS[0].radius+350.
PHASE = .18
INCLINATION = .22


def run(gmat, source, destination, days):
    destination.mkdir(parents=True, exist_ok=True)
    meridian = PLANETS[0]
    # Hydrostatic degree-two rotational response of a differentiated rocky body.
    angular_speed = 2*pi/meridian.period
    j2 = .9/3*angular_speed**2*meridian.radius**3/meridian.mu
    cof = destination/"Meridian.cof"
    cof.write_text(f"COMMENT   1\nC Meridian normalized hydrostatic C20\n"
                   f"POTFIELD  2  0  1 {meridian.mu*1e9:.14e} {meridian.radius*1e3:.14e} 1.0\n"
                   f"RECOEF    2  0   {-j2/sqrt(5):.14e}\nEND\n")
    kernel = destination/"station.bsp"
    lines = ["SolarSystem.EphemerisSource = 'SPICE'", f"Sun.Mu = {STAR_MU}", f"Sun.EquatorialRadius = {STAR_RADIUS}"]
    for body in PLANETS:
        lines.extend(custom_body(body, source/body.name/(body.name+".bsp")))
    # The published station plane is referenced to the inertial axes at the catalogue epoch.
    lines.extend(["Meridian.SpinAxisRAConstant = 90", f"Meridian.SpinAxisDECConstant = {90-meridian.inclination}",
                  f"Meridian.RotationRate = {360*DAY/meridian.period}", "Create CoordinateSystem StationAxes",
                  "StationAxes.Origin = Meridian", "StationAxes.Axes = MJ2000Eq",
                  "Create Spacecraft Outpost", f"Outpost.NAIFId = {STATION_ID}", "Outpost.DateFormat = TAIModJulian",
                  f"Outpost.Epoch = '{EPOCH_TAI_MJD_GMAT}'", "Outpost.CoordinateSystem = StationAxes",
                  "Outpost.DisplayStateType = Cartesian"])
    r = STATION_RADIUS_KM
    v = sqrt(meridian.mu/r)
    values = (r*cos(PHASE), r*sin(PHASE)*cos(INCLINATION), r*sin(PHASE)*sin(INCLINATION),
              -v*sin(PHASE), v*cos(PHASE)*cos(INCLINATION), v*cos(PHASE)*sin(INCLINATION))
    for field, value in zip(("X","Y","Z","VX","VY","VZ"), values):
        lines.append(f"Outpost.{field} = {value:.16g}")
    lines.extend(["Create ForceModel Gravity", "Gravity.CentralBody = Meridian", "Gravity.PrimaryBodies = {Meridian}",
                  "Gravity.PointMasses = {Sun, Ferrum, Rime, Cinder}", "Gravity.GravityField.Meridian.Degree = 2",
                  "Gravity.GravityField.Meridian.Order = 0", f"Gravity.GravityField.Meridian.PotentialFile = '{cof.as_posix()}'",
                  "Gravity.SRP = Off", "Gravity.Drag = None", "Gravity.RelativisticCorrection = Off",
                  "Create Propagator Integrator", "Integrator.FM = Gravity", "Integrator.Type = RungeKutta89",
                  "Integrator.Accuracy = 1e-13", "Integrator.MinStep = .001", "Integrator.MaxStep = 60",
                  "Create EphemerisFile Trajectory", "Trajectory.Spacecraft = Outpost", "Trajectory.FileFormat = SPK",
                  "Trajectory.CoordinateSystem = StationAxes", f"Trajectory.Filename = '{kernel.as_posix()}'",
                  "BeginMissionSequence", f"Propagate Integrator(Outpost) {{Outpost.ElapsedSecs = {days*DAY+100.}}}"])
    run_script(gmat, destination, lines)
    spice.kclear()
    try:
        spice.furnsh(str(gmat/"data/time/SPICELeapSecondKernel.tls"))
        spice.furnsh(str(kernel))
        times = np.arange(0, days*DAY+1, 60.)
        epoch = spice.unitim(0., "TAI", "TDB")
        bounds = spice.wnfetd(spice.spkcov(str(kernel), STATION_ID), 0)
        states, _ = spice.spkezr(str(STATION_ID), np.clip(times+epoch,*bounds), "J2000", "NONE", str(BODY_IDS["Meridian"]))
        heights = np.linalg.norm(states[:,:3],axis=1)-meridian.radius
        report = dict(days=days, cadence_seconds=60, j2=j2, min_altitude_km=float(heights.min()),
                      max_altitude_km=float(heights.max()), final_altitude_km=float(heights[-1]))
        np.savez_compressed(destination/"states.npz", time=times, states=states)
        (destination/"check.json").write_text(json.dumps(report, indent=2)+"\n")
        print(json.dumps(report))
    finally:
        spice.kclear()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--gmat", type=Path, default=DEFAULT_GMAT)
    ap.add_argument("--ephemeris", type=Path, default=WORK)
    ap.add_argument("--days", type=float, default=30.)
    args = ap.parse_args()
    parent = args.ephemeris.resolve()
    source = parent/(parent/"result.txt").read_text().strip()
    run(args.gmat.resolve(), source, parent/"station", args.days)
