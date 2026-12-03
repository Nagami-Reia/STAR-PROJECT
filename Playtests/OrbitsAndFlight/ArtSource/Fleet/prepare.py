"""Calibrate the original reference sheets, project their paint and reconstruct three-view volumes."""
from pathlib import Path
import json

import cv2
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, map_coordinates
from skimage.measure import marching_cubes

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "ArtSource" / "ReferencePlates" / "Combat"
OUT = ROOT / "ArtSource" / "Fleet"
WORK = ROOT / "Build" / "OvernightWork" / "Fleet"
# Full-size source rectangles, in original image coordinates. Dimensions are nose to tail,
# tip to tip, and lowest landing shoe to highest fairing, in metres.
CRAFT = {
    "Tern": ((12., 9.13, 3.60), [(15,14,900,626),(15,644,901,1000),(918,44,1523,585)]),
    "Wisp": ((8.60, 4.55, 2.22), [(24,10,1070,560),(30,561,1126,880),(1119,60,1740,492)]),
    "Bale": ((20., 8.32, 5.10), [(16,13,1070,481),(15,483,1290,868),(1120,51,1750,447)]),
}
ATLAS = {"top": (4,4,2044,1040), "side": (4,1049,2044,1529), "front": (4,1538,2044,2044)}


def isolate(image, rect):
    left, top, right, bottom = rect
    rgb = image[top:bottom,left:right]
    border = np.concatenate([edge.reshape(-1,3) for edge in (rgb[:3],rgb[-3:],rgb[:,:3],rgb[:,-3:])])
    bg = np.median(border, axis=0)
    distance = np.linalg.norm(rgb.astype(float)-bg,axis=-1)
    initial = np.uint8(distance>27.)
    _, labels, stats, _ = cv2.connectedComponentsWithStats(initial)
    idx = stats[1:,cv2.CC_STAT_AREA].argmax()+1
    x,y,w,h,_ = stats[idx]
    mask = np.uint8(labels[y:y+h,x:x+w]==idx)
    mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, np.ones((3,3),np.uint8))
    rgb = rgb[y:y+h,x:x+w].copy()
    return rgb,mask,[int(left+x),int(top+y),int(w),int(h)]


def write_finish(images, path):
    atlas=np.zeros((2048,2048,3),np.uint8)
    for view,(rgb,mask,_) in images.items():
        nearest=distance_transform_edt(mask==0,return_distances=False,return_indices=True)
        expanded=rgb[tuple(nearest)]
        l,t,r,b=ATLAS[view]
        region=cv2.resize(expanded,(r-l,b-t),interpolation=cv2.INTER_LANCZOS4)
        atlas[t:b,l:r]=region
        atlas[t-3:t,l:r]=region[:1]
        atlas[b:b+3,l:r]=region[-1:]
        atlas[t-3:b+3,l-3:l]=atlas[t-3:b+3,l:l+1]
        atlas[t-3:b+3,r:r+3]=atlas[t-3:b+3,r-1:r]
    Image.fromarray(atlas).save(path/(path.name+"_Enamel.png"))
    lab=cv2.cvtColor(atlas,cv2.COLOR_RGB2LAB).astype(np.float32)
    light=lab[:,:,0]/255.
    relief=light-gaussian_filter(light,4)
    gy,gx=np.gradient(gaussian_filter(relief,.75))
    norm=np.stack((-gx*1.75,gy*1.75,np.ones_like(gx)),axis=-1)
    norm/=np.linalg.norm(norm,axis=-1,keepdims=True)
    Image.fromarray(np.uint8(np.clip((norm+.999)*127.5,0,255))).save(path/(path.name+"_Panels.png"))
    # Red: local occlusion. Green: enamel roughness. Blue: exposed metal at chips and seams.
    scratch=np.clip(np.abs(relief)*1.9,0,1)
    packed=np.stack((np.clip(.93+relief*.35,.55,1),np.clip(.50+.26*(1-light)+.10*scratch,0,1),
                     np.clip(.18+.62*scratch,0,1)),axis=-1)
    Image.fromarray(np.uint8(packed*255)).save(path/(path.name+"_Finish.png"))


def sdf(mask):
    # An exterior border makes distances meaningful even when the silhouette touches a crop edge.
    m=np.pad(mask,2)>0
    return (distance_transform_edt(m)-distance_transform_edt(~m))[2:-2,2:-2].astype(np.float32)


def field_at(image, u, v):
    h,w=image.shape
    return map_coordinates(image,[(v*(h-1)).ravel(),(u*(w-1)).ravel()],order=1,
                           mode="constant",cval=-4.).reshape(u.shape)


def store_mesh(volume,axes,pitch,destination):
    verts,faces,_,_=marching_cubes(volume,0.,spacing=(pitch,pitch,pitch),allow_degenerate=False)
    verts+=np.array([axis[0] for axis in axes],dtype='float32')
    # skimage returns clockwise triangles for the exterior of a positive-inside scalar field.
    signed=np.sum(verts[faces[:,0]]*np.cross(verts[faces[:,1]],verts[faces[:,2]]))/6.
    if signed<0.: faces=faces[:,::-1]
    np.savez_compressed(destination,vertices=verts.astype(np.float32),faces=faces.astype(np.int32))


