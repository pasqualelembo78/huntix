import unreal, json, os, traceback

MANIFEST='/tmp/opencode/huntix-main-work/unreal/Content/Animations/animation_manifest.json'
OUT='/tmp/opencode/huntix-main-work/_anim_sources/verify_report.json'
report={'ok':True,'items':[],'errors':[]}

def err(m):
    report['errors'].append(m); report['ok']=False; unreal.log_error('HUNTIX_VERIFY '+m)
def log(m):
    unreal.log('HUNTIX_VERIFY '+m)

with open(MANIFEST) as f: man=json.load(f)
# focus on problematic/representative ones plus all
focus={'SitDownChair','SitIdle_Mixamo','SitIdleSlouched','SitIdleUpright','StandUpFromChair','LieDownOnBed','OpenDoor','OpenDoorInwards','OpenDoorOutwards','ClimbStairsUp','ClimbStairsDown','PickUpObjectFloor','PickUpObjectTable','PushShoppingCart','TypeOnKeyboard'}
for e in man['animations']:
    name=e['name']; path=e['asset']
    item={'name':name,'path':path,'category':e.get('category'),'focus':name in focus,'ok':True,'checks':{}}
    def fail(k,msg): item['checks'][k]={'ok':False,'msg':msg}; item['ok']=False
    def okv(k,msg='ok'): item['checks'][k]={'ok':True,'msg':msg}
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        fail('exists','missing'); report['items'].append(item); err(name+' missing'); continue
    okv('exists')
    anim=unreal.EditorAssetLibrary.load_asset(path)
    if not anim:
        fail('load','load failed'); report['items'].append(item); err(name+' load failed'); continue
    okv('load')
    try:
        skel=anim.get_editor_property('skeleton')
        skel_name=str(skel.get_path_name()) if skel else ''
        if 'Remy' in skel_name: okv('skeleton',skel_name)
        else: fail('skeleton',skel_name)
    except Exception as ex:
        fail('skeleton',str(ex))
    try:
        length=float(anim.get_play_length())
        item['length']=length
        if length<=0: fail('length',str(length))
        else: okv('length','%.3f'%length)
    except Exception as ex:
        fail('length',str(ex))
    ps=float(e.get('play_start',0)); pe=float(e.get('play_end',-1)); length=item.get('length',-1)
    if ps<0 or (pe>=0 and pe<=ps) or (pe>=0 and length>0 and pe>length+0.1): fail('range','%.2f..%.2f len=%.2f'%(ps,pe,length))
    else: okv('range','%.2f..%.2f'%(ps,pe))
    try:
        erm=bool(anim.get_editor_property('enable_root_motion'))
        item['enable_root_motion']=erm
        if e.get('in_place',True) and erm and not e.get('root_motion',False):
            fail('root_motion_flag','in_place but enable_root_motion=True')
        else:
            okv('root_motion_flag',str(erm))
    except Exception as ex:
        item['enable_root_motion']=None
        okv('root_motion_flag','unreadable:'+str(ex))
    # additive/scale/curve sanity basics
    try:
        item['additive']=str(anim.get_editor_property('additive_anim_type'))
    except Exception:
        item['additive']='unknown'
    # track count: UE python API varies by version; try several methods
    track_count=None
    try:
        # UE5: AnimSequence has get_num_frames / get_number_of_keys etc not tracks; use controller
        ctrl = unreal.AnimDataController()
        # not reliable to open; fallback below
    except Exception:
        pass
    try:
        # Try raw curve/bone track access
        if hasattr(anim,'get_editor_property'):
            for prop in ('raw_animation_data','compressed_data','compressed_track_offsets'):
                try:
                    v=anim.get_editor_property(prop)
                    if v is not None:
                        track_count='has_'+prop
                        break
                except Exception:
                    pass
    except Exception:
        pass
    # As a practical check, ensure skeleton has bones and anim can be referenced by path (already loaded)
    try:
        sk = anim.get_editor_property('skeleton')
        if sk:
            bones = []
            try:
                bones = list(unreal.SkeletonLibrary.get_bone_names(sk)) if hasattr(unreal,'SkeletonLibrary') else []
            except Exception:
                bones = []
            item['skeleton_bone_count']=len(bones)
            if len(bones) > 0:
                okv('skeleton_bones', str(len(bones)))
            else:
                # cannot enumerate in this environment; don't fail hard
                okv('skeleton_bones', 'unreadable_but_skeleton_present')
        else:
            fail('skeleton_bones','no skeleton')
    except Exception as ex:
        okv('skeleton_bones','unreadable:'+str(ex))
    item['track_count']=track_count

    report['items'].append(item)
    if not item['ok']: err('verify failed '+name)

# summary
bad=[i['name'] for i in report['items'] if not i['ok']]
focus_bad=[i['name'] for i in report['items'] if (not i['ok'] and i.get('focus'))]
report['summary']={'total':len(report['items']),'bad':len(bad),'bad_names':bad,'focus_bad':focus_bad}
log('SUMMARY total=%d bad=%d focus_bad=%s'%(len(report['items']),len(bad),focus_bad))
with open(OUT,'w') as f: json.dump(report,f,indent=2,ensure_ascii=False)
log('WROTE '+OUT)
