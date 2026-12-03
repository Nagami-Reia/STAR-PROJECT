"""Import only Survey/Architecture. Source texel scale and native axes come from the Blender kit."""
import json
from pathlib import Path
import sys
import unreal as ue

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/"ArtSource/Architecture"
DEST="/Game/Survey/Architecture"
FIN=DEST+"/Finishes"
FITTINGS=DEST+"/Fittings"
sys.path.insert(0,str(ROOT/"Tools"))
from ImportSurveyMeshes import import_mesh, reduction_options
from InspectUnrealMesh import measure

L=ue.EditorAssetLibrary
E=ue.MaterialEditingLibrary
A=ue.AssetToolsHelpers.get_asset_tools()
SCAN=json.loads((SRC/"Finishes.json").read_text())
GAME=json.loads((SRC/"GameFinishes.json").read_text())


def asset(name,kind,factory):
    path=FIN+"/"+name
    return ue.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name,FIN,kind,factory())


def textures():
    tasks=[]
    for data in GAME.values():
        for channel,item in data["files"].items():
            file=SRC/item["path"]
            if channel!="ORM" and L.does_asset_exist(FIN+"/"+file.stem):continue
            t=ue.AssetImportTask();t.filename=str(file);t.destination_path=FIN;t.destination_name=file.stem
            t.automated=True;t.replace_existing=True;t.save=False;tasks.append(t)
    if tasks:A.import_asset_tasks(tasks)
    maps={}
    for name,data in GAME.items():
        maps[name]={}
        for channel,item in data["files"].items():
            tex=ue.load_asset(FIN+"/"+Path(item["path"]).stem);assert tex
            tex.set_editor_property("srgb",channel=="Color")
            compression={"Normal":ue.TextureCompressionSettings.TC_NORMALMAP,"ORM":ue.TextureCompressionSettings.TC_MASKS}
            tex.set_editor_property("compression_settings",compression.get(channel,ue.TextureCompressionSettings.TC_DEFAULT))
            tex.set_editor_property("flip_green_channel",False)
            maps[name][channel]=tex
            assert L.save_loaded_asset(tex,False)
    return maps


def finishes(maps):
    master=asset("M_CivilScan",ue.Material,ue.MaterialFactoryNew)
    if not master.get_editor_property("used_with_instanced_static_meshes"):
        master.set_editor_property("used_with_instanced_static_meshes",True)
        E.recompile_material(master);assert L.save_loaded_asset(master,False)
    def node(kind,x,y):return E.create_material_expression(master,kind,x,y)
    def link(a,key,b,pin):assert E.connect_material_expressions(a,key,b,pin)
    def output(n,channel,prop):assert E.connect_material_property(n,channel,prop)
    if not E.get_material_property_input_node(master,ue.MaterialProperty.MP_BASE_COLOR):
        params={}
        for y,(channel,kind) in enumerate((("Color",ue.MaterialSamplerType.SAMPLERTYPE_COLOR),
                                           ("Normal",ue.MaterialSamplerType.SAMPLERTYPE_NORMAL),
                                           ("ORM",ue.MaterialSamplerType.SAMPLERTYPE_MASKS))):
            tex=node(ue.MaterialExpressionTextureSampleParameter2D,-740,260*y-150)
            tex.set_editor_property("parameter_name",channel)
            tex.set_editor_property("texture",maps["Precast"][channel]);tex.set_editor_property("sampler_type",kind)
            params[channel]=tex
        tint=node(ue.MaterialExpressionVectorParameter,-730,-405);tint.set_editor_property("parameter_name","Tint")
        tint.set_editor_property("default_value",ue.LinearColor(1.,1.,1.,1.))
        lift=node(ue.MaterialExpressionScalarParameter,-440,-390);lift.set_editor_property("parameter_name","Enamel")
        lift.set_editor_property("default_value",0.)
        mul=node(ue.MaterialExpressionMultiply,-410,-190);link(params["Color"],"RGB",mul,"A");link(tint,"RGB",mul,"B")
        add=node(ue.MaterialExpressionAdd,-175,-170);link(mul,"",add,"A");link(lift,"",add,"B")
        output(add,"",ue.MaterialProperty.MP_BASE_COLOR);output(params["Normal"],"RGB",ue.MaterialProperty.MP_NORMAL)
        for channel,prop in (("R",ue.MaterialProperty.MP_AMBIENT_OCCLUSION),("G",ue.MaterialProperty.MP_ROUGHNESS),
                             ("B",ue.MaterialProperty.MP_METALLIC)):output(params["ORM"],channel,prop)
        E.recompile_material(master);assert L.save_loaded_asset(master,False)
    metal_node=E.get_material_property_input_node(master,ue.MaterialProperty.MP_METALLIC)
    if isinstance(metal_node,ue.MaterialExpressionTextureSampleParameter2D):
        scale=node(ue.MaterialExpressionScalarParameter,-435,650);scale.set_editor_property("parameter_name","BareMetal")
        scale.set_editor_property("default_value",1.)
        metal=node(ue.MaterialExpressionMultiply,-200,570);link(metal_node,"B",metal,"A");link(scale,"",metal,"B")
        output(metal,"",ue.MaterialProperty.MP_METALLIC)
        E.recompile_material(master);assert L.save_loaded_asset(master,False)
    variants={key:(key,(1.,1.,1.),0.) for key in maps}
    variants.update({"Frost":("Cladding",(.80,.89,.92),.23),"Carbon":("Precast",(.23,.25,.25),.004)})
    result={}
    for name,(base,tint,lift) in variants.items():
        mi=asset("MI_"+name,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew)
        E.set_material_instance_parent(mi,master)
        E.set_material_instance_vector_parameter_value(mi,"Tint",ue.LinearColor(*tint,1.))
        E.set_material_instance_scalar_parameter_value(mi,"Enamel",lift)
        E.set_material_instance_scalar_parameter_value(mi,"BareMetal",0. if name in ("Frost","Carbon") else 1.)
        for channel,tex in maps[base].items():E.set_material_instance_texture_parameter_value(mi,channel,tex)
        E.update_material_instance(mi);assert L.save_loaded_asset(mi,False);result[name]=mi
    return result


