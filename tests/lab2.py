# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""What friends can and cannot do once connected, and what happens when one
leaves, comes back, or changes network. One argument picks the part."""
import re, socket, sys
sys.argv = [sys.argv[0], sys.argv[1], *sys.argv[2:]]
from lab import *
part = ONLY[0]
SCREEN = f'offscreen:configfile={HERE}/screen.json' # the size of a real one, not 800 x 800
def udp_try(ip, port):
    return ns('pa', f'''python3 -c "import socket;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(1);s.sendto(b'x',('{ip}',{port}))
try: s.recv(9); print('open')
except Exception as e: print('shut')"''').strip()
def tcp_try(ip, port, opt=''):
    return ns('pa', f'''python3 -c "import socket;s=socket.socket();s.settimeout(1.5);
try: s.connect(('{ip}',{port})); print('open')
except Exception as e: print('shut')"''').strip()
def up(A={'pcfw': 1}, B={'pcfw': 1}, stun=None):
    topo(A, B); start('a', name='Ana'); start('b', name='Bob'); pair(); r = wait_up(15)
    if not r: raise SystemExit('no connection\n' + ''.join('--' + s + '\n' + chr(10).join(l for l in open(f'{T}/{s}.log').read().split(chr(10)) if 'saddr' not in l and '^' not in l) for s in 'ab') + json.dumps(st('a')['peers']) + json.dumps(st('b')['peers']))
    return st('a')['ip'], st('b')['ip']
def part_firewall():
    a, b = up()
    bg('pb', 'python3 -m http.server 8000', 'h.log'); time.sleep(.6)
    result('protected: port closed', tcp_try(b, 8000) == 'shut')
    elo('b', 'allow', 'tcp/8000'); result('allowed port opens', tcp_try(b, 8000) == 'open')
    elo('b', 'deny', 'tcp/8000'); result('denied again', tcp_try(b, 8000) == 'shut')
    # one rule for both protocols, taken apart and put together again
    open(f'{T}/echo.py', 'w').write("import socket,sys\ns=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(('',int(sys.argv[1])))\nwhile 1: s.sendto(b'y',s.recvfrom(99)[1])")
    bg('pb', f'python3 {T}/echo.py 8000', 'e.log'); time.sleep(.4)
    both = lambda: (tcp_try(b, 8000), udp_try(b, 8000)); have = lambda: st('b')['allow']
    result('both shut at first', both() == ('shut', 'shut'))
    elo('b', 'allow', 'both/8000'); result('one rule opens TCP and UDP', both() == ('open', 'open') and have() == ['both/8000'], str(have()))
    elo('b', 'deny', 'udp/8000'); result('only UDP is taken away', both() == ('open', 'shut') and have() == ['tcp/8000'], str(have()))
    elo('b', 'allow', 'udp/8000'); result('UDP joins the same rule', both() == ('open', 'open') and have() == ['both/8000'], str(have()))
    elo('b', 'deny', '8000'); result('one order closes both', both() == ('shut', 'shut') and not have(), str(have()))
    elo('b', 'allow', '7999-8001,9000'); result('several ports at once', both() == ('open', 'open') and have() == ['both/7999-8001', 'both/9000'], str(have()))
    result('one bad port, nothing changes', elo('b', 'allow', 'both/9100,99999', ok=False).startswith('err port') and len(have()) == 2)
    elo('b', 'allow', 'both/' + ','.join(str(p) for p in range(9101, 9131))); result('32 rules fit', len(have()) == 32)
    result('the 33rd does not, and the rest stays', elo('b', 'allow', 'tcp/9200,9201', ok=False).startswith('err full') and len(have()) == 32)
    result('a full list still takes the other protocol', elo('b', 'deny', 'udp/9000') == 'ok\n' and elo('b', 'allow', 'udp/9000') == 'ok\n' and len(have()) == 32)
    elo('b', 'deny', ','.join(str(p) for p in range(9101, 9131))); was = have(); elo('b', 'quit'); time.sleep(.6); start('b', keep=True); wait_up(20)
    result('rules survive a restart', have() == was == ['both/7999-8001', 'both/9000'] and both() == ('open', 'open'), str(have()))
    elo('b', 'deny', '7999-8001,9000'); result('all closed', both() == ('shut', 'shut') and not have())
    elo('b', 'open', '1'); result('open mode', tcp_try(b, 8000) == 'open')
    elo('b', 'open', '0'); result('protected again', tcp_try(b, 8000) == 'shut')
    if exe('b') == ELOD: # with tunnel.c there is no such address
        under = re.search(r'198\.18\.\d+\.\d+', ns('pb', 'ip -4 -br addr show elowg0')).group()
        result('nothing else inside the tunnel', tcp_try(under, 8000) == 'shut')
    # the friend's PC is no way into the friend's home network
    ns('pb', 'sysctl -qw net.ipv4.ip_forward=1'); ns('pa', f'ip route add 192.168.77.0/24 via {b}'); ns('rb', 'ip addr add 192.168.77.1/24 dev lan')
    ns('pb', 'ip route add 192.168.77.0/24 dev eth0')
    result('no passage to the home network', 'bytes from' not in ns('pa', 'ping -c2 -i.2 -W1 192.168.77.1', ok=False))
    for bad in ('allow tcp/0', 'allow tcp/70000', 'allow x', 'allow tcp/5-2', 'allow tcp/80;drop', 'allow both/', 'allow 80,', 'allow 1-2-3', 'allow tcp/ 80', 'allow sctp/80', 'allow -5', 'allow tcp/99999999999999999999', 'paste elo-abc', 'nope', 'kick 12', 'create', 'leave 12345678'):
        result('refuses ' + bad, elo('b', *bad.split(), ok=False).startswith('err'))
def part_inside6():
    # IPv6 inside the network, between two homes that have none
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob da Silva'); pair(); wait_up(15); time.sleep(3)
    a, b = st('a'), st('b'); p = a['peers'][0]; to = b['ip6']
    result('each one knows the address of the other', p['ip6'] == to and b['peers'][0]['ip6'] == a['ip6'] and to.startswith('fd66:e10::'), to)
    result('and the version', p['ver'] == b['version'], p['ver'])
    result('ping over IPv6', ns('pa', f'ping -6 -c3 -i.2 -W2 {to}', ok=False).count('bytes from') == 3)
    bg('pb', "python3 -m http.server --bind :: 8000", 'h6.log'); time.sleep(.6)
    def tcp6(ip): return ns('pa', f"""python3 -c "import socket
try: socket.create_connection(('{ip}',8000),1.5); print('open')
except Exception as e: print('shut')\"""").strip()
    result('protected: IPv6 port closed', tcp6(to) == 'shut')
    elo('b', 'allow', 'tcp/8000'); result('allowed port opens on both', tcp6(to) == 'open' == tcp_try(b['ip'], 8000))
    elo('b', 'access', 'everybody', '0', 'Ana'); result('not for who was held back', tcp6(to) == 'shut'); elo('b', 'access', 'everybody', '1', 'Ana')
    elo('b', 'deny', 'tcp/8000'); result('denied again', tcp6(to) == 'shut')
    elo('b', 'access', 'allow', 'tcp/8000', 'Ana'); result('a port of one friend', tcp6(to) == 'open'); elo('b', 'access', 'deny', 'tcp/8000', 'Ana')
    # a hacked friend says "I am your router": nothing changes, not even with the protection off
    elo('b', 'open', '1'); result('protection off: open', tcp6(to) == 'open')
    ns('pb', 'sysctl -qw net.ipv6.conf.elo0.accept_ra=2')
    ns('pa', 'ip -6 addr add fe80::66/64 dev elo0 nodad')
    ns('pa', """python3 -c "import socket,struct
