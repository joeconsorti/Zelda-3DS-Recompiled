# SPDX-License-Identifier: GPL-2.0-or-later
"""Read the native SettingsActivity sections, effects and descriptions."""
import json
import re

def panel(roots,keys):
    q=lambda s:"L"+json.dumps(s,ensure_ascii=False)
    result = {
        'arrowMove':(1,None,'toggle','Arrow key movement','Use WASD for the D-pad instead'),
        'mouseSwap':(1,None,'toggle','Swap mouse buttons','Switch attack and targeting during play')
    }
    orders=[]
    captions=[]
    wording=[]
    for root in roots:
        order=['arrowMove','mouseSwap'];orders.append(order)
        text={};wording.append(text)
        ui=(root/'port/android/SettingsActivity.java').read_text()
        build=(root/'port/android/RecoveryLog.java').read_text()
        captions.append((re.search(r'BUILD_LABEL="([^"]+)"',build)[1],
                         re.search(r'body.addView\(text\("([^"]+)",15,MINT',ui)[1],
                         re.search(r'String\[\] tabs=(\{.*?\})',ui)[1]))
        ui=ui.replace('Options.FOG_DISTANCE_KEY','"mistDistance50"')
        body=ui.split('if(section==0){',1)[1].split('gap(body,10);scroller',1)[0]
        body=body.replace('key+"size"','"size"').replace('key+"gap"','"gap"')
        parents={'body':None}
        tab=0
        for line in body.splitlines():
            section=re.search(r'}else if\(section==(\d+)\)',line)
            if section:tab=int(section[1])
            if '}else{' in line:tab=2
            m=re.search(r'(?:(\w+)=)?(effect|slider|speedChoices|toggle)\((\w+),"([^"]+)",(?:"([^"]+)",)?"(\w+)"',line)
            if not m:continue
            alias,kind,owner,label,hint,key=m.groups()
            if key not in keys or key in order:
                raise ValueError("Unmapped or repeated Android setting "+key)
            order.append(key)
            text[key]=(label,hint or "")
            if alias:parents[alias]=key
            if key in result and result[key][:3]!=(tab,parents[owner],kind):
                raise ValueError(f"Settings hierarchy differs between Android games for {key}")
            if key not in result:
                result[key]=(tab,parents[owner],kind,label,hint or '')
    assert set(keys)==set(result),set(keys)-set(result)
    # Shared across the two applications. Children stay with their parent
    # even when they came from the other game's SettingsActivity.
    lines=[]
    for key,(tab,parent,kind,title,hint) in result.items():
        if parent:continue
        def add(key):
            tab,parent,kind,title,hint=result[key]
            def native(index,default):
                if index==1 and key in ('rumble','orbit','directGyro','actionPrompts'):
                    return q(dict(actionPrompts='Show the A and B circles during gameplay',
                                  rumble='Feel impacts on supported controllers',
                                  orbit='Use the mouse or the right stick to look around',
                                  directGyro='Use a supported motion sensor for aiming')[key])
                mm,oot=[d.get(key,(title,hint))[index] or default for d in wording]
                return q(mm) if mm==oot else f'moon?{q(mm)}:{q(oot)}'

            lines.append('    {k_%s,%d,%s,%s,%s,%s},'%(key,tab,'k_'+parent if parent else '-1',
                         'true' if kind=='effect' else 'false',native(0,title),native(1,hint)))
        add(key)
        for child,desc in result.items():
            if desc[1]==key:add(child)
    assert len(lines)==len(keys)
    # Same settings file across titles. Keep the active game's native order.
    def source_order(order):
        label,intro,tabs=captions[orders.index(order)]
        return ('constexpr Option nativeOrder[]={'+','.join('k_'+key for key in order)+'};\n'
                +'constexpr auto releaseVersion='+q(re.search(r'Alpha ([0-9.]+)',label)[1])+';\n'
                +'constexpr auto buildLabel='+q(label)+';\nconstexpr auto playIntro='+q(intro)+';\n'
                +'constexpr const wchar_t* sectionNames[]='+tabs.replace('{"','{L"').replace(',"',',L"')+';\n')
    return '#ifdef TERMINA_BOOT\n'+source_order(orders[0])+'#else\n'+source_order(orders[1])+'#endif\nconstexpr Control controls[]={\n'+'\n'.join(lines)+'\n};\n'
