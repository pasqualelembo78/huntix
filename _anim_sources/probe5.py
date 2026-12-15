import unreal, json, traceback
out = {}
BASE = '/Game/Animations/_Source/Motifect'
try:
    skel = unreal.EditorAssetLibrary.load_asset(BASE + '/Motifect_Skeleton')
    mesh = unreal.EditorAssetLibrary.load_asset(BASE + '/Motifect_Mesh')
    out['cur'] = str(mesh.get_editor_property('skeleton').get_path_name()) if mesh.get_editor_property('skeleton') else None
except Exception:
    out['cur'] = traceback.format_exc()
try:
    r = mesh.set_editor_property('skeleton', skel)
    out['setprop'] = str(r)
    out['after'] = str(mesh.get_editor_property('skeleton').get_path_name())
except Exception:
    out['setprop'] = traceback.format_exc()
out['subsystems'] = [c for c in dir(unreal) if 'SkeletalMesh' in c and 'Subsystem' in c]
if hasattr(unreal, 'SkeletalMeshEditorSubsystem'):
    out['sub_methods'] = [m for m in dir(unreal.SkeletalMeshEditorSubsystem) if not m.startswith('_')]
with open('/mnt/huntix/_anim_sources/probe_out4.json', 'w') as f:
    json.dump(out, f, indent=2)
