"""What friends can and cannot do once connected, and what happens when one
leaves, comes back, or changes network. One argument picks the part."""
import re, socket, sys
sys.argv = [sys.argv[0], sys.argv[1], *sys.argv[2:]]
from lab import *
part = ONLY[0]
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
    elo('b', 'deny', 'tcp/8000'); result('denied again', tcp6(to) == 'shut')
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
def part_older():
    # a friend that did not update: OLD=path of its elod
    old = os.environ['OLD']; topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob', elod=old); pair(); r = wait_up(15); time.sleep(3)
    p = st('a')['peers'][0]; result('connects to an older Elo', bool(r) and check_ping() == 3, st('b')['version'])
    result('says nothing about IPv6 there', p['ver'] == '' == p['ip6'])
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
    result('removed friend is out', check_ping() == 0 and not st('b')['peers'] and net('b')['state'] == 'out' and net('a')['code'] != n['code'])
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
    result('only the owner invites', not net('b')['code'] and elo('b', 'kick', net('b')['id'], st('b')['peers'][0]['id'], ok=False) == 'err not_owner\n')
    ip = {s: st(s)['ip'] for s in 'abc'}
    elo('a', 'quit'); time.sleep(1); result('goes on without the owner', ping_to('b', 'c') == 2)
    elo('c', 'quit'); time.sleep(.5); start('c', keep=True); t = meet('bc', 20); result('members find each other without the owner', bool(t), f'{t and round(t, 1)}s')
    start('a', keep=True); t = meet('abc', 25); result('owner comes back', bool(t), f'{t and round(t, 1)}s'); result('same addresses', ip == {s: st(s)['ip'] for s in 'abc'})
    elo('a', 'rename', net('a')['id'], 'Sábado'); time.sleep(.5); result('new name reaches all', net('b')['name'] == net('c')['name'] == 'Sábado')
    elo('a', 'kick', net('a')['id'], next(p['id'] for p in st('a')['peers'] if p['name'] == 'Cid')); time.sleep(1)
    result('kicked by all at once', ping_to('b', 'c') == 0 and ping_to('a', 'c') == 0 and net('c')['state'] == 'out' and len(st('b')['peers']) == 1)
    elo('b', 'leave', net('b')['id']); time.sleep(.7); result('leaving is noticed', not st('b')['nets'] and not st('a')['peers'])
def part_two_nets():
    # Ana owns one network with Bob and another one with Cid: Bob and Cid never meet
    three(); join('b'); elo('a', 'create', 'Trabalho'); elo('c', 'paste', net('a', 1)['code']); elo('a', 'paste', net('c')['code'])
    time.sleep(4); result('two networks stay apart', len(st('b')['peers']) == 1 == len(st('c')['peers']) and sum(p['up'] for p in st('a')['peers']) == 2)
    ns('pa', 'sysctl -qw net.ipv4.ip_forward=1'); ns('pc', f"ip route add {st('b')['ip']} via {st('a')['ip']}", ok=False)
    result('and not through the PC in the middle', ping_to('c', 'b') == 0)
    elo('a', 'leave', net('a', 0)['id']); time.sleep(1); result('closing a network frees its members', net('b')['state'] == 'out' and not st('b')['peers'] and len(st('a')['peers']) == 1)
def part_reach():
    # the owner has an open port: the invitation is enough, the owner just says yes
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob'); j = ready('a'); ready('b')
    nft('ra', f'table inet z {{ chain d {{ type nat hook prerouting priority -99; iifname wan udp dport {j["port"]} dnat ip to 192.168.1.10; }}\n}}')
    nft('pa', f'insert rule inet pcfw i udp dport {j["port"]} accept')
    ns('ra', 'nft insert rule inet r in_ accept'); elo('a', 'create', 'Aberta'); elo('b', 'paste', net('a')['code']); time.sleep(3)
    k = net('a')['asks']; result('request arrives by itself', len(k) == 1 and k[0]['name'] == 'Bob', str(k)); result('nobody is in before the yes', not st('a')['peers'])
    if k: elo('a', 'admit', net('a')['id'], k[0]['id'])
    t = meet('ab', 15); w = time.time()
    while net('b')['state'] != 'member' and time.time() - w < 4: time.sleep(.1)
    result('one yes and connected', bool(t) and net('b')['state'] == 'member', f'{t and round(t, 1)}s, list {time.time() - w:.1f}s later')
