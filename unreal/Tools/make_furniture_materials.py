"""Importa le texture procedurali HUNTIX e crea il materiale superfici degli
arredi (M_HuntixSurface) + le istanze per categoria (legno, tessuto, metallo,
pietra, intonaco, foglie, ottone, lampada, pavimento).

I kit arredo (CozyHome, HouseInteriors, Kenney, Loafbrr) sono importati senza
texture: senza questo passaggio ogni mobile e' un colore piatto con roughness
0.9, che sul telefono legge come grafica a blocchi. Il materiale qui sotto
campiona una texture procedurale (venature legno, trama tessuto, venature
marmo, metallo spazzolato) e lascia Color/Roughness/Metallic/Emissive come
parametri, cosi' i MID runtime continuano a funzionare.

Eseguito con:
  UnrealEditor-Cmd Huntix.uproject -run=pythonscript \
      -script=unreal/Tools/make_furniture_materials.py -nullrhi
"""

import os

import unreal

SRC = "/root/giochi/huntix/assets/huntix-textures"
TEX = "/Game/Huntix/Textures"
MAT = "/Game/Huntix/Materials"
MI = "/Game/Huntix/Materials"

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

TEXTURES = {
    "T_HuntixWood_BaseColor": "T_HuntixWood_BaseColor.png",
    "T_HuntixFabric_BaseColor": "T_HuntixFabric_BaseColor.png",
    "T_HuntixPlaster_BaseColor": "T_HuntixPlaster_BaseColor.png",
    "T_HuntixMetal_BaseColor": "T_HuntixMetal_BaseColor.png",
    "T_HuntixMarble_BaseColor": "T_HuntixMarble_BaseColor.png",
}


def log(msg):
    unreal.log_warning("HUNTIXFURN " + msg)


def import_textures():
    for name, filename in TEXTURES.items():
        path = os.path.join(SRC, filename)
        if not os.path.exists(path):
            log("MISSING png " + path)
            continue
        if eal.does_asset_exist(TEX + "/" + name):
            eal.delete_asset(TEX + "/" + name)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", TEX)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])
        tex = unreal.load_asset(TEX + "/" + name)
        if tex is None:
            log("IMPORT FAILED " + name)
            continue
        try:
            tex.set_editor_property("lod_group",
                                    unreal.TextureGroup.TEXTUREGROUP_WORLD)
            tex.set_editor_property("srgb", True)
            tex.set_editor_property("compression_settings",
                                    unreal.TextureCompressionSettings.TC_DEFAULT)
            eal.save_loaded_asset(tex)
        except Exception as exc:  # noqa: BLE001
            log("tex props %s: %s" % (name, exc))
        log("texture " + name)


def cn(m, cls, x, y):
    return mel.create_material_expression(m, cls, x, y)


def k(m, value, name, x, y):
    n = cn(m, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", float(value))
    return n


def k3(m, r, g, b, name, x, y):
    n = cn(m, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(r, g, b, 1.0))
    return n


def ensure_material(name):
    path = MAT + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return tools.create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())


