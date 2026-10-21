#!/usr/bin/env python3

import os
import select
import socket
import struct
import sys


def parser(file):
    rows = []
    with open(file, "r") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            try:
                vals = list(map(int, line.split()))
                rows.append(vals)
            except ValueError:
                raise ValueError(f"invalid config line:{line}")
        n = len(rows) + 1
        if not 2 <= n <= 26:
            raise ValueError("expected nodes btw 2 and 26")
        
        # NOTE: using 0 to represent NO_LINK
        graph = [[0 for j in range(n)] for i in range(n)]

        for i, row in enumerate(rows):
            expected = n - i - 1
            if len(row) != expected:
                raise ValueError(
                    f" row {i + 1}: expected {expected} cost, got {len(row)}"
                )
            for offset, cost in enumerate(row):
                # disallow 65535 == -1 as well
                if cost >= 65535 or cost < -1 or cost == 0:
                    raise ValueError(f" row {i + 1}, posn {offset + 1}: bad cost {cost}")
                if cost == -1:
                    continue
                j = i + offset + 1
                graph[i][j] = cost
                graph[j][i] = cost
        return graph


def check_change(file, last_time):
    current_time = os.path.getmtime(file)
    if current_time != last_time:
        return True, current_time
    return False, last_time


def print_matrix(graph):
    n = len(graph)
    print("   " + "".join(f"{chr(ord('A') + j):>4}" for j in range(n)))
    for i in range(n):
        row = "".join(f"{(graph[i][j] if graph[i][j] or i == j else -1):>4}" for j in range(n))
        print(f"{chr(ord('A') + i):>3}{row}")


def create_socket():
    fd = socket.socket(socket.AF_INET, socket.SOCK_STREAM)  # tcp
    return fd


# see format in protocols.txt
def encode_link_state(entries):
    msg = bytearray()  # one byte for no. of entries
    msg.append(len(entries))
    for letter, ip, port, cost in entries:
        msg.extend(letter.encode("ascii"))
        msg.extend(socket.inet_aton(ip))
        msg.extend(struct.pack("!HH", port, cost))
    return bytes(msg)


def make_link_state(id, graph, vn):
    entries = []
    # each node ..itself 0 cost
    self = vn[id]
    entries.append((chr(ord("A") + id), self["ip"], self["port"], 0))
    # nghb
    for j, cost in enumerate(graph[id]):
        if cost != 0:
            ngb = vn[j]
            entries.append((chr(ord("A") + j), ngb["ip"], ngb["port"], cost))
    return encode_link_state(entries)


def send_link_states(graph, vn, clients):
    n = len(graph)
    # dont send until  all config nodes connected
    if not all(i in vn for i in range(n)):
        return
    for i in range(n):
        msg = make_link_state(i, graph, vn)
        sock = vn[i]["socket"]
        try:
            sock.sendall(msg)
            summary = ",".join(f"{chr(ord('A') + j)}={c}" for j, c in enumerate(graph[i]) if c or j == i)
            print(f"  -> {chr(ord('A') + i)}: {summary}")
        except OSError as e:
            print("[ERR] Link state send failed:", e)


