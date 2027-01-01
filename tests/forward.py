#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The process that takes the ports of a rule to another PC, by itself and here
# in this one: forward.py ELOD. See src/forward.h and rust/src/forward.rs; the
# rules, the firewall and the friends are in part_forward() of lab_own.py.
import socket,subprocess as sp,sys,threading,time,os,random
E=os.path.abspath(sys.argv[1])
def rule(target,port,protos,n=1,net='0.0.0.0',mask=0):
    r,w=socket.socketpair(socket.AF_UNIX,socket.SOCK_SEQPACKET); ls=[]
    for i in range(n):
        for p in (1,2):
            if protos&p:
                s=socket.socket(socket.AF_INET,socket.SOCK_STREAM if p==1 else socket.SOCK_DGRAM); s.setsockopt(1,2,1); s.bind(('127.0.0.1',21000+i)); p==1 and s.listen(64); s.setblocking(False); ls.append(s)
    def pre():
        a=[os.dup2(f.fileno(),200+i) for i,f in enumerate([w]+ls)]
        for i,x in enumerate(a): os.dup2(x,3+i)
        os.closerange(3+len(a),400)
    ip=int.from_bytes(socket.inet_aton(target),'big'); p=sp.Popen([E,f'--forward={ip}:{port}:{n}:{protos}:{int.from_bytes(socket.inet_aton(net),"big")}:{mask}'],preexec_fn=pre,close_fds=False); w.close(); [l.close() for l in ls]; return p,r
def sink(port,n):
    s=socket.create_server(('127.0.0.1',port)); 
    def go():
        while 1:
            c,_=s.accept(); threading.Thread(target=echo,args=(c,),daemon=True).start()
    def echo(c):
        try:
            while (b:=c.recv(65536)): c.sendall(b)
            c.shutdown(1)
        except OSError: pass
    threading.Thread(target=go,daemon=True).start()
sink(22000,1); sink(22001,1)
u=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); u.bind(('127.0.0.1',22000))
def ue():
    while 1: b,a=u.recvfrom(70000); u.sendto(b[::-1],a)
threading.Thread(target=ue,daemon=True).start()
p,r=rule('127.0.0.1',22000,3,2); time.sleep(.2)
bad_=0
def ok(n,x,i=''):
    global bad_; bad_+=not x; print('PASS forward:' if x else 'FAIL forward:',n,i)
def tcp(port,data):
    c=socket.create_connection(('127.0.0.1',port)); out=[]
    t=threading.Thread(target=lambda:(c.sendall(data),c.shutdown(1))); t.start()
    while (b:=c.recv(65536)): out.append(b)
    t.join(); return b''.join(out)
d=os.urandom(30_000_000); t=time.time(); x=tcp(21000,d); ok('tcp 30 MB and the end of it',x==d,f'{time.time()-t:.2f}s'); ok('second port',tcp(21001,b'hi')==b'hi')
c=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); c.settimeout(2); c.connect(('127.0.0.1',21000)); good=0
for n in (0,1,1400,40000,65507): m=os.urandom(n); c.send(m); good+=c.recv(70000)==m[::-1]
ok('udp of all sizes',good==5,good)
time.sleep(1.2); m=b''
r.setblocking(False)
try:
    while 1: m=r.recv(999)
except BlockingIOError: pass
ok('tells who',m[0]==1 and m[1]==1 and m[2:6]==b'\x7f\0\0\1',m)
cs=[]; 
for i in range(80): cs.append(socket.create_connection(('127.0.0.1',21000)))
time.sleep(.3); alive=0
for s in cs:
    s.settimeout(.5)
    try: s.send(b'x'); alive+=s.recv(1)==b'x'
    except OSError: pass
ok('64 of one address at most',60<=alive<=64,alive)
for s in cs: s.close()
time.sleep(.3); ok('and then there is room again',tcp(21000,b'yes')==b'yes')
# random behaviour: half closes, resets, slow readers
bad=0
def wild(i):
    global bad
    rnd=random.Random(i)
    try:
        s=socket.create_connection(('127.0.0.1',21000)); data=rnd.randbytes(rnd.randrange(300000)); how=rnd.randrange(4)
        if how==0: s.setsockopt(1,13,b'\1\0\0\0\0\0\0\0'); s.send(data[:1000]); s.close(); return
        if how==1: s.sendall(data); s.close(); return
        threading.Thread(target=lambda:(s.sendall(data),s.shutdown(1))).start(); got=b''
        while (b:=s.recv(rnd.randrange(1,20000))): got+=b; how==2 and time.sleep(.0005)
        if got!=data: bad+=1
    except OSError as e: bad+=1; print(e)
for k in range(8):
    T=[threading.Thread(target=wild,args=(k*40+i,)) for i in range(40)]; [x.start() for x in T]; [x.join() for x in T]
ok('320 wild ones',bad==0 and p.poll() is None,bad)
time.sleep(1); c0=open(f'/proc/{p.pid}/stat').read().split(); a=sum(map(int,c0[13:15])); time.sleep(3); c1=open(f'/proc/{p.pid}/stat').read().split(); ok('idle costs nothing',sum(map(int,c1[13:15]))==a)
print('INFO',open(f'/proc/{p.pid}/smaps_rollup').read().split('Private_Dirty:')[1].split('\n')[0].strip(),'own memory'); print('INFO',len(os.listdir(f'/proc/{p.pid}/fd')),'files open')
r.close(); time.sleep(.3); ok('ends with the service',p.poll()==0,p.poll())
# nobody there
p,r=rule('127.0.0.1',22999,1); time.sleep(.2); ok('nobody there: closed at once',tcp(21000,b'')==b''); time.sleep(1.2); r.settimeout(2)
while (m:=r.recv(99))[0]!=2: pass
ok('and it says so',m[0]==2,m); r.close(); time.sleep(.2)
# a rule for a network, and who comes from outside of it
p,r=rule('127.0.0.1',22000,3,1,'127.0.0.0',0xffffff00); time.sleep(.2)
def frm(ip,udp):
    s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM if udp else socket.SOCK_STREAM); s.settimeout(1); s.bind((ip,0))
    try: s.connect(('127.0.0.1',21000)); s.send(b'z'); return s.recv(9)==b'z'
    except OSError: return False
ok('only the network of the rule',[frm(i,u) for i in ('127.0.0.9','127.0.1.9') for u in (0,1)]==[True,True,False,False]); r.close(); sys.exit(bad_>0)
