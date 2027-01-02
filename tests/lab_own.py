# SPDX-License-Identifier: GPL-3.0-or-later
"""The parts of the lab that are only of Enlace. lab2.py reads this at its end,
so everything of it is here too."""
ECHO = """import socket, sys, threading
p = int(sys.argv[1]); u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(('', p)); t = socket.socket(); t.setsockopt(1, 2, 1); t.bind(('', p)); t.listen(9)
def udp():
    while 1: d, a = u.recvfrom(99); u.sendto(d, a)
def one(c):
    while d := c.recv(99): c.sendall(d)
threading.Thread(target=udp, daemon=True).start()
while 1: threading.Thread(target=one, args=(t.accept()[0],), daemon=True).start()
"""
TALK = """import socket, sys, time
kind, ip, port = sys.argv[1], sys.argv[2], int(sys.argv[3]); s = socket.socket(type=socket.SOCK_STREAM if kind == 'tcp' else socket.SOCK_DGRAM); s.settimeout(2); s.connect((ip, port)); s.settimeout(.15)
while 1:
    try: s.send(b'x'); d = s.recv(99); print('.', end='', flush=True)
    except OSError: pass
    time.sleep(.05)
"""
def access_tools(a):
    # servers on two ports of Ana, and who gets an answer from them
    open(f'{T}/echo2.py', 'w').write(ECHO); open(f'{T}/talk.py', 'w').write(TALK); talks = []
    for p in (8000, 8001): bg('pa', f'python3 {T}/echo2.py {p}', f'echo{p}.log')
    time.sleep(.5)
    def to(who, port, kind='tcp'):
        return ns('p' + who, f"""python3 -c "import socket
s=socket.socket(type=socket.SOCK_{'STREAM' if kind == 'tcp' else 'DGRAM'}); s.settimeout(1)
try: s.connect(('{a}',{port})); s.send(b'x'); s.recv(9); print(1)
except Exception as e: print(0)\"""").strip() == '1'
    def talk(who, kind='tcp', port=8000): f = f't{len(talks)}.log'; talks.append(f); bg('p' + who, f'python3 {T}/talk.py {kind} {a} {port}', f); return f
    def alive(f, t=1.2): n = os.path.getsize(f'{T}/{f}'); time.sleep(t); return os.path.getsize(f'{T}/{f}') > n + 2
    return to, talk, alive
def part_forward():
    # Ana has another card: a network with a PC that has no Enlace, or a container
    three(); join('b'); join('c'); meet('abc', 25); a, b = st('a')['ip'], st('b')['ip']
    sh('ip netns add box'); link('pa', 'eth1', 'box', 'eth0'); ns('pa', 'ip addr add 192.168.50.1/24 dev eth1'); ns('pa', 'ip link set eth1 up'); ns('box', 'ip addr add 192.168.50.2/24 dev eth0'); ns('box', 'ip link set eth0 up'); ns('box', 'ip link set lo up')
    nft('pa', 'insert rule inet pcfw i iifname eth1 accept') # as the person does in the firewall of the system
    open(f'{T}/echo2.py', 'w').write(ECHO); [bg(n, f'python3 {T}/echo2.py {p_}', f'echo-{n}-{p_}.log') for n, p_ in (('box', 8000), ('box', 8001), ('pb', 7000), ('pa', 9300))]; time.sleep(.6)
    def reach(n, ip, port, udp=False): # the answer, and not only that the port opens
        return ns(n, f"""python3 -c "import socket
s=socket.socket(socket.AF_INET, socket.SOCK_{'DGRAM' if udp else 'STREAM'}); s.settimeout(1.2)
try: s.connect(('{ip}',{port})); s.send(b'x'); print(int(s.recv(9)==b'x'))
except OSError: print(0)\"""").strip() == '1'
    fw = lambda *x: elo('a', 'forward', *x, ok=False).strip(); all_ = lambda: st('a')['forwards']; one = lambda i: next(f for f in all_() if f['id'] == i); see = lambda port, udp=False: ''.join(s for s in 'bc' if reach('p' + s, a, port, udp))
    def hold(n, ip, port): # a session that stays open
        f = f'{T}/hold-{n}-{port}'; sh(f'rm -f {f}'); return bg(n, f"""python3 -c "import socket,time
s=socket.create_connection(('{ip}',{port}),2)
while 1:
  s.send(b'x')
  if not s.recv(9): break
  open('{f}','w').write(str(time.time())); time.sleep(.1)\" """, 'hold.log'), lambda: os.path.exists(f) and time.time() - float(open(f).read() or 0) < .6
    result('forward: nothing at first', all_() == [] and see(8000) == '')
    bad = {x: fw('add', *x.split()) for x in ('80 192.168.50.2:8000 all', '8000-8100 192.168.50.2:8000 all', '8000,8001 192.168.50.2:8000 all', '8000 192.168.50.2 all', '8000 1.2.3.999:80 all', '8000 198.19.3.4:80 all', '8000 224.0.0.1:80 all', '8000 0.0.0.0:80 all', f'8000 {a}:80 all', '8000 192.168.50.2:0 all', '8000-8009 192.168.50.2:65530 all', '8000 127.0.0.1:9300 all', '8000 192.168.50.2:80 Zed', '8000 192.168.50.2:80 10.77.0.0/16', '8000 192.168.50.2:80 192.168.50.0/33', '8000 192.168.50.2:80')}
    result('forward: what cannot be is refused', [x.split()[-1] for x in bad.values()] == 'fwd_low fwd_many port fwd_place fwd_place fwd_place fwd_place fwd_place fwd_place port port fwd_inside unknown fwd_place unknown command'.split() and all_() == [], str(bad))
    r = fw('add', '8000', '192.168.50.2:8000', 'Bob'); result('forward: a friend reaches a PC behind this one', r == 'ok' and see(8000) == 'b' and see(8000, True) == 'b', f'{r} {see(8000)} {all_()}')
    f = one(1); result('forward: and it says who uses it', until(lambda: [x['ip'] for x in one(1)['by']] == [b], 4) is not None and one(1)['answers'] and f['who'] == pr('a', 'Bob')['id'] and f['ports'] == 'both/8000' and f['at'] == a, str(one(1)))
    result('forward: the friend hears of the port, and it is not in the general list', until(lambda: 'both/8000' in pr('b', 'Ana').get('given', {}).get('ports', []), 6) is not None and st('a')['allow'] == [] and 'access' not in pr('a', 'Bob'), str(pr('b', 'Ana').get('given')))
    p_, alive = hold('pb', a, 8000); time.sleep(.8); live = alive(); fw('off', '1'); time.sleep(.9); result('forward: off ends who was using it', live and not alive() and see(8000) == '' and one(1)['state'] == 'off'); fw('on', '1'); result('forward: and on again', see(8000) == 'b')
    fw('del', '1'); result('forward: taken away', all_() == [] and see(8000) == '')
    fw('add', 'tcp/8000-8001', '192.168.50.2:8000', net('a')['id']); result('forward: a network, and ports in a row', see(8000) == see(8001) == 'bc' and see(8000, True) == '' and not reach('box', '192.168.50.1', 8000)); fw('del', '1')
    fw('add', 'udp/8001', '192.168.50.2:8001', 'all'); elo('a', 'access', 'everybody', '0', 'Cid'); result('forward: for all, but who is held back', see(8001, True) == 'b' and see(8001) == ''); elo('a', 'access', 'everybody', '1', 'Cid'); fw('del', '1')
    # the other way: who has no Enlace reaches a friend
    elo('b', 'allow', '7000'); r = fw('add', '1234', f'{b}:7000', '192.168.50.0/24'); result('forward: a PC without Enlace reaches a friend', r == 'ok' and reach('box', '192.168.50.1', 1234) and reach('box', '192.168.50.1', 1234, True) and see(1234) == '' and until(lambda: one(1)['by'] == [{'ip': '192.168.50.2', 'n': 2}] or len(one(1)['by']) == 1, 4) is not None, f'{r} {all_()}')
    ns('pa', 'ip addr del 192.168.50.1/24 dev eth1'); ns('pa', 'ip addr add 192.168.60.1/24 dev eth1'); ns('box', 'ip addr add 192.168.60.2/24 dev eth0'); t = until(lambda: one(1)['state'] == 'wait', 14); x = reach('box', '192.168.60.1', 1234)
    ns('pa', 'ip addr add 192.168.50.1/24 dev eth1'); u = until(lambda: one(1)['state'] == 'run', 14); result('forward: in another house it waits', t is not None and not x and u is not None and reach('box', '192.168.50.1', 1234), f'{t}s {u}s'); fw('del', '1')
    # a port that another program has here stays as closed as it was
    r = fw('add', 'tcp/9300', '192.168.50.2:8000', 'all'); result('forward: a port of another program is not opened', r.endswith('busy') and see(9300) == '' and all_() == [], r)
    r = fw('add', 'tcp/9301', '127.0.0.1:9300!', 'Bob'); result('forward: what only this PC reached, when the person says so', r == 'ok' and see(9301) == 'b', r)
    fw('add', 'tcp/9400', '192.168.50.2:9', 'Bob'); reach('pb', a, 9400); result('forward: nobody there, and it says so', until(lambda: one(2)['answers'] is False, 4) is not None, str(one(2)))
    fw('on', '2', '5'); fw('off', '2'); fw('on', '2'); left = one(2)['until'] - time.time(); elo('a', 'quit'); time.sleep(.6); q = open(f'{T}/a.state').read(); open(f'{T}/a.state', 'w').write(re.sub(r'(?m)^(forward 2 .*?) \d{13} ', r'\1 1000 ', q)); me = start('a', keep=True); meet('abc', 25)
    result('forward: kept after a restart, and one that ended is off', 290 < left < 310 and until(lambda: one(1)['state'] == 'run', 5) is not None and see(9301) == 'b' and (one(2)['on'], one(2)['state'], one(2)['until']) == (False, 'off', 0), str(all_()))
    elo('a', 'off'); time.sleep(.8); x = one(1)['state']; elo('a', 'on'); meet('abc', 30); result('forward: waits while Enlace is off', x == 'wait' and until(lambda: one(1)['state'] == 'run', 6) is not None and see(9301) == 'b', x)
    elo('b', 'leave', net('b')['id']); result('forward: who left takes its own along', until(lambda: all_() == [], 15) is not None and 'forward' not in open(f'{T}/a.state').read(), str(all_()))
    time.sleep(.3); x = [open(f'/proc/{p_}/cmdline').read() for p_ in open(f'/proc/{me.pid}/task/{me.pid}/children').read().split()]; result('forward: and no process is left', not any('--forward' in y for y in x), str(x))
def part_forward_cli(): # the same in enlace-cli: the menus, and then the commands
    from term import Term
    a, b = up(); open(f'{T}/echo2.py', 'w').write(ECHO); [bg('pa', f'python3 {T}/echo2.py {p_}', f'e{p_}.log') for p_ in (9300, 7000)]; bg('pb', f'python3 {T}/echo2.py 7000', 'eb.log'); elo('b', 'allow', '7000'); time.sleep(.6); prog = os.path.join(HERE, '../data/enlace-cli')
    env = {'ELOD': f'{ELOD} --sock {T}/a.sock', 'LC_ALL': 'en_US.UTF-8'}; cli = lambda *x: (lambda r: r.stdout.strip() if not r.returncode else f'ERROR {r.stdout}{r.stderr}')(sp.run(['ip', 'netns', 'exec', 'pa', prog, *x], env={**os.environ, **env}, text=True, capture_output=True, stdin=sp.DEVNULL))
    def reach(ip, port): return ns('pb', f"""python3 -c "import socket
s=socket.create_connection(('{ip}',{port}),1.5); s.send(b'x'); print(s.recv(9))\" """, ok=False).strip() == "b'x'"
    one = lambda: st('a')['forwards']; t = Term(['ip', 'netns', 'exec', 'pa', prog], env, rows=40); t.see('friends online'); t.go('Forward ports'); t.see('gets to another one'); t.go('New'); t.see('Who is going to use it'); t.go('Friend Bob'); t.see('Where does it go')
    x = t.see(r'Port 9300 TCP of this PC'); result('forward, cli: shows the ports of this PC', bool(x), t.screen()); t.go('Port 9300 TCP'); t.see('may be a port that only'); t.key('y'); t.see('Port on this PC'); t.write('\x159301'); t.see('For how long'); t.go('1 hour')
    result('forward, cli: made, and it works', bool(t.see(r'9301  TCP to this PC:9300.*Bob.*on, until')) and reach(a, 9301) and len(one()) == 1 and one()[0]['until'] > 0, t.screen() + str(one()))
    t.go('9301  TCP'); result('forward, cli: the page of one, with who uses it', bool(t.see(f'Address for them: {a}:9301')) and reach(a, 9301) and bool(t.see('Take away')), t.screen()); t.go('Take away'); t.see('Take it away'); t.key('y'); time.sleep(.5); result('forward, cli: taken away', one() == [], str(one())); t.end()
    r = cli('forward', 'add', 'tcp/1234', 'Bob', 'home'); result('forward, cli: to a friend, for the house', r == '' and [(f['to'], f['port'], f['who']) for f in one()] == [(b, 1234, '192.168.1.0/24')], r + str(one()))
    r = [cli('forward', 'add', *x) for x in (('tcp/1235', 'Bob:7000', '192.168.1.0/24', '30'), ('80', 'Bob:7000', 'home'), ('1300', 'Zed:7000', 'home'), ('tcp/1301', 'here:9300', 'Bob'))]; result('forward, cli: more of them, and what is wrong is explained', r[0] == r[3] == '' and 'below 1024' in r[1] and 'Nobody here is called Zed' in r[2] and len(one()) == 3 and reach(a, 1301), str(r))
    r = cli('forward'); result('forward, cli: the list', re.search(r'(?m)^1\. 1234  TCP to Bob:1234 .*192.168.1.0/24.* on$', r) and '3. 1301  TCP to this PC:9300' in r, r); cli('forward', 'off', '1'); x = one()[0]['state']; cli('forward', 'on', '1', '5'); y = one()[0]; cli('forward', 'del', '1'); result('forward, cli: off, on and away', x == 'off' and y['state'] == 'run' and y['until'] > 0 and len(one()) == 2)
def past(s, who): # what a window of this PC would read of an old conversation
    k = socket.socket(socket.AF_UNIX); k.connect(f'{T}/{s}.sock'); k.settimeout(5); k.sendall(f'history read {who}\n'.encode()); b = b''
    while not b.endswith(b'ok\n') and not (b.startswith(b'err ') and b.endswith(b'\n')): b += k.recv(1 << 20)
    k.close(); return [json.loads(l[5:]) for l in b.decode().split('\n') if l.startswith('past ')]
def part_history(): # the conversations that stay on this PC
    a, b = up(); time.sleep(2.5); A, B = Win('a'), Win('b'); toB, toA = A.now['peers'][0]['id'], B.now['peers'][0]['id']; n = net('a')['id']
    D = f'{T}/b.state.chats'; files = lambda: sorted(os.listdir(D)) if os.path.isdir(D) else []; H = lambda s='b': st(s)['history']
    said = lambda who=toA: [m.get('text', m.get('file')) for m in past('b', who)]
    def again(s, f=None, **k): # the service ends and begins again
        elo(s, 'quit'); time.sleep(.6); f and f(); p = start(s, keep=True); ready(s); meet('ab', 25); return p
    result('history: a new PC needs no notice of it', H() == {'on': True, 'told': True} and files() == [], str(H()))
    odd = 'oi "Zé" \\\\ \\n fim 😄'; A.ask(f'say {toB} {odd}'); B.until(lambda w: w.texts()); B.ask(f'say {toA} resposta'); A.until(lambda w: len(w.chat) == 2); time.sleep(.3)
    A.ask(f'gsay {n} para todos'); B.until(lambda w: [l for l in w.said if l.startswith('group {')]); A.ask(f'offer {toB} 00000000000000a1 5 foto.png'); B.until(lambda w: w.chat.get('00000000000000a1'))
    want = ['oi "Zé" \\ \n fim 😄', 'resposta', 'foto.png']; result('history: written down, of a friend and of a group', said() == want and said(n) == ['para todos'] and len(files()) == 2 and [m['state'] for m in past('b', toA)][:2] == ['sent', 'sent'], str(past('b', toA)))
    result('history: and only the service reads it', all(os.stat(f'{D}/{f}').st_mode & 0o77 == 0 for f in files()) and os.stat(D).st_mode & 0o77 == 0)
    again('b'); result('history: still there after a restart, and not in the memory of the service', said() == want and said(n) == ['para todos'] and Win('b').chat == {}, str(said()))
    elo('b', 'pause', n, '1'); time.sleep(1.5); elo('b', 'pause', n, '0'); meet('ab', 25); result('history: a network that is turned off for a while loses nothing', said() == want and said(n) == ['para todos'])
    # the light goes out in the middle of a line, and somebody writes nonsense there
    f = next(f'{D}/{x}' for x in files() if x[0] == 'p'); open(f, 'ab').write(b'{"peer":"00000000","key":"1111111111111111","mine":true,"at":1,"state":"sent","te'); A, B = Win('a'), Win('b'); A.ask(f'say {toB} depois da queda'); B.until(lambda w: w.texts()); time.sleep(.2)
    result('history: half a line is lost alone', said() == want + ['depois da queda'], str(said())); junk = __import__('random').Random(5); open(f, 'ab').write(b'\n' + junk.randbytes(60000) + b'\n{}\n' + b'{' * 9000 + b'}\n' + b'{"key":"' + b'}' * 70 + b'\n'); result('history: and nonsense is not read', said() == want + ['depois da queda'] and st('b')['on'], str(said())[:300])
    # very long: it does not grow without end, and the newest ones are there
    line = lambda i: json.dumps({'peer': toA, 'key': f'{i:016x}', 'mine': False, 'at': 1000 + i, 'state': 'sent', 'text': f'{i} ' + 'x' * 400}, separators=(',', ':')) + '\n'
    open(f, 'w').write(''.join(line(i) for i in range(2400))); big = os.path.getsize(f); A.ask(f'say {toB} a mais nova'); time.sleep(.6); s_ = said(); result('history: it has an end, and keeps the newest', big > 1 << 20 and os.path.getsize(f) < 400000 and len(s_) == 500 and s_[-1] == 'a mais nova' and s_[0].startswith('1901 '), f'{big} {os.path.getsize(f)} {len(s_)} {s_[0][:9]}')
    # off, clear, erase
    C = Win('b'); r = C.ask(f'history clear {toA}'); result('history: one cleared, here and not there', r == 'ok' and said() == [] and said(n) == ['para todos'] and bool(C.until(lambda w: f'cleared {toA}' in w.said)) and len(past('a', toB)) >= 4 and Win('b').chat == {}, r)
    elo('b', 'history', 'off'); A.ask(f'say {toB} segredo'); C.until(lambda w: 'segredo' in w.texts()); again('b'); result('history: off, nothing more is written, and it stays off', said() == [] and said(n) == ['para todos'] and H()['on'] is False, str(said()))
    elo('b', 'history', 'on'); A = Win('a'); A.ask(f'say {toB} de volta'); time.sleep(.5); x = said(); elo('b', 'history', 'erase'); result('history: on again, and erased', x == ['de volta'] and files() == [] and H()['on'], str(x)); result('history: nobody', elo('b', 'history', 'read', '00000000', ok=False).strip().endswith('unknown') and elo('b', 'history', 'x', ok=False).strip().endswith('command'))
    cli = lambda *x: sp.run(['ip', 'netns', 'exec', 'pb', os.path.join(HERE, '../data/enlace-cli'), *x], env={**os.environ, 'ELOD': f'{ELOD} --sock {T}/b.sock', 'LC_ALL': 'C'}, text=True, capture_output=True, stdin=sp.DEVNULL); A.ask(f'say {toB} terminal'); time.sleep(.5)
    r = [cli('history', 'off').stdout, H()['on'], cli('history', 'on').stdout, H()['on'], len(said()), cli('history', 'clear', 'Ana').returncode, len(said()), cli('history', 'x').returncode]; result('history: in the terminal', r == ['Conversations are not saved\n', False, 'Conversations are saved on this PC\n', True, 1, 0, 0, 2], str(r))
    from term import Term; t = Term(['ip', 'netns', 'exec', 'pb', os.path.join(HERE, '../data/enlace-cli')], {'ELOD': f'{ELOD} --sock {T}/b.sock', 'LC_ALL': 'C'}, rows=40); t.go('This PC'); t.go('Stop saving'); w = t.see('Delete what was saved too'); x = H()['on']; t.key('y'); t.go('Save conversations'); r = until(lambda: H()['on'], 4); t.end(); result('history: and in its menus', bool(w) and not x and r is not None)
    # who comes from 2.1.0, with a network: it is said once
    A.ask(f'say {toB} fica'); time.sleep(.5); again('b', lambda: open(f'{T}/b.state', 'r+').write('') or sh(f"sed -i '/^history /d' {T}/b.state")); x = H()['told']; elo('b', 'history', 'seen'); y = H()['told']; again('b'); result('history: who updates hears of it once', (x, y, H()['told']) == (False, True, True))
    sh(f'rm -r {D}; echo x > {D}'); A = Win('a'); A.ask(f'say {toB} sem lugar'); r = until(lambda: H().get('bad'), 4); result('history: no place to write, the chat goes on and it says so', r is not None and 'sem lugar' in Win('b').texts(), str(H())); sh(f'rm {D}'); A.ask(f'say {toB} agora sim'); result('history: and then there is', until(lambda: 'bad' not in H(), 4) is not None and said() == ['agora sim'])
    elo('b', 'leave', n); result('history: leaving the network takes it along', until(lambda: files() == [], 5) is not None, str(files()))
