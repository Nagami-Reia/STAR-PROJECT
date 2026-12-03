"""Import the survey ship's articulated components and its unlit exhaust material."""
import json
import sys
from pathlib import Path
import unreal as ue

tools=Path(__file__).resolve().parent
sys.path.insert(0,str(tools))
from ImportSurveyMeshes import import_mesh,reduction_options

source=tools.parent/"ArtSource/FlightMechanisms"
folder="/Game/Survey/Ship/Mechanisms"
ue.EditorAssetLibrary.make_directory(folder)
ue.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
ed=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
library=ue.MaterialEditingLibrary
name="M_ThrusterStream"
material=ue.load_asset(folder+"/"+name) if ue.EditorAssetLibrary.does_asset_exist(folder+"/"+name) else None
if not material:
    material=ue.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,ue.Material,ue.MaterialFactoryNew())
material.set_editor_property("blend_mode",ue.BlendMode.BLEND_ADDITIVE)
material.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided",True)
def node(kind,x,y):
    return library.create_material_expression(material,kind,x,y)

mask=library.get_material_property_input_node(material,ue.MaterialProperty.MP_EMISSIVE_COLOR)
if mask:
    links=library.get_inputs_for_material_expression(material,mask)
    assert len(links)==1 and isinstance(links[0],ue.MaterialExpressionCustom)
    jet=links[0]
else:
    jet=node(ue.MaterialExpressionCustom,-300,0)
    jet.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT4)
jet.set_editor_property("code",(tools/"SurfaceShaders/Exhaust.ush").read_text())
pins=list(jet.get_editor_property("inputs")) if mask else []
names={str(p.get_editor_property("input_name")) for p in pins}
new={}
for label,kind,pin in (("UV",ue.MaterialExpressionTextureCoordinate,""),("Core",ue.MaterialExpressionVertexColor,"R"),
                       ("TimeS",ue.MaterialExpressionTime,""),("Power",ue.MaterialExpressionScalarParameter,""),
                       ("AmbientAir",ue.MaterialExpressionScalarParameter,""),("ViewCos",ue.MaterialExpressionDotProduct,"")):
    if label in names:continue
    item=node(kind,-690,len(pins)*125-150)
    if label in ("Power","AmbientAir"):
        item.set_editor_property("parameter_name",label);item.set_editor_property("default_value",1.)
    if label=="ViewCos":
        normal=node(ue.MaterialExpressionPixelNormalWS,-975,400)
        camera=node(ue.MaterialExpressionCameraVectorWS,-975,520)
        assert library.connect_material_expressions(normal,"",item,"A") and library.connect_material_expressions(camera,"",item,"B")
    inp=ue.CustomInput();inp.set_editor_property("input_name",label);pins.append(inp)
    new[label]=(item,pin)
if new:
    jet.set_editor_property("inputs",pins)
    for label,(item,pin) in new.items():assert library.connect_material_expressions(item,pin,jet,label)
if not mask:
    for channels,prop,y in ((("r","g","b"),ue.MaterialProperty.MP_EMISSIVE_COLOR,0),(("a",),ue.MaterialProperty.MP_OPACITY,130)):
        channel_mask=node(ue.MaterialExpressionComponentMask,-80,y)
        for channel in "rgba":channel_mask.set_editor_property(channel,channel in channels)
        assert library.connect_material_expressions(jet,"",channel_mask,"")
        assert library.connect_material_property(channel_mask,"",prop)
offset_method=next(getattr(ue.RefractionMode,s) for s in dir(ue.RefractionMode) if s.replace("_","").upper().endswith("2DOFFSET"))
material.set_editor_property("refraction_method",offset_method)
offset=library.get_material_property_input_node(material,ue.MaterialProperty.MP_REFRACTION)
if not offset:
    offset=node(ue.MaterialExpressionCustom,-245,440)
    offset.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT2)
    offset.set_editor_property("desc","Atmospheric shear layer")
    pins=list(jet.get_editor_property("inputs"))
    links=library.get_inputs_for_material_expression(material,jet)
    offset.set_editor_property("inputs",pins)
    for pin,source_node in zip(pins,links):
        label=str(pin.get_editor_property("input_name"))
        assert library.connect_material_expressions(source_node,"R" if label=="Core" else "",offset,label)
    assert library.connect_material_property(offset,"",ue.MaterialProperty.MP_REFRACTION)
