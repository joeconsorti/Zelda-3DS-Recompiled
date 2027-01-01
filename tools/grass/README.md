# Grass benchmark

This CPU test uses the production placement and camera filter for each game. It needs a C++20 compiler and the source tree. It generates 288 terrain triangles locally, so it can run without a game dump, saves, artwork or Vulkan.

Run from the repository root on Linux.

```bash
out=$(mktemp -d)
for port in Termina134 sariaui-android
do
  g++ -std=c++20 -O2 -ffp-contract=off -DSARIA_GAME_RECOMP \
    -I"$port/static-recomp" -Isariaui-android/src \
    tools/grass/benchmark.cpp -o "$out/$port"
  "$out/$port" 160 100 0
  "$out/$port" 160 100 1
done
```

The arguments specify measured frames, density in percent, and style (0 for BOTW Style or 1 for Detailed). Each run starts with 30 warm-up frames. The camera translates and rotates fast enough to force a new visibility pass every frame.

- **Roots** counts all visible placements, including distant cards, averaged over the measured frames. The order-independent fingerprint uses all eight fields of each visible root and its draw group. Compare it on the same architecture with the same compiler and settings.
- **Tri** counts submitted triangles per frame. **VS** estimates unique vertices from the index layout. Hardware can execute the vertex shader a different number of times.
- **Gen**, **sort**, **filter** and **total** show median and 95th-percentile elapsed time in microseconds for placement, ordering, visibility with curve selection, and the complete CPU pass. Fingerprinting happens outside the timed region.

For the pre-optimization baseline, use the same benchmark source and flags with `-DGRASS_BASELINE` and point both include paths at revision `b639f8f`. Alternate the order of repeated runs. Compare root counts and fingerprints before comparing times. This test excludes gameplay, uploads, GPU rendering, interpolation and presentation. It cannot predict device FPS.

## Alpha 0.1.4 measurements

These results compare the private 0.1.4 preview (`b639f8f`) with the release changes. Windows x64 test executables ran under Wine on the same CPU core. Each cell shows the median of three runs using the 160-frame test above. Times measure CPU grass preparation only. Lower is better.

| Game | Style | Median before → after | 95th percentile before → after |
| --- | --- | ---: | ---: |
| Ocarina of Time 3D | BOTW Style | 6.812 → 4.019 ms | 10.296 → 6.691 ms |
| Ocarina of Time 3D | Detailed | 6.273 → 4.240 ms | 10.447 → 7.104 ms |
| Majora’s Mask 3D | BOTW Style | 6.975 → 4.039 ms | 11.293 → 7.621 ms |
| Majora’s Mask 3D | Detailed | 6.801 → 4.356 ms | 12.728 → 6.762 ms |

Each Windows run averaged 76,621 visible placements with a matching fingerprint. Detailed averaged 134,618 triangles per frame, down from 160,856. BOTW Style stayed at 111,785. Separate ARM64 runs under QEMU used 10 measured frames per configuration and matched the baseline fingerprints for both games. Device timings depend on hardware and scene.
