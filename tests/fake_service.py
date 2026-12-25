"""Speaks like elod, with made up friends, to look at the window."""
import json, os, socket, sys, threading
path, kind = sys.argv[1:]
P = lambda i, n, ip, up=False, hint='', via='', ms=-1, **k: dict(id=i, name=n, ip=ip, up=up, hint=hint, via=via, ms=ms, rx=18_400_000, tx=2_100_000, addr='[2001:db8::1]:24601' if up else '', ip6=f'fd66:e10::{i[:4]}:{i[4:]}' if up else '', ver='0.5.0' if up else '',
    net6=True, chat=up, unread=0, nat='easy', shake=42, mac='02:3f:' + ':'.join(i[k:k + 2] for k in (0, 2, 4, 6)), key=(i * 8), **{'for': 4260}, **k)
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
M = lambda k, mine, state='sent', **x: dict(peer='a1b2c3d4', key=f'{k:016x}', mine=mine, at=1798225200000 + k * 41000, state=state, **x)
CHAT = [M(1, False, text='bora um Minecraft? 😄'), M(2, True, text='bora! deixa eu só terminar aqui'), M(3, True, text='abre o servidor na porta 25565 e me manda o modpack, o link antigo não funciona mais: https://example.com/uma/pasta/bem/comprida/modpack-versao-final-agora-vai.zip'),
        M(4, False, text='🔥🔥'), M(5, False, 'done', file='modpack.zip', size=48_200_000), M(6, True, 'refused', file='foto da viagem com um nome bem comprido mesmo.png', size=3_100_000),
        M(7, True, 'going', file='gravação.mkv', size=1_840_000_000), M(8, False, 'wait', file='mapa.tar.gz', size=212_000_000), M(9, True, 'lost', text='chegou?')] if kind == 'full' else []
if kind == 'full': S['peers'][1]['unread'] = 3
if os.path.exists(path): os.unlink(path)
s = socket.socket(socket.AF_UNIX); s.bind(path); s.listen(5)
def serve(c):
    global tray
    for l in c.makefile():
        print(l.strip(), flush=True)
        if l == 'tray\n': tray = c
        if l.startswith('! '): tray.sendall(l[2:].encode()); continue  # the test speaks as the service
        c.send((json.dumps(S) + '\n').encode() if l.startswith(('watch', 'status')) else b'state 1 2 6\n' if l == 'tray\n' else b'err code\n' if l.startswith('paste') else b'ok\n')
        if l == 'watch\n':
            for m in CHAT: c.send(b'chat ' + json.dumps(m).encode() + b'\n')
while True: threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
