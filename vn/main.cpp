#include "base_socket.hpp"
#include "messages.hpp"
#include "common.hpp"
#include "utils.hpp"

struct Options {
    std::string my_ip;
    vn::port_t my_port;
    std::string on_ip;
    vn::port_t on_port; // 5000
};

inline void print_usage() {
    std::cout << "Usage: ./client <my_ip> <my_port> <on_ip> [<on_port>]" << std::endl;
}

Options parse_args(int argc, char** argv) {
    if (argc < 4 || argc > 5) {
        print_usage();
        exit(1);
    }
    Options o;
    o.my_ip = argv[1];
    o.my_port = atoi(argv[2]);
    o.on_ip = argv[3];
    o.on_port = (argc==5) ? atoi(argv[4]) : vn::ON_PORT;
    return o;
}

// static buffers
static const size_t MSG_BUFLEN = 1024;
static uint8_t msg_buf[MSG_BUFLEN];

int main(int argc, char** argv) {
    // read args + setup
    Options o = parse_args(argc, argv);
    const auto on_addr = vn::make_address(o.on_ip, o.on_port);
    const auto my_addr = vn::make_address(o.my_ip, o.my_port);
    
    // my state
    vn::letter_t my_id{-1};
    vn::seqno_t my_seqno{0};
    std::vector<vn::seqno_t> default_seqnos(vn::MAX_NODES, 0);
    const vn::nginfo_list_t default_ngs(
        vn::MAX_NODES, vn::nginfo_t{}
    );
    const std::vector<std::vector<vn::cost_t>> default_costs(
        vn::MAX_NODES, std::vector<vn::cost_t>(vn::MAX_NODES, -1)
    );
    auto my_ngs = default_ngs;
    auto my_seqnos = default_seqnos;
    auto my_costs = default_costs;

    // start udp socket
    vn::UdpSocket udp_sock{};
    udp_sock.bind(my_addr);

    // start on socket
    vn::TcpSocket on_sock{};
    on_sock.connect(on_addr);

    // send connect
    vn::make_connect(my_addr, msg_buf, MSG_BUFLEN);
    if ( !on_sock.send_all(msg_buf, MSG_BUFLEN) ) {
        LOG_ERR("Failed to send CONNECT message to ON!");
        exit(1);
    }

    // select loop
    auto next_deadline = vn::clock_t::now() + vn::seconds_t(vn::AGE_TIMEOUT_SECONDS);
    bool reading = true;
    while (reading)
    {
        // setup fd set
        fd_set rfds;
        FD_ZERO(&rfds);
        int maxfd = std::max(udp_sock.fd(), on_sock.fd());
        FD_SET(udp_sock.fd(), &rfds);
        FD_SET(on_sock.fd(), &rfds);

        // setup timeval
        auto now = vn::clock_t::now();
        auto wait = std::max(next_deadline - now, vn::duration_t(0));
        auto tv = vn::get_timeval(wait);
        
        // select
        int n = select(maxfd + 1, &rfds, NULL, NULL, &tv);
        if (n < 0) {
            if (errno == EINTR) continue;
            LOG_ERR("select failed: %s", strerror(errno));
            exit(1);
        }
        
        // deal with ON's LINK-STATE message
        if (FD_ISSET(on_sock.fd(), &rfds)) {
            try {
                // read link state
                size_t len;
                if (!on_sock.read_all(msg_buf, MSG_BUFLEN, &len))
                    throw std::runtime_error("read_all failed");

                auto nglist = vn::parse_link_state(msg_buf, len);
                // update my state
                my_ngs = default_ngs;
                my_costs = default_costs;
                size_t my_idx = vn::letter_idx(my_id);

                for (auto& nginfo : nglist) {
                    size_t idx = vn::letter_idx(nginfo.id);
                    my_ngs[idx] = nginfo;
                    my_costs[idx][my_idx] = my_costs[my_idx][idx] = nginfo.cost;
                }
            } catch (std::exception& e) {
                printf("[ERROR] Failed to read from ON: %s\n", e.what());
            }
        }

        // deal with UDP's LSP messages
        if (FD_ISSET(udp_sock.fd(), &rfds)) {
            try {
                // read link state
                size_t len;
                if (!udp_sock.read_from(msg_buf, MSG_BUFLEN, &len, NULL))
                    throw std::runtime_error("read_all failed");

                auto nglist = vn::parse_link_state(msg_buf, len);
                // update my state
                my_ngs = default_ngs;
                my_costs = default_costs;
                size_t my_idx = vn::letter_idx(my_id);

                for (auto& nginfo : nglist) {
                    size_t idx = vn::letter_idx(nginfo.id);
                    my_ngs[idx] = nginfo;
                    my_costs[idx][my_idx] = my_costs[my_idx][idx] = nginfo.cost;
                }
            } catch (std::exception& e) {
                printf("[ERROR] Failed to read from ON: %s\n", e.what());
            }
        }
    }
    
}