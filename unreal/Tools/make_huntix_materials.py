"""Crea i materiali dedicati di HUNTIX (cielo, asfalto, erba, marciapiede,
colore piatto) e rimappa i materiali "tinta unita" importati dal kit
DowntownKit sui nostri materiali texturizzati.

Eseguito con:
  UnrealEditor-Cmd Huntix.uproject -run=pythonscript \
      -script=unreal/Tools/make_huntix_materials.py -nullrhi
"""

import unreal

TEX = "/Game/DowntownKit/Textures"
DK_MAT = "/Game/DowntownKit/Materials"
MAT = "/Game/Huntix/Materials"

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log_warning("HUNTIXMAT " + msg)


def load_tex(name):
    t = unreal.load_asset(TEX + "/" + name)
    if t is None:
        log("MISSING tex " + name)
    return t


def ensure(name, cls, factory):
    path = MAT + "/" + name
    existing = unreal.EditorAssetLibrary.load_asset(path)
    if existing is not None:
        return existing
    return tools.create_asset(name, MAT, cls, factory)


def cn(m, cls, x, y):
    return mel.create_material_expression(m, cls, x, y)


def k(m, value, x, y):
    n = cn(m, unreal.MaterialExpressionConstant, x, y)
    n.set_editor_property("r", float(value))
    return n


def k3(m, r, g, b, x, y):
    n = cn(m, unreal.MaterialExpressionConstant3Vector, x, y)
    n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
    return n


def finish(m, emissive_scale=None):
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_asset(MAT + "/" + m.get_name())
    log("created %s" % m.get_name())


