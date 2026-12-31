# Local renderer generation

Each Android and Windows installer builds a private `renderer.bin` from the verified local game import. Keep source games, prepared packs, generated tables, compiler output and caches outside Git and release archives.

## What the player receives

The packaged renderer contains common shaders, compiler and generator code, authored GLSL templates, table dimensions, and a reference SHA-256. Three profiles cover the four builds. MM3D uses the same profile on both platforms. OOT3D on Windows groups material programs differently from Android.

The installer checks the cache before starting gameplay. Missing or stale data triggers local regeneration in a temporary directory beside the target file. Only a complete result with the expected digest can replace the cache. A generation error leaves the previous file and saves alone. The loader checks the digest, sizes and structure before publishing the decoded tables and shaders. Repeated installs preserve pointers in use by Vulkan. This work runs during import or startup. It adds first-use time and local disk usage. Do not put the generator or file checks in the frame loop.

## Developer workflow

Use [the build instructions](../../BUILDING.md) for dependencies and paths. Build the two compiler libraries with `bash tools/renderer/compile.sh "$RENDERER_COMPILERS" [download-cache]`. This verifies three source archives pinned to Khronos SDK 1.4.309.0 and places the libraries in the root of the specified directory. Use a clean directory and review the compiler notices if changing revisions.

The developer build derives the private reference using the supported retail revision. `profile_build.py` compares it with the constant digest in `local_cache.py`. A changed digest must be investigated before updating the expected value. The native linker takes only the shared stages and a generated layout header. Never package the reference used by the regression tests.

With the private builds from BUILDING.md, run the following in the checkout root.

```bash
python3 -B tools/renderer/test_import.py
bash tools/renderer/test_runtime.sh mm "$H" "$MM_NATIVE"
bash tools/renderer/test_runtime.sh oot "$OOT_NATIVE" "$OOT_NATIVE"
bash tools/renderer/test_runtime.sh oot-win "$OOT_NATIVE" "$W/play/oot/groups"
```

Each native test compares all table entries and specialized modules with the reference and exercises a rejected reload. For an independent generator comparison use `python3 tools/renderer/compare.py mm DATA TABLES NATIVE` or substitute `oot` and add `--groups GROUPS` for Windows. Supply `--library PATH` to use a target compiler on its host. The default host compiler is glslangValidator.

## Release verification

`Windows/tools/paired.py` calls `verify_package.py` on all four archives. To repeat the checks on individual packages use `python3 tools/renderer/verify_package.py PROFILE TABLES MODULES PACKAGE` with the same three arguments as the native test and the path to the APK or ZIP. Set RENDERER_COMPILERS first. The verifier checks the installer and compiler, native digest and shared stages, artwork, notices, expected metadata counts and nested archives. It rejects private imports and known reference records. Byte comparisons cannot rule out modified copies or establish ownership.

Also exercise a fresh import, upgrade of prepared data, a damaged cache and a second launch on both device types. Use isolated profiles. Compare the same camera, options and input sequence on the same hardware. Measure startup and gameplay separately.
