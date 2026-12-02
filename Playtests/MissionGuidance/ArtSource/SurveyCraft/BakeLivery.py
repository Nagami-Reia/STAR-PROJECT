"""Bake the launch's starboard paint, lap joints and fasteners in pilot-frame metres."""
from pathlib import Path
import math
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, map_coordinates

HERE = Path(__file__).resolve().parent
REFERENCE = HERE.parent / "ReferencePlates/Ship/starboard-skin.png"
OUT = HERE / "Finishes"
W, H = 2048, 1024
import json
LEFT, RIGHT, FLOOR, CROWN = -7.41, json.loads((HERE/"Geometry.json").read_text())["hull"][-1][0], -1.18, 3.60
PITCH = (RIGHT - LEFT) / W

def project(x, z):
    return ((x-LEFT)/(RIGHT-LEFT)*W, (CROWN-z)/(CROWN-FLOOR)*H)

def bake():
    OUT.mkdir(exist_ok=True)
    art = np.asarray(Image.open(REFERENCE).convert("RGB").resize((2172,724)), dtype=float)/255.
    # These paint-only areas are individually visible on the neutral-light orthographic plate.
    crops = [(887,493,1165,557),(1218,291,1344,490),(479,278,704,339),(597,245,786,308)]
    swatches = [art[y0:y1,x0:x1].copy() for x0,y0,x1,y1 in crops]
    rng = np.random.default_rng(428)
    col = np.empty((H,W,3),dtype=float)
    height = Image.new("L",(W,H),color=145)
    heights = ImageDraw.Draw(height)
    zcuts = [FLOOR,-.79,-.35,.09,.54,1.03,1.51,2.02,2.56,3.05,CROWN]
    for row,(lo,hi) in enumerate(zip(zcuts,zcuts[1:])):
        xcuts=[LEFT]
        while xcuts[-1] < RIGHT-.65:
            xcuts.append(min(RIGHT,xcuts[-1]+rng.uniform(.62,1.13)))
        if xcuts[-1] != RIGHT:xcuts.append(RIGHT)
        for j,(a,b) in enumerate(zip(xcuts,xcuts[1:])):
            x0,y0=map(round,project(a,hi));x1,y1=map(round,project(b,lo))
            sh=(y1-y0,x1-x0)
            if min(sh)<1:continue
            tile=swatches[(j+row*3)%len(swatches)]
            yy,xx=np.indices(sh)
            u=(xx*(.91+.13*rng.random())+rng.uniform(0,200))%(tile.shape[1]*2-2)
            v=(yy*(.90+.14*rng.random())+rng.uniform(0,170))%(tile.shape[0]*2-2)
            u=np.minimum(u,2*tile.shape[1]-2-u);v=np.minimum(v,2*tile.shape[0]-2-v)
            sample=np.stack([map_coordinates(tile[...,i],[v,u],order=1,mode="reflect") for i in range(3)],axis=2)
            med=np.median(sample,axis=(0,1))
            field=(sample-med)*.88+np.array([.785,.726,.633])+rng.uniform(-.025,.027)
            col[y0:y1,x0:x1]=np.clip(field,.09,.98)
            heights.line((x0,y0,x1,y0),fill=95,width=2);heights.line((x0,y0,x0,y1),fill=92,width=2)
            for px in range(x0+9,x1-6,33):
                cy=y0+5
                heights.ellipse((px-1,cy-1,px+1,cy+1),fill=65)
            for py in range(y0+12,y1-8,35):
                cx=x0+5
                heights.ellipse((cx-1,py-1,cx+1,py+1),fill=65)
    livery=Image.new("L",(W,H));paint=ImageDraw.Draw(livery)
    from TraceAirframe import on_side
    contours=[
        ([(250,101),(282,91),(302,96),(286,105),(259,114)],-1.58),
        ([(353,99),(356,78),(384,71),(421,88),(396,91)],-1.40),
        ([(274,60),(303,49),(373,32),(363,43),(312,59)],-1.05)]
    for coords,side in contours:
        points=[on_side(u,v,side) for u,v in coords]
        paint.polygon([project(x,z) for x,_,z in points],fill=255)
    paint.rectangle([project(.355,1.80),project(1.40,-.285)],fill=0)
    relief=np.asarray(height)/255.;mask=np.asarray(livery)/255.
    seed=col[:,:,0]-.785
    chip=np.clip((np.abs(seed)-.128)*5.2,0.,.78)
    red=np.clip(np.array([.58,.212,.139])+seed[:,:,None]*.75,.04,.90)
    opacity=(mask*(1-chip))[:,:,None]
    result=col*(1-opacity)+red*opacity
    result*=np.clip(1.+(relief-145./255.)*.72,.56,1.02)[:,:,None]
    Image.fromarray(np.uint8(np.clip(result,0,1)*255)).save(OUT/"T_AirframeSkin.png",optimize=True)
    grain=gaussian_filter(seed,.65)*.32+gaussian_filter(relief,.73)*.74
    dy,dx=np.gradient(grain)
    n=np.stack((-dx*3.3,dy*3.3,np.ones_like(dx)),axis=-1);n/=np.linalg.norm(n,axis=2,keepdims=True)
    Image.fromarray(np.uint8(np.clip(n*.5+.5,0,1)*255)).save(OUT/"T_AirframeSkinNormal.png",optimize=True)
