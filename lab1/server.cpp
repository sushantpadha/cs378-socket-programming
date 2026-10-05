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

struct ServerSocket {
    int fd;
    sockaddr_in addr;

    ServerSocket(int sock, sockaddr_in addr) {
        this->fd = sock;
        this->addr = addr;
    }

    ~ServerSocket() {
        if (fd>=0) close(fd);
    }

    ServerSocket(const ServerSocket&) = delete;
    ServerSocket& operator=(const ServerSocket&) = delete;
    ServerSocket (ServerSocket&&) = delete;
    ServerSocket& operator=(ServerSocket&&) = delete;

    void bind() {
        if (::bind(fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
            throw std::runtime_error("Failed to bind to socket");
        }
    }

    void listen(int n) {
        if (::listen(fd, n) < 0) {
            throw std::runtime_error("Failed to start listening on socket");
        }
    }

    // does accept + read
    std::string recv_message() {
        int f = accept(fd, NULL, NULL); // blocking call (waits for a connection)

        if (f < 0) {
            throw std::runtime_error("Failed to accept connection");
        }
        
        char buf[1024];

        try {

            // keep reading until the buffer is full or recv returns 0
            size_t off = 0;
            while (off < sizeof(buf)) {
                ssize_t n = recv(f, buf + off, sizeof(buf) - off, 0);
                if (n < 0) {
                    throw std::runtime_error("Failed to receive message");
                }
                if (n == 0)
                    break;
                off += n;
            }

            close (f);

            return std::string(buf, off);
        } catch (...) {
            close(f);
        }
    }
};

Options read_args(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " port ip" << std::endl;
        throw std::runtime_error("Invalid arguments");
    }

    Options o;
    o.port = std::stoi(argv[1]);
    o.ip = argv[2];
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
    // simple TCP server to recieve a (single) message

    Options o = read_args(argc, argv);

    int fd = create_socket();
    sockaddr_in addr = create_address(o.ip, o.port);

    auto mysock = ServerSocket(fd, addr); 

    mysock.bind();
    mysock.listen(10);

    std::cout << "Recieved message: " << mysock.recv_message() << std::endl;

    return 0;
}