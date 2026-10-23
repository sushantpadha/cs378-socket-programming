# CS378 Socket Programming

There are two programs:

- The Oracle Node (ON) is written in Python (`ON/ON.py`). It reads a config file with the link costs, listens on TCP port 5000, and tells each node who its neighbours are.
- The Virtual Node (VN) is written in C++ (`vn/`). It connects to the ON, learns its neighbours, and then exchanges link-state packets (LSPs) with them over UDP. Every 20 seconds it re-sends its own LSP, and every 40 seconds it prints the graph it knows.

The first VN to connect becomes node A, the second B, and so on. If you edit the config file while the ON is running, the ON notices and sends every VN its new neighbour list. The config file holds the upper-right triangle of the cost matrix, tab separated, with `-1` for no link (see `ON/config.txt`). Message formats are in `protocols.txt`, and the problem statement is `lab07-socket-programming.pdf`.

## Build and run

```sh
make                                              # builds bin/vn
python3 ON/ON.py ON/config.txt                    # start the ON first
./bin/vn <my_ip> <my_port> <on_ip> [<on_port>]    # one per node, each with its own port
./run_vns.sh K IP START_PORT ON_IP [ON_PORT]      # helper: starts K VN's with addrs IP:START_PORT, ... IP:START_PORT + K-1
```

Start one VN for each node in the config (`ON/config.txt` has 5). The ON sends nothing until all of them have connected. The ON prints the address it listens on when it starts. Set `LOGLEVEL=0|1|2` in the environment to change how much the VN logs.

## Progress

### protocol
Specify protocol for CONNECT, LINK-STATE, LSP in `protocols.txt`
- Exact byte layouts for CONNECT, LINK-STATE, LSP (field, size, byte order)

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

Note: Do nice error handling, ensure no leaks, ensure partial reads are handled.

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

## Known limitations

- A sequence number that restarts from 0 is not handled, as the problem statement allows.
- If a VN disconnects after connecting, the ON exits and everything has to be restarted.
- LSPs have no checksum beyond the one UDP provides.
- Aging on entries is not implemented.

## Layout

- `ON/` - the Oracle Node and an example config
- `vn/` - the Virtual Node
- `protocols.txt` - byte layouts of CONNECT, LINK-STATE and LSP
- `lab1/` - simple TCP client and server (`client.cpp`, `server.cpp`)
- `lab07-socket-programming.pdf` - PS for project

## Build (lab1)

```sh
cd lab1
g++ -o server server.cpp
g++ -o client client.cpp
```
