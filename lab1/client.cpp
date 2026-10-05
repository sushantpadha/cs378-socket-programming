#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h> 
#include <sys/stat.h>

#include <string>
#include <iostream>

struct Options
{
    size_t port;
    std::string ip;
    std::string msg;
};

struct ClientSocket {
    int fd;
    sockaddr_in addr;

    ClientSocket(int fd, sockaddr_in addr) {
        if (fd < 0) {
            throw std::runtime_error("Invalid socket");
        }
        this->fd = fd;
        this->addr = addr;
    }

    ~ClientSocket() {
        close(fd);
    }

    // copy and move are disabled on this object
    ClientSocket(const ClientSocket&) = delete;
    ClientSocket& operator=(const ClientSocket&) = delete;
    ClientSocket (ClientSocket&&) = delete;
    ClientSocket& operator=(ClientSocket&&) = delete;

    void connect() {
        if (::connect(fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
            throw std::runtime_error("Failed to connect to server");
        }
    }

    size_t send_message(std::string msg) {
        const size_t total = msg.size();
        const char* data = msg.c_str();
        size_t sent = 0;
        while (sent < total) {
            ssize_t n = send(fd, data + sent, total - sent, 0);
            if (n < 0) {
                throw std::runtime_error("Failed to send message");
            }
            sent += n;
        }
        return sent;
}
};

Options read_args(int argc, char* argv[]) {
    if (argc != 4) {
        std::cerr << "Usage: " << argv[0] << " port ip message" << std::endl;
        throw std::runtime_error("Invalid arguments");
    }

    Options o;
    o.port = std::stoi(argv[1]);
    o.ip = argv[2];
    o.msg = argv[3];
    return o;
}

int create_socket() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        throw std::runtime_error("Failed to create socket");
    }
    return fd;
}

sockaddr_in create_address(std::string ip, size_t port) {
    sockaddr_in a{0};
    a.sin_family = AF_INET; // IPv4
    a.sin_port = htons(port); // port in network byte order
    inet_pton(AF_INET, ip.c_str(), &a.sin_addr); // convert ip to network byte order
    return a;
}

int main(int argc, char* argv[]) {
    // simple TCP client to send a message

    Options o = read_args(argc, argv);

    int fd = create_socket();
    sockaddr_in addr = create_address(o.ip, o.port);

    auto mysock = ClientSocket(fd, addr); 

    mysock.connect();

    mysock.send_message(o.msg);

    return 0;
}