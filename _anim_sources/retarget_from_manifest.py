import unreal, json, os, traceback

MANIFEST = '/mnt/huntix/unreal/Content/Animations/animation_manifest.json'

def log(m):
    unreal.log('HUNTIX_RETARGET: ' + str(m))

def main():
    with open(MANIFEST) as f:
        m = json.load(f)
    profile = m['retarget_profiles']['ikretarget_motifect_to_remy_v2']
    entries = [e for e in m['animations'] if e.get('retarget_profile') == 'ikretarget_motifect_to_remy_v2']
    log('entries=%d' % len(entries))

    mesh = unreal.EditorAssetLibrary.load_asset('/Game/Animations/_Source/Motifect/Source/MotifectBody')
    remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    rt = unreal.EditorAssetLibrary.load_asset(profile['retargeter'])
    log('deps mesh=%s remy=%s rt=%s' % (bool(mesh), bool(remy), bool(rt)))
    if not (mesh and remy and rt):
        raise RuntimeError('missing retarget deps')

    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    all_assets = ar.get_assets_by_path('/Game/Animations/_Source/Motifect/Clips', recursive=False)
    by_name = {}
    for a in all_assets:
        try: nm = str(a.get_editor_property('asset_name'))
        except Exception: nm = str(a.asset_name)
        by_name[nm] = a

    datas=[]; names=[]
    for e in entries:
        a = by_name.get(e['name'])
        if a:
            datas.append(a); names.append(e)
        else:
            log('MISSING SOURCE ' + e['name'])
    log('batch=%d' % len(datas))

    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(datas, mesh, remy, rt, '', '', '', '_Remy', False)
    produced = {}
    for a in res:
        try: p = str(a.get_editor_property('package_name'))
        except Exception: p = str(a.package_name)
        produced[p.split('/')[-1]] = p
    log('produced=%d' % len(produced))

    moved={}
    for e in names:
        n=e['name']; src=produced.get(n+'_Remy')
        if not src:
            moved[n]='missing'; log('MISSING PRODUCED '+n); continue
        dst=e['asset']; dst_dir=os.path.dirname(dst)
        if not unreal.EditorAssetLibrary.does_directory_exist(dst_dir):
            unreal.EditorAssetLibrary.make_directory(dst_dir)
        if unreal.EditorAssetLibrary.does_asset_exist(dst):
            unreal.EditorAssetLibrary.delete_asset(dst)
        ok = unreal.EditorAssetLibrary.rename_asset(src, dst)
        obj = unreal.EditorAssetLibrary.load_asset(dst) if ok else None
        if obj: unreal.EditorAssetLibrary.save_loaded_asset(obj, False)
        moved[n]=bool(ok and obj)
        log('moved %s=%s' % (n, moved[n]))
    with open('/mnt/huntix/_anim_sources/retarget_from_manifest_report.json','w') as f:
        json.dump({'count':len(entries),'moved':moved}, f, indent=2)
    log('done')

main()
