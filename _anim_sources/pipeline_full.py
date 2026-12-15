import unreal, json, traceback, os

BASE = '/Game/Animations/_Source/Motifect'
SRC_MESH = BASE + '/Source/MotifectBody'
SRC_SKEL = BASE + '/Source/MotifectBody_Skeleton'
CLIP_DIR = BASE + '/Clips'
RETARGET_DIR = '/Game/Animations/Retarget'
OUT_ROOT = '/Game/Animations/Retargeted'
SRC_ANIMS = '/mnt/huntix/_anim_sources/motifect_extract/Animations'
BODY_FBX = '/mnt/huntix/_anim_sources/motifect_body.fbx'
out = {'clips': {}, 'moves': {}}
def log(k,v): out[k]=v

def disk_path(pkg):
    return pkg.replace('/Game/', '/mnt/huntix/unreal/Content/') + '.uasset'

# source clip -> (asset name, category)
CLIPS = [
    ('sit_down_chair.fbx', 'SitDownChair', 'Sitting'),
    ('sit_idle_upright.fbx', 'SitIdleUpright', 'Sitting'),
    ('sit_idle_slouched.fbx', 'SitIdleSlouched', 'Sitting'),
    ('stand_up_from_chair.fbx', 'StandUpFromChair', 'Sitting'),
    ('lie_down_on_bed.fbx', 'LieDownOnBed', 'Bed'),
    ('get_up_from_bed.fbx', 'GetUpFromBed', 'Bed'),
    ('get_up_from_floor.fbx', 'GetUpFromFloor', 'Bed'),
    ('open_refrigerator.fbx', 'OpenRefrigerator', 'Kitchen'),
    ('pull_open_drawer.fbx', 'PullOpenDrawer', 'Kitchen'),
    ('push_open_door.fbx', 'PushOpenDoor', 'Doors'),
    ('knock_on_door.fbx', 'KnockOnDoor', 'Doors'),
    ('eat_with_fork.fbx', 'EatWithFork', 'Kitchen'),
    ('drink_from_cup.fbx', 'DrinkFromCup', 'Kitchen'),
    ('wash_hands.fbx', 'WashHands', 'Kitchen'),
    ('type_on_keyboard.fbx', 'TypeOnKeyboard', 'Computer'),
    ('check_phone_standing.fbx', 'CheckPhoneStanding', 'Phone'),
    ('take_photo_with_phone.fbx', 'TakePhotoWithPhone', 'Phone'),
    ('brush_teeth.fbx', 'BrushTeeth', 'Hygiene'),
    ('comb_hair.fbx', 'CombHair', 'Hygiene'),
    ('tie_shoelaces.fbx', 'TieShoelaces', 'Hygiene'),
    ('pick_up_object_floor.fbx', 'PickUpObjectFloor', 'Objects'),
    ('pick_up_object_table.fbx', 'PickUpObjectTable', 'Objects'),
    ('put_down_object_table.fbx', 'PutDownObjectTable', 'Objects'),
    ('carry_box_two_hands.fbx', 'CarryBoxTwoHands', 'Objects'),
    ('carry_grocery_bags.fbx', 'CarryGroceryBags', 'Objects'),
    ('wave_hello.fbx', 'WaveHello', 'Emotes'),
    ('yawn_and_stretch.fbx', 'YawnAndStretch', 'Emotes'),
    ('stretch_morning.fbx', 'StretchMorning', 'Emotes'),
    ('sweep_floor.fbx', 'SweepFloor', 'Emotes'),
    ('climb_stairs_up.fbx', 'ClimbStairsUp', 'Locomotion'),
    ('climb_stairs_down.fbx', 'ClimbStairsDown', 'Locomotion'),
]

