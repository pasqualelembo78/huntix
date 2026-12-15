import unreal, json, traceback
out={}
def log(k,v): out[k]=v
try:
    mesh = unreal.EditorAssetLibrary.load_asset('/Game/Animations/_Source/Motifect/Source/MotifectBody')
    log('mesh', bool(mesh))
    if mesh:
        s = mesh.get_editor_property('skeleton')
        log('mesh_skel', s.get_path_name() if s else None)
    src_rig = unreal.EditorAssetLibrary.load_asset('/Game/Animations/Retarget/IKRig_Motifect')
    tgt_rig = unreal.EditorAssetLibrary.load_asset('/Game/Animations/Retarget/IKRig_Remy')
    rt = unreal.EditorAssetLibrary.load_asset('/Game/Animations/Retarget/RTG_Remy')
    log('rigs', [bool(src_rig), bool(tgt_rig), bool(rt)])
    if src_rig:
        sc = unreal.IKRigController.get_controller(src_rig)
        m = sc.get_skeletal_mesh()
        log('src_rig_mesh', m.get_path_name() if m else None)
    if tgt_rig:
        tc = unreal.IKRigController.get_controller(tgt_rig)
        m = tc.get_skeletal_mesh()
        log('tgt_rig_mesh', m.get_path_name() if m else None)
    if rt:
        rc = unreal.IKRetargeterController.get_controller(rt)
        for side in [unreal.RetargetSourceOrTarget.SOURCE, unreal.RetargetSourceOrTarget.TARGET]:
            r = rc.get_ik_rig(side)
            m = rc.get_preview_mesh(side)
            log('rt_'+str(side), (r.get_path_name() if r else None, m.get_path_name() if m else None))
except Exception:
    log('fatal', traceback.format_exc())
with open('/mnt/huntix/_anim_sources/probe_rt.json','w') as f: json.dump(out,f,indent=1)