def part_passage(): # a port of this PC that the system sends on to a network inside of it, as the one of containers
    a, b = up(); real = not os.environ.get('USER_NET'); P = lambda s='a': st(s)['passage']; go = lambda *x: elo('a', *x, ok=False).strip(); bob = pr('a', 'Bob')['id']
    sh('ip netns add box'); link('pa', 'c0', 'box', 'eth0'); ns('box', 'ip addr add 172.30.0.2/24 dev eth0'); ns('box', 'ip -6 addr add fd30::2/64 dev eth0 nodad', ok=False); ns('box', 'ip link set eth0 up'); ns('box', 'ip link set lo up')
    ns('pa', 'ip addr add 172.30.0.1/24 dev c0'); ns('pa', 'ip -6 addr add fd30::1/64 dev c0 nodad', ok=False); ns('pa', 'ip link set c0 up'); ns('box', 'ip route add default via 172.30.0.1'); ns('box', 'ip -6 route add default via fd30::1', ok=False); ns('pa', 'sysctl -qw net.ipv4.ip_forward=1 net.ipv6.conf.all.forwarding=1', ok=False)
    nft('pa', 'table inet box { chain p { type nat hook prerouting priority dstnat; meta nfproto ipv4 fib daddr type local tcp dport { 80, 5432 } dnat ip to 172.30.0.2\n meta nfproto ipv4 fib daddr type local udp dport 90 dnat ip to 172.30.0.2:90\n meta nfproto ipv6 fib daddr type local tcp dport 80 dnat ip6 to fd30::2\n ip daddr 127.0.0.1 tcp dport 777 dnat ip to 172.30.0.2\n }\n}')
    open(f'{T}/box.py', 'w').write("""import socket, threading, time
def one(c):
    try:
        while 1:
            x = c.recv(99)
            if not x: return
            c.sendall(c.getpeername()[0].encode().replace(b'::ffff:', b''))
            if x == b'later': time.sleep(3); c.sendall(b' later')
    except OSError: pass
def tcp(p):
    s = socket.create_server(('::', p), family=socket.AF_INET6, dualstack_ipv6=True)
    while 1: threading.Thread(target=one, args=(s.accept()[0],), daemon=True).start()
for p in (80, 5432): threading.Thread(target=tcp, args=(p,), daemon=True).start()
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(('', 90))
while 1: d, x = u.recvfrom(99); u.sendto(b'y', x)
"""); bg('box', f'python3 {T}/box.py', 'box.log'); time.sleep(.7); ns('pb', f'ip route add 172.30.0.0/24 via {a}', ok=False)
    def reach(ip, port): return ns('pb', f"""python3 -c "import socket
s=socket.create_connection(('{ip}',{port}),1.5); s.send(b'x'); print(s.recv(99).decode())\" """, ok=False).strip()
    udp = lambda: ns('pb', f"""python3 -c "import socket
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.settimeout(1); s.sendto(b'x',('{a}',90))
try: s.recv(9); print('open')
except OSError: print('shut')\" """).strip()
    result('passage: shut at first, and nothing of it in the rules', P() == {'open': False, 'ports': []} and (not real or 'passing' not in ns('pa', 'nft list table inet enlace')), str(P()))
    r = [go('passage', *x) for x in (('1', 'tcp/80'), ('2', 'tcp/80'), ('1', '0'), ('1', 'tcp/80', 'Zed'), ('x',), ('1', 'tcp/80', 'Bob'))]; result('passage: only of a port that was allowed', [x.split()[-1] for x in r] == ['gone', 'command', 'port', 'unknown', 'command', 'gone'], str(r))
    go('allow', '80,443'); x = reach(a, 80); go('passage', 'look'); q = P(); r = go('passage', '1', 'tcp/80'); y = P()['ports']
    if real: result('passage: an allowed port is not enough, and it says that the system sends it on', x == '' and sorted(q.get('sent', [])) == ['both/80', 'tcp/5432', 'udp/90'] or sorted(q.get('sent', [])) == ['tcp/5432', 'tcp/80', 'udp/90'], f'{x} {q}')
    result('passage: a key for that port', r == 'ok' and y == ['both/80'], f'{r} {y}')
    if real:
        six = st('a').get('ip6'); result('passage: the friend reaches it, and is seen there as who it is', reach(a, 80) == b, reach(a, 80)); result('passage: over IPv6 too', not six or reach(six, 80) != '', str(six))
        result('passage: no other port, and not by the address in there', reach(a, 5432) == '' and reach('172.30.0.2', 80) == '' and udp() == 'shut'); result('passage: and nobody in there calls a friend', ns('box', f'ping -c1 -W1 {b}', ok=False).count('bytes from') == 0)
        # it goes on while other rules change, also when only the other side speaks; and ends with its port
        bg('pb', f"""python3 -u -c "import socket
s=socket.create_connection(('{a}',80),2); s.send(b'later'); s.settimeout(9); t=''
while 'later' not in t: t+=s.recv(99).decode()
print('came'); s.send(b'x')
while 1:
    try: print(s.recv(99).decode()); import time; time.sleep(.5); s.send(b'x')
    except OSError: print('cut'); break" """, 'later.log'); time.sleep(1); go('allow', 'tcp/9999'); t = until(lambda: 'came' in open(f'{T}/later.log').read(), 6); result('passage: other rules do not stop what goes on', t is not None, open(f'{T}/later.log').read())
        go('passage', '0', '80'); n0 = open(f'{T}/later.log').read().count(b); time.sleep(2); n1 = open(f'{T}/later.log').read().count(b); result('passage: without the key it ends', n1 - n0 <= 1 and reach(a, 80) == '', f'{n0} {n1}')
    go('deny', '80'); go('access', 'allow', 'tcp/80@60', 'Bob'); r = go('passage', '1', 'tcp/80', 'Bob'); go('access', 'allow', 'tcp/80@30', 'Bob'); w = pr('a', 'Bob')['access']; result('passage: for one friend, and another end keeps the key', r == 'ok' and w['passes'] == ['tcp/80'] and len(w['ports']) == 1 and P()['ports'] == [] and (not real or reach(a, 80) == b), str(w))
    go('allow', 'tcp/5432'); go('passage', '1', 'tcp/5432'); elo('a', 'quit'); time.sleep(.6); start('a', keep=True); ready('a'); meet('ab', 25); result('passage: kept after a restart', P()['ports'] == ['tcp/5432'] and pr('a', 'Bob')['access']['passes'] == ['tcp/80'] and (not real or reach(a, 80) == b and reach(a, 5432) == b), str(P()))
    cli = lambda *x: sp.run(['ip', 'netns', 'exec', 'pa', os.path.join(HERE, '../data/enlace-cli'), *x], env={**os.environ, 'ELOD': f'{ELOD} --sock {T}/a.sock', 'LC_ALL': 'C'}, text=True, capture_output=True, stdin=sp.DEVNULL).stdout
    r = [cli('pass', 'tcp/5432', 'off'), P()['ports'], cli('pass', 'tcp/5432'), P()['ports'], cli('pass', 'tcp/80', 'Bob', 'off'), 'passes' in pr('a', 'Bob')['access'], cli('passage', 'on').split('\n')[0], P()['open'], cli('passage', 'off')]; result('passage: in the terminal', r[:8] == ['', [], '', ['tcp/5432'], '', False, 'Every port that this PC sends on is open to your friends', True] and not P()['open'] and (not real or 'Sent on by the system: 5432  TCP' in r[8]), str(r))
    from term import Term; t = Term(['ip', 'netns', 'exec', 'pa', os.path.join(HERE, '../data/enlace-cli')], {'ELOD': f'{ELOD} --sock {T}/a.sock', 'LC_ALL': 'C'}, rows=44); t.go('Ports open to everybody'); w = t.see(r'Hold here 5432  TCP'); t.go('Hold here 5432'); q = until(lambda: P()['ports'] == [], 4); x = not real or t.see(r'5432  TCP  ·  held here')
    if real: go('deny', '80'); t.go('Allow a port'); t.see('Ports, as'); t.write('tcp/80'); y = t.see('Let it pass'); t.key('y'); y = y and until(lambda: P()['ports'] == ['tcp/80'], 4) is not None and reach(a, 80) == b; go('deny', '80')
    else: y = True
    result('passage: in its menus, with the question when the system sends it on', bool(w) and q is not None and bool(x) and bool(y), f'{w} {q} {x} {y}' + t.screen()[-900:]); t.end()
    go('access', 'deny', '80', 'Bob'); go('deny', '5432'); go('passage', 'open'); x = (reach(a, 80), reach(a, 5432), udp()) if real else 0; go('access', 'everybody', '0', 'Bob'); y = reach(a, 80) if real else ''; go('access', 'everybody', '1', 'Bob'); result('passage: all of them at once, but not for who is held back', P()['open'] and (not real or x == (b, b, 'open')) and y == '', f'{x} {y}')
    r = ns('box', f'ping -c1 -W1 {b}', ok=False).count('bytes from'); go('passage', 'shut'); result('passage: still nobody in there calls a friend, and shut again', r == 0 and P() == {'open': False, 'ports': [], **({'sent': P()['sent']} if 'sent' in P() else {})} and (not real or reach(a, 80) == ''), str(P()))
def part_access():
    # Ana has two networks: Bob and Cid are in the first one, and only Cid is in the second
    three(); join('b'); join('c'); elo('a', 'create', 'Trabalho'); one, two = (n['id'] for n in st('a')['nets']); meet('abc', 25)
    elo('c', 'paste', elo('a', 'invite', two, st('c')['code']).strip()); until(lambda: st('a')['nets'][1]['asks'], 5); elo('a', 'admit', two, st('a')['nets'][1]['asks'][0]['id'])
    until(lambda: len(st('c')['nets']) == 2 and net('c', 1)['state'] == 'member', 15); a = st('a')['ip']; ib, ic = pr('a', 'Bob')['id'], pr('a', 'Cid')['id']
    to, talk, alive = access_tools(a); see = lambda port=8000: ''.join(s for s in 'bc' if to(s, port)); acc = lambda *x, **k: elo('a', 'access', *x, **k)
    result('access: nothing at first', see() == '' and 'access' not in pr('a', 'Bob') and 'reach' not in pr('a', 'Bob'))
    acc('allow', 'tcp/8000', 'Bob'); result('access: a port only for Bob', see() == 'b' and not to('b', 8000, 'udp') and pr('a', 'Bob')['access'] == {'everybody': True, 'ports': ['tcp/8000']} and pr('a', 'Bob')['reach']['ports'] == ['tcp/8000'] and 'reach' not in pr('a', 'Cid'), str(pr('a', 'Bob').get('access')))
    t = talk('b'); time.sleep(.6); live = alive(t); acc('deny', 'tcp/8000', ib); time.sleep(.3); result('access: closing it ends the open session', live and not alive(t) and see() == '')
    acc('allow', '8000', two); result('access: a port for one network', see() == 'c' and to('c', 8000, 'udp') and st('a')['nets'][1]['access']['ports'] == ['both/8000'] and 'access' not in st('a')['nets'][0])
    t, u = talk('c'), talk('c', 'udp'); time.sleep(.6); live = alive(t) and alive(u, .1 + 1); acc('deny', 'udp/8000', two); time.sleep(.3); result('access: only UDP is closed, and ends', live and alive(t) and not alive(u))
    acc('allow', 'tcp/8001', one); result('access: the lists of both networks are added', see(8001) == 'bc' and see() == 'c' and sorted(pr('a', 'Cid')['reach']['ports']) == ['tcp/8000', 'tcp/8001'], str(pr('a', 'Cid')['reach']))
    acc('everybody', '0', 'Cid'); result('access: Cid is held back: only his own, and he has none', see(8001) == 'b' and see() == '' and ping_to('c', 'a') == 2 and not alive(t, .8))
    elo('a', 'allow', '8000'); result('access: what is for everybody is not for him', see() == 'b'); acc('allow', 'tcp/8001', 'Cid'); result('access: a port of his own is', to('c', 8001) and not to('c', 8000))
    elo('a', 'open', '1'); result('access: protection off: he stays held back', see() == 'b' and see(8001) == 'bc'); acc('everybody', '1', 'Cid'); result('access: and gets everything back', see() == 'bc' and to('c', 8000, 'udp'))
    t = talk('b'); m = talk('b', 'udp'); time.sleep(.6); live = alive(t); elo('a', 'deny', '8000'); elo('a', 'open', '0'); time.sleep(.3); result('access: protection on again ends what came without it', live and not alive(t) and not alive(m) and see() == 'c' * to('c', 8000))
    acc('deny', 'tcp/8001', 'Cid'); acc('everybody', '0', one); elo('a', 'allow', 'tcp/8000')
    result('access: a network without the general list', see() == 'c', see()); result('access: who is in another one keeps it', pr('a', 'Cid')['reach']['everybody'] and not pr('a', 'Bob')['reach']['everybody'])
    acc('everybody', '0', two); acc('deny', 'tcp/8000', two); result('access: until no network has it', see() == '' and see(8001) == 'bc')
    bg('pc', f'python3 {T}/echo2.py 8000', 'echoc.log'); elo('c', 'allow', 'tcp/8000'); time.sleep(.5); c = st('c')['ip']
    result('access: Ana still goes to him', ns('pa', f"""python3 -c "import socket
s=socket.create_connection(('{c}',8000),2); s.send(b'x'); print(s.recv(9))\"""", ok=False).strip() == "b'x'" and ping_to('a', 'c') == 2)
    had = [st('a')['nets'][i]['access'] for i in (0, 1)]; acc('allow', '9000-9005', 'Bob'); elo('a', 'quit'); time.sleep(.6); start('a', keep=True); meet('abc', 25)
    result('access: all of it survives a restart', [st('a')['nets'][i]['access'] for i in (0, 1)] == had and pr('a', 'Bob')['access'] == {'everybody': True, 'ports': ['both/9000-9005']} and see() == '' and see(8001) == 'bc', str(had))
    elo('a', 'pause', one, '1'); time.sleep(.5); elo('a', 'pause', one, '0'); until(lambda: pr('a', 'Bob') and pr('a', 'Bob')['up'], 25); result('access: and a network turned off for a while', pr('a', 'Bob').get('access', {}).get('ports') == ['both/9000-9005'] and see(8001) == 'bc')
    acc('everybody', '0', 'Bob'); elo('a', 'kick', one, ib); time.sleep(.5); join('b'); until(lambda: pr('a', 'Bob') and pr('a', 'Bob')['up'], 25)
    result('access: who left and came back has no ports, and is still held back', pr('a', 'Bob')['access'] == {'everybody': False, 'ports': []} and see(8001) == 'c', str(pr('a', 'Bob').get('access')))
    many = ','.join(str(p) for p in range(9101, 9117)); result('access: 16 ports each', acc('allow', many, two, ok=False).startswith('ok') and acc('allow', '9200', two, ok=False) == 'err full\n' and len(st('a')['nets'][1]['access']['ports']) == 16)
    bad = [acc(*x.split(), ok=False) for x in ('allow tcp/0 Bob', 'allow tcp/80 Zed', 'allow tcp/80', 'everybody 2 Bob', 'everybody 0', 'x 1 Bob', 'deny Bob', 'allow tcp/80;x Bob')]; result('access: wrong orders', bad == ['err port\n', 'err unknown\n', 'err command\n', 'err command\n', 'err command\n', 'err command\n', 'err command\n', 'err port\n'], str(bad))
    elo('a', 'leave', two); time.sleep(.5); elo('a', 'create', 'Outra'); result('access: a network that ended leaves nothing', 'access' not in st('a')['nets'][1])
