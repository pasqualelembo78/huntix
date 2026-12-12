import unreal, glob, os, json

SRC = '/root/giochi/huntix/assets/house-interiors/cozy_home_fbx'
DEST = '/Game/CozyHome/Meshes'

unreal.log('HUNTIX-COZY-IMPORT start: ' + SRC)
files = sorted(glob.glob(os.path.join(SRC, '*.fbx')))
unreal.log('HUNTIX-COZY-IMPORT found %d fbx' % len(files))

# Ricostruzione pulita: elimina gli asset di un'import precedente.
if unreal.EditorAssetLibrary.does_directory_exist(DEST):
    unreal.EditorAssetLibrary.delete_directory(DEST)
    unreal.log('HUNTIX-COZY-IMPORT cartella precedente eliminata')


def make_task(f):
    name = os.path.splitext(os.path.basename(f))[0]
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', f)
    t.set_editor_property('destination_path', DEST)
    t.set_editor_property('destination_name', name)
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('save', True)
    opt = unreal.FbxImportUI()
    opt.set_editor_property('import_materials', True)
    opt.set_editor_property('import_textures', False)
    opt.set_editor_property('import_animations', False)
    sm = unreal.FbxStaticMeshImportData()
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('auto_generate_collision', True)
    sm.set_editor_property('generate_lightmap_u_vs', True)
    # I GLB sono in metri: Unreal lavora in centimetri.
    sm.set_editor_property('import_uniform_scale', 100.0)
    opt.set_editor_property('static_mesh_import_data', sm)
    t.set_editor_property('options', opt)
    return t, name


tasks = [make_task(f) for f in files]
unreal.log('HUNTIX-COZY-IMPORT importing %d meshes' % len(tasks))
ok = 0
failed = 0
tools = unreal.AssetToolsHelpers.get_asset_tools()
BATCH = 8
for i in range(0, len(tasks), BATCH):
    chunk = [t for t, _ in tasks[i:i + BATCH]]
    try:
        tools.import_asset_tasks(chunk)
        ok += len(chunk)
    except Exception as e:
        failed += len(chunk)
        unreal.log_error('HUNTIX-COZY-IMPORT batch @%d fail: %s' % (i, e))
unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=False, recursive=True)
unreal.log('HUNTIX-COZY-IMPORT imported %d/%d (batch falliti=%d)' % (ok, len(tasks), failed))

# Se l'opzione combine non e' stata applicata, Unreal nomina la mesh
# "<Nome>_<Nome>1": la rinominiamo nel nome pulito del modello.
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous([DEST], force_rescan=True)
renamed = 0
for name in [n for _, n in tasks]:
    doubled = DEST + '/' + name + '_' + name + '1'
    if unreal.EditorAssetLibrary.does_asset_exist(doubled):
        target = DEST + '/' + name
        if not unreal.EditorAssetLibrary.does_asset_exist(target):
            unreal.EditorAssetLibrary.rename_asset(doubled, target)
            renamed += 1
unreal.log('HUNTIX-COZY-IMPORT rinominati %d mesh' % renamed)
unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=False, recursive=True)

meshes = [a for a in unreal.EditorAssetLibrary.list_assets(DEST, recursive=False, include_folder=False)]
unreal.log('HUNTIX-COZY-IMPORT asset finali: %d' % len(meshes))
for probe in ('Wall_Straight_2m', 'Floor_Wood_2m', 'Wall_Door_2m', 'Stair_Flight', 'Sofa_Three_Seat', 'Double_Bed'):
    m = unreal.load_asset(DEST + '/' + probe)
    if m:
        box = m.get_bounds().box_extent
        unreal.log('HUNTIX-COZY-IMPORT bounds %s = (%.1f, %.1f, %.1f) cm'
                   % (probe, box.x * 2, box.y * 2, box.z * 2))
    else:
        unreal.log_error('HUNTIX-COZY-IMPORT bounds %s = NON TROVATO' % probe)
print('HUNTIX-COZY-IMPORT DONE')
