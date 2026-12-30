// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <new>
#include <numeric>
#include <stdexcept>
#include <vector>
#include <tuple>
#include "oot3d/grass_blade_placement.h"

namespace OOT3D::GrassBlades {

class RootOrder {
public:
    void SortUnique(std::vector<Instance>& roots) {
        // Use comparison sort for small batches and when a full-terrain draw would
        // need over 32 MiB of active sort workspace. Both paths retain every root.
        constexpr std::size_t max_bytes = 32 * 1024 * 1024;
        constexpr std::size_t max_roots = max_bytes / (sizeof(Instance) + 2 * sizeof(Index));
        if (roots.size() >= 4096 && roots.size() <= max_roots) {
            try {
                const auto prior = order.size() == roots.size() ? Gather(roots) : Result::OutOfOrder;
                if (prior == Result::Complete) return;
                if (prior == Result::OutOfOrder) {
                    BuildOrder(roots);
                    if (Gather(roots) == Result::Complete) return;
                }
            } catch (const std::bad_alloc&) {
                *this = {};
            } catch (const std::length_error&) {
                *this = {};
            }
        }
        std::sort(roots.begin(), roots.end(), ByBase);
        roots.erase(std::unique(roots.begin(), roots.end(),
            SameRoot), roots.end());
    }

private:
    enum class Result { Complete, OutOfOrder, ConflictingDuplicate };
    struct Index {
        std::uint32_t x, source;
    };
    // Two coplanar triangles can contribute different pieces of the same
    // billboard at exactly the same logical root.
    static bool ByBase(const Instance& a, const Instance& b) {
        const auto base_order=a.base<=>b.base;
        if (base_order!=0) return base_order<0;
        if ((a.width<0.f)!=(b.width<0.f)) return a.width<0.f;
        return a.width<0.f && std::tie(a.height,a.shade)<std::tie(b.height,b.shade);
    }
    static bool SameRoot(const Instance& a, const Instance& b) {
        return a.base==b.base && ((a.width>=0.f && b.width>=0.f) ||
            (a.width<0.f && b.width<0.f && a.height==b.height && a.shade==b.shade));
    }

    // A prior permutation is only a hint. Check every current position and copy
    // current attributes, including distance fades, even when the order still fits.
    Result Gather(std::vector<Instance>& roots) {
        ordered.resize(roots.size());
        std::size_t count = 0;
        for (const auto item : order) {
            const auto& current = roots[item.source];
            if (count) {
                const auto& previous = ordered[count - 1];
                if (ByBase(current, previous)) return Result::OutOfOrder;
                if (SameRoot(previous,current)) {
                    // Overlapping geometry can emit different attributes at one base.
                    // Keep the existing comparison sort's choice of survivor.
                    if (std::memcmp(&previous, &current, sizeof(Instance)) != 0)
                        return Result::ConflictingDuplicate;
                    continue;
                }
            }
            ordered[count++] = current;
        }
        ordered.resize(count);
        roots.swap(ordered);
        return Result::Complete;
    }

    void BuildOrder(const std::vector<Instance>& roots) {
        // Stable radix passes over the finite X coordinates move compact indices.
        // Only roots with identical X need Y and Z comparisons.
        constexpr unsigned digit_bits = 11;
        constexpr unsigned buckets = 1u << digit_bits;
        constexpr unsigned mask = buckets - 1;
        std::array<std::array<std::uint32_t, buckets>, 3> histograms{};
        scratch.resize(roots.size());
        order.resize(roots.size());
        for (std::size_t i = 0; i < roots.size(); ++i) {
            const float x = roots[i].base[0];
            const auto bits = std::bit_cast<std::uint32_t>(x == 0.f ? 0.f : x);
            const auto key = bits ^ (bits >> 31 ? UINT32_MAX : 0x80000000u);
            ++histograms[0][key & mask];
            ++histograms[1][(key >> digit_bits) & mask];
            ++histograms[2][key >> (2 * digit_bits)];
            order[i] = {key, static_cast<std::uint32_t>(i)};
        }
        for (unsigned pass = 0; pass < histograms.size(); ++pass) {
            auto& offsets = histograms[pass];
            std::exclusive_scan(offsets.begin(), offsets.end(), offsets.begin(), 0u);
            for (const auto item : order) {
                const auto digit = (item.x >> (pass * digit_bits)) & mask;
                scratch[offsets[digit]++] = item;
            }
            order.swap(scratch);
        }
        const auto by_position = [&](Index a, Index b) { return ByBase(roots[a.source], roots[b.source]); };
        for (auto first = order.begin(); first != order.end();) {
            auto end = first + 1;
            while (end != order.end() && end->x == first->x) ++end;
            if (end - first > 1) std::sort(first, end, by_position);
            first = end;
        }
    }

    std::vector<Index> order, scratch;
    std::vector<Instance> ordered;
};
} // namespace OOT3D::GrassBlades
