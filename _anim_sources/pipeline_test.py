import unreal, json, traceback, os

SRC_DIR = "/mnt/huntix/_anim_sources/motifect_extract/Animations"
BASE = "/Game/Animations/_Source/Motifect"
RETARGET_DIR = "/Game/Animations/Retarget"
CLIP_DIR = BASE + "/Clips"
out = {}

def log(k, v):
    out[k] = v

try:
    # cleanup previous test assets
    for p in [BASE + "/Motifect_Mesh", BASE + "/Motifect_Skeleton",
              BASE + "/SitDownChairRemy", BASE + "/SitDownChair", CLIP_DIR + "/SitDownChair"]:
        if unreal.EditorAssetLibrary.does_asset_exist(p):
            unreal.EditorAssetLibrary.delete_asset(p)
    unreal.EditorAssetLibrary.make_directory(BASE)
    unreal.EditorAssetLibrary.make_directory(RETARGET_DIR)
    unreal.EditorAssetLibrary.make_directory(CLIP_DIR)

    remy_mesh = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    remy_skel = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy_Skeleton.Remy_Skeleton')
    log('remy_loaded', [bool(remy_mesh), bool(remy_skel)])

    skel = unreal.EditorAssetLibrary.duplicate_asset('/Game/Huntix/Characters/Remy/Remy_Skeleton.Remy_Skeleton', BASE + '/Motifect_Skeleton')
    mesh = unreal.EditorAssetLibrary.duplicate_asset('/Game/Huntix/Characters/Remy/Remy.Remy', BASE + '/Motifect_Mesh')
    log('duplicated', [bool(skel), bool(mesh)])
    log('skel_path', skel.get_path_name() if skel else None)
    log('mesh_path', mesh.get_path_name() if mesh else None)

    # point the duplicated mesh to the duplicated skeleton
    try:
        mesh.set_skeleton(skel)
        log('set_skeleton', 'ok')
    except Exception as e:
        log('set_skeleton', 'EXC ' + str(e))

    mod = unreal.SkeletonModifier()
    ok = mod.set_skeletal_mesh(mesh)
    log('modifier_set_mesh', bool(ok))
    log('bones_before', [str(b) for b in mod.get_all_bone_names()])

    # rename to the Motifect/Mixamo-like hierarchy
    rename_pairs = [
        ('Spine2', 'Chest'),
        ('Spine1', 'Spine2'),
        ('Spine', 'Spine1'),
        ('Neck', 'Neck2'),
        ('HeadTop_End', 'HeadEnd'),
        ('LeftLeg', 'LeftShin'),
        ('LeftUpLeg', 'LeftLeg'),
        ('RightLeg', 'RightShin'),
        ('RightUpLeg', 'RightLeg'),
        ('LeftToe_End', 'LeftToeEnd'),
        ('RightToe_End', 'RightToeEnd'),
    ]
    for old, new in rename_pairs:
        r = mod.rename_bone(old, new)
        log('rename_' + old, bool(r))

    neck2_local = mod.get_bone_transform('Neck2', False)
    log('neck2_local', str(neck2_local))
    log('neck1_add', bool(mod.add_bone('Neck1', 'Chest', neck2_local)))
    log('neck2_reparent', bool(mod.parent_bone('Neck2', 'Neck1')))
    log('commit', bool(mod.commit_skeleton_to_skeletal_mesh()))
    log('bones_after', [str(b) for b in mod.get_all_bone_names()])

    unreal.EditorAssetLibrary.save_loaded_asset(skel)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    log('saved', True)

    # import one animation onto the source skeleton
    def import_clip(fname, dest_name):
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', os.path.join(SRC_DIR, fname))
        task.set_editor_property('destination_path', CLIP_DIR)
        task.set_editor_property('destination_name', dest_name)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('save', True)
        opts = unreal.FbxImportUI()
        opts.set_editor_property('import_mesh', False)
        opts.set_editor_property('import_animations', True)
        opts.set_editor_property('import_as_skeletal', True)
        opts.set_editor_property('skeleton', skel)
        task.set_editor_property('options', opts)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        paths = []
        for p in task.get_editor_property('imported_object_paths'):
            paths.append(p if isinstance(p, str) else p.get_path_name())
        return paths

    log('import_sit', import_clip('sit_down_chair.fbx', 'SitDownChair'))
    clip_path = CLIP_DIR + '/SitDownChair'
    log('clip_exists', unreal.EditorAssetLibrary.does_asset_exist(clip_path))

    # create IK Rig source
    at = unreal.AssetToolsHelpers.get_asset_tools()
    try:
        src_rig = at.create_asset('IKRig_Motifect', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
        log('src_rig_created', bool(src_rig))
        sc = unreal.IKRigController.get_controller(src_rig)
        log('src_rig_setmesh', bool(sc.set_skeletal_mesh(mesh)))
        log('src_rig_root', str(sc.set_retarget_root('Hips')))
        chains = [
            ('Spine', 'Spine1', 'Chest'),
            ('Neck', 'Neck2', 'Head'),
            ('LeftArm', 'LeftShoulder', 'LeftHand'),
            ('RightArm', 'RightShoulder', 'RightHand'),
            ('LeftLeg', 'LeftLeg', 'LeftToeBase'),
            ('RightLeg', 'RightLeg', 'RightToeBase'),
        ]
        for cn, sb, eb in chains:
            r = sc.add_retarget_chain(cn, sb, eb, eb)
            log('src_chain_' + cn, str(r))
        for side in ['Left', 'Right']:
            for finger, n in [('Thumb', 3), ('Index', 4), ('Middle', 4), ('Ring', 4), ('Pinky', 4)]:
                cn = side + finger
                sb = side + 'Hand' + finger + '1'
                eb = side + 'Hand' + finger + str(n)
                r = sc.add_retarget_chain(cn, sb, eb, eb)
                log('src_chain_' + cn, str(r))
        unreal.EditorAssetLibrary.save_loaded_asset(src_rig)
    except Exception as e:
        log('src_rig_EXC', traceback.format_exc())

    # create IK Rig target
    try:
        tgt_rig = at.create_asset('IKRig_Remy', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
        log('tgt_rig_created', bool(tgt_rig))
        tc = unreal.IKRigController.get_controller(tgt_rig)
        log('tgt_rig_setmesh', bool(tc.set_skeletal_mesh(remy_mesh)))
        log('tgt_rig_root', str(tc.set_retarget_root('Hips')))
        tchains = [
            ('Spine', 'Spine', 'Spine2'),
            ('Neck', 'Neck', 'Head'),
            ('LeftArm', 'LeftShoulder', 'LeftHand'),
            ('RightArm', 'RightShoulder', 'RightHand'),
            ('LeftLeg', 'LeftUpLeg', 'LeftToeBase'),
            ('RightLeg', 'RightUpLeg', 'RightToeBase'),
        ]
        for cn, sb, eb in tchains:
            r = tc.add_retarget_chain(cn, sb, eb, eb)
            log('tgt_chain_' + cn, str(r))
        for side in ['Left', 'Right']:
            for finger, n in [('Thumb', 3), ('Index', 4), ('Middle', 4), ('Ring', 4), ('Pinky', 4)]:
                cn = side + finger
                sb = side + 'Hand' + finger + '1'
                eb = side + 'Hand' + finger + str(n)
                r = tc.add_retarget_chain(cn, sb, eb, eb)
                log('tgt_chain_' + cn, str(r))
        unreal.EditorAssetLibrary.save_loaded_asset(tgt_rig)
    except Exception as e:
        log('tgt_rig_EXC', traceback.format_exc())

    # create retargeter
    try:
        rt = at.create_asset('RTG_Remy', RETARGET_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
        log('retargeter_created', bool(rt))
        rc = unreal.IKRetargeterController.get_controller(rt)
        rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
        rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, tgt_rig)
        rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE, mesh)
        rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET, remy_mesh)
        for cn in ['Spine', 'Neck', 'LeftArm', 'RightArm', 'LeftLeg', 'RightLeg',
                   'LeftThumb', 'LeftIndex', 'LeftMiddle', 'LeftRing', 'LeftPinky',
                   'RightThumb', 'RightIndex', 'RightMiddle', 'RightRing', 'RightPinky']:
            r = rc.set_source_chain(cn, cn)
            log('map_' + cn, bool(r))
        unreal.EditorAssetLibrary.save_loaded_asset(rt)
    except Exception as e:
        log('retargeter_EXC', traceback.format_exc())

    # batch retarget the one clip
    try:
        assets = [unreal.EditorAssetLibrary.load_asset(clip_path)]
        res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
            assets, mesh, remy_mesh, rt,
            search='', replace='', prefix='', suffix='_Remy', b_include_referenced_assets=False)
        log('batch_count', len(res))
        log('batch', [str(a.package_name) for a in res])
    except Exception as e:
        log('batch_EXC', traceback.format_exc())

except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/pipeline_test.json', 'w') as f:
    json.dump(out, f, indent=1)
