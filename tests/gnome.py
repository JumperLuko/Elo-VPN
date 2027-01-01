# SPDX-License-Identifier: GPL-3.0-or-later
# Runs inside the container of gnome.sh, beside a GNOME that takes orders.
import json, os, subprocess, time
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
def call(dest, path, iface, m, sig=None, *a):
    return bus.call_sync(dest, path, iface, m, GLib.Variant(sig, a) if sig else None, None, 0, 15000, None).unpack()
def js(code):
    ok, r = call('org.gnome.Shell', '/org/gnome/Shell', 'org.gnome.Shell', 'Eval', '(s)', code)
    return json.loads(r) if ok and r else None
def ok(n, v, x=''): print('PASS' if v else 'FAIL', 'gnome:', n, x if not v else '', flush=True)
def wins(): # from the bottom to the top: title and place
    return js("global.display.sort_windows_by_stacking(global.get_window_actors().map(a=>a.meta_window)).map(w=>{let r=w.get_frame_rect();return [w.get_title(),r.x,r.y,r.width,r.height]})") or []
def names(): return [w[0] for w in wins()]
def place(t): return next((w[1:] for w in wins() if w[0] == t), None)
R = 'org.gnome.Mutter.RemoteDesktop'
hand = call(R, '/org/gnome/Mutter/RemoteDesktop', R, 'CreateSession')[0]
call(R, hand, R + '.Session', 'Start')
def move(dx, dy): call(R, hand, R + '.Session', 'NotifyPointerMotionRelative', '(dd)', float(dx), float(dy)); time.sleep(.12)
def click(x, y):
    for _ in range(6):
        px, py = js('global.get_pointer().slice(0,2)')
        if abs(px - x) < 1.5 and abs(py - y) < 1.5: break
        move(x - px, y - py)
    time.sleep(.25)
    for s in (True, False): call(R, hand, R + '.Session', 'NotifyPointerButton', '(ib)', 0x110, s); time.sleep(.06)
    time.sleep(.9)
def close(t): x, y, w, h = place(t); click(x + w - 22, y + 18)
def start():
    p = subprocess.Popen(['/usr/bin/enlace'], stderr=subprocess.DEVNULL)
    for _ in range(40):
        time.sleep(.25)
        if place('Enlace'): break
    time.sleep(1.5); return p
def end(p): p.kill(), p.wait(), subprocess.run('pkill -9 -x enlace-window', shell=True), time.sleep(.5)
js('Main.overview.hide()'); move(5, 5); p = start(); time.sleep(4); x, y, w, h = place('Enlace'); click(x + 60, y + 18); end(p) # the portal, which says where the buttons go, and the mouse are awake
print('INFO', js('Main.sessionMode.currentMode'), subprocess.run(['rpm', '-q', 'gnome-shell', 'qt6-qtbase'], capture_output=True, text=True).stdout.split())
p = start(); close('Enlace'); ok('the window closes', not names(), names()); end(p)
for t, dx, dy in (('Join a network — Enlace', -80, -30), ('Settings — Enlace', -34, 74)):
    p = start(); x, y, w, h = place('Enlace'); click(x + w + dx, y + (dy if dy > 0 else h + dy))
    ok(t + ' opens', names() == ['Enlace', t], names())
    subprocess.run(['/usr/bin/enlace'], timeout=10); time.sleep(2)   # Enlace once more, from the menu
    ok('and is still there when Enlace is opened again', names() == ['Enlace', t], names())
    if place(t): close(t)
    ok('it closes', names() == ['Enlace'], names())
    x, y, w, h = place('Enlace'); click(x + 100, y + h - 30); n = names()
    ok('and the window answers after that', len(n) == 2, n)
    if len(n) == 2: close(n[-1])
    close('Enlace'); ok('and closes', not names(), names()); end(p)
print('END')
