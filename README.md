# CS378 Socket Programming

## Team

| Name | Roll no. | GitHub |
|------|----------|--------|
| Sushant Padha | 24b1057 | [sushantpadha](https://github.com/sushantpadha) |
| Keerthi Ishwarya | 24b1038 | [Keerthi-Ishwarya](https://github.com/Keerthi-Ishwarya) |

---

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
The ON is a single Python file that uses only the standard library. It runs one `select` loop over the listening socket and every VN socket, with a 5 second timeout that doubles as the config file poll.

- **Connections:** The first VN to connect becomes A, the second B, and so on. Any connection beyond the node count in the config is kept open and ignored, which models a disconnected island.
- **CONNECT:** We keep a buffer per socket and read only the missing bytes, so a CONNECT that arrives in pieces is handled.
- **LINK-STATE:** The ON sends nothing until all N nodes have connected. After that it sends each VN its own tuple (cost 0) plus one tuple per neighbour. It sends again on every valid config change.
- **Config validation:** The parser skips blank lines and `#` comments. It accepts 2 to 26 nodes, requires each row to have the right number of costs, and accepts only `-1` or a cost from 1 to 65534. A bad file is rejected.
- **Reloads:** The ON compares the file's mtime on every timeout. A reload that fails validation or changes the node count is rejected, and the ON keeps using the last good graph.
- **Address:** The ON picks its own IP by asking the OS which interface it would use to reach an outside address. To skip auto-detect, set AUTO_DETECT = False and DEFAULT_IP at the top of ON.py.
- **Output:** It prints the matrix at startup and after each reload, and one `-> E: C=1,D=7,E=0` line per VN whenever it sends LINK-STATE.

### VN
The VN is C++20 and single threaded. It runs `select` over the ON socket and the UDP socket, and the select timeout is the time until the next periodic job.

- **Layout:** `base_socket.hpp` has RAII wrappers for the TCP and UDP sockets. `messages.hpp` has the encoders and parsers. `state.hpp` holds the graph and the flooding logic. `config.hpp` holds every tunable constant. `main.cpp` has only argument parsing and the loop.
- **Memory:** Nothing in the protocol path allocates on heap. We use fixed-size arrays (`fixed_list_t`, a 26x26 cost graph, static message buffers), so a node count of at most 26 is enforced by the types.
- **TCP:** LINK-STATE is read with an exact-length read. We read the count byte first, then the rest of the message. The read blocks, so partial reads stall the VN.
- **Parsing:** The parsers check the count (at most 26), every letter and every cost. A LINK-STATE must also contain exactly one cost-0 tuple. A malformed LINK-STATE ends the VN with an error. A malformed LSP is logged and dropped, so a stray packet cannot kill a running node.
- **On LINK-STATE:** The VN sets its letter, rebuilds its neighbour list and its own graph row, prints the neighbourhood (`E=0,C=1,D=7`), and sends its LSP.
- **On LSP:** The VN ignores LSPs it originated and any LSP whose seqno is not newer than the last one from that origin. Otherwise it replaces the origin's whole row, since an LSP carries the full link state, and forwards the packet unchanged to every neighbour except the one it came from. The encoded form of our own LSP is cached, so repeated sends do not re-encode it.
- **Reliability:** Our own LSP goes out 3 times and forwarded LSPs go out 2 times, to cover UDP loss. Both counts, the 20 second LSP period, and the 40 second print period are constants in `config.hpp`.
- **Output:** The graph is printed as a labelled upper-right triangle, in the same shape as the config file. Stdout is line buffered so redirected logs stay current. `LOGLEVEL=0|1|2` controls the stderr log.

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
- `run_vns.sh` - starts K VNs and writes one log per VN under `results/`
- `lab1/` - simple TCP client and server (`client.cpp`, `server.cpp`)
- `lab07-socket-programming.pdf` - PS for project

## Build (lab1)

```sh
cd lab1
g++ -o server server.cpp
g++ -o client client.cpp
```
