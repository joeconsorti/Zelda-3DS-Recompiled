// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#ifndef SARIA_PORT_LAYOUT
#include <QSettings>
#include <QString>
#endif
#include "oot3d/textbox_layout.h"

namespace OOT3D::Textboxes {
// Both frontends use the same authored layout after seeding the player profile.
// Keep the native-layout fallbacks for unconfigured desktop editor profiles.
inline void LoadConfig(QSettings& settings) {
    settings.beginGroup(QStringLiteral("Textboxes"));
    const auto read_textbox = [&](const char* key, float fallback, float low, float high) {
        bool ok = false;
        const float value = settings.value(QString::fromLatin1(key), fallback).toFloat(&ok);
        return ok && std::isfinite(value) ? std::clamp(value, low, high) : fallback;
    };
    SetLayout({read_textbox("x", 0, -400, 400),
        read_textbox("y", 0, -240, 240), read_textbox("width", 1, 1, 3),
        {read_textbox("indicator_x", 0, -400, 400), read_textbox("indicator_y", 0, -240, 240),
         read_textbox("indicator_scale", 1, .1f, 3)}, read_textbox("scale", 1, .1f, 3), read_textbox("sign_y", 0, -240, 240),
        read_textbox("opening_speed", 1, .25f, 3),
        settings.value(QStringLiteral("mm_close"),false).toBool(),
        {settings.value(QStringLiteral("indicator_visible"),true).toBool(),
         settings.value(QStringLiteral("indicator_spring"),true).toBool(),
         read_textbox("indicator_small",.72f,.2f,1),read_textbox("indicator_big",1.18f,1,1.8f),
         read_textbox("indicator_speed",1,.25f,3)},
        settings.value(QStringLiteral("smooth_reveal"),true).toBool()}, false);
    settings.endGroup();
}
} // namespace OOT3D::Textboxes