s=socket.socket(socket.AF_INET6,socket.SOCK_RAW,58); s.setsockopt(41,socket.IPV6_MULTICAST_HOPS,255); i=socket.if_nametoindex('elo0'); s.setsockopt(41,socket.IPV6_MULTICAST_IF,i)
s.bind(('fe80::66',0,0,i))
for _ in range(3): s.sendto(struct.pack('!BBHBBHII',134,0,0,64,0,1800,0,0)+struct.pack('!BBBBIII16s',3,4,64,0xc0,3600,3600,0,socket.inet_pton(10,'2a00:bad::')),('ff02::1',0,0,i))\"""")
    time.sleep(1); r = ns('pb', 'ip -6 route') + ns('pb', 'ip -6 addr'); result('a friend cannot become the router', 'default' not in r and 'bad' not in r)
    out = elo('a', 'ping', 'bob', 'da', 'silva'); result('elod ping by name', out.count(' ms\n') == 4 and '4 of 4' in out, out.split('\n')[-2])
    result('elod ping by IPv6', '4 of 4' in elo('a', 'ping', to))
    result('ping of nobody', 'nobody' in sp.run(['ip', 'netns', 'exec', 'pa', ELOD, '--sock', f'{T}/a.sock', 'ping', 'Zed'], text=True, capture_output=True).stderr)
    elo('b', 'quit'); time.sleep(.6); result('nothing left behind', to not in ns('pb', 'ip -6 addr'))
    ns('pb', 'sysctl -qw net.ipv6.conf.all.disable_ipv6=1 net.ipv6.conf.default.disable_ipv6=1'); start('b', keep=True); wait_up(20); time.sleep(3)
    p = st('a')['peers'][0]; result('a PC with IPv6 off still works', check_ping() == 3 and not st('b')['ip6'] and not p['ip6'] and p['ver'] == b['version'], str(st('b')['error']))
class Win:
    """A window without a screen: hears everything the service of that PC says."""
    def __init__(self, s):
        self.k = socket.socket(socket.AF_UNIX); self.k.connect(f'{T}/{s}.sock'); self.b = b''; self.chat = {}; self.log = []; self.now = {}; self.said = []; self.group = {}; self.k.sendall(b'watch\n'); self.hear(.2)
    def hear(self, t=.05):
        e = time.time() + t
        while (w := e - time.time()) > 0:
            self.k.settimeout(w)
            try: d = self.k.recv(1 << 20)
            except OSError: break
            if not d: break
            self.b += d
            *l, self.b = self.b.split(b'\n')
            for x in map(bytes.decode, l):
                if x.startswith('{'): self.now = json.loads(x)
                elif x.startswith('chat '): m = json.loads(x[5:]); self.log.append(m); self.chat[m['key']] = m
                else:
                    self.said.append(x)
                    if x.startswith('group {'): m = json.loads(x[6:]); self.group[m['key']] = m
        return self
    def ask(self, l):
        self.said = []; self.k.sendall(l.encode() + b'\n'); e = time.time() + 5
        while time.time() < e and not [x for x in self.said if x == 'ok' or x.startswith(('err', 'elo-'))]: self.hear(.02)
        return next(x for x in self.said if x == 'ok' or x.startswith(('err', 'elo-')))
    def until(self, f, t=6):
        e = time.time() + t
        while not (r := f(self)) and time.time() < e: self.hear(.03)
        return r
    def texts(self, mine=False): return [m['text'] for m in self.chat.values() if 'text' in m and m['mine'] == mine]
def photo_command(s, command):
    with socket.socket(socket.AF_UNIX) as c:
        c.settimeout(5); c.connect(f'{T}/{s}.sock')
        c.sendall((command + '\n').encode())
        return c.makefile().readline().strip()

def part_photo():
    import hashlib
    topo({'pcfw': 1}, {'pcfw': 1})
    start('a', name='Ana'); start('b', name='Bob')
    red, blue = 'ee2266' * 96**2, '2255ee' * 96**2
    key = lambda rgb: hashlib.blake2b(bytes.fromhex(rgb), digest_size=16).hexdigest()
    def reaches(s, rgb):
        end = time.time() + 20
        while time.time() < end:
            peers = st(s)['peers']
            if peers and peers[0]['photo'] == (key(rgb) if rgb else ''):
                return not rgb or photo_command(s, 'photo get ' + key(rgb)) == 'pic ' + rgb
            time.sleep(.1)
        return False
    result('set before connecting', photo_command('a', 'photo set ' + red) == 'ok' and st('a')['photo'] == key(red))
    result('reject a short or invalid photo', all(photo_command('a', 'photo set ' + x) == 'err photo' for x in [red[:40], red[1:] + 'g']) and st('a')['photo'] == key(red))
    elo('a', 'quit'); time.sleep(.8); start('a', keep=True)
    result('kept across a restart', photo_command('a', 'photo get ' + key(red)) == 'pic ' + red)
    pair(); result('first connection gets the photo', wait_up(15) and reaches('b', red))
    result('no pixels in status or in saved friend data', len(elo('b', 'status')) < 4096 and red[:100] not in open(f'{T}/b.state').read())
    nft('ra', 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 20 drop\n}\n}')
    result('change with loss in both directions', photo_command('a', 'photo set ' + blue) == 'ok' and reaches('b', blue))
    ns('ra', 'nft delete table inet bad')
    result('removed on both sides', photo_command('a', 'photo clear') == 'ok' and reaches('b', '') and photo_command('b', 'photo get ' + key(blue)) == 'err unknown')
    result('change while receiving', photo_command('b', 'photo set ' + blue) == 'ok' and photo_command('b', 'photo set ' + red) == 'ok' and reaches('a', red))
    elo('a', 'leave', net('a')['id'])
    result('last network gone, friend photo gone', photo_command('a', 'photo get ' + key(red)) == 'err unknown')

def part_voice():
    up(); time.sleep(1.5)
    A, B = Win('a'), Win('b')
    for w in (A, B): w.until(lambda w: w.now['peers'][0].get('voice'), 5) # when the first word about it is lost, the next one takes up to 2 s
    pa, pb = A.now['peers'][0], B.now['peers'][0]
    result('both have voice', pa.get('voice') and pb.get('voice'))
    tray = socket.socket(socket.AF_UNIX); tray.settimeout(3); tray.connect(f'{T}/b.sock'); tray.sendall(b'tray\n'); tray.recv(999)
    def event(w, op):
        return w.until(lambda x: next((s for s in x.said if s.startswith('voice ' + op + ' ')), None))
    def dial():
        assert A.ask('voice dial '+pa['id']) == 'ok'
        return event(A, 'calling').split()[-1]
    tag = dial()
    result('a call rings at the tray', ('ring '+pb['id']+'\t') in tray.recv(999).decode())
    result('both agree on call', event(B,'incoming').endswith(tag))
    def audio(w, t): w.k.sendall(('audio '+t+' 00000000112233\n').encode())
    def heard(w): return any(l.startswith('audio ') for l in w.said)
    audio(A,tag); B.hear(.18)
    result('no media before answer', not heard(B))
    B.ask('voice end '+tag)
    result('declined', bool(event(A,'declined')))
    result('and the tray stops ringing', 'hush' in tray.recv(999).decode())
    time.sleep(1.6); B.k.close(); tag2 = dial()
    time.sleep(.2); B=Win('b')
    result('open from the tray during ringing',event(B,'incoming').endswith(tag2))
    result('late answer cannot join next call',B.ask('voice answer '+tag)=='err gone')
    B.ask('voice answer '+tag2)
    result('both accepted',bool(event(A,'live') and event(B,'live')))
    time.sleep(.2); r = tray.recv(9999).decode(); result('the tray rang again, until the answer', [l.split()[0] for l in r.split('\n') if l and not l.startswith('state ')] == ['ring', 'hush'], repr(r))
    extra = Win('b'); audio(extra,tag2); audio(B,tag); A.hear(.25)
    result('other window and old tokens ignored', not heard(A))
    result('one call at a time',extra.ask('voice dial '+pb['id'])=='err busy')
    audio(A,tag2); audio(B,tag2)
    result('media both ways',bool(A.until(heard) and B.until(heard)))
    extra.hear(.15)
    result('audio private to answering window',not heard(extra))
    B.k.close()
    result('closing the client hangs up',bool(event(A,'ended')))
    A.k.close(); extra.k.close(); tray.close()

def part_chat():
    a, b = up(); time.sleep(2.5); A, B = Win('a'), Win('b'); toB, toA = A.now['peers'][0]['id'], B.now['peers'][0]['id']
    result('both know they can talk', A.now['peers'][0]['chat'] and B.now['peers'][0]['chat'])
    odd = 'oi "Zé" \\\\ \\n fim 😄👨‍👩‍👧 <b>x</b>'; tray = socket.socket(socket.AF_UNIX); tray.connect(f'{T}/b.sock'); tray.sendall(b'tray\n')
    A.ask(f'say {toB} {odd}'); ok = B.until(lambda w: w.texts()); result('message arrives as written', ok == ['oi "Zé" \\ \n fim 😄👨‍👩‍👧 <b>x</b>'], str(ok))
    result('and the sender knows', bool(A.until(lambda w: [m for m in w.chat.values() if m['state'] == 'sent'])))
    time.sleep(.3); r = tray.recv(9999).decode(); result('notice for the tray icon', f'msg {toA}\tAna\toi "Zé"' in r, repr(r[-80:]))
    result('counted until it is read', B.until(lambda w: w.now['peers'][0]['unread'] == 1)); B.ask(f'reading {toA}'); result('and then no more', B.until(lambda w: w.now['peers'][0]['unread'] == 0))
    tray.settimeout(.6); A.ask(f'say {toB} de novo'); B.until(lambda w: len(w.texts()) == 2)
    try: r = tray.recv(9999).decode()
    except OSError: r = ''
    result('no notice for the chat in front', 'msg' not in r and B.now['peers'][0]['unread'] == 0, repr(r))
    n0 = len(B.texts()); A.k.sendall(b''.join(f'say {toB} {i} '.encode() + b'x' * 950 + b'\n' for i in range(12))); B.until(lambda w: len(w.texts()) == n0 + 12); result('a long text at once does not cut the window off', len(B.texts()) == n0 + 12 and [t[:2].strip() for t in B.texts()[n0:]] == [str(i) for i in range(12)], str(len(B.texts()) - n0))
    # a bad line: a third of all packets get lost on the way (two routers), and a third of the answers
    for r_ in 'ab': nft('r' + r_, 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 20 drop\n}\n}')
    many = [f'linha {i}' for i in range(25)]
    for m in many: A.ask(f'say {toB} {m}')
    B.until(lambda w: len(w.texts()) >= 39, 45); result('bad line: all of them, once, in order', B.texts()[14:] == many, f'{len(B.texts())}')
    for r_ in 'ab': ns('r' + r_, 'nft delete table inet bad')
    A.until(lambda w: not [m for m in w.chat.values() if m['state'] == 'sending'], 12)
    result('a new window sees it all', len(Win('b').chat) == 39)
    result('too long, empty, nobody', (A.ask(f'say {toB} ' + 'é' * 900), A.ask(f'say {toB}  '), A.ask('say 00000000 x')) == ('ok', 'err empty', 'err unknown')); B.until(lambda w: len(w.texts()) == 40); result('cut at a letter', B.texts()[-1] == 'é' * 500, str(len(B.texts()[-1])))
    # files
    A.ask(f'offer {toB} 00000000000000a1 5 ../../.bashrc'); f = B.until(lambda w: w.chat.get('00000000000000a1')); result('a name is only a name', f['file'] == '_bashrc' and f['size'] == 5 and f['state'] == 'wait', f['file'])
    bg('pb', 'python3 -m http.server 7001', 'h.log'); time.sleep(.6); result('nothing is open before the yes', tcp_try(b, 7001) == 'shut')
    B.ask(f'take {toA} 00000000000000a1 7001 ' + 'ab' * 16); g = A.until(lambda w: [m for m in w.log if m['key'] == '00000000000000a1' and m['state'] == 'going'])
    result('the yes brings where to call', g and g[0]['port'] == 7001 and g[0]['token'] == 'ab' * 16); result('the port opens for the friend', tcp_try(b, 7001) == 'open'); bg('pb', 'python3 -m http.server 7002', 'h2.log'); time.sleep(.5); result('and no other port', tcp_try(b, 7002) == 'shut')
    elo('b', 'allow', 'tcp/9999'); result('also after the rules change', tcp_try(b, 7001) == 'open')
    B.ask(f'filed {toA} 00000000000000a1 1'); A.ask(f'filed {toB} 00000000000000a1 1'); result('done on both', all(w.hear(.3).chat['00000000000000a1']['state'] == 'done' for w in (A, B)))
    A.ask(f'offer {toB} 00000000000000a2 5 x.zip'); B.until(lambda w: '00000000000000a2' in w.chat); B.ask(f'drop {toA} 00000000000000a2'); result('refused', A.until(lambda w: w.chat['00000000000000a2']['state'] == 'refused'))
    A.ask(f'offer {toB} 00000000000000a3 5 x.zip'); B.until(lambda w: '00000000000000a3' in w.chat); A.k.close(); result('the window with the file closes: cancelled', B.until(lambda w: w.chat['00000000000000a3']['state'] == 'cancelled')); result('too late for a yes', B.ask(f'take {toA} 00000000000000a3 7001 ' + 'ab' * 16) == 'err gone')
    A = Win('a'); A.ask(f'offer {toB} 00000000000000a4 5 x.zip'); B.until(lambda w: '00000000000000a4' in w.chat); elo('b', 'off'); result('the friend leaves: not kept waiting', A.until(lambda w: w.chat['00000000000000a4']['state'] == 'failed'))
    result('nobody to talk to', A.ask(f'say {toB} oi') == 'err not_up'); m = [l.split()[1] for l in open(f'/proc/{procs[1].pid}/smaps_rollup') if l.startswith('Private_Dirty')]; print('INFO own memory with 41 messages', m[0], 'kB')
def part_crowd():
    # more PCs than the 32 of before, all in one network: N=60 to change it
    n = int(os.environ.get('N', 40)); sh('ip netns add inet'); ALL.append('inet'); ns('inet', 'ip link set lo up'); ns('inet', 'ip addr add 9.9.9.1/32 dev lo'); ns('inet', 'sysctl -qw net.ipv4.ip_forward=1')
    who = [f'k{i}' for i in range(n)]
    for i, s in enumerate(who):
        sh(f'ip netns add p{s}'); ALL.append('p' + s); link('inet', 'v' + s, 'p' + s, 'eth0'); ip = f'9.9.{10 + i // 200}.{1 + i % 200}'; ns('p' + s, f'ip addr add {ip}/32 dev eth0'); ns('p' + s, 'ip link set eth0 up'); ns('p' + s, 'ip link set lo up'); ns('inet', f'ip link set v{s} up'); ns('inet', f'ip route add {ip}/32 dev v{s} src 9.9.9.1'); ns('p' + s, 'ip route add default via 9.9.9.1 dev eth0 onlink')
    bg('inet', f'python3 {HERE}/stun_server.py 9.9.9.1 9.9.9.1', 'stun.log'); time.sleep(.3)
    for i, s in enumerate(who): bg('p' + s, f'{exe("ab"[i & 1])} --stay --any-user --sock {T}/{s}.sock --state {T}/{s}.state --stun 9.9.9.1=3478', f'{s}.log')
    time.sleep(1); W = {s: Win(s) for s in who}
    for s in who: W[s].ask('name PC-' + s); W[s].until(lambda w: w.now.get('ready'), 15)
    o = W[who[0]]; o.ask('create Multidão'); o.until(lambda w: w.now['nets']); t = time.time(); bad = 0; nid = o.now['nets'][0]['id']
    for s in who[1:]:
        W[s].ask('paste ' + o.ask(f'invite {nid} ' + W[s].now['code'])); W[s].until(lambda w: w.now['nets'] and w.now['nets'][0]['code']); r = o.ask('paste ' + W[s].now['nets'][0]['code']); bad += r != 'ok'
        o.until(lambda w: w.now['nets'][0]['asks']); bad += o.ask(f"admit {nid} {o.now['nets'][0]['asks'][0]['id']}") != 'ok'; o.until(lambda w: not w.now['nets'][0]['asks'])
    result(f'{n} PCs let in', not bad, f'{time.time() - t:.0f}s')
    full = lambda w: w.now['nets'][0]['state'] == 'member' and len(w.now['nets'][0]['members']) == n - 1 and sum(p['up'] for p in w.now['peers']) == n - 1
    t = time.time(); e = t + 60
    while time.time() < e and not all(full(W[s].hear(.01)) for s in who): pass
    r = [s for s in who if not full(W[s])]; result('everybody sees everybody', not r, f'{time.time() - t:.0f}s more, missing: {[(s, len(W[s].now["nets"][0]["members"]), sum(p["up"] for p in W[s].now["peers"])) for s in r[:4]]}')
    t = time.time(); e = t + 10
    while time.time() < e and not all(p['chat'] for s in who for p in W[s].hear(.01).now['peers']): pass
    left = sum(not p['chat'] for s in who for p in W[s].now['peers']); result('and knows that they can talk', not left, f'{time.time() - t:.1f}s more, {left} of {n * (n - 1)} missing')
    x, y = W[who[1]], W[who[-1]]; y1 = next(p for p in x.now['peers'] if p['name'] == 'PC-' + who[-1]); result('two members far apart talk', x.ask(f'say {y1["id"]} oi') == 'ok' and y.until(lambda w: w.texts() == ['oi']))
    result('and ping', ns('p' + who[1], f"ping -c2 -i.2 -W2 {y1['ip']}", ok=False).count('bytes from') == 2)
    m = [int(l.split()[1]) for p in procs[1:] for l in open(f'/proc/{p.pid}/smaps_rollup') if l.startswith('Private_Dirty')]; print(f'INFO own memory of the service with {n - 1} friends: {max(m)} kB')
def befriend():
    # as that version does it; returns the invitation of before 0.13.0, which anybody could open
    if st('a').get('code'): elo('a', 'create', 'Antiga'); join('b'); return None
    elo('a', 'create', 'Antiga'); l = net('a')['code']; elo('b', 'paste', l); elo('a', 'paste', net('b')['code']); return l
def part_older():
    # a friend that did not update: OLD=path of its elod
    old = os.environ['OLD']; topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana', elod=old); start('b', name='Bob', elod=old); ready('a'), ready('b'); befriend(); wait_up(15); elo('a', 'quit'); time.sleep(.8); start('a', keep=True); r = wait_up(20); time.sleep(3)
    p = st('a')['peers'][0]; result('connects to an older Elo', bool(r) and check_ping() == 3, st('b')['version'])
    v = st('b')['version']; result('what it says about itself', (p['ver'], bool(p['ip6'])) == (('', False) if v == '0.4.0' else (v, True)))
    if v in ('0.4.0', '0.5.0'): result('no chat with it, and it says why', not p['chat'] and elo('a', 'say', p['id'], 'oi', ok=False) == 'err no_chat\n')
    else: A, B = Win('a'), Win('b'); result('chat with it', A.ask(f'say {p["id"]} oi') == 'ok' and B.until(lambda w: w.texts() == ['oi']) and B.ask(f'say {st("b")["peers"][0]["id"]} tudo bem') == 'ok' and A.until(lambda w: w.texts() == ['tudo bem']))
    result('ping works with it too', '4 of 4' in elo('a', 'ping', st('b')['ip']))
def part_games():
    a, b = up()
    # a game looks for matches with a broadcast on the friends' network; the answer comes to the asking port
    srv = '''import socket
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(('',27015))
while 1:
    d,f=s.recvfrom(99); s.sendto(b'match '+f[0].encode(),f)'''
    open(f'{T}/srv.py', 'w').write(srv); bg('pb', f'python3 {T}/srv.py', 'srv.log'); time.sleep(.4)
    def seek(dst): return ns('pa', f'''python3 -c "import socket;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.setsockopt(1,6,1);s.settimeout(2);s.sendto(b'?',('{dst}',27015))
try: print(s.recvfrom(99))
except Exception as e: print('none')"''').strip()
    r = seek('10.66.255.255'); result('network broadcast finds the game', b in r and 'match ' + a in r, r)
    if exe('a') == ELOD: # with tunnel.c this is up to the card of the system
        r = seek('255.255.255.255'); result('255.255.255.255 finds the game', b in r and 'match ' + a in r, r)
    log = open(f'{T}/a.log').read(); result('LAN rules accepted', 'LAN games' not in log)
def part_return():
    a, b = up()
    s0 = time.time(); elo('b', 'quit'); time.sleep(.5)
    j = st('a')['peers'][0]; result('goodbye seen at once', not j['up'] and j['hint'] == 'left', j['hint'])
    result('nothing left behind', 'elo' not in ns('pb', 'ip -br link') + ns('pb', 'nft list tables'))
    time.sleep(1); start('b', keep=True); r = wait_up(20); result('comes back without new codes', bool(r) and check_ping() == 3, f'{r and round(r[0],1)}s')
    procs[-1].kill(); time.sleep(1); start('b', keep=True); r = wait_up(20)
    time.sleep(3); result('back after a crash', check_ping() == 3)
    n = net('a'); elo('a', 'kick', n['id'], st('a')['peers'][0]['id']); time.sleep(.7)
    result('removed friend is out', check_ping() == 0 and not st('b')['peers'] and net('b')['state'] == 'out')
def part_again():
    # off and on again at once: the same port, so the friend finds it in a moment
    up(); port, t = st('b')['port'], []
    for _ in range(4):
        elo('b', 'off'); t0 = time.time()
        while st('a')['peers'][0]['up'] and time.time() - t0 < 5: time.sleep(.01)
        elo('b', 'on'); t0 = time.time()
        while not all(st(s)['peers'][0]['up'] for s in 'ab') and time.time() - t0 < 30: time.sleep(.02)
        t.append(round(time.time() - t0, 1)); time.sleep(.3)
    result('off and on again', max(t) < 5 and st('b')['port'] == port, f"{t} port {port} {st('b')['port']}")
def part_knock():
    # somebody calls all the time, also in the moment when Elo starts, and a
    # friend sends a message with nothing in it: the others are still heard
    topo({'pcfw': 1}, {}); start('a', name='Ana'); start('b', name='Bob'); pair(); result('connected', bool(wait_up(15))); port, t = st('b')['port'], []
    ip = re.search(r'src ([\d.]+)', ns('pb', 'ip route get 9.9.9.9')).group(1)
    bg('rb', f"""python3 -c "import socket,time
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
while 1: s.sendto(bytes([9]*8),('{ip}',{port})); time.sleep(.0005)" """, 'knock.log')
    for _ in range(8):
        elo('b', 'off'); elo('b', 'on'); t0 = time.time()
        while not (st('b')['ready'] and all(st(s)['peers'][0]['up'] for s in 'ab')) and time.time() - t0 < 12: time.sleep(.02)
        t.append(round(time.time() - t0, 1))
    result('starts while somebody calls', max(t) < 6, str(t))
    if exe('a') == ELOD: # else there is no such network card
        to = re.search(r'dst ([\d.]+)', ns('pa', 'bridge fdb show dev elo0')).group(1)
        ns('pa', f"""python3 -c "import socket,struct
s=socket.socket(socket.AF_INET,socket.SOCK_RAW,17)
for _ in range(5): s.sendto(struct.pack('!HHHH',47710,47710,8,0),('{to}',0))" """)
        time.sleep(.5); elo('a', 'name', 'Ana Clara'); time.sleep(3)
        result('an empty message stops nothing', st('b')['peers'][0]['name'] == 'Ana Clara', st('b')['peers'][0]['name'])
        # another program on the PC of the friend, which cannot have the port of the service
        W = Win('b'); ns('pa', f"""python3 -c "import socket
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
s.sendto(b'C'+b'12345678'+b'T'+b'not me',('{to}',47710)); s.sendto(b'B',('{to}',47710))" """)
        W.hear(1.5); result('only the Elo of the friend speaks for it', not W.texts() and st('b')['peers'][0]['up'], str(W.texts()))
def part_rejoin():
    # "online" has to be true at once: ask for data in the moment it appears
    a, b = up(); slow = []
    for i in range(4):
        elo('b', 'quit'); time.sleep(.8); start('b', keep=True); t = time.time()
        while time.time() - t < 15 and not st('a')['peers'][0]['up']: time.sleep(.02)
        u = time.time()
        while time.time() - u < 8 and 'bytes from' not in ns('pa', f'ping -c1 -W.1 {b}', ok=False): pass
        slow.append((round(u - t, 1), round(time.time() - u, 1)))
    result('online means online', max(x[1] for x in slow) < .5, f'(seconds to appear, seconds until data) {slow}')
def ping_to(s, d): return ns('p' + s, f"ping -c2 -i.2 -W2 {st(d)['ip']}", ok=False).count('bytes from')
def three(**k):
    F = {'pcfw': 1}; topo(k.get('A', F), k.get('B', F), k.get('C', F))
    for s, n in (('a', 'Ana'), ('b', 'Bob'), ('c', 'Cid')): start(s, name=n)
    for s in 'abc': ready(s)
    elo('a', 'create', 'Sexta à noite')
def part_net():
    three(); join('b'); t = meet('ab', 15); result('first friend joins', bool(t), f'{t and round(t, 1)}s')
    join('c'); t = meet('abc', 20); result('the third meets everybody with one code', bool(t) and ping_to('b', 'c') == 2, f'{t and round(t, 1)}s')
    result('same list and name for all', all(net(s)['name'] == 'Sexta à noite' and len(net(s)['members']) == 2 and net(s)['state'] == 'member' for s in 'abc'))
    ana = {s: next(p['id'] for p in st(s)['peers'] if p['name'] == 'Ana') for s in 'bc'}; result('everybody knows whose it is', [net(s)['owner'] for s in 'abc'] == ['', ana['b'], ana['c']])
    result('only the owner invites', elo('b', 'invite', net('b')['id'], st('a')['code'], ok=False) == 'err not_owner\n' and elo('b', 'kick', net('b')['id'], st('b')['peers'][0]['id'], ok=False) == 'err not_owner\n')
    ip = {s: st(s)['ip'] for s in 'abc'}
    elo('a', 'quit'); time.sleep(1); result('goes on without the owner', ping_to('b', 'c') == 2)
    elo('c', 'quit'); time.sleep(.5); start('c', keep=True); t = meet('bc', 20); result('members find each other without the owner', bool(t), f'{t and round(t, 1)}s')
    start('a', keep=True); t = meet('abc', 25); result('owner comes back', bool(t), f'{t and round(t, 1)}s'); result('same addresses', ip == {s: st(s)['ip'] for s in 'abc'})
    elo('a', 'rename', net('a')['id'], 'Sábado'); time.sleep(.5); result('new name reaches all', net('b')['name'] == net('c')['name'] == 'Sábado')
    elo('a', 'kick', net('a')['id'], next(p['id'] for p in st('a')['peers'] if p['name'] == 'Cid')); time.sleep(1)
    result('kicked by all at once', ping_to('b', 'c') == 0 and ping_to('a', 'c') == 0 and net('c')['state'] == 'out' and len(st('b')['peers']) == 1)
    elo('b', 'leave', net('b')['id']); time.sleep(.7); result('leaving is noticed', not st('b')['nets'] and not st('a')['peers'])
def pr(s, n): return next((p for p in st(s)['peers'] if p['name'] == n), {'up': False, 'id': '', 'bridge': '', 'via': '', 'hint': ''})
def until(f, t=20):
    t0 = time.time()
    while time.time() - t0 < t:
        if f(): return round(time.time() - t0, 1)
        time.sleep(.1)
def both(via): return pr('b', 'Cid')['via'] == via == pr('c', 'Bob')['via']
def far(carry=True, hard=False, **homes):
    # nothing gets from Bob to Cid, or both sit behind a hard NAT: only a friend that agrees can join them
    H = {'nat': 'hard', 'pcfw': 1}
    if hard: three(B=H, C=H)
    else:
        three(**homes)
        for x, y in ('bc', 'cb'): nft('r' + x, f"table inet wall {{ chain f {{ type filter hook forward priority -5; ip daddr {WAN[y]} drop\n ip6 daddr {W6[y]}::/32 drop\n}}\n}}")
    if carry: elo('a', 'relay', '1')
    join('b'); join('c'); t = until(lambda: all(pr('a', n)['up'] for n in ('Bob', 'Cid')), 70); result('the owner reaches both', t is not None, f'{t}s')
    if carry: t = until(lambda: both('bridge'), 45); result('the bridge opens', t is not None, f'{t}s')
    return st('c')['ip']