def reconstruction(name, dims, images, work):
    length,span,height=dims
    pitch=length/230.
    axes=[np.arange(-s/2-2*pitch,s/2+2.5*pitch,pitch,dtype=np.float32) for s in dims]
    x,y,z=np.meshgrid(*axes,indexing="ij",sparse=True)
    u=(.5-x/length).squeeze()
    v=(.5+y/span).squeeze()
    w=(.5-z/height).squeeze()
    sd=[sdf(images[key][1]) for key in ("top","side","front")]
    plan=field_at(sd[0],*np.meshgrid(u,v,indexing="ij"))*length/sd[0].shape[1]
    profile=field_at(sd[1],*np.meshgrid(u,w,indexing="ij"))*length/sd[1].shape[1]
    face=field_at(sd[2],*np.meshgrid(v+(.019 if name=="Tern" else 0.),w,indexing="ij"))*span/sd[2].shape[1]
    a,b,c=plan[:,:,None],profile[:,None,:],face[None,:,:]
    volume=np.minimum(np.minimum(a,b),c)
    # Gently round intersections of packings and armour panels. Concave silhouette holes,
    # wheel wells and planform gaps remain open.
    radius=pitch*1.6
    ab=np.minimum(a,b)-np.maximum(radius-np.abs(a-b),0.)**2/(4.*radius)
    volume=np.minimum(ab,c)-np.maximum(radius-np.abs(ab-c),0.)**2/(4.*radius)
    if name=="Tern":
        # Replace the projected lower undercarriage with three separately sprung and retractable legs.
        volume=np.minimum(volume,z+.51)
        longitudinal=(.5-x/length)
        # A nacelle seen head-on sits behind the cockpit, not beside its windscreen.
        # The shoulder tapers into the thin wing forward of both aft engine bays.
        sweep=np.clip((np.abs(y)-.78)/1.47,0.,1.)
        cap=.65-.32*sweep-.18*np.clip((.20-longitudinal)/.20,0.,1.)
        spine=.37*np.exp(-(y/.69)**4)*np.clip((longitudinal-.21)/.19,0.,1.)*np.clip((.79-longitudinal)/.29,0.,1.)
        nacelle=1.72*np.clip((longitudinal-.69)/.07,0,1)*np.exp(-((np.abs(y)-1.38)/.78)**6)
        upper=cap+spine+nacelle
        # The dorsal fairing runs behind the seat. Rear exhausts and their two fins retain
        # the complete side silhouette at their actual stations.
        dorsal=(longitudinal>.375)&(longitudinal<.74)&(np.abs(y)<.66)
        wingtip=np.abs(y)>2.63
        rear=(longitudinal>.704)&(np.abs(y)>.77)
        volume=np.minimum(volume,np.where(dorsal|rear|wingtip,3.,upper)-z)
        # Each shock housing is drawn from its own front and side image. Isolating it
        # at the measured gear stations avoids the six ghost legs of a whole-aircraft visual hull.
        for label,xc,yc,halfx,halfy in [
                ("Nose",5.03,0.,.68,.35),("Port",-2.20,2.08,.62,.39),("Starboard",-2.20,-2.08,.62,.39)]:
            xb=np.where(abs(axes[0]-xc)<halfx+.15)[0]
            yb=np.where(abs(axes[1]-yc)<halfy+.15)[0]
            zb=np.where((axes[2]>-1.53)&(axes[2]<-.27))[0]
            side=b[xb,0,:][:,zb][:,None,:];front=c[0,yb,:][:,zb][None,:,:]
            cut=np.minimum(side,front)-np.maximum(pitch-np.abs(side-front),0.)**2/(4*pitch)
            X,Y,Z=np.meshgrid(axes[0][xb],axes[1][yb],axes[2][zb],indexing="ij",sparse=True)
            cut=np.minimum(cut,np.minimum(halfx-abs(X-xc),halfy-abs(Y-yc)))
            cut=np.minimum(cut,np.minimum(Z+1.42,-.35-Z))
            store_mesh(cut,[axes[0][xb],axes[1][yb],axes[2][zb]],pitch,work/("Tern_Strut"+label+".npz"))
        # Cockpit well is cut through the paint shell; the glazed gasket and cabin are independent meshes.
        t=np.clip((3.52-x)/3.28,0,1)
        width=np.interp(t,[0.,.10,.49,.90,1.],[.15,.38,.73,.77,.52])
        well=np.minimum(np.minimum(x-.16,3.52-x),np.minimum(width-np.abs(y),z+.29))
        volume=np.minimum(volume,-well)
    store_mesh(volume,axes,pitch,work/(name+"_Hull.npz"))



def main():
    WORK.mkdir(parents=True,exist_ok=True)
    records={}
    for name,(dims,rects) in CRAFT.items():
        path=OUT/name
        path.mkdir(exist_ok=True)
        image=np.asarray(Image.open(SOURCE/(name+"-Orthographic.png")).convert("RGB"))
        images={view:isolate(image,rect) for view,rect in zip(ATLAS,rects)}
        for view,(rgb,mask,_) in images.items():
            Image.fromarray(np.dstack((rgb,mask*255))).save(WORK/(name+"_"+view+".png"))
        write_finish(images,path)
        reconstruction(name,dims,images,WORK)
        records[name]={"dimensions_m":dims,"front_centre":.519 if name=="Tern" else .5,"source_bounds":{v:i[2] for v,i in images.items()},"atlas":ATLAS}
    (OUT/"calibration.json").write_text(json.dumps(records,indent=2)+"\n",encoding="utf8")


if __name__=="__main__":
    main()
