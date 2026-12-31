# Third-party notices

The packaging scripts copy these notices into `assets/licenses/` in Android APKs and `licenses/` in Windows ZIPs. The licenses already packaged for Python, the fonts, SariaUI and DekUI still apply.

| File | Source and scope |
| --- | --- |
| Runtime.txt | CPython 3.14.0 documentation and source notices for MT19937, HACL*, libmpdec and Expat. Additional notices for libffi 3.4.4, bzip2 1.0.8 and liblzma 5.4.6. The targets link different subsets. |
| ImGui.txt | Dear ImGui and its modified stb_truetype header from the DekUI tree. The Windows launchers use the font rasterizer. MM3D on Android also includes ImGui. |
| Windows.txt | Debian copyright records for mingw-w64-common and gcc-mingw-w64-x86-64-posix-runtime on the build host, including Winpthreads, Lockless and the GCC runtime exception. These records cover some tools that do not ship. |
| Compiler.txt | Khronos glslang, SPIRV-Tools and SPIRV-Headers from vulkan-sdk-1.4.309.0, used for local shader compilation during import. Archive hashes are in the compiler build script. |

Run `python3 tools/check_notices.py` with paths to the four finished archives. It checks the packaged copies against this directory. Run the separate game-data and source review before redistribution. This test cannot establish rights to illustrations, names, game-derived data or historical releases.

## Editable artwork sources

- [SariaUI lettering](../sariaui-android/tools/oot3d/font/README.md) includes the generator and original curve definitions. For the two existing dialogue headers with Pillow 13.0.0, substitute `reproduce.py` for `generate.py` with the same arguments. The wrapper applies the original edge coverage only for known matching glyph rasters. Use `generate_system.py` for the system font. Supply the required game inputs locally.
- [DekUI artwork tools](../Termina134/static-recomp/vendor/dekui/tools/mm3d/) include the clock drawing and generators for the start prompt, counters, map labels, menu labels and action prompts. Check the font inputs in each tool. Keep the licensed font inputs and their notices with the corresponding build records. All six MM3D resources, including the Java prompt, matched byte for byte using the inputs below.
- [Renderer review](../tools/renderer/README.md) explains the separate checks for game-derived records in the four packages.

### Verifying the lettering

Run `python3 tools/verify_lettering.py /path/to/NunitoSans.ttf /path/to/NotoSans.ttf` with Python 3.12, Pillow 12.2.0, NumPy 2.3.5, SciPy 1.17, CairoSVG and JDK 21. This compares regenerated files with the existing originals in a temporary directory. The tool checks the SHA-256 of each font and selects BASIC layout to avoid host-dependent shaping. Sources for the two external editor inputs are [Nunito Sans](https://github.com/google/fonts/tree/main/ofl/nunitosans) and [Noto Sans](https://github.com/google/fonts/tree/main/ofl/notosans). Keep the input versions that match the recorded digests. The build does not distribute these two font files.

### Project artwork

The project owner confirmed authorship of both launcher forests, the MM3D mask and the OOT3D Lost Woods illustration. The following SHA-256 values identify the files in that declaration. Paths start at each game's `static-recomp/port/android/` directory.

| Game | File | SHA-256 |
| --- | --- | --- |
| MM3D | grove.webp | f2c8074d52019e0d1cb038c4ed9b0a2268613a28d2776f460ded4030f29278d8 |
| MM3D | res/drawable-nodpi/moon_mask.png | 6b06df2fb4c24b5754f7a0d09b920b0e131605400d52f1a3a4df0d83b4d8e017 |
| OOT3D | grove.webp | a2df4d11b4ea014c700351f6f38fbf9daa5a5ff6a301aa3cc374a1e15a8fe8f2 |
| OOT3D | res/drawable-nodpi/saria_lost_woods_art.webp | e28c055ba1eb586931aea03d7fceeb3adea1fd624e489e19ecad4c72b05c3037 |

This record covers those four files only. The illustrated maps, gameplay screenshots, trademarks and underlying character designs require separate consideration. Keep the credits that apply to the artwork actually included in each version.
