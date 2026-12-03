"""Read the saved Unreal graph, scan colour space and material slots back from disk."""
import json
from pathlib import Path
import unreal as ue


ROOT=Path(__file__).resolve().parents[1]
LIB=ue.EditorAssetLibrary
EDIT=ue.MaterialEditingLibrary
DEST="/Game/Survey/Geology/Scans/"
SOURCE=ROOT/"ArtSource/GeologyScans"
layout=json.loads((SOURCE/"Finishes.json").read_text())
report=dict(graphs={},ground={},exposures={},meshes={})


def check_tex(t,role):
    assert isinstance(t,ue.Texture2D),(t,role)
    mode=t.get_editor_property("compression_settings")
    assert bool(t.get_editor_property("srgb"))==(role=="Color"),t.get_path_name()
    if role=="Normal":assert mode==ue.TextureCompressionSettings.TC_NORMALMAP and not t.flip_green_channel
    if role=="ARM":assert mode==ue.TextureCompressionSettings.TC_MASKS
    return t.get_name()


for graph in ["M_PlanetDeposits","M_FieldStone","M_SampledExposure","M_OrbitalGeology","M_QuarryFootslope"]:
    m=LIB.load_asset(DEST+graph)
    assert m
    pins=["EMISSIVE_COLOR"] if graph=="M_OrbitalGeology" else ["BASE_COLOR","NORMAL","ROUGHNESS","AMBIENT_OCCLUSION","METALLIC"]
    for pin in pins:
        assert EDIT.get_material_property_input_node(m,getattr(ue.MaterialProperty,"MP_"+pin)),(graph,pin)
    stats=EDIT.get_statistics(m)
    assert stats.num_pixel_shader_instructions>0 and stats.num_samplers>0,graph
    report["graphs"][graph]=dict(pins=pins,samplers=stats.num_samplers,vertex_instructions=stats.num_vertex_shader_instructions,
                                pixel_instructions=stats.num_pixel_shader_instructions)
    ue.log("GEOLOGY_GPU_GRAPH "+graph+" "+str(report["graphs"][graph]))

for body,scan,facies,*rest in layout["terrain"]:
    mi=LIB.load_asset(DEST+"MI_Terrain"+body)
    assert mi and mi.parent.get_name()=="M_PlanetDeposits"
    bindings={}
    for layer in ("Soil","Face"):
        for role in ("Color","Normal","ARM"):
            prop=layer+role
            name=check_tex(EDIT.get_material_instance_texture_parameter_value(mi,prop),role)
            expected="".join(s.title() for s in scan.split("_")) if layer=="Soil" else facies
            suffix="FieldARM" if layer=="Soil" and role=="ARM" else role
            assert name=="T_"+expected+suffix,(body,prop,name)
            bindings[prop]=name
    frequency=EDIT.get_material_instance_scalar_parameter_value(mi,"SoilFrequency")
    for prop,expected_name in (("ProvinceMap","T_GeologicalProvinces"),("DepthMap","T_DepositDepth")):
        mapped=EDIT.get_material_instance_texture_parameter_value(mi,prop)
        assert check_tex(mapped,"ARM")==expected_name,(body,prop)
        bindings[prop]=mapped.get_name()
    expected=json.loads((SOURCE/"Sources.json").read_text())["scans"][scan]["scan_size_m"][0]
    assert abs(1./frequency-expected)<.012
    report["ground"][body]=dict(bindings=bindings,scan_period_m=1./frequency)

for name,settings in layout["roles"].items():
    family,tile,pigment,strength,rough,cut,weather,baked=settings
    deposit=layout.get("deposit_faces",{}).get(family)
    width=json.loads((SOURCE/"Sources.json").read_text())["scans"][deposit["source"]]["scan_size_m"][0] if deposit else .45
    mi=LIB.load_asset(DEST+"MI_"+name)
    assert mi and mi.parent.get_name()==("M_QuarryFootslope" if name=="QuarryFines" else "M_SampledExposure"),name
    bindings={}
    for role in ("Color","Normal","ARM"):
        prop="Face"+role
        image=check_tex(EDIT.get_material_instance_texture_parameter_value(mi,prop),role)
        suffix="FieldARM" if deposit and role=="ARM" else role
        assert image=="T_"+family+suffix,(name,image)
        bindings[prop]=image
    weather_map=EDIT.get_material_instance_texture_parameter_value(mi,"WeatherMap")
    assert check_tex(weather_map,"ARM")=="T_DepositDepth"
    terms={"TileRatio":tile/width,"Strength":strength,"RoughShift":rough,"Weathering":weather}
    densities={}
    if name=="QuarryFines":
        for role in ("Color","Normal","ARM"):
            rock=EDIT.get_material_instance_texture_parameter_value(mi,"Rock"+role)
            assert check_tex(rock,role)=="T_BasaltFace"+role
        for parameter,physical_width in (("FaceColor",width),("RockColor",.45)):
            tex=EDIT.get_material_instance_texture_parameter_value(mi,parameter)
            size=tex.blueprint_get_size_x()
            limit=tex.get_editor_property("max_texture_size") or size
            density=min(size,limit)/physical_width
            assert 700.<=density<=1600.,(parameter,size,limit,physical_width,density)
            densities[parameter]=density
    else:terms.update(Cut=cut,Baked=float(baked))
    for prop,target in terms.items():
        actual=EDIT.get_material_instance_scalar_parameter_value(mi,prop)
        assert abs(actual-target)<.001,(name,prop,actual,target)
    if baked:assert EDIT.get_material_instance_texture_parameter_value(mi,"Atlas").get_name()=="QuarryBasalt_AO"
    report["exposures"][name]=dict(textures=bindings,cut=cut,weathering=weather,baked_ao=baked)
    if densities:report["exposures"][name]["color_texels_per_metre"]=densities

meshmap=dict(layout["meshes"])
for path in LIB.list_assets("/Game/Survey/FieldArt",False,False):
    if isinstance(LIB.load_asset(path),ue.StaticMesh):meshmap[path]=layout["district_slots"]
for name in layout["field_stones"]:
    meshmap["/Game/Survey/Geology/"+name]={"*":name}
for path,roles in meshmap.items():
    mesh=LIB.load_asset(path);assert isinstance(mesh,ue.StaticMesh),path
    slots={}
    for slot in mesh.static_materials:
        name=str(slot.get_editor_property("imported_material_slot_name"))
        role=roles.get(name,roles.get("*"))
        if role:
            mat=slot.material_interface
            assert mat and mat.get_path_name().split(".")[0]==DEST+"MI_"+role,(path,name,role,mat)
            slots[name]=mat.get_name()
    assert slots,path
    report["meshes"][mesh.get_name()]=dict(slots=slots,render_triangles=mesh.get_num_triangles(0))
out=ROOT/"Build/CrewReview/geology-material-readback.json"
out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
ue.log("GEOLOGY_SAVED_READBACK "+str(len(report["ground"]))+" worlds, "+str(len(report["meshes"]))+" registered meshes")
