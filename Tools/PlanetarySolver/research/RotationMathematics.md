# Rotation and illumination mathematics

## Conventions

- Solver vectors use a right-handed Cartesian frame.
- Longitude is east-positive; latitude is planetocentric.
- Public quaternions are `[w,x,y,z]`, normalized, active rotations from body-fixed to parent inertial.
- Angular velocity is expressed in the frame named by the field. SI units are used throughout.
- Unreal mapping is not implicit: `createAxisAdapter` requires a complete orthonormal mapping, target handedness and unit scale.

## Prescribed rigid rotation

For positive period `P`, sense `s ∈ {-1,+1}`, epoch `t0` and phase `θ0`:

```text
ω = s 2π/P
θ(t) = wrap[0,2π)(θ0 + s 2π ((t-t0) mod P)/P)
qBI(t) = q(axis, θ(t)) q0
```

The modulo form avoids integrating a constant rate and bounds the trigonometric argument during long runs. It supports negative time and retrograde rotation. It does not model precession, nutation, torque, polar motion or differential rotation.

For a body-fixed state `(rB,vB)` and body-centre inertial state `(r0,v0)`:

```text
rI = r0 + RBI rB
vI = v0 + RBI vB + ωI × (RBI rB)
```

The inverse subtracts the centre velocity and rotational velocity before applying `RIB`.

## Local frame and illumination

At planetocentric latitude `φ` and east longitude `λ`:

```text
up    = (cosφ cosλ, cosφ sinλ, sinφ)
east  = (-sinλ, cosλ, 0)
north = up × east
```

With unit direction to the star `s` in the same frame and normal irradiance `S`:

```text
cos Z = up · s
Q = S max(0, cos Z)
```

Azimuth is `atan2(s·east, s·north)`. The substellar longitude/latitude come from the star direction in the body frame. Local solar time maps hour angle `λ - λsub` to 24 h with noon at 12.

For fixed stellar declination `δ`, the daily mean is:

```text
Qbar = S/π [H0 sinφ sinδ + cosφ cosδ sinH0]
H0 = acos(clamp(-tanφ tanδ, -1, 1))
```

The polar-day and polar-night limits use `H0=π` and `H0=0`. This is a fixed-direction, spherical, parallel-ray model; orbital seasons are excluded.

## Rotating-frame acceleration

For velocity relative to the rotating frame and position from the rotation axis:

```text
aCoriolis    = -2 ω × vrel
aCentrifugal = -ω × (ω × r)
geffective   = g + aCentrifugal
```

These are reusable boundary calculations, not an atmospheric circulation solution.

## Verification invariants

- `q(t+P)` equals `q(t)` up to quaternion sign/roundoff.
- Body/inertial transforms round-trip and inertial velocity agrees with a centred finite difference.
- Integrated illumination over a sphere is `πR²S`.
- Centrifugal acceleration is zero on the spin axis and `ω²R` at the equator.
- Snapshot/restart reproduces scheduler state and final physical state exactly.
