"""Bake the postal inscription using the municipal frontage's enamel and mineral surface samples."""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "PromenadeFrontage"
PLATE = ROOT.parent / "ReferencePlates/Worlds/meridian-frontage.png"


def prepare():
    OUT.mkdir(exist_ok=True)
    pic = Image.open(PLATE).convert("RGB")
    w,h = pic.size
    crop = pic.crop((int(.880*w),int(.837*h),int(.970*w),int(.889*h)))
    target = (1536,128)
    pigment = np.asarray(crop.resize(target, Image.Resampling.BICUBIC), dtype=float)
    shade = pigment.mean(axis=-1, keepdims=True)
    ink = np.clip(np.array([177.,172.,151.]) + (shade-np.median(shade))*.24, 75,221)
    rng = np.random.default_rng(12037)
    ink += rng.normal(0.,2.1,ink.shape[:2])[:,:,None]
    panel = Image.fromarray(np.uint8(np.clip(ink,0,255)))
    draw = ImageDraw.Draw(panel)
    font = ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf",91)
    draw.text((target[0]*.5,63),"POST AND PARCEL",font=font,anchor="mm",fill=(53,57,48),stroke_width=0)
    for _ in range(1050):
        x,y=rng.integers([0,0],[1536,128])
        if y<11 or y>117 or rng.random()<.12:
            draw.line((x,y,x+rng.integers(1,5),y),fill=(139,135,116),width=1)
    panel.save(OUT/"PostFascia.png")


if __name__=="__main__":prepare()
