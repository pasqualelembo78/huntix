import unreal

ROOT = "/root/giochi/huntix/_fab_assets/DowntownCityMegaKit/Textures"
NORMAL_DIR = ROOT + "/Unreal-Normals"
TEX_DEST = "/Game/DowntownKit/Textures"
MAT_DEST = "/Game/DowntownKit/Materials"

BASE = [
    "T_RedBrick_BaseColor", "T_Concrete_BaseColor",
    "T_Concrete_Asphalt_BaseColor", "T_MarbleFloor_BaseColor",
    "T_Trim_BaseColor", "T_MetalConcrete_BaseColor",
    "T_RoofSlate_BaseColor", "T_Ornaments_BaseColor", "T_Dirt_BaseColor",
]
ORM = [
    "T_RedBrick_ORM", "T_Concrete_ORM", "T_MarbleFloor_ORM",
    "T_Trim_ORM", "T_MetalConcrete_ORM", "T_RoofSlate_ORM",
    "T_Ornaments_ORM", "T_Dirt_ORM",
]
NORMAL = [
    "T_RedBrick_Normal", "T_Concrete_Normal", "T_MarbleFloor_Normal",
    "T_Trim_Normal", "T_MetalConcrete_Normal", "T_RoofSlate_Normal",
    "T_Ornaments_Normal", "T_CornerDamage_Normal",
]

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def import_textures():
    tasks = []
    jobs = []
    for n in BASE:
        jobs.append((n, ROOT + "/" + n + ".png"))
    for n in ORM:
        jobs.append((n, ROOT + "/" + n + ".png"))
    for n in NORMAL:
        jobs.append((n, NORMAL_DIR + "/" + n + ".png"))
    for n, f in jobs:
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", f)
        t.set_editor_property("destination_path", TEX_DEST)
        t.set_editor_property("destination_name", n)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    unreal.log_warning("TEX import tasks=%d" % len(tasks))


def tune_textures():
    for n in BASE:
        tex = unreal.load_asset(TEX_DEST + "/" + n)
        if tex:
            tex.set_editor_property("srgb", True)
            unreal.EditorAssetLibrary.save_asset(TEX_DEST + "/" + n)
    for n in NORMAL:
        tex = unreal.load_asset(TEX_DEST + "/" + n)
        if tex:
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("compression_settings",
                unreal.TextureCompressionSettings.TC_NORMALMAP)
            unreal.EditorAssetLibrary.save_asset(TEX_DEST + "/" + n)
    for n in ORM:
        tex = unreal.load_asset(TEX_DEST + "/" + n)
        if tex:
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("compression_settings",
                unreal.TextureCompressionSettings.TC_MASKS)
            unreal.EditorAssetLibrary.save_asset(TEX_DEST + "/" + n)


def ensure(name, cls, factory):
    p = MAT_DEST + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(p):
        unreal.EditorAssetLibrary.delete_asset(p)
    return tools.create_asset(name, MAT_DEST, cls, factory)


def build_master():
    m = ensure("M_DK_Master", unreal.Material, unreal.MaterialFactoryNew())

    bc = mel.create_material_expression(m,
        unreal.MaterialExpressionTextureSampleParameter2D, -700, -300)
    bc.set_editor_property("parameter_name", "BaseColor")
    mel.connect_material_property(bc, "RGB",
        unreal.MaterialProperty.MP_BASE_COLOR)

    nrm = mel.create_material_expression(m,
        unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    nrm.set_editor_property("parameter_name", "Normal")
    nrm.set_editor_property("sampler_type",
        unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_property(nrm, "RGB",
        unreal.MaterialProperty.MP_NORMAL)

    orm = mel.create_material_expression(m,
        unreal.MaterialExpressionTextureSampleParameter2D, -700, 300)
    orm.set_editor_property("parameter_name", "ORM")
    orm.set_editor_property("sampler_type",
        unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)

    def mask(channel):
        mm = mel.create_material_expression(m,
            unreal.MaterialExpressionComponentMask, -400, 250)
        mm.set_editor_property("r", channel == "R")
        mm.set_editor_property("g", channel == "G")
        mm.set_editor_property("b", channel == "B")
        mm.set_editor_property("a", False)
        mel.connect_material_expressions(orm, "RGB", mm, "")
        return mm

    mr = mask("R")
    mg = mask("G")
    mb = mask("B")
    mel.connect_material_property(mr, "",
        unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(mg, "",
        unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(mb, "",
        unreal.MaterialProperty.MP_METALLIC)

    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_asset(MAT_DEST + "/M_DK_Master")
    unreal.log_warning("MAT master created")
    return m


def make_mi(name, master, base, normal, orm):
    mi = ensure(name, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for param, tex_name in [("BaseColor", base), ("Normal", normal), ("ORM", orm)]:
        tex = unreal.load_asset(TEX_DEST + "/" + tex_name)
        if tex:
            mel.set_material_instance_texture_parameter_value(mi, param, tex)
        else:
            unreal.log_warning("MISSING tex %s" % tex_name)
    unreal.EditorAssetLibrary.save_asset(MAT_DEST + "/" + name)
    return mi


def assign(mesh_name, slots):
    path = "/Game/DowntownKit/Meshes/" + mesh_name
    sm = unreal.load_asset(path)
    if sm is None:
        unreal.log_warning("MESH missing %s" % mesh_name)
        return
    for idx, mat_name in slots:
        mat = unreal.load_asset(MAT_DEST + "/" + mat_name)
        if mat is None:
            unreal.log_warning("MAT missing %s" % mat_name)
            continue
        ok = False
        try:
            sm.set_material(idx, mat)
            ok = True
        except Exception:
            try:
                unreal.get_editor_subsystem(
                    unreal.StaticMeshEditorSubsystem).set_material(sm, idx, mat)
                ok = True
            except Exception as e:
                unreal.log_warning("assign %s[%d] fail %s" % (mesh_name, idx, e))
        unreal.log_warning("ASSIGN %s[%d]=%s ok=%s" % (mesh_name, idx, mat_name, ok))
    unreal.EditorAssetLibrary.save_asset(path)


import_textures()
tune_textures()
master = build_master()

make_mi("M_RedBrick", master, "T_RedBrick_BaseColor", "T_RedBrick_Normal", "T_RedBrick_ORM")
make_mi("M_InteriorWall", master, "T_Concrete_BaseColor", "T_Concrete_Normal", "T_Concrete_ORM")
make_mi("M_MarbleFloor", master, "T_MarbleFloor_BaseColor", "T_MarbleFloor_Normal", "T_MarbleFloor_ORM")
make_mi("M_Asphalt", master, "T_Concrete_Asphalt_BaseColor", "T_Concrete_Normal", "T_Concrete_ORM")
make_mi("M_Trim", master, "T_Trim_BaseColor", "T_Trim_Normal", "T_Trim_ORM")
make_mi("M_MetalConcrete", master, "T_MetalConcrete_BaseColor", "T_MetalConcrete_Normal", "T_MetalConcrete_ORM")

assign("Brick_Plain_3", [(0, "M_RedBrick"), (1, "M_InteriorWall")])
assign("Floor_2x2", [(0, "M_MarbleFloor"), (1, "M_InteriorWall")])
assign("Roof_2x2", [(0, "M_Asphalt")])
assign("DoorFrame_Wooden", [(0, "M_Trim"), (1, "M_Trim")])
assign("Door_1", [(0, "M_MetalConcrete")])

unreal.log_warning("SETUP MATERIALS DONE")
