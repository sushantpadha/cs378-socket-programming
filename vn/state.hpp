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
        graph_t graph{};

        lsp_info_t cached_lsp;
        uint8_t cached_lsp_buf[1024];
        size_t cached_lsp_len = 0;

        State(sockaddr_t sa, TcpSocket& _on_sock, UdpSocket& _udp_sock) : my_sa(sa), on_sock(_on_sock), udp_sock(_udp_sock) {
            reset_link_state();
        }

        void reset_link_state() {
            nbrs.clear();
            for(size_t i = 0; i < MAX_NODES; i++) {
                for(size_t j = 0; j < MAX_NODES; j++) {
                    graph[i][j] = NO_LINK;
                }
            }
        }

        void on_link_state(const nginfo_list_t& nginfos) {
            LOG_INF("[state] parsed link state; processing...");

            reset_link_state();
            size_t my_idx = vn::letter_idx(my_id);

            for (auto& nginfo : nginfos) {
                size_t idx = vn::letter_idx(nginfo.id);
                if (nginfo.cost == 0) {
                    my_id = nginfo.id;
                    LOG_INF("[state] set my_id to %c", my_id);
                    continue;
                }
                nbrs[nginfo.id] = nginfo.addr;
                graph[idx][my_idx] = graph[my_idx][idx] = nginfo.cost;
            }

            // inc seq no and send LSP
            my_seqno++;
            send_own_lsp();
        }

        void on_lsp(const lsp_info_t& lsp, const uint8_t* buf, size_t n, const sockaddr_t* except) {
            // check seqno
            if (lsp.seqno <= seqnos[vn::letter_idx(lsp.origin)])
                return;

            // update my state -- only graph
            seqnos[vn::letter_idx(lsp.origin)] = lsp.seqno;
            size_t origin_idx = vn::letter_idx(lsp.origin);

            for (auto& costinfo : lsp.costs) {
                size_t idx = vn::letter_idx(costinfo.id);
                graph[idx][origin_idx] = graph[origin_idx][idx] = costinfo.cost;
            }

            // flood it
            flood(buf, n, except);
        }

        void send_own_lsp() {
            LOG_INF("[state] sending LSP");
            _update_lsp();
            for(size_t i = 0; i < nbrs.size(); i++) {
                udp_sock.send_to(cached_lsp_buf, cached_lsp_len, &nbrs[i]);
            }
        }

        void flood(const uint8_t* buf, size_t n, const sockaddr_t* except) {
            for(size_t i = 0; i < nbrs.size(); i++) {
                if (&nbrs[i] == except)
                    continue;
                udp_sock.send_to(buf, n, &nbrs[i]);
            }
        }

        void print_graph() {
            // print every cell as dd and print a header row with letter names A through Z
            printf("  ");
            for (size_t i = 0; i < MAX_NODES; i++) {
                printf("%c ", static_cast<letter_t>('A' + i));
            }
            printf("\n");

            for (size_t i = 0; i < MAX_NODES; i++) {
                printf("%c ", static_cast<letter_t>('A' + i));
                for (size_t j = 0; j < MAX_NODES; j++) {
                    printf("%2d ", graph[i][j]);
                }
                printf("\n");
            }
        }

        void _update_lsp() {
            // if state updated
            if (my_seqno > cached_lsp.seqno) {
                costinfo_list_t costs;

                // go over costs for my letter id, add all those costs to the list whose mapping is in nbrs
                const auto& row = graph[letter_idx(my_id)];
                for(size_t idx = 0; idx < MAX_NODES; idx++) {
                    if (row[idx] == NO_LINK)
                        continue;
                    auto it = nbrs.find(idx);
                    if (it != nbrs.end())
                        costs.push_back({static_cast<letter_t>('A'+idx), row[idx]});
                }

                lsp_info_t lsp{my_id, my_seqno, costs};
                cached_lsp_len = LSP_MSGLEN_CONST + LSP_MSGLEN_FACTOR * lsp.costs.size();
                make_lsp(lsp, cached_lsp_buf, sizeof(cached_lsp_buf));
            }
        }
    };

}