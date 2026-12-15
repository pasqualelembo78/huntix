import unreal, json, traceback

BASE = '/Game/Animations/_Source/Motifect'
SRC_MESH = BASE + '/Source/MotifectBody'
SRC_SKEL = BASE + '/Source/MotifectBody_Skeleton'
CLIP_DIR = BASE + '/Clips'
RETARGET_DIR = '/Game/Animations/Retarget'
out = {}
def log(k,v): out[k]=v

try:
    remy_mesh = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    src_mesh = unreal.EditorAssetLibrary.load_asset(SRC_MESH)
    log('meshes', [bool(remy_mesh), bool(src_mesh)])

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
    log('src_mesh_set', bool(sc.set_skeletal_mesh(src_mesh)))
    log('src_root', str(sc.set_retarget_root('Hips')))
    for cn, sb, eb in [('Spine','Spine1','Chest'),('Neck','Neck2','Head'),
                       ('LeftArm','LeftShoulder','LeftHand'),('RightArm','RightShoulder','RightHand'),
                       ('LeftLeg','LeftLeg','LeftToeBase'),('RightLeg','RightLeg','RightToeBase')]:
        log('src_' + cn, str(sc.add_retarget_chain(cn, sb, eb, eb)))
    for side in ['Left','Right']:
        for f,n in [('Thumb',3),('Index',4),('Middle',4),('Ring',4),('Pinky',4)]:
            cn = side + f
            log('src_' + cn, str(sc.add_retarget_chain(cn, side+'Hand'+f+'1', side+'Hand'+f+str(n), side+'Hand'+f+str(n))))
    unreal.EditorAssetLibrary.save_loaded_asset(src_rig)

    tgt_rig = at.create_asset('IKRig_Remy', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    tc = unreal.IKRigController.get_controller(tgt_rig)
    log('tgt_mesh_set', bool(tc.set_skeletal_mesh(remy_mesh)))
    log('tgt_root', str(tc.set_retarget_root('Hips')))
    for cn, sb, eb in [('Spine','Spine','Spine2'),('Neck','Neck','Head'),
                       ('LeftArm','LeftShoulder','LeftHand'),('RightArm','RightShoulder','RightHand'),
                       ('LeftLeg','LeftUpLeg','LeftToeBase'),('RightLeg','RightUpLeg','RightToeBase')]:
        log('tgt_' + cn, str(tc.add_retarget_chain(cn, sb, eb, eb)))
    for side in ['Left','Right']:
        for f,n in [('Thumb',3),('Index',4),('Middle',4),('Ring',4),('Pinky',4)]:
            cn = side + f
            log('tgt_' + cn, str(tc.add_retarget_chain(cn, side+'Hand'+f+'1', side+'Hand'+f+str(n), side+'Hand'+f+str(n))))
    unreal.EditorAssetLibrary.save_loaded_asset(tgt_rig)

    rt = at.create_asset('RTG_Remy', RETARGET_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
    rc = unreal.IKRetargeterController.get_controller(rt)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, tgt_rig)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE, src_mesh)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET, remy_mesh)
    for cn in ['Spine','Neck','LeftArm','RightArm','LeftLeg','RightLeg',
               'LeftThumb','LeftIndex','LeftMiddle','LeftRing','LeftPinky',
               'RightThumb','RightIndex','RightMiddle','RightRing','RightPinky']:
        log('map_' + cn, bool(rc.set_source_chain(cn, cn)))
    unreal.EditorAssetLibrary.save_loaded_asset(rt)

    clip = unreal.EditorAssetLibrary.load_asset(CLIP_DIR + '/SitDownChair')
    log('clip', str(clip.get_path_name()) if clip else None)
    # remove previous output
    try:
        prev = CLIP_DIR + '/SitDownChair_Remy'
        if unreal.EditorAssetLibrary.does_asset_exist(prev):
            unreal.EditorAssetLibrary.delete_asset(prev)
    except Exception:
        pass
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        [clip], src_mesh, remy_mesh, rt, '', '', '', '_Remy', False)
    log('batch_count', len(res))
    log('batch', [str(a.package_name) for a in res])
except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/pipeline_test3.json','w') as f:
    json.dump(out, f, indent=1)
