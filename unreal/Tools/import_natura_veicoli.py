"""Importa il pacchetto natura+veicoli in Unreal Engine 5."""
import glob, json, os
import unreal

SRC = '/root/giochi/huntix/_anim_sources/Huntix_Natura_Veicoli'
MESHES = SRC + '/Meshes'
DEST_MESHES = '/Game/Huntix/Vegetation/Meshes/Natura'
DEST_CARS = '/Game/Huntix/Vehicles/Meshes'
DEST_MATS = '/Game/Huntix/Vegetation/Materials/Natura'
DEST_SKY = '/Game/Huntix/Environment/Textures'
PARENT_MAT = '/Game/Huntix/Materials/M_HuntixFlat'

COLORS = {
    'leaf': (0.12, 0.42, 0.10), 'leaf_light': (0.28, 0.62, 0.16),
    'grass': (0.20, 0.48, 0.10), 'flower': (0.95, 0.72, 0.18),
    'petal': (0.95, 0.25, 0.42), 'wood': (0.30, 0.16, 0.07),
    'soil': (0.30, 0.24, 0.13), 'rock': (0.38, 0.40, 0.38),
    'red': (0.72, 0.06, 0.04), 'blue': (0.05, 0.22, 0.65),
    'white': (0.82, 0.82, 0.76), 'black': (0.025, 0.03, 0.035),
    'glass': (0.12, 0.28, 0.34), 'yellow': (0.92, 0.68, 0.05),
    'bug': (0.12, 0.12, 0.08),
}

def log(msg): unreal.log_warning('HUNTIX-NATURA ' + msg)

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
for d in (DEST_MESHES, DEST_CARS, DEST_MATS, DEST_SKY):
    if not unreal.EditorAssetLibrary.does_directory_exist(d):
        unreal.EditorAssetLibrary.make_directory(d)

parent = unreal.load_asset(PARENT_MAT)
if parent is None:
    raise RuntimeError('Materiale padre mancante: ' + PARENT_MAT)

mat_map = {}
for slot, (r,g,b) in COLORS.items():
    name = 'MI_Huntix_' + slot
    path = DEST_MATS + '/' + name
    mi = unreal.load_asset(path)
    if mi is None:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = tools.create_asset(name, DEST_MATS, unreal.MaterialInstanceConstant, factory)
    mi.set_editor_property('parent', parent)
    mel.set_material_instance_vector_parameter_value(mi, 'Color', unreal.LinearColor(r,g,b,1.0))
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    mat_map[slot] = mi

files = sorted(glob.glob(MESHES + '/*.obj'))
if len(files) < 25:
    raise RuntimeError('Pacchetto incompleto: %d OBJ trovati' % len(files))

tasks = []
for f in files:
    name = os.path.splitext(os.path.basename(f))[0]
    dest = DEST_CARS if name.startswith('Huntix_Car') or name.startswith('Huntix_Utility') else DEST_MESHES
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', f)
    t.set_editor_property('destination_path', dest)
    t.set_editor_property('destination_name', name)
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('save', True)
    try:
        opt = unreal.FbxImportUI()
        opt.set_editor_property('import_materials', False)
        opt.set_editor_property('import_textures', False)
        opt.set_editor_property('import_as_skeletal', False)
        sm = opt.get_editor_property('static_mesh_import_data')
        sm.set_editor_property('combine_meshes', True)
        sm.set_editor_property('auto_generate_collision', False)
        sm.set_editor_property('generate_lightmap_u_vs', False)
        sm.set_editor_property('import_uniform_scale', 100.0)
        opt.set_editor_property('static_mesh_import_data', sm)
        t.set_editor_property('options', opt)
    except Exception as e:
        log('opzioni FbxImportUI non applicate a %s: %s' % (name, e))
    tasks.append((name,dest,t))

tools.import_asset_tasks([t for _,_,t in tasks])

report = {'meshes': {}, 'cars': [], 'sky': None}
for name,dest,_ in tasks:
    path = dest + '/' + name
    mesh = unreal.load_asset(path)
    if mesh is None:
        report['meshes'][name] = {'ok': False, 'path': path}
        continue
    box = mesh.get_bounds()
    extent = box.box_extent
    origin = box.origin
    dims = [round(extent.x*2,1), round(extent.y*2,1), round(extent.z*2,1)]
    slots = []
    for idx, smat in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(smat.get_editor_property('material_slot_name'))
        slots.append(slot_name)
        chosen = None
        low = slot_name.lower()
        for key in mat_map:
            if key.lower() in low:
                chosen = key; break
        if chosen is not None:
            mesh.set_material(idx, mat_map[chosen])
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    entry = {'ok': True, 'path': path, 'dims_cm': dims,
             'minZ_cm': round(origin.z-extent.z,1), 'slots': slots}
    report['meshes'][name] = entry
    if name.startswith(('Huntix_Car','Huntix_Utility')):
        report['cars'].append(name)

# Import panorama cielo 2K come Texture2D.
sky_file = SRC + '/Textures/Huntix_Sky_Day_2K.jpg'
task = unreal.AssetImportTask()
task.set_editor_property('filename', sky_file)
task.set_editor_property('destination_path', DEST_SKY)
task.set_editor_property('destination_name', 'T_Huntix_Sky_Day_2K')
task.set_editor_property('automated', True)
task.set_editor_property('replace_existing', True)
task.set_editor_property('save', True)
tools.import_asset_tasks([task])
sky_path = DEST_SKY + '/T_Huntix_Sky_Day_2K'
sky = unreal.load_asset(sky_path)
report['sky'] = {'ok': sky is not None, 'path': sky_path}

for d in (DEST_MESHES, DEST_CARS, DEST_MATS, DEST_SKY):
    unreal.EditorAssetLibrary.save_directory(d, only_if_is_dirty=False, recursive=True)

report_path = '/tmp/huntix_natura_veicoli_import_report.json'
with open(report_path,'w') as f: json.dump(report,f,indent=2)
log('DONE report=%s OBJ=%d auto=%d' % (report_path,len(files),len(report['cars'])))
print('HUNTIX-NATURA DONE')
