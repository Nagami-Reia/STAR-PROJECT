"""Silkscreen key legends and de-light the flight station's imaged powder coat."""
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from scipy.ndimage import gaussian_filter
from FlightDeckLayout import LEGENDS
here=Path(__file__).resolve().parent
out=here/"Finishes"
atlas=Image.new("RGB",(1024,1024),(44,39,33));draw=ImageDraw.Draw(atlas)
for i,label in enumerate(LEGENDS):
    x=(i%8)*128;y=(i//8)*128
    size=70 if len(label)==1 else 48
    font=ImageFont.truetype("C:/Windows/Fonts/arial.ttf",size)
    while font.getlength(label)>116:
        size-=2;font=ImageFont.truetype("C:/Windows/Fonts/arial.ttf",size)
    draw.text((x+64,y+64),label,anchor="mm",font=font,fill=(222,212,182))
atlas.save(out/"T_DeckLabels.png",optimize=True)
source=np.array(Image.open(here.parent/"ReferencePlates/Ship/flight-station.png").convert("RGB").resize((1672,941)),float)/255
# Broad unmarked pieces of the dark glare cowl and the aged warm-ivory side lining.
for name,box in (("Graphite",(535,222,623,238)),("Cabin",(1547,465,1593,510))):
    l,t,r,b=box
    rgb=source[t:b,l:r]
    lum=rgb@np.array([.2126,.7152,.0722]);grain=(lum-gaussian_filter(lum,5,mode="reflect"))
    g=np.block([[grain,grain[:,::-1]],[grain[::-1],grain[::-1,::-1]]])
    g=np.tile(g,(int(np.ceil(512/g.shape[0])),int(np.ceil(512/g.shape[1]))))[:512,:512]
    g+=np.random.default_rng(962 if name=="Graphite" else 285).normal(0,.017,(512,512))
    gr=np.uint8(255*np.clip(.5+g*3.2,0,1));Image.fromarray(np.repeat(gr[:,:,None],3,axis=2)).save(out/("T_"+name+"Grain.png"),optimize=True)
    dy,dx=np.gradient(gaussian_filter(g,.7,mode="wrap"))
    n=np.stack((-dx*3.2,dy*3.2,np.ones_like(dx)),-1);n/=np.linalg.norm(n,axis=2,keepdims=True)
    Image.fromarray(np.uint8(255*(n*.5+.5))).save(out/("T_"+name+"Normal.png"),optimize=True)

# Cream lining is a half-metre repeat of painted metal with small exposed chips.
# The high frequencies come from a paint-only area of the concept's side panel.
rng=np.random.default_rng(13029)
plate=source[464:510,1547:1593]@np.array([.2126,.7152,.0722])
plate=plate-gaussian_filter(plate,3.)
tile=np.block([[plate,plate[:,::-1]],[plate[::-1],plate[::-1,::-1]]])
high=np.tile(tile,(6,6))[:512,:512]
noise=rng.normal(0.,1.,high.shape)
flecks=gaussian_filter(noise,1.1,mode="wrap")
chip=np.clip((flecks-.63)*5.0,0.,1.)
scuff=np.clip((-flecks-.58)*.60,0.,.20)
uneven=gaussian_filter(noise,8.,mode="wrap")*.25+high*.36
pigment=np.array([.65,.538,.406])+uneven[:,:,None]+scuff[:,:,None]*.40
colour=pigment*(1.-chip[:,:,None])+np.array([.188,.135,.100])*chip[:,:,None]
Image.fromarray(np.uint8(255*np.clip(colour,0,1))).save(out/"T_PressureLiner.png",optimize=True)
dy,dx=np.gradient(gaussian_filter(high*.30-chip*.22,.6,mode="wrap"))
norm=np.stack((-dx,dy,np.ones_like(dx)),-1);norm/=np.linalg.norm(norm,axis=2,keepdims=True)
Image.fromarray(np.uint8(255*(norm*.5+.5))).save(out/"T_PressureLinerNormal.png",optimize=True)


# Developed coating for the formed front panels. Only metal and printed panel
# borders survive this mask; the windows, screens, gauge faces and controls are separate parts.
from FlightDeckLayout import SCREENS,GAUGES
lm=Image.new("L",(1672,941),0);m=ImageDraw.Draw(lm)
m.polygon([(86,323),(174,283),(361,225),(635,203),(711,189),(962,187),(1018,204),(1345,234),
           (1503,270),(1597,304),(1590,424),(1465,437),(1370,519),(1300,654),
           (981,654),(946,602),(693,603),(389,600),(310,524),(143,481)],fill=255)
for name,(rect,_) in SCREENS.items():
    l,t,r,b=rect
    m.rounded_rectangle((l-4,t-4,r+4,b+4),5,fill=0)
for name,u,v,r in GAUGES:
    if name=="CAB":u,v=256,359  # Location of the pictured instrument in the source photograph.
    m.ellipse((u-r-4,v-r-4,u+r+4,v+r+4),fill=0)
for box in [(318,443,388,553),(708,275,961,429),(1304,308,1411,504),(1415,293,1606,431),(707,570,957,645)]:
    m.rectangle(box,fill=0)
for cx,cy in [(367,329),(367,389),(740,239),(937,238)]:
    m.ellipse((cx-16,cy-16,cx+16,cy+16),fill=0)
for name in ("NAV","TERR","SYS"):
    (l,t,r,b),_=SCREENS[name]
    for j in range(5):
        yy=t+13+(b-t-26)*j/4;xx=l+16+(r-l-32)*j/4
        for x in (l-24,r+24):m.rectangle((x-9,yy-8,x+9,yy+8),fill=0)
        for y in (t-16,b+17):m.rectangle((xx-9,y-7,xx+9,y+7),fill=0)
mask=gaussian_filter(np.asarray(lm,dtype=float)/255.,.60)
luma=source@np.array([.2126,.7152,.0722])
low=gaussian_filter(luma,8.,mode="nearest")
sample=np.clip((luma-low)*.90,-.22,.37)
rng=np.random.default_rng(49021)
grain=rng.normal(0,.015,luma.shape)+.014*np.sin(np.indices(luma.shape)[0]/23.)
field=np.array([.263,.242,.212])[None,None,:]+grain[:,:,None]
colour=np.clip(field+mask[:,:,None]*(sample[:,:,None]+(source-low[:,:,None])*.19),.065,.75)
albedo=Image.fromarray(np.uint8(255*colour)).resize((2048,1024),Image.Resampling.LANCZOS)
albedo.save(out/"T_FlightPanel.png",optimize=True)
dy,dx=np.gradient(gaussian_filter(sample*mask,.85))
n=np.stack((-dx*.85,dy*.85,np.ones_like(dx)),-1);n/=np.linalg.norm(n,axis=2,keepdims=True)
Image.fromarray(np.uint8(255*(n*.5+.5))).resize((2048,1024),Image.Resampling.BILINEAR).save(out/"T_FlightPanelNormal.png",optimize=True)
