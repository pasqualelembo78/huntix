import unreal, json
out = {}
ar = unreal.AssetRegistryHelpers.get_asset_registry()
assets = ar.get_assets_by_path('/Game/Animations/Retargeted', recursive=True)
for a in assets:
    p = str(a.get_editor_property('package_name'))
    obj = unreal.EditorAssetLibrary.load_asset(p)
    if not obj:
        out[p] = 'LOAD_FAIL'
        continue
    sk = obj.get_editor_property('skeleton')
    try:
        dur = obj.get_play_length()
    except Exception:
        try: dur = obj.get_editor_property('sequence_length')
        except Exception: dur = -1
    n = 0
    try:
        sd = obj.get_editor_property('compressed_data')
    except Exception:
        sd = None
    out[p] = {'skeleton': sk.get_path_name() if sk else None, 'duration': round(float(dur), 3)}
with open('/mnt/huntix/_anim_sources/verify_anims.json','w') as f:
    json.dump(out, f, indent=1)
