// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include "oot3d/native/a32_module.h"

namespace OOT3D::NativePrototype {

enum class CacheStatus { Reused, Compiled, UnsupportedText, StorageError, MappingError };
struct PreparedModule {
    CacheStatus status;
    std::shared_ptr<Module> module;
    std::vector<CoverageFailure> failures{};
};

void SetCodeCacheDirectory(std::string path);
std::string GetCodeCacheDirectory();

class ModuleCache {
public:
    // 'directory' must come from the app's private Android codeCacheDir.
    static PreparedModule LoadOrPrepare(const std::string& directory, Word base,
                                        std::span<const std::uint8_t> text, bool frame_lights = false,
                                        std::span<const Word> callback_candidates = {});
};

} // namespace OOT3D::NativePrototype