def part_direct_join():
    # Two PCs only. The owner's router moves from port 45000 to 52000 after
    # the invitation. A fresh conntrack zone leaves the old mappings behind.
    topo({'pcfw': 1}, {'pcfw': 1})
    def mapping(port):
        nft('ra', f'''flush chain inet r sn
add rule inet r sn oifname wan meta nfproto ipv4 meta l4proto udp snat ip to {WAN['a']}:{port}
add rule inet r sn oifname wan meta nfproto ipv4 snat ip to {WAN['a']}
''')
    mapping(45000)
    nft('inet', f'''table inet wall {{
 chain f {{ type filter hook forward priority -5; policy drop;
  ip daddr {WAN['a']} udp dport 45000 counter
  ip daddr {WAN['a']} udp dport 52000 counter
 }}
}}''')
    def called(port):
        return re.search(f'dport {port} counter packets [1-9]', ns('inet', 'nft list chain inet wall f'))
    start('a', name='Ana'); start('b', name='Bob'); ready('a'); ready('b')
    elo('a', 'create', 'Casa'); n = net('a')['id']
    elo('b', 'paste', invite('b'))
    result('the invitation points to the old port', until(lambda: called(45000), 5) is not None)
    mapping(52000)
    nft('ra', 'table inet fresh { chain z { type filter hook prerouting priority -300; meta l4proto udp ct zone set 2\n}\n}')
    # Only the first STUN server answers this time. The second still has
    # port 45000 in the cache and must not override the new measurement.
    nft('inet', 'table inet quiet { chain i { type filter hook input priority -5; ip daddr 9.9.9.2 udp dport 3478 drop\n}\n}')
    elo('a', 'paste', net('b')['code'])
    bob = net('a')['asks'][0]['id']
    def confirm(): return elo('a', 'confirm', n, bob, ok=False).strip()
    result('no direct confirmation before approval', confirm().startswith('err '))
    elo('a', 'admit', n, bob)
    result('automatic UDP tried, guest still waiting', until(lambda: 'punch' in pr('a', 'Bob').get('tried', []), 4) is not None and net('b')['state'] == 'joining')
    code = confirm()
    result('two PCs suffice', code.startswith('elo-') and b'Ana' not in raw(code))
    if not code.startswith('elo-'): return
    result('a wrong network leaves the request pending', elo('b', 'finish', 'wrong', code, ok=False).startswith('err ') and net('b')['state'] == 'joining')
    elo('b', 'finish', n, code)
    result('approved while still disconnected', net('b')['state'] == 'member' and not pr('b', 'Ana')['up'])
    result('the guest uses the newly measured port', until(lambda: called(52000), 3) is not None)
    result('one stale observation does not turn easy NAT into hard NAT', pr('b', 'Ana')['nat'] == 'easy')
    result('approval can be applied only once', elo('b', 'paste', code, ok=False).startswith('err '))
    result('both sides retry TCP on the next beat after unanswered UDP',
           until(lambda: all('tcp' in st(s)['peers'][0].get('tried', []) for s in 'ab'), 5) is not None)
    ns('inet', 'nft delete table inet wall')
    up = wait_up(10)
    result('direct after the path opens', up and up[1]['via'] == up[2]['via'] == 'IPv4')
    result('traffic in both directions', up and ping_to('a', 'b') == ping_to('b', 'a') == 2)
def part_confirm_timeout():
    topo({}, {})
    nft('inet', 'table inet wall { chain f { type filter hook forward priority -5; policy drop; }\n}')
    start('a', name='Ana'); start('b', name='Bob'); pair()
    n, bob = net('a')['id'], pr('a', 'Bob')['id']
    nft('inet', 'table inet quiet { chain i { type filter hook input priority -5; udp dport 3478 counter drop\n}\n}')
    with socket.socket(socket.AF_UNIX) as s:
        s.settimeout(3); s.connect(f'{T}/a.sock')
        f = s.makefile('rb')
        request = f'confirm {n} {bob}\n'.encode()
        s.sendall(request + b'status\n')
        code = f.readline().decode().strip()
        result('no STUN response still yields a code before the next reply', code.startswith('elo-') and json.loads(f.readline())['ready'])
        elo('b', 'paste', code)
        result('paste confirms the pending network', net('b')['state'] == 'member' and not pr('b', 'Ana')['up'])
        s.sendall(request)
        time.sleep(.05)
        elo('a', 'kick', n, bob)
        result('membership checked again after waiting for STUN', f.readline().startswith(b'err '))
def part_bridge_join():
    # Ana owns the network. Cid cannot reach Ana at all, even on the first day.
    three()
    if os.environ.get('OLD_HELPER'):
        elo('b', 'quit'); time.sleep(.7); start('b', keep=True, elod=os.environ['OLD_HELPER']); ready('b')
    for x, y in ('ac', 'ca'):
        nft('r' + x, f"table inet wall {{ chain f {{ type filter hook forward priority -5; ip daddr {WAN[y]} drop\n}}\n}}")
    join('b')
    result('helper ready', until(lambda: pr('a', 'Bob').get('meets')) is not None)
    n = net('a')['id']
    elo('c', 'paste', invite('c'))
    elo('a', 'paste', net('c')['code'])
    cid = net('a')['asks'][0]['id']
    def confirm(): return elo('a', 'confirm', n, cid, ok=False).strip()
    result('no code before approval', confirm().startswith('err '))
    elo('a', 'admit', n, cid)
    time.sleep(2)
    result('still waiting without a direct path', net('c')['state'] == 'joining' and not pr('a', 'Cid')['up'])
    elo('b', 'meet', '0')
    result('helper opts out', until(lambda: pr('a', 'Bob').get('meets') is False) is not None)
    direct = confirm()
    elo('b', 'meet', '1')
    until(lambda: pr('a', 'Bob').get('meets'))
    code = confirm()
    result('owner can deliver approval offline', code.startswith('elo-'))
    if not code.startswith('elo-'): return
    # Ana and Bob have equal length names and the same address families.
    result('opt-out selects the direct form instead of a helper', direct.startswith('elo-') and len(raw(direct)) == len(raw(code)) + 1)
    result('only the owner issues it', elo('b', 'confirm', n, cid, ok=False).startswith('err '))
    result('private to Cid', elo('b', 'paste', code, ok=False).startswith('err ') and b'Bob' not in raw(code))
    import hashlib, base64
    damaged = bytearray(raw(code)[:-4])
    damaged[-1] ^= 1
    bad = 'elo-' + base64.b32encode(damaged + hashlib.blake2b(damaged, digest_size=4).digest()).decode().rstrip('=')
    result('modified confirmation rejected', elo('c', 'paste', bad, ok=False).startswith('err ') and net('c')['state'] == 'joining')
    result('incomplete code rejected', elo('c', 'paste', code[:-12], ok=False).startswith('err ') and net('c')['state'] == 'joining')
    elo('c', 'quit'); time.sleep(.7); start('c', keep=True); ready('c')
    result('wrong network rejected', elo('c', 'finish', 'wrong', code, ok=False).startswith('err '))
    elo('c', 'finish', n, code)
    result('pending request completed even after restart', net('c')['state'] == 'member' and len(net('c')['members']) == 2)
    result('cannot reapply approval', elo('c', 'paste', code, ok=False).startswith('err '))
    result('in the network, and nobody carries', until(lambda: pr('b', 'Cid')['up'], 20) is not None and not pr('a', 'Cid')['up'])
    elo('b', 'relay', '1')
    linked = until(lambda: pr('a', 'Cid')['bridge'] == 'Bob' == pr('c', 'Ana')['bridge'], 40)
    result('first connection via Bob', linked is not None, str(linked))
    result('bidirectional over bridge', linked is not None and ping_to('a', 'c') == ping_to('c', 'a') == 2)
    elo('a', 'kick', n, cid)
    result('removal propagates over helper', until(lambda: net('c')['state'] == 'out', 10) is not None)
    result('removed member cannot restore old approval', confirm().startswith('err ') and elo('c', 'paste', code, ok=False).startswith('err '))
def part_bridge(hard=False):
    far(False, hard); time.sleep(3)
    until(lambda: not hard or pr('b', 'Cid')['hint'] == 'both_hard', 35); result('nobody lends the Internet without a yes', not st('a')['carry'] and not pr('b', 'Cid')['up'] and (not hard or pr('b', 'Cid')['hint'] == 'both_hard'), pr('b', 'Cid')['hint'])
    elo('a', 'relay', '1'); t = until(lambda: both('bridge')); result('a friend carries', t is not None and pr('b', 'Cid')['bridge'] == 'Ana' == pr('c', 'Bob')['bridge'], f"{t}s {pr('b', 'Cid')}")
    result('no loopback ports on a relay', all(p.get('method') == 'relay' and 'localPort' not in p and 'remotePort' not in p for p in (pr('b', 'Cid'), pr('c', 'Bob'))))
    result('the direct ways that were tried before', all(p.get('tried') == (['punch', 'tcp'] if hard else ['punch', 'ports', 'tcp']) and 'answered' not in p for p in (pr('b', 'Cid'), pr('c', 'Bob'))), str(pr('b', 'Cid').get('tried')))
    result('ping over the bridge', ping_to('b', 'c') == 2 == ping_to('c', 'b')); ip = st('c')['ip']
    result('large packets too', ns('pb', f'ping -c5 -i.1 -W2 -s1200 {ip}', ok=False).count('bytes from') == 5 == ns('pb', f'ping -c5 -i.1 -W2 -s8000 {ip}', ok=False).count('bytes from'))
    result('the one in the middle knows that it helps', st('a')['carrying'] == 2, str(st('a')['carrying']))
    B, C = Win('b'), Win('c'); id = lambda s, n: pr(s, n)['id']
    result('chat over the bridge', B.ask('say ' + id('b', 'Cid') + ' oi') == 'ok' and bool(C.until(lambda w: 'oi' in w.texts())))
    result('no public address of a friend in the status', not any(x in json.dumps(st(s)['peers']) for s in 'abc' for x in WAN.values()))
    if exe('a') == ELOD: # not one readable byte reaches the PC in the middle, and it gives no way into itself
        bg('pa', 'python3 -m http.server 8000', 'h.log'); time.sleep(.4); result('no way into the PC in the middle', 'open' not in ns('pb', f"""python3 -c "import socket
try: socket.create_connection(('{st('a')['ip']}',8000),1); print('open')
except Exception: print('shut')" """))
    elo('c', 'allow', 'tcp/5001'); bg('pc', f"""python3 -c "import socket
s=socket.create_server(('{ip}',5001));c,_=s.accept();n=0
while 1:
    d=c.recv(1<<20)
    if not d: break
    n+=len(d)
print(n)" """, 'sink.log'); time.sleep(.4)
    ns('pb', f"""python3 -c "import socket,time
s=socket.create_connection(('{ip}',5001));e=time.time()+5;b=bytes(1<<18)
while time.time()<e: s.sendall(b)
s.close()" """); time.sleep(1); n = int(open(f'{T}/sink.log').read() or 0); result('moves data', n > 20_000_000, f'{n * 8 / 5e6:.0f} Mbit/s'); result('still on the bridge', both('bridge'))
def part_relay_default():
    # Lending the Internet is a yes that somebody gave here, and never one of an older version, where it was on without a question.
    topo({}, {}); start('a', name='Ana'); ready('a'); x = st('a'); result('introduces friends, lends nothing', (x['meet'], x['carry'], x['carry_max']) == (True, False, 0))
    def edit(f): elo('a', 'quit'); time.sleep(.6); t = open(f'{T}/a.state').read(); open(f'{T}/a.state', 'w').write(f(t)); start('a', keep=True); ready('a')
    for old in ('bridge 1', 'carry 1'): edit(lambda t: re.sub('(?m)^(meet|relay|relay_max|bridge|carry) .*\n', '', t).replace('\nport ', f'\n{old}\nport ', 1)); x = st('a'); result(f'after an update with "{old}": off', (x['meet'], x['carry']) == (True, False))
    elo('a', 'relay', '1'), elo('a', 'relay_max', '10'), elo('a', 'meet', '0'); edit(lambda t: t); x = st('a'); result('the choice stays', (x['meet'], x['carry'], x['carry_max']) == (False, True, 10))
    result('a limit that is no number', all(elo('a', 'relay_max', v, ok=False).startswith('err ') for v in ('-1', 'x', '10x', '')) and st('a')['carry_max'] == 10)
def part_relay_last():
    # every direct way had its time before the Internet of a friend is used, also TCP
    three(); elo('a', 'relay', '1')
    for x, y in ('bc', 'cb'): nft('r' + x, f"table inet wall {{ chain f {{ type filter hook forward priority -5; ip daddr {WAN[y]} meta l4proto udp counter drop\n ip daddr {WAN[y]} tcp flags syn counter drop\n}}\n}}")
    tries = lambda s: [int(n) for n in re.findall(r'packets (\d+)', ns('r' + s, 'nft list table inet wall'))]
    join('b'); join('c'); until(lambda: pr('a', 'Bob')['up'] and pr('a', 'Cid')['up']); t = until(lambda: both('bridge'), 45); n = tries('b'), tries('c')
    result('UDP and TCP first, then the relay', t is not None and t > 15 and all(x > 0 for k in n for x in k), f'{t}s, UDP and TCP tries {n}')
    result('and both know whose Internet it is', pr('b', 'Cid')['bridge'] == 'Ana' == pr('c', 'Bob')['bridge'])
    # the limit of who lends
    ip = st('c')['ip']; elo('c', 'allow', 'tcp/5001')
    def speed():
        bg('pc', f"""python3 -c "import socket,time
s=socket.create_server(('{ip}',5001));c,_=s.accept();n=0;t=time.time()
while 1:
    d=c.recv(1<<20)
    if not d: break
    n+=len(d)
print(n*8/1e6/(time.time()-t))" """, 'sink.log'); time.sleep(.4)
        ns('pb', f"""python3 -c "import socket,time
s=socket.create_connection(('{ip}',5001));s.setsockopt(socket.SOL_SOCKET,socket.SO_SNDBUF,262144);e=time.time()+6;b=bytes(1<<16)
while time.time()<e: s.sendall(b)
s.close()" """); until(lambda: open(f'{T}/sink.log').read(), 10); return float(open(f'{T}/sink.log').read() or 0)
    elo('a', 'relay_max', '10'); v = speed(); result('the limit is kept, and is there to be used', 7 < v < 11.5, f'{v:.1f} of 10 Mbit/s'); result('and the friends stay connected', both('bridge') and ping_to('b', 'c') == 2)
    elo('a', 'relay_max', '0'); v = speed(); result('no limit', v > 40, f'{v:.0f} Mbit/s')
def part_meet():
    # Ana knows both. She tells one that the other looks for it, and carries nothing.
    H = {'pcfw': 1, 'v6': 1}; topo({'pcfw': 1}, H, H) # she is reached over IPv4: that stays when the IPv6 of Bob changes, as it does every day
    for s, n in (('a', 'Ana'), ('b', 'Bob'), ('c', 'Cid')): start(s, name=n); ready(s)
    elo('a', 'create', 'Casa'); join('b'); join('c'); t = until(lambda: both('IPv6'), 20); result('all connected', t is not None, f'{t}s')
    time.sleep(3)
    # Bob gets another address: his old one is gone at once, and Cid goes on calling there
    ns('pb', 'ip -6 addr del 2a00:b:1::10/64 dev eth0'); ns('pb', 'ip -6 addr add 2a00:b:1::11/64 dev eth0 nodad'); ns('pb', 'ip -6 route replace default via 2a00:b:1::1')
    ns('rb', f'nft insert rule inet r pass_ ip daddr {WAN["c"]} drop') # and only IPv6 is left between them
    t0 = time.time(); until(lambda: not pr('b', 'Cid')['up'], 12); t = until(lambda: pr('b', 'Cid')['up'] and pr('c', 'Bob')['up'] and ping_to('b', 'c') == 2, 40); d = time.time() - t0
    met = [f'met at Ana' in open(f'{T}/{s}.log').read() for s in 'bc']
    result('a new address: found again at once', t is not None and d < 20, f'{d:.0f}s {met}'); result('through Ana, who carried nothing', all(met) and st('a')['carrying'] == 0 and both('IPv6'), pr('b', 'Cid')['via'])
def part_meet_off():
    # who does not want to be a meeting point is none, and nobody carries: not connected, and Elo says why
    far(False); result('they heard of each other', until(lambda: all('met at Ana' in open(f'{T}/{s}.log').read() for s in 'bc'), 8) is not None); result('and nobody carries', not pr('b', 'Cid')['up'] and st('a')['carrying'] == 0)
    elo('a', 'meet', '0'); until(lambda: not pr('b', 'Ana')['meets']); n = [open(f'{T}/{s}.log').read().count('met at') for s in 'bc']
    for s in 'bc': elo(s, 'retry')
    time.sleep(9); result('turned off, no more', n == [open(f'{T}/{s}.log').read().count('met at') for s in 'bc'], str(n))
def says(s, n, t, every=.2):
    """What the list says about a friend for t seconds: [when it began, hint]"""
    t0 = time.time(); l = []
    while time.time() - t0 < t:
        h = pr(s, n)['hint']
        if not l or l[-1][1] != h: l.append((round(time.time() - t0, 1), h))
        time.sleep(every)
    return l
def part_no_way():
    # Both have Elo open, nothing opens between them and nobody lends the Internet: Elo tries everything, and only then says that it could not
    V = {'pcfw': 1, 'v6': 1}; far(False, B=V, C=V); [elo(s, 'retry') for s in 'bc']; l = says('b', 'Cid', 50); p = pr('b', 'Cid')
    result('trying until every way had its time, then: could not connect', [h for _, h in l] == ['connecting', 'no_way'] and 44 < l[1][0] < 47, str(l))
    result('the ways that were tried, and no answer', p.get('tried') == ['ipv6', 'ipv6-500', 'punch', 'ports', 'tcp'] and 'answered' not in p, str((p.get('tried'), p.get('answered'))))
    result('nothing of that for a friend who is connected', 'tried' not in pr('b', 'Ana'))
def part_off_on():
    # Disconnect and Connect is a new start: the list says that it is trying, and the ways have their turns again. Two people, with nobody to help
    topo({'pcfw': 1}, {'pcfw': 1})
    for x, y in ('ab', 'ba'): nft('r' + x, f"table inet wall {{ chain f {{ type filter hook forward priority -5; ip daddr {WAN[y]} tcp flags syn counter\n ip daddr {WAN[y]} drop\n}}\n}}")
    start('a', name='Ana'); start('b', name='Bob'); pair(); time.sleep(32)
    calls = lambda: int(re.search(r'packets (\d+)', ns('rb', 'nft list table inet wall')).group(1))
    was = pr('b', 'Ana').get('tried'); elo('b', 'off'); time.sleep(1); n = calls(); elo('b', 'on'); t0 = time.time(); l, first, soon = [], None, None
    while time.time() - t0 < 26:
        p = pr('b', 'Ana'); h = p['hint']
        if soon is None and time.time() - t0 > 4: soon = p.get('tried')
        if not l or l[-1] != h: l.append(h)
        if first is None and calls() > n: first = round(time.time() - t0, 1)
        time.sleep(.2)
    result('it says that it is trying', l in (['starting', 'connecting'], ['connecting']), str(l))
    result('TCP waits for its turn again', first is not None and 9 < first < 16, f'first call {first}s')
    result('and the ways tried are counted again', was == ['punch', 'ports', 'tcp'] and soon == ['punch'], f'{was} {soon}')