offset.set_editor_property("code","""
    float axial=saturate(UV.x), a=UV.y*6.2831853;
    float envelope=smoothstep(.01,.19,axial)*(1.-smoothstep(.51,1.,axial));
    float mask=(1.-smoothstep(.02,.38,Core))*sqrt(abs(ViewCos))*saturate(AmbientAir)*saturate(Power)*envelope;
    float h=sin(a*4.+axial*39.-TimeS*11.7)+.45*sin(a*9.-axial*64.+TimeS*14.5);
    float v=cos(a*3.-axial*28.+TimeS*9.3)+.41*sin(a*8.+axial*47.-TimeS*16.1);
    return float2(h,v)*.0016*mask;
""")
# The exit plane is fixed to the metal throat. Only downstream flow expands with the ambient-pressure parameter.
expansion=library.get_material_property_input_node(material,ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)
if not expansion:
    expansion=node(ue.MaterialExpressionCustom,-245,720)
    expansion.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
    expansion.set_editor_property("desc","Downstream pressure expansion at a fixed exit")
    local=node(ue.MaterialExpressionPreSkinnedPosition,-695,700)
    uv=node(ue.MaterialExpressionTextureCoordinate,-695,810)
    air=node(ue.MaterialExpressionScalarParameter,-695,935)
    air.set_editor_property("parameter_name","AmbientAir");air.set_editor_property("default_value",1.)
    values=[("LocalCm",local),("FlowUV",uv),("AmbientAir",air)]
    pins=[]
    for label,_ in values:
        inp=ue.CustomInput();inp.set_editor_property("input_name",label);pins.append(inp)
    expansion.set_editor_property("inputs",pins)
    for label,value in values:assert library.connect_material_expressions(value,"",expansion,label)
    assert library.connect_material_property(expansion,"",ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)
expansion.set_editor_property("code","float spread=.70*(1.-saturate(AmbientAir))*smoothstep(0.,.62,FlowUV.x); return TransformLocalVectorToWorld(Parameters,float3(0.,LocalCm.yz)*spread);")
library.recompile_material(material)
assert ue.EditorAssetLibrary.save_loaded_asset(material,False)
parts=json.loads((source/"Components.json").read_text())
selection=[] if "-PlumeMaterialOnly" in ue.SystemLibrary.get_command_line().split() else ["ExhaustStream"] if "exhaust" in sys.argv[1:] else [*parts,"ExhaustStream"]
for part in selection:
    mesh=import_mesh(source/(part+".fbx"),folder,[{"uv_layers":["UV0"]}])
    for i,slot in enumerate(mesh.get_editor_property("static_materials")):
        finish=str(slot.get_editor_property("imported_material_slot_name"))
        mat=material if part=="ExhaustStream" else ue.load_asset("/Game/Survey/Ship/Finishes/MI_"+finish)
        if part.endswith(("Leg","Shoe","Pad")):
            path="/Game/Survey/CrewCabin/Finishes/MI_"+finish
            if ue.EditorAssetLibrary.does_asset_exist(path):mat=ue.load_asset(path)
        if not mat:
            raise RuntimeError("Missing original ship finish on "+part)
        mesh.set_material(i,mat)
    if part!="ExhaustStream" and ed.set_lods(mesh,reduction_options())<0:
        raise RuntimeError("Could not create LODs for "+part)
    assert ue.EditorAssetLibrary.save_loaded_asset(mesh,False)
    ue.log("Flight mechanism saved "+part)
