"""Install the Blender service furnishings with their metre-scale UVs, authored collision and three native LODs."""
import json
from pathlib import Path
import sys
import unreal as ue

PROJECT=Path(__file__).resolve().parents[1]
sys.dont_write_bytecode=True
sys.path.insert(0,str(PROJECT/"Tools"))
from ImportSurveyMeshes import import_mesh,reduction_options

ue.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
field="-FieldShiftPayload" in ue.SystemLibrary.get_command_line().split()
gauge="-RailGaugePayload" in ue.SystemLibrary.get_command_line().split()
instrument="-FieldInstrumentsPayload" in ue.SystemLibrary.get_command_line().split()
market="-ServiceMarketPayload" in ue.SystemLibrary.get_command_line().split()
frontage="-PromenadeFrontagePayload" in ue.SystemLibrary.get_command_line().split()
family="PromenadeFrontage" if frontage else "ServiceMarket" if market else "FieldInstruments" if instrument else "RailGauge" if gauge else "FieldShift" if field else "ServiceCourt"
SOURCE=PROJECT/"ArtSource/Architecture"/family
DEST="/Game/Survey/Architecture/"+family
FIN="/Game/Survey/Architecture/Finishes/MI_"
FITTINGS="/Game/Survey/Architecture/Fittings/MI_Civil"
materials={key:FIN+key for key in ("Precast","Cladding","Oxide","Deck","Limestone","Grate","Carbon","Frost")}
materials.update({key:FITTINGS+key for key in ("Brass","Stainless","Glazed")})
materials.update(WarmLamp="/Game/Survey/Port/M_AmberLight",Patina="/Game/Survey/WorldKits/Finishes/MI_Patina",
    Porcelain="/Game/Survey/SettlementArt/Finishes/MI_ServiceIvory",Canvas="/Game/Survey/Crew/MI_Fabric_OxideCanvas")
if frontage:
    from InstallPromenadeFinishes import finish
    materials.update(finish())
if market:
    from InstallServiceMarket import make_market_finishes
    materials.update(make_market_finishes())
    materials["Ochre"]="/Game/Survey/SettlementArt/Finishes/MI_CraneOchre"
if instrument:
    ue.EditorAssetLibrary.make_directory(DEST)
    from InstallThermalFinishes import install
    materials["InspectionWindow"]=install()
    parent=ue.load_asset(FIN+"Cladding")
    name="MI_CarrierIndigo"
    path=DEST+"/"+name
    enamel=ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(name,DEST,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
    edit=ue.MaterialEditingLibrary
    edit.set_material_instance_parent(enamel,parent)
    edit.set_material_instance_vector_parameter_value(enamel,"Tint",ue.LinearColor(.15,.16,.48,1.))
    edit.set_material_instance_scalar_parameter_value(enamel,"Enamel",.006)
    edit.update_material_instance(enamel)
    assert ue.EditorAssetLibrary.save_loaded_asset(enamel,False)
    materials.update(Indigo=path,Ivory="/Game/Survey/SettlementArt/Finishes/MI_ServiceIvory",Ochre="/Game/Survey/SettlementArt/Finishes/MI_CraneOchre")
if gauge:
    materials.update(PressureGlass="/Game/Survey/CrewCabin/Finishes/M_LaminatedPressureGlass",
                     Ivory="/Game/Survey/SettlementArt/Finishes/MI_ServiceIvory")
if field:
    materials.update({name:"/Game/Survey/WorldKits/Finishes/MI_"+key for name,key in (
        ("CloudyIce","CloudyIce"),("Ore","OxideStone"),("Basalt","BasaltStone"),("NewFlow","NewFlow"),("OldFlow","OldFlow"))})
materials={key:ue.load_asset(path) for key,path in materials.items()}
assert all(materials.values()),[key for key,value in materials.items() if not value]
ue.EditorAssetLibrary.make_directory(DEST)
editor=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
receipt={}
for name,spec in json.loads((SOURCE/"geometry.json").read_text()).items():
    mesh=import_mesh(SOURCE/(name+".fbx"),DEST,[{"uv_layers":["PhysicalMetres"]}])
    slots=[str(s.get_editor_property("imported_material_slot_name")) for s in mesh.get_editor_property("static_materials")]
    assert set(slots)==set(spec["materials"]),name
    for index,slot in enumerate(slots):mesh.set_material(index,materials[slot])
    assert editor.set_lods(mesh,reduction_options())>=0
    assert ue.EditorAssetLibrary.save_loaded_asset(mesh,False)
    ext=mesh.get_bounds().box_extent
    dims=[ext.x*.02,ext.y*.02,ext.z*.02]
    assert all(abs(a-b)<.035 for a,b in zip(dims,spec["metres"])),(name,dims,spec["metres"])
    levels=editor.get_lod_count(mesh)
    assert levels==3,(name,levels)
    if spec.get("collision_hulls",0):assert editor.get_convex_collision_count(mesh)>0,name
    receipt[name]={"metres":dims,"materials":slots,"lods":levels}
out=PROJECT/"Build/Evidence"/("Overnight"+family)
out.mkdir(parents=True,exist_ok=True)
(out/"unreal-import.json").write_text(json.dumps(receipt,indent=2))
ue.log(f"{family.upper()}_IMPORT_OK")