def part_wg_blocked():
    # The probes pass and WireGuard does not, as where an operator blocks it: a port did answer, and Elo does not deny that
    far(False, C={'pcfw': 1, 'v6': 1})
    for x, y in ('bc', 'cb'):
        ns('r' + x, 'nft delete table inet wall')
        nft('r' + x, f"table inet wall {{ chain f {{ type filter hook forward priority -5; ip daddr {WAN[y]} meta l4proto tcp drop\n ip daddr {WAN[y]} meta l4proto udp @th,64,32 {{ 0x01000000, 0x02000000, 0x03000000, 0x04000000 }} drop\n}}\n}}")
    [elo(s, 'retry') for s in 'bc']; l = says('b', 'Cid', 60); p = pr('b', 'Cid')
    result('a port answered, and still no connection', not p['up'] and p.get('answered') is True and p.get('tried', [None])[0] == 'punch', str((p['up'], p.get('tried'), p.get('answered'))))
    result('and it says so in the end', l[-1][1] == 'no_way' and l[-1][0] < 47, str(l))
def part_relay_old_end(): part_relay_old(True)
def part_relay_old(end=False):
    # OLD=an Elo before 0.21.0 in the middle: it would carry, but its person never said yes
    if 'OLD' not in os.environ: return result('needs OLD, nothing tested here', True)
    # end: also at one end, and that one does ask it
    three()
    for s in 'ac' if end else 'a': elo(s, 'quit'); time.sleep(.7); start(s, keep=True, elod=os.environ['OLD']); ready(s)
    for x, y in ('bc', 'cb'): nft('r' + x, f"table inet wall {{ chain f {{ type filter hook forward priority -5; ip daddr {WAN[y]} drop\n}}\n}}")
    join('b'); join('c'); t = until(lambda: pr('a', 'Bob')['up'] and pr('a', 'Cid')['up'], 30); time.sleep(35)
    result('an older Elo is not used', t is not None and not pr('b', 'Cid')['up'] and (end or st('a')['carrying'] == 0) and pr('b', 'Ana')['carry'] is None, st('a')['version'])
def part_bridge_hard(): part_bridge(True)
def part_bridge_ends():
    far()
    elo('a', 'relay', '0'); t = until(lambda: not pr('b', 'Cid')['up'] and not pr('c', 'Bob')['up'], 8); result('turned off, it stops at once', t is not None, f'{t}s')
    elo('a', 'relay', '1'); t = until(lambda: both('bridge')); result('and on again', t is not None, f'{t}s')
    elo('a', 'quit'); t = until(lambda: not pr('b', 'Cid')['up'] and not pr('c', 'Bob')['up'], 8); result('the bridge leaves', t is not None, f'{t}s')
    time.sleep(.8); start('a', keep=True); t = until(lambda: both('bridge'), 40); result('it comes back, still willing', st('a')['carry'] and t is not None and ping_to('b', 'c') == 2, f'{t}s')
    elo('c', 'quit'); t = until(lambda: pr('b', 'Cid')['hint'] == 'left', 5); result('goodbye over the bridge', t is not None, f'{t}s')
    time.sleep(.8); start('c', keep=True); t = until(lambda: both('bridge'), 40); result('back again', t is not None, f'{t}s')
def part_bridge_direct():
    ip = far()
    peer = pr('b', 'Cid')
    result('relay hides internal ports', peer.get('method') == 'relay' and 'localPort' not in peer and 'remotePort' not in peer)
    # the way opens: the direct path takes over and nothing breaks
    q = sp.Popen(f'exec ip netns exec pb ping -i.1 -w25 {ip}', shell=True, text=True, stdout=sp.PIPE); time.sleep(2)
    for x in 'bc': ns('r' + x, 'nft delete table inet wall')
    t = until(lambda: both('IPv4'), 60); out = q.communicate()[0]; lost = int(re.search(r'(\d+) packets transmitted, (\d+)', out).group(1)) - out.count('bytes from')
    result('a direct path takes over', t is not None and both('IPv4') and ping_to('b', 'c') == 2, f"{t}s, {lost} pings lost"); result('without a gap', lost < 12, str(lost))
    peer = pr('b', 'Cid')
    result('direct ports replace the relay', peer.get('localPort') == st('b')['port'] and peer.get('remotePort') == st('c')['port'])
    result('and what failed before is forgotten', 'tried' not in peer)
    elo('c', 'quit'); until(lambda: not pr('b', 'Cid')['up'], 5); l = pr('b', 'Cid').get('tried') or []; result('also when that connection is lost', 'tcp' not in l, str(l))
def one_home(apart=True, turns=True, C=None):
    """Ana and Bob behind the same router. apart: like the guests of a Wi-Fi or a
    virtual machine on macvtap, each one only sees the router. turns: whether the
    router sends back a packet for the network that it came from."""
    topo({'pcfw': 1}, {'pcfw': 1}, C)
    ns('pb', 'ip link del eth0'); link('ra', 'lanb', 'pb', 'eth0')
    for c in ('link set lan down', 'link set lan name lana', 'addr flush dev lana', 'link add lan type bridge', 'link set lana master lan', 'link set lanb master lan',
              'link set lana up', 'link set lanb up', 'addr add 192.168.1.1/24 dev lan', 'link set lan up'): ns('ra', 'ip ' + c)
    if apart: [ns('ra', f'bridge link set dev {i} isolated on') for i in ('lana', 'lanb')]
    if not turns: nft('ra', 'table inet stubborn { chain f { type filter hook forward priority -5; iifname lan oifname lan drop\n}\n}')
    for c in ('addr add 192.168.1.11/24 dev eth0', 'link set eth0 up', 'route add default via 192.168.1.1'): ns('pb', 'ip ' + c)
    time.sleep(.3)
def hit(s, sig): next(p for p in reversed(procs) if f'{T}/{s}.sock ' in p.args and p.poll() is None).send_signal(sig) # only the one of this run
def by_router(s): return 'to 192.168.1.' in ns('p' + s, 'ip rule') # the rule of Elo: only its own packets
def part_behind():
    # only the router reaches both: it takes the packets from one to the other
    one_home(); result('they cannot see each other', 'bytes from' not in ns('pa', 'ping -c2 -i.2 -W1 192.168.1.11', ok=False))
    start('a', name='Ana'); start('b', name='Bob'); ready('a'), ready('b'); elo('a', 'create', 'Casa'); n = net('a')['id']
    ns('pa', f"nft insert rule inet pcfw i udp dport {st('a')['port']} accept") # what elo-firewall does
    elo('b', 'paste', invite('b')); t = until(lambda: net('a')['asks'], 14); result('the request gets there without a reply code', t is not None, f'{t}s')
    if t is None: elo('a', 'paste', net('b')['code'])
    result('and the guest knows that', until(lambda: net('b')['heard'], 8) is not None)
    elo('a', 'admit', n, net('a')['asks'][0]['id']); ok = lambda: pr('a', 'Bob')['via'] == 'router' == pr('b', 'Ana')['via']
    t = until(ok, 15); result('connected through the router', t is not None, f"{t}s {pr('a', 'Bob')['via']} {pr('b', 'Ana')['via']}")
    if t is None: return
    result('data both ways', ping_to('a', 'b') == 2 == ping_to('b', 'a')); ip = st('b')['ip']
    result('method and ports through the router', pr('a', 'Bob').get('method') == 'router' and pr('a', 'Bob').get('remotePort') == st('b')['port'])
    result('other programs go the usual way', 'via' not in ns('pa', 'ip route get 192.168.1.11'))
    # "you could go straight there", says the router, also when it is not so
    mac = {s: re.search(r'ether (\S+)', ns('p' + s, 'ip link show eth0')).group(1) for s in 'ab'}
    ns('pa', f"ip neigh replace 192.168.1.11 lladdr {mac['b']} dev eth0 nud permanent"); ns('pb', f"ip neigh replace 192.168.1.10 lladdr {mac['a']} dev eth0 nud permanent")
    got = ns('pa', f'ping -c40 -i.1 -W1 {ip}', ok=False).count('bytes from'); said = int(re.search(r'IcmpOutRedirects\s+(\d+)', ns('ra', 'nstat -az IcmpOutRedirects')).group(1))
    result('a router that says "go straight" is not believed', said > 0 and got == 40 and ok(), f'{said} times, {got} of 40')
    for s in 'ab': ns('p' + s, 'ip neigh flush all nud permanent')
    hit('a', 9); time.sleep(.5); result('a crash leaves the rule', by_router('a')); start('a', keep=True); result('and the next start takes it away', not by_router('a'))
    t = until(ok, 30); result('back after the crash', t is not None and ping_to('a', 'b') == 2, f'{t}s')
    for s in 'ab': elo(s, 'quit')
    time.sleep(1); left = [ns('p' + s, 'ip rule | grep -c 47710; ip route show table 47710', ok=False).strip() for s in 'ab']; result('nothing left behind', left == ['0', '0'], str(left))
def part_behind_first():
    # two PCs that do see each other: straight, also when one of them was already trying the router
    one_home(apart=False); start('a', name='Ana'); start('b', name='Bob'); pair(); ok = lambda: pr('a', 'Bob')['via'] == 'LAN' == pr('b', 'Ana')['via']
    t = until(ok, 10); result('straight', t is not None and t < 3, f"{t}s {pr('a', 'Bob')['via']}"); result('and no rule for that', not by_router('a') and not by_router('b'))
    for s in 'ab': elo(s, 'quit')
    time.sleep(.7); start('a', keep=True); result('alone, it tries the router', until(lambda: by_router('a'), 12) is not None); time.sleep(9)
    start('b', keep=True); t = until(ok, 12); result('the friend comes: straight again', t is not None and not by_router('a') and not by_router('b'), f"{t}s {pr('a', 'Bob')['via']}")
    for wait in (2, 5):
        elo('b', 'quit'); time.sleep(wait); start('b', keep=True); t = until(lambda: ok() and not by_router('a') and not by_router('b'), 12)
        result(f'also when it was away for {wait} s', t is not None and ping_to('a', 'b') == 2, f"{t}s {pr('a', 'Bob')['via']} {pr('b', 'Ana')['via']}")
def part_behind_no():
    # a router that does not send it back: the next ways get their turn, up to a friend of both
    one_home(turns=False, C={'pcfw': 1})
    for s, n in (('a', 'Ana'), ('b', 'Bob'), ('c', 'Cid')): start(s, name=n); ready(s)
    elo('c', 'relay', '1'); elo('c', 'create', 'Casa'); join('a', 'c'); join('b', 'c'); ok = lambda: pr('a', 'Bob')['bridge'] == 'Cid' == pr('b', 'Ana')['bridge']
    t = until(ok, 40); result('the friend carries', t is not None and ping_to('a', 'b') == 2, f"{t}s {pr('a', 'Bob')['via']}")
    l = pr('a', 'Bob').get('tried'); result('both ways at home were tried', l and l[:2] == ['lan', 'router'], str(l))
    result('and the rule goes away', until(lambda: not by_router('a') and not by_router('b'), 15) is not None)
def part_order():
    # the best way first; the next one only when it had its time
    V = {'pcfw': 1, 'v6': 1}; topo(V, V); nft('inet', f"table inet see {{ chain f {{ type filter hook forward priority -5; ip saddr {WAN['a']} ip daddr {WAN['b']} udp length 64 counter\n}}\n}}")
    seen = lambda: int(re.search(r'packets (\d+)', ns('inet', 'nft list table inet see')).group(1))
    start('a', name='Ana'); start('b', name='Bob'); pair(); r = wait_up(15); time.sleep(1); result('IPv6 before IPv4', bool(r) and r[1]['via'] == 'IPv6', f"{r and round(r[0], 1)}s"); result('IPv4 was not even tried', seen() == 0, f'{seen()} packets')
    for s in 'ab': elo(s, 'quit')
    time.sleep(.7); nft('inet', 'table inet no6 { chain f { type filter hook forward priority -5; meta nfproto ipv6 udp dport != 3478 udp sport != 3478 drop\n}\n}')
    for s in 'ab': start(s, keep=True)
    r = wait_up(20); result('IPv6 shut: IPv4 gets its turn', bool(r) and r[1]['via'] == 'IPv4' and r[0] < 9 and seen() > 0, f"{r and round(r[0], 1)}s")
def part_bridge_stuck():
    # the Elo in the middle hangs, its tunnels do not: the bridge is over, and nobody should think that it works
    far(); result('over the bridge', until(lambda: both('bridge')) is not None); hit('a', 19)
    t = until(lambda: not pr('b', 'Cid')['up'] and not pr('c', 'Bob')['up'], 60); result('noticed', t is not None and t < 25, f'{t}s')
    hit('a', 18); t = until(lambda: both('bridge'), 40); result('and used again when it wakes up', t is not None and ping_to('b', 'c') == 2, f'{t}s')
    time.sleep(35); result('a quiet bridge stays', both('bridge') and pr('b', 'Cid')['for'] > 30, str(pr('b', 'Cid').get('for')))
def part_lossy():
    # one packet in seven gets lost: the lists and what each Elo can do arrive all the same
    three()
    for r_ in 'abc': nft('r' + r_, 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 7 drop\n}\n}')
    join('b'); t = meet('ab', 70); result('two meet', bool(t), f'{t and round(t, 1)}s'); join('c'); t0 = time.time(); e = t0 + 75 # a second attempt comes after 42 s
    good = lambda s: (n := net(s)) and n['state'] == 'member' and len(n['members']) == 2 and sum(p['up'] and p['chat'] and bool(p['ver']) for p in st(s)['peers']) == 2
    while time.time() < e and not all(good(s) for s in 'abc'): time.sleep(.2)
    result('the third too, with the lists and the chat', all(good(s) for s in 'abc'), f'{time.time() - t0:.1f}s ' + ('' if all(good(s) for s in 'abc') else str([(s, net(s)['state'], len(net(s)['members']), [(p['up'], p['chat'], p['ver']) for p in st(s)['peers']]) for s in 'abc'])))
def part_two_nets():
    # Ana owns one network with Bob and another one with Cid: Bob and Cid never meet
    three(); join('b'); elo('a', 'create', 'Trabalho'); join('c', i=1)
    time.sleep(4); result('two networks stay apart', len(st('b')['peers']) == 1 == len(st('c')['peers']) and sum(p['up'] for p in st('a')['peers']) == 2)
    ns('pa', 'sysctl -qw net.ipv4.ip_forward=1'); ns('pc', f"ip route add {st('b')['ip']} via {st('a')['ip']}", ok=False)
    result('and not through the PC in the middle', ping_to('c', 'b') == 0)
    elo('a', 'leave', net('a', 0)['id']); time.sleep(1); result('closing a network frees its members', net('b')['state'] == 'out' and not st('b')['peers'] and len(st('a')['peers']) == 1)
def part_paused():
    # Ana is in a network with Bob and Cid and in another one with Cid only. She turns the first one off here.
    three(); join('b'); join('c'); elo('a', 'create', 'Trabalho'); one, two = (n['id'] for n in st('a')['nets'])
    r = meet('abc', 25); code = elo('a', 'invite', two, st('c')['code']).split()[-1]; elo('c', 'paste', code); time.sleep(1); ask = st('a')['nets'][1]['asks']
    if ask: elo('a', 'admit', two, ask[0]['id'])
    t = until(lambda: len(st('c')['nets']) == 2 and net('c', 1)['state'] == 'member', 15); result('two networks, one friend in both', bool(r) and t is not None, f'{t}s')
    see = lambda s, name: next((p['up'] for p in st(s)['peers'] if p['name'] == name), None)
    ip, bob = st('a')['ip'], st('b')['ip']
    elo('a', 'pause', one, '1'); t = until(lambda: not see('b', 'Ana'), 5)
    result('turned off: Bob sees that she left', t is not None and net('b')['state'] == 'member', f'{t}s')
    result('and does not reach her', ping_to('b', 'a') == 0 and see('a', 'Bob') is None and net('a')['state'] == 'paused' and net('a')['others'] == 2)
    result('Cid stays, by the other network', ping_to('c', 'a') == 2 and see('a', 'Cid')); result('Bob and Cid go on without her', ping_to('b', 'c') == 2)
    result('no invitations meanwhile', elo('a', 'invite', one, st('b')['code'], ok=False) == 'err paused\n')
    time.sleep(6); result('it stays off', not see('b', 'Ana') and len(st('a')['peers']) == 1 and net('b')['state'] == 'member' and ping_to('c', 'a') == 2)
    elo('a', 'quit'); time.sleep(.6); start('a', keep=True); time.sleep(4)
    result('also after a restart', net('a')['state'] == 'paused' and not see('b', 'Ana') and see('a', 'Bob') is None and st('a')['ip'] == ip)
    # nobody else tells her where Bob is: what she knew before has to be enough
    elo('c', 'quit'); elo('a', 'pause', one, '0'); t = until(lambda: see('b', 'Ana') and see('a', 'Bob'), 25)
    result('turned on: together again without a new invitation', t is not None and net('a')['state'] == 'member' and len(net('a')['members']) == 2 and ping_to('a', 'b') == 2 and st('b')['ip'] == bob, f'{t}s')
    result('wrong orders change nothing', elo('a', 'pause', 'ffffffff', '1', ok=False) == 'err unknown\n' == elo('a', 'pause', one, ok=False) and net('a')['state'] == 'member')
def part_reach():
    # the owner has an open port: the invitation is enough, the owner just says yes
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob'); j = ready('a'); ready('b')
    nft('ra', f'table inet z {{ chain d {{ type nat hook prerouting priority -99; iifname wan udp dport {j["port"]} dnat ip to 192.168.1.10; }}\n}}')
    nft('pa', f'insert rule inet pcfw i udp dport {j["port"]} accept')
    ns('ra', 'nft insert rule inet r in_ accept'); elo('a', 'create', 'Aberta')
    red = 'ee2266' * 96**2; photo_command('b', 'photo set ' + red)
    elo('b', 'paste', invite('b')); time.sleep(3)
    k = net('a')['asks']; result('request arrives by itself', len(k) == 1 and k[0]['name'] == 'Bob', str(k)); result('nobody is in before the yes', not st('a')['peers'])
    result('with the photo, before the yes', k and k[0]['photo'] == st('b')['photo'] and photo_command('a', 'photo get ' + k[0]['photo']) == 'pic ' + red)
    result('and the new member knows that it arrived', net('b')['heard'])
    result('no tunnel before the yes', 'peer' not in (sh('ip netns exec pa wg show elowg0 2>/dev/null', ok=False) or '') and check_ping() == 0)
    if k: elo('a', 'admit', net('a')['id'], k[0]['id'])
    t = meet('ab', 15); w = time.time()
    while net('b')['state'] != 'member' and time.time() - w < 4: time.sleep(.1)
    result('one yes and connected', bool(t) and net('b')['state'] == 'member', f'{t and round(t, 1)}s, list {time.time() - w:.1f}s later')
