"""Extract the operator's registered portrait and textile relief from the crew reference plate."""
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

from OperatorHead import NECK_ROWS, PIXEL_M, ROW_MIN, ROW_MAX, neck_surface, surface


ROOT = Path(__file__).resolve().parent
OUTPUT = ROOT / "Finishes"
PLATE = ROOT.parent / "ReferencePlates/Crew/operator-and-covercloth.png"


def bake_portrait(image):
    # Unwrap both registered views on the same surface that is exported to UE.
    # Blend at the temples, where neither view needs to supply an eye or a lip.
    width, height = 2048, 512
    source = np.asarray(image, dtype=np.float32)
    result = np.empty((height, width, 3), dtype=np.uint8)
    azimuth = (np.arange(width)[None, :] + .5) * (2.*np.pi/width) - np.pi
    side = np.clip((np.abs(azimuth)-np.deg2rad(51.))/np.deg2rad(28.), 0., 1.)
    side = side**2*(3.-2.*side)
    for start in range(0, height, 32):
        atlas_rows = np.arange(start, start+32)[:, None]+.5
        rows = np.clip(atlas_rows, ROW_MIN, ROW_MAX)
        x, y, _ = surface(azimuth, rows)
        neck_rows = np.clip(atlas_rows, NECK_ROWS[0], NECK_ROWS[-1])
        nx, ny, _ = neck_surface(azimuth, neck_rows)
        throat = atlas_rows >= NECK_ROWS[0]
        x, y = np.where(throat,nx,x), np.where(throat,ny*.90,y)
        portrait_rows = np.where(throat, 461.+(neck_rows-454.)*48./57., rows)
        v = np.broadcast_to(portrait_rows, x.shape)-.5
        front_xy = np.stack((v, 385.+y/PIXEL_M-.5))
        side_xy = np.stack((v, 948.+(.123-x)/PIXEL_M-.5))
        for k in range(3):
            front = map_coordinates(source[:, :, k], front_xy, order=1, mode="nearest")
            profile = map_coordinates(source[:, :, k], side_xy, order=1, mode="nearest")
            result[start:start+32, :, k] = np.rint(front*(1.-side)+profile*side)
    Image.fromarray(result).save(OUTPUT / "T_OperatorPortrait.png")


def bake_textile(patch, name):
    rgb = np.asarray(patch.resize((512, 512), Image.Resampling.LANCZOS), dtype=float) / 255.
    y = rgb @ np.array([.2126, .7152, .0722])
    # Remove the light gradient of the plate, retaining fold-sized variations and regolith wear.
    light = gaussian_filter(y, 50)
    signal = .62 * (y / np.maximum(light, .06) - 1.) + .38 * (y / np.mean(y) - 1.)
    for border in (0, 1):
        plane = np.swapaxes(signal, border, 0)
        delta = (plane[0] - plane[-1]) / 2.
        for i in range(25):
            blend = .5 + .5 * np.cos(np.pi * i / 25)
            plane[i] -= delta * blend
            plane[-1-i] += delta * blend
    grain = np.uint8(np.clip(.5 + signal * .71, 0., 1.) * 255)
    Image.fromarray(np.repeat(grain[..., None], 3, axis=2)).save(OUTPUT / ("T_" + name + "Grain.png"))
    folds = gaussian_filter(signal, 2., mode="wrap") * 4.0 + gaussian_filter(signal, .65, mode="wrap") * .63
    dy, dx = np.gradient(folds)
    normal = np.stack((-2.3 * dx, 2.3 * dy, np.ones_like(dx)), axis=2)
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    Image.fromarray(np.uint8((.5 + .5 * normal) * 255)).save(OUTPUT / ("T_" + name + "Normal.png"))


if __name__ == "__main__":
    OUTPUT.mkdir(exist_ok=True)
    with Image.open(PLATE) as image:
        image = image.convert("RGB").resize((1536, 1024), Image.Resampling.LANCZOS)
        bake_portrait(image)
        bake_textile(image.crop((9, 520, 758, 1016)), "FieldCover")
        bake_textile(image.crop((780, 523, 1450, 947)), "KneeGuard")
