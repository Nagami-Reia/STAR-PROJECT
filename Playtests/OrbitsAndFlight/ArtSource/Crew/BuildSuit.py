"""BuildSuit.py - STAR-PROJECT civilian geological survey EVA suit ("Surveyor").

Blender background generator. Writes next to this script:
  Surveyor.fbx    one skinned mesh + deformation skeleton (no animation)
  Surveyor.blend  editable source scene (mesh, armature, studio)
  Surveyor.png    small neutral studio render
  Materials.json  per-slot linear base colour, roughness, metallic
  Skeleton.json   joint coordinates (Blender m / Unreal cm), bounds, validation

Run:
  blender -b --factory-startup -noaudio -P BuildSuit.py -- [--no-render] [--review]

Conventions: metres, feet at origin, facing Blender +X, character left = +Y
(Unreal -Y). Built procedurally; no lettering or logos.
"""
import bpy, bmesh, math, json, os, sys, random, time
from mathutils import Vector, Matrix, noise
from contextlib import contextmanager

OUT = os.path.dirname(os.path.abspath(__file__))
ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
NO_RENDER = '--no-render' in ARGV
REVIEW = '--review' in ARGV
T_START = time.time()


def log(*a):
    print('[Surveyor %6.1fs]' % (time.time() - T_START), *a, flush=True)


# ----------------------------------------------------------------- math utils
def clamp(x, a=0.0, b=1.0):
    return a if x < a else b if x > b else x


def smoothstep(e0, e1, x):
    if e1 == e0:
        return 1.0 if x >= e0 else 0.0
    t = clamp((x - e0) / (e1 - e0))
    return t * t * (3 - 2 * t)


def sgnpow(x, e):
    return math.copysign(abs(x) ** e, x)


def lerp(a, b, t):
    return a + (b - a) * t


def gauss(x, w):
    return math.exp(-(x / w) ** 2)


def ctab(tab, x):
    """Cubic Hermite (Catmull-Rom slopes) through a sorted (x, y) table."""
    xs = [a for a, _ in tab]
    ys = [b for _, b in tab]
    n = len(tab)
    if x <= xs[0]:
        return ys[0]
    if x >= xs[-1]:
        return ys[-1]
    i = 0
    while xs[i + 1] < x:
        i += 1

    def slope(k):
        if k == 0:
            return (ys[1] - ys[0]) / (xs[1] - xs[0])
        if k == n - 1:
            return (ys[-1] - ys[-2]) / (xs[-1] - xs[-2])
        return (ys[k + 1] - ys[k - 1]) / (xs[k + 1] - xs[k - 1])

    h = xs[i + 1] - xs[i]
    t = (x - xs[i]) / h
    m0, m1 = slope(i) * h, slope(i + 1) * h
    t2, t3 = t * t, t * t * t
    return ((2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * m0
            + (-2 * t3 + 3 * t2) * ys[i + 1] + (t3 - t2) * m1)


def V(*a):
    return Vector(a)


def axes_from(xdir, zdir):
    X = Vector(xdir).normalized()
    Z = Vector(zdir)
    Z = (Z - X * Z.dot(X)).normalized()
    return X, Z.cross(X), Z


def rot_toward(v, toward, ang):
    k = v.cross(toward)
    if k.length < 1e-9:
        return v.copy()
    return (Matrix.Rotation(ang, 3, k.normalized()) @ v).normalized()


def cumlen(pts):
    L = [0.0]
    for a, b in zip(pts, pts[1:]):
        L.append(L[-1] + (b - a).length)
    return L


def point_at(pts, L, s):
    if s <= 0:
        return pts[0].copy()
    if s >= L[-1]:
        return pts[-1].copy()
    lo, hi = 0, len(L) - 1
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if L[mid] <= s:
            lo = mid
        else:
            hi = mid
    seg = L[hi] - L[lo]
    return pts[lo].lerp(pts[hi], (s - L[lo]) / seg if seg > 1e-12 else 0.0)


def resample(pts, step):
    L = cumlen(pts)
    n = max(1, int(math.ceil(L[-1] / step)))
    return [point_at(pts, L, L[-1] * k / n) for k in range(n + 1)]


def resample_fn(pts, step_fn):
    L = cumlen(pts)
    tot = L[-1]
    ss = [0.0]
    while ss[-1] < tot:
        ss.append(ss[-1] + step_fn(ss[-1]))
    if len(ss) > 2 and tot - ss[-2] < 0.4 * step_fn(tot):
        ss.pop(-2)
    ss[-1] = tot
    return [point_at(pts, L, s) for s in ss]


def spline(ctrl, step=0.002):
    """Centripetal Catmull-Rom through control points, sampled densely."""
    pts = [Vector(c) for c in ctrl]
    if len(pts) == 2:
        return resample(pts, step)
    P = [pts[0] * 2 - pts[1]] + pts + [pts[-1] * 2 - pts[-2]]
    out = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]

        def tj(ti, a, b):
            return ti + max((b - a).length, 1e-7) ** 0.5
        t0 = 0.0
        t1 = tj(t0, p0, p1)
        t2 = tj(t1, p1, p2)
        t3 = tj(t2, p2, p3)
        n = max(2, int(math.ceil((p2 - p1).length / step)))
        for k in range(n):
            t = t1 + (t2 - t1) * k / n
            A1 = p0 * ((t1 - t) / (t1 - t0)) + p1 * ((t - t0) / (t1 - t0))
            A2 = p1 * ((t2 - t) / (t2 - t1)) + p2 * ((t - t1) / (t2 - t1))
            A3 = p2 * ((t3 - t) / (t3 - t2)) + p3 * ((t - t2) / (t3 - t2))
            B1 = A1 * ((t2 - t) / (t2 - t0)) + A2 * ((t - t0) / (t2 - t0))
            B2 = A2 * ((t3 - t) / (t3 - t1)) + A3 * ((t - t1) / (t3 - t1))
            out.append(B1 * ((t2 - t) / (t2 - t1)) + B2 * ((t - t1) / (t2 - t1)))
    out.append(pts[-1].copy())
    return out


def frames(pts, up):
    n = len(pts)
    T = []
    for i in range(n):
        a = pts[max(i - 1, 0)]
        b = pts[min(i + 1, n - 1)]
        T.append((b - a).normalized())
    up = Vector(up)
    nv = up - T[0] * up.dot(T[0])
    if nv.length < 1e-6:
        nv = T[0].orthogonal()
    N = [nv.normalized()]
    for i in range(1, n):
        q = T[i - 1].rotation_difference(T[i])
        nv = q @ N[-1]
        nv = (nv - T[i] * nv.dot(T[i])).normalized()
        N.append(nv)
    Bn = [T[i].cross(N[i]) for i in range(n)]
    return T, N, Bn


class Creases:
    """Sparse field of localised, tilted fabric folds along a tube."""

    def __init__(self, seed):
        self.r = random.Random(seed)
        self.k = []

    def add(self, n, s0, s1, amp, width, out_bias=0.7):
        r = self.r
        for _ in range(n):
            def rv():
                return Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))).normalized()
            self.k.append(dict(s=r.uniform(s0, s1),
                               a=amp * r.uniform(0.45, 1.0) * (1 if r.random() < out_bias else -1),
                               w=width * r.uniform(0.6, 1.5), d=rv(), q=rv(),
                               tilt=r.uniform(-0.035, 0.035), p=r.uniform(1.0, 3.0)))
        return self

    def __call__(self, s, rd):
        tot = 0.0
        for c in self.k:
            ds = s - c['s'] - c['tilt'] * rd.dot(c['q'])
            if abs(ds) > 3 * c['w']:
                continue
            cov = max(0.0, 0.35 + 0.65 * rd.dot(c['d'])) ** c['p']
            tot += c['a'] * gauss(ds, c['w']) * cov
        return tot


def swap_lr(n):
    if n.endswith('_l'):
        return n[:-2] + '_r'
    if n.endswith('_r'):
        return n[:-2] + '_l'
    return n


# ------------------------------------------------------------------ skeleton
J, PARENT, ROLLREF, TAIL = {}, {}, {}, {}


def joint(n, parent, p, ref, tail=None):
    J[n] = Vector(p)
    PARENT[n] = parent
    ROLLREF[n] = Vector(ref)
    TAIL[n] = Vector(tail) if tail is not None else None


joint('root', None, (0, 0, 0), (0, 0, 1), tail=(0, 0.25, 0))
joint('pelvis', 'root', (0, 0, 0.98), (1, 0, 0))
joint('spine', 'pelvis', (0, 0, 1.08), (1, 0, 0))
joint('chest', 'spine', (0, 0, 1.25), (1, 0, 0))
joint('neck', 'chest', (0, 0, 1.535), (1, 0, 0))
joint('head', 'neck', (0.012, 0, 1.625), (1, 0, 0), tail=(0.012, 0, 1.78))

# Left arm: relaxed reference pose, elbows gently bent, hands forward near a
# waist-height work surface, palms facing the body midline.
SHOULDER = V(-0.005, 0.236, 1.428)
ELBOW = V(0.018, 0.300, 1.142)
WRIST = V(0.212, 0.287, 0.985)
SCYE_A = V(0.03, 1.0, -0.30).normalized()          # shoulder bearing axis
D_HAND = V(0.70, -0.05, -0.71).normalized()         # wrist -> knuckles
PN = V(0, -1, 0)
PN = (PN - D_HAND * PN.dot(D_HAND)).normalized()    # palm normal (inward)
SV = PN.cross(D_HAND).normalized()                  # thumb (radial) side
if SV.z < 0:
    SV = -SV

joint('upperarm_l', 'chest', SHOULDER, (0, 1, 0))
joint('lowerarm_l', 'upperarm_l', ELBOW, (0, 1, 0))

FINGERS = [  # name, knuckle depth, side offset, spread, segment lengths, radius, curls
    ('index', 0.096, 0.031, 0.07, (0.042, 0.026, 0.022), 0.0105, (0.20, 0.30, 0.22)),
    ('middle', 0.101, 0.010, 0.015, (0.046, 0.029, 0.023), 0.0110, (0.24, 0.34, 0.24)),
    ('ring', 0.098, -0.011, -0.04, (0.043, 0.027, 0.022), 0.0104, (0.28, 0.38, 0.26)),
    ('pinky', 0.090, -0.030, -0.10, (0.034, 0.021, 0.019), 0.0093, (0.32, 0.42, 0.28)),
]
FINGER_PTS = {}
for fname, dk, sk, spread, lens, rad, curls in FINGERS:
    K = WRIST + D_HAND * dk + SV * sk + PN * 0.004
    d = (D_HAND + SV * spread).normalized()
    pts = [K]
    for L_, c in zip(lens, curls):
        d = rot_toward(d, PN, c)
        pts.append(pts[-1] + d * L_)
    FINGER_PTS[fname] = (pts, rad, -PN)
T0 = WRIST + D_HAND * 0.024 + SV * 0.034 + PN * 0.012
TQ = (PN * 0.7 - SV * 0.7).normalized()             # thumb curls toward palm
d = (D_HAND * 0.75 + SV * 0.45 + PN * 0.38).normalized()
pts = [T0]
for L_, c in zip((0.040, 0.032, 0.028), (0.0, 0.22, 0.25)):
    d = rot_toward(d, TQ, c)
    pts.append(pts[-1] + d * L_)
FINGER_PTS['thumb'] = (pts, 0.0125, -TQ)

joint('hand_l', 'lowerarm_l', WRIST, -PN, tail=FINGER_PTS['middle'][0][0])
for fname in ('thumb', 'index', 'middle', 'ring', 'pinky'):
    fp, _, dorsal = FINGER_PTS[fname]
    joint(fname + '_01_l', 'hand_l', fp[0], dorsal)
    joint(fname + '_02_l', fname + '_01_l', fp[1], dorsal)
    joint(fname + '_03_l', fname + '_02_l', fp[2], dorsal, tail=fp[3])

joint('thigh_l', 'pelvis', (0.0, 0.105, 0.93), (1, 0, 0))
joint('calf_l', 'thigh_l', (0.035, 0.115, 0.52), (1, 0, 0))
joint('foot_l', 'calf_l', (-0.005, 0.12, 0.105), (0, 0, 1))
joint('ball_l', 'foot_l', (0.145, 0.125, 0.035), (0, 0, 1), tail=(0.235, 0.125, 0.035))

CHILD = {'root': None, 'pelvis': 'spine', 'spine': 'chest', 'chest': 'neck', 'neck': 'head',
         'upperarm_l': 'lowerarm_l', 'lowerarm_l': 'hand_l', 'thigh_l': 'calf_l',
         'calf_l': 'foot_l', 'foot_l': 'ball_l'}
for fname in ('thumb', 'index', 'middle', 'ring', 'pinky'):
    CHILD[fname + '_01_l'] = fname + '_02_l'
    CHILD[fname + '_02_l'] = fname + '_03_l'
for n in list(J.keys()):
    if TAIL[n] is None:
        TAIL[n] = J[CHILD[n]].copy()
for n in [k for k in J.keys() if k.endswith('_l')]:
    m = swap_lr(n)
    p, r, t = J[n], ROLLREF[n], TAIL[n]
    J[m] = V(p.x, -p.y, p.z)
    ROLLREF[m] = V(r.x, -r.y, r.z)
    TAIL[m] = V(t.x, -t.y, t.z)
    PARENT[m] = swap_lr(PARENT[n])
BONES = list(J.keys())


# ------------------------------------------------------------------- builder
class Builder:
    def __init__(self, slots):
        self.P, self.W, self.F, self.FM, self.FUV = [], [], [], [], []
        self.parts = []
        self.slots = list(slots)
        self.cur = None

    def slot(self, name):
        if name not in self.slots:
            raise KeyError('unknown material slot ' + name)
        return self.slots.index(name)

    @contextmanager
    def part(self, name, mat, w, mirror=False):
        self.cur = dict(name=name, mat=mat, w=w, v0=len(self.P), f0=len(self.F))
        try:
            yield self
        finally:
            c = self.cur
            v1, f1 = len(self.P), len(self.F)
            self.parts.append((name + ('_L' if mirror else ''), c['f0'], f1))
            if mirror:
                self._mirror(name + '_R', c['v0'], v1, c['f0'], f1)
            self.cur = None

    def v(self, p, w=None):
        p = Vector(p)
        self.P.append(p)
        if w is None:
            w = self.cur['w']
            w = w(p) if callable(w) else ({w: 1.0} if isinstance(w, str) else dict(w))
        self.W.append(w)
        return len(self.P) - 1

    def f(self, idx, mat=None, uv=None):
        out, ouv = [], []
        for k, i in enumerate(idx):
            if out and out[-1] == i:
                continue
            out.append(i)
            ouv.append(uv[k] if uv else None)
        if len(out) > 1 and out[0] == out[-1]:
            out.pop()
            ouv.pop()
        if len(out) < 3 or len(set(out)) < len(out):
            return
        self.F.append(out)
        self.FM.append(self.slot(mat or self.cur['mat']))
        self.FUV.append(ouv if uv else None)

    def _mirror(self, name, v0, v1, f0, f1):
        off = len(self.P) - v0
        for i in range(v0, v1):
            p = self.P[i]
            self.P.append(V(p.x, -p.y, p.z))
            self.W.append({swap_lr(k): w for k, w in self.W[i].items()})
        nf0 = len(self.F)
        for j in range(f0, f1):
            self.F.append([i + off for i in reversed(self.F[j])])
            self.FM.append(self.FM[j])
            uv = self.FUV[j]
            self.FUV.append([(-a, b) for a, b in reversed(uv)] if uv else None)
        self.parts.append((name, nf0, len(self.F)))

    def clamp_z(self, v0, zmin):
        for i in range(v0, len(self.P)):
            if self.P[i].z < zmin:
                self.P[i].z = zmin


