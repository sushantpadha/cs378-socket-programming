#pragma once
#include "common.hpp"
#include "utils.hpp"

namespace vn {
    struct State {
        sockaddr_t my_sa;
        TcpSocket& on_sock;
        UdpSocket& udp_sock;

        letter_t my_id{-1};
        seqno_t my_seqno{0};
        sainfo_map_t nbrs;
        std::array<seqno_t, MAX_NODES> seqnos{};
        graph_t graph{}; // takes values 0 (unknown), NO_LINK, or finite (in-between)
        size_t num_nodes{};

        lsp_info_t cached_lsp;
        uint8_t cached_lsp_buf[1024];
        size_t cached_lsp_len = 0;

        State(sockaddr_t sa, TcpSocket& _on_sock, UdpSocket& _udp_sock) : my_sa(sa), on_sock(_on_sock), udp_sock(_udp_sock) {
            nbrs.clear();
            for (size_t i = 0; i < MAX_NODES; i++) {
                for (size_t j = 0; j < MAX_NODES; j++) {
                    graph[i][j] = 0;
                }
            }
        }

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

            reset_link_state();
            size_t my_idx = -1;

            // find self idx
            for (auto& nginfo : nginfos) {
                if (nginfo.cost == 0) {
                    my_id = nginfo.id;
                    LOG_INF("[state] set my_id to %c", my_id);
                    continue;
                }
            }

            // update cost graph + neigbour list
            for (auto& nginfo : nginfos) {
                size_t idx = vn::letter_idx(nginfo.id);
                nbrs[nginfo.id] = nginfo.addr;
                graph[idx][my_idx] = graph[my_idx][idx] = nginfo.cost;
            }
            update_num_nodes();

            // inc seq no and send LSP
            send_own_lsp();
        }

        void on_lsp(const lsp_info_t& lsp, const uint8_t* buf, size_t n, const sockaddr_t* except) {
            // check seqno + origin
            if (lsp.seqno <= seqnos[vn::letter_idx(lsp.origin)] || lsp.origin == my_id)
                return;

            // update my state -- only graph + seqno
            seqnos[vn::letter_idx(lsp.origin)] = lsp.seqno;
            size_t origin_idx = vn::letter_idx(lsp.origin);

            for (auto& costinfo : lsp.costs) {
                size_t idx = vn::letter_idx(costinfo.id);
                graph[idx][origin_idx] = graph[origin_idx][idx] = costinfo.cost;
            }
            update_num_nodes();

            // flood it
            flood(buf, n, except);
        }

        void send_own_lsp() {
            my_seqno++;
            LOG_INF("[state] sending LSP @ seqno=%d; %d times", my_seqno, LSP_REPS);
            _update_lsp_cache();
            // ! assumes after update and until done sending, cached lsp is up to date

            for (int i = 0; i < LSP_REPS; i++)
                for(auto& [id, addr] : nbrs) {
                    udp_sock.send_to(cached_lsp_buf, cached_lsp_len, &addr);
                }
        }

        void flood(const uint8_t* buf, size_t n, const sockaddr_t* except) {
            for(auto& [id, addr] : nbrs) {
                if (addr_cmp(&addr, except))
                    continue;
                udp_sock.send_to(buf, n, &addr);
            }
        }

        void print_graph() {
            // print every cell as dd and print a header row with letter names A through Z
            printf("  ");
            for (size_t i = 1; i < num_nodes; i++) {
                printf("%c ", static_cast<letter_t>('A' + i));
            }
            printf("\n");

            for (size_t i = 0; i < num_nodes; i++) {
                printf("%c ", static_cast<letter_t>('A' + i));
                for (size_t j = i + 1; j < num_nodes; j++) {
                    printf("%2d ", graph[i][j]==NO_LINK ? -1 : graph[i][j]);
                }
                printf("\n");
            }
        }

        // update cached lsp
        void _update_lsp_cache() {
            costinfo_list_t costs;

            // go over costs for my letter id, add all those costs to the list whose mapping is in nbrs
            const auto& row = graph[letter_idx(my_id)];
            for(size_t idx = 0; idx < MAX_NODES; idx++) {
                if (row[idx] == NO_LINK)
                    continue;
                auto it = nbrs.find('A'+idx);
                if (it != nbrs.end())
                    costs.push_back({static_cast<letter_t>('A'+idx), row[idx]});
            }

            cached_lsp = {my_id, my_seqno, costs};
            cached_lsp_len = LSP_MSGLEN_CONST + LSP_MSGLEN_FACTOR * cached_lsp.costs.size();
            make_lsp(cached_lsp, cached_lsp_buf, sizeof(cached_lsp_buf));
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