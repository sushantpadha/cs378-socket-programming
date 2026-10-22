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

    constexpr bool I_TRUST_ORACLE = true; // ignore LSP data about our own links (no pun intended :P) see note 1
    constexpr bool THEY_NOT_LIKE_US = true; // reset any nodes that are unreachable via BFS even if their inter- costs are known see note 2
}