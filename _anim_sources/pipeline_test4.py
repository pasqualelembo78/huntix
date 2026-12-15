import unreal, json, traceback, os

BASE = '/Game/Animations/_Source/Motifect'
SRC_MESH = BASE + '/Source/MotifectBody'
SRC_SKEL = BASE + '/Source/MotifectBody_Skeleton'
CLIP_DIR = BASE + '/Clips'
RETARGET_DIR = '/Game/Animations/Retarget'
OUT_DIR = '/Game/Animations/Retargeted'
SRC_ANIMS = '/mnt/huntix/_anim_sources/motifect_extract/Animations'
out = {}
def log(k,v): out[k]=v

def disk_path(pkg):
    return pkg.replace('/Game/', '/mnt/huntix/unreal/Content/') + '.uasset'

try:
    mesh = unreal.EditorAssetLibrary.load_asset(SRC_MESH)
    skel = unreal.EditorAssetLibrary.load_asset(SRC_SKEL)
    if not skel and mesh:
        skel = mesh.get_editor_property('skeleton')
    log('mesh', str(mesh.get_path_name()) if mesh else None)
    log('skel', str(skel.get_path_name()) if skel else None)
    if skel:
        log('skel_save', bool(unreal.EditorAssetLibrary.save_loaded_asset(skel, False)))
    if mesh:
        log('mesh_save', bool(unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)))
    log('skel_exists_after', unreal.EditorAssetLibrary.does_asset_exist(SRC_SKEL))
    log('skel_file', os.path.exists(disk_path(SRC_SKEL)))

    # re-import 3 clips cleanly
    for n in ['SitDownChair', 'OpenRefrigerator', 'TypeOnKeyboard']:
        p = CLIP_DIR + '/' + n
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(p):
                unreal.EditorAssetLibrary.delete_asset(p)
        except Exception:
            pass
        f = disk_path(p)
        if os.path.exists(f):
            os.remove(f)

    def import_clip(fbx, name):
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(SRC_ANIMS, fbx))
        t.set_editor_property('destination_path', CLIP_DIR)
        t.set_editor_property('destination_name', name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        o = unreal.FbxImportUI()
        o.set_editor_property('import_mesh', False)
        o.set_editor_property('import_animations', True)
        o.set_editor_property('import_as_skeletal', True)
        o.set_editor_property('skeleton', skel)
        t.set_editor_property('options', o)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        return [str(x) for x in t.get_editor_property('imported_object_paths')]

    log('imp1', import_clip('sit_down_chair.fbx', 'SitDownChair'))
    log('imp2', import_clip('open_refrigerator.fbx', 'OpenRefrigerator'))
    log('imp3', import_clip('type_on_keyboard.fbx', 'TypeOnKeyboard'))

    # load clips and verify
    clips = []
    for n in ['SitDownChair', 'OpenRefrigerator', 'TypeOnKeyboard']:
        c = unreal.EditorAssetLibrary.load_asset(CLIP_DIR + '/' + n)
        log('clip_' + n, str(c.get_path_name()) if c else None)
        if c:
            unreal.EditorAssetLibrary.save_loaded_asset(c, False)
            clips.append(c)

    # rebuild retarget assets
    at = unreal.AssetToolsHelpers.get_asset_tools()
    for p in [RETARGET_DIR + '/IKRig_Motifect', RETARGET_DIR + '/IKRig_Remy', RETARGET_DIR + '/RTG_Remy']:
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(p):
                unreal.EditorAssetLibrary.delete_asset(p)
        except Exception:
            pass
    unreal.EditorAssetLibrary.make_directory(RETARGET_DIR)

    src_rig = at.create_asset('IKRig_Motifect', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    sc = unreal.IKRigController.get_controller(src_rig)
    log('src_mesh', bool(sc.set_skeletal_mesh(mesh)))
    sc.set_retarget_root('Hips')
    chains = [('Spine','Spine1','Chest'),('Neck','Neck2','Head'),
              ('LeftArm','LeftShoulder','LeftHand'),('RightArm','RightShoulder','RightHand'),
              ('LeftLeg','LeftLeg','LeftToeBase'),('RightLeg','RightLeg','RightToeBase')]
    for side in ['Left','Right']:
        for f,n in [('Thumb',3),('Index',4),('Middle',4),('Ring',4),('Pinky',4)]:
            chains.append((side+f, side+'Hand'+f+'1', side+'Hand'+f+str(n)))
    for cn,sb,eb in chains:
        log('src_'+cn, str(sc.add_retarget_chain(cn,sb,eb,eb)))
    unreal.EditorAssetLibrary.save_loaded_asset(src_rig, False)

    remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    tgt_rig = at.create_asset('IKRig_Remy', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    tc = unreal.IKRigController.get_controller(tgt_rig)
    log('tgt_mesh', bool(tc.set_skeletal_mesh(remy)))
    tc.set_retarget_root('Hips')
    tchains = [('Spine','Spine','Spine2'),('Neck','Neck','Head'),
               ('LeftArm','LeftShoulder','LeftHand'),('RightArm','RightShoulder','RightHand'),
               ('LeftLeg','LeftUpLeg','LeftToeBase'),('RightLeg','RightUpLeg','RightToeBase')]
    for side in ['Left','Right']:
        for f,n in [('Thumb',3),('Index',4),('Middle',4),('Ring',4),('Pinky',4)]:
            tchains.append((side+f, side+'Hand'+f+'1', side+'Hand'+f+str(n)))
    for cn,sb,eb in tchains:
        log('tgt_'+cn, str(tc.add_retarget_chain(cn,sb,eb,eb)))
    unreal.EditorAssetLibrary.save_loaded_asset(tgt_rig, False)

    rt = at.create_asset('RTG_Remy', RETARGET_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
    rc = unreal.IKRetargeterController.get_controller(rt)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, tgt_rig)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE, mesh)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET, remy)
    for cn,_,_ in chains:
        log('map_'+cn, bool(rc.set_source_chain(cn,cn)))
    unreal.EditorAssetLibrary.save_loaded_asset(rt, False)

    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        clips, mesh, remy, rt, '', '', '', '_Remy', False)
    log('batch_count', len(res))
    log('batch', [str(a.package_name) for a in res])
    for a in res:
        p = str(a.package_name)
        oname = p.split('/')[-1]
        dst = OUT_DIR + '/' + oname
        try:
            unreal.EditorAssetLibrary.make_directory(OUT_DIR)
            if unreal.EditorAssetLibrary.does_asset_exist(dst):
                unreal.EditorAssetLibrary.delete_asset(dst)
            log('move_'+oname, bool(unreal.EditorAssetLibrary.rename_asset(p, dst)))
            obj = unreal.EditorAssetLibrary.load_asset(dst)
            if obj:
                log('saved_'+oname, bool(unreal.EditorAssetLibrary.save_loaded_asset(obj, False)))
        except Exception:
            log('move_'+oname, traceback.format_exc())
except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/pipeline_test4.json','w') as f:
    json.dump(out, f, indent=1)
