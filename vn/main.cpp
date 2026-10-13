#include "base_socket.hpp"
#include "messages.hpp"
#include "common.hpp"
#include "utils.hpp"
#include "state.hpp"

struct Options {
    std::string my_ip;
    vn::port_t my_port;
    std::string on_ip;
    vn::port_t on_port; // 5000
};

inline void print_usage() {
    std::cout << "Usage: ./vn <my_ip> <my_port> <on_ip> [<on_port>]" << std::endl;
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
    
    // start udp socket
    vn::UdpSocket udp_sock{};
    udp_sock.bind(my_addr);

    // start on socket
    vn::TcpSocket on_sock{};
    on_sock.connect(on_addr);

    // my state
    vn::State st{my_addr, on_sock, udp_sock};

    // send connect
    vn::make_connect(my_addr, msg_buf, MSG_BUFLEN);
    if ( !on_sock.send_all(msg_buf, vn::CONNECT_MSGLEN) ) {
        LOG_ERR("Failed to send CONNECT message to ON!");
        exit(1);
    }

    // select loop
    auto next_lsp   = vn::clock_t::now() + vn::LSP_PERIOD;
    auto next_print = vn::clock_t::now() + vn::PRINT_PERIOD;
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
        auto now  = vn::clock_t::now();
        auto next = std::min(next_lsp, next_print);
        auto wait = std::max(next - now, vn::duration_t(0));
        auto tv   = vn::get_timeval(wait);
        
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

                st.on_link_state(nglist);

            } catch (std::exception& e) {
                printf("[ERROR] Failed to read from ON: %s\n", e.what());
            }
        }

        // deal with UDP's LSP messages
        if (FD_ISSET(udp_sock.fd(), &rfds)) {
            try {
                // read LSP
                size_t len;
                vn::sockaddr_t recv_from;
                if (!udp_sock.read_from(msg_buf, MSG_BUFLEN, &len, &recv_from))
                    throw std::runtime_error("read_all failed");
                auto lsp = vn::parse_lsp(msg_buf, len);

                // ! ensure msg_buf is not misused so that flooding goes on as usual
                st.on_lsp(lsp, msg_buf, len, &recv_from);

            } catch (std::exception& e) {
                printf("[ERROR] Failed to read from VN: %s\n", e.what());
            }
        }

        // time outs
        now = vn::clock_t::now();

        if (now >= next_lsp) {
            st.send_own_lsp();
            next_lsp += vn::LSP_PERIOD;
            if (next_lsp <= now) next_lsp = now + vn::LSP_PERIOD; // deal with missed timeouts
        }

        if (now >= next_print) {
            st.print_graph();
            next_print += vn::PRINT_PERIOD;
            if (next_print <= now) next_print = now + vn::PRINT_PERIOD;
        }
    }
    
}