"""Install the reference-built ports, field formations, station fittings and their editable materials."""
import json
from pathlib import Path
import sys
import unreal as ue

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"Tools"))
import LaunchFinishes as launch
from ImportSurveyMeshes import import_mesh,reduction_options

L=ue.EditorAssetLibrary;A=ue.AssetToolsHelpers.get_asset_tools();E=ue.MaterialEditingLibrary
KIT="/Game/Survey/WorldKits";DIR=KIT+"/Finishes"
OTHER={
    "CastStone":("Basalt",(.54,.487,.40),0.,.78),"Patina":("Ore",(.275,.095,.040),.43,.56),
    "Brass":("Alloy",(.55,.345,.143),.77,.46),"Stainless":("Alloy",(.49,.515,.489),.80,.36),
    "Graphite":("Ceramic",(.064,.064,.060),.28,.70),"Offwhite":("Enamel",(.62,.576,.476),.12,.47),
    "Glazed":("Alloy",(.075,.146,.159),.63,.17),"BasaltStone":("Basalt",(.154,.153,.142),.03,.80),
    "OxideStone":("Ore",(.315,.135,.083),.12,.69),"GneissStone":("Basalt",(.247,.251,.246),.052,.84),
    "DeepGlacier":("Glacial",(.105,.311,.384),.045,.22),"CloudyIce":("Glacial",(.407,.616,.660),.031,.32),
    "OldFlow":("Lava",(.105,.103,.097),.065,.82),"NewFlow":("Lava",(.165,.154,.138),.11,.63),
    "Vesicles":("Basalt",(.162,.083,.044),.07,.79)
}
def get(name,kind,fac):
    path=DIR+"/"+name
    return ue.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name,DIR,kind,fac)
def setup():
    L.make_directory(DIR)
    for path in (ROOT/"ArtSource/WorldKits/Finishes").glob("T_*.png"):
        texpath=DIR+"/"+path.stem
        if not L.does_asset_exist(texpath):
            t=ue.AssetImportTask();t.filename=str(path);t.destination_path=DIR;t.destination_name=path.stem;t.automated=True;t.save=True;A.import_asset_tasks([t])
        tex=ue.load_asset(texpath);tex.set_editor_property("srgb",False)
        tex.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_NORMALMAP if path.stem.endswith("Normal") else ue.TextureCompressionSettings.TC_DEFAULT)
        assert L.save_loaded_asset(tex,False)
    m=launch.master();finishes={"WarmLamp":ue.load_asset("/Game/Survey/Port/M_AmberLight")}
    for name,(tile,rgb,metal,rough) in OTHER.items():
        mi=get("MI_"+name,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
        E.set_material_instance_parent(mi,m)
        E.set_material_instance_vector_parameter_value(mi,"Pigment",ue.LinearColor(*rgb,1))
        for key,value in [("Roughness",rough),("Metalness",metal),("GrainStrength",.72 if tile in ("Basalt","Ore","Lava","Glacial") else .42)]:
            E.set_material_instance_scalar_parameter_value(mi,key,value)
        texdir=DIR if tile in ("Basalt","Ore","Lava","Glacial") else launch.DEST
        for key,ending in [("Grain","Grain"),("Relief","Normal")]:
            tex=ue.load_asset(texdir+"/T_"+tile+ending);assert tex
            E.set_material_instance_texture_parameter_value(mi,key,tex)
        E.update_material_instance(mi);assert L.save_loaded_asset(mi,False);finishes[name]=mi
    return finishes
def run():
    ue.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
    finishes=setup();folder=ROOT/"ArtSource/WorldKits"
    finishes["QuarryFines"]=ue.load_asset("/Game/Survey/Geology/Scans/MI_QuarryFines") or finishes["CastStone"]
    manifest=json.loads((folder/"Components.json").read_text())
    ed=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    for name,entry in manifest.items():
        mesh=import_mesh(folder/(name+".fbx"),KIT,[{"uv_layers":["Detail","Lighting"]}])
        for i,s in enumerate(mesh.get_editor_property("static_materials")):
            mat=str(s.get_editor_property("imported_material_slot_name"));mesh.set_material(i,finishes[mat])
        assert ed.set_lods(mesh,reduction_options())>=0
        body=mesh.get_editor_property("body_setup")
        body.set_editor_property("collision_trace_flag",ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        assert mesh.get_num_triangles(0)>0 and ed.get_lod_count(mesh)==3
        assert L.save_loaded_asset(mesh,False)
        ue.log("Verified survey site mesh "+name+" triangles="+str(mesh.get_num_triangles(0)))
    layers={"PitMudstone":"GneissStone","OchreRind":"OxideStone","FerricBed":"OxideStone","MagnetiteSeam":"BasaltStone","HematiteEdge":"OxideStone",
        "ShelfGneiss":"GneissStone","ShelfIce":"DeepGlacier","AeratedIce":"CloudyIce","DeepIce":"DeepGlacier","Firn":"CloudyIce",
        "OlderLava":"OldFlow","RopeHighlight":"NewFlow","VesicularFlow":"NewFlow","ScoriaFracture":"Vesicles","FreshClinker":"Vesicles"}
    for name in L.list_assets("/Game/Survey/FieldArt",False,False):
        mesh=ue.load_asset(name)
        if not isinstance(mesh,ue.StaticMesh):continue
        changed=False
        for i,s in enumerate(mesh.get_editor_property("static_materials")):
            old=str(s.get_editor_property("imported_material_slot_name"))
            if old in layers:mesh.set_material(i,finishes[layers[old]]);changed=True
        if changed:
            assert L.save_loaded_asset(mesh,False)
            ue.log("Updated physical field material on "+mesh.get_name())
run()

