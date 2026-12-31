# SPDX-License-Identifier: GPL-2.0-or-later
"""Read a single game's Android settings, including its own reset values."""
import re

def definitions(root):
    d = root / 'port/android'
    options = (d/'Options.java').read_text()
    activity = (d/'SettingsActivity.java').read_text()
    fog = {}
    for name, expr in re.findall(r'(FOG_\w+)\s*=\s*([^,;]+)', options):
        if expr.startswith('"'):
            fog[name] = expr
        else:
            n, _, div = expr.partition('/')
            fog[name] = str(int(n) // int(fog[div] if div else 1))
        activity = activity.replace('Options.'+name, fog[name])
    enabled = set(re.findall(r'k.equals\("(\w+)"\)', options.rsplit('return prefs.getBoolean(k,',1)[1].split(';}')[0]))
    enabled.update(re.findall(r'if\(k.equals\("(\w+)"\)\)return prefs.getBoolean\(k,true\)',options))
    enabled.update(('enhanced','extended'))
    rows = {}
    for title,key in re.findall(r'(?:toggle|effect)\(\w+,"([^"]+)","[^"]*","(\w+)"\);',activity):
        rows[key] = title,0,1,int(key in enabled)
    touch = (d/'TouchMap.java').read_text()
    profile = {}
    for field, method in [('size','Size'), ('gap','Gap')]:
        match = re.search(r'default'+method+r'\(boolean portrait\)\{return portrait\?(\d+):(\d+);',touch)
        profile[field] = tuple(map(int,match.groups()))
        activity = activity.replace('key+"'+field+'"','"'+field+'"').replace(
            'TouchMap.default'+method+'(h>=w)',match[2])
    for title,key,low,high,base in re.findall(r'(?:slider|speedChoices)\(\w+,"([^"]+)","(\w+)",(-?\d+),(-?\d+),(-?\d+)\);',activity):
        rows[key] = title,int(low),int(high),int(base)
    for key, value in re.findall(r'number\("(\w+)",(-?\d+|FOG_\w+)\)',options):
        if key in rows and rows[key][3] != int(fog.get(value,value)):
            raise ValueError(f'{root}: {key} has different menu and engine defaults')
    return rows, profile, fog
