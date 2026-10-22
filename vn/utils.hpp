#pragma once
#include "common.hpp"

namespace vn {
    inline timeval get_timeval(duration_t dur) {
        timeval tv{};
        tv.tv_sec = std::chrono::duration_cast<seconds_t>(dur).count();
        tv.tv_usec = std::chrono::duration_cast<microseconds_t>(dur % seconds_t(1)).count();
        return tv;
    }
    
    constexpr cost_t   NO_LINK = costinfo_t::NO_LINK;
    constexpr letter_t NO_ID   = costinfo_t::NO_ID;

    // utilities
    
    std::string addr2str(const sockaddr_in* addr) {
        char buf[INET_ADDRSTRLEN + 7];
        if (inet_ntop(AF_INET, &addr->sin_addr, buf, INET_ADDRSTRLEN) == nullptr) {
            throw std::runtime_error("Failed to convert address to string: " + std::string(strerror(errno)));
        }
        snprintf(buf + strlen(buf), 7, ":%d", ntohs(addr->sin_port));
        return std::string(buf);
    }

    size_t letter_idx(letter_t c) {
        return static_cast<size_t>(c - 'A');
    }

    bool addr_cmp(const sockaddr_in* a, const sockaddr_in* b) {
        if (a->sin_addr.s_addr != b->sin_addr.s_addr) return false;
        if (a->sin_port != b->sin_port) return false;
        return true;
    }
}