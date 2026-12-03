"""Assemble fixed-view QA plates and a local comparison viewer using native engine captures."""
from pathlib import Path
from PIL import Image, ImageOps, ImageDraw, ImageFont
import hashlib, json, html, os
ROOT=Path(__file__).resolve().parents[1]
BASE=ROOT/'Build/Evidence/EnvironmentReview'
PHOTO=ROOT/'ArtSource/ReferencePlates/Photo'
PLATES=BASE/'plates'
PLATES.mkdir(exist_ok=True)
photos=json.loads((PHOTO/'sources.json').read_text())
photos.update(json.loads((PHOTO/'SpaceReferences.json').read_text()))
shots=('far','walk','near')
lights=('hdri','sun','cloud','night')
font=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',18)
titlefont=ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf',24)
def rel(p):return Path(os.path.relpath(p,BASE)).as_posix()
def choose(name):
    low=name.lower()
    if any(k in low for k in ('station','berth','hatch','archivepressure')):return photos['station'][0]
    if any(k in low for k in ('archivebay','archivereturn','archivecounter')):return photos['station'][1]
    if any(k in low for k in ('clerk','archivist','technician','staff','opticalbench')) and photos.get('field_personnel'):return photos['field_personnel'][0]
    for tokens,file in [(('ice','cold','rime','glacier','thermal','firn'),'gulkana'),(('ash','cinder','lava','flow','kiln','scoria'),'kilauea'),(('rail','transit','carriage','express','concourse','terminal','guideway'),'charlestown'),(('quarry','basalt','block','slab','chip','blade'),'basalt-column'),(('pit','ore','ferrum','headframe','hoist','mine','redbank'),'quincy'),(('bed','ledge','rock','talus','face'),'yellowstone'),(('staff','clerk','desk','cabinet','counter','tool','vice','hammer','spanner'),'big-boy-gauge'),(('hangar','stack','hatch','vessel','berth','pipe','fitting'),'big-boy-stack')]:
        if any(x in low for x in tokens):
            for values in photos.values():
                for a in values:
                    if a['file'].startswith(file):return a
    return photos['rail'][0]
def fit(path,size):
    with Image.open(path) as im:return ImageOps.contain(im.convert('RGB'),size,Image.Resampling.LANCZOS)
def write_plate(name,phase,photo):
    root=BASE/phase/name; w,h=300,225
    sheet=Image.new('RGB',(w*4,5*(h+25)+56),(25,29,31)); d=ImageDraw.Draw(sheet)
    d.text((10,9),name+'   /   '+phase.upper(),font=titlefont,fill='white')
    for y,l in enumerate(lights):
        for x,s in enumerate(shots):
            a=fit(root/(l+'-'+s+'.png'),(w,h)); off=(x*w,48+y*(h+25));sheet.paste(a,off);d.text((off[0]+8,off[1]+h),l+'  /  '+s,font=font,fill='#e8e7da')
    shift=3*w
    a=fit(root/'hdri-walk.png',(w,h)).convert('L');sheet.paste(a,(shift,48))
    d.text((shift+8,48+h),'Neutral light · greyscale',font=font,fill='white')
    photo_path=PHOTO/photo['file']; a=fit(photo_path,(w,2*h));sheet.paste(a,(shift,48+h+30)); y=48+h+35+a.height
    for line in ('Photographic reference',*wrap(photo['title'],26),*wrap(photo['creator'],27)):
        d.text((shift+8,y),line,font=font,fill='#e8e7da');y+=24
    sheet.crop((0,0,w*4,48+4*(h+25))).save(PLATES/(name+'-'+phase+'.webp'),quality=89,method=4)
def wrap(s,n):
    words=s.split();lines=['']
    for w in words:
        if len(lines[-1])+len(w)+1>n and lines[-1]:lines.append(w)
        else:lines[-1]=(lines[-1]+' '+w).strip()
    return lines
before=json.loads((BASE/'before/frames.json').read_text())
after=json.loads((BASE/'after/frames.json').read_text())
rows={}
for name,record in after.items():
    photo=choose(name)
    for phase in ('before','after') if name in before else ('after',):write_plate(name,phase,photo)
    rows[name]={'before':name in before,'folder':record['asset'].split('/')[3],'photo':photo,'photoPath':rel(PHOTO/photo['file'])}
