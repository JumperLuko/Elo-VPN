# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""A router that answers NAT-PMP, PCP or UPnP, only as much as Elo asks. It
writes down what is open after each request. With "no" at the end it refuses."""
import re, socket, struct, sys
kind, wan, *no = sys.argv[1:]
doors = {}
def door(proto, inside, life, who):
    if life: doors[proto, inside] = who
    else: doors.pop((proto, inside), 0)
    print('open:', *sorted(f'{p}/{n}' for p, n in doors), flush=True)
if kind in ('natpmp', 'pcp'):
    s = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM); s.setsockopt(41, 26, 0); s.bind(('::', 5351))
    while True:
        d, a = s.recvfrom(1100)
        if kind == 'natpmp':
            if d[0] == 2: s.sendto(struct.pack('!BBHI', 0, 128 + d[1], 1, 1), a)
            elif no: s.sendto(struct.pack('!BBHI', 0, 128 + d[1], 2, 1), a)
            elif d[1] == 0: s.sendto(struct.pack('!BBHI', 0, 128, 0, 1) + socket.inet_aton(wan), a)
            else:
                door('udp' if d[1] == 1 else 'tcp', int.from_bytes(d[4:6], 'big'), int.from_bytes(d[8:12], 'big'), 0)
                s.sendto(struct.pack('!BBHI', 0, 128 + d[1], 0, 1) + d[4:8] + d[8:12], a)
        elif d[0] == 2:
            six, life = ':ffff:' not in a[0], int.from_bytes(d[4:8], 'big'); what = 'v6' if six else {17: 'udp', 6: 'tcp'}[d[36]], int.from_bytes(d[40:42], 'big')
            if no or doors.get(what, d[24:36]) != d[24:36]: s.sendto(struct.pack('!BBBBII', 2, 0x81, 0, 2, 3600, 1) + bytes(12) + d[24:60], a); continue # opened with another key
            door(*what, life, d[24:36])
            ext = d[44:60] if ':ffff:' not in a[0] else bytes(10) + b'\xff\xff' + socket.inet_aton(wan)
            s.sendto(struct.pack('!BBBBII', 2, 0x81, 0, 0, 3600, 1) + bytes(12) + d[24:44] + ext, a)
else:
    import http.server, threading
    XML = ('<root><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>'
           '<controlURL>/ctl</controlURL></service></serviceList></device></root>').encode()
    first = [1]
    class H(http.server.BaseHTTPRequestHandler):
        def out(self, code, b): self.send_response(code); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
        def log_message(self, *a): pass
        def do_GET(self): self.out(200, XML)
        def do_POST(self):
            b = self.rfile.read(int(self.headers['Content-Length'])).decode(); act = self.headers['SOAPAction']
            of = lambda t: re.search(f'<{t}>(.*?)</', b)[1] if f'<{t}>' in b else ''; what = of('NewProtocol').lower(), int(of('NewExternalPort') or 0)
            if 'GetExternal' in act: self.out(200, f'<x><NewExternalIPAddress>{wan}</NewExternalIPAddress></x>'.encode())
            elif no: self.out(500, b'<errorCode>606</errorCode>')
            elif 'GetSpecific' in act: self.out(200, f'<x><NewInternalClient>{doors[what]}</NewInternalClient></x>'.encode()) if what in doors else self.out(500, b'<errorCode>714</errorCode>')
            elif 'DeletePort' in act: door(*what, 0, 0); self.out(200, b'<ok/>')
            elif '<NewLeaseDuration>3600' in b: self.out(500, b'<errorCode>725</errorCode>')
            elif first[0]: first[0] = 0; self.out(500, b'<errorCode>718</errorCode>')
            else: door(*what, 1, of('NewInternalClient')); self.out(200, b'<ok/>')
    threading.Thread(target=http.server.HTTPServer(('0.0.0.0', 5000), H).serve_forever).start()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(('', 1900))
    s.setsockopt(0, socket.IP_ADD_MEMBERSHIP, socket.inet_aton('239.255.255.250') + socket.inet_aton('192.168.1.1'))
    while True:
        d, a = s.recvfrom(2000)
        s.sendto(b'HTTP/1.1 200 OK\r\nST: x\r\nLOCATION: http://192.168.1.1:5000/d.xml\r\n\r\n', a)
