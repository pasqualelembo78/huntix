import unreal, json, traceback, os

BASE = '/Game/Animations/_Source/Motifect'
CLIP_DIR = BASE + '/Clips'
SRC_MESH = BASE + '/Source/MotifectBody'
RETARGET_DIR = '/Game/Animations/Retarget'
OUT_ROOT = '/Game/Animations/Retargeted'
out = {'moves': {}, 'saved': {}}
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
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    all_assets = ar.get_assets_by_path(CLIP_DIR, recursive=False)
    by_name = {}
    for a in all_assets:
        try: nm = str(a.get_editor_property('asset_name'))
        except Exception: nm = str(a.asset_name)
        by_name[nm] = a
    log('registry', sorted(by_name.keys()))
    datas = []
    names = []
    for n,cat in CLIPS:
        a = by_name.get(n)
        if a:
            datas.append(a)
            names.append((n,cat))
    log('input_count', len(datas))

    mesh = unreal.EditorAssetLibrary.load_asset(SRC_MESH)
    remy = unreal.EditorAssetLibrary.load_asset('/Game/Huntix/Characters/Remy/Remy.Remy')
    rt = unreal.EditorAssetLibrary.load_asset(RETARGET_DIR + '/RTG_Remy')
    log('loaded', [bool(mesh), bool(remy), bool(rt)])

    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        datas, mesh, remy, rt, '', '', '', '_Remy', False)
    log('result_count', len(res))
    produced = {}
    for a in res:
        try: p = str(a.get_editor_property('package_name'))
        except Exception: p = str(a.package_name)
        produced[p.split('/')[-1]] = p
    log('produced', sorted(produced.keys()))

    for n,cat in names:
        key = n + '_Remy'
        p = produced.get(key)
        if not p:
            out['moves'][n] = 'missing'
            continue
        dst_dir = OUT_ROOT + '/' + cat
        unreal.EditorAssetLibrary.make_directory(dst_dir)
        dst = dst_dir + '/' + n
        try:
            obj = unreal.EditorAssetLibrary.load_asset(p)
            ok_save1 = unreal.EditorAssetLibrary.save_loaded_asset(obj, False) if obj else False
            if unreal.EditorAssetLibrary.does_asset_exist(dst):
                unreal.EditorAssetLibrary.delete_asset(dst)
            ok = unreal.EditorAssetLibrary.rename_asset(p, dst)
            obj2 = unreal.EditorAssetLibrary.load_asset(dst) if ok else None
            ok_save2 = unreal.EditorAssetLibrary.save_loaded_asset(obj2, False) if obj2 else False
            out['saved'][n] = bool(ok_save1) and bool(ok) and bool(ok_save2)
            out['moves'][n] = bool(ok) and bool(obj2)
        except Exception:
            out['moves'][n] = traceback.format_exc()
    # force save the whole retargeted tree
    log('save_dir', bool(unreal.EditorAssetLibrary.save_directory(OUT_ROOT, False, True)))
except Exception:
    log('fatal', traceback.format_exc())

with open('/mnt/huntix/_anim_sources/retarget_full_editor.json','w') as f:
    json.dump(out, f, indent=1)
try:
    unreal.SystemLibrary.quit_editor()
except Exception:
    pass