# ---------------------------------------------------------------- primitives
def loft(B, pts, rad, segs=24, up=(0, 0, 1), prof=None, exp=1.0, cap0=True, cap1=True,
         mat_fn=None, tip0=None, tip1=None):
    """Tube through ring centres. rad(i,s,t)->r or (rx along N, ry along B).
    prof(i,s,t,rd,th)->radius multiplier; th measured from N toward B."""
    T, N, Bn = frames(pts, up)
    L = cumlen(pts)
    tot = L[-1] or 1.0
    rings, radii = [], []
    for i, c in enumerate(pts):
        s = L[i]
        t = s / tot
        r = rad(i, s, t) if callable(rad) else rad
        rx, ry = r if isinstance(r, tuple) else (r, r)
        radii.append((rx, ry))
        ring = []
        for k in range(segs):
            th = 2 * math.pi * k / segs
            cs, sn = math.cos(th), math.sin(th)
            rd = N[i] * cs + Bn[i] * sn
            m = prof(i, s, t, rd, th) if prof else 1.0
            ring.append(B.v(c + (N[i] * (sgnpow(cs, exp) * rx) + Bn[i] * (sgnpow(sn, exp) * ry)) * m))
        rings.append(ring)
    circ = math.pi * (radii[0][0] + radii[0][1])
    for i in range(len(rings) - 1):
        for k in range(segs):
            k1 = (k + 1) % segs
            mat = None
            if mat_fn:
                th = 2 * math.pi * (k + 0.5) / segs
                rd = N[i] * math.cos(th) + Bn[i] * math.sin(th)
                sm = 0.5 * (L[i] + L[i + 1])
                mat = mat_fn(i, sm, sm / tot, rd, th)
            u0, u1 = circ * k / segs, circ * (k + 1) / segs
            B.f([rings[i][k], rings[i][k1], rings[i + 1][k1], rings[i + 1][k]], mat,
                [(u0, L[i]), (u1, L[i]), (u1, L[i + 1]), (u0, L[i + 1])])
    if cap0:
        c = B.v(tip0 if tip0 is not None else pts[0])
        for k in range(segs):
            B.f([c, rings[0][(k + 1) % segs], rings[0][k]])
    if cap1:
        c = B.v(tip1 if tip1 is not None else pts[-1])
        for k in range(segs):
            B.f([c, rings[-1][k], rings[-1][(k + 1) % segs]])
    return dict(rings=rings, T=T, N=N, B=Bn, L=L, pts=pts, radii=radii)


def tube(B, ctrl, r, segs=10, mat=None, step=0.004, smooth=True):
    pts = resample(spline(ctrl, step * 0.5), step) if smooth else resample([Vector(c) for c in ctrl], step)
    return loft(B, pts, r, segs, up=(0, 0, 1) if abs((pts[-1] - pts[0]).normalized().z) < 0.9 else (1, 0, 0),
                mat_fn=(lambda *a: mat) if mat else None)


def fn_tube(B, fn, us, nth, cap0=True, cap1=True, mat_fn=None):
    rings = [[B.v(fn(u, 2 * math.pi * k / nth)) for k in range(nth)] for u in us]
    for i in range(len(us) - 1):
        for k in range(nth):
            k1 = (k + 1) % nth
            mat = mat_fn(0.5 * (us[i] + us[i + 1]), 2 * math.pi * (k + 0.5) / nth) if mat_fn else None
            B.f([rings[i][k], rings[i][k1], rings[i + 1][k1], rings[i + 1][k]], mat)

    def centroid(r):
        c = Vector()
        for i in r:
            c += B.P[i]
        return c / len(r)
    if cap0:
        c = B.v(centroid(rings[0]))
        for k in range(nth):
            B.f([c, rings[0][(k + 1) % nth], rings[0][k]])
    if cap1:
        c = B.v(centroid(rings[-1]))
        for k in range(nth):
            B.f([c, rings[-1][k], rings[-1][(k + 1) % nth]])
    return rings


def sweep_frames(B, fr, prof, mat=None):
    """Closed profile swept along a closed list of (point, outward R, axis H)."""
    rows = [[B.v(p + R * dr + H * dh) for dr, dh in prof] for p, R, H in fr]
    n, m = len(rows), len(prof)
    for k in range(n):
        k1 = (k + 1) % n
        for j in range(m):
            j1 = (j + 1) % m
            B.f([rows[k][j], rows[k][j1], rows[k1][j1], rows[k1][j]], mat)


def ring_sweep(B, center, axis, rx, prof, n=48, ry=None, ref=None, mat=None):
    axis = Vector(axis).normalized()
    ry = ry or rx
    u = Vector(ref) if ref is not None else axis.orthogonal()
    u = (u - axis * u.dot(axis)).normalized()
    w = axis.cross(u)
    fr = []
    for k in range(n):
        th = 2 * math.pi * k / n
        c, s = math.cos(th), math.sin(th)
        fr.append((Vector(center) + u * (rx * c) + w * (ry * s), (u * (c / rx) + w * (s / ry)).normalized(), axis))
    sweep_frames(B, fr, prof, mat)


def path_sweep(B, pathfn, prof, n=72, mat=None):
    """pathfn(theta)->point on a closed horizontal-ish loop around +Z."""
    fr = []
    for k in range(n):
        th = 2 * math.pi * k / n
        p = pathfn(th)
        T = (pathfn(th + 1e-3) - pathfn(th - 1e-3)).normalized()
        R = T.cross(V(0, 0, 1)).normalized()
        fr.append((p, R, R.cross(T)))
    sweep_frames(B, fr, prof, mat)


def tube_closed(B, pts, r, segs=10, mat=None):
    n = len(pts)
    c = Vector()
    for p in pts:
        c += p
    c /= n
    fr = []
    for k in range(n):
        T = (pts[(k + 1) % n] - pts[k - 1]).normalized()
        R = pts[k] - c
        R = (R - T * R.dot(T)).normalized()
        fr.append((pts[k], R, T.cross(R)))
    prof = [(r * math.cos(2 * math.pi * j / segs), r * math.sin(2 * math.pi * j / segs)) for j in range(segs)]
    sweep_frames(B, fr, prof, mat)


def circle_prof(r, n=10):
    return [(r * math.cos(2 * math.pi * j / n), r * math.sin(2 * math.pi * j / n)) for j in range(n)]


def rrect(r0, r1, h0, h1, rad, n=3):
    rad = min(rad, (r1 - r0) / 2 * 0.98, (h1 - h0) / 2 * 0.98)
    pts = []
    for cx, cy, a0 in ((r1 - rad, h0 + rad, -90), (r1 - rad, h1 - rad, 0),
                       (r0 + rad, h1 - rad, 90), (r0 + rad, h0 + rad, 180)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    return pts


def revolve(B, center, axis, prof, segs=32, ref=None, closed=False, mat=None, rmod=None):
    """Surface of revolution. prof: (r, h) list; r==0 points become poles.
    Open profiles must start and end on the axis."""
    axis = Vector(axis).normalized()
    u = Vector(ref) if ref is not None else axis.orthogonal()
    u = (u - axis * u.dot(axis)).normalized()
    w = axis.cross(u)
    center = Vector(center)
    rows = []
    for r, h in prof:
        if r < 1e-7:
            rows.append([B.v(center + axis * h)] * segs)
        else:
            row = []
            for k in range(segs):
                th = 2 * math.pi * k / segs
                rr = r * (rmod(th) if rmod else 1.0)
                row.append(B.v(center + axis * h + (u * math.cos(th) + w * math.sin(th)) * rr))
            rows.append(row)
    nj = len(rows) if closed else len(rows) - 1
    for j in range(nj):
        j1 = (j + 1) % len(rows)
        for k in range(segs):
            k1 = (k + 1) % segs
            B.f([rows[j][k], rows[j][k1], rows[j1][k1], rows[j1][k]], mat)


def disc(B, center, axis, r, h, segs=24, mat=None, ref=None, bev=0.0):
    b = min(bev, r * 0.4, h * 0.4)
    prof = [(0, 0), (r - b, 0), (r, b), (r, h - b), (r - b, h), (0, h)] if b > 0 else [(0, 0), (r, 0), (r, h), (0, h)]
    revolve(B, center, axis, prof, segs, ref=ref, mat=mat)


def bbox(B, center, size, axes=None, bevel=0.004, segs=2, mat=None):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = V(v.co.x * size[0], v.co.y * size[1], v.co.z * size[2])
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.45),
                        segments=segs, profile=0.5, affect='EDGES', clamp_overlap=True)
    X, Y, Z = axes or (V(1, 0, 0), V(0, 1, 0), V(0, 0, 1))
    center = Vector(center)
    m = {v: B.v(center + X * v.co.x + Y * v.co.y + Z * v.co.z) for v in bm.verts}
    for fc in bm.faces:
        B.f([m[v] for v in fc.verts], mat)
    bm.free()


def prism(B, outline, z0, z1, ch, mat=None):
    P = [V(x, y, 0) for x, y in outline]
    n = len(P)
    area = sum(P[i].x * P[(i + 1) % n].y - P[(i + 1) % n].x * P[i].y for i in range(n))
    if area < 0:
        P.reverse()
    nrm = []
    for i in range(n):
        e1 = P[i] - P[i - 1]
        e2 = P[(i + 1) % n] - P[i]
        n1 = V(e1.y, -e1.x, 0).normalized() if e1.length > 1e-9 else Vector()
        n2 = V(e2.y, -e2.x, 0).normalized() if e2.length > 1e-9 else Vector()
        m = n1 + n2
        nrm.append(m.normalized() if m.length > 1e-9 else n1)
    rings = []
    for z, ins in ((z0, -ch), (z0 + ch, 0.0), (z1 - ch, 0.0), (z1, -ch)):
        rings.append([B.v(P[i] + nrm[i] * ins + V(0, 0, z)) for i in range(n)])
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            i1 = (i + 1) % n
            B.f([a[i], a[i1], b[i1], b[i]], mat)
    c = Vector()
    for p in P:
        c += p
    c /= n
    cb = B.v(c + V(0, 0, z0))
    ct = B.v(c + V(0, 0, z1))
    for i in range(n):
        i1 = (i + 1) % n
        B.f([cb, rings[0][i1], rings[0][i]], mat)
        B.f([ct, rings[-1][i], rings[-1][i1]], mat)


def thick_grid(B, fn, nu, nv, wrap_row=None, pole_top=False, mat_out=None, mat_in=None, mat_rim=None):
    """Closed thick shell over a (nu x nv) parameter patch. fn(i,j,layer) with
    layer 0 = outer, 1 = inner. wrap_row(j): column nu shares column 0."""
    idx = [[[None] * (nu + 1) for _ in range(nv + 1)] for _ in range(2)]
    for L in (0, 1):
        for j in range(nv + 1):
            if pole_top and j == nv:
                vi = B.v(fn(0, j, L))
                idx[L][j] = [vi] * (nu + 1)
                continue
            for i in range(nu + 1):
                if wrap_row and wrap_row(j) and i == nu:
                    idx[L][j][i] = idx[L][j][0]
                else:
                    idx[L][j][i] = B.v(fn(i, j, L))
    o, n_ = idx
    for j in range(nv):
        for i in range(nu):
            B.f([o[j][i], o[j][i + 1], o[j + 1][i + 1], o[j + 1][i]], mat_out)
            B.f([n_[j][i], n_[j + 1][i], n_[j + 1][i + 1], n_[j][i + 1]], mat_in or mat_out)
    for i in range(nu):
        B.f([o[0][i + 1], o[0][i], n_[0][i], n_[0][i + 1]], mat_rim or mat_out)
        if not pole_top:
            B.f([o[nv][i], o[nv][i + 1], n_[nv][i + 1], n_[nv][i]], mat_rim or mat_out)
    for j in range(nv):
        if wrap_row and wrap_row(j) and wrap_row(j + 1):
            continue
        B.f([o[j][0], o[j + 1][0], n_[j + 1][0], n_[j][0]], mat_rim or mat_out)
        B.f([o[j + 1][nu], o[j][nu], n_[j][nu], n_[j + 1][nu]], mat_rim or mat_out)


# ------------------------------------------------------------------- weights
def make_chain(segs, joints):
    """segs: [(bone, a, b)]; joints: [(point, normal|None, blend)] between
    consecutive segs. Returns p -> {bone: w} with smooth joint blends."""
    js = []
    for k, (Jp, n, bw) in enumerate(joints):
        if n is None:
            d0 = (segs[k][2] - segs[k][1]).normalized()
            d1 = (segs[k + 1][2] - segs[k + 1][1]).normalized()
            n = d0 + d1
            n = n.normalized() if n.length > 1e-6 else d1
        js.append((Vector(Jp), Vector(n).normalized(), bw))

    def fn(p):
        S = [1.0]
        for Jp, n, bw in js:
            S.append(min(S[-1], smoothstep(-bw, bw, (p - Jp).dot(n))))
        S.append(0.0)
        w = {}
        for k, (b, _, _) in enumerate(segs):
            val = S[k] - S[k + 1]
            if val > 1e-4:
                w[b] = w.get(b, 0.0) + val
        return w
    return fn


def torso_w(p):
    c = smoothstep(1.11, 1.19, p.z)
    pel = 1 - smoothstep(0.99, 1.07, p.z)
    return {'pelvis': pel, 'spine': max(0.0, 1 - c - pel), 'chest': c}


def arm_chain(side='l'):
    j = lambda n: J[n + '_' + side]
    a = SCYE_A if side == 'l' else V(SCYE_A.x, -SCYE_A.y, SCYE_A.z)
    S, E, W = j('upperarm'), j('lowerarm'), j('hand')
    return make_chain([('chest', S - a * 0.1, S), ('upperarm_' + side, S, E),
                       ('lowerarm_' + side, E, W), ('hand_' + side, W, j('middle_01'))],
                      [(S + a * 0.034, a, 0.026), (E, None, 0.055), (W, None, 0.022)])


def leg_chain(side='l'):
    j = lambda n: J[n + '_' + side]
    T_, C_, F_ = j('thigh'), j('calf'), j('foot')
    return make_chain([('pelvis', T_ + V(0, 0, 0.2), T_), ('thigh_' + side, T_, C_), ('calf_' + side, C_, F_)],
                      [(T_, None, 0.06), (C_, None, 0.05)])


def finger_chain(fname, side='l'):
    j = lambda n: J['%s_%s_%s' % (fname, n, side)]
    K, J1, J2 = j('01'), j('02'), j('03')
    tip = TAIL['%s_03_%s' % (fname, side)]
    hb = 'hand_' + side
    d0 = (J1 - K).normalized()
    return make_chain([(hb, K - d0 * 0.06, K), ('%s_01_%s' % (fname, side), K, J1),
                       ('%s_02_%s' % (fname, side), J1, J2), ('%s_03_%s' % (fname, side), J2, tip)],
                      [(K, None, 0.009), (J1, None, 0.006), (J2, None, 0.005)])


ARM_W = arm_chain('l')
LEG_W = {'l': leg_chain('l'), 'r': leg_chain('r')}


def brief_w(p):
    t = torso_w(p)
    f = smoothstep(0.985, 0.86, p.z)
    if f <= 0:
        return t
    wl = smoothstep(-0.04, 0.04, p.y)
    lw = {}
    for side, k in (('l', wl), ('r', 1 - wl)):
        if k > 0:
            for b, w in LEG_W[side](p).items():
                lw[b] = lw.get(b, 0) + w * k
    out = {b: w * (1 - f) for b, w in t.items()}
    for b, w in lw.items():
        out[b] = out.get(b, 0) + w * f
    return out


def boot_w(p):
    A = J['foot_l']
    xg = J['ball_l'].x - 0.02
    c = smoothstep(A.z, A.z + 0.075, p.z)
    b = smoothstep(xg - 0.012, xg + 0.012, p.x) * (1 - c)
    return {'calf_l': c, 'foot_l': max(0.0, 1 - c - b), 'ball_l': b}


