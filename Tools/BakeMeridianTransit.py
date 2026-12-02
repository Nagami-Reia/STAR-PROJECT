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
assert counts["JadeExpressThroat"]==counts["IrisExpressThroat"]==1
assert counts["JadeDistrictThroats"]==counts["IrisDistrictThroats"]==5
assert counts["GuideRails"]>0 and counts["BufferStops"]==12
assert min(counts[n] for n in ("JadePortalBays","IrisPortalBays","RunningTunnelBays","ObservationBays"))>0
assert level.save_current_level()
print("TRANSIT_BAKED",port.get_actor_label(),counts)
