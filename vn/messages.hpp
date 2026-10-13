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
        Writer w(buf, buflen);
        w.put_sockaddr(sa);
    }

    void make_lsp(const lsp_info_t& lsp, uint8_t* buf, size_t buflen) {
        Writer w(buf, buflen);
        w.put<uint8_t>(lsp.origin);
        w.put<seqno_t>(lsp.seqno);
        w.put<uint8_t>(lsp.costs.size());
        for (auto& c : lsp.costs) {
            w.put_costinfo_t(c);
        }
    }

    // throws on error!
    nginfo_list_t parse_link_state(uint8_t* buf, size_t buflen) {
        Reader r(buf, buflen);
        nginfo_list_t nginfos;
        auto n = r.get<uint8_t>(); // get 1B count
        if (n > MAX_NODES)
            throw std::runtime_error("Found count=" + std::to_string(n) + " > " + std::to_string(MAX_NODES) + " in link state packet!");
        try {
            for(size_t i = 0; i < n; i++) {
                const auto ng = r.get_nginfo_t();
                if (letter_idx(ng.id) >= MAX_NODES)
                    throw std::runtime_error("Found letter=" + std::to_string(ng.id) + " >= " + std::to_string(MAX_NODES));
                nginfos.push_back(ng);
            }
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse LINK-STATE packet: " + std::string(e.what()));
        }
        return nginfos;
    }

    // throws on error!
    lsp_info_t parse_lsp(uint8_t* buf, size_t buflen) {
        Reader r(buf, buflen);
        lsp_info_t lsp;
        lsp.origin = static_cast<letter_t>(r.get<uint8_t>());
        lsp.seqno = r.get<seqno_t>();
        auto n = r.get<uint8_t>(); // get 1B count
        if (n > MAX_NODES)
            throw std::runtime_error("Found count=" + std::to_string(n) + " > " + std::to_string(MAX_NODES) + " in LSP packet!");
        try {
            for(size_t i = 0; i < n; i++) {
                const auto ci = r.get_costinfo_t();
                if (letter_idx(ci.id) >= MAX_NODES)
                    throw std::runtime_error("Found letter=" + std::to_string(ci.id) + " >= " + std::to_string(MAX_NODES));
                lsp.costs.push_back(ci);
            }
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse LSP packet: " + std::string(e.what()));
        }
        return lsp;
    }
}