import unreal, json, os, traceback, hashlib

MANIFEST = '/mnt/huntix/unreal/Content/Animations/animation_manifest.json'
OUT_REPORT = '/mnt/huntix/_anim_sources/pipeline_report.json'
OUT_ROOT = '/Game/Animations/Retargeted'

report = {'ok': True, 'imported': {}, 'retargeted': {}, 'verified': {}, 'errors': []}

def err(msg):
    report['errors'].append(msg)
    report['ok'] = False
    unreal.log_error('HUNTIX_ANIM_PIPELINE: ' + msg)

def info(msg):
    unreal.log('HUNTIX_ANIM_PIPELINE: ' + msg)

def load_manifest():
    with open(MANIFEST, 'r') as f:
        return json.load(f)

def ensure_dir(pkg_dir):
    if not unreal.EditorAssetLibrary.does_directory_exist(pkg_dir):
        unreal.EditorAssetLibrary.make_directory(pkg_dir)

def import_mixamo_no_skin(entry):
    src = entry.get('source_file')
    if not src:
        return False, 'missing source_file'
    fbx = src
    if fbx.startswith('_anim_sources/'):
        fbx = '/mnt/huntix/' + fbx
    if not os.path.exists(fbx):
        return False, 'fbx not found: ' + fbx
    target_skel_path = entry.get('skeleton_target', '/Game/Huntix/Characters/Remy/Remy_Skeleton')
    skel = unreal.EditorAssetLibrary.load_asset(target_skel_path)
    if not skel:
        remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
        skel = remy.get_editor_property('skeleton') if remy else None
    if not skel:
        return False, 'target skeleton not found: ' + target_skel_path

    dest_dir = os.path.dirname(entry['asset'])
    dest_name = os.path.basename(entry['asset'])
    ensure_dir(dest_dir)

    task = unreal.AssetImportTask()
    task.set_editor_property('filename', fbx)
    task.set_editor_property('destination_path', dest_dir)
    task.set_editor_property('destination_name', dest_name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    opts = unreal.FbxImportUI()
    opts.set_editor_property('import_mesh', False)
    opts.set_editor_property('import_as_skeletal', False)
    opts.set_editor_property('import_animations', True)
    opts.set_editor_property('skeleton', skel)
    opts.set_editor_property('import_materials', False)
    opts.set_editor_property('import_textures', False)
    try:
        anim_type = opts.get_editor_property('anim_sequence_import_data')
        if anim_type:
            anim_type.set_editor_property('import_translation', unreal.Vector(0,0,0))
            anim_type.set_editor_property('convert_scene', True)
    except Exception:
        pass
    task.set_editor_property('options', opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = [str(x) for x in task.get_editor_property('imported_object_paths')]
    ok = len(imported) > 0
    if ok:
        asset = unreal.EditorAssetLibrary.load_asset(entry['asset'])
        if asset:
            unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return ok, imported

def retarget_motifect(entries, profile):
    rt_path = profile.get('retargeter')
    src_mesh_path = '/Game/Animations/_Source/Motifect/Source/MotifectBody'
    tgt_mesh_path = '/Game/Huntix/Characters/Remy/Remy.Remy'
    mesh = unreal.EditorAssetLibrary.load_asset(src_mesh_path)
    remy = unreal.EditorAssetLibrary.load_asset(tgt_mesh_path)
    rt = unreal.EditorAssetLibrary.load_asset(rt_path)
    if not (mesh and remy and rt):
        return {}, 'missing retarget deps mesh=%s remy=%s rt=%s' % (bool(mesh), bool(remy), bool(rt))

    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    clip_dir = '/Game/Animations/_Source/Motifect/Clips'
    all_assets = ar.get_assets_by_path(clip_dir, recursive=False)
    by_name = {}
    for a in all_assets:
        try:
            nm = str(a.get_editor_property('asset_name'))
        except Exception:
            nm = str(a.asset_name)
        by_name[nm] = a

    datas = []
    names = []
    for e in entries:
        n = e['name']
        a = by_name.get(n)
        if not a:
            report['errors'].append('source clip missing for ' + n)
            report['ok'] = False
            continue
        datas.append(a)
        names.append(e)
    if not datas:
        return {}, 'no source clips'

    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(datas, mesh, remy, rt, '', '', '', '_Remy', False)
    produced = {}
    for a in res:
        try:
            p = str(a.get_editor_property('package_name'))
        except Exception:
            p = str(a.package_name)
        produced[p.split('/')[-1]] = p

    moved = {}
    for e in names:
        n = e['name']
        key = n + '_Remy'
        src_pkg = produced.get(key)
        if not src_pkg:
            moved[n] = {'ok': False, 'error': 'missing produced asset'}
            err('retarget missing output for ' + n)
            continue
        dst = e['asset']
        dst_dir = os.path.dirname(dst)
        ensure_dir(dst_dir)
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(dst):
                unreal.EditorAssetLibrary.delete_asset(dst)
            ok = unreal.EditorAssetLibrary.rename_asset(src_pkg, dst)
            obj = unreal.EditorAssetLibrary.load_asset(dst) if ok else None
            if obj:
                unreal.EditorAssetLibrary.save_loaded_asset(obj, False)
            moved[n] = {'ok': bool(ok and obj), 'dst': dst}
            if not (ok and obj):
                err('retarget move/save failed for ' + n)
        except Exception:
            moved[n] = {'ok': False, 'error': traceback.format_exc()}
            err('retarget exception for ' + n)
    return moved, None

def verify_entry(entry):
    name = entry['name']
    path = entry['asset']
    res = {'name': name, 'asset': path, 'ok': True, 'checks': {}}
    def fail(k, msg):
        res['checks'][k] = {'ok': False, 'msg': msg}
        res['ok'] = False
    def okv(k, msg='ok'):
        res['checks'][k] = {'ok': True, 'msg': msg}

    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        fail('exists', 'asset missing')
        return res
    okv('exists')

    anim = unreal.EditorAssetLibrary.load_asset(path)
    if not anim:
        fail('load', 'load failed')
        return res
    okv('load')

    try:
        skel = anim.get_editor_property('skeleton')
        skel_name = str(skel.get_path_name()) if skel else ''
        expected = entry.get('skeleton_target', '')
        if expected and ('Remy' in skel_name or expected in skel_name):
            okv('skeleton', skel_name)
        elif not expected:
            okv('skeleton', skel_name)
        else:
            fail('skeleton', skel_name + ' != ' + expected)
    except Exception as e:
        fail('skeleton', str(e))

    length = -1.0
    try:
        length = float(anim.get_play_length())
    except Exception:
        try:
            length = float(anim.get_editor_property('sequence_length'))
        except Exception:
            length = -1.0
    if length <= 0:
        fail('length', str(length))
    else:
        okv('length', str(length))
    res['length'] = length

    ps = float(entry.get('play_start', 0.0))
    pe = float(entry.get('play_end', -1.0))
    if ps < 0 or (pe >= 0 and pe <= ps) or (pe >= 0 and length > 0 and pe > length + 0.1):
        fail('play_range', str(ps) + '..' + str(pe) + ' len=' + str(length))
    else:
        okv('play_range', str(ps) + '..' + str(pe))

    try:
        enable_rm = bool(anim.get_editor_property('enable_root_motion'))
    except Exception:
        enable_rm = None
    res['enable_root_motion'] = enable_rm
    if entry.get('in_place', True) and enable_rm is True and not entry.get('root_motion', False):
        fail('root_motion_flag', 'in-place entry but enable_root_motion=True')
    else:
        okv('root_motion_flag', 'enable_root_motion=' + str(enable_rm))

    return res

def main():
    manifest = load_manifest()
    entries = manifest.get('animations', [])
    profiles = manifest.get('retarget_profiles', {})
    only = os.environ.get('HUNTIX_ANIM_ONLY', '').strip()
    only_set = set([x for x in only.split(',') if x]) if only else None
    selected = [e for e in entries if (not only_set or e['name'] in only_set)]
    info('selected %d/%d' % (len(selected), len(entries)))

    for e in selected:
        if e.get('retarget_profile') != 'mixamo_no_skin':
            continue
        try:
            ok, detail = import_mixamo_no_skin(e)
            report['imported'][e['name']] = {'ok': ok, 'detail': detail}
            if not ok:
                err('import failed %s: %s' % (e['name'], detail))
        except Exception:
            report['imported'][e['name']] = {'ok': False, 'detail': traceback.format_exc()}
            err('import exception %s' % e['name'])

    mot = [e for e in selected if e.get('retarget_profile') == 'ikretarget_motifect_to_remy_v2']
    if mot:
        try:
            moved, ferr = retarget_motifect(mot, profiles.get('ikretarget_motifect_to_remy_v2', {}))
            report['retargeted'] = moved
            if ferr:
                err('retarget batch error: ' + str(ferr))
        except Exception:
            err('retarget batch exception: ' + traceback.format_exc())

    for e in selected:
        try:
            vr = verify_entry(e)
            report['verified'][e['name']] = vr
            if not vr.get('ok'):
                err('verify failed: ' + e['name'])
        except Exception:
            report['verified'][e['name']] = {'ok': False, 'error': traceback.format_exc()}
            err('verify exception ' + e['name'])

    os.makedirs(os.path.dirname(OUT_REPORT), exist_ok=True)
    with open(OUT_REPORT, 'w') as f:
        json.dump(report, f, indent=2, ensure_ascii=False)
    bad = [k for k,v in report['verified'].items() if not v.get('ok')]
    info('report saved: %s ok=%s errors=%d bad=%s' % (OUT_REPORT, report['ok'], len(report['errors']), bad))

main()
