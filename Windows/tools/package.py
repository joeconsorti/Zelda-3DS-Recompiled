# SPDX-License-Identifier: GPL-2.0-or-later
"""Package only the allowlisted host files from a fresh private build."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from hashlib import sha256
from channel import versions, RELEASE, build as android_revision
from stage import PYTHON, verified
import sys

def package(build, python_zip, output):
    output.mkdir(parents=True, exist_ok=True)
    # Refuse to relabel a staged build after either Android revision changes.
    for game in versions():
        staged = (build/game/'runtime/session_log.py').read_text().splitlines()
        if 'BUILDS = '+repr(versions()) not in staged:
            raise ValueError(f'{game} staged runtime version does not match the current sources')
    with ZipFile(verified(python_zip,PYTHON)) as python:
        runtime = {name:sha256(python.read(name)).digest() for name in python.namelist()}
    for game, release in versions().items():
        base = build/game
        extra = ("  C is ZL and Ctrl is ZR. For new files type a name (1-8 printable ASCII\n  characters) and press Enter, or use Start." if game=="MM3D" else "")
        map_help = ("""  On the Termina map, use X / Y (2 / 3) to filter or stamp and the D-pad
  to cycle locations. Use the Song of Soaring for travel. Select an active
  owl and confirm. Local map stamps are saved separately from game saves.
""" if game=="MM3D" else "")
        region = 'US or European' if game == 'MM3D' else 'US'
        exe = game+'.exe'
        names = [exe, 'play.dll','localglsl.dll','probe.dll','converter.dll','LICENSE.txt','runtime/port.zip',
                 'runtime/prepare.py','runtime/session_log.py','runtime/release_update.py',*['runtime/'+key for key in runtime]]
        if game == 'MM3D':
            names.append('runtime/plates.zip')
            with ZipFile(base/'runtime/plates.zip') as ui:
                if set(ui.namelist())!={'1','2','3','4','11'} or ui.testzip():
                    raise ValueError('Invalid menu sheet archive')
        for key,digest in runtime.items():
            if key != 'python314._pth' and sha256((base/'runtime'/key).read_bytes()).digest()!=digest:
                raise ValueError('Modified Windows runtime component: '+key)
        out = output/f'{game}-{release}-Windows-x64.zip'
        with ZipFile(out, 'x', ZIP_DEFLATED) as z:
            z.write(Path(__file__).resolve().parents[2]/"CREDITS-Alpha.txt",game+"/CREDITS.txt")
            z.write(Path(__file__).resolve().parents[1]/"fonts/NOTICES.txt",game+"/FONT-LICENSES.txt")
            for notice in ("Runtime.txt","Windows.txt","ImGui.txt","Compiler.txt"):
                z.write(Path(__file__).resolve().parents[2]/"notices"/notice,game+"/licenses/"+notice)
            for name in names:
                z.write(base/name, game+'/'+name)
            z.writestr(game+'/READ-ME.txt', f'''{game} Windows x64 | {RELEASE} | Android base {android_revision(game)}

Extract the entire folder before opening {exe}. This unsigned development
build needs a Vulkan 1.1 capable graphics driver and Windows x64. It runs
offline. No separate Python installation or Android device is required.

Launch
  Open {exe}. You can adjust settings before starting your game.
  Choose Start game to verify an existing import and play.
  First launch: choose your own supported {region} Rev 1 plaintext .cci or
  .3ds. Allow several minutes and 4 GB of temporary disk space.
  Use the US revision for the tested gameplay path.
  The game runs without a console. Close the game window with Alt+F4.

Controls
  Settings             F2                         Press both sticks
  Move                 WASD                       Left stick
  Camera               Mouse (raw movement)       Right stick
  Start / Select       Esc / backtick (grave)     Start / Back
  Item I / X / Y / II  1 / 2 / 3 / 4              {("RT+X / X / Y / RT+Y" if game=="MM3D" else "LT / X / Y / RT")}
  Action / confirm     E or Enter                 A
  Sword / back         Q, Backspace or left click B
  Target / L           Space or right click       Left bumper
  Shield / R           Shift                      Right bumper
  D-pad                Arrow keys                 D-pad
  Lower-screen prompt  Tab                        Click right stick
  Toggle mouse look    F1
  Toggle fullscreen    F11
  With manual jump enabled, Space jumps and Left Alt takes over targeting.
  Mouse look hides the pointer and keeps it inside the game window.
  Open a menu or map, press F1 or switch windows to release it.
  Controller support uses XInput (player one).
{extra}

Settings
  Interpolation defaults to Maximum and follows your monitor refresh rate.
  Open Settings with F2, the window menu (Alt+Space), or both stick buttons.
  Switch sections with Tab or the bumpers. Use Page Up / Page Down, the
  wheel or X / Y to scroll. Navigate with arrows or D-pad.
  Enter expands a group. Space toggles it. Left and right adjust values.
  Select Done, press F2 or use Escape or B to save and resume.
  Settings live in %LOCALAPPDATA%\\Recompiled\\{game}\\desktop.ini.
  The first launch copies any old shared profile. Edits affect only this game.
  Home resets the selected setting.
  Use the status strip to toggle interpolation or export a session report.
  Open Picture to change the rendering resolution or hide frame counts.
  Controls offers mouse sensitivity, an arrow-key movement option, mouse
  button swap, stick dead zones, trigger threshold and controller rumble.
  Roll dash starts enabled. Manual jump is optional under Play.

Maps
  Drag with the left mouse button to pan. Use the wheel to zoom.
{map_help}
Data and reports
  %LOCALAPPDATA%\\Recompiled\\{game}\\data          locally converted data
  %LOCALAPPDATA%\\Recompiled\\{game}\\saves         Windows saves

  Send {game}-diagnostics.zip beside {exe} if the game freezes.
  The ZIP updates during play and survives a forced close. A new launch
  moves the last report to {game}-diagnostics.previous.zip.
  Failed or interrupted sessions are also kept on the next launch in
  {game}-diagnostics.last-failure.zip. If {game}-crash.txt appears beside
  the EXE with the same timestamp, include it with your report.
  Extract to a writable folder. If Windows blocks writing there, a message
  gives the fallback report path.
  Keep backups of important saves. Avoid running two copies at once.
  The diagnostic ZIP records the session result and recovery events.
  It does not contain saves or cartridge files.
  For a verification-only run: {exe} --verify
  To play a custom import: {exe} --verify --play --output "D:\\Games\\{game}\\data"

Tested with automated input on Wine. Hardware, long sessions and full-game
compatibility remain unverified. The window covers picture, effects, sound,
controls and gameplay options. This is an early Windows gameplay build.
''')
        with ZipFile(out) as z:
            if z.testzip() is not None:
                raise ValueError('ZIP integrity failure')
        print(sha256(out.read_bytes()).hexdigest(),out.name)

if __name__ == '__main__':
    package(*map(Path,sys.argv[1:]))
