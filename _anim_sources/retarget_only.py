import unreal, json, traceback, os

BASE = '/Game/Animations/_Source/Motifect'
CLIP_DIR = BASE + '/Clips'
SRC_MESH = BASE + '/Source/MotifectBody'
RETARGET_DIR = '/Game/Animations/Retarget'
OUT_ROOT = '/Game/Animations/Retargeted'
out = {'moves': {}}
def log(k,v): out[k]=v

CLIPS = [
    ('SitDownChair','Sitting'),('SitIdleUpright','Sitting'),('SitIdleSlouched','Sitting'),('StandUpFromChair','Sitting'),
    ('LieDownOnBed','Bed'),('GetUpFromBed','Bed'),('GetUpFromFloor','Bed'),
    ('OpenRefrigerator','Kitchen'),('PullOpenDrawer','Kitchen'),('PushOpenDoor','Doors'),('KnockOnDoor','Doors'),
    ('EatWithFork','Kitchen'),('DrinkFromCup','Kitchen'),('WashHands','Kitchen'),
    ('TypeOnKeyboard','Computer'),('CheckPhoneStanding','Phone'),('TakePhotoWithPhone','Phone'),
    ('BrushTeeth','Hygiene'),('CombHair','Hygiene'),('TieShoelaces','Hygiene'),
    ('PickUpObjectFloor','Objects'),('PickUpObjectTable','Objects'),('PutDownObjectTable','Objects'),
    ('CarryBoxTwoHands','Objects'),('CarryGroceryBags','Objects'),
    ('WaveHello','Emotes'),('YawnAndStretch','Emotes'),('StretchMorning','Emotes'),('SweepFloor','Emotes'),
    ('ClimbStairsUp','Locomotion'),('ClimbStairsDown','Locomotion'),
]
try:
    mesh = unreal.EditorAssetLibrary.load_asset(SRC_MESH)
    remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    rt = unreal.EditorAssetLibrary.load_asset(RETARGET_DIR + '/RTG_Remy')
    log('loaded', [bool(mesh), bool(remy), bool(rt)])

    datas = []
    names = []
    for n,cat in CLIPS:
        p = CLIP_DIR + '/' + n
        d = unreal.EditorAssetLibrary.find_asset_data(p)
        # check valid
        try:
            valid = d.is_valid()
        except Exception:
            valid = True
        log('data_'+n, str(d.get_editor_property('package_name')) if valid else 'invalid')
        if valid:
            datas.append(d)
            names.append((n,cat))
    log('data_count', len(datas))

    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        datas, mesh, remy, rt, '', '', '', '_Remy', False)
    log('batch_count', len(res))
    produced = {}
    for a in res:
        try:
            p = str(a.get_editor_property('package_name'))
        except Exception:
            p = str(a.package_name)
        produced[p.split('/')[-1]] = p
    log('produced', sorted(produced.keys()))

    for n,cat in names:
        srcname = n + '_Remy'
        p = produced.get(srcname)
        if not p:
            out['moves'][n] = 'missing'
            continue
        dst_dir = OUT_ROOT + '/' + cat
        unreal.EditorAssetLibrary.make_directory(dst_dir)
        dst = dst_dir + '/' + n
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(dst):
                unreal.EditorAssetLibrary.delete_asset(dst)
            ok = unreal.EditorAssetLibrary.rename_asset(p, dst)
            obj = unreal.EditorAssetLibrary.load_asset(dst) if ok else None
            if obj:
                unreal.EditorAssetLibrary.save_loaded_asset(obj, False)
            out['moves'][n] = bool(ok) and bool(obj)
        except Exception:
            out['moves'][n] = traceback.format_exc()
except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/retarget_only.json','w') as f:
    json.dump(out, f, indent=1)
