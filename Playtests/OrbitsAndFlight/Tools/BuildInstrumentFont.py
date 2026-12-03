"""Derive the flight-instrument face from JetBrains Mono (SIL OFL 1.1).

Blends Regular and Bold to a medium stroke and opens the dotted zero so a fast
changing column of digits keeps one even texture.
Usage: python Tools/BuildInstrumentFont.py <folder with JetBrainsMono-Regular/Bold.ttf and JetBrainsMono-OFL.txt>
"""
import shutil
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._g_l_y_f import GlyphCoordinates

WEIGHT = .42
source = Path(sys.argv[1])
target = Path(__file__).resolve().parents[1] / "Content/SurveyData/Fonts"
target.mkdir(parents=True, exist_ok=True)
text = "".join(map(chr, range(0x20, 0x7f))) + "°±×–—…³²"


def load(name):
    font = TTFont(source / name)
    options = subset.Options(layout_features=[], hinting=False, notdef_outline=True)
    tool = subset.Subsetter(options)
    tool.populate(text=text)
    tool.subset(font)
    return font


font, bold = load("JetBrainsMono-Regular.ttf"), load("JetBrainsMono-Bold.ttf")
glyphs, heavy = font["glyf"], bold["glyf"]
for name in font.getGlyphOrder():
    a, b = glyphs[name], heavy[name]
    if a.numberOfContours <= 0:
        continue
    if a.endPtsOfContours != b.endPtsOfContours:
        raise SystemExit(f"{name} has different outlines in the two weights")
    a.coordinates = GlyphCoordinates([(round(x + (u - x) * WEIGHT), round(y + (v - y) * WEIGHT))
                                      for (x, y), (u, v) in zip(a.coordinates, b.coordinates)])

# Keep the two rings of the zero and drop the contour nested inside the counter.
zero = glyphs["zero"]
starts = [0] + [e + 1 for e in zero.endPtsOfContours[:-1]]
rings = [(s, e + 1) for s, e in zip(starts, zero.endPtsOfContours)]
height = lambda r: max(y for _, y in zero.coordinates[r[0]:r[1]]) - min(y for _, y in zero.coordinates[r[0]:r[1]])
rings = sorted(sorted(rings, key=height, reverse=True)[:2])
points, flags, ends = [], bytearray(), []
for s, e in rings:
    points += zero.coordinates[s:e]
    flags += zero.flags[s:e]
    ends.append(len(points) - 1)
zero.coordinates, zero.flags, zero.endPtsOfContours = GlyphCoordinates(points), flags, ends
zero.numberOfContours = len(ends)
for name in font.getGlyphOrder():
    glyphs[name].recalcBounds(glyphs)

for record in font["name"].names:
    family = {1: "Survey Instrument", 3: "SurveyInstrument-1.0", 4: "Survey Instrument", 6: "SurveyInstrument-Regular", 16: "Survey Instrument"}
    if record.nameID in family:
        record.string = family[record.nameID]
font.save(target / "SurveyInstrument.ttf")
shutil.copy(source / "JetBrainsMono-OFL.txt", target / "SurveyInstrument-OFL.txt")
print("wrote", target / "SurveyInstrument.ttf")