def part_access_time():
    # a port for a minute
    a, b = up(); to, talk, alive = access_tools(a); acc = lambda *x, **k: elo('a', 'access', *x, **k); have = lambda: pr('a', 'Bob')['access']['ports']
    acc('allow', 'tcp/8001@1', 'Bob'); acc('allow', '8001@2', 'Bob'); acc('allow', 'udp/8001@1', 'Bob'); end = [int(x.split('@')[1]) - time.time() for x in have()]
    result('access: one port, two ends', [x.split('@')[0] for x in have()] == ['tcp/8001', 'udp/8001'] and 110 < end[0] < 121 and 50 < end[1] < 61, str(have())); acc('allow', 'tcp/8000@1', 'Bob'); t0 = time.time(); elo('a', 'quit'); time.sleep(.6); start('a', keep=True); wait_up(25); t = talk('b')
    time.sleep(1); live = alive(t); time.sleep(max(0, t0 + 57 - time.time())); still = alive(t, 1); time.sleep(3)
    result('access: a minute ends by itself, with the session in it', live and still and not alive(t) and [x.split('@')[0] for x in have()] == ['tcp/8001'] and to('b', 8001) and not to('b', 8000), str((live, still, have())))
    result('access: wrong times', [acc('allow', x, 'Bob', ok=False) for x in ('tcp/1@0', 'tcp/1@', 'tcp/1@x', 'tcp/1@99999999999', 'tcp/1@5@5')] == ['err command\n', 'err port\n', 'err port\n', 'err command\n', 'err command\n'])
def part_access_ask():
    # what a friend is told, and what it can ask for
    three(); join('b'); join('c'); meet('abc', 25); A, B = Win('a'), Win('b'); ia, ib, ic = pr('b', 'Ana')['id'], pr('a', 'Bob')['id'], pr('a', 'Cid')['id']; tray = {}; to, talk, alive = access_tools(st('a')['ip'])
    for s in 'ab': tray[s] = Win(s); tray[s].k.sendall(b'tray\n'); tray[s].hear(.2)
    of = lambda w, n: next((p for p in w.now.get('peers', []) if p['name'] == n), {}); lets = lambda s='b': (pr(s, 'Ana').get('given') or {}); bare = lambda l: sorted(x.split('@')[0] for x in l); said = lambda s, w: [l for l in tray[s].hear(.3).said if l.startswith(w)]
    result('ask: at first nothing is open, and it is said', until(lambda: 'given' in pr('b', 'Ana') and 'given' in pr('a', 'Bob'), 8) is not None and lets() == {'every': False, 'ports': []}, str(lets()))
    elo('a', 'allow', 'tcp/25565'); elo('a', 'access', 'allow', 'tcp/8000@30', 'Bob'); result('ask: Bob hears what is open for him', until(lambda: bare(lets().get('ports', [])) == ['tcp/25565', 'tcp/8000'], 5) is not None and abs(int([x for x in lets()['ports'] if '@' in x][0].split('@')[1]) - time.time() - 1800) < 61, str(lets()))
    result('ask: and Cid only his', until(lambda: lets('c').get('ports') == ['tcp/25565'], 3) is not None, str(lets('c')))
    elo('a', 'open', '1'); t = until(lambda: lets().get('every'), 5); elo('a', 'open', '0'); result('ask: also when everything is', t is not None and until(lambda: lets().get('every') is False, 5) is not None)
    elo('a', 'deny', 'tcp/25565'); elo('a', 'access', 'deny', 'tcp/8000', 'Bob'); until(lambda: lets()['ports'] == [], 5)
    result('ask: a request', B.ask(f'access ask tcp/8000@60 {ia}') == 'ok' and A.until(lambda w: of(w, 'Bob').get('wants', {}).get('ports') == ['tcp/8000'] and of(w, 'Bob')['wants']['minutes'] == 60, 5) and of(B.hear(.3), 'Ana').get('asked') == {'no': False, 'minutes': 60, 'ports': ['tcp/8000']}, str(of(A, 'Bob').get('wants')))
    result('ask: one notice, and nothing opens by itself', said('a', 'wants') == [f'wants {ib}\tBob\tTCP 8000'] and not to('b', 8000)); seq = of(A, 'Bob')['wants']['seq']
    result('ask: a yes to something else is none', A.ask(f'access yes {seq + 1} {ib}') == 'err gone' and A.ask(f'access yes {seq} {ic}') == 'err gone' and not to('b', 8000))
    result('ask: yes', A.ask(f'access yes {seq} {ib}') == 'ok' and to('b', 8000) and not to('c', 8000) and B.until(lambda w: bare(of(w, 'Ana').get('given', {}).get('ports', [])) == ['tcp/8000'] and 'asked' not in of(w, 'Ana'), 5) and said('b', 'given') == [f'given {ia}\tAna\tTCP 8000'] and 3500 < int(pr('a', 'Bob')['access']['ports'][0].split('@')[1]) - time.time() < 3601)
    B.ask(f'access ask both/3389,22 {ia}'); A.until(lambda w: 'wants' in of(w, 'Bob'), 5); old = of(A, 'Bob')['wants']['seq']; B.ask(f'access ask 1-65535 {ia}'); A.until(lambda w: of(w, 'Bob')['wants']['seq'] != old, 5)
    result('ask: another request in its place, and the yes was to the first', A.ask(f'access yes {old} {ib}') == 'err gone' and of(A, 'Bob')['wants']['ports'] == ['both/1-65535'] and bare(pr('a', 'Bob')['access']['ports']) == ['tcp/8000'])
    result('ask: never mind', B.ask(f'access unask - {ia}') == 'ok' and A.until(lambda w: 'wants' not in of(w, 'Bob'), 5) and 'asked' not in of(B.hear(.3), 'Ana'))
    B.ask(f'access ask tcp/22 {ia}'); A.until(lambda w: 'wants' in of(w, 'Bob'), 5); tray['b'].said.clear(); r = A.ask(f'access no {of(A, "Bob")["wants"]["seq"]} {ib}'); result('ask: no', r == 'ok' and B.until(lambda w: of(w, 'Ana').get('asked', {}).get('no'), 5) and said('b', 'denied') == [f'denied {ia}\tAna\tTCP 22'] and B.ask(f'access ask tcp/22 {ia}') == 'err refused')
    tray['a'].said.clear(); B.ask(f'access unask - {ia}'); B.ask(f'access ask tcp/80 {ia}'); result('ask: after a no there is no other question', B.until(lambda w: of(w, 'Ana').get('asked', {}).get('no'), 5) and not said('a', 'wants') and 'wants' not in of(A.hear(.5), 'Bob'))
    for r_ in 'abc': nft('r' + r_, 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 16 drop\n}\n}')
    elo('a', 'allow', 'tcp/4000-4010'); elo('c', 'access', 'ask', 'both/3389', 'Ana'); result('ask: with 30% lost', until(lambda: 'tcp/4000-4010' in lets()['ports'] and lets('c').get('ports') == ['tcp/4000-4010'] and 'wants' in pr('a', 'Cid'), 40) is not None, str((lets(), lets('c'))))
    for r_ in 'abc': ns('r' + r_, 'nft delete table inet bad')
    elo('c', 'off'); result('ask: who goes away asks for nothing', until(lambda: 'wants' not in pr('a', 'Cid'), 10) is not None); elo('c', 'on'); result('ask: and goes on when back', until(lambda: 'wants' in pr('a', 'Cid'), 40) is not None and until(lambda: 'given' in pr('c', 'Ana'), 8) is not None)
    bad = [B.ask('access ' + x) for x in (f'ask tcp/0 {ia}', f'ask x {ia}', 'ask tcp/1 ffffffff', f'ask 1,2,3,4,5,6,7,8,9 {ia}', f'yes 1 {ia}', f'no x {ia}', 'yes 1', f'ask tcp/1@0 {ia}')]; result('ask: wrong orders', bad == ['err port', 'err port', 'err unknown', 'err full', 'err gone', 'err gone', 'err command', 'err command'], str(bad))
    elo('a', 'off'); time.sleep(1); result('ask: not to who is away', B.ask(f'access ask tcp/1 {ia}') == 'err not_up')
def part_access_block():
    # Ana has nothing to do with Bob any more; Cid goes on with both
    three(); join('b'); join('c'); meet('abc', 25); a = st('a')['ip']; to, talk, alive = access_tools(a); A, B = Win('a'), Win('b'); ia, ib, ic = pr('b', 'Ana')['id'], pr('a', 'Bob')['id'], pr('a', 'Cid')['id']; n = net('a')['id']
    elo('a', 'allow', '8000'); elo('a', 'access', 'allow', 'tcp/8001', 'Bob'); t = talk('b'); time.sleep(1); live = alive(t); up_ = lambda s, w: next((p['up'] for p in st(s)['peers'] if p['name'] == w), None)
    ip = st('b')['ip']; elo('a', 'access', 'block', '1', 'Bob'); result('block: he sees her leave', live and until(lambda: up_('b', 'Ana') is False, 5) is not None and pr('b', 'Ana')['hint'] == 'left', str(pr('b', 'Ana')['hint']))
    result('block: no ports, no ping, no messages', not alive(t) and not to('b', 8000) and ping_to('b', 'a') == 0 and B.ask(f'say {ia} oi') == 'err not_up' and 'nobody' in sp.run(['ip', 'netns', 'exec', 'pa', ELOD, '--sock', f'{T}/a.sock', 'ping', ip], text=True, capture_output=True).stderr)
    result('block: in the list of the network, to undo it', net('a')['blocked'] == [{'id': ib, 'name': 'Bob'}] and net('a')['members'] == [ic] and up_('a', 'Bob') is None and net('b')['state'] == 'member' and ia in net('b')['members'], str(net('a')['blocked']))
    result('block: Cid goes on with both', to('c', 8000) and ping_to('c', 'b') == 2 and ping_to('c', 'a') == 2)
    time.sleep(12); result('block: it stays so, also when he tries', B.ask('retry') == 'ok' and until(lambda: up_('b', 'Ana'), 8) is None and pr('b', 'Ana')['hint'] != 'no_way', pr('b', 'Ana')['hint'])
    elo('a', 'rename', n, 'Outro nome'); result('block: the news of the network reach him by the others', until(lambda: net('b')['name'] == 'Outro nome', 15) is not None)
    elo('a', 'quit'); time.sleep(.6); start('a', keep=True); until(lambda: up_('a', 'Cid'), 25); time.sleep(3); result('block: after a restart too', up_('a', 'Bob') is None and net('a')['blocked'] == [{'id': ib, 'name': 'Bob'}] and not up_('b', 'Ana'))
    elo('a', 'access', 'block', '0', 'Bob'); result('block: undone, and the ports of his own are gone', until(lambda: up_('b', 'Ana') and up_('a', 'Bob'), 25) is not None and to('b', 8000) and not to('b', 8001) and not net('a')['blocked'])
    elo('b', 'access', 'block', '1', ia); until(lambda: not up_('a', 'Bob'), 5); elo('b', 'access', 'block', '1', 'Cid'); result('block: everybody, also the owner', until(lambda: not up_('c', 'Bob'), 5) is not None and len(net('b')['blocked']) == 2 and not st('b')['peers'] and net('b')['state'] == 'member')
    elo('b', 'access', 'block', '0', ia); elo('b', 'access', 'block', '0', ic); result('block: and back', meet('abc', 30) is not None)
    elo('a', 'access', 'block', '1', ib); elo('a', 'kick', n, ib); time.sleep(1); result('block: who was removed is not in the list', not net('a')['blocked'] and until(lambda: net('b')['state'] == 'out', 15) is not None); elo('b', 'leave', n)
    join('b'); result('block: let in again by hand', until(lambda: up_('b', 'Ana') and up_('a', 'Bob'), 25) is not None and not net('a')['blocked'])
    result('block: wrong orders', [elo('a', 'access', *x.split(), ok=False) for x in ('block 1 Zed', 'block 2 Bob', 'block 1', 'block 1 ' + n)] == ['err unknown\n', 'err command\n', 'err command\n', 'err command\n'])
def part_block_remote(): # Bob may use the PC of Ana without a question, and is using it, when she blocks him
    a, b = up(); time.sleep(2.5); A, B = Win('a'), Win('b'); toB, toA = A.now['peers'][0]['id'], B.now['peers'][0]['id']; P = lambda w: w.now['peers'][0]; C = lambda w, k: w.chat.get('00000000000000' + k, {})
    A.ask(f'trust {toB} 3'); B.until(lambda w: P(w)['lets']); B.ask(f'control {toA} 00000000000000c1'); A.until(lambda w: C(w, 'c1').get('remote') == '3')
    A.ask(f'take {toB} 00000000000000c1 7001 ' + 'ab' * 16); result('block: he comes in without a question', B.until(lambda w: C(w, 'c1').get('state') == 'going') and C(A.hear(.2), 'c1')['state'] == 'going')
    t = time.time(); A.ask(f'access block 1 {toB}'); result('block: the use of the PC ends at once, here and there', A.until(lambda w: C(w, 'c1')['state'] == 'failed', 3) and time.time() - t < 1.5 and B.until(lambda w: C(w, 'c1')['state'] == 'failed', 5), str((C(A, 'c1')['state'], C(B, 'c1')['state'])))
    r = B.ask(f'control {toA} 00000000000000c2'), B.ask('retry'); time.sleep(6); result('block: he cannot ask', r[0] == 'err not_up' and not C(A.hear(.3), 'c2'), str(r))
    result('block: the permission is gone, also from the disk', 'trust ' not in open(f'{T}/a.state').read() and A.ask(f'trust {toB} 3') == 'err unknown')
    A.ask(f'access block 0 {toB}'); result('block: undone, he has to ask as the others', A.until(lambda w: w.now['peers'] and P(w)['up'], 25) and B.until(lambda w: P(w)['up'] and P(w)['remote'] and not P(w)['lets'], 25) and P(A)['trust'] == 0)
    B.ask(f'control {toA} 00000000000000c3'); result('block: and she is asked', A.until(lambda w: C(w, 'c3').get('remote') == '0'), str(C(A, 'c3')))
def chair(s): return net(s).get('admins')
def names(s, i=0): p = {x['id']: x['name'] for x in st(s)['peers']}; return ''.join(sorted((p[m] or '?')[0] for m in net(s, i)['members']))
def wall_between(x, y): nft('inet', f'table inet between {{ chain f {{ type filter hook forward priority -5; ip saddr {{ {WAN[x]}, {WAN[y]} }} ip daddr {{ {WAN[x]}, {WAN[y]} }} drop\n}}\n}}')
def part_admins():
    # Ana made the network; Bob gets to do all that she does, and then it goes on without her
    three(); join('b'); join('c'); result('admins: three of them', meet('abc', 25) is not None); n = net('a')['id']; bob, cid = pr('a', 'Bob')['id'], pr('a', 'Cid')['id']
    until(lambda: pr('a', 'Bob').get('council'), 10); result('admins: who can be one says so, and nothing else changed', pr('a', 'Bob').get('council') is True and chair('a') is None and net('a')['mine'] and not net('b')['mine'])
    result('admins: a member names nobody', elo('b', 'admin', 'add', n, cid, ok=False) == 'err not_owner\n' and elo('b', 'kick', n, cid, ok=False) == 'err not_owner\n' and chair('c') is None)
    B = Win('b'); tray = socket.socket(socket.AF_UNIX); tray.connect(f'{T}/b.sock'); tray.sendall(b'tray\n'); before = net('a'); elo('a', 'admin', 'add', n, bob); t = until(lambda: net('b')['mine'] and net('a')['heirs'] == net('b')['heirs'] == 1, 10)
    result('admins: Bob is one', t is not None, f'{t}s'); tray.settimeout(2); r = tray.recv(9999).decode(); result('admins: and hears it', 'chair ' in r and '\tAna\tSexta' in r, repr(r[-90:])); tray.close()
    until(lambda: chair('c') and len(chair('c')) == 2, 8); result('admins: everybody knows who they are', chair('a') == [bob] and chair('b') == [pr('b', 'Ana')['id']] and sorted(chair('c')) == sorted([pr('c', 'Ana')['id'], bob]) and not net('c')['mine'], str(chair('c')))
    result('admins: none takes out another', elo('a', 'kick', n, bob, ok=False) == 'err chair\n' == elo('b', 'kick', n, pr('b', 'Ana')['id'], ok=False) and names('c') == 'AB')
    elo('a', 'quit'); time.sleep(1); key = lambda s: [l.split(' ')[5] for l in open(f'{T}/{s}.state') if l.startswith('net ')]; result('admins: the key is not where Elo looks for it', key('a') == ['-'] and oct(os.stat(f'{T}/a.state').st_mode)[-3:] == '600', str([len(k) for k in key('a')]))
    elo('b', 'kick', n, cid); time.sleep(1.2); result('admins: Ana is off, and Bob removes Cid', net('c')['state'] == 'out' and names('b') == 'A'); elo('c', 'leave', n)
    join('c', 'b'); r = until(lambda: net('c')['state'] == 'member' and pr('c', 'Bob')['up'], 25); result('admins: and invites him again', r is not None, net('c')['state'])
    start('a', keep=True); r = meet('abc', 25); result('admins: Ana comes back and has it all', r is not None and net('a')['mine'] and names('a') == 'BC' and net('a')['heirs'] == 1, names('a'))
    wall_between('a', 'b'); elo('c', 'quit'); time.sleep(1); until(lambda: not pr('a', 'Bob')['up'] and not pr('b', 'Ana')['up'], 90); apart = not pr('a', 'Bob')['up']
    elo('a', 'rename', n, 'Sábado'); elo('b', 'kick', n, pr('b', 'Cid')['id']); time.sleep(1.2); two = net('a')['name'], names('a'), net('b')['name'], names('b'); ns('inet', 'nft delete table inet between')
    r = until(lambda: net('a')['name'] == net('b')['name'] == 'Sábado' and names('a') == 'B' and names('b') == 'A', 60); result('admins: what both did while apart is joined', apart and two == ('Sábado', 'BC', 'Sexta à noite', 'A') and r is not None, f'{two} {r}s {names("a")} {names("b")} {net("b")["name"]}')
    start('c', keep=True); time.sleep(1); elo('c', 'leave', n); join('c', 'a'); until(lambda: names('b') == 'AC' and net('c').get('heirs') is not None, 25); meet('abc', 15)
    elo('b', 'quit'); time.sleep(.6); start('b', keep=True); r = meet('abc', 25); result('admins: it survives a restart', r is not None and net('b')['mine'] and net('b')['heirs'] == 1)
    elo('a', 'rename', n, 'Domingo'); time.sleep(1); elo('a', 'quit'); time.sleep(1); elo('c', 'leave', n); r = until(lambda: names('b') == 'A', 8); result('admins: who leaves is heard by the one that is on', r is not None, names('b')); join('c', 'b'); start('a', keep=True); meet('abc', 25); time.sleep(1)
    elo('a', 'leave', n); r = until(lambda: not st('a')['nets'] and names('b') == 'C', 12); ana = net('c'); result('admins: Ana leaves and the network goes on', r is not None and net('b')['mine'] and names('c') == 'B' and ana['state'] == 'member' and ana['owner'] == pr('c', 'Bob')['id'] and ping_to('b', 'c') == 2, f'{r}s {ana["state"]}')
    elo('b', 'admin', 'pass', n, pr('b', 'Cid')['id']); r = until(lambda: not st('b')['nets'] and net('c')['mine'], 12); result('admins: handed over in one go', r is not None and names('c') == '' and net('c')['state'] == 'member', f'{r}s')
    elo('c', 'leave', n); time.sleep(.5); result('admins: the last one ends it', not st('c')['nets'])
