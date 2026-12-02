import unreal

MPATH = '/Game/DowntownKit/Materials/M_DK_Master'
TPATH = '/Game/DowntownKit/Textures'

mt = unreal.load_asset(MPATH)
if mt is None:
    raise SystemExit('M_DK_Master non trovato')

exprs = None
try:
    exprs = unreal.MaterialEditingLibrary.get_material_expressions(mt)
except Exception as exc:
    print('get_material_expressions fallback:', exc)
    exprs = mt.get_editor_property('expressions')
print('exprs:', len(exprs))

defaults = {
    'SAMPLERTYPE_NORMAL': unreal.load_asset(TPATH + '/T_Concrete_Normal'),
    'SAMPLERTYPE_MASKS': unreal.load_asset(TPATH + '/T_Concrete_ORM'),
    'SAMPLERTYPE_COLOR': unreal.load_asset(TPATH + '/T_Concrete_BaseColor'),
}

for e in exprs:
    if isinstance(e, unreal.MaterialExpressionTextureSampleParameter2D):
        st = e.get_editor_property('sampler_type')
        stname = str(st).split('.')[-1]
        name = str(e.get_editor_property('parameter_name'))
        tex = defaults.get(stname)
        if tex is not None:
            e.set_editor_property('texture', tex)
            print('DEFAULT', name, stname, '->', tex.get_name())
        else:
            print('SKIP', name, stname)

unreal.MaterialEditingLibrary.recompile_material(mt)
unreal.EditorAssetLibrary.save_asset(MPATH)

# Verifica immediata su un'istanza rappresentativa.
mi = unreal.load_asset('/Game/DowntownKit/Materials/M_RedBrick')
if mi is not None:
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_asset('/Game/DowntownKit/Materials/M_RedBrick')
    print('MI updated: M_RedBrick')

print('FIX MASTER DONE')
