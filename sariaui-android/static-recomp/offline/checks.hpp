// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "api.hpp"
#include <stdexcept>
#include <string>
#define CHECK_TEST(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (0)
namespace saria {
struct Results {
    std::string gpu;
    U vertices{};
    Wide dispatched{};
};
void check_game(Results&);
void check_gpu(Results&,bool);
}
