#pragma once
#include "common.hpp"

namespace vn {

    inline addr_t make_address(const std::string& ip, port_t port) {
        sockaddr_in a{0};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        int err = inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
        if (err != 1) {
            throw std::runtime_error("Invalid IP address");
        }
        return a;
    }

    // RAII class for Fds
    class Fd {
        int fd_;
    public:
        explicit Fd(int fd) {
            if (fd < 0) {
                throw std::runtime_error("Invalid socket");
            }
            this->fd_ = fd;
        }
        ~Fd() {
            if (fd_ != -1) close(fd_);
        }
        // copy disabled on this object
        Fd(const Fd&) = delete;
        Fd& operator=(const Fd&) = delete;
        Fd(Fd&&) = delete;
        Fd& operator=(Fd&&) = delete;

        int get() const { return fd_; }

        // Fd (Fd&& o) noexcept {
        //     fd = o.fd;
        //     o.fd = -1;
        // }
        // Fd& operator=(Fd&& o) {
        //     std::swap(fd, o.fd);
        // }
    };

    // RAII class for sockets
    class TcpSocket {
        Fd fd_;
    public:
        TcpSocket() : fd_(socket(AF_INET, SOCK_STREAM, 0)) {}
        ~TcpSocket() {} // nothing to do

        // disable copy and move automatically
        int fd() const { return fd_.get(); }

        void connect(addr_t addr) {
            if (::connect(fd(), (sockaddr*)&addr, sizeof(addr)) < 0) {
                throw std::runtime_error("Failed to connect to server");
            }
        }

        size_t send_all(const uint8_t* buf, size_t buflen) {
            size_t sent = 0;
            while (sent < buflen) {
                ssize_t n = send(fd(), buf + sent, buflen - sent, 0);
                if (n < 0) {
                    throw std::runtime_error("Failed to send message");
                }
                sent += n;
            }
            return sent;
        }

        // ! assume total reads and size <= buflen
        // TODO: make this buffer for partial reads... need to handle actual dropping off vs partial but eventually correct read
        size_t read_all(uint8_t* buf, size_t buflen) {
            size_t read = 0;
            while (read < buflen) {
                ssize_t n = recv(fd(), buf+read, buflen-read, 0);
                if (n < 0) {
                    throw std::runtime_error("Failed to receive message");
                }
                if (n == 0) {
                    break;
                }
                read += n;
            }
            return read;
        }

        // TODO: use this to allow partial reads?
        void set_nonblocking() {
            // TODO
        }
    };

    // RAII class for UDP sockets
    class UdpSocket {
        Fd fd_;
    public:
        UdpSocket() : fd_(socket(AF_INET, SOCK_DGRAM, 0)) {}
        ~UdpSocket() {} // nothing to do

        // disable copy and move automatically

        int fd() const { return fd_.get(); }

        void bind(addr_t addr) {
            if (::bind(fd(), (sockaddr*)&addr, sizeof(addr)) < 0) {
                throw std::runtime_error("Failed to bind to socket");
            }
        }

        size_t send_to(const uint8_t* buf, size_t buflen, const addr_t& addr) {
            ssize_t n = sendto(fd(), buf, buflen, 0, (sockaddr*)&addr, sizeof(addr));
            if (n < 0 || n != buflen) {
                throw std::runtime_error("Failed to send message");
            }
            return n;
        }

        // ! assume total reads and size <= buflen
        // TODO: make this buffer for partial reads... need to handle actual dropping off vs partial but eventually correct read
        size_t read_from(uint8_t* buf, size_t buflen, addr_t& addr) {
            socklen_t sizeof_addr = sizeof(addr);

            ssize_t n = recvfrom(fd(), buf, buflen, 0, (sockaddr*)&addr, (socklen_t*)&sizeof_addr);
            if (n < 0) {
                throw std::runtime_error("Failed to receive message");
            }
            return n;
        }
    };
}