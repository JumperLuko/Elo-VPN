# SPDX-License-Identifier: GPL-3.0-or-later
# A red square in the middle of a GNOME that takes orders, bent all the time as some
# extensions bend the windows. See grab.sh.
import sys
from gi.repository import Gio, GLib
code = '''(() => { const {Clutter, GObject, St} = imports.gi; let n = 0;
 const Bend = GObject.registerClass(class extends Clutter.DeformEffect { vfunc_deform_vertex(w, h, v) { v.x += 12 * Math.sin(n / 5 + v.ty * 6); } });
 Main.overview.hide(); const a = new St.Widget({style: 'background-color: #ff0000', width: 600, height: 400, x: 300, y: 300}), e = new Bend({x_tiles: 10, y_tiles: 10}); Main.layoutManager.uiGroup.add_child(a); a.add_effect(e); const t = new Clutter.Timeline({actor: a, duration: 1000, repeat_count: -1});
 t.connect('new-frame', () => { n++; e.invalidate(); }); t.start(); globalThis.bent = () => [n, t.is_playing(), a.is_mapped(), a.get_paint_visibility(), Main.overview.visible, Main.sessionMode.currentMode]; return 'bent'; })()'''
print('INFO', *Gio.bus_get_sync(Gio.BusType.SESSION).call_sync('org.gnome.Shell', '/org/gnome/Shell', 'org.gnome.Shell', 'Eval', GLib.Variant('(s)', (code,)), None, 0, 15000, None).unpack())
import time
for _ in range(3): time.sleep(1); print('INFO', *Gio.bus_get_sync(Gio.BusType.SESSION).call_sync('org.gnome.Shell', '/org/gnome/Shell', 'org.gnome.Shell', 'Eval', GLib.Variant('(s)', ('bent()',)), None, 0, 15000, None).unpack())
