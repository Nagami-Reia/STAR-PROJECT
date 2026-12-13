"""Synthesize registered surface data in metres. No lighting or source photographs are baked into paint.
Run with the StarArt environment. Channels: sRGB pigment, tangent +Y down, linear AO/roughness/metal.
"""
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates
from PIL import Image

out=Path(__file__).resolve().parents[2]/'Build/ArtReview/Maps'
out.mkdir(parents=True,exist_ok=True)
rng=np.random.default_rng(1475)
def clip(a):
    return np.clip(a,0,1)
def save(key,values):
    Image.fromarray(np.rint(clip(values)*255).astype('uint8')).save(out/('T_FS_'+key+'.png'),compress_level=3)
def rand(shape):
    return rng.standard_normal(shape,dtype=np.float32)
def noise(size,rows,cols):
    # Periodic lattice, also used by the repeating textile and shuttering.
    y,x=np.indices(size,dtype=np.float32)
    return map_coordinates(rand((rows,cols)),[y*(rows/size[0]),x*(cols/size[1])],order=3,mode='grid-wrap')
def pack(key,c,height,ao,rough,metal,dx,dy,tile=False):
    if tile:
        nx,ny=[(np.roll(height,1,k)-np.roll(height,-1,k))/(2*step) for k,step in ((1,dx),(0,dy))]
    else:
        ny,nx=np.gradient(-height,dy,dx)
    n=np.stack([nx,ny,np.ones_like(nx)],axis=-1)
    n/=np.linalg.norm(n,axis=-1,keepdims=True)
    save(key+'Color',c)
    save(key+'Normal',n*.5+.5)
    save(key+'ORM',np.stack(np.broadcast_arrays(ao,rough,metal),axis=-1))
    print(key,c.shape,'roughness',np.percentile(rough,[2,50,98]),'mean metal',np.mean(metal),flush=True)

