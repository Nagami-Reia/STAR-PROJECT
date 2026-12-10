"""Paint the transfer gallery signs and receiving-room chart onto one station atlas."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

out = Path(__file__).resolve().parents[1] / "ArtSource/OrbitalStation/T_ReceivingSigns.png"
image = Image.new("RGB", (2048, 1024))
pen = ImageDraw.Draw(image)
navy = (22, 43, 50)
blue = (48, 82, 87)
mist = (169, 193, 181)
ivory = (236, 232, 208)
aqua = (112, 196, 185)
ochre = (230, 174, 93)


def label(x, y, text, size, ink=ivory, mono=False):
    name = "consola.ttf" if mono else "bahnschrift.ttf"
    pen.text((x, y), text, font=ImageFont.truetype(name, size), fill=ink, anchor="lt")


def route_plate(x, y, code, name, sub, color):
    pen.rectangle((x, y, x+1023, y+255), fill=navy)
    pen.rectangle((x+14, y+14, x+1009, y+240), outline=blue, width=3)
    pen.rectangle((x+34, y+34, x+230, y+220), fill=color)
    label(x+59, y+84, code, 104, navy)
    label(x+267, y+57, name, 86)
    label(x+273, y+166, sub, 33, mist, mono=True)


route_plate(0, 0, "G1", "TRANSFER", "RECEIVING  01   /   INBOUND", aqua)
route_plate(1024, 0, "01", "RECEIVING", "DOCK SERVICES   /   ARRIVALS", ochre)
route_plate(0, 256, "01", "DOCK EXIT", "TRANSFER GALLERY   /   APRON", aqua)
route_plate(1024, 256, "ST", "STOWAGE", "STATION STORES   /   DECK 01", mist)

# Wall chart, as seen facing the duty desk. The route on the chart follows the
# real outer apron, long gallery, open pressure frame and receiving compartment.
pen.rectangle((0, 512, 1023, 1023), fill=navy)
pen.rectangle((31, 536, 992, 999), outline=blue, width=3)
label(52, 557, "MERIDIAN   /   DOCK SERVICES", 26, aqua, True)
label(49, 605, "Transfer control", 67)
pen.line((52, 694, 973, 694), fill=mist, width=2)
for gx in range(64, 635, 27):
    pen.line((gx, 716, gx, 943), fill=(31, 58, 65))
for gy in range(727, 945, 27):
    pen.line((64, gy, 634, gy), fill=(31, 58, 65))
pen.polygon([(82,758),(224,758),(250,784),(250,873),(226,897),(82,897)],
            fill=blue, outline=mist, width=3)
pen.ellipse((115,781,209,875), outline=ivory, width=3)
pen.rectangle((249,809,502,849), outline=mist, width=3)
for gx in range(276, 496, 30):
    pen.line((gx,809,gx,818), fill=aqua, width=3)
pen.rectangle((501,761,607,895), fill=blue, outline=ochre, width=4)
pen.line((161,829,550,829), fill=aqua, width=5)
pen.ellipse((544,822,559,837), fill=ochre)
label(663, 746, "01   APRON", 30)
label(663, 804, "G1   GALLERY", 30)
label(663, 862, "R1   RECEIVING", 30, ochre)
label(54, 957, "TRANSFER DECK     /     LOCAL STATION PLAN", 23, mist, True)

# Sloping worktop insert. Keep the artwork quiet from across the room and
# give it readable labels at arm's length.
pen.rectangle((1024, 512, 2047, 1023), fill=(27, 48, 53))
label(1074, 552, "MANIFEST DESK", 54)
label(1077, 626, "DOCK 01   /   RECEIVING PROCEDURE", 29, aqua, True)
for row, (num, name, detail) in enumerate([
        ("01", "Identify berth", "DOCK"),
        ("02", "Record load", "CARGO"),
        ("03", "Assign storage", "STORES")]):
    y = 713 + row*82
    pen.line((1076,y-15,1990,y-15), fill=blue, width=3)
    label(1078, y, num, 32, ochre, True)
    label(1174, y-3, name, 40)
    label(1794, y+2, detail, 26, mist, True)
image.save(out)
