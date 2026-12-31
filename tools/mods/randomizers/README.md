# Chest randomizer

Select **Randomizer** in the launcher after importing the game. Enter a number from 1 to 999999999 or roll a seed. Start a new file in the slots that appear. To resume later, use **Randomizer** with the same number and the same game. **Start game** opens the normal files. Each seed uses its own `random-<number>` folder. Keep a separate copy of these folders when backing up randomized runs.

The randomizer shuffles the optional rewards already present in eligible room chests. OOT3D uses recovery hearts, rupees, bombs and arrows. MM3D uses rupees. It preserves chest type and opened flags, separates OOT3D's two quest layouts and leaves key items, dungeon rewards and story events alone. Matching seed, import, randomizer version and mods produce the same placements across platforms. A hand-authored room replacement overrides the shuffle for that room.

This is a native chest shuffle. It does not run an upstream seed, patch, spoiler log or full progression logic. Item counts refer to room entries in the prepared data. A particular route may visit fewer chests.

## Implementation sources

- [OoT3D Randomizer](https://github.com/gamestabled/OoT3D_Randomizer/tree/1a7419bf8e635c26ee184fbdaf834f72f536f3b4) supplied the get-item IDs in `shared/s_item.h` and the chest flag rules in `code/src/item_override.c`. See the [license](OoT3D-LICENSE.md).
- [MM3D Randomizer](https://github.com/Z3DR/MM3D_Randomizer/tree/feed2b05beaedd4d74780a4c6a05f20ed739bc75) documents item locations in `source/item_location.cpp`. See the [license](MM3D-LICENSE.md).
- Its [MM3D patch](https://github.com/Z3DR/mm3dr/tree/f03f631f4c7e95f8ada3957397828d98aa18fbcb) defines the get-item IDs and chest handling in `code/include/rnd/item_override.h` and `code/source/rnd/actors/en_box.cpp`. See the [license](MM3D-patch-LICENSE.md).

The ports implement their own table reader and deterministic permutation in `sariaui-android/src/oot3d/chest_shuffle.h`. They modify the bytes returned by a room read. They never patch the supplied cartridge image or write changes back to the prepared data.
