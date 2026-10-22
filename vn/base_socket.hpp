#pragma once
#include "common.hpp"
#include "utils.hpp"

namespace vn {
    // RAII class for Fds
    class Fd {
        int fd_;
    public:
        explicit Fd(int fd) : fd_(fd) { if (fd < 0) { throw std::runtime_error("Invalid socket"); } }
        ~Fd() { if (fd_ != -1) close(fd_); }
        
        // copy & move disabled on this object
        Fd(const Fd&) = delete;
        Fd& operator=(const Fd&) = delete;
        Fd(Fd&&) = delete;
        Fd& operator=(Fd&&) = delete;

        int get() const { return fd_; }
    };

    // RAII class for sockets
    // - setup calls (connect/bind) throw on error
    // - io calls (send/recv) return false on error else true
    class TcpSocket {
        Fd fd_;
        sockaddr_in addr_;
    public:
        TcpSocket() : fd_(socket(AF_INET, SOCK_STREAM, 0)) { LOG_INF("[tcp] created socket %d", fd_.get()); }
        ~TcpSocket() {} // nothing to do

        // disable copy and move automatically
        int fd() const { return fd_.get(); }

        void connect(sockaddr_in addr) {
            if (::connect(fd(), (sockaddr*)&addr, sizeof(addr)) < 0) {
                throw std::runtime_error("Failed to connect to " + sockaddr2str(&addr) + ": " + std::string(strerror(errno)));
            }
            addr_ = addr;
            LOG_INF("[tcp %d] connected to %s", fd(), sockaddr2str(&addr).c_str());
        }

        // send exactly len bytes from buf
        bool send_exact(const uint8_t* buf, size_t len) noexcept {
            size_t sent = 0;
            while (sent < len) {
                ssize_t n = send(fd(), buf + sent, len - sent, 0);
                if (n <= 0) {
                    if (n<0) LOG_ERR("[tcp %d] send failed: pending %zu bytes, got n=%zd to %s: %s", fd(), len - sent, n, sockaddr2str(&addr_).c_str(), strerror(errno));
                    else LOG_ERR("[tcp %d] send failed: pending %zu bytes, got n=%zd to %s", fd(), len - sent, n, sockaddr2str(&addr_).c_str());
                    return false;
                }
                sent += n;
            }
            return true;
        }

        // read (blocking!) exactly len bytes into buf
        // ! assume total reads and size <= buflen
        // TODO: make this nonblocking + buffer for partial reads... need to handle actual dropping off vs partial but eventually correct read
        bool read_exact(uint8_t* buf, size_t len) noexcept {
            size_t got = 0;
            while (got < len) {
                ssize_t n = recv(fd(), buf + got, len - got, 0);
                if (n <= 0) {
                    if (n<0) LOG_ERR("[tcp %d] read failed: wanted %zu bytes, got=%zu from %s: %s", fd(), len, got, sockaddr2str(&addr_).c_str(), strerror(errno));
                    else LOG_INF("[tcp %d] peer closed: wanted %zu bytes, got=%zu from %s", fd(), len, got, sockaddr2str(&addr_).c_str());
                    return false;
                }
                got += n;
            }
            return true;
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

        void bind(sockaddr_in addr) {
            if (::bind(fd(), (sockaddr*)&addr, sizeof(addr)) < 0) {
                throw std::runtime_error("Failed to bind to " + sockaddr2str(&addr) + ": " + std::string(strerror(errno)));
            }
            LOG_INF("[udp %d] bound to %s", fd(), sockaddr2str(&addr).c_str());
        }

        bool send_to(const uint8_t* buf, size_t buflen, const sockaddr_in* addr) noexcept {
            ssize_t n = sendto(fd(), buf, buflen, 0, (sockaddr*)addr, sizeof(sockaddr_in));
            if ((int)n < 0 || (size_t)n != buflen) {
                LOG_ERR("[udp %d] send failed: pending %zu bytes, got n=%zd to %s: %s", fd(), buflen, n, sockaddr2str(addr).c_str(), strerror(errno));
                return false;
            }
            return true;
        }

        // ! assume total reads and size <= buflen
        // TODO: make this buffer for partial reads... need to handle actual dropping off vs partial but eventually correct read
        bool read_from(uint8_t* buf, size_t buflen, size_t* len, sockaddr_in* addr) noexcept {
            socklen_t sizeof_addr = sizeof(sockaddr_in);

            ssize_t n = recvfrom(fd(), buf, buflen, 0, (sockaddr*)addr, (socklen_t*)&sizeof_addr);
            if (n < 0) {
                LOG_ERR("[udp %d] read failed: got n=%zd from %s: %s", fd(), n, sockaddr2str(addr).c_str(), strerror(errno));
                return false;
            }
            *len = n;
            return true;
        }
    };
}