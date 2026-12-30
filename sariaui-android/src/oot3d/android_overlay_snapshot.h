// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace OOT3D::Android {

enum class SnapshotCopy { None, Save, Restore };

// Only the current retained frame belongs to this state. A fresh composition is
// already clean; an idle redraw can modify it only after saving its clean pixels.
class OverlaySnapshot {
public:
    SnapshotCopy Next(bool repeat, bool will_draw) {
        if (!repeat) {
            saved = false;
            dirty = false;
        }
        const bool restore = dirty;
        dirty = will_draw;
        if (restore) return SnapshotCopy::Restore;
        if (will_draw && !saved) {
            saved = true;
            return SnapshotCopy::Save;
        }
        return SnapshotCopy::None;
    }
private:
    bool saved{};
    bool dirty{};
};

} // namespace OOT3D::Android
