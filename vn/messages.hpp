#pragma once
#include "common.hpp"
#include "utils.hpp"
#include "codec.hpp"

namespace vn {
    static constexpr size_t CONNECT_MSGLEN = 6;
    static constexpr size_t LINK_STATE_MSGLEN_CONST = 1;
    static constexpr size_t LINK_STATE_MSGLEN_FACTOR = 9;
    static constexpr size_t LSP_MSGLEN_CONST = 6;
    static constexpr size_t LSP_MSGLEN_FACTOR = 3;

    void make_connect(const sockaddr_t& sa, uint8_t* buf, size_t buflen) {
        Writer w(buf, CONNECT_MSGLEN);
        w.put_sockaddr(sa);
    }

    // throws on error!
    nginfo_list_t parse_link_state(uint8_t* buf, size_t buflen) {
        Reader r(buf, buflen);
        nginfo_list_t nginfos;
        auto n = r.get<uint8_t>(); // get 1B count
        if (n > MAX_NODES)
            throw std::runtime_error("Found count=" + std::to_string(n) + " > " + std::to_string(MAX_NODES) + " in link state packet!");
        try {
            for(size_t i = 0; i < n; i++)
                nginfos.push_back(r.get_nginfo_t());
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse LINK-STATE packet: " + std::string(e.what()));
        }
        return nginfos;
    }
}