def part_admins_more():
    # Cid has the Enlace of ELO=..., and Ana goes back to it for a while. Without ELO all of them have this version
    old = os.environ.get('ELO') or None; F = {'pcfw': 1}; topo(F, F, F)
    for s, x, e in (('a', 'Ana', None), ('b', 'Bob', None), ('c', 'Cid', old)): start(s, name=x, elod=e)
    for s in 'abc': ready(s)
    elo('a', 'create', 'Casa'); join('b'); meet('ab', 25); n = net('a')['id']; until(lambda: pr('a', 'Bob').get('council'), 10); elo('a', 'admin', 'add', n, pr('a', 'Bob')['id']); r = until(lambda: net('b')['mine'] and net('a')['heirs'] == 1, 10); result('admins, more: Bob is one', r is not None)
    elo('a', 'quit'); time.sleep(.8); join('c', 'b'); r = until(lambda: net('c')['state'] == 'member' and pr('c', 'Bob')['up'], 25); result('admins, more: Cid gets in by Bob, and Ana is off', r is not None, f'{r}s {st("c")["version"]}')
    start('a', keep=True); r = meet('abc', 30); result('admins, more: Ana finds him there', r is not None and names('a') == 'BC')
    elo('b', 'kick', n, pr('b', 'Cid')['id']); time.sleep(1.5); result('admins, more: Bob removes him', net('c')['state'] == 'out' and names('a') == 'B'); elo('c', 'leave', n)
    # the way of the confirmation code: Bob and Cid do not reach each other, and Bob is not the first of the list
    wall_between('b', 'c'); elo('c', 'paste', invite('c', 'b')); elo('b', 'paste', net('c')['code']); k = net('b')['asks'][0]['id']; elo('b', 'admit', n, k); time.sleep(1)
    s = net('c')['state']; code = elo('b', 'confirm', n, k, ok=False).strip(); r = elo('c', 'paste', code, ok=False).strip(); result('admins, more: the confirmation code of Bob', s == 'joining' and code.startswith('enlace-') and r == 'ok' and net('c')['state'] == 'member', f'{s} {code[:20]} {r}')
    ns('inet', 'nft delete table inet between'); r = meet('abc', 40); result('admins, more: and all three meet', r is not None and names('c') == 'AB')
    elo('a', 'quit'); time.sleep(.8); start('a', keep=True, elod=old); r = meet('abc', 30); mine = net('a')['mine']; result('admins, more: Ana starts again, and still is one', r is not None and mine, str(mine))
    elo('a', 'leave', n); time.sleep(3); result('admins, more: she leaves from there, and the network goes on', net('b')['state'] == net('c')['state'] == 'member' and names('b') == 'C' and names('c') == 'B' and net('b')['mine'], names('b') + ' ' + names('c'))
def part_managers():
    # Bob is a manager of the network of Ana. Cid has the Enlace of ELO=..., when there is one
    old = os.environ.get('ELO') or None; F = {'pcfw': 1}; topo(F, F, F); err = lambda *x: elo(*x, ok=False).strip()
    for s, x, e in (('a', 'Ana', None), ('b', 'Bob', None), ('c', 'Cid', old)): start(s, name=x, elod=e)
    for s in 'abc': ready(s)
    elo('a', 'create', 'Casa'); join('b'); meet('ab', 25); n = net('a')['id']; until(lambda: pr('a', 'Bob').get('manager'), 10); bob = pr('a', 'Bob')['id']; tray = socket.socket(socket.AF_UNIX); tray.connect(f'{T}/b.sock'); tray.sendall(b'tray\n')
    elo('a', 'manager', n, bob, '1'); r = until(lambda: net('b').get('post') == 1, 10); result('managers: Bob is one, and only invites', r is not None and not net('b')['mine'] and net('a')['managers'] == [{'id': bob, 'can': 1}] and net('b')['admins'] == [pr('b', 'Ana')['id']], f'{r}s')
    tray.settimeout(2); r = tray.recv(9999).decode(); result('managers: and hears it', 'post ' in r and '\tAna\tCasa' in r, repr(r[-60:])); tray.close(); result('managers: no name, no confirmation', err('b', 'rename', n, 'Rua') == err('b', 'confirm', n, bob) == err('b', 'manager', n, bob, '3') == err('b', 'admin', 'add', n, bob) == 'err not_owner' and net('a')['name'] == 'Casa')
    elo('a', 'quit'); time.sleep(.8); join('c', 'b'); waits = lambda: net('b')['waits']
    r = until(lambda: net('c')['state'] == 'member' and pr('c', 'Bob')['up'], 20); result('managers: Cid is in, and the list waits for an administrator', r is not None and names('c')[-1:] == 'B' and len(net('c')['members']) == 2 and waits() == [pr('b', 'Cid')['id']] and ping_to('b', 'c') == 2, f'{r}s {net("c")["state"]}')
    elo('b', 'quit'); time.sleep(.8); start('b', keep=True); until(lambda: pr('b', 'Cid')['up'], 25); result('managers: it survives a restart', len(waits()) == 1 and net('b')['post'] == 1 and pr('b', 'Cid')['up'])
    start('a', keep=True); r = meet('abc', 30); result('managers: Ana comes back and writes it', r is not None and names('a') == 'BC' and waits() == [] and net('c')['state'] == 'member' and ping_to('a', 'c') == 2, f'{r}s {names("a")} {net("c")["state"]}')
    result('managers: Bob takes nobody out yet', err('b', 'kick', n, pr('b', 'Cid')['id']) == 'err not_owner'); elo('a', 'manager', n, bob, '3'); until(lambda: net('b')['post'] == 3, 8); result('managers: not even Ana', err('b', 'kick', n, pr('b', 'Ana')['id']) == 'err chair')
    elo('a', 'quit'); time.sleep(1); elo('b', 'kick', n, pr('b', 'Cid')['id']); time.sleep(1); out = names('b') == 'A' and not pr('b', 'Cid')['id'] and ping_to('b', 'c') == 0 and net('c')['state'] == 'out'; start('a', keep=True); r = until(lambda: names('a') == 'B' and pr('a', 'Bob')['up'], 25); result('managers: with both he does, and Ana agrees', out and r is not None, f'{out} {names("a")}')
    elo('c', 'leave', net('c')['id']); time.sleep(.5); elo('c', 'paste', invite('c', 'b')); elo('b', 'paste', net('c')['code']); k = net('b')['asks'][0]['id']; result('managers: who was taken out comes back only by Ana', err('b', 'admit', n, k) == 'err was_out'); elo('c', 'leave', net('c')['id'])
    join('c', 'a'); r = until(lambda: net('c')['state'] == 'member' and names('b') == 'AC', 25); result('managers: and she lets him in', r is not None); meet('abc', 20)
    elo('b', 'kick', n, pr('b', 'Cid')['id']); r = until(lambda: net('c')['state'] == 'out' and names('a') == 'B' and names('b') == 'A', 8); result('managers: with Ana there it is written at once, and he hears it', r is not None, f'{r}s {net("c")["state"]} {names("a")} {names("b")}')
    elo('a', 'manager', n, bob, '0'); r = until(lambda: net('b')['post'] == 0, 8); result('managers: taken back', r is not None and net('a')['managers'] == [] and err('b', 'invite', n, st('c')['code']) == 'err not_owner' and names('b') == 'A')
def part_access_window():
    up(); until(lambda: all(st(s)['peers'][0]['chat'] and net(s)['group']['can'] for s in 'ab'), 10); b = st('a')['peers'][0]['id']; n = net('a')['id']; D = f'{T}/a.state.chats'; os.makedirs(D, exist_ok=True)
    say_ = lambda at, k, **x: json.dumps({'peer': b, 'key': f'{k:016x}', 'mine': True, 'at': at, 'state': 'sent', **x}, separators=(',', ':'), ensure_ascii=False) + '\n'; day = 1700000000000
    grp = lambda at, k, **x: json.dumps({'net': n, 'key': f'{k:016x}', 'peer': b, 'mine': False, 'at': at, 'state': 'sent', 'name': 'Bob', **x}, separators=(',', ':')) + '\n'
    elo('a', 'say', b, 'x'); time.sleep(.5); f = next(f'{D}/{x}' for x in os.listdir(D) if x[0] == 'p'); elo('a', 'history', 'clear', b); open(f, 'w').write(say_(day, 1, text='ontem') + say_(day + 2, 3, state='wait', size=9, file='foto.png', mine=False) + say_(day + 1, 2, state='sending', text='perdida') + say_(int(time.time() * 1000) - 5, 4, text='hoje'))
    elo('b', 'gsay', n, 'x'); time.sleep(.5); g = next(f'{D}/{x}' for x in os.listdir(D) if x[0] == 'n'); elo('a', 'history', 'clear', n); open(g, 'w').write(grp(day, 1, text='grupo') + grp(day + 1, 2, state='wait', size=9, reach=0, file='lista.txt'))
    r = sp.run(['ip', 'netns', 'exec', 'pa', f'{os.path.dirname(ELOD)}/t_access', f'{T}/a.sock', f'{T}/b.sock'], env={**os.environ, 'QT_QPA_PLATFORM': SCREEN, 'LANG': 'en_US.UTF-8', 'ASAN_OPTIONS': 'detect_leaks=0'}, text=True, capture_output=True)
    print(r.stdout + r.stderr[-400000:], end=''); result('access: the windows end well', r.returncode == 0)
def part_invite_window():
    topo({}, {'pcfw': 1}); os.environ['ENLACE_TOR'] = '/bin/true'; start('a', name='Ana'); os.environ['ENLACE_TOR'] = '/nowhere'; start('b', name='Bob'); ready('a'); ready('b'); lets_in('a'); elo('a', 'create', 'Casa')
    r = sp.run(['ip', 'netns', 'exec', 'pa', f'{os.path.dirname(ELOD)}/t_invite', f'{T}/a.sock', f'{T}/b.sock'], env={**os.environ, 'QT_QPA_PLATFORM': SCREEN, 'LANG': 'en_US.UTF-8', 'ASAN_OPTIONS': 'detect_leaks=0'}, text=True, capture_output=True)
    print(r.stdout + r.stderr[-400000:], end=''); result('invite: the windows end well', r.returncode == 0)
def names_say(**ips): # what a name says from now on, for every PC of this part. 0 = nothing
    if not os.path.exists(f'{T}/hosts'): open(f'{T}/hosts', 'w').write('127.0.0.1 localhost\n'); sh(f'mount --bind {T}/hosts /etc/hosts')
    open(f'{T}/hosts', 'w').write('127.0.0.1 localhost\n' + ''.join(f'{ip} {n}.example.org\n' for n, l in ips.items() for ip in (l if isinstance(l, tuple) else (l,)) if ip))
def moves(s, new): # the provider gives this home another address
    r = 'r' + s; ns(r, f'ip addr add {new}/32 dev lo'); ns(r, f'ip addr del {WAN[s]}/32 dev lo'); ns('inet', f'ip route del {WAN[s]}/32'); ns('inet', f'ip route add {new}/32 via 100.70.0.{GW[s] + 1}')
    rules = ns(r, 'nft list ruleset').replace(WAN[s], new); ns(r, 'nft flush ruleset'); nft(r, rules); ns(r, 'conntrack -F 2>/dev/null', ok=False)
def part_domain():
    # the address of both changed while they were off, and there is no friend of both: one name is enough
    topo({}, {'pcfw': 1}); names_say(ana=WAN['a']); start('a', name='Ana'); start('b', name='Bob'); pair(); result('connected', bool(wait_up(20)))
    me_ = lambda s='a': st(s)['domain']; dom = lambda *x, s='a': elo(s, 'domain', *x, ok=False).strip(); told = lambda: pr('b', 'Ana').get('domain'); port = st('a')['port']
    r = [dom('set', x) for x in ('ana', 'ana..org', '-ana.example.org', 'ana.example.org;ls', 'a' * 64 + '.org', '.'.join(['abcdefg'] * 32), 'aná.example.org', '')]; result('domain: what is not a name is refused', set(r) == {'err domain'} and me_() == {'name': ''} and 'domain' not in open(f'{T}/a.state').read(), str(r))
    r = dom('set', 'Ana.Example.org.'); t = until(lambda: told() == 'ana.example.org', 6); result('domain: the friend hears it', r == 'ok' and t is not None and 'domain' not in pr('a', 'Bob'), f'{t}s')
    t = until(lambda: me_().get('is') == 'here', 8); result('domain: and this PC sees that it says its address', t is not None and me_()['ip'] == WAN['a'], f'{t}s {me_()}')
    names_say(ana='192.0.2.77'); dom('check'); r = until(lambda: me_().get('is') == 'other', 8); names_say(ana='192.168.1.10'); dom('check'); q = until(lambda: me_().get('is') == 'none', 8); result('domain: or another one, or none of the Internet', None not in (r, q), f'{r}s {q}s {me_()}')
    for s in 'ab': elo(s, 'quit')
    # the port is open in the router, as with UPnP; the name still says where Ana was
    names_say(ana=WAN['a']); moves('a', '198.51.99.7'); moves('b', '198.51.98.7'); nft('ra', f'table inet open {{ chain d {{ type nat hook prerouting priority -101; iifname wan udp dport {port} dnat ip to 192.168.1.10\n}}\n}}'); time.sleep(.6)
    for s in 'ba': start(s, keep=True)
    r = wait_up(25); result('domain: without it they do not meet again', not r and told() == 'ana.example.org' and me_()['name'] == 'ana.example.org' and st('a')['port'] == port, f'{r and r[0]}')
    names_say(ana='198.51.99.7'); r = wait_up(45); result('domain: the name says the new address, and they do', bool(r) and ping_to('b', 'a') == 2, f'{r and round(r[0], 1)}s {r and r[2]["via"]}')
    for s in 'ab': elo(s, 'quit')
    time.sleep(.6); moves_back = WAN.copy(); WAN['a'], WAN['b'] = '198.51.99.7', '198.51.98.7'; moves('a', '198.51.99.8'); moves('b', '198.51.98.8'); names_say(ana='198.51.99.8')
    for s in 'ab': start(s, keep=True)
    r = wait_up(30); result('domain: when it is right from the start, in a moment', bool(r) and r[0] < 20, f'{r and round(r[0], 1)}s'); WAN.update(moves_back)
    r = dom('off'); t = until(lambda: told() is None, 6); result('domain: taken away, the friend forgets it', r == 'ok' and t is not None and me_() == {'name': ''} and 'example.org' not in open(f'{T}/a.state').read(), f'{t}s')
    dom('set', 'ana.example.org'); until(told, 6); elo('b', 'leave', net('b')['id']); time.sleep(.5); result('domain: who is no friend any more is not looked for', 'example.org' not in open(f'{T}/b.state').read())
def part_organic_window():
    topo({}, {}, {'pcfw': 1})
    for s, n in (('a', 'Ana'), ('b', 'Bob'), ('c', 'Cid')): start(s, name=n)
    for s in 'abc': ready(s)
    lets_in('a'); lets_in('b')
    r = sp.run(['ip', 'netns', 'exec', 'pa', f'{os.path.dirname(ELOD)}/t_organic', *(f'{T}/{s}.sock' for s in 'abc')], env={**os.environ, 'QT_QPA_PLATFORM': SCREEN, 'LANG': 'en_US.UTF-8', 'ASAN_OPTIONS': 'detect_leaks=0'}, text=True, capture_output=True)
    print(r.stdout + r.stderr[-400000:], end=''); result('organic: the windows end well', r.returncode == 0)
def part_access_file():
    # a file takes longer than its door is open, and a game longer than the search
    a, b = up(); open(f'{T}/echo2.py', 'w').write(ECHO); open(f'{T}/talk.py', 'w').write(TALK); bg('pb', f'python3 {T}/echo2.py 7001', 'e.log'); time.sleep(.5); A, B = Win('a'), Win('b')
    ia, ib = st('b')['peers'][0]['id'], st('a')['peers'][0]['id']; until(lambda: st('a')['peers'][0]['chat'] and st('b')['peers'][0]['chat'], 8); A.ask(f'offer {ib} 00000000000000a1 9 x.zip'); B.until(lambda w: '00000000000000a1' in w.chat)
    result('access: a file is accepted, and its door opens', tcp_try(b, 7001) == 'shut' and B.ask(f'take {ia} 00000000000000a1 7001 ' + 'cd' * 16) == 'ok')
    bg('pa', f'python3 {T}/talk.py tcp {b} 7001', 'f.log'); size = lambda f: os.path.getsize(f'{T}/{f}')
    ns('pb', f"""python3 -c "import socket
s=socket.socket(type=socket.SOCK_DGRAM); s.setsockopt(1,6,1); s.bind(('',27015)); s.sendto(b'?',('10.77.255.255',27016))\""""); bg('pb', f'python3 {T}/echo2.py 27015', 'g.log'); time.sleep(.5); bg('pa', f'python3 {T}/talk.py udp {b} 27015', 'h.log')
    time.sleep(3); elo('b', 'access', 'everybody', '0', 'Ana'); time.sleep(20); n = size('h.log'); time.sleep(1); result('access: the game goes on after the search', size('h.log') > n + 2)
    elo('b', 'allow', 'tcp/1'); time.sleep(75); n = size('f.log'); time.sleep(1); result('access: the file after its door closed, and after new rules', size('f.log') > n + 2 and tcp_try(b, 7001) == 'shut')
