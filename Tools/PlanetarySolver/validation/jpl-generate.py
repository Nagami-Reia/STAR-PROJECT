"""Generate compact external reference vectors through the NASA/NAIF CSPICE Toolkit."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import spiceypy as spice


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def generate(bsp, pck):
    spice.furnsh([str(bsp), str(pck)])
    targets = {"1": "Mercury barycenter", "3": "Earth-Moon barycenter",
               "4": "Mars barycenter", "5": "Jupiter barycenter"}
    start_et = (2460676.5 - 2451545.0) * 86400
    elapsed = [0, 86400, 5*86400, 10*86400, 20*86400, 30*86400]
    rows = []
    for target, name in targets.items():
        states = [spice.spkezr(target, start_et+t, "ECLIPJ2000", "NONE", "10")[0] * 1000
                  for t in elapsed]
        rows.append({"targetId": target, "name": name, "samples": [
            {"elapsedS": t, "p": a[:3].tolist(), "v": a[3:].tolist()}
            for t, a in zip(elapsed, states)]})
    gravity_initial = {}
    for target in ["10", *map(str, range(1, 10))]:
        value = spice.spkezr(target, start_et, "ECLIPJ2000", "NONE", "0")[0]*1000
        gravity_initial[target] = {"p": value[:3].tolist(), "v": value[3:].tolist()}
    cases = []
    for t in [0, 86400, 30*86400]:
        et = start_et+t
        rotation = spice.sxform("IAU_EARTH", "J2000", et)
        axes = rotation[:3, :3]
        omega_matrix = rotation[3:, :3] @ axes.T
        omega = [omega_matrix[2, 1], omega_matrix[0, 2], omega_matrix[1, 0]]
        earth = spice.spkezr("399", et, "J2000", "NONE", "10")[0]*1000
        local = np.array([6380000., -12345., 21000., 18., 23., -15.])
        expected = rotation @ local + earth
        cases.append({
            "elapsedS": t,
            "frame": {"originM": earth[:3].tolist(), "originVelocityMS": earth[3:].tolist(),
                      "axes": axes.T.tolist(), "omegaRadS": omega},
            "local": {"p": local[:3].tolist(), "v": local[3:].tolist()},
            "inertial": {"p": expected[:3].tolist(), "v": expected[3:].tolist()}
        })
    return {
        "provenance": {
            "toolkit": spice.tkvrsn("TOOLKIT"), "wrapper": spice.__version__,
            "planetKernel": {"filename": bsp.name, "sha256": sha256(bsp),
                             "source": "https://naif.jpl.nasa.gov/pub/naif/generic_kernels/spk/planets/a_old_versions/de421.bsp"},
            "orientationKernel": {"filename": pck.name, "sha256": sha256(pck),
                                  "source": "https://naif.jpl.nasa.gov/pub/naif/generic_kernels/pck/pck00010.tpc"},
            "epochJdTdb": 2460676.5, "trajectoryFrame": "ECLIPJ2000 heliocentric",
            "aberration": "NONE", "stateUnits": "m, m/s", "earthFrame": "IAU_EARTH to J2000 heliocentric"
        }, "trajectories": rows, "frames": cases, "gravityInitial": gravity_initial
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bsp", type=Path)
    parser.add_argument("pck", type=Path)
    args = parser.parse_args()
    output = Path(__file__).resolve().parents[1]/"test"/"fixtures"/"jpl-de421.json"
    output.write_bytes((json.dumps(generate(args.bsp, args.pck), indent=2)+"\n").encode())
    print(output)

