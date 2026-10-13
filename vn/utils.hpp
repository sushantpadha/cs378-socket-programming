#pragma once
#include "common.hpp"

namespace vn {
    inline timeval get_timeval(duration_t dur) {
        timeval tv{0};
        tv.tv_sec = std::chrono::duration_cast<seconds_t>(dur).count();
        tv.tv_usec = std::chrono::duration_cast<microseconds_t>(dur % seconds_t(1)).count();
        return tv;
    }
    
    constexpr cost_t   NO_LINK = costinfo_t::NO_LINK;
    constexpr letter_t NO_ID   = costinfo_t::NO_ID;

    // utilities
    
    // ! define this overload on top lol
    std::string addr2str(const addr_t* addr) {
        char buf[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, addr, buf, INET_ADDRSTRLEN) == nullptr) {
            throw std::runtime_error("Failed to convert address to string: " + std::string(strerror(errno)));
        }
        return std::string(buf);
    }

    std::string addr2str(const sockaddr_t* addr) {
        return addr2str(reinterpret_cast<const addr_t*>(&addr->sin_addr));
    }

    size_t letter_idx(letter_t c) {
        return static_cast<size_t>(c - 'A');
    }

    bool addr_cmp(const sockaddr_t* a, const sockaddr_t* b) {
        if (a->sin_addr.s_addr != b->sin_addr.s_addr) return false;
        if (a->sin_port != b->sin_port) return false;
        return true;
    }
}