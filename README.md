# Zelda 3DS Recompiled: Ocarina of Time & Majora's Mask 3D

**[Download Alpha 0.1.4](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/tag/v0.1.4-alpha)** · [Watch the showcase](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/Zelda-3DS-Recompiled-Alpha-0.1.2.mp4) · [Quality of life](#quality-of-life-improvements) · [Screenshots](#screenshots) · [Release notes](RELEASE.md) · [Building](BUILDING.md) · [Credits](CREDITS-Alpha.txt)

Two 3DS adventures, each playable on a single screen on Windows and Android. The goal is to keep the look, pacing and feel of the original games. The menus fit the screen you use, text stays legible at higher resolutions, and you can decide how much extra detail the world needs.

Both games use **static recompilation**. Before you play, each port translates code from your copy into native instructions for your CPU. That lets the game logic run directly on your device without the full 3DS emulator that some ports bundle. The custom menus and HUDs build on [SariaUI](https://github.com/tgacquin/oot3d-sariaui) for *Ocarina of Time 3D* and [DekUI](https://github.com/tgacquin/mm3d-dekui) for *Majora’s Mask 3D*.

> [!IMPORTANT]
> **NO GAME ROMS ARE INCLUDED. YOU MUST PROVIDE YOUR OWN LEGALLY OBTAINED COPY OF EACH GAME.**
>
> The launcher prepares code and assets from your cartridge dump. Your device generates and verifies the game-specific material tables, lighting data and shaders on first launch. This can take several minutes and use additional storage. The downloads include original interface artwork and maps. The project’s license grants no rights to the original games or their assets.

## Getting started

1. Back up your saves. Choose the package for your operating system and game under **Assets** on the release page.
2. On Windows x64, extract the whole ZIP into a writable folder and open the game EXE. Leave the runtime folder and DLLs beside it. On Android 9 or later, install the arm64 APK. Both ports require Vulkan support.
3. Select your own compatible unencrypted cartridge image. Let the launcher finish the first local import. Each game uses a separate data directory and its own saves.
4. Choose your graphics and control settings, then start playing.

| Game | Tested import baseline | Windows | Android |
| --- | --- | --- | --- |
| Ocarina of Time 3D | US Rev 1 | [ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/OOT3D-Alpha-0.1.4-Windows-x64.zip) | [APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/OOT3D-Alpha-0.1.4-Android-arm64.apk) |
| Majora’s Mask 3D | US Rev 1 | [ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/MM3D-Alpha-0.1.4-Windows-x64.zip) | [APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/MM3D-Alpha-0.1.4-Android-arm64.apk) |

The Windows Majora’s Mask importer also recognizes a European release when its program matches the supported revision. Regional compatibility is limited. Windows binaries are unsigned. Verify downloads with SHA256SUMS.

Windows stores settings and bindings separately in `%LOCALAPPDATA%\Recompiled\OOT3D\desktop.ini` and `%LOCALAPPDATA%\Recompiled\MM3D\desktop.ini`. Each game copies your old shared profile on first use. Later changes stay with that game.

### Launcher updates

The home screen checks [the latest published release](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/latest) in the background. **Recheck** runs it again. Offline play still works. The check sends no ROM, save, mod or diagnostic data to GitHub.

When **Download** appears, select it to get the matching Windows ZIP or Android APK. The launcher verifies the file size and SHA-256 digest supplied by GitHub before saving it to Downloads. Android 9 asks for a save location. To install, close the game and extract the complete Windows ZIP into a fresh folder, or open the APK on Android. Keep your current Android installation and its app data in place.

## Quality-of-life improvements

Open **Settings** before launch or during play. Use **Play** for movement and dialogue, **Controls** for bindings, **Camera** for looking and aiming, and **Challenge** for difficulty. Each game keeps its own preferences.

### In both games

| Feature | What you can do |
| --- | --- |
| Single-screen menus | Browse items, equipment and maps alongside the game. Assign four item shortcuts and see the equipped items and ammunition on the HUD. |
| Dialogue | Choose **Normal**, **2×** or **Instant** under **Play → Dialogue speed**. Faster text still waits for you at page breaks and choices. Resize the dialogue box and read dialogue, prompts and item counts in HD. |
| HUD | Choose **Stylized** or **Vanilla** buttons and D-pad. With touch controls hidden, show or hide the A and B prompts. Hearts stay still and lose color a quarter at a time, clockwise from the upper right. |
| Navigation | Pan and zoom the illustrated world maps, select landmarks for area previews and switch floors on dungeon maps. Drag and use the wheel with a mouse, or drag and pinch on a touchscreen. |
| Movement | Roll dash starts on. Enable manual jumping, burst forward while swimming or hop while climbing. Tune ground speed, climbing speed, roll speed and roll animation separately. |
| Items and combat | Cycle arrow types with **L/R** while aiming the bow. Keep the camera in third person after placing a Bombchu. Swap the shoulder button rows. |
| Camera | Look around with a free camera. Set field of view, distance, sensitivity, acceleration, deceleration and axis inversion. Choose how the camera returns after an obstacle and how it frames conversations. |
| Sound and hints | Silence the low-health warning, hide Sheikah Stones, set game volume or mute without losing your volume setting. Adjust rumble strength on supported devices. |
| Optional challenges | Set damage taken from 1× to 16×, reduce the benefit of double defense or lose rupees on death. Set how many hearts red potions, blue potions and bottled fairies restore. Disable fairy healing and revival, or turn off heart, rupee, magic, ammo and fairy drops individually. |

### Ocarina of Time 3D

- **Resume at area entrance** starts you at the entrance to the area where you saved. Kokiri Forest and dungeons keep their usual starts. Turn this off to use the original loading rules everywhere.
- **D-pad shortcuts** put the Iron Boots on Left, Hover Boots on Down, the Ocarina on Right and Navi on Up.
- **Quiet Navi** silences unsolicited reminders. You can also set echo volume and choose **Light** or **Heavy** HD lettering.
- **Hyrule map** has 12 selectable locations with illustrated previews. On Android, you can also switch to a dual-screen layout or add a shortcut to the original lower screen.

### Majora’s Mask 3D

- **Bombers’ Notebook** brings schedules and quest tracking into the single-screen menu. You can stop the Bombers from approaching you unprompted and still play their challenge.
- **Termina map** has 20 locations, filters, local stamps and owl destinations for the Song of Soaring. Each region and its preview reflect the current cycle’s temple clears. Once that file has all four boss remains, the map stays restored across cycles. Travel still requires an activated owl.
- **D-pad shortcuts** put the Goron, Zora and Deku masks on Up, Left and Down. Press Right for the instrument or ZR + Right for Tatl.
- **Clock and songs** let you use a compact clock beside the minimap, resize the clock, speed up time or freeze it in temples and boss rooms. The classic Song of Double Time skips to the next dawn or dusk.
- **Classic saving** takes effect after your next Song of Time save. An owl save returns you to the title and loads once, then the cycle save takes over. You can also awaken owls with a sword or stick and skip the owl tutorial.
- **HUD and text** let you resize, fade or hide the minimap, adjust HD text resolution and move the dialogue box vertically. Choose the system language, English, French or Spanish for the next launch.
- **Camera and aiming** include a separate cutscene field of view, camera offsets for each form, an option to keep the free-camera distance, first-person sensitivity, acceleration and deceleration controls, and firing with R.
- **Extra challenges** let you raise purchase prices up to 3× and choose normal game over, a six-hour penalty or a moon crash.

### Picture and performance

- Expand the view to fit your display. Choose the original rendering resolution or increase it up to 6×. Adjust draw distance for scenery and actors, and turn menu animations on or off.
- Use **Maximum** frame interpolation for smoother motion between game frames, or turn it off. The optional counter separates game frames, interpolated frames and total output.
- Adjust directional shadow resolution and intensity, ambient occlusion, edge smoothing (FXAA) and bloom. Majora’s Mask also offers an occlusion-only view for checking shadows. Tune fog coverage, density, height and distance, plus nearby and distant grass density, range and wind strength.

### Grass, texture packs and randomizers

- Open **Picture → 3D grass → Grass style** to choose **BOTW Style** (the default) or **Detailed**. Detailed pairs long, smoothly arched leaves with shorter blades. Some tips curl back toward the soil. Both styles use the same terrain, density, distance, and wind settings. Detailed keeps the closest curves smooth and uses fewer triangles farther away. See the [grass benchmark](tools/grass/README.md) for a repeatable performance test.
- Convert existing **Citra / Azahar** textures and compatible **LayeredFS** data mods with the [desktop converter](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/Pack-Converter.zip). Install the resulting packs through **Mods** on Windows or **Textures & mods** on Android. See the [pack guide](tools/mods/README.md) for supported formats, priorities and instructions for creating your own packs.
- Choose **Randomizer** before starting a file to [shuffle optional chest rewards](tools/mods/randomizers/README.md). Each seed has separate slots. Use **Start game** for normal saves. Progression and quest rewards stay in place.

### Controls by platform

- **Windows** supports keyboard and mouse and XInput controllers. Choose WASD or arrow-key movement, swap mouse buttons and adjust mouse sensitivity. Use **F1** to release the mouse, **F2** for Settings and **F11** for fullscreen. Menus release the pointer automatically.
- **Android** supports touch, controllers, an attached mouse and motion aiming on compatible devices. Drag on the right to look around. Adjust gyro sensitivity and inversion, or change the touch layout, button spacing, size, opacity, item icons, floating stick, D-pad and vibration. You can also hide touch controls entirely.
- **Both platforms** support first-person aiming with a mouse or right stick, separate movement and camera dead zones, adjustable trigger thresholds and editable keyboard, mouse and controller bindings.

### Changing the controls

On Windows, press **F2**, open **Controls** and choose **Edit bindings**. Select a row, then press the new key, mouse button or controller button. Switch devices with Tab or the shoulder buttons. Escape cancels capture. F1, F2, F11 and the two-stick settings shortcut stay available. On Android, open **Settings → Controls** and choose **Controller bindings** or **Keyboard and mouse bindings**. Resetting a device leaves the other device’s assignments alone.

### Windows defaults

| Action | Control |
| --- | --- |
| Move and look | WASD and mouse |
| Use items | 1 through 4 |
| Target | Space or right click |
| With manual jump on | Space jumps, Left Alt or right click targets |
| Confirm and back | E or Enter, Q or Backspace |
| Start and Select | Escape and backtick |
| Release mouse, settings, fullscreen | F1, F2, F11 |

For more bindings, see READ-ME.txt in the Windows download. Windows keeps the current diagnostic ZIP beside the EXE when the folder is writable. Android has a **Save ZIP** button. If a session stops, record what happened and share the diagnostic report privately after reviewing its contents. Keep your cartridge image, local imports and saves out of issues.

## Screenshots

Select any screenshot to open it at full size.

| Ocarina of Time 3D | Majora’s Mask 3D |
| --- | --- |
| [![Link on the path to Hyrule Castle with numbered item slots and a minimap][oot-hyrule-field]][oot-hyrule-field]<br>**Hyrule Field** · Widescreen view and item labels that follow your bindings. | [![Link crossing the bridge into Termina Field at sunrise with all three days on the clock][mm-termina-field]][mm-termina-field]<br>**Termina Field** · A three-day clock, D-pad shortcuts and a redesigned minimap. |
| [![Sunlight and low mist over the grass beneath a Kokiri Forest walkway][oot-kokiri-forest]][oot-kokiri-forest]<br>**Kokiri Forest** · 3D grass and ground mist beneath the walkways. | [![Epona grazing among shafts of blue light and long shadows in the forest][mm-forest]][mm-forest]<br>**The opening ride** · Directional shadows across the forest floor. |
| [![The item grid, four shortcuts and a Deku Stick preview on one screen][oot-items]][oot-items]<br>**Items** · Assign shortcuts without leaving the inventory. | [![The Postman’s Hat selected in the mask grid with a 3D preview and description][mm-masks]][mm-masks]<br>**Masks** · Browse masks, read descriptions and preview each selection. |
| [![The new Hyrule map with Kokiri Forest selected and all 12 locations revealed in a menu test][oot-hyrule-map]][oot-hyrule-map]<br>**Hyrule** · Pan across the map and zoom in on landmarks. | [![Clock Town selected on the new Termina map with owl status in the sidebar][mm-termina-map]][mm-termina-map]<br>**Termina** · See each region change as you lift its curse. With all four boss remains, the map stays restored across cycles. |

<details>
<summary><strong>Gear, the Bombers’ Notebook, dungeon maps, dialogue and settings</strong></summary>

| Ocarina of Time 3D | Majora’s Mask 3D |
| --- | --- |
| [![The Kokiri Tunic preview beside equipment, medallions and Spiritual Stones][oot-gear]][oot-gear]<br>**Gear** · Review equipment and quest progress together. | [![Anju’s entry next to the three-day schedule in the Bombers’ Notebook][mm-notebook]][mm-notebook]<br>**Bombers’ Notebook** · Read event notes alongside the three-day schedule. |
| [![Dungeon map with the first floor selected and collected gear on the left][oot-deku-tree]][oot-deku-tree]<br>**Inside the Deku Tree** · Switch floors and check dungeon gear. | [![Woodfall Temple floor plan with room markers and the key count][mm-woodfall]][mm-woodfall]<br>**Woodfall Temple** · Follow room markers and check key counts in HD. |
| [![Link talking to a Kokiri about his fairy in a widescreen dialogue box][oot-dialogue]][oot-dialogue]<br>**HD dialogue** · Choose light or heavy lettering. | [![Skull Kid speaking to Tatl and Tael in the opening forest][mm-dialogue]][mm-dialogue]<br>**Text speed** · Set the dialogue speed to Normal, 2× or Instant. |
| [![Windows Picture settings for grass, shadows, ambient occlusion, resolution and frame interpolation][oot-picture-settings]][oot-picture-settings]<br>**Windows picture settings** · Adjust resolution, ambient occlusion and frame interpolation. | [![Windows Play settings with dialogue speed, roll dash, manual jump and movement speed options][mm-play-settings]][mm-play-settings]<br>**Windows play settings** · Toggle roll dash and manual jump, or adjust movement speeds. |

</details>

[oot-hyrule-field]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-hyrule-field.jpg
[mm-termina-field]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/mm-termina-field.jpg
[oot-kokiri-forest]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-kokiri-forest.jpg
[mm-forest]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/mm-forest.jpg
[oot-items]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-items.png
[mm-masks]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/mm-masks.jpg
[oot-hyrule-map]: docs/hyrule-map.jpg
[mm-termina-map]: docs/termina-map.jpg
[oot-gear]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-gear.png
[mm-notebook]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/mm-notebook.jpg
[oot-deku-tree]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-deku-tree.png
[mm-woodfall]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/mm-woodfall.png
[oot-dialogue]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-dialogue.jpg
[mm-dialogue]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/mm-dialogue.jpg
[oot-picture-settings]: https://raw.githubusercontent.com/joeconsorti/Zelda-3DS-Recompiled/dc01343b536a5d169f3a3e2c572af8a3c3c3c787/oot-picture-settings.png
[mm-play-settings]: docs/mm-play-settings.png

## How the ports work

The importers verify your copy and prepare native code and asset caches locally. Vulkan handles rendering. Gameplay runs on compiled code. If execution reaches a missing instruction, the runtime can handle a short, verified sequence and return to a known compiled address. This emergency path has strict limits on instruction count, memory access and frequency. An unknown operation or an invalid memory access still stops the session and produces a diagnostic report.

The repository separates each title’s game-specific logic. The Windows host consumes the Android implementations and settings definitions.

| Directory | Contents |
| --- | --- |
| [sariaui-android](sariaui-android) | Ocarina of Time 3D, shared build tools and selected SariaUI components |
| [Termina134](Termina134) | Majora’s Mask 3D and selected DekUI components |
| [Windows](Windows) | Desktop launchers, input, rendering adapters, parity checks and packaging |

## Acknowledgements and licensing

**[DekUI](https://github.com/tgacquin/mm3d-dekui) and [SariaUI](https://github.com/tgacquin/oot3d-sariaui)** by tgacquin and contributors are the foundations of this project. The Majora’s Mask integration started from DekUI v2.0.0. Thanks also to [Project Restoration](https://github.com/leoetlino/project-restoration), Citra and Azahar contributors.

The project owner created the Hyrule, cursed Termina and restored Termina illustrations and the launcher artwork. The illustrations remain separate from the software license. Do not assume permission for separate reuse. See the [map credit](Termina134/static-recomp/port/android/map/CREDITS.txt), [font notices](Windows/fonts/NOTICES.txt) and component notices.

See [LICENSE](LICENSE) and individual source notices for the GPL terms. Third-party components retain their respective licenses. This is an unofficial fan project. The original games and trademarks belong to their respective owners.
