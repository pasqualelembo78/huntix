import unreal
NAMES = ['Brick_Plain_1','Brick_Plain_3','Brick_Plain_4','Brick_InteriorWall_1','Brick_InteriorWall_3','Floor_2x2','Floor_4x4','Floor_Inset','Roof_2x2','Roof_4x4','Roof_Slate_Center','DoorFrame_Wooden','Door_1','Cornice_Brick_Center','Building_Small_1','Trim_Window','Metal_Window']
for n in NAMES:
    a = unreal.load_asset('/Game/DowntownKit/Meshes/' + n)
    if a is None:
        unreal.log_warning('INSPECT missing ' + n); continue
    try:
        b = a.get_bounding_box()
        mn = b.min; mx = b.max
        unreal.log_warning('INSPECT %s min=(%.1f,%.1f,%.1f) max=(%.1f,%.1f,%.1f) size=(%.1f,%.1f,%.1f)' % (n,mn.x,mn.y,mn.z,mx.x,mx.y,mx.z,mx.x-mn.x,mx.y-mn.y,mx.z-mn.z))
    except Exception as ex:
        unreal.log_warning('INSPECT %s failed: %s' % (n, ex))