def fitting_materials():
    L.make_directory(FITTINGS)
    result={}
    scales={}
    for finish in ("Brass","Stainless","Glazed"):
        name="MI_Civil"+finish
        parent=ue.load_asset("/Game/Survey/WorldKits/Finishes/MI_"+finish)
        assert parent,finish
        path=FITTINGS+"/"+name
        child=ue.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name,FITTINGS,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
        inherited=E.get_material_instance_scalar_parameter_value(parent,"UVScale")
        assert inherited>0,(finish,inherited)
        # WorldKits unwraps one tile per .48 m. These architecture fittings unwrap one per metre.
        scale=inherited/.48
        E.set_material_instance_parent(child,parent)
        E.set_material_instance_scalar_parameter_value(child,"UVScale",scale)
        E.update_material_instance(child)
        assert L.save_loaded_asset(child,False)
        assert abs(E.get_material_instance_scalar_parameter_value(child,"UVScale")-scale)<.0001
        result[finish]=child
        scales[finish]={"parent":parent.get_path_name(),"instance":child.get_path_name(),"shared_scale":inherited,"scale_per_m":scale}
    out=ROOT/"Build/Evidence/ArchitectureRefit";out.mkdir(parents=True,exist_ok=True)
    (out/"native-fitting-scales.json").write_text(json.dumps(scales,indent=2)+"\n")
    return result


def verify_lods(models):
    audit={}
    for name,source in models.items():
        mesh=ue.load_asset(DEST+"/"+name);assert mesh,name
        state=measure(mesh)
        assert len(state["levels"])==3 and all(level["triangles"]>0 for level in state["levels"]),state
        assert state["convex_collision_shapes"]==source["collision_hulls"],(name,state["convex_collision_shapes"],source["collision_hulls"])
        if "distant_triangles" in source:
            # Distance models are independently authored envelopes, not automatic triangle decimation.
            assert state["levels"][2]["triangles"]==source["distant_triangles"],(name,state["levels"])
        audit[name]=state
    out=ROOT/"Build/Evidence/ArchitectureRefit";out.mkdir(parents=True,exist_ok=True)
    (out/"native-lod-receipt.json").write_text(json.dumps(audit,indent=2)+"\n")


