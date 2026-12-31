"""Generate the same desktop controls for both games from the Android definitions."""
from pathlib import Path
import re,sys
out,oot,mm=map(Path,sys.argv[1:])
out.mkdir(exist_ok=True,parents=True)
def update(name,src):
    p=out/name
    if not p.exists() or p.read_text()!=src:p.write_text(src)
# Pages contain at most eight rows. The two title sections update the same
# profile regardless of which executable opened the drawer.
groups=[
(0,'Touch','size gap opacity touch pad floating dual labels'),
(0,'Keyboard and mouse','arrowMove mouseSwap'),
(0,'Gamepad','moveZone lookZone triggerLevel'),
(0,'Feedback','haptic screenShortcut'),
(0,'Display','interp resolution expand meter motion extended actors'),
(0,'HUD','buttonStyle actionPrompts minimap mapSize mapOpacity sideClock clockSize'),
(0,'Text and sound','textboxSize textRate mute volume rumble strength'),
(1,'Light and shadow','shadows shadowSize shadowStrength ao aoStrength fxaa fxaaStrength'),
(1,'Bloom','bloom glowStrength glowThreshold glowRadius glowLevel'),
(1,'Ground fog','groundMist mistCoverage mistDensity mistHeight mistDistance50'),
(1,'Grass','grass density range farDensity farRange wind'),
(2,'Movement','jump swim hop climb run dash roll spin'),
(2,'Equipment','arrows bombchu stones beep swap'),
(2,'Difficulty','damage weak loss red blue fairy'),
(2,'Pickups','noHearts noCoins noMagic noAmmo noRevive noFairies'),
(2,'Ocarina of Time','font shortcuts quiet echoVolume resumeHere'),
(2,'Majora’s Mask · Adventure','fastClock templeClock classicSaving classicDoubleTime owlSword owlIntro bomberApproach prices'),
(2,'Majora’s Mask · Display','dekScale textboxY gameLanguage respawn'),
(3,'Camera','orbit sensitivity distance fov collision accel decel dialogue'),
(3,'Mouse and stick','mouseSpeed flipX flipY'),
(3,'Majora’s Mask · Camera','cutFov orbitDistance formHuman formDeku formGoron formZora formFierce'),
(3,'Majora’s Mask · Aim','aimSpeed aimRise aimFall shoulderFire aimMouse'),
(3,'Gyro','directGyro gyroGain gyroPitch gyroYaw'),
(1,'Rendering','enhanced aoOnly atlas')]
labels=dict(mapSize='Minimap size',aimRise='Aim acceleration',aimFall='Aim deceleration',interp='Frame interpolation',meter='Frame counter',resolution='Rendering resolution',
    shadowStrength='Shadow intensity',aoStrength='Occlusion intensity',glowStrength='Bloom intensity',
    mouseSpeed='Mouse sensitivity',swap='Swap shoulder rows',mistDistance50='Fog distance',
    extended='Extended draw distance',font='HD text',dekScale='HD text scale')
steps=dict(resolution=1,shadowSize=1,glowLevel=1,actors=25,range=100,farRange=250,
    accel=25,decel=25,clockSize=5,textboxY=1,damage=1,fov=1,cutFov=1)
from definitions import definitions
major,profile,fog=definitions(mm)
ocarina,other,otherFog=definitions(oot)
if profile!=other or fog['FOG_STEP']!=otherFog['FOG_STEP']:
    raise ValueError("Touch or fog units diverged, check the adapters")
options=major|ocarina
options.update(arrowMove=('Arrow key movement',0,1,0),mouseSwap=('Swap mouse buttons',0,1,0))
def choose(m,o):
    return str(m) if m==o else f'(moon?{m}:{o})'
from touch import translate,screen,termina
shared=translate(mm)
assert shared==translate(oot),'The phone touch layouts differ, review both adapters'
update('touch.inc',shared+screen(oot)+termina(mm))

keys=[k for _,_,group in groups for k in group.split()]
if len(keys)!=len(set(keys)) or len(keys)>=1000 or set(keys)!=options.keys():
    raise ValueError(f'Check desktop bindings for {set(keys)^options.keys()}')
from panel import panel
update('panel.inc',panel((mm,oot),keys))
rows=[]
for page,(tab,title,group) in enumerate(groups):
    assert len(group.split())<=8
    for k in group.split():
        label,low,high,base=options[k]
        m=major.get(k,options[k])
        o=ocarina.get(k,options[k])
        delta=steps.get(k,1 if high<40 or k=='mistDistance50' else 5)
        low,high,base=map(choose,m[1:],o[1:])
        # The desktop Play preset is independent of Android profiles.
        if k=='dash':base='1'
        if k=='jump':base='0'
        local='true' if m[1:]!=o[1:] else 'false'
        rows.append(f'    {{L"{k}",L"{labels.get(k,label)}",{base},{low},{high},{delta},{tab},{page},{local}}},')
