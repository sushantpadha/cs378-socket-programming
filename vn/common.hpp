#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h> 
#include <sys/stat.h>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <iostream>
#include <chrono>
#include <map>

#include "config.hpp"

// logging stuff
#define LOG_OUT(...) (fprintf(stdout, __VA_ARGS__), fputc('\n', stdout))
#define LOG_ERR(...) (fprintf(stderr, "[ERR] " __VA_ARGS__), fputc('\n', stderr))
#define LOG_INF(...) (fprintf(stderr, "[INF] " __VA_ARGS__), fputc('\n', stderr))

#ifdef DEBUG
#define LOG_DBG(...) (fprintf(stderr, "[DBG] " __VA_ARGS__), fputc('\n', stderr))
#else
#define LOG_DBG(...) ((void)0)
#endif

namespace vn {
    sockaddr_in make_address(const std::string& ip, uint16_t port) {
        sockaddr_in a{0};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        int err = inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
        if (err != 1) {
            throw std::runtime_error("Invalid IP address (" + ip + "): " + std::string(strerror(errno)));
        }
        return a;
    }

    using letter_t = char;
    using cost_t = uint16_t;
    using seqno_t = uint32_t;

    using port_t = uint16_t;
    using sockaddr_t = sockaddr_in;
    using addr_t = in_addr;

    struct costinfo_t {
        static constexpr cost_t   NO_LINK = std::numeric_limits<cost_t>::max();
        static constexpr letter_t NO_ID   = 0;

        letter_t id{NO_ID};
        cost_t cost{NO_LINK};

        costinfo_t() {};
        costinfo_t(letter_t id, cost_t cost) : id(id), cost(cost) {}
    };

    struct nginfo_t : costinfo_t {
        sockaddr_t addr{0};

        nginfo_t() {};
        nginfo_t(letter_t id, cost_t cost, sockaddr_t addr) : costinfo_t(id, cost), addr(addr) {}
    };

    // struct sainfo_t {
    //     letter_t id{NO_ID};
    //     sockaddr_t addr{0};
    // };

    using nginfo_list_t = std::vector<nginfo_t>;
    using costinfo_list_t = std::vector<costinfo_t>;
    // using sainfo_list_t = std::vector<sainfo_t>;
    using sainfo_map_t = std::map<letter_t, sockaddr_t>;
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
