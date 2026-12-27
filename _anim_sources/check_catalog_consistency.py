import json, re, sys
man=json.load(open('unreal/Content/Animations/animation_manifest.json'))
by_name={e['name']:e for e in man['animations']}
cpp=open('unreal/Source/Huntix/Private/HuntixInteractionAnimComponent.cpp').read()
# extract MakeSpec calls: path, start, end, rate, loop, hold, reverse, seated
pat=re.compile(r'MakeSpec\(TEXT\("(?P<path>[^"]+)"\)\s*,\s*(?P<start>[-0-9.]+f?)\s*,\s*(?P<end>[-0-9.]+f?)\s*,\s*(?P<rate>[-0-9.]+f?)\s*(?:,\s*(?P<loop>true|false))?(?:,\s*(?P<hold>true|false))?(?:,\s*(?P<rev>true|false))?(?:,\s*(?P<seated>true|false))?(?:,\s*(?P<rm>true|false))?\)')
errs=[]
seen=set()
for m in pat.finditer(cpp):
    path=m.group('path')
    name=path.split('/')[-1]
    seen.add(name)
    e=by_name.get(name)
    if not e:
        errs.append(f'{name}: missing in manifest')
        continue
    def fnum(x):
        return float(x.replace('f',''))
    start=fnum(m.group('start')); end=fnum(m.group('end'))
    # compare to manifest
    ms=float(e.get('play_start',0)); me=float(e.get('play_end',-1))
    if abs(start-ms)>0.011 or abs(end-me)>0.011:
        errs.append(f'{name}: range cpp={start}..{end} manifest={ms}..{me}')
    loop=(m.group('loop')=='true')
    hold=(m.group('hold')=='true')
    rev=(m.group('rev')=='true')
    seated=(m.group('seated')=='true')
    if bool(e.get('loop',False))!=loop: errs.append(f'{name}: loop cpp={loop} manifest={e.get("loop")}')
    if bool(e.get('hold_at_end',False))!=hold: errs.append(f'{name}: hold cpp={hold} manifest={e.get("hold_at_end")}')
    if seated!=bool(e.get('seated',False)): errs.append(f'{name}: seated cpp={seated} manifest={e.get("seated")}')
print('checked=',len(seen),'errors=',len(errs))
for e in errs: print('ERR:',e)
sys.exit(1 if errs else 0)
