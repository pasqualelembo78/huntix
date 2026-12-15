import unreal, json
ar=unreal.AssetRegistryHelpers.get_asset_registry()
out={}
for a in ar.get_assets_by_path('/Game/Animations/Retargeted', recursive=True):
 p=str(a.get_editor_property('package_name'))
 o=unreal.EditorAssetLibrary.load_asset(p)
 if not o: continue
 d={}
 for prop in ['bEnableRootMotion','bForceRootLock','bUseNormalizedRootMotionScale','root_motion_root_lock','enable_root_motion']:
  try: d[prop]=str(o.get_editor_property(prop))
  except Exception: pass
 out[p]=d
open('/mnt/huntix/_anim_sources/probe_seq.json','w').write(json.dumps(out,indent=1))