def raw(code):
    import base64
    b = code[4:].upper(); return base64.b32decode(b + '=' * (-len(b) % 8))
def part_knock():
    # nobody has an open port: the reply code, and then the photo and the name before the yes
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob'); ready('a'), ready('b'); elo('a', 'create', 'Fechada')
    red = '2255ee' * 96**2; photo_command('b', 'photo set ' + red); elo('b', 'paste', invite('b')); time.sleep(4)
    result('no request arrives by itself, and the new member does not know of any', not net('a')['asks'] and not net('b')['heard'] and net('b')['asked'] >= 3)
    elo('a', 'paste', net('b')['code']); k = net('a')['asks']; result('the reply shows who it is, and lets nobody in', len(k) == 1 and k[0]['name'] == 'Bob' and not st('a')['peers'], str(k))
    e = time.time() + 12
    while time.time() < e and not net('a')['asks'][0]['photo']: time.sleep(.1)
    k = net('a')['asks'][0]; result('the photo comes before the yes', k['photo'] == st('b')['photo'] and photo_command('a', 'photo get ' + k['photo']) == 'pic ' + red, f'{12 - e + time.time():.1f}s'); result('the new member knows', net('b')['heard'])
    elo('a', 'refuse', net('a')['id'], k['id']); time.sleep(2.5); result('a no is a no, also when the request comes again', not net('a')['asks'] and not st('a')['peers'] and check_ping() == 0)
    elo('a', 'paste', net('b')['code']); elo('a', 'admit', net('a')['id'], net('a')['asks'][0]['id']); t = meet('ab', 15); result('the owner changes the mind', bool(t) and st('a')['peers'][0]['photo'] == k['photo'], f'{t and round(t, 1)}s')
def part_secret():
    # the codes: who can read them, and for how long
    three(); r = lambda s, c: elo(s, 'paste', c, ok=False).strip(); inv = lambda c: elo('a', 'invite', net('a')['id'], c, ok=False).strip()
    b, c = st('b')['code'], st('c')['code']; result('every PC has its own code', b != c and len(raw(b)) == 37, b)
    i = inv(b); x = raw(i); port = st('a')['port'].to_bytes(2, 'big'); hidden = [b'Ana', 'Sexta'.encode(), bytes([5, 5, 5, 5]), bytes([192, 168, 1, 10]), port]
    result('nothing in the invitation can be read', not any(h in x[:-4] for h in hidden), str([h for h in hidden if h in x])); result('and it is never the same', inv(b) != i)
    result('another PC cannot open it', r('c', i) == 'err other_code' and not st('c')['nets']); result('not even the owner', r('a', i) == 'err other_code')
    result('the code in the wrong place', r('a', b) == 'err is_code' and inv(st('a')['code']) == 'err own_code' and inv(i) == 'err not_code' and inv('elo-abc') == 'err code')
    zero = __import__('base64').b32encode((z := bytes([4]) + bytes(32)) + __import__('hashlib').blake2b(z, digest_size=4).digest()).decode().lower().rstrip('='); result('a key that is none is refused', inv('elo-' + zero) == 'err code')
    elo('b', 'quit'); time.sleep(.8); start('b', keep=True); ready('b'); n = st('b')['code']
    result('a new code each time Elo opens', n != b); result('and an invitation for the one of before is dead', r('b', i) == 'err other_code' and not st('b')['nets'])
    result('no code is saved', not any(raw(v)[1:33].hex() in open(f'{T}/b.state').read() for v in (b, n)))
    elo('b', 'paste', inv(n)); rep = net('b')['code']; y = raw(rep); result('nothing in the reply can be read', not any(h in y[:-4] for h in (b'Bob', bytes([6, 6, 6, 6]), bytes([192, 168, 1, 10]))))
    elo('b', 'quit'); time.sleep(.8); start('b', keep=True); ready('b'); result('who already asked can restart', net('b')['state'] == 'joining' and elo('a', 'paste', net('b')['code']) == 'ok\n' and net('a')['asks'][0]['name'] == 'Bob')
    elo('a', 'admit', net('a')['id'], net('a')['asks'][0]['id']); result('and gets in', bool(meet('ab', 15)))
def part_update():
    # two that are friends since before, and one updates, then the other: OLD=path of the elod of before
    old = os.environ['OLD']; topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana', elod=old); start('b', name='Bob', elod=old); ready('a'), ready('b'); leaked = befriend()
    result('friends with the old one', bool(wait_up(20))); was = [(st(s)['ip'], net(s)['id'], net(s)['members']) for s in 'ab']
    for s in 'ab':
        elo(s, 'quit'); time.sleep(.8); start(s, keep=True); r_ = wait_up(25); result(f'{s} updates and nothing changes', bool(r_) and check_ping() == 3 and [(st(x)['ip'], net(x)['id'], net(x)['members']) for x in 'ab'] == was, f'{r_ and round(r_[0], 1)}s')
    if not leaked: return
    elo('b', 'leave', net('b')['id']); time.sleep(1); elo('b', 'paste', leaked); result('an old invitation that leaked lets nobody in', elo('a', 'paste', net('b')['code'], ok=False) == 'err old\n' and not net('a')['asks'])
def part_fraud():
    three(); join('b'); meet('ab', 15); w = time.time()
    while net('b')['state'] != 'member' and time.time() - w < 4: time.sleep(.1) # the list comes a moment after the connection
    r = lambda s, c: elo(s, 'paste', c, ok=False).strip()
    result('member again', r('b', invite('b')) == 'err already')
    elo('c', 'paste', invite('c')); rep = net('c')['code']; result('reply on the wrong side', r('c', rep) == 'err own_reply'); result('reply to a stranger', r('b', rep).startswith('err'))
    elo('a', 'reinvite', net('a')['id']); result('old invitation is dead', r('a', rep) == 'err old')
    # Bob changes his copy of the list to let Cid in: the signature is gone
    elo('b', 'quit'); time.sleep(.5); txt = open(f'{T}/b.state').read()
    ros = next(l for l in txt.split('\n') if l.startswith('roster ')); h = ros.split()[1]; bad = h[:-140] + ('0' if h[-140] != '0' else '1') + h[-139:]
    open(f'{T}/b.state', 'w').write(txt.replace(h, bad)); start('b', keep=True); time.sleep(1)
    result('changed list is refused', 'damaged' in open(f'{T}/b.log').read() and not st('b')['peers'])
def part_voices():
    up()
    run = sp.run(['env', '-u', 'DISPLAY', '-u', 'WAYLAND_DISPLAY', 'QT_QPA_PLATFORM=' + SCREEN,
                  f'{os.path.dirname(ELOD)}/t_voice', f'{T}/a.sock', f'{T}/b.sock'])
    result('voice windows end well', run.returncode == 0)

def part_group():
    # the chat, the call and the screen of a network with three PCs, and a stranger
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20)
    W = {s: Win(s) for s in 'abc'}; n = net('a')['id']; ids = {p['name']: p['id'] for s in 'abc' for p in st(s)['peers']}
    g = lambda w: next(x for x in w.now['nets'] if x['id'] == n)['group']
    says = lambda w: [json.loads(l[6:]) for l in w.said if l.startswith('group {')]
    def texts(w):
        seen = {}
        for m in says(w): seen[m['peer'] + m['key']] = m['text']
        return list(seen.values())
    A, B, C = W['a'], W['b'], W['c']
    result('all three know it', all(w.until(lambda w: g(w)['can'] == 2, 8) for w in W.values()))
    tray = {}
    for s in 'bc': tray[s] = socket.socket(socket.AF_UNIX); tray[s].settimeout(3); tray[s].connect(f'{T}/{s}.sock'); tray[s].sendall(b'tray\n'); tray[s].recv(999)
    odd = 'oi "gente" \\\\ \\n fim 😄'
    A.ask(f'gsay {n} {odd}'); result('a message reaches both', all(w.until(lambda w: texts(w) == ['oi "gente" \\ \n fim 😄']) for w in (B, C)), str(texts(B)))
    result('and says from whom', says(B)[0]['name'] == 'Ana' and says(B)[0]['peer'] == ids['Ana'] and not says(B)[0]['mine'])
    result('and the sender knows', bool(A.until(lambda w: [m for m in says(w) if m['state'] == 'sent'])))
    r = tray['b'].recv(9999).decode(); result('notice with the name of the network', f'msg {n}\tSexta à noite\tAna: oi' in r, repr(r))
    unread = lambda w: next(x for x in w.now['nets'] if x['id'] == n)['unread']
    result('counted until it is read', B.until(lambda w: unread(w) == 1)); B.ask('reading ' + n); result('and then no more', B.until(lambda w: unread(w) == 0)); B.ask('reading ')
    for r_ in 'abc': nft('r' + r_, 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 15 drop\n}\n}')
    many = [f'linha {i}' for i in range(12)]; lines = lambda w: [t for t in texts(w) if t.startswith('linha')]
    for m in many: A.ask(f'gsay {n} {m}')
    result('bad line: all, once, in order, for both', all(w.until(lambda w: lines(w) == many, 25) for w in (B, C)), str((texts(B), texts(C), [m['state'] for m in says(A)][-20:])))
    for r_ in 'abc': ns('r' + r_, 'nft delete table inet bad')
    result('a new window sees it all', len(texts(Win('b').hear(.5))) == 13)
    bad = (A.ask(f'gsay {n}  '), A.ask('gsay 00000000 x'), A.ask('gcall 00000000'), A.ask(f'gshare {n} zz 1'), A.ask(f'gtake {n} x'), A.ask('gfoo')); result('bad orders', bad == ('err empty', 'err unknown', 'err unknown', 'err command', 'err command', 'err unknown'), str(bad))
    # the call
    heard = lambda w, who: any(l.startswith('gaudio ' + who + ' ') for l in w.said)
    for t_ in tray.values():
        t_.settimeout(.3)
        try: t_.recv(9999)
        except OSError: pass
        t_.settimeout(4)
    result('starts', A.ask('gcall ' + n) == 'ok'); result('rings at both', all(('ring ' + n + '\tSexta') in tray[s].recv(9999).decode() for s in 'bc') and B.until(lambda w: g(w)['ring']) and C.until(lambda w: g(w)['ring']))
    A.k.sendall(b'gaudio 00000000112233\n'); B.hear(.3); result('nobody hears before the yes', not heard(B, ids['Ana']) and not heard(C.hear(.1), ids['Ana']))
    C.ask('gdecline ' + n); result('who says no stops ringing', C.until(lambda w: not g(w)['ring']) and 'hush' in tray['c'].recv(999).decode())
    result('the other joins', B.ask('gcall ' + n) == 'ok' and A.until(lambda w: g(w)['who'] == [ids['Bob']]) and B.until(lambda w: g(w)['who'] == [ids['Ana']]))
    C.hear(2.5); result('no second ring for the same call', not g(C)['ring'] and sorted(g(C)['who']) == sorted([ids['Ana'], ids['Bob']]))
    A.said.clear(), B.said.clear(), C.said.clear(); A.k.sendall(b'gaudio 00000001112233\n'); B.k.sendall(b'gaudio 00000001445566\n')
    result('voice both ways', B.until(lambda w: heard(w, ids['Ana'])) and A.until(lambda w: heard(w, ids['Bob']))); C.hear(.3)
    result('and not to who is outside', not heard(C, ids['Ana']) and not heard(C, ids['Bob'])); C.k.sendall(b'gaudio 00000001778899\n'); A.hear(.3)
    result('who is outside cannot speak', not heard(A, ids['Cid'])); extra = Win('a'); extra.k.sendall(b'gaudio 00000002778899\n'); B.said.clear(); B.hear(.3); result('nor another window', not heard(B, ids['Ana'])); extra.k.close()
    result('no private call meanwhile', A.ask('voice dial ' + ids['Bob']) == 'err busy')
    C.ask('voice dial ' + ids['Bob']); result('who calls one of them hears busy', bool(C.until(lambda w: any(l.startswith('voice busy') for l in w.said))))
    for t_ in tray.values():
        t_.settimeout(.2)
        try: t_.recv(9999)
        except OSError: pass
        t_.settimeout(3)
    B.ask('reading ' + n); result('comes in later', C.ask('gcall ' + n) == 'ok' and all(w.until(lambda w: len(g(w)['who']) == 2) for w in W.values()))
    came = lambda w, who: f'joined {n} {ids[who]}' in w.said
    result('who is in the call hears that he came, once', came(A, 'Cid') and came(B, 'Cid') and B.hear(2.3).said.count(f'joined {n} {ids["Cid"]}') == 1, str([l for l in B.said if l.startswith('joined')]))
    result('and he hears of nobody: they were there', not any(l.startswith('joined') for l in C.said)); r = tray['b'].recv(9999).decode()
    result('the icon plays it, without a notice in front of that chat', f'joined 0 {n}\tCid\tSexta à noite\t3\n' in r, repr(r)); B.ask('reading ')
    B.ask('tell joined 0'); C.ask('gleave'); B.until(lambda w: len(g(w)['who']) == 1); C.ask('gcall ' + n); B.until(lambda w: len(g(w)['who']) == 2); B.hear(.3)
    try: r = tray['b'].recv(9999).decode()
    except OSError: r = ''
    result('turned off: the icon stays silent, the chat still says it', 'joined' not in r and came(B, 'Cid') and B.now['tell'] == {'online': True, 'joined': False}, repr(r))
    B.ask('tell joined 1'); C.ask('gleave'); B.until(lambda w: len(g(w)['who']) == 1); C.ask('gcall ' + n); B.until(lambda w: len(g(w)['who']) == 2); r = tray['b'].recv(9999).decode() + (B.hear(.3), '')[1]
    result('with another window in front: also the notice', f'joined 1 {n}\tCid\tSexta à noite\t3\n' in r, repr(r)); A.until(lambda w: len(g(w)['who']) == 2)
    result('bad orders for the notices', B.ask('tell x 1') == 'err command' and B.ask('tell online 2') == 'err command')
    A.ask('gleave'); result('goes on without who started it', B.until(lambda w: g(w)['who'] == [ids['Cid']]) and C.until(lambda w: g(w)['who'] == [ids['Bob']]) and not g(A)['in'])
    B.said.clear(); C.k.sendall(b'gaudio 00000009112233\n'); result('the others still hear each other', bool(B.until(lambda w: heard(w, ids['Cid']))))
    # the screen, also for who is not in the call
    result('one shows the screen', B.ask(f'gshare {n} 00000000000000b1 2') == 'ok' and A.until(lambda w: g(w)['screens'] == [{'peer': ids['Bob'], 'key': '00000000000000b1', 'what': 2}]))
    C.until(lambda w: g(w)['screens']); keys = lambda w: sorted(x['key'][-2:] for x in g(w)['screens'])
    result('another one at the same time', C.ask(f'gshare {n} 00000000000000c1 0') == 'ok' and A.until(lambda w: keys(w) == ['b1', 'c1']) and B.until(lambda w: keys(w) == ['c1']) and keys(C) == ['b1'], str((keys(A), keys(B), keys(C))))
    result('one each', C.ask(f'gshare {n} 00000000000000c2 0') == 'err busy')
    A.k.sendall((f'gtake {n} {ids["Bob"]} 00000000000000b1 7003 ' + 'cd' * 16 + f'\ngtake {n} {ids["Cid"]} 00000000000000c1 7004 ' + 'ef' * 16 + '\n').encode())
    result('both asked for in one breath, both hear of it', bool(B.until(lambda w: f'gwatch {ids["Ana"]} 7003 ' + 'cd' * 16 in w.said)) and bool(C.until(lambda w: f'gwatch {ids["Ana"]} 7004 ' + 'ef' * 16 in w.said)))
    C.ask('gunshare'); result('one ends, the other goes on', A.until(lambda w: keys(w) == ['b1']))
    bg('pa', 'python3 -m http.server 7001', 'h.log'); time.sleep(.5); a = st('a')['ip']; dial = lambda s: ns('p' + s, f"""python3 -c "import socket;s=socket.socket();s.settimeout(1);\ntry: s.connect(('{a}',7001)); print('open')\nexcept Exception: print('shut')" """).strip()
    result('nothing is open before', dial('b') == 'shut'); result('wrong screen', A.ask(f'gtake {n} {ids["Bob"]} 00000000000000b2 7001 ' + 'ab' * 16) == 'err gone')
    result('one asks to watch', A.ask(f'gtake {n} {ids["Bob"]} 00000000000000b1 7001 ' + 'ab' * 16) == 'ok' and B.until(lambda w: f'gwatch {ids["Ana"]} 7001 ' + 'ab' * 16 in w.said)); B.hear(1)
    result('told once', sum(l.startswith(f'gwatch {ids["Ana"]} 7001 ') for l in B.said) == 1); result('the port opens for that friend only', (dial('b'), dial('c')) == ('open', 'shut'))
    B.ask('gunshare'); result('the screen ends, the call does not', A.until(lambda w: not g(w)['screens']) and C.until(lambda w: g(w)['who'] == [ids['Bob']]))
    # two start at the same moment
    for w in (B, C): w.ask('gleave')
    result('over for all', all(w.until(lambda w: not g(w)['who'] and not g(w)['in']) for w in W.values()))
    A.k.sendall(f'gcall {n}\n'.encode()); B.k.sendall(f'gcall {n}\n'.encode()); ok = A.until(lambda w: g(w)['who'] == [ids['Bob']]) and B.until(lambda w: g(w)['who'] == [ids['Ana']]); A.hear(2.2); B.said.clear(); A.k.sendall(b'gaudio 00000003112233\n')
    result('two calls at once become one', ok and B.until(lambda w: heard(w, ids['Ana'])))
    B.k.close(); result('a window that closes leaves', A.until(lambda w: not g(w)['who'])); B = W['b'] = Win('b')
    A.ask('gleave'); A.ask('gcall ' + n); A.hear(.5); procs_c = st('c'); elo('c', 'kick', n, 'x', ok=False)
    # thrown out: neither hears nor speaks any more
    C.ask('gcall ' + n); A.until(lambda w: g(w)['who'] == [ids['Cid']]); elo('a', 'kick', n, ids['Cid']); result('kicked: out of the call at once', A.until(lambda w: not g(w)['who']) and C.until(lambda w: any(l.startswith('gend call lost') for l in w.said)))
    A.said.clear(); C.k.sendall(b'gaudio 00000007112233\n' + f'gsay {n} still here\n'.encode()); A.hear(.5); result('and heard no more', not heard(A, ids['Cid']) and 'still here' not in texts(A))
    B.ask('gcall ' + n); A.until(lambda w: g(w)['who'] == [ids['Bob']]); elo('b', 'off'); result('disconnecting leaves', A.until(lambda w: not g(w)['who']) and not elo('a', 'gsay', n, 'x', ok=False).startswith('ok'))
