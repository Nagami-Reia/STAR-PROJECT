"""Bake spherical regional reflectance and a periodic, metre-scale sediment field."""
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter


OUT=Path(__file__).resolve().parents[1]/"ArtSource/GeologyScans"


def smooth(low,high,x):
    f=np.clip((x-low)/(high-low),0.,1.)
    return f*f*(3.-2.*f)


def value3(points):
    cell=np.floor(points).astype(np.int32); frac=points-cell; frac=frac*frac*(3.-2.*frac)
    ans=np.zeros(points.shape[:-1],np.float32)
    for i in range(8):
        b=np.array((i&1,(i>>1)&1,(i>>2)&1))
        q=(cell+b)%2048
        s=np.mod(q*.1031,1.)
        s=s+np.einsum("...i,...i->...",s,s[...,[1,2,0]]+33.33)[...,None]
        h=np.mod((s[...,0]+s[...,1])*s[...,2],1.)
        ans+=h*np.prod(np.where(b,frac,1.-frac),axis=-1)
    return ans


def mix(a,b,f):
    return np.asarray(a)+(np.asarray(b)-a)*f[...,None]


def lava_fields(d,fold,grain):
    rng=np.random.default_rng(7017)
    fresh=np.zeros(d.shape[:-1]);margins=np.zeros_like(fresh)
    for _ in range(17):
        centre=rng.normal(size=3);centre/=np.linalg.norm(centre)
        strike=rng.normal(size=3);strike-=centre*np.dot(strike,centre);strike/=np.linalg.norm(strike)
        across=np.cross(centre,strike)
        local=d@centre>.58
        u=d@strike;v=d@across
        run=rng.uniform(.23,.67);breadth=rng.uniform(.09,.22)
        bends=.045*np.sin(9.*u+rng.uniform(0.,6.28))+.083*(fold-.5)
        spread=breadth*(1.+.27*np.sin(19.*u)+.23*np.sin(34.*u+2.*fold))
        rim=np.sqrt((u/run)**2+((v-bends)/spread)**2)+.34*(fold-.5)+.21*(grain-.5)
        sheet=(1.-smooth(.84,1.06,rim))*local
        fresh=np.maximum(fresh,sheet*rng.uniform(.66,1.))
        margins=np.maximum(margins,(1.-smooth(.015,.15,np.abs(rim-1.)))*local)
    return fresh,margins


def ejecta(d,grain,seed):
    rng=np.random.default_rng(seed);rays=np.zeros(d.shape[:-1])
    for _ in range(18):
        centre=rng.normal(size=3);centre/=np.linalg.norm(centre)
        radius=rng.uniform(.035,.155)
        distance=np.sqrt(np.maximum(0.,2.-2.*(d@centre)))/radius
        rim=(1.-smooth(.025,.24,np.abs(distance-1.+.15*(grain-.5))))
        rays=np.maximum(rays,rim*(.30+.7*grain))
    return rays


def globe(body):
    # Eight gutter pixels protect filtering near the equirectangular seam and poles.
    x=(np.arange(1024)+.5-8.)/1008.
    y=np.clip((np.arange(512)+.5-8.)/496.,0.,1.)
    lon,lat=np.meshgrid((x-.5)*(2*np.pi),y*np.pi)
    d=np.stack((np.cos(lon)*np.sin(lat),np.sin(lon)*np.sin(lat),np.cos(lat)),axis=-1)
    offset=np.array((31,37,53))*body
    coarse=value3(d*3.7+offset)
    ridge=value3(d*10.1+offset+2.3*coarse[...,None])
    fold=value3(d*29.+offset+2.4*ridge[...,None])
    eroded=value3(d*83.+offset+1.5*fold[...,None])
    bed=.57*coarse+.28*ridge+.15*fold
    if body==0:
        # Dry drainage basins lighten against resistant basalt uplands.
        high=smooth(.34,.66,bed)
        level=mix((.24,.155,.095),(.077,.071,.065),high)
        vein=(1.-smooth(.005,.065,np.abs(ridge+.24*coarse-.61)))*high
        level=mix(level,(.19,.096,.056),.42*vein)
        basin_dir=np.array((.89,.42,-.17));basin_dir/=np.linalg.norm(basin_dir)
        basin=(1.-smooth(.09,.38,np.linalg.norm(d-basin_dir,axis=-1)))*(.5+.5*eroded)
        level=mix(level,(.22,.169,.110),basin*.44)
        level*=1.+.21*ejecta(d,eroded,123)[...,None]
    elif body==1:
        level=mix((.216,.087,.045),(.080,.040,.029),smooth(.34,.66,bed))
        dark=smooth(.54,.72,.55*coarse+.45*ridge)
        level=mix(level,(.044,.035,.032),dark*.83)
        belt=smooth(.25,.60,ridge)*(1.-smooth(.60,.80,coarse))
        fold_edge=1.-smooth(.035,.46,np.abs(np.sin(20.*d[...,2]-13.*d[...,1]+9.*coarse+4.*fold)))
        level=mix(level,(.29,.142,.075),.57*belt*fold_edge)
        level*=1.+.19*ejecta(d,eroded,937)[...,None]
    elif body==2:
        shelf=d[...,2]+.29*np.sin(6*d[...,1]+d[...,0])-.18*np.cos(4*d[...,0])
        shelf+=.26*(coarse-.5)+.15*(ridge-.5)+.037*(fold-.5)
        firn=mix((.30,.43,.50),(.59,.69,.72),smooth(.30,.73,bed))
        gneiss=mix((.062,.082,.088),(.144,.170,.18),smooth(.29,.71,ridge))
        level=mix(gneiss,firn,smooth(-.17,.12,shelf))
        suture=1.-smooth(.014,.093,np.abs(shelf+.040+.055*(eroded-.5)))
        level=mix(level,(.097,.207,.265),.76*suture)
    else:
        old=mix((.050,.044,.043),(.109,.068,.048),smooth(.30,.69,bed))
        fresh=mix((.020,.024,.027),(.040,.040,.042),smooth(.26,.73,fold))
        lobes,margins=lava_fields(d,fold,eroded)
        level=mix(old,fresh,lobes)
        level=mix(level,(.131,.087,.060),.45*margins)
        level*=1.+.18*ejecta(d,eroded,782)[...,None]*(1.-lobes[...,None])
    # Square-root encoding retains low linear-albedo differences on dark basalt in BC masks.
    level*=((.87+.22*eroded)+.13*(fold-.5))[...,None]
    return np.rint(np.sqrt(np.clip(level,0.,1.))*255).astype(np.uint8)


if __name__=="__main__":
    cells=[globe(i) for i in range(4)]
    atlas=np.vstack((np.hstack(cells[:2]),np.hstack(cells[2:])))
    Image.fromarray(atlas).save(OUT/"T_GeologicalProvinces.png")
    rng=np.random.default_rng(741)
    grains=rng.standard_normal((512,512))
    def layer(width):
        f=gaussian_filter(grains,width,mode="wrap")
        return np.clip(.5+.18*(f-f.mean())/f.std(),0.,1.)
    layers=np.stack((layer(36),layer(8),layer(2)),axis=2)
    Image.fromarray(np.rint(layers*255).astype(np.uint8)).save(OUT/"T_DepositDepth.png")
