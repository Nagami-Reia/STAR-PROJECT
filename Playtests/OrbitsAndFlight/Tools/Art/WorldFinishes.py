"""Surface responses for moving stock, civil engineering, ground and station components."""
from pathlib import Path
import runpy
import unreal as u

root=Path(__file__).resolve().parents[2]
library=runpy.run_path(str(root/'Tools/Art/InstallFinishes.py'))
load,change=library['load'],library['change']
L=u.EditorAssetLibrary
E=u.MaterialEditingLibrary
P=u.MaterialProperty
base='/Game/Survey/'

# Pigments are linear reflectances. Scan normals preserve processing marks. A coating has
# no metallic response apart from chipped regions defined by the geometry masks.
def profile(family,label,pigment,lo,hi,strength,metal=False,opacity=None):
    path=base+family+'/Finishes/MI_'+label
    scalars=dict(VertexPigment=0.,PhotoColor=0.,RoughMin=lo,RoughMax=hi,NormalStrength=strength,
                 UseMetal=float(metal),Glow=0.,Wear=.17,Dirt=.16)
    if opacity is not None:scalars.update(Opacity=opacity,Dirt=.036,Wear=.018,ChipMetal=0.)
    change(path,scalars,dict(PaintColor=pigment))

def civil():
    for label,colour,minimum,maximum,strength,metal in [
        ('EnamelCream',(.717,.677,.58),.26,.462,.16,False),
        ('TransitTeal',(.436,.052,.024),.259,.431,.14,False),
        ('WindowGasket',(.019,.024,.022),.58,.774,.38,False),
        ('CabinLinoleum',(.143,.144,.126),.43,.652,.29,False),
        ('SaddleWeave',(.122,.158,.144),.663,.892,.56,False),
        ('DoorBrass',(.62,.381,.132),.216,.42,.23,True),
        ('AxlePolish',(.483,.508,.514),.183,.391,.28,True),
        ('TractionIron',(.108,.113,.112),.434,.708,.53,True)]:
        profile('Transit',label,colour,minimum,maximum,strength,metal)
    profile('Transit','TransitGlazing',(.043,.088,.081),.076,.185,.025,opacity=.36)
    profile('SettlementArt','EnclosurePane',(.053,.118,.118),.074,.216,.034,opacity=.31)
    for family,profiles in {
        'WorldKits':[
            ('Glazed',(.045,.093,.089),.109,.242,.052,False),
            ('Offwhite',(.61,.574,.486),.305,.505,.19,False),
            ('CastStone',(.424,.407,.344),.61,.872,.58,False),
            ('Stainless',(.492,.511,.507),.218,.446,.35,True),
            ('Brass',(.567,.348,.15),.244,.465,.25,True),
            ('Graphite',(.057,.062,.065),.358,.57,.35,False)],
        'SettlementArt':[
            ('ServiceIvory',(.599,.553,.469),.259,.551,.24,False),
            ('BrushedNickel',(.414,.433,.435),.391,.526,.135,True),
            ('MillSteel',(.228,.248,.238),.39,.674,.55,True),
            ('GalleryTeal',(.046,.106,.107),.288,.508,.18,False),
            ('CraneOchre',(.698,.31,.058),.309,.558,.29,False),
            ('Refractory',(.216,.123,.091),.644,.91,.59,False),
            ('CastAggregate',(.349,.313,.269),.63,.886,.44,False),
            ('ApronGrit',(.148,.141,.121),.62,.85,.49,False),
            ('OxidePrimer',(.278,.083,.047),.53,.72,.31,False)],
        'StationArt':[
            ('ArchiveTeal',(.052,.108,.099),.343,.501,.14,False),
            ('PressureIvory',(.487,.467,.405),.303,.512,.153,False),
            ('FrameGraphite',(.053,.058,.061),.381,.592,.293,False),
            ('GripDeck',(.104,.11,.107),.45,.688,.49,False),
            ('RailOchre',(.71,.324,.054),.39,.621,.19,False),
            ('Nickel',(.395,.412,.425),.421,.574,.094,True),
            ('PressureSeal',(.023,.026,.028),.611,.819,.44,False)]}.items():
        for row in profiles:profile(family,*row)
    # Reduce dye variation in freshly rolled panels without erasing grime in the contact mask.
    for mat in ('M_LayeredIndustrial','M_LayeredGlazing'):
        m=load(base+'Workshop/Finishes/'+mat)
        n=E.get_material_property_input_node(m,P.MP_BASE_COLOR)
        assert isinstance(n,u.MaterialExpressionCustom)
        metallic=E.get_material_property_input_node(m,P.MP_METALLIC)
        assert isinstance(metallic,u.MaterialExpressionCustom)
        metallic.set_editor_property('code',
            'return saturate(max(Metal*smoothstep(.14,.86,T.b), MayChip*smoothstep(.12,.52,S.x)));')
        n.set_editor_property('code',"""
float3 painted=lerp(Paint,pow(saturate(Vertex),2.2),VC);
float3 ratio=lerp(S.z,C,.21)/max(.018,Luma);
float3 dyed=painted*clamp(1.0+.48*(ratio-1.),.55,1.68);
float3 base=lerp(dyed,C,Photo);
base=lerp(base,float3(.29,.27,.23),S.x*.70);
return lerp(base,base*.69+float3(.035,.021,.012),S.y);
""")
        E.recompile_material(m)
        assert L.save_loaded_asset(m,False)
    for label,tint,metal in [('Precast',(1.09,1.08,1.06),0.),('Limestone',(.901,.936,.939),0.),
        ('Deck',(.794,.812,.797),0.),('Carbon',(.163,.176,.177),0.),('Cladding',(.894,.875,.843),0.),
        ('Grate',(.77,.79,.79),1.),('Oxide',(.935,.849,.82),0.)]:
        change(base+'Architecture/Finishes/MI_'+label,dict(BareMetal=metal),dict(Tint=tint))
    u.log('Installed station and transit profiles')

