# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile the numeric release settings consumed by the shared Android readers."""
import configparser
import json
import math
from pathlib import Path


def layouts(folder):
    settings = configparser.RawConfigParser()
    settings.optionxform = str
    root = Path(__file__).resolve().parents[2] / 'src/oot3d/defaults'
    with (root / 'presentation.ini').open() as file:
        settings.read_file(file)
    with (folder / 'layout.inc').open('w') as out:
        for section in ('BossChallenge', 'DeathMenu', 'FileSelect', 'HDNumbers', 'HUD',
                        'Ocarina', 'PausePrompts', 'PauseScreen', 'SaveMenu', 'Textboxes', 'TitleScreen'):
            for key, value in settings.items(section):
                number = float({'true': '1', 'false': '0', 'thin': '0', 'bold': '1'}.get(value, value))
                if not math.isfinite(number):
                    raise ValueError(key)
                name = section + '/' + key.replace('\\', '/')
                out.write('{' + json.dumps(name) + ',' + repr(number) + 'f},\n')
    with (folder / 'outlines.inc').open('w') as out:
        for name, field in [('map-cutout', 'frameCut'), ('world-map-outline', 'outline.cut')]:
            data = json.loads((root / ('oot3d-' + name + '.json')).read_text())
            for side in ('left', 'top', 'right', 'bottom', 'feather', 'rounding'):
                if side in data:
                    owner = 'outline' if side in ('feather', 'rounding') else field
                    out.write(f'{owner}.{side} = {data[side]};\n')
            out.write(field + '.hole = {\n')
            for x, y in data['points']:
                out.write(f'    {{{float(x)}f,{float(y)}f}},\n')
            out.write('};\n')
