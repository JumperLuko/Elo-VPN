# SPDX-License-Identifier: GPL-3.0-or-later
# A terminal for the tests: runs a program in it, presses keys and reads the screen.
import fcntl, os, pty, re, select, struct, termios, time
class Term:
    def __init__(t, argv, env=None, cols=160, rows=48):
        t.pid, t.fd = pty.fork()
        if not t.pid:
            os.execvpe(argv[0], argv, {**os.environ, **(env or {}), 'TERM': 'xterm-256color'})
        fcntl.ioctl(t.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        t.raw, t.dead = '', False
    def read(t, s=.05):
        while not t.dead and select.select([t.fd], [], [], s)[0]:
            try: b = os.read(t.fd, 65536)
            except OSError: b = b''
            if not b: t.dead = True; break
            t.raw += b.decode(errors='replace')
        return t.raw
    def screen(t): # what the last drawing put there, a long line whole
        t.read(); s = t.raw.rsplit('\x1b[H', 1)[-1]
        return re.sub(r'\x1b(\[[0-9;?]*[a-zA-Z]|\][^\a]*\a)', '', s).replace('\r', '')
    def see(t, what, s=12): # waits for it, and gives what matched
        e = time.time() + s
        while time.time() < e:
            m = re.search(what, t.screen())
            if m: return m
            if t.dead: break
            time.sleep(.05)
        return None
    def key(t, k): os.write(t.fd, {'up': '\x1b[A', 'down': '\x1b[B', 'esc': '\x1b'}.get(k, k).encode()); time.sleep(.15)
    def go(t, what, s=12): # moves to the line that has it, and presses Enter
        m = t.see(r'(?m)^ +(\d)? *' + what, s if t.raw.count('\n') < 9 or s != 12 else 3)
        if m and m.group(1): t.key(m.group(1)); return True
        for _ in range(60):
            t.key('down'); t.read()
            if re.search(r'\x1b\[7m[^\n]*' + what, t.raw.rsplit('\x1b[H', 1)[-1]): t.key('\r'); return True
        return False
    def write(t, text): os.write(t.fd, text.encode()); time.sleep(.3); os.write(t.fd, b'\r'); time.sleep(.3)
    def end(t):
        try: os.kill(t.pid, 9); os.waitpid(t.pid, 0); os.close(t.fd)
        except OSError: pass
