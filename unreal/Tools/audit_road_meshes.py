# HUNTIX - audit delle Static Mesh stradali DowntownKit (Unreal 5.4)
# Eseguire dall'Editor Unreal con PythonScriptPlugin abilitato:
#   py "Tools/audit_road_meshes.py"
#
# Il report viene scritto in:
#   unreal/Saved/RoadMeshAudit/road_meshes.csv
#   unreal/Saved/RoadMeshAudit/road_meshes.json
#
# Lo script è di sola lettura: non modifica né salva gli asset.

import csv
import json
import os
import re
import unreal

ROOT = "/Game/DowntownKit/Meshes"
KEYWORDS = (
    "street", "road", "asphalt", "sidewalk", "curb", "crosswalk",
    "bikelane", "lane", "decal", "intersection", "roundabout",
    "stripe", "parking", "traffic", "pavement"
)

def safe_name(obj):
    try:
        return obj.get_name() if obj else ""
    except Exception:
        return str(obj) if obj else ""

def vector_data(v):
    return {"x": round(float(v.x), 3),
            "y": round(float(v.y), 3),
            "z": round(float(v.z), 3)}

def get_collision(mesh):
    result = {
        "has_body_setup": False,
        "collision_trace_flag": "",
        "box_count": 0,
        "sphere_count": 0,
        "capsule_count": 0,
        "convex_count": 0,
        "error": ""
    }
    try:
        body = mesh.get_editor_property("body_setup")
        if body is None:
            return result
        result["has_body_setup"] = True
        try:
            result["collision_trace_flag"] = str(
                body.get_editor_property("collision_trace_flag"))
        except Exception:
            pass
        try:
            agg = body.get_editor_property("agg_geom")
            for prop, key in (
                ("box_elems", "box_count"),
                ("sphere_elems", "sphere_count"),
                ("sphyl_elems", "capsule_count"),
                ("convex_elems", "convex_count")
            ):
                try:
                    result[key] = len(agg.get_editor_property(prop))
                except Exception:
                    pass
        except Exception as exc:
            result["error"] = "agg_geom: " + str(exc)
    except Exception as exc:
        result["error"] = str(exc)
    return result

def get_materials(mesh):
    slots = []
    try:
        for index, slot in enumerate(mesh.get_editor_property("static_materials")):
            material = slot.get_editor_property("material_interface")
            slot_name = slot.get_editor_property("material_slot_name")
            slots.append({
                "index": index,
                "slot_name": str(slot_name),
                "material": safe_name(material),
                "material_path": material.get_path_name() if material else ""
            })
    except Exception as exc:
        slots.append({"error": str(exc)})
    return slots

def get_sockets(mesh):
    names = []
    try:
        for socket in mesh.get_editor_property("sockets"):
            names.append(safe_name(socket))
    except Exception:
        pass
    return names

unreal.log_warning("========== HUNTIX ROAD MESH AUDIT START ==========")
all_paths = unreal.EditorAssetLibrary.list_assets(
    ROOT, recursive=True, include_folder=False)

candidates = []
for path in sorted(all_paths):
    asset_name = path.rsplit("/", 1)[-1].split(".", 1)[0].lower()
    if any(word in asset_name for word in KEYWORDS):
        candidates.append(path)

rows = []
for index, path in enumerate(candidates):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if asset is None:
        unreal.log_warning("ROAD_AUDIT LOAD_FAILED " + path)
        rows.append({"asset_path": path, "load_error": True})
        continue

    class_name = asset.get_class().get_name()
    if class_name != "StaticMesh":
        continue

    row = {
        "asset_path": path,
        "asset_name": asset.get_name(),
        "class": class_name,
        "bounds_min": {},
        "bounds_max": {},
        "dimensions_cm": {},
        "pivot_offset_from_bounds_min_cm": {},
        "materials": get_materials(asset),
        "collision": get_collision(asset),
        "sockets": get_sockets(asset)
    }

    try:
        bounds = asset.get_bounding_box()
        mn, mx = bounds.min, bounds.max
        dimensions = unreal.Vector(mx.x - mn.x, mx.y - mn.y, mx.z - mn.z)
        row["bounds_min"] = vector_data(mn)
        row["bounds_max"] = vector_data(mx)
        row["dimensions_cm"] = vector_data(dimensions)
        # Il pivot della Static Mesh è l'origine locale (0,0,0).
        # Questi valori mostrano dove cade l'origine rispetto al bounding box.
        row["pivot_offset_from_bounds_min_cm"] = vector_data(
            unreal.Vector(-mn.x, -mn.y, -mn.z))
    except Exception as exc:
        row["bounds_error"] = str(exc)

    rows.append(row)
    dims = row.get("dimensions_cm", {})
    unreal.log_warning(
        "ROAD_AUDIT %s size_cm=(%s,%s,%s) materials=%d sockets=%d collision=%s" %
        (row["asset_name"],
         dims.get("x", "?"), dims.get("y", "?"), dims.get("z", "?"),
         len(row["materials"]), len(row["sockets"]),
         row["collision"].get("has_body_setup", False)))

project_dir = unreal.Paths.project_dir()
out_dir = os.path.join(project_dir, "Saved", "RoadMeshAudit")
if not os.path.isdir(out_dir):
    os.makedirs(out_dir)

json_path = os.path.join(out_dir, "road_meshes.json")
csv_path = os.path.join(out_dir, "road_meshes.csv")
with open(json_path, "w", encoding="utf-8") as handle:
    json.dump(rows, handle, indent=2, ensure_ascii=False)

columns = [
    "asset_name", "asset_path", "class",
    "dimensions_cm", "bounds_min", "bounds_max",
    "pivot_offset_from_bounds_min_cm",
    "materials", "collision", "sockets"
]
with open(csv_path, "w", newline="", encoding="utf-8-sig") as handle:
    writer = csv.DictWriter(handle, fieldnames=columns, extrasaction="ignore")
    writer.writeheader()
    for row in rows:
        flat = dict(row)
        for key in ("dimensions_cm", "bounds_min", "bounds_max",
                    "pivot_offset_from_bounds_min_cm", "materials",
                    "collision", "sockets"):
            flat[key] = json.dumps(row.get(key, {}), ensure_ascii=False)
        writer.writerow(flat)

unreal.log_warning(
    "========== HUNTIX ROAD MESH AUDIT DONE: %d candidate paths, %d Static Meshes ==========" %
    (len(candidates), len(rows)))
unreal.log_warning("ROAD_AUDIT JSON: " + json_path)
unreal.log_warning("ROAD_AUDIT CSV: " + csv_path)
