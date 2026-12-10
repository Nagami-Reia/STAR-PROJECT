"""Bind freight mesh finishes and build distance LODs using the full Unreal Editor."""
import os
import runpy
from pathlib import Path
import unreal as u
source = Path(__file__).resolve().parents[1] / "ArtSource" / "Freight"
folder = "/Game/Survey/Freight"
u.EditorAssetLibrary.make_directory(folder)
tools = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
oxide = u.load_asset(folder+"/M_Oxide") if u.EditorAssetLibrary.does_asset_exist(folder+"/M_Oxide") else None
if not oxide:
    oxide = tools.create_asset("M_Oxide", folder, u.Material, u.MaterialFactoryNew())
    def constant(prop, value):
        node = edit.create_material_expression(oxide,u.MaterialExpressionConstant, -240, int(value*200))
        node.set_editor_property("r",value)
        edit.connect_material_property(node,"",prop)
    tint = edit.create_material_expression(oxide,u.MaterialExpressionConstant3Vector,-640,0)
    tint.set_editor_property("constant",u.LinearColor(.34,.077,.025,1))
    brushed = edit.create_material_expression(oxide,u.MaterialExpressionTextureSample,-640,160)
    brushed.set_editor_property("texture",u.load_asset("/Game/Survey/Port/T_CivicCoating"))
    mix = edit.create_material_expression(oxide,u.MaterialExpressionMultiply,-240,0)
    edit.connect_material_expressions(tint,"",mix,"A")
    edit.connect_material_expressions(brushed,"RGB",mix,"B")
    edit.connect_material_property(mix,"",u.MaterialProperty.MP_BASE_COLOR)
    constant(u.MaterialProperty.MP_ROUGHNESS,.56)
    constant(u.MaterialProperty.MP_METALLIC,.29)
if not oxide.get_editor_property("used_with_instanced_static_meshes"):
    oxide.set_editor_property("used_with_instanced_static_meshes",True)
    edit.recompile_material(oxide)
    u.EditorAssetLibrary.save_loaded_asset(oxide,False)
# All new architecture shares one instancing-compatible draw section per LOD.
def import_sheet(kind, compression, srgb):
    name = "T_Freight_" + kind
    task = u.AssetImportTask()
    task.filename, task.destination_path = str(source/(name+".png")), folder
    task.automated = task.replace_existing = True
    tools.import_asset_tasks([task])
    tex = u.load_asset(folder+"/"+name)
    assert tex, name
    tex.set_editor_property("compression_settings",compression)
    tex.set_editor_property("srgb",srgb)
    u.EditorAssetLibrary.save_loaded_asset(tex,False)
    return tex

sheets = [import_sheet("Color",u.TextureCompressionSettings.TC_DEFAULT,True),
          import_sheet("Normal",u.TextureCompressionSettings.TC_NORMALMAP,False),
          import_sheet("Masks",u.TextureCompressionSettings.TC_MASKS,False)]
finish_path = folder+"/M_FreightFinish"
finish = (u.load_asset(finish_path) if u.EditorAssetLibrary.does_asset_exist(finish_path)
          else tools.create_asset("M_FreightFinish",folder,u.Material,u.MaterialFactoryNew()))
# Reuse graph nodes across reimports, including nodes behind the metric detail
# blend. Instanced renderers can keep live references to the previous material.
known={}
visited=set()
queue=[edit.get_material_property_input_node(finish,getattr(u.MaterialProperty,"MP_"+p))
       for p in ("BASE_COLOR","NORMAL","AMBIENT_OCCLUSION","ROUGHNESS","METALLIC","EMISSIVE_COLOR")]
while queue:
    current=queue.pop()
    if not current or current.get_path_name() in visited:continue
    visited.add(current.get_path_name())
    known[current.get_editor_property("desc")]=current
    queue.extend(edit.get_inputs_for_material_expression(finish,current))
def expression(cls,x,y,existing=None):
    key=f"Freight {x} {y} {cls.__name__}"
    node=known.get(key) or (existing if isinstance(existing,cls) else None)
    if not node:node=edit.create_material_expression(finish,cls,x,y)
    node.set_editor_property("desc",key)
    return node

def prop_node(name):
    return edit.get_material_property_input_node(finish,getattr(u.MaterialProperty,"MP_"+name))

def connected(parent,cls):
    return next((n for n in edit.get_inputs_for_material_expression(finish,parent) if isinstance(n,cls)),None)
samples = []
for i,(tex,sampler) in enumerate(zip(sheets,(u.MaterialSamplerType.SAMPLERTYPE_COLOR,
        u.MaterialSamplerType.SAMPLERTYPE_NORMAL,u.MaterialSamplerType.SAMPLERTYPE_MASKS))):
    node=expression(u.MaterialExpressionTextureSample,-650,280*i,prop_node(("BASE_COLOR","NORMAL","ROUGHNESS")[i]))
    node.set_editor_property("texture",tex)
    node.set_editor_property("sampler_type",sampler)
    samples.append(node)
color, normal, masks = samples
for node, channel, prop in ((normal,"RGB","NORMAL"),(masks,"R","AMBIENT_OCCLUSION"),(masks,"B","METALLIC")):
    assert edit.connect_material_property(node,channel,getattr(u.MaterialProperty,"MP_"+prop))
