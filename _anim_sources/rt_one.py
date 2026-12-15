import unreal, json, traceback
out={}
def log(k,v): out[k]=v
try:
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    all_assets = ar.get_assets_by_path('/Game/Animations/_Source/Motifect/Clips', recursive=False)
    log('registry_count', len(all_assets))
    sel = None
    for a in all_assets:
        try:
            nm = str(a.get_editor_property('asset_name'))
        except Exception:
            nm = str(a.asset_name)
        if nm == 'SitDownChair':
            sel = a
            break
    log('sel', str(sel.get_editor_property('package_name')) if sel else None)
    mesh = unreal.EditorAssetLibrary.load_asset('/Game/Animations/_Source/Motifect/Source/MotifectBody')
    remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    rt = unreal.EditorAssetLibrary.load_asset('/Game/Animations/Retarget/RTG_Remy')
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([sel], mesh, remy, rt, '', '', '', '_Remy', False)
    log('count', len(res))
    for a in res:
        try:
            log('pkg_'+str(a.get_editor_property('asset_name')), str(a.get_editor_property('package_name')))
        except Exception:
            pass
except Exception:
    log('fatal', traceback.format_exc())
with open('/mnt/huntix/_anim_sources/rt_one.json','w') as f: json.dump(out,f,indent=1)
