import unreal

sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
world = sub.get_editor_world()
unreal.log_warning("VERIFY world=%s" % world)

actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.HuntixLandmarkBuilding, unreal.Vector(0.0, 0.0, 0.0),
    unreal.Rotator(0.0, 0.0, 0.0))
unreal.log_warning("VERIFY spawned=%s" % actor)
if actor:
    actor.build()
    loc = actor.get_actor_location()
    unreal.log_warning("VERIFY built at (%.1f, %.1f, %.1f)" % (loc.x, loc.y, loc.z))
