"""Import the market's own enamel finishes and the public counters they belong to."""
from pathlib import Path
import sys
import unreal as ue

PROJECT=Path(__file__).resolve().parents[1]
SOURCE=PROJECT/"ArtSource/Architecture/ServiceMarket/Finishes"
DEST="/Game/Survey/Architecture/ServiceMarket/Finishes"
EDIT=ue.MaterialEditingLibrary
LIB=ue.EditorAssetLibrary
ASSETS=ue.AssetToolsHelpers.get_asset_tools()
PROP=ue.MaterialProperty


def make_market_finishes():
    LIB.make_directory(DEST)
    result={}
    for name in ("MarketBlue","MarketCream","LockFascia","WeighFascia"):
        label="M_"+name
        mat=ue.load_asset(DEST+"/"+label) if LIB.does_asset_exist(DEST+"/"+label) else ASSETS.create_asset(label,DEST,ue.Material,ue.MaterialFactoryNew())
        EDIT.delete_all_material_expressions(mat)
        mat.set_editor_property("used_with_instanced_static_meshes",True)
        for i,channel in enumerate(("Albedo","Normal","ORM") if name.startswith("Market") else ("Albedo",)):
            texture=name+channel
            t=ue.AssetImportTask();t.filename=str(SOURCE/(texture+".png"));t.destination_name=texture;t.destination_path=DEST
            t.automated=True;t.replace_existing=True;t.replace_existing_settings=False;t.save=False
            ASSETS.import_asset_tasks([t])
            tex=ue.load_asset(DEST+"/"+texture)
            tex.set_editor_property("srgb",channel=="Albedo")
            setting={"Albedo":ue.TextureCompressionSettings.TC_DEFAULT,"Normal":ue.TextureCompressionSettings.TC_NORMALMAP,"ORM":ue.TextureCompressionSettings.TC_MASKS}[channel]
            tex.set_editor_property("compression_settings",setting)
            if "Fascia" in name:
                for axis in ("address_x","address_y"):tex.set_editor_property(axis,ue.TextureAddress.TA_CLAMP)
            assert LIB.save_loaded_asset(tex,False)
            node=EDIT.create_material_expression(mat,ue.MaterialExpressionTextureSample,-500,-150+230*i);node.texture=tex
            node.sampler_type={"Albedo":ue.MaterialSamplerType.SAMPLERTYPE_COLOR,"Normal":ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,"ORM":ue.MaterialSamplerType.SAMPLERTYPE_MASKS}[channel]
            if channel=="ORM":
                for pin,prop in (("R",PROP.MP_AMBIENT_OCCLUSION),("G",PROP.MP_ROUGHNESS),("B",PROP.MP_METALLIC)):
                    assert EDIT.connect_material_property(node,pin,prop)
            else:
                assert EDIT.connect_material_property(node,"RGB",PROP.MP_NORMAL if channel=="Normal" else PROP.MP_BASE_COLOR)
        if "Fascia" in name:
            r=EDIT.create_material_expression(mat,ue.MaterialExpressionConstant,-180,155);r.r=.55
            assert EDIT.connect_material_property(r,"",PROP.MP_ROUGHNESS)
        EDIT.recompile_material(mat)
        assert LIB.save_loaded_asset(mat,False)
        result[name]=DEST+"/"+label
    return result
