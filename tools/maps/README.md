# Map review workflow

The two ports use different map layouts. Keep the original artwork and permissions record in a private art archive. Check the full image, orientation, alpha channel and dimensions before conversion. Use the supplied master, never a chat thumbnail. Keep one set of map assets per game. Android packages the images and Windows embeds the same bytes in its launcher. Builds must work offline.

## Hyrule

The project owner drew Child-Hyrule-Ink.png. The supplied master is a 3664 × 2062 opaque PNG with SHA-256 `d998dcc1bc6b54de4f2f80e8a173d7a34a2291f7e78567892ca763f828c71771`. Use `bash tools/maps/prepare_hyrule.sh /private/Child-Hyrule-Ink.png /private/hyrule.jpg` to reproduce the 1920 × 1080 texture. The Lanczos resize preserves proportions and trims only rounding at the outer edge. Verify the result against `artwork.HYRULE` before replacing `sariaui-android/static-recomp/port/android/hyrule.jpg`. Keep the shared texture in the checkout. Do not ship the master or separate thumbnails.

Edit the 12 entries in `port/render/hyrule.hpp` on the 2048 × 1152 authoring grid. The first pair fixes the pin. The next three values give preview centre and width. An 87 × 50 panel determines preview height. The last pair identifies the original touch target. Preserve it, all game graph indices, and the localized names. The viewport, preview, mouse and pinch transforms must agree in normal and mirrored modes. Check the two Android touch bounds whenever changing panel geometry.

To reproduce the review shots with the private build from BUILDING.md, set OOT_NATIVE to its absolute path and VKROOT to the directory containing vulkan/vulkan.h. Use Linux, Bash, ImageMagick, g++, OpenSSL development headers and Vulkan with a working driver.

```bash
unset OOT_GROUPS
bash tools/maps/capture.sh "$W/map-review/mobile"
export OOT_GROUPS="$W/play/oot/groups"
bash tools/maps/capture.sh "$W/map-review/windows"
diff -qr "$W/map-review/mobile" "$W/map-review/windows"
```

These headless captures exercise the production pause compositor and Vulkan renderer in a test scene with all 12 locations revealed. They do not run the OS shells. Examine all thumbnails in `locations.jpg`, the overview, 4:3, 16:10, 21:9 and 32:9 frames, 2.5× zoom and the mirrored 4× view. The game letterboxes a 4:3 canvas in a portrait viewport when expanded. Check portrait centering separately. Run the coordinate and input tests from `sariaui-android/static-recomp` with a private test output path.

```bash
g++ -std=c++20 -I../src -I. -Iport -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections port/tests/pause_tabs.cpp -o "$W/map-tests"
"$W/map-tests"
```

## Termina

The project owner supplied two registered paintings at 4608 × 2592. Keep the two masters outside the source tree. To reproduce the packaged files with ImageMagick, start at the repository root and use a temporary output directory.

```sh
work=$(mktemp -d)
bash tools/maps/prepare_termina.sh "$CURSED_PNG" "$RESTORED_PNG" "$work"
mm=Termina134/static-recomp
for img in "$work"/termina*.png; do
    cmp "$img" "$mm/port/android/map/$(basename "$img")"
done
(cd "$mm" && sha256sum -c verification/atlas.sha256)
```

The script checks the masters and resizes them to 3840 × 2160 using the same Lanczos filter. It writes the cursed map plus five lossless rectangles from the restored painting. Two rectangles follow the edge of the Snowhead region. The script compares every pixel of the assembled restored sheet with the full resized original. The Windows resource list and the conversion tool both read the tile layout from `port/android/TerminaMap.java`.

Each place has an owl ID (or −1 for an ordinary landmark), a map region, a pin position, and a separate preview center and width. These coordinates use the 2048 × 1152 design grid. Keep the first ten entries in game travel order. Use the same layers and zoom transform for both a map and its thumbnails. When adjusting a crop, leave the pin in place unless the game destination has moved. Check filters, personal pins, travel, zoom, and both keyboard and touch selection.

| Region | Boss | Display bit |
| --- | --- | --- |
| Southern Swamp and Woodfall | Odolwa | 1 |
| Snowhead and the mountain villages | Goht | 2 |
| Great Bay | Gyorg | 4 |
| Ikana and Stone Tower | Twinmold | 8 |

`mm_atlas.hpp` reads the current cycle's four clear flags. Until all four remains are collected, Song of Time returns the map to the conditions of the new cycle. With all four remains on the active save, every region stays restored on the map. This is a display rule only. It leaves gameplay, world state, travel unlocks and save data untouched.

### Review and regression checks

```sh
(cd "$mm" && c++ -std=c++20 -Ivendor/dekui verification/atlas.cpp -o "$work/atlas")
"$work/atlas"
javac -d "$work" "$mm/port/android/TerminaMap.java" "$mm/port/tests/TerminaMapTest.java"
java -ea -cp "$work" org.saria.termina.TerminaMapTest
```

The native tests cover all cycle and remains combinations. The Java navigation tests cover every combination of unlocked statues. The desktop fixture in `tools/maps/termina_capture.cpp` uses the Windows atlas renderer and its launcher resources. It renders all 16 progress states, a return to the cursed sheet, each location in both paintings, alternate aspect ratios, zoom and Song of Soaring. Run it in an empty temporary directory. With no input on stdin it draws the built-in fallback. For an icon check, pass the runtime owl pixels directly through a private pipe. Never package an extracted game icon or the raw fixture files.

For future revisions, update the master hashes and the asset manifest together. Check the package with `tools/renderer/verify_package.py` and record replaced files in `tools/maps/artwork.py`. Refresh screenshots and per-version credits. Keep the notices for earlier releases that use earlier art. Review real save transitions and device rendering before publishing.