def part_spoken():
    # voice messages: three windows, each in its own PC
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20); here = os.path.dirname(ELOD)
    d = os.environ.get('TMPDIR', '/tmp') + f'/elo-spoken.{os.getpid()}'; q = []
    for s, who in (('b', 'bob'), ('c', 'cid'), ('a', 'ana')):
        os.makedirs(f'{d}/{who}'); q.append(sp.Popen(f'exec ip netns exec p{s} env -u DISPLAY -u WAYLAND_DISPLAY ASAN_OPTIONS=detect_leaks=0 HOME={d}/{who} XDG_CONFIG_HOME={d}/{who}/c XDG_CACHE_HOME={d}/{who}/h QT_QPA_PLATFORM={SCREEN} {here}/t_spoken {T}/{s}.sock {who} {d}/{who}', shell=True, text=True, stdout=sp.PIPE, stderr=sp.STDOUT))
    end = time.time() + 150
    for p in reversed(q):
        try: said = p.communicate(timeout=max(1, end - time.time()))[0]
        except sp.TimeoutExpired: p.kill(); said = p.communicate()[0] + 'took too long\n'
        print(said, end='', flush=True); result('window with voice messages ends well', p.returncode == 0)
    sh(f'rm -rf {d}')

def part_elo_cli(): # elo-cli, with the official Elo: run by tests/elo_cli.sh
    from term import Term
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob'); ready('a'); ready('b')
    prog = os.path.join(HERE, '../elo-cli/elo-cli')
    env = lambda s, l='en_US.UTF-8', **k: {'ELOD': f'{ELOD} --sock {T}/{s}.sock', 'LC_ALL': l, **k}
    term = lambda s, **k: Term(['ip', 'netns', 'exec', 'p' + s, prog], env(s), **k)
    def cli(s, *a, l='en_US.UTF-8', **k):
        r = sp.run(['ip', 'netns', 'exec', 'p' + s, prog, *a], env={**os.environ, **env(s, l, **k)}, text=True, capture_output=True, stdin=sp.DEVNULL)
        return r.stdout.strip() if not r.returncode else f'ERROR {r.returncode} {r.stdout}{r.stderr}'
    a, b = term('a'), term('b')
    result('elo-cli: opens and says what to do first', bool(a.see('Create a network, or join')) and bool(b.see('Elo [0-9.]+ .* Bob')))
    result('elo-cli: says that this Elo has no pass', bool(a.see('did not come from the official package')))
    a.go('New network'); a.see('Name of the network'); a.write('Casa da Ana'); result('elo-cli: a new network goes on to the invitation', bool(a.see('Invite to Casa da Ana')) and [n['name'] for n in st('a')['nets']] == ['Casa da Ana'])
    b.go('Join a network'); code = b.see(r'elo-[a-z0-9]{40,}'); result('elo-cli: joining shows my code', bool(code))
    a.go('Paste the code'); a.see('Code of your friend'); a.write('elo-nonsense'); result('elo-cli: a bad code is explained', bool(a.see('not a complete code|not the code of your friend|another Elo')), a.screen())
    a.go('Paste the code'); a.see('Code of your friend'); a.write('enlace-' + 'ai' * 60); result('elo-cli: and one of Enlace', bool(a.see('This is a code of Enlace')), a.screen())
    a.go('Paste the code'); a.see('Code of your friend'); a.write(code.group(0) if code else ''); inv = a.see(r'elo-[a-z0-9]{100,}'); result('elo-cli: the invitation is whole on the screen', bool(inv))
    b.go('Paste the invitation'); b.see('Paste it here'); b.write(inv.group(0) if inv else '')
    if not a.see('Accept Bob', 13): # nobody hears: by the reply code
        reply = b.see(r'(?s)Send this reply code.*?(elo-[a-z0-9]{100,})', 20); result('elo-cli: the reply code comes when nobody hears', bool(reply))
        a.go('The request did not come'); a.see('Reply code'); a.write(reply.group(1) if reply else '')
    result('elo-cli: who asks shows up on the same page', bool(a.see('Accept Bob', 10)))
    a.go('Accept Bob'); result('elo-cli: accepted, and both know', bool(a.see('Done')) and bool(b.see('You are in', 20)), a.screen() + b.screen())
    result('elo-cli: connected', bool(wait_up(15)))
    a.key('q'); a.go('Networks and friends'); result('elo-cli: the list shows the friend online', bool(a.see(r'● Bob +10\.66\.\S+ .*IPv4', 15)))
    a.go('.*● Bob'); result('elo-cli: the page of a friend', bool(a.see(r'Networks: Casa da Ana')))
    a.go('Ping'); result('elo-cli: ping', bool(a.see(r'4: [0-9.]+ ms', 9))); a.key('x')
    a.key('q'); a.go('.*Casa da Ana'); result('elo-cli: the page of a network', bool(a.see(r'This network is yours. 2 members')))
    small = term('b', cols=40, rows=12); small.go('This PC'); result('elo-cli: fits in a small terminal', bool(small.see('Name: Bob')) and all(len(x) <= 40 for x in small.screen().split('\n')), small.screen()); small.end()
    a.end(), b.end()
    # as commands
    result('elo-cli: status', 'Casa da Ana' in cli('b', 'status') and '● Ana' in cli('b', 'status'), cli('b', 'status'))
    result('elo-cli: and in Portuguese', 'amigos online' in cli('b', 'status', l='pt_BR.UTF-8'))
    result('elo-cli: without a language too', '● Ana' in cli('b', 'status', l='C'))
    cli('a', 'allow', 'tcp/8000,9000'); cli('a', 'deny', 'tcp/9000'); result('elo-cli: ports', cli('a', 'ports') == 'tcp/8000' and st('a')['allow'] == ['tcp/8000'], cli('a', 'ports'))
    result('elo-cli: a wrong port says why and fails', cli('a', 'allow', '99999').startswith('ERROR 1') and '65535' in cli('a', 'allow', '99999'))
    result('elo-cli: a name that is not here', 'Nobody here is called Zed' in cli('a', 'ping', 'Zed'))
    result('elo-cli: only the owner invites', 'Only the owner' in cli('b', 'invite', 'Casa da Ana', cli('a', 'code')))
    result('elo-cli: a message', cli('a', 'say', 'bob', 'oi, tudo bem?') == '' and until(lambda: st('b')['peers'][0]['unread'] == 1, 5) is not None)
    cli('b', 'pause', 'casa da ana'); x = st('b')['nets'][0]['state']; y = cli('b', 'status'); cli('b', 'resume', 'Casa da Ana'); result('elo-cli: pause and resume', (x, st('b')['nets'][0]['state']) == ('paused', 'member') and 'off on this PC' in y, y)
    cli('b', 'name', 'Bob do servidor'); result('elo-cli: the name', st('b')['name'] == 'Bob do servidor')
    x = cli('a', 'check'); result('elo-cli: check', '✓ The service answers' in x and 'did not answer' in x, x)
    cli('b', 'off'); result('elo-cli: off, and on', not st('b')['on'] and 'Disconnected' in cli('b', 'status') and cli('b', 'on') == '' and st('b')['on'])
    until(lambda: st('a')['peers'][0]['up'] and st('a')['peers'][0]['name'] == 'Bob do servidor', 30); cli('a', 'kick', 'Casa da Ana', 'Bob do servidor'); result('elo-cli: kick', until(lambda: st('b')['nets'][0]['state'] == 'out', 9) is not None)
    cli('b', 'leave', 'Casa da Ana'); result('elo-cli: leave', not st('b')['nets'])
    # the command line from start to end, with who never gets the word of the owner
    cli('a', 'new', 'Praia'); inv = cli('a', 'invite', 'Praia', cli('b', 'code')); cli('b', 'join', inv); x = until(lambda: st('a')['nets'][-1]['asks'], 13)
    if x is None: until(lambda: st('b')['nets'][0]['code'], 20); cli('a', 'join', st('b')['nets'][0]['code'])
    result('elo-cli: requests', 'Bob do servidor -> Praia' in cli('a', 'requests'), cli('a', 'requests'))
    result('elo-cli: accept', cli('a', 'accept') == 'Bob do servidor' and until(lambda: st('b')['nets'][0]['state'] == 'member', 20) is not None)
    result('elo-cli: a confirmation code', cli('a', 'confirm', 'Praia', 'Bob do servidor').startswith('elo-'), cli('a', 'confirm', 'Praia', 'Bob do servidor'))
    # a service that could not start leaves its socket open, and nobody answers
    bg('pb', f"""python3 -c "import socket,time;s=socket.socket(socket.AF_UNIX);s.bind('{T}/mute.sock');s.listen(9);time.sleep(60)" """, 'mute.log'); time.sleep(.5)
    t0 = time.time(); x = cli('b', 'status', ELOD=f'{ELOD} --sock {T}/mute.sock'); result('elo-cli: a mute service is no empty screen', 'journalctl' in x and time.time() - t0 < 9, x)
def part_cli(): # enlace-cli: the menus from start to end, and then the commands
    from term import Term
    topo({'pcfw': 1}, {'pcfw': 1}); os.environ['ENLACE_TOR'] = '/bin/true'; start('a', name='Ana'); os.environ['ENLACE_TOR'] = '/nowhere'; start('b', name='Bob'); ready('a'); ready('b')
    prog = os.path.join(HERE, '../data/enlace-cli')
    env = lambda s, l='en_US.UTF-8': {'ELOD': f'{ELOD} --sock {T}/{s}.sock', 'LC_ALL': l}
    term = lambda s, **k: Term(['ip', 'netns', 'exec', 'p' + s, prog], env(s), **k)
    def cli(s, *a, ok=True, l='en_US.UTF-8'):
        r = sp.run(['ip', 'netns', 'exec', 'p' + s, prog, *a], env={**os.environ, **env(s, l)}, text=True, capture_output=True, stdin=sp.DEVNULL)
        return r.stdout.strip() if not ok or not r.returncode else f'ERROR {r.returncode} {r.stdout}{r.stderr}'
    a, b = term('a'), term('b')
    result('cli: opens and says what to do first', bool(a.see('Create a network, or join')) and bool(b.see('Enlace .* Bob')))
    a.go('New network'); a.see('Name of the network'); a.write('Casa da Ana'); a.go('Private'); result('cli: a new network goes on to the invitation', bool(a.see('Invite to Casa da Ana')) and [n['name'] for n in st('a')['nets']] == ['Casa da Ana'])
    b.go('Join a network'); code = b.see(r'enlace-[a-z0-9]{40,}'); result('cli: joining shows my code', bool(code))
    a.go('Paste the code'); a.see('Code of your friend'); a.write('enlace-nonsense'); result('cli: a bad code is explained', bool(a.see('not a complete code|not the code of your friend')))
    a.go('Paste the code'); a.see('Code of your friend'); a.write(code.group(0) if code else ''); inv = a.see(r'enlace-[a-z0-9]{100,}'); result('cli: the invitation is whole on the screen', bool(inv))
    b.go('Paste the invitation'); b.see('Paste it here'); b.write(inv.group(0) if inv else ''); 
    if not a.see('Accept Bob', 8): # these routers do not let the request in
        reply = b.see(r'(?s)Send this reply code.*?(enlace-[a-z0-9]{100,})', 20); result('cli: the reply code comes when nobody hears', bool(reply))
        a.go('The request did not come'); a.see('Reply code'); a.write(reply.group(1) if reply else '')
    result('cli: who asks shows up on the same page', bool(a.see('Accept Bob', 10)))
    a.go('Accept Bob'); result('cli: accepted, and both know', bool(a.see('Done')) and bool(b.see('You are in', 20)))
    result('cli: connected', bool(wait_up(15)))
    a.key('q'); a.go('Networks and friends'); result('cli: the list shows the friend online', bool(a.see(r'● Bob +10\.77\.\S+ .*IPv4', 15)))
    A, B = (st(x) for x in 'ab'); pa, pb = A['peers'][0]['id'], B['peers'][0]['id']
    a.go('.*● Bob'); result('cli: the page of a friend', bool(a.see(r'Networks: Casa da Ana')))
    a.go('Ping'); result('cli: ping', bool(a.see(r'4: [0-9.]+ ms', 9))); a.key('x')
    a.go('Ports only for this friend'); a.go('Allow a port'); a.see('Ports, as'); a.write('tcp/22'); a.go('1 hour'); time.sleep(.5)
    g = st('a')['peers'][0].get('access', {}); result('cli: a port for one friend, for one hour', bool(a.see(r'Close 22  TCP.*until')) and len(g.get('ports', [])) == 1 and g['ports'][0].startswith('tcp/22@'), str(g))
    if st('b')['peers'][0].get('opens'):
        b.go('Networks and friends'); b.go('.*● Ana'); b.go('Ports on the PC of this friend'); result('cli: the friend sees it', bool(b.see('22  TCP')), b.screen())
        b.go('Ask for a port'); b.see('Ports, as'); b.write('5900'); b.go('for good'); result('cli: asks for another one', bool(b.see('Waiting for the answer about both/5900')))
        for _ in range(4): a.key('q')
        a.end(); a = term('a'); a.go(r'Requests \(1\)', 15); result('cli: the request is in the first page', bool(a.see('Bob asks for the ports both/5900, for good')))
        a.go('Allow'); result('cli: allowed with one key', bool(b.see('5900  TCP \\+ UDP', 10)) and 'both/5900' in st('a')['peers'][0]['access']['ports'])
    small = term('b', cols=40, rows=12); small.go('This PC'); result('cli: fits in a small terminal', bool(small.see('Name: Bob')) and all(len(x) <= 40 for x in small.screen().split('\n') if 'enlace-' not in x and '·' not in x), small.screen()); small.end()
    # an invitation that is one text: in the menu, with a PIN, and as a command
    a.end(); a = term('a'); a.go('Networks and friends'); a.go('.*Casa da Ana'); a.go('Invite a friend'); a.go('With a PIN'); x = a.see(r'(?s)(enlace-[a-z2-7]{100,}).*phone call: ([0-9]{4})\s', 15); result('cli: an invitation and its PIN', bool(x) and st('a')['nets'][0]['tickets'][0]['pin'] == x.group(2), a.screen())
    got = [cli('b', 'join', x.group(1), *y) for y in ((), ('12a4',), (x.group(2),))] if x else ['']; result('cli: what is wrong with it is said', len(got) == 3 and 'four digits' in got[0] and 'four digits' in got[1] and 'already in this network' in got[2], str(got))
    a.go('Cancel the open one'); result('cli: cancelled there', bool(a.see('no longer works')) and 'tickets' not in st('a')['nets'][0])
    got = [cli('a', 'invite', 'Casa da Ana', *y) for y in ((), ('many', 'pin'))]; k = st('a')['nets'][0].get('tickets', []); cli('a', 'uninvite', 'Casa da Ana'); result('cli: the commands for it', got[0].startswith('enlace-') and len(got[0].split()) == 1 and got[1].startswith('enlace-') and len(got[1].split()) == 2 and sorted((y['many'], 'pin' in y) for y in k) == [(False, False), (True, True)] and 'tickets' not in st('a')['nets'][0], str((got, k)))
    a.go('Hide my IP address'); w = a.see('two PCs tell theirs only after you accept'); a.go('Create an invitation'); x = a.see(r'(?s)no IP address.*(enlace-bu[a-z2-7]{100,})', 10); got = [cli('a', 'invite', 'Casa da Ana', 'pin', 'tor'), cli('b', 'invite', 'Casa da Ana', 'tor'), cli('a', 'tor', 'on'), cli('a', 'tor'), cli('b', 'tor', 'on'), cli('b', 'tor'), cli('b', 'join', x.group(1) if x else '')]; cli('a', 'tor', 'off'); cli('a', 'uninvite', 'Casa da Ana')
    result('cli: over Tor', bool(w) and bool(x) and got[0].startswith('enlace-bw') and len(got[0].split()) == 2 and got[1].startswith('ERROR') and got[2].startswith('On: ') and got[3].startswith('On: ') and 'not installed' in got[4] and got[5] == 'Off' and 'not installed' in got[6], str(got))
    # as commands
    result('cli: status', 'Casa da Ana' in cli('b', 'status') and '● Ana' in cli('b', 'status'), cli('b', 'status'))
    result('cli: and in Portuguese', 'amigos online' in cli('b', 'status', l='pt_BR.UTF-8'))
    cli('a', 'allow', 'tcp/8000,9000'), cli('a', 'allow', 'udp/7', 'casa da ana', '30'); s = st('a'); result('cli: ports for all, and for a network by its name', {'tcp/8000', 'tcp/9000'} <= set(s['allow']) and s['nets'][0]['access']['ports'][0].startswith('udp/7@'), str((s['allow'], s['nets'][0].get('access'))))
    cli('a', 'deny', 'tcp/9000'); result('cli: and closed', 'tcp/9000' not in st('a')['allow'])
    result('cli: a wrong port says why and fails', '65535' in cli('a', 'allow', '99999') and cli('a', 'allow', '99999').startswith('ERROR 1'))
    result('cli: a name that is not here', 'Nobody here is called Zed' in cli('a', 'ping', 'Zed'))
    cli('a', 'block', 'bob'); time.sleep(1.5); n = st('a')['nets'][0]; result('cli: block', [x['name'] for x in n['blocked']] == ['Bob'] and 'blocked on this PC' in cli('a', 'status'))
    cli('a', 'unblock', 'Bob'); result('cli: unblock', not st('a')['nets'][0]['blocked'])
    cli('b', 'pause', 'Casa da Ana'); x = st('b')['nets'][0]['state']; cli('b', 'resume', 'Casa da Ana'); result('cli: pause and resume', (x, st('b')['nets'][0]['state']) == ('paused', 'member'))
    cli('b', 'name', 'Bob do servidor'); result('cli: the name', st('b')['name'] == 'Bob do servidor')
    result('cli: without a language too', any(x in cli('b', 'status', l='C') for x in ('● Ana', '○ Ana')))
    result('cli: check', '✓ The service answers' in cli('a', 'check'), cli('a', 'check'))
    until(lambda: st('a')['peers'][0].get('council') and st('a')['peers'][0]['up'], 25); a.end(); a = term('a'); a.go('Networks and friends'); a.go('.*Casa da Ana'); a.go('Managers, who help'); a.go('Bob do servidor'); a.go('invites and removes'); r = until(lambda: st('b')['nets'][0].get('post') == 3, 9); cli('a', 'manager', 'casa da ana', 'Bob do servidor', 'off'); result('cli: a manager, and back', r is not None and until(lambda: st('b')['nets'][0].get('post') == 0, 9) is not None)
    a.end(); a = term('a'); a.go('Networks and friends'); a.go('.*Casa da Ana'); a.go('Make somebody an administrator'); a.go('Bob do servidor'); a.see('cannot be undone'); a.key('y')
    result('cli: one more administrator', bool(a.see('You are an administrator, with Bob do servidor', 9)) and until(lambda: st('b')['nets'][0]['mine'], 9) is not None, a.screen())
    result('cli: a command for it', 'Nobody here is called Zed' in cli('b', 'admin', 'Casa da Ana', 'Zed') and cli('b', 'admin', 'Casa da Ana', 'Ana') in ('', 'ok'))
    result('cli: a manager is asked for by name', 'only leaves alone' in cli('a', 'manager', 'Casa da Ana', 'Bob do servidor', 'both'), cli('a', 'manager', 'Casa da Ana', 'Bob do servidor', 'both'))
    until(lambda: st('a')['nets'][0]['heirs'] == 1, 9); cli('a', 'leave', 'Casa da Ana'); result('cli: she leaves, and it goes on', until(lambda: not st('a')['nets'], 9) is not None and st('b')['nets'][0]['state'] == 'member')
    a.end(), b.end()
    # a network that belongs to nobody: begun as a command, joined and looked after in the menus
    r = cli('a', 'organic', 'Praia'); text, pin = (cli('a', 'invite', 'Praia', 'pin') + ' ? ?').split()[:2]; n = lambda s: next((x for x in st(s)['nets'] if x['name'] == 'Praia'), None)
    b = term('b'); b.go('Join a network'); b.go('Paste the invitation'); b.see('Paste it here'); b.write(text); b.see('The PIN'); b.write(pin); b.go('Only with who invited me'); result('cli: an organic network, and the menu asks who connects', r == '' and bool(b.see('Praia: waiting for who invited you', 10)) and n('b')['organic']['some'] is True, f'{r} {b.screen()}')
    if not until(lambda: n('a')['asks'], 8) is not None: cli('a', 'join', n('b')['code'])
    cli('a', 'accept'); r = until(lambda: n('b')['state'] == 'member', 20); result('cli: in it', r is not None and 'Bob do servidor' in cli('a', 'people', 'Praia'), f'{r}s ' + cli('a', 'people', 'Praia'))
    b.end(); b = term('b'); b.go('Networks and friends'); b.go('.*Praia'); w = b.see('nobody owns it'); b.go('People, and who connects'); result('cli: its page, and who is in it', bool(w) and bool(b.see('✓ Ana +began the network')), b.screen())
    b.go('.*✓ Ana'); r = b.see('○ Ana +began the network', 6); cli('b', 'let', 'praia', 'ana'); q = b.see('✓ Ana', 6); b.go('Connect with everybody'); result('cli: allowed, not, and everybody', bool(r) and bool(q) and until(lambda: n('b')['organic']['some'] is False, 5) is not None); b.end()
    result('cli: leaving it', cli('b', 'leave', 'Praia') == '' and until(lambda: not n('b'), 9) is not None and cli('a', 'leave', 'Praia') == '' and until(lambda: not n('a'), 9) is not None)
    r = [cli('b', 'domain'), cli('b', 'domain', 'bob'), cli('b', 'domain', 'Bob.example.invalid')]; b = term('b'); b.go('This PC'); w = b.see('Domain: bob.example.invalid, it gives no address'); b.go('Take the domain away'); q = b.see('Domain of this PC, for friends'); b.end()
    result('cli: a domain', r[0] == 'This PC has no domain' and 'whole name' in r[1] and r[2].startswith('bob.example.invalid, ') and bool(w) and bool(q), f'{r}')
    q = term('a'); q.see('Enlace'); q.key('q'); time.sleep(.5); q.read(); result('cli: q leaves, and gives the terminal back', q.dead and q.raw.endswith('\x1b[?1049l')); q.end()