# ---------------------------------------------------------------------------
# M_HuntixSky: gradiente azzurro, unlit, taggato IsSky.
# ---------------------------------------------------------------------------
def make_sky():
    m = ensure("M_HuntixSky", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model",
                          unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("is_sky", True)
    m.set_editor_property("two_sided", True)

    normal = cn(m, unreal.MaterialExpressionVertexNormalWS, -1100, 0)
    mask = cn(m, unreal.MaterialExpressionComponentMask, -900, 0)
    mask.set_editor_property("r", False)
    mask.set_editor_property("g", False)
    mask.set_editor_property("b", True)
    mask.set_editor_property("a", False)
    mel.connect_material_expressions(normal, "", mask, "")

    half = k(m, 0.5, -900, 200)
    mul = cn(m, unreal.MaterialExpressionMultiply, -700, 0)
    mel.connect_material_expressions(mask, "", mul, "A")
    mel.connect_material_expressions(half, "", mul, "B")

    add = cn(m, unreal.MaterialExpressionAdd, -500, 0)
    mel.connect_material_expressions(mul, "", add, "A")
    mel.connect_material_expressions(half, "", add, "B")

    sat = cn(m, unreal.MaterialExpressionSaturate, -320, 0)
    mel.connect_material_expressions(add, "", sat, "")

    horizon = k3(m, 0.62, 0.80, 0.98, -500, 250)
    zenith = k3(m, 0.10, 0.32, 0.78, -500, 400)
    lerp = cn(m, unreal.MaterialExpressionLinearInterpolate, -120, 150)
    mel.connect_material_expressions(horizon, "", lerp, "A")
    mel.connect_material_expressions(zenith, "", lerp, "B")
    mel.connect_material_expressions(sat, "", lerp, "Alpha")
    mel.connect_material_property(lerp, "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)
    finish(m)


# ---------------------------------------------------------------------------
# Materiale "world aligned" per superfici orizzontali (asfalto, erba, ...).
# Il campionamento usa la posizione mondo, così le texture non si stirano
# sulle strade lunghe o sui grandi poligoni del terreno.
# ---------------------------------------------------------------------------
def make_world_surface(name, tex_name, tint, tiling, roughness,
                       two_sided=False):
    m = ensure(name, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model",
                          unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    m.set_editor_property("two_sided", two_sided)

    wp = cn(m, unreal.MaterialExpressionWorldPosition, -1400, 0)
    mask = cn(m, unreal.MaterialExpressionComponentMask, -1200, 0)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    mask.set_editor_property("b", False)
    mask.set_editor_property("a", False)
    mel.connect_material_expressions(wp, "", mask, "")

    tiling_n = k(m, tiling, -1200, 220)
    mul_uv = cn(m, unreal.MaterialExpressionMultiply, -1000, 0)
    mel.connect_material_expressions(mask, "", mul_uv, "A")
    mel.connect_material_expressions(tiling_n, "", mul_uv, "B")

    ts = cn(m, unreal.MaterialExpressionTextureSampleParameter2D, -780, 0)
    ts.set_editor_property("parameter_name", "SurfaceTex")
    tex = load_tex(tex_name)
    if tex is not None:
        ts.set_editor_property("texture", tex)
        ts.set_editor_property("sampler_type",
                               unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    mel.connect_material_expressions(mul_uv, "", ts, "UVs")

    tint_n = k3(m, tint[0], tint[1], tint[2], -780, 300)
    mul_tint = cn(m, unreal.MaterialExpressionMultiply, -500, 0)
    mel.connect_material_expressions(ts, "RGB", mul_tint, "A")
    mel.connect_material_expressions(tint_n, "", mul_tint, "B")
    mel.connect_material_property(mul_tint, "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)

    rough = k(m, roughness, -780, 500)
    mel.connect_material_property(rough, "",
                                  unreal.MaterialProperty.MP_ROUGHNESS)

    # Piccola emissione: con MobileHDR disattivato e cieli/sole che possono
    # fallire sul device, le superfici restano leggibili invece che nere.
    emis_k = k(m, 0.04, -500, 450)
    emis = cn(m, unreal.MaterialExpressionMultiply, -280, 300)
    mel.connect_material_expressions(mul_tint, "", emis, "A")
    mel.connect_material_expressions(emis_k, "", emis, "B")
    mel.connect_material_property(emis, "",
                                  unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(m)


# ---------------------------------------------------------------------------
# M_HuntixFlat: colore piatto con parametro "Color" (compatibile con il
# vecchio BasicShapeMaterial usato dai MID di alberi/veicoli/segnaletica).
# ---------------------------------------------------------------------------
def make_flat():
    m = ensure("M_HuntixFlat", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model",
                          unreal.MaterialShadingModel.MSM_DEFAULT_LIT)

    color = cn(m, unreal.MaterialExpressionVectorParameter, -700, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value",
                              unreal.LinearColor(0.8, 0.8, 0.8, 1.0))
    mel.connect_material_property(color, "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)

    rough = k(m, 0.9, -700, 300)
    mel.connect_material_property(rough, "",
                                  unreal.MaterialProperty.MP_ROUGHNESS)

    emis_k = k(m, 0.04, -700, 450)
    emis = cn(m, unreal.MaterialExpressionMultiply, -400, 200)
    mel.connect_material_expressions(color, "", emis, "A")
    mel.connect_material_expressions(emis_k, "", emis, "B")
    mel.connect_material_property(emis, "",
                                  unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(m)


# ---------------------------------------------------------------------------
# M_HuntixGlass: vetro azzurro (opaco, economico per mobile).
# ---------------------------------------------------------------------------
def make_glass():
    m = ensure("M_HuntixGlass", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model",
                          unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    col = k3(m, 0.28, 0.42, 0.55, -700, 0)
    mel.connect_material_property(col, "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)
    rough = k(m, 0.18, -700, 250)
    mel.connect_material_property(rough, "",
                                  unreal.MaterialProperty.MP_ROUGHNESS)
    metal = k(m, 0.35, -700, 380)
    mel.connect_material_property(metal, "",
                                  unreal.MaterialProperty.MP_METALLIC)
    emis_k = k(m, 0.10, -700, 500)
    emis = cn(m, unreal.MaterialExpressionMultiply, -400, 150)
    mel.connect_material_expressions(col, "", emis, "A")
    mel.connect_material_expressions(emis_k, "", emis, "B")
    mel.connect_material_property(emis, "",
                                  unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(m)


# ---------------------------------------------------------------------------
# Rimappa i materiali tinta unita importati (MI_* dentro Meshes/) sui
# materiali texturizzati. Gli asset originali non vengono cancellati: il
# remap è solo l'assegnazione degli slot.
# ---------------------------------------------------------------------------
SLOT_MAP = {
    "MI_RedBrick": DK_MAT + "/M_RedBrick",
    "MI_RedBrick_Pale": DK_MAT + "/M_RedBrick",
    "MI_Trim": DK_MAT + "/M_Trim",
    "MI_Trim_Dark": DK_MAT + "/M_Trim",
    "MI_Trim_Green": DK_MAT + "/M_Trim",
    "MI_Trim_MetalConcrete": DK_MAT + "/M_MetalConcrete",
    "MI_InteriorWall": DK_MAT + "/M_InteriorWall",
    "MI_InteriorFloor": DK_MAT + "/M_MarbleFloor",
    "MI_InteriorRoof": DK_MAT + "/M_InteriorWall",
    "MI_Concrete": DK_MAT + "/M_MetalConcrete",
    "MI_Asphalt": DK_MAT + "/M_Asphalt",
    "MI_Dirt": DK_MAT + "/M_MarbleFloor",
    "MI_Glass": MAT + "/M_HuntixGlass",
    "MI_FakeInterior_1": DK_MAT + "/M_InteriorWall",
    "MI_FakeInterior_2": DK_MAT + "/M_InteriorWall",
    "MI_FakeInterior_3": DK_MAT + "/M_InteriorWall",
    "MI_FakeInterior_4": DK_MAT + "/M_InteriorWall",
}

BUILDINGS = ["Building_Small_1", "Building_Medium_2_001", "Building_Large_2"]


def remap_buildings():
    for name in BUILDINGS:
        path = "/Game/DowntownKit/Meshes/" + name
        sm = unreal.load_asset(path)
        if sm is None:
            log("MESH missing " + name)
            continue
        slots = sm.get_editor_property("static_materials")
        for idx, slot in enumerate(slots):
            slot_name = str(slot.get_editor_property("material_slot_name"))
            target = SLOT_MAP.get(slot_name)
            if target is None:
                continue
            mat = unreal.load_asset(target)
            if mat is None:
                log("MAT missing %s for %s" % (target, slot_name))
                continue
            ok = False
            try:
                sm.set_material(idx, mat)
                ok = True
            except Exception as exc:
                log("remap fail %s[%d] %s" % (name, idx, str(exc)[:120]))
            log("remap %s[%d] %s -> %s ok=%s" %
                (name, idx, slot_name, target, ok))
        unreal.EditorAssetLibrary.save_asset(path)


make_sky()
make_flat()
make_glass()
make_world_surface("M_HuntixRoad", "T_Concrete_Asphalt_BaseColor",
                   (0.52, 0.52, 0.55), 0.0030, 0.82)
make_world_surface("M_HuntixGrass", "T_Dirt_BaseColor",
                   (0.34, 0.62, 0.26), 0.0040, 0.95)
make_world_surface("M_HuntixTerrain", "T_Dirt_BaseColor",
                   (0.34, 0.62, 0.26), 0.0040, 0.95, two_sided=True)
make_world_surface("M_HuntixSidewalk", "T_Concrete_BaseColor",
                   (0.82, 0.80, 0.75), 0.0050, 0.90)
remap_buildings()
unreal.log_warning("HUNTIXMAT DONE")
