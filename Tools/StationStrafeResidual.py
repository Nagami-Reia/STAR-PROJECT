"""Motion-compensated luma residual in the centre of the lateral flyby.
Requires OpenCV and NumPy. Report this as a comparative proxy, including its
valid coverage; it also responds to disocclusions, specular change and coding.
"""
from pathlib import Path
import csv
import sys
import cv2
import numpy as np

def examine(movie, inner_edge=False):
    cap=cv2.VideoCapture(str(movie))
    fast=cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    previous=None
    results=[]
    for i in range(145):
        ok,frame=cap.read()
        if not ok: raise ValueError(f"Short video: {movie}")
        if i<108: continue
        h,w=frame.shape[:2]
        # Central 960x540 at 1080p; never compare different resolutions.
        left = 0 if inner_edge else w//4
        cur=cv2.cvtColor(frame[h//4:3*h//4,left:left+w//2],cv2.COLOR_BGR2GRAY)
        small=cv2.resize(cur,None,fx=.5,fy=.5,interpolation=cv2.INTER_AREA)
        if previous is not None:
            delta=fast.calc(small,last_small,None)
            flow=cv2.resize(delta,(cur.shape[1],cur.shape[0]))*2
            y,x=np.indices(cur.shape,dtype=np.float32)
            mx=x+flow[:,:,0]; my=y+flow[:,:,1]
            reverse=cv2.resize(fast.calc(last_small,small,None),(cur.shape[1],cur.shape[0]))*2
            mismatch=flow+cv2.remap(reverse,mx,my,cv2.INTER_LINEAR)
            coverage=(mx>2)&(mx<cur.shape[1]-3)&(my>2)&(my<cur.shape[0]-3)&(np.linalg.norm(mismatch,axis=2)<1.0)
            edge=cv2.magnitude(cv2.Sobel(cur,cv2.CV_32F,1,0),cv2.Sobel(cur,cv2.CV_32F,0,1))>24
            mask=coverage & edge
            res=cv2.absdiff(cur,cv2.remap(previous,mx,my,cv2.INTER_LINEAR))
            if mask.any(): results.append([i,mask.mean(),res[mask].mean(),np.percentile(res[mask],95)])
        previous=cur
        last_small=small
    cap.release()
    return results

if __name__=="__main__":
    cv2.setNumThreads(2)
    for movie in Path(sys.argv[1]).glob("*/*/route.mp4"):
        for name, inner_edge in [("strafe_residual", False), ("inner_edge_residual", True)]:
            with movie.with_name(name+".csv").open("w",newline="") as f:
                w=csv.writer(f);w.writerow(["frame","valid_edge_fraction","mean_abs_luma","p95_abs_luma"])
                w.writerows(examine(movie, inner_edge))
