#pragma once
#include <stdint.h>
#include <chrono>

namespace vn {
    using namespace std::chrono_literals;
    constexpr int MAX_NODES = 26;
    constexpr auto LSP_PERIOD = 20s;
    constexpr auto PRINT_PERIOD = 40s;
    constexpr uint16_t   ON_PORT = 5000;
    constexpr int LSP_REPS = 3;
    constexpr int FLOOD_REPS = 2;
}