update('rows.inc',f"""constexpr int fogStep={fog['FOG_STEP']};
constexpr int controlSize(bool portrait){{return portrait?{profile['size'][0]}:{profile['size'][1]};}}
constexpr int controlGap(bool portrait){{return portrait?{profile['gap'][0]}:{profile['gap'][1]};}}
"""+'enum Option {'+','.join('k_'+k for k in keys)+',OptionCount};\n'
       +'constexpr Row rows[]={\n'+'\n'.join(rows)+'\n};\nconstexpr const wchar_t* pages[]={'+','.join('L"'+title+'"' for _,title,_ in groups)+'};\n')
for path,name in [(oot,'oot'),(mm,'mm')]:
    java=(path/'port/android/Options.java').read_text()
    cpp=(path/'port/android/session.cpp').read_text().split('GameActivity_tune(',1)[1].split('\n}',1)[0]
    code=['int flags=0;']
    for k,n in re.findall(r'if\(on\("(\w+)"\)\)mask\|=1<<(\d+);',java):
        if k not in keys:raise ValueError('Missing flag binding '+k)
        code.append(f'if(prefs[desktop::k_{k}])flags|=1<<{n};')
    if name=='mm':code.append('flags|=(prefs[desktop::k_prices]-1)<<29;')
    values=[]
    for expr in java.split('int[] tuning()',1)[1].split('return new int[]{',1)[1].split('};',1)[0].strip().strip(',').split(',\n'):
        for word in re.split(r',(?=(?:number|on)\()',expr.strip().rstrip(',')) if not expr.strip().startswith('Math.') else [expr]:
            if 'directGyro' in word: values.append('prefs[desktop::k_directGyro]?prefs[desktop::k_gyroGain]:-1');continue
            if 'gyroPitch' in word: values.append('prefs[desktop::k_gyroPitch]|(prefs[desktop::k_gyroYaw]<<1)');continue
            key=re.findall(r'(?:number|on)\("(\w+)"',word)[-1]
            assert key in keys,key
            val='prefs[desktop::k_'+key+']'
            if key=='actors':val='prefs[desktop::k_extended]?'+val+':100'
            values.append(val)
    count=int(re.search(r'jint v\[(\d+)\]',cpp)[1])
    assert len(values)==count,(count,len(values),values)
    code+=['int v[]={'+','.join(values)+'};','using namespace OOT3D;']
    body=cpp.split('if(env->ExceptionCheck())return;',1)[1]
    body=re.sub(r'    if\(auto\* session=.*?\n        session->app.audio.mixer.*?;','',body)
    body=body.replace('languageChoice=std::clamp(v[34],0,3);','// The desktop host applies language only during session creation.')
    update(name+'-tuning.inc','\n'.join(code)+body+'\n')
atlas=(mm/'port/android/TerminaMap.java').read_text()
points=re.findall(r'new Place\((-?\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),"([^"]+)","([^"]+)"\)',atlas)
assert len(points)==20 and [int(p[0]) for p in points[:10]]==list(range(10))
update('places.inc','\n'.join(f'{{{region},{x}/2048.f,{y}/1152.f,{u}/2048.f,{v}/1152.f,{span}/2048.f,L"{name}",L"{detail}"}},'
                       for _,region,x,y,u,v,span,name,detail in points))
patches=re.findall(r'new Patch\(([1248]),"([a-z_]+)",(\d+),(\d+),(\d+),(\d+)\)',atlas)
assert [p[0] for p in patches]==list('12248')
update('map_layers.inc',''.join(f'{{{bit},{206+i},{x},{y},{w},{h}}},\n'
    for i,(bit,_,x,y,w,h) in enumerate(patches)))
update('map_layers.rc',''.join(f'{206+i} RCDATA "{mm}/port/android/map/{name}.png"\n'
    for i,(_,name,*_) in enumerate(patches)))

# Keep the scene-to-marker table and HD tab outlines tied to the phone source.
locations=atlas.split('private static int location(int scene){',1)[1].split('    int current()',1)[0]
homes=re.search(r'int\[\] home=(\{.*?\});',atlas)[1]
update('locations.inc','static constexpr int homes[]='+homes+';\nstatic int locationFor(int scene){'+locations)
art=(mm/'port/android/InventoryArt.java').read_text()
icons=art.split('        star.moveTo',1)
shapes='star.moveTo'+icons[1].split('    }',1)[0]
shapes=re.sub(r'Path (\w+)=symbols\[(\w+)\];',lambda m:'auto& '+m[1]+'=symbols['+str(['star','GEAR','MASKS','ITEMS','MAP'].index(m[2]))+'];',shapes)
update('symbols.inc','auto& star=symbols[0];\n        '+shapes)
