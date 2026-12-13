"""Meridian control tower and pallet elevator. All coordinates are UE local metres."""
import bpy
import math
from pathlib import Path
import sys
from mathutils import Vector

root=Path(__file__).resolve().parent
sys.path.insert(0,str(root))
sys.dont_write_bytecode=True
from BuildArchitecture import Mesh

paint='ServiceIvory'
dark='MillSteel'
teal='GalleryTeal'
concrete='CastAggregate'
glass='EnclosurePane'
rubber='ApronGrit'
yellow='CraneOchre'
steel='BrushedNickel'


def tower(m):
    def radial(r,i,z):
        a=math.tau*i/32.
        return Vector((r*math.cos(a),r*math.sin(a),z))
    def core(profile,mat):
        m.lathe((0,0,0),profile,mat,64)

    core([(0,9.55),(.8,9.55),(1.15,9.13),(5.8,8.85),(6.1,8.2)],concrete)
    core([(5.9,7.6),(9,7.19),(34.,7.08),(57.,7.04),(59.,8.1)],paint)
    for z in (6.4,23.8,41.2,57.):
        core([(z,7.26),(z+.17,7.36),(z+.44,7.36),(z+.63,7.17)],teal)
    for j in range(0,32,4):
        m.beam(radial(9.51,j,.09),radial(7.58,j,57.4),.53,.66,paint)
        m.beam(radial(7.51,j,57.15),radial(15.24,j,64.37),.55,.68,dark)
        m.beam(radial(7.52,j,57.15),radial(13.88,j+2,63.81),.36,.42,paint)
        m.beam(radial(9.44,j+2,.53),radial(9.10,j+2,5.35),2.35,.16,teal)
        if j%8==0:
            m.beam(radial(7.32,j+2,6.05),radial(7.16,j+2,58.7),1.95,.61,teal)
            for off in (-.40,.40):
                m.tube(radial(7.57,j+2+off,6.12),radial(7.38,j+2+off,58.2),.105,paint)
            for z in range(9,57,3):
                m.beam(radial(7.63,j+1.54,z),radial(7.63,j+2.46,z),.16,.19,dark)

    # Inclined control room glazing sits outside the opaque console and ceiling.
    core([(57.7,7.66),(59.55,8.63),(63.18,13.43),(64.34,15.32)],paint)
    core([(62.70,13.04),(63.04,13.59),(63.37,13.76)],teal)
    core([(64.,15.47),(64.26,15.82),(64.71,15.82),(65.16,15.06)],dark)
    core([(64.68,14.64),(65.93,14.96),(66.31,15.21)],paint)
    core([(65.68,12.63),(67.52,12.63),(67.88,11.7)],teal)
    core([(67.74,8.71),(72.56,9.43)],dark)
    core([(66.31,15.04),(71.91,15.92)],glass)
    core([(71.64,16.16),(71.98,16.48),(72.48,16.48)],teal)
    core([(72.27,16.52),(72.78,16.52),(73.35,14.91),(73.54,10.97)],paint)
    core([(73.49,10.28),(74.15,10.28),(74.41,9.7)],dark)
    core([(74.27,6.11),(76.,5.8),(77.23,4.69),(78.06,1.89)],paint)
    for i in range(32):
        m.beam(radial(15.06,i,66.17),radial(16.,i,71.85),.20,.30,paint if i%4==0 else dark)
        m.beam(radial(15.53,i,69.29),radial(15.53,i+1,69.29),.09,.14,dark)
        m.tube(radial(15.64,i,64.58),radial(15.64,i,65.82),.055,dark)
        m.tube(radial(15.64,i,65.82),radial(15.64,i+1,65.82),.067,paint)
    for side in (-1,1):
        p=(0,side*6.75,74.1)
        m.tube(p,(0,side*6.75,76.4),.7,teal,20,.47)
        m.tube((0,side*6.75,76.3),(0,side*6.75,85.32),.18,dark,14,.112)
        for z in (78.3,81.3,84.3):
            m.tube((-1.12,side*6.75,z),(1.12,side*6.75,z),.092,paint)
    m.tube((0,0,77.8),(0,0,89.52),.26,teal,16,.09)


