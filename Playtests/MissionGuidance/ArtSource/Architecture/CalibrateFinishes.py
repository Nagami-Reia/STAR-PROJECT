"""Build game ORMs from registered Poly Haven scans, preserving the provider originals."""
from hashlib import sha256
import json
from pathlib import Path
import numpy as np
from PIL import Image

root=Path(__file__).resolve().parent


def encoded(path):
    return np.asarray(Image.open(path).convert("RGB"),dtype=np.float32)/255.


def run():
    destination=root/"Calibrated";destination.mkdir(exist_ok=True)
    sources=json.loads((root/"Finishes.json").read_text());receipt={}
    for name,info in sources.items():
        paths={key:root/"Finishes"/value["file"] for key,value in info["maps"].items()}
        packed=encoded(paths["ORM"]);rgb=encoded(paths["Color"])
        rough=packed[:,:,1];measured=packed[:,:,2]
        rust=(rgb[:,:,0]-rgb[:,:,2])/(.15+rgb.mean(axis=2))
        # Relative red/blue reflectance identifies rust films in the same texels as the
        # measured colour scan. The worn deck and grate retain their bright rubbed contact edges.
        if name=="Cladding":
            score=.106-rust+.43*(measured-.20)+.28*(.52-rough)
        elif name=="Deck":
            score=measured-.735+.37*(.21-rust)
        elif name=="Grate":
            score=measured-.24+.44*(.53-rust)
        else:
            score=np.full_like(rough,-1.)
        blend=np.clip((score+.0015)/.003,0.,1.)
        packed[:,:,2]=blend*blend*(3.-2.*blend)
        if name=="Precast":
            rough[:]=np.clip(.825+(rough-rough.mean())*2.45,.53,.98)
        file=destination/f"T_{name}ORM.png"
        Image.fromarray(np.rint(packed*255.).astype(np.uint8)).save(file,optimize=False)
        paths["ORM"]=file
        readback=encoded(file);metal=readback[:,:,2];r=readback[:,:,1]
        endpoints=float(((metal<=.05)|(metal>=.95)).mean())
        assert endpoints>=.95,(name,endpoints)
        assert name!="Precast" or r.std()>=.035
        receipt[name]={"files":{key:{"path":path.relative_to(root).as_posix(),"sha256":sha256(path.read_bytes()).hexdigest()}
                                  for key,path in paths.items()},
                       "roughness_mean":float(r.mean()),"roughness_sd":float(r.std()),
                       "metallic_coverage":float((metal>.5).mean()),"metallic_near_endpoints":endpoints}
    (root/"GameFinishes.json").write_text(json.dumps(receipt,indent=2)+"\n")


if __name__=="__main__":run()
