import unreal
unreal.log_warning('========== MATERIAL INSPECT ==========')
for name in ['MI_RedBrick','MI_Trim','MI_Concrete','MI_Roof_Slate','MI_MarbleFloor','MI_InteriorFloor','MI_InteriorWall','MI_DoorWood','MI_Glass']:
    a = unreal.load_asset('/Game/DowntownKit/Meshes/'+name)
    if a is None:
        unreal.log_warning('MITEX %s MISSING' % name); continue
    cls = a.get_class().get_name()
    parent = ''
    try:
        p = a.get_editor_property('parent')
        parent = p.get_name() if p else 'None'
    except Exception as e:
        parent = 'n/a(%s)' % e
    unreal.log_warning('MITEX %s class=%s parent=%s' % (name, cls, parent))
for m in ['Brick_Plain_3','Floor_2x2','Roof_2x2','DoorFrame_Wooden','Door_1']:
    sm = unreal.load_asset('/Game/DowntownKit/Meshes/'+m)
    if sm is None:
        unreal.log_warning('MESH %s MISSING' % m); continue
    try:
        mats = sm.get_editor_property('static_materials')
        desc = []
        for x in mats:
            mi = x.get_editor_property('material_interface')
            slot = x.get_editor_property('material_slot_name')
            desc.append('%s=%s' % (slot, mi.get_name() if mi else 'None'))
        unreal.log_warning('MESH %s slots=[%s]' % (m, ', '.join(desc)))
    except Exception as e:
        unreal.log_warning('MESH %s err %s' % (m, e))
