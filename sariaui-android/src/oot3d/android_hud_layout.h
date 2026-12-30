// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "oot3d/android_hud_defaults.h"
#include "oot3d/hud_defaults.h"
#include "oot3d/user_hud_config.h"
namespace SariaHud {
namespace HUD = OOT3D::UserHUD;
inline HUD::Layout AndroidDefaults() {
    HUD::Layout layout{};
    layout.overall_scale = OOT3D::AndroidHUDDefaults::OverallScale;
    layout[HUD::DPad] = {OOT3D::AndroidHUDDefaults::DPadX, 0.f,
                         OOT3D::AndroidHUDDefaults::DPadScaleAdjustment};
    return layout;
}

// Keep an old, hand-placed map visually unchanged after introducing the authored
// Android base. A map with no positional offset (including scale-only adjustments)
// opts into the desktop right-corner base.
inline const auto AuthoredMinimapKey = QStringLiteral("AndroidHUD/authored_minimap_base");
inline void LoadMinimap(QSettings& config, const HUD::Layout& personal,
                        OOT3D::HUD::Layout& authored) {
    const auto& offset = personal[HUD::Minimap];
    const bool untouched_position = offset.x == 0 && offset.y == 0;
    const bool already_authored = config.value(AuthoredMinimapKey, false).toBool();
    const bool use_authored = untouched_position || already_authored;
    if (use_authored != already_authored) config.setValue(AuthoredMinimapKey, use_authored);

    authored[OOT3D::HUD::Minimap] = {};
    authored.outside_minimap = {};
    authored.minimap_lock_corner = true;
    authored.legacy_minimap_offsets = !use_authored;
    if (!use_authored) return;
    const auto pose = [&](const QString& group, OOT3D::HUD::Pose fallback) {
        return OOT3D::HUD::Pose{
            HUD::ReadFloat(config, group + QStringLiteral("x"), fallback.x, -400, 400),
            HUD::ReadFloat(config, group + QStringLiteral("y"), fallback.y, -240, 240),
            HUD::ReadFloat(config, group + QStringLiteral("scale"), fallback.scale, .1f, 3.f)};
    };
    const auto group = QStringLiteral("HUD/minimap/");
    authored.minimap_lock_corner = config.value(group + QStringLiteral("lock_corner"), true).toBool();
    authored[OOT3D::HUD::Minimap] = pose(group, {271.f, -1.6f, 1.f});
    authored.outside_minimap = pose(group + QStringLiteral("outside/"), authored[OOT3D::HUD::Minimap]);
}

// A uses a native-relative pose; B and the four item slots use Saria's guest HUD
// draw hooks. This is independent of Android's optional touchscreen controls.
inline OOT3D::HUDButtons::Layout ReadButtonCluster(const QSettings& config,
                                                   OOT3D::HUD::Layout& hud) {
    auto buttons = OOT3D::HUDDefaults::Buttons();
    const auto number = [&](const QString& key, float fallback, float min, float max) {
        return HUD::ReadFloat(config, key, fallback, min, max);
    };
    const auto pose = [&](const QString& group, auto fallback, float x_limit, float y_limit,
                          float max_scale) {
        fallback.x = number(group + QStringLiteral("x"), fallback.x, -x_limit, x_limit);
        fallback.y = number(group + QStringLiteral("y"), fallback.y, -y_limit, y_limit);
        fallback.scale = number(group + QStringLiteral("scale"), fallback.scale, .1f, max_scale);
        return fallback;
    };
    const auto group = QStringLiteral("HUD/buttons/");
    hud[OOT3D::HUD::AButton] = pose(QStringLiteral("HUD/a_button/"),
        OOT3D::HUDDefaults::Basic()[OOT3D::HUD::AButton], 400, 240, 3);
    buttons.minigame_b_x = number(group + QStringLiteral("b/minigame_x"), 0, -100, 100);
    buttons.b_ammo = pose(group + QStringLiteral("b/ammo/"), buttons.b_ammo, 100, 100, 3);
    buttons.show_items = config.value(group + QStringLiteral("show_items"), true).toBool();
    buttons.item_x = number(group + QStringLiteral("item_x"), buttons.item_x, -400, 400);
    buttons.item_y = number(group + QStringLiteral("item_y"), buttons.item_y, -240, 240);
    buttons.item_scale = number(group + QStringLiteral("item_scale"), buttons.item_scale, .1f, 4);
    buttons.diamond_rotation = number(group + QStringLiteral("diamond/rotation"),
        buttons.diamond_rotation, -180, 180);
    buttons.diamond_spacing = number(group + QStringLiteral("diamond/spacing"),
        buttons.diamond_spacing, 0, 150);
    buttons.item_labels = pose(group + QStringLiteral("labels/"), buttons.item_labels, 400, 240, 4);
    buttons.item_icons = pose(group + QStringLiteral("items/"), buttons.item_icons, 400, 240, 4);
    buttons.counter_scale = number(group + QStringLiteral("counts/scale"), buttons.counter_scale, .1f, 4);
    buttons.counter_x = number(group + QStringLiteral("counts/x"), 0, -400, 400);
    buttons.counter_y = number(group + QStringLiteral("counts/y"), 0, -240, 240);
    for (unsigned i = 0; i < OOT3D::HUDButtons::Count; ++i) {
        const auto prefix = group + QString::fromLatin1(OOT3D::HUDButtons::Names[i]) + QStringLiteral("/");
        auto& button = buttons.buttons[i];
        button.enabled = config.value(prefix + QStringLiteral("enabled"), true).toBool();
        button.pose = pose(prefix, button.pose, 400, 240, 4);
    }
    if (config.contains(group + QStringLiteral("x/x")) &&
        config.value(group + QStringLiteral("diamond/version"), 0).toUInt() < 1) {
        OOT3D::HUDButtons::ArrangeDiamond(buttons);
    }
    return buttons;
}

} // namespace SariaHud
