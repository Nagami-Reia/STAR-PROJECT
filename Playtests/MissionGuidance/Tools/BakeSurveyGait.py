"""Bake the two expedition gait reference curves from CMU walks 07/01 and 09/01.
The data used in this project was obtained from mocap.cs.cmu.edu.
The database was created with funding from NSF EIA-0196217.
Pass the directory containing the original 07.asf, 07_01.amc, 09.asf and 09_01.amc.
"""
import argparse
from pathlib import Path
import numpy as np
from scipy.signal import find_peaks
from scipy.spatial.transform import Rotation

def read_skeleton(path):
    text=path.read_text()
    skeleton={}
    for block in text.split(":bonedata")[1].split(":hierarchy")[0].split("begin")[1:]:
        fields={row.split()[0]:row.split()[1:] for row in block.split("end")[0].splitlines() if row.strip()}
        name=fields["name"][0]
        axis=Rotation.from_euler("xyz", np.array(fields["axis"][:3],float), degrees=True).as_matrix()
        skeleton[name]=(axis,np.array(fields["direction"],float)*float(fields["length"][0]),fields.get("dof",[]))
    parents={}
    for row in text.split(":hierarchy")[1].split("begin")[1].split("end")[0].splitlines():
        parts=row.split()
        for child in parts[1:]: parents[child]=parts[0]
    return skeleton,parents

def read_frames(path):
    frames=[]
    for row in path.read_text().splitlines():
        fields=row.split()
        if not fields or fields[0].startswith(("#",":")): continue
        if fields[0].isdigit(): frames.append({})
        else: frames[-1][fields[0]]=np.array(fields[1:],float)
    return frames

def joints(frame,bones,parents):
    root=frame["root"]
    pos={"root":root[:3]}
    rot={"root":Rotation.from_euler("xyz",root[3:],degrees=True).as_matrix()}
    def solve(name):
        if name in pos: return
        parent=parents[name]
        solve(parent)
        axis,offset,dof=bones[name]
        angles=np.zeros(3)
        for channel,value in zip(dof,frame.get(name,[])): angles["xyz".index(channel[1])]=value
        rot[name]=rot[parent]@axis@Rotation.from_euler("xyz",angles,degrees=True).as_matrix()@axis.T
        pos[name]=pos[parent]+rot[name]@offset
    for n in bones:solve(n)
    return pos

def sample(folder,subject):
    bones,parents=read_skeleton(folder/(subject+".asf"))
    frames=[joints(f,bones,parents) for f in read_frames(folder/(subject+"_01.amc"))]
    tracks={n:np.stack([f[n] for f in frames])*2.54/.45 for n in frames[0]}
    hips=tracks["root"]
    heading=hips[-1]-hips[0];heading[1]=0.;heading/=np.linalg.norm(heading)
    def forward(n):return (tracks[n]-hips)@heading
    ankles=forward("ltibia")
    # Anchor the cycle to a left heel strike, where its forward reach is greatest.
    peaks=find_peaks(ankles,prominence=12,distance=43)[0]
    if len(peaks)<2:
        other=find_peaks(-ankles,prominence=12,distance=43)[0]
        candidates=[(a,b) for a in peaks for b in other if 25<=abs(b-a)<=95]
        a,b=max(candidates,key=lambda t:min(t[0],len(ankles)-t[0]))
        period=2*abs(b-a)
        start=a
    else:
        start=peaks[(len(peaks)-2)//2]
        period=peaks[(len(peaks)-2)//2+1]-start
    start=int(start);period=int(period)
    if start+period>=len(hips):
        # Wrap at a known opposite-foot contact when the short sprint capture
        # contains only one fully observed heel strike on this side.
        start=max(0,len(hips)-period-1)
    j=np.arange(start,start+period)
    lateral=np.cross(heading,[0.,1.,0.])
    displacement=(hips[j]-hips[start])@lateral
    displacement-=np.linspace(displacement[0],displacement[-1],len(displacement))
    def centre(x):return x-x.mean()
    cols=[centre(hips[j,1]),centre(displacement)]
    for side in ("l","r"):
        ankle=tracks[side+"tibia"]
        wrist=tracks[side+"radius"]
        heel=tracks[side+"foot"]
        cols.extend([centre(forward(side+"radius")[j]),centre(wrist[j,1]-hips[j,1]),
                     centre(forward(side+"tibia")[j]),ankle[j,1]-ankle[j,1].min(),
                     centre(np.degrees(np.arctan2(heel[j,1]-ankle[j,1],(heel[j]-ankle[j])@heading)))])
    phase=np.arange(32)/32
    table=np.array([np.interp(phase,np.arange(period+1)/period,np.r_[col,col[0]]) for col in cols]).T
    assert 45<=period<=190 and np.ptp(table[:,4])>24 and np.ptp(table[:,5])>6
    return table,start,period

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("folder",type=Path)
    args=parser.parse_args()
    header=["// Derived from the CMU Graphics Lab locomotion captures. See Tools/BakeSurveyGait.py.",
            "// Hip lift and sway, followed by wrist travel/lift and boot travel/lift/pitch per side.","namespace SurveyGait","{"]
    for name,num in [("Walk","07"),("Run","09")]:
        rows,first,period=sample(args.folder,num)
        print(name,"cycle",first,period,"peak-to-peak cm/degrees",np.round(np.ptp(rows,axis=0),1))
        header.append("constexpr float "+name+"[32][12] = {")
        for row in rows:header.append("    {"+", ".join(f"{v:.3f}f" for v in row)+"},")
        header.append("};")
    header.append("}")
    (Path(__file__).resolve().parents[1]/"Source/StarProject/SurveyGait.inl").write_text("\n".join(header)+"\n")
if __name__=="__main__":main()