# ! CONNECT: IP (4B) PORT (2B) is hardcoded in recieve logic
def main():
    timeout = 5  # seconds
    self_ip_str  = "0.0.0.0"
    
    # print usage
    if len(sys.argv) < 2:
        print(f"Usage: python3 {sys.argv[0]} <config_file> [<ip> (default: {self_ip_str})] [<timeout> (default: {timeout})]")
        sys.exit(1)
        
    file = sys.argv[1]
    # check file exists
    if not os.path.exists(file):
        print(f"[ERR] Config file {file} not found")
        sys.exit(1)
    
    if len(sys.argv) > 2:
        self_ip_str = sys.argv[2]
    if len(sys.argv) > 3:
        timeout = int(sys.argv[3])
    
    # parse config file
    graph = parser(file)
    n = len(graph)
    last_time = os.path.getmtime(file)
    
    # create socket
    fd = create_socket()
    fd.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    fd.bind((self_ip_str, 5000))  # put ip
    fd.listen()
    print(f"[INF] config {file}: {n} nodes")
    print_matrix(graph)
    print(f"[INF] listening on {self_ip_str}:5000, waiting for {n} VNs")

    # main loop
    clients = {}  # after accept, before CONNECT: maps socketfd -> Dict[id, label, socket, buffer, connected]
    vn = {}       # after CONNECT:                maps id       -> Dict[id, label, socket, buffer, connected]
    next_id = 0
    islands = []
    
    while True:
        socks = [fd] + list(clients)
        readable, _, _ = select.select(socks, [], [], timeout)
        # read from all sockets
        for sock in readable:
            # new VN wants to connect
            if sock == fd:
                newfd, _ = fd.accept()
                # found disconnected island
                if next_id >= n:
                    # keep it as it is no interaction with it
                    islands.append(newfd)
                    continue
                
                id = next_id
                next_id += 1
                label = chr(ord("A") + id)
                info = {
                    "id": id,
                    "label": label,
                    "socket": newfd,
                    "buffer": bytearray(),
                    "connected": False,
                }
                clients[newfd] = info
                
            # VN already connected
            else:
                info = clients[sock]
                try:
                    # VN socket readable though already connected -- it was disconnected
                    if info["connected"]:
                        extra = sock.recv(1)
                        if extra:
                            print(f"[ERR] recv unexpected TCP data from {info['label']}")
                        else:
                            print(f"{info['label']} disconnected")
                            
                        id = info["id"]
                        clients.pop(sock, None)
                        vn.pop(id, None)
                        sock.close()
                        print("[ERR] a VN dropped, exiting as this is impossible acc to PS; restart ON and all VNs")
                        sys.exit(1)
                    
                    # otherwise, read data
                    needed = 6 - len(info["buffer"])
                    if needed == 0:
                        continue  # ! this should never happen; but we dont care anyway
                    
                    data = sock.recv(needed)
                    if not data:
                        clients.pop(sock, None)
                        vn.pop(info["id"], None)
                        sock.close()
                        print(f"[ERR] can't recv needed={needed} bytes from {info['label']}")
                        continue
                    
                    info["buffer"].extend(data)
                    # are we done reading?
                    if len(info["buffer"]) == 6:
                        msg = bytes(info["buffer"])
                        ip = socket.inet_ntoa(msg[:4])
                        port = int.from_bytes(msg[4:6], "big")
                        
                        info["ip"] = ip
                        info["port"] = port
                        info["connected"] = True
                        id = info["id"]
                        vn[id] = info
                        print(f"[INF] {info['label']} = {ip}:{port}")

                        # send LINK-STATE to all if done
                        if all(i in vn for i in range(n)):
                            print("[INF] all connected, sending LINK-STATE")
                            send_link_states(graph, vn, clients)
                            
                except OSError as e:
                    id = info["id"]
                    clients.pop(sock, None)
                    vn.pop(info["id"], None)
                    sock.close()
                    print(f"[ERR] oserror during reading from {info['label']}: {e}")
                    if info["connected"]:
                        print("[ERR] a VN dropped, exiting; restart ON and all VNs")
                        sys.exit(1)

        # timeout: check if config file has changed
        try:
            changed, last_time = check_change(file, last_time)
            if changed:
                graph = parser(file)
                if len(graph) != n:
                    print("[ERR] Config update rejected: node count changed")
                else:
                    print("Configuration changed updating LINK-STATE")
                    print_matrix(graph)
                    if all(i in vn for i in range(n)):
                        send_link_states(graph, vn, clients)

        except (OSError, ValueError) as e:
            print("[ERR] config file error:", e)


if __name__ == "__main__":
    main()
