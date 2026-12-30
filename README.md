# Zelda 3DS Recompiled: Ocarina of Time & Majora's Mask 3D

**[Alpha 0.1.0 downloads](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/tag/v0.1.0-alpha)** · [Release notes](RELEASE.md) · [Building](BUILDING.md) · [Credits](CREDITS-Alpha.txt)

Two 3DS adventures, each playable on a single screen on Windows and Android. The goal is to keep the look, pacing and feel of the original games. The menus fit the screen you use, text stays legible at higher resolutions, and you can decide how much extra detail the world needs.

## Getting started

1. Back up your saves. Choose the package for your operating system and game under **Assets** on the release page.
2. On Windows x64, extract the whole ZIP into a writable folder and open the game EXE. Leave the runtime folder and DLLs beside it. On Android 9 or later, install the arm64 APK. Both ports require Vulkan support.
3. Select your own compatible unencrypted cartridge image. Let the launcher finish the first local import. Each game uses a separate data directory and its own saves.
4. Choose your graphics and control settings, then start playing.

| Game | Tested import baseline | Windows | Android |
| --- | --- | --- | --- |
| Ocarina of Time 3D | US Rev 1 | [ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.0-alpha/OOT3D-Alpha-0.1.0-Windows-x64.zip) | [APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.0-alpha/OOT3D-Alpha-0.1.0-Android-arm64.apk) |
| Majora’s Mask 3D | US Rev 1 | [ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.0-alpha/MM3D-Alpha-0.1.0-Windows-x64.zip) | [APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.0-alpha/MM3D-Alpha-0.1.0-Android-arm64.apk) |

The Windows Majora’s Mask importer also recognizes a European release when its program matches the supported revision. Regional compatibility is limited. Windows binaries are unsigned. Verify downloads with SHA256SUMS.

## What changes in play

- Browse gear, inventory, masks and maps from a unified menu. Zoom and pan the illustrated maps, check dungeon floors and plan your next trip with the Bombers’ Notebook.
- Adjust the field of view, resolution, grass, shadows, ground mist, ambient occlusion and frame interpolation. Interpolation affects presentation. The game logic keeps its own timing.
- Read dialogue in HD, change the text speed and customize the HUD. Choose movement assists, including optional manual jumping.
- Use touch or a controller on Android. Windows supports XInput and keyboard and mouse. Bindings can be changed in settings.

### Windows defaults

| Action | Control |
| --- | --- |
| Move and look | WASD and mouse |
| Use items | 1 through 4 |
| Confirm and back | E or Enter, Q or Backspace |
| Start and Select | Escape and backtick |
| Release mouse, settings, fullscreen | F1, F2, F11 |

For more bindings, see READ-ME.txt in the Windows download. If a session stops, record what happened and share the diagnostic report privately after reviewing its contents. Keep your cartridge image, local imports and saves out of issues.

## How the ports work

Both projects use ahead-of-time compilation during local preparation, platform-specific runtime code, Vulkan rendering and fallback paths for unsupported operations. The importers verify compatible inputs and build private execution and asset caches. The repository separates each title’s game-specific logic. The Windows host consumes the Android implementations and settings definitions.

| Directory | Contents |
| --- | --- |
| [sariaui-android](sariaui-android) | Ocarina of Time 3D, shared build tools and selected SariaUI components |
| [Termina134](Termina134) | Majora’s Mask 3D and selected DekUI components |
| [Windows](Windows) | Desktop launchers, input, rendering adapters, parity checks and packaging |

## Acknowledgements and licensing

**[DekUI](https://github.com/tgacquin/mm3d-dekui) and [SariaUI](https://github.com/tgacquin/oot3d-sariaui)** by tgacquin and contributors are the foundations of this project. The Majora’s Mask integration started from DekUI v2.0.0. Thanks also to [Project Restoration](https://github.com/leoetlino/project-restoration), Citra and Azahar contributors.

**Majora’s Map by Nerrel** is used with permission. The supplied Hyrule illustration, fan maps and launcher artwork remain separate from the software license. Do not assume permission for separate reuse. See the [map credit](Termina134/static-recomp/port/android/map/CREDITS.txt), [font notices](Windows/fonts/NOTICES.txt) and component notices.

See [LICENSE](LICENSE) and individual source notices for the GPL terms. Third-party components retain their respective licenses. This is an unofficial fan project. The original games and trademarks belong to their respective owners.