grain=expression(u.MaterialExpressionTextureSample,-850,1020)
grain.set_editor_property("texture",import_sheet("Detail",u.TextureCompressionSettings.TC_GRAYSCALE,False))
grain.set_editor_property("sampler_type",u.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
uv=expression(u.MaterialExpressionTextureCoordinate,-1050,1020)
uv.set_editor_property("coordinate_index",1)
def link(a,channel,b,pin):
    assert edit.connect_material_expressions(a,channel,b,pin)
link(uv,"",grain,"UVs")
centered=expression(u.MaterialExpressionSubtract,-640,1030)
centered.set_editor_property("const_b",.5)
link(grain,"R",centered,"A")
def modulate(base,channel,amount,y,prop,multiply):
    scale=expression(u.MaterialExpressionMultiply,-440,y)
    scale.set_editor_property("const_b",amount)
    link(centered,"",scale,"A")
    if multiply:
        factor=expression(u.MaterialExpressionAdd,-245,y)
        factor.set_editor_property("const_b",1.)
        link(scale,"",factor,"A")
        result=expression(u.MaterialExpressionMultiply,-25,y)
        link(factor,"",result,"B")
    else:
        result=expression(u.MaterialExpressionAdd,-25,y)
        link(scale,"",result,"B")
    link(base,channel,result,"A")
    assert edit.connect_material_property(result,"",getattr(u.MaterialProperty,"MP_"+prop))
    return result
paint=modulate(color,"RGB",.56,920,"BASE_COLOR",True)
modulate(masks,"G",.24,1170,"ROUGHNESS",False)
contact=expression(u.MaterialExpressionVertexColor,-15,731)
coating=expression(u.MaterialExpressionMultiply,192,820)
link(paint,"",coating,"A")
link(contact,"",coating,"B")
assert edit.connect_material_property(coating,"",u.MaterialProperty.MP_BASE_COLOR)
glow=expression(u.MaterialExpressionMultiply,-250,210,prop_node("EMISSIVE_COLOR"))
link(coating,"",glow,"A")
# SurveySystem's star is the only directional source. Match the low ambient
# response of the civic materials while preserving contact darkening from the atlas.
lit=expression(u.MaterialExpressionAdd,-370,515,connected(glow,u.MaterialExpressionAdd))
ambient=expression(u.MaterialExpressionMultiply,-580,740,connected(lit,u.MaterialExpressionMultiply))
ambient.set_editor_property("const_b",.29)
edit.connect_material_expressions(masks,"R",ambient,"A")
edit.connect_material_expressions(ambient,"",lit,"A")
beacons=expression(u.MaterialExpressionMultiply,-590,548)
beacons.set_editor_property("const_b",2.5)
link(masks,"A",beacons,"A")
link(beacons,"",lit,"B")
edit.connect_material_expressions(lit,"",glow,"B")
edit.connect_material_property(glow,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
finish.set_editor_property("used_with_instanced_static_meshes",True)
edit.recompile_material(finish)
assert u.EditorAssetLibrary.save_loaded_asset(finish,False)
mesh_editor = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
u.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
selected=set(filter(None,os.environ.get("MERIDIAN_FREIGHT_MESHES","").split(",")))
for path in sorted(source.glob("*.fbx")):
    if selected and path.stem not in selected:
        continue
    task = u.AssetImportTask()
    task.filename, task.destination_path = str(path),folder
    task.automated = task.replace_existing = True
    options = u.FbxImportUI()
    options.import_materials = options.import_textures = False
    options.reset_to_fbx_on_material_conflict = True
    options.static_mesh_import_data.generate_lightmap_u_vs = False
    options.static_mesh_import_data.vertex_color_import_option = u.VertexColorImportOption.REPLACE
    task.options = options
    tools.import_asset_tasks([task])
    mesh = u.load_asset(folder+"/"+path.stem)
    assert mesh
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        name = str(slot.get_editor_property("imported_material_slot_name"))
        prefix = "/Game/Survey/Port/Transit/" if name in ("Graphite","Titanium") else "/Game/Survey/Port/"
        mat = finish if name == "FreightFinish" else oxide if name == "Oxide" else u.load_asset(prefix+"M_"+name)
        assert mat, name
        mesh.set_material(i,mat)
    # The crane portal, equipment legs and door recesses remain open to pedestrians.
    mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag",u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    levels = []
    for fraction,screen in ((1.,1.),(.43,.32),(.12,.09)):
        lod=u.StaticMeshReductionSettings()
        lod.percent_triangles, lod.screen_size = fraction,screen
        levels.append(lod)
    reduction=u.StaticMeshReductionOptions()
    reduction.reduction_settings=levels
    reduction.auto_compute_lod_screen_size=False
    mesh_editor.set_lods(mesh,reduction)
    assert mesh_editor.get_lod_count(mesh)==3, path.stem
    if any(str(slot.get_editor_property("imported_material_slot_name"))=="FreightFinish"
           for slot in mesh.get_editor_property("static_materials")):
        assert mesh_editor.get_num_uv_channels(mesh,0)>=2, path.stem
    print("FREIGHT_SECTIONS",path.stem,[mesh.get_num_sections(i) for i in range(3)],mesh.get_bounds().origin)
    assert u.EditorAssetLibrary.save_loaded_asset(mesh,False)
    print("FREIGHT_MESH",path.stem,mesh.get_bounds().box_extent)

runpy.run_path(str(Path(__file__).with_name("ImportFreightContact.py")))