def bridge(m):
    for x in (-3.1,3.1):
        m.slab((x,0,.43),1.25,2.06,.39,dark,.13)
        for s in (-1,1):
            m.tube((x,s*.81,.40),(x,s*1.095,.40),.395,rubber,32)
            for r,dist,mat in ((.272,1.113,steel),(.198,1.122,dark),(.093,1.16,steel)):
                m.tube((x,s*1.09,.40),(x,s*dist,.40),r,mat,24)
        m.slab((x,0,.79),.57,.51,1.00,yellow,.065)
        m.slab((x,0,1.44),.35,.36,.56,steel,.043)
        for s in (-1,1):
            m.beam((x,s*.68,.72),(x*.55,s*.68,1.99),.12,.18,dark)
            m.slab((x+s*.287,0,1.51),.063,.44,.33,dark)
        m.slab((x,.89,.79),.29,.27,3.30,yellow,.037)
        m.slab((x,.745,1.05),.173,.052,2.96,dark)
        m.slab((x,.70,1.08),.065,.054,2.90,steel)
        m.slab((x,.89,4.03),.31,.28,.089,dark,.013)
    m.slab((0,0,1.865),7.50,2.38,.197,paint,.086)
    m.slab((0,0,2.05),7.31,2.09,.042,dark,.012)
    for s in (-1,1):
        m.slab((0,s*1.054,2.032),7.33,.079,.146,dark)
    for i in range(11):
        x=-2.91+i*.582
        m.tube((x,-.97,2.204),(x,.97,2.204),.081,steel,24)
        for s in (-1,1):
            m.slab((x,s*1.036,2.086),.162,.156,.165,paint,.018)
            m.tube((x,s*.94,2.204),(x,s*1.149,2.204),.046,dark,14)
            m.tube((x,s*1.123,2.204),(x,s*1.161,2.204),.029,steel,6)
    for x in (-3.43,-2.06,-.69,.69,2.06,3.43):
        m.slab((x,-1.165,1.956),.108,.112,.19,dark,.017)
        m.tube((x,-1.165,2.06),(x,-1.165,3.19),.032,steel)
    for z in (2.642,3.192):
        m.tube((-3.46,-1.165,z),(3.46,-1.165,z),.035,steel)
        for s in (-1,1):
            m.tube((s*3.43,-1.165,z),(s*3.48,-1.165,z),.04,yellow)
    for y in (-.58,0.,.58):
        m.slab((1.74,y,2.285),1.84,.165,.106,dark,.026)
    m.slab((1.74,0.,2.389),1.84,1.52,.073,steel,.022)
    m.slab((1.74,0.,2.46),1.66,1.36,.503,paint,.076)
    m.slab((1.74,0.,2.955),1.70,1.4,.085,dark,.055)
    for x in (1.21,2.27):
        m.slab((x,0,2.445),.046,1.411,.618,yellow,.009)


if __name__=='__main__':
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    bpy.context.scene.unit_settings.system='METRIC'
    for name,rgb in ((paint,(.56,.51,.42)),(concrete,(.26,.23,.19)),(dark,(.08,.09,.1)),
                     (teal,(.05,.14,.15)),(yellow,(.61,.32,.048)),(steel,(.4,.39,.34)),
                     (rubber,(.045,.04,.034)),(glass,(.065,.125,.126))):
        bpy.data.materials.new(name).diffuse_color=(*rgb,1.)
    for name,build,radius in (('MeridianPortTower',tower,.054),('PortLoadingBridge',bridge,.006)):
        m=Mesh()
        build(m)
        print(name,m.asset(name,radius))
        if build==tower:
            bpy.data.objects[name].location.x=-57
    bpy.ops.wm.save_as_mainfile(filepath=str(root/'Apron.blend'),compress=True)
