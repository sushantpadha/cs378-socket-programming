#pragma once
#include "common.hpp"
#include "utils.hpp"
#include "base_socket.hpp"
#include "messages.hpp"

namespace vn {
    class State {
        UdpSocket& udp_sock;

        letter_t id_{NO_ID};
        seqno_t seq_{0};

        std::array<seqno_t, MAX_NODES> seqnos_{}; // maps index to seqno
        sainfo_map_t nbrs_; // maps letter to sockaddr_in
        graph_t graph_{}; // takes values 0 (unknown), NO_LINK, or finite (in-between)
        size_t num_nodes_{}; // derived from graph

        lsp_info_t cached_lsp_;
        uint8_t cached_lsp_buf_[1024];
        size_t cached_lsp_len_ = 0;

    public:
        State(UdpSocket& _udp_sock) : udp_sock(_udp_sock) {}

        void on_link_state(const nginfo_list_t& nginfos) {
            LOG_INF("[state] parsed link state; processing...");

            // find self id
            for (auto& nginfo : nginfos) {
                if (nginfo.cost == 0) {
                    id_ = nginfo.id;
                    LOG_INF("[state] set my_id to %c", id_);
                    break;
                }
            }
            
            if (id_ == NO_ID || letter_idx(id_) >= MAX_NODES) {
                LOG_ERR("[state] no valid self in link state");
                return;
            }

            size_t my_idx = vn::letter_idx(id_);
            _reset_link_state(); // delete neigbour mapping + self row

            // update cost graph + neigbour list
            for (auto& nginfo : nginfos) {
                size_t idx = vn::letter_idx(nginfo.id);
                if (idx == my_idx || nginfo.cost == 0)
                    continue;
                nbrs_[nginfo.id] = nginfo.addr;
                graph_[idx][my_idx] = graph_[my_idx][idx] = nginfo.cost;
            }

            // sanity check
            if (!_in_valid_state()) { throw std::runtime_error("sanity check failed in on_link_state"); }

            // other graph update
            if constexpr (THEY_NOT_LIKE_US) _update_connected_graph();
            _update_num_nodes();

            // print link-state
            print_link_state(nginfos);

            // inc seq no and send LSP
            send_own_lsp();
        }

        void on_lsp(const lsp_info_t& lsp, const uint8_t* buf, size_t n, const sockaddr_in* except) {
            if (!_in_valid_state()) {
                LOG_INF("[state] ignoring LSP since self state is not valid (no valid id / no neighbours)");
                return;
            }
            const auto my_idx = letter_idx(id_);

            // ignore stale LSP or self LSP
            const auto origin_idx = letter_idx(lsp.origin);
            if (lsp.seqno <= seqnos_[origin_idx] || lsp.origin == id_)
                return;

            // update state -- only graph + seqno
            // assumes LSP contains full link state so zeroes out the rest (except possibly self row entries)
            seqnos_[origin_idx] = lsp.seqno;
            for (size_t i = 0; i < MAX_NODES; i++) {
                if (I_TRUST_ORACLE && i == my_idx) continue;
                graph_[i][origin_idx] = graph_[origin_idx][i] = 0;
            }

            for (auto& costinfo : lsp.costs) {
                size_t idx = vn::letter_idx(costinfo.id);
                if (I_TRUST_ORACLE && idx == my_idx) continue;
                graph_[idx][origin_idx] = graph_[origin_idx][idx] = costinfo.cost;
            }

            // other graph update
            if constexpr (THEY_NOT_LIKE_US) _update_connected_graph();
            _update_num_nodes();

            // flood it
            flood(buf, n, except);
        }

        void on_timeout_periodic() {
            if (!_in_valid_state()) {
                LOG_INF("[state] ignoring periodic update timeout since self state is not valid (no valid id / no neighbours)");
                return;
            }
            send_own_lsp();
        }

        void print_graph() {
            if (num_nodes_ < 2) return;
            const auto do_labels = true;

            auto _print_cost = [](cost_t cost) {
                if (cost == NO_LINK)
                    return printf("-1\t");
                if (cost == 0)
                    return printf("-1\t");
                return printf("%2d\t", cost);
            };

            // print every cell as dd and print a header row with letter names A through Z
            if (do_labels) {
                printf("  \t");
                for (size_t i = 1; i < num_nodes_; i++) {
                    printf("%c \t", static_cast<letter_t>('A' + i));
                }
                printf("\n");
            }

            for (size_t i = 0; i < num_nodes_ - 1; i++) {
                if (do_labels) printf("%c \t", static_cast<letter_t>('A' + i));
                for (size_t k = 0; k < i; ++k) printf("  \t");
                for (size_t j = i + 1; j < num_nodes_; j++) {
                    _print_cost(graph_[i][j]);
                }
                printf("\n");
            }
        }

