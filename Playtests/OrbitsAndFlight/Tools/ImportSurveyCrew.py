"""Import the weighted astronaut and pressure cabin into the playable project."""
from pathlib import Path
import json
import sys
import unreal as ue

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from ImportSurveyMeshes import import_mesh, reduction_options

ue.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
assets = ue.AssetToolsHelpers.get_asset_tools()
library = ue.EditorAssetLibrary
materials = ue.MaterialEditingLibrary
crew_folder = "/Game/Survey/Crew"
cabin_folder = "/Game/Survey/CrewCabin"

def get_or_create(name, folder, kind, factory):
    return ue.load_asset(folder + "/" + name) if library.does_asset_exist(folder + "/" + name) else assets.create_asset(name, folder, kind, factory)

def import_task(path, folder):
    t = ue.AssetImportTask()
    t.filename = str(path)
    t.destination_path = folder
    t.destination_name = path.stem
    t.automated = True
    t.replace_existing = True
    t.save = False
    return t

def crew_material():
    path = crew_folder + "/M_PressureSuit"
    if library.does_asset_exist(path):
        master = ue.load_asset(path)
        if master and all(materials.get_material_property_input_node(master, prop) for prop in
                          (ue.MaterialProperty.MP_BASE_COLOR, ue.MaterialProperty.MP_NORMAL,
                           ue.MaterialProperty.MP_METALLIC, ue.MaterialProperty.MP_ROUGHNESS)):
            return master
    master = get_or_create("M_PressureSuit", crew_folder, ue.Material, ue.MaterialFactoryNew())
    master.set_editor_property("used_with_skeletal_mesh", True)
    def node(kind, x, y):
        return materials.create_material_expression(master, kind, x, y)
    def param(kind, label, default, y):
        n = node(kind, -450, y)
        n.set_editor_property("parameter_name", label)
        n.set_editor_property("default_value", default)
        return n
    def connect(a, b, pin, out=""):
        assert materials.connect_material_expressions(a, out, b, pin)
    tint = param(ue.MaterialExpressionVectorParameter, "Pigment", ue.LinearColor(.58,.54,.44,1.), -300)
    rough = param(ue.MaterialExpressionScalarParameter, "Roughness", .65, -180)
    metal = param(ue.MaterialExpressionScalarParameter, "Metal", 0., -90)
    weave = param(ue.MaterialExpressionScalarParameter, "Weave", 0., 190)
    uv = node(ue.MaterialExpressionTextureCoordinate, -720, 70)
    uv.set_editor_property("u_tiling", 7.0)
    uv.set_editor_property("v_tiling", 7.0)
    # Filter the fine covercloth once yarns become narrower than a screen pixel.
    detail = node(ue.MaterialExpressionCustom, -120, 65)
    detail.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    detail.set_editor_property("code", """
        float2 yarn = UV * 24.0;
        float2 visible = saturate(1.0 - max(abs(ddx(yarn)),abs(ddy(yarn))) * 1.7);
        float2 phase = yarn * 6.283185;
        float2 thread = sin(phase) * (0.65 + 0.35 * cos(phase.yx * 0.5));
        return normalize(float3(thread * visible * Weave * .29, 1.));
    """)
    inputs=[]
    for label in ("UV","Weave"):
        n=ue.CustomInput()
        n.set_editor_property("input_name", label)
        inputs.append(n)
    detail.set_editor_property("inputs", inputs)
    connect(uv,detail,"UV")
    connect(weave,detail,"Weave")
    position = node(ue.MaterialExpressionPreSkinnedPosition, -740, 350)
    body_coordinates = node(ue.MaterialExpressionVertexInterpolator, -480, 350)
    connect(position, body_coordinates, "VS")
    finish = node(ue.MaterialExpressionCustom,-100,-310)
    finish.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
    finish.set_editor_property("code","""
        float3 q = floor(P * .56);
        float3 f = frac(P * .56); f=f*f*(3.-2.*f);
        float v=0.;
        for(int z=0;z<2;z++)for(int y=0;y<2;y++)for(int x=0;x<2;x++){
            float3 k=float3(x,y,z); float3 w=lerp(1.-f,f,k);
            v+=w.x*w.y*w.z*frac(sin(dot(q+k,float3(41.3,17.7,83.1)))*16443.73);
        }
        float dust=(1.-smoothstep(6.,45.,P.z)) * saturate(.24+v*.80);
        float variation=(v-.5)*.095*Weave;
        float3 fabric=Tint*(1.+variation);
        return lerp(fabric, float3(.26,.18,.105), dust*.23*Weave);
    """)
    pins=[]
    for key in ("P","Tint","Weave"):
        pin=ue.CustomInput();pin.set_editor_property("input_name",key);pins.append(pin)
    finish.set_editor_property("inputs",pins)
    connect(body_coordinates,finish,"P");connect(tint,finish,"Tint");connect(weave,finish,"Weave")
    for n, prop in [(finish,"MP_BASE_COLOR"),(rough,"MP_ROUGHNESS"),(metal,"MP_METALLIC"),(detail,"MP_NORMAL")]:
        assert materials.connect_material_property(n,"",getattr(ue.MaterialProperty,prop))
    materials.recompile_material(master)
    assert library.save_loaded_asset(master,False)
    return master

