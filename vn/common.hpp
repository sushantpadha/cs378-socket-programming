#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h> 
#include <sys/stat.h>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <iostream>

namespace vn
{
    using letter_t = char;
    using cost_t = uint16_t;
    using seqno_t = uint32_t;

    using port_t = uint16_t;
    using addr_t = sockaddr_in;

    constexpr int  MAX_NODES = 26;
    constexpr port_t ON_PORT = 5000;

} // namespace VN
