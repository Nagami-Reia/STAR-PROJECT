"""Register the visible basalt joints in a Blender OBJ with the report's core section."""
import argparse
import itertools
import json
import math
from pathlib import Path
import re
import statistics


PROJECT = Path(__file__).resolve().parents[1]
BASE = -.035
# The printed plan stores its X and Y coordinates to the nearest millimetre.
AXIS_TOLERANCE = .000501
PLAN_TOLERANCE = math.sqrt(2) * AXIS_TOLERANCE
CORE_SAMPLE_SPACING = .00025
CORE_WALL_TOLERANCE = .0005


def read_report(path):
    text = path.read_text(encoding="utf-8-sig")
    counts = re.search(r"ColumnSides\[\]\s*=\s*\{([^}]+)", text)[1]
    sides = [int(n) for n in counts.replace(",", " ").split()]
    coords = re.search(r"ColumnXY\[\]\s*=\s*\{([^}]+)", text)[1]
    values = [float(n) for n in re.findall(r"([-+]?\d+\.\d+)f", coords)]
    points = list(zip(values[::2], values[1::2]))
    if len(points) != 244 or sum(sides) != len(points) or len(sides) != 42:
        raise ValueError("Expected the 42 source columns with 244 recorded corners")
    offsets = list(itertools.accumulate([0, *sides]))
    rings = [points[a:b] for a, b in zip(offsets, offsets[1:])]
    junction = re.search(r"BoreJunction\[3\] = \{ (.+?) \};", text)[1]
    corners = [tuple(map(int, pair)) for pair in re.findall(r"\{\s*(\d+),\s*(\d+)\s*\}", junction)]
    diameter = float(re.search(r"CoreDiameterM = ([.\d]+)f", text)[1])
    return rings, corners, diameter


def slice_walls(path):
    vertices, segments = [], []
    if not 0 < path.stat().st_size <= 4 * 1024 * 1024:
        raise ValueError("Quarry OBJ is outside the game's size limit")
    face_count = 0
    # Slice one micron above the base to intersect the walls without picking up cap triangulation.
    height = BASE + 1e-6
    for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        fields = line.split()
        if not fields or fields[0].startswith("#"):
            continue
        if len(fields) != 4 or fields[0] not in ("v", "f"):
            raise ValueError(f"Unsupported game OBJ record on line {number}: {line[:80]}")
        if fields[0] == "v":
            point = tuple(map(float, fields[1:]))
            radius = math.hypot(*point)
            if not math.isfinite(radius) or radius > 25. or len(vertices) >= 16384:
                raise ValueError(f"Vertex outside game import limits on line {number}")
            vertices.append(point)
            continue
        indices = [int(index) for index in fields[1:]]
        face_count += 1
        if min(indices) < 1 or max(indices) > len(vertices) or face_count > 32768:
            raise ValueError(f"Triangle outside game import limits on line {number}")
        triangle = [vertices[index-1] for index in indices]
        cut = []
        for a, b in zip(triangle, triangle[1:] + triangle[:1]):
            if (a[2] > height) == (b[2] > height):
                continue
            t = (height-a[2]) / (b[2]-a[2])
            cut.append((a[0]+t*(b[0]-a[0]), a[1]+t*(b[1]-a[1])))
        if len(cut) == 2 and cut[0] != cut[1]:
            segments.append(tuple(cut))
    if not segments:
        raise ValueError("The OBJ has no upright faces at the report section")
    corners = [p[:2] for p in vertices if abs(p[2]-BASE) < 1e-8]
    return segments, corners or list(itertools.chain.from_iterable(segments))


def distance_to_segment(point, a, b):
    dx, dy = b[0]-a[0], b[1]-a[1]
    squared = dx*dx + dy*dy
    if not squared:
        return math.dist(point, a)
    t = max(0., min(1., ((point[0]-a[0])*dx+(point[1]-a[1])*dy) / squared))
    return math.hypot(point[0]-a[0]-t*dx, point[1]-a[1]-t*dy)


