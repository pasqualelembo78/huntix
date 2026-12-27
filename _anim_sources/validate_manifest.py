import json, os, re, sys
man=json.load(open('unreal/Content/Animations/animation_manifest.json'))
cpp=open('unreal/Source/Huntix/Private/HuntixInteractionAnimComponent.cpp').read()
cpp_paths=set(re.findall(r'TEXT\("(/Game/[^"]+)"\)', cpp))
man_by_path={e['asset']:e for e in man['animations']}
errors=[]
# all cpp paths present
for p in sorted(cpp_paths):
    if p not in man_by_path:
        errors.append('CPP path missing in manifest: '+p)
# all manifest assets exist
for e in man['animations']:
    disk='unreal/Content'+e['asset'][len('/Game'):]+'.uasset'
    if not os.path.exists(disk):
        errors.append('Missing asset on disk: '+e['asset'])
    # range sanity
    ps=float(e.get('play_start',0)); pe=float(e.get('play_end',-1))
    if ps<0 or (pe>=0 and pe<=ps): errors.append('Bad range: '+e['name'])
    if e.get('in_place',True) and e.get('root_motion',False):
        # allowed but warn - but our policy says in-place means no root motion movement
        pass
# duplicates
seen=set()
for e in man['animations']:
    if e['asset'] in seen: errors.append('Duplicate asset: '+e['asset'])
    seen.add(e['asset'])
print('animations=%d cpp_refs=%d errors=%d' % (len(man['animations']), len(cpp_paths), len(errors)))
for e in errors: print('ERR:',e)
sys.exit(1 if errors else 0)