def plating(wing=False):
    w,h=4096,(1024 if wing else 2048)
    left,bottom,span,depth=(1.38,0.,10.78,3.) if wing else (-7.41,-1.18,15.6393,4.78)
    dx,dy=span/w,depth/h
    x=left+(np.arange(w,dtype='f')+.5)*dx
    z=(bottom+depth-(np.arange(h,dtype='f')+.5)*dy)[:,None]
    seam=np.full((h,w),1.,dtype='f')
    rivet=seam.copy()
    # Large pressure bays cut by spars. Short local access hatches interrupt only the relevant bay.
    if wing:
        frames=[1.62,2.23,3.48,4.96,6.37,7.8,9.22,10.58,11.34,11.84]
        rails=[.18,.53,1.96,2.71]
        access=[(2.78,1.29,.62,.81),(5.78,2.31,.45,.35),(9.89,1.13,.48,.37)]
    else:
        frames=[-6.49,-5.94,-4.93,-3.62,-2.28,-1.04,.176,1.56,2.54,3.79,5.28,6.6,7.52]
        rails=[-.57,.017,1.243,1.89,2.69]
        access=[(-5.44,.68,.61,.72),(-4.33,.41,.52,.42),(-1.67,-.255,.68,.38),
                (-.43,.51,.55,.75),(2.01,-.248,.55,.36),(3.18,.422,.69,.46),(4.49,.821,.69,.48)]
    panel=np.zeros((h,w),dtype='f')
    def period(v,p):
        return np.abs((v+p/2)%p-p/2)
    for i,station in enumerate(frames):
        a=np.abs(x-station)
        np.minimum(seam,a,out=seam)
        nz=period(z+.041*i,.182 if i%3 else .14)
        np.minimum(rivet,np.hypot(a-.028,nz),out=rivet)
    for j,rail in enumerate(rails):
        b=np.abs(z-rail)
        np.minimum(seam,b,out=seam)
        np.minimum(rivet,np.hypot(b-.025,period(x+.05*j,.175)),out=rivet)
    rows=np.searchsorted(rails,z)
    cols=np.searchsorted(frames,x)
    panel[:]=rand((len(rails)+1,len(frames)+1))[rows,cols]
    access_mask=np.zeros_like(panel)
    for cx,cz,sx,sz in access:
        near=np.s_[np.abs(z[:,0]-cz)<sz/2+.14,np.abs(x-cx)<sx/2+.14]
        index=np.ix_(*near)
        a=np.abs(x[None,near[1]]-cx)-sx/2
        b=np.abs(z[near[0]]-cz)-sz/2
        r=.056
        d=np.hypot(np.maximum(a+r,0),np.maximum(b+r,0))+np.minimum(np.maximum(a,b)+r,0)-r
        seam[index]=np.minimum(seam[index],np.abs(d))
        rivet[index]=np.minimum(rivet[index],np.hypot(a+.048,b+.048)*.68)
        access_mask[index]=clip(.5-d/dx)
    if wing:
        stripe=clip((.305-np.abs(x-10.78+.135*z))/dx+.5)+clip((.047-np.abs(x-11.245+.135*z))/dx+.5)
        belt=clip((.082-z)/dy+.5)
    else:
        # A stepped vermilion band, with paint stops at the pressure door and flight deck.
        aft=clip((-.46-x-.59*(1.315-z))/dx)*clip((.254-np.abs(z-1.02))/dy)
        mid=clip((x+.91+.59*(.804-z))/dx)*clip((.242-np.abs(z-.718))/dy)*clip((.212-x)/dx)
        nose=clip((x-1.53)/dx)*clip((4.58-x-1.36*(z-.64))/dx)*clip((.127-np.abs(z-.694))/dy)
        stripe=clip(aft+mid+nose)*clip((x+6.54)/dx)
        belt=clip((-.558-z)/dy+.5)
    fine=rand((h,w))
    medium=noise((h,w),161,447)
    long=noise((h,w),27,75)
    # Stamped 7 mm seam with a shallow return. Fastener heads are recessed into bare countersinks.
    line=clip(1.15-seam/.0047)
    return_lip=np.exp(-((seam-.007)/.004)**2)
    groove=np.exp(-((rivet-.0065)/.0018)**2)
    fastener=clip((.0073-rivet)/.002)
    driver=clip((.0028-rivet)/.0015)
    deposits=clip(.24+.32*medium+.215*long+.09*fine)*np.exp(-seam/.022)
    abrasion=clip((np.abs(medium)*.42+.22*fine+.22*long-1.02)*3)*clip((.012-seam)/.01)
    metal=clip(abrasion+fastener*.96)
    c=np.empty((h,w,3),dtype=np.float32)
    variation=1+.012*panel+.007*medium+.008*fine+.013*long-.052*access_mask-.108*belt
    for i,(ivory,red,alloy) in enumerate(zip((.844,.826,.768),(.677,.194,.105),(.688,.686,.665))):
        v=(ivory+(red-ivory)*stripe)*variation
        v=v*(1-metal)+metal*alloy
        c[:,:,i]=v*(1-.382*line-.29*groove-.47*driver-deposits*(.105+.036*i))
    height=gaussian_filter(-.00285*line+.00048*return_lip-.00115*groove-.00105*driver+
        .00019*fastener+.00012*stripe+.00006*medium+.000018*fine-.00105*access_mask,(.48,.54))
    ao=1.-.32*line-.18*groove-.24*driver-.08*deposits
    rough=.391-.045*stripe+.018*panel+.032*long+.029*medium+.021*fine+.16*line+.124*deposits-.105*metal+.075*belt
    pack('Wing' if wing else 'Hull',c,height,ao,rough,metal,dx,dy)

def fabric(name,count,warp):
    size=(1024,1024)
    y,x=np.indices(size,dtype=np.float32)*count/1024
    x+=noise(size,19,21)*.021
    y+=noise(size,24,15)*.026
    crossings=np.cos(np.pi*x)*np.cos(np.pi*y)
    weft=np.cos(np.pi*2*x)
    yarn=np.cos(np.pi*2*y)
    twill=np.cos(np.pi*.5*(x+y))
    rib=weft*warp+yarn*(1.-warp)
    a=rand(size)
    variation=noise(size,10,10)
    folds=noise(size,48,28)
    detail=.31*crossings+.27*rib+.11*twill+.06*a
    fibre=.498+.102*detail+.011*variation+.014*folds
    save(name+'Grain',np.repeat(fibre[:,:,None],3,axis=-1))
    relief=(detail+.42*folds)*.000096
    gx,gy=[(np.roll(relief,1,k)-np.roll(relief,-1,k))*(1024/.62) for k in (1,0)]
    v=np.stack([gx,gy,np.ones_like(gx)],axis=-1)
    save(name+'Normal',v/np.linalg.norm(v,axis=2,keepdims=True)*.5+.5)

if __name__=='__main__':
    plating()
    plating(True)
    fabric('Twill',164,.54)
    fabric('Webbing',104,.96)
