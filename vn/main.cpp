#include "base_socket.hpp"
#include "messages.hpp"

struct Options {
    std::string my_ip;
    int my_port;
    std::string on_ip;
    int on_port; // 5000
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

    // send connect
    uint8_t connect_msg_buf[8];
    vn::make_connect(my_addr, connect_msg_buf, sizeof(connect_msg_buf));
    on_sock.send_all(connect_msg_buf, sizeof(connect_msg_buf));

    // select loop
}