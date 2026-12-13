"""Measure the closed launch in the Blender delivery, including the actual panel triangulation.

blender -b ArtSource/CrewCabin/CrewCabin.blend --python-exit-code 2 -P Tools/VerifyLaunchSymmetry.py
Append -- --measure --report before.json to inspect a baseline without enforcing tolerances.
"""
import argparse
import json
from pathlib import Path
import sys
import bpy
import numpy as np

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--report', type=Path)
parser.add_argument('--measure', action='store_true')
args = parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
model = Path(bpy.data.filepath)
spec = json.loads(model.with_name('Components.json').read_text())


def lines(name):
    data = bpy.data.objects[name].data
    pos = np.empty(len(data.vertices)*3, dtype='f')
    ix = np.empty(len(data.edges)*2, dtype='i')
    data.vertices.foreach_get('co',pos)
    data.edges.foreach_get('vertices',ix)
    return (pos.reshape(-1,3)+np.array(spec[name]['pivot_m']))[ix.reshape(-1,2)]


# Edges include the seams of independently UV-mapped panels. Intersect the
# edges with each section plane instead of rounding a vertex cloud to bins.
def outer(axis, value, cuts):
    start = axis[:,0]
    delta = axis[:,1]-start
    lower,upper = axis.min(1),axis.max(1)
    a = np.searchsorted(cuts,lower)
    b = np.searchsorted(cuts,upper,side='right')
    valid = (delta!=0) & (a<b)
    repeats = (b-a)[valid]
    edges = np.repeat(np.flatnonzero(valid),repeats)
    offsets = np.cumsum(repeats)-repeats
    samples = np.repeat(a[valid]-offsets,repeats)+np.arange(repeats.sum())
    u = (cuts[samples]-start[edges])/delta[edges]
    v = value[edges,0]+(value[edges,1]-value[edges,0])*u
    out = np.full(len(cuts),-np.inf)
    np.maximum.at(out,samples,v)
    if not np.isfinite(out).all():
        raise RuntimeError('Missing section in assembly')
    return out


def compare(cuts,left,right):
    difference = np.abs(left-right)
    i = int(difference.argmax())
    return dict(sections=len(cuts),max_mm=round(float(difference[i])*1e3,4),
                at_m=round(float(cuts[i]),4),port_m=round(float(left[i]),5),
                starboard_m=round(float(right[i]),5))


hull = lines('CrewFuselage')
assembly = np.concatenate([hull,lines('CrewHatch'),lines('CrewHandle')])
x,y,z = assembly.transpose(2,0,1)
results = {'half_span_m': [round(float(y.max()),5),round(float(-y.min()),5)]}
# Also check the extremities and the wing roots in plan view. Stop just
# short of the two end caps where a single vertex can define the section.
cuts = np.arange(-7.38,8.225,.005)
results['whole_plan'] = compare(cuts,outer(x,y,cuts),outer(x,-y,cuts))
for angle in (0,15,30):
    t = np.radians(angle)
    # The leading edge of the wing ends at x=-0.32, z=1.69.
    cuts = np.arange(-.29,3.08,.005)*np.cos(t)+1.75*np.sin(t)
    axis = x*np.cos(t)+z*np.sin(t)
    left = outer(axis,y,cuts)
    right = outer(axis,-y,cuts)
    row = compare(cuts,left,right)
    # Restrict the width check to the shoulder. Farther forward, the same
    # inclined planes also intersect the narrower raked windscreen.
    shoulder = cuts <= 2.40*np.cos(t)+1.87*np.sin(t)
    row['min_shoulder_half_width_m'] = round(float(np.minimum(left,right)[shoulder].min()),5)
    results['plan_%d'%angle] = row
cuts = np.arange(2.01,11.915,.01)
for label,value,sign in [('leading_edge',x,1),('trailing_edge',x,-1),('upper_wing',z,1),('lower_wing',z,-1)]:
    results[label] = compare(cuts,sign*outer(y,sign*value,cuts),sign*outer(-y,sign*value,cuts))
print('SYMMETRY',json.dumps(results))
if args.report:
    args.report.write_text(json.dumps(results,indent=2)+'\n')
if not args.measure:
    assert abs(y.max()+y.min())<.001
    assert abs(y.max()-11.92)<.001
    assert results['whole_plan']['max_mm']<2.,results['whole_plan']
    for k in ('plan_0','plan_15','plan_30'):
        assert results[k]['max_mm']<1.,results[k]
        # Mirroring a dent to both sides must not pass. The smallest
        # design half-width in the boarding bay is 1.67 m at the fore jamb.
        assert results[k]['min_shoulder_half_width_m']>=1.67,results[k]
    for k in ('leading_edge','trailing_edge','upper_wing','lower_wing'):
        assert results[k]['max_mm']<2.,results[k]
