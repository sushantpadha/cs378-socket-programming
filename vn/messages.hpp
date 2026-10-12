#pragma once
#include "common.hpp"
#include "codec.hpp"

namespace vn {
    void make_connect(const addr_t& addr, uint8_t* buf, size_t buflen) {
        Writer w(buf, buflen);
        w.ip(addr.sin_addr);
        w.put<port_t>(addr.sin_port);
    }
}