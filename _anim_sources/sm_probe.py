import unreal, json
res = {}
res['has_modifier'] = hasattr(unreal, 'SkeletonModifier')
if hasattr(unreal, 'SkeletonModifier'):
    res['methods'] = [m for m in dir(unreal.SkeletonModifier) if not m.startswith('_')]
print('SM', json.dumps(res))
