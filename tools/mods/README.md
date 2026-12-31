# Texture and data packs

Both games use the same pack format on Android and Windows. Each pack targets **one game** and the local import layout used to author it. A matching pack works on either platform. Use a build with the Mods button on Windows or Textures & mods on Android.

## Convert existing 3DS packs

Start with a local import from your own game. Conversion runs once on a computer. You can install the resulting parts on Windows or transfer them to Android. Use the same title and import version on both devices. Keep the original pack available if you change versions.

On Windows, install Python 3.10 or newer with Tk. Open PowerShell in the toolkit folder and run the following commands.

```powershell
py -m pip install "Pillow>=10" numpy cityhash
py import_pack.pyw
```

1. Choose the game. The converter looks for its Windows data folder automatically. For a custom installation select the folder that contains `assets.pack` for OOT3D, or both `pack` and `scene.bin` for MM3D.
2. Select an extracted texture pack, an extracted mod folder containing `romfs`, or a ZIP. Choose just one title and one pack per conversion. For other archive types, unpack them first.
3. Choose **1024 px** for smaller files or **2048 px** for more detail. Click **Convert** and name a new output folder. The converter writes uncompressed RGBA with mipmaps. Leave extra disk space for large HD packs.
4. Read `conversion.txt` for the number of matched replacements, unsupported files and missing matches. Install **every** numbered `.zmod` part using the steps below. Keep the report for troubleshooting. No manual image renaming is necessary.

You can also run the converter without the graphical tool. Replace `oot` and `OOT3D` with `mm` and `MM3D` for Majora’s Mask.

```powershell
$data = "$env:LOCALAPPDATA\Recompiled\OOT3D\data"
py zmod.py oot $data import .\ExistingPack.zip .\Converted --max-size 2048
py zmod.py oot $data import .\ExistingMod .\ConvertedMod
py zmod.py oot $data names > TextureNames.txt
```

### Compatibility

- **Citra and Azahar**. Matches legacy decoded and newer raw CityHash64 texture IDs for the prepared scene textures. The `names` command lists both sets of names next to their native targets. Supported files include `tex1_64x64_0123456789ABCDEF_12.png` and `tex1_64x64_0123456789ABCDEF_12_mip0.dds`. Use a PNG or a DDS format readable by the installed Pillow version. The converter reads `pack.json` aliases, `use_new_hash` and `flip_png_files`. It builds fresh mipmaps from the base image. Separately supplied lower levels are ignored. Extra material maps, a replacement for a texture outside the prepared catalog, and emulator-specific effects may have no match.
- **LayeredFS**. Select a folder **above** `romfs`. The converter recognizes nested title folders and supported data replacements with the original unpacked size and structure. It can unwrap matching LzS files. See the extension list below.
- **Code changes**. A 3DS plugin, ExeFS patch, cheat or script cannot run as native Windows or Android code. The tool skips binary patches such as `code.ips` and `.3gx`. Avoid installing a mod's data in isolation if it depends on one of these. Review reports before playing.
- **Randomizer**. The [launcher chest shuffle](randomizers/README.md) works without a pack.

## Install a pack

1. Close the game and download a trusted `.zmod` file for your title. If it arrives in a ZIP, extract the pack first.
2. On **Windows**, choose **Mods** in the launcher. Copy the pack into that folder, next to any other packs. For a custom data directory, use a `textures` folder beside `data` and `saves`. On **Android**, choose **Textures & mods → Import** and select the pack.
3. Start the game. For overlapping entries the last filename in byte order wins. Use names such as `10-Landscape.zmod` and `20-Roofs.zmod` to control priority.
4. To disable a pack, rename it to `.zmod.off` on Windows or tap the file and choose **Disable** on Android. Restart to apply changes. Close the game before moving or replacing packs.

The loader leaves the game import and saves in their original folders. It skips packs with a mismatched title, invalid structure or failed import checks. Each pack can contain up to 32,768 entries and use up to 1 GiB. The loader maps up to 96 GiB of packs per session. Device storage and graphics memory can impose lower practical limits. The converter automatically splits large collections into parts. If a frame cannot fit a replacement in the graphics cache, it uses the original image for that frame.

These are data overlays. Install content from trusted authors and back up saves before testing gameplay changes. Malformed game data can still crash the game. An import check only verifies basic compatibility. It cannot guarantee that a mod is safe.

## Create a pack

Use Python 3.10 or later and Pillow 9.1 or later. Run the examples in PowerShell from the folder containing `zmod.py`. Supply a local import made from your own game. The example uses OOT3D. For MM3D change `oot` to `mm` and `OOT3D` to `MM3D`.

```powershell
py -m pip install "Pillow>=9.1"
$game = "oot"
$data = "$env:LOCALAPPDATA\Recompiled\OOT3D\data"
py zmod.py $game $data list "textures/*_64x64.png"
py zmod.py $game $data list "romfs/*.ctxb"
```

Pick an actual texture path printed by the first list. Use the following commands to save one private reference PNG and prepare an empty workspace for your own image.

```powershell
$key = Read-Host "Paste one texture path from the list"
py zmod.py $game $data preview $key .\PrivateReference
New-Item -ItemType Directory -Force .\MyPack\textures
```

Create your replacement at `MyPack\textures\` using the exact PNG filename printed by the list, including the **original** dimensions. For a 64 × 64 image you could supply a 256 × 256 RGBA PNG. Preserve transparent cutouts and orientation. Keep private references outside the pack. The preview command refuses to overwrite an existing file.

```powershell
py zmod.py $game $data build .\MyPack .\10-MyPack.zmod
```

Only distribute your own work or material you have permission to share. Never distribute your imported data, reference folder, original images or game archives. Put the output file outside the input folder.

## Supported replacements

- **Textures** cover prepared 3D material layers and matching cutout shadows. Supply PNGs at 1×, 2×, 4× or 8× in both dimensions, up to 2048 pixels per side. The builder generates up to three smaller mip levels. Dynamic render targets, custom HUD art and video are outside this path.
- **Data** uses the paths and exact byte sizes from `list "romfs/*"`. Put the compatible replacement in the same relative path under `MyPack\romfs\`. Use the unpacked layout read by the runtime. Each file must stay within 64 MiB. Supported extensions are `.gmsg`, `.ctxb`, `.zsi`, `.zar`, `.gar`, `.lzs`, `.ptxb` and `.qly`. Preserve archive structure and internal offsets. Changes only affect reads through the game's file service. Replacing an archive cannot regenerate already prepared models, textures, audio or code.
- Loose PNGs, emulator packs, executable plugins and scripts do not load directly. Convert supported emulator packs first. For your own art, match its target using the list and build a new pack.
- The builder checks size, names and obvious unchanged inputs. It cannot determine ownership or validate a replacement's internal game format. If a game update changes the local layout, check the new list and rebuild affected packs.
