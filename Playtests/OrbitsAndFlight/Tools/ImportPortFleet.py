"""Build the Tern, Wisp and Bale materials, import the measured mesh parts, and cook English radio calls."""
from pathlib import Path
import csv,json,sys
import unreal as u
ROOT=Path(__file__).resolve().parents[1]
ART=ROOT/"ArtSource"/"Fleet";DEST="/Game/Survey/Fleet"
sys.path.insert(0,str(ROOT/"Tools"))
from ImportSurveyMeshes import import_mesh,reduction_options
LIB=u.EditorAssetLibrary;EDIT=u.MaterialEditingLibrary;TOOLS=u.AssetToolsHelpers.get_asset_tools()
MESH=u.get_editor_subsystem(u.StaticMeshEditorSubsystem); PROP=u.MaterialProperty
LIB.make_directory(DEST);LIB.make_directory(DEST+"/Finishes");LIB.make_directory(DEST+"/Radio")
u.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")

def save(obj):
    if not LIB.save_loaded_asset(obj,False): raise RuntimeError(obj.get_path_name())

def asset(src,folder,kind):
    task=u.AssetImportTask();task.filename=str(src);task.destination_path=folder;task.destination_name=src.stem
    task.automated=True;task.replace_existing=True;task.replace_existing_settings=False;task.save=False
    TOOLS.import_asset_tasks([task]);obj=u.load_asset(folder+"/"+src.stem)
    if not isinstance(obj,kind):raise ValueError(src)
    return obj

def master(label):
    name="M_"+label;ref=DEST+"/Finishes/"+name
    m=u.load_asset(ref) if LIB.does_asset_exist(ref) else TOOLS.create_asset(name,DEST+"/Finishes",u.Material,u.MaterialFactoryNew())
    EDIT.delete_all_material_expressions(m)
    m.set_editor_property("used_with_instanced_static_meshes",True)
    return m

def scalar(m,val,prop,x,y):
    node=EDIT.create_material_expression(m,u.MaterialExpressionConstant,x,y);node.r=float(val)
    assert EDIT.connect_material_property(node,"",prop)

def colour(m,rgb,prop,x,y):
    c=EDIT.create_material_expression(m,u.MaterialExpressionConstant3Vector,x,y);c.constant=u.LinearColor(*rgb,1.)
    assert EDIT.connect_material_property(c,"",prop)

def texture(m,src,kind,x,y):
    tex=asset(src,DEST+"/Finishes",u.Texture2D)
    tex.set_editor_property("srgb",kind=="rgb")
    tex.set_editor_property("compression_settings",{"rgb":u.TextureCompressionSettings.TC_DEFAULT,"normal":u.TextureCompressionSettings.TC_NORMALMAP,"orm":u.TextureCompressionSettings.TC_MASKS}[kind])
    save(tex)
    node=EDIT.create_material_expression(m,u.MaterialExpressionTextureSample,x,y);node.texture=tex
    node.sampler_type={"rgb":u.MaterialSamplerType.SAMPLERTYPE_COLOR,"normal":u.MaterialSamplerType.SAMPLERTYPE_NORMAL,"orm":u.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind]
    return node

def finish(m):
    EDIT.recompile_material(m);save(m)
    return m

materials={}
for name,col,metal,rough in [
    ("Alloy",(.27,.30,.29),.73,.34),("Chrome",(.49,.53,.52),.88,.24),("Boot",(.028,.034,.036),.14,.53),
    ("Tyre",(.030,.033,.032),.02,.79),("Belly",(.083,.095,.093),.44,.54),("Bronze",(.31,.21,.115),.70,.45),
    ("Amber",(.75,.36,.045),.32,.45),("Seat",(.15,.18,.16),.04,.87),("Webbing",(.32,.26,.14),.01,.92),
    ("Primer",(.29,.105,.099),.22,.57),("Glazing",(.57,.38,.17),.09,.17)]:
    m=master(name)
    if name=="Glazing":
        m.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT);m.set_editor_property("two_sided",True)
        m.set_editor_property("translucency_lighting_mode",u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        scalar(m,.135,PROP.MP_OPACITY,-270,290)
    colour(m,col,PROP.MP_BASE_COLOR,-270,-90);scalar(m,metal,PROP.MP_METALLIC,-270,30);scalar(m,rough,PROP.MP_ROUGHNESS,-270,150)
    materials[name]=finish(m)
for name in ("LinkGreen","ClaimAmber","LampIce"):
    m=master(name);m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT);m.set_editor_property("two_sided",True)
    pigment={"LinkGreen":(.16,2.40,1.02),"ClaimAmber":(2.9,.64,.12),"LampIce":(.34,1.14,2.70)}[name]
    colour(m,pigment,PROP.MP_EMISSIVE_COLOR,-260,0);materials[name]=finish(m)

for name in ("Tern","Wisp","Bale"):
    path=ART/name;folder=DEST+"/"+name;LIB.make_directory(folder)
    m=master(name+"Paint");normal=texture(m,path/(name+"_Panels.png"),"normal",-600,210)
    paint=texture(m,path/(name+"_Enamel.png"),"rgb",-600,-220);orm=texture(m,path/(name+"_Finish.png"),"orm",-600,0)
    assert EDIT.connect_material_property(paint,"RGB",PROP.MP_BASE_COLOR)
    assert EDIT.connect_material_property(normal,"RGB",PROP.MP_NORMAL)
    for channel,prop in [("R",PROP.MP_AMBIENT_OCCLUSION),("G",PROP.MP_ROUGHNESS),("B",PROP.MP_METALLIC)]:assert EDIT.connect_material_property(orm,channel,prop)
    materials[name+"Paint"]=finish(m)
    if name=="Tern":
        m=master("Instruments");t=texture(m,path/"Tern_Instruments.png","rgb",-550,-100)
        assert EDIT.connect_material_property(t,"RGB",PROP.MP_BASE_COLOR)
        k=EDIT.create_material_expression(m,u.MaterialExpressionConstant,-550,140);k.r=.60
        mult=EDIT.create_material_expression(m,u.MaterialExpressionMultiply,-280,100)
        EDIT.connect_material_expressions(t,"RGB",mult,"A");EDIT.connect_material_expressions(k,"",mult,"B")
        assert EDIT.connect_material_property(mult,"",PROP.MP_EMISSIVE_COLOR)
        m.set_editor_property("two_sided",True);materials["Instruments"]=finish(m)
    for part in json.loads((path/(name+"_Parts.json")).read_text()).values():
        mesh=import_mesh(path/(part["mesh"]+".fbx"),folder,[{"uv_layers":["Paint","Light"]}])
        slots=list(mesh.static_materials)
        for i,slot in enumerate(slots):
            key=str(slot.get_editor_property("imported_material_slot_name")).split(".")[0]
            if key not in materials:raise ValueError(f"{mesh.get_name()}: unknown material {key}")
            mesh.set_material(i,materials[key])
        if part["faces"]>1100 and MESH.set_lods(mesh,reduction_options())<1:raise RuntimeError(mesh.get_path_name())
        save(mesh)
from ImportPortRadio import import_lines
import_lines(ROOT)
print("PORT_FLEET_AND_RADIO_IMPORTED")