def lets_in(s): # the router of this home lets calls to the port of Elo in, as when it was asked to
    nft('r' + s, f"add rule inet r dn iifname wan ip daddr {WAN[s]} udp dport {st(s)['port']} dnat ip to 192.168.1.10")
def part_tickets():
    # an invitation that is one text. Cid has the Enlace of ELO=..., when there is one
    old = os.environ.get('ELO') or None; topo({}, {'pcfw': 1}, {'pcfw': 1}); ticket = lambda *x, s='a': elo(s, 'ticket', *map(str, x), ok=False).strip()
    for s, x, e in (('a', 'Ana', None), ('b', 'Bob', None), ('c', 'Cid', old)): start(s, name=x, elod=e)
    for s in 'abc': ready(s)
    lets_in('a'); elo('a', 'create', 'Casa'); n = net('a')['id']; asks = lambda i=0: [x['name'] for x in net('a', i)['asks']]
    text = ticket('new', n, 60, 0); k = net('a')['tickets']; result('tickets: one text, for one person, for an hour', text.startswith('enlace-') and len(k) == 1 and not k[0]['many'] and 'pin' not in k[0] and 3500 < k[0]['until'] - time.time() < 3601, f'{len(text)} letters {k}')
    elo('c', 'paste', text); r = until(lambda: asks() == ['Cid'], 12); result('tickets: the request comes by itself', r is not None, f'{r}s, {st("c")["enlace"]}')
    time.sleep(1); result('tickets: and nobody is in yet', net('c')['state'] == 'joining' and not st('a')['peers'])
    elo('a', 'admit', n, net('a')['asks'][0]['id']); r = until(lambda: net('c')['state'] == 'member' and pr('c', 'Ana')['up'], 20); result('tickets: accepted, and they are connected', r is not None and ping_to('a', 'c') == 2, f'{r}s')
    result('tickets: it was for one person', net('a').get('tickets') is None and ticket('text', n, k[0]['id']) == 'err unknown')
    # with a PIN, for many, and Bob has a photo
    text, pin = ticket('new', n, 1440, 3).split(); wrong = f'{(int(pin) + 1) % 10000:04d}'; result('tickets: with a PIN', text.startswith('enlace-') and len(pin) == 4 and net('a')['tickets'][0]['pin'] == pin and elo('b', 'paste', text, ok=False) == 'err code\n' and ticket('use', '12', text, s='b') == 'err pin' and not st('b')['nets'], f'{len(text)} letters, {pin}')
    r = ticket('use', wrong, text, s='b'); r = r == 'ok' and until(lambda: net('b').get('pin') == 'wrong', 10); result('tickets: a wrong one is not shown, and the friend hears it', bool(r) or r == 0.0, f'{r}s'); time.sleep(5); quiet = not asks()
    ticket('pin', n, pin, s='b'); r = until(lambda: asks() == ['Bob'] and net('b')['heard'], 10); result('tickets: and then the right one', quiet and r is not None and 'pin' not in net('b'), f'{r}s'); elo('b', 'leave', n); elo('a', 'refuse', n, net('a')['asks'][0]['id'])
    photo_command('b', 'photo set ' + '2255ee' * 96**2); elo('a', 'quit'); time.sleep(.8); start('a', keep=True); ready('a'); ticket('use', pin, text, s='b'); r = until(lambda: asks() == ['Bob'] and net('a')['asks'][0]['photo'] == st('b')['photo'] and net('b')['heard'], 15)
    result('tickets: after a restart it is still good, and shows the photo', r is not None, f'{r}s'); elo('a', 'refuse', n, net('a')['asks'][0]['id']); time.sleep(2.5); result('tickets: a no is a no', not asks() and net('b')['state'] == 'joining')
    elo('b', 'leave', n); elo('a', 'reinvite', n); ticket('use', pin, text, s='b'); time.sleep(3); result('tickets: cancelled with the others', not asks() and not net('b')['heard'] and 'tickets' not in net('a')); elo('b', 'leave', n)
    # Bob is a manager now, and his router lets nobody in: the reply code
    text = ticket('new', n, 60, 0); elo('b', 'paste', text); until(asks, 10); elo('a', 'admit', n, net('a')['asks'][0]['id']); meet('abc', 25); until(lambda: pr('a', 'Bob').get('manager'), 10); elo('a', 'manager', n, pr('a', 'Bob')['id'], '1'); until(lambda: net('b').get('post') == 1, 10)
    result('tickets: only who may invite makes one', ticket('new', n, 60, 0, s='c') in ('err not_owner', 'err command') and ticket('new', 'ffffffff', 60, 0) == 'err unknown'); elo('a', 'kick', n, pr('a', 'Cid')['id']); until(lambda: net('c')['state'] == 'out', 8); elo('c', 'leave', n)
    elo('a', 'pause', n, '1'); result('tickets: not of a network that is off', ticket('new', n, 60, 0) == 'err paused'); elo('a', 'pause', n, '0'); meet('ab', 20); elo('a', 'create', 'Outra'); m = net('a', 1)['id']; elo('c', 'paste', ticket('new', m, 60, 0)); until(lambda: asks(1), 10); elo('a', 'admit', m, net('a', 1)['asks'][0]['id']); meet('ac', 20)
    elo('a', 'leave', m); elo('c', 'quit'); time.sleep(.6); start('c', name='Cid', elod=old); ready('c'); elo('c', 'paste', ticket('new', n, 60, 0, s='b')); # another key and port: the routers never saw it
    time.sleep(4); quiet = not net('b')['asks']; r = elo('b', 'paste', net('c')['code'], ok=False).strip(); result('tickets: of a manager, and with the reply code', quiet and r == 'ok' and [x['name'] for x in net('b')['asks']] == ['Cid'], f'{quiet} {r}')
def part_organic():
    # a network that belongs to nobody: Ana begins it, lets Bob in, and Bob lets Cid in, who only connects with who he allows
    topo({}, {}, {'pcfw': 1}); ticket = lambda *x, s='a': elo(s, 'ticket', *map(str, x), ok=False).strip(); org = lambda s, *x: elo(s, 'organic', *map(str, x), ok=False).strip()
    for s, x in (('a', 'Ana'), ('b', 'Bob'), ('c', 'Cid')): start(s, name=x)
    for s in 'abc': ready(s)
    lets_in('a'); lets_in('b'); people = lambda s: {x['name']: x for x in net(s)['organic']['people']}; ids = lambda s, x: people(s)[x]['id']; asks = lambda s: [x['name'] for x in net(s)['asks']]
    r = org('a', 'new', 'Praia'); n = net('a')['id']; result('organic: begun, and nobody owns it', r == 'ok' and not net('a')['mine'] and net('a')['mute'] and net('a')['organic'] == {'some': False, 'people': []} and net('a')['access']['everybody'] is False, f'{r} {net("a")}')
    text = ticket('new', n, 60, 0); r = [text.startswith('enlace-b'), org('b', 'join', 0, '-', text[:-3]), org('b', 'join', 2, '-', text), ticket('use', '1234', text, s='b'), elo('b', 'paste', text, ok=False).strip(), elo('b', 'paste', 'enlace-' + text[7:], ok=False).strip()]
    result('organic: the text is only for this', r == [True, 'err text', 'err command', 'err text', 'err code', 'err code'] and not st('b')['nets'], f'{len(text)} letters {r}')
    r = org('b', 'join', 0, '-', text); r = r == 'ok' and until(lambda: asks('a') == ['Bob'], 12); elo('a', 'admit', n, net('a')['asks'][0]['id']); t = until(lambda: net('b')['state'] == 'member' and pr('b', 'Ana')['up'] and pr('a', 'Bob')['up'], 25)
    result('organic: Ana lets Bob in', isinstance(r, float) and t is not None and net('b')['name'] == 'Praia' and people('b')['Ana']['by'] == '' and people('a')['Bob']['by'] == 'Ana', f'{r}s, {t}s')
    text, pin = ticket('new', n, 60, 2, s='b').split(); r = [org('c', 'join', 1, '-', text), org('c', 'join', 1, f'{(int(pin) + 1) % 10000:04d}', text)]; r += [until(lambda: net('c').get('pin') == 'wrong', 10) is not None, ticket('pin', n, pin, s='c')]
    result('organic: Bob, who is no owner, invites too, with a PIN', r == ['err pin', 'ok', True, 'ok'] and until(lambda: asks('b') == ['Cid'], 12) is not None and not asks('a'), f'{r}')
    elo('b', 'admit', n, net('b')['asks'][0]['id']); t = until(lambda: net('c')['state'] == 'member' and pr('c', 'Bob')['up'] and 'Cid' in people('a'), 25); time.sleep(9); has = lambda s, x: x in [q['name'] for q in st(s)['peers']]
    keys = lambda s: [l for l in open(f'{T}/{s}.state', errors='replace').read().split('\n') if l.startswith('card ')] # whose addresses this PC has
    result('organic: Cid only connects with who he allows', t is not None and people('c')['Ana'].get('far') and not has('c', 'Ana') and people('a')['Cid']['by'] == 'Bob' and people('a')['Cid'].get('dark') and not pr('a', 'Cid')['up'], f'{t}s {people("a")} {people("c")}')
    result('organic: and nobody tells Ana his address, or him hers', len(keys('a')) == 1 and len(keys('c')) == 1 and len(keys('b')) == 2, f'{len(keys("a"))} {len(keys("b"))} {len(keys("c"))} {[q for q in st("a")["peers"] if q["name"] == "Cid"]}')
    elo('b', 'domain', 'set', 'bob.example.org'); elo('a', 'domain', 'set', 'ana.example.org'); elo('c', 'domain', 'set', 'cid.example.org')
    r = org('c', 'let', n, ids('c', 'Ana'), 1); t = until(lambda: has('c', 'Ana') and pr('c', 'Ana')['up'] and pr('a', 'Cid')['up'], 30); result('organic: until he allows her', r == 'ok' and t is not None and ping_to('a', 'c') == 2, f'{t}s')
    says = lambda s: {q['name']: q.get('domain') for q in st(s)['peers']}; r = until(lambda: says('a') == {'Bob': 'bob.example.org', 'Cid': 'cid.example.org'} and says('b') == {'Ana': 'ana.example.org', 'Cid': 'cid.example.org'}, 8); time.sleep(3); result('organic: a name goes to who the person let in or allowed, and to nobody else', r is not None and says('c') == {'Bob': 'bob.example.org', 'Ana': None}, f'{r}s {says("c")}')
    r = [elo('a', x, n, *y, ok=False).strip() for x, y in (('kick', (ids('a', 'Bob'),)), ('rename', ('Rua',)), ('confirm', (ids('a', 'Bob'),)))]; result('organic: Ana cannot take anybody out', r == ['err organic'] * 3 and net('b')['state'] == 'member', f'{r}')
    elo('b', 'quit'); time.sleep(.8); start('b', keep=True); ready('b'); t = until(lambda: pr('b', 'Ana')['up'] and pr('b', 'Cid')['up'], 25); result('organic: after a restart it is all there', t is not None and set(people('b')) == {'Ana', 'Cid'}, f'{t}s')
    f = open(f'{T}/b.state').read(); result('organic: and Elo does not see it', '\nnet ' not in f and '\norganic ' in f and f.count('\nbranch ') == 3)
    # who began it leaves while Bob is away, and comes back by Cid
    r = elo('a', 'leave', n, ok=False).strip(); t = until(lambda: not st('a')['nets'], 6); q = until(lambda: 'Ana' not in people('b') and 'Ana' not in people('c'), 8); result('organic: Ana leaves, and it goes on', r == 'ok' and None not in (t, q) and pr('b', 'Cid')['up'], f'{t}s {q}s')
    text = ticket('new', n, 60, 0, s='b'); org('a', 'join', 0, '-', text); until(lambda: asks('b') == ['Ana'], 12); elo('b', 'admit', n, net('b')['asks'][0]['id']); t = until(lambda: st('a')['nets'] and net('a')['state'] == 'member' and pr('a', 'Bob')['up'], 25); v = until(lambda: people('c').get('Ana', {}).get('by') == 'Bob', 8); result('organic: and comes back by Bob', t is not None and set(people('a')) == {'Bob', 'Cid'} and v is not None, f'{t}s {v}s {people("a")} {people("c")}')
    elo('c', 'leave', n); until(lambda: not st('c')['nets'], 6); r = elo('a', 'invite', n, st('c')['code'], ok=False).strip(); q = [r.startswith('enlace-b'), org('b', 'join', 0, '-', r), org('c', 'join', 0, '-', r)]
    result('organic: with the code of a friend, for nobody else', q == [True, 'err other_code', 'ok'] and until(lambda: asks('a') == ['Cid'], 12) is not None, f'{len(r)} letters {q}'); elo('a', 'refuse', n, net('a')['asks'][0]['id']); elo('c', 'leave', n)
    elo('b', 'quit'); time.sleep(3); r = elo('a', 'leave', n, ok=False).strip(); result('organic: leaving with nobody to hear it is asked again', r == 'err alone' and len(st('a')['nets']) == 1 and elo('a', 'leave', n, 'now', ok=False).strip() == 'ok' and not st('a')['nets'], r)
