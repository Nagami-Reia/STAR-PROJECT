"""Lay out full game captures beside the publisher's official screenshots at the same display width."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
from urllib.request import Request, urlopen

from PIL import Image, ImageDraw, ImageFont, ImageOps

ROOT=Path(__file__).resolve().parents[2]
EVIDENCE=ROOT/"Build/Evidence"
REFERENCES=EVIDENCE/"OvernightReferences"
CATEGORIES={
    "aircraft":("Aircraft parked on the flight line","War Thunder","WT",3,"OvernightFirstWatchMeridian/dispatch.png"),
    "formation":("Aircraft against ground and sky","War Thunder","WT",7,"OvernightFirstWatchMeridian/block-2.png"),
    "approach":("Terrain on final approach","Microsoft Flight Simulator 2024","MSFS",5,"OvernightFerryRehearsal/04-Ferrum-approach.png"),
    "interior":("Lived-in interiors and cockpit finishes","Star Citizen","SC",2,"OvernightBaselineMeridianB/08-inside-the-door.png"),
    "street":("Settlement at pedestrian eye level","Star Citizen","SC",0,"OvernightBaselineMeridianB/06a-visible-city-car-door.png"),
    "landing-zone":("Working space around a parked ship","Star Citizen","SC",1,"OvernightBaselineMeridianB/01-spaceport.png"),
    "rock":("Rock scale, debris and ground contact","Death Stranding","DS",27,"GeologyShippingFinal03Cinder/01-exposure.png"),
}
AGENTS={"User-Agent":"Mozilla/5.0 (Windows NT 10.0; Win64; x64)"}

def fetch(url):
    with urlopen(Request(url,headers=AGENTS),timeout=30) as response:
        return response.read()

def font(size):
    return ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",size)

def references():
    index=json.loads((REFERENCES/"links.json").read_text(encoding="utf-8-sig"))
    lookup={(r[0],r[1]):r for r in index}
    raw=REFERENCES/"PublisherScreens";raw.mkdir(exist_ok=True)
    wt_index=REFERENCES/"WT-gallery.html"
    if not wt_index.exists():wt_index.write_bytes(fetch(lookup["WT",3][2]))
    wt=wt_index.read_text(encoding="utf8")
    def get(item):
        name,entry=item
        _,_,series,num,_=entry
        _,_,page,image_url,_=lookup[series,num]
        if series=="WT":
            asset=image_url.split("%2F")[-1].split("_")[0]
            links=re.findall(r'href="(https://staticfiles\.warthunder\.com/[^"]+)"',wt)
            image_url=next(link for link in links if asset in link and "_thumbs" not in link)
        path=raw/(name+".image")
        if not path.exists():
            data=fetch(image_url)
            with Image.open(BytesIO(data)) as im:im.verify()
            path.write_bytes(data)
        with Image.open(path) as im: size=list(im.size)
        return name,{"source":page,"image":image_url,"file":str(path.relative_to(ROOT)),"size":size,
                     "sha256":sha256(path.read_bytes()).hexdigest()}
    with ThreadPoolExecutor(max_workers=4) as pool:return dict(pool.map(get,CATEGORIES.items()))

def soften(path,size):
    with Image.open(path) as im:
        frame=ImageOps.contain(im.convert("RGB"),size,Image.Resampling.LANCZOS)
    canvas=Image.new("RGB",size,(24,27,28))
    canvas.paste(frame,((size[0]-frame.width)//2,(size[1]-frame.height)//2))
    return canvas

def main(args):
    refs=references();out=REFERENCES/args.stage;out.mkdir(parents=True,exist_ok=True)
    overrides=dict(v.split("=",1) for v in args.capture)
    if not overrides.keys()<=CATEGORIES.keys():raise ValueError("Unknown comparison category")
    index={}
    for key,(topic,title,_,_,baseline) in CATEGORIES.items():
        ref=refs[key]
        capture=(EVIDENCE/overrides.get(key,baseline)).resolve()
        if not capture.is_file():raise FileNotFoundError(capture)
        img=Image.new("RGB",(1920,655),(22,27,29));draw=ImageDraw.Draw(img)
        draw.text((30,9),topic,font=font(31),fill=(243,243,229))
        draw.text((30,61),"STAR-PROJECT  /  "+args.stage,font=font(23),fill=(165,215,200))
        draw.text((974,61),title,font=font(23),fill=(211,194,167))
        img.paste(soften(capture,(938,528)),(12,107))
        img.paste(soften(ROOT/ref["file"],(938,528)),(968,107))
        img.save(out/(key+".jpg"),quality=92)
        index[key]={"topic":topic,"title":title,"capture":str(capture.relative_to(ROOT)),"view":key+".jpg",**ref}
    (out/"index.json").write_text(json.dumps(index,indent=2),encoding="utf8")
    tiles=Image.new("RGB",(1000,((len(index)+1)//2)*177),(22,27,29))
    for i,key in enumerate(index):
        with Image.open(out/(key+".jpg")) as image:
            tiles.paste(image.resize((500,171),Image.Resampling.LANCZOS),((i%2)*500,(i//2)*177))
    tiles.save(out/"overview.jpg",quality=92)
    print(out,flush=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("stage")
    parser.add_argument("--capture",action="append",default=[],metavar="CATEGORY=EVIDENCE_PATH")
    main(parser.parse_args())
