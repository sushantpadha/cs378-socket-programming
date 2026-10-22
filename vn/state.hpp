#pragma once
#include "common.hpp"
#include "utils.hpp"
#include "base_socket.hpp"
#include "messages.hpp"

namespace vn {
    struct State {
        UdpSocket& udp_sock;

        letter_t my_id{NO_ID};
        seqno_t my_seqno{0};

        std::array<seqno_t, MAX_NODES> seqnos{};
        sainfo_map_t nbrs;
        graph_t graph{}; // takes values 0 (unknown), NO_LINK, or finite (in-between)
        size_t num_nodes{};

        lsp_info_t cached_lsp;
        uint8_t cached_lsp_buf[1024];
        size_t cached_lsp_len = 0;

        State(UdpSocket& _udp_sock) : udp_sock(_udp_sock) {}

        void reset_link_state() {
            // delete neighbour list + self row in cost graph
            nbrs.clear();
            for(size_t i = 0; i < MAX_NODES; i++) {
                graph[letter_idx(my_id)][i] = graph[i][letter_idx(my_id)] = 0;
            }
            update_num_nodes();
        }

        void on_link_state(const nginfo_list_t& nginfos) {
            LOG_INF("[state] parsed link state; processing...");

            // find self id
            for (auto& nginfo : nginfos) {
                if (nginfo.cost == 0) {
                    my_id = nginfo.id;
                    LOG_INF("[state] set my_id to %c", my_id);
                    break;
                }
            }
            
            if (my_id == NO_ID || letter_idx(my_id) >= MAX_NODES) {
                LOG_ERR("[state] no valid self in link state");
                return;
            }

            size_t my_idx = vn::letter_idx(my_id);
            reset_link_state();

            // update cost graph + neigbour list
            for (auto& nginfo : nginfos) {
                size_t idx = vn::letter_idx(nginfo.id);
                if (idx == my_idx || nginfo.cost == 0)
                    continue;
                nbrs[nginfo.id] = nginfo.addr;
                graph[idx][my_idx] = graph[my_idx][idx] = nginfo.cost;
            }
            update_num_nodes();

            // print link-state
            print_link_state(nginfos);

            // inc seq no and send LSP
            send_own_lsp();
        }

        void on_lsp(const lsp_info_t& lsp, const uint8_t* buf, size_t n, const sockaddr_in* except) {
            // check seqno + origin
            const auto origin_idx = letter_idx(lsp.origin);
            if (lsp.seqno <= seqnos[origin_idx] || lsp.origin == my_id)
                return;

            // update state -- only graph + seqno
            seqnos[origin_idx] = lsp.seqno;
            for (size_t i = 0; i < MAX_NODES; i++) {
                graph[i][origin_idx] = graph[origin_idx][i] = 0;
            }

            for (auto& costinfo : lsp.costs) {
                size_t idx = vn::letter_idx(costinfo.id);
                graph[idx][origin_idx] = graph[origin_idx][idx] = costinfo.cost;
            }
            update_num_nodes();

            // flood it
            flood(buf, n, except);
        }

        void send_own_lsp() {
            if (my_id == NO_ID || letter_idx(my_id) >= MAX_NODES) {
                LOG_INF("[state] not sending LSP since my_id is invalid");
                return;
            }
            if (nbrs.empty()) {
                LOG_INF("[state] not sending LSP since nbrs is empty");
                return;
            }

            my_seqno++;
            LOG_INF("[state] sending LSP @ seqno=%d; %d times", my_seqno, LSP_REPS);
            _update_lsp_cache();
            // ! assumes after update and until done sending, cached lsp is up to date

            for (int i = 0; i < LSP_REPS; i++)
                for(auto& [id, addr] : nbrs) {
                    udp_sock.send_to(cached_lsp_buf, cached_lsp_len, &addr);
                }
        }

        void flood(const uint8_t* buf, size_t n, const sockaddr_in* except) {
            for(int i = 0; i < FLOOD_REPS; i++)
                for(auto& [id, addr] : nbrs) {
                    if (addr_cmp(&addr, except))
                        continue;
                    udp_sock.send_to(buf, n, &addr);
                }
        }

        void print_graph() {
            if (num_nodes < 2) return;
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
                for (size_t i = 1; i < num_nodes; i++) {
                    printf("%c \t", static_cast<letter_t>('A' + i));
                }
                printf("\n");
            }

            for (size_t i = 0; i < num_nodes - 1; i++) {
                if (do_labels) printf("%c \t", static_cast<letter_t>('A' + i));
                for (size_t k = 0; k < i; ++k) printf("  \t");
                for (size_t j = i + 1; j < num_nodes; j++) {
                    _print_cost(graph[i][j]);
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
                printf("%c @ %s; ", nginfo.id, addr2str(&nginfo.addr).c_str());
            }
            printf("\n");
        }

        // update cached lsp
        void _update_lsp_cache() {
            costinfo_list_t costs;

            // NOTE: costs come from our `graph` row, not straight from ON's LINK-STATE;
            // a stale LSP from a neighbour can overwrite this row briefly, we rely on
            // the next LSP / LINK-STATE to converge it back
            const auto& row = graph[letter_idx(my_id)];
            for (auto& [id, sa] : nbrs) {
                const auto c = row[letter_idx(id)];
                if (c != 0 && c != NO_LINK)
                    costs.push_back({id, row[letter_idx(id)]});
            }

            cached_lsp = {my_id, my_seqno, costs};
            cached_lsp_len = make_lsp_msg(cached_lsp, cached_lsp_buf, sizeof(cached_lsp_buf));
        }

        void update_num_nodes() {
            // go over graph and set num_nodes to be largest set index + 1
            num_nodes = 0;
            for (size_t i = 0; i < MAX_NODES; i++) {
                for (size_t j = 0; j < MAX_NODES; j++) {
                    if (graph[i][j] != 0)
                        num_nodes = std::max(num_nodes, std::max(i+1, j+1));
                }
            }
        }
    };


} // namespace vn