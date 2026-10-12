#pragma once
#include "common.hpp"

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

        void ip(in_addr ip) {
            put_raw(reinterpret_cast<const uint8_t*>(&ip.s_addr), sizeof(ip.s_addr));
        }
    };
}