# ----------------------------------------------------------------- materials
# Linear base colour (not sRGB), roughness, metallic, opacity.
MATS = {
    'Fabric_FieldWeb': dict(c=(.18,.143,.105),r=.91,m=0.,kind='fabric',note='Woven load straps and lower buckle tails'),
    'Filter_Fibre': dict(c=(.44,.346,.213),r=.94,m=0.,kind='fabric',note='Pleats behind the removable dust filter grille'),
    'Fabric_OxideCanvas': dict(c=(.42,.119,.040),r=.78,m=0.,kind='fabric',note='Abrasion-resistant woven safety facing'),
    'Instrument_Ivory': dict(c=(.73,.80,.67),r=.48,m=.08,kind='polymer',note='Photoluminescent pressure scale'),
    'Cord_Shadow': dict(c=(.135,.123,.102),r=.91,m=0.,kind='fabric',note='High tenacity braided edge binding'),
    'Fabric_SuitOuter':          dict(c=(0.54, 0.50, 0.418), r=0.88, m=0.0, kind='fabric',
                                      note='Ortho-fabric style TMG outer layer; fine twill weave normal'),
    'Fabric_Convolute':          dict(c=(0.29, 0.28, 0.235), r=0.90, m=0.0, kind='fabric',
                                      note='Elbow/knee/ankle convolute gores and waist bellows; denser weave'),
    'Fabric_GloveShell':         dict(c=(0.49, 0.46, 0.395), r=0.85, m=0.0, kind='fabric',
                                      note='Glove TMG; finer weave than suit for first-person close-up'),
    'Fabric_Worn':               dict(c=(0.46, 0.42, 0.36), r=0.95, m=0.0, kind='fabric',
                                      note='Regolith-scuffed contact points only: knees, toe flex, fingertips'),
    'Fabric_Webbing':            dict(c=(0.057, 0.072, 0.074), r=0.85, m=0.0, kind='fabric',
                                      note='Belt, straps, pouches, handles; coarse ribbed webbing normal'),
    'Fabric_PackCover':          dict(c=(0.345, 0.325, 0.253), r=0.86, m=0.0, kind='fabric',
                                      note='Backpack TMG cover'),
    'Hard_ShellWhite':           dict(c=(0.58, 0.59, 0.55), r=0.32, m=0.0, kind='hard',
                                      note='Helmet shroud, display module, lamp housings, heel counters'),
    'Visor_GoldSun':             dict(c=(.46, .286, .10), r=.085, m=.08, a=.14, kind='glass',
                                      note='Neutral-density amber sun filter'),
    'Operator_Complexion':       dict(c=(.44, .28, .205), r=.53, m=0., kind='skin',
                                      note='Orthographic facial albedo and communications cap'),
    'Visor_ClearBubble':         dict(c=(0.90, 0.92, 0.94), r=0.03, m=0.0, a=0.15, kind='glass',
                                      note='Clear pressure bubble; translucent'),
    'Helmet_InteriorLiner':      dict(c=(0.030, 0.030, 0.032), r=0.70, m=0.0, kind='fabric',
                                      note='Dark interior seen below the visor'),
    'Hardware_AnodizedAluminum': dict(c=(0.62, 0.63, 0.64), r=0.28, m=1.0, kind='metal',
                                      note='Securing rings, bearings, brackets, fittings'),
    'Hardware_DarkPolymer':      dict(c=(0.035, 0.036, 0.040), r=0.45, m=0.0, kind='hard',
                                      note='Knobs, seals, gaskets, guards'),
    'Hardware_ServiceOchre':     dict(c=(0.48, 0.28, 0.05), r=0.50, m=0.0, kind='hard',
                                      note='Restrained service accents: locks, quick-disconnect collars, purge cap'),
    'Rubber_GripPad':            dict(c=(0.050, 0.050, 0.050), r=0.78, m=0.0, kind='rubber',
                                      note='Glove palm and fingertip grip'),
    'Rubber_BootSole':           dict(c=(0.035, 0.033, 0.030), r=0.92, m=0.0, kind='rubber',
                                      note='Boot midsole, lugs, toe bumper'),
    'Hose_BraidedSleeve':        dict(c=(0.42, 0.43, 0.44), r=0.62, m=0.0, kind='fabric',
                                      note='Corrugated pack-to-display hoses'),
    'Lamp_Lens':                 dict(c=(0.85, 0.86, 0.82), r=0.05, m=0.0, kind='glass',
                                      note='Helmet lamp lenses (emissive at runtime if desired)'),
    'Display_DarkGlass':         dict(c=(0.010, 0.012, 0.015), r=0.08, m=0.0, kind='glass',
                                      note='Blank display window and camera lens'),
}


# -------------------------------------------------------------------- torso
HUT_TAB = [  # z, half-width Y, front depth, back depth, centre x, superellipse exponent
    (1.095, 0.198, 0.128, 0.148, -0.006, 2.4),
    (1.150, 0.210, 0.140, 0.156, -0.006, 2.5),
    (1.240, 0.224, 0.153, 0.161, -0.006, 2.7),
    (1.330, 0.232, 0.156, 0.163, -0.008, 2.8),
    (1.410, 0.236, 0.146, 0.162, -0.010, 2.8),
    (1.470, 0.234, 0.132, 0.156, -0.012, 2.7),
    (1.505, 0.222, 0.122, 0.146, -0.012, 2.5),
    (1.528, 0.192, 0.118, 0.134, -0.010, 2.3),
    (1.542, 0.150, 0.122, 0.124, -0.004, 2.0),
    (1.548, 0.128, 0.120, 0.120, 0.000, 2.0),
]
BRIEF_TAB = [
    (0.805, 0.085, 0.080, 0.090, -0.008, 2.0),
    (0.835, 0.150, 0.110, 0.125, -0.010, 2.2),
    (0.880, 0.188, 0.128, 0.146, -0.012, 2.3),
    (0.940, 0.197, 0.134, 0.150, -0.012, 2.3),
    (1.000, 0.190, 0.130, 0.146, -0.010, 2.2),
    (1.060, 0.186, 0.126, 0.142, -0.008, 2.2),
    (1.125, 0.192, 0.128, 0.146, -0.006, 2.3),
]


def sec_pt(tab, z, th, off=0.0):
    col = lambda k: ctab([(r[0], r[k]) for r in tab], z)
    hy, xf, xb, cx, e = col(1), col(2), col(3), col(4), col(5)
    c, s = math.cos(th), math.sin(th)
    X = xf if c >= 0 else xb
    pe = 2.0 / e
    return V(cx + (X + off) * sgnpow(c, pe), (hy + off) * sgnpow(s, pe), z)


hut_pt = lambda z, th, off=0.0: sec_pt(HUT_TAB, z, th, off)
brief_pt = lambda z, th, off=0.0: sec_pt(BRIEF_TAB, z, th, off)


def surface_line(fn, samples, off):
    return [fn(z, th, off) for z, th in samples]


def build_pressure_liner(B):
    """One flexible skin from the boot and glove interiors to the helmet seal."""
    from mathutils.bvhtree import BVHTree

    fabric = 'Fabric_Convolute'
    seals = Builder([fabric])
    bindings = []

    def section(name, rings, weight, up):
        pts = [Vector(p) for p, radius in rings]
        before = len(seals.F)
        with seals.part(name, fabric, weight):
            loft(seals, pts, lambda i, s, t: rings[i][1], 24, up=up)
        bindings.append((BVHTree.FromPolygons(seals.P, seals.F[before:]), weight))

    def torso_skin(p):
        if p.z < 1.50:
            return brief_w(p)
        collar = smoothstep(1.505, 1.557, p.z)
        helmet = smoothstep(1.552, 1.59, p.z)
        return {'chest': 1.-collar, 'neck': collar*(1.-helmet), 'head': collar*helmet}

    trunk = [(.820,.083,.093), (.873,.122,.155), (.958,.127,.175), (1.08,.120,.171),
             (1.20,.131,.196), (1.36,.140,.206), (1.444,.132,.212), (1.50,.116,.192),
             (1.534,.111,.122), (1.568,.115,.115), (1.574,.093,.093),
             (1.580,.049,.051)]
    section('Body', [((-.005 if z < 1.53 else .005, 0., z), (d,w)) for z,d,w in trunk],
            torso_skin, (1,0,0))
    for side, sign in (('l',1.),('r',-1.)):
        def reflect(p):
            return V(p.x, p.y*sign, p.z)
        sleeve = [(SHOULDER-SCYE_A*.125,.071), (SHOULDER,.076),
                  (SHOULDER+SCYE_A*.031,.070), (SHOULDER.lerp(ELBOW,.55)+SCYE_A*.016,.061),
                  (ELBOW,.056), (ELBOW.lerp(WRIST,.52),.050), (WRIST,.049),
                  (WRIST+D_HAND*.035,.033), (WRIST+D_HAND*.079,.019)]
        section('Sleeve_'+side, [(reflect(p),r) for p,r in sleeve], arm_chain(side), (1,0,0))
        hip, knee, ankle = (J[b+'_l'] for b in ('thigh','calf','foot'))
        leg = [(hip+V(0,0,.047),.078), (hip,.085), (hip.lerp(knee,.52),.072),
               (knee,.064), (knee.lerp(ankle,.48),.055), (ankle+V(0,0,.065),.049),
               (ankle,.048), (ankle+V(.043,0,-.043),.033), (ankle+V(.133,0,-.058),.023)]
        def leg_skin(p, side=side):
            if p.z > .181:
                return LEG_W[side](p)
            w = boot_w(V(p.x, abs(p.y), p.z))
            return w if side == 'l' else {swap_lr(b): v for b,v in w.items()}
        section('Leg_'+side, [(reflect(p),r) for p,r in leg], leg_skin, (1,0,0))

    mesh = bpy.data.meshes.new('LinerVolumes')
    mesh.from_pydata(seals.P, [], seals.F)
    # Cap winding varies between the primitive builders. Orient every closed volume
    # outwards before taking their union so the armpits and crotch have no inner caps.
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    volume = bpy.data.objects.new('LinerVolumes', mesh)
    bpy.context.collection.objects.link(volume)
    bpy.context.view_layer.objects.active = volume
    volume.select_set(True)
    mesh.remesh_voxel_size = .006
    bpy.ops.object.voxel_remesh()
    reduce = volume.modifiers.new('Dress liner', 'DECIMATE')
    reduce.ratio = .26
    bpy.ops.object.modifier_apply(modifier=reduce.name)

    bm = bmesh.new()
    bm.from_mesh(volume.data)
    assert all(e.is_manifold and e.is_contiguous for e in bm.edges), 'Open liner seam'
    bm.verts.ensure_lookup_table()
    stack = [bm.verts[0]]
    visited = set(stack)
    while stack:
        vertex = stack.pop()
        for edge in vertex.link_edges:
            nxt = edge.other_vert(vertex)
            if nxt not in visited:
                visited.add(nxt)
                stack.append(nxt)
    assert len(visited) == len(bm.verts), 'Disconnected liner shell'
    bm.free()
    with B.part('ContinuousPressureLiner', fabric, torso_skin):
        first = len(B.P)
        for vertex in volume.data.vertices:
            p = vertex.co
            distances = [(tree.find_nearest(p)[3], fn) for tree,fn in bindings]
            nearest = min(d for d,fn in distances)
            weights = {}
            for d,fn in distances:
                influence = 1.-smoothstep(0., .028, d-nearest)
                if influence > 0.:
                    for bone, w in fn(p).items():
                        weights[bone] = weights.get(bone,0.) + influence*w
            total = sum(weights.values())
            B.v(p, {b:w/total for b,w in weights.items() if w>0.})
        for face in volume.data.polygons:
            B.f([first+i for i in face.vertices])
        log('pressure liner: one closed, consistently wound shell;', len(volume.data.polygons), 'faces')
    result_mesh = volume.data
    bpy.data.objects.remove(volume, do_unlink=True)
    bpy.data.meshes.remove(result_mesh)


def build_torso(B):
    zs = [1.095 + (1.548 - 1.095) * (1 - (1 - k / 60) ** 1.35) for k in range(61)]
    with B.part('HardUpperTorso', 'Fabric_SuitOuter', 'chest'):
        fn_tube(B, lambda z, th: hut_pt(z, th), zs, 88)
    # tailoring seams over the fabric-covered hard torso
    with B.part('HUT_YokeSeams', 'Fabric_SuitOuter', 'chest', mirror=True):
        for a0, a1 in ((0.30, 1.22), (math.pi - 0.34, math.pi - 1.26)):
            smp = [(lerp(1.540, 1.395, smoothstep(0, 1, k / 30)), lerp(a0, a1, k / 30)) for k in range(31)]
            tube(B, surface_line(hut_pt, smp, 0.0025), 0.0028)
        smp = [(lerp(1.115, 1.335, k / 20), math.pi / 2) for k in range(21)]
        tube(B, surface_line(hut_pt, smp, 0.0025), 0.0028)
    with B.part('HUT_ChestSeam', 'Fabric_SuitOuter', 'chest'):
        tube(B, surface_line(hut_pt, [(1.175, lerp(-1.3, 1.3, k / 40)) for k in range(41)], 0.0025), 0.0028)
        tube(B, surface_line(hut_pt, [(1.20, math.pi + lerp(-1.1, 1.1, k / 30)) for k in range(31)], 0.0025), 0.0028)

    # lower torso assembly (brief) with soft folds
    cr = Creases(5).add(26, 0.83, 1.12, 0.0055, 0.011).add(10, 0.84, 0.90, 0.006, 0.008)

    def bfn(z, th):
        rd = V(math.cos(th), math.sin(th), 0)
        off = cr(z, rd) + 0.0015 * noise.noise(V(z * 18, rd.x * 2, rd.y * 2))
        # The leg gussets gather diagonally below the load belt.
        off += .0055 * gauss(z-.914,.047) * rd.y**2
        off += .0032 * gauss(z-.875,.062)*math.sin(102.*z + 5.*rd.x + 3.*rd.y)
        off -= .0038 * gauss(z-.962,.015)
        return brief_pt(z, th, off)
    zs = [lerp(1.125, 0.805, k / 52) for k in range(53)]
    with B.part('LowerTorsoBrief', 'Fabric_SuitOuter', brief_w):
        fn_tube(B, bfn, zs, 80)
    with B.part('BriefSeams', 'Fabric_SuitOuter', brief_w):
        for th in (0.0, math.pi):
            tube(B, surface_line(brief_pt, [(lerp(1.03, 0.83, k / 24), th) for k in range(25)], 0.0045), 0.0028)

    # body seal closure ring between hard torso and brief
    with B.part('BodySealClosure', 'Hardware_AnodizedAluminum', 'chest'):
        path_sweep(B, lambda th: sec_pt([(1.103, 0.204, 0.134, 0.154, -0.006, 2.4), (1.2, 0.204, 0.134, 0.154, -0.006, 2.4)], 1.103, th),
                   rrect(-0.004, 0.010, -0.011, 0.011, 0.003), 96)
        for k in range(8):
            th = 2 * math.pi * (k + 0.5) / 8
            p = hut_pt(1.103, th, 0.016)
            R = V(math.cos(th), math.sin(th), 0)
            bbox(B, p, (0.010, 0.026, 0.016), axes_from(R, V(0, 0, 1)), 0.002)
    with B.part('BodySealLock', 'Hardware_ServiceOchre', 'chest'):
        p = hut_pt(1.103, 0.42, 0.020)
        bbox(B, p, (0.010, 0.034, 0.012), axes_from(V(math.cos(0.42), math.sin(0.42), 0), V(0, 0, 1)), 0.003)

    # waist bearing with convolute bellows either side
    with B.part('WaistBearing', 'Hardware_AnodizedAluminum', 'spine'):
        path_sweep(B, lambda th: brief_pt(1.052, th, 0.004), rrect(-0.003, 0.008, -0.007, 0.007, 0.002), 96)
    with B.part('WaistBellows', 'Fabric_Convolute', torso_w):
        for z in (1.077, 1.030, 1.090):
            path_sweep(B, lambda th, z=z: brief_pt(z, th, 0.0), circle_prof(0.0065, 10), 96)

    # neck: hard torso ring, seal gasket, helmet ring
    with B.part('NeckRingTorso', 'Hardware_AnodizedAluminum', 'chest'):
        ring_sweep(B, V(0, 0, 1.545), V(0, 0, 1), 0.123, rrect(-0.011, 0.009, -0.014, 0.014, 0.003), 80, ref=V(1, 0, 0))
        for k in range(6):
            th = 2 * math.pi * (k + 0.25) / 6
            R = V(math.cos(th), math.sin(th), 0)
            bbox(B, V(0, 0, 1.545) + R * 0.134, (0.008, 0.022, 0.020), axes_from(R, V(0, 0, 1)), 0.002)
    with B.part('NeckLatch', 'Hardware_ServiceOchre', 'chest'):
        th = -0.55
        R = V(math.cos(th), math.sin(th), 0)
        bbox(B, V(0, 0, 1.540) + R * 0.138, (0.012, 0.030, 0.014), axes_from(R, V(0, 0, 1)), 0.003)
    with B.part('NeckSeal', 'Hardware_DarkPolymer', 'neck'):
        ring_sweep(B, V(0.004, 0, 1.562), V(0, 0, 1), 0.122, circle_prof(0.0042, 10), 80)
    with B.part('NeckRingHelmet', 'Hardware_AnodizedAluminum', 'head'):
        ring_sweep(B, V(0.006, 0, 1.574), V(0, 0, 1), 0.119, rrect(-0.010, 0.008, -0.010, 0.010, 0.003), 80, ref=V(1, 0, 0))


