"""Download the measured Poly Haven surface scans used by the public buildings."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import md5
import json
from pathlib import Path
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parent
SETS = {"Precast": "precast_concrete_wall", "Cladding": "corrugated_iron_02",
        "Oxide": "rusty_painted_metal", "Deck": "metal_plate_02",
        "Limestone": "white_sandstone_blocks_02", "Grate": "metal_grate_rusty"}
CHANNELS = {"Color": ("Diffuse", "jpg"), "Normal": ("nor_dx", "png"), "ORM": ("arm", "jpg")}


def read(url):
    return urlopen(Request(url, headers={"User-Agent": "StarProject architecture asset build"}), timeout=45).read()


def fetch(pair):
    name, slug = pair
    info = json.loads(read("https://api.polyhaven.com/info/" + slug))
    files = json.loads(read("https://api.polyhaven.com/files/" + slug))
    maps = {}
    for channel, (key, extension) in CHANNELS.items():
        item = files[key]["2k"][extension]
        output = ROOT/"Finishes"/f"T_{name}{channel}.{extension}"
        if not output.exists() or md5(output.read_bytes()).hexdigest() != item["md5"]:
            payload = read(item["url"])
            if md5(payload).hexdigest() != item["md5"]:
                raise ValueError(f"Invalid digest for {output.name}")
            output.write_bytes(payload)
        maps[channel] = {"file": output.name, "md5": item["md5"]}
    return name, dict(asset=slug, url="https://polyhaven.com/a/"+slug, license="CC0-1.0",
                      authors=info.get("authors", {}), tile_metres=[v/1000. for v in info["dimensions"]], maps=maps)


if __name__ == "__main__":
    (ROOT/"Finishes").mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=4) as pool:
        materials = dict(pool.map(fetch, SETS.items()))
    (ROOT/"Finishes.json").write_text(json.dumps(materials, indent=2)+"\n", encoding="utf-8")
