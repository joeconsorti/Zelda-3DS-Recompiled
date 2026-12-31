# Zelda 3DS Recompiled: Ocarina of Time & Majora's Mask 3D

**[Download Alpha 0.1.2](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/tag/v0.1.2-alpha)** · [Watch the showcase](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/Zelda-3DS-Recompiled-Alpha-0.1.2.mp4) · [Screenshots](#screenshots) · [Release notes](RELEASE.md) · [Building](BUILDING.md) · [Credits](CREDITS-Alpha.txt)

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
| Ocarina of Time 3D | US Rev 1 | [ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/OOT3D-Alpha-0.1.2-Windows-x64.zip) | [APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/OOT3D-Alpha-0.1.2-Android-arm64.apk) |
| Majora’s Mask 3D | US Rev 1 | [ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/MM3D-Alpha-0.1.2-Windows-x64.zip) | [APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/MM3D-Alpha-0.1.2-Android-arm64.apk) |

The Windows Majora’s Mask importer also recognizes a European release when its program matches the supported revision. Regional compatibility is limited. Windows binaries are unsigned. Verify downloads with SHA256SUMS.

Windows stores settings and bindings separately in `%LOCALAPPDATA%\Recompiled\OOT3D\desktop.ini` and `%LOCALAPPDATA%\Recompiled\MM3D\desktop.ini`. Each game copies your old shared profile on first use. Later changes stay with that game.

## What changes in play

- Browse gear, inventory, masks and maps from a unified menu. Zoom and pan the illustrated maps, check dungeon floors and plan your next trip with the Bombers’ Notebook.
- Adjust the field of view, resolution, grass, shadows, ground mist, ambient occlusion and frame interpolation. Interpolation affects presentation. The game logic keeps its own timing.
- Read dialogue in HD and customize the HUD. Choose movement assists, including optional manual jumping.
- On Android and Windows, open **Settings → Play → Dialogue speed** and choose **Normal**, **2×** or **Instant**. You still control when to advance pages and answer questions.
- Use touch or a controller on Android. Windows supports XInput and keyboard and mouse. Bindings can be changed in settings.

### Changing the controls

On Windows, press **F2**, open **Controls** and choose **Edit bindings**. Select a row, then press the new key, mouse button or controller button. Switch devices with Tab or the shoulder buttons. Escape cancels capture. F1, F2, F11 and the two-stick settings shortcut stay available. On Android, open **Settings → Controls** and choose **Controller bindings** or **Keyboard and mouse**. Resetting a device leaves the other device’s assignments alone.

In first person, use the mouse or the right stick to aim. Android also supports motion aiming on devices with compatible sensors. Touch input remains available on Android.

### Windows defaults

| Action | Control |
| --- | --- |
| Move and look | WASD and mouse |
| Use items | 1 through 4 |
| Confirm and back | E or Enter, Q or Backspace |
| Start and Select | Escape and backtick |
| Release mouse, settings, fullscreen | F1, F2, F11 |

For more bindings, see READ-ME.txt in the Windows download. If a session stops, record what happened and share the diagnostic report privately after reviewing its contents. Keep your cartridge image, local imports and saves out of issues.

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

Both projects use ahead-of-time compilation during local preparation, platform-specific runtime code, Vulkan rendering and fallback paths for unsupported operations. A limited interpreter handles certain missing branch targets. The importers verify compatible inputs and build private execution and asset caches. The repository separates each title’s game-specific logic. The Windows host consumes the Android implementations and settings definitions.

| Directory | Contents |
| --- | --- |
| [sariaui-android](sariaui-android) | Ocarina of Time 3D, shared build tools and selected SariaUI components |
| [Termina134](Termina134) | Majora’s Mask 3D and selected DekUI components |
| [Windows](Windows) | Desktop launchers, input, rendering adapters, parity checks and packaging |

## Acknowledgements and licensing

**[DekUI](https://github.com/tgacquin/mm3d-dekui) and [SariaUI](https://github.com/tgacquin/oot3d-sariaui)** by tgacquin and contributors are the foundations of this project. The Majora’s Mask integration started from DekUI v2.0.0. Thanks also to [Project Restoration](https://github.com/leoetlino/project-restoration), Citra and Azahar contributors.

The project owner created the Hyrule, cursed Termina and restored Termina illustrations and the launcher artwork. The illustrations remain separate from the software license. Do not assume permission for separate reuse. See the [map credit](Termina134/static-recomp/port/android/map/CREDITS.txt), [font notices](Windows/fonts/NOTICES.txt) and component notices.

See [LICENSE](LICENSE) and individual source notices for the GPL terms. Third-party components retain their respective licenses. This is an unofficial fan project. The original games and trademarks belong to their respective owners.