def geology():
    for name,col,rough,amount,weathering in [
        ('ColumnWall',(.56,.623,.676),.012,.684,.179),('ColumnCap',(.945,.872,.77),.068,.79,.49),
        ('JointFace',(.434,.503,.572),.054,1.04,.126),('SawCut',(1.49,1.51,1.46),-.154,.48,.019),
        ('ColumnTalus',(.821,.826,.797),.08,.92,.37),
        ('CountryRock',(.894,.941,.977),.036,.821,.23),('FerricBed',(1.128,.704,.55),.026,.892,.36),
        ('Hematite',(.807,.726,.694),-.071,.79,.22),('Magnetite',(.394,.429,.461),-.098,.751,.13),
        ('Mudstone',(1.046,.735,.596),.053,.816,.22),('OchreRind',(1.168,.681,.323),.034,.857,.46),
        ('BlueIce',(.586,.834,.989),-.152,.586,.04),('ClearIce',(.364,.643,.841),-.216,.419,.009),
        ('Firn',(1.13,1.135,1.12),.058,.852,.039),('AeratedIce',(.961,1.045,1.091),-.024,.695,.036),
        ('GlassyRope',(.61,.684,.747),-.188,.767,.048),('Clinker',(.549,.473,.44),.004,.981,.33),
        ('Scoria',(.894,.506,.322),.084,1.08,.489),('YoungBasaltFlow',(.465,.519,.569),-.104,.767,.07),
        ('OldBasaltFlow',(.79,.714,.606),.066,.95,.455)]:
        change(base+'Geology/Scans/MI_'+name,dict(Strength=amount,Weathering=weathering,RoughShift=rough),dict(Pigment=col))
    for name,col,amount in [
        ('BasaltBlock',(.068,.079,.084),.83),('BeddedLedge',(.176,.146,.108),.704),
        ('Blade',(.066,.072,.073),.93),('Talus',(.144,.131,.121),.941),
        ('BrokenSlab',(.116,.108,.097),.82),('Chip',(.184,.153,.108),.772)]:
        change(base+'Geology/Scans/MI_'+name,dict(Strength=amount),dict(Pigment=col))
    u.log('Installed rock, mineral, ice and core profiles')

def staff():
    for name,col,repeat,amount,dust in [
        ('Archivist_Twill',(.445,.439,.389),5.,.24,.072),('Archivist_Web',(.369,.046,.022),7.,.218,.084),
        ('Archivist_Liner',(.032,.046,.049),6.,.16,.043),('Clerk_Twill',(.448,.402,.317),5.,.27,.157),
        ('Clerk_Web',(.107,.099,.08),7.,.242,.131),('Clerk_Cap',(.077,.094,.086),5.,.233,.144),
        ('Clerk_Liner',(.051,.061,.054),6.,.201,.094)]:
        change(base+'FieldPersonnel/MI_'+name,dict(Tiling=repeat,Dust=dust,ReliefStrength=amount),dict(Pigment=col))
    u.log('Installed work dress profiles')

if __name__=='__main__':
    civil()
    geology()
    staff()
