"""Physical catalogue and independent, simultaneous barycentric N-body solution. km, s, kg."""
from dataclasses import dataclass
from math import cos, pi, radians, sin, sqrt
import numpy as np
from scipy.integrate import solve_ivp

G_KM = 6.67430e-20
STAR_MU = 1.2e10
STAR_RADIUS = 81000.
LUMINOSITY = 0.00055 * 3.828e26
SIGMA = 5.670374419e-8
DAY = 86400.
YEAR = 365.25 * DAY
EPOCH_TAI_MJD_GMAT = 21545.


@dataclass(frozen=True)
class Planet:
    name: str
    radius: float
    density: float
    sma: float
    eccentricity: float
    longitude: float
    inclination: float
    albedo: float
    surface_k: float
    prime_deg: float

    @property
    def mu(self):
        return 4 * pi / 3 * (self.radius * 1000) ** 3 * self.density * G_KM

    @property
    def period(self):
        return 2 * pi * sqrt(self.sma ** 3 / (STAR_MU + self.mu))

    def initial_state(self):
        # Starting at perihelion at the ascending node defines the six elements.
        lon, inc = radians(self.longitude), radians(self.inclination)
        radial = np.array([cos(lon), sin(lon), 0.])
        tangent = np.array([-sin(lon)*cos(inc), cos(lon)*cos(inc), sin(inc)])
        e = self.eccentricity
        speed = sqrt((STAR_MU+self.mu)*(1+e)/(self.sma*(1-e)))
        return np.r_[radial*self.sma*(1-e), tangent*speed]

    def climate(self):
        flux = LUMINOSITY / (4*pi*(self.sma*1000)**2*sqrt(1-self.eccentricity**2))
        equilibrium = (flux*(1-self.albedo)/(4*SIGMA))**0.25
        # Constant-Q estimate, I = 0.33 M R^2, Q = 80, k2 = 0.30; synchronous target.
        omega_change = abs(2*pi/DAY - 2*pi/self.period)
        lock_s = 2*.33*self.mu*omega_change*80*self.sma**6/(3*.30*STAR_MU**2*self.radius**3)
        return dict(flux_w_m2=flux, equilibrium_k=equilibrium,
                    greenhouse_k=self.surface_k-equilibrium, lock_years=lock_s/YEAR)


# Enum order is shared with the game. Nearly coplanar paths give observable transits.
PLANETS = (
    Planet("Meridian", 1500., 5050., 4.71e6, .004, 180., .16, .19, 252., 53.),
    Planet("Ferrum", 4900., 5550., 2.87e6, .003, 179.1, .24, .11, 310., 213.),
    Planet("Rime", 2200., 2600., 12.86e6, .008, 236., .36, .44, 126., 38.),
    Planet("Cinder", 3400., 3550., 3.43e6, .004, 55., .11, .06, 278., 136.),
)


def nbody(duration, *, rtol=2e-12, max_step=5400., dense=True):
    """Integrate five freely accelerating point masses. No GMAT ephemeris is read."""
    mus = np.array([STAR_MU, *(p.mu for p in PLANETS)])
    states = np.vstack((np.zeros(6), *(p.initial_state() for p in PLANETS)))
    states -= np.average(states, axis=0, weights=mus)

    def derivatives(t, flat):
        state = flat.reshape(-1, 6)
        displacement = state[None, :, :3] - state[:, None, :3]
        r2 = np.einsum('ijk,ijk->ij', displacement, displacement)
        np.fill_diagonal(r2, np.inf)
        acceleration = np.einsum('j,ij,ijk->ik', mus, r2**-1.5, displacement)
        return np.column_stack((state[:, 3:], acceleration)).ravel()

    solution = solve_ivp(derivatives, (0., duration), states.ravel(), method="DOP853",
                         dense_output=dense, rtol=rtol, atol=np.tile([1e-8]*3+[1e-14]*3, 5),
                         max_step=max_step)
    if not solution.success:
        raise RuntimeError(solution.message)
    return solution


def heliocentric(solution, seconds):
    t = np.atleast_1d(seconds)
    states = solution.sol(t).T.reshape(len(t), 5, 6)
    return states[:, 1:] - states[:, :1]
