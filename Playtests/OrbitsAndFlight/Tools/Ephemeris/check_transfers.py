"""Replay civil interplanetary pad approaches using the distributed GMAT tracks."""
import argparse
import struct
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicHermiteSpline
from scipy.spatial.transform import Rotation

ROOT=Path(__file__).resolve().parents[2]
pbytes=(ROOT/"Content/SurveyData/PlanetTracks.bin").read_bytes()
_,_,count,step=struct.unpack_from("<8sIId",pbytes)
meta=np.frombuffer(pbytes,dtype="<f8",count=36,offset=48).reshape(4,9)
pv=np.frombuffer(pbytes,dtype="<f8",offset=336).reshape(count,4,6)
tracks=CubicHermiteSpline(np.arange(count)*step,pv[:,:,:3],pv[:,:,3:])
ids=np.array([(a,b) for a in range(4) for b in range(4) if a!=b])
origin,dest=ids.T
pads=np.array([[1,0,0],[-1,0,0],[1,0,0],[0,1,0]])
pole=meta[:,4:7]; tilt=[]
for u in pole:
 z=np.array([0.,0.,1.]); axis=np.cross(z,u); norm=np.linalg.norm(axis)
 tilt.append(Rotation.from_rotvec(axis/max(1.e-15,norm)*np.arccos(np.clip(z@u,-1.,1.))))
directions=np.array([t.apply(d) for t,d in zip(tilt,pads)])
j=np.arange(len(ids))
def size(x):return np.linalg.norm(x,axis=-1)
def unit(x):return x/np.maximum(size(x),1.e-15)[...,None]
def dot(a,b):return np.sum(a*b,axis=-1)
def sample(t,indices,height):
 t=np.broadcast_to(t,len(indices));c=tracks(t)[np.arange(len(t)),indices];v=tracks(t,1)[np.arange(len(t)),indices]
 axis=pole[indices];w=2*np.pi/meta[indices,3];angle=meta[indices,7]+w*t
 d=directions[indices]
 radial=(d*np.cos(angle)[:,None]+np.cross(axis,d)*np.sin(angle)[:,None]+axis*(dot(d,axis)*(1-np.cos(angle)))[:,None])*(meta[indices,1]+height)[:,None]
 return c+radial,v+np.cross(axis*w[:,None],radial)

def fly(epoch,departure_policy,detail):
 dt=.05
 p,v=sample(epoch,origin,1600)
 start,_=sample(epoch,dest,600);dr=size(start-p)
 cap=np.maximum(3.e6,dr/142.);acc=np.maximum(550000.,cap/5.)
 done=np.zeros(len(ids),bool);dur=np.full(len(ids),np.inf)
 lowest=np.full(len(ids),np.inf)
 for n in range(1,round(360/dt)+1):
  t=epoch+(n-1)*dt
  target,vt=sample(t,dest,600)
  delta=target-p;gap=size(delta);rel=size(v-vt)
  covered=(gap<=5)&(rel<=5)
  dur[covered&~done]=n*dt;done|=covered
  if np.all(done):break
  lead=np.minimum(dr/cap+24.,gap/cap);future,_=sample(t+lead,dest,600)
  direction=unit(future-p);carrier=vt.copy()
  speed=np.minimum.reduce([cap,.68*gap,np.sqrt(.80*acc*gap)])
  pc,pv=tracks(t),tracks(t,1);h=size(p[:,None,:]-pc)-meta[:,1]
  near=np.argmin(h,axis=1); height=h[j,near];rad=p-pc[near];up=unit(rad);r=meta[near,1]
  nearby=height<12.e6;is_dest=nearby&(near==dest)
  carrier[nearby]=pv[near][nearby]+np.cross(pole[near]*(2*np.pi/meta[near,3])[:,None],rad)[nearby]
  carrier[is_dest]=vt[is_dest]
  target_rad=target-pc[near];target_up=unit(target_rad)
  arc=r*np.arctan2(size(np.cross(up,target_up)),dot(up,target_up))
  guide=delta+target_up*np.minimum(.45*arc,80000.)[:,None]
  direction[is_dest]=unit(guide)[is_dest]
  guidance=np.where(is_dest,size(guide),gap)
  clear=np.where(is_dest,np.minimum(r+300.,size(target_rad)-150.),r+300.)
  speed=np.where(nearby,np.minimum(speed,np.maximum(1800.,height*1.15)),speed)
  along=np.clip(-dot(rad,direction),0.,guidance)
  blocked=nearby&(along>0)&(size(rad+direction*along[:,None])<clear)
  tangent=unit(direction-up*dot(up,direction)[:,None])
  pitch=np.clip((r*.08-height)/(r*.08),0.,1.)
  if departure_policy: pitch=np.where(is_dest,pitch,np.maximum(.65,pitch))
  direction[blocked]=unit(tangent+up*pitch[:,None])[blocked]
  if departure_policy:
   climb=nearby&~is_dest&(dot(direction,up)<.60)
   tangent=unit(direction-up*dot(up,direction)[:,None]);direction[climb]=unit(tangent+up*.75)[climb]
  dv=carrier+direction*speed[:,None]-v
  nxt=v+dv*np.minimum(1.,acc*dt/np.maximum(size(dv),1.e-12))[:,None]
  p+=((v+nxt)*(.5*dt))*(~done)[:,None];v[~done]=nxt[~done]
  lowest=np.minimum(lowest,np.where(done,np.inf,height))
  if detail>=0 and n%400==0:
   i=detail;print(round(n*dt),near[i],round(height[i]),round(gap[i]),round(speed[i]),blocked[i],flush=True)
 print(epoch, 'arrivals_s',np.round(dur,2).tolist(),'minimum_mean_radius_clearance_m',np.round(lowest,2).tolist(),flush=True)
 return dur
if __name__=="__main__":
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--epoch",type=float,nargs="+",default=[32768.]);ap.add_argument("--outward",action="store_true");ap.add_argument("--detail",type=int,default=-1)
 args=ap.parse_args()
 for t in args.epoch:fly(t,args.outward,args.detail)