def part_icon():
    # what the icon in the tray is told: 1 in a call, 2 this screen is shown
    up(); A, B = Win('a'), Win('b'); toB, toA = (w.now['peers'][0]['id'] for w in (A, B)); n = net('a')['id']; K = {}; seen = {}
    for s in 'ab': K[s] = socket.socket(socket.AF_UNIX); K[s].connect(f'{T}/{s}.sock'); K[s].sendall(b'tray\n'); K[s].settimeout(.1)
    def is_(a, b, t=4):
        e = time.time() + t
        while time.time() < e:
            for s in 'ab':
                try: got = [l for l in K[s].recv(9999).decode().split('\n') if l.startswith('state ')]
                except TimeoutError: got = []
                if got: seen[s] = int(got[-1].split()[4])
            A.hear(.01), B.hear(.01)
            if seen == {'a': a, 'b': b}: return True
    result('icon: nothing yet', is_(0, 0)); A.until(lambda w: w.now['peers'][0]['voice']); A.ask('voice dial ' + toB); tag = B.until(lambda w: next((l.split()[-1] for l in w.said if l.startswith('voice incoming')), None))
    result('icon: only ringing is no call', not is_(1, 0, 1) and seen == {'a': 0, 'b': 0}, str(seen)); B.ask('voice answer ' + str(tag)); result('icon: a call, on both sides', is_(1, 1), str(seen))
    k = '00000000000000d1'; A.ask(f'share {toB} {k} 0'); result('icon: only offered, nothing is shown', not is_(3, 1, 1) and seen == {'a': 1, 'b': 1}, str(seen))
    B.ask(f'take {toA} {k} 7001 ' + 'ab' * 16); result('icon: call and screen, only for who shows it', is_(3, 1), str(seen))
    A.ask('voice end ' + str(tag)); result('icon: only the screen', is_(2, 0), str(seen)); A.ask(f'drop {toB} {k}'); result('icon: over', is_(0, 0), str(seen))
    A.ask('gcall ' + n); result('icon: a group call', is_(1, 0), str(seen)); B.ask('gcall ' + n); B.ask(f'gshare {n} 00000000000000d2 0'); result('icon: a screen in the group', is_(1, 3), str(seen))
    B.k.close(); B = Win('b'); result('icon: the window that shares closes', is_(1, 0), str(seen)); A.ask('gleave'); result('icon: out of the group call', is_(0, 0), str(seen))
def part_gfiles():
    # a file for everybody of a network: who wants it asks for a copy, the others are left alone
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20)
    W = {s: Win(s) for s in 'abc'}; n = net('a')['id']; ids = {p['name']: p['id'] for s in 'abc' for p in st(s)['peers']}; ia, ib, ic = ids['Ana'], ids['Bob'], ids['Cid']
    A, B, C = W['a'], W['b'], W['c']; result('files: all three are there', all(w.until(lambda w: next(x for x in w.now['nets'] if x['id'] == n)['group']['can'] == 2, 8) for w in W.values()))
    f = lambda w, k: w.group.get(k, {})
    is_ = lambda w, k, s: bool(w.until(lambda w: f(w, k).get('state') == s, 8))
    tray = socket.socket(socket.AF_UNIX); tray.settimeout(3); tray.connect(f'{T}/b.sock'); tray.sendall(b'tray\n'); tray.recv(999)
    k = '00000000000000f1'; t = 'ab' * 16
    A.ask(f'goffer {n} {k} 5 ../../fim "de" semana.mp4'); result('files: both are asked', is_(B, k, 'wait') and is_(C, k, 'wait') and f(B, k)['file'] == 'fim _de_ semana.mp4' and f(B, k)['size'] == 5 and f(B, k)['peer'] == ia, str(f(B, k)))
    result('files: who offers knows how many', is_(A, k, 'sent') and f(A, k)['reach'] == 2, str(f(A, k)))
    r = tray.recv(9999).decode(); result('files: the notice says it is a file', f'file {n}\tSexta à noite\tAna: fim _de_' in r, repr(r))
    B.ask(f'gsay {n} depois'); result('files: messages go on', bool(A.until(lambda w: 'depois' in ''.join(w.said))))
    bg('pb', 'python3 -m http.server 7001', 'g.log'); time.sleep(.6); b = st('b')['ip']; result('files: nothing is open before the yes', tcp_try(b, 7001) == 'shut')
    result('files: Bob wants it', B.ask(f'gfetch {n} {ia} {k} 7001 {t}') == 'ok' and is_(B, k, 'going') and bool(A.until(lambda w: f'gwant {ib} {n} {k} 7001 {t}' in w.said)), str([l for l in A.said if l.startswith('gwant')]))
    A.hear(1); result('files: the port opens for who has it', tcp_try(b, 7001) == 'open'); result('files: asked once', sum(l.startswith('gwant') for l in A.said) == 1); result('files: Cid is left alone', f(C, k)['state'] == 'wait' and not any('gwant' in l for l in C.said))
    B.ask(f'gfiled {n} {ia} {k} 1'); B.ask(f'gpath {n} {ia} {k} /home/bob/fim "de" \\ semana.mp4'); result('files: done, and where it is', is_(B, k, 'done') and f(B, k)['path'] == '/home/bob/fim "de" \\ semana.mp4', str(f(B, k)))
    N = Win('b'); N.hear(.5); result('files: a window that opens later knows it too', f(N, k).get('path', '').startswith('/home/bob/') and f(N, k)['state'] == 'done'); result('files: nobody else hears where', 'path' not in f(A, k) and 'path' not in f(C, k))
    C.ask(f'gdrop {n} {ia} {k}'); result('files: Cid says no', is_(C, k, 'refused') and C.ask(f'gfetch {n} {ia} {k} 7001 {t}') == 'err gone')
    k = '00000000000000f2'; A.ask(f'goffer {n} {k} 9 b.zip'); is_(C, k, 'wait'); C.ask(f'gfetch {n} {ia} {k} 7001 ' + 'cd' * 16); C.ask(f'gfiled {n} {ia} {k} 0'); result('files: one that did not finish', is_(C, k, 'failed')); result('files: can be fetched again', C.ask(f'gfetch {n} {ia} {k} 7001 ' + 'ce' * 16) == 'ok' and bool(A.until(lambda w: any('ce' * 16 in l for l in w.said))))
    A.ask(f'gunoffer {n} {k}'); result('files: taken back', is_(A, k, 'gone') and is_(B, k, 'gone') and is_(C, k, 'gone') and B.ask(f'gfetch {n} {ia} {k} 7001 {t}') == 'err gone')
    k = '00000000000000f3'; B.ask(f'goffer {n} {k} 9 c.zip'); is_(A, k, 'wait'); result('files: nobody takes back what is of another', A.ask(f'gunoffer {n} {k}') == 'err gone' and A.ask(f'gfiled {n} {ib} {k} 1') == 'ok' and f(A.hear(.3), k)['state'] == 'wait')
    B.k.close(); result('files: the window that has it closes', is_(A, k, 'gone') and is_(C, k, 'gone'))
    bad = (A.ask(f'goffer {n} zz 5 x'), A.ask(f'goffer {n} {k} 5'), A.ask(f'gfetch {n} {ib} 0000000000000001 1 x'), A.ask(f'gpath {n} {ib} {k} '), A.ask(f'gfiled {n} x')); result('files: bad orders', bad == ('err command', 'err command', 'err gone', 'err command', 'err command'), str(bad))
    elo('c', 'off'); k = '00000000000000f4'; until(lambda: not pr('a', 'Cid')['up']); A.ask(f'goffer {n} {k} 1 d.txt'); elo('b', 'off'); elo('c', 'on'); until(lambda: pr('a', 'Cid')['up']); result('files: to who is there, no more', is_(A, k, 'part') or f(A, k)['state'] in ('sent', 'lost'), str(f(A, k)))

def part_group_bridge():
    # Bob and Cid only reach each other through Ana; then the way opens in the middle of the call
    far(); n = net('b')['id']; B, C = Win('b'), Win('c'); ib, ic = pr('c', 'Bob')['id'], pr('b', 'Cid')['id']
    g = lambda w: next(x for x in w.now['nets'] if x['id'] == n)['group']
    result('group: all three are there', all(w.until(lambda w: g(w)['can'] == 2, 10) for w in (B, C)))
    B.ask(f'gsay {n} pela ponte'); result('group: a message over the bridge', bool(C.until(lambda w: 'pela ponte' in ''.join(w.said))) and bool(B.until(lambda w: '"state":"sent"' in ''.join(w.said))))
    B.ask('gcall ' + n); result('group: rings over the bridge', bool(C.until(lambda w: g(w)['ring']))); C.ask('gcall ' + n)
    result('group: both in the call', bool(B.until(lambda w: g(w)['who'] == [ic]) and C.until(lambda w: g(w)['who'] == [ib])))
    result('group: a screen over the bridge', B.ask(f'gshare {n} 00000000000000b1 0') == 'ok' and bool(C.until(lambda w: g(w)['screens'])) and C.ask(f'gtake {n} {ib} 00000000000000b1 7001 ' + 'cd' * 16) == 'ok' and bool(B.until(lambda w: any(l.startswith(f'gwatch {ic} 7001') for l in w.said))))
    C.said.clear(); sent, t0, at = 0, time.time(), None; steady = True
    while time.time() - t0 < 60 and (at is None or time.time() - at < 3):
        if sent == 100: [ns('r' + x, 'nft delete table inet wall') for x in 'bc']
        B.k.sendall(b'gaudio %08x112233\n' % sent); sent += 1; time.sleep(.02)
        if sent % 25 == 0:
            B.hear(.001), C.hear(.001); steady &= g(B)['who'] == [ic] and g(C)['who'] == [ib]
            if at is None and both('IPv4'): at = time.time()
    C.hear(.5); got = len({l.split()[2][:8] for l in C.said if l.startswith(f'gaudio {ib} ')})
    result('group: the direct path takes over during the call', at is not None and steady, f'{at and round(at - t0, 1)}s'); result('group: and the voice goes on', sent - got < 50, f'{sent - got} of {sent} lost')

def part_online():
    # a friend comes online: one notice, but none for who was there when this PC connected
    three(); t0 = time.time(); k = socket.socket(socket.AF_UNIX); k.connect(f'{T}/a.sock'); k.sendall(b'tray\n'); k.settimeout(.2); got = []
    def hear(t):
        e = time.time() + t
        while time.time() < e:
            try: got.extend(l for l in k.recv(9999).decode().split('\n') if l.startswith(('online', 'up ')))
            except OSError: pass
        return got
    join('b'); meet('ab', 15); result('nothing while this PC just connected', not hear(3), str(got)); hear(max(0, 63 - (time.time() - t0)))
    join('c'); meet('abc', 20); hear(4); i = pr('a', 'Cid')['id']; result('one that comes later is announced', got == [f'online 1 1 {i}\tCid\tSexta à noite'], str(got))
    elo('c', 'off'); until(lambda: not pr('a', 'Cid')['up']); elo('c', 'on'); until(lambda: pr('a', 'Cid')['up']); hear(3); result('not again when it was only gone for a moment', len(got) == 1, str(got))

def part_muted():
    # Bob wants no notices of this network. Cid does.
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20); W = {s: Win(s) for s in 'abc'}; n = net('a')['id']; tray = {}
    g = lambda w: next(x for x in w.now['nets'] if x['id'] == n)
    for w in W.values(): w.until(lambda w: g(w)['group']['can'] == 2, 8)
    for s in 'bc': tray[s] = socket.socket(socket.AF_UNIX); tray[s].connect(f'{T}/{s}.sock'); tray[s].sendall(b'tray\n')
    def heard(s, t=1.5):
        out, end = '', time.time() + t; tray[s].settimeout(.2)
        while time.time() < end:
            try: out += tray[s].recv(9999).decode()
            except OSError: pass
        return out
    heard('b', .3), heard('c', .3)
    result('turned off', W['b'].ask(f'mute {n} 1') == 'ok' and W['b'].until(lambda w: g(w)['mute']) and not g(W['a'])['mute'])
    W['a'].ask(f'gsay {n} oi'); b, c = heard('b'), heard('c'); result('a message: no notice here, but it is there to read', 'msg ' not in b and 'msg ' in c and W['b'].until(lambda w: g(w)['unread'] == 1), repr(b))
    W['a'].ask(f'gcall {n}'); b, c = heard('b'), heard('c'); result('a call does not ring here, and can be joined', 'ring ' not in b and 'ring ' in c and W['b'].until(lambda w: len(g(w)['group']['who']) == 1) and not g(W['b'])['group']['ring'], repr(b)); W['a'].ask('gleave')
    W['a'].ask(f'gshare {n} 00000000000000b1 2'); b, c = heard('b'), heard('c'); result('a shared screen is not announced here', 'screen ' not in b and 'screen ' in c, repr(b)); W['a'].ask('gunshare')
    i = st('b')['peers'][0]['id']; a = pr('b', 'Ana')['id']; elo('a', 'say', next(p['id'] for p in st('a')['peers'] if p['name'] == 'Bob'), 'só para você'); result('what a friend writes only to me still comes', f'msg {a}' in heard('b'))
    elo('b', 'quit'); time.sleep(.6); start('b', keep=True); meet('ab', 15); result('also after a restart', net('b')['mute'])
    result('and on again', elo('b', 'mute', n, '0') == 'ok\n' and not net('b')['mute']); result('bad orders', elo('b', 'mute', n, ok=False) == 'err unknown\n' == elo('b', 'mute', 'ffffffff', '1', ok=False))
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
    of = lambda w, n: next((p for p in w.now.get('peers', []) if p['name'] == n), {}); lets = lambda s='b': (pr(s, 'Ana').get('lets') or {}); bare = lambda l: sorted(x.split('@')[0] for x in l); said = lambda s, w: [l for l in tray[s].hear(.3).said if l.startswith(w)]
    result('ask: at first nothing is open, and it is said', until(lambda: 'lets' in pr('b', 'Ana') and 'lets' in pr('a', 'Bob'), 8) is not None and lets() == {'every': False, 'ports': []}, str(lets()))
    elo('a', 'allow', 'tcp/25565'); elo('a', 'access', 'allow', 'tcp/8000@30', 'Bob'); result('ask: Bob hears what is open for him', until(lambda: bare(lets().get('ports', [])) == ['tcp/25565', 'tcp/8000'], 5) is not None and abs(int([x for x in lets()['ports'] if '@' in x][0].split('@')[1]) - time.time() - 1800) < 61, str(lets()))
    result('ask: and Cid only his', until(lambda: lets('c').get('ports') == ['tcp/25565'], 3) is not None, str(lets('c')))
    elo('a', 'open', '1'); t = until(lambda: lets().get('every'), 5); elo('a', 'open', '0'); result('ask: also when everything is', t is not None and until(lambda: lets().get('every') is False, 5) is not None)
    elo('a', 'deny', 'tcp/25565'); elo('a', 'access', 'deny', 'tcp/8000', 'Bob'); until(lambda: lets()['ports'] == [], 5)
    result('ask: a request', B.ask(f'access ask tcp/8000@60 {ia}') == 'ok' and A.until(lambda w: of(w, 'Bob').get('wants', {}).get('ports') == ['tcp/8000'] and of(w, 'Bob')['wants']['minutes'] == 60, 5) and of(B.hear(.3), 'Ana').get('asked') == {'no': False, 'minutes': 60, 'ports': ['tcp/8000']}, str(of(A, 'Bob').get('wants')))
    result('ask: one notice, and nothing opens by itself', said('a', 'wants') == [f'wants {ib}\tBob\tTCP 8000'] and not to('b', 8000)); seq = of(A, 'Bob')['wants']['seq']
    result('ask: a yes to something else is none', A.ask(f'access yes {seq + 1} {ib}') == 'err gone' and A.ask(f'access yes {seq} {ic}') == 'err gone' and not to('b', 8000))
    result('ask: yes', A.ask(f'access yes {seq} {ib}') == 'ok' and to('b', 8000) and not to('c', 8000) and B.until(lambda w: bare(of(w, 'Ana').get('lets', {}).get('ports', [])) == ['tcp/8000'] and 'asked' not in of(w, 'Ana'), 5) and said('b', 'given') == [f'given {ia}\tAna\tTCP 8000'] and 3500 < int(pr('a', 'Bob')['access']['ports'][0].split('@')[1]) - time.time() < 3601)
    B.ask(f'access ask both/3389,22 {ia}'); A.until(lambda w: 'wants' in of(w, 'Bob'), 5); old = of(A, 'Bob')['wants']['seq']; B.ask(f'access ask 1-65535 {ia}'); A.until(lambda w: of(w, 'Bob')['wants']['seq'] != old, 5)
    result('ask: another request in its place, and the yes was to the first', A.ask(f'access yes {old} {ib}') == 'err gone' and of(A, 'Bob')['wants']['ports'] == ['both/1-65535'] and bare(pr('a', 'Bob')['access']['ports']) == ['tcp/8000'])
    result('ask: never mind', B.ask(f'access unask - {ia}') == 'ok' and A.until(lambda w: 'wants' not in of(w, 'Bob'), 5) and 'asked' not in of(B.hear(.3), 'Ana'))
    B.ask(f'access ask tcp/22 {ia}'); A.until(lambda w: 'wants' in of(w, 'Bob'), 5); tray['b'].said.clear(); r = A.ask(f'access no {of(A, "Bob")["wants"]["seq"]} {ib}'); result('ask: no', r == 'ok' and B.until(lambda w: of(w, 'Ana').get('asked', {}).get('no'), 5) and said('b', 'denied') == [f'denied {ia}\tAna\tTCP 22'] and B.ask(f'access ask tcp/22 {ia}') == 'err refused')
    tray['a'].said.clear(); B.ask(f'access unask - {ia}'); B.ask(f'access ask tcp/80 {ia}'); result('ask: after a no there is no other question', B.until(lambda w: of(w, 'Ana').get('asked', {}).get('no'), 5) and not said('a', 'wants') and 'wants' not in of(A.hear(.5), 'Bob'))
    for r_ in 'abc': nft('r' + r_, 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 16 drop\n}\n}')
    elo('a', 'allow', 'tcp/4000-4010'); elo('c', 'access', 'ask', 'both/3389', 'Ana'); result('ask: with 30% lost', until(lambda: 'tcp/4000-4010' in lets()['ports'] and lets('c').get('ports') == ['tcp/4000-4010'] and 'wants' in pr('a', 'Cid'), 40) is not None, str((lets(), lets('c'))))
    for r_ in 'abc': ns('r' + r_, 'nft delete table inet bad')
    elo('c', 'off'); result('ask: who goes away asks for nothing', until(lambda: 'wants' not in pr('a', 'Cid'), 10) is not None); elo('c', 'on'); result('ask: and goes on when back', until(lambda: 'wants' in pr('a', 'Cid'), 40) is not None and until(lambda: 'lets' in pr('c', 'Ana'), 8) is not None)
    bad = [B.ask('access ' + x) for x in (f'ask tcp/0 {ia}', f'ask x {ia}', 'ask tcp/1 ffffffff', f'ask 1,2,3,4,5,6,7,8,9 {ia}', f'yes 1 {ia}', f'no x {ia}', 'yes 1', f'ask tcp/1@0 {ia}')]; result('ask: wrong orders', bad == ['err port', 'err port', 'err unknown', 'err full', 'err gone', 'err gone', 'err command', 'err command'], str(bad))
    elo('a', 'off'); time.sleep(1); result('ask: not to who is away', B.ask(f'access ask tcp/1 {ia}') == 'err not_up')