def measure_bore_walls(segments, reference, centre, radius):
    # Clip the actual mesh section to the physical specimen. The loose blocks
    # surrounding the source columns are outside the core shown on the report.
    nearby = [(a, b) for a, b in reference
              if distance_to_segment(centre, a, b) <= radius + PLAN_TOLERANCE]
    if not nearby:
        raise ValueError("The reference has no joints in the specimen")
    measured = []
    for a, b in segments:
        dx, dy = b[0]-a[0], b[1]-a[1]
        length = math.hypot(dx, dy)
        if not length:
            continue
        ux, uy = dx/length, dy/length
        x, y = centre[0]-a[0], centre[1]-a[1]
        along = x*ux + y*uy
        across = abs(x*uy - y*ux)
        if across > radius:
            continue
        half_chord = math.sqrt((radius-across)*(radius+across))
        start, end = max(0., along-half_chord), min(length, along+half_chord)
        if start > end:
            continue
        steps = max(1, math.ceil((end-start)/CORE_SAMPLE_SPACING))
        for i in range(steps+1):
            s = start + (end-start)*i/steps
            point = (a[0]+s*ux, a[1]+s*uy)
            measured.append(min(distance_to_segment(point, p, q) for p, q in nearby))
    if not measured:
        raise ValueError("The specimen contains no source-column walls")
    return len(measured), max(measured)


def compare(report, model):
    drawn, junction, diameter = read_report(report)
    segments, corners = slice_walls(model)
    rings = []
    maximum_axis_error, maximum_wall_error = 0., 0.
    for ring in drawn:
        actual = []
        for a, b in zip(ring, ring[1:] + ring[:1]):
            nearest = min(corners, key=lambda p: math.dist(a, p))
            maximum_axis_error = max(maximum_axis_error, abs(a[0]-nearest[0]), abs(a[1]-nearest[1]))
            actual.append(nearest)
            for t in (0., .25, .5, .75):
                point = (a[0]+t*(b[0]-a[0]), a[1]+t*(b[1]-a[1]))
                error = min(distance_to_segment(point, s, e) for s, e in segments)
                maximum_wall_error = max(maximum_wall_error, error)
        rings.append(actual)
    if maximum_axis_error > AXIS_TOLERANCE or maximum_wall_error > PLAN_TOLERANCE:
        raise ValueError(f"Basalt differs from the report: corner {maximum_axis_error*1000:.3f} mm per axis, "
                         f"wall {maximum_wall_error*1000:.3f} mm")
    centre = tuple(map(statistics.mean, zip(*(rings[c][i] for c, i in junction))))
    distances = [min(distance_to_segment(centre, a, b) for a, b in zip(ring, ring[1:]+ring[:1]))
                 for ring in rings]
    intersected = [c for c, distance in enumerate(distances) if distance < diameter/2]
    if intersected != [c for c, _ in junction] or diameter != .18:
        raise ValueError(f"The {diameter:g} m bore intersects columns {intersected}")
    printed = [(a, b) for ring in drawn for a, b in zip(ring, ring[1:] + ring[:1])]
    physical_samples, extra = measure_bore_walls(segments, printed, centre, diameter/2)
    printed_samples, missing = measure_bore_walls(printed, segments, centre, diameter/2)
    if max(extra, missing) > CORE_WALL_TOLERANCE:
        raise ValueError(f"Joint mismatch in 18 cm core: physical to printed {extra*1000:.3f} mm; "
                         f"printed to physical {missing*1000:.3f} mm")
    return dict(columns=len(rings), base_vertices=sum(map(len, rings)),
                maximum_coordinate_error_m=maximum_axis_error, maximum_wall_error_m=maximum_wall_error,
                bore_diameter_m=diameter, junction_centre_in_source_m=centre, intersected_column_indices=intersected,
                next_nearest_other_column_m=min(d for c, d in enumerate(distances) if c not in intersected),
                core_wall_spacing_m=CORE_SAMPLE_SPACING, core_wall_tolerance_m=CORE_WALL_TOLERANCE,
                core_physical_samples=physical_samples,
                core_printed_samples=printed_samples, core_physical_to_printed_error_m=extra,
                core_printed_to_physical_error_m=missing)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, default=PROJECT/"Source/StarProject/SurveyReportView.cpp")
    parser.add_argument("--obj", type=Path, default=PROJECT/"Content/SurveyData/QuarryBasalt.obj")
    parser.add_argument("--output", type=Path, help="Also save the measurements as JSON at this path")
    args = parser.parse_args()
    receipt = compare(args.report, args.obj)
    result = json.dumps(receipt, indent=2)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(result+"\n", encoding="utf-8")
    print(result)
