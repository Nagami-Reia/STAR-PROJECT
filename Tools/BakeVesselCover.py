"""Bake a 72 x 36 cm removable equipment cover. Linear masks pack roughness and metalness."""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

out = Path(__file__).resolve().parents[1] / "ArtSource/Vessel"
out.mkdir(exist_ok=True)
w, h = 1024, 512
y, x = np.mgrid[:h, :w]
rng = np.random.default_rng(674)
grain = rng.normal(0, 1, (h, w))
edge = np.minimum.reduce([x, w-1-x, y, h-1-y])
chip = (edge < 3 + 1.6*np.sin(x*.024+y*.016)) & (grain > -.35)
height = .10*grain - 1.8*np.exp(-((edge-10)/1.7)**2)
rough = .47 + grain*.021
metal = np.full((h,w), .24)
color = np.array([72.,87.,91.]) + grain[:,:,None]*1.9
# Each captive screw has a dished seat, flush head and a straight screwdriver slot.
for cx in (41,w-42):
    for cy in (39,h-40):
        dx,dy = x-cx,y-cy
        radius = np.hypot(dx,dy)
        height -= 6*np.exp(-((radius-9)/3)**2)
        slot = (abs(dx*.4+dy*.92)<1.6) & (radius<6.5)
        height[slot] -= 3
        metal[radius<12] = .87
        rough[radius<12] = .32
        color[radius<12] = [119,128,131]
        color[slot] = [37,40,42]
# Shallow service-tool scratches congregate at the fasteners.
for _ in range(140):
    cx = rng.choice([40,w-40])+rng.normal(0,35)
    cy = rng.choice([40,h-40])+rng.normal(0,20)
    length = rng.uniform(4,38)
    line = (abs(y-cy-(x-cx)*.3)<.8) & (abs(x-cx)<length)
    rough[line] -= .09
    height[line] -= .55
metal[chip] = .8
rough[chip] = .33
color[chip] = [140,142,138]
img = Image.fromarray(np.uint8(np.clip(color,0,255)))
draw = ImageDraw.Draw(img)
font = ImageFont.truetype("C:/Windows/Fonts/consolab.ttf",31)
draw.text((83,64),"ACCESS  /  04",font=font,fill=(184,192,179))
draw.rectangle((85,107,263,110),fill=(166,142,82))
for i in range(5):
    draw.rectangle((85+i*14,429,91+i*14,435),fill=(169,149,88))
img.save(out/"T_ServiceCover.png")
dy,dx=np.gradient(height)
normal=np.stack((-dx,dy,np.ones_like(dx)),axis=-1)
normal/=np.linalg.norm(normal,axis=2,keepdims=True)
Image.fromarray(np.uint8((normal*.5+.5)*255)).save(out/"T_ServiceCoverNormal.png")
Image.fromarray(np.uint8(255*np.clip(np.stack((rough,metal,np.zeros_like(rough)),axis=2),0,1))).save(out/"T_ServiceCoverMasks.png")