try:
    # 1. clean previous source and clips and retarget assets
    for p in [SRC_MESH, CLIP_DIR + '/x', RETARGET_DIR + '/IKRig_Motifect',
              RETARGET_DIR + '/IKRig_Remy', RETARGET_DIR + '/RTG_Remy']:
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(p):
                unreal.EditorAssetLibrary.delete_asset(p)
        except Exception:
            pass
    for f in [disk_path(SRC_MESH), disk_path(SRC_SKEL)]:
        if os.path.exists(f):
            os.remove(f)
    if os.path.isdir('/mnt/huntix/unreal/Content/Animations/_Source/Motifect/Clips'):
        for fn in os.listdir('/mnt/huntix/unreal/Content/Animations/_Source/Motifect/Clips'):
            os.remove('/mnt/huntix/unreal/Content/Animations/_Source/Motifect/Clips/' + fn)
    for d in [BASE + '/Source', CLIP_DIR, RETARGET_DIR, OUT_ROOT]:
        unreal.EditorAssetLibrary.make_directory(d)

    # 2. import renamed-body FBX; creates SkeletalMesh + Skeleton
    it = unreal.AssetImportTask()
    it.set_editor_property('filename', BODY_FBX)
    it.set_editor_property('destination_path', BASE + '/Source')
    it.set_editor_property('destination_name', 'MotifectBody')
    it.set_editor_property('automated', True)
    it.set_editor_property('replace_existing', True)
    it.set_editor_property('save', True)
    o = unreal.FbxImportUI()
    o.set_editor_property('import_mesh', True)
    o.set_editor_property('import_animations', False)
    o.set_editor_property('import_as_skeletal', True)
    it.set_editor_property('options', o)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([it])
    mesh = unreal.EditorAssetLibrary.load_asset(SRC_MESH)
    log('mesh', str(mesh.get_path_name()) if mesh else None)
    skel = mesh.get_editor_property('skeleton') if mesh else None
    log('skel', str(skel.get_path_name()) if skel else None)
    # IMPORTANT: persist the implicit skeleton asset
    if skel:
        log('skel_save', bool(unreal.EditorAssetLibrary.save_loaded_asset(skel, False)))
    if mesh:
        log('mesh_save', bool(unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)))
    log('skel_exists', unreal.EditorAssetLibrary.does_asset_exist(SRC_SKEL))
    log('skel_file', os.path.exists(disk_path(SRC_SKEL)))

    # 3. import all clips onto that skeleton
    def import_clip(fbx, name):
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(SRC_ANIMS, fbx))
        t.set_editor_property('destination_path', CLIP_DIR)
        t.set_editor_property('destination_name', name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        oo = unreal.FbxImportUI()
        oo.set_editor_property('import_mesh', False)
        oo.set_editor_property('import_animations', True)
        oo.set_editor_property('import_as_skeletal', True)
        oo.set_editor_property('skeleton', skel)
        t.set_editor_property('options', oo)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        return [str(x) for x in t.get_editor_property('imported_object_paths')]

    loaded = []
    for fbx, name, cat in CLIPS:
        r = import_clip(fbx, name)
        c = unreal.EditorAssetLibrary.load_asset(CLIP_DIR + '/' + name)
        if c:
            unreal.EditorAssetLibrary.save_loaded_asset(c, False)
            loaded.append((c, name, cat))
        out['clips'][name] = {'import': r, 'loaded': bool(c)}
    log('loaded_count', len(loaded))

    # 4. IK Rig sources/targets + retargeter
    at = unreal.AssetToolsHelpers.get_asset_tools()
    src_rig = at.create_asset('IKRig_Motifect', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    sc = unreal.IKRigController.get_controller(src_rig)
    log('src_mesh_set', bool(sc.set_skeletal_mesh(mesh)))
    sc.set_retarget_root('Hips')
    base_chains = [('Spine','Spine1','Chest'),('Neck','Neck2','Head'),
                   ('LeftArm','LeftShoulder','LeftHand'),('RightArm','RightShoulder','RightHand'),
                   ('LeftLeg','LeftLeg','LeftToeBase'),('RightLeg','RightLeg','RightToeBase')]
    finger_chains = []
    for side in ['Left','Right']:
        for f,n in [('Thumb',3),('Index',4),('Middle',4),('Ring',4),('Pinky',4)]:
            finger_chains.append((side+f, side+'Hand'+f+'1', side+'Hand'+f+str(n)))
    for cn,sb,eb in base_chains + finger_chains:
        sc.add_retarget_chain(cn,sb,eb,eb)
    unreal.EditorAssetLibrary.save_loaded_asset(src_rig, False)

    remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    tgt_rig = at.create_asset('IKRig_Remy', RETARGET_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    tc = unreal.IKRigController.get_controller(tgt_rig)
    log('tgt_mesh_set', bool(tc.set_skeletal_mesh(remy)))
    tc.set_retarget_root('Hips')
    t_base = [('Spine','Spine','Spine2'),('Neck','Neck','Head'),
              ('LeftArm','LeftShoulder','LeftHand'),('RightArm','RightShoulder','RightHand'),
              ('LeftLeg','LeftUpLeg','LeftToeBase'),('RightLeg','RightUpLeg','RightToeBase')]
    t_finger = []
    for side in ['Left','Right']:
        for f,n in [('Thumb',3),('Index',4),('Middle',4),('Ring',4),('Pinky',4)]:
            t_finger.append((side+f, side+'Hand'+f+'1', side+'Hand'+f+str(n)))
    for cn,sb,eb in t_base + t_finger:
        tc.add_retarget_chain(cn,sb,eb,eb)
    unreal.EditorAssetLibrary.save_loaded_asset(tgt_rig, False)

    rt = at.create_asset('RTG_Remy', RETARGET_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
    rc = unreal.IKRetargeterController.get_controller(rt)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, tgt_rig)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE, mesh)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET, remy)
    for cn,_,_ in base_chains + finger_chains:
        rc.set_source_chain(cn,cn)
    unreal.EditorAssetLibrary.save_loaded_asset(rt, False)
    log('retargeter_ready', True)

    # 5. batch retarget all clips
    assets = [c for c,_,_ in loaded]
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        assets, mesh, remy, rt, '', '', '', '_Remy', False)
    log('batch_count', len(res))
    produced = {}
    for a in res:
        p = str(a.package_name)
        produced[p.split('/')[-1]] = p
    log('produced', sorted(produced.keys()))

    # 6. move to categorized final folders with clean names
    for c, name, cat in loaded:
        srcname = name + '_Remy'
        p = produced.get(srcname)
        if not p:
            out['moves'][name] = 'missing'
            continue
        dst_dir = OUT_ROOT + '/' + cat
        unreal.EditorAssetLibrary.make_directory(dst_dir)
        dst = dst_dir + '/' + name
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(dst):
                unreal.EditorAssetLibrary.delete_asset(dst)
            ok = unreal.EditorAssetLibrary.rename_asset(p, dst)
            obj = unreal.EditorAssetLibrary.load_asset(dst) if ok else None
            if obj:
                unreal.EditorAssetLibrary.save_loaded_asset(obj, False)
            out['moves'][name] = bool(ok) and bool(obj)
        except Exception:
            out['moves'][name] = traceback.format_exc()
except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/pipeline_full.json','w') as f:
    json.dump(out, f, indent=1)
