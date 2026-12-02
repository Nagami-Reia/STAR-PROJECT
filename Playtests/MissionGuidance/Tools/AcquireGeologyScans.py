"""Fetch the measured CC0 rock, sediment and firn scans used by the field materials."""
import concurrent.futures
import hashlib
import json
from pathlib import Path

import requests


ROOT = Path(__file__).resolve().parents[1] / "ArtSource/GeologyScans"
SCANS = {
    "sandy_gravel": "Meridian basalt gravel and transported sediment",
    "dry_ground_rocks": "Ferrum ironstone spoil and fractured dust pans",
    "snow_02": "Rime granular firn cover",
    "dark_rock_02": "Cinder clinker and exposed dark country rock",
    "tiger_rock": "Weathered mineral grain on ironstone and gneiss faces",
    "volcanic_rock_tiles": "Vesicular lava-stone grain for basalt and flow faces",
}
CHANNELS = {"Color": "Diffuse", "Normal": "nor_dx", "ARM": "arm"}
HEADERS = {"User-Agent": "STAR-PROJECT offline geology asset preparation (contact: github.com/zhanbo1208/STAR-PROJECT)"}


def metadata(url):
    response = requests.get(url, headers=HEADERS, timeout=35)
    response.raise_for_status()
    return response.json()


def fetch(asset):
    info = metadata("https://api.polyhaven.com/info/" + asset)
    files = metadata("https://api.polyhaven.com/files/" + asset)
    entry = dict(title=info["name"], author=info["authors"], purpose=SCANS[asset],
                 url="https://polyhaven.com/a/" + asset,
                 scan_size_m=[round(mm / 1000., 5) for mm in info["dimensions"]], maps={})
    for suffix, source in CHANNELS.items():
        file = files[source]["2k"]["jpg"]
        name = "T_" + "".join(s.title() for s in asset.split("_")) + suffix + ".jpg"
        path = ROOT / name
        if not path.exists() or hashlib.md5(path.read_bytes()).hexdigest() != file["md5"]:
            response = requests.get(file["url"], headers=HEADERS, timeout=90)
            response.raise_for_status()
            if hashlib.md5(response.content).hexdigest() != file["md5"]:
                raise ValueError("Source hash mismatch: " + file["url"])
            path.write_bytes(response.content)
        entry["maps"][suffix] = dict(local=name, url=file["url"], md5=file["md5"])
    print(asset, entry["scan_size_m"], flush=True)
    return asset, entry


if __name__ == "__main__":
    ROOT.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        records = dict(pool.map(fetch, SCANS))
    result = dict(license="CC0-1.0", rights="https://polyhaven.com/license",
                  deed="https://creativecommons.org/publicdomain/zero/1.0/",
                  packed_channels="Red ambient occlusion, green roughness, blue metallic. Normals use DirectX green.",
                  scans=records)
    (ROOT / "Sources.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
