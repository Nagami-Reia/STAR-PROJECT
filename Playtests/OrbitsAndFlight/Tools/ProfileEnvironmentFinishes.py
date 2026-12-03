"""Give each manufactured prop or structure independent finish controls over the shared scan library."""
import unreal as u
L=u.EditorAssetLibrary
E=u.MaterialEditingLibrary
A=u.AssetToolsHelpers.get_asset_tools()
root='/Game/Survey/Workshop/Profiles'
made=0
for family in ('SettlementArt','StationArt','Transit','WorldKits','Architecture','Workshop'):
    content='/Game/Survey/'+family
    for path in L.list_assets(content,False,False):
        data=L.find_asset_data(path)
        if str(data.asset_class_path.asset_name)!='StaticMesh':continue
        mesh=u.load_asset(path)
        name=mesh.get_name()
        if name=='SurveyDeskClerk':continue
        touched=False
        for i,slot in enumerate(mesh.static_materials):
            parent=slot.material_interface
            if not isinstance(parent,u.MaterialInstanceConstant):continue
            if parent.get_path_name().startswith(root+'/'):continue
            master=parent.get_base_material().get_name()
            if master not in ('M_LayeredIndustrial','M_LayeredGlazing','M_CivilScan'):continue
            folder=root+'/'+name
            L.make_directory(folder)
            label=parent.get_name().removeprefix('MI_')
            instance='MI_'+name+'_'+label
            dest=folder+'/'+instance
            child=u.load_asset(dest) if L.does_asset_exist(dest) else A.create_asset(instance,folder,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
            E.set_material_instance_parent(child,parent)
            # Handle polish and settled dust differ between passenger spaces, plant rooms and exposed machinery.
            if master=='M_LayeredIndustrial' and label not in ('Glazed','EnclosurePane','TransitGlazing','PolarisedPane','BenchVice','Spanner','Hammer'):
                dirt=E.get_material_instance_scalar_parameter_value(parent,'Dirt')
                wear=E.get_material_instance_scalar_parameter_value(parent,'Wear')
                if family=='Transit':wear*=.82;dirt*=.62
                if any(k in name for k in ('Headframe','Ore','Stack','Kiln','Silo')):dirt*=1.35
                if family=='StationArt':dirt*=.55
                E.set_material_instance_scalar_parameter_value(child,'Wear',wear)
                E.set_material_instance_scalar_parameter_value(child,'Dirt',dirt)
            E.update_material_instance(child)
            assert L.save_loaded_asset(child,False)
            mesh.set_material(i,child);touched=True;made+=1
        if touched:assert L.save_loaded_asset(mesh,False)
print('INDIVIDUAL_FINISH_SLOTS',made)
