"""Registered head surface for the frontal portrait and the profile in the operator plate.

Plate coordinates are pixels in the original 1536 by 1024 image; model coordinates are metres.
Azimuth zero faces forward and the cap's UV seam is at the back of the head.
"""
import numpy as np


# Row, frontal half-width, facial plane and rear outline in the profile photograph.
SECTIONS = np.array([
    (4, 14, 1193, 1212), (22, 60, 1129, 1284), (58, 109, 1067, 1334),
    (99, 141, 1010, 1369), (150, 159, 993, 1390), (188, 171, 997, 1392),
    (220, 175, 1002, 1385), (248, 173, 1004, 1370), (282, 166, 1004, 1351),
    (309, 154, 1004, 1325), (337, 146, 1003, 1288), (354, 141, 1003, 1267),
    (369, 135, 1002, 1246), (394, 117, 996, 1216), (419, 88, 989, 1176),
    (438, 58, 999, 1141), (453, 22, 1040, 1104)
], dtype=float)
ROW_MIN, ROW_MAX = SECTIONS[0, 0], SECTIONS[-1, 0]
PIXEL_M = .00049
NECK_ROWS = np.array([454., 465., 478., 492., 504., 511.])


def curve(rows, landmarks, values):
    """Smooth Hermite interpolation with horizontal tangents at extrema."""
    values = np.asarray(values, dtype=float)
    slopes = np.diff(values) / np.diff(landmarks)
    tangents = np.empty(len(values))
    tangents[0], tangents[-1] = slopes[0], slopes[-1]
    tangents[1:-1] = np.where(slopes[:-1]*slopes[1:] > 0,
                              (values[2:]-values[:-2])/(landmarks[2:]-landmarks[:-2]), 0.)
    rows = np.clip(rows, landmarks[0], landmarks[-1])
    i = np.clip(np.searchsorted(landmarks, rows, side="right")-1, 0, len(values)-2)
    span = landmarks[i+1]-landmarks[i]
    t = (rows-landmarks[i])/span
    return ((1+2*t)*(1-t)**2*values[i] + t*(1-t)**2*span*tangents[i] +
            t*t*(3-2*t)*values[i+1] + t*t*(t-1)*span*tangents[i+1])


def gaussian(offset, radius):
    return np.exp(-.5*(offset/radius)**2)


def neck_surface(angle, row):
    """The upper neck sits inside the mandible, the lower neck inside the suit seal."""
    centre = curve(row, NECK_ROWS, [.016, .014, .011, .008, .006, .005])
    depth = curve(row, NECK_ROWS, [.049, .052, .054, .055, .060, .063])
    width = curve(row, NECK_ROWS, [.044, .047, .048, .050, .054, .057])
    t = (row-NECK_ROWS[0])/(NECK_ROWS[-1]-NECK_ROWS[0])
    muscle = .0022*gaussian(np.abs(angle)-(.97-.46*t), .13)*np.sin(np.pi*t)
    return (centre+(depth+muscle)*np.cos(angle), (width+muscle)*np.sin(angle), 1.646-.105*t)


def surface(angle, row):
    width, plane, nape = [curve(row, SECTIONS[:, 0], SECTIONS[:, k]) for k in (1, 2, 3)]
    c = np.cos(angle)
    pixel = 385. + width*np.sin(angle)
    # Start with the cranium and jaw. The nose, eyelids and lips have their own
    # lateral extent; their profile depths do not describe the whole cross section.
    front = .123 - (plane-948.)*PIXEL_M
    rear = .123 - (nape-948.)*PIXEL_M
    x = (front+rear)/2 + (front-rear)/2*np.sign(c)*np.abs(c)**.82
    dx = pixel-393.
    nose_rows = np.array([172., 195., 216., 238., 254., 271., 281., 288., 299., 309., 318.])
    bridge = curve(row, nose_rows, [0., 1.8, 4.0, 9.5, 16.5, 23., 27.3, 25.5, 15., 5.0, 0.])
    radius = curve(row, nose_rows, [21., 17., 15., 16., 17., 20., 19., 17., 12., 9., 8.])
    relief = bridge*gaussian(dx, radius)
    relief += 8.5*gaussian(np.abs(dx)-22., 8.5)*gaussian(row-294., 9.)
    relief -= 2.4*gaussian(np.abs(dx)-18., 5.)*gaussian(row-302., 3.3)
    # The upper and lower lids run along an arc over each globe.
    for centre in (329., 453.):
        eye = pixel-centre
        arc = np.maximum(0., 1.-(eye/30.)**2)
        relief += 4.0*gaussian(eye, 30.)*gaussian(row-(190.+.0028*eye**2), 8.)
        relief -= 5.1*gaussian(eye, 29.)*gaussian(row-217., 16.)
        relief += 3.6*gaussian(eye, 16.)*gaussian(row-221., 7.5)
        relief += arc*(1.9*gaussian(row-(221.-9.*arc), 2.5) + 1.1*gaussian(row-(221.+6.*arc), 2.6))
    relief += 5.1*gaussian(np.abs(dx)-81., 31.)*gaussian(row-261., 25.)
    # The paired philtral columns lead into a narrow cupid's bow. The mouth
    # corners, chin pad and jaw turn back into the cheek at different widths.
    relief += 5.0*gaussian(dx, 42.)*gaussian(row-347., 27.)
    relief += 1.6*gaussian(np.abs(dx)-8., 4.)*gaussian(row-324., 9.)
    relief += 8.6*gaussian(dx, 27.)*gaussian(row-(345.-2.4*gaussian(np.abs(dx)-9., 4.)), 6.2)
    relief += 7.2*gaussian(dx, 24.)*gaussian(row-362., 6.)
    relief -= 2.3*gaussian(dx, 30.)*gaussian(row-354., 2.4)
    relief += 5.6*gaussian(dx, 39.)*gaussian(row-412., 16.)
    x += .001*np.maximum(c, 0.)**2*relief
    return x, (pixel-385.)*PIXEL_M, 1.806-(row-4.)*.000505
