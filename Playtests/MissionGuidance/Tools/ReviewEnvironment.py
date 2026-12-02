"""Render production meshes from twelve repeatable UE editor views and record material bindings."""
import json
import os
from pathlib import Path

import unreal as u

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "Build/Evidence/EnvironmentReview"
phase = os.environ["STAR_LOOKDEV_PHASE"]
out = BASE / phase
out.mkdir(parents=True, exist_ok=True)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
assets = u.EditorAssetLibrary
materials = u.MaterialEditingLibrary
v = u.Vector
r = u.Rotator
spawn = actors.spawn_actor_from_class
for actor in actors.get_all_level_actors():
    if isinstance(actor, (u.Light, u.StaticMeshActor, u.SkyLight, u.PostProcessVolume)):
        actor.set_actor_hidden_in_game(True)
stand = spawn(u.StaticMeshActor, v())
stand.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
key = spawn(u.DirectionalLight,v(0,0,350))
sky = spawn(u.SkyLight,v(0,0,300))
sky.light_component.set_mobility(u.ComponentMobility.MOVABLE)
sky.light_component.set_editor_property("source_type",u.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
sky.light_component.set_editor_property("cubemap",u.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
sky.light_component.set_editor_property("lower_hemisphere_is_black",False)
sky.light_component.recapture_sky()
key.light_component.set_mobility(u.ComponentMobility.MOVABLE)
camera = spawn(u.SceneCapture2D,v(120,-200,100))
cap = camera.capture_component2d
cap.set_editor_property("capture_source", u.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
cap.set_editor_property("capture_every_frame",False)
cap.set_editor_property("capture_on_movement",False)
cap.set_editor_property("fov_angle",40.)
target = u.RenderingLibrary.create_render_target2d(world,400,300,u.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
cap.texture_target=target
post=cap.post_process_settings
for name,value in (("auto_exposure_min_brightness",1.),("auto_exposure_max_brightness",1.),("auto_exposure_bias",0.),("bloom_intensity",0.),("vignette_intensity",0.)):
    post.set_editor_property("override_"+name,True)
    post.set_editor_property(name,value)
cap.post_process_settings=post
recipes=[("hdri",12.,7.,-37,125,(255,250,244)),("sun",30.,4.,-23,165,(255,224,184)),("cloud",7.,13.,-63,87,(220,230,255)),("night",4.,1.4,-34,106,(154,184,255))]
folders=["SettlementArt","WorldKits","Geology","FieldArt","Transit","StationArt","Architecture","FieldPersonnel","Workshop"]
meshes=[]
for folder in folders:
    path="/Game/Survey/"+folder
    if assets.does_directory_exist(path):
        for asset in assets.list_assets(path,recursive=True,include_folder=False):
            data=assets.find_asset_data(asset)
            if str(data.asset_class_path.asset_name)=="StaticMesh": meshes.append(asset)
selection=set(filter(None,os.environ.get("STAR_LOOKDEV_FILTER","").split(",")))
if selection:meshes=[a for a in meshes if a.rsplit(".",1)[-1] in selection]
properties={"color":u.MaterialProperty.MP_BASE_COLOR,"normal":u.MaterialProperty.MP_NORMAL,"roughness":u.MaterialProperty.MP_ROUGHNESS,"metal":u.MaterialProperty.MP_METALLIC}
bindings={}
texture_settings={}
def graph(mat):
    if not mat: return {}
    master=mat.get_base_material()
    def walk(node,seen):
        if not node or node in seen: return set()
        seen.add(node)
        hits=set()
        if isinstance(node,(u.MaterialExpressionTextureSample,u.MaterialExpressionTextureObject,u.MaterialExpressionTextureObjectParameter)):
            texture=node.get_editor_property("texture")
            if isinstance(node,(u.MaterialExpressionTextureSampleParameter,u.MaterialExpressionTextureObjectParameter)) and isinstance(mat,u.MaterialInstance):
                replacement=materials.get_material_instance_texture_parameter_value(mat,node.get_editor_property("parameter_name"))
                if replacement: texture=replacement
            if texture:
                path=texture.get_path_name()
                hits.add(path)
                if path not in texture_settings:
                    texture_settings[path]={"srgb":texture.get_editor_property("srgb"),"compression":str(texture.get_editor_property("compression_settings")),"width":texture.blueprint_get_size_x() if isinstance(texture,u.Texture2D) else 0,"max_size":texture.get_editor_property("max_texture_size")}
        for child in materials.get_inputs_for_material_expression(master,node):
            hits |= walk(child,seen)
        return hits
    return {k:sorted(walk(materials.get_material_property_input_node(master,p),set())) for k,p in properties.items()}
all_frames={}
prior=BASE/"before"/"frames.json"
old=json.loads(prior.read_text()) if prior.exists() else {}
loaded={path:u.load_asset(path) for path in sorted(meshes)}
u.AutomationLibrary.finish_loading_before_screenshot()
for path,mesh in loaded.items():
    name=mesh.get_name()
    stand.static_mesh_component.set_static_mesh(mesh)
    pivot,ext=stand.get_actor_bounds(False)
    focus=v(pivot.x,pivot.y,pivot.z)
    span=max(ext.x,ext.y,ext.z,5.)
    if name in old:
        focus=v(*old[name]["focus"]);span=old[name]["span"]
    all_frames[name]={"asset":path,"focus":[focus.x,focus.y,focus.z],"span":span,"slots":[],"slot_info":[]}
    for slot in mesh.static_materials:
        mat=slot.material_interface
        if mat:
            ref=mat.get_path_name()
            if ref not in bindings: bindings[ref]=graph(mat)
            all_frames[name]["slots"].append(ref)
            params={}
            if isinstance(mat,u.MaterialInstance):
                for param in materials.get_scalar_parameter_names(mat.get_base_material()):
                    if str(param) in ("UVScale","TileRatio","Tiling","FinishTiling","CastHardware","SoilFrequency","FaceFrequency"):
                        params[str(param)]=materials.get_material_instance_scalar_parameter_value(mat,param)
            all_frames[name]["slot_info"].append({"name":str(slot.get_editor_property("imported_material_slot_name")),"material":ref,"base_material":mat.get_base_material().get_path_name(),"params":params})
    img=out/name
    img.mkdir(exist_ok=True)
    cap.capture_scene()
    u.SystemLibrary.execute_console_command(world,"survey.PrepareStudio")
    u.AutomationLibrary.finish_loading_before_screenshot()
    stand.static_mesh_component.set_static_mesh(None)
    stand.static_mesh_component.set_static_mesh(mesh)
    for lighting,strength,fill,pitch,yaw,tint in recipes:
        key.set_actor_rotation(r(pitch=pitch,yaw=yaw),False)
        key.light_component.set_intensity(strength)
        key.light_component.set_light_color(u.LinearColor(*(c/255 for c in tint),1.))
        sky.light_component.set_intensity(fill)
        for distance,ratio in (("far",4.1),("walk",2.35),("near",1.16)):
            delta=v(.64,-.76,.37)*(span*ratio)
            eye=focus+delta
            camera.set_actor_location_and_rotation(eye,u.MathLibrary.find_look_at_rotation(eye,focus),False,True)
            cap.capture_scene()
            u.RenderingLibrary.export_render_target(world,target,str(img),lighting+"-"+distance+".png")
        if lighting=="hdri" and name in ("CoreTrolley","MeridianExpress","FieldDesk","QuarryBasalt","Spanner","BenchVice"):
            angle_dir=out/"angles"/name
            angle_dir.mkdir(parents=True,exist_ok=True)
            for angle,axis in (("forward",v(.64,-.76,.37)),("cross",v(-.34,-.94,.37))):
                eye=focus+axis*span*2.35
                camera.set_actor_location_and_rotation(eye,u.MathLibrary.find_look_at_rotation(eye,focus),False,True)
                cap.capture_scene()
                u.RenderingLibrary.export_render_target(world,target,str(angle_dir),angle+".png")
        if lighting=="hdri" and name in ("SurveyDeskClerk","OrbitalArchivist"):
            portraits=out/"portraits"/name
            portraits.mkdir(parents=True,exist_ok=True)
            for label,center,dist in (("uniform",v(pivot.x,pivot.y,pivot.z),4.1),("head",v(pivot.x,pivot.y,pivot.z+ext.z*.75),1.27)):
                eye=center+v(-.96,-.29,.09)*max(ext.z,5.)*dist
                camera.set_actor_location_and_rotation(eye,u.MathLibrary.find_look_at_rotation(eye,center),False,True)
                cap.capture_scene()
                u.RenderingLibrary.export_render_target(world,target,str(portraits),label+".png")
    print("LOOKDEV_MESH",name)
def previous(file):
    path=out/file
    return json.loads(path.read_text()) if selection and path.exists() else {}
records=previous("frames.json") | all_frames
graphs=previous("bindings.json") | bindings
used_materials={mat for record in records.values() for mat in record["slots"]}
graphs={m:g for m,g in graphs.items() if m in used_materials}
used_maps={p for graph in graphs.values() for paths in graph.values() for p in paths}
maps=previous("textures.json") | texture_settings
for file,rows in (("frames.json",records),("bindings.json",graphs),("textures.json",{p:t for p,t in maps.items() if p in used_maps})):
    (out/file).write_text(json.dumps(rows,indent=1))
print("ENVIRONMENT_VIEWS_COMPLETE",len(meshes),len(bindings))
cap.texture_target=None
for actor in (camera,stand,sky,key):actors.destroy_actor(actor)
if phase=="after" and not selection:
    world=u.EditorLoadingAndSavingUtils.new_blank_map(False)
    stand=spawn(u.StaticMeshActor,v())
    stand.static_mesh_component.set_static_mesh(loaded[next(path for path in loaded if path.endswith(".QuarryBasalt"))])
    stand.set_actor_label("Quarry 04 sample face")
    guide=spawn(u.DirectionalLight,v(0,0,420))
    guide.set_actor_rotation(r(pitch=-37,yaw=125),False)
    guide.light_component.set_intensity(12.)
    dome=spawn(u.SkyLight,v(0,0,320))
    dome.light_component.set_editor_property("source_type",u.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    dome.light_component.set_editor_property("cubemap",u.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
    dome.light_component.set_intensity(7.)
    pivot,ext=stand.get_actor_bounds(False)
    for name,ratio in (("Silhouette",4.1),("Walk",2.35),("Surface",1.16)):
        eye=pivot+v(.64,-.76,.37)*(max(ext.x,ext.y,ext.z)*ratio)
        place=spawn(u.CameraActor,eye,u.MathLibrary.find_look_at_rotation(eye,pivot))
        place.camera_component.set_field_of_view(40.)
        place.set_actor_label(name)
    assert u.EditorLoadingAndSavingUtils.save_map(world,"/Game/Developers/FieldArt/EnvironmentLookdev")
