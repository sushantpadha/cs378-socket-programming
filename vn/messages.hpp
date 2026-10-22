#pragma once
#include "common.hpp"
#include "utils.hpp"
#include "codec.hpp"

// * Encode / decode of CONNECT, LINK-STATE, LSP (byte layouts are in protocols.txt)
//
// parsers enforce these things from message alone and "throw" on violation
//   - count <= MAX_NODES
//   - every letter is a valid id
//   - LINK-STATE: exactly one tuple with cost 0 (the receiver itself), every other cost is a real link
//   - LSP: every cost is a real link (an LSP lists only existing links)
// complex checks that need local state (seqno freshness, own id, own row) are defined in state.hpp itself

namespace vn {
    // -- helpers --
    inline void check_count(size_t n, const char* what) {
        if (n > MAX_NODES) throw std::runtime_error(std::string("bad ") + what + " count: " + std::to_string(n));
    }
    inline void check_id(letter_t id, const char* what) {
        if (!is_valid_id(id)) throw std::runtime_error(std::string("bad ") + what + " letter: " + std::to_string(id));
    }
    inline void check_link_cost(cost_t c, const char* what) {
        if (!is_valid_link(c)) throw std::runtime_error(std::string("bad ") + what + " cost: " + std::to_string(c));
    }

    size_t make_connect_msg(const sockaddr_in& sa, uint8_t* buf, size_t buflen) {
        Writer w(buf, buflen);
        w.put_sockaddr_in(sa);
        return w.len();
    }

    size_t make_lsp_msg(const lsp_info_t& lsp, uint8_t* buf, size_t buflen) {
        Writer w(buf, buflen);
        w.put<letter_t>(lsp.origin);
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
        check_count(n, "LINK-STATE");
        try {
            size_t n_self = 0;
            for(size_t i = 0; i < n; i++) {
                const auto ng = r.get_nginfo_t();
                check_id(ng.id, "LINK-STATE");
                if (ng.cost == 0) n_self++;
                else check_link_cost(ng.cost, "LINK-STATE");
                nginfos.push_back(ng);
            }
            if (n_self != 1) throw std::runtime_error("expected exactly one self (cost 0) tuple, got " + std::to_string(n_self));
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse LINK-STATE packet: " + std::string(e.what()));
        }
        return nginfos; // { nginfo_t { id, cost, sockaddr } }
    }

    // reads one framed LINK-STATE off the ON socket; throws on error/EOF
    nginfo_list_t recv_link_state_msg(TcpSocket& s, uint8_t* buf, size_t buflen) {
        if (!s.read_exact(buf, 1)) throw std::runtime_error("ON connection lost!");
        size_t n = static_cast<size_t>(buf[0]);
        check_count(n, "LINK-STATE");
        size_t len = 1 + 9 * n;
        if (len > buflen) throw std::runtime_error("LINK-STATE too big");
        if (!s.read_exact(buf + 1, len - 1)) throw std::runtime_error("ON connection lost!");
        return parse_link_state_msg(buf, len);
    }

    // throws on error!
    lsp_info_t parse_lsp_msg(uint8_t* buf, size_t len) {
        Reader r(buf, len);
        lsp_info_t lsp;
        lsp.origin = r.get<letter_t>();
        check_id(lsp.origin, "LSP origin");
        lsp.seqno = r.get<seqno_t>();
        const auto n = r.get<uint8_t>(); // get 1B count
        check_count(n, "LSP");
        try {
            for(size_t i = 0; i < n; i++) {
                const auto ci = r.get_costinfo_t();
                check_id(ci.id, "LSP");
                check_link_cost(ci.cost, "LSP");
                lsp.costs.push_back(ci);
            }
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse LSP packet: " + std::string(e.what()));
        }
        return lsp;
    }
}