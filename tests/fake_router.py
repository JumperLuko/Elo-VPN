# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""A router that answers NAT-PMP, PCP or UPnP, only as much as Elo asks."""
import socket, struct, sys
kind, wan = sys.argv[1:]
if kind in ('natpmp', 'pcp'):
    s = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM); s.setsockopt(41, 26, 0); s.bind(('::', 5351))
    while True:
        d, a = s.recvfrom(1100)
        if kind == 'natpmp':
            if d[0] == 2: s.sendto(struct.pack('!BBHI', 0, 128 + d[1], 1, 1), a)
            elif d[1] == 0: s.sendto(struct.pack('!BBHI', 0, 128, 0, 1) + socket.inet_aton(wan), a)
            else: s.sendto(struct.pack('!BBHI', 0, 129, 0, 1) + d[4:8] + struct.pack('!I', 3600), a)
        elif d[0] == 2:
            ext = d[44:60] if ':ffff:' not in a[0] else bytes(10) + b'\xff\xff' + socket.inet_aton(wan)
            s.sendto(struct.pack('!BBBBII', 2, 0x81, 0, 0, 3600, 1) + bytes(12) + d[24:44] + ext, a)
else:
    import http.server, threading
    XML = ('<root><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>'
           '<controlURL>/ctl</controlURL></service></serviceList></device></root>').encode()
    first = [1]
    class H(http.server.BaseHTTPRequestHandler):
        def out(self, code, b): self.send_response(code); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
        def do_GET(self): self.out(200, XML)
        def do_POST(self):
            b = self.rfile.read(int(self.headers['Content-Length'])).decode(); act = self.headers['SOAPAction']
            if 'GetExternal' in act: self.out(200, f'<x><NewExternalIPAddress>{wan}</NewExternalIPAddress></x>'.encode())
            elif '<NewLeaseDuration>3600' in b: self.out(500, b'<errorCode>725</errorCode>')
            elif first[0]: first[0] = 0; self.out(500, b'<errorCode>718</errorCode>')
            else: self.out(200, b'<ok/>')
    threading.Thread(target=http.server.HTTPServer(('0.0.0.0', 5000), H).serve_forever).start()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(('', 1900))
    s.setsockopt(0, socket.IP_ADD_MEMBERSHIP, socket.inet_aton('239.255.255.250') + socket.inet_aton('192.168.1.1'))
    while True:
        d, a = s.recvfrom(2000)
        s.sendto(b'HTTP/1.1 200 OK\r\nST: x\r\nLOCATION: http://192.168.1.1:5000/d.xml\r\n\r\n', a)
