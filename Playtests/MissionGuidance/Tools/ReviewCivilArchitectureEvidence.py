"""Compare paired, unmodified native captures and per-camera frame times."""
import argparse
import csv
from collections import defaultdict
import json
from pathlib import Path
import statistics
from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat

root=Path(__file__).resolve().parents[1]/"Build/Evidence/ArchitectureRefit"
before=root/"BeforeFinal"
groups={
    "meridian-port-city":("01-terminal","02-hangars","03-skyline","04-express"),
    "urban-interiors":("05-exchange","06-quarry","12-train-interior"),
    "field-streets":("07-redbank","08-coldstep","09-ashgate"),
    "orbital-archive":("10-station","11-archive"),
}
labels={
    "01-terminal":"Meridian passenger terminal","02-hangars":"Meridian maintenance apron",
    "03-skyline":"Meridian civic avenue","04-express":"Airport express platform",
    "05-exchange":"Geological Exchange","06-quarry":"Quarry 04 batch silos","07-redbank":"Ferrum / Redbank",
    "08-coldstep":"Rime / Coldstep","09-ashgate":"Cinder / Ashgate","10-station":"Orbital pressure laboratory",
    "11-archive":"Archive return station","12-train-interior":"Express passenger interior",
    "13-hangar-workshop":"Maintenance workshop and inspection cradles","14-avenue-pedestrian":"Civic avenue at walking height",
    "15-redbank-service":"Redbank compressor service bay","16-coldstep-airlock":"Coldstep insulated entrance and reservoir",
    "17-exchange-clerk":"Geological Exchange clerk","18-archive-archivist":"Orbital archivist",
}


def timings(folder):
    values=defaultdict(list)
    for item in csv.DictReader((folder/"frame-ms.csv").read_text().splitlines()):
        values[item["scene"]].append(float(item["frame_ms"]))
    return {k:{"frames":len(v),"median_ms":round(statistics.median(v),3),
               "p95_ms":round(statistics.quantiles(v,n=20)[18],3)} for k,v in values.items()}


def lamp_readback(after):
    earlier=root/"AfterRefined"
    if earlier==after or not (earlier/"16-coldstep-airlock.png").is_file():return
    areas={"hangar_floor":("02-hangars",(410,409,640,420)),
           "near_hangar_floor":("13-hangar-workshop",(275,462,600,560)),
           "exchange_worktop":("05-exchange",(185,303,399,331)),
           "archive_counter":("11-archive",(2,264,679,293)),
           "redbank_front_cabinets":("15-redbank-service",(380,227,630,357)),
           "coldstep_door":("16-coldstep-airlock",(678,290,728,386))}
    result={}
    for name,(view,rect) in areas.items():
        row={"capture":view,"pixels_xyxy":rect}
        for label,folder in (("prior",earlier),("current",after)):
            gray=Image.open(folder/(view+".png")).convert("L").crop(rect)
            counts=gray.histogram();total=sum(counts)
            row[label]={"median_srgb_luma_0_255":int(ImageStat.Stat(gray).median[0]),
                        "fraction_245_or_brighter":round(sum(counts[245:])/total,4)}
        result[name]=row
    (root/"practical-light-readback.json").write_text(json.dumps(result,indent=2)+"\n")


def main(after,portrait_folder=None):
    font=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",18)
    info={}
    for group,scenes in groups.items():
        width,height=540,304
        sheet=Image.new("RGB",(width*2+3,34+(height+30)*len(scenes)),(22,25,25))
        draw=ImageDraw.Draw(sheet)
        draw.text((8,4),"Original",font=font,fill=(238,238,233))
        draw.text((width+11,4),"Rebuilt",font=font,fill=(238,238,233))
        for i,name in enumerate(scenes):
            images=[Image.open(folder/(name+".png")).convert("RGB") for folder in (before,after)]
            assert images[0].size==images[1].size== (1080,608),(name,images[0].size,images[1].size)
            delta=ImageStat.Stat(ImageChops.difference(*images))
            info[name]={"rgb_mean_absolute_delta":round(sum(delta.mean)/3,2)}
            y=34+i*(height+30)
            for j,img in enumerate(images):
                sheet.paste(img.resize((width,height),Image.Resampling.LANCZOS),((width+3)*j,y))
            draw.text((8,y+height+2),labels[name],font=font,fill=(222,225,220))
        sheet.save(root/("matched-"+group+".jpg"),quality=92,subsampling=0)
    details=[key for key in labels if key[:2] in ("13","14","15","16")]
    if all((after/(name+".png")).is_file() for name in details):
        width,height=740,416
        sheet=Image.new("RGB",(2*width+3,2*(height+30)),(22,25,25));draw=ImageDraw.Draw(sheet)
        for i,name in enumerate(details):
            img=Image.open(after/(name+".png")).convert("RGB")
            x=(i%2)*(width+3);y=(i//2)*(height+30)
            sheet.paste(img.resize((width,height),Image.Resampling.LANCZOS),(x,y))
            draw.text((x+8,y+height+2),labels[name],font=font,fill=(222,225,220))
        sheet.save(root/"walking-height-details.jpg",quality=94,subsampling=0)
    people=("17-exchange-clerk","18-archive-archivist")
    portrait_folder=portrait_folder or after
    if all((portrait_folder/(name+".png")).is_file() for name in people):
        width,height=740,416
        sheet=Image.new("RGB",(2*width+3,height+30),(22,25,25));draw=ImageDraw.Draw(sheet)
        for i,name in enumerate(people):
            x=(width+3)*i
            img=Image.open(portrait_folder/(name+".png")).convert("RGB")
            sheet.paste(img.resize((width,height),Image.Resampling.LANCZOS),(x,0))
            draw.text((x+8,height+2),labels[name],font=font,fill=(222,225,220))
            info.setdefault(name,{})["portrait"]=str((portrait_folder/(name+".png")).relative_to(root))
        sheet.save(root/"people-at-the-counter.jpg",quality=95,subsampling=0)
    frames={"before":timings(before),"after":timings(after)}
    for label,values in frames.items():
        for name,stats in values.items():info.setdefault(name,{})[label]=stats
    (root/"matched-review.json").write_text(json.dumps(info,indent=2)+"\n")
    lamp_readback(after)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--after",default="AfterPlacement")
    parser.add_argument("--people-folder")
    args=parser.parse_args()
    main(root/args.after,root/args.people_folder if args.people_folder else None)
