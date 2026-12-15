import unreal, json
res = {}
res['exporters'] = [c for c in dir(unreal) if 'Exporter' in c]
res['has_fbx_exp'] = hasattr(unreal, 'SkeletalMeshExporterFBX')
if hasattr(unreal, 'SkeletalMeshExporterFBX'):
    res['fbx_methods'] = [m for m in dir(unreal.SkeletalMeshExporterFBX) if not m.startswith('_')]
res['asset_export_task'] = hasattr(unreal, 'AssetExportTask')
with open('/mnt/huntix/_anim_sources/probe_out3.json', 'w') as f:
    json.dump(res, f, indent=2)
