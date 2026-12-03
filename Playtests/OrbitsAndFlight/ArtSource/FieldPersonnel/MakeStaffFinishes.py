"""Cut tileable workwear finishes for the civilian field staff from the approved crew reference plate.

Source: ArtSource/ReferencePlates/Crew/operator-and-covercloth.png (lower-left: ivory twill coverall,
lower-right: graphite rubberised reinforcement, upper panels: graphite communications cap).

Writes ArtSource/FieldPersonnel/Finishes/T_Staff*.png. Run with any Python 3 that has Pillow + numpy:
  python ArtSource/FieldPersonnel/MakeStaffFinishes.py
"""
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

HERE = Path(__file__).resolve().parent
PLATE = HERE.parents[0] / "ReferencePlates" / "Crew" / "operator-and-covercloth.png"
OUT = HERE / "Finishes"


def tileable(a):
    """Wrap a patch by blending it with its half-offset copy using smooth separable weights."""
    h, w, _ = a.shape
    shifted = np.roll(np.roll(a, h // 2, 0), w // 2, 1)
    wy = np.sin(np.linspace(0, np.pi, h))[:, None] ** 2
    wx = np.sin(np.linspace(0, np.pi, w))[None, :] ** 2
    keep = (wy * wx)[..., None]
    return a * keep + shifted * (1 - keep)


def flatten_light(a, radius):
    """Divide out the studio light and broad folds so only the cloth grain and fine soiling remain."""
    img = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    low = np.asarray(img.filter(ImageFilter.GaussianBlur(radius)), dtype=np.float32)
    mean = a.reshape(-1, 3).mean(0)
    return a / np.maximum(low, 1) * mean


def normal_from_height(gray, strength):
    gy, gx = np.gradient(gray / 255.0)
    n = np.dstack((-gx * strength * 8, -gy * strength * 8, np.ones_like(gray)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return ((n * .5 + .5) * 255).astype(np.uint8)


def patch(box, name, size=512, radius=10, strength=2.2):
    plate = Image.open(PLATE).convert("RGB")
    a = np.asarray(plate.crop(box).resize((size, size), Image.LANCZOS), dtype=np.float32)
    a = tileable(flatten_light(a, radius))
    rgb = np.clip(a, 0, 255).astype(np.uint8)
    Image.fromarray(rgb).save(OUT / f"T_Staff{name}Grain.png")
    gray = np.asarray(Image.fromarray(rgb).convert("L").filter(ImageFilter.GaussianBlur(.6)), dtype=np.float32)
    Image.fromarray(normal_from_height(gray, strength)).save(OUT / f"T_Staff{name}Normal.png")
    return rgb.reshape(-1, 3).mean(0) / 255.0


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    # Plain cloth between the stitched darts of each plate panel.
    twill = patch((150, 860, 400, 1010), "Twill", size=512, radius=9)
    rubber = patch((1180, 860, 1430, 1010), "Rubber", size=512, radius=9, strength=3.0)
    cap = patch((330, 30, 450, 110), "CapMesh", size=256, radius=6, strength=2.6)
    srgb = lambda c: [round(float(v), 4) for v in c]
    (OUT / "StaffFinishes.txt").write_text(
        "Plate-average sRGB colours of the staff finishes (tints are set in Tools/ImportFieldPersonnel.py)\n"
        f"twill {srgb(twill)}\nrubber {srgb(rubber)}\ncap {srgb(cap)}\n", encoding="utf-8")
    print("twill", srgb(twill), "rubber", srgb(rubber), "cap", srgb(cap))


if __name__ == "__main__":
    main()
