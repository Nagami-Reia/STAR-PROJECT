"""Sync the offline atlas from QuantumBeaconNetwork's -MeridianBeaconExport JSON."""

import argparse
import json
import math
from pathlib import Path
import re
from tempfile import TemporaryDirectory


ATLAS = Path(__file__).resolve().parents[1] / "StarChart" / "orbit editor"


def read_catalog(path, bodies):
    stations = {b["id"] for b in bodies if b["parent"] == "meridian" and b["kind"] == "station"}
    entries = json.loads(path.read_text(encoding="utf-8-sig"))
    if not isinstance(entries, list):
        raise ValueError("Expected a JSON array from -MeridianBeaconExport")
    ids, orbits = set(), set()
    for row in entries:
        source, kind = row["id"], row["kind"]
        if not source or source in ids or not row["name"].strip():
            raise ValueError(f"Invalid or duplicate runtime beacon: {source}")
        ids.add(source)
        if kind not in {"city", "site", "survey", "freight", "station", "om", "arrival"}:
            raise ValueError(f"Unknown beacon kind at {source}: {kind}")
        if (kind == "arrival" or source.startswith("Planet/")) and (kind, source) != ("arrival", "Planet/meridian"):
            raise ValueError(f"Unexpected planetary arrival: {source}")
        orbit = row.get("orbitId")
        if orbit is not None:
            if orbit not in stations or orbit in orbits or kind not in {"om", "station"}:
                raise ValueError(f"Invalid Meridian orbit for {source}: {orbit}")
            orbits.add(orbit)
        if not -90 <= row["lat"] <= 90 or not -180 <= row["lon"] <= 180 or not math.isfinite(row["altKm"]):
            raise ValueError(f"Invalid coordinates at {source}")
        for field, digits in (("lat", 8), ("lon", 8), ("altKm", 6)):
            value = round(row[field], digits)
            row[field] = int(value) if value == int(value) else value
    if "Planet/meridian" not in ids or "Quantum/City" not in ids:
        raise ValueError("The export must include Meridian's planetary arrival and city beacon")
    return entries


def rows_json(rows, indent):
    pad = " " * indent
    return "[\n" + ",\n".join(pad + "  " + json.dumps(row, ensure_ascii=False) for row in rows) + "\n" + pad + "]"


def replace_script(html, name, payload):
    block = re.compile(r'(<script id="' + re.escape(name) + r'" type="application/json">)(.*?)(</script>)', re.S)
    matches = list(block.finditer(html))
    if len(matches) != 1:
        raise ValueError(f"Expected one embedded atlas block named {name}")
    match = matches[0]
    if json.loads(match[2]) == json.loads(payload):
        return html
    return html[:match.start(2)] + "\n" + payload.replace("<", "\\u003c") + "\n" + html[match.end(2):]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("export", type=Path)
    parser.add_argument("--check", action="store_true", help="verify the published files without writing")
    args = parser.parse_args()

    chart_path, html_path = ATLAS / "farstar-atlas.json", ATLAS / "index.html"
    chart = json.loads(chart_path.read_text(encoding="utf-8"))
    entries = read_catalog(args.export, chart["bodies"])
    chart.pop("meridianBeacons", None)
    chart_text = (json.dumps(chart, ensure_ascii=False, indent=2)[:-2] +
                  ',\n  "meridianBeacons": {\n    "epochSeconds": 0,\n    "entries": ' +
                  rows_json(entries, 4) + "\n  }\n}\n")

    html = html_path.read_text(encoding="utf-8")
    fixed = [row for row in entries if "orbitId" not in row and row["kind"] != "arrival"]
    orbital = [row for row in entries if "orbitId" in row or row["kind"] == "arrival"]
    navigation = ('{\n  "bodies": ' + rows_json(chart["bodies"], 2) +
                  ',\n  "orbitalBeacons": ' + rows_json(orbital, 2) + "\n}")
    html = replace_script(html, "meridian-beacons", rows_json(fixed, 0))
    html = replace_script(html, "game-navigation", navigation)

    files = {chart_path: chart_text, html_path: html}
    updates = {path: content for path, content in files.items() if content != path.read_text(encoding="utf-8")}
    if updates:
        if args.check:
            parser.exit(1, "Out of sync: " + ", ".join(p.name for p in updates) + "\n")
        with TemporaryDirectory(dir=ATLAS) as stage:
            for path, content in updates.items():
                with (Path(stage) / path.name).open("w", encoding="utf-8", newline="\n") as out:
                    out.write(content)
            for path in updates:
                (Path(stage) / path.name).replace(path)
    print(f"{len(entries)} Meridian beacons verified against {args.export}")


if __name__ == "__main__":
    main()