# ------------------------------------------------------------------- helmet
HC = V(0.012, 0, 1.69)
V_SB, VC, VTOP = -0.91, 0.05, 0.55
VTOPV = VTOP + 0.08


def helm(az, v, R, sx=1.06):
    if v >= 0:
        a = v * math.pi / 2
        rho, z = R * math.cos(a), R * math.sin(a)
    else:
        t = -v
        rho, z = R - 0.034 * t * t, -0.13 * t
    return HC + V(rho * math.cos(az) * sx, rho * math.sin(az), z)


def shell_w(v):
    if v <= VC:
        return lerp(0.92, 1.10, smoothstep(V_SB, VC, v))
    if v >= VTOP - 1e-9:
        return 0.0
    x = (v - VC) / (VTOP - VC)
    return 1.10 * math.sqrt(max(0.0, 1 - x * x))


def vis_w(v):
    if v <= VC:
        return lerp(1.02, 1.20, smoothstep(V_SB, VC, v))
    if v >= VTOPV - 1e-9:
        return 0.0
    x = (v - VC) / (VTOPV - VC)
    return 1.20 * math.sqrt(max(0.0, 1 - x * x))


def operator_head(B):
    import numpy as np
    if OUT not in sys.path:
        sys.path.insert(0, OUT)
    from OperatorHead import NECK_ROWS, ROW_MIN, ROW_MAX, neck_surface, surface
    # Concentrate the mesh density on the eyelids, nostrils and vermilion.
    angles = np.r_[np.linspace(-np.pi, -np.pi/2, 20, endpoint=False),
              np.linspace(-np.pi/2, np.pi/2, 144, endpoint=False),
              np.linspace(np.pi/2, np.pi, 20, endpoint=False)]
    def add_surface(name, angles, rows, profile, weights):
        x,y,z = profile(angles[None,:], rows[:,None])
        u = np.r_[(angles+np.pi)/(2*np.pi), 1.]
        with B.part(name, 'Operator_Complexion', weights):
            rings = [[B.v(V(x[j,i],y[j,i],z[j,0])) for i in range(len(angles))] for j in range(len(rows))]
            for j in range(len(rings)-1):
                top,bottom = 1.-rows[j]/512.,1.-rows[j+1]/512.
                for i in range(len(angles)):
                    k=(i+1)%len(angles)
                    B.f([rings[j][i],rings[j][k],rings[j+1][k],rings[j+1][i]],
                        uv=[(u[i],top),(u[i+1],top),(u[i+1],bottom),(u[i],bottom)])
            for j in (0,len(rings)-1):
                ix = list(range(len(angles)))
                if j: ix.reverse()
                centre = sum((B.P[rings[j][i]] for i in ix),Vector())/len(ix)
                pole = B.v(centre)
                for a,b in zip(ix,ix[1:]+ix[:1]):
                    B.f([pole,rings[j][a],rings[j][b]],'Helmet_InteriorLiner')

    def neck_weights(point):
        follow_head=smoothstep(1.550,1.611,point.z)
        return {'neck':1.-follow_head, 'head':follow_head}

    add_surface('OperatorHeadAndCap', angles, np.linspace(ROW_MIN,ROW_MAX,145), surface, 'head')
    add_surface('OperatorNeck', np.linspace(-np.pi,np.pi,64,endpoint=False),
                np.linspace(NECK_ROWS[0],NECK_ROWS[-1],28), neck_surface, neck_weights)


def build_helmet(B):
    nu = 80
    rA = [lerp(V_SB, VC, k / 13) for k in range(14)]
    rB = [VC + (VTOP - VC) * math.sin(0.5 * math.pi * k / 14) for k in range(1, 15)]
    rB[-1] = VTOP
    rC = [lerp(VTOP, 1.0, k / 11) for k in range(1, 12)]
    rows = rA + rB + rC

    def sfn(i, j, L):
        v = rows[j]
        w = shell_w(v)
        return helm(w + (2 * math.pi - 2 * w) * i / nu, v, 0.150 if L == 0 else 0.143)
    with B.part('HelmetShroud', 'Hard_ShellWhite', 'head'):
        thick_grid(B, sfn, nu, len(rows) - 1, pole_top=True,
                   wrap_row=lambda j: j == len(rows) - 1 or shell_w(rows[j]) < 1e-9)
    # rolled seal bead around the visor opening
    with B.part('ShroudSeal', 'Hardware_DarkPolymer', 'head'):
        side = [helm(shell_w(v), v, 0.1465) for v in rA + rB]
        other = [helm(-shell_w(v), v, 0.1465) for v in reversed(rA + rB[:-1])]
        pts = resample(side + other, 0.004)
        loft(B, pts, 0.0045, 12, up=V(1, 0, 0))
        # Dark inset under the outer rolled seal. Follow the cutout instead
        # of adding another translucent face across the pilot's sight line.
        inner = [HC+(p-HC)*.957 for p in pts]
        loft(B, inner, .0043, 10, up=V(1,0,0))
    with B.part('HelmetShellLip', 'Hardware_AnodizedAluminum', 'head'):
        edge = [HC+(p-HC)*1.026 for p in pts]
        loft(B, edge, .0017, 8, up=V(1,0,0))
    with B.part('ShroudBottomBead', 'Hardware_DarkPolymer', 'head'):
        w0 = shell_w(V_SB)
        pts = [helm(w0 + (2 * math.pi - 2 * w0) * k / 60, V_SB, 0.1465) for k in range(61)]
        loft(B, pts, 0.0040, 10, up=V(0, 0, 1))

    vA = [lerp(V_SB-.03, VC, k / 17) for k in range(18)]
    vB = [VC + (VTOPV - VC) * math.sin(0.5 * math.pi * k / 13) for k in range(1, 14)]
    vB[-1] = VTOPV
    vrows = vA + vB
    nuv = 48

    def vfn(i, j, L):
        v = vrows[j]
        w = vis_w(v)
        return helm(-w + 2 * w * i / nuv, v, 0.1405 if L == 0 else 0.1375)
    with B.part('SunVisor', 'Visor_GoldSun', 'head'):
        thick_grid(B, vfn, nuv, len(vrows) - 1, pole_top=True, mat_rim='Hardware_DarkPolymer')

    brow = [lerp(-1.0, 0.85, k / 26) for k in range(27)]
    WB = 1.55

    def bfn(i, j, L):
        return helm(-WB + 2 * WB * i / 56, brow[j], 0.135 if L == 0 else 0.1315)
    with B.part('PressureBubble', 'Visor_ClearBubble', 'head'):
        thick_grid(B, bfn, 56, len(brow) - 1)
    operator_head(B)

    # The visor lever rides on the starboard hinge. Its pivot and grip share
    # a solid mounting face beside the helmet aperture.
    with B.part('VisorPullTab', 'Hardware_ServiceOchre', 'head'):
        p = helm(-1.62, .04, .150)
        radial = V(p.x-HC.x,p.y-HC.y,0).normalized()
        axes = axes_from(radial,V(.48,0,-.88))
        pin = p+radial*.008
        bbox(B, pin+axes[2]*.012, (.006,.010,.030), axes, .002)
        bbox(B, pin+axes[2]*.024+radial*.001, (.008,.015,.009), axes, .002)
    with B.part('VisorSideTab', 'Hardware_DarkPolymer', 'head', mirror=True):
        p = helm(1.10, -.84, .150)
        R = V(p.x - HC.x, p.y - HC.y, 0).normalized()
        bbox(B, p + R * 0.003, (0.007, 0.018, 0.011), axes_from(R, V(0, 0, 1)), 0.003)
    with B.part('VisorPivot', 'Hardware_AnodizedAluminum', 'head', mirror=True):
        p = helm(1.62, 0.04, 0.150)
        R = V(p.x - HC.x, p.y - HC.y, 0).normalized()
        revolve(B, p - R * 0.002, R, [(0, 0), (0.017, 0), (0.017, 0.004), (0.014, 0.0068), (0, 0.0072)], 28)
        disc(B, p + R * 0.005, R, 0.006, 0.003, 16, mat='Hardware_DarkPolymer', bev=0.001)

    # helmet lamp assemblies
    with B.part('HelmetLamp', 'Hard_ShellWhite', 'head', mirror=True):
        P0 = helm(1.80, 0.30, 0.150)
        out = V(P0.x - HC.x, P0.y - HC.y, 0).normalized()
        hc = P0 + out * 0.030 + V(0.014, 0, 0)
        X, Y, Z = axes_from(V(1, 0, -0.05), V(0, 0, 1))
        bbox(B, hc, (0.115, 0.040, 0.052), (X, Y, Z), 0.009, 3)
        for k in range(5):
            bbox(B, hc + Z * 0.028 + X * (-0.040 + k * 0.016), (0.004, 0.030, 0.008), (X, Y, Z), 0.0012)
        for dz in (0.0125, -0.0125):
            c = hc + X * 0.0565 + Z * dz
            revolve(B, c, X, rrect(0.0080, 0.0135, -0.002, 0.004, 0.0012), 24, closed=True,
                    mat='Hardware_AnodizedAluminum')
            revolve(B, c + X * 0.0005, X, [(0, -0.001), (0.0105, -0.001), (0.0105, 0.001), (0.008, 0.003),
                                          (0.0045, 0.0042), (0, 0.0045)], 24, mat='Lamp_Lens')
        for dx in (-0.032, 0.030):
            a = hc - out * 0.020 + X * dx
            b = P0 + X * dx - out * 0.004
            mid = (a + b) * 0.5
            bbox(B, mid, ((a - b).length + 0.004, 0.012, 0.016), axes_from(out, V(0, 0, 1)), 0.002,
                 mat='Hardware_AnodizedAluminum')
    with B.part('HelmetCamera', 'Hard_ShellWhite', 'head'):
        P0 = helm(-1.80, 0.30, 0.150)
        out = V(P0.x - HC.x, P0.y - HC.y, 0).normalized()
        hc = P0 + out * 0.030 + V(0.014, 0, 0)
        X, Y, Z = axes_from(V(1, 0, -0.05), V(0, 0, 1))
        cc = hc - Z * 0.040 + X * 0.005
        bbox(B, cc, (0.055, 0.030, 0.028), (X, Y, Z), 0.006, 2)
        revolve(B, cc + X * 0.0270, X, rrect(0.004, 0.0105, 0.0, 0.007, 0.0015), 24, closed=True,
                mat='Hardware_DarkPolymer')
        disc(B, cc + X * 0.0275, X, 0.0062, 0.004, 20, mat='Display_DarkGlass', bev=0.001)


# ------------------------------------------------- backpack, display module
PC = V(-0.30, 0, 1.30)
DCM_C = V(0.205, 0, 1.30)
_a = 0.26
DX, DY, DZ = V(math.cos(_a), 0, math.sin(_a)), V(0, 1, 0), V(-math.sin(_a), 0, math.cos(_a))


def dcm(lx, ly, lz):
    return DCM_C + DX * lx + DY * ly + DZ * lz


def knurl(n, a):
    return lambda th: 1.0 + a * max(0.0, math.cos(n * th)) ** 2


