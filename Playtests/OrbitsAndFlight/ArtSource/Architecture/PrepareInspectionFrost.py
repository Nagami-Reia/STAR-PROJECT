"""Extract the photographed crystal pattern from the original thermal-service reference."""
from pathlib import Path
import cv2
import numpy as np
from PIL import Image

root=Path(__file__).resolve().parent
source=np.asarray(Image.open(root.parent/"ReferencePlates/Worlds/thermal-service.png").convert("RGB"))
h,w=source.shape[:2]
x0,x1=int(215/1536*w),int(585/1536*w)
y0,y1=int(616/1024*h),int(986/1024*h)
patch=cv2.resize(source[y0:y1,x0:x1],(512,512),interpolation=cv2.INTER_CUBIC)
gray=cv2.cvtColor(patch,cv2.COLOR_RGB2GRAY).astype(float)/255
background=cv2.GaussianBlur(gray,(0,0),8.)
fibres=np.clip((gray-background)*3.+(gray-.22)*.72,0.,1.)
y,x=np.mgrid[0:512,0:512]/511.
edge=np.clip(.48+1.05*(.5-x)+.20*np.hypot(2*x-1,2*y-1),.05,1.)
branches=np.clip(.16*edge+.84*fibres,0,1)
cv2.imwrite(str(root/"FieldInstruments/InspectionFrost.png"),np.uint8(np.round(branches*255)))