def render():
    return """<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Field environment review</title><style>
:root{color-scheme:dark;font:16px/1.5 "Segoe UI",sans-serif;background:#15191a;color:#f1eee8}*{box-sizing:border-box}body{max-width:1450px;margin:auto;padding:2.5vw}h1{font-weight:550;letter-spacing:-.04em;font-size:clamp(28px,3vw,48px);margin:0}header,nav{display:flex;align-items:center;gap:1em;flex-wrap:wrap;margin-bottom:1.1em}nav{border-block:1px solid #4a5353;padding:.8em 0}select{font:inherit;background:#293333;color:#fff;border:1px solid #596765;border-radius:.3em;padding:.35em}a{color:#acd8c6;text-underline-offset:3px}.views{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(380px,100%),1fr));gap:1em}figure{margin:0}figure img{width:100%;height:auto;display:block;background:#080b0c}figcaption{padding:.4em 0}.secondary{margin-top:1em;display:grid;grid-template-columns:1fr 1fr;gap:1em}.secondary img{max-height:32vh;object-fit:contain;object-position:left}.controls{display:flex;gap:.6em;flex-wrap:wrap}small{color:#becac5}</style>
<header><h1>Field environment review</h1></header><nav><label>Asset <select id="asset"></select></label><label>Light <select id="light"><option value="hdri">Neutral environment</option><option value="sun">Direct sun</option><option value="cloud">Overcast</option><option value="night">Night</option></select></label><label>Distance <select id="distance"><option value="far">Silhouette</option><option value="walk" selected>Walking</option><option value="near">Close</option></select></label></nav><div class="views"><figure id="old"><img id="imOld"><figcaption>Before</figcaption></figure><figure><img id="imNew"><figcaption id="caption"></figcaption></figure></div><div class="controls"><a id="plate">All twelve views and greyscale</a> <a id="plateOld">Baseline plate</a> <a href="after/audit.json">Material and geometry measurements</a></div><div class="secondary"><figure><img id="ref"><figcaption><a id="credit"></a></figcaption></figure><figure><img src="../../../ArtSource/ReferencePlates/Worlds/field-environment-directions.png"><figcaption>Generated art directions</figcaption></figure></div>
<script>const rows=DATA;const by=id=>document.getElementById(id);const menu=by('asset');for(const n of Object.keys(rows).sort()){const opt=document.createElement('option');opt.value=n;opt.text=rows[n].folder+' / '+n;menu.add(opt)}menu.value='QuarryBasalt';function show(){const n=menu.value,r=rows[n],file=by('light').value+'-'+by('distance').value+'.png';by('imNew').src='after/'+n+'/'+file;by('old').hidden=!r.before;by('plateOld').hidden=!r.before;if(r.before){by('imOld').src='before/'+n+'/'+file;by('plateOld').href='plates/'+n+'-before.webp'}by('caption').textContent=r.before?'After':'New asset';by('ref').src=r.photoPath;by('credit').href=r.photo.source_url;by('credit').textContent=r.photo.title+' · '+r.photo.creator;by('plate').href='plates/'+n+'-after.webp'}document.querySelectorAll('select').forEach(el=>el.onchange=show);show()</script></html>""".replace('const rows=DATA','const rows='+json.dumps(rows).replace('</','<\\/'))
(BASE/'index.html').write_text(render(),encoding='utf-8')
pairs=[n for n in ('QuarryBasalt','MeridianExpress','FieldDesk','StationBerth') if n in before and n in after]
blind=Image.new('RGB',(800,330*len(pairs)),(23,27,30));draw=ImageDraw.Draw(blind);key={}
for y,name in enumerate(pairs):
    order=['after','before'] if hashlib.sha256(name.encode()).digest()[0]%2 else ['before','after']
    key[name]={'A':order[0],'B':order[1]}
    for x,phase in enumerate(order):
        im=fit(BASE/phase/name/'hdri-walk.png',(400,300));blind.paste(im,(400*x,330*y));draw.text((400*x+8,330*y+300),name+' · '+('A' if x==0 else 'B'),font=font,fill='white')
blind.save(BASE/'BlindReview.webp',quality=91)
(BASE/'BlindKey.json').write_text(json.dumps(key,indent=2))
print('Lookdev plates',len(rows),len(before))