def build_pack(B):
    with B.part('LifeSupportPack', 'Fabric_PackCover', 'chest'):
        bbox(B, PC, (0.23, 0.48, 0.54), None, 0.045, 4)
        bbox(B, V(-0.29, 0, 0.995), (0.20, 0.42, 0.075), None, 0.024, 3)       # secondary O2 module
    with B.part('PackSeams', 'Fabric_PackCover', 'chest'):
        xb = PC.x - 0.115 - 0.0015
        for y in (-0.12, 0.12):
            tube(B, [V(xb, y, 1.07), V(xb, y, 1.53)], 0.003, smooth=False)
        tube(B, [V(xb, -0.20, 1.19), V(xb, 0.20, 1.19)], 0.003, smooth=False)
        tube(B, [V(xb, -0.20, 1.44), V(xb, 0.20, 1.44)], 0.003, smooth=False)
    with B.part('PackHandle', 'Fabric_Webbing', 'chest', mirror=True):
        tube(B, [V(-0.212, 0.15, 1.562), V(-0.218, 0.15, 1.600), V(-0.300, 0.15, 1.606),
                 V(-0.382, 0.15, 1.600), V(-0.388, 0.15, 1.562)], 0.0085, 12)
        for x in (-0.212, -0.388):
            bbox(B, V(x, 0.15, 1.572), (0.026, 0.030, 0.012), None, 0.003, mat='Hardware_AnodizedAluminum')
    with B.part('PackAntenna', 'Hardware_DarkPolymer', 'chest'):
        revolve(B, V(-0.37, -0.19, 1.568), V(0, 0, 1),
                [(0, 0), (0.013, 0), (0.013, 0.012), (0.0045, 0.017), (0.0040, 0.064), (0.0062, 0.067), (0, 0.071)], 20)
    with B.part('PackVent', 'Hardware_DarkPolymer', 'chest', mirror=True):
        bbox(B, V(-0.30, 0.2405, 1.36), (0.13, 0.006, 0.15), None, 0.004, mat='Hardware_AnodizedAluminum')
        for k in range(7):
            bbox(B, V(-0.30, 0.2455, 1.30 + k * 0.02), (0.11, 0.008, 0.009), axes_from(V(1, 0, 0), V(0, -0.5, 1)), 0.002)
    with B.part('PackMounts', 'Hardware_AnodizedAluminum', 'chest', mirror=True):
        for z in (1.18, 1.45):
            bbox(B, V(-0.176, 0.13, z), (0.030, 0.040, 0.030), None, 0.004)
            disc(B, V(-0.176, 0.152, z), V(0, 1, 0), 0.006, 0.004, 6, bev=0.0)

    # display & control module on the chest
    with B.part('DisplayModule', 'Hard_ShellWhite', 'chest'):
        bbox(B, DCM_C, (0.09, 0.24, 0.13), (DX, DY, DZ), 0.012, 3)
        bbox(B, dcm(0.0445, 0, 0.004), (0.004, 0.165, 0.062), (DX, DY, DZ), 0.003, mat='Hardware_DarkPolymer')
        bbox(B, dcm(0.0465, 0, 0.004), (0.003, 0.150, 0.050), (DX, DY, DZ), 0.0015, mat='Display_DarkGlass')
        for y in (-0.08, 0.08):
            for z in (-0.045, 0.035):
                bbox(B, (dcm(-0.045, y, z) + V(0.148, y, 1.29 + z * 0.9)) * 0.5 + V(-0.004, 0, 0),
                     (0.030, 0.026, 0.024), None, 0.003, mat='Hardware_AnodizedAluminum')
        # knobs, toggles, purge cap
        revolve(B, dcm(0.004, -0.065, 0.065), DZ, [(0, 0), (0.017, 0), (0.017, 0.006), (0.0145, 0.008),
                                                   (0.0145, 0.022), (0.012, 0.025), (0, 0.026)], 48,
                ref=DX, mat='Hardware_DarkPolymer', rmod=knurl(20, 0.05))
        revolve(B, dcm(0.004, -0.010, 0.065), DZ, [(0, 0), (0.012, 0), (0.012, 0.004), (0.010, 0.006),
                                                   (0.010, 0.016), (0.008, 0.018), (0, 0.019)], 36,
                ref=DX, mat='Hardware_DarkPolymer', rmod=knurl(14, 0.06))
        ring_sweep(B, dcm(0.010, 0.072, 0.067), DZ, 0.015, rrect(-0.002, 0.002, 0, 0.009, 0.001), 32,
                   mat='Hardware_AnodizedAluminum')
        for y in (0.022, 0.044):
            base = dcm(-0.024, y, 0.065)
            disc(B, base, DZ, 0.006, 0.005, 16, mat='Hardware_AnodizedAluminum', bev=0.001)
            tube(B, [base + DZ * 0.004, base + DZ * 0.018 + DX * 0.005], 0.0022, 10, 'Hardware_DarkPolymer', smooth=False)
        for y in (0.011, 0.033, 0.055):
            bbox(B, dcm(-0.024, y, 0.073), (0.020, 0.003, 0.016), (DX, DY, DZ), 0.001, mat='Hardware_AnodizedAluminum')
    with B.part('PurgeCap', 'Hardware_ServiceOchre', 'chest'):
        revolve(B, dcm(0.010, 0.072, 0.065), DZ, [(0, 0), (0.0100, 0), (0.0100, 0.012), (0.0085, 0.015), (0, 0.016)],
                28, ref=DX, rmod=knurl(10, 0.05))
    with B.part('UmbilicalConnector', 'Hardware_AnodizedAluminum', 'chest'):
        c = dcm(0.045, -0.096, -0.040)
        revolve(B, c, DX, [(0, 0), (0.019, 0), (0.019, 0.012), (0.017, 0.013), (0.017, 0.016), (0, 0.016)], 36, ref=DZ)
        ring_sweep(B, c + DX * 0.006, DX, 0.0195, rrect(-0.002, 0.0025, -0.004, 0.004, 0.001), 36,
                   mat='Hardware_ServiceOchre', ref=DZ)
        disc(B, c + DX * 0.016, DX, 0.011, 0.004, 24, mat='Hardware_DarkPolymer', bev=0.0015, ref=DZ)

    # pack valves -> corrugated hoses -> display-module quick disconnects
    hose_end = dcm(0.0, 0.12, -0.02) + DY * 0.027
    with B.part('PackValve', 'Hardware_AnodizedAluminum', 'chest', mirror=True):
        bbox(B, V(-0.215, 0.255, 1.080), (0.05, 0.03, 0.05), None, 0.005, mat='Hardware_DarkPolymer')
        vc = V(-0.190, 0.252, 1.080)
        revolve(B, vc, V(1, 0, 0), [(0, 0), (0.017, 0), (0.017, 0.012), (0, 0.012)], 6, ref=V(0, 0, 1))
        revolve(B, vc + V(0.012, 0, 0), V(1, 0, 0), [(0, 0), (0.012, 0), (0.012, 0.022), (0.0135, 0.024),
                                                     (0.0135, 0.034), (0, 0.034)], 24)
        revolve(B, V(-0.215, 0.255, 1.105), V(0, 0, 1), [(0, 0), (0.012, 0), (0.012, 0.013), (0.010, 0.016), (0, 0.016)],
                28, mat='Hardware_DarkPolymer', rmod=knurl(12, 0.06))
        bbox(B, V(-0.215, 0.255, 1.1215) + V(0.006, 0, 0), (0.006, 0.0025, 0.002), None, 0.0005, mat='Hardware_ServiceOchre')
    with B.part('PackHose', 'Hose_BraidedSleeve', 'chest', mirror=True):
        ctrl = [V(-0.158, 0.252, 1.080), V(-0.120, 0.236, 1.078), V(-0.050, 0.215, 1.072), V(0.040, 0.213, 1.083),
                V(0.110, 0.207, 1.125), V(0.160, 0.196, 1.185), hose_end + DY * 0.032 - V(0, 0, 0.014), hose_end]
        pts = resample(spline(ctrl, 0.002), 0.0025)
        loft(B, pts, 0.0105, 14, up=V(0, 0, 1),
             prof=lambda i, s, t, rd, th: 1.0 + 0.07 * max(0.0, math.sin(2 * math.pi * s / 0.011)) ** 1.5)
        T0 = (pts[1] - pts[0]).normalized()
        T1 = (pts[-1] - pts[-2]).normalized()
        for p, T in ((pts[0], T0), (pts[-1] - T1 * 0.018, T1)):
            revolve(B, p, T, [(0, 0), (0.0135, 0), (0.0140, 0.003), (0.0140, 0.017), (0.0135, 0.020), (0, 0.020)],
                    20, mat='Hardware_AnodizedAluminum')
    with B.part('DisplayQuickDisconnect', 'Hardware_AnodizedAluminum', 'chest', mirror=True):
        base = dcm(0.0, 0.12, -0.02)
        revolve(B, base, DY, [(0, 0), (0.016, 0), (0.016, 0.008), (0, 0.008)], 6, ref=DZ)
        revolve(B, base + DY * 0.008, DY, [(0, 0), (0.0125, 0), (0.0125, 0.026), (0, 0.026)], 24)
        ring_sweep(B, base + DY * 0.020, DY, 0.0145, rrect(-0.003, 0.002, -0.0045, 0.0045, 0.0012), 28,
                   mat='Hardware_ServiceOchre')


# --------------------------------------------------------------------- arms
def convolute(s, s0, half, rd, din, lam0, amp, inner_amp=0.0):
    env = smoothstep(s0 - half, s0 - half + 0.02, s) * (1 - smoothstep(s0 + half - 0.02, s0 + half, s))
    if env <= 0:
        return 0.0, 0.0
    inner = rd.dot(din)
    # Compress the inner fold at the joint without splitting the end seams.
    lam = lam0 * (1 - .18 * inner * env)
    phase = (s - s0)/lam + .11*rd.y + .08*rd.z + .07*math.sin(74.*s + rd.x*2.)
    bump = 0.5 + 0.5 * math.cos(2 * math.pi * phase)
    a = amp * (1 + inner_amp * inner)
    return env * a * (bump ** 1.9 - 0.35), env


def surface_column(B, lf, want, i0, i1, off=0.0024):
    rings, pts = lf['rings'], lf['pts']
    im = (i0 + i1) // 2
    k = max(range(len(rings[im])), key=lambda k: (B.P[rings[im][k]] - pts[im]).normalized().dot(want))
    out = []
    for i in range(i0, i1):
        p = B.P[rings[i][k]]
        out.append(p + (p - pts[i]).normalized() * off)
    return out


def ring_points(B, lf, i, off=0.0022):
    return [B.P[v] + (B.P[v] - lf['pts'][i]).normalized() * off for v in lf['rings'][i]]


def restraint_cables(B, lf, s0, half, din, rscale=1.09):
    pts, T, L, radii = lf['pts'], lf['T'], lf['L'], lf['radii']
    idx = [i for i in range(len(pts)) if abs(L[i] - s0) <= half]
    for side in (1, -1):
        line = []
        for i in idx:
            dl = din - T[i] * din.dot(T[i])
            sv = T[i].cross(dl).normalized() * side
            line.append((pts[i] + sv * (max(radii[i]) * rscale + 0.003), T[i], sv))
        loft(B, [p for p, _, _ in line], 0.0026, 10, up=line[0][2], mat_fn=lambda *a: 'Hardware_AnodizedAluminum')
        for p, t, sv in (line[0], line[-1]):
            bbox(B, p - sv * 0.001, (0.024, 0.014, 0.006), axes_from(t, sv), 0.002, mat='Fabric_Webbing')


ARM_DATA = {}


def build_arm(B):
    S, E, W = J['upperarm_l'], J['lowerarm_l'], J['hand_l']
    a = SCYE_A
    Cb = S + a * 0.008
    fd = (W - E).normalized()
    ctrl = [Cb - a * 0.016, Cb + a * 0.030, (Cb + a * 0.03).lerp(E, 0.45) + a * 0.012, E, E.lerp(W, 0.5), W - fd * 0.024]
    dense = spline(ctrl, 0.001)
    Ld = cumlen(dense)
    sE = Ld[min(range(len(dense)), key=lambda i: (dense[i] - E).length)]
    pts = resample_fn(dense, lambda s: 0.0017 if abs(s - sE) < 0.075 else 0.0045)
    tot = cumlen(pts)[-1]
    din = ((S - E).normalized() + (W - E).normalized()).normalized()
    rtab = [(0, 0.074), (0.03, 0.079), (0.07, 0.075), (0.15, 0.070), (sE - 0.06, 0.067), (sE, 0.066),
            (sE + 0.06, 0.062), (tot - 0.06, 0.055), (tot, 0.054)]
    cr = Creases(11).add(30, 0.04, tot - 0.03, 0.045, 0.010)
    cr.add(10, sE - 0.13, sE - 0.07, 0.06, 0.008).add(10, sE + 0.07, sE + 0.13, 0.06, 0.008)

    def prof(i, s, t, rd, th):
        cv, env = convolute(s, sE, 0.074, rd, din, 0.020, 0.125, inner_amp=.25)
        m = 1.0 + cv + cr(s, rd) * (1 - env)
        m += .073*gauss(s-.067,.052)*(.45+.55*max(rd.z,0.))
        m += .034*gauss(s-sE-.125,.073)*math.sin(116*s + rd.z*3.7)
        return m + 0.028 * noise.noise(V(s * 22.0, rd.x * 1.7, rd.y * 1.7 + rd.z * 1.3))

    def mat_fn(i, s, t, rd, th):
        if .085 < s < .108 or .116 < s < .123:
            return 'Fabric_OxideCanvas'
        if abs(s - sE) < 0.060:
            return 'Fabric_Convolute'
        if s > tot - 0.07 and rd.z < -0.75:
            return 'Fabric_Worn'                   # forearm underside rests on work surfaces
        return None
    with B.part('ArmSleeve', 'Fabric_SuitOuter', ARM_W, mirror=True):
        lf = loft(B, pts, lambda i, s, t: ctab(rtab, s), 40, up=V(1, 0, 0), prof=prof, mat_fn=mat_fn)
    L = lf['L']
    iE0 = max(i for i in range(len(L)) if L[i] < sE - 0.066)
    iE1 = min(i for i in range(len(L)) if L[i] > sE + 0.066)
    with B.part('ArmSeams', 'Fabric_SuitOuter', ARM_W, mirror=True):
        i0 = min(i for i in range(len(L)) if L[i] > 0.05)
        tube(B, surface_column(B, lf, V(0.2, 1, 0.2).normalized(), i0, iE0), 0.0022, smooth=False)
        tube(B, surface_column(B, lf, V(0, 0.4, 1).normalized(), iE1, len(L) - 6), 0.0022, smooth=False)
        im = min(range(len(L)), key=lambda i: abs(L[i] - (sE + 0.12)))
        tube_closed(B, ring_points(B, lf, im), 0.0022, 10)
    with B.part('ElbowRestraint', 'Fabric_Webbing', ARM_W, mirror=True):
        restraint_cables(B, lf, sE, 0.072, din)
    with B.part('ShoulderBearing', 'Hardware_AnodizedAluminum', 'chest', mirror=True):
        ring_sweep(B, Cb, a, 0.087, rrect(-0.011, 0.006, -0.013, 0.013, 0.004), 72, ref=V(0, 0, 1))
        u = a.orthogonal().normalized()
        for k in range(8):
            R = Matrix.Rotation(2 * math.pi * k / 8, 3, a) @ u
            disc(B, Cb + a * 0.0125 + R * 0.0855, a, 0.0035, 0.003, 8, bev=0.0008)
        ring_sweep(B, Cb - a * 0.022, a, 0.094, circle_prof(0.009, 12), 72, mat='Fabric_SuitOuter')
    ib = min(range(len(L)), key=lambda i: abs(L[i] - 0.135))
    with B.part('UpperArmBearing', 'Hardware_AnodizedAluminum', 'upperarm_l', mirror=True):
        r = ctab(rtab, L[ib])
        ring_sweep(B, lf['pts'][ib], lf['T'][ib], r + 0.004, rrect(-0.005, 0.006, -0.009, 0.009, 0.002), 64)
        for dz in (-0.014, 0.014):
            ring_sweep(B, lf['pts'][ib] + lf['T'][ib] * dz, lf['T'][ib], r + 0.001, circle_prof(0.0045, 10), 64,
                       mat='Fabric_Convolute')
    ARM_DATA.update(lf=lf, rtab=rtab, tot=tot, sE=sE)

    # cuff checklist on the left forearm only
    ic = min(range(len(L)), key=lambda i: abs(L[i] - (tot - 0.085)))
    c, T = lf['pts'][ic], lf['T'][ic]
    up = V(0, 0.45, 1)
    up = (up - T * up.dot(T)).normalized()
    r = ctab(rtab, L[ic])
    with B.part('CuffChecklist', 'Hard_ShellWhite', 'lowerarm_l'):
        X, Y, Z = axes_from(T, up)
        bbox(B, c + up * (r + 0.011), (0.072, 0.058, 0.014), (X, Y, Z), 0.004, 2)
        bbox(B, c + up * (r + 0.0185), (0.066, 0.052, 0.002), (X, Y, Z), 0.0008, mat='Fabric_GloveShell')
        for dy in (-0.015, 0.015):
            ring_sweep(B, c + up * (r + 0.016) - X * 0.036 + Y * dy, Y, 0.006, circle_prof(0.0012, 8), 16,
                       mat='Hardware_AnodizedAluminum', ref=X)
        ring_sweep(B, c, T, r + 0.004, rrect(-0.001, 0.003, -0.009, 0.009, 0.001), 48, mat='Fabric_Webbing', ref=up)


