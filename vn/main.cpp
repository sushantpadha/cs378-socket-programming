#include "base_socket.hpp"
#include "messages.hpp"
#include "common.hpp"
#include "utils.hpp"
#include "state.hpp"

// input options for program
struct Options {
    std::string my_ip;
    vn::port_t my_port;
    std::string on_ip;
    vn::port_t on_port; // 5000
};

inline void print_usage() {
    std::cout << "Usage: ./vn <my_ip> <my_port> <on_ip> [<on_port> (default 5000)]" << std::endl;
    std::cout << "\tSet LOGLEVEL=0|1|2 in environment" << std::endl;
}

Options parse_args(int argc, char** argv) {

    const char* val = std::getenv("LOGLEVEL");
    if (val && atoi(val) >= 0 && atoi(val) <= 2)
        g_log_level = atoi(val);

    // read args
    if (argc < 4 || argc > 5) {
        print_usage();
        exit(1);
    }

    // reject non-numeric / out of range ports
    auto to_port = [](const char* s) {
        int p = atoi(s);
        if (p < 1 || p > 65535) { std::cerr << "Bad port: " << s << std::endl; exit(1); }
        return static_cast<vn::port_t>(p);
    };

    Options o;
    o.my_ip = argv[1];
    o.my_port = to_port(argv[2]);
    o.on_ip = argv[3];
    o.on_port = (argc==5) ? to_port(argv[4]) : vn::ON_PORT;
    return o;
}

// static buffers
static const size_t MSG_BUFLEN = 1024;
static uint8_t msg_buf[MSG_BUFLEN];

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, 0); // line-buffer stdout so output shows up when redirected
    try {
        // read args + setup
        Options o = parse_args(argc, argv);
        const auto on_addr = vn::make_sockaddr(o.on_ip, o.on_port);
        const auto my_addr = vn::make_sockaddr(o.my_ip, o.my_port);
        
        // start udp socket
        vn::UdpSocket udp_sock{};
        udp_sock.bind(my_addr);

        // start on socket
        vn::TcpSocket on_sock{};
        on_sock.connect(on_addr);

        // my state
        vn::State st{udp_sock};

        // send connect
        const auto len = vn::make_connect_msg(my_addr, msg_buf, MSG_BUFLEN);
        if ( !on_sock.send_exact(msg_buf, len) ) {
            LOG_ERR("Failed to send CONNECT message to ON!");
            exit(1);
        }

        // helpers
        fd_set rfds;
        int maxfd;
        auto reset_fdset = [&]() {
            FD_ZERO(&rfds);
            maxfd = std::max(udp_sock.fd(), on_sock.fd());
            FD_SET(udp_sock.fd(), &rfds);
            FD_SET(on_sock.fd(), &rfds);
            return rfds;
        };

        // select loop
        auto next_lsp   = vn::clock_t::now() + vn::LSP_PERIOD;
        auto next_print = vn::clock_t::now() + vn::PRINT_PERIOD;
        while (true)
        {
            // setup fd set
            reset_fdset();

            // setup timeval
            auto tv = vn::get_timeval_now(next_lsp, next_print);
            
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
                    auto nglist = vn::recv_link_state_msg(on_sock, msg_buf, MSG_BUFLEN);

                    st.on_link_state(nglist);

                } catch (std::exception& e) {
                    LOG_ERR("Failed to read from ON: %s", e.what());
                    LOG_ERR("Killing process");
                    exit(1);
                }
            }

            // deal with UDP's LSP messages
            if (FD_ISSET(udp_sock.fd(), &rfds)) {
                try {
                    // read LSP
                    size_t len;
                    vn::sockaddr_in recv_from;
                    if ( !udp_sock.read_from(msg_buf, MSG_BUFLEN, &len, &recv_from) )
                        throw std::runtime_error("read_all failed"); // caught; non-fatal
                    auto lsp = vn::parse_lsp_msg(msg_buf, len);

                    // ! ensure msg_buf is not misused so that flooding goes on as usual
                    st.on_lsp(lsp, msg_buf, len, &recv_from);

                } catch (std::exception& e) {
                    LOG_ERR("Failed to read from UDP: %s", e.what());
                }
            }

            // time outs
            auto now = vn::clock_t::now();

            if (now >= next_lsp) {
                st.on_timeout_periodic();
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
    catch (std::exception& e) {
        LOG_ERR("Exception in main (killing process): %s", e.what());
        exit(1);
    }
}