def part_mixed():
    # Ana has Enlace, and Bob has Elo: ELO and ELO_AT=b. Cid has Enlace too
    if os.environ.get('ELO_AT') != 'b': return result('mixed: needs an Elo, see tests/compat.sh', True)
    three(); join('b'); join('c'); meet('abc', 25); time.sleep(3); a = st('a')['ip']; to, talk, alive = access_tools(a); A, B, C = Win('a'), Win('b'), Win('c'); bob, cid = pr('a', 'Bob'), pr('a', 'Cid'); ib = bob['id']
    result('mixed: who is what', 'enlace' not in st('b') and 'enlace' not in bob and cid.get('enlace') == st('c')['enlace'] and pr('c', 'Ana')['enlace'] == st('a')['enlace'], str((bob.get('enlace'), cid.get('enlace'))))
    result('mixed: Elo hears of the Elo that is inside', pr('b', 'Ana')['ver'] == st('a')['version'] and pr('a', 'Bob')['ver'] == st('b')['version'], st('b')['version'])
    result('mixed: nothing is asked of who has Elo', 'opens' not in bob and 'lets' not in bob and A.ask('access ask tcp/22 ' + ib) == 'err no_access' and 'lets' in cid)
    elo('a', 'access', 'allow', 'tcp/8000', 'Bob'); t = talk('b'); time.sleep(.6); live = alive(t); elo('a', 'access', 'deny', 'tcp/8000', 'Bob'); time.sleep(.3); result('mixed: the ports work with who has Elo', live and not alive(t) and not to('b', 8000))
    elo('a', 'allow', '8001'); elo('a', 'access', 'everybody', '0', 'Bob'); result('mixed: also held back', not to('b', 8001) and to('c', 8001))
    r = B.ask('say ' + pr('b', 'Ana')['id'] + ' oi') == 'ok' and A.until(lambda w: w.texts() == ['oi']); result('mixed: the chat goes on', bool(r) and pr('b', 'Ana')['up'])
    elo('a', 'access', 'block', '1', 'Bob'); r = until(lambda: not pr('b', 'Ana')['up'], 40); elo('a', 'access', 'block', '0', 'Bob'); w = until(lambda: pr('b', 'Ana')['up'], 60); result('mixed: blocked, he sees her offline, and then not', r is not None and w is not None, str((r, w)))
    # Cid goes from Enlace to Elo and back, with the same settings
    for old in (True, False):
        elo('c', 'quit'); time.sleep(.6); start('c', keep=True, elod=os.environ['ELO'] if old else None); w = until(lambda: pr('a', 'Cid')['up'] and ('enlace' in pr('a', 'Cid')) == (not old), 40); result('mixed: Cid changes to Elo' if old else 'mixed: and back to Enlace', bool(w) and len(st('c')['nets']) == 1)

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
def part_access_window():
    up(); r = sp.run(['ip', 'netns', 'exec', 'pa', f'{os.path.dirname(ELOD)}/t_access', f'{T}/a.sock', f'{T}/b.sock'], env={**os.environ, 'QT_QPA_PLATFORM': SCREEN, 'LANG': 'en_US.UTF-8', 'ASAN_OPTIONS': 'detect_leaks=0'}, text=True, capture_output=True)
    print(r.stdout + r.stderr[-3000:], end=''); result('access: the windows end well', r.returncode == 0)
def part_access_file():
    # a file takes longer than its door is open, and a game longer than the search
    a, b = up(); open(f'{T}/echo2.py', 'w').write(ECHO); open(f'{T}/talk.py', 'w').write(TALK); bg('pb', f'python3 {T}/echo2.py 7001', 'e.log'); time.sleep(.5); A, B = Win('a'), Win('b')
    ia, ib = st('b')['peers'][0]['id'], st('a')['peers'][0]['id']; until(lambda: st('a')['peers'][0]['chat'] and st('b')['peers'][0]['chat'], 8); A.ask(f'offer {ib} 00000000000000a1 9 x.zip'); B.until(lambda w: '00000000000000a1' in w.chat)
    result('access: a file is accepted, and its door opens', tcp_try(b, 7001) == 'shut' and B.ask(f'take {ia} 00000000000000a1 7001 ' + 'cd' * 16) == 'ok')
    bg('pa', f'python3 {T}/talk.py tcp {b} 7001', 'f.log'); size = lambda f: os.path.getsize(f'{T}/{f}')
    ns('pb', f"""python3 -c "import socket
s=socket.socket(type=socket.SOCK_DGRAM); s.setsockopt(1,6,1); s.bind(('',27015)); s.sendto(b'?',('10.66.255.255',27016))\""""); bg('pb', f'python3 {T}/echo2.py 27015', 'g.log'); time.sleep(.5); bg('pa', f'python3 {T}/talk.py udp {b} 27015', 'h.log')
    time.sleep(3); elo('b', 'access', 'everybody', '0', 'Ana'); time.sleep(20); n = size('h.log'); time.sleep(1); result('access: the game goes on after the search', size('h.log') > n + 2)
    elo('b', 'allow', 'tcp/1'); time.sleep(75); n = size('f.log'); time.sleep(1); result('access: the file after its door closed, and after new rules', size('f.log') > n + 2 and tcp_try(b, 7001) == 'shut')
def part_plugins():
    # the same plugin on two PCs finds itself: only the service, the window is a script
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20); A, B, C = Win('a'), Win('b'), Win('c')
    ia, ib, ic = pr('b', 'Ana')['id'], pr('a', 'Bob')['id'], pr('a', 'Cid')['id']; x, y, z = 'aa' * 8, 'bb' * 8, 'cc' * 8; tok = 'cd' * 16
    heard = lambda w: [l for l in w.said if l.startswith(('plug ', 'door '))]
    first = lambda me, him: int(me < him)
    result('plugins: with nothing on, nothing is said', A.ask(f'plugins {x} {y}') == 'ok' and not heard(B.hear(3)) and not heard(C.hear(.1)) and not heard(A.hear(.1)))
    result('plugins: each hears who has the same one', B.ask(f'plugins {z} {x}') == 'ok' and A.until(lambda w: heard(w) == [f'plug {x} {ib} 1 {first(ia, ib)}'], 5) and B.until(lambda w: heard(w) == [f'plug {x} {ia} 1 {first(ib, ia)}'], 5), str((heard(A), heard(B))))
    result('plugins: and nobody else does', not heard(C.hear(.3)))
    (P, ip, Q, iq, q) = (A, ia, B, ib, 'b') if ia < ib else (B, ib, A, ia, 'a')
    result('plugins: a door for that friend', P.ask(f'plugin {x} {iq} 7001 {tok}') == 'ok' and Q.until(lambda w: f'door {x} {ip} 7001 {tok}' in w.said, 5), str(heard(Q)))
    bg('p' + ('a' if P is A else 'b'), 'python3 -m http.server 7001', 'g.log'); time.sleep(.6); to = st('a' if P is A else 'b')['ip']
    result('plugins: which only that friend can call', tcp_try(to, 7001) == 'open' if q == 'b' else sp.run(f"ip netns exec pa curl -s -m3 -o /dev/null http://{to}:7001/", shell=True).returncode == 0)
    result('plugins: and not another one', sp.run(f"ip netns exec pc curl -s -m3 -o /dev/null http://{to}:7001/", shell=True).returncode != 0)
    result('plugins: the other side opens none', Q.ask(f'plugin {x} {ip} 7001 {tok}') == 'ok' and not any(l.startswith('door') for l in P.hear(1).said))
    result('plugins: not for one that the friend has not', P.ask(f'plugin {y if P is A else z} {iq} 7001 {tok}') == 'err gone' and P.ask(f'plugin {x} {ic} 7001 {tok}') == 'err gone')
    bad = [A.ask(l) for l in ('plugins x', f'plugins {x}{x}', f'plugins {x},{y}', 'plugins ' + ' '.join([x] * 17), f'plugin {x} {ib} 0 {tok}', f'plugin {x} {ib} 70000 {tok}', f'plugin {x} {ib} 7001 {tok}ff', f'plugin {x} {ib}', 'plugin')]
    result('plugins: bad orders', set(bad) == {'err command'}, str(bad))
    C.ask(f'plugins {y} {x}'); result('plugins: a third one', A.until(lambda w: f'plug {y} {ic} 1 {first(ia, ic)}' in w.said and f'plug {x} {ic} 1 {first(ia, ic)}' in w.said, 5) and B.until(lambda w: f'plug {x} {ic} 1 {first(ib, ic)}' in w.said, 5))
    A.said.clear(), B.said.clear(); A.ask(f'plugins {y} {x} {z}'); result('plugins: one more, and only the news is told', A.until(lambda w: f'plug {z} {ib} 1 {first(ia, ib)}' in w.said, 5) and len(heard(A.hear(1))) == 1 and heard(B.hear(.1)) == [f'plug {z} {ia} 1 {first(ib, ia)}'], str((heard(A), heard(B))))
    for r_ in 'abc': nft('r' + r_, 'table inet bad { chain f { type filter hook forward priority -5; meta l4proto udp numgen random mod 100 < 16 drop\n}\n}') # two of them on the way: 30%
    A.said.clear(), B.said.clear(), C.said.clear(); A.ask('plugins'); result('plugins: off, also with 30% lost', B.until(lambda w: f'plug {x} {ia} 0 {first(ib, ia)}' in w.said and f'plug {z} {ia} 0 {first(ib, ia)}' in w.said, 40) and C.until(lambda w: f'plug {x} {ia} 0 {first(ic, ia)}' in w.said, 40), str(heard(B)))
    A.ask(f'plugins {x}'); result('plugins: on again, with 30% lost', A.until(lambda w: {f'plug {x} {ib} 1 {first(ia, ib)}', f'plug {x} {ic} 1 {first(ia, ic)}'} <= set(w.said), 40) and B.until(lambda w: f'plug {x} {ia} 1 {first(ib, ia)}' in w.said, 40), str(heard(A)))
    for r_ in 'abc': ns('r' + r_, 'nft delete table inet bad')
    N = Win('a'); result('plugins: another window without any changes nothing', N.ask('plugins') == 'ok' and not heard(B.hear(1))[len(heard(B)):]); N.k.close()
    B.said.clear(); A.k.close(); result('plugins: the window ends, and the friends hear it', B.until(lambda w: f'plug {x} {ia} 0 {first(ib, ia)}' in w.said, 8), str(heard(B)))
    B.said.clear(); elo('c', 'off'); result('plugins: a friend leaves', B.until(lambda w: f'plug {x} {ic} 0 {first(ib, ic)}' in w.said, 15), str(heard(B)))
    elo('c', 'on'); result('plugins: and comes back', B.until(lambda w: f'plug {x} {ic} 1 {first(ib, ic)}' in w.said, 30), str(heard(B)))
    elo('c', 'quit'); time.sleep(.6); start('c', keep=True); meet('bc', 20); B.said.clear(); result('plugins: after a restart it has none', not any(' 1 ' in l for l in heard(B.hear(2)))); C = Win('c'); C.ask(f'plugins {x}'); result('plugins: until its window says so', B.until(lambda w: f'plug {x} {ic} 1 {first(ib, ic)}' in w.said, 10), str(heard(B)))
    B.said.clear(); elo('c', 'leave', net('c')['id']); result('plugins: one that leaves the network has none', B.until(lambda w: f'plug {x} {ic} 0 {first(ib, ic)}' in w.said, 10), str(heard(B)))
def part_plugin_windows():
    # three windows, each in its own PC, with one plugin that all of them have
    if not os.path.exists(os.path.dirname(ELOD) + '/plugin_talk'): return result('plugin windows: only from a checkout of the repository', True)
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20); here = os.path.dirname(ELOD); import hashlib
    d = os.environ.get('TMPDIR', '/tmp') + f'/elo-plugins.{os.getpid()}'; q = []; os.makedirs(d); prog = open(f'{here}/plugin_talk', 'rb').read()
    words = lambda t: {'en': t, 'pt': t}
    for n in ('talk', 'crash'):
        o = {'id': n, 'version': '1.0.0', 'api': 2, 'name': words(n), 'about': words('For the tests.'), 'author': 'tests', 'license': 'GPL-3.0-or-later', 'uses': ['friends'], 'platforms': ['linux-x86_64'],
             'settings': [{'key': 'do', 'type': 'text', 'name': words('What'), 'default': n}, {'key': 'send', 'type': 'number', 'min': 0, 'max': 999, 'name': words('MB'), 'default': 0}],
             'files': {'linux-x86_64': {'at': 0, 'size': len(prog), 'sha256': hashlib.sha256(prog).hexdigest()}}}
        open(f'{d}/{n}.eloplugin', 'wb').write(b'EloPlugin 1\n' + json.dumps(o).encode() + b'\n' + prog)
    for s, who in (('b', 'bob'), ('c', 'cid'), ('a', 'ana')):
        os.makedirs(f'{d}/{who}'); q.append(sp.Popen(f'exec ip netns exec p{s} env -u DISPLAY -u WAYLAND_DISPLAY ASAN_OPTIONS=detect_leaks=0 HOME={d}/{who} XDG_CONFIG_HOME={d}/{who}/c XDG_DATA_HOME={d}/{who}/d QT_QPA_PLATFORM={SCREEN} {here}/t_link {T}/{s}.sock {who} {d}/{who} {d}/talk.eloplugin {d}/crash.eloplugin', shell=True, text=True, stdout=sp.PIPE, stderr=sp.STDOUT))
    end = time.time() + 150
    for p in reversed(q):
        try: said = p.communicate(timeout=max(1, end - time.time()))[0]
        except sp.TimeoutExpired: p.kill(); said = p.communicate()[0] + 'took too long\n'
        print(said, end='', flush=True); result('plugin window ends well', p.returncode == 0)
    sh(f'rm -rf {d}')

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

def part_groups():
    # three windows, each in its own PC; the last one has 4 Mbit/s down
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20); ns('rc', 'tc qdisc add dev lan root netem rate 4mbit delay 20ms limit 60')
    d = os.environ.get('TMPDIR', '/tmp') + f'/elo-group.{os.getpid()}'; q = []
    for s, who in (('b', 'bob'), ('c', 'cid'), ('a', 'ana')):
        os.makedirs(f'{d}/{who}'); q.append(sp.Popen(f'exec ip netns exec p{s} env -u DISPLAY -u WAYLAND_DISPLAY ASAN_OPTIONS=detect_leaks=0 {'FAST=1' if who == 'ana' else ''} LANG=en_US.UTF-8 HOME={d}/{who} XDG_CONFIG_HOME={d}/{who} QT_QPA_PLATFORM={SCREEN} {os.path.dirname(ELOD)}/t_group {T}/{s}.sock {who} {d}/{who}', shell=True, text=True, stdout=sp.PIPE, stderr=sp.STDOUT))
    end = time.time() + 100
    for p in reversed(q):
        try: said = p.communicate(timeout=max(1, end - time.time()))[0]
        except sp.TimeoutExpired: p.kill(); said = p.communicate()[0] + 'took too long\n'
        print(said, end='', flush=True); result('group window ends well', p.returncode == 0)
    sh(f'rm -rf {d}')

def part_files():
    # three windows, each in its own PC, with files for all of them
    three(); join('b'); meet('ab', 15); join('c'); meet('abc', 20); here = os.path.dirname(ELOD)
    d = os.environ.get('TMPDIR', '/tmp') + f'/elo-files.{os.getpid()}'; q = []
    for s, who in (('b', 'bob'), ('c', 'cid'), ('a', 'ana')):
        os.makedirs(f'{d}/{who}/run', 0o700); q.append(sp.Popen(f'exec ip netns exec p{s} env -u DISPLAY -u WAYLAND_DISPLAY -u PULSE_SERVER ASAN_OPTIONS=detect_leaks=0 LANG=en_US.UTF-8 XDG_RUNTIME_DIR={d}/{who}/run HOME={d}/{who} XDG_CONFIG_HOME={d}/{who} QT_QPA_PLATFORM={SCREEN} {here}/t_files {T}/{s}.sock {who} {d}/{who} {here}/samples', shell=True, text=True, stdout=sp.PIPE, stderr=sp.STDOUT))
    end = time.time() + 100
    for p in reversed(q):
        try: said = p.communicate(timeout=max(1, end - time.time()))[0]
        except sp.TimeoutExpired: p.kill(); said = p.communicate()[0] + 'took too long\n'
        print(said, end='', flush=True); result('files window ends well', p.returncode == 0)
    sh(f'rm -rf {d}')

def part_window(blocked=False):
    topo({'pcfw': 1}, {'pcfw': 1})
    if blocked:
        nft('inet', 'table inet wall { chain f { type filter hook forward priority -5; policy drop; }\n}')
    start('a', name='Ana'); start('b', name='Bob')
    run = sp.run(['env', '-u', 'DISPLAY', '-u', 'WAYLAND_DISPLAY', 'LANG=en_US.UTF-8', 'QT_QPA_PLATFORM=' + SCREEN,
                  f'{os.path.dirname(ELOD)}/t_window', f'{T}/a.sock', f'{T}/b.sock'] + (['blocked'] if blocked else []))
    result('windows end well', run.returncode == 0)