def build_hand(B):
    W = J['hand_l']
    E = J['lowerarm_l']
    fd = (W - E).normalized()
    with B.part('WristDisconnect', 'Hardware_AnodizedAluminum', 'lowerarm_l', mirror=True):
        ring_sweep(B, W - fd * 0.026, fd, 0.060, rrect(-0.008, 0.008, -0.011, 0.011, 0.003), 64, ref=SV)
        u = SV
        for k in range(3):
            R = Matrix.Rotation(2 * math.pi * k / 3 + 0.4, 3, fd) @ u
            bbox(B, W - fd * 0.026 + R * 0.070, (0.012, 0.016, 0.006), axes_from(fd, R), 0.002)
    with B.part('WristSeal', 'Hardware_DarkPolymer', 'hand_l', mirror=True):
        ring_sweep(B, W - fd * 0.0165, fd, 0.058, circle_prof(0.0035, 10), 64)
    with B.part('GloveRing', 'Hardware_AnodizedAluminum', 'hand_l', mirror=True):
        ring_sweep(B, W - fd * 0.009, fd, 0.057, rrect(-0.007, 0.007, -0.006, 0.006, 0.002), 64, ref=SV)
    with B.part('GloveLock', 'Hardware_ServiceOchre', 'hand_l', mirror=True):
        R = (SV - fd * SV.dot(fd)).normalized()
        R = Matrix.Rotation(-0.6, 3, fd) @ R
        bbox(B, W - fd * 0.009 + R * 0.066, (0.016, 0.012, 0.007), axes_from(fd, R), 0.0025)

    # gauntlet: glove wrist from ring to palm
    pts = resample(spline([W - fd * 0.012, W, W + D_HAND * 0.022], 0.001), 0.003)
    cr = Creases(21).add(10, 0.0, 0.035, 0.07, 0.004)
    with B.part('GloveGauntlet', 'Fabric_GloveShell', ARM_W, mirror=True):
        loft(B, pts, lambda i, s, t: (lerp(0.052, 0.044, t), lerp(0.051, 0.036, t)), 36, up=SV,
             prof=lambda i, s, t, rd, th: 1 + cr(s, rd))
    with B.part('GloveStrap', 'Fabric_Webbing', ARM_W, mirror=True):
        ring_sweep(B, W + fd * 0.004, fd, 0.051, rrect(-0.001, 0.004, -0.006, 0.006, 0.0015), 48, ry=0.047, ref=SV)
    with B.part('GloveStrapTab', 'Hardware_ServiceOchre', 'hand_l', mirror=True):
        bbox(B, W + fd * 0.004 - PN * 0.052, (0.012, 0.018, 0.004), axes_from(fd, -PN), 0.0015)

    # palm: boxy superellipse loft, thumb side = N, palm side = B
    P0 = W - D_HAND * 0.004 + PN * 0.002
    tot = 0.114
    pts = resample([P0, P0 + D_HAND * tot], 0.003)
    rxt = [(0, 0.041), (0.03, 0.045), (0.07, 0.049), (0.095, 0.049), (0.114, 0.047)]
    ryt = [(0, 0.026), (0.03, 0.024), (0.07, 0.020), (0.10, 0.018), (0.114, 0.017)]

    def end(s):
        x = s - (tot - 0.014)
        return math.sqrt(max(0.0, 1 - (x / 0.014) ** 2)) if x > 0 else 1.0
    keep = [p for p in pts if end((p - P0).length) > 0.25]
    thenar = (SV * 0.7 + PN * 0.7).normalized()
    hypo = (-SV * 0.7 + PN * 0.7).normalized()

    def pprof(i, s, t, rd, th):
        m = 1.0 + 0.10 * max(0.0, rd.dot(thenar)) ** 2 * gauss(s - 0.035, 0.022)
        m += 0.05 * max(0.0, rd.dot(hypo)) ** 2 * gauss(s - 0.050, 0.025)
        return m + 0.006 * noise.noise(V(s * 60, rd.x * 3, rd.y * 3 + rd.z))
    with B.part('GlovePalm', 'Fabric_GloveShell', ARM_W, mirror=True):
        loft(B, keep, lambda i, s, t: (ctab(rxt, s) * end(s), ctab(ryt, s) * end(s)), 32, up=SV, exp=0.62,
             prof=pprof, tip1=P0 + D_HAND * (tot - 0.002))
    ry = lambda s: ctab(ryt, s)
    with B.part('GloveGrip', 'Rubber_GripPad', 'hand_l', mirror=True):
        X, Y, Z = axes_from(D_HAND, PN)
        bbox(B, P0 + D_HAND * 0.064 + PN * (ry(0.064) + 0.0012), (0.060, 0.074, 0.004), (X, Y, Z), 0.0018, 2)
        bbox(B, P0 + D_HAND * 0.022 - SV * 0.012 + PN * (ry(0.022) + 0.0012), (0.026, 0.040, 0.004), (X, Y, Z),
             0.0018, 2)
    with B.part('GloveBackPanel', 'Fabric_GloveShell', 'hand_l', mirror=True):
        h = lambda s: -PN * (ry(s) + 0.0016)
        loop = []
        for k in range(11):
            loop.append(P0 + D_HAND * lerp(0.03, 0.086, k / 11) + SV * 0.033 + h(lerp(0.03, 0.086, k / 11)))
        for k in range(11):
            loop.append(P0 + D_HAND * 0.086 + SV * lerp(0.033, -0.033, k / 11) + h(0.086))
        for k in range(11):
            loop.append(P0 + D_HAND * lerp(0.086, 0.03, k / 11) - SV * 0.033 + h(lerp(0.086, 0.03, k / 11)))
        for k in range(11):
            loop.append(P0 + D_HAND * 0.03 + SV * lerp(-0.033, 0.033, k / 11) + h(0.03))
        tube_closed(B, loop, 0.0018, 8)
        kp = [FINGER_PTS[f][0][0] - PN * (FINGER_PTS[f][1] + 0.0035) for f in ('index', 'middle', 'ring', 'pinky')]
        tube(B, [kp[0] + SV * 0.008] + kp + [kp[-1] - SV * 0.008], 0.0055, 12)

    for fname in ('index', 'middle', 'ring', 'pinky', 'thumb'):
        build_finger(B, fname)


def build_finger(B, fname):
    fp, r0, dorsal = FINGER_PTS[fname]
    K, J1, J2, tip = fp
    d0 = (J1 - K).normalized()
    dense = spline([K - d0 * 0.014, K, J1, J2, tip], 0.0008)
    Ld = cumlen(dense)
    near = lambda q: Ld[min(range(len(dense)), key=lambda i: (dense[i] - q).length)]
    sK, s1, s2, tot = near(K), near(J1), near(J2), Ld[-1]
    rtip = r0 * 0.82
    pts = resample(dense, 0.0021)
    Lp = cumlen(pts)
    keep = [p for p, s in zip(pts, Lp) if s < tot - rtip * 0.03]

    def rad(i, s, t):
        u = s / tot
        r = r0 * (1 - 0.16 * u)
        r *= 1 + 0.11 * gauss(s - sK, 0.005) + 0.10 * gauss(s - s1, 0.004) + 0.08 * gauss(s - s2, 0.0035)
        x = s - (tot - rtip)
        if x > 0:
            r *= math.sqrt(max(0.0, 1 - (x / rtip) ** 2))
        return (r * 0.92, r)

    def prof(i, s, t, rd, th):
        c = math.cos(th)
        m = 1.0
        for sj, w in ((sK, 0.003), (s1, 0.0025), (s2, 0.0022)):
            g = gauss(s - sj, w)
            if c < -0.2:
                m -= 0.15 * g * (-c)                 # palm-side flex creases
            elif c > 0.3:
                m += 0.045 * g * math.sin(6 * th) ** 2  # dorsal knuckle wrinkles
                m -= .082 * gauss(abs(s-sj)-.005,.0017)*c
        if s > s2 + 0.002 and c < -0.25:
            m += 0.05 * (-c) * smoothstep(s2, s2 + 0.006, s)
        return m

    def mat_fn(i, s, t, rd, th):
        c = math.cos(th)
        if s > tot - rtip * 1.5 or (c > .38 and (abs(s-sK)<.004 or abs(s-s1)<.003 or abs(s-s2)<.002)):
            return 'Rubber_GripPad'
        if s > s2 + 0.002 and c < -0.3:
            return 'Rubber_GripPad'
        if fname != 'thumb' and abs(s - (s1 + s2) * 0.5) < 0.006 and c < -0.45:
            return 'Rubber_GripPad'
        return None
    with B.part('Glove_' + fname, 'Fabric_GloveShell', finger_chain(fname, 'l'), mirror=True):
        loft(B, keep, rad, 16, up=dorsal, prof=prof, mat_fn=mat_fn, tip1=tip)


# --------------------------------------------------------------------- legs
LEG_DATA = {}


def build_leg(B):
    Jt, Jc, Af = J['thigh_l'], J['calf_l'], J['foot_l']
    ctrl = [Jt + V(0, 0, 0.065), Jt, Jt.lerp(Jc, 0.5), Jc, Jc.lerp(Af, 0.45), V(Af.x + 0.004, Af.y, 0.272)]
    dense = spline(ctrl, 0.001)
    Ld = cumlen(dense)
    sK = Ld[min(range(len(dense)), key=lambda i: (dense[i] - Jc).length)]
    pts = resample_fn(dense, lambda s: 0.0020 if abs(s - sK) < 0.08 else 0.005)
    tot = cumlen(pts)[-1]
    din = ((Jt - Jc).normalized() + (Af - Jc).normalized())
    din = din.normalized() if din.length > 0.05 else V(-1, 0, 0)
    rtab = [(0.27, 0.057), (0.33, 0.059), (0.40, 0.066), (0.47, 0.073), (0.52, 0.075), (0.56, 0.076),
            (0.66, 0.082), (0.78, 0.090), (0.90, 0.096), (1.00, 0.097)]
    zat = lambda i: pts[i].z
    cr = Creases(31).add(34, 0.03, tot - 0.03, 0.04, 0.012)
    cr.add(10, sK - 0.14, sK - 0.08, 0.05, 0.009).add(8, sK + 0.08, sK + 0.13, 0.05, 0.009)
    cr.add(8, 0.0, 0.09, 0.05, 0.012)
    FWD = V(1, 0, 0)

    def pad_env(s):
        return smoothstep(sK - 0.02, sK + 0.0, s) * (1 - smoothstep(sK + 0.05, sK + 0.07, s))

    def prof(i, s, t, rd, th):
        cv, env = convolute(s, sK, 0.078, rd, din, 0.022, 0.111, inner_amp=0.38)
        front = rd.dot(FWD)
        m = 1.0 + cv * (1 - 0.6 * pad_env(s) * max(0.0, front)) + cr(s, rd) * (1 - env)
        m += 0.074 * pad_env(s) * smoothstep(0.35, 0.8, front)
        m += .038 * gauss(s-sK+.168,.09)*(rd.y*rd.y+.35*front)
        m += .034 * gauss(s-sK-.156,.08)*math.sin(87.*s + 3.*rd.y + 1.5*rd.x)
        return m + 0.010 * noise.noise(V(s * 18.0, rd.x * 1.7 + 3, rd.y * 1.7 + rd.z))

    def mat_fn(i, s, t, rd, th):
        if pad_env(s) > 0.5 and rd.dot(FWD) > 0.55:
            return 'Fabric_Worn'
        if abs(s - sK) < 0.064:
            return 'Fabric_Convolute'
        return None
    with B.part('LegAssembly', 'Fabric_SuitOuter', LEG_W['l'], mirror=True):
        lf = loft(B, pts, lambda i, s, t: (ctab(rtab, zat(i)), ctab(rtab, zat(i)) * 0.96), 44, up=FWD,
                  prof=prof, mat_fn=mat_fn)
    L = lf['L']
    iK0 = max(i for i in range(len(L)) if L[i] < sK - 0.07)
    iK1 = min(i for i in range(len(L)) if L[i] > sK + 0.075)
    with B.part('LegSeams', 'Fabric_SuitOuter', LEG_W['l'], mirror=True):
        i0 = min(i for i in range(len(L)) if pts[i].z < 0.84)
        tube(B, surface_column(B, lf, V(0, 1, 0), i0, iK0), 0.0024, smooth=False)
        tube(B, surface_column(B, lf, V(0, 1, 0), iK1, len(L) - 3), 0.0024, smooth=False)
        tube(B, surface_column(B, lf, V(-0.3, -1, 0).normalized(), i0, iK0), 0.0024, smooth=False)
    with B.part('KneeRestraint', 'Fabric_Webbing', LEG_W['l'], mirror=True):
        restraint_cables(B, lf, sK, 0.076, din, 1.08)
    for nm, z in (('HipBearing', 0.865), ('ThighBearing', 0.705)):
        i = min(range(len(pts)), key=lambda k: abs(pts[k].z - z))
        bone = 'thigh_l'
        with B.part(nm, 'Hardware_AnodizedAluminum', bone, mirror=True):
            r = ctab(rtab, pts[i].z)
            ring_sweep(B, pts[i], lf['T'][i], r + 0.005, rrect(-0.006, 0.006, -0.009, 0.009, 0.002), 72, ref=FWD)
            for dz in (-0.015, 0.015):
                ring_sweep(B, pts[i] + lf['T'][i] * dz, lf['T'][i], r + 0.001, circle_prof(0.005, 10), 72,
                           mat='Fabric_Convolute')
    LEG_DATA.update(lf=lf, rtab=rtab)

    # tool pocket on the left thigh
    i = min(range(len(pts)), key=lambda k: abs(pts[k].z - 0.70))
    c, T = pts[i], lf['T'][i]
    out = V(0.45, 1, 0)
    out = (out - T * out.dot(T)).normalized()
    r = ctab(rtab, c.z)
    with B.part('ThighPocket', 'Fabric_Webbing', LEG_W['l']):
        X, Y, Z = axes_from(out, -T)
        bbox(B, c + out * (r + 0.010) + T * 0.012, (0.026, 0.115, 0.135), (X, Y, Z), 0.010, 3)
        bbox(B, c + out * (r + 0.024) - T * 0.050, (0.010, 0.120, 0.034), (X, Y, Z), 0.004, 2)
        disc(B, c + out * (r + 0.029) - T * 0.052, out, 0.0045, 0.002, 12, mat='Hardware_AnodizedAluminum', bev=0.0006)


# -------------------------------------------------------------------- boots
A_ = J['foot_l']
BX0, BX1, BY = A_.x - 0.118, A_.x + 0.247, A_.y + 0.003
XG = J['ball_l'].x - 0.02


def foot_hw(x):
    u = (x - BX0) / (BX1 - BX0)
    base = ctab([(0, 0.044), (0.1, 0.050), (0.35, 0.054), (0.6, 0.062), (0.78, 0.062), (0.9, 0.054), (1.0, 0.042)],
                clamp(u))
    return base * math.sqrt(clamp(u / 0.07)) * math.sqrt(clamp((1 - u) / 0.10))


def footpt(u, th, off=0.0):
    x = lerp(BX0 + 0.006, BX1 - 0.006, u)
    zc = ctab([(0, 0.080), (0.3, 0.088), (0.55, 0.070), (0.8, 0.055), (1, 0.050)], u)
    hz = ctab([(0, 0.050), (0.3, 0.062), (0.55, 0.044), (0.8, 0.031), (1, 0.026)], u)
    hw = max(foot_hw(x) - 0.002, 0.014)
    c, s = math.cos(th), math.sin(th)
    p = V(x, BY + sgnpow(s, 0.8) * (hw + off), zc + sgnpow(c, 0.8) * (hz + off))
    # Retain the toe and heel wall thickness where the return sits in the
    # welt. Flattening both skins to the same plane collapsed their end caps.
    p.z = max(p.z, 0.031 - off*.62)
    return p


def sole_outline(x0, x1, n=40):
    xs = [lerp(x0, x1, 0.5 - 0.5 * math.cos(math.pi * k / n)) for k in range(n + 1)]
    top = [(x, BY + foot_hw(x)) for x in xs]
    bot = [(x, BY - foot_hw(x)) for x in reversed(xs)]
    pts = top + bot
    out = []
    for p in pts:
        if not out or (abs(p[0] - out[-1][0]) + abs(p[1] - out[-1][1])) > 1e-5:
            out.append(p)
    if (abs(out[0][0] - out[-1][0]) + abs(out[0][1] - out[-1][1])) < 1e-5:
        out.pop()
    return out