# the screen again, with a graphics card that is only pretended: see src/card.c
def with_card(part): os.environ['CARD_PRETEND'] = os.path.abspath(f'{HERE}/../build/pretend/enlace-card'); part()
def part_card(): with_card(part_screen)
def part_card_groups(): with_card(part_groups)
def part_card_remote(): with_card(part_remote)
def tor_net(d=None): # a network of Tor of our own on the Internet of the lab: three that agree on it, and five more
    d = d or f'{T}/tor'; os.makedirs(d); every = 'TestingTorNetwork 1\nTestingV3AuthInitialVotingInterval 10\nTestingV3AuthInitialVoteDelay 2\nTestingV3AuthInitialDistDelay 2\n'; none = '0123456789' * 4; auth = ''; n = 8
    for i in range(n): os.makedirs(f'{d}/{i}/keys', 0o700); os.chmod(f'{d}/{i}', 0o700); ns('inet', f'ip addr replace 9.9.9.{11 + i}/32 dev lo')
    for i in range(3):
        sh(f'cd {d}/{i}/keys && echo x | tor-gencert --create-identity-key -m 12 --passphrase-fd 0 -i authority_identity_key -s authority_signing_key -c authority_certificate -a 9.9.9.{11 + i}:7000 2>/dev/null')
        open(f'{d}/one', 'w').write(f'{every}DirAuthority a orport=1 v3ident={none} 9.9.9.9:1 {none}\nDataDirectory {d}/{i}\nORPort 5000\nNickname lab{i}\n')
        mine = sh(f'tor --list-fingerprint -f {d}/one 2>/dev/null').strip().split('\n')[-1].split(' ', 1)[1]; v3 = open(f'{d}/{i}/keys/authority_certificate').read().split('fingerprint ')[1][:40]
        auth += f'DirAuthority lab{i} orport=5000 no-v2 v3ident={v3} 9.9.9.{11 + i}:7000 {mine}\n'
    open(f'{d}/conf', 'w').write(every + auth); os.environ['ENLACE_TOR_CONF'] = f'{d}/conf'
    all_ = []
    for i in range(n):
        ip = f'9.9.9.{11 + i}'; a = f'DirPort {ip}:7000\nAuthoritativeDirectory 1\nV3AuthoritativeDirectory 1\nTestingDirAuthVoteGuard *\nTestingDirAuthVoteHSDir *\nTestingMinExitFlagThreshold 0\n' if i < 3 else ''
        open(f'{d}/{i}/torrc', 'w').write(f'{every}{auth}DataDirectory {d}/{i}\nNickname lab{i}\nAddress {ip}\nORPort {ip}:5000\nSocksPort 0\nAssumeReachable 1\nExitRelay 0\nContactInfo none\n{a}'); all_.append(bg('inet', f'tor -f {d}/{i}/torrc', f'tor{i}.log'))
    # such a small one does not always get going: then another one
    if until(lambda: all('Bootstrapped 100%' in open(f'{T}/tor{i}.log').read() for i in range(n)), 60) is None and len(d) < 60: [p.kill() for p in all_]; tor_net(d + '+')
def tor_up(s, t=100): return until(lambda: st(s)['tor']['is'] == 'ready', t)
def tors(): return sum(len(sp.run(['pgrep', '-P', str(p.pid)], capture_output=True).stdout.split()) for p in procs if '.sock ' in p.args) # the ones of this run
def tor_told(): print(*(open(f'{T}/tor{i}.log').read()[-1500:] for i in range(4)), sep='\n---\n'); print(*(f'{s}: ' + open(f'{T}/{s}.log').read()[-2500:] for s in 'ab'), sep='\n')
def spy(): bg('inet', f"tcpdump -Z root -lnni any 'host {WAN['a']} and host {WAN['b']}'", 'spy.log'); time.sleep(1)
def spied(): return [l for l in open(f'{T}/spy.log') if WAN['a'] in l and WAN['b'] in l]
def inside(text): # the bytes of an invitation
    import base64; x = text.split()[0].split('-', 1)[1].upper(); return base64.b32decode(x + '=' * (-len(x) % 8))
def part_tor_invite():
    # nobody tells where it is before the yes of Ana, and no router lets anything in
    topo({}, {'pcfw': 1}); tor_net(); start('a', name='Ana'); start('b', name='Bob'); ready('a'); ready('b'); spy(); elo('a', 'create', 'Casa'); n = net('a')['id']; ticket = lambda how, *x: elo('a', 'ticket', 'new', n, '60', str(how), ok=False).strip()
    where = lambda b, s: bytes(map(int, WAN[s].split('.'))) in b or bytes([192, 168, 1, 10]) in b
    off = st('a')['tor']; t = ticket(16); plain = ticket(0); result('tor: the invitation has no address of this PC', off['have'] and off['is'] == 'off' and re.match('enlace-b[u-x]', t) and not where(inside(t), 'a') and where(inside(plain), 'a'), f'{t[:24]} {len(t)} {off}')
    k = next(k['id'] for k in net('a')['tickets'] if k.get('tor')); result('tor: and says so', elo('a', 'ticket', 'text', n, k).strip() == t and 'enlace-' in t)
    w = tor_up('a'); result('tor: it opens for the invitation', w is not None, f'{w}s')
    if w is None: return tor_told()
    elo('b', 'paste', t); w = until(lambda: [a for a in net('a')['asks'] if a['name'] == 'Bob'], 60); h = until(lambda: net('b').get('heard'), 10)
    result('tor: the request arrives by itself', w is not None and h is not None and net('b').get('tor'), f'{w}s {net("a")["asks"]}'); time.sleep(3)
    result('tor: until the yes neither PC knows where the other is', not spied() and WAN['a'] not in open(f'{T}/b.log').read() + elo('b', 'status').replace(WAN['b'], '') and WAN['b'] not in open(f'{T}/a.log').read() and not pr('b', 'Ana')['up'], str(spied()[:2]))
    if w is None: return tor_told()
    elo('a', 'admit', n, net('a')['asks'][0]['id']); r = wait_up(40); result('tor: after it they connect, and not over Tor', bool(r) and ping_to('b', 'a') == 2 and net('b')['state'] == 'member' and bool(spied()), f'{r and round(r[0], 1)}s {r and r[1]["via"]} {net("b")["state"]} {len(spied())}')
    if not r: return tor_told()
    w = until(lambda: st('a')['tor']['is'] == st('b')['tor']['is'] == 'off' and tors() == 0, 40); result('tor: then it ends in both', w is not None, f'{w}s {tors()}')
def part_tor_more():
    # a PIN, a network that belongs to nobody, and one that was cancelled
    topo({}, {'pcfw': 1}); tor_net(); start('a', name='Ana'); start('b', name='Bob'); ready('a'); ready('b'); elo('a', 'create', 'Casa'); n = net('a')['id']
    t, pin = elo('a', 'ticket', 'new', n, '60', '18').split(); gone = elo('a', 'ticket', 'new', n, '60', '17').strip(); tor_up('a')
    err = lambda s, *x: elo(s, *x, ok=False).strip(); r = err("b", "paste", t); elo("b", "ticket", "use", '%04d' % ((int(pin) + 1) % 10000), t); w = until(lambda: net('b').get('pin') == 'wrong', 60); result('tor: a wrong PIN is told, and shown to nobody', r != 'ok' and w is not None and not net('a')['asks'], f'{r} {w}s')
    elo('b', 'ticket', 'pin', n, pin); w = until(lambda: net('a')['asks'], 40); result('tor: and the right one gets there', w is not None, f'{w}s')
    elo('b', 'leave', n); elo('a', 'ticket', 'end', n, next(k['id'] for k in net('a')['tickets'] if k['many'])); elo('b', 'paste', gone); time.sleep(25); result('tor: a cancelled invitation leads nowhere', not [a for a in net('a')['asks'] if a.get('tor')] and not net('b').get('heard')); elo('b', 'leave', n)
    elo('a', 'organic', 'new', 'Praça'); o = next(x['id'] for x in st('a')['nets'] if x['name'] == 'Praça'); t = elo('a', 'ticket', 'new', o, '60', '16').strip(); elo('b', 'organic', 'join', '0', '-', t)
    ask = lambda: next(x for x in st('a')['nets'] if x['id'] == o)['asks']; w = until(ask, 60); w is not None and elo('a', 'admit', o, ask()[0]['id']); r = wait_up(40); result('tor: a network that belongs to nobody too', w is not None and bool(r), f'{w}s {r and round(r[0], 1)}s')
def part_tor_back():
    # the address of both changed while they were off, no port is open, and there is no friend of both
    topo({}, {'pcfw': 1}); tor_net(); start('a', name='Ana'); start('b', name='Bob'); pair(); result('connected', bool(wait_up(20))); told = lambda s, n: pr(s, n).get('tor')
    r = elo('a', 'tor', 'on', ok=False).strip(); time.sleep(3); one = told('b', 'Ana'), told('a', 'Bob'); elo('b', 'tor', 'on'); w = until(lambda: told('a', 'Bob') and told('b', 'Ana'), 8); result('tor: each friend hears that it is on', r == 'ok' and one == (True, None) and w is not None and st('a')['tor']['is'] == 'off', f'{one} {w}s')
    for s in 'ab': elo(s, 'quit')
    time.sleep(.6); moves('a', '198.51.99.7'); moves('b', '198.51.98.7')
    for s in 'ab': start(s, keep=True)
    r = wait_up(110); result('tor: they find each other there, and connect without it', bool(r) and ping_to('b', 'a') == 2, f'{r and round(r[0], 1)}s {r and r[1]["via"]} {st("a")["tor"]}')
    if not r: return tor_told()
    w = until(lambda: st('a')['tor']['is'] == st('b')['tor']['is'] == 'off', 40); result('tor: and then it ends', w is not None, f'{w}s')
    elo('a', 'tor', 'off'); w = until(lambda: not told('b', 'Ana') and 'onion_kin' not in open(f'{T}/b.state').read(), 8); result('tor: turned off, the friend does not look there', w is not None, f'{w}s')
def part_tor_bad():
    # no tor, a tor that dies, who gets to the place and says anything, and a friend with an Enlace that knows nothing of it
    topo({}, {'pcfw': 1}); os.environ['ENLACE_TOR'] = '/nowhere'; start('b', name='Bob'); del os.environ['ENLACE_TOR']; tor_net(); start('a', name='Ana'); pair(); result('connected', bool(wait_up(20)))
    n = net('a')['id']; t = elo('a', 'ticket', 'new', n, '60', '17').strip(); said = lambda *x: elo('b', *x, ok=False).strip()
    r = said('tor', 'on'), said('ticket', 'new', net('b')['id'], '60', '16'), said('paste', t); result('tor: without it nothing is offered', r[0] == r[2] == 'err tor' and r[1].startswith('err') and st('b')['tor'] == {'on': False, 'have': False, 'is': 'off', 'pct': 0}, str(r))
    w = tor_up('a'); place = f'{T}/a.state.tor/in'; mode = os.stat(os.path.dirname(place)).st_mode & 0o777; result('tor: its folder is only of the service', w is not None and mode == 0o700, oct(mode))
    def knock_(*b):
        s = socket.socket(socket.AF_UNIX); s.settimeout(3); s.connect(place)
        try:
            for x in b: s.sendall(x); time.sleep(.05)
            return s.recv(2000)
        except (ConnectionError, TimeoutError) as e: return type(e).__name__
        finally: s.close()
    head = lambda k, n: (n + 8).to_bytes(2) + bytes.fromhex('e21ace20') + bytes([k, 0, 0, 0])
    bad = [knock_(*x) for x in ((b'GET / HTTP/1.1\r\n\r\n',), (b'\xff\xff' + b'x' * 3000,), (head(3, 100) + os.urandom(100),), (head(4, 100) + os.urandom(100),), (head(5, 100) + os.urandom(100),), (head(6, 100) + os.urandom(100),), (head(6, 100), os.urandom(50), os.urandom(50)))]
    result('tor: who says anything else is sent away', set(bad) <= {b'', 'ConnectionResetError', 'BrokenPipeError'} and st('a')['tor']['is'] == 'ready' and not net('a')['asks'], str(bad))
    held = [socket.socket(socket.AF_UNIX) for _ in range(30)]; [s.connect(place) for s in held[:8]]; time.sleep(.5); more = knock_(b''); result('tor: a crowd does not take all the places', more in (b'', 'ConnectionResetError', 'BrokenPipeError') and pr('a', 'Bob')['up'], str(more)); [s.close() for s in held]
    pid = lambda: sp.run(['pgrep', '-P', str(next(p.pid for p in procs if 'a.sock ' in p.args))], capture_output=True, text=True).stdout.split(); one = pid(); sh('kill -9 ' + one[0]); w = until(lambda: st('a')['tor']['is'] == 'ready' and pid() not in ([], one), 60); result('tor: one that died is started again', w is not None and pr('a', 'Bob')['up'], f'{w}s {one} {pid()}')
    two = pid(); hit('a', 9); w = until(lambda: not os.path.exists(f'/proc/{two[0]}') or open(f'/proc/{two[0]}/stat').read().split()[2] == 'Z', 5); result('tor: and it does not stay without its service', w is not None, f'{w}s')
ultra_err = lambda s, *x: elo(s, *x, ok=False).strip()
def ultra_is(s, v): return until(lambda: (lambda t: t.startswith('{') and json.loads(t)['ultra']['on'] == v)(elo(s, 'status', ok=False)), 10)
def ultra_out(): # what left the two that is not for a relay of Tor
    bad = set()
    for s in 'ab':
        for l in open(f'{T}/spy{s}.log'):
            x = re.search(r'IP6? (\S+) > (\S+?):', l)
            if x and 'ICMP6' not in l and not re.search(r'9\.9\.9\.1[1-8]\.(5000|7000)\b', x.group(0)): bad.add(re.sub(r'\d+:\d+:\S+ ', '', l)[:110])
    return sorted(bad)
def ultra_up(): return pr('a', 'Lobo')['up'] and pr('b', 'Raposa')['up']
def ultra_ping(b, n=1): return ns('pa', f'ping -c{n} -i.3 -W3 {b}', ok=False).count('bytes from')
def ultra_two(): # two that only talk inside Tor. The names of the common profile are Ana and Bob
    topo({}, {'pcfw': 1}); tor_net(); start('a', name='Ana'); start('b', name='Bob'); pair(); wait_up(20); old = st('a'); ultra_err('a', 'ultra', 'on', 'Raposa'); ultra_is('a', True); ultra_err('b', 'ultra', 'on', 'Lobo'); ultra_is('b', True); return old
def ultra_join():
    time.sleep(1); [bg('p' + s, 'tcpdump -Z root -lnni eth0 ip or ip6', f'spy{s}.log') for s in 'ab']; time.sleep(1); elo('a', 'create', 'Toca'); n = net('a')['id']; ready('a'); t = ultra_err('a', 'ticket', 'new', n, '60', '0'); tor_up('a'); elo('b', 'paste', t)
    w = until(lambda: net('a')['asks'], 90); w is not None and elo('a', 'admit', n, net('a')['asks'][0]['id']); u = until(ultra_up, 100) if w is not None else None
    result('ultra: the request arrives, and they connect inside Tor', u is not None and pr('a', 'Lobo')['via'] == pr('b', 'Raposa')['via'] == 'Tor', f'{w}s {u}s'); return tor_told() if u is None else t
def part_ultra():
    # the mode where nothing leaves but to Tor: another profile, and friends that are only reached inside
    import glob; old = ultra_two(); err = ultra_err; new = st('a'); err('a', 'ultra', 'off'); ultra_is('a', False); ready('a'); plain = elo('a', 'ticket', 'new', net('a')['id'], '60', '0').strip(); r = err('b', 'ultra', 'on'); err('a', 'ultra', 'on'); ultra_is('a', True)
    result('ultra: another profile', st('a')['name'] == new['name'] == 'Raposa' and new['ip'] == st('a')['ip'] != old['ip'] and not new['nets'] and not new['peers'] and not new['allow'] and new['on'] and not new['photo'] and r == 'ok')
    r = [err('a', *x.split()) for x in ('lan 1', 'meet 1', 'relay 1', 'router 1', 'domain set ana.example', 'forward add 2000 1.1.1.1:2000 all', 'passage open', 'history on', 'tor on', 'voice call x', 'share x', 'control x', 'plugins x', 'invite x y')]; result('ultra: what would leave another way is off', set(r) == {'err ultra'} and err('a', 'lan', '0') == 'ok', str(r))
    t = ultra_join()
    if not t: return
    b = st('b')['ip']; time.sleep(3); got = ultra_ping(b, 5); elo('a', 'say', pr('a', 'Lobo')['id'], 'oi'); w = until(lambda: pr('b', 'Raposa')['unread'] == 1, 15); result('ultra: and talk', got >= 4 and w is not None, f'{got} {w}')
    p = pr('a', 'Lobo'); result('ultra: no call and no screen there, and nothing stays written', p['chat'] and not p['voice'] and not p['screen'] and not p['remote'] and not glob.glob(f'{T}/a.state.ultra.chats*'), str({k: p[k] for k in ('voice', 'screen', 'remote')}))
    if not os.environ.get('USER_NET'): ultra_kernel(b)
    sp.run(['ip', 'netns', 'exec', 'pa', 'ip', 'addr', 'add', '192.168.1.77/24', 'dev', 'eth0']); time.sleep(5); w = until(lambda: ultra_up() and ultra_ping(b), 60); result('ultra: the network of the PC changes, and nothing but Tor was spoken to', w is not None and not ultra_out(), f'{w}s {ultra_out()[:5]}')
    r = err('a', 'paste', plain); err('a', 'ultra', 'off'); err('b', 'ultra', 'off'); w = ultra_is('a', False); ultra_is('b', False); u = wait_up(25); now = st('a'); result('ultra: turned off, the profile of before is back, as it was', w is not None and bool(u) and all(now[k] == old[k] for k in ('name', 'ip', 'lan', 'meet')) and net('a')['name'] == old['nets'][0]['name'], f'{u and round(u[0], 1)}s')
    result('ultra: its invitations are of Tor, and only for there', re.match('enlace-b[yz23]', t) and bytes([192, 168, 1, 10]) not in inside(t) and (err('b', 'paste', t), r) == ('err ultra_only', 'err ultra_plain'), f'{t[:20]} {r}')
    err('a', 'ultra', 'on'); ultra_is('a', True); mode = {f: oct(os.stat(f).st_mode & 0o777) for f in glob.glob(f'{T}/a.state.*') if os.path.isfile(f)}; result('ultra: and the other one waits for the next time', net('a')['name'] == 'Toca' and st('a')['name'] == 'Raposa' and set(mode.values()) == {'0o600'}, str(mode))
def part_ultra_falls():
    # Tor stops, dies, and the service does: nothing goes another way, and then it goes on
    ultra_two()
    if not ultra_join(): return
    b = st('b')['ip']; until(lambda: ultra_ping(b), 20); kids = [int(x) for s in 'ab' for x in sp.run(['pgrep', '-P', str(next(p.pid for p in procs if f'{s}.sock ' in p.args))], capture_output=True, text=True).stdout.split()]
    [os.kill(x, 19) for x in kids]; time.sleep(1); g = ultra_ping(b, 3); time.sleep(12); result('ultra: Tor stops, and nothing goes another way', g == 0 and not ultra_out(), f'{g} {len(kids)} {ultra_out()[:4]}'); [os.kill(x, 18) for x in kids]; w = until(lambda: ultra_ping(b), 90); result('ultra: and then it goes on', w is not None, f'{w}s')
    [os.kill(x, 9) for x in kids]; time.sleep(3); w = until(lambda: ultra_up() and ultra_ping(b), 110); result('ultra: Tor dies in both, and they find each other again', w is not None, f'{w}s')
    hit('a', 9); start('a', keep=True); w = until(lambda: pr('a', 'Lobo')['up'] and ultra_ping(b), 110); result('ultra: a service that starts again is still there', w is not None and st('a')['name'] == 'Raposa', f'{w}s'); result('ultra: in all of it nothing left but to Tor', not ultra_out(), f'{ultra_out()[:5]}')