def part_window_confirm(): part_window(True)
def part_talk():
    # two windows, each in its own PC: they write to each other and send files
    up(); d = os.environ.get('TMPDIR', '/tmp') + f'/elo-talk.{os.getpid()}'; q = []
    for s, who in (('b', 'bob'), ('a', 'ana')):
        os.makedirs(f'{d}/{who}'); q.append(sp.Popen(f'exec ip netns exec p{s} env -u DISPLAY -u WAYLAND_DISPLAY ASAN_OPTIONS=detect_leaks=0 LANG=en_US.UTF-8 HOME={d}/{who} XDG_CONFIG_HOME={d}/{who} QT_QPA_PLATFORM={SCREEN} {os.path.dirname(ELOD)}/t_chat {T}/{s}.sock {who} {d}/{who}', shell=True, text=True, stdout=sp.PIPE, stderr=sp.STDOUT))
    os.symlink(f'{d}/bob/got', f'{d}/ana/got')
    for p in reversed(q): print(p.communicate(timeout=100)[0], end='', flush=True); result('window ends well', p.returncode == 0)
    sh(f'rm -rf {d}')
def part_screen(narrow=False, fast=False):
    # one shows the screen, the other watches it and reads how late it is
    up(); d = os.environ.get('TMPDIR', '/tmp') + f'/elo-screen.{os.getpid()}'; q = []
    if narrow: # a poor connection: 6 Mbit/s up, 25 ms each way, one packet in a hundred lost
        for r in ('ra', 'rb'): ns(r, 'tc qdisc add dev wan root netem rate 6mbit delay 25ms loss 1% limit 60')
    for s, who in (('b', 'bob'), ('a', 'ana')):
        os.makedirs(f'{d}/{who}'); q.append(sp.Popen(f'exec ip netns exec p{s} env -u DISPLAY -u WAYLAND_DISPLAY {"NARROW=1" if narrow else "FAST=1" if fast else ""} ASAN_OPTIONS=detect_leaks=0 LANG=en_US.UTF-8 HOME={d}/{who} XDG_CONFIG_HOME={d}/{who} QT_QPA_PLATFORM={SCREEN} {os.path.dirname(ELOD)}/t_screen {T}/{s}.sock {who} {d}/{who}', shell=True, text=True, stdout=sp.PIPE, stderr=sp.STDOUT))
    for p in reversed(q): print(p.communicate(timeout=100)[0], end='', flush=True); result('screen window ends well', p.returncode == 0)
    sh(f'rm -rf {d}')
def part_slow(): part_screen(True)
def part_fast(): part_screen(fast=True)
def part_moved():
    # a new local address: the router keeps the old port for the old one, so
    # this PC gets another public port and the friend still calls the old one
    up()
    ns('pa', 'ip addr del 192.168.1.10/24 dev eth0'); ns('pa', 'ip addr add 192.168.1.33/24 dev eth0'); ns('pa', 'ip route add default via 192.168.1.1')
    t = time.time(); time.sleep(6)
    while time.time() - t < 220 and check_ping() != 3: time.sleep(2)
    result('new address, same codes', check_ping() == 3, f'{time.time() - t:.0f}s')
def renews(ip):
    # the temporary IPv6 address of a PC gives its place to a new one, as it
    # does every day: whether its friend stayed there all the time
    p = sp.Popen(f'exec ip netns exec pa ping -i.1 -W1 {ip}', shell=True, text=True, stdout=sp.PIPE); time.sleep(1); seen = []
    for n in (11, 12):
        ns('pa', f'ip -6 addr add 2a00:a:1::{n}/64 dev eth0 nodad'); ns('pa', f'ip -6 addr change 2a00:a:1::{n - 1}/64 dev eth0 preferred_lft 0')
        t = time.time()
        while time.time() - t < 6: time.sleep(.2); seen.append(all(st(s)['peers'][0]['up'] for s in 'ab'))
    p.send_signal(2); t = p.communicate()[0]; n = re.search(r'(\d+) packets transmitted, (\d+)', t)
    return all(seen) and n.group(1) == n.group(2), t.split('\n')[-3]
def part_renewed():
    # the old one still works, and nobody notices anything
    H = {'pcfw': 1, 'v6': 1}; a, b = up(H, H); time.sleep(3); ok, t = renews(b)
    result('a renewed address drops nobody', ok and pr('a', 'Bob')['via'] == 'IPv6', t)
    result('nobody was connected again', open(f'{T}/a.log').read().count('Bob: connected') == 1 and open(f'{T}/b.log').read().count('Ana: connected') == 1)
    # and the friend was told, over the connection that is still there
    result('the friend knows the new one', '2a00000a000100000000000000000012' in open(f'{T}/b.state').read())
    elo('b', 'quit'); time.sleep(.5); start('b', keep=True); r = wait_up(20); result('and finds this PC again', bool(r) and check_ping() == 3, f'{r and round(r[0], 1)}s')
def part_renewed4():
    # a friend without IPv6 has nothing to do with that. The tunnel of Windows
    # always leaves by the newest address, and has to know the difference.
    a, b = up({'pcfw': 1, 'v6': 1}, {'pcfw': 1}); time.sleep(3); ok, t = renews(b)
    result('nor a friend who is reached over IPv4', ok and pr('a', 'Bob')['via'] == 'IPv4', t + ' ' + pr('a', 'Bob')['via'])
def part_renewed_user():
    # when the friend is reached over the one that changed, that tunnel cannot
    # stay on the old address: it looks for another way without waiting. The
    # friend does not know yet, and joins in when it misses the answers
    H = {'pcfw': 1, 'v6': 1}; up(H, H); time.sleep(3)
    ns('pa', 'ip -6 addr add 2a00:a:1::11/64 dev eth0 nodad'); ns('pa', 'ip -6 addr change 2a00:a:1::10/64 dev eth0 preferred_lft 0'); t = time.time()
    while time.time() - t < 6 and st('a')['peers'][0]['up']: time.sleep(.05)
    t = time.time() - t; r = wait_up(100); result('a way that the tunnel lost is not waited for', (t < 3 or t > 6) and bool(r) and check_ping() == 3, f'{t:.1f}s, back in {r and round(r[0])}s')
def part_shifted():
    # the address changes and the one of before stays, but nothing comes back
    # that way any more: this PC looks for another one after a moment
    up(); time.sleep(3)
    ns('ra', 'nft add chain inet r wall { type filter hook forward priority -10 \\; }'); ns('ra', 'nft add rule inet r wall ip saddr 192.168.1.10 drop')
    ns('pa', 'ip addr add 192.168.1.33/24 dev eth0'); ns('pa', 'ip route change default via 192.168.1.1 src 192.168.1.33')
    t = time.time()
    while time.time() - t < 12 and st('a')['peers'][0]['up']: time.sleep(.1)
    t = time.time() - t; result('a way that stopped is not waited for', 2 < t < 8, f'{t:.1f}s')
def part_cost():
    a, b = up()
    avg = lambda ip: float(ns('pa', f'ping -c40 -i.05 -q {ip}').split('=')[1].split('/')[1])
    d, t = avg('6.6.6.6'), avg(b); d2, t2 = avg('6.6.6.6'), avg(b)
    print(f'INFO delay: {min(d, d2):.3f} ms to the router of the friend, {min(t, t2):.3f} ms to the PC of the friend through Elo')
    pid = {'a': procs[1].pid, 'b': procs[2].pid}
    def cpu(s): return sum(map(int, open(f'/proc/{pid[s]}/stat').read().rsplit(')', 1)[1].split()[11:13]))
    def mem(s): return {l.split(':')[0]: int(l.split()[1]) for l in open(f'/proc/{pid[s]}/smaps_rollup') if ':' in l and 'kB' in l}
    time.sleep(4); c0 = cpu('a'); time.sleep(20); c1 = cpu('a'); m = mem('a')
    print(f"INFO idle, connected: {(c1-c0)/20:.3f}% CPU, RSS {m['Rss']} kB, own memory {m['Private_Dirty']+m['Private_Clean']} kB")
    bg('pb', f'''python3 -c "import socket
s=socket.create_server(('{b}',5001));c,_=s.accept();n=0
while 1:
    d=c.recv(1<<20)
    if not d: break
    n+=len(d)
print(n)"''', 'sink.log'); elo('b', 'allow', 'tcp/5001'); time.sleep(.5); c0 = cpu('a')
    t = time.time(); ns('pa', f'''python3 -c "import socket,time
s=socket.create_connection(('{b}',5001));e=time.time()+8;b=bytes(1<<20)
while time.time()<e: s.sendall(b)
s.close()"'''); time.sleep(.5); el = time.time() - t; c1 = cpu('a'); m = mem('a')
    n = int(open(f'{T}/sink.log').read() or 0)
    print(f"INFO full speed: {n*8/8/1e6:.0f} Mbit/s, {(c1-c0)/el:.3f}% CPU in elod, own memory {m['Private_Dirty']+m['Private_Clean']} kB")
    result('moves data', n > 10_000_000)
def part_rekey():
    # WireGuard changes its keys every two minutes: nothing may get lost, with
    # traffic both ways, one way, or none for longer than the keys live
    a, b = up()
    lost = lambda t: int(re.search(r'(\d+) packets transmitted, (\d+)', t).group(1)) - int(re.search(r'(\d+) packets transmitted, (\d+)', t).group(2))
    t = ns('pa', f'ping -q -i.02 -w260 {b}', ok=False); result('no packet lost in 260 s', lost(t) == 0, t.split('\n')[-3])
    elo('b', 'allow', 'udp/6000')
    n = ns('pb', f'''python3 -c "import socket,subprocess,sys
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(('',6000)); s.settimeout(3); n=0
p=subprocess.Popen(['ip','netns','exec','pa','python3','-c','import socket,time\\ns=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)\\nfor i in range(2600): s.sendto(bytes(500),(\\'{b}\\',6000)); time.sleep(.1)'])
while 1:
    try: s.recv(999); n+=1
    except TimeoutError: break
print(n)"''').strip(); result('one way for 260 s', n == '2600', n)
    time.sleep(200); t = ns('pa', f'ping -c5 -i.2 -W1 {b}', ok=False); result('first packet after 200 s of silence', lost(t) == 0, t.split('\n')[-3])
def part_idle():
    # nothing to say for two minutes: the connection stays, and is ready
    a, b = up(); t = time.time(); seen = []
    while time.time() - t < int(os.environ.get('QUIET', 125)):
        time.sleep(5); seen.append((round(time.time() - t), st('a')['peers'][0]['up'], st('b')['peers'][0]['up'], st('a')['peers'][0]['rx'], st('b')['peers'][0]['rx']))
    p = ns('pa', f'ping -c5 -i.2 -W1 {b}', ok=False)
    ok = all(x[1] and x[2] for x in seen) and '5 received' in p
    result('a long silence', ok, '' if ok else f"{seen}\n{p}\n" + ''.join('--' + s + '\n' + open(f'{T}/{s}.log').read() for s in 'ab'))
def opened(log): return next((l[6:] for l in reversed(open(f'{T}/{log}').read().split('\n')) if l.startswith('open:')), None)
def part_router():
    topo({'pcfw': 1}, {'pcfw': 1}); door = lambda s: st(s)['router']['door']
    ns('ra', 'ip addr add 5.5.5.5/32 dev lo', ok=False); p = bg('ra', f'python3 {HERE}/fake_router.py natpmp 5.5.5.5', 'nat.log'); time.sleep(.3)
    start('a'); ready('a'); t = until(lambda: st('a')['map'], 6); n = st('a')['port']; result('NAT-PMP', st('a')['map'] == 'NAT-PMP' and door('a') == 'open', st('a')['map'])
    result('only UDP, no port that answers strangers', until(lambda: opened('nat.log') == f'udp/{n}', 3) is not None, opened('nat.log'))
    elo('a', 'router', '0'); t = until(lambda: opened('nat.log') == '', 5); result('turned off, it closes', t is not None and door('a') == 'off' and not st('a')['map'], f'{t}s')
    elo('a', 'quit'); time.sleep(.6); start('a', keep=True); ready('a'); time.sleep(4); result('and stays off after a restart', door('a') == 'off' and opened('nat.log') == '')
    elo('a', 'router', '1'); t = until(lambda: door('a') == 'open' and opened('nat.log') == f'udp/{n}', 6); result('on again', t is not None, f'{t}s')
    elo('a', 'off'); t = until(lambda: opened('nat.log') == '', 5); result('disconnected, it closes', t is not None, f'{t}s')
    elo('a', 'on'); until(lambda: opened('nat.log'), 8); t0 = time.time(); elo('a', 'quit'); until(lambda: opened('nat.log') == '', 5); result('and with the program', opened('nat.log') == '', f'{time.time() - t0:.1f}s')
    time.sleep(.6); start('a', keep=True); ready('a'); until(lambda: opened('nat.log'), 8)
    ns('ra', 'tc qdisc add dev lan root netem delay 400ms'); elo('a', 'off'); elo('a', 'quit'); procs[-1].wait(8); left = opened('nat.log') # systemd ends the helper with the service
    result('a slow router too, also right after it disconnected', left == '', left); ns('ra', 'tc qdisc del dev lan root')
    bg('rb', f'python3 {HERE}/fake_router.py upnp 6.6.6.6', 'upnp.log'); time.sleep(.3)
    start('b'); ready('b'); until(lambda: st('b')['map'], 10); j = st('b'); n = j['port'] + 1; result('UPnP', j['map'] == 'UPnP' and door('b') == 'open', j['map'] + ' ' + open(f'{T}/upnp.log').read()[-200:])
    until(lambda: opened('upnp.log') == f'udp/{n}', 3); result('the next port, because that one was taken', opened('upnp.log') == f'udp/{n}', opened('upnp.log'))
    t0 = time.time(); elo('b', 'quit'); t = until(lambda: opened('upnp.log') == '', 5); result('a lease without an end does not stay behind', t is not None, f'{time.time() - t0:.1f}s')
def part_router_no():
    # the person hears why there is no open port
    topo({}, {}); door = lambda s: st(s)['router']['door']
    start('a'); ready('a'); t = until(lambda: door('a') == 'silent', 14); result('no answer', t is not None, f"{t}s {door('a')}"); elo('a', 'quit'); time.sleep(.6)
    for kind in ('natpmp', 'pcp', 'upnp'):
        p = bg('ra', f'python3 {HERE}/fake_router.py {kind} 5.5.5.5 no', kind + '.log'); time.sleep(.3)
        start('a', keep=True); ready('a'); t = until(lambda: door('a') == 'refused', 14); result(kind + ' says no', t is not None and not st('a')['map'], f"{t}s {door('a')}"); elo('a', 'quit'); time.sleep(.4); p.kill(); p.wait()
    bg('rb', f'python3 {HERE}/fake_router.py natpmp 100.64.3.4', 'in.log'); time.sleep(.3)
    start('b'); ready('b'); t = until(lambda: door('b') == 'inside', 8); result('open, but behind another router', t is not None, f"{t}s {door('b')}")
def part_pcp():
    topo({'pcfw': 1, 'v6': 1}, {'pcfw': 1}); r = f'python3 {HERE}/fake_router.py pcp 5.5.5.5'
    bg('ra', r, 'pcp.log'); time.sleep(.3)
    start('a'); ready('a'); time.sleep(3); j = st('a'); result('PCP', j['map'] == 'PCP' and j['pin'], f"{j['map']} pin={j['pin']}")
    n = j['port']; result('for UDP, IPv4 and IPv6', opened('pcp.log') == f'udp/{n} v6/{n}', opened('pcp.log'))
    procs[-1].kill(); time.sleep(.5); start('a', keep=True); ready('a'); time.sleep(3); result('after a crash the router knows it again', st('a')['map'] == 'PCP', st('a')['router']['door'])
    elo('a', 'quit'); until(lambda: opened('pcp.log') == '', 4); result('all closed at the end', opened('pcp.log') == '', opened('pcp.log'))
def part_cli(): # enlace-cli: the menus from start to end, and then the commands
    from term import Term
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob'); ready('a'); ready('b')
    prog = os.path.join(os.path.dirname(ELOD), '../data/enlace-cli')
    env = lambda s, l='en_US.UTF-8': {'ELOD': f'{ELOD} --sock {T}/{s}.sock', 'LC_ALL': l}
    term = lambda s, **k: Term(['ip', 'netns', 'exec', 'p' + s, prog], env(s), **k)
    def cli(s, *a, ok=True, l='en_US.UTF-8'):
        r = sp.run(['ip', 'netns', 'exec', 'p' + s, prog, *a], env={**os.environ, **env(s, l)}, text=True, capture_output=True, stdin=sp.DEVNULL)
        return r.stdout.strip() if not ok or not r.returncode else f'ERROR {r.returncode} {r.stdout}{r.stderr}'
    a, b = term('a'), term('b')
    result('cli: opens and says what to do first', bool(a.see('Create a network, or join')) and bool(b.see('Enlace .* Bob')))
    a.go('New network'); a.see('Name of the network'); a.write('Casa da Ana'); result('cli: a new network goes on to the invitation', bool(a.see('Invite to Casa da Ana')) and [n['name'] for n in st('a')['nets']] == ['Casa da Ana'])
    b.go('Join a network'); code = b.see(r'elo-[a-z0-9]{40,}'); result('cli: joining shows my code', bool(code))
    a.go('Paste the code'); a.see('Code of your friend'); a.write('elo-nonsense'); result('cli: a bad code is explained', bool(a.see('not a complete code|not the code of your friend')))
    a.go('Paste the code'); a.see('Code of your friend'); a.write(code.group(0) if code else ''); inv = a.see(r'elo-[a-z0-9]{100,}'); result('cli: the invitation is whole on the screen', bool(inv))
    b.go('Paste the invitation'); b.see('Paste it here'); b.write(inv.group(0) if inv else ''); 
    if not a.see('Accept Bob', 8): # these routers do not let the request in
        reply = b.see(r'(?s)Send this reply code.*?(elo-[a-z0-9]{100,})', 20); result('cli: the reply code comes when nobody hears', bool(reply))
        a.go('The request did not come'); a.see('Reply code'); a.write(reply.group(1) if reply else '')
    result('cli: who asks shows up on the same page', bool(a.see('Accept Bob', 10)))
    a.go('Accept Bob'); result('cli: accepted, and both know', bool(a.see('Done')) and bool(b.see('You are in', 20)))
    result('cli: connected', bool(wait_up(15)))
    a.key('q'); a.go('Networks and friends'); result('cli: the list shows the friend online', bool(a.see(r'● Bob +10\.66\.\S+ .*IPv4', 15)))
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
    small = term('b', cols=40, rows=12); small.go('This PC'); result('cli: fits in a small terminal', bool(small.see('Name: Bob')) and all(len(x) <= 40 for x in small.screen().split('\n') if 'elo-' not in x and '·' not in x), small.screen()); small.end()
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
    a.end(), b.end()
    q = term('a'); q.see('Enlace'); q.key('q'); time.sleep(.5); q.read(); result('cli: q leaves, and gives the terminal back', q.dead and q.raw.endswith('\x1b[?1049l')); q.end()
try: globals()['part_' + part]()
except SystemExit as e: result(part, False, str(e))
finally: clean()