def import_suit(geometry_only=False):
    folder = ROOT / "ArtSource" / "Crew"
    library.make_directory(crew_folder)
    task = import_task(folder / "Surveyor.fbx",crew_folder)
    options = ue.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_SKELETAL_MESH
    options.import_as_skeletal = True
    options.import_mesh = True
    options.import_materials = False
    options.import_textures = False
    options.import_animations = False
    options.skeletal_mesh_import_data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    options.create_physics_asset = True
    if geometry_only:
        original=ue.load_asset(crew_folder+"/Surveyor")
        skeleton=original.get_editor_property("skeleton")
        physics=original.get_editor_property("physics_asset")
        finishes={str(slot.material_slot_name):slot.material_interface for slot in original.materials}
        options.skeleton=skeleton
        options.create_physics_asset=False
        options.physics_asset=physics
    task.options = options
    assets.import_asset_tasks([task])
    mesh=ue.load_asset(crew_folder+"/Surveyor")
    assert isinstance(mesh,ue.SkeletalMesh),task.imported_object_paths
    if geometry_only:
        assert task.imported_object_paths and mesh.skeleton==skeleton and mesh.physics_asset==physics
        slots=mesh.materials
        assert {str(slot.material_slot_name) for slot in slots}==set(finishes)
        for i,slot in enumerate(slots):
            slot.material_interface=finishes[str(slot.material_slot_name)]
            slots[i]=slot
        mesh.materials=slots
        from CrewFinishes import import_finish
        import_finish(folder/"Finishes/T_OperatorPortrait.png")
        assert library.save_loaded_asset(mesh,False)
        ue.log("Reimported the EVA mesh on its existing animation skeleton and verified %d finishes" % len(slots))
        return
    finishes=json.loads((folder/"Materials.json").read_text(encoding="utf-8-sig"))
    if "slots" in finishes: finishes=finishes["slots"]
    elif "materials" in finishes: finishes=finishes["materials"]
    if isinstance(finishes,list): finishes={row["name"]:row for row in finishes}
    from CrewFinishes import install, texture
    portrait, sun_filter, field_fabric = install()
    master=crew_material()
    slots=mesh.get_editor_property("materials")
    for index, slot in enumerate(slots):
        name=str(slot.get_editor_property("material_slot_name"))
        values=finishes.get(name)
        if values is None:
            lookup=lambda x: ''.join(i for i in x.lower() if i.isalnum())
            matches=[v for k,v in finishes.items() if lookup(k)==lookup(name)]
            if len(matches)!=1: raise ValueError("No authored finish for "+name+" in "+str(list(finishes)))
            values=matches[0]
        if isinstance(values, list):
            rgb, roughness, metallic=values[:3]
        else:
            rgb=next((values[k] for k in ("linear_rgb","base_color_linear","base_color","color","rgb","base_color_linear_rgb","linear_base_color") if k in values),None)
            if rgb is None: raise ValueError(str(values))
            roughness, metallic=values["roughness"],values.get("metallic",values.get("metalness",0.))
        finish=get_or_create("MI_"+name,crew_folder,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
        surface = values.get("surface", "") if isinstance(values,dict) else ""
        if surface == "skin":
            materials.set_material_instance_parent(finish,portrait)
        elif name == "Visor_GoldSun":
            materials.set_material_instance_parent(finish,sun_filter)
        elif surface in ("fabric","rubber"):
            materials.set_material_instance_parent(finish,field_fabric)
            reinforced = surface == "rubber" or name in ("Fabric_Worn","Fabric_GlovePalm","Fabric_FieldWeb")
            tile = "KneeGuard" if reinforced else "FieldCover"
            materials.set_material_instance_texture_parameter_value(finish,"Cloth",texture("T_"+tile+"Grain"))
            materials.set_material_instance_texture_parameter_value(finish,"Relief",texture("T_"+tile+"Normal"))
        elif isinstance(values,dict) and values.get("opacity",1.)<1.:
            glass=ue.load_asset("/Game/Survey/Ship/Finishes/MI_M_Glazing_OpticalClear")
            assert glass
            materials.set_material_instance_parent(finish,glass)
        else:
            materials.set_material_instance_parent(finish,master)
        tint = [x*.79 for x in rgb[:3]] if name in ("Fabric_SuitOuter","Fabric_PackCover") else rgb[:3]
        materials.set_material_instance_vector_parameter_value(finish,"Pigment",ue.LinearColor(*tint,1.))
        for key,value in (("Metal",metallic),("Roughness",roughness),("Weave",float(roughness>.68 and metallic<.15))):
            materials.set_material_instance_scalar_parameter_value(finish,key,float(value))
        slot.set_editor_property("material_interface",finish)
        slots[index]=slot
        assert library.save_loaded_asset(finish,False)
    mesh.set_editor_property("materials",slots)
    for slot in mesh.get_editor_property("materials"):
        assert slot.get_editor_property("material_interface"), str(slot.get_editor_property("material_slot_name"))
    assert library.save_loaded_asset(mesh,False)
    library.save_directory(crew_folder,False,True)
    bounds=mesh.get_bounds()
    height=float(bounds.box_extent.z)*2.
    if not 167.<height<202.: raise ValueError("Astronaut height in cm: "+str(height))
    ue.log("Verified EVA skeletal mesh: %.2f cm, %d named finishes" % (height,len(slots)))

def import_cabin(only=None):
    folder=ROOT/"ArtSource"/"CrewCabin"
    library.make_directory(cabin_folder)
    ed=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    from LaunchFinishes import make as make_finishes
    finishes=make_finishes()
    sources=[(name,folder,cabin_folder) for name in ("CrewFuselage","CrewInterior","CrewStick","CrewThrottle","CrewLiftLever","CrewPedalL","CrewPedalR","CrewHatch","CrewHandle","CrewStairHead","CrewStairFoot","CrewUpperRail","CrewLowerRail")]
    sources.extend((name,folder,cabin_folder) for name in extension_parts)
    for stem in ("AftPort","AftStarboard","NosePort","NoseStarboard"):
        for suffix in ("Leg","Shoe","Pad"):
            sources.append((stem+suffix,folder.parent/"FlightMechanisms","/Game/Survey/Ship/Mechanisms"))
    for name,source,destination in sources:
        if only is not None and name not in only:continue
        mesh=import_mesh(source/(name+".fbx"),destination,[{"uv_layers":["UV0","Detail"]}])
        for i,slot in enumerate(mesh.get_editor_property("static_materials")):
            finish=str(slot.get_editor_property("imported_material_slot_name"))
            target=finishes.get(finish) or ue.load_asset("/Game/Survey/Ship/Finishes/MI_"+finish)
            if not target: raise ValueError("No cabin finish for "+finish)
            if name in extension_parts:
                parent=target.get_base_material()
                if not parent.get_editor_property("used_with_instanced_static_meshes"):
                    parent.set_editor_property("used_with_instanced_static_meshes",True)
                    materials.recompile_material(parent)
                    assert library.save_loaded_asset(parent,False)
            mesh.set_material(i,target)
        assert ed.set_lods(mesh,reduction_options())>=0
        if name=="CrewFuselage":
            bounds=mesh.get_bounds().box_extent
            design=json.loads((ROOT/"ArtSource/SurveyCraft/Geometry.json").read_text())
            assert abs(bounds.y*2.-design["span"]*100.)<1. and abs(bounds.x*2.-design["length"]*100.)<3., str(bounds)
            if ed.get_convex_collision_count(mesh)<20: raise ValueError("Missing wing or landing contact volumes")
        assert library.save_loaded_asset(mesh,False)
        ue.log("Verified crew cabin part "+name)

def import_foley():
    destination="/Game/Survey/CrewAudio"
    library.make_directory(destination)
    files=sorted((ROOT/"Build/CrewReview/Foley").glob("*.wav"))
    assert len(files)==6
    for src in files:
        t=import_task(src,destination)
        t.save=True
        assets.import_asset_tasks([t])
        assert isinstance(ue.load_asset(destination+"/"+src.stem),ue.SoundWave)
extension_parts=("CrewExtensionTread","CrewExtensionSlide","CrewExtensionRail","CrewExtensionPost","CrewExtensionShoe","CrewExtensionCassette")

if "extension" in sys.argv[1:]: import_cabin(extension_parts)
elif "foley" in sys.argv[1:]: import_foley()
elif "suit" in sys.argv[1:]: import_suit()
elif "reskin" in sys.argv[1:]: import_suit(geometry_only=True)
elif "cabin" in sys.argv[1:]: import_cabin()
elif "interior" in sys.argv[1:]: import_cabin({"CrewInterior"})
elif "refit" in sys.argv[1:]: import_cabin({"CrewFuselage","CrewInterior","CrewStick"})
elif "hull" in sys.argv[1:]: import_cabin({"CrewFuselage"})
elif "pressure" in sys.argv[1:]: import_cabin({"CrewFuselage","CrewInterior","CrewHatch","CrewStairHead"})
elif "stairs" in sys.argv[1:]: import_cabin({"CrewStairHead","CrewStairFoot","CrewUpperRail","CrewLowerRail"})
else:
    import_suit()
    import_cabin()
    import_foley()

