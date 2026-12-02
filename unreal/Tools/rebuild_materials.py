import unreal

TEX_DEST = "/Game/DowntownKit/Textures"
MAT_DEST = "/Game/DowntownKit/Materials"

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

MI_NAMES = [
    "M_RedBrick", "M_InteriorWall", "M_MarbleFloor",
    "M_Asphalt", "M_Trim", "M_MetalConcrete",
]


def load_tex(name):
    tex = unreal.load_asset(TEX_DEST + "/" + name)
    if tex is None:
        unreal.log_warning("MISSING tex " + name)
    return tex


def build_master():
    path = MAT_DEST + "/M_DK_Master"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = tools.create_asset("M_DK_Master", MAT_DEST,
        unreal.Material, unreal.MaterialFactoryNew())

    bc = mel.create_material_expression(m,
        unreal.MaterialExpressionTextureSampleParameter2D, -700, -300)
    bc.set_editor_property("parameter_name", "BaseColor")
    bc.set_editor_property("texture", load_tex("T_Concrete_BaseColor"))
    mel.connect_material_property(bc, "RGB",
        unreal.MaterialProperty.MP_BASE_COLOR)

    nrm = mel.create_material_expression(m,
        unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    nrm.set_editor_property("parameter_name", "Normal")
    nrm.set_editor_property("sampler_type",
        unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    nrm.set_editor_property("texture", load_tex("T_Concrete_Normal"))
    mel.connect_material_property(nrm, "RGB",
        unreal.MaterialProperty.MP_NORMAL)

    orm = mel.create_material_expression(m,
        unreal.MaterialExpressionTextureSampleParameter2D, -700, 300)
    orm.set_editor_property("parameter_name", "ORM")
    orm.set_editor_property("sampler_type",
        unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    orm.set_editor_property("texture", load_tex("T_Concrete_ORM"))

    def mask(channel):
        mm = mel.create_material_expression(m,
            unreal.MaterialExpressionComponentMask, -400, 250)
        mm.set_editor_property("r", channel == "R")
        mm.set_editor_property("g", channel == "G")
        mm.set_editor_property("b", channel == "B")
        mm.set_editor_property("a", False)
        mel.connect_material_expressions(orm, "RGB", mm, "")
        return mm

    mel.connect_material_property(mask("R"), "",
        unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(mask("G"), "",
        unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(mask("B"), "",
        unreal.MaterialProperty.MP_METALLIC)

    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log_warning("MAT master recreated with valid defaults")
    return m


def make_mi(name, master, base, normal, orm):
    path = MAT_DEST + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mi = tools.create_asset(name, MAT_DEST,
        unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for param, tex_name in [("BaseColor", base), ("Normal", normal),
                            ("ORM", orm)]:
        tex = load_tex(tex_name)
        if tex is not None:
            mel.set_material_instance_texture_parameter_value(mi, param, tex)
    unreal.EditorAssetLibrary.save_asset(path)
    return mi


def assign(mesh_name, slots):
    path = "/Game/DowntownKit/Meshes/" + mesh_name
    sm = unreal.load_asset(path)
    if sm is None:
        unreal.log_warning("MESH missing " + mesh_name)
        return
    for idx, mat_name in slots:
        mat = unreal.load_asset(MAT_DEST + "/" + mat_name)
        if mat is None:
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
            except Exception as exc:
                unreal.log_warning("assign %s[%d] fail %s" % (mesh_name, idx, exc))
        unreal.log_warning("ASSIGN %s[%d]=%s ok=%s" % (mesh_name, idx, mat_name, ok))
    unreal.EditorAssetLibrary.save_asset(path)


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

unreal.log_warning("REBUILD MATERIALS DONE")
