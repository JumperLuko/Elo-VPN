# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""A STUN server for the lab: UDP and TCP on every address given."""
import socket, struct, sys, threading
def answer(d, a):
    ip = ipb(a[0]); tid = d[8:20]; cookie = struct.pack('!I', 0x2112A442)
    x = bytes(p ^ q for p, q in zip(ip, cookie + tid))
    v = struct.pack('!BBH', 0, 1 if len(ip) == 4 else 2, a[1] ^ 0x2112) + x
    return struct.pack('!HHI', 0x101, 4 + len(v), 0x2112A442) + tid + struct.pack('!HH', 0x20, len(v)) + v
def ipb(s): return socket.inet_pton(socket.AF_INET6 if ':' in s else socket.AF_INET, s)
def udp(ip):
    s = socket.socket(socket.AF_INET6 if ':' in ip else socket.AF_INET, socket.SOCK_DGRAM); s.bind((ip, 3478))
    while True:
        d, a = s.recvfrom(2048)
        if len(d) >= 20: s.sendto(answer(d, a), a)
def tcp(ip):
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind((ip, 3478)); s.listen(8); keep = []
    while True:
        c, a = s.accept(); keep.append(c); d = c.recv(100)
        if len(d) >= 20: c.send(answer(d, a))
for ip in sys.argv[1:]:
    threading.Thread(target=udp, args=(ip,)).start()
    if ':' not in ip: threading.Thread(target=tcp, args=(ip,)).start()
