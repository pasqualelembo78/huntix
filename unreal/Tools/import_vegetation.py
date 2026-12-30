"""Importa le mesh reali di vegetazione HUNTIX (OBJ -> uasset Unreal).

Sorgente: assets/vegetazione/Huntix_Vegetazione/Meshes/*.obj
Destinazione: /Game/Huntix/Vegetation/Meshes
Materiali: /Game/Huntix/Vegetation/Materials (colori dal file .mtl)

Esecuzione:
  su - unreal -c 'cd /opt/unreal-engine/estrazione && \
    ./Engine/Binaries/Linux/UnrealEditor-Cmd /root/giochi/huntix/unreal/Huntix.uproject \
    -run=pythonscript -script=/root/giochi/huntix/unreal/Tools/import_vegetation.py \
    -unattended -nop4 -nosplash -nullrhi'
"""

import glob
import json
import os
import unreal

SRC_DIR = "/root/giochi/huntix/assets/vegetazione/Huntix_Vegetazione/Meshes"
DEST_MESH = "/Game/Huntix/Vegetation/Meshes"
DEST_MAT = "/Game/Huntix/Vegetation/Materials"
PARENT_MAT = "/Game/Huntix/Materials/M_HuntixFlat"

# Colori lineari dal file Huntix_Vegetation.mtl (Kd), leggermente ravvivati
# per restare leggibili nella luce mobile.
COLORS = {
    "Bark": (0.28, 0.14, 0.07),
    "LeafGreen": (0.16, 0.38, 0.12),
    "PineGreen": (0.08, 0.27, 0.10),
    "OliveGreen": (0.30, 0.38, 0.13),
}


def log(msg):
    unreal.log_warning("HUNTIX-VEG " + msg)


tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

for d in (DEST_MESH, DEST_MAT):
    if not unreal.EditorAssetLibrary.does_directory_exist(d):
        unreal.EditorAssetLibrary.make_directory(d)

# Materiali dedicati, indipendenti dal parametro Color dei MID procedurali.
parent = unreal.load_asset(PARENT_MAT)
if parent is None:
    raise RuntimeError("Materiale padre mancante: " + PARENT_MAT)

mat_map = {}
for slot, (r, g, b) in COLORS.items():
    name = "MI_Veg_" + slot
    path = DEST_MAT + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = tools.create_asset(name, DEST_MAT, unreal.MaterialInstanceConstant, factory)
    mi.set_editor_property("parent", parent)
    mel.set_material_instance_vector_parameter_value(
        mi, "Color", unreal.LinearColor(r, g, b, 1.0))
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    mat_map[slot] = mi
    log("materiale %s = %s (%.2f,%.2f,%.2f)" % (name, path, r, g, b))

# Importazione OBJ. I file sono in METRI con Z verticale.
files = sorted(glob.glob(os.path.join(SRC_DIR, "*.obj")))
log("trovati %d OBJ in %s" % (len(files), SRC_DIR))
if len(files) < 4:
    raise RuntimeError("Attesi almeno 4 OBJ, trovati %d" % len(files))

tasks = []
for f in files:
    name = os.path.splitext(os.path.basename(f))[0]
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", f)
    t.set_editor_property("destination_path", DEST_MESH)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    # Scala metri -> cm. Le opzioni specifiche dell'importatore OBJ/Interchange
    # vengono provate best-effort; il controllo finale e' sui bounds della mesh.
    try:
        opt = unreal.FbxImportUI()
        opt.set_editor_property("import_materials", False)
        opt.set_editor_property("import_textures", False)
        opt.set_editor_property("import_as_skeletal", False)
        sm = opt.get_editor_property("static_mesh_import_data")
        sm.set_editor_property("combine_meshes", True)
        sm.set_editor_property("auto_generate_collision", False)
        sm.set_editor_property("generate_lightmap_u_vs", False)
        sm.set_editor_property("import_uniform_scale", 100.0)
        opt.set_editor_property("static_mesh_import_data", sm)
        t.set_editor_property("options", opt)
    except Exception as e:
        log("opzioni FbxImportUI non applicate: %s" % e)
    tasks.append((name, t))

tools.import_asset_tasks([t for _, t in tasks])
unreal.EditorAssetLibrary.save_directory(DEST_MESH, only_if_is_dirty=False, recursive=True)

report = {"materials": list(mat_map.keys()), "meshes": {}}
for name, _ in tasks:
    path = DEST_MESH + "/" + name
    mesh = unreal.load_asset(path)
    if mesh is None:
        log("ERRORE: mesh NON importata %s" % path)
        report["meshes"][name] = {"ok": False}
        continue
    box = mesh.get_bounds().box_extent
    dims = [round(box.x * 2, 1), round(box.y * 2, 1), round(box.z * 2, 1)]
    slots = []
    for idx, smat in enumerate(mesh.get_editor_property("static_materials")):
        slot_name = str(smat.get_editor_property("material_slot_name"))
        slots.append(slot_name)
        # Il nome dello slot puo' combinare piu' usemtl (es. "Bark_LeafGreen")
        # quando Combine Meshes e' attivo: scegli il primo materiale riconosciuto.
        chosen = None
        for key in mat_map:
            if key.lower() in slot_name.lower():
                chosen = key
                break
        if chosen is None and "leaf" in slot_name.lower():
            chosen = "LeafGreen"
        if chosen is not None:
            mesh.set_material(idx, mat_map[chosen])
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    log("mesh %s: dims=(%.1f,%.1f,%.1f) cm slots=%s" % (name, dims[0], dims[1], dims[2], slots))
    report["meshes"][name] = {
        "ok": True,
        "path": path,
        "dims_cm": dims,
        "slots": slots,
    }

unreal.EditorAssetLibrary.save_directory(DEST_MESH, only_if_is_dirty=False, recursive=True)
with open("/tmp/huntix_vegetation_import_report.json", "w") as f:
    json.dump(report, f, indent=2)
log("DONE -> /tmp/huntix_vegetation_import_report.json")
print("HUNTIX-VEG DONE")
