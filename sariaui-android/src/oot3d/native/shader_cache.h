// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <optional>
#include <string>
#include "video_core/shader/arm64_shader_image.h"
#include "video_core/shader/embedded_shader.h"

namespace OOT3D::NativePrototype {
using ShaderSource = Pica::Shader::EmbeddedVertexProgram;
using ShaderImage = Pica::Shader::Arm64ShaderImage<ShaderSource::Capacity>;

// Called by cartridge preparation, before starting the game process.
std::optional<ShaderImage> LoadOrPrepareShader(const std::string& directory, const ShaderSource& source,
                                              const std::function<ShaderImage()>& compile);
}
