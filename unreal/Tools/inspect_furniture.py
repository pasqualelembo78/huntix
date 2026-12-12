"""Ispeziona gli asset dei kit arredo: slot materiali, materiali assegnati,
presenza vertex color. Serve per decidere come colorare gli arredi.

UnrealEditor-Cmd Huntix.uproject -run=pythonscript \
    -script=unreal/Tools/inspect_furniture.py -nullrhi
"""

import unreal

KITS = {
    "CozyHome": "/Game/CozyHome/Meshes",
    "HouseInteriors": "/Game/HouseInteriors/Meshes",
    "Kenney": "/Game/KenneyFurniture/Meshes",
    "Loafbrr": "/Game/Loafbrr/Meshes",
}

PROBES = {
    "CozyHome": ["Sofa_Three_Seat", "Fridge", "TV", "Plant_Large", "Wardrobe",
                 "Bath", "Oven", "Bedroom_Desk", "Wall_Door_2m", "Floor_Wood_2m"],
    "HouseInteriors": ["Couch_Beige", "Bed_King", "Bathroom_Toilet"],
    "Kenney": ["bedDouble", "sofa", "kitchenFridge", "plant"],
    "Loafbrr": [],
}


def inspect(path):
    mesh = unreal.load_asset(path)
    if mesh is None:
        unreal.log_warning("FURNINSPECT MISSING " + path)
        return
    mats = mesh.get_editor_property("static_materials")
    names = []
    for m in mats:
        mi = m.get_editor_property("material_interface")
        names.append(mi.get_name() if mi else "None")
    unreal.log("FURNINSPECT %s slots=%d materials=%s"
               % (path, len(mats), ",".join(names)))


for kit, folder in KITS.items():
    for name in PROBES.get(kit, []):
        inspect(folder + "/" + name + "." + name)
print("FURNINSPECT DONE")
