# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""Opens a file of each kind with enlace-media as the window does, and compares
the pictures and the sound with those of the ffmpeg of this PC.
  t_media.py build/enlace-media DIR            DIR: see media_samples.sh"""
import mmap, os, struct, subprocess as sp, sys, time
import numpy as np
EXE, DIR = sys.argv[1:3]; W, H = 320, 200; SLOT = 1920 * 1080 * 4; bad = 0
FILES = sorted(n for n in os.listdir(DIR) if os.path.isfile(f'{DIR}/{n}'))
def ok(n, v, x=''):
    global bad; bad += not v; print('PASS' if v else 'FAIL', 'media:', n, x, flush=True)
class Media:
    def __init__(s, path):
        s.f = os.open(path, os.O_RDONLY); s.m = os.memfd_create('m'); os.ftruncate(s.m, SLOT * 4); s.map = mmap.mmap(s.m, SLOT * 4)
        s.p = sp.Popen([EXE, str(s.f), str(s.m), str(SLOT), os.path.basename(path)], stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE, pass_fds=(s.f, s.m)); s.info = s.hear()
    def hear(s):
        b = s.p.stdout.read(32)
        if len(b) < 32: return None
        w, slot, x, y, at, size, fl = struct.unpack('<IIIIqII', b); return chr(w), slot, x, y, at, s.p.stdout.read(size) if chr(w) == 'A' and size else size, fl
    def ask(s, what, slot=0, w=0, h=0, at=0):
        try: s.p.stdin.write(struct.pack('<IIIIq', ord(what), slot, w, h, at)); s.p.stdin.flush()
        except BrokenPipeError: return None
        return s.hear()
    def picture(s, slot, w, h, at=0):
        r = s.ask('V', slot, w, h, at)
        return r, np.frombuffer(s.map[slot * SLOT:slot * SLOT + w * h * 4], np.uint8).reshape(h, w, 4)[:, :, 2::-1].astype(int) if r and r[0] == 'V' else None
    def end(s):
        try: s.p.stdin.close()
        except OSError: pass
        try: r = s.p.wait(5)
        except sp.TimeoutExpired: s.p.kill(); r = 'hangs'
        os.close(s.f); os.close(s.m); return r
def real(path, w, h, at=0):
    b = sp.run(['ffmpeg', '-v', 'error', '-i', path, *(['-ss', str(at / 1e6)] if at else []), '-frames:v', '1', '-vf', f'scale={w}:{h}:flags=area,format=rgb24', '-f', 'rawvideo', '-'], capture_output=True).stdout
    return np.frombuffer(b[:w * h * 3], np.uint8).reshape(h, w, 3).astype(int) if b else None
def far(a, b): return float(np.abs(a - b).mean()) if b is not None else 99
def main():
    turned = {'turn90.mp4': (360, 640), 'turn180.mp4': (640, 360), 'turn270.mp4': (360, 640), 'wide.mp4': (1024, 576)}
    for n in FILES:
        p = f'{DIR}/{n}'; m = Media(p); i = m.info
        if not i or i[0] != 'I': ok(n, False, i); m.end(); continue
        _, _, w, h, long, rate, fl = i; video, audio, loops, still = fl & 1, fl & 2, fl & 4, fl & 8; e = ''
        if video:
            size = turned.get(n, (320, 180) if n.startswith('moving') else (300, 200) if n == 'clear.png' else (800, 500) if still or n == 'one.gif' else (640, 360))
            if (w, h) != size: e += f' size {w}x{h}'
            vw, vh = w // 2 & ~1, h // 2 & ~1
            r, a = m.picture(0, vw, vh)
            if a is None: ok(n, False, f'no picture {r}'); m.end(); continue
            if n != 'clear.png' and (d := far(a, real(p, vw, vh))) > 9: e += f' far {d:.1f}'
        if video and not still and not loops:
            t = [m.picture(k % 4, vw, vh)[0][4] for k in range(1, 6)]
            if t != sorted(set(t)) or abs(t[4] - t[0] - 160000) > 9000: e += f' times {t}'
            m.ask('S', 0, at=1500000); r, a = m.picture(1, vw, vh)
            if a is None or abs(r[4] - 1500000) > 41000: e += f' seek {r[4]}'
            elif (d := far(a, real(p, vw, vh, r[4]))) > 9: e += f' after the seek far {d:.1f}'
        if audio:
            m.ask('S', 0, at=0); b = b''
            while len(b) < 48000 * 4 and (r := m.ask('A', w=4800)) and r[0] == 'A': b += r[5]
            x = np.frombuffer(b, np.int16)[::2][4800:].astype(float); k = np.arange(len(x)) * 440 * 2 * np.pi / 48000
            v = 2 * np.hypot((x * np.cos(k)).mean(), (x * np.sin(k)).mean()) if len(x) else 0
            if not 2500 < v < 6500: e += f' tone {v:.0f}'
        k = 1
        if video or audio: # to the end, and again from the start
            q = 'V' if video else 'A'; m.ask('S', 0, at=0)
            while (r := m.ask(q, k % 4, *((vw, vh) if video else (48000, 0)))) and r[0] == q: k += 1
            if not r or r[0] != 'eE'[not video]: e += f' end {r}'
            elif not still and n != 'one.gif' and abs(r[4] - (2e6 if n == 'wide.mp4' else 3e6)) > 170000: e += f' ends at {r[4]}'
            if (r := m.ask('S', 0, at=0)) and (r := m.ask(q, 0, *((vw, vh) if video else (48000, 0)))) and r[0] != q: e += ' not again'
        code = m.end(); ok(n, not e and code == 0, f'{w}x{h} {long / 1e6:.2f} s, {k - 1} pictures{e} {code or ""}')
main(); sys.exit(bool(bad))
