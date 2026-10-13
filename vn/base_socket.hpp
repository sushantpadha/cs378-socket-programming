#pragma once
#include "common.hpp"
#include "utils.hpp"

namespace vn {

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
        sockaddr_t addr_;
    public:
        TcpSocket() : fd_(socket(AF_INET, SOCK_STREAM, 0)) {
            LOG_INF("[tcp] created socket %d", fd_.get());
        }
        ~TcpSocket() {} // nothing to do

        // disable copy and move automatically
        int fd() const { return fd_.get(); }

        void connect(sockaddr_t addr) {
            if (::connect(fd(), (sockaddr*)&addr, sizeof(addr)) < 0) {
                throw std::runtime_error("Failed to connect to server: " + std::string(strerror(errno)));
            }
            addr_ = addr;
            LOG_INF("[tcp %d] connected to %s:%d", fd(), addr2str(&addr).c_str(), ntohs(addr.sin_port));
        }

        size_t send_all(const uint8_t* buf, size_t buflen) noexcept {
            size_t sent = 0;
            while (sent < buflen) {
                ssize_t n = send(fd(), buf + sent, buflen - sent, 0);
                if (n < 0) {
                    LOG_ERR("[tcp %d] failed to send %zu bytes (n=%d) to %s:%d: %s",
                        fd(), buflen, n, addr2str(&addr_).c_str(), ntohs(addr_.sin_port), strerror(errno));
                    return false;
                }
                sent += n;
            }
            return true;
        }

        // ! assume total reads and size <= buflen
        // TODO: make this buffer for partial reads... need to handle actual dropping off vs partial but eventually correct read
        bool read_all(uint8_t* buf, size_t buflen, size_t* len) noexcept {
            size_t read = 0;
            while (read < buflen) {
                ssize_t n = recv(fd(), buf+read, buflen-read, 0);
                if (n < 0) {
                    LOG_ERR("[tcp %d] failed to read bytes (n=%d) from %s:%d: %s",
                        fd(), n, addr2str(&addr_).c_str(), ntohs(addr_.sin_port), strerror(errno));
                    return false;
                }
                if (n == 0)
                    break;
                read += n;
                if (read > buflen){
                    LOG_ERR("[tcp %d] failed to read bytes (read=%d > buflen=%d) from %s:%d",
                        fd(), (int)n, buflen, addr2str(&addr_).c_str(), ntohs(addr_.sin_port));
                    return false;
                }
            }
            *len = read;
            return true;
        }

        // TODO: use this to allow partial reads?
        void set_nonblocking() {
            // TODO
            LOG_INF("[tcp %d] set nonblocking", fd());
        }
    };

    // RAII class for UDP sockets
    class UdpSocket {
        Fd fd_;
    public:
        UdpSocket() : fd_(socket(AF_INET, SOCK_DGRAM, 0)) {
            LOG_INF("[udp] created socket %d", fd_.get());
        }
        ~UdpSocket() {} // nothing to do

        // disable copy and move automatically

        int fd() const { return fd_.get(); }

        void bind(sockaddr_t addr) {
            if (::bind(fd(), (sockaddr*)&addr, sizeof(addr)) < 0) {
                throw std::runtime_error("Failed to bind to socket: " + std::string(strerror(errno)));
            }
            LOG_INF("[udp %d] bound to %s:%d", fd(), addr2str(&addr).c_str(), ntohs(addr.sin_port));
        }

        bool send_to(const uint8_t* buf, size_t buflen, const sockaddr_t* addr) noexcept {
            ssize_t n = sendto(fd(), buf, buflen, 0, (sockaddr*)&addr, sizeof(sockaddr_t));
            if ((int)n < 0 || (size_t)n != buflen) {
                LOG_ERR("[udp %d] failed to send %zu bytes (n=%d) to %s:%d: %s", fd(), buflen, static_cast<int>(n), addr2str(addr).c_str(), ntohs(addr->sin_port), strerror(errno));
                return false;
            }
            return true;
        }

        // ! assume total reads and size <= buflen
        // TODO: make this buffer for partial reads... need to handle actual dropping off vs partial but eventually correct read
        bool read_from(uint8_t* buf, size_t buflen, size_t* len, sockaddr_t* addr) noexcept {
            const socklen_t sizeof_addr = sizeof(sockaddr_t);

            ssize_t n = recvfrom(fd(), buf, buflen, 0, (sockaddr*)&addr, (socklen_t*)&sizeof_addr);
            if (n < 0) {
                LOG_ERR("[udp %d] failed to read bytes (n=%d) from %s:%d: %s", fd(), n, addr2str(addr).c_str(), ntohs(addr->sin_port), strerror(errno));
                return false;
            }
            *len = n;
            return true;
        }
    };
}