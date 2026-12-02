import unreal

sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
world = sub.get_editor_world()
actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.HuntixLandmarkBuilding, unreal.Vector(0.0, 0.0, 0.0),
    unreal.Rotator(0.0, 0.0, 0.0))
unreal.log_warning("VERIFY2 spawned=%s has_build=%s" % (actor, hasattr(actor, "build")))
try:
    actor.build()
    unreal.log_warning("VERIFY2 build() call done")
except Exception as e:
    unreal.log_error("VERIFY2 build() raised: %s" % e)

for prop in ["MeshComps", "BoxComps", "WallMesh", "FloorMesh", "RoofMesh", "DoorFrameMesh", "DoorMesh"]:
    try:
        v = actor.get_editor_property(prop)
        try:
            n = len(v)
        except Exception:
            n = v
        unreal.log_warning("VERIFY2 prop %s = %s" % (prop, n))
    except Exception as e:
        unreal.log_warning("VERIFY2 prop %s err %s" % (prop, e))