def run():
    ue.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
    editor=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    if not editor:raise RuntimeError("Use -ExecutePythonScript in the full native editor for authored static mesh LODs")
    L.make_directory(FIN)
    if "-ArchitecturePayload" in ue.SystemLibrary.get_command_line().split():
        materials={name:ue.load_asset(FIN+"/MI_"+name) for name in (*SCAN,"Frost","Carbon")}
    else:
        materials=finishes(textures())
    materials.update(fitting_materials())
    materials["WarmLamp"]=ue.load_asset("/Game/Survey/Port/M_AmberLight")
    assert all(materials.values())
    models=json.loads((SRC/"ArchitectureMeshes.json").read_text())
    selected=next((set(arg.split("=",1)[1].split(",")) for arg in ue.SystemLibrary.get_command_line().split() if arg.startswith("-ArchitectureOnly=")),None)
    if selected and selected-set(models):raise ValueError(f"Unrecognized architecture models {selected-set(models)}")
    if "-ArchitectureFinishesOnly" in ue.SystemLibrary.get_command_line().split():
        verify_lods(models)
        ue.log("ARCHITECTURE_FINISHES_OK: instanced materials saved")
        return
    out=ROOT/"Build/Evidence/ArchitectureRefit";out.mkdir(parents=True,exist_ok=True)
    record=out/"import-receipt.json"
    receipts=json.loads(record.read_text()) if selected and record.is_file() else {}
    occupied=ue.load_asset("/Game/Survey/Port/M_Glass")
    assert occupied
    for name,source in models.items():
        if selected and name not in selected:continue
        mesh=import_mesh(SRC/(name+".fbx"),DEST,[{"uv_layers":["PhysicalMetres"]}])
        slots=[str(slot.get_editor_property("imported_material_slot_name")) for slot in mesh.get_editor_property("static_materials")]
        assert set(source["materials"])<=set(slots),(name,slots,source)
        occupied_windows=name in ("MeridianFinTower","MeridianRotunda","SkyGateCrown","TerracedCrown","DiagonalCrown","CivicBeacon")
        for i,slot in enumerate(slots):
            surface=occupied if occupied_windows and slot=="Glazed" else materials[slot]
            if isinstance(surface,ue.MaterialInstanceConstant):
                label=surface.get_name().removeprefix("MI_")
                profile=f"/Game/Survey/Workshop/Profiles/{name}/MI_{name}_{label}"
                if L.does_asset_exist(profile):
                    fitted=ue.load_asset(profile)
                    assert fitted.get_editor_property("parent").get_path_name()==surface.get_path_name(),profile
                    surface=fitted
            mesh.set_material(i,surface)
        options=reduction_options()
        if "distant_triangles" in source:
            settings=list(options.reduction_settings)
            settings[1].percent_triangles=.19;settings[1].screen_size=.22
            settings[2].screen_size=.076
            options.reduction_settings=settings
        assert editor.set_lods(mesh,options)>=0,name
        if "distant_triangles" in source:
            path=SRC/"Distant"/(name+"_Distant.fbx")
            if editor.import_lod(mesh,2,str(path))!=2:raise RuntimeError(f"Could not import far skyline for {name}")
        assert L.save_loaded_asset(mesh,False)
        lods=editor.get_lod_count(mesh)
        assert lods==3,(name,lods)
        ext=mesh.get_bounds().box_extent
        dims=[ext.x*.02,ext.y*.02,ext.z*.02]
        assert all(abs(a-b)<.03 for a,b in zip(dims,source["metres"])),(name,dims,source["metres"])
        # Reimport preserves old slot names for level overrides. Verify the actual render sections.
        sections=[[slots[editor.get_lod_material_slot(mesh,lod,section)] for section in range(mesh.get_num_sections(lod))]
                  for lod in range(lods)]
        expected=set(source["materials"])
        assert set(sections[0])==expected and all(set(level)<=expected for level in sections),(name,sections,expected)
        receipts[name]={"native_size_m":dims,"materials":slots,"render_sections":sections,"lods":lods}
        ue.log(f"Installed architecture {name}: {receipts[name]}")
    record.write_text(json.dumps(receipts,indent=2)+"\n")
    verify_lods(models)
    ue.log(f"ARCHITECTURE_IMPORT_OK: {len(receipts)} meshes, {sum(len(v['maps']) for v in SCAN.values())} texture maps.")


if __name__=="__main__":
    run()
