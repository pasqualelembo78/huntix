import unreal, json, traceback, os

BASE = '/Game/Animations/_Source/Motifect'
SRC_DIR = "/mnt/huntix/_anim_sources/motifect_extract/Animations"
RETARGET_DIR = '/Game/Animations/Retarget'
CLIP_DIR = BASE + '/Clips'
out = {}

def log(k, v): out[k] = v

try:
    for p in [BASE + '/Motifect_Mesh', BASE + '/Motifect_Skeleton', BASE + '/SitDownChairRemy',
              BASE + '/Clips/SitDownChair', RETARGET_DIR + '/IKRig_Motifect', RETARGET_DIR + '/IKRig_Remy',
              RETARGET_DIR + '/RTG_Remy', BASE + '/Source/MotifectBody', BASE + '/Source/MotifectBody_Skeleton']:
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(p):
                unreal.EditorAssetLibrary.delete_asset(p)
        except Exception:
            pass
    unreal.EditorAssetLibrary.make_directory(BASE + '/Source')
    unreal.EditorAssetLibrary.make_directory(CLIP_DIR)
    unreal.EditorAssetLibrary.make_directory(RETARGET_DIR)

    remy_mesh = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    mesh = unreal.EditorAssetLibrary.duplicate_asset('/Game/Huntix/Characters/Remy/Remy.Remy', BASE + '/RenamedRemy')
    log('dup', bool(mesh))

    mod = unreal.SkeletonModifier()
    log('setmesh', bool(mod.set_skeletal_mesh(mesh)))
    for old, new in [('Spine2','Chest'),('Spine1','Spine2'),('Spine','Spine1'),('Neck','Neck2'),
                     ('HeadTop_End','HeadEnd'),('LeftLeg','LeftShin'),('LeftUpLeg','LeftLeg'),
                     ('RightLeg','RightShin'),('RightUpLeg','RightLeg'),('LeftToe_End','LeftToeEnd'),
                     ('RightToe_End','RightToeEnd')]:
        log('ren_'+old, bool(mod.rename_bone(old, new)))
    n2 = mod.get_bone_transform('Neck2', False)
    log('add_neck1', bool(mod.add_bone('Neck1','Chest',n2)))
    log('parent_neck2', bool(mod.parent_bone('Neck2','Neck1')))
    log('commit', bool(mod.commit_skeleton_to_skeletal_mesh()))

    # export renamed mesh to FBX
    fbx = '/mnt/huntix/_anim_sources/motifect_body.fbx'
    if os.path.exists(fbx): os.remove(fbx)
    task = unreal.AssetExportTask()
    task.set_editor_property('object', mesh)
    task.set_editor_property('filename', fbx)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_identical', True)
    task.set_editor_property('exporter', unreal.SkeletalMeshExporterFBX())
    log('export', bool(unreal.Exporter.run_asset_export_task(task)))
    log('export_size', os.path.getsize(fbx) if os.path.exists(fbx) else -1)

    # re-import as a new mesh that owns a fresh skeleton with the renamed bones
    it = unreal.AssetImportTask()
    it.set_editor_property('filename', fbx)
    it.set_editor_property('destination_path', BASE + '/Source')
    it.set_editor_property('destination_name', 'MotifectBody')
    it.set_editor_property('automated', True)
    it.set_editor_property('replace_existing', True)
    it.set_editor_property('save', True)
    opts = unreal.FbxImportUI()
    opts.set_editor_property('import_mesh', True)
    opts.set_editor_property('import_animations', False)
    opts.set_editor_property('import_as_skeletal', True)
    it.set_editor_property('options', opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([it])
    log('import_mesh', [str(p) for p in it.get_editor_property('imported_object_paths')])

    newmesh = unreal.EditorAssetLibrary.load_asset(BASE + '/Source/MotifectBody')
    log('newmesh', str(newmesh.get_path_name()) if newmesh else None)
    if newmesh:
        m2 = unreal.SkeletonModifier()
        log('newmesh_set', bool(m2.set_skeletal_mesh(newmesh)))
        log('new_bones', [str(b) for b in m2.get_all_bone_names()])
        log('new_skel', str(newmesh.get_editor_property('skeleton').get_path_name()))

        skel = newmesh.get_editor_property('skeleton')
        # import sit clip onto this skeleton
        ct = unreal.AssetImportTask()
        ct.set_editor_property('filename', os.path.join(SRC_DIR, 'sit_down_chair.fbx'))
        ct.set_editor_property('destination_path', CLIP_DIR)
        ct.set_editor_property('destination_name', 'SitDownChair')
        ct.set_editor_property('automated', True)
        ct.set_editor_property('replace_existing', True)
        ct.set_editor_property('save', True)
        co = unreal.FbxImportUI()
        co.set_editor_property('import_mesh', False)
        co.set_editor_property('import_animations', True)
        co.set_editor_property('import_as_skeletal', True)
        co.set_editor_property('skeleton', skel)
        ct.set_editor_property('options', co)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([ct])
        log('clip_import', [str(p) for p in ct.get_editor_property('imported_object_paths')])

        # capture doc for batch op
        log('batch_doc', str(unreal.IKRetargetBatchOperation.duplicate_and_retarget.__doc__))
except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/pipeline_test2.json','w') as f:
    json.dump(out, f, indent=1)