        void print_link_state(const nginfo_list_t& nglist) {
            printf("LINK-STATE: ");
            for (auto& nginfo : nglist) {
                printf("%c=%d; ", nginfo.id, nginfo.cost);
            }
            printf("\n");
            for (auto& nginfo : nglist) {
                printf("%c @ %s; ", nginfo.id, sockaddr2str(&nginfo.addr).c_str());
            }
            printf("\n");
        }

private:

        void send_own_lsp() {
            seq_++;
            LOG_INF("[state] sending LSP @ seqno=%d; %d times", seq_, LSP_REPS);
            _update_lsp_cache();
            // assumes after update and until done sending, cached lsp is up to date
            _send_to_nbrs(cached_lsp_buf_, cached_lsp_len_, LSP_REPS, nullptr);
        }

        void flood(const uint8_t* buf, size_t n, const sockaddr_in* except) {
            _send_to_nbrs(buf, n, FLOOD_REPS, except);
        }

        // ----------------------------------------------------------------------------------------------------------

        bool _in_valid_state() {
            return ((id_ != NO_ID) && (letter_idx(id_) < MAX_NODES) && !nbrs_.empty());
        }

        // send to all neighbours, repeat for `reps`; skip address matching `except` if not null
        void _send_to_nbrs(const uint8_t* buf, size_t n, size_t reps, const sockaddr_in* except) {
            for(size_t i = 0; i < reps; i++)
                for(auto& [id, addr] : nbrs_) {
                    if (except && addr_eq(&addr, except))
                        continue;
                    udp_sock.send_to(buf, n, &addr);
                }
        }

        // delete neighbour list + self row in cost graph
        void _reset_link_state() {
            nbrs_.clear();
            for(size_t i = 0; i < MAX_NODES; i++) {
                graph_[letter_idx(id_)][i] = graph_[i][letter_idx(id_)] = 0;
            }
            _update_num_nodes();
        }

        // update cached lsp
        void _update_lsp_cache() {
            costinfo_list_t costs;

            const auto& row = graph_[letter_idx(id_)];
            for (const auto& [id, sa] : nbrs_) {
                const auto c = row[letter_idx(id)];
                if (c != 0 && c != NO_LINK) // for sanity, if c==0|-1 then it aint yo neighbour no mo
                    costs.push_back({id, row[letter_idx(id)]});
            }

            cached_lsp_ = {id_, seq_, costs};
            cached_lsp_len_ = make_lsp_msg(cached_lsp_, cached_lsp_buf_, sizeof(cached_lsp_buf_));
        }

        // go over graph and set num_nodes to be largest set index + 1; never decreases; only used for printing
        void _update_num_nodes() {
            for (size_t i = 0; i < MAX_NODES; i++) {
                for (size_t j = 0; j < MAX_NODES; j++) {
                    if (graph_[i][j] != 0)
                        num_nodes_ = std::max(num_nodes_, std::max(i+1, j+1));
                }
            }
        }

        // DFS to find disconnected vertices (S') and mark S'xS' with 0
        void _update_connected_graph() {
            const auto self = letter_idx(id_);
            std::array<bool, MAX_NODES> reachable{};
            std::array<size_t, MAX_NODES> st;
            size_t top = 0;
            st[top++] = self;

            reachable[self] = 1;
            
            while (top > 0) {
                const auto v = st[--top];
                for (size_t i = 0; i < MAX_NODES; ++i)
                    if (graph_[v][i] != 0 && graph_[v][i] != NO_LINK && !reachable[i]) {
                        reachable[i] = 1;
                        st[top++] = i;
                    }
            }

            // for all i: i is unreachable iff reachable[i]==0; mark cost = 0 (unknown state)
            for (size_t i = 0; i < MAX_NODES - 1; ++i) {
                for (size_t j = i; j < MAX_NODES; ++j) {
                    if (!reachable[i] && !reachable[j])
                        graph_[i][j] = graph_[j][i] = 0;
                }
            }
        }
    };


} // namespace vn