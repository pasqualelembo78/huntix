import unreal, json
res = {}
skel = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy_Skeleton.Remy_Skeleton')
res['skel_methods'] = [m for m in dir(skel) if 'bone' in m.lower() or 'skeleton' in m.lower()]
res['skel_class_methods'] = [m for m in dir(unreal.Skeleton) if 'bone' in m.lower() or 'skeleton' in m.lower()]
mesh = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
res['mesh_methods'] = [m for m in dir(mesh) if 'skeleton' in m.lower()]
with open('/mnt/huntix/_anim_sources/probe_out2.json', 'w') as f:
    json.dump(res, f, indent=2)
