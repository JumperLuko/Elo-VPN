#!/usr/bin/env python3
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""Two homes, two routers and a small Internet, inside network namespaces.
Run it with tests/run.sh: nothing here touches the real network.
USER_NET=b (or ab, bc...) runs these PCs with build/elod-user, which carries the
traffic by itself as on Windows; the others leave it to the kernel."""
import json, os, subprocess as sp, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); ELOD = sys.argv[1]; ONLY = sys.argv[2:]
def exe(s): # ELO=an elod of Elo, for the PCs in ELO_AT: do the two still understand each other? See tests/compat.sh
    if s in os.environ.get('ELO_AT', ''): return os.environ['ELO']
    return ELOD + '-user' if s in os.environ.get('USER_NET', '') else ELOD
T = '/run/elolab'; os.makedirs(T, exist_ok=True)  # /run is private to each run
procs = []
def sh(c, ok=True, inp=None):
    r = sp.run(c, shell=True, text=True, capture_output=True, input=inp)
    if ok and r.returncode: raise SystemExit(f'{c}\n{r.stdout}{r.stderr}'[:700])
    return r.stdout
def ns(n, c, **k): return sh(f'ip netns exec {n} {c}', **k)
def bg(n, c, log): 
    p = sp.Popen(f'exec ip netns exec {n} {c}', shell=True, stdout=open(f'{T}/{log}', 'w'), stderr=sp.STDOUT); procs.append(p); return p
def nft(n, t): ns(n, 'nft -f -', inp=t)
def link(a, ia, b, ib): sh(f'ip link add {ia} netns {a} type veth peer name {ib} netns {b}')

WAN = {'a': '5.5.5.5', 'b': '6.6.6.6', 'c': '7.7.7.7'}; W6 = {'a': '2a00:a', 'b': '2a00:b', 'c': '2a00:c'}
ALL = 'inet ra rb rc pa pb pc'.split(); GW = {'a': 1, 'b': 5, 'c': 9}
def topo(A, B, C=None):
    homes = [('a', A), ('b', B)] + ([('c', C)] if C else [])
    for n in ['inet'] + [x + h for h, _ in homes for x in 'rp']: sh(f'ip netns add {n}'); ns(n, 'ip link set lo up')
    ns('inet', 'sysctl -qw net.ipv4.ip_forward=1 net.ipv6.conf.all.forwarding=1')
    for a in ('9.9.9.1/32', '9.9.9.2/32', '1.1.1.1/32'): ns('inet', f'ip addr add {a} dev lo')
    for a in ('2a00:9::1/128', '2606:4700:4700::1111/128'): ns('inet', f'ip -6 addr add {a} dev lo')
    for s, o in homes:
        r, p = 'r' + s, 'p' + s
        link('inet', 'i' + s, r, 'wan'); link(r, 'lan', p, 'eth0')
        ns(r, 'sysctl -qw net.ipv4.ip_forward=1 net.ipv6.conf.all.forwarding=1')
        ns('inet', f'ip addr add 100.70.0.{GW[s]}/30 dev i{s}'); ns('inet', f'ip link set i{s} up')
        gw = f'100.70.0.{GW[s]}'; me = f'100.70.0.{GW[s] + 1}'
        ns(r, f'ip addr add {me}/30 dev wan'); ns(r, 'ip link set wan up'); ns(r, f'ip addr add {WAN[s]}/32 dev lo')
        ns(r, f'ip route add default via {gw}'); ns('inet', f'ip route add {WAN[s]}/32 via {me}')
        ns(r, 'ip addr add 192.168.1.1/24 dev lan'); ns(r, 'ip link set lan up')
        ns(p, 'ip addr add 192.168.1.10/24 dev eth0'); ns(p, 'ip link set eth0 up'); ns(p, 'ip route add default via 192.168.1.1')
        v6 = ''
        if o.get('v6'):
            ns('inet', f'ip -6 addr add {W6[s]}:ffff::1/64 dev i{s} nodad'); ns(r, f'ip -6 addr add {W6[s]}:ffff::2/64 dev wan nodad')
            ns(r, f'ip -6 route add default via {W6[s]}:ffff::1'); ns('inet', f'ip -6 route add {W6[s]}:1::/64 via {W6[s]}:ffff::2')
            ns(r, f'ip -6 addr add {W6[s]}:1::1/64 dev lan nodad'); ns(p, f'ip -6 addr add {W6[s]}:1::10/64 dev eth0 nodad')
            ns(p, f'ip -6 route add default via {W6[s]}:1::1')
        snat = {'easy': f'snat to {WAN[s]}', 'hard': f'meta l4proto {{ tcp, udp }} snat to {WAN[s]}:1024-65535 fully-random',
                'seq': f'snat to {WAN[s]}'}[o.get('nat', 'easy')]
        nft(r, f'''table inet r {{
 chain in_ {{ type filter hook input priority 0; policy accept; iifname wan ct state new meta l4proto {{ tcp, udp }} drop
 }}
 chain pass_ {{ type filter hook forward priority 0; policy drop;
  {"udp dport != 9 drop" if o.get("noudp") else ""}
  {"meta nfproto ipv4 udp dport != 3478 drop" if o.get("v4dead") else ""}
  ct state established,related accept
  iifname lan accept
  {"meta nfproto ipv6 udp dport 500 accept" if o.get("ike") else ""}
  ct status dnat accept
 }}
 chain dn {{ type nat hook prerouting priority -100; {f'iifname wan ip daddr {WAN[s]} udp dport {o["fwd"]} dnat ip to 192.168.1.10' if o.get("fwd") else ""}
 }}
 chain sn {{ type nat hook postrouting priority 100; meta nfproto ipv4 oifname wan {snat}
 }}
}}''')
        if o.get('pcfw'):  # like firewalld with nothing open, except what enlace-firewall does
            nft(p, '''table inet pcfw {
 chain i { type filter hook input priority 10; ct state established,related accept; iifname { "lo", "enlace0", "enlacewg0", "elo0", "elowg0" } accept; icmp type echo-request accept; meta l4proto ipv6-icmp accept; ct state invalid drop; reject
 }
}''')
    bg('inet', f'python3 {HERE}/stun_server.py 9.9.9.1 9.9.9.2 2a00:9::1', 'stun.log'); time.sleep(.4)

def elo(s, *a, ok=True):
    r = sp.run(['ip', 'netns', 'exec', 'p' + s, ELOD, '--sock', f'{T}/{s}.sock', *a], text=True, capture_output=True)
    if ok and r.returncode: raise SystemExit(f'elo {s} {a}: {r.stdout}{r.stderr}')
    return r.stdout
def st(s): return json.loads(elo(s, 'status'))
def start(s, stun='9.9.9.1=3478,9.9.9.2=3478,2a00:9::1=3478', keep=False, name=None, elod=None):
    if not keep: sh(f'rm -f {T}/{s}.state')
    p = bg('p' + s, f'{elod or exe(s)} --stay --any-user -v --sock {T}/{s}.sock --state {T}/{s}.state --stun {stun}', f'{s}.log')
    for _ in range(50):
        time.sleep(.1)
        if os.path.exists(f'{T}/{s}.sock') and p.poll() is None and sp.run(['ip','netns','exec','p'+s,ELOD,'--sock',f'{T}/{s}.sock','status'],capture_output=True).returncode==0: break
    if name: elo(s, 'name', name)
    return p
def ready(s, t=12):
    e = time.time() + t
    while time.time() < e:
        j = st(s)
        if j['ready']: return j
        if j['error']: break
        time.sleep(.1)
    raise SystemExit(f'{s} not ready: {j}\n' + open(f'{T}/{s}.log').read())
def net(s, i=0): return st(s)['nets'][i]
def invite(who, owner='a', i=0):
    """The invitation of the owner that only this PC can open."""
    return elo(owner, 'invite', net(owner, i)['id'], st(who)['code']).strip()
def join(who, owner='a', gap=0, i=0):
    elo(who, 'paste', invite(who, owner, i)); time.sleep(gap)
    n = net(owner, i)['id']
    elo(owner, 'paste', next(n for n in st(who)['nets'] if n['state'] == 'joining')['code'])
    k = [a for a in net(owner, i)['asks'] if a['name'] == st(who)['name']]
    if not k: raise SystemExit(f'nobody asks to get in: {net(owner, i)}')
    elo(owner, 'admit', n, k[0]['id'])
def pair(gap=0):
    ready('a'), ready('b'); elo('a', 'create', 'Zumbis do Zé'); join('b', gap=gap)
def meet(who, t):
    """Waits until everybody in who sees all the others."""
    s = time.time()
    while time.time() - s < t:
        if all(sum(p['up'] for p in st(x)['peers']) >= len(who) - 1 for x in who): return time.time() - s
        time.sleep(.2)
    return None
def wait_up(t):
    s = time.time()
    while time.time() - s < t:
        a, b = st('a')['peers'], st('b')['peers']
        if a and b and a[0]['up'] and b[0]['up']: return time.time() - s, a[0], b[0]
        time.sleep(.2)
    return None
def check_ping():
    ip = st('b')['ip']; return ns('pa', f'ping -c3 -i.2 -W2 {ip}', ok=False).count('bytes from')
def clean():
    for p in procs: p.terminate()
    for p in procs: p.wait()
    procs.clear()
    for n in ALL: sh(f'ip netns del {n}', ok=False)
    sh(f'rm -f {T}/*.sock {T}/*.state')

fails = 0
def result(name, ok, extra=''):
    global fails; fails += not ok
    print(('PASS ' if ok else 'FAIL ') + name + ('  ' + extra if extra else ''), flush=True)
def case(name, A, B, via, t=20, gap=0):
    if ONLY and not any(o in name for o in ONLY): return
    try:
        topo(A, B); start('a', name='Ana'); start('b', name='Bob'); pair(gap); r = wait_up(t)
        if via is None: 
            time.sleep(0); h = st('a')['peers'][0]['hint']; result(name, r is None, f'hint={h}')
        elif not r: result(name, False, 'no connection\n' + ''.join(open(f'{T}/{s}.log').read()[-500:] for s in 'ab') + json.dumps(st('a')))
        else:
            pings = check_ping(); result(name, pings == 3 and r[1]['via'] == via, f'{r[0]:.1f}s via {r[1]["via"]}/{r[2]["via"]} pings {pings}/3')
            a, b = r[1:]
            ways = (a.get('method'), b.get('method'))
            ports = all(0 < p.get(k, 0) <= 65535 for p in (a, b) for k in ('localPort', 'remotePort'))
            if via == 'IPv4':
                ports = ports and a.get('observedPort') == b.get('remotePort') and b.get('observedPort') == a.get('remotePort')
            if 'hard' in name:
                methods = all(m in ('multi', 'guess', 'predict', 'seen', 'punch', 'roam') for m in ways)
            else:
                methods = all(m in {'TCP': ('tcp-in', 'tcp-out'), 'IPv4': ('punch', 'seen'), 'IPv6': ('ipv6',)}[via] for m in ways)
                ports = ports and a['localPort'] == b['remotePort'] == st('a')['port'] and b['localPort'] == a['remotePort'] == st('b')['port']
            result(name + ' methods and ports', methods and ports, f"{ways} {a.get('localPort')}/{a.get('remotePort')} {b.get('localPort')}/{b.get('remotePort')}")
    except SystemExit as e: result(name, False, str(e))
    finally: clean()
if __name__ == '__main__':
    E, H = {'pcfw': 1}, {'nat': 'hard', 'pcfw': 1}
    case('ipv4 both easy nat', E, E, 'IPv4')
    case('ipv4 codes pasted 8 s apart', E, E, 'IPv4', gap=8)
    case('ipv6 both firewalled', E | {'v6': 1}, E | {'v6': 1}, 'IPv6')
    case('ipv6 one side only', E | {'v6': 1}, E, 'IPv4')
    case('hard nat A', H, E, 'IPv4', t=70)
    case('hard nat B', E, H, 'IPv4', t=70)
    case('udp blocked, tcp', E | {'noudp': 1}, E | {'noudp': 1}, 'TCP', t=40)
    case('udp blocked one side', E | {'noudp': 1}, E, 'TCP', t=40)
    case('both hard says so', H, H, None, t=33)
    print('failures:', fails); sys.exit(bool(fails))
