# Rebuilding the survey ephemeris

Use Python 3.11 with NumPy, SciPy and SpiceyPy. From the checkout, run these in order.

```powershell
python -B Tools/Ephemeris/gmat_orbits.py
python -B Tools/Ephemeris/station.py
python -B Tools/Ephemeris/export.py --stage
python -B Tools/Ephemeris/events.py
python -B Tools/Ephemeris/stability.py
```

Each GMAT propagation uses the survey star as its central body. The first pass propagates independent tracers. Subsequent passes read the other three bodies from the preceding SPK set. Adding the tracer's own gravitational parameter to the central value accounts for its contribution to the star's acceleration in heliocentric coordinates. GMAT's third-body term accounts for the other three contributions. Intermediate scripts, startup files, logs and kernels are under `Build/OvernightWork/Ephemeris`.

The independent solver integrates all five masses at once in a freely moving barycentric frame using DOP853. The comparison subtracts the star's position at the same epoch and checks all four planets every three hours. The binary tables use SI units, double precision and cubic Hermite interpolation. The spin poles are the initial orbit normals. The rotation angle is the prime meridian angle at epoch plus elapsed time multiplied by the sidereal angular speed.

The star has a luminosity of 0.00055 nominal solar luminosities and a radius of 81,000 km. The catalogue lists Bond albedo and the temperature increment above radiative equilibrium for each atmosphere. The temperature increment is a climate input. The constant-Q estimate uses an initial 24-hour spin, a moment of inertia of 0.33 MR², Q of 80 and a degree-two Love number of 0.30. All four spin-down times are shorter than the system's selected age of two billion years. The near-circular worlds rotate synchronously. The ports' longitudes put them at different long-term solar elevations. [IAU nominal constants](https://doi.org/10.3847/0004-6256/152/2/41)

The station starts 350 km above Meridian. The gravity field includes the rotational quadrupole of Meridian, the star and three additional planets. The quadrupole coefficient uses a fluid response of 0.9 and the synchronous rotation rate. Transit and eclipse contact times come from angular disc geometry on the GMAT trajectories. Planet event times use a planet-centre observer. A surface observer sees a parallax shift. Station events use the station itself.

The binary planet table contains four position and velocity pairs per row followed in simulation time every 1,800 seconds. The station table contains one pair every 60 seconds. The header identifies the format and gives the row count and step. The planet header also carries the stellar constants and each body's gravity, radius, semi-major axis, spin period, pole, prime angle and albedo. `data/Validation.json`, `data/Stability.json`, `data/Eclipses.csv` and `data/CloseApproaches.csv` contain the measured results.
