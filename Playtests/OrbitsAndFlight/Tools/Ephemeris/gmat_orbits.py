"""Generate the four planet trajectories using GMAT R2026a and successive SPK substitution."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import subprocess
import time

import numpy as np
import spiceypy as spice
from system_model import DAY, EPOCH_TAI_MJD_GMAT, PLANETS, STAR_MU, STAR_RADIUS

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GMAT = ROOT.parent / "gmat-win-R2026a"
WORK = ROOT / "Build/OvernightWork/Ephemeris"
BODY_IDS = dict(zip((p.name for p in PLANETS), (-104001, -104002, -104003, -104004)))


def prepare_startup(gmat, output):
    output.mkdir(parents=True, exist_ok=True)
    source = (gmat / "bin/gmat_startup_file.txt").read_text()
    lines = []
    for line in source.splitlines():
        key, sep, value = line.partition("=")
        if sep and not key.lstrip().startswith("#"):
            value = value.strip()
            if key.strip() == "OUTPUT_PATH":
                value = output.as_posix() + "/"
            elif value.startswith("../"):
                value = (gmat / "bin" / value).resolve().as_posix() + ("/" if value.endswith("/") else "")
            line = key + "= " + value
        lines.append(line)
    startup = output / "startup.txt"
    startup.write_text("\n".join(lines) + "\n", encoding="ascii")
    return startup


def custom_body(body, kernel):
    name = body.name
    return [f"Create Planet {name}", f"{name}.CentralBody = Sun",
            f"{name}.NAIFId = {BODY_IDS[name]}", f"{name}.Mu = {body.mu:.16g}",
            f"{name}.EquatorialRadius = {body.radius}",
            f"{name}.OrbitSpiceKernelName = {{'{kernel.as_posix()}'}}"]


def run_script(gmat, work, lines):
    work.mkdir(parents=True, exist_ok=True)
    startup = prepare_startup(gmat, work)
    script = work / "propagate.script"
    script.write_text("".join(line+";\n" for line in lines), encoding="ascii")
    console = work / "console.log"
    with console.open("w", encoding="utf-8") as log:
        completed = subprocess.run([str(gmat/"bin/GmatConsole.exe"), "--startup_file", str(startup),
                                    "--logfile", str(work/"GmatLog.txt"), "--run", str(script)],
                                   cwd=work, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                   timeout=1500)
    report = console.read_text(errors="replace")
    if completed.returncode or "Mission run completed" not in report or re.search(r"\*\*\* ERROR \*\*\*", report, re.I):
        raise RuntimeError(f"GMAT failed in {work}\n" + report[-3200:])


def propagate(gmat, folder, body, previous, duration):
    work = folder / body.name
    kernel = work / (body.name+".bsp")
    others = [p for p in PLANETS if previous and p != body]
    force = ["Sun", *(p.name for p in others)]
    lines = ["SolarSystem.EphemerisSource = 'SPICE'", f"Sun.Mu = {STAR_MU + body.mu:.16g}",
             f"Sun.EquatorialRadius = {STAR_RADIUS}"]
    for other in others:
        lines.extend(custom_body(other, previous/other.name/(other.name+".bsp")))
    lines.extend(["Create CoordinateSystem StarAxes", "StarAxes.Origin = Sun", "StarAxes.Axes = MJ2000Eq",
                  "Create Spacecraft Tracer", f"Tracer.NAIFId = {BODY_IDS[body.name]}",
                  "Tracer.DateFormat = TAIModJulian", f"Tracer.Epoch = '{EPOCH_TAI_MJD_GMAT}'",
                  "Tracer.CoordinateSystem = StarAxes", "Tracer.DisplayStateType = Cartesian"])
    for field, value in zip(("X", "Y", "Z", "VX", "VY", "VZ"), body.initial_state()):
        lines.append(f"Tracer.{field} = {value:.16g}")
    lines.extend(["Create ForceModel Gravity", "Gravity.CentralBody = Sun",
                  "Gravity.PointMasses = {"+", ".join(force)+"}", "Gravity.Drag = None", "Gravity.SRP = Off",
                  "Gravity.RelativisticCorrection = Off", "Create Propagator Integrator",
                  "Integrator.FM = Gravity", "Integrator.Type = RungeKutta89", "Integrator.InitialStepSize = 120",
                  "Integrator.Accuracy = 1e-13", "Integrator.MinStep = 0.01", "Integrator.MaxStep = 1800",
                  "Create EphemerisFile Output", "Output.Spacecraft = Tracer", "Output.FileFormat = SPK",
                  "Output.CoordinateSystem = StarAxes", f"Output.Filename = '{kernel.as_posix()}'",
                  "BeginMissionSequence", f"Propagate Integrator(Tracer) {{Tracer.ElapsedSecs = {duration:.6f}}}"])
    run_script(gmat, work, lines)
    if not kernel.is_file():
        raise RuntimeError(f"Missing kernel after GMAT completed: {kernel}")


def states_from_spk(gmat, folder, seconds):
    """Read GMAT planet-to-Sun SPK segments with NAIF itself, in J2000 km and km/s."""
    spice.kclear()
    try:
        spice.furnsh(str(gmat/"data/time/SPICELeapSecondKernel.tls"))
        epoch = spice.unitim((EPOCH_TAI_MJD_GMAT-21545.)*DAY, "TAI", "TDB")
        times = np.asarray(seconds) + epoch
        states = []
        for body in PLANETS:
            kernel = str(folder/body.name/(body.name+".bsp"))
            spice.furnsh(kernel)
            bounds = spice.wnfetd(spice.spkcov(kernel, BODY_IDS[body.name]), 0)
            if min(times) < bounds[0]-.05 or max(times) > bounds[1]+.05:
                raise RuntimeError(f"{body.name} coverage {bounds} does not include requested times")
            # GMAT and CSPICE conversions differ by microseconds at the very first boundary.
            t = np.clip(times, *bounds)
            s, _ = spice.spkezr(str(BODY_IDS[body.name]), t, "J2000", "NONE", "10")
            states.append(s)
        return np.stack(states, axis=1)
    finally:
        spice.kclear()


def solve(gmat, output, days, iterations, workers, tolerance):
    seconds = np.linspace(0., days*DAY, max(2, int(days*8)+1))
    previous = None
    previous_states = None
    for index in range(iterations):
        current = output / f"iteration-{index:02d}"
        # Give later RK internal stages coverage beyond the last accepted epoch.
        duration = days*DAY + (iterations-index)*7200.
        started = time.monotonic()
        with ThreadPoolExecutor(workers) as pool:
            futures = [pool.submit(propagate, gmat, current, p, previous, duration) for p in PLANETS]
            for future in futures:
                future.result()
        states = states_from_spk(gmat, current, seconds)
        change = None if previous_states is None else np.max(np.linalg.norm(states[:, :, :3]-previous_states[:, :, :3], axis=2))
        print(f"{current.name}: change on evaluation grid = {change} km; {time.monotonic()-started:.1f}s", flush=True)
        previous, previous_states = current, states
        if change is not None and change < tolerance:
            break
    (output/"result.txt").write_text(current.name+"\n")
    return current


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--gmat", type=Path, default=DEFAULT_GMAT)
    ap.add_argument("--output", type=Path, default=WORK)
    ap.add_argument("--days", type=float, default=365.25)
    ap.add_argument("--iterations", type=int, default=12)
    ap.add_argument("--workers", type=int, default=2)
    ap.add_argument("--tolerance-km", type=float, default=.05)
    args = ap.parse_args()
    solve(args.gmat.resolve(), args.output.resolve(), args.days, args.iterations, args.workers, args.tolerance_km)
