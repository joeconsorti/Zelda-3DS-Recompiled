# Zelda 3DS Recompiled: Ocarina of Time & Majora's Mask 3D

**Alpha 0.1.1** adds original maps of Hyrule and Termina to both the Windows x64 and Android arm64 ports. In Majora’s Mask 3D, each region on the map changes as you lift its curse. Once you collect all four boss remains, the entire map stays restored on that save, even after the Song of Time.

[Watch the one-minute showcase](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.1-alpha/Zelda-3DS-Recompiled-Alpha-0.1.1.mp4) · [Screenshots](https://github.com/joeconsorti/Zelda-3DS-Recompiled#screenshots) · [Source and build instructions](https://github.com/joeconsorti/Zelda-3DS-Recompiled/blob/v0.1.1-alpha/BUILDING.md)

## Downloads

**Each game requires your own legally obtained copy. No game ROMs are included.** Both ports use static recompilation and build game-specific rendering data locally from your dump. Both require Vulkan support. The first launch after an update can take longer while the renderer cache is prepared.

| Game | Android 9+ arm64 | Windows x64 |
| --- | --- | --- |
| Ocarina of Time 3D | [Download APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.1-alpha/OOT3D-Alpha-0.1.1-Android-arm64.apk) | [Download ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.1-alpha/OOT3D-Alpha-0.1.1-Windows-x64.zip) |
| Majora’s Mask 3D | [Download APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.1-alpha/MM3D-Alpha-0.1.1-Android-arm64.apk) | [Download ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.1-alpha/MM3D-Alpha-0.1.1-Windows-x64.zip) |

## Play

Download the package for your game and platform below. Extract the entire Windows ZIP before running the EXE, or install the Android APK. Open the launcher and select your own compatible, unencrypted cartridge dump. Each title prepares its files locally on first launch. Back up existing saves before trying this alpha.

| Game | Android arm64 | Windows x64 |
| --- | --- | --- |
| Ocarina of Time 3D | US Rev 1 | US Rev 1 |
| Majora’s Mask 3D | US Rev 1 | US Rev 1, compatible European revision with matching program |

## What changed

- Pan and zoom in on 12 Hyrule locations and 20 Termina locations. In Termina the previews reflect the region’s current map state. Travel still requires an activated owl statue.
- Find **Normal**, **2×** and **Instant** at the top of **Settings → Play → Dialogue speed**. Page breaks and dialogue choices still wait for input.
- View or remap keyboard, mouse and controller bindings under **Settings → Controls**. On Windows press **F2** to open settings. Use the mouse or right stick for first-person aiming. Android also supports motion aiming.
- The Windows build of Majora’s Mask includes timing changes for Clock Town. Frame interpolation stays active when selected.

## Also included

- Single-screen inventories, gear, maps and HUDs with HD lettering, plus a redesigned Bombers’ Notebook in Majora’s Mask.
- Adjustable resolution and field of view, optional frame interpolation, dynamic shadows, ambient occlusion, grass and ground mist.
- Keyboard, mouse and XInput on Windows, with touch and controller support on Android.
- Optional movement assists, dialogue speed choices, local diagnostics and runtime recovery.

To update on Android, install the matching APK over your existing app. On Windows, extract the package into a fresh folder and keep the complete runtime directory next to the EXE. Back up saves before updating.

These are early builds. Windows executables are unsigned. GPU compatibility and performance vary. The checksum file covers all four downloads.

## Credits

Both ports build on [DekUI](https://github.com/tgacquin/mm3d-dekui) and [SariaUI](https://github.com/tgacquin/oot3d-sariaui) by tgacquin and contributors. The Hyrule and Termina maps were drawn by [@joeconsorti](https://github.com/joeconsorti). Thanks to the Project Restoration, Citra and Azahar contributors for the work behind the UI and graphics tools. Additional notices are in the source tree.

Unofficial fan project. Original games and trademarks belong to their respective owners. Game dumps, saved games and locally prepared data are not distributed.