def bake_wing():
    """Unwrap just the enamel between the pictured spars, indexed by rib station and chord."""
    from PIL import ImageFilter
    from TraceAirframe import HERE
    import json
    plan=np.asarray(Image.open(HERE.parent/"ReferencePlates/Ship/exterior.png").convert("RGB").crop((0,562,757,1024)), dtype=float)/255.
    # Each rib records the plate X and the two boundaries of painted metal in that vertical column.
    ribs=np.array([[1.38,306,149,228],[2.18,280,158,224],[3.41,252,159,218],
       [4.8,214,146,207],[6.32,171,128,189],[7.56,138,113,165],[8.84,108,100,145],
       [9.97,78,88,125],[11.22,46,76,100],[11.85,28,73,84],[12.16,23,74,78]],float)
    h,w=512,2048
    v,u=np.indices((h,w),dtype=float);ys=1.38+(12.16-1.38)*u/(w-1)
    xp,back,front=[np.interp(ys,ribs[:,0],ribs[:,i]) for i in (1,2,3)]
    yp=back+(front-back)*(.028+.943*v/(h-1))
    colors=np.stack([map_coordinates(plan[:,:,j],[yp,xp],order=1,mode="nearest") for j in range(3)],axis=-1)
    grain=np.asarray(Image.open(OUT/"T_OleoGrain.png").convert("L").resize((512,512)),float)/255.-.5
    grain=np.tile(grain,(1,4))
    colors=np.clip(colors+grain[:,:,None]*.15,0.,1.)
    Image.fromarray(np.uint8(np.round(colors*255))).save(OUT/"T_WingSkin.png",optimize=True)
    light=colors@np.array([.2126,.7152,.0722])
    dy,dx=np.gradient(gaussian_filter(light,.68))
    n=np.stack((-dx*3.1,dy*1.9,np.ones_like(dx)),axis=-1);n/=np.linalg.norm(n,axis=2,keepdims=True)
    Image.fromarray(np.uint8((n*.5+.5)*255)).save(OUT/"T_WingSkinNormal.png",optimize=True)


def bake_oleo():
    plate = Image.open(REFERENCE.with_name("landing-gear.png")).convert("RGB")
    # Four corners on the enamel guard of the near leg, avoiding exposed chrome and the casting edge.
    sample = plate.transform((256, 256), Image.Transform.QUAD,
                             (452, 392, 534, 541, 643, 500, 551, 358), Image.Resampling.BICUBIC)
    rgb = np.array(sample, dtype=float) / 255.
    luminance = rgb @ np.array([.2126, .7152, .0722])
    light = gaussian_filter(luminance, 26, mode="reflect")
    relief = np.clip(luminance / np.maximum(light, .08) - 1., -.65, .52)
    # Reflecting the edges retains the scored paint without a seam on a cylindrical UV.
    half = np.concatenate((relief, relief[:, ::-1]), axis=1)
    field = np.concatenate((half, half[::-1]), axis=0)
    grain = np.uint8(np.clip(.5 + field * .88, 0., 1.) * 255)
    Image.fromarray(np.repeat(grain[..., None], 3, axis=2)).save(OUT / "T_OleoGrain.png", optimize=True)
    dy, dx = np.gradient(gaussian_filter(field, .85, mode="wrap"))
    normal = np.stack((-dx * 1.15, dy * 1.15, np.ones_like(dx)), axis=2)
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    Image.fromarray(np.uint8((normal * .5 + .5) * 255)).save(OUT / "T_OleoNormal.png", optimize=True)

if __name__ == "__main__":
    bake()
    bake_oleo()
    bake_wing()