def part_ultra_three():
    # an organic network in there: Bob lets Cid in, with a PIN, and Ana and Cid find each other by themselves
    topo({'pcfw': 1}, {'pcfw': 1}, {'pcfw': 1}); tor_net(); who = {'a': 'Raposa', 'b': 'Lobo', 'c': 'Gato'}
    for s in 'abc': start(s, name='x'); ready(s); ultra_err(s, 'ultra', 'on', who[s]); ultra_is(s, True)
    up_ = lambda s, n: any(p['name'] == n and p['up'] for p in st(s)['peers']); ready('a'); ready('b'); ultra_err('a', 'organic', 'new', 'Praia'); n = net('a')['id']; t = ultra_err('a', 'ticket', 'new', n, '60', '0')
    r = ultra_err('b', 'organic', 'join', '0', '-', t); w = until(lambda: net('a')['asks'], 90); w is not None and elo('a', 'admit', n, net('a')['asks'][0]['id']); w = until(lambda: up_('a', 'Lobo') and up_('b', 'Raposa') and net('b')['state'] == 'member', 90); result('ultra: a network that belongs to nobody', t.startswith('enlace-bz') and w is not None, f'{t[:12]} {r} {w}s')
    if w is None: return tor_told()
    t, pin = ultra_err('b', 'ticket', 'new', n, '60', '2').split(); r = ultra_err('c', 'organic', 'join', '0', pin, t); w = until(lambda: net('b')['asks'], 90); w is not None and elo('b', 'admit', n, net('b')['asks'][0]['id']); w = until(lambda: up_('b', 'Gato') and up_('c', 'Lobo'), 90); u = until(lambda: up_('a', 'Gato') and up_('c', 'Raposa'), 90)
    result('ultra: three of them, each connected with the others', t.startswith('enlace-b3') and w is not None and u is not None and ping_to('a', 'c') == 2, f'{r} {w}s {u}s {[(s, [(p["name"], p["up"], p["via"]) for p in st(s)["peers"]]) for s in "abc"]}')
def part_ultra_window():
    topo({}, {}); os.environ['ENLACE_TOR'] = '/bin/true'; start('a', name='Ana'); ready('a'); elo('a', 'create', 'Casa')
    r = sp.run(['ip', 'netns', 'exec', 'pa', f'{os.path.dirname(ELOD)}/t_ultra', f'{T}/a.sock'], env={**os.environ, 'QT_QPA_PLATFORM': SCREEN, 'LANG': 'en_US.UTF-8', 'ASAN_OPTIONS': 'detect_leaks=0'}, text=True, capture_output=True)
    print(r.stdout + r.stderr[-4000:], end=''); result('ultra: the window ends well', r.returncode == 0)
def part_ultra_cli(): # the same in enlace-cli
    from term import Term
    topo({}, {}); os.environ['ENLACE_TOR'] = '/bin/true'; start('a', name='Ana'); ready('a'); elo('a', 'create', 'Casa'); plain = elo('a', 'ticket', 'new', net('a')['id'], '60', '0').strip(); prog = os.path.join(HERE, '../data/enlace-cli'); env = {'ELOD': f'{ELOD} --sock {T}/a.sock', 'LC_ALL': 'en_US.UTF-8'}
    cli = lambda *x: (lambda r: r.stdout.strip() if not r.returncode else f'ERROR {r.stdout}{r.stderr}')(sp.run(['ip', 'netns', 'exec', 'pa', prog, *x], env={**os.environ, **env}, text=True, capture_output=True, stdin=sp.DEVNULL))
    r = cli('ultra'), cli('ultra', 'on'), cli('ultra', 'on', 'Raposa', 'Azul'); result('ultra, cli: on, and with a name', r[0] == 'Off' and r[1].startswith('ERROR') and r[2].startswith('On: Raposa Azul') and st('a')['ultra']['on'], str(r)[-300:])
    cli('new', 'Toca'); time.sleep(.5); t = cli('invite', 'Toca', 'pin').split(); r = cli('join', plain), cli('update'), cli('domain', 'ana.example'), cli('forward', 'add', 'tcp/1234', 'all', 'home'), cli('status'); result('ultra, cli: its invitation, and what is off says why', len(t) == 2 and t[0].startswith('enlace-b2') and 'common networks' in r[0] and 'ultra off' in r[1] and 'Ultra private' in r[2] and 'Ultra private' in r[4] and 'Toca' in r[4], str(r))
    x = Term(['ip', 'netns', 'exec', 'pa', prog], env, rows=40); x.see('Ultra private'); one = x.screen(); x.go('This PC'); x.see('Leave Ultra private'); two = x.screen(); x.go('Leave Ultra private'); x.see('Go back to the common'); x.key('y'); w = until(lambda: elo('a', 'status', ok=False).startswith('{') and not st('a')['ultra']['on'], 8)
    result('ultra, cli: the menus have only what goes with it, and the way out', 'Forward ports' not in one and 'Help friends' not in one and 'domain' not in two.lower() and 'new version' not in two and w is not None and net('a')['name'] == 'Casa', one + two)
    x.see('Ultra private: another profile'); x.go('Ultra private: another'); x.see('Everything goes inside Tor'); x.key('y'); w = until(lambda: elo('a', 'status', ok=False).startswith('{') and st('a')['ultra']['on'], 8); result('ultra, cli: and the way in, where the name is known', w is not None and st('a')['name'] == 'Raposa Azul', x.screen()); x.end()
    r = cli('ultra', 'off'), cli('join', t[0], t[1]); result('ultra, cli: off, and its invitation is not for here', r[0] == 'Off' and 'Turn that on first' in r[1], str(r))
def ultra_kernel(b): # the firewall, when somebody tries to learn where this PC is, or a program of it says so
    mine = '172.20.7.7'; inn = lambda s, *c: [ns(s, x, ok=False) for x in c]; rules = inn('pa', f'ip addr add {mine}/32 dev eth0', 'nft list table inet enlace')[1]; result('ultra: the lock is in the firewall', all(x in rules for x in ('ultra_out', 'ultra_in', 'ultra_on')))
    a = st('a')['ip']; inn('pb', f'ip route add {mine}/32 dev enlace0', f'ip neigh replace {mine} lladdr {pr("b", "Raposa")["mac"]} dev enlace0 nud permanent'); g = ns('pb', f'ping -c3 -W3 {mine}', ok=False).count('bytes from')
    bg('pb', 'tcpdump -Z root -lnni enlace0', 'in.log'); time.sleep(1); inn('pa', f'ping -c2 -W1 -I {mine} {b}', 'ping -c2 -W1 -b 10.77.255.255', f'ping -c1 -W3 {b}'); time.sleep(2); seen = open(f'{T}/in.log').read()
    result('ultra: a friend does not learn which addresses this PC has', g == 0 and mine not in seen and '10.77.255.255' not in seen and a in seen, f'{g} {seen[-300:]}')
    if not sh('command -v wg', ok=False): return result('ultra: wg is here to try', False)
    port, pub = st('a')['port'], pr('a', 'Lobo')['key']; import base64; k = base64.b64encode(bytes.fromhex(pub)).decode(); was = ns('pa', f'wg show enlacewg0 endpoints').split()[-1]
    ns('pa', f'wg set enlacewg0 peer {k} endpoint {WAN["b"]}:4444'); ns('pa', f'ping -c3 -W1 {b}', ok=False); ns('pa', f'wg set enlacewg0 peer {k} endpoint {was}'); w = until(lambda: ns('pa', f'ping -c1 -W3 {b}', ok=False).count('bytes from'), 30)
    result('ultra: WireGuard itself does not get out', WAN['b'] + '.4444' not in open(f'{T}/spya.log').read() and w is not None, f'{w}')
def part_who():
    # Bob sends to Ana with the address of Cid, who is a friend of hers too: nobody speaks for another one
    three(); join('b'); join('c'); meet('abc', 25); a, b, c = (st(s) for s in 'abc'); elo('a', 'allow', 'udp/8000')
    hear = """import socket, sys
s = socket.socket(int(sys.argv[2]), socket.SOCK_DGRAM); s.bind((sys.argv[1], 8000)); s.settimeout(6)
while 1: d, a = s.recvfrom(99); print(d.decode(), a[0], flush=True)"""
    open(f'{T}/hear.py', 'w').write(hear); say_ = lambda s, text, src, dst, v=2: ns('p' + s, f"""python3 -c "import socket
s=socket.socket({v}, socket.SOCK_DGRAM); s.setsockopt(0, 19, 1) if {v} == 2 else s.setsockopt(41, 75, 1); s.bind(('{src}', 0)); [s.sendto(b'{text}', ('{dst}', 8000)) for _ in range(3)]" """)
    ns('pb', 'nft delete table ip enlace4', ok=False) # that one gives the packets of a game the right address
    for v, k in ((2, 'ip'), (10, 'ip6')):
        if not (a[k] and b[k] and c[k]): continue
        bg('pa', f'python3 {T}/hear.py {a[k]} {v}', f'hear{v}.log'); time.sleep(.5); say_('b', 'bob', b[k], a[k], v); say_('b', 'fake', c[k], a[k], v); say_('c', 'cid', c[k], a[k], v); time.sleep(.5)
        got = open(f'{T}/hear{v}.log').read().split('\n'); result(f'who: nobody speaks with the address of another friend, {k}', f'bob {b[k]}' in got and f'cid {c[k]}' in got and not any(x.startswith('fake') for x in got), str(got))
    # and a PC of the home of Ana, that has no tunnel, is not one of them either
    ns('pb', f'ip addr add 192.168.1.77/32 dev enlace0'); bg('pa', f'python3 {T}/hear.py 0.0.0.0 2', 'hear.log'); time.sleep(.5); say_('b', 'home', '192.168.1.77', a['ip']); time.sleep(.5); result('who: nor with one of her home', 'home' not in open(f'{T}/hear.log').read())
def with_elo(A, B, before=lambda: None):
    # the official Elo on the same two PCs, in another network of its own: BESIDE=its elod. At Ana it was there first, at Bob it comes after
    global E, est, eup, up_, first, user
    old = os.environ.get('BESIDE') or ''; user = bool(os.environ.get('USER_NET'))
    if not old: result('beside: needs an Elo in BESIDE, nothing tested here', True); return None
    topo(A, B); old += '-user' if user else ''; before()
    for s in 'ab': nft('p' + s, 'table inet pcfw {\n chain i { type filter hook input priority 10; ct state established,related accept; iifname { "lo", "enlace0", "enlacewg0", "elo0", "elowg0" } accept; icmp type echo-request accept; meta l4proto ipv6-icmp accept; ct state invalid drop; reject\n }\n}')
    def E(s, *x, ok=True):
        r = sp.run(['ip', 'netns', 'exec', 'p' + s, old, '--sock', f'{T}/elo-{s}.sock', *x], text=True, capture_output=True)
        if ok and r.returncode: raise SystemExit(f'the other one: {x} {r.stdout}{r.stderr}')
        return r.stdout.strip()
    est = lambda s: json.loads(E(s, 'status', ok=False) or '{"ready":false,"error":"none","peers":[]}'); eup = lambda s: [p['up'] for p in est(s)['peers']] == [True]; up_ = lambda s: [p['up'] for p in st(s)['peers']] == [True]
    def first(s): return bg('p' + s, f'{old} --stay --any-user -v --sock {T}/elo-{s}.sock --state {T}/elo-{s}.state --stun 9.9.9.1=3478,9.9.9.2=3478,2a00:9::1=3478', f'elo-{s}.log')
    first('a'); until(lambda: est('a')['ready'], 12); start('a', name='Ana'); start('b', name='Bob'); ready('a'); ready('b'); first('b'); result('beside: the two start, whoever was first', until(lambda: est('a')['ready'] and est('b')['ready'] and st('a')['ready'] and st('b')['ready'], 15) is not None, f"{est('b')['error']} {st('a')['error']}")
    elo('a', 'create', 'Casa'); join('b'); E('a', 'name', 'Ana'); E('b', 'name', 'Bob'); E('a', 'create', 'Elo'); n = est('a')['nets'][0]['id']; E('b', 'paste', E('a', 'invite', n, est('b')['code'])); E('a', 'paste', est('b')['nets'][0]['code']); E('a', 'admit', n, est('a')['nets'][0]['asks'][0]['id'])
    return until(lambda: all(up_(s) and eup(s) for s in 'ab'), 60)
def part_beside_ike():
    # both want what comes to UDP 500 over IPv6, where some providers let nothing else in: each gets its own
    if with_elo({'v6': 1, 'ike': 1}, {'v6': 1, 'ike': 1}) is None: return os.environ.get('BESIDE') and result('beside, UDP 500: both on', False)
    port = {s: (st(s)['port'], est(s)['port']) for s in 'ab'}
    for s in 'ab': nft('p' + s, f'table inet seen {{ counter e {{ }}\n counter o {{ }}\n chain c {{ type filter hook input priority -5; ip6 saddr {W6[s]}:ffff::1 udp dport {port[s][0]} counter name e\n ip6 saddr {W6[s]}:ffff::1 udp dport {port[s][1]} counter name o\n}}\n}}')
    def knock(s, first4): # who gets a packet that begins with this: (Enlace, Elo)
        was = got(s); ns('inet', f"""python3 -c "import socket; s=socket.socket(socket.AF_INET6,socket.SOCK_DGRAM); s.bind(('{W6[s]}:ffff::1',0)); s.sendto(bytes.fromhex('{first4}')+bytes(28),('{W6[s]}:1::10',500))" """); time.sleep(.3); return tuple(x - y for x, y in zip(got(s), was))
    got = lambda s: [int(re.search(r'packets (\d+)', ns('p' + s, f'nft list counter inet seen {c}')).group(1)) for c in 'eo']
    r = {s: [knock(s, 'e21ace20'), knock(s, '01000000')] for s in 'ab'}; result('beside, UDP 500: each gets its own, whoever was first', all(x == [(1, 0), (0, 1)] for x in r.values()), str(r))
    E('a', 'quit'), elo('b', 'quit'); time.sleep(1); r = [knock('a', 'e21ace20'), knock('a', '01000000'), knock('b', '01000000')]; result('beside, UDP 500: and alone it gets all', r == [(1, 0), (1, 0), (0, 1)], str(r))
def part_beside():
    w = with_elo({}, {}); ip, ipe = ({s: f(s)['ip'] for s in 'ab'} for f in (st, est)) if os.environ.get('BESIDE') else ({}, {}); ping = lambda s, d: ns('p' + s, f'ping -c2 -i.2 -W2 {d}', ok=False).count('bytes from') == 2
    if not ip: return
    result('beside: friends in both networks at once', w is not None and ping('a', ip['b']) and ping('b', ipe['a']) and ping('b', ip['a']) and ping('a', ipe['b']), f'{w}s {ip} {ipe}')
    result('beside: each with an address and a port of its own', all(ip[s].startswith('10.77.') and ipe[s].startswith('10.66.') and st(s)['port'] != est(s)['port'] for s in 'ab'))
    # what one of them lets in, the other one does not
    open(f'{T}/echo2.py', 'w').write(ECHO); bg('pa', f'python3 {T}/echo2.py 8000', 'echo.log'); time.sleep(.5); get = lambda a: ns('pb', f"""python3 -c "import socket
s=socket.socket(); s.settimeout(1)
try: s.connect(('{a}',8000)); s.send(b'x'); s.recv(9); print(1)
except Exception as e: print(0)\"""").strip() == '1'
    r = [get(ip['a']), get(ipe['a'])]; elo('a', 'allow', 'tcp/8000'); r += [get(ip['a']), get(ipe['a'])]; elo('a', 'deny', 'tcp/8000'); E('a', 'allow', 'tcp/8000'); r += [get(ip['a']), get(ipe['a'])]; result('beside: a port open in one is closed in the other', r == [False, False, True, False, False, True], str(r))
    if not user: # a game that asks "who is there?" hears the friends of both, once each
        game = """import socket, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setsockopt(1, 6, 1); s.settimeout(1.5); s.sendto(b'who', ('255.255.255.255', 27015)); got = []
try:
    while 1: got.append(s.recvfrom(99)[1][0])
except TimeoutError: print(' '.join(sorted(got)))"""
        serve = """import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setsockopt(1, 6, 1); s.bind(('', 27015))
while 1: d, a = s.recvfrom(99); print(a[0], flush=True); s.sendto(b'here', a)"""
        open(f'{T}/game.py', 'w').write(game); open(f'{T}/serve.py', 'w').write(serve); elo('b', 'allow', 'udp/27015'); E('b', 'allow', 'udp/27015'); bg('pb', f'python3 {T}/serve.py', 'serve.log'); time.sleep(.5); r = ns('pa', f'python3 {T}/game.py').split(); asked = sorted(open(f'{T}/serve.log').read().split())
        result('beside: a game finds the friends of both', r == sorted([ip['b'], ipe['b']]) and asked == sorted([ip['a'], ipe['a']]), f'{r} {asked}')
    E('a', 'quit'); time.sleep(1); result('beside: Elo closes, and Enlace goes on', ping('a', ip['b']) and up_('a') and 'elo0' not in ns('pa', 'ip -br link') and (user or 'table inet enlace' in ns('pa', 'nft list tables')))
    first('a'); w = until(lambda: eup('a') and eup('b'), 40); result('beside: and comes back', w is not None and ping('b', ipe['a']) and ping('b', ip['a']), f'{w}s')
    elo('b', 'quit'); time.sleep(1); result('beside: Enlace closes, and Elo goes on', ping('b', ipe['a']) and eup('b') and 'enlace0' not in ns('pb', 'ip -br link') and (user or 'table inet elo' in ns('pb', 'nft list tables')))
    start('b', keep=True); w = until(lambda: up_('a') and up_('b'), 40); result('beside: and comes back too', w is not None and ping('b', ipe['a']) and ping('b', ip['a']), f'{w}s')
    for s in 'ab': E(s, 'quit'), elo(s, 'quit')
    time.sleep(1); left = ''.join(ns('p' + s, 'ip -br link') + ns('p' + s, 'nft list tables') + ns('p' + s, 'ip rule') for s in 'ab'); result('beside: and nothing is left', not re.search('elo|enlace|4771|4772', left), left if re.search('elo|enlace|4771|4772', left) else '')
