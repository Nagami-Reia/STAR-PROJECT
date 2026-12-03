"""Rasterize exported FBX triangles from fixed orthographic cameras against the source silhouettes."""
from pathlib import Path
import json
import cv2,numpy as np
from PIL import Image,ImageDraw
ROOT=Path(__file__).resolve().parents[2]
CAL=json.loads((ROOT/"ArtSource/Fleet/calibration.json").read_text())
WORK=ROOT/"Build/OvernightWork/Fleet";OUT=ROOT/"Build/Evidence/OvernightFleet"
results={}
for name,cal in CAL.items():
    data=np.load(OUT/(name+"_export.npz"))
    xyz=data["vertices"];faces=data["faces"]
    l,w,h=cal["dimensions_m"];x,y,z=xyz.T
    span=np.ptp(xyz,axis=0)
    results[name]={"dimensions_m":span.astype(float).tolist(),"triangles":len(faces),"views":{}}
    page=Image.new("RGB",(1140,700),(28,31,33));draw=ImageDraw.Draw(page)
    for j,(view,uv) in enumerate([("top",(.5-x/l,.5+y/w)),("side",(.5-x/l,.5-z/h)),("front",(cal["front_centre"]+y/w,.5-z/h))]):
        ref=np.array(Image.open(WORK/(name+"_"+view+".png")))
        base=ref[:,:,3]>127
        # A 2% margin keeps any geometry beyond the reference frame in the union.
        dy,dx=max(4,int(base.shape[0]*.02)),max(4,int(base.shape[1]*.02))
        pad=((dy,dy),(dx,dx))
        pixels=np.int32(np.rint(np.c_[uv[0]*(base.shape[1]-1)+dx,uv[1]*(base.shape[0]-1)+dy]))
        refmask=np.pad(base,pad)
        mask=np.zeros(refmask.shape,np.uint8)
        for poly in pixels[faces]:cv2.fillConvexPoly(mask,poly,255)
        test=mask>0
        intersection=refmask&test
        iou=intersection.sum()/(refmask|test).sum()
        results[name]["views"][view]=float(iou)
        colours=np.zeros((*mask.shape,3),np.uint8)+30
        colours[intersection]=(171,183,176);colours[refmask&~test]=(245,167,58);colours[test&~refmask]=(65,157,218)
        img=Image.fromarray(colours);img.thumbnail((361,269));page.paste(img,(j*380+(380-img.width)//2,45+(275-img.height)//2))
        im=Image.fromarray(ref);im.thumbnail((361,270));page.paste(im,(j*380+(380-im.width)//2,362+(270-im.height)//2),im)
        draw.text((j*380+12,15),f"{name} / {view}   IoU {iou:.4f}",fill=(240,240,231))
    draw.text((15,646),"Grey shared silhouette     Orange reference only     Blue exported mesh only",fill=(225,222,209))
    page.save(OUT/(name+"_outline.jpg"),quality=92)
(OUT/"outline.json").write_text(json.dumps(results,indent=2)+"\n")
print(json.dumps(results,indent=2))