def make_surface():
    m = ensure_material("M_HuntixSurface")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model",
                          unreal.MaterialShadingModel.MSM_DEFAULT_LIT)

    # UV locali del mesh * scala di tiling.
    uv = cn(m, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    tile = k(m, 1.0, "TileScale", -1200, 160)
    uv_mul = cn(m, unreal.MaterialExpressionMultiply, -1000, 0)
    mel.connect_material_expressions(uv, "", uv_mul, "A")
    mel.connect_material_expressions(tile, "", uv_mul, "B")

    ts = cn(m, unreal.MaterialExpressionTextureSampleParameter2D, -800, 0)
    ts.set_editor_property("parameter_name", "BaseTex")
    ts.set_editor_property("sampler_type",
                           unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    mel.connect_material_expressions(uv_mul, "", ts, "UVs")

    color = k3(m, 0.55, 0.40, 0.26, "Color", -800, 320)
    mul = cn(m, unreal.MaterialExpressionMultiply, -520, 40)
    mel.connect_material_expressions(ts, "RGB", mul, "A")
    mel.connect_material_expressions(color, "", mul, "B")
    mel.connect_material_property(mul, "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)

    rough = k(m, 0.55, "Roughness", -800, 500)
    mel.connect_material_property(rough, "",
                                  unreal.MaterialProperty.MP_ROUGHNESS)
    metal = k(m, 0.0, "Metallic", -800, 620)
    mel.connect_material_property(metal, "",
                                  unreal.MaterialProperty.MP_METALLIC)

    # Emissione leggera: in LDR mobile (niente auto-esposizione) tiene le
    # superfici leggibili e le lampade possono accendersi davvero.
    emis_k = k(m, 0.03, "Emissive", -520, 500)
    emis = cn(m, unreal.MaterialExpressionMultiply, -300, 380)
    mel.connect_material_expressions(mul, "", emis, "A")
    mel.connect_material_expressions(emis_k, "", emis, "B")
    mel.connect_material_property(emis, "",
                                  unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(m)
    eal.save_asset(MAT + "/M_HuntixSurface")
    log("created M_HuntixSurface")
    return m


MI_DEFS = {
    # nome: (texture, colore, roughness, metallic, emissive, tilescale)
    "MI_HuntixWood":       ("T_HuntixWood_BaseColor",    (0.62, 0.42, 0.24), 0.52, 0.00, 0.03, 2.0),
    "MI_HuntixWoodDark":   ("T_HuntixWood_BaseColor",    (0.34, 0.20, 0.10), 0.46, 0.00, 0.03, 2.0),
    "MI_HuntixWoodFloor":  ("T_HuntixWood_BaseColor",    (0.58, 0.36, 0.19), 0.44, 0.00, 0.03, 3.0),
    "MI_HuntixFabric":     ("T_HuntixFabric_BaseColor",  (0.66, 0.62, 0.56), 0.86, 0.00, 0.03, 1.0),
    "MI_HuntixRug":        ("T_HuntixFabric_BaseColor",  (0.48, 0.24, 0.20), 0.92, 0.00, 0.03, 1.0),
    "MI_HuntixMetal":      ("T_HuntixMetal_BaseColor",   (0.74, 0.76, 0.80), 0.28, 0.75, 0.03, 1.0),
    "MI_HuntixStone":      ("T_HuntixMarble_BaseColor",  (0.86, 0.84, 0.80), 0.34, 0.00, 0.03, 2.0),
    "MI_HuntixPlaster":    ("T_HuntixPlaster_BaseColor", (0.93, 0.90, 0.84), 0.88, 0.00, 0.03, 2.0),
    "MI_HuntixWall":       ("T_HuntixPlaster_BaseColor", (0.86, 0.79, 0.68), 0.90, 0.00, 0.03, 2.0),
    "MI_HuntixWallWarm":   ("T_HuntixPlaster_BaseColor", (0.78, 0.68, 0.55), 0.90, 0.00, 0.03, 2.0),
    "MI_HuntixCeiling":    ("T_HuntixPlaster_BaseColor", (0.95, 0.93, 0.88), 0.92, 0.00, 0.03, 2.0),
    "MI_HuntixWhite":      ("T_HuntixPlaster_BaseColor", (0.94, 0.94, 0.92), 0.60, 0.00, 0.03, 1.0),
    "MI_HuntixDark":       ("T_HuntixMetal_BaseColor",   (0.10, 0.10, 0.12), 0.52, 0.20, 0.03, 1.0),
    "MI_HuntixLeaf":       ("T_HuntixFabric_BaseColor",  (0.22, 0.44, 0.16), 0.72, 0.00, 0.03, 1.0),
    "MI_HuntixGold":       ("T_HuntixMetal_BaseColor",   (0.82, 0.62, 0.26), 0.24, 0.85, 0.05, 1.0),
    "MI_HuntixLamp":       ("T_HuntixPlaster_BaseColor", (1.00, 0.86, 0.60), 0.42, 0.00, 0.55, 1.0),
    "MI_HuntixScreen":     ("T_HuntixMetal_BaseColor",   (0.03, 0.04, 0.06), 0.14, 0.30, 0.02, 1.0),
}


def make_instances(surface):
    for name, (tex_name, color, rough, metal, emis, tile) in MI_DEFS.items():
        path = MI + "/" + name
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        mi = tools.create_asset(name, MI,
                                unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, surface)
        tex = unreal.load_asset(TEX + "/" + tex_name)
        if tex is not None:
            mel.set_material_instance_texture_parameter_value(mi, "BaseTex", tex)
        mel.set_material_instance_vector_parameter_value(
            mi, "Color", unreal.LinearColor(color[0], color[1], color[2], 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
        mel.set_material_instance_scalar_parameter_value(mi, "Emissive", emis)
        mel.set_material_instance_scalar_parameter_value(mi, "TileScale", tile)
        eal.save_loaded_asset(mi)
        log("created " + name)


import_textures()
surface = make_surface()
make_instances(surface)
log("DONE")
