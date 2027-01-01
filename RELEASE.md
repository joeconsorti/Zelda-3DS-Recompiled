# Zelda 3DS Recompiled: Ocarina of Time & Majora's Mask 3D

**Alpha 0.1.4** brings Detailed grass, texture and mod packs, an optional chest shuffle and launcher update checks to both games on Windows and Android. Majora’s Mask 3D also gets a new full-screen name entry screen.

[Watch the one-minute showcase](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.2-alpha/Zelda-3DS-Recompiled-Alpha-0.1.2.mp4) · [Screenshots](https://github.com/joeconsorti/Zelda-3DS-Recompiled#screenshots) · [Source and build instructions](https://github.com/joeconsorti/Zelda-3DS-Recompiled/blob/v0.1.4-alpha/BUILDING.md)

## Downloads

**Each game requires your own legally obtained copy. No game ROMs are included.** Both ports use static recompilation and build game-specific rendering data locally from your dump. Both require Vulkan support. The first launch after an update can take longer while the renderer cache is prepared.

| Game | Android 9+ arm64 | Windows x64 |
| --- | --- | --- |
| Ocarina of Time 3D | [Download APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/OOT3D-Alpha-0.1.4-Android-arm64.apk) | [Download ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/OOT3D-Alpha-0.1.4-Windows-x64.zip) |
| Majora’s Mask 3D | [Download APK](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/MM3D-Alpha-0.1.4-Android-arm64.apk) | [Download ZIP](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/MM3D-Alpha-0.1.4-Windows-x64.zip) |

[Download the optional pack converter](https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.4-alpha/Pack-Converter.zip) · [Read the pack guide](https://github.com/joeconsorti/Zelda-3DS-Recompiled/blob/v0.1.4-alpha/tools/mods/README.md)

## Play

Choose your game and platform from the downloads above. Extract the entire Windows ZIP before running the EXE, or install the Android APK. Open the launcher and select your own compatible, unencrypted cartridge dump. Each title prepares its files locally on first launch. Back up existing saves before trying this alpha.

| Game | Android arm64 | Windows x64 |
| --- | --- | --- |
| Ocarina of Time 3D | US Rev 1 | US Rev 1 |
| Majora’s Mask 3D | US Rev 1 | US Rev 1, compatible European revision with matching program |

## What changed

- **Grass**

  Under **Picture → 3D grass → Grass style**, keep **BOTW Style** for the original look or try **Detailed** for pairs of smooth blades with curved tips. Both styles spend less time ordering distinct roots and can reuse grass placement as the camera moves. Detailed samples each curve less often at midrange. Terrain coverage, distances and density controls stay the same.
- **Texture and data packs**

  Use the desktop converter once for supported Citra and Azahar texture packs or LayeredFS data replacements. Install the resulting game-specific packs through **Mods** on Windows or **Textures & mods** on Android. Executable plugins and code patches are unsupported.
- **Optional chest shuffle**

  Choose **Randomizer** before starting a file. This experimental mode shuffles eligible optional chest rewards and leaves progression items in place. Read the [supported rewards and randomizer credits](https://github.com/joeconsorti/Zelda-3DS-Recompiled/blob/v0.1.4-alpha/tools/mods/randomizers/README.md).
- **Name entry**

  Majora’s Mask 3D uses the single-screen keyboard style from Ocarina of Time 3D.
- **Launcher updates**

  On launch, the home screen checks GitHub in the background. **Recheck** checks again. Choose **Download** to save the matching package after file size and SHA-256 checks. Installation stays manual. You can play offline.
- **Upgrading**

  Download this release directly if you use Alpha 0.1.3 or the private Alpha 0.1.4 preview. The update checker only offers versions newer than the installed version.

## Maps and controls

- Pan and zoom in on 12 Hyrule locations and 20 Termina locations. In Termina the previews reflect the region’s current map state. Travel still requires an activated owl statue.
- View or remap keyboard, mouse and controller bindings under **Settings → Controls**. On Windows press **F2** to open settings. Use the mouse or right stick for first-person aiming. Android also supports motion aiming.
- The Windows build of Majora’s Mask includes timing changes for Clock Town. Frame interpolation stays active when selected.

## Also included

- Single-screen inventories, gear, maps and HUDs with HD lettering, plus a redesigned Bombers’ Notebook in Majora’s Mask.
- Adjustable resolution and field of view, optional frame interpolation, dynamic shadows, ambient occlusion, grass and ground mist.
- Keyboard, mouse and XInput on Windows, with touch and controller support on Android.
- Optional movement assists, dialogue speed choices, local diagnostics and runtime recovery.

To update on Android, install the matching APK over your existing app. On Windows, extract the package into a fresh folder and keep the complete runtime directory next to the EXE. Back up saves before updating.

These are early builds. Windows executables are unsigned. GPU compatibility and performance vary. The checksum file covers all four game downloads and the converter.

## Credits

Both ports build on [DekUI](https://github.com/tgacquin/mm3d-dekui) and [SariaUI](https://github.com/tgacquin/oot3d-sariaui) by tgacquin and contributors. The Hyrule and Termina maps were drawn by [@joeconsorti](https://github.com/joeconsorti). Thanks to the Project Restoration, Citra and Azahar contributors for the work behind the UI and graphics tools. Additional notices are in the source tree.

Unofficial fan project. Original games and trademarks belong to their respective owners. Game dumps, saved games and locally prepared data are not distributed.