def build_boot(B):
    us = [0.5 - 0.5 * math.cos(math.pi * k / 40) for k in range(41)]

    def mat_fn(u, th):
        if 0.70 < u < 0.84 and math.cos(th) > 0.2:
            return 'Fabric_Worn'
        return None
    with B.part('BootUpper', 'Fabric_SuitOuter', boot_w, mirror=True):
        fn_tube(B, lambda u, th: footpt(u, th), us, 40, mat_fn=mat_fn)
    with B.part('BootHeelCounter', 'Hard_ShellWhite', boot_w, mirror=True):
        th0, th1 = 0.42 * math.pi, 1.58 * math.pi
        thick_grid(B, lambda i, j, L: footpt(lerp(0.0, 0.25, j / 10), lerp(th0, th1, i / 24), 0.0045 if L == 0 else 0.0006),
                   24, 10)
    with B.part('BootToeBumper', 'Rubber_BootSole', boot_w, mirror=True):
        th0, th1 = 0.40 * math.pi, 1.60 * math.pi
        thick_grid(B, lambda i, j, L: footpt(lerp(0.80, 1.0, j / 10), lerp(th0, th1, i / 24), 0.0042 if L == 0 else 0.0006),
                   24, 10)
    with B.part('BootStraps', 'Fabric_Webbing', boot_w, mirror=True):
        for u in (0.40, 0.53):
            c = footpt(u, 0.0)
            c = V(c.x, BY, ctab([(0, 0.080), (0.3, 0.088), (0.55, 0.070), (0.8, 0.055), (1, 0.050)], u))
            fr = []
            for k in range(48):
                th = 2 * math.pi * k / 48
                p = footpt(u, th, 0.0025)
                R = V(0, p.y - c.y, p.z - c.z)
                R = R.normalized() if R.length > 1e-6 else V(0, 0, 1)
                fr.append((p, R, V(1, 0, 0)))
            sweep_frames(B, fr, rrect(-0.0005, 0.003, -0.010, 0.010, 0.001), None)
            p = footpt(u, math.pi / 2, 0.006)
            bbox(B, p, (0.022, 0.006, 0.016), None, 0.0015, mat='Hardware_AnodizedAluminum')

    # shaft with ankle convolute
    sx = A_.x - 0.008
    pts = resample([V(sx, BY, 0.300), V(sx, BY, 0.095)], 0.0022)
    cr = Creases(41).add(14, 0.0, 0.07, 0.04, 0.009)

    def sprof(i, s, t, rd, th):
        z = 0.300 - s
        cv, env = convolute(z, 0.165, 0.055, rd, V(1, 0, 0), 0.016, 0.06)
        return 1.0 + cv + cr(s, rd) * (1 - env)

    def srad(i, s, t):
        z = 0.300 - s
        return (lerp(0.075, 0.068, smoothstep(0.10, 0.30, z)), lerp(0.053, 0.064, smoothstep(0.10, 0.30, z)))
    with B.part('BootShaft', 'Fabric_SuitOuter', boot_w, mirror=True):
        loft(B, pts, srad, 40, up=V(1, 0, 0), prof=sprof,
             mat_fn=lambda i, s, t, rd, th: 'Fabric_Convolute' if abs(0.300 - s - 0.165) < 0.05 else None)
    with B.part('BootDisconnect', 'Hardware_AnodizedAluminum', 'calf_l', mirror=True):
        ring_sweep(B, V(sx + 0.002, BY, 0.288), V(0, 0, 1), 0.069, rrect(-0.008, 0.007, -0.011, 0.011, 0.003), 64,
                   ry=0.066, ref=V(1, 0, 0))
    with B.part('BootLock', 'Hardware_ServiceOchre', 'calf_l', mirror=True):
        R = V(0.6, 0.8, 0).normalized()
        bbox(B, V(sx, BY, 0.288) + V(R.x * 0.079, R.y * 0.075, 0), (0.010, 0.026, 0.012), axes_from(R, V(0, 0, 1)), 0.003)
    with B.part('BootPullLoop', 'Fabric_Webbing', 'calf_l', mirror=True):
        tube(B, [V(sx - 0.068, BY, 0.300), V(sx - 0.082, BY, 0.312), V(sx - 0.084, BY, 0.335),
                 V(sx - 0.074, BY, 0.340), V(sx - 0.068, BY, 0.322)], 0.004, 10)

    # sole: heel and forefoot pieces split at the flex groove, staggered lugs
    for nm, x0, x1, bone in (('BootSoleHeel', BX0, XG - 0.003, 'foot_l'), ('BootSoleFore', XG + 0.003, BX1, 'ball_l')):
        with B.part(nm, 'Rubber_BootSole', bone, mirror=True):
            prism(B, sole_outline(x0, x1), 0.008, 0.027, 0.003)
            prism(B, sole_outline(x0+.001, x1-.001), .025, .036, .002)
            welt = [V(x,y,.027) for x,y in sole_outline(x0+.002, x1-.002)]
            tube_closed(B, welt, .0017, 6, mat='Rubber_GripPad')
            row = 0
            x = x0 + 0.011
            while x < x1 - 0.008:
                y = -0.06 + (0.0085 if row % 2 else 0.0)
                while y < 0.065:
                    if abs(y) < foot_hw(x) - 0.010 and foot_hw(x) > 0.02:
                        ang = 0.35 if y > 0 else -0.35
                        X, Y, Z = axes_from(V(math.cos(ang), math.sin(ang), 0), V(0, 0, 1))
                        bbox(B, V(x, BY + y, 0.0048), (0.014, 0.010, 0.0096), (X, Y, Z), 0.0018, 1)
                    y += 0.017
                x += 0.019
                row += 1


# ------------------------------------------------------------ field utility
def build_utility(B):
    with B.part('WaistBelt', 'Fabric_Webbing', 'pelvis'):
        path_sweep(B, lambda th: brief_pt(0.962, th, 0.003), rrect(-0.001, 0.006, -0.021, 0.021, 0.002), 96)
        p = brief_pt(0.962, 0.0, 0.012)
        bbox(B, p, (0.010, 0.060, 0.048), None, 0.004, 2, mat='Hardware_AnodizedAluminum')
    with B.part('BeltRelease', 'Hardware_ServiceOchre', 'pelvis'):
        bbox(B, brief_pt(0.962, 0.0, 0.0185), (0.004, 0.022, 0.012), None, 0.0012)
    with B.part('BeltDRing', 'Hardware_AnodizedAluminum', 'pelvis', mirror=True):
        th = 1.05
        p = brief_pt(0.948, th, 0.010)
        R = V(math.cos(th), math.sin(th), 0)
        ring_sweep(B, p - V(0, 0, 0.010), R, 0.013, circle_prof(0.0026, 8), 20, ref=V(0, 0, 1))
    with B.part('SamplePouch', 'Fabric_Webbing', 'pelvis', mirror=True):
        th = 1.85
        R = V(math.cos(th), math.sin(th), 0)
        p = brief_pt(0.925, th, 0.020)
        X, Y, Z = axes_from(R, V(0, 0, 1))
        bbox(B, p, (0.036, 0.095, 0.085), (X, Y, Z), 0.011, 3)
        bbox(B, p + R * 0.005 + Z * 0.036, (0.040, 0.100, 0.028), (X, Y, Z), 0.006, 2)
        disc(B, p + R * 0.0245 + Z * 0.030, R, 0.005, 0.002, 12, mat='Hardware_AnodizedAluminum', bev=0.0006)
    th = -1.15
    R = V(math.cos(th), math.sin(th), 0)
    c = brief_pt(0.962, th, 0.010)
    with B.part('TetherReel', 'Hard_ShellWhite', 'pelvis'):
        revolve(B, c, R, [(0, 0), (0.031, 0), (0.033, 0.004), (0.033, 0.018), (0.029, 0.022), (0, 0.022)], 36, ref=V(0, 0, 1))
        disc(B, c + R * 0.022, R, 0.014, 0.004, 24, mat='Hardware_DarkPolymer', bev=0.001)
        exitp = c + R * 0.011 - V(0, 0, 0.033)
        tube(B, [exitp, exitp - V(0, 0, 0.012) + R * 0.002, exitp - V(0, 0, 0.022) - V(0.012, 0, 0)], 0.0018, 8,
             'Hose_BraidedSleeve')
        ring_sweep(B, exitp - V(0, 0, 0.030) - V(0.016, 0, 0), R, 0.009, circle_prof(0.0022, 8), 16,
                   mat='Hardware_AnodizedAluminum', ref=V(0, 0, 1))


def build_field_harness(B):
    # Two contoured, sewn load straps anchor the controller to the torso yoke.
    for side in (-1,1):
        rails=[[],[]]
        with B.part('YokeLoadStrap'+str(side),'Fabric_Webbing','chest'):
            cross=[]
            for j in range(28):
                t=j/27.
                z=lerp(1.165,1.512,t)
                theta=side*(.80-.29*math.sin(t*math.pi)+.27*t)
                corners=[hut_pt(z,theta+offset,.009 if upper else .004)
                         for upper,offset in ((1,-.085),(1,.085),(0,.085),(0,-.085))]
                rails[0].append(corners[0]);rails[1].append(corners[1])
                row=[B.v(k) for k in corners]
                if cross:
                    for k in range(4):B.f([cross[k],cross[(k+1)%4],row[(k+1)%4],row[k]])
                else:B.f(row[::-1])
                cross=row
            B.f(cross)
            for rail in rails:
                for j in range(0,len(rail)-1,2):
                    tube(B,[rail[j],rail[j].lerp(rail[j+1],.70)],.00085,6,'Fabric_Worn',smooth=False)
            p=hut_pt(1.437,side*.70,.012)
            X,Y,Z=axes_from(V(1,side*.38,0),V(0,0,1))
            for yy in (-.018,.018):bbox(B,p+Y*yy,(.007,.004,.037),(X,Y,Z),.0018,mat='Hardware_AnodizedAluminum')
            for zz in (-.016,0.,.016):bbox(B,p+Z*zz,(.008,.037,.004),(X,Y,Z),.0016,mat='Hardware_AnodizedAluminum')
    with B.part('ControllerMountAndFasteners','Hardware_DarkPolymer','chest'):
        for y in (-.102,.102):
            for z in (-.046,.047):
                c=dcm(.045,y,z)
                disc(B,c,DX,.0042,.0028,16,mat='Hardware_AnodizedAluminum',bev=.0007,ref=DZ)
                bbox(B,c+DX*.003,(.001,.0045,.001),(DX,DY,DZ),.0003)
        # A strip of recessed, independently protected contact keys below the glass.
        for i in range(5):
            c=dcm(.046,-.047+i*.026,-.042)
            bbox(B,c,(.004,.019,.011),(DX,DY,DZ),.002)
            bbox(B,c+DX*.0024,(.002,.009,.0014),(DX,DY,DZ),.0004,mat='Instrument_Ivory')
    with B.part('MechanicalReserveGauge','Hardware_AnodizedAluminum','chest'):
        c=hut_pt(1.421,-.19,.009)
        axis=V(1,-.075,.16).normalized()
        X,Y,Z=axes_from(axis,V(0,0,1))
        disc(B,c,X,.029,.010,48,mat='Hardware_DarkPolymer',bev=.0025,ref=Z)
        disc(B,c+X*.009,X,.024,.0027,48,mat='Instrument_Ivory',bev=.0009,ref=Z)
        ring_sweep(B,c+X*.010,X,.027,circle_prof(.0021,9),48,ref=Z)
        for i in range(11):
            theta=lerp(-2.25,2.25,i/10.)
            r=Z*math.cos(theta)+Y*math.sin(theta)
            tube(B,[c+X*.012+r*.017,c+X*.012+r*.0215],.00065,6,'Hardware_DarkPolymer',smooth=False)
        tube(B,[c+X*.014,c+X*.014+Z*.015+Y*.009],.00115,8,'Fabric_OxideCanvas',smooth=False)
        disc(B,c+X*.015,X,.0026,.001,12,mat='Hardware_DarkPolymer',bev=.0004)
    # Pack service seam: real alternating teeth, pull tab and paired reinforcement stitches.
    with B.part('PackServiceZip','Cord_Shadow','chest'):
        x=PC.x-.116
        for yy in (-.128,.128):
            bbox(B,V(x,yy,1.304),(.009,.012,.368),None,.003)
            for i in range(30):
                z=1.137+i*.011
                bbox(B,V(x-.005,yy+(1 if i%2 else -1)*.002,z),(.005,.007,.003),None,.001,mat='Hardware_DarkPolymer')
            bbox(B,V(x-.008,yy,1.148),(.008,.018,.028),None,.003,mat='Hardware_AnodizedAluminum')
            tube(B,[V(x-.013,yy,1.151),V(x-.020,yy,1.143),V(x-.018,yy,1.119)],.0027,8,'Fabric_OxideCanvas')


def build_pack_service_cover(B):
    # A tensioned outer cover bears against two horizontal load belts; its free edges can wrinkle.
    def surface(y,z):
        uy,uz=(y+.218)/.436,(z-1.052)/.493
        envelope=max(0.,math.sin(math.pi*uy)*math.sin(math.pi*uz))
        load=math.exp(-((z-1.174)/.022)**2)+math.exp(-((z-1.458)/.022)**2)
        folds=.0037*math.sin(29.*uy+15.*uz)+.0022*math.sin(17.*uz-8.*uy)
        return -.416-.003-envelope*(.011+folds)*(1.-.82*min(1.,load))
    with B.part('PaddedPackCover','Fabric_PackCover','chest'):
        def quilt(i,j,inner):
            y=lerp(-.218,.218,i/40.)
            z=lerp(1.052,1.545,j/45.)
            return V(surface(y,z)+inner*.004,y,z)
        thick_grid(B,quilt,40,45)
        for y in (-.202,.202):
            path=[V(surface(y,z)-.001,y,z) for z in [1.069+k*.012 for k in range(39)]]
            tube(B,path,.0022,7,'Fabric_Worn',smooth=False)
    web='Fabric_FieldWeb'
    metal='Hardware_AnodizedAluminum'
    with B.part('BackpackLoadBelts',web,'chest'):
        for z in (1.174,1.458):
            rows=[]
            for j in range(33):
                y=lerp(-.229,.229,j/32.)
                y1=clamp(y,-.218,.218)
                x=surface(y1,z)-.004
                rows.append([V(x+dx,y,z+dz) for dx,dz in ((-.004,-.016),(-.004,.016),(.0025,.016),(.0025,-.016))])
            rings=[[B.v(point) for point in points] for points in rows]
            B.f(rings[0][::-1]);B.f(rings[-1])
            for a,b in zip(rings,rings[1:]):
                for k in range(4):B.f([a[k],a[(k+1)%4],b[(k+1)%4],b[k]])
            for side in (-1.,1.):
                bbox(B,V(-.407,side*.220,z),(.035,.028,.037),None,.005,mat='Hardware_DarkPolymer')
        for n,side in enumerate((-1.,1.)):
            y=side*.097
            buckle=V(-.446,y,1.222)
            for yy in (-.023,.023):
                bbox(B,buckle+V(0,yy,0),(.013,.007,.041),None,.0025,mat=metal)
            for zz in (-.018,0.,.018):
                bbox(B,buckle+V(0,0,zz),(.014,.052,.0055),None,.002,mat=metal)
            def tail(i,j,inner):
                t=j/14.
                return V(-.450-.013*math.sin(math.pi*t)+inner*.003,y+lerp(-.014,.014,i/3.)+side*.009*t,
                         1.219-t*(.156+(.022 if n else 0.)))
            thick_grid(B,tail,3,14)
    with B.part('ReplaceableFilterTray','Hardware_DarkPolymer','chest'):
        c=V(-.405,0.,1.008)
        bbox(B,c,(.057,.206,.084),None,.012,3)
        bbox(B,c+V(-.029,0,0),(.005,.180,.062),None,.005,mat='Cord_Shadow')
        for j in range(23):
            y=-.082+j*.0074
            bbox(B,c+V(-.034,y,.0009),(.014,.0038,.049),None,.0014,mat='Filter_Fibre')
        for side in (-1.,1.):
            bbox(B,c+V(-.006,side*.107,.002),(.036,.016,.022),None,.003,mat=metal)
    with B.part('BreathingReturnLoops','Cord_Shadow','chest',mirror=True):
        points=spline([V(-.328,.133,1.543),V(-.351,.127,1.59),V(-.318,.111,1.638),
                       V(-.266,.099,1.635),V(-.225,.11,1.578)],step=.003)
        loft(B,points,lambda j,d,t: (.014+.0017*math.cos(48.*math.pi*t),)*2,16,up=(0,1,0))
        for point in (points[0],points[-1]):
            disc(B,point,V(0,0,1),.019,.009,24,mat=metal,bev=.0015)


# ------------------------------------------------------------ mesh assembly
def islands(faces):
    fs = set(faces)
    out = []
    while fs:
        f = fs.pop()
        stack, isl = [f], [f]
        while stack:
            g = stack.pop()
            for e in g.edges:
                for h in e.link_faces:
                    if h in fs:
                        fs.remove(h)
                        stack.append(h)
                        isl.append(h)
        out.append(isl)
    return out


def signed_volume(faces):
    c = Vector()
    n = 0
    for f in faces:
        for v in f.verts:
            c += v.co
            n += 1
    c /= max(n, 1)
    vol = 0.0
    for f in faces:
        vs = [v.co - c for v in f.verts]
        for k in range(1, len(vs) - 1):
            vol += vs[0].dot(vs[k].cross(vs[k + 1]))
    return vol / 6.0


