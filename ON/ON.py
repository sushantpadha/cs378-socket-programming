import sys
import os
import select
import socket
import struct
def parser(file):
    rows=[]
    with open(file,"r") as f:
        for line in f:
            line=line.strip()
            if not line or line.startswith("#"):
                continue
            try:
                vals=list(map(int,line.split()))
                rows.append(vals)
            except  ValueError:
                raise ValueError(f"invalid config line:{line}")
        n=len(rows)+1
        if not 2<=n<=26:
            raise ValueError("expected nodes btw 2 and 26")
        graph=[[0 for j in range(n)] for i in range(n)]

        for i , row in enumerate(rows):
            expected=n-i-1
            if len(row)!=expected:
                raise ValueError(
                    f" row {i+1}: expected {expected} cost,"
                    f"got {len(row)}"
                )
            for offset,cost in enumerate(row):
                if cost==-1:
                    continue
                j=i+offset+1
                graph[i][j]=cost
                graph[j][i]=cost
        return graph   #add checks for numof costs and reject invalid vals

def check_change(file,last_time):
   current_time=os.path.getmtime(file)
   if current_time!=last_time:
       return True,current_time
   return False, last_time

def create_socket():
      fd=socket.socket(socket.AF_INET,socket.SOCK_STREAM) #tcp
      return fd

def encode_link_state(entries):
    msg=bytearray()  #one byte for no.of entries
    msg.append(len(entries))
    for letter,ip,port,cost in entries:
        msg.extend(letter.encode("ascii"))
        msg.extend(socket.inet_aton(ip))
        msg.extend(struct.pack("!HH",port,cost))
    return bytes(msg)
def make_link_state(id,graph,vn):
    entries=[]
    #each node ..itself 0 cost
    self=vn[id]
    entries.append((
        chr(ord("A")+id),self["ip"],self["port"],0 ))   
    #nghb
    for j,cost in enumerate(graph[id]):
        if cost!=0:
            ngb=vn[j]
            entries.append((
                 chr(ord("A")+j),ngb["ip"],ngb["port"],cost ))
    return encode_link_state(entries)
def send_link_states(graph,vn,clients):
    n=len(graph)
    #dont send until  all config nodes connected
    if not all(i in vn for i in range(n)):
        return 
    for i in range(n):
        msg=make_link_state(i,graph,vn)
        sock=vn[i]["socket"]
        try:
            sock.sendall(msg)
            print(f"sent Link state to {chr(ord('A')+i)}")
        except OSError as e:
            print("Link state send failed:",e)    
       
                     

def main():
     if len(sys.argv)!=2:
         sys.exit(1)
     file=sys.argv[1]    
     graph=parser(file)
     n=len(graph)
     last_time=os.path.getmtime(file)
     fd=create_socket()
     fd.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
     fd.bind(("0.0.0.0",5000))  #put ip
     fd.listen()
     
     clients={}
     vn={}
     next_id=0
     while True:
         socks=[fd]+ list(clients)
         readable,_,_=select.select(socks,[],[],5)
         for sock in readable:
             #new VN wants to connect
             if sock==fd:
                 newfd,addr=fd.accept()
                 if next_id>=n:
                     newfd.close()
                     continue
                 id=next_id
                 next_id+=1
                 label=chr(ord("A")+id)
                 info={
                     "id": id,
                     "label": label,
                     "socket":newfd,
                     "buffer":bytearray(),
                     "connected":False,
                 }
                 clients[newfd]=info
             else:
                 info=clients[sock]
                 try:
                     if info["connected"]:
                         extra=sock.recv(1)
                         if extra:
                             print(f"unexpected TCP data from {info ['label']}")
                         else:
                             print(f"{info['label']} disconnected")
                         id=info["id"]
                         clients.pop(sock,None)
                         vn.pop(id,None)
                         sock.close()
                         continue        
                     needed=6-len(info["buffer"])
                     data=sock.recv(needed)
                     if not data:
                         clients.pop(sock,None)
                         vn.pop(info["id"], None)
                         sock.close()
                         continue
                     info["buffer"].extend(data)
                     if len(info["buffer"])==6:
                         msg=bytes(info["buffer"])
                         ip=socket.inet_ntoa(msg[:4])
                         port=int.from_bytes(msg[4:6],"big")
                         info["ip"]=ip
                         info["port"]=port
                         info["connected"]=True
                         id=info["id"]
                         vn[id]=info
                         print(f"{info['label']} CONNECT: {ip}:{port}")
                         if all(i in vn for i in range(n)):
                             send_link_states(graph,vn,clients)
                 except OSError as e:
                     id=info["id"]
                     clients.pop(sock,None)
                     vn.pop(info["id"],None)
                     sock.close()

            
         try:
             current_time=os.path.getmtime(file)
             if current_time!=last_time:
                 graph=parser(file)
                 if len(graph) != n:
                        print("Config update rejected: node count changed")
                 else:
                       print("Configuration changed updating LINK-STATE")
                       if all(i in vn for i in range(n)):
                             send_link_states(graph, vn, clients)
    
                 last_time=current_time
         except OSError as e:
             print("config file error: ",e)         
                 
if __name__== "__main__":
    main()






