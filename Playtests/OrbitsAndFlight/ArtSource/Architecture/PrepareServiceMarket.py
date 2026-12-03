"""Bake paint wear and the two enamel nameplates from the Meridian service drawing."""
from pathlib import Path
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parent
OUT=ROOT/"ServiceMarket/Finishes"
OUT.mkdir(parents=True,exist_ok=True)
rng=np.random.default_rng(3206)


def perlin_like(n,grid):
    small=rng.normal(0.,1.,(grid+1,grid+1)).astype(np.float32)
    small[-1,:]=small[0,:];small[:,-1]=small[:,0]
    return cv2.resize(small,(n,n),interpolation=cv2.INTER_CUBIC)


def enamel(name,base):
    n=768
    field=.57*perlin_like(n,12)+.39*perlin_like(n,41)+.23*perlin_like(n,179)
    scale=2.7*perlin_like(n,5)+2.2*perlin_like(n,32)+rng.normal(0,1.6,(n,n))
    colour=np.asarray(base)[None,None,:]+scale[:,:,None]*np.array([1.,.91,.72])
    mask=np.zeros((n,n),np.uint8)
    for _ in range(270):
        x,y=rng.integers(0,n,2);l=rng.uniform(2.,33.);a=rng.uniform(-.6,.6)
        cv2.line(mask,(x,y),(int(x+l),int(y+l*a)),int(rng.integers(100,245)),1,cv2.LINE_AA)
    chips=np.clip((field-1.13)*1.7,0.,1.)
    worn=np.maximum(chips,mask.astype(float)/286.)
    dark=np.stack((92.+10.*field,78.+7.*field,58.+8.*field),axis=-1)
    colour=colour*(1.-worn[:,:,None])+dark*worn[:,:,None]
    height=.048*field-.75*chips-.26*mask/255.
    gx=cv2.Sobel(height,cv2.CV_64F,1,0,ksize=3)*.32
    gy=cv2.Sobel(height,cv2.CV_64F,0,1,ksize=3)*.32
    xyz=np.stack((-gx,-gy,np.ones_like(gx)),axis=-1)
    xyz/=np.linalg.norm(xyz,axis=2)[:,:,None]
    rough=np.clip(.51+field*.045+worn*.17,.31,.9)
    packed=np.stack((np.clip(.98-.10*chips,0.,1.),rough,.07+.57*worn),axis=-1)
    for suffix,arr in (("Albedo",colour),("Normal",(xyz+1.)*127.5),("ORM",packed*255.)):
        Image.fromarray(np.clip(arr,0,255).astype(np.uint8)).save(OUT/(name+suffix+".png"))


def fascia():
    reference=np.array(Image.open(ROOT.parent/"ReferencePlates/Worlds/meridian-lock-service.png").convert("RGB"))
    h,w=reference.shape[:2]
    # Paint sampled from the lower-right close-up occupies a separate physical sign.
    points=np.float32([(887/1200,551/1300),(1186/1200,513/1300),(1188/1200,609/1300),(884/1200,625/1300)])*np.float32((w,h))
    target=np.float32([(0,0),(1023,0),(1023,127),(0,127)])
    plate=cv2.warpPerspective(reference,cv2.getPerspectiveTransform(points,target),(1024,128))
    Image.fromarray(plate).save(OUT/"LockFasciaAlbedo.png")
    w,h=1024,128
    grit=rng.normal(0.,2.,(h,w,1))
    grain=cv2.resize(rng.normal(0.,1.,(10,55)).astype(np.float32),(w,h),interpolation=cv2.INTER_CUBIC)
    colour=np.clip(np.array([47.,76.,71.])+grit+grain[:,:,None]*3.8,0,255).astype(np.uint8)
    plate=Image.fromarray(colour);d=ImageDraw.Draw(plate)
    d.rounded_rectangle((4,4,w-5,h-5),radius=8,outline=(164,159,126),width=3)
    font=ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf",79)
    d.text((w*.5,h*.5-1),"FREIGHT WEIGHING",font=font,fill=(226,216,184),anchor="mm")
    for i in range(800):
        x,y=rng.integers(0,w),rng.integers(0,h)
        if i%3==0 or min(y,h-y)<17:d.line((x,y,x+int(rng.integers(1,5)),y),fill=(104,91,76),width=1)
    plate.save(OUT/"WeighFasciaAlbedo.png")


if __name__=="__main__":
    enamel("MarketBlue",(61.,89.,111.))
    enamel("MarketCream",(169.,160.,137.))
    fascia()