def build_mesh(B, ob):
    me = ob.data
    for name in BONES:
        ob.vertex_groups.new(name=name)
    gi = {n: i for i, n in enumerate(BONES)}
    bm = bmesh.new()
    dl = bm.verts.layers.deform.verify()
    uvl = bm.loops.layers.uv.new('UVMap')
    bv = []
    unweighted = 0
    for p, w in zip(B.P, B.W):
        v = bm.verts.new(p)
        tot = sum(x for x in w.values() if x > 0)
        items = sorted(((b, x / tot) for b, x in w.items() if x > 0), key=lambda a: -a[1])[:6] if tot > 0 else []
        items = [(b, x) for b, x in items if x >= 0.004]
        s = sum(x for _, x in items)
        if not items:
            unweighted += 1
        for b, x in items:
            v[dl][gi[b]] = x / s
        bv.append(v)
    fobj = [None] * len(B.F)
    dup = 0
    for j, idx in enumerate(B.F):
        try:
            f = bm.faces.new([bv[i] for i in idx])
        except ValueError:
            dup += 1
            continue
        f.material_index = B.FM[j]
        f.smooth = True
        if B.FUV[j]:
            for lp, uv in zip(f.loops, B.FUV[j]):
                lp[uvl].uv = uv
        fobj[j] = f
    bm.normal_update()
    flips = 0
    open_edges = {}
    for name, f0, f1 in B.parts:
        fl = [f for f in fobj[f0:f1] if f is not None]
        for isl in islands(fl):
            bmesh.ops.recalc_face_normals(bm, faces=isl)
            if signed_volume(isl) < 0:
                bmesh.ops.reverse_faces(bm, faces=isl)
                flips += 1
        oe = sum(1 for f in fl for e in f.edges if len(e.link_faces) < 2)
        if oe:
            open_edges[name] = oe
    bm.normal_update()
    for f in bm.faces:                       # box-projected UVs (metres) where none were authored
        if fobj and not any(lp[uvl].uv.length > 0 for lp in f.loops):
            n = f.normal
            ax = max(range(3), key=lambda k: abs(n[k]))
            a, b = [(1, 2), (0, 2), (0, 1)][ax]
            for lp in f.loops:
                lp[uvl].uv = (lp.vert.co[a], lp.vert.co[b])
    sharp = math.radians(40)
    for e in bm.edges:
        if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > sharp:
            e.smooth = False
    tiny = sum(1 for f in bm.faces if f.calc_area() < 1e-10)
    ngons = sum(1 for f in bm.faces if len(f.verts) > 4)
    bm.to_mesh(me)
    stats = dict(vertices=len(bm.verts), faces=len(bm.faces),
                 triangles=sum(len(f.verts) - 2 for f in bm.faces), ngons=ngons,
                 duplicate_faces_skipped=dup, degenerate_faces=tiny, unweighted_vertices=unweighted,
                 islands_flipped_outward=flips, open_edges_by_part=open_edges, parts=len(B.parts))
    bm.free()
    me.update()
    return stats


def prune_slots(B):
    used = sorted(set(B.FM))
    remap = {o: n for n, o in enumerate(used)}
    B.FM = [remap[i] for i in B.FM]
    B.slots = [B.slots[i] for i in used]


def make_material(name, spec):
    m = bpy.data.materials.new(name)
    a = spec.get('a', 1.0)
    m.diffuse_color = (*spec['c'], a)
    m.roughness = spec['r']
    m.metallic = spec['m']
    try:
        m.use_nodes = True
    except Exception:
        pass
    nt = m.node_tree
    if nt is None:
        return m
    p = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None) or nt.nodes.new('ShaderNodeBsdfPrincipled')
    p.inputs['Base Color'].default_value = (*spec['c'], 1.0)
    p.inputs['Roughness'].default_value = spec['r']
    p.inputs['Metallic'].default_value = spec['m']
    if spec['kind'] == 'skin':
        albedo = nt.nodes.new('ShaderNodeTexImage')
        albedo.image = bpy.data.images.load(os.path.join(OUT,'Finishes','T_OperatorPortrait.png'), check_existing=True)
        nt.links.new(albedo.outputs['Color'], p.inputs['Base Color'])
    if a < 1.0:
        p.inputs['Alpha'].default_value = a
        for attr, val in (('surface_render_method', 'BLENDED'), ('blend_method', 'BLEND')):
            try:
                setattr(m, attr, val)
                break
            except Exception:
                pass
    if spec['kind'] in ('fabric', 'rubber'):
        # render-only weave/grain relief; FBX carries base values, UE owns normals
        tc = nt.nodes.new('ShaderNodeTexCoord')
        wave = nt.nodes.new('ShaderNodeTexWave')
        wave.inputs['Scale'].default_value = 260.0 if spec['kind'] == 'fabric' else 40.0
        nz = nt.nodes.new('ShaderNodeTexNoise')
        nz.inputs['Scale'].default_value = 900.0 if spec['kind'] == 'fabric' else 300.0
        mix = nt.nodes.new('ShaderNodeMath')
        mix.operation = 'ADD'
        bump = nt.nodes.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value = 0.12
        nt.links.new(tc.outputs['Object'], wave.inputs['Vector'])
        nt.links.new(tc.outputs['Object'], nz.inputs['Vector'])
        nt.links.new(wave.outputs['Fac'], mix.inputs[0])
        nt.links.new(nz.outputs['Fac'], mix.inputs[1])
        nt.links.new(mix.outputs['Value'], bump.inputs['Height'])
        nt.links.new(bump.outputs['Normal'], p.inputs['Normal'])
    return m


def build_armature():
    arm = bpy.data.armatures.new('SurveyorSkeleton')
    ob = bpy.data.objects.new('Armature', arm)    # UE drops a root node named "Armature"
    bpy.context.scene.collection.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    ebs, rolls = {}, {}
    for n in BONES:
        eb = arm.edit_bones.new(n)
        eb.head = J[n]
        eb.tail = TAIL[n]
        eb.align_roll(ROLLREF[n])
        eb.use_deform = n != 'root'
        if PARENT[n]:
            eb.parent = ebs[PARENT[n]]
            eb.use_connect = False
        ebs[n] = eb
    for n, eb in ebs.items():
        rolls[n] = math.degrees(eb.roll)
    bpy.ops.object.mode_set(mode='OBJECT')
    arm.display_type = 'STICK'
    return ob, rolls


# ------------------------------------------------------------------- studio
def set_engine(scene):
    for eng in ('BLENDER_EEVEE', 'BLENDER_EEVEE_NEXT'):
        try:
            scene.render.engine = eng
            scene.eevee.taa_render_samples = 64
            return eng
        except Exception:
            continue
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 48
    return 'CYCLES'


def build_studio(scene):
    col = bpy.data.collections.new('Studio')
    scene.collection.children.link(col)
    bm = bmesh.new()
    prof = [(4.0, 0.0), (-1.2, 0.0)] + [(-1.2 - 1.3 * math.sin(math.pi / 2 * k / 10), 1.3 - 1.3 * math.cos(math.pi / 2 * k / 10))
                                        for k in range(1, 11)] + [(-2.5, 4.0)]
    rows = [[bm.verts.new((x, y, z)) for x, z in prof] for y in (-5.0, 5.0)]
    for k in range(len(prof) - 1):
        bm.faces.new([rows[0][k], rows[0][k + 1], rows[1][k + 1], rows[1][k]])
    for f in bm.faces:
        f.smooth = True
    me = bpy.data.meshes.new('Cyclorama')
    bm.to_mesh(me)
    bm.free()
    cyc = bpy.data.objects.new('Cyclorama', me)
    cyc.rotation_euler = (0, 0, math.atan2(2.1, 3.0))
    col.objects.link(cyc)
    mat = make_material('Studio_Backdrop', dict(c=(0.20, 0.20, 0.20), r=0.85, m=0.0, kind='hard'))
    me.materials.append(mat)
    for name, loc, size, energy in (('Key', (2.2, -1.8, 2.8), 1.6, 650), ('Fill', (1.4, 3.0, 1.5), 2.4, 220),
                                    ('Rim', (-2.2, 1.2, 2.6), 1.0, 520), ('Top', (0.2, 0.0, 3.6), 2.0, 180)):
        ld = bpy.data.lights.new(name, 'AREA')
        ld.energy = energy
        ld.size = size
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        lo.rotation_euler = (V(0, 0, 0.95) - V(*loc)).to_track_quat('-Z', 'Y').to_euler()
        col.objects.link(lo)
    cam = bpy.data.objects.new('StudioCamera', bpy.data.cameras.new('StudioCamera'))
    col.objects.link(cam)
    scene.camera = cam
    w = bpy.data.worlds.new('StudioWorld')
    scene.world = w
    try:
        w.use_nodes = True
        bg = w.node_tree.nodes.get('Background')
        bg.inputs['Color'].default_value = (0.05, 0.05, 0.05, 1)
        bg.inputs['Strength'].default_value = 1.0
    except Exception:
        w.color = (0.05, 0.05, 0.05)
    return cam


def render(scene, cam, path, loc, target, lens=70, res=(900, 1200)):
    cam.location = loc
    cam.rotation_euler = (V(*target) - V(*loc)).to_track_quat('-Z', 'Y').to_euler()
    cam.data.lens = lens
    cam.data.clip_start = 0.01
    scene.render.resolution_x, scene.render.resolution_y = res
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


# --------------------------------------------------------------------- main
def vec(v, nd=5):
    return [round(x, nd) for x in v]


def ue_cm(v):
    return [round(v.x * 100, 3), round(-v.y * 100, 3), round(v.z * 100, 3)]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    try:
        import addon_utils
        addon_utils.enable('io_scene_fbx', default_set=True)
    except Exception:
        pass
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 1.0

    B = Builder(MATS.keys())
    for fn in (build_torso, build_helmet, build_pack, build_arm, build_hand, build_leg, build_boot, build_utility, build_field_harness, build_pack_service_cover, build_pressure_liner):
        fn(B)
        log('built', fn.__name__, len(B.P), 'verts', len(B.F), 'faces')
    prune_slots(B)

    arm_ob, rolls = build_armature()
    me = bpy.data.meshes.new('SK_Surveyor')
    ob = bpy.data.objects.new('Surveyor', me)
    scene.collection.objects.link(ob)
    for s in B.slots:
        me.materials.append(make_material(s, MATS[s]))
    stats = build_mesh(B, ob)
    ob.parent = arm_ob
    mod = ob.modifiers.new('Armature', 'ARMATURE')
    mod.object = arm_ob
    log('mesh', stats)

    co = [v.co for v in me.vertices]
    mn = V(min(c.x for c in co), min(c.y for c in co), min(c.z for c in co))
    mx = V(max(c.x for c in co), max(c.y for c in co), max(c.z for c in co))
    height = mx.z - mn.z
    groups_used = {ob.vertex_groups[g.group].name for v in me.vertices for g in v.groups}
    wsum_bad = sum(1 for v in me.vertices if abs(sum(g.weight for g in v.groups) - 1.0) > 0.01)
    joint_err = max((arm_ob.data.bones[n].head_local - J[n]).length for n in BONES)
    validation = dict(height_m=round(height, 4), min_z_m=round(mn.z, 5),
                      height_ok=1.82 <= height <= 1.845 and abs(mn.z) < 1e-3,
                      weight_sum_errors=wsum_bad, deform_bones_with_weights=len(groups_used),
                      max_joint_origin_error_m=joint_err, **stats)
    log('validation', validation)

    cam = build_studio(scene)
    eng = set_engine(scene)
    try:
        scene.view_settings.view_transform = 'AgX'
    except Exception:
        pass
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'Surveyor.blend'), compress=True)
    log('saved blend')
    if not NO_RENDER:
        render(scene, cam, os.path.join(OUT, 'Surveyor.png'), (3.0, 2.1, 1.38), (0.02, 0.0, 0.94), 62, (720, 960))
        if REVIEW:
            rv = os.path.join(OUT, '_review')
            os.makedirs(rv, exist_ok=True)
            for nm, loc, tgt, lens, res in (
                    ('front', (3.6, 0, 1.0), (0, 0, 0.93), 55, (700, 1000)),
                    ('side', (0, 3.6, 1.0), (0, 0, 0.93), 55, (700, 1000)),
                    ('back', (-3.0, -1.8, 1.3), (-0.05, 0, 1.0), 55, (700, 1000)),
                    ('shoulder', (-0.55, 0.25, 1.95), (0.3, 0.15, 1.0), 30, (900, 700)),
                    ('glove', (0.55, 0.62, 1.05), (0.28, 0.27, 0.92), 50, (900, 700)),
                    ('helmet', (0.75, 0.45, 1.75), (0.0, 0.0, 1.66), 60, (900, 700)),
                    ('boot', (0.8, 0.75, 0.25), (0.05, 0.12, 0.10), 50, (900, 700)),
                    ('chest', (0.9, -0.25, 1.35), (0.15, 0, 1.22), 50, (900, 700))):
                render(scene, cam, os.path.join(rv, nm + '.png'), loc, tgt, lens, res)
        log('rendered', eng)
        render_done = True
    else:
        render_done = False
    scene.camera.location = (3.0, 2.1, 1.38)

    # FBX: only the armature and the skinned mesh, no animation
    for o in scene.objects:
        o.select_set(False)
    ob.select_set(True)
    arm_ob.select_set(True)
    bpy.context.view_layer.objects.active = arm_ob
    fbx_path = os.path.join(OUT, 'Surveyor.fbx')
    fbx_opts = dict(use_selection=True, object_types={'ARMATURE', 'MESH'}, apply_unit_scale=True,
                    apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
                    use_mesh_modifiers=False, mesh_smooth_type='FACE', use_tspace=False, add_leaf_bones=False,
                    primary_bone_axis='Y', secondary_bone_axis='X', use_armature_deform_only=False,
                    armature_nodetype='NULL', bake_anim=False, path_mode='AUTO', embed_textures=False)
    bpy.ops.export_scene.fbx(filepath=fbx_path, **fbx_opts)
    log('exported fbx')

    mats = []
    for i, s in enumerate(B.slots):
        spec = MATS[s]
        mats.append(dict(slot=i, name=s, base_color_linear=vec(spec['c'], 4), roughness=spec['r'],
                         metallic=spec['m'], opacity=spec.get('a', 1.0), surface=spec['kind'], notes=spec['note']))
    with open(os.path.join(OUT, 'Materials.json'), 'w', encoding='utf-8') as fh:
        json.dump(dict(asset='Surveyor', color_space='linear (scene-referred), not sRGB', slots=mats), fh, indent=2)

    skel = dict(
        asset='Surveyor',
        units=dict(blender='metres', unreal='centimetres'),
        axes=dict(blender='+X forward, +Y character left, +Z up',
                  unreal='+X forward, -Y character left (Blender Y negated), +Z up'),
        fbx_export={k: (sorted(v) if isinstance(v, set) else v) for k, v in fbx_opts.items()},
        bones=[dict(name=n, parent=PARENT[n], deform=n != 'root', head_blender_m=vec(J[n]),
                    tail_blender_m=vec(TAIL[n]), roll_deg=round(rolls[n], 3), head_unreal_cm=ue_cm(J[n]))
               for n in BONES],
        bounds=dict(min_blender_m=vec(mn), max_blender_m=vec(mx), size_blender_m=vec(mx - mn),
                    min_unreal_cm=ue_cm(V(mn.x, mx.y, mn.z)), max_unreal_cm=ue_cm(V(mx.x, mn.y, mx.z)),
                    height_m=round(height, 4)),
        reference_points=dict(
            helmet_centre=vec(HC), eye_reference=vec(V(0.055, 0, 1.675)),
            palm_centre_l=vec(WRIST + D_HAND * 0.06 + PN * 0.026),
            palm_centre_r=vec(V((WRIST + D_HAND * 0.06 + PN * 0.026).x, -(WRIST + D_HAND * 0.06 + PN * 0.026).y,
                                (WRIST + D_HAND * 0.06 + PN * 0.026).z)),
            palm_normal_l=vec(PN), thumb_side_l=vec(SV),
            fingertips_l={f: vec(FINGER_PTS[f][0][3]) for f in FINGER_PTS},
            sole_contact_z=0.0),
        material_slots=B.slots,
        validation=validation,
        render=dict(engine=eng, rendered=render_done))

    # re-import the FBX into an empty scene and measure it
    try:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        try:
            import addon_utils
            addon_utils.enable('io_scene_fbx', default_set=True)
        except Exception:
            pass
        bpy.ops.import_scene.fbx(filepath=fbx_path)
        meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
        arms = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE']
        pts = [o.matrix_world @ v.co for o in meshes for v in o.data.vertices]
        names = sorted(b.name for a in arms for b in a.data.bones)
        skel['fbx_reimport'] = dict(
            mesh_objects=len(meshes), armatures=len(arms), bones=len(names),
            bone_names_match=names == sorted(BONES),
            material_slots=[m.name for o in meshes for m in o.data.materials],
            skinned=all(any(md.type == 'ARMATURE' for md in o.modifiers) for o in meshes),
            height_m=round(max(p.z for p in pts) - min(p.z for p in pts), 4),
            min_z_m=round(min(p.z for p in pts), 5))
    except Exception as ex:
        skel['fbx_reimport'] = dict(error=repr(ex))
    log('reimport', skel['fbx_reimport'])
    with open(os.path.join(OUT, 'Skeleton.json'), 'w', encoding='utf-8') as fh:
        json.dump(skel, fh, indent=2)
    log('SURVEYOR_DONE')


if __name__ == '__main__':
    main()
