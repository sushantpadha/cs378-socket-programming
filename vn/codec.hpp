#pragma once
#include "common.hpp"
#include "utils.hpp"

namespace vn {
    // helper for writing message
    class Writer {
        uint8_t* buf_;
        size_t cap_;
        size_t pos_ = 0;
    public:
        Writer(uint8_t* buf, size_t cap) : buf_(buf), cap_(cap) {}
        template <std::unsigned_integral T>
        void put(T v) {
            if (pos_ + sizeof(T) > cap_) throw std::runtime_error("Writer overflow");
            if constexpr (sizeof(T) == 2)       v = htons(v);
            else if constexpr (sizeof(T) == 4)  v = htonl(v);
            static_assert(sizeof(T) <= 4, "no 64-bit fields in this protocol");

            std::memcpy(buf_ + pos_, &v, sizeof(T));
            pos_ += sizeof(T);
        }

        void put_raw(const uint8_t* v, size_t len) {
            if (pos_ + len > cap_) throw std::runtime_error("Writer overflow");
            std::memcpy(buf_ + pos_, v, len);
            pos_ += len;
        }

        void put_sockaddr(const sockaddr_t& sa) {
            put_raw(reinterpret_cast<const uint8_t*>(&sa.sin_addr.s_addr), sizeof(sa.sin_addr.s_addr));
            put_raw(reinterpret_cast<const uint8_t*>(&sa.sin_port), sizeof(sa.sin_port));
        }

        void put_costinfo_t(const costinfo_t& ci) {
            put<uint8_t>(ci.id);
            put<cost_t>(ci.cost);
        }
    };

    // helper for reading message
    class Reader {
        const uint8_t* buf_;
        size_t cap_;
        size_t pos_ = 0;
    public:
        Reader(const uint8_t* buf, size_t cap) : buf_(buf), cap_(cap) {}
        // template argument must be passed!
        template <std::unsigned_integral T>
        T get() {
            static_assert(sizeof(T) <= 4, "no 64-bit fields in this protocol");
            if (pos_ + sizeof(T) > cap_) throw std::runtime_error("Reader underflow");
            T v;
            std::memcpy(&v, buf_ + pos_, sizeof(T));
            if constexpr (sizeof(T) == 2)      v = ntohs(v);
            else if constexpr (sizeof(T) == 4) v = ntohl(v);
            pos_ += sizeof(T);
            return v;
        }

        void get_raw(uint8_t* v, size_t len) {
            if (pos_ + len > cap_) throw std::runtime_error("Reader underflow");
            std::memcpy(v, buf_ + pos_, len);
            pos_ += len;
        }

        sockaddr_t get_sockaddr() {
            sockaddr_t a{};
            a.sin_family = AF_INET;
            get_raw(reinterpret_cast<uint8_t*>(&a.sin_addr.s_addr), 4);
            get_raw(reinterpret_cast<uint8_t*>(&a.sin_port), 2);
            return a;
        }

        nginfo_t get_nginfo_t() {
            const auto id = static_cast<letter_t>(get<uint8_t>());
            const auto sockaddr = get_sockaddr();
            const auto cost = get<cost_t>();
            return {id, cost, sockaddr};
        }

        costinfo_t get_costinfo_t() {
            const auto id = static_cast<letter_t>(get<uint8_t>());
            const auto cost = get<cost_t>();
            return {id, cost};
        }

        size_t remaining() const { return cap_ - pos_; }

        void get_remaining(uint8_t* buf) {
            get_raw(buf, remaining());
        }
    };
}