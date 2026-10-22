#pragma once
#include "common.hpp"
#include "utils.hpp"
#include "codec.hpp"

namespace vn {
    size_t make_connect_msg(const sockaddr_in& sa, uint8_t* buf, size_t buflen) {
        Writer w(buf, buflen);
        w.put_sockaddr(sa);
        return w.len();
    }

    size_t make_lsp_msg(const lsp_info_t& lsp, uint8_t* buf, size_t buflen) {
        Writer w(buf, buflen);
        w.put<uint8_t>(lsp.origin);
        w.put<seqno_t>(lsp.seqno);
        w.put<uint8_t>(lsp.costs.size());
        for (auto& c : lsp.costs) {
            w.put_costinfo_t(c);
        }
        return w.len();
    }

    // throws on error!
    nginfo_list_t parse_link_state_msg(uint8_t* buf, size_t buflen) {
        Reader r(buf, buflen);
        nginfo_list_t nginfos;
        auto n = r.get<uint8_t>(); // get 1B count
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
        return nginfos; // { nginfo_t { id, cost, sockaddr } }
    }

    // reads one framed LINK-STATE off the ON socket; throws on error/EOF
    nginfo_list_t recv_link_state_msg(TcpSocket& s, uint8_t* buf, size_t buflen) {
        if (!s.read_exact(buf, 1)) throw std::runtime_error("ON connection lost!");
        size_t n = static_cast<size_t>(buf[0]);
        if (n > MAX_NODES) throw std::runtime_error("bad LINK-STATE count");
        size_t len = 1 + 9 * n;
        if (len > buflen) throw std::runtime_error("LINK-STATE too big");
        if (!s.read_exact(buf + 1, len - 1)) throw std::runtime_error("ON connection lost!");
        return parse_link_state_msg(buf, len);
    }

    // throws on error!
    lsp_info_t parse_lsp_msg(uint8_t* buf, size_t len) {
        Reader r(buf, len);
        lsp_info_t lsp;
        lsp.origin = static_cast<letter_t>(r.get<uint8_t>());
        if (letter_idx(lsp.origin) >= MAX_NODES)
            throw std::runtime_error("Invalid origin: " + std::to_string(lsp.origin));
        lsp.seqno = r.get<seqno_t>();
        auto n = r.get<uint8_t>(); // get 1B count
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