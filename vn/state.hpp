#pragma once
#include "common.hpp"
#include "utils.hpp"
#include "base_socket.hpp"
#include "messages.hpp"

// * Local view of the network held by VN --- this is the brain
//
// graph_[i][j] (symmetric, indexed by idx (0..25) not id (A..Z)):
//   0        no link (absent or unknown); prints as -1
//   > 0      cost of a real link i-j
//
// priority order for updation:
//   - own row:    LINK-STATE from the ON... LSPs do not affect it when I_TRUST_ORACLE is set (README note 1)
//   - origin row: whole row is replaced by origin's youngest LSP (bcz LSP carries the full link state)
//   - unreachable nodes S': S'xS' wiped to 0 after every change when THEY_NOT_LIKE_US is set (README note 2)

namespace vn {
    class State {
        UdpSocket& udp_sock;

        letter_t id_{NO_ID};
        seqno_t seq_{0};

        std::array<seqno_t, MAX_NODES> seqnos_{}; // maps index to seqno
        sainfo_map_t nbrs_; // maps letter to sockaddr_in
        graph_t graph_{}; // 0 = no link, > 0 = link cost
        size_t num_nodes_{}; // derived from graph

        lsp_info_t cached_lsp_;
        uint8_t cached_lsp_buf_[1024];
        size_t cached_lsp_len_ = 0;

    public:
        State(UdpSocket& _udp_sock) : udp_sock(_udp_sock) {}

        void on_link_state(const nginfo_list_t& nginfos) {
            LOG_INF("[state] parsed link state; processing...");

            // find self id (parser guarantees exactly one cost-0 tuple)
            for (auto& nginfo : nginfos) {
                if (nginfo.cost == 0) {
                    id_ = nginfo.id;
                    LOG_INF("[state] set my_id to %c", id_);
                    break;
                }
            }
            
            if (!_has_id()) {
                LOG_ERR("[state] no valid self in link state");
                return;
            }

            size_t my_idx = vn::id2idx(id_);
            _reset_link_state(); // delete neigbour mapping + self row

            // update cost graph + neigbour list
            for (auto& nginfo : nginfos) {
                size_t idx = vn::id2idx(nginfo.id);
                if (idx == my_idx)
                    continue;
                nbrs_.push_back({nginfo.id, nginfo.addr});
                graph_[idx][my_idx] = graph_[my_idx][idx] = nginfo.cost;
            }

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
            const auto my_idx = id2idx(id_);

            if (!_is_new_lsp(lsp))
                return;
            const auto origin_idx = id2idx(lsp.origin);

            // update state -- only graph + seqno
            // assumes LSP contains full link state so zeroes out the rest (except possibly self row entries)
            seqnos_[origin_idx] = lsp.seqno;
            for (size_t i = 0; i < MAX_NODES; i++) {
                if (I_TRUST_ORACLE && i == my_idx) continue;
                graph_[i][origin_idx] = graph_[origin_idx][i] = 0;
            }

            for (auto& costinfo : lsp.costs) {
                size_t idx = vn::id2idx(costinfo.id);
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
                return is_valid_link(cost) ? printf("%2d\t", cost) : printf("-1\t");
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
            const char* sep = "";
            for (auto& nginfo : nglist) {
                printf("%s%c=%d", sep, nginfo.id, nginfo.cost);
                sep = ",";
            }
            printf("\n");
            sep = "";
            for (auto& nginfo : nglist) {
                printf("%s%c @ %s", sep, nginfo.id, sockaddr2str(&nginfo.addr).c_str());
                sep = ",";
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

        // id assigned by a LINK-STATE
        bool _has_id() const {
            return is_valid_id(id_);
        }

        // ready to send / process LSPs: id known and at least one neighbour to talk to
        bool _in_valid_state() const {
            return _has_id() && !nbrs_.empty();
        }

        // not our own LSP echoed back, and younger than anything seen from that origin
        bool _is_new_lsp(const lsp_info_t& lsp) const {
            return lsp.origin != id_ && lsp.seqno > seqnos_[id2idx(lsp.origin)];
        }

        // send to all neighbours, repeat for `reps`; skip address matching `except` if not null
        void _send_to_nbrs(const uint8_t* buf, size_t n, size_t reps, const sockaddr_in* except) {
            for(size_t i = 0; i < reps; i++)
                for(auto& [id, addr] : nbrs_) {
                    if (except && sockaddr_in_eq(&addr, except))
                        continue;
                    udp_sock.send_to(buf, n, &addr);
                }
        }

        // delete neighbour list + self row in cost graph
        void _reset_link_state() {
            nbrs_.clear();
            for(size_t i = 0; i < MAX_NODES; i++) {
                graph_[id2idx(id_)][i] = graph_[i][id2idx(id_)] = 0;
            }
            _update_num_nodes();
        }

        // update cached lsp
        void _update_lsp_cache() {
            costinfo_list_t costs;

            const auto& row = graph_[id2idx(id_)];
            for (const auto& [id, sa] : nbrs_) {
                const auto c = row[id2idx(id)];
                if (is_valid_link(c)) // own row may lose a link via an LSP when !I_TRUST_ORACLE
                    costs.push_back({id, c});
            }

            cached_lsp_ = {id_, seq_, costs};
            cached_lsp_len_ = make_lsp_msg(cached_lsp_, cached_lsp_buf_, sizeof(cached_lsp_buf_));
        }

        // go over graph and set num_nodes to be largest known (non-0) index + 1; never decreases; only used for printing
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
            const auto self = id2idx(id_);
            std::array<bool, MAX_NODES> reachable{};
            fixed_list_t<size_t> st{};
            st.push_back(self);

            reachable[self] = 1;
            
            while (!st.empty()) {
                const auto v = st.back(); st.pop_back();
                for (size_t i = 0; i < MAX_NODES; ++i)
                    if (is_valid_link(graph_[v][i]) && !reachable[i]) {
                        reachable[i] = 1;
                        st.push_back(i);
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