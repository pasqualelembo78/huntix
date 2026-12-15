import unreal, json
res = {}
res['has_modifier'] = hasattr(unreal, 'SkeletonModifier')
if hasattr(unreal, 'SkeletonModifier'):
    res['methods'] = [m for m in dir(unreal.SkeletonModifier) if not m.startswith('_')]
res['has_ik_rig_ctrl'] = hasattr(unreal, 'IKRigController')
res['has_retargeter_ctrl'] = hasattr(unreal, 'IKRetargeterController')
res['has_batch'] = hasattr(unreal, 'IKRetargetBatchOperation')
with open('/mnt/huntix/_anim_sources/probe_out.json', 'w') as f:
    json.dump(res, f, indent=2)
