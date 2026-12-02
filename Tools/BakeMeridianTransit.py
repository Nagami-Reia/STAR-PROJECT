"""Rebuild the placed Meridian Port in place, preserving its level identity and transform."""
import unreal as u

level=u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level("/Game/Survey/SurveySystem")
actors=u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
port,=[actor for actor in actors if isinstance(actor,u.SurveyPort)]
port.modify()
port.build_districts()
counts={c.get_name():c.get_instance_count() for c in
        port.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent)}
assert counts["JadePlatforms"]==counts["IrisPlatforms"]==6 and counts["BoardingSills"]==12,counts
assert counts["IrisExpressThroat"]==2 and counts["IrisDistrictThroats"]==10,counts
assert counts["GuideRails"]>0 and counts["BufferStops"]==12
assert counts["ObservationBays"]>counts["IrisPortalBays"]>0,counts
assert not any(counts.get(n,0) for n in ("JadePortalBays","RunningTunnelBays","JadeExpressThroat","JadeDistrictThroats")),counts
assert level.save_current_level()
print("TRANSIT_BAKED",port.get_actor_label(),counts)
