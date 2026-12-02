"""Build 45 cm seamless mineral finishes from the approved plate and measured field scans."""
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates


ROOT = Path(__file__).resolve().parents[1]
DIR = ROOT / "ArtSource/GeologyScans"
PLATE = ROOT / "ArtSource/ReferencePlates/Worlds/field-geology-atlas.png"
SIZE = 1024


def read(path):
    return np.asarray(Image.open(path).convert("RGB"), dtype=np.float32) / 255.


def save(name, array):
    Image.fromarray(np.rint(np.clip(array, 0., 1.) * 255).astype(np.uint8)).save(DIR / (name + ".png"))

def optical_roughness(rough,normal_xy,cavity):
    # Retain the scan's mean gloss. At almost constant roughness use its measured
    # microfacet slopes and sheltered pores to resolve polish and weathering.
    if rough.std()>=.044:return rough
    def centered(channel):
        return (channel-channel.mean())/max(channel.std(),.0005)
    relief=np.linalg.norm(normal_xy,axis=-1)
    var=.62*centered(rough)+.28*centered(relief)+.17*centered(1.-cavity)
    var=np.clip(var,-2.6,2.6)
    centre=np.clip(rough.mean(),.12,.92)
    return np.clip(centre+.046*centered(var),.045,.995)


def seamless(data):
    for axis in (0, 1):
        data = np.swapaxes(data, 0, axis).copy()
        overlap = data.shape[0] // 7
        keep = len(data) - overlap
        a = np.linspace(0., 1., overlap)[:, None, None]
        a = a*a*(3.-2.*a)
        data[:overlap] = (1.-a)*data[keep:] + a*data[:overlap]
        data = np.swapaxes(data[:keep], 0, axis)
    return data


def sample(data, x, y):
    size = data.shape[0]
    coords = [np.mod(y, 1.)*size, np.mod(x, 1.)*size]
    return np.stack([map_coordinates(channel, coords, order=1, mode="grid-wrap")
                     for channel in np.moveaxis(data, 2, 0)], axis=-1)


def rock_detail(suffix):
    # Six clean interiors in the 1.8 m volcanic mosaic; exclude the mortar entirely.
    source = read(DIR / ("T_VolcanicRockTiles" + suffix + ".jpg"))
    centres = [(209,43), (184,310), (328,60), (39,304), (261,442), (249,204)]
    chunks = []
    for x,y in centres:
        cx,cy = round(x * 2048 / 500),round(y * 2048 / 500)
        chunks.append(source[cy-22:cy+22,cx-22:cx+22].copy())
    return [seamless(q) for q in chunks]


def build():
    for scan in ("SandyGravel","DryGroundRocks","Snow02","DarkRock02"):
        arm=read(DIR/("T_"+scan+"ARM.jpg"))
        normals=read(DIR/("T_"+scan+"Normal.jpg"))[...,:2]*2.-1.
        arm[...,1]=optical_roughness(arm[...,1],normals,arm[...,0])
        save("T_"+scan+"FieldARM",arm)
    atlas = read(PLATE)
    half = len(atlas)//2
    u,v = np.meshgrid((np.arange(SIZE)+.5)/SIZE,(np.arange(SIZE)+.5)/SIZE)
    phase = .5+.24*np.sin(2*np.pi*(u+2*v))+.22*np.sin(2*np.pi*(3*u-v))
    phase = np.clip(phase,0.,.99999)*5
    i = np.floor(phase).astype(int)
    w = (phase-i)[...,None]
    volcanic = {}
    for suffix in ("Normal","ARM","Color"):
        samples = [sample(q, (12*u + j*.282), (12*v - j*.174)) for j,q in enumerate(rock_detail(suffix))]
        row,col = np.indices(i.shape)
        kernel = np.stack(samples)
        volcanic[suffix] = kernel[i,row,col]*(1.-w)+kernel[i+1,row,col]*w
    for index,(name,scan) in enumerate([("Basalt",None),("Iron","TigerRock"),("Ice","Snow02"),("Lava",None)]):
        low_x,low_y=(index%2)*half,(index//2)*half
        cut=seamless(atlas[low_y+4:low_y+half-4,low_x+4:low_x+half-4])
        base=sample(cut,u,v)
        maps={}
        for suffix in ("Normal","ARM","Color"):
            if scan:
                src=read(DIR / ("T_"+scan+suffix+".jpg"))
                # A continuous 45 cm patch, with smooth wrapping at each edge.
                n=round(src.shape[0]*.45/(2.55 if scan=="TigerRock" else 2.) * 7/6)
                crop=seamless(src[480:480+n,600:600+n])
                maps[suffix]=sample(crop,u,v)
            else:
                maps[suffix]=volcanic[suffix]
        grey=base@np.array([.24,.57,.19],np.float32)
        grain=maps["Color"].mean(axis=2)
        fine=grain-gaussian_filter(grain,9,mode="wrap")
        color=base*(1.+np.clip(fine,-.18,.18)[...,None]*.72)
        smooth=gaussian_filter(grey,2.0,mode="wrap")
        if name=="Ice":
            # Light trapped air layers stay beneath the intact glazed face.
            relief=(smooth-gaussian_filter(smooth,17,mode="wrap"))*.14
            frost=np.clip((grey-.38)*2.4,0.,1.)
            rough=.18+.32*frost+.14*(maps["ARM"][...,1]-.5)
        else:
            relief=smooth if name=="Lava" else smooth*.50
            rough={"Basalt":.74,"Iron":.68,"Lava":.69}[name]+.42*(maps["ARM"][...,1]-.68)+.24*(.38-grey)
        dx=(np.roll(relief,-1,1)-np.roll(relief,1,1))*.5
        dy=(np.roll(relief,-1,0)-np.roll(relief,1,0))*.5
        strength={"Basalt":6.,"Iron":6.4,"Ice":4.,"Lava":10.2}[name]
        scan_normal=maps["Normal"][...,:2]*2.-1.
        # DirectX tangent coordinates. Positive green points toward increasing image row.
        xy=scan_normal*({"Basalt":.68,"Iron":.72,"Ice":.22,"Lava":.75}[name])-strength*np.stack((dx,dy),axis=-1)
        normal=np.dstack((xy,np.ones_like(grey)))
        normal/=np.linalg.norm(normal,axis=2,keepdims=True)
        cavity=maps["ARM"][...,0]*(1.-np.clip((gaussian_filter(grey,6,mode="wrap")-grey)*1.9,0.,.40))
        rough=optical_roughness(rough,xy,cavity)
        metallic=np.zeros_like(grey)
        if name=="Iron":
            metallic=.24*np.clip((base[...,1]-base[...,0]+.15)*4.,0.,1.)*np.clip((grey-.24)*4.,0.,1.)
        save("T_"+name+"FaceColor",color)
        save("T_"+name+"FaceNormal",normal*.5+.5)
        save("T_"+name+"FaceARM",np.stack((cavity,np.clip(rough,.10,.98),metallic),axis=-1))


if __name__=="__main__":
    build()
