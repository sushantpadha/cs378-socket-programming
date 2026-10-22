# CS378 Socket Programming

Code for the CS378 networks socket programming labs.

## TODO

### protocol
Specify protocol for CONNECT, LINK-STATE, LSP in `protocols.txt`
- Byte layouts for CONNECT, LINK-STATE, LSP (field, size, byte order)
    - DONE

### ON
Write ON in Python
- **Parts:** Parser for config file, Timer for file (read mtime), TCP Server (ls), Select loop
- **Setup:** Start TCP server :5000
- **State:** Track label->(ip, port, socket) and (label x label)->cost and file mtime
- **Loop: Use `select` on listener, as well as all CONNECT'ed VN sockets + a timer for file**
    - Listener readable: accept if you still are accepting; create new socket and new letters
    - VN readable: read CONNECT message if possible, update label->(ip,port,socket)
    - If all VNs connected for the first time: Send LINK-STATE to each VN
    - On timeout: If mtime changed, reparse, rebuild topology, resend LINK-STATE packets

Note: Do nice error handling, ensure no leaks, ensure partial reads are handled (ADVANCED)

### VN
Write VN in C++
- **Parts:** TCP client (to ON), UDP socket, LSP codec, flooding logic, select loop
- **Setup:** bind udp_sock (selfIP, UDPport); connect on_sock to (ON_IP,ON_TCPport) and send CONNECT(selfIP,UDPport)
- **State:** own letter; own seqno; for neighbours: letter -> (ip,port,cost); track seqno[26], graph of 26x26
- **Loop:** select(on_sock, udp_sock, timeout)
    - on_sock readable -> LINK-STATE:
        - parse; own letter = cost-0 tuple; update neighbours + own row in graph
        - print "E=0,C=1,D=7"
        - own seq++, send own LSP to all neighbours (2-3x)
    - udp_sock readable -> LSP:
        - if pkt.seq > seq[origin]: update seq + graph row, forward to neighbours except sender
        - else drop
    - Periodic (20s): own seq++, resend own LSP
    - Periodic (40s): print full graph

Note: Do nice error handling, ensure no leaks, ensure partial reads are handled (ADVANCED)

#### Note 1
An LSP can give me data about my own link. In a real system this would be ascertained using self-initiated probes only. Here (I believe) that role is of the Oracle. Hence, I can choose to NOT trust any external LSP about my own link state and rely solely on the Oracle(™) (pun not intended).

#### Note 2
At some point a VN may become disconnected from a subset of graph nodes while still holding their internal costs. This is clearly stale data and it may be better to reset their state and only trust a fresh new LSP when that part of the graph reconnects. This increases delay to reach a good global view but is arguable more correct.

Let S be the set of nodes reachable from me (BFS over finite costs) and S' the rest. After the reset the graph satisfies:
- S x S: costs from the latest LSPs (or LINK-STATE for my own row).
- S x S': no link (-1). This is *known*, not assumed.
- S' x S': unknown (0). We cannot vouch for these, so we drop them.

## Layout

- `lab1/` - simple TCP client and server (`client.cpp`, `server.cpp`)
- `lab07-socket-programming.pdf` - PS for project

## Build (lab1)

```sh
cd lab1
g++ -o server server.cpp
g++ -o client client.cpp
```
