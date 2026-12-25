"""Speaks like elod, with made up friends, to look at the window."""
import json, os, socket, sys, threading
path, kind = sys.argv[1:]
P = lambda i, n, ip, up=False, hint='', via='', ms=-1, **k: dict(id=i, name=n, ip=ip, up=up, hint=hint, via=via, ms=ms, rx=18_400_000, tx=2_100_000, addr='[2001:db8::1]:24601' if up else '', ip6=f'fd66:e10::{i[:4]}:{i[4:]}' if up else '', ver='0.5.0' if up else '',
    net6=True, nat='easy', shake=42, mac='02:3f:' + ':'.join(i[k:k + 2] for k in (0, 2, 4, 6)), key=(i * 8), **{'for': 4260}, **k)
S = dict(version='0.1.0', on=True, ready=True, error='', name='Alice', ip='10.66.83.17', ip6='fd66:e10::7c1e:90ab',
         v4=True, v6=True, udp=True, nat='easy', map='UPnP', pin=False, port=24601, open=False, lan=True, allow=['both/25565', 'udp/16261-16262', 'tcp/8080'], peers=[], nets=[])
CODE = 'elo-' + 'aebcq7xk2m5wz3nd' * 15
N = lambda i, n, st='member', mine=False, members=(), asks=(), code='': dict(id=i, name=n, state=st, mine=mine, members=list(members), asks=list(asks), code=code)
if kind == 'full':
    S['peers'] = [P('a1b2c3d4', 'Bob', '10.66.12.9', True, via='IPv6', ms=14), P('51b2c3d4', 'Carol', '10.66.140.77', True, via='IPv4', ms=31), P('01b2c3d4', 'Office laptop with a very long name', '10.66.3.4', True, via='TCP', ms=52),
                  P('91b2c3d4', 'Dave', '10.66.3.5', hint='connecting'), P('e1b2c3d4', 'Erin', '10.66.3.6', hint='waiting'), P('71b2c3d4', 'João', '10.66.3.7', hint='both_hard')]
    S['nets'] = [N('n1', 'Friday night', mine=True, members=['a1b2c3d4', '51b2c3d4', '91b2c3d4'], asks=[dict(id='x', name='Grace')], code=CODE), N('n2', 'Minecraft at Erin', members=['e1b2c3d4', '01b2c3d4', '71b2c3d4']),
                 N('n3', 'Studio', 'joining', members=['e1b2c3d4'], code=CODE[:200])]
if kind == 'off': S.update(on=False, ready=False, peers=[P('a1b2c3d4', 'Bob', '10.66.12.9', hint='starting')], nets=[N('n1', 'Friday night', mine=True, members=['a1b2c3d4'])])
if kind == 'error': S.update(on=False, ready=False, error='WireGuard: Operation not supported')
if os.path.exists(path): os.unlink(path)
s = socket.socket(socket.AF_UNIX); s.bind(path); s.listen(5)
def serve(c):
    for l in c.makefile():
        print(l.strip(), flush=True)
        c.send((json.dumps(S) + '\n').encode() if l.startswith(('watch', 'status')) else b'state 1 2 6\n' if l == 'tray\n' else b'err code\n' if l.startswith('paste') else b'ok\n')
while True: threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
