#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h> 
#include <sys/stat.h>
#include <string>
#include <stdexcept>
#include <cstring>
#include <iostream>
#include <chrono>
#include <array>
#include <algorithm>

#include "config.hpp"
#include "logging.hpp"

namespace vn {
    sockaddr_in make_sockaddr(const std::string& ip, uint16_t port) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        int err = inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
        if (err != 1) {
            throw std::runtime_error("Invalid IP address (" + ip + "): " + std::string(strerror(errno)));
        }
        return a;
    }

    using letter_t = unsigned char;
    using cost_t = uint16_t;
    using seqno_t = uint32_t;

    using port_t = uint16_t;
    using ::sockaddr_in;
    using addr_t = in_addr;

    struct costinfo_t {
        static constexpr letter_t NO_ID   = 0;

        letter_t id{NO_ID};
        cost_t cost{0};

        costinfo_t() {};
        costinfo_t(letter_t id, cost_t cost) : id(id), cost(cost) {}
    };

    struct nginfo_t : costinfo_t {
        sockaddr_in addr{};

        nginfo_t() {};
        nginfo_t(letter_t id, cost_t cost, sockaddr_in addr) : costinfo_t(id, cost), addr(addr) {}
    };

    // fixed-capacity list (no heap!); push_back/pop_back throw on overflow/underflow
    template <class T, size_t N = MAX_NODES>
    struct fixed_list_t {
        static_assert(N > 0);

        std::array<T, N> a{};
        size_t n = 0;
        
        void push_back(const T& v) { if (n >= N) throw std::runtime_error("fixed_list overflow"); a[n++] = v; }
        void pop_back() { if (n == 0) throw std::runtime_error("fixed_list underflow"); n--; }
        size_t size() const { return n; }
        bool empty() const { return n == 0; }
        void clear() { n = 0; }
        auto begin() const { return a.begin(); }
        auto end() const { return a.begin() + n; }
        auto back() const { return a[n - 1]; }  // ! unsafe
        auto front() const { return a[0]; } // ! unsafe
    };

    using nginfo_list_t = fixed_list_t<nginfo_t>;
    using costinfo_list_t = fixed_list_t<costinfo_t>;
    using sainfo_map_t = fixed_list_t<std::pair<letter_t, sockaddr_in>>;
    using graph_t = std::array<std::array<cost_t, MAX_NODES>, MAX_NODES>;

    struct lsp_info_t {
        letter_t origin;
        seqno_t seqno;
        costinfo_list_t costs;
    };

    using clock_t = std::chrono::steady_clock;
    using duration_t = clock_t::duration;
    using time_point_t = clock_t::time_point;
    using seconds_t = std::chrono::seconds;
    using microseconds_t = std::chrono::microseconds;
} // namespace VN