def part_fraud():
    three(); join('b'); meet('ab', 15); old = net('a')['code']; w = time.time()
    while net('b')['state'] != 'member' and time.time() - w < 4: time.sleep(.1) # the list comes a moment after the connection
    r = lambda s, c: elo(s, 'paste', c, ok=False).strip()
    result('own invitation', r('a', old) == 'err own'); result('member again', r('b', old) == 'err already')
    elo('c', 'paste', old); rep = net('c')['code']; result('reply on the wrong side', r('c', rep) == 'err own_reply'); result('reply to a stranger', r('b', rep).startswith('err'))
    elo('a', 'reinvite', net('a')['id']); result('old invitation is dead', r('a', rep) == 'err old')
    # Bob changes his copy of the list to let Cid in: the signature is gone
    txt = open(f'{T}/b.state').read(); elo('b', 'quit'); time.sleep(.5)
    ros = next(l for l in txt.split('\n') if l.startswith('roster ')); h = ros.split()[1]; bad = h[:-140] + ('0' if h[-140] != '0' else '1') + h[-139:]
    open(f'{T}/b.state', 'w').write(txt.replace(h, bad)); start('b', keep=True); time.sleep(1)
    result('changed list is refused', 'damaged' in open(f'{T}/b.log').read() and not st('b')['peers'])
def part_window():
    topo({'pcfw': 1}, {'pcfw': 1}); start('a', name='Ana'); start('b', name='Bob')
    print(sh(f'env -u DISPLAY -u WAYLAND_DISPLAY LANG=en_US.UTF-8 QT_QPA_PLATFORM=offscreen {os.path.dirname(ELOD)}/t_window {T}/a.sock {T}/b.sock 2>&1', ok=False), flush=True)
def part_moved():
    # a new local address: the router keeps the old port for the old one, so
    # this PC gets another public port and the friend still calls the old one
    up()
    ns('pa', 'ip addr del 192.168.1.10/24 dev eth0'); ns('pa', 'ip addr add 192.168.1.33/24 dev eth0'); ns('pa', 'ip route add default via 192.168.1.1')
    t = time.time(); time.sleep(6)
    while time.time() - t < 220 and check_ping() != 3: time.sleep(2)
    result('new address, same codes', check_ping() == 3, f'{time.time() - t:.0f}s')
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
def part_router():
    topo({'pcfw': 1}, {'pcfw': 1})
    ns('ra', 'ip addr add 5.5.5.5/32 dev lo', ok=False); p = bg('ra', f'python3 {HERE}/fake_router.py natpmp 5.5.5.5', 'nat.log'); time.sleep(.3)
    start('a'); ready('a'); time.sleep(4); j = st('a'); result('NAT-PMP', j['map'] == 'NAT-PMP', j['map'])
    bg('rb', f'python3 {HERE}/fake_router.py upnp 6.6.6.6', 'upnp.log'); time.sleep(.3)
    start('b'); ready('b'); time.sleep(7); j = st('b'); result('UPnP', j['map'] == 'UPnP', j['map'] + ' ' + open(f'{T}/upnp.log').read()[-200:])
def part_pcp():
    topo({'pcfw': 1, 'v6': 1}, {'pcfw': 1})
    bg('ra', f'python3 {HERE}/fake_router.py pcp 5.5.5.5', 'pcp.log'); time.sleep(.3)
    start('a'); ready('a'); time.sleep(3); j = st('a'); result('PCP', j['map'] == 'PCP' and j['pin'], f"{j['map']} pin={j['pin']}")
try: globals()['part_' + part]()
except SystemExit as e: result(part, False, str(e))
finally: